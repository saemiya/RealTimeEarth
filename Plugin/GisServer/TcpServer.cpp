#include "TcpServer.h"
#include <QDebug>

TcpServer::TcpServer(QObject *parent) : QObject(parent)
{
}

TcpServer::~TcpServer()
{
    stop();
}

bool TcpServer::start(quint16 port)
{
    if (m_thread)
        return false;

    m_port = port;
    m_thread = new QThread();
    m_server = new QTcpServer();
    m_server->moveToThread(m_thread);

    connect(m_server, &QTcpServer::newConnection, this, &TcpServer::onNewConnection);

    // 先启动线程（否则 BlockingQueuedConnection 死锁）
    m_thread->start();

    // 在子线程中启动监听
    bool ok = false;
    QMetaObject::invokeMethod(m_server, [this, &ok]()
                              { ok = m_server->listen(QHostAddress::Any, m_port); }, Qt::BlockingQueuedConnection);

    if (ok)
    {
        qDebug() << "[TcpServer] 监听端口:" << m_port << "缓冲区:" << kSocketBufferSize / 1024 * 10 << "KB";
    }
    else
    {
        qWarning() << "[TcpServer] 启动失败! 端口:" << m_port << m_server->errorString();
        delete m_server;
        m_server = nullptr;
        delete m_thread;
        m_thread = nullptr;
    }
    return ok;
}

void TcpServer::stop()
{
    if (m_server)
    {
        QMetaObject::invokeMethod(m_server, [this]()
                                  {
            for (auto client : m_clients.keys()) {
                client->disconnectFromHost();
            }
            m_server->close(); }, Qt::BlockingQueuedConnection);
    }
    if (m_thread)
    {
        m_thread->quit();
        m_thread->wait(3000);
        delete m_thread;
        m_thread = nullptr;
    }
    delete m_server;
    m_server = nullptr;
}

void TcpServer::broadcast(const QByteArray &data)
{
    QMetaObject::invokeMethod(m_server, [this, data]()
                              {
        for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
            it.key()->write(data);
        } }, Qt::QueuedConnection);
}

void TcpServer::sendTo(QTcpSocket *client, const QByteArray &data)
{
    QMetaObject::invokeMethod(m_server, [client, data]()
                              {
        if (client && client->state() == QAbstractSocket::ConnectedState)
            client->write(data); }, Qt::QueuedConnection);
}

int TcpServer::clientCount() const
{
    return m_clients.size();
}

void TcpServer::onNewConnection()
{
    while (m_server->hasPendingConnections())
    {
        QTcpSocket *client = m_server->nextPendingConnection();
        if (!client)
            continue;
        configureSocket(client);
        m_clients.insert(client, true);

        connect(client, &QTcpSocket::readyRead, this, &TcpServer::onReadyRead);
        connect(client, &QTcpSocket::disconnected, this, &TcpServer::onDisconnected);
        connect(client, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this, &TcpServer::onError);

        qDebug() << "[TcpServer] 客户端连接:" << client->peerAddress().toString() << "总数:" << m_clients.size();
        emit sigClientConnected(client);
    }
}

void TcpServer::onReadyRead()
{
    auto *client = qobject_cast<QTcpSocket *>(sender());
    if (!client)
        return;
    QByteArray data = client->readAll();
    emit sigDataReceived(client, data);
}

void TcpServer::onDisconnected()
{
    auto *client = qobject_cast<QTcpSocket *>(sender());
    if (!client)
        return;
    m_clients.remove(client);
    qDebug() << "[TcpServer] 客户端断开:" << client->peerAddress().toString() << "剩余:" << m_clients.size();
    emit sigClientDisconnected(client);
    client->deleteLater();
}

void TcpServer::onError(QAbstractSocket::SocketError err)
{
    Q_UNUSED(err)
    auto *client = qobject_cast<QTcpSocket *>(sender());
    if (!client)
        return;
    qWarning() << "[TcpServer] Socket 错误:" << client->errorString();
}

void TcpServer::configureSocket(QTcpSocket *socket)
{
    socket->setReadBufferSize(kSocketBufferSize); // 1MB 读缓冲
    socket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, kSocketBufferSize);
    socket->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, kSocketBufferSize);
}
