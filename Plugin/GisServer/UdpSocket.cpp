#include "UdpSocket.h"
#include <QDebug>
#include <QNetworkInterface>

UdpSocket::UdpSocket(QObject *parent) : QObject(parent)
{
}

UdpSocket::~UdpSocket()
{
    close();
}

bool UdpSocket::bind(quint16 port)
{
    if (m_thread)
        return false;

    m_port = port;
    m_thread = new QThread();

    //把 UdpSocket 自身也移入子线程，与 QUdpSocket 同线程
    this->moveToThread(m_thread);
    m_thread->start();

    // QUdpSocket 必须在工作线程中创建，否则 bind() 内部创建子对象时会触发
    // "Cannot create children for a parent that is in a different thread" 警告
    bool ok = false;
    QMetaObject::invokeMethod(this, [this, &ok]()
                              {
        m_socket = new QUdpSocket(); // 在工作线程中创建
        connect(m_socket, &QUdpSocket::readyRead, this, &UdpSocket::onReadyRead);
        connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this, &UdpSocket::onError);
        configureSocket();
        ok = m_socket->bind(QHostAddress::Any, m_port, QUdpSocket::ShareAddress); }, Qt::BlockingQueuedConnection);

    if (ok)
    {
        qDebug() << "[UdpSocket] 绑定端口:" << m_port;
    }
    else
    {
        qWarning() << "[UdpSocket] 绑定失败! 端口:" << m_port << m_socket->errorString();
        close();
    }
    return ok;
}

void UdpSocket::close()
{
    if (m_socket)
    {
        QMetaObject::invokeMethod(this, [this]()
                                  {
            m_socket->close();
            m_socket->deleteLater();
            m_socket = nullptr; }, Qt::BlockingQueuedConnection);
    }
    if (m_thread)
    {
        m_thread->quit();
        m_thread->wait(3000);
        delete m_thread;
        m_thread = nullptr;
    }
}

void UdpSocket::sendTo(const QString &ip, quint16 port, const QByteArray &data)
{
    if (!m_socket)
        return;
    QMetaObject::invokeMethod(m_socket, [this, ip, port, data]()
                              { m_socket->writeDatagram(data, QHostAddress(ip), port); }, Qt::QueuedConnection);
}

void UdpSocket::sendBroadcast(quint16 port, const QByteArray &data)
{
    if (!m_socket)
        return;
    QMetaObject::invokeMethod(m_socket, [this, port, data]()
                              { m_socket->writeDatagram(data, QHostAddress::Broadcast, port); }, Qt::QueuedConnection);
}

void UdpSocket::joinMulticast(const QString &groupIp)
{
    if (!m_socket)
        return;
    QMetaObject::invokeMethod(m_socket, [this, groupIp]()
                              {
        m_socket->joinMulticastGroup(QHostAddress(groupIp));
        qDebug() << "[UdpSocket] 加入组播组:" << groupIp; }, Qt::QueuedConnection);
}

void UdpSocket::onReadyRead()
{
    while (m_socket->hasPendingDatagrams())
    {
        QByteArray data;
        data.resize(static_cast<int>(m_socket->pendingDatagramSize()));
        QHostAddress senderIp;
        quint16 senderPort = 0;
        m_socket->readDatagram(data.data(), data.size(), &senderIp, &senderPort);
        emit sigDataReceived(senderIp.toString(), senderPort, data);
    }
}

void UdpSocket::onError(QAbstractSocket::SocketError err)
{
    Q_UNUSED(err)
    emit sigError(m_socket->errorString());
}

void UdpSocket::configureSocket()
{
    m_socket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, kSocketBufferSize);
    m_socket->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, kSocketBufferSize);
}
