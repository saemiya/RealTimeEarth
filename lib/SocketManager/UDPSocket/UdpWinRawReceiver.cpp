#include "UdpWinRawReceiver.h"

#ifdef Q_OS_WIN

#include "udprecvconfig.h"

#include <QDebug>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <process.h>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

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

constexpr int kDatagramBytes = 2048;
constexpr int kQueuePow2 = 18;
constexpr int kQueueSize = 1 << kQueuePow2;
constexpr int kQueueMask = kQueueSize - 1;

struct QueueSlot {
    quint32 peerIpv4 = 0;
    quint16 peerPort = 0;
    quint16 len = 0;
    char data[kDatagramBytes];
};

} // namespace

struct UdpWinRawReceiver::Impl {
    IUdpReceiveSink *sink = nullptr;
    quint16 localPort = 0;
    SOCKET socket = INVALID_SOCKET;
    HANDLE recvThread = nullptr;
    HANDLE processThread = nullptr;
    HANDLE dataEvent = nullptr;
    std::atomic<bool> running{false};
    std::atomic<bool> stopRequested{false};
    std::atomic<qint64> datagrams{0};
    std::atomic<qint64> totalBytes{0};
    std::atomic<qint64> queueDrops{0};
    std::atomic<qint64> oversizeDrops{0};
    std::atomic<qint64> peakQueued{0};
    std::vector<QueueSlot> queue;
    alignas(64) std::atomic<quint64> writeSeq{0};
    alignas(64) std::atomic<quint64> readSeq{0};

    bool tuneRecvBuffer();
    bool createSocketAndBind(quint16 port);
    bool startThreads();
    bool enqueueDatagram(quint32 peerIpv4, quint16 peerPort, const char *data, int nbytes);
    bool dequeueDatagram(QueueSlot *out);
    void recvLoop();
    void processLoop();
    void stopThreads();
    void logStats(const char *where);
};

UdpWinRawReceiver::UdpWinRawReceiver() = default;

UdpWinRawReceiver::~UdpWinRawReceiver()
{
    stop();
}

bool UdpWinRawReceiver::Impl::tuneRecvBuffer()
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

    qDebug() << "UDP WinRaw SO_RCVBUF request" << requested << "effective" << effective;
    if (effective < 64 * 1024 * 1024)
        qWarning() << "UDP WinRaw SO_RCVBUF effective is low; check Windows Afd\\Parameters.";
    return effective > 0;
}

bool UdpWinRawReceiver::Impl::createSocketAndBind(quint16 port)
{
    socket = WSASocketW(AF_INET, SOCK_DGRAM, IPPROTO_UDP, nullptr, 0, 0);
    if (socket == INVALID_SOCKET) {
        qWarning() << "UdpWinRawReceiver: WSASocket failed" << WSAGetLastError();
        return false;
    }

    BOOL exclusive = TRUE;
    setsockopt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char *>(&exclusive), sizeof(exclusive));

    BOOL newBehavior = FALSE;
    DWORD bytesReturned = 0;
    WSAIoctl(socket, SIO_UDP_CONNRESET, &newBehavior, sizeof(newBehavior), nullptr, 0, &bytesReturned, nullptr,
             nullptr);

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("192.168.5.128");
    if (addr.sin_addr.s_addr == INADDR_NONE)
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(socket, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        qWarning() << "UdpWinRawReceiver: bind failed" << WSAGetLastError();
        closesocket(socket);
        socket = INVALID_SOCKET;
        return false;
    }

    return tuneRecvBuffer();
}

bool UdpWinRawReceiver::Impl::enqueueDatagram(quint32 peerIpv4, quint16 peerPort, const char *data, int nbytes)
{
    if (!data || nbytes <= 0)
        return false;
    if (nbytes > kDatagramBytes) {
        ++oversizeDrops;
        return false;
    }

    const quint64 w = writeSeq.load(std::memory_order_relaxed);
    const quint64 r = readSeq.load(std::memory_order_acquire);
    const quint64 used = w - r;
    if (used >= kQueueSize) {
        ++queueDrops;
        return false;
    }

    QueueSlot &slot = queue[static_cast<size_t>(w & kQueueMask)];
    slot.peerIpv4 = peerIpv4;
    slot.peerPort = peerPort;
    slot.len = static_cast<quint16>(nbytes);
    std::memcpy(slot.data, data, static_cast<size_t>(nbytes));
    writeSeq.store(w + 1, std::memory_order_release);

    qint64 prevPeak = peakQueued.load(std::memory_order_relaxed);
    const qint64 nowUsed = static_cast<qint64>(used + 1);
    while (nowUsed > prevPeak && !peakQueued.compare_exchange_weak(prevPeak, nowUsed, std::memory_order_relaxed)) {}

    return true;
}

bool UdpWinRawReceiver::Impl::dequeueDatagram(QueueSlot *out)
{
    if (!out)
        return false;
    const quint64 r = readSeq.load(std::memory_order_relaxed);
    const quint64 w = writeSeq.load(std::memory_order_acquire);
    if (r == w)
        return false;
    const QueueSlot &slot = queue[static_cast<size_t>(r & kQueueMask)];
    *out = slot;
    readSeq.store(r + 1, std::memory_order_release);
    return true;
}

void UdpWinRawReceiver::Impl::recvLoop()
{
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR(1) << 2);
    SetThreadIdealProcessor(GetCurrentThread(), 2);

    sockaddr_in from {};
    int fromLen = sizeof(from);

    while (!stopRequested.load(std::memory_order_acquire)) {
        const quint64 w = writeSeq.load(std::memory_order_relaxed);
        const quint64 r = readSeq.load(std::memory_order_acquire);
        if (w - r >= kQueueSize) {
            ++queueDrops;
            SwitchToThread();
            continue;
        }

        QueueSlot &slot = queue[static_cast<size_t>(w & kQueueMask)];
        fromLen = sizeof(from);
        const int n = recvfrom(socket, slot.data, kDatagramBytes, 0,
                               reinterpret_cast<sockaddr *>(&from), &fromLen);
        if (n > 0) {
            slot.peerIpv4 = ntohl(from.sin_addr.S_un.S_addr);
            slot.peerPort = ntohs(from.sin_port);
            slot.len = static_cast<quint16>(n);
            writeSeq.store(w + 1, std::memory_order_release);
            const quint64 usedNow = w + 1 - r;
            qint64 peak = peakQueued.load(std::memory_order_relaxed);
            while (static_cast<qint64>(usedNow) > peak
                   && !peakQueued.compare_exchange_weak(peak, static_cast<qint64>(usedNow), std::memory_order_relaxed)) {
            }
            continue;
        }

        const int err = WSAGetLastError();
        if (stopRequested.load(std::memory_order_acquire))
            break;
        if (err == WSAEINTR || err == WSAENOTSOCK || err == WSAESHUTDOWN)
            break;
        if (err == WSAECONNRESET)
            continue;
        qWarning() << "UdpWinRawReceiver: recvfrom failed" << err;
        Sleep(1);
    }

    if (dataEvent)
        SetEvent(dataEvent);
}

void UdpWinRawReceiver::Impl::processLoop()
{
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR(1) << 3);
    SetThreadIdealProcessor(GetCurrentThread(), 3);

    constexpr int kHeaderLen = 12;
    constexpr int kBatchBytes = UdpRecvConfig::kIngressBatchCoalesceBytes;
    constexpr int kBatchPackets = UdpRecvConfig::kIngressCoalesceFlushPackets;
    std::vector<char> batch(static_cast<size_t>(kBatchBytes));
    int batchUsed = 0;
    int batchPackets = 0;

    auto flushBatch = [&]() {
        if (batchUsed <= 0 || !sink)
            return;
        sink->ingestUdpBatch(batch.data(), batchUsed);
        batchUsed = 0;
        batchPackets = 0;
    };

    auto append = [&](const QueueSlot &slot) {
        if (!sink || slot.len == 0)
            return;
        const int frameLen = kHeaderLen + int(slot.len);
        if (batchUsed + frameLen > kBatchBytes)
            flushBatch();

        char *dst = batch.data() + batchUsed;
        std::memcpy(dst + 0, &localPort, 2);
        std::memcpy(dst + 2, &slot.peerIpv4, 4);
        std::memcpy(dst + 6, &slot.peerPort, 2);
        std::memcpy(dst + 8, &slot.len, 2);
        std::memcpy(dst + kHeaderLen, slot.data, slot.len);
        batchUsed += frameLen;
        ++batchPackets;
        datagrams.fetch_add(1, std::memory_order_relaxed);
        totalBytes.fetch_add(slot.len, std::memory_order_relaxed);

        if (batchUsed >= kBatchBytes - kDatagramBytes || batchPackets >= kBatchPackets)
            flushBatch();
    };

    QueueSlot slot;
    for (;;) {
        bool any = false;
        while (dequeueDatagram(&slot)) {
            append(slot);
            any = true;
        }
        if (!any)
            flushBatch();
        if (stopRequested.load(std::memory_order_acquire)
            && readSeq.load(std::memory_order_acquire) == writeSeq.load(std::memory_order_acquire))
            break;
        if (!any && dataEvent)
            WaitForSingleObject(dataEvent, 2);
    }
    flushBatch();
}

bool UdpWinRawReceiver::Impl::startThreads()
{
    dataEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!dataEvent) {
        qWarning() << "UdpWinRawReceiver: CreateEvent failed" << GetLastError();
        return false;
    }

    recvThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0,
                                                         [](void *p) -> unsigned {
                                                             static_cast<Impl *>(p)->recvLoop();
                                                             return 0;
                                                         },
                                                         this, 0, nullptr));
    processThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0,
                                                            [](void *p) -> unsigned {
                                                                static_cast<Impl *>(p)->processLoop();
                                                                return 0;
                                                            },
                                                            this, 0, nullptr));
    if (!recvThread || !processThread) {
        qWarning() << "UdpWinRawReceiver: thread create failed";
        return false;
    }
    return true;
}

void UdpWinRawReceiver::Impl::stopThreads()
{
    stopRequested.store(true, std::memory_order_release);
    running.store(false, std::memory_order_release);
    if (socket != INVALID_SOCKET)
        shutdown(socket, SD_BOTH);
    if (dataEvent)
        SetEvent(dataEvent);

    if (recvThread) {
        WaitForSingleObject(recvThread, 5000);
        CloseHandle(recvThread);
        recvThread = nullptr;
    }
    if (processThread) {
        WaitForSingleObject(processThread, 15000);
        CloseHandle(processThread);
        processThread = nullptr;
    }
    if (dataEvent) {
        CloseHandle(dataEvent);
        dataEvent = nullptr;
    }
}

void UdpWinRawReceiver::Impl::logStats(const char *where)
{
    qWarning() << "UDP WinRaw stats" << where
               << "datagrams" << datagrams.load(std::memory_order_relaxed)
               << "bytes" << totalBytes.load(std::memory_order_relaxed)
               << "queueDrops" << queueDrops.load(std::memory_order_relaxed)
               << "oversizeDrops" << oversizeDrops.load(std::memory_order_relaxed)
               << "peakQueued" << peakQueued.load(std::memory_order_relaxed)
               << "queuedNow" << (writeSeq.load(std::memory_order_acquire) - readSeq.load(std::memory_order_acquire));
}

bool UdpWinRawReceiver::start(quint16 localPort, IUdpReceiveSink *sink)
{
    stop();
    if (!sink)
        return false;
    if (!winsockStartup()) {
        qWarning() << "UdpWinRawReceiver: WSAStartup failed";
        return false;
    }

    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    auto *impl = new Impl;
    impl->sink = sink;
    impl->localPort = localPort;
    impl->queue.resize(kQueueSize);

    if (!impl->createSocketAndBind(localPort) || !impl->startThreads()) {
        impl->stopThreads();
        if (impl->socket != INVALID_SOCKET) {
            closesocket(impl->socket);
            impl->socket = INVALID_SOCKET;
        }
        delete impl;
        winsockCleanup();
        return false;
    }

    impl->running.store(true, std::memory_order_release);
    impl->stopRequested.store(false, std::memory_order_release);

    m_impl = impl;
    qDebug() << "UDP WinRaw queued recv started port" << localPort << "socketBufBytes"
             << UdpRecvConfig::kWinRawRecvBufferBytes << "queueSlots" << kQueueSize;
    return true;
}

void UdpWinRawReceiver::drainKernelQueue()
{
    if (!m_impl || !m_impl->sink || m_impl->socket == INVALID_SOCKET)
        return;

    m_impl->stopThreads();
    m_impl->logStats("beforeFlushLocalPort");
    m_impl->sink->flushLocalPort(m_impl->localPort);
}

void UdpWinRawReceiver::stop()
{
    if (!m_impl)
        return;

    Impl *impl = m_impl;
    m_impl = nullptr;

    impl->stopThreads();
    impl->logStats("stop");
    if (impl->socket != INVALID_SOCKET) {
        closesocket(impl->socket);
        impl->socket = INVALID_SOCKET;
    }
    delete impl;
    winsockCleanup();
}

qint64 UdpWinRawReceiver::datagramsReceived() const
{
    return m_impl ? m_impl->datagrams.load(std::memory_order_relaxed) : 0;
}

qint64 UdpWinRawReceiver::bytesReceived() const
{
    return m_impl ? m_impl->totalBytes.load(std::memory_order_relaxed) : 0;
}

bool UdpWinRawReceiver::isRunning() const
{
    return m_impl && m_impl->running.load(std::memory_order_acquire);
}

#endif // Q_OS_WIN
