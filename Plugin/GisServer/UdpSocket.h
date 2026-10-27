#ifndef UDPSOCKET_H
#define UDPSOCKET_H

#include <QObject>
#include <QUdpSocket>
#include <QThread>
#include <QHostAddress>

/**
 * UDP Socket — 运行在子线程中
 *   自动设置 1MB 读写缓冲区，防止高吞吐丢包
 */
class UdpSocket : public QObject
{
    Q_OBJECT

public:
    explicit UdpSocket(QObject *parent = nullptr);
    ~UdpSocket();

    /** 在子线程中绑定端口并开始接收 */
    bool bind(quint16 port);
    /** 停止 */
    void close();
    /** 发送数据到指定地址 */
    void sendTo(const QString &ip, quint16 port, const QByteArray &data);
    /** 广播 */
    void sendBroadcast(quint16 port, const QByteArray &data);
    /** 加入组播组 */
    void joinMulticast(const QString &groupIp);

    quint16 localPort() const { return m_port; }

signals:
    void sigDataReceived(QString ip, quint16 port, QByteArray data);
    void sigError(QString error);

private slots:
    void onReadyRead();
    void onError(QAbstractSocket::SocketError err);

private:
    void configureSocket();

    QUdpSocket *m_socket = nullptr;
    QThread *m_thread = nullptr;
    quint16 m_port = 0;

    static constexpr int kSocketBufferSize = 1024 * 1024 * 10; // 10 MB
};

#endif // UDPSOCKET_H
