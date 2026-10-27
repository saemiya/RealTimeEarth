#ifndef UDPSOCKET_H
#define UDPSOCKET_H

#include <QObject>
#include <QUdpSocket>
#include <QMutex>
#include <QSemaphore>
#include <QQueue>
#include <QVector>
#include <QHash>
#include <atomic>
#include <thread>
#include "IUdpReceiveSink.h"
#include "udprecvconfig.h"


//#pragma execution_character_set("utf-8")
constexpr int kUdpKernelRecvBufferBytes = UdpRecvConfig::kKernelRecvBufferBytes;
constexpr int kUdpKernelSendBufferBytes = UdpRecvConfig::kKernelSendBufferBytes;

class UdpSocket : public QObject
{
    Q_OBJECT
public:
    explicit UdpSocket(QObject *parent = nullptr);
    ~UdpSocket();

    bool bindPort(quint16 port);
    void closeSocket();
    void drainPendingDatagrams();
    void detachReceiveSink();

    void setReceiveSink(IUdpReceiveSink *sink, quint16 localPort);
    void setDropDatagramsWithoutSink(bool drop);

    void sendTo(QString ip, quint16 port, QByteArray data);
    void sendBroadcast(quint16 port, QByteArray data);
    void joinMulticast(QString groupIp);

    qint64 datagramsReceived() const { return m_datagramsReceived.load(std::memory_order_relaxed); }
    qint64 bytesReceived() const { return m_bytesReceived.load(std::memory_order_relaxed); }

signals:
    void sigUdpData(QString ip, quint16 port, QByteArray data);

private:
    struct BatchBlock
    {
        QByteArray data;
        int used = 0;
    };

#ifdef Q_OS_WIN
    struct OrderedPacket
    {
        quint64 seq = 0;
        quint32 peerIpv4 = 0;
        quint16 peerPort = 0;
        int payloadSize = 0;
        char payload[UdpRecvConfig::kIocpRecvBufferBytes]{};
    };
#endif

    void nativeRecvLoop();
    void sinkConsumeLoop();
    void enqueueBatchBlock(BatchBlock &&block);
#ifdef Q_OS_WIN
    void appendIocpPayloadToBatch(BatchBlock &batch, quint32 peerIpv4, quint16 peerPort, const char *data, int size);
    void enqueueOrderedPacket(OrderedPacket &&packet);
    void orderedOutputLoop();
#endif
    bool tuneKernelBuffers();
    bool writeDatagramWithBackpressure(const QByteArray &data, const QHostAddress &addr, quint16 port);

    QUdpSocket *m_socket = nullptr;
    IUdpReceiveSink *m_sink = nullptr;
    quint16 m_localPort = 0;
    bool m_dropDatagramsWithoutSink = false;

    std::atomic<qint64> m_datagramsReceived{0};
    std::atomic<qint64> m_bytesReceived{0};

    std::thread m_recvThread;
    std::thread m_sinkThread;
    std::atomic<bool> m_stopRecv{false};
    std::atomic<bool> m_stopSink{false};
    QMutex m_batchMutex;
    QSemaphore m_batchSem{0};
    QQueue<BatchBlock> m_batchQueue;
    std::atomic<qint64> m_batchDrops{0};
#ifdef Q_OS_WIN
    struct IocpRecvContext;
    quintptr m_nativeFd = 0;
    quintptr m_iocpHandle = 0;
    QVector<std::thread *> m_iocpThreads;
    QVector<IocpRecvContext *> m_iocpContexts;
    std::thread m_orderedThread;
    std::atomic<bool> m_stopOrdered{false};
    QMutex m_orderedMutex;
    QSemaphore m_orderedSem{0};
    QQueue<OrderedPacket> m_orderedQueue;
    QHash<quint64, OrderedPacket> m_orderedMap;
    bool m_haveExpectedSeq = false;
    quint64 m_expectedSeq = 0;
    std::atomic<qint64> m_orderedDrops{0};
    bool postIocpRecv(IocpRecvContext *ctx);
    void iocpRecvLoop();
#else
    int m_nativeFd = -1;
#endif
};

#endif
