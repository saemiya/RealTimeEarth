#ifndef UDPIOCPRECEIVER_H
#define UDPIOCPRECEIVER_H

#include "IUdpReceiveSink.h"

#include <atomic>
#include <cstdint>

#pragma execution_character_set("utf-8")

#ifdef Q_OS_WIN

/**
 * Windows IOCP + 重叠 WSARecvFrom 高吞吐 UDP 接收。
 * 在 IO 线程创建/销毁；通过 IUdpReceiveSink 与 UdpHighSpeedEngine 对接。
 */
class UdpIocpReceiver
{
public:
    UdpIocpReceiver();
    ~UdpIocpReceiver();

    UdpIocpReceiver(const UdpIocpReceiver &) = delete;
    UdpIocpReceiver &operator=(const UdpIocpReceiver &) = delete;

    bool start(quint16 localPort, IUdpReceiveSink *sink);
    void stop();
    /** 停止 IOCP 工作线程但不关闭 socket（关闭前配合 drainKernelQueue） */
    void quiesceWorkers();
    /** 关闭前同步读尽内核队列中剩余报文 */
    void drainKernelQueue();

    bool sendTo(const char *data, int size, quint32 peerIpv4, quint16 peerPort);

    qint64 datagramsReceived() const;
    qint64 bytesReceived() const;
    bool isRunning() const;

private:
    struct Impl;
    Impl *m_impl = nullptr;
};

#endif // Q_OS_WIN

#endif // UDPIOCPRECEIVER_H
