#ifndef IUDPRECEIVESINK_H
#define IUDPRECEIVESINK_H

#include "SocketManager_global.h"
#include <QtGlobal>
#include <cstring>

/** UDP 高吞吐直连接收端：在 IO 线程同步回调，避免 Qt 信号队列拷贝。 */
class SOCKETMANAGER_EXPORT IUdpReceiveSink
{
public:
    virtual ~IUdpReceiveSink() = default;

    virtual void ingestUdpDatagram(quint16 localPort,
                                   quint32 peerIpv4,
                                   quint16 peerPort,
                                   const char *data,
                                   int size) = 0;

    /** 批量写入预格式化帧数据：格式 [2B localPort|4B peerIpv4|2B peerPort|2B len|payload]*N
     *  默认逐帧回退到 ingestUdpDatagram，高吞吐实现应覆写为环批量写入。 */
    virtual void ingestUdpBatch(const char *batchData, qint64 batchLen)
    {
        if (!batchData || batchLen < 12)
            return;
        qint64 offset = 0;
        while (offset + 12 <= batchLen)
        {
            quint16 localPort = 0, peerPort = 0, len = 0;
            quint32 peerIpv4 = 0;
            std::memcpy(&localPort, batchData + offset + 0, 2);
            std::memcpy(&peerIpv4, batchData + offset + 2, 4);
            std::memcpy(&peerPort, batchData + offset + 6, 2);
            std::memcpy(&len, batchData + offset + 8, 2);
            if (len == 0 || offset + 12 + len > batchLen)
                break;
            ingestUdpDatagram(localPort, peerIpv4, peerPort, batchData + offset + 12, len);
            offset += 12 + len;
        }
    }

    /** 在 sink 所属线程调用：关闭端口时同步刷尾（默认无操作） */
    virtual void flushLocalPort(quint16 localPort) { Q_UNUSED(localPort); }
};

#endif // IUDPRECEIVESINK_H
