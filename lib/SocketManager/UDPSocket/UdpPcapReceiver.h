#ifndef UDPPCAPRECEIVER_H
#define UDPPCAPRECEIVER_H

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QMutex>
#include <QQueue>
#include <QSemaphore>
#include <atomic>
#include <thread>
#include "IUdpReceiveSink.h"
#include "iniconfig.h"
struct pcap;
typedef struct pcap pcap_t;

/**  该类设计用于使用 Npcap，直接从网卡驱动层捕获原始网络包，防止UDP丢包 */
class UdpPcapReceiver : public QObject
{
    Q_OBJECT
public:
    explicit UdpPcapReceiver(QObject *parent = nullptr);
    ~UdpPcapReceiver() override;

    void setReceiveSink(IUdpReceiveSink *sink, quint16 localPort);
    bool bindPort(quint16 port);
    void closeSocket();

    qint64 datagramsReceived() const { return m_datagramsReceived.load(std::memory_order_relaxed); }
    qint64 bytesReceived() const { return m_bytesReceived.load(std::memory_order_relaxed); }

private:
    struct BatchBlock
    {
        QByteArray data;
        int used = 0;
    };

    QString findCaptureDevice(QString *errorMessage) const;
    bool openCapture(const QString &deviceName, quint16 port, QString *errorMessage);
    void captureLoop();
    void sinkConsumeLoop();
    void enqueueBatchBlock(BatchBlock &&block);
    void appendPayloadToBatch(BatchBlock &batch, quint32 peerIpv4, quint16 peerPort, const char *data, int size);
    bool extractUdpPayload(const unsigned char *packet, unsigned int caplen,
                           quint32 *srcIpv4, quint16 *srcPort, quint16 *dstPort,
                           const char **payload, int *payloadLen) const;
    QString getIPtoIntValue(const QString IP) const;
    /** 获取全局 INI 配置对象，便于 SocketManager 内部或外部统一读取 Config/IniConfig.ini。 */
    IniConfig &iniConfig() const;

    /** 读取 Config/IniConfig.ini 中指定组和键的字符串值。 */
    QString readIniValue(const QString &groupName, const QString &keyName,
                         const QString &defaultValue = QString()) const;
private:
    IUdpReceiveSink *m_sink = nullptr;
    quint16 m_localPort = 0;
    pcap_t *m_handle = nullptr;

    std::thread m_captureThread;
    std::thread m_sinkThread;
    std::atomic<bool> m_stopCapture{false};
    std::atomic<bool> m_stopSink{false};
    std::atomic<qint64> m_datagramsReceived{0};
    std::atomic<qint64> m_bytesReceived{0};
    std::atomic<qint64> m_batchDrops{0};

    QMutex m_batchMutex;
    QSemaphore m_batchSem{0};
    QQueue<BatchBlock> m_batchQueue;
};

#endif // UDPPCAPRECEIVER_H
