#ifndef TCPSERVER_H
#define TCPSERVER_H


#include <QObject>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QList>
//#pragma execution_character_set("utf-8")
class TcpServer : public QObject
{
    Q_OBJECT
public:
    explicit TcpServer(QObject *parent = nullptr);
    ~TcpServer();

    bool startServer(quint16 port);
    void stopServer();

    void sendToAll(const QByteArray &data);

    void sendToClient(QTcpSocket *client, const QByteArray &data);

signals:
    void sigDataReceived(QTcpSocket *client, QByteArray data);

    void sigClientConnected(QString ip, quint16 port);
    void sigClientDisconnected(QString ip, quint16 port);

private slots:
    void slotNewConnection();
    void slotReadyRead();
    void slotDisconnected();

private:
    QTcpServer *m_server;
    QList<QTcpSocket*> m_clients;
};

#endif // TCPSERVER_H
