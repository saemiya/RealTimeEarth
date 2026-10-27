#ifndef TCPSERVER_H
#define TCPSERVER_H

#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QMap>

/**
 * TCP 服务器 — 运行在子线程中
 *   自动设置 10MB 读写缓冲区，防止高吞吐时丢包
 */
class TcpServer : public QObject
{
    Q_OBJECT

public:
    explicit TcpServer(QObject *parent = nullptr);
    ~TcpServer();

    /** 在子线程中启动监听 */
    bool start(quint16 port);
    /** 停止监听 */
    void stop();
    /** 向所有已连接客户端广播数据 */
    void broadcast(const QByteArray &data);
    /** 向指定客户端发送数据 */
    void sendTo(QTcpSocket *client, const QByteArray &data);
    /** 客户端数量 */
    int clientCount() const;

signals:
    void sigDataReceived(QTcpSocket *client, QByteArray data);
    void sigClientConnected(QTcpSocket *client);
    void sigClientDisconnected(QTcpSocket *client);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void onError(QAbstractSocket::SocketError err);

private:
    void configureSocket(QTcpSocket *socket);

    QTcpServer *m_server = nullptr;
    QThread *m_thread = nullptr;
    QMap<QTcpSocket *, bool> m_clients;
    quint16 m_port = 0;

    static constexpr int kSocketBufferSize = 1024 * 1024 * 10; // 10 MB
};

#endif // TCPSERVER_H
