#include "UdpRioReceiver.h"

#ifdef Q_OS_WIN

#include "riowinsock.h"
#include "udprecvconfig.h"

#include <windows.h>

#include <ws2ipdef.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <memory>
#include <vector>

#include <QDebug>
#include <QtGlobal>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "mswsock.lib")

#pragma execution_character_set("utf-8")

namespace {

std::atomic<int> g_winsockUsers{0};

bool winsockStartup()
{
    if (g_winsockUsers.fetch_add(1, std::memory_order_acq_rel) > 0)
        return true;
    WSADATA wsa {};
    const int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (rc != 0) {
        g_winsockUsers.fetch_sub(1, std::memory_order_acq_rel);
        return false;
    }
    return true;
}

void winsockCleanup()
{
    if (g_winsockUsers.fetch_sub(1, std::memory_order_acq_rel) == 1)
        WSACleanup();
}

struct ReorderCell {
    bool ready = false;
    quint64 seq = 0;
    DWORD nbytes = 0;
    quint32 peerIpv4 = 0;
    quint16 peerPort = 0;
    std::vector<char> data;
};

bool isExecutablePtr(void *p)
{
    if (!p)
        return false;
    MEMORY_BASIC_INFORMATION mbi {};
    if (VirtualQuery(p, &mbi, sizeof(mbi)) == 0)
        return false;
    return (mbi.State == MEM_COMMIT)
           && (mbi.Protect
               & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

} // namespace

struct UdpRioReceiver::Impl {
    ~Impl() { releaseResources(); }

    void releaseResources()
    {
        commitDeferredRecvs();

        if (rqCreated)
            rq = RIO_INVALID_RQ;
        rqCreated = false;

        if (cqCreated && cq != RIO_INVALID_CQ && rioTableReady && rio.RIOCloseCompletionQueue)
            rio.RIOCloseCompletionQueue(cq);
        cq = RIO_INVALID_CQ;
        cqCreated = false;

        if (buffersRegistered && rioTableReady) {
            if (dataBufId != RIO_INVALID_BUFFERID && rio.RIODeregisterBuffer)
                rio.RIODeregisterBuffer(dataBufId);
            if (addrBufId != RIO_INVALID_BUFFERID && rio.RIODeregisterBuffer)
                rio.RIODeregisterBuffer(addrBufId);
        }
        dataBufId = RIO_INVALID_BUFFERID;
        addrBufId = RIO_INVALID_BUFFERID;
        buffersRegistered = false;

        if (socket != INVALID_SOCKET) {
            closesocket(socket);
            socket = INVALID_SOCKET;
        }
        if (cqEvent) {
            WSACloseEvent(cqEvent);
            cqEvent = nullptr;
        }
        rioTableReady = false;
        running.store(false, std::memory_order_release);
    }

    IUdpReceiveSink *sink = nullptr;
    quint16 localPort = 0;

    SOCKET socket = INVALID_SOCKET;
    RioApiTable rio {};
    bool rioTableReady = false;
    bool buffersRegistered = false;
    bool cqCreated = false;
    bool rqCreated = false;

    RIO_BUFFERID dataBufId = RIO_INVALID_BUFFERID;
    RIO_BUFFERID addrBufId = RIO_INVALID_BUFFERID;
    std::vector<char> dataRegion;
    std::vector<char> addrRegion;

    RIO_CQ cq = RIO_INVALID_CQ;
    RIO_RQ rq = RIO_INVALID_RQ;
    HANDLE cqEvent = nullptr;
    OVERLAPPED cqOverlapped {};

    int slotCount = 0;
    int slotBytes = 0;
    int addrBytes = 0;

    std::vector<ReorderCell> reorderCells;
    size_t reorderHead = 0;
    std::vector<quint64> slotPostSeq;
    quint64 nextPostSeq = 0;
    quint64 nextIngestSeq = 0;

    std::atomic<bool> running{false};
    std::atomic<qint64> datagrams{0};
    std::atomic<qint64> totalBytes{0};

    int deferredPosts = 0;

    bool tuneRecvBuffer();
    bool createSocketAndBind(quint16 port);
    bool loadRio();
    bool setupRio();
    bool postAllRecvs();
    bool postRecv(ULONG slotIndex, ULONG msgFlags = RIO_MSG_DONT_NOTIFY);
    void commitDeferredRecvs();
    void deliverPayload(quint32 peerIpv4, quint16 peerPort, const char *data, int nbytes);
    void deliverFromSlot(ULONG slotIndex, DWORD nbytes, quint32 peerIpv4, quint16 peerPort);
    void enqueueRecv(quint64 seq, ULONG slotIndex, DWORD nbytes, quint32 peerIpv4, quint16 peerPort);
    void flushInOrder();
    void handleResult(const RIORESULT &result);
    void drainCompletionQueue();
    bool readPeerFromSlot(ULONG slotIndex, quint32 *peerIpv4, quint16 *peerPort) const;
};

bool UdpRioReceiver::Impl::tuneRecvBuffer()
{
    static const int kTrySizes[] = {
        UdpRecvConfig::kKernelRecvBufferBytes,
        512 * 1024 * 1024,
        256 * 1024 * 1024,
        128 * 1024 * 1024,
        64 * 1024 * 1024,
    };

    int effective = 0;
    int requested = 0;
    for (int sz : kTrySizes) {
        requested = sz;
        if (setsockopt(socket, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char *>(&sz), sizeof(sz)) != 0)
            continue;
        int query = 0;
        int len = sizeof(query);
        if (getsockopt(socket, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char *>(&query), &len) == 0)
            effective = query;
        if (effective >= sz / 4)
            break;
    }

    qDebug() << "UDP RIO SO_RCVBUF request" << requested << "effective" << effective;
    return effective > 0;
}

bool UdpRioReceiver::Impl::createSocketAndBind(quint16 port)
{
    socket = WSASocketW(AF_INET, SOCK_DGRAM, IPPROTO_UDP, nullptr, 0,
                        WSA_FLAG_OVERLAPPED | WSA_FLAG_REGISTERED_IO);
    if (socket == INVALID_SOCKET) {
        qWarning() << "UdpRioReceiver: WSASocket failed" << WSAGetLastError();
        return false;
    }

    BOOL reuse = TRUE;
    setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&reuse), sizeof(reuse));

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(socket, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        qWarning() << "UdpRioReceiver: bind failed" << WSAGetLastError();
        closesocket(socket);
        socket = INVALID_SOCKET;
        return false;
    }

    return tuneRecvBuffer();
}

bool UdpRioReceiver::Impl::loadRio()
{
    if (!LoadLibraryW(L"mswsock.dll"))
        qWarning() << "UdpRioReceiver: LoadLibrary(mswsock.dll) failed" << GetLastError();

    GUID guid = WSAID_MULTIPLE_RIO;
    DWORD bytes = 0;
    alignas(8) unsigned char raw[256] {};
    const DWORD reqSize = static_cast<DWORD>(sizeof(RioApiTable));
    std::memcpy(raw, &reqSize, sizeof(reqSize));

    const int rc = WSAIoctl(socket, SIO_GET_MULTIPLE_EXTENSION_FUNCTION_POINTER, &guid,
                            sizeof(guid), raw, sizeof(raw), &bytes, nullptr, nullptr);
    if (rc == SOCKET_ERROR) {
        qWarning() << "UdpRioReceiver: WSAIoctl(RIO) failed" << WSAGetLastError();
        return false;
    }

    std::memset(&rio, 0, sizeof(rio));
    const DWORD copyBytes = qMin(bytes, static_cast<DWORD>(sizeof(RioApiTable)));
    std::memcpy(&rio, raw, copyBytes);

    if (!rio.RIOReceiveEx || !rio.RIODequeueCompletion || !rio.RIOCreateRequestQueue
        || !rio.RIORegisterBuffer || !rio.RIOCreateCompletionQueue) {
        qWarning() << "UdpRioReceiver: RIO not available on this host (bytes" << bytes << "cbSize"
                   << rio.cbSize << "recvEx" << (void *)rio.RIOReceiveEx << "dequeue"
                   << (void *)rio.RIODequeueCompletion << "createRQ"
                   << (void *)rio.RIOCreateRequestQueue << ")";
        return false;
    }

    if (!isExecutablePtr(reinterpret_cast<void *>(rio.RIOReceiveEx))
        || !isExecutablePtr(reinterpret_cast<void *>(rio.RIODequeueCompletion))
        || !isExecutablePtr(reinterpret_cast<void *>(rio.RIOCreateRequestQueue))
        || !isExecutablePtr(reinterpret_cast<void *>(rio.RIORegisterBuffer))
        || !isExecutablePtr(reinterpret_cast<void *>(rio.RIOCreateCompletionQueue))) {
        qWarning() << "UdpRioReceiver: RIO function pointers look invalid";
        return false;
    }

    qDebug() << "UdpRioReceiver: RIO extensions loaded bytes" << bytes << "cbSize" << rio.cbSize
             << "dequeue" << (void *)rio.RIODequeueCompletion;
    rioTableReady = true;
    return true;
}

bool UdpRioReceiver::Impl::setupRio()
{
    if (!rioTableReady)
        return false;

    slotCount = UdpRecvConfig::kRioOutstandingRecvs;
    slotBytes = UdpRecvConfig::kRioRecvBufferBytes;
    addrBytes = UdpRecvConfig::kRioAddrBytes;

    qDebug() << "UdpRioReceiver: setupRio slots" << slotCount;

    dataRegion.resize(static_cast<size_t>(slotCount) * static_cast<size_t>(slotBytes));
    addrRegion.resize(static_cast<size_t>(slotCount) * static_cast<size_t>(addrBytes));

    dataBufId = rio.RIORegisterBuffer(dataRegion.data(), static_cast<DWORD>(dataRegion.size()));
    addrBufId = rio.RIORegisterBuffer(addrRegion.data(), static_cast<DWORD>(addrRegion.size()));
    if (dataBufId == RIO_INVALID_BUFFERID || addrBufId == RIO_INVALID_BUFFERID) {
        qWarning() << "UdpRioReceiver: RIORegisterBuffer failed";
        return false;
    }
    buffersRegistered = true;
    qDebug() << "UdpRioReceiver: buffers registered";

    const DWORD cqSize = static_cast<DWORD>(UdpRecvConfig::kRioCompletionQueueSize);
    cq = rio.RIOCreateCompletionQueue(cqSize, nullptr);
    if (cq == RIO_INVALID_CQ) {
        qWarning() << "UdpRioReceiver: RIOCreateCompletionQueue failed" << WSAGetLastError();
        return false;
    }
    cqCreated = true;
    qDebug() << "UdpRioReceiver: completion queue ok" << (void *)cq;

    const ULONG maxRecv = static_cast<ULONG>(slotCount);
    const ULONG maxSend = 1;
    rq = rio.RIOCreateRequestQueue(socket, maxRecv, 1, maxSend, 1, cq, cq, nullptr);
    if (rq == RIO_INVALID_RQ) {
        qWarning() << "UdpRioReceiver: RIOCreateRequestQueue failed" << WSAGetLastError() << "maxRecv"
                   << maxRecv << "cq" << (void *)cq;
        return false;
    }
    rqCreated = true;
    qDebug() << "UdpRioReceiver: request queue ok" << (void *)rq;

    u_long nonBlocking = 1;
    ioctlsocket(socket, FIONBIO, &nonBlocking);

    nextPostSeq = 0;
    nextIngestSeq = 0;
    reorderHead = 0;
    slotPostSeq.assign(static_cast<size_t>(slotCount), 0);
    if (UdpRecvConfig::kRioReorderBySeq)
        reorderCells.assign(static_cast<size_t>(UdpRecvConfig::kRioReorderWindow), ReorderCell{});
    else
        reorderCells.clear();

    return true;
}

bool UdpRioReceiver::Impl::postAllRecvs()
{
    if (!rqCreated || rq == RIO_INVALID_RQ)
        return false;

    int posted = 0;
    for (ULONG i = 0; i < static_cast<ULONG>(slotCount); ++i) {
        for (int attempt = 0; attempt < 8000; ++attempt) {
            if (postRecv(i)) {
                ++posted;
                break;
            }
            const int err = WSAGetLastError();
            if (err == WSAENOBUFS) {
                Sleep(1);
                continue;
            }
            qWarning() << "UdpRioReceiver: postRecv failed slot" << i << "err" << err;
            return false;
        }
    }

    if (posted != slotCount) {
        qWarning() << "UdpRioReceiver: posted" << posted << "of" << slotCount;
        return false;
    }

    if (rio.RIONotify)
        rio.RIONotify(cq);

    qDebug() << "UdpRioReceiver: posted" << slotCount << "receive requests";
    return true;
}

bool UdpRioReceiver::Impl::postRecv(ULONG slotIndex, ULONG msgFlags)
{
    if (!rioTableReady || !rqCreated || rq == RIO_INVALID_RQ || slotIndex >= static_cast<ULONG>(slotCount))
        return false;

    const quint64 seq = nextPostSeq++;
    slotPostSeq[static_cast<size_t>(slotIndex)] = seq;

    RIO_BUF dataBuf {};
    dataBuf.BufferId = dataBufId;
    dataBuf.Offset = slotIndex * static_cast<ULONG>(slotBytes);
    dataBuf.Length = static_cast<ULONG>(slotBytes);

    RIO_BUF addrBuf {};
    addrBuf.BufferId = addrBufId;
    addrBuf.Offset = slotIndex * static_cast<ULONG>(addrBytes);
    addrBuf.Length = static_cast<ULONG>(addrBytes);

    const BOOL ok = rio.RIOReceiveEx(rq, &dataBuf, 1, nullptr, &addrBuf, nullptr, nullptr, msgFlags,
                                     reinterpret_cast<PVOID>(static_cast<uintptr_t>(slotIndex)));
    if (!ok) {
        const int err = WSAGetLastError();
        if (err != WSAEWOULDBLOCK && err != WSAENOBUFS)
            qWarning() << "UdpRioReceiver: RIOReceiveEx failed err" << err << "slot" << slotIndex;
        return false;
    }
    if (msgFlags & RIO_MSG_DEFER)
        ++deferredPosts;
    return true;
}

void UdpRioReceiver::Impl::commitDeferredRecvs()
{
    if (deferredPosts <= 0 || !rioTableReady || !rqCreated || rq == RIO_INVALID_RQ)
        return;

    const BOOL ok = rio.RIOReceiveEx(rq, nullptr, 0, nullptr, nullptr, nullptr, nullptr,
                                     RIO_MSG_COMMIT_ONLY, nullptr);
    deferredPosts = 0;
    if (!ok) {
        const int err = WSAGetLastError();
        if (err != 0 && err != WSAEWOULDBLOCK) {
            static std::atomic<int> s_commitFail{0};
            const int n = ++s_commitFail;
            if (n <= 8)
                qWarning() << "UdpRioReceiver: RIOReceiveEx COMMIT_ONLY failed" << err;
        }
    }
}

bool UdpRioReceiver::Impl::readPeerFromSlot(ULONG slotIndex, quint32 *peerIpv4, quint16 *peerPort) const
{
    if (!peerIpv4 || !peerPort || slotIndex >= static_cast<ULONG>(slotCount))
        return false;

    SOCKADDR_INET peer {};
    const size_t copyBytes =
        qMin(static_cast<size_t>(addrBytes), static_cast<size_t>(sizeof(SOCKADDR_INET)));
    std::memcpy(&peer, addrRegion.data() + static_cast<size_t>(slotIndex) * addrBytes, copyBytes);
    if (peer.si_family != AF_INET)
        return false;
    *peerIpv4 = ntohl(peer.Ipv4.sin_addr.S_un.S_addr);
    *peerPort = ntohs(peer.Ipv4.sin_port);
    return true;
}

void UdpRioReceiver::Impl::deliverPayload(quint32 peerIpv4, quint16 peerPort, const char *data, int nbytes)
{
    if (!sink || !data || nbytes <= 0)
        return;

    constexpr int kHeaderLen = 12;
    char frame[kHeaderLen + UdpRecvConfig::kRioRecvBufferBytes];
    const quint16 len16 = static_cast<quint16>(qMin<int>(nbytes, 65535));
    std::memcpy(frame + 0, &localPort, 2);
    std::memcpy(frame + 2, &peerIpv4, 4);
    std::memcpy(frame + 6, &peerPort, 2);
    std::memcpy(frame + 8, &len16, 2);
    std::memcpy(frame + kHeaderLen, data, len16);
    sink->ingestUdpBatch(frame, kHeaderLen + len16);

    datagrams.fetch_add(1, std::memory_order_relaxed);
    totalBytes.fetch_add(nbytes, std::memory_order_relaxed);
}

void UdpRioReceiver::Impl::deliverFromSlot(ULONG slotIndex, DWORD nbytes, quint32 peerIpv4,
                                           quint16 peerPort)
{
    if (nbytes == 0)
        return;
    deliverPayload(peerIpv4, peerPort,
                   dataRegion.data() + static_cast<size_t>(slotIndex) * slotBytes,
                   static_cast<int>(nbytes));
}

void UdpRioReceiver::Impl::enqueueRecv(quint64 seq, ULONG slotIndex, DWORD nbytes, quint32 peerIpv4,
                                        quint16 peerPort)
{
    if (nbytes == 0 || reorderCells.empty())
        return;

    if (seq < nextIngestSeq)
        return;

    const quint64 off = seq - nextIngestSeq;
    if (off >= reorderCells.size()) {
        static std::atomic<qint64> s_overflow{0};
        const qint64 n = ++s_overflow;
        if (n <= 8 || n % 5000 == 0)
            qWarning() << "UdpRioReceiver: reorder catch-up gap" << off << "nextIngest" << nextIngestSeq
                       << "-> seq" << seq;
        for (ReorderCell &c : reorderCells)
            c = ReorderCell{};
        reorderHead = 0;
        nextIngestSeq = seq;
    }

    const quint64 off2 = seq - nextIngestSeq;
    if (off2 >= reorderCells.size()) {
        deliverFromSlot(slotIndex, nbytes, peerIpv4, peerPort);
        return;
    }

    ReorderCell &cell = reorderCells[(reorderHead + static_cast<size_t>(off2)) % reorderCells.size()];
    if (cell.ready && cell.seq != seq) {
        static std::atomic<qint64> s_busy{0};
        const qint64 n = ++s_busy;
        if (n <= 8 || n % 5000 == 0)
            qWarning() << "UdpRioReceiver: reorder slot busy seq" << seq << "held" << cell.seq;
    }

    cell.seq = seq;
    cell.nbytes = nbytes;
    cell.peerIpv4 = peerIpv4;
    cell.peerPort = peerPort;
    if (cell.data.size() < nbytes)
        cell.data.resize(nbytes);
    std::memcpy(cell.data.data(), dataRegion.data() + static_cast<size_t>(slotIndex) * slotBytes, nbytes);
    cell.ready = true;
}

void UdpRioReceiver::Impl::flushInOrder()
{
    if (reorderCells.empty())
        return;

    const size_t cap = reorderCells.size();
    for (;;) {
        ReorderCell &cell = reorderCells[reorderHead];
        if (!cell.ready || cell.seq != nextIngestSeq)
            break;

        deliverPayload(cell.peerIpv4, cell.peerPort, cell.data.data(), static_cast<int>(cell.nbytes));
        cell = ReorderCell{};
        reorderHead = (reorderHead + 1) % cap;
        ++nextIngestSeq;
    }
}

void UdpRioReceiver::Impl::handleResult(const RIORESULT &result)
{
    const ULONG slotIndex =
        static_cast<ULONG>(reinterpret_cast<uintptr_t>(result.RequestContext));
    const ULONG repostFlags = UdpRecvConfig::kRioDeferRepost ? (RIO_MSG_DEFER | RIO_MSG_DONT_NOTIFY)
                                                             : RIO_MSG_DONT_NOTIFY;

    if (result.Status != 0) {
        static std::atomic<int> s_err{0};
        const int n = ++s_err;
        if (n <= 8)
            qWarning() << "UdpRioReceiver: completion status" << result.Status;
        if (slotIndex < static_cast<ULONG>(slotCount))
            postRecv(slotIndex, repostFlags);
        return;
    }

    if (slotIndex >= static_cast<ULONG>(slotCount))
        return;

    const quint64 seq = slotPostSeq[static_cast<size_t>(slotIndex)];

    const DWORD nbytes = result.BytesTransferred;

    if (nbytes == 0) {
        postRecv(slotIndex, UdpRecvConfig::kRioDeferRepost
                                   ? (RIO_MSG_DEFER | RIO_MSG_DONT_NOTIFY)
                                   : RIO_MSG_DONT_NOTIFY);
        return;
    }

    if (nbytes > static_cast<DWORD>(slotBytes)) {
        static std::atomic<int> s_clamp{0};
        const int n = ++s_clamp;
        if (n <= 8)
            qWarning() << "UdpRioReceiver: clamp oversized completion" << nbytes << "slotBytes" << slotBytes;
    }
    const DWORD safeNbytes = qMin(nbytes, static_cast<DWORD>(slotBytes));

    postRecv(slotIndex, repostFlags);

    quint32 peerIpv4 = 0;
    quint16 peerPort = 0;
    if (!readPeerFromSlot(slotIndex, &peerIpv4, &peerPort))
        return;

    if (UdpRecvConfig::kRioReorderBySeq) {
        enqueueRecv(seq, slotIndex, safeNbytes, peerIpv4, peerPort);
        flushInOrder();
    } else {
        deliverFromSlot(slotIndex, safeNbytes, peerIpv4, peerPort);
    }
}

void UdpRioReceiver::Impl::drainCompletionQueue()
{
    if (!rioTableReady || !cqCreated || cq == RIO_INVALID_CQ)
        return;

    std::vector<RIORESULT> results(static_cast<size_t>(UdpRecvConfig::kRioDequeueBatch));
    for (;;) {
        const ULONG n = rio.RIODequeueCompletion(cq, results.data(),
                                                 static_cast<ULONG>(results.size()));
        if (n == 0)
            break;
        for (ULONG i = 0; i < n; ++i)
            handleResult(results[i]);
    }
    flushInOrder();
}

UdpRioReceiver::UdpRioReceiver() = default;

UdpRioReceiver::~UdpRioReceiver()
{
    stop();
}

bool UdpRioReceiver::start(quint16 localPort, IUdpReceiveSink *sink)
{
    stop();
    if (!sink)
        return false;
    if (!winsockStartup()) {
        qWarning() << "UdpRioReceiver: WSAStartup failed";
        return false;
    }

    auto *impl = new Impl;
    impl->sink = sink;
    impl->localPort = localPort;

    if (!impl->createSocketAndBind(localPort) || !impl->loadRio() || !impl->setupRio()
        || !impl->postAllRecvs()) {
        impl->releaseResources();
        delete impl;
        winsockCleanup();
        return false;
    }

    impl->running.store(true, std::memory_order_release);
    m_impl = impl;
    qDebug() << "UDP RIO recv started port" << localPort << "slots" << UdpRecvConfig::kRioOutstandingRecvs
             << "slotBytes" << UdpRecvConfig::kRioRecvBufferBytes << "reorder"
             << UdpRecvConfig::kRioReorderBySeq;
    return true;
}

int UdpRioReceiver::pollCompletions(int maxDequeueRounds)
{
    Q_UNUSED(maxDequeueRounds);
    if (!m_impl || !m_impl->running.load(std::memory_order_acquire) || !m_impl->rioTableReady
        || !m_impl->cqCreated)
        return 0;

    std::vector<RIORESULT> results(static_cast<size_t>(UdpRecvConfig::kRioDequeueBatch));
    int datagrams = 0;

    for (;;) {
        const ULONG n = m_impl->rio.RIODequeueCompletion(
            m_impl->cq, results.data(), static_cast<ULONG>(results.size()));
        if (n == 0)
            break;

        for (ULONG i = 0; i < n; ++i) {
            if (results[i].Status == 0 && results[i].BytesTransferred > 0)
                ++datagrams;
            m_impl->handleResult(results[i]);
        }
        m_impl->commitDeferredRecvs();
    }

    m_impl->flushInOrder();
    return datagrams;
}

void UdpRioReceiver::drainKernelQueue()
{
    if (!m_impl || !m_impl->sink)
        return;

    pollCompletions(4096);

    if (m_impl->socket == INVALID_SOCKET)
        return;

    char buf[UdpRecvConfig::kRioRecvBufferBytes];
    sockaddr_in from {};
    int fromLen = sizeof(from);

    for (;;) {
        fromLen = sizeof(from);
        const int n = recvfrom(m_impl->socket, buf, sizeof(buf), 0,
                               reinterpret_cast<sockaddr *>(&from), &fromLen);
        if (n <= 0)
            break;
        m_impl->deliverPayload(ntohl(from.sin_addr.s_addr), ntohs(from.sin_port), buf, n);
    }

    m_impl->sink->flushLocalPort(m_impl->localPort);
}

void UdpRioReceiver::stop()
{
    if (!m_impl)
        return;

    Impl *impl = m_impl;
    m_impl = nullptr;
    impl->running.store(false, std::memory_order_release);

    impl->drainCompletionQueue();
    if (impl->sink)
        impl->sink->flushLocalPort(impl->localPort);

    if (impl->socket != INVALID_SOCKET)
        shutdown(impl->socket, SD_RECEIVE);

    impl->releaseResources();
    delete impl;
    winsockCleanup();
}

qint64 UdpRioReceiver::datagramsReceived() const
{
    return m_impl ? m_impl->datagrams.load(std::memory_order_relaxed) : 0;
}

qint64 UdpRioReceiver::bytesReceived() const
{
    return m_impl ? m_impl->totalBytes.load(std::memory_order_relaxed) : 0;
}

bool UdpRioReceiver::isRunning() const
{
    return m_impl && m_impl->running.load(std::memory_order_relaxed);
}

#endif // Q_OS_WIN
