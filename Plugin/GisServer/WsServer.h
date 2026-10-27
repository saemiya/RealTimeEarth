#ifndef WSSERVER_H
#define WSSERVER_H

#include <QObject>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QSet>

class WsServer : public QObject
{
    Q_OBJECT
public:
    explicit WsServer(quint16 port, QObject *parent = nullptr);
    void broadcast(const QByteArray &data);
    int clientCount() const { return m_clients.size(); }

    /// 设置 OMM 目录数据（客户端连接时自动推送）
    void setCatalogData(const QByteArray &data) { m_catalogData = data; }

signals:
    /** 收到前端发来的 JSON 消息 */
    void messageReceived(const QJsonObject &msg);

private slots:
    void onNewConnection();
    void onTextMessage(const QString &msg);
    void onDisconnected();

private:
    QWebSocketServer *m_server;
    QSet<QWebSocket *> m_clients;
    QByteArray m_catalogData;
};

#endif // WSSERVER_H
