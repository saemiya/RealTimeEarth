#include "SocketManagerNew.h"
#include <QDebug>

SocketManager *SocketManager::m_instance = nullptr;

SocketManager::SocketManager(QObject *parent) : QObject(parent)
{
}

SocketManager::~SocketManager()
{
    for (auto *s : m_tcpServers)
    {
        s->stop();
        delete s;
    }
    for (auto *s : m_udpSockets)
    {
        s->close();
        delete s;
    }
}

SocketManager *SocketManager::instance()
{
    if (!m_instance)
        m_instance = new SocketManager();
    return m_instance;
}

// ═══════════════════════════════════════════
//  TCP 服务器
// ═══════════════════════════════════════════

bool SocketManager::startTcpServer(quint16 port)
{
    if (m_tcpServers.contains(port))
        return false;

    auto *server = new TcpServer(this);
    connect(server, &TcpServer::sigDataReceived, this, [this, port](QTcpSocket *, QByteArray data)
            { emit sigTcpDataReceived(port, data); });
    connect(server, &TcpServer::sigClientConnected, this, [this, port]()
            { emit sigTcpClientConnected(port); });
    connect(server, &TcpServer::sigClientDisconnected, this, [this, port]()
            { emit sigTcpClientDisconnected(port); });

    if (!server->start(port))
    {
        delete server;
        return false;
    }
    m_tcpServers.insert(port, server);
    return true;
}

void SocketManager::stopTcpServer(quint16 port)
{
    if (auto *s = m_tcpServers.take(port))
    {
        s->stop();
        delete s;
    }
}

void SocketManager::sendTcpData(quint16 port, const QByteArray &data)
{
    if (auto *s = m_tcpServers.value(port))
        s->broadcast(data);
}

void SocketManager::broadcastTcp(quint16 port, const QByteArray &data)
{
    sendTcpData(port, data);
}

bool SocketManager::hasTcpServer(quint16 port) const
{
    return m_tcpServers.contains(port);
}

// ═══════════════════════════════════════════
//  UDP
// ═══════════════════════════════════════════

bool SocketManager::startUdp(quint16 port)
{
    if (m_udpSockets.contains(port))
        return false;

    auto *udp = new UdpSocket(); // 无 parent，才能 moveToThread
    connect(udp, &UdpSocket::sigDataReceived, this, [this, port](QString ip, quint16 senderPort, QByteArray data)
            { emit sigUdpDataReceived(port, ip, senderPort, data); });
    connect(udp, &UdpSocket::sigError, this, [](QString err)
            { qWarning() << "[SocketManager] UDP 错误:" << err; });

    if (!udp->bind(port))
    {
        delete udp;
        return false;
    }
    m_udpSockets.insert(port, udp);
    return true;
}

void SocketManager::stopUdp(quint16 port)
{
    if (auto *s = m_udpSockets.take(port))
    {
        s->close();
        delete s;
    }
}

void SocketManager::sendUdpData(quint16 localPort, const QString &ip, quint16 port, const QByteArray &data)
{
    if (auto *s = m_udpSockets.value(localPort))
        s->sendTo(ip, port, data);
}

void SocketManager::sendUdpBroadcast(quint16 localPort, quint16 port, const QByteArray &data)
{
    if (auto *s = m_udpSockets.value(localPort))
        s->sendBroadcast(port, data);
}

void SocketManager::joinUdpMulticast(quint16 localPort, const QString &groupIp)
{
    if (auto *s = m_udpSockets.value(localPort))
        s->joinMulticast(groupIp);
}

bool SocketManager::hasUdp(quint16 port) const
{
    return m_udpSockets.contains(port);
}

bool SocketManager::isUdpPaused(quint16 port) const
{
    return m_pausedUdpPorts.contains(port);
}

void SocketManager::pauseUdp(quint16 port)
{
    m_pausedUdpPorts.insert(port);
    qDebug() << "[SocketManager] UDP 端口" << port << "已暂停接收";
}

void SocketManager::resumeUdp(quint16 port)
{
    m_pausedUdpPorts.remove(port);
    qDebug() << "[SocketManager] UDP 端口" << port << "已恢复接收";
}
