#ifndef UDPWINRAWRECEIVER_H
#define UDPWINRAWRECEIVER_H

#include "IUdpReceiveSink.h"

#include <atomic>
#include <cstdint>

#pragma execution_character_set("utf-8")

#ifdef Q_OS_WIN

/**
 * Windows 原生 Winsock UDP 接收器。
 * 单高优先级线程使用阻塞 recvfrom() 紧循环从内核取包，避免 Qt 事件循环、RIO/IOCP completion
 * 重排和多 outstanding 复杂度。文件写入、1GiB 切块、停止写尾和 UI 进度仍由 IUdpReceiveSink 后端负责。
 */
class UdpWinRawReceiver
{
public:
    UdpWinRawReceiver();
    ~UdpWinRawReceiver();

    UdpWinRawReceiver(const UdpWinRawReceiver &) = delete;
    UdpWinRawReceiver &operator=(const UdpWinRawReceiver &) = delete;

    bool start(quint16 localPort, IUdpReceiveSink *sink);
    void stop();
    void drainKernelQueue();

    qint64 datagramsReceived() const;
    qint64 bytesReceived() const;
    bool isRunning() const;

private:
    struct Impl;
    Impl *m_impl = nullptr;
};

#endif // Q_OS_WIN

#endif // UDPWINRAWRECEIVER_H
