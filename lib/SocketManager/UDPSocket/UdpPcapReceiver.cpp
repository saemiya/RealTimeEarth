#include "UdpPcapReceiver.h"
#include "udprecvconfig.h"

#include <QDebug>
#include <QHostAddress>
#include <QMutexLocker>
#include <algorithm>
#include <cstring>

#ifdef Q_OS_WIN
#include <winsock2.h>
#include <windows.h>
#endif
#include <pcap.h>

namespace
{
constexpr int kFrameHeaderBytes = 12;
constexpr int kBatchBytes = 1024 * 1024;
constexpr int kMaxQueuedBlocks = 512;
constexpr int kPcapBufferBytes = 1024 * 1024 * 1024;

quint16 readBe16(const unsigned char *p)
{
    return static_cast<quint16>((quint16(p[0]) << 8) | quint16(p[1]));
}

quint32 readBe32(const unsigned char *p)
{
    return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]);
}
}

UdpPcapReceiver::UdpPcapReceiver(QObject *parent)
    : QObject(parent)
{
}

UdpPcapReceiver::~UdpPcapReceiver()
{
    closeSocket();
}

void UdpPcapReceiver::setReceiveSink(IUdpReceiveSink *sink, quint16 localPort)
{
    m_sink = sink;
    m_localPort = localPort;
}

/**
 * @brief 查找可用的网络捕获设备（网卡）
 * @param errorMessage 输出错误信息
 * @return 设备名称，空字符串表示未找到
 *
 * 功能：遍历系统中所有Npcap设备，查找与配置IP匹配的网卡   （主要函数，代替应用层bind，直接抓取网卡数据）
 */
QString UdpPcapReceiver::findCaptureDevice(QString *errorMessage) const
{
    char errbuf[PCAP_ERRBUF_SIZE] = {};
    pcap_if_t *devices = nullptr;
    if (pcap_findalldevs(&devices, errbuf) != 0)
    {
        if (errorMessage)
            *errorMessage = QString::fromLocal8Bit(errbuf);
        return QString();
    }

        QString selected;      // 选中的设备名
        QString fallback;      // 备选设备（暂不使用）
        QString selectedIp;    // 选中设备的IP
        QString fallbackIp;    // 备选设备IP(暂不使用)
        int deviceIndex = 0;
     // 遍历所有设备，查找匹配的IP地址
    for (pcap_if_t *dev = devices; dev; dev = dev->next, ++deviceIndex)
    {
        const QString devName = dev->name ? QString::fromLocal8Bit(dev->name) : QString();
        const QString desc = dev->description ? QString::fromLocal8Bit(dev->description) : QString();
        qDebug() << "Npcap device begin" << deviceIndex << devName << desc;

        bool hasIpv4 = false;
        for (pcap_addr_t *addr = dev->addresses; addr; addr = addr->next)
        {
            if (!addr->addr)
                continue;

            if (addr->addr->sa_family == AF_INET)           //查找所有AF_INET的所有网段
            {
                hasIpv4 = true;
                const sockaddr_in *sin = reinterpret_cast<const sockaddr_in *>(addr->addr);
                const quint32 ip = ntohl(sin->sin_addr.s_addr);     //获取当前网卡Ip
                const QString ipText = QHostAddress(ip).toString();
                QString maskText;
                if (addr->netmask && addr->netmask->sa_family == AF_INET)
                {
                    const sockaddr_in *mask = reinterpret_cast<const sockaddr_in *>(addr->netmask);
                    maskText = QHostAddress(ntohl(mask->sin_addr.s_addr)).toString();
                }
                qDebug() << "Npcap device IPv4" << deviceIndex << devName << ipText << "mask" << maskText;
                QString IPString = IniConfig::instance().readValue("SocketConfig", "UDPStartIP").trimmed(); //在Config配置文件中配置网卡Ip地址，一定要与网卡地址一致，否则接受不到有效数据
                QHostAddress configAddr(IPString);
                if (configAddr.protocol() == QAbstractSocket::IPv4Protocol)     //判断协议族
                {
                    const quint32 configIp = configAddr.toIPv4Address();
                    if (ip == configIp)
                    {
                        selected = devName;
                        selectedIp = ipText;
                    }
                }
            }
            else
            {
                qDebug() << "Npcap device addr family" << deviceIndex << devName << addr->addr->sa_family;
            }
        }

        if (!hasIpv4)
            qDebug() << "Npcap device no IPv4" << deviceIndex << devName << desc;
        qDebug() << "Npcap device end" << deviceIndex << devName;
    }

    if (selected.isEmpty())
    {
        selected = fallback;
        selectedIp = fallbackIp;
    }
    if (!selected.isEmpty())
        qDebug() << "Npcap selected device" << selected << selectedIp;      //日志打印信息，所选设备与监控地址

    pcap_freealldevs(devices);      // 释放设备链表内存
    if (selected.isEmpty() && errorMessage)
        *errorMessage = QStringLiteral("no suitable Npcap device found");
    return selected;
}

/**
 * @brief 绑定网口后设置UDP端口过滤器
 * @param deviceName 网络设备名称（如 "\Device\NPF_{GUID}"）
 * @param port 要捕获的UDP端口号
 * @param errorMessage 输出错误信息
 * @return 成功返回true，失败返回false
 * 功能：初始化pcap句柄，设置捕获参数，编译并应用BPF过滤器
 * 最终只捕获指定端口的UDP数据包
 */
bool UdpPcapReceiver::openCapture(const QString &deviceName, quint16 port, QString *errorMessage)
{
    // ========== 1. 创建pcap句柄 ==========
        char errbuf[PCAP_ERRBUF_SIZE] = {};  // 初始化错误缓冲区为0
        m_handle = pcap_create(deviceName.toLocal8Bit().constData(), errbuf); // pcap_create() 创建一个用于捕获数据包的句柄
        if (!m_handle)
        {
            // 创建失败，返回错误信息
            if (errorMessage)
                *errorMessage = QString::fromLocal8Bit(errbuf);
            return false;
        }

        // ========== 2. 设置捕获参数 ==========
        pcap_set_snaplen(m_handle, 65535);// 设置每包的最大截取大小，项目当前大小约1400b

        // 2.2 设置混杂模式（promiscuous mode）
        // 1 = 开启混杂模式：捕获所有经过网卡的数据包（包括非本机MAC地址的包）
        // 0 = 关闭混杂模式：只捕获发往本机的数据包
        pcap_set_promisc(m_handle, 1);

        // 2.3 设置读取超时时间（单位：毫秒）
        // 10ms：当没有数据包时，pcap_next_ex() 最多等待10ms后返回0
        // 较小的值可以提高响应速度，但会增加CPU使用率
        pcap_set_timeout(m_handle, 10);

        // 2.4 设置内核缓冲区大小（单位：字节）
        // kPcapBufferBytes = 1GB（1073741824字节）
        // 巨大的缓冲区可以应对突发流量，防止在高负载时丢包
        pcap_set_buffer_size(m_handle, kPcapBufferBytes);

    #ifdef Q_OS_WIN
        // 2.5 Windows平台特定设置：最小拷贝大小
        // kBatchBytes = 1MB
        // 设置内核态到用户态的数据拷贝阈值
        // 当内核缓冲区数据达到此大小时，才会触发一次拷贝，即每到达1MB才会从网卡中复制一份数据到此程序中
        pcap_setmintocopy(m_handle, kBatchBytes);
    #endif
        // ========== 3. 激活pcap会话 ==========
        // pcap_activate() 激活pcap句柄，使其真正开始工作
        // 返回值：
        //   0: 激活成功
        //   >0: 激活成功但有警告（如不支持混杂模式）
        //   <0: 激活失败（错误）
        const int activateRet = pcap_activate(m_handle);

        // 处理警告情况（激活成功但有警告）
        if (activateRet > 0)
            qWarning() << "Npcap activate warning" << activateRet
                       << QString::fromLocal8Bit(pcap_geterr(m_handle));

        // 处理错误情况
        if (activateRet < 0)
        {
            if (errorMessage)
                *errorMessage = QString::fromLocal8Bit(pcap_geterr(m_handle));
            pcap_close(m_handle);   // 关闭句柄，释放资源
            m_handle = nullptr;
            return false;
        }
        // ========== 4. 编译BPF过滤器 ==========
        // BPF (Berkeley Packet Filter) 是一种在内核层面进行数据包过滤的技术
        // 它可以大大减少从内核拷贝到用户态的数据量，提高性能
        bpf_program filter{};  // BPF过滤器结构体
        // 构造过滤器表达式：只捕获UDP协议且端口匹配的数据包
        // 示例：expr = "udp and port 8080"    相当于在wireShark中输入 udp.dstport == 8080            此处相当于在UDP中进行bind绑定端口的操作
        const QByteArray expr = QByteArray("udp and port ") + QByteArray::number(port);
        // pcap_compile() 将过滤表达式编译成BPF伪代码
        // 参数1: pcap句柄
        // 参数2: 输出过滤器结构体
        // 参数3: 过滤器表达式字符串
        // 参数4: 优化标志（1表示优化）
        // 参数5: 网络掩码（PCAP_NETMASK_UNKNOWN表示未知）
        if (pcap_compile(m_handle, &filter, expr.constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
        {
            // 编译失败
            if (errorMessage)
                *errorMessage = QString::fromLocal8Bit(pcap_geterr(m_handle));
            pcap_close(m_handle);
            m_handle = nullptr;
            return false;
        }

        // ========== 5. 应用BPF过滤器 ==========
        // pcap_setfilter() 将编译好的过滤器应用到pcap会话
        // 此后只有匹配过滤器的数据包才会被返回
        if (pcap_setfilter(m_handle, &filter) < 0)
        {
            // 应用过滤器失败
            if (errorMessage)
                *errorMessage = QString::fromLocal8Bit(pcap_geterr(m_handle));
            pcap_freecode(&filter);  // 释放过滤器占用的内存
            pcap_close(m_handle);
            m_handle = nullptr;
            return false;
        }
        // ========== 6. 清理并输出调试信息 ==========
        // 释放过滤器内存（已经应用到pcap句柄，可以释放了）
        pcap_freecode(&filter);

        // 输出成功信息，包括：
        // - 过滤器表达式
        // - 数据链路层类型（数值）
        // - 数据链路层类型名称（如EN10MB表示以太网）
        qDebug() << "Npcap filter installed" << expr
                 << "datalink" << pcap_datalink(m_handle)
                 << pcap_datalink_val_to_name(pcap_datalink(m_handle));

        // 成功返回
        return true;
}

bool UdpPcapReceiver::bindPort(quint16 port)
{
    m_localPort = port;
    QString error;

    const QString deviceName = findCaptureDevice(&error);// 1. 查找设备
    if (deviceName.isEmpty())
    {
        qWarning() << "Npcap device select failed" << error;
        return false;
    }
    if (!openCapture(deviceName, port, &error))// 2. 打开捕获
    {
        qWarning() << "Npcap open failed" << error;
        return false;
    }

    m_stopCapture.store(false, std::memory_order_release);      //设置原子操作
    m_stopSink.store(false, std::memory_order_release);
    m_sinkThread = std::thread(&UdpPcapReceiver::sinkConsumeLoop, this);        // 3. 启动消费线程（数据处理）
    m_captureThread = std::thread(&UdpPcapReceiver::captureLoop, this);         // 4. 启动捕获线程（数据抓包)
    qDebug() << "Npcap UDP capture started on" << deviceName << "port" << port;
    return true;
}

void UdpPcapReceiver::closeSocket()
{
    m_stopCapture.store(true, std::memory_order_release);
    if (m_handle)
        pcap_breakloop(m_handle);
    if (m_captureThread.joinable())
        m_captureThread.join();
    if (m_handle)
    {
        pcap_stat stat{};
        if (pcap_stats(m_handle, &stat) == 0)
            qWarning() << "Npcap stats recv" << stat.ps_recv << "drop" << stat.ps_drop << "ifdrop" << stat.ps_ifdrop;
        pcap_close(m_handle);
        m_handle = nullptr;
    }

    m_stopSink.store(true, std::memory_order_release);
    m_batchSem.release();
    if (m_sinkThread.joinable())
        m_sinkThread.join();

    const qint64 drops = m_batchDrops.load(std::memory_order_relaxed);
    if (drops > 0)
        qWarning() << "Npcap internal batch queue drops" << drops;
}

void UdpPcapReceiver::enqueueBatchBlock(BatchBlock &&block)
{
    if (block.used <= 0)
        return;
    if (block.data.size() > block.used)
        block.data.resize(block.used);
    {
        QMutexLocker lock(&m_batchMutex);
        if (m_batchQueue.size() >= kMaxQueuedBlocks)
        {
            m_batchDrops.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        m_batchQueue.enqueue(std::move(block));
    }
    m_batchSem.release();
}
///  将UDP数据打包成固定格式（12字节头 + 负载）追加到1MB批量缓冲区  缓冲区满时自动提交到队列
void UdpPcapReceiver::appendPayloadToBatch(BatchBlock &batch, quint32 peerIpv4, quint16 peerPort, const char *data, int size)
{
    if (!data || size <= 0)
        return;
    // 限制最大负载长度（UDP理论最大65535字节）
   const quint16 payloadLen = static_cast<quint16>(size < 65535 ? size : 65535);
     // 单条帧总长度 = 固定头(12字节) + 负载长度
    const int frameLen = kFrameHeaderBytes + payloadLen;
    //检查批量缓冲区空间
    if (batch.used > 0 && batch.used + frameLen > kBatchBytes)
    {
        // 提交当前批量块到队列
        enqueueBatchBlock(std::move(batch));
        // 重新初始化批量缓冲区
        batch.data.resize(kBatchBytes);
        batch.used = 0;
    }
     //确保批量缓冲区有足够容量
    if (batch.data.size() != kBatchBytes)
        batch.data.resize(kBatchBytes);
    // 打包并追加数据   计算写入位置（当前已用字节偏移）
    char *dst = batch.data.data() + batch.used;
    std::memcpy(dst + 0, &m_localPort, 2);  //本地监听端口
    std::memcpy(dst + 2, &peerIpv4, 4);     //源IP地址
    std::memcpy(dst + 6, &peerPort, 2);     //源端口
    std::memcpy(dst + 8, &payloadLen, 2);   //负载长度
    std::memcpy(dst + kFrameHeaderBytes, data, payloadLen); // 写入UDP负载数据
    batch.used += frameLen;     //更新批量缓冲区已用大小
}

/**
 * @brief 从原始网络数据包中提取UDP负载数据
 * @param packet 原始数据包指针（从pcap_next_ex获取）
 * @param caplen 捕获的数据包长度
 * @param srcIpv4  源IP地址（主机字节序）
 * @param srcPort  源端口
 * @param dstPort  目标端口
 * @param payload  UDP负载数据指针
 * @param payloadLen [输出] UDP负载长度
 * @return 成功返回true，失败返回false
 *
 * 支持的链路层类型：
 * - DLT_EN10MB  : 以太网
 * - DLT_NULL    : BSD环回接口
 * - DLT_LOOP    : OpenBSD环回接口
 * - DLT_RAW     : 原始IP包
 * - DLT_IPV4    : IPv4原始包
 */
bool UdpPcapReceiver::extractUdpPayload(const unsigned char *packet, unsigned int caplen,
                                        quint32 *srcIpv4, quint16 *srcPort, quint16 *dstPort,
                                        const char **payload, int *payloadLen) const
{
    // ========== 1. 参数校验 ==========
    // 至少需要20字节（最小IP头大小）
    if (!packet || caplen < 20)
        return false;

    // ========== 2. 确定数据链路层偏移量 ==========
    // 不同链路层类型，二层头部大小不同
    int l2 = 0;  // 二层头部偏移量（跳过以太网头等）
    const int datalink = m_handle ? pcap_datalink(m_handle) : DLT_EN10MB;

    // 情况1：以太网（最常见，如普通网卡）
    if (datalink == DLT_EN10MB)
    {
        // 以太网头最小14字节
        if (caplen < 14 + 20)
            return false;
        l2 = 14;  // 标准以太网头长度

        // 读取以太网类型字段（偏移12，2字节）
        quint16 etherType = readBe16(packet + 12);

        // 处理VLAN标签（802.1Q）和QinQ（双层VLAN）
        // 0x8100 = VLAN标签，0x88A8 = QinQ（运营商VLAN）
        if (etherType == 0x8100 || etherType == 0x88A8)
        {
            if (caplen < 18 + 20)  // VLAN头额外4字节
                return false;
            etherType = readBe16(packet + 16);  // 真正的以太网类型在VLAN标签后
            l2 = 18;  // 有VLAN标签时，头部变为18字节
        }

        // 0x0800 = IPv4协议，不是IPv4则忽略
        if (etherType != 0x0800)
            return false;
    }
    // 情况2：BSD环回接口（DLT_NULL）
    else if (datalink == DLT_NULL)
    {
        // 环回接口有4字节头
        if (caplen < 4 + 20)
            return false;
        l2 = 4;
    }
#ifdef DLT_LOOP
    // 情况3：OpenBSD环回接口
    else if (datalink == DLT_LOOP)
    {
        if (caplen < 4 + 20)
            return false;
        l2 = 4;
    }
#endif
#ifdef DLT_RAW
    // 情况4：原始IP包（无链路层头）
    else if (datalink == DLT_RAW)
    {
        l2 = 0;  // 直接从IP头开始
    }
#endif
#ifdef DLT_IPV4
    // 情况5：IPv4原始包
    else if (datalink == DLT_IPV4)
    {
        l2 = 0;  // 直接从IP头开始
    }
#endif
    else
    {
        // 不支持的数据链路层类型
        return false;
    }

    // ========== 3. 解析IP头 ==========
    const unsigned char *ip = packet + l2;      // IP头起始位置
    const int remain = static_cast<int>(caplen) - l2;  // IP头之后剩余长度

    if (remain < 20)  // IP头最小20字节
        return false;

    const int version = ip[0] >> 4;             // IP版本（高4位）
    const int ihl = (ip[0] & 0x0F) * 4;         // IP头长度（低4位 × 4）

    // 验证：必须是IPv4，IP头长度至少20字节，剩余数据足够
    if (version != 4 || ihl < 20 || remain < ihl + 8)
        return false;

    // ip[9] = 协议类型，17 = UDP协议
    if (ip[9] != 17)
        return false;  // 不是UDP包，忽略

    // 读取IP包总长度
    const quint16 totalLen = readBe16(ip + 2);
    if (totalLen < ihl + 8 || remain < totalLen)
        return false;

    // ========== 4. 解析UDP头 ==========
    const unsigned char *udp = ip + ihl;        // UDP头起始位置
    const quint16 udpLen = readBe16(udp + 4);   // UDP包总长度（包含UDP头）

    if (udpLen < 8 || ihl + udpLen > totalLen)  // UDP头最小8字节
        return false;

    // ========== 5. 提取数据并输出 ==========
    // 源IP：IP头偏移12，4字节
    if (srcIpv4)
        *srcIpv4 = readBe32(ip + 12);

    // 源端口：UDP头偏移0，2字节
    if (srcPort)
        *srcPort = readBe16(udp + 0);

    // 目标端口：UDP头偏移2，2字节
    if (dstPort)
        *dstPort = readBe16(udp + 2);

    // UDP负载：UDP头偏移8，长度 = UDP总长度 - 8
    if (payload)
        *payload = reinterpret_cast<const char *>(udp + 8);
    if (payloadLen)
        *payloadLen = udpLen - 8;

    return true;
}

QString UdpPcapReceiver::getIPtoIntValue(const QString IP) const
{
    QHostAddress addr(IP);
    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
        quint32 ipv4 = addr.toIPv4Address();
        // 转换为十六进制字符串，8位十六进制数
        return QString("%1").arg(ipv4, 8, 16, QLatin1Char('0')).toUpper();
    }
    return QString();
}
/** 抛弃原有封装Windows UDP，改为使用NPCAP，wireshark同款物理层抓包插件抓包
    此处为UDP数据处理的第一层
*/
void UdpPcapReceiver::captureLoop()
{
#ifdef Q_OS_WIN
    //限制线程为最高优先级
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
    BatchBlock batch;       //批量块 (1MB)
    batch.data.resize(kBatchBytes);
    batch.used = 0;

    auto flushBatch = [&]() {   //将当前批量块提交到队列并重置提交后重新分配1MB缓冲区供后续使用
        if (batch.used > 0)
        {
            enqueueBatchBlock(std::move(batch));
            batch.data.resize(kBatchBytes);
            batch.used = 0;
        }
    };

    while (!m_stopCapture.load(std::memory_order_acquire))
    {
        pcap_pkthdr *header = nullptr;  // pcap数据包头（包含时间戳、长度等）
        const unsigned char *packet = nullptr;   // 原始数据包指针
        const int ret = pcap_next_ex(m_handle, &header, &packet); //此处取包原始数据
        if (ret == 0)
            continue;
        if (ret < 0)
            break;

        quint32 srcIp = 0;
        quint16 srcPort = 0;
        quint16 dstPort = 0;
        const char *payload = nullptr;
        int payloadLen = 0;
        // 从原始以太网帧中解析出IP头、UDP头，UDP数据
        if (!extractUdpPayload(packet, header->caplen, &srcIp, &srcPort, &dstPort, &payload, &payloadLen))
            continue;
        // 只处理目标端口匹配且有负载的包
        if (dstPort != m_localPort || payloadLen <= 0)
            continue;

        const qint64 packetNo = m_datagramsReceived.fetch_add(1, std::memory_order_relaxed) + 1;
        const qint64 totalBytes = m_bytesReceived.fetch_add(payloadLen, std::memory_order_relaxed) + payloadLen;
        if (packetNo == 1 || (packetNo % 100000) == 0)
             // 每10万包打印一次日志（或第一包）
            qWarning() << "Npcap UDP payload received port" << m_localPort
                       << "packets" << packetNo << "bytes" << totalBytes
                       << "src" << QHostAddress(srcIp).toString() << srcPort
                       << "payloadLen" << payloadLen;
        // ========== 追加到批量块 ==========
        // 将当前UDP数据打包成固定格式（12字节头+负载）追加到batch中
        // 如果batch剩余空间不足，会自动调用flushBatch提交旧块
        appendPayloadToBatch(batch, srcIp, srcPort, payload, payloadLen);
    }
    flushBatch();
}
IniConfig &UdpPcapReceiver::iniConfig() const
{
    return IniConfig::instance();
}

QString UdpPcapReceiver::readIniValue(const QString &groupName, const QString &keyName,
                                    const QString &defaultValue) const
{
    return iniConfig().readValue(groupName, keyName, defaultValue);
}

void UdpPcapReceiver::sinkConsumeLoop()
{
#ifdef Q_OS_WIN
    // 设置线程为次高优先级（确保及时处理数据）
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif

    // 循环条件：未停止 或 队列中还有数据待处理
    while (!m_stopSink.load(std::memory_order_acquire) || m_batchSem.available() > 0)
    {
        // 等待信号量（最多10ms），没有数据则继续检查停止标志
        if (!m_batchSem.tryAcquire(1, 10))
            continue;

        BatchBlock block;
        {
            // 加锁保护，从队列取出一个数据块
            QMutexLocker lock(&m_batchMutex);
            if (m_batchQueue.isEmpty())
                continue;
            block = std::move(m_batchQueue.dequeue());
        }

        // 有数据且回调接口有效，则交给上层处理
        if (block.used > 0 && m_sink)
            m_sink->ingestUdpBatch(block.data.constData(), block.used); //写入文件
    }
}
