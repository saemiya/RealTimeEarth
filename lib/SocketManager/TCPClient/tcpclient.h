#ifndef TCPCLIENT_H
#define TCPCLIENT_H

#include <QObject>
#include <QTcpSocket>
#include <QTimer>
//#pragma execution_character_set("utf-8")
class TcpClient : public QObject
{
    Q_OBJECT
public:
    explicit TcpClient(QObject *parent = nullptr);
    ~TcpClient();

    void connectToServer(QString ip, quint16 port);
    void disconnectFromServer();

    void sendData(const QByteArray &data);

signals:
    void sigConnected(QString ip, quint16 port);
    void sigDisconnected(QString ip, quint16 port);
    void sigDataReceived(QByteArray data);

private slots:
    void slotConnected();
    void slotDisconnected();
    void slotReadyRead();
    void slotReconnect();

private:
    QTcpSocket *m_socket;
    QTimer *m_reconnectTimer;

    QString m_ip;
    quint16 m_port = 0;
    bool m_allowReconnect = true;
};

#endif // TCPCLIENT_H
