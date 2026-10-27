#include "UdpIocpReceiver.h"

#ifdef Q_OS_WIN

#include "udprecvconfig.h"

#include <QDateTime>
#include <QDebug>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <memory>
#include <process.h>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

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

struct RecvSlot {
    WSAOVERLAPPED overlapped{};
    WSABUF wsaBuf{};
    std::vector<char> buffer;
    sockaddr_in peerAddr{};
    INT peerAddrLen = sizeof(sockaddr_in);
    DWORD flags = 0;
    quint64 recvSeq = 0;
    /** WSARecvFrom 同步完成时已入队，避免 IOCP 再入队一次 */
    bool completedSync = false;
};

struct ReorderCell {
    bool ready = false;
    quint64 seq = 0;
    DWORD nbytes = 0;
    quint32 peerIpv4 = 0;
    quint16 peerPort = 0;
    std::vector<char> data;
};

thread_local std::vector<char> g_iocpBatch;
thread_local int g_iocpBatchUsed = 0;
thread_local int g_iocpBatchPackets = 0;

} // namespace

struct UdpIocpReceiver::Impl {
    IUdpReceiveSink *sink = nullptr;
    quint16 localPort = 0;

    SOCKET socket = INVALID_SOCKET;
    HANDLE iocp = nullptr;

    std::vector<std::unique_ptr<RecvSlot>> recvSlots;
    std::vector<ReorderCell> reorderCells;
    size_t reorderHead = 0;
    std::vector<HANDLE> workerHandles;

    std::atomic<bool> running{false};
    std::atomic<bool> stopRequested{false};
    std::atomic<qint64> datagrams{0};
    std::atomic<qint64> totalBytes{0};
    std::atomic<quint64> nextPostSeq{0};
    quint64 nextIngestSeq = 0;
    bool workersQuiesced = false;

    bool tuneRecvBuffer();
    bool createSocketAndBind(quint16 localPort);
    bool createPortAndWorkers();
    void deliverDatagram(quint32 peerIpv4, quint16 peerPort, const char *data, int nbytes);
    void flushThreadBatch();
    void deliverFromSlot(RecvSlot *slot, DWORD nbytes);
    void enqueueRecv(quint64 seq, RecvSlot *slot, DWORD nbytes);
    void flushInOrder();
    void armRecvSlot(RecvSlot *slot);
    void handleCompletion(RecvSlot *slot, DWORD bytesTransferred, bool success);
    void workerLoop();
    void joinWorkers();
};

UdpIocpReceiver::UdpIocpReceiver() = default;

UdpIocpReceiver::~UdpIocpReceiver()
{
    stop();
}

bool UdpIocpReceiver::Impl::tuneRecvBuffer()
{
    static const int kTrySizes[] = {
        UdpRecvConfig::kKernelRecvBufferBytes,
        500 * 1024 * 1024,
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

    qDebug() << "UDP IOCP SO_RCVBUF request" << requested << "effective" << effective;
    if (effective < 64 * 1024 * 1024)
        qWarning() << "UDP IOCP SO_RCVBUF effective is low; check Afd\\Parameters on Windows.";
    return effective > 0;
}

bool UdpIocpReceiver::Impl::createSocketAndBind(quint16 localPort)
{
    socket = WSASocketW(AF_INET, SOCK_DGRAM, IPPROTO_UDP, nullptr, 0, WSA_FLAG_OVERLAPPED);
    if (socket == INVALID_SOCKET) {
        qWarning() << "UdpIocpReceiver: WSASocket failed" << WSAGetLastError();
        return false;
    }

    BOOL reuse = TRUE;
    setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&reuse), sizeof(reuse));

    u_long nonBlocking = 1;
    ioctlsocket(socket, FIONBIO, &nonBlocking);

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(localPort);
    if (bind(socket, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        qWarning() << "UdpIocpReceiver: bind failed" << WSAGetLastError();
        closesocket(socket);
        socket = INVALID_SOCKET;
        return false;
    }

    return tuneRecvBuffer();
}

void UdpIocpReceiver::Impl::deliverDatagram(quint32 peerIpv4, quint16 peerPort, const char *data, int nbytes)
{
    if (!sink || !data || nbytes <= 0)
        return;

    constexpr int kHeaderLen = 12;
    const int payloadLen = qMin<int>(nbytes, 65535);
    const int frameLen = kHeaderLen + payloadLen;
    std::vector<char> frame(static_cast<size_t>(frameLen));
    const quint16 len16 = static_cast<quint16>(payloadLen);
    std::memcpy(frame.data() + 0, &localPort, 2);
    std::memcpy(frame.data() + 2, &peerIpv4, 4);
    std::memcpy(frame.data() + 6, &peerPort, 2);
    std::memcpy(frame.data() + 8, &len16, 2);
    std::memcpy(frame.data() + kHeaderLen, data, static_cast<size_t>(payloadLen));
    sink->ingestUdpBatch(frame.data(), frameLen);

    datagrams.fetch_add(1, std::memory_order_relaxed);
    totalBytes.fetch_add(nbytes, std::memory_order_relaxed);
}

void UdpIocpReceiver::Impl::flushThreadBatch()
{
}

void UdpIocpReceiver::Impl::deliverFromSlot(RecvSlot *slot, DWORD nbytes)
{
    if (!slot || nbytes == 0)
        return;
    const quint32 peerIpv4 = ntohl(slot->peerAddr.sin_addr.S_un.S_addr);
    const quint16 peerPort = ntohs(slot->peerAddr.sin_port);
    deliverDatagram(peerIpv4, peerPort, slot->buffer.data(), static_cast<int>(nbytes));
}

void UdpIocpReceiver::Impl::enqueueRecv(quint64 seq, RecvSlot *slot, DWORD nbytes)
{
    if (!slot || nbytes == 0)
        return;

    if (!UdpRecvConfig::kIocpReorderBySeq) {
        deliverFromSlot(slot, nbytes);
        return;
    }

    if (reorderCells.empty())
        return;

    if (seq < nextIngestSeq)
        return;

    const quint64 off = seq - nextIngestSeq;
    if (off >= reorderCells.size()) {
        static std::atomic<qint64> s_overflowLog{0};
        const qint64 n = ++s_overflowLog;
        if (n <= 8 || n % 5000 == 0)
            qWarning() << "UdpIocpReceiver: reorder catch-up gap" << (seq - nextIngestSeq)
                       << "nextIngest" << nextIngestSeq << "-> seq" << seq;
        for (ReorderCell &c : reorderCells)
            c = ReorderCell{};
        reorderHead = 0;
        nextIngestSeq = seq;
    }

    const quint64 off2 = seq - nextIngestSeq;
    if (off2 >= reorderCells.size()) {
        deliverFromSlot(slot, nbytes);
        return;
    }

    ReorderCell &cell = reorderCells[(reorderHead + static_cast<size_t>(off2)) % reorderCells.size()];
    if (cell.ready && cell.seq != seq) {
        static std::atomic<qint64> s_collisionLog{0};
        const qint64 n = ++s_collisionLog;
        if (n <= 8 || n % 5000 == 0)
            qWarning() << "UdpIocpReceiver: reorder slot busy seq" << seq << "held" << cell.seq;
    }

    cell.seq = seq;
    cell.nbytes = nbytes;
    cell.peerIpv4 = ntohl(slot->peerAddr.sin_addr.S_un.S_addr);
    cell.peerPort = ntohs(slot->peerAddr.sin_port);
    if (cell.data.size() < nbytes)
        cell.data.resize(static_cast<size_t>(nbytes));
    std::memcpy(cell.data.data(), slot->buffer.data(), nbytes);
    cell.ready = true;
}

void UdpIocpReceiver::Impl::flushInOrder()
{
    if (!UdpRecvConfig::kIocpReorderBySeq || reorderCells.empty())
        return;

    const size_t cap = reorderCells.size();
    for (;;) {
        ReorderCell &cell = reorderCells[reorderHead];
        if (!cell.ready || cell.seq != nextIngestSeq)
            break;

        deliverDatagram(cell.peerIpv4, cell.peerPort, cell.data.data(), static_cast<int>(cell.nbytes));
        cell = ReorderCell{};
        reorderHead = (reorderHead + 1) % cap;
        ++nextIngestSeq;
    }
}

void UdpIocpReceiver::Impl::armRecvSlot(RecvSlot *slot)
{
    if (!slot || stopRequested.load(std::memory_order_acquire) || !running.load(std::memory_order_acquire))
        return;

    static std::atomic<qint64> s_lastNobufsLogMs{0};

    for (int attempt = 0; attempt < 8000; ++attempt) {
        if (stopRequested.load(std::memory_order_acquire))
            return;

        std::memset(&slot->overlapped, 0, sizeof(slot->overlapped));
        slot->peerAddrLen = sizeof(sockaddr_in);
        slot->flags = 0;
        slot->completedSync = false;
        slot->recvSeq = nextPostSeq.fetch_add(1, std::memory_order_relaxed);

        DWORD bytes = 0;
        const int rc = WSARecvFrom(socket, &slot->wsaBuf, 1, &bytes, &slot->flags,
                                   reinterpret_cast<sockaddr *>(&slot->peerAddr), &slot->peerAddrLen,
                                   &slot->overlapped, nullptr);
        if (rc == 0) {
            enqueueRecv(slot->recvSeq, slot, bytes);
            flushInOrder();
            slot->completedSync = true;
            return;
        }

        const int err = WSAGetLastError();
        if (err == WSA_IO_PENDING)
            return;

        if (err == WSAENOBUFS) {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            qint64 last = s_lastNobufsLogMs.load(std::memory_order_relaxed);
            if (now - last > 1000
                && s_lastNobufsLogMs.compare_exchange_strong(last, now, std::memory_order_relaxed)) {
                qWarning() << "UdpIocpReceiver: WSAENOBUFS while posting recv, retrying (reduce kIocpOutstandingRecvs if persistent)";
            }
            Sleep(1);
            continue;
        }

        if (err != WSAECONNRESET && err != WSAEMSGSIZE)
            qWarning() << "UdpIocpReceiver: WSARecvFrom failed" << err;
        return;
    }

    qWarning() << "UdpIocpReceiver: armRecvSlot gave up after many WSAENOBUFS retries";
}

void UdpIocpReceiver::Impl::handleCompletion(RecvSlot *slot, DWORD bytesTransferred, bool success)
{
    if (!slot)
        return;

    if (success && bytesTransferred > 0 && !slot->completedSync)
        enqueueRecv(slot->recvSeq, slot, bytesTransferred);
    slot->completedSync = false;
    flushInOrder();

    armRecvSlot(slot);
}

void UdpIocpReceiver::Impl::joinWorkers()
{
    if (workersQuiesced)
        return;

    running.store(false, std::memory_order_release);
    stopRequested.store(true, std::memory_order_release);

    if (iocp) {
        const int n = static_cast<int>(workerHandles.size());
        for (int i = 0; i < n + 4; ++i)
            PostQueuedCompletionStatus(iocp, 0, 0, nullptr);
    }

    for (HANDLE h : workerHandles) {
        WaitForSingleObject(h, 15000);
        CloseHandle(h);
    }
    workerHandles.clear();
    workersQuiesced = true;
}

bool UdpIocpReceiver::Impl::createPortAndWorkers()
{
    iocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0,
                                  static_cast<DWORD>(UdpRecvConfig::kIocpCompletionConcurrency));
    if (!iocp) {
        qWarning() << "UdpIocpReceiver: CreateIoCompletionPort failed" << GetLastError();
        return false;
    }

    if (CreateIoCompletionPort(reinterpret_cast<HANDLE>(socket), iocp, 1, 0) != iocp) {
        qWarning() << "UdpIocpReceiver: associate socket failed" << GetLastError();
        CloseHandle(iocp);
        iocp = nullptr;
        return false;
    }

    const int nSlots = UdpRecvConfig::kIocpOutstandingRecvs;
    nextPostSeq.store(0, std::memory_order_relaxed);
    nextIngestSeq = 0;
    reorderHead = 0;
    reorderCells.assign(static_cast<size_t>(UdpRecvConfig::kIocpReorderWindow), ReorderCell{});
    recvSlots.reserve(static_cast<size_t>(nSlots));
    for (int i = 0; i < nSlots; ++i) {
        std::unique_ptr<RecvSlot> slot(new RecvSlot);
        slot->buffer.resize(UdpRecvConfig::kIocpRecvBufferBytes);
        slot->wsaBuf.buf = slot->buffer.data();
        slot->wsaBuf.len = static_cast<ULONG>(slot->buffer.size());
        recvSlots.push_back(std::move(slot));
    }

    running.store(true, std::memory_order_release);
    stopRequested.store(false, std::memory_order_release);
    workersQuiesced = false;

    const int nWorkers = UdpRecvConfig::kIocpWorkerThreads;
    workerHandles.reserve(static_cast<size_t>(nWorkers));
    for (int i = 0; i < nWorkers; ++i) {
        HANDLE th = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0,
                                                           [](void *p) -> unsigned {
                                                               static_cast<Impl *>(p)->workerLoop();
                                                               return 0;
                                                           },
                                                           this, 0, nullptr));
        if (!th) {
            qWarning() << "UdpIocpReceiver: worker thread create failed";
            running.store(false, std::memory_order_release);
            return false;
        }
        workerHandles.push_back(th);
    }

    for (const std::unique_ptr<RecvSlot> &slot : recvSlots)
        armRecvSlot(slot.get());

    qDebug() << "UDP IOCP recv started port" << localPort << "slots" << nSlots << "reorder"
             << (UdpRecvConfig::kIocpReorderBySeq ? UdpRecvConfig::kIocpReorderWindow : 0) << "workers"
             << nWorkers;
    return true;
}

void UdpIocpReceiver::Impl::workerLoop()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR(1) << 3);

    for (;;) {
        DWORD xfer = 0;
        ULONG_PTR key = 0;
        LPOVERLAPPED ov = nullptr;
        const BOOL ok = GetQueuedCompletionStatus(iocp, &xfer, &key, &ov, INFINITE);
        if (!ok) {
            const DWORD err = GetLastError();
            if (stopRequested.load(std::memory_order_acquire) && !ov)
                break;
            if (ov) {
                auto *slot =
                    reinterpret_cast<RecvSlot *>(reinterpret_cast<char *>(ov) - offsetof(RecvSlot, overlapped));
                handleCompletion(slot, xfer, err == 0);
                continue;
            }
            if (stopRequested.load(std::memory_order_acquire))
                break;
            continue;
        }

        if (stopRequested.load(std::memory_order_acquire) && ov == nullptr)
            break;
        if (!ov)
            continue;

        auto *slot = reinterpret_cast<RecvSlot *>(reinterpret_cast<char *>(ov) - offsetof(RecvSlot, overlapped));
        handleCompletion(slot, xfer, true);
    }
}

bool UdpIocpReceiver::start(quint16 localPort, IUdpReceiveSink *sink)
{
    stop();
    if (!sink)
        return false;
    if (!winsockStartup()) {
        qWarning() << "UdpIocpReceiver: WSAStartup failed";
        return false;
    }

    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    auto *impl = new Impl;
    impl->sink = sink;
    impl->localPort = localPort;

    if (!impl->createSocketAndBind(localPort) || !impl->createPortAndWorkers()) {
        delete impl;
        winsockCleanup();
        return false;
    }

    m_impl = impl;
    return true;
}

void UdpIocpReceiver::quiesceWorkers()
{
    if (m_impl)
        m_impl->joinWorkers();
}

void UdpIocpReceiver::drainKernelQueue()
{
    if (!m_impl || !m_impl->sink || m_impl->socket == INVALID_SOCKET)
        return;

    m_impl->flushInOrder();

    char buf[UdpRecvConfig::kIocpRecvBufferBytes];
    sockaddr_in from {};
    int fromLen = sizeof(from);

    for (;;) {
        fromLen = sizeof(from);
        const int n = recvfrom(m_impl->socket, buf, sizeof(buf), 0, reinterpret_cast<sockaddr *>(&from), &fromLen);
        if (n <= 0)
            break;
        const quint32 peerIpv4 = ntohl(from.sin_addr.S_un.S_addr);
        const quint16 peerPort = ntohs(from.sin_port);
        m_impl->sink->ingestUdpDatagram(m_impl->localPort, peerIpv4, peerPort, buf, n);
        m_impl->datagrams.fetch_add(1, std::memory_order_relaxed);
        m_impl->totalBytes.fetch_add(n, std::memory_order_relaxed);
    }

    m_impl->sink->flushLocalPort(m_impl->localPort);
}

void UdpIocpReceiver::stop()
{
    if (!m_impl)
        return;

    Impl *impl = m_impl;
    m_impl = nullptr;

    impl->joinWorkers();

    if (impl->socket != INVALID_SOCKET)
        shutdown(impl->socket, SD_RECEIVE);

    if (impl->socket != INVALID_SOCKET) {
        closesocket(impl->socket);
        impl->socket = INVALID_SOCKET;
    }

    if (impl->iocp) {
        CloseHandle(impl->iocp);
        impl->iocp = nullptr;
    }

    impl->recvSlots.clear();
    delete impl;
    winsockCleanup();
}

bool UdpIocpReceiver::sendTo(const char *data, int size, quint32 peerIpv4, quint16 peerPort)
{
    if (!m_impl || !data || size <= 0 || m_impl->socket == INVALID_SOCKET)
        return false;

    sockaddr_in to {};
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = htonl(peerIpv4);
    to.sin_port = htons(peerPort);
    const int sent = sendto(m_impl->socket, data, size, 0, reinterpret_cast<sockaddr *>(&to), sizeof(to));
    return sent == size;
}

qint64 UdpIocpReceiver::datagramsReceived() const
{
    return m_impl ? m_impl->datagrams.load(std::memory_order_relaxed) : 0;
}

qint64 UdpIocpReceiver::bytesReceived() const
{
    return m_impl ? m_impl->totalBytes.load(std::memory_order_relaxed) : 0;
}

bool UdpIocpReceiver::isRunning() const
{
    return m_impl && m_impl->running.load(std::memory_order_acquire);
}

#endif // Q_OS_WIN
