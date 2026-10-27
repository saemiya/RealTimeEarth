#ifndef SOCKETMANAGER_H
#define SOCKETMANAGER_H

#include <QObject>
#include <QMap>
#include <QThread>
#include <QString>
#include "iniconfig.h"
#include "SocketManager_global.h"
#include "TCPServer/TCPServer.h"
#include "TCPClient/tcpclient.h"
#include "UDPSocket/UdpSocket.h"
#include "IUdpReceiveSink.h"

class UdpPcapReceiver;  // 桩实现（无 pcap 依赖）
#include "udprawfilewriter.h"

//修改隐藏问题
//所有的连接建立后都运行在子线程中
//跨线成直接调用容崩溃问题
class SOCKETMANAGER_EXPORT SocketManager : public QObject
{
    Q_OBJECT

public:
    enum SocketChannel {
        TcpServerChannel = 0,
        TcpClientChannel = 1,
        UdpChannel = 2
    };
    Q_ENUM(SocketChannel)

    static SocketManager* instance();

    bool startTcpServer(quint16 port);

    void stopTcpServer(quint16 port);

    void sendTcpData(quint16 port, const QByteArray &data);

    void sendAllTcpData(const QByteArray &data);

    bool hasTcpServer(quint16 port);

    bool startTcpClient(const QString &ip, quint16 port);

    void sendTcpClientData(const QString &ip, quint16 port, const QByteArray &data);

    void stopTcpClient(const QString &ip, quint16 port);

    bool hasTcpClient(const QString &ip, quint16 port) const;

    /** 兼容旧接口：如外部不设置，SocketManager 默认使用内部 UdpRawFileWriter。 */
    void setRecvPayloadSink(IUdpReceiveSink *sink, QObject *sinkObject);
    void setUdpOutputDir(const QString &dir);

    /** 启动共享 UDP IO 线程。 */
    void primeUdpRecvThread();
    QThread *udpRecvThread() const { return m_udpRecvThread; }
    UdpRawFileWriter *udpRawFileWriter() const { return m_udpRawWriter; }



    bool startUdp(quint16 port);

    /** 启动 UDP 并将数据直接转发（不经过内存缓冲/文件写入）。
     *  与 startUdp 不同，此函数使用 Qt QUdpSocket，数据通过 sigUdpData 直接发出。 */
    bool startUdpDirect(quint16 port);

    void stopUdp(quint16 port);

    bool hasUdp(quint16 port) const;

    void sendUdpData(quint16 localPort, const QString &ip, quint16 port, const QByteArray &data);

    void sendUdpBroadcast(quint16 localPort, quint16 port, const QByteArray &data);

    void joinUdpMulticast(quint16 localPort, const QString &groupIp);

signals:
    void sigTcpServerData(quint16 port, QByteArray data);

    void sigTcpClientData(const QString &serverIp, quint16 serverPort, QByteArray data);

    void sigUdpData(quint16 localPort, QString ip, quint16 port, QByteArray data);

    void sigClientConnected(quint16 localOrServerPort, QString peerIp, quint16 peerPort);
    void sigClientDisconnected(quint16 localOrServerPort, QString peerIp, quint16 peerPort);
    /** 本地 UDP 监听端口已关闭（stopUdp 完成后发出），用于接收端立即刷盘收尾 */
    void sigUdpPortStopped(quint16 localPort);

    void sigSocketPayload(SocketManager::SocketChannel channel,
                          quint16 localPort,
                          QString peerHost,
                          quint16 peerPort,
                          QByteArray data);

private slots:
    void onUdpSocketDatagram(QString ip, quint16 senderPort, QByteArray data);

private:
    explicit SocketManager(QObject *parent = nullptr);
    ~SocketManager();
    SocketManager(const SocketManager&) = delete;
    SocketManager& operator=(const SocketManager&) = delete;

    struct TcpServerSlot {
        QThread *thread = nullptr;
        TcpServer *server = nullptr;
    };
    struct TcpClientSlot {
        QThread *thread = nullptr;
        TcpClient *client = nullptr;
        QString serverIp;
        quint16 serverPort = 0;
    };
    struct UdpSlot {
        UdpSocket *socket = nullptr;
        UdpPcapReceiver *pcap = nullptr;
    };

    void ensureUdpRecvThread();
    void ensureUdpRawWriter();
    IUdpReceiveSink *activeUdpSink() const;
    QObject *activeUdpSinkObject() const;

    static quint32 tcpClientKey(const QString &ip, quint16 port);

    static SocketManager* m_instance;

    QMap<quint16, TcpServerSlot> m_tcpServers;
    QMap<quint32, TcpClientSlot> m_tcpClients;
    QMap<quint16, UdpSlot> m_udpSockets;

    QThread *m_udpRecvThread = nullptr;
    QObject *m_udpRecvLoopHost = nullptr;
    IUdpReceiveSink *m_udpSink = nullptr;
    QObject *m_udpSinkObject = nullptr;
    UdpRawFileWriter *m_udpRawWriter = nullptr;
    QString m_udpOutputDir;
};

Q_DECLARE_METATYPE(SocketManager::SocketChannel)

#endif // SOCKETMANAGER_H
