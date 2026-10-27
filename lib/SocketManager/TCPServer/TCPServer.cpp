#include "TCPServer.h"
#include <QHostAddress>
#include <QDebug>
TcpServer::TcpServer(QObject *parent)
    : QObject(parent)
    , m_server(new QTcpServer(this))
{
    connect(m_server, &QTcpServer::newConnection,
            this, &TcpServer::slotNewConnection);
}

TcpServer::~TcpServer()
{
    stopServer();
}

bool TcpServer::startServer(quint16 port)
{
    if (m_server->isListening())
        m_server->close();

    const bool ok = m_server->listen(QHostAddress::Any, port);
    if (ok)
        qDebug() << "TCP服务端已启动:" << port;
    else
        qDebug() << "TCP Server Start failed:" << m_server->errorString();
    return ok;
}

void TcpServer::stopServer()
{
    m_server->close();

    const QList<QTcpSocket*> pending = m_clients;
    m_clients.clear();
    for (QTcpSocket *client : pending) {
        client->disconnect(this);
        client->deleteLater();
    }
}

void TcpServer::slotNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *client = m_server->nextPendingConnection();

        m_clients.append(client);

        connect(client, &QTcpSocket::readyRead,
                this, &TcpServer::slotReadyRead);

        connect(client, &QTcpSocket::disconnected,
                this, &TcpServer::slotDisconnected);

        emit sigClientConnected(client->peerAddress().toString(),
                                client->peerPort());

        qDebug() << "Client Connected:"
                 << client->peerAddress().toString()
                 << client->peerPort();
    }
}

void TcpServer::slotReadyRead()
{
    QTcpSocket *client = qobject_cast<QTcpSocket*>(sender());
    if (!client)
        return;

    QByteArray data = client->readAll();

    emit sigDataReceived(client, data);

    if (data.size() <= 256)
        qDebug() << "Recv:" << data.toHex();
    else
        qDebug() << "Recv bytes:" << data.size();
}

void TcpServer::slotDisconnected()
{
    QTcpSocket *client = qobject_cast<QTcpSocket*>(sender());
    if (!client)
        return;

    m_clients.removeAll(client);

    emit sigClientDisconnected(client->peerAddress().toString(),client->peerPort());

    qDebug() << "Client Disconnected";

    client->deleteLater();
}

void TcpServer::sendToAll(const QByteArray &data)
{
    for (QTcpSocket *client : m_clients) {
        if (client->state() == QAbstractSocket::ConnectedState)
            client->write(data);
    }
}

void TcpServer::sendToClient(QTcpSocket *client, const QByteArray &data)
{
    if (!client)
        return;
    if (client->state() == QAbstractSocket::ConnectedState)
        client->write(data);
}
