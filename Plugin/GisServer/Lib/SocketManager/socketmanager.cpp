#include "socketmanager.h"
#include <QCoreApplication>
#include <QDebug>
#include <QEventLoop>
#include <QTcpSocket>
#include <atomic>

// ── UdpPcapReceiver 桩实现（无 pcap 依赖）──
// 原 UdpPcapReceiver 依赖 pcap.h，此处提供空壳以满足链接
class UdpPcapReceiver : public QObject {
    Q_OBJECT
public:
    explicit UdpPcapReceiver(QObject *parent = nullptr) : QObject(parent) {}
    void setReceiveSink(IUdpReceiveSink *, quint16) {}
    bool bindPort(quint16) { return false; }
    void closeSocket() {}
    qint64 datagramsReceived() const { return 0; }
    qint64 bytesReceived() const { return 0; }
};


/** @brief 该单例用于管理本项目中所有的网络连接
            TCP仍然使用Qt架构，UDP使用Pcap物理层网卡抓包
UDP开启流程
startUdp(port) ->  创建udpPcapReceiver(由此类进行绑定网卡与端口操作)
*/

namespace {

void moveObjectToAppThread(QObject *obj)
{
    if (!obj)
        return;
    QThread *appThread = QCoreApplication::instance()->thread();
    if (obj->thread() == appThread)
        return;
    QMetaObject::invokeMethod(obj, [obj, appThread]() {
        obj->moveToThread(appThread);
    }, Qt::BlockingQueuedConnection);
}

} // namespace

SocketManager* SocketManager::m_instance = nullptr;

SocketManager* SocketManager::instance()
{
    if (!m_instance) {
        QObject *app = QCoreApplication::instance();
        m_instance = new SocketManager(app);
    }
    return m_instance;
}

quint32 SocketManager::tcpClientKey(const QString &ip, quint16 port)
{
    return qHash(QStringLiteral("%1:%2").arg(ip).arg(port));
}


SocketManager::SocketManager(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<SocketManager::SocketChannel>("SocketChannel");
    qRegisterMetaType<SocketManager::SocketChannel>();
}

SocketManager::~SocketManager()
{
    const QList<quint16> serverPorts = m_tcpServers.keys();
    for (quint16 port : serverPorts)
        stopTcpServer(port);

    const QList<TcpClientSlot> clientSlots = m_tcpClients.values();
    m_tcpClients.clear();
    for (const TcpClientSlot &slot : clientSlots) {
        if (!slot.client || !slot.thread)
            continue;
        TcpClient *client = slot.client;
        QThread *thread = slot.thread;
        QMetaObject::invokeMethod(client, [client]() {
            client->disconnectFromServer();
        }, Qt::BlockingQueuedConnection);
        moveObjectToAppThread(client);
        thread->quit();
        thread->wait();
        delete client;
        delete thread;
    }

    const QList<quint16> udpPorts = m_udpSockets.keys();
    for (quint16 port : udpPorts)
        stopUdp(port);
}

bool SocketManager::startTcpServer(quint16 port)
{
    if (m_tcpServers.contains(port)) {
        qDebug() << "TCPServer already exist:" << port;
        return false;
    }

    QThread *thread = new QThread();
    TcpServer *server = new TcpServer();
    server->moveToThread(thread);

    connect(server, &TcpServer::sigDataReceived,
            this, [this, port](QTcpSocket *client, QByteArray data) {
        const QString peerHost = client->peerAddress().toString();
        const quint16 peerPort = client->peerPort();
        emit sigTcpServerData(port, data);
        emit sigSocketPayload(TcpServerChannel, port, peerHost, peerPort, data);
    }, Qt::QueuedConnection);

    connect(server, &TcpServer::sigClientConnected,
            this, [this, port](QString ip, quint16 clientPort) {
        emit sigClientConnected(port, ip, clientPort);
    }, Qt::QueuedConnection);

    connect(server, &TcpServer::sigClientDisconnected,
            this, [this, port](QString ip, quint16 clientPort) {
        emit sigClientDisconnected(port, ip, clientPort);
    }, Qt::QueuedConnection);

    thread->start();

    bool ok = false;
    QMetaObject::invokeMethod(server, [server, port, &ok]() {
        ok = server->startServer(port);
    }, Qt::BlockingQueuedConnection);

    if (!ok) {
        QMetaObject::invokeMethod(server, [server]() {
            server->stopServer();
        }, Qt::BlockingQueuedConnection);
        moveObjectToAppThread(server);
        thread->quit();
        thread->wait();
        delete server;
        delete thread;
        return false;
    }

    TcpServerSlot slot;
    slot.thread = thread;
    slot.server = server;
    m_tcpServers.insert(port, slot);

    qDebug() << "启动TCP服务器(工作线程):" << port;

    return true;
}

void SocketManager::stopTcpServer(quint16 port)
{
    if (!m_tcpServers.contains(port))
        return;

    TcpServerSlot slot = m_tcpServers.take(port);
    TcpServer *server = slot.server;
    QThread *thread = slot.thread;

    if (server && thread) {
        QMetaObject::invokeMethod(server, [server]() {
            server->stopServer();
        }, Qt::BlockingQueuedConnection);
        moveObjectToAppThread(server);
        thread->quit();
        thread->wait();
        delete server;
        delete thread;
    }

    qDebug() << "TCP停止服务:" << port;
}

void SocketManager::sendTcpData(quint16 port, const QByteArray &data)
{
    if (!m_tcpServers.contains(port))
        return;
    TcpServer *server = m_tcpServers.value(port).server;
    if (!server)
        return;
    QMetaObject::invokeMethod(server, [server, data]() {
        server->sendToAll(data);
    }, Qt::QueuedConnection);
}

void SocketManager::sendAllTcpData(const QByteArray &data)
{
    for (const TcpServerSlot &slot : m_tcpServers) {
        if (!slot.server)
            continue;
        TcpServer *server = slot.server;
        QMetaObject::invokeMethod(server, [server, data]() {
            server->sendToAll(data);
        }, Qt::QueuedConnection);
    }
}

bool SocketManager::hasTcpServer(quint16 port)
{
    return m_tcpServers.contains(port);
}

bool SocketManager::startTcpClient(const QString &ip, quint16 port)
{
    const quint32 key = tcpClientKey(ip, port);
    if (m_tcpClients.contains(key))
        return false;

    QThread *thread = new QThread();
    TcpClient *client = new TcpClient();
    client->moveToThread(thread);

    connect(client, &TcpClient::sigDataReceived,
            this, [this, ip, port](QByteArray data) {
        emit sigTcpClientData(ip, port, data);
        emit sigSocketPayload(TcpClientChannel, port, ip, port, data);
    }, Qt::QueuedConnection);

    connect(client, &TcpClient::sigConnected,
            this, [this, ip, port](QString, quint16) {
        emit sigClientConnected(port, ip, port);
    }, Qt::QueuedConnection);

    connect(client, &TcpClient::sigDisconnected,
            this, [this, ip, port](QString, quint16) {
        emit sigClientDisconnected(port, ip, port);
    }, Qt::QueuedConnection);

    thread->start();

    QMetaObject::invokeMethod(client, [client, ip, port]() {
        client->connectToServer(ip, port);
    }, Qt::QueuedConnection);

    TcpClientSlot slot;
    slot.thread = thread;
    slot.client = client;
    slot.serverIp = ip;
    slot.serverPort = port;
    m_tcpClients.insert(key, slot);

    return true;
}

void SocketManager::sendTcpClientData(const QString &ip, quint16 port, const QByteArray &data)
{
    const quint32 key = tcpClientKey(ip, port);
    if (!m_tcpClients.contains(key))
        return;
    TcpClient *client = m_tcpClients.value(key).client;
    if (!client)
        return;
    QMetaObject::invokeMethod(client, [client, data]() {
        client->sendData(data);
    }, Qt::QueuedConnection);
}

void SocketManager::stopTcpClient(const QString &ip, quint16 port)
{
    const quint32 key = tcpClientKey(ip, port);
    if (!m_tcpClients.contains(key))
        return;

    TcpClientSlot slot = m_tcpClients.take(key);
    TcpClient *client = slot.client;
    QThread *thread = slot.thread;

    if (client && thread) {
        QMetaObject::invokeMethod(client, [client]() {
            client->disconnectFromServer();
        }, Qt::BlockingQueuedConnection);
        moveObjectToAppThread(client);
        thread->quit();
        thread->wait();
        delete client;
        delete thread;
    }
}

bool SocketManager::hasTcpClient(const QString &ip, quint16 port) const
{
    return m_tcpClients.contains(tcpClientKey(ip, port));
}

void SocketManager::setRecvPayloadSink(IUdpReceiveSink *sink, QObject *sinkObject)
{
    m_udpSink = sink;
    m_udpSinkObject = sinkObject;

    IUdpReceiveSink *const useSink = activeUdpSink();
    for (auto it = m_udpSockets.constBegin(); it != m_udpSockets.constEnd(); ++it) {
        UdpSocket *udp = it.value().socket;
        if (!udp)
            continue;
        const quint16 port = it.key();
        QMetaObject::invokeMethod(udp, [udp, useSink, port]() {
            udp->setReceiveSink(useSink, port);
        }, Qt::QueuedConnection);
    }
}

void SocketManager::setUdpOutputDir(const QString &dir)
{
    m_udpOutputDir = dir;
    ensureUdpRawWriter();
    if (m_udpRawWriter)
        m_udpRawWriter->setOutputDir(dir);
}

IUdpReceiveSink *SocketManager::activeUdpSink() const
{
    return m_udpSink ? m_udpSink : static_cast<IUdpReceiveSink *>(m_udpRawWriter);
}

QObject *SocketManager::activeUdpSinkObject() const
{
    return m_udpSinkObject ? m_udpSinkObject : static_cast<QObject *>(m_udpRawWriter);
}

/**
  * @brief 函数作用 确保UDP接收和读取线程成功建立*/
void SocketManager::ensureUdpRecvThread()
{
    primeUdpRecvThread();           //初始化UDP接收线程
    ensureUdpRawWriter();           //初始化UDP读取线程
}
/**
 * @brief UDP原始数据写入器初始化
 *
 * 功能：创建UDP原始数据文件写入器对象，用于将接收到的UDP数据包保存到文件
 */
void SocketManager::ensureUdpRawWriter()
{
    // 检查UDP原始数据写入器是否已经存在
    // 如果已存在，则直接返回，避免重复创建
    if (m_udpRawWriter)
        return;
    // 创建UDP原始文件写入器对象
    m_udpRawWriter = new UdpRawFileWriter(this);
    // 检查UDP输出目录是否为空
    // 如果用户已经设置了输出目录（例如通过setUdpOutputDir方法）
    // 则将输出目录设置给UDP原始文件写入器
    if (!m_udpOutputDir.isEmpty())
        m_udpRawWriter->setOutputDir(m_udpOutputDir);
}

/**
 * @brief SocketManager::primeUdpRecvThread
 * 初始化UDP接收线程
 *
 * @brief 功能：创建并启动一个专门用于UDP数据接收的高优先级线程
 * 该线程会运行一个事件循环，用于处理UDP数据接收事件
 */
void SocketManager::primeUdpRecvThread()
{
    // 如果UDP接收线程已经存在，则直接返回，避免重复创建
    if (m_udpRecvThread)
        return;

    // 创建新的QThread对象，用于处理UDP数据接收
    m_udpRecvThread = new QThread();
    // 设置线程对象名称，便于调试和识别
    m_udpRecvThread->setObjectName(QStringLiteral("UdpRecvShared"));

    // 创建一个空的QObject对象，作为事件循环的载体
    // 这个对象将被移动到新线程中，用于驱动事件循环
    m_udpRecvLoopHost = new QObject();
    // 将事件循环宿主对象移动到UDP接收线程
    // moveToThread后，该对象的所有槽函数都将在新线程中执行
    m_udpRecvLoopHost->moveToThread(m_udpRecvThread);

    // 连接线程的started信号到事件循环的执行
    // 当线程启动时，会触发这个lambda表达式，启动事件循环
    QObject::connect(m_udpRecvThread, &QThread::started, m_udpRecvLoopHost, []() {
        // 创建局部事件循环对象
        QEventLoop loop;
        // 执行事件循环，使线程保持运行状态
        // 这样可以持续接收和处理UDP数据包
        loop.exec();
    }, Qt::DirectConnection);  // 使用直接连接，确保在发射信号的线程（新线程）中立即执行

    // 启动线程，并设置优先级为TimeCriticalPriority（最高优先级）
    // TimeCriticalPriority 确保UDP数据接收能够及时处理，避免丢包
    m_udpRecvThread->start(QThread::TimeCriticalPriority);
}

bool SocketManager::startUdp(quint16 port)
{
    if (m_udpSockets.contains(port))
        return false;

    ensureUdpRecvThread();

    IUdpReceiveSink *const sinkPtr = activeUdpSink();

    UdpPcapReceiver *pcap = new UdpPcapReceiver();
    pcap->moveToThread(m_udpRecvThread);

    bool ok = false;
    QMetaObject::invokeMethod(pcap, [pcap, port, sinkPtr, &ok]() {
        pcap->setReceiveSink(sinkPtr, port);
        ok = pcap->bindPort(port);
        if (!ok)
            pcap->setReceiveSink(nullptr, 0);
    }, Qt::BlockingQueuedConnection);

    if (ok) {
        qDebug() << "startUdp: Npcap receiver active on port" << port;
    }

    if (!ok) {
        moveObjectToAppThread(pcap);
        delete pcap;
        return false;
    }

    UdpSlot slot;
    slot.pcap = pcap;
    m_udpSockets.insert(port, slot);
    return true;
}

bool SocketManager::startUdpDirect(quint16 port)
{
    if (m_udpSockets.contains(port))
        return false;

    UdpSocket *udp = new UdpSocket();
    // 不设置 receiveSink → 数据通过 sigUdpData 直接发出（不经 UdpRawFileWriter）
    udp->setDropDatagramsWithoutSink(false);

    bool ok = udp->bindPort(port);
    if (!ok) {
        qWarning() << "startUdpDirect: bind failed on port" << port;
        delete udp;
        return false;
    }

    // 连接信号：UdpSocket::sigUdpData → SocketManager::onUdpSocketDatagram → SocketManager::sigUdpData
    connect(udp, &UdpSocket::sigUdpData, this, &SocketManager::onUdpSocketDatagram);

    UdpSlot slot;
    slot.socket = udp;
    m_udpSockets.insert(port, slot);

    qDebug() << "startUdpDirect: Qt socket active on port" << port << "(direct forward)";
    return true;
}

void SocketManager::stopUdp(quint16 port)
{
    if (!m_udpSockets.contains(port))
        return;

    UdpSlot slot = m_udpSockets.take(port);
    UdpSocket *udp = slot.socket;
    UdpPcapReceiver *pcap = slot.pcap;

    if (udp)
        disconnect(udp, nullptr, this, nullptr);
    if (pcap)
        disconnect(pcap, nullptr, this, nullptr);


    QObject *const sinkObject = activeUdpSinkObject();

    if (pcap) {
        pcap->closeSocket();
        qWarning() << "UDP pcap recv on port" << port << "datagrams"
                   << pcap->datagramsReceived() << "bytes" << pcap->bytesReceived();
    } else if (udp) {
        udp->closeSocket();
        qWarning() << "UDP socket recv on port" << port << "datagrams"
                   << udp->datagramsReceived() << "bytes" << udp->bytesReceived();
    }

    if (auto *rawWriter = qobject_cast<UdpRawFileWriter *>(sinkObject)) {
        rawWriter->prepareStopLocalPort(port);
        rawWriter->requestFlushPortAndWait(port);
    } else if (sinkObject) {
        QMetaObject::invokeMethod(sinkObject, "prepareStopLocalPort", Qt::QueuedConnection, Q_ARG(quint16, port));
        QMetaObject::invokeMethod(sinkObject, "requestFlushPortAndWait", Qt::QueuedConnection, Q_ARG(quint16, port));
    }

    emit sigUdpPortStopped(port);

    if (!m_udpRecvThread)
        return;

    if (udp) {
        udp->detachReceiveSink();
        moveObjectToAppThread(udp);
        delete udp;
        udp = nullptr;
    }
    if (pcap) {
        pcap->setReceiveSink(nullptr, 0);
        moveObjectToAppThread(pcap);
        delete pcap;
        pcap = nullptr;
    }

    if (m_udpSockets.isEmpty() && m_udpRecvThread) {
        m_udpRecvThread->quit();
        m_udpRecvThread->wait(5000);
        delete m_udpRecvLoopHost;
        m_udpRecvLoopHost = nullptr;
        delete m_udpRecvThread;
        m_udpRecvThread = nullptr;
    }
}

bool SocketManager::hasUdp(quint16 port) const
{
    return m_udpSockets.contains(port);
}

void SocketManager::sendUdpData(quint16 localPort, const QString &ip, quint16 port, const QByteArray &data)
{
    if (!m_udpSockets.contains(localPort))
        return;
    UdpSocket *udp = m_udpSockets.value(localPort).socket;
    if (!udp)
        return;
    QMetaObject::invokeMethod(udp, [udp, ip, port, data]() {
        udp->sendTo(ip, port, data);
    }, Qt::QueuedConnection);
}

void SocketManager::sendUdpBroadcast(quint16 localPort, quint16 port, const QByteArray &data)
{
    if (!m_udpSockets.contains(localPort))
        return;
    UdpSocket *udp = m_udpSockets.value(localPort).socket;
    if (!udp)
        return;
    QMetaObject::invokeMethod(udp, [udp, port, data]() {
        udp->sendBroadcast(port, data);
    }, Qt::QueuedConnection);
}

void SocketManager::onUdpSocketDatagram(QString ip, quint16 senderPort, QByteArray data)
{
    if (data.isEmpty() || m_udpSink)
        return;

    auto *udp = qobject_cast<UdpSocket *>(sender());
    if (!udp)
        return;

    quint16 port = 0;
    for (auto it = m_udpSockets.constBegin(); it != m_udpSockets.constEnd(); ++it) {
        if (it.value().socket == udp) {
            port = it.key();
            break;
        }
    }
    if (!port)
        return;

    emit sigUdpData(port, ip, senderPort, data);
    emit sigSocketPayload(UdpChannel, port, ip, senderPort, data);
}

void SocketManager::joinUdpMulticast(quint16 localPort, const QString &groupIp)
{
    if (!m_udpSockets.contains(localPort))
        return;
    UdpSocket *udp = m_udpSockets.value(localPort).socket;
    if (!udp)
        return;
    QMetaObject::invokeMethod(udp, [udp, groupIp]() {
        udp->joinMulticast(groupIp);
    }, Qt::QueuedConnection);
}
