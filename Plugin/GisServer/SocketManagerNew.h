#ifndef SOCKETMANAGER_H
#define SOCKETMANAGER_H

#include <QObject>
#include <QMap>
#include <QSet>
#include "TcpServer.h"
#include "UdpSocket.h"

///因Lib库中需要使用网卡抓捕数据，暂时新增新SocketManager

/**
 * SocketManager — 单例管理所有 TCP/UDP 连接
 *
 *   TCP 服务器：每个端口一个 TcpServer 实例，运行在子线程
 *   UDP Socket：每个端口一个 UdpSocket 实例，运行在子线程
 *   所有连接统一设置 1MB 缓冲区
 */
class SocketManager : public QObject
{
    Q_OBJECT

public:
    static SocketManager *instance();

    // ── TCP 服务器 ──
    bool startTcpServer(quint16 port);
    void stopTcpServer(quint16 port);
    void sendTcpData(quint16 port, const QByteArray &data);
    void broadcastTcp(quint16 port, const QByteArray &data);

    // ── UDP ──
    bool startUdp(quint16 port);
    void stopUdp(quint16 port);
    void sendUdpData(quint16 localPort, const QString &ip, quint16 port, const QByteArray &data);
    void sendUdpBroadcast(quint16 localPort, quint16 port, const QByteArray &data);
    void joinUdpMulticast(quint16 localPort, const QString &groupIp);

    // ── 状态查询 ──
    bool hasTcpServer(quint16 port) const;
    bool hasUdp(quint16 port) const;
    bool isUdpPaused(quint16 port) const;

    /// 暂停/恢复 UDP 接收（回放时暂停，防止数据错乱）
    void pauseUdp(quint16 port);
    void resumeUdp(quint16 port);

signals:
    /** TCP 客户端数据 */
    void sigTcpDataReceived(quint16 serverPort, QByteArray data);
    /** UDP 数据 */
    void sigUdpDataReceived(quint16 localPort, QString ip, quint16 port, QByteArray data);
    /** 客户端连接/断开 */
    void sigTcpClientConnected(quint16 serverPort);
    void sigTcpClientDisconnected(quint16 serverPort);

private:
    explicit SocketManager(QObject *parent = nullptr);
    ~SocketManager();
    SocketManager(const SocketManager &) = delete;
    SocketManager &operator=(const SocketManager &) = delete;

    static SocketManager *m_instance;

    QMap<quint16, TcpServer *> m_tcpServers;
    QMap<quint16, UdpSocket *> m_udpSockets;
    QSet<quint16> m_pausedUdpPorts;
};

#endif // SOCKETMANAGER_H
