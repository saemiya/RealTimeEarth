#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#ifndef WINVER
#define WINVER 0x0600
#endif

#include "UdpSocket.h"
#include <QDebug>
#include <QHostAddress>
#include <QMutexLocker>
#include <cstring>
#include <new>

#ifdef Q_OS_WIN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    #pragma comment(lib, "ws2_32.lib")
#else
    #include <cerrno>
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <fcntl.h>
#endif

#ifdef Q_OS_WIN
struct UdpSocket::IocpRecvContext
{
    OVERLAPPED ov{};
    WSABUF buf{};
    sockaddr_in from{};
    int fromLen = sizeof(from);
    DWORD flags = 0;
    char data[2048];

    IocpRecvContext()
    {
        buf.buf = data;
        buf.len = sizeof(data);
    }
};

namespace
{
    bool ensureWinsockStarted()
    {
        static bool started = []() {
            WSADATA data{};
            const int ret = WSAStartup(MAKEWORD(2, 2), &data);
            if (ret != 0)
                qWarning() << "WSAStartup failed" << ret;
            return ret == 0;
        }();
        return started;
    }
}
#endif

#ifdef Q_OS_WIN
bool UdpSocket::postIocpRecv(IocpRecvContext *ctx)
{
    if (!ctx || m_nativeFd == 0 || m_stopRecv.load(std::memory_order_acquire))
        return false;
    std::memset(&ctx->ov, 0, sizeof(ctx->ov));
    ctx->fromLen = sizeof(ctx->from);
    ctx->flags = 0;
    ctx->buf.buf = ctx->data;
    ctx->buf.len = sizeof(ctx->data);

    DWORD bytes = 0;
    const int ret = WSARecvFrom(static_cast<SOCKET>(m_nativeFd), &ctx->buf, 1, &bytes, &ctx->flags,
                                reinterpret_cast<sockaddr *>(&ctx->from), &ctx->fromLen, &ctx->ov, nullptr);
    if (ret == 0)
        return true;
    const int err = WSAGetLastError();
    return err == WSA_IO_PENDING;
}

void UdpSocket::appendIocpPayloadToBatch(BatchBlock &batch, quint32 peerIpv4, quint16 peerPort, const char *data, int size)
{
    constexpr int kFrameHeaderBytes = 12;
    constexpr int kBatchBytes = 1024 * 1024;
    const quint16 payloadLen = static_cast<quint16>(qMin(size, 65535));
    const int frameLen = kFrameHeaderBytes + payloadLen;
    if (batch.used > 0 && batch.used + frameLen > kBatchBytes)
    {
        enqueueBatchBlock(std::move(batch));
        batch.data.resize(kBatchBytes);
        batch.used = 0;
    }
    if (batch.data.size() != kBatchBytes)
        batch.data.resize(kBatchBytes);
    if (frameLen <= kBatchBytes)
    {
        char *dst = batch.data.data() + batch.used;
        std::memcpy(dst + 0, &m_localPort, 2);
        std::memcpy(dst + 2, &peerIpv4, 4);
        std::memcpy(dst + 6, &peerPort, 2);
        std::memcpy(dst + 8, &payloadLen, 2);
        std::memcpy(dst + kFrameHeaderBytes, data, payloadLen);
        batch.used += frameLen;
    }
}

void UdpSocket::enqueueOrderedPacket(OrderedPacket &&packet)
{
    constexpr int kMaxOrderedQueue = 1048576;
    {
        QMutexLocker lock(&m_orderedMutex);
        if (m_orderedQueue.size() >= kMaxOrderedQueue)
        {
            m_orderedDrops.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        m_orderedQueue.enqueue(std::move(packet));
    }
    m_orderedSem.release();
}

void UdpSocket::orderedOutputLoop()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    constexpr int kBatchBytes = 1024 * 1024;
    BatchBlock batch;
    batch.data.resize(kBatchBytes);
    batch.used = 0;

    auto flushBatch = [&]() {
        if (batch.used > 0 && m_sink) {
            enqueueBatchBlock(std::move(batch));
            batch.data.resize(kBatchBytes);
            batch.used = 0;
        }
    };

    auto outputPacket = [&](const OrderedPacket &packet) {
        appendIocpPayloadToBatch(batch, packet.peerIpv4, packet.peerPort, packet.payload, packet.payloadSize);
    };

    auto seqStepFor = [](const OrderedPacket &p) -> quint64 {
        const int records = p.payloadSize / UdpRecvConfig::kDataRecordBytes;
        return records > 0 ? static_cast<quint64>(records) : 1ULL;
    };

    auto drainContinuous = [&]() {
        while (m_haveExpectedSeq && m_orderedMap.contains(m_expectedSeq))
        {
            OrderedPacket out = std::move(m_orderedMap.take(m_expectedSeq));
            outputPacket(out);
            m_expectedSeq += seqStepFor(out);
        }
    };

    while (!m_stopOrdered.load(std::memory_order_acquire) || m_orderedSem.available() > 0)
    {
        if (!m_orderedSem.tryAcquire(1, 10))
        {
            QMutexLocker lock(&m_orderedMutex);
            drainContinuous();
            continue;
        }

        OrderedPacket packet;
        {
            QMutexLocker lock(&m_orderedMutex);
            if (m_orderedQueue.isEmpty())
                continue;
            packet = std::move(m_orderedQueue.dequeue());
        }

        {
            QMutexLocker lock(&m_orderedMutex);
            if (!m_haveExpectedSeq)
            {
                m_haveExpectedSeq = true;
                m_expectedSeq = packet.seq;
            }
            // FPGA/网络可能重复发送同一包：已经输出过的旧序号直接丢弃，避免文件倒序/重复。
            if (packet.seq < m_expectedSeq)
                continue;
            if (m_orderedMap.contains(packet.seq))
                continue;
            if (m_orderedMap.size() >= UdpRecvConfig::kIocpReorderWindow)
            {
                QList<quint64> keys = m_orderedMap.keys();
                std::sort(keys.begin(), keys.end());
                for (quint64 key : keys)
                {
                    OrderedPacket out = std::move(m_orderedMap.take(key));
                    lock.unlock();
                    outputPacket(out);
                    lock.relock();
                }
                flushBatch();
                m_haveExpectedSeq = false;
                m_orderedMap.clear();
            }
            m_orderedMap.insert(packet.seq, std::move(packet));
            drainContinuous();
        }
    }

    {
        QMutexLocker lock(&m_orderedMutex);
        if (m_haveExpectedSeq)
            drainContinuous();
        QList<quint64> keys = m_orderedMap.keys();
        std::sort(keys.begin(), keys.end());
        for (quint64 key : keys)
        {
            if (!m_orderedMap.contains(key))
                continue;
            OrderedPacket out = std::move(m_orderedMap.take(key));
            lock.unlock();
            outputPacket(out);
            lock.relock();
        }
    }
    flushBatch();
}

void UdpSocket::iocpRecvLoop()              //此处接受UDP的原始数据帧，并将原始数据放入缓冲队列供写入内存线程使用
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    constexpr int kBatchBytes = 1024 * 1024;
    BatchBlock batch;
    batch.data.resize(kBatchBytes);
    batch.used = 0;

    auto flushBatch = [&]() {
        if (batch.used > 0 && m_sink) {
            enqueueBatchBlock(std::move(batch));
            batch.data.resize(kBatchBytes);
            batch.used = 0;
        }
    };

    HANDLE iocp = reinterpret_cast<HANDLE>(m_iocpHandle);
    constexpr ULONG kCompletionBatch = 256;
    OVERLAPPED_ENTRY entries[kCompletionBatch];
    while (!m_stopRecv.load(std::memory_order_acquire))
    {
        ULONG removed = 0;
        const BOOL ok = GetQueuedCompletionStatusEx(iocp, entries, kCompletionBatch, &removed, 100, FALSE);
        if (!ok || removed == 0)
        {
            flushBatch();
            continue;
        }

        for (ULONG i = 0; i < removed; ++i)
        {
            const DWORD bytes = entries[i].dwNumberOfBytesTransferred;
            OVERLAPPED *ov = entries[i].lpOverlapped;
            if (!ov)
                continue;
            IocpRecvContext *ctx = reinterpret_cast<IocpRecvContext *>(ov);
            if (bytes == 0)
            {
                if (!m_stopRecv.load(std::memory_order_acquire))
                    postIocpRecv(ctx);
                continue;
            }

            m_datagramsReceived.fetch_add(1, std::memory_order_relaxed);
            m_bytesReceived.fetch_add(bytes, std::memory_order_relaxed);

            if (ctx->from.sin_family == AF_INET && m_sink)
            {
                const quint32 peerIpv4 = ntohl(ctx->from.sin_addr.s_addr);
                const quint16 senderPort = ntohs(ctx->from.sin_port);
                if (UdpRecvConfig::kIocpReorderBySeq && bytes >= sizeof(quint64))
                {
                    OrderedPacket packet;
                    std::memcpy(&packet.seq, ctx->data + UdpRecvConfig::kFpgaPacketSeqOffset, sizeof(packet.seq));
                    packet.peerIpv4 = peerIpv4;
                    packet.peerPort = senderPort;
                    packet.payloadSize = static_cast<int>(qMin<DWORD>(bytes, UdpRecvConfig::kIocpRecvBufferBytes));
                    std::memcpy(packet.payload, ctx->data, packet.payloadSize);
                    enqueueOrderedPacket(std::move(packet));
                }
                else
                {
                    appendIocpPayloadToBatch(batch, peerIpv4, senderPort, ctx->data, static_cast<int>(bytes));
                }
            }
            else if (!m_sink && !m_dropDatagramsWithoutSink)
            {
                emit sigUdpData(QHostAddress(ctx->from.sin_addr.s_addr).toString(), ntohs(ctx->from.sin_port),
                                QByteArray(ctx->data, static_cast<int>(bytes)));
            }

            if (!m_stopRecv.load(std::memory_order_acquire))
                postIocpRecv(ctx);
        }
    }
    flushBatch();
}
#endif


UdpSocket::UdpSocket(QObject *parent)
    : QObject(parent), m_socket(new QUdpSocket(this))
{
}

UdpSocket::~UdpSocket()
{
    closeSocket();
}

void UdpSocket::setReceiveSink(IUdpReceiveSink *sink, quint16 localPort)
{
    m_sink = sink;
    m_localPort = localPort;
}

void UdpSocket::setDropDatagramsWithoutSink(bool drop)
{
    m_dropDatagramsWithoutSink = drop;
}

void UdpSocket::detachReceiveSink()
{
    m_dropDatagramsWithoutSink = true;
    m_sink = nullptr;
}

// ========================= 内核缓冲区设置 =========================
bool UdpSocket::tuneKernelBuffers()
{
#ifdef Q_OS_WIN
    SOCKET fd = m_nativeFd ? static_cast<SOCKET>(m_nativeFd) : static_cast<SOCKET>(m_socket->socketDescriptor());
    if (fd == INVALID_SOCKET)
        return false;
#else
    int fd = m_nativeFd >= 0 ? m_nativeFd : m_socket->socketDescriptor();
    if (fd < 0)
        return false;
#endif

    // 低延迟选项
    int one = 1;
    setsockopt(fd, IPPROTO_IP, IP_TOS, reinterpret_cast<const char*>(&one), sizeof(one));

    static const int kRecvTrySizes[] = {
        UdpRecvConfig::kKernelRecvBufferBytes,
        512 * 1024 * 1024,
        256 * 1024 * 1024,
        128 * 1024 * 1024,
        64 * 1024 * 1024,
    };

    int recvEffective = 0, recvRequested = 0;
    for (int sz : kRecvTrySizes)        //设置接收缓冲区，遍历预设的缓冲区大小知道系统允许
    {
        setsockopt(fd, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&sz), sizeof(sz));
        socklen_t optlen = sizeof(recvEffective);
        getsockopt(fd, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char*>(&recvEffective), &optlen);
        recvRequested = sz;
        if (recvEffective >= sz / 4)
            break;
    }

    int sendSize = kUdpKernelSendBufferBytes;   //设置发送缓冲区
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sendSize), sizeof(sendSize));
    socklen_t optlen = sizeof(sendSize);
    getsockopt(fd, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<char*>(&sendSize), &optlen);

    qDebug().noquote() << QString("UDP buffers - RCVBUF req:%1 eff:%2  SNDBUF:%3")
                              .arg(recvRequested).arg(recvEffective).arg(sendSize);

    if (recvEffective < 64 * 1024 * 1024)
        qWarning("UDP SO_RCVBUF low! Please raise OS limits.");
    return recvEffective > 0;
}

void UdpSocket::enqueueBatchBlock(BatchBlock &&block)
{
    if (block.used <= 0)
        return;
    constexpr int kMaxQueuedBlocks = 512;
    {
        QMutexLocker lock(&m_batchMutex);
        if (m_batchQueue.size() >= kMaxQueuedBlocks)
        {
            m_batchDrops.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (block.data.size() > block.used)
            block.data.resize(block.used);
        m_batchQueue.enqueue(std::move(block));
    }
    m_batchSem.release();
}

void UdpSocket::sinkConsumeLoop()
{
#ifdef Q_OS_WIN
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif
    while (!m_stopSink.load(std::memory_order_acquire) || m_batchSem.available() > 0)
    {
        if (!m_batchSem.tryAcquire(1, 10))
            continue;
        BatchBlock block;
        {
            QMutexLocker lock(&m_batchMutex);
            if (m_batchQueue.isEmpty())
                continue;
            block = std::move(m_batchQueue.dequeue());
        }
        if (block.used > 0 && m_sink)
            m_sink->ingestUdpBatch(block.data.constData(), block.used);
    }
}

// ========================= 原生接收线程（非阻塞轮询版） =========================
void UdpSocket::nativeRecvLoop()
{
#ifdef Q_OS_WIN
    // 将当前线程设置为“时间关键”优先级，确保在 Windows 下调度的最高实时性
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif

    // -------------------------- 常量与变量预分配 --------------------------
    constexpr int kFrameHeaderBytes = 12;   // 自定义帧头长度：本地端口(2) + 远端IP(4) + 远端端口(2) + 负载长度(2)
    constexpr int kBatchBytes = 1024 * 1024; // 批量缓冲区大小：1MB，减少下游处理次数

    char recvBuf[65536];  // 栈上预分配的接收缓冲区，用于临时存放 recvfrom 拿到的数据，避免动态分配

    // 初始化一个批量块，用于拼接多个数据报
    BatchBlock batch;
    batch.data.resize(kBatchBytes);  // 预分配 1MB 内存
    batch.used = 0;                  // 当前已用字节数

    /**
     * @brief Lambda：将当前批量缓冲区提交给下游（如果非空）。
     *        使用 std::move 交出数据所有权，避免拷贝。
     *        然后重新创建一个 1MB 的缓冲区供后续使用。
     */
    auto flushBatch = [&]() {
        if (batch.used > 0 && m_sink) {               // 有数据且下游处理器（sink）已设置
            enqueueBatchBlock(std::move(batch));       // 移动语义传递批量块（零拷贝）
            batch.data.resize(kBatchBytes);            // 重新分配 1MB 缓冲（注：可优化为复用）
            batch.used = 0;
        }
    };

#ifdef Q_OS_WIN
    // Windows 下获取原生 socket 句柄
    const SOCKET recvFd = static_cast<SOCKET>(m_nativeFd);
#else
    // Linux/Unix 下直接使用文件描述符
    const int recvFd = m_nativeFd;
#endif

    int emptyPolls = 0;  // 连续空轮询计数器，用于自适应睡眠

    // -------------------------- 主接收循环 --------------------------
    while (!m_stopRecv.load(std::memory_order_acquire))  // 原子变量检查退出标志（内存顺序保证可见性）
    {
        sockaddr_in sender;          // 用于接收发送方地址信息
        socklen_t senderLen = sizeof(sender);

        // 核心：调用原生 recvfrom 获取一个 UDP 数据报，直接写入栈缓冲区
        int n = recvfrom(recvFd, recvBuf, sizeof(recvBuf), 0,
                         reinterpret_cast<sockaddr*>(&sender), &senderLen);

        if (n <= 0)  // 没有数据或出错
        {
            // 即使本次没收到数据，也要先把已累积的批量块提交（避免数据积压太久）
            flushBatch();

            // 自适应空转策略：连续 64 次空转后主动让出 CPU 时间片
            if (++emptyPolls >= 64)
            {
#ifdef Q_OS_WIN
                Sleep(0);   // Windows 下立即让出当前时间片
#else
                QThread::yieldCurrentThread();  // Linux 下让出 CPU
#endif
                emptyPolls = 0;
            }
            continue;
        }
        emptyPolls = 0;  // 成功接收，重置空转计数

        // 更新全局统计（无锁原子操作，不影响热路径性能）
        m_datagramsReceived.fetch_add(1, std::memory_order_relaxed);
        m_bytesReceived.fetch_add(n, std::memory_order_relaxed);

        // 仅处理 IPv4 数据报（若为 IPv6 则直接丢弃）
        if (sender.sin_family != AF_INET)
            continue;

        // 将网络字节序的 IP 和端口转换为主机字节序
        quint32 peerIpv4 = ntohl(sender.sin_addr.s_addr);
        quint16 senderPort = ntohs(sender.sin_port);

        // -------------------------- 数据分发 --------------------------
        if (m_sink)  // 高性能管道模式：将数据封装后批量投递
        {
            // 实际负载长度（最大保护为 65535，但 UDP 理论上不会超过这个值）
            const quint16 payloadLen = static_cast<quint16>(qMin(n, 65535));
            // 本帧总长度 = 帧头(12) + 负载长度
            const int frameLen = kFrameHeaderBytes + payloadLen;

            // 如果当前批量块剩余空间不够，则先刷新（提交）已有数据
            if (batch.used > 0 && batch.used + frameLen > kBatchBytes)
                flushBatch();

            // 正常情况：帧长度 <= 批量缓冲区总大小（1MB），构造帧并追加
            if (frameLen <= kBatchBytes)
            {
                char *dst = batch.data.data() + batch.used;  // 定位到空闲位置

                // ---- 构建自定义帧头（12 字节） ----
                std::memcpy(dst + 0, &m_localPort, 2);       // 本端监听端口
                std::memcpy(dst + 2, &peerIpv4, 4);          // 对端 IPv4 地址
                std::memcpy(dst + 6, &senderPort, 2);        // 对端端口
                std::memcpy(dst + 8, &payloadLen, 2);        // 负载长度（2 字节）
                // ---- 拷贝原始 UDP 负载 ----
                std::memcpy(dst + kFrameHeaderBytes, recvBuf, payloadLen);

                batch.used += frameLen;  // 更新已用偏移
            }
            else
            {
                // 极端情况：单个帧超过 1MB（几乎不可能），直接作为单帧处理
                flushBatch();
                m_sink->ingestUdpDatagram(m_localPort, peerIpv4, senderPort, recvBuf, payloadLen);
            }
        }
        else if (m_dropDatagramsWithoutSink)
        {
            // 没有设置 sink 且要求丢弃数据，直接忽略本包
            continue;
        }
        else
        {
            // 无 sink 且不丢弃，走传统的 Qt 信号槽机制（性能较低，适用于调试或轻负载）
            emit sigUdpData(QHostAddress(sender.sin_addr.s_addr).toString(),
                            senderPort,
                            QByteArray(recvBuf, n));
        }
    }

    // 循环退出前，把残留的批量数据最后一次提交
    flushBatch();
}

// ========================= 绑定与启动 =========================
bool UdpSocket::bindPort(quint16 port)
{
    if (m_socket->state() == QAbstractSocket::BoundState)
        m_socket->close();

    m_localPort = port;

#ifdef Q_OS_WIN
    if (!ensureWinsockStarted())
        return false;

    SOCKET fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd == INVALID_SOCKET)
    {
        qWarning() << "UDP native socket create failed" << WSAGetLastError();
        return false;
    }
    m_nativeFd = static_cast<quintptr>(fd);

    tuneKernelBuffers();

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        qWarning() << "UDP native bind failed" << port << WSAGetLastError();
        closesocket(fd);
        m_nativeFd = -1;
        return false;
    }

    m_iocpHandle = reinterpret_cast<quintptr>(CreateIoCompletionPort(reinterpret_cast<HANDLE>(fd), nullptr, 0, UdpRecvConfig::kIocpCompletionConcurrency));
    if (!m_iocpHandle)
    {
        qWarning() << "UDP CreateIoCompletionPort failed" << GetLastError();
        closesocket(fd);
        m_nativeFd = 0;
        return false;
    }

    try {
        m_iocpContexts.reserve(UdpRecvConfig::kIocpOutstandingRecvs);
        for (int i = 0; i < UdpRecvConfig::kIocpOutstandingRecvs; ++i)
            m_iocpContexts.append(new IocpRecvContext());
    } catch (const std::bad_alloc &) {
        qWarning() << "UDP IOCP context alloc failed";
        CloseHandle(reinterpret_cast<HANDLE>(m_iocpHandle));
        m_iocpHandle = 0;
        closesocket(fd);
        m_nativeFd = 0;
        return false;
    }
#else
    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
    {
        qWarning() << "UDP native socket create failed" << errno;
        return false;
    }
    m_nativeFd = fd;

    tuneKernelBuffers();

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        qWarning() << "UDP native bind failed" << port << errno;
        ::close(fd);
        m_nativeFd = -1;
        return false;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1)
        flags = 0;
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif

    m_stopRecv.store(false, std::memory_order_release);
    m_stopSink.store(false, std::memory_order_release);
    m_stopOrdered.store(false, std::memory_order_release);
    m_sinkThread = std::thread(&UdpSocket::sinkConsumeLoop, this);
#ifdef Q_OS_WIN
    for (IocpRecvContext *ctx : m_iocpContexts)
        postIocpRecv(ctx);
    for (int i = 0; i < UdpRecvConfig::kIocpWorkerThreads; ++i)
        m_iocpThreads.append(new std::thread(&UdpSocket::iocpRecvLoop, this));
#else
    m_recvThread = std::thread(&UdpSocket::nativeRecvLoop, this);
#endif

    qDebug() << "UDP native bind success on port" << port;
    return true;
}

void UdpSocket::drainPendingDatagrams()
{
    // 原生线程已即时读取，这里无需操作
}

void UdpSocket::closeSocket()
{
    // 先关闭 socket 唤醒 select/recvfrom，再等待接收线程退出；否则停止时可能卡在 join。
    m_stopRecv.store(true, std::memory_order_release);

#ifdef Q_OS_WIN
    if (m_nativeFd != 0)
    {
        SOCKET fd = static_cast<SOCKET>(m_nativeFd);
        shutdown(fd, SD_BOTH);
        closesocket(fd);
        m_nativeFd = 0;
    }
    if (m_iocpHandle)
        for (int i = 0; i < m_iocpThreads.size(); ++i)
            PostQueuedCompletionStatus(reinterpret_cast<HANDLE>(m_iocpHandle), 0, 0, nullptr);
    for (std::thread *t : m_iocpThreads)
    {
        if (t && t->joinable())
            t->join();
        delete t;
    }
    m_iocpThreads.clear();
    m_stopOrdered.store(true, std::memory_order_release);
    m_orderedSem.release();
    if (m_orderedThread.joinable())
        m_orderedThread.join();

    if (m_iocpHandle)
    {
        CloseHandle(reinterpret_cast<HANDLE>(m_iocpHandle));
        m_iocpHandle = 0;
    }
    for (IocpRecvContext *ctx : m_iocpContexts)
        delete ctx;
    m_iocpContexts.clear();
#else
    if (m_nativeFd >= 0)
    {
        shutdown(m_nativeFd, SHUT_RDWR);
        ::close(m_nativeFd);
        m_nativeFd = -1;
    }
#endif

    if (m_recvThread.joinable())
        m_recvThread.join();

    m_stopSink.store(true, std::memory_order_release);
    m_batchSem.release();
    if (m_sinkThread.joinable())
        m_sinkThread.join();

    const qint64 orderedDrops = m_orderedDrops.load(std::memory_order_relaxed);
    if (orderedDrops > 0)
        qWarning() << "UDP ordered queue drops" << orderedDrops;
    const qint64 drops = m_batchDrops.load(std::memory_order_relaxed);
    if (drops > 0)
        qWarning() << "UDP internal batch queue drops" << drops;

    if (m_socket && m_socket->state() != QAbstractSocket::UnconnectedState)
    {
        m_socket->close();
        if (m_socket->state() != QAbstractSocket::UnconnectedState)
            m_socket->abort();
    }
    m_sink = nullptr;
}

// ========================= 发送接口 =========================
bool UdpSocket::writeDatagramWithBackpressure(const QByteArray &data,
                                              const QHostAddress &addr, quint16 port)
{
#ifdef Q_OS_WIN
    const bool hasNativeSocket = m_nativeFd != 0;
#else
    const bool hasNativeSocket = m_nativeFd >= 0;
#endif
    if (hasNativeSocket && addr.protocol() == QAbstractSocket::IPv4Protocol)
    {
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = htonl(addr.toIPv4Address());
        to.sin_port = htons(port);
#ifdef Q_OS_WIN
        const int sent = sendto(static_cast<SOCKET>(m_nativeFd), data.constData(), data.size(), 0,
                                reinterpret_cast<sockaddr *>(&to), sizeof(to));
#else
        const int sent = sendto(m_nativeFd, data.constData(), data.size(), 0,
                                reinterpret_cast<sockaddr *>(&to), sizeof(to));
#endif
        return sent == data.size();
    }

    if (!m_socket)
        return false;
    qint64 sent = m_socket->writeDatagram(data, addr, port);
    if (sent == data.size())
        return true;

    if (m_socket->error() != QAbstractSocket::TemporaryError &&
        m_socket->error() != QAbstractSocket::UnknownSocketError)
        return false;

    if (!m_socket->waitForBytesWritten(50))
        return false;

    sent = m_socket->writeDatagram(data, addr, port);
    return sent == data.size();
}

void UdpSocket::sendTo(QString ip, quint16 port, QByteArray data)
{
    QHostAddress addr(ip);
    if (!writeDatagramWithBackpressure(data, addr, port))
        qWarning() << "UDP sendTo failed" << ip << port << m_socket->errorString();
}

void UdpSocket::sendBroadcast(quint16 port, QByteArray data)
{
    if (!writeDatagramWithBackpressure(data, QHostAddress::Broadcast, port))
        qWarning() << "UDP broadcast failed" << port << m_socket->errorString();
}

void UdpSocket::joinMulticast(QString groupIp)
{
    if (m_socket)
    {
        m_socket->joinMulticastGroup(QHostAddress(groupIp));
        qDebug() << "Joined multicast group" << groupIp;
    }
}
