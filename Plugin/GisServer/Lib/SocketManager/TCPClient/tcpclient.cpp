#include "tcpclient.h"
#include <QDebug>
TcpClient::TcpClient(QObject *parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_reconnectTimer(new QTimer(this))
{
    connect(m_socket, &QTcpSocket::connected,
            this, &TcpClient::slotConnected);

    connect(m_socket, &QTcpSocket::disconnected,
            this, &TcpClient::slotDisconnected);

    connect(m_socket, &QTcpSocket::readyRead,
            this, &TcpClient::slotReadyRead);

    connect(m_reconnectTimer, &QTimer::timeout,
            this, &TcpClient::slotReconnect);

    m_reconnectTimer->setInterval(3000);
}

TcpClient::~TcpClient()
{
    disconnectFromServer();
}

void TcpClient::connectToServer(QString ip, quint16 port)
{
    m_allowReconnect = true;
    m_ip = ip;
    m_port = port;

    if (m_socket->state() == QAbstractSocket::ConnectedState)
        return;

    qDebug() << "TCPClient connect to:" << m_ip << m_port;

    m_socket->connectToHost(m_ip, m_port);

    if (!m_reconnectTimer->isActive())
        m_reconnectTimer->start();
}

void TcpClient::disconnectFromServer()
{
    m_allowReconnect = false;
    m_reconnectTimer->stop();
    m_socket->disconnectFromHost();
}

void TcpClient::slotReconnect()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        return;

    qDebug() << "TCPClient 重连...";

    m_socket->abort();
    m_socket->connectToHost(m_ip, m_port);
}

void TcpClient::slotConnected()
{
    m_reconnectTimer->stop();
    emit sigConnected(m_ip, m_port);

    qDebug() << "TCPClient 连接成功";
}

void TcpClient::slotDisconnected()
{
    if (m_allowReconnect && !m_reconnectTimer->isActive() && !m_ip.isEmpty())
        m_reconnectTimer->start();

    emit sigDisconnected(m_ip, m_port);

    qDebug() << "TCPClient 断连";
}

void TcpClient::slotReadyRead()
{
    QByteArray data = m_socket->readAll();

    emit sigDataReceived(data);

    // 大包 + 高频时 toHex() 会成倍分配内存并拖垮主线程 / 撑爆事件队列
    if (data.size() <= 256)
        qDebug() << "TCPClient Recv:" << data.toHex();
    else
        qDebug() << "TCPClient Recv bytes:" << data.size();
}

void TcpClient::sendData(const QByteArray &data)
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        m_socket->write(data);
}
