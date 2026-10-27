#ifndef UDPRIORECEIVER_H
#define UDPRIORECEIVER_H

#include "IUdpReceiveSink.h"

#include <atomic>
#include <cstdint>

#pragma execution_character_set("utf-8")

#ifdef Q_OS_WIN

/**
 * Windows Registered I/O (Win8+/Win10+) UDP 接收。
 * 在 UdpRecv 共享线程上 pollCompletions() 出队，经 IUdpReceiveSink → UdpHighSpeedEngine
 * （进度条 / 满 1GiB 写盘 / stop 写尾逻辑均在引擎层，此处不改）。
 */
class UdpRioReceiver
{
public:
    UdpRioReceiver();
    ~UdpRioReceiver();

    UdpRioReceiver(const UdpRioReceiver &) = delete;
    UdpRioReceiver &operator=(const UdpRioReceiver &) = delete;

    bool start(quint16 localPort, IUdpReceiveSink *sink);
    void stop();

    /** 在 UdpRecv 线程上调用：批量出队并 ingest；返回本轮处理的报文数 */
    int pollCompletions(int maxDequeueRounds = 64);

    /** stop 前：出队剩余 + recvfrom 扫尾 */
    void drainKernelQueue();

    qint64 datagramsReceived() const;
    qint64 bytesReceived() const;
    bool isRunning() const;

private:
    struct Impl;
    Impl *m_impl = nullptr;
};

#endif // Q_OS_WIN

#endif // UDPRIORECEIVER_H
