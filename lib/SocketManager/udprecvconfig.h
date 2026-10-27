#ifndef UDPRECVCONFIG_H
#define UDPRECVCONFIG_H

/**
 * UDP 高吞吐接收参数（目标：持续 600Mbps～4.2Gbps，约 1024B/包）。
 * 4.2Gbps ≈ 525MB/s；1s 线速缓冲约 525MB。内核与应用层均按 ~1GiB 量级配置。
 */
#include <qglobal.h>
namespace UdpRecvConfig
{

    /** 期望 SO_RCVBUF（字节）；系统可能下调，见 UdpSocket::tuneKernelBuffers */
    constexpr int kKernelRecvBufferBytes = 500 * 1024 * 1024;
    constexpr int kKernelSendBufferBytes = 256 * 1024 * 1024;

    /** IO→引擎 SPSC 环容量 = 2^kIngressRingPow2 字节（默认 2GiB，失败回退 1GiB） */
    constexpr int kIngressRingPow2Preferred = 31;
    constexpr int kIngressRingPow2Fallback = 30;

    /** IO 线程预格式化帧拼批上限；过大批次会让环缓冲提交不及时，低速率下也容易被瞬时突发打满。 */
    constexpr int kIngressBatchCoalesceBytes = 1024 * 1024;
    /** 未满批时也周期性刷入会话缓冲（包数），降低单次处理延迟并释放内核接收队列。 */
    constexpr int kIngressCoalesceFlushPackets = 256;

    /** Windows 原生 recvfrom UDP 接收参数。 */
    constexpr int kWinRawRecvBufferBytes = 64 * 1024;

    /** Windows IOCP UDP 接收参数。1024B UDP 包下，预投递越多越能抵抗调度抖动。 */
    constexpr int kIocpRecvBufferBytes = 2048;
    constexpr int kIocpOutstandingRecvs = 32768;
    constexpr int kIocpWorkerThreads = 2;       // 多完成线程负责高速收包；过多会造成重排压力和乱序窗口膨胀
    constexpr int kIocpCompletionConcurrency = 2;
    /** 当前 FPGA UDP payload 无额外包头：使用每包前 8 字节数据值作为排序序号，写文件不剥离任何字节。 */
    constexpr bool kIocpReorderBySeq = false;
    constexpr int kIocpReorderWindow = 524288;
    constexpr int kFpgaPacketSeqOffset = 0;
    constexpr int kFpgaPacketSeqBytes = 8;
    /** 文件数据记录为 16 字节一条，校验取每条记录前 8 字节。 */
    constexpr int kDataRecordBytes = 16;

    /** Windows RIO UDP 接收参数。当前作为备用高速接收实现保留。 */
    constexpr int kRioRecvBufferBytes = 16384;
    constexpr int kRioAddrBytes = 128;
    constexpr int kRioOutstandingRecvs = 2048;
    constexpr int kRioCompletionQueueSize = kRioOutstandingRecvs * 2;
    constexpr int kRioDequeueBatch = 256;
    constexpr bool kRioDeferRepost = false;
    constexpr bool kRioReorderBySeq = false;
    constexpr int kRioReorderWindow = 8192;

} // namespace UdpRecvConfig

#endif // UDPRECVCONFIG_H
