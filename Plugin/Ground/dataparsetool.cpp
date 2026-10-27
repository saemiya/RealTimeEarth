#include "dataparsetool.h"
#include <QtEndian>
#include <QCoreApplication>

#define FULLHEAD 0x4155415541554155ULL        // 全脉冲
#define TransDataHead 0x494F494F494F494FULL   // 数传
#define SpectrumHead 0x4158415841584158ULL    // 频谱
#define RADARFSYHead 0x4156415641564156ULL    // 辐射源
#define MIDHead 0x4157415741574157ULL         // 中频数据
#define INTERSTATUSHead 0x4159415941594159ULL // 内部状态数据
#define ASSISTIVEHead 0x4F434F434F434F43ULL   // 辅助数据

#define TotalHeadFrame 0xEB905716                      // 数据统一包头（与 TotalHead2.header 一致）
#define TotalHeadFrameLe 0x165790EBULL                 // 数据统一包头小端文件序
#define TotalTailFrame /*0x060cb84cULL*/ 0x1657901BULL // 数据统一包尾
#define TotalTailFrameLe 0x1B905716ULL                 // 数据统一包尾小端文件序

#define DataTail 0x8A8A8A8A8A8A8A8AULL // 所有数据数据结尾

// 中频子数据包标识
static constexpr quint32 kMidSubPacketHeaderMagic = 0xAAAA5555U;
static constexpr quint32 kMidSubPacketIfMagic = 0xBBBB6666U;
static constexpr quint32 kMidSubPacketTailMagic = 0xAABBCCDDU;

DataParseTool *DataParseTool::m_instance = nullptr;

DataParseTool::DataParseTool(QObject *parent) : QObject(parent)
{
}

DataParseTool *DataParseTool::instance()
{
    if (!m_instance)
    {
        QObject *app = QCoreApplication::instance();
        m_instance = new DataParseTool(app);
    }
    return m_instance;
}

bool DataParseTool::parseTransDataFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize)
{
    /*
    uint8_t frameHeader[8]; // 帧标识  固定值：49 4F 49 4F 49 4F 49 4F
    uint16_t validDataLength;    //有效数据从“填充数据”到“数据帧结束符”的字节长度*/
    frameSize = 0;
    // 至少需要10字节
    if (buffer.size() - offset < 10)
        return false;
    // 再次确认帧头数据
    quint64 headValue = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buffer.constData() + offset));
    if (headValue != TransDataHead)
        return false;
    // 读取有效长度
    uint16_t validLength = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(buffer.constData() + offset + 8));
    // memcpy(&validLength, buffer.constData() + offset + 8, 2);
    // 完整帧长度
    // 填充数据754 + 8 结束符长度为有效数据长度值 （validLength）发送过来的值
    // 加帧标识符 8 有效长度长度 2 卫星编号2 载荷整秒时间4 载荷整纳秒时间4 任务号2 （结构体未计算数据22字节）
    frameSize = 22 + validLength;

    // 数据还不完整
    if (buffer.size() - offset < frameSize)
        return false;
    // 校验帧尾
    quint64 tailValue;
    memcpy(&tailValue, buffer.constData() + offset + frameSize - 8, 8);
    if (tailValue != 0x8A8A8A8A8A8A8A8A)
        return false;
    // 提取完整帧
    frame = QByteArray(buffer.constData() + offset, frameSize);
    return true;
}
/** @brief 解析全脉冲数据帧
 *  @param buffer 缓冲区原始数据
 *  @param offset 偏移量
 *  @param frame 返回的帧数据
 *  @param frameSize 帧大小
 *  @return 解析是否成功
 */
bool DataParseTool::parseFullDataFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize)
{
    /*
     * PulseInfoData + PulseInfo * N + PulseInfoDataTail
     * validDataLength：从「卫星编号」到「数据帧结束符」的字节数（不含 8 字节帧头与 2 字节 validDataLength 字段）
     * 整帧长度 = 10 + validDataLength
     */
    frameSize = 0;
    if (buffer.size() - offset < 12)
        return false;
    quint64 headValue = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buffer.constData() + offset));
    if (headValue != FULLHEAD)
        return false;
    uint32_t validLength = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buffer.constData() + offset + 8));
    // memcpy(&validLength, buffer.constData() + offset + 8, 4);
    const qint64 total = qint64(12) + validLength;
    // 全脉冲单帧可能较大，放宽上限；与数传区分
    constexpr qint64 kMaxFullPulseFrame = 64LL * 1024 * 1024;
    if (total < 12 || total > kMaxFullPulseFrame)
        return false;
    frameSize = int(total);
    if (buffer.size() - offset < frameSize)
        return false;
    quint64 tailValue = 0;
    memcpy(&tailValue, buffer.constData() + offset + frameSize - 8, 8);
    if (tailValue != DataTail)
        return false;
    frame = QByteArray(buffer.constData() + offset, frameSize);
    return true;
}

bool DataParseTool::parseSpectrumFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize)
{
    /*
     * SpectrumFrameHeader + SpectrumBroadcastInfo + SpectrumWorkInfo
     *   + SpectrumAmplitude512 * n + SpectrumFrameTail
     * validDataLength：卫星编号～帧尾
     */
    frameSize = 0;
    if (buffer.size() - offset < 12)
        return false;
    quint64 headValue = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buffer.constData() + offset));
    if (headValue != SpectrumHead)
        return false;
    uint32_t validLength = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buffer.constData() + offset + 8)); // 0;
    //    memcpy(&validLength, buffer.constData() + offset + 8, 4);
    const qint64 total = qint64(12) + validLength;
    constexpr qint64 kMaxSpectrumFrame = 64LL * 1024 * 1024;
    if (total < 12 || total > kMaxSpectrumFrame)
        return false;
    frameSize = int(total);
    if (buffer.size() - offset < frameSize)
        return false;
    quint64 tailValue = 0;
    memcpy(&tailValue, buffer.constData() + offset + frameSize - 8, 8);
    if (tailValue != DataTail)
        return false;
    // 频谱：卫星编号之后到帧尾 = 头剩余 + 广播 + 工作 + n*512 + SpectrumFrameTail
    constexpr int kHeaderRest = int(sizeof(SpectrumFrameHeader)) - 12;
    constexpr int kSpectrumOverhead = kHeaderRest + int(sizeof(SpectrumBroadcastInfo)) + int(sizeof(SpectrumWorkInfo)) + int(sizeof(SpectrumFrameTail));
    if (int(validLength) < kSpectrumOverhead)
        return false;
    const int ampRegion = int(validLength) - kSpectrumOverhead;
    //    if (ampRegion < 0 || (ampRegion % int(sizeof(SpectrumAmplitude512))) != 0)
    //        return false;
    frame = QByteArray(buffer.constData() + offset, frameSize);
    return true;
}

bool DataParseTool::parsePanoramaScanFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize)
{
    /*
     * PanoramaScanData：包头 + validDataLength + … + frameEnd
     * 结构体中含 32 路 RadiationSourceInfo；整帧长度仍由 validDataLength 描述
     */
    frameSize = 0;
    if (buffer.size() - offset < 12) // 最小帧长度 = 8 + 4
        return false;

    // 帧头
    quint64 headValue = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buffer.constData() + offset));
    if (headValue != RADARFSYHead)
        return false;

    // 有效长度
    quint32 validLength;
    // memcpy(&validLength, buffer.constData() + offset + 8, sizeof(validLength)); // 4 字节
    validLength = qFromBigEndian<quint32>(buffer.constData() + offset + 8);

    // 总长度 = 头8 + validLength字段4 + validLength + 尾8
    const qint64 total = 8 + 4 + validLength /*+ 8*/;
    constexpr qint64 kMaxPanoramaFrame = 64LL * 1024 * 1024;
    if (total < 12 || total > kMaxPanoramaFrame)
        return false;
    frameSize = int(total);
    if (buffer.size() - offset < frameSize)
        return false;
    quint64 tailValue = 0;
    memcpy(&tailValue, buffer.constData() + offset + frameSize - 8, 8);
    if (tailValue != DataTail)
        return false;
    frame = QByteArray(buffer.constData() + offset, frameSize);
    return true;
}

bool DataParseTool::parseMidFrequencyFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize)
{
    /**
     * SingleChannelFrameHeader + M 个子包 + SingleChannelFrameTail
     * 子包长度由包尾的 packetLength / packetTailFlag 确定
     */
    frameSize = 0;
    if (buffer.size() - offset < 12)
        return false;
    quint64 headValue = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buffer.constData() + offset));
    if (headValue != MIDHead)
        return false;
    uint32_t validLength = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buffer.constData() + offset + 8)); // 0;
    // memcpy(&validLength, buffer.constData() + offset + 8, 2);

    const qint64 total = qint64(12) + validLength;
    constexpr qint64 kMaxMidFrame = 64LL * 1024 * 1024;
    if (total < int(sizeof(SingleChannelFrameHeader)) + int(sizeof(SingleChannelFrameTail)) || total > kMaxMidFrame)
        return false;
    frameSize = int(total);
    if (buffer.size() - offset < frameSize)
        return false;
    quint64 tailValue = 0;
    memcpy(&tailValue, buffer.constData() + offset + frameSize - 8, 8);
    if (tailValue != DataTail)
        return false;
    frame = QByteArray(buffer.constData() + offset, frameSize);
    //    if (!midFrameSubPacketsMatch(frame))          此处是检验中频IO数据头，IO数据采集方式暂不清楚 不使用
    //        return false;
    return true;
}

bool DataParseTool::parseInternalStateFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize)
{
    // 内部状态解析出有效数据后需要加上10字节未增加的长度
    frameSize = 0;
    if (buffer.size() - offset < 10)
        return false;
    quint64 headValue = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buffer.constData() + offset));
    if (headValue != INTERSTATUSHead)
        return false;
    uint16_t validLength = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(buffer.constData() + offset + 8));
    //    memcpy(&validLength, buffer.constData() + offset + 8, 2);
    frameSize = 10 + validLength;
    // 数据还不完整
    if (buffer.size() - offset < frameSize)
        return false;
    // 校验帧尾
    quint64 tailValue;
    memcpy(&tailValue, buffer.constData() + offset + frameSize - 8, 8);
    if (tailValue != 0x8A8A8A8A8A8A8A8A)
        return false;
    // 提取完整帧
    frame = QByteArray(buffer.constData() + offset, frameSize);
    return true;
}

bool DataParseTool::parseAssistiveFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize)
{
    // 辅助数据解析出有效数据需要加上10字节未增加的长度
    frameSize = 0;
    if (buffer.size() - offset < 10)
        return false;
    quint64 headValue = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buffer.constData() + offset));
    if (headValue != ASSISTIVEHead)
        return false;
    uint16_t validLength = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(buffer.constData() + offset + 8));
    // memcpy(&validLength, buffer.constData() + offset + 8, sizeof(quint16));
    //  validLength = qFromBigEndian<quint16>(buffer.constData() + offset + 8);
    //   memcpy(&validLength,buffer.constData() + offset + 8,2);
    frameSize = 10 + validLength;
    // 数据不完整
    if (buffer.size() - offset < frameSize)
        return false;
    // 检验帧尾
    quint64 tailValue;
    memcpy(&tailValue, buffer.constData() + offset + frameSize - 8, 8);
    if (tailValue != 0x8A8A8A8A8A8A8A8A)
        return false;
    // 提取完整帧
    frame = QByteArray(buffer.constData() + offset, frameSize);
    return true;
}
