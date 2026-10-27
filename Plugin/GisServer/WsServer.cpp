#include "wsserver.h"
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>

WsServer::WsServer(quint16 port, QObject *parent)
    : QObject(parent)
{
    m_server = new QWebSocketServer("CesiumServer",
                                    QWebSocketServer::NonSecureMode, this);
    connect(m_server, &QWebSocketServer::newConnection,
            this, &WsServer::onNewConnection);
    if (m_server->listen(QHostAddress::Any, port))
        qDebug() << "[WS] WebSocket server started ws://localhost:" << port;
    else
        qCritical() << "[WS] WebSocket start failed:" << m_server->errorString();
}

void WsServer::broadcast(const QByteArray &data)
{
    qDebug() << "[WS] broadcast bytes:" << data.size() << "clients:" << m_clients.size();
    for (QWebSocket *ws : m_clients)
    {
        ws->sendTextMessage(data);
    }
}

void WsServer::onNewConnection()
{
    QWebSocket *ws = m_server->nextPendingConnection();
    if (!ws)
        return;
    m_clients.insert(ws);
    qDebug() << "[WS] client connected, total:" << m_clients.size();
    connect(ws, &QWebSocket::textMessageReceived,
            this, &WsServer::onTextMessage);
    connect(ws, &QWebSocket::disconnected,
            this, &WsServer::onDisconnected);

    // Do not auto-push the full OMM catalog on connect. It can freeze the WebEngine UI; users can load OMM manually or fetch KeepTrack realtime data.
}

void WsServer::onTextMessage(const QString &msg)
{
    qDebug() << "[WS] message:" << msg.left(200);
    QJsonDocument doc = QJsonDocument::fromJson(msg.toUtf8());
    if (doc.isObject())
        emit messageReceived(doc.object());
}

void WsServer::onDisconnected()
{
    QWebSocket *ws = qobject_cast<QWebSocket *>(sender());
    if (ws)
    {
        m_clients.remove(ws);
        qDebug() << "[WS] client disconnected, remaining:" << m_clients.size();
        ws->deleteLater();
    }
}

