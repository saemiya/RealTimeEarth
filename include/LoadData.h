#ifndef LOADDATA_H
#define LOADDATA_H

#pragma pack(push, 1)

#include <QtGlobal>
#include <QMetaType>

struct struct1
{
    quint32 header;
    quint16 id;
    quint16 port;
    quint32 caluate;
    quint32 data;
    quint32 tail;
    quint8 back[80];
};

struct struct2
{
    quint32 header;
    quint16 id;
    quint16 port;
    quint32 caluate;
    quint32 data;
    quint32 tail;
    quint8 back[80];
};

struct struct3
{
    quint32 header;
    quint16 id;
    quint16 port;
    quint32 caluate;
    quint32 data;
    quint32 tail;
    quint8 back[80];
};

struct struct4
{
    quint32 header;
    quint16 id;
    quint16 port;
    quint32 caluate;
    quint32 data;
    quint32 tail;
    quint8 back[80];
};

struct struct5
{
    quint32 header;
    quint16 id;
    quint16 port;
    quint32 caluate;
    quint32 data;
    quint32 tail;
    quint8 back[80];
};

struct TestStruct
{
    struct1 st1;
    struct2 st2;
    struct3 st3;
    struct4 st4;
    struct5 st5;
}; // 仅测试使用

struct TotalHead // 数据统一包头      858
{
    TotalHead()
    {
        header = 0xeb9002df; // 0xEB905716;
    }
    quint32 header;              // 0xEB905716
    quint8 Reserved[68] /*[2]*/; // 保留
    quint8 data[784];            // 数据区
    quint16 tail;
};

struct TotalHead2
{                             // 812
    quint32 header;           // 0xEB905716
    quint32 time;             // 时间
    quint8 type;              // 数据类型 0x5A （下行数据）
    quint8 TargetNum;         // 目标编号 0x01  : 管控板   0x02 :  处理板1 0x03 : 处理板2   0x04 : AI板
    quint16 Reserved /*[2]*/; // 保留
    quint8 data[784];         // 数据区
    quint8 back[12];          // 保留字段
    quint32 tail;             // 0x1657901B
};

// ---------------------------------数传数据---------------------
struct PayloadFrame
{
    quint8 frameHeader[8];     // 帧标识  固定值：49 4F 49 4F 49 4F 49 4F
    quint16 validDataLength;   // 有效数据从“填充数据”到“数据帧结束符”的字节长度
    quint16 satelliteId;       // 卫星编号  01星 = 0x01  02星 = 0x02
    quint32 payloadSecond;     // 载荷整秒时间   单位：s
    quint32 payloadNanoSecond; // 载荷整纳秒时间 单位：4ns
    quint16 taskId;            // 任务号
    quint8 paddingData[816];   // 填充数据    // 固定伪随机循环序列
    quint8 frameEnd[8];        // 数据帧结束符定值：8A 8A 8A 8A 8A 8A 8A 8A
};
// ---------------------------------数传数据---------------------

//-------------------------------------全脉冲-----------------------------------//
// 全脉冲实际内存布局为
// PulseInfoData
// 【PulseInfo】 * n
// PulseInfoDataTail

struct PulseInfo // 全脉冲描述字
{
    quint32 pulseArrivalTime; // 脉冲到达时间    // 单位：4ns
    quint16 rfFreq1;          // 射频频率1  // 单位：0.1MHz    // 当频率个数=1时，为前沿频率
    quint16 rfFreq2;          // 射频频率2    // 单位：0.1MHz
    quint16 rfFreq3;          // 射频频率3    // 单位：0.1MHz
    quint16 rfFreq4;          // 射频频率4    // 单位：0.1MHz
    quint32 pulseWidth;       // 脉冲宽度    // 单位：4ns
    // bit0: 1 = 连续波 0 = 脉冲
    // bit3~bit1:000 = 未知001 = 常规010 = 二相编码011 = 四相编码100 = 线性调频101 = 非线性调频110 = 频率分集111 = 未知
    // bit7~bit4:频率个数（<=4）
    quint16 isContinuousWave : 1; // bit0      1 = 连续波 0 = 脉冲            //连续波标记
    quint16 modulationType : 3;   // 脉内调制类型  bit3~bit1  000 = 未知 001 = 常规 010 = 二相编码 011 = 四相编码 100 = 线性调频 101 = 非线性调频 110 = 频率分集 111 = 未知
    quint16 frequencyCount : 4;   // 频率个数 bit7~bit4  // 频率个数（<=4）
    quint16 back : 8;             // 备份
    quint8 pha[10];
    //    quint16 pha2;                // 相位差码 Pha2   11.25 无符号数   分辨率：360 / 2^10 = 0.3515625°
    //    quint16 pha3;                // 相位差码 Pha3
    //    quint16 pha4;                // 相位差码 Pha4
    //    quint16 pha5;                // 相位差码 Pha5
    //    quint16 pha6;                // 相位差码 Pha6
    //    quint16 pha7;                // 相位差码 Pha7
    //    quint16 pha8;                // 相位差码 Pha8
    //    quint16 pha9;                // 相位差码 Pha9
    quint16 azimuth;   // 方位角  // 单位：0.01°
    quint16 elevation; // 俯仰角  // 单位：0.01°
    quint8 pulseIndex; // 脉冲序号   // 循环计数
    quint8 pulseType;  // 脉冲类型 00 = 正常  01 = 自检  10 = 校正 其它 = 无效
    quint8 amplitude;  // 幅度 // 单位：0.25dB
    quint8 reserved;   // 备用
};

struct PulseInfoData // 全脉冲数据格式
{
    quint8 frameHeader[8];      // 包头 // 41 55 41 55 41 55 41 55
    quint32 validDataLength;    // 有效数据长度 从“卫星编号”到“数据帧结束符”的字节长度
    quint16 satelliteId;        // 卫星编号 // 01星 = 0x01  // 02星 = 0x02
    quint16 missionId;          // 保留字 // 固定填充0
    quint32 reserved0;          // 保留字 // 固定填充0
    quint32 secondTime;         // 整秒时间   // 单位：s
    quint32 nanoSecondTime;     // 整纳秒时间  // 单位：4ns
    quint32 receiverCenterFreq; // 接收机中心频率  // 单位：10Hz
    quint16 sampleType;         // 采样类型   // 0 = 实采样    // 1 = IQ采样
    quint16 channelId;          // 通道号  // 1~16
    quint32 packetIndex;        // 包序号
    quint16 workFreq;           // 工作频率  // 单位：10MHz   // 10 -> 100MHz
    quint16 workMode;           // 工作模式bit4~5: 0x0 = 实时校正 0x1 = 非实时校正 0x2 = 不校正  //bit0~3:  0x0 = 雷达全景扫描 0x1 = 重点频点驻留 0x2 = 导航检测  0x3 = 任务停止
    quint32 reserved1;          // 保留
    quint32 pulseCount;         // 全脉冲个数 N
};

struct PulseInfoDataTail
{                       // 全脉冲数据包尾格式
    quint32 xorCheck;   // 校验位
    quint8 frameEnd[8]; // 终止        0x8A8A 8A8A 8A8A 8A8A
};
//-------------------------------------全脉冲-----------------------------------//

//-----------------------------------辐射源----------------------------//

/**辐射源数据格式
 * PanoramaScanData
 * RadiationSourceInfo * n
 * FSYTail
 */

// 定位信息（32字节）
struct LocationInfo
{
    quint8 locationValidFlag; // 定位有效标记 1有效 0无效
    quint8 locationType;      // 定位方式
    quint8 reserved0[2];      // 备份
    qint32 longitude;         // 经度 单位:10^-6 deg
    qint32 latitude;          // 纬度 单位:10^-6 deg
    quint32 altitude;         // 高度 单位:米
    quint32 locationError[3]; // 定位误差 单位:米
    quint8 reserved1[4];      // 预留
};

// 信号质量要素（28字节）

struct SignalQualityInfo
{
    quint32 azimuthRmsError;    // 方位角均方根误差 单位:10^-1 deg
    quint32 elevationRmsError;  // 俯仰角均方根误差 单位:10^-1 deg
    quint32 amplitudeRmsError;  // 幅度均方根误差 单位:0.5dB
    quint32 rfRmsError;         // 射频均方根误差 单位:0.1MHz
    quint32 priRmsError;        // 重频均方根误差 单位:ns
    quint32 pulseWidthRmsError; // 脉宽均方根误差 单位:ns
    quint32 signalConfidence;   // 辐射源信号置信度
};

// 单个辐射源描述字（348字节）
struct RadiationSourceDesc
{
    quint16 startCode;            // 起始码
    quint16 radiationSourceIndex; // 辐射源序号
    quint32 batchNumber;          // 辐射源合批批号
    quint32 firstInterceptTime;   // 首次截获时间 UTC(s)
    quint32 latestInterceptTime;  // 最新截获时间 UTC(s)
    quint16 processStartSecond;   // 处理起始时间 秒低16位
    quint16 processStartMs;       // 处理起始时间 毫秒
    quint16 processEndSecond;     // 处理结束时间 秒低16位
    quint16 processEndMs;         // 处理结束时间 毫秒
    quint32 interceptCount;       // 截获次数
    quint16 signalPower;          // 信号功率 dBm
    quint8 sourceFlag;            // 辐射源来源标记 0=测向1 1=测向2
    quint8 targetType;            // 目标类型 0=普通目标 1=重点目标
    // 射频信息
    quint8 rfType;        // 射频类型
    quint8 rfCount;       // 射频个数
    quint16 rfPulseCount; // 脉组内脉冲数
    quint32 rfNominal;    // 射频标称值 单位:0.1MHz
    quint32 rfUpper;      // 射频上限值 单位:0.1MHz
    quint32 rfLower;      // 射频下限值 单位:0.1MHz
    quint32 rfValues[8];  // 射频值 单位:0.1MHz
    // 重复间隔 PRI
    quint8 priType;        // 重复间隔类型
    quint8 priCount;       // 重复间隔个数
    quint16 priPulseCount; // 脉组内脉冲数
    quint32 priNominal;    // 重复间隔标称值 单位:ns
    quint32 priUpper;      // 重复间隔上限值 单位:ns
    quint32 priLower;      // 重复间隔下限值 单位:ns
    quint32 priValues[32]; // 重复间隔值 单位:ns
    // 脉宽 PW
    quint8 pwType;                   // 脉宽类型
    quint8 pwCount;                  // 脉宽个数
    quint16 pwPulseCount;            // 脉组内脉冲数
    quint32 pwNominal;               // 脉宽标称值 单位:ns
    quint32 pwUpper;                 // 脉宽上限值 单位:ns
    quint32 pwLower;                 // 脉宽下限值 单位:ns
    quint32 pwValues[8];             // 脉宽值 单位:ns
    quint8 reserved2;                // 备份
    quint8 reserved3;                // 备份
    quint8 reserved4[2];             // 备份
    quint32 interceptPulseCount;     // 截获脉冲个数
    int16_t azimuth;                 // 方位角 单位:10^-1 deg
    int16_t elevation;               // 俯仰角 单位:10^-1 deg
    LocationInfo locationInfo;       // 定位信息
    SignalQualityInfo signalQuality; // 信号质量要素
    quint8 reserved5[2];             // 备份
    quint16 endCode;                 // 终止码
};
struct RadiationSourceExtraInfo
{
    quint8 data[4612];
};
// 辐射源描述字
struct RadiationSourceInfo
{
    RadiationSourceDesc desc;           // 辐射源描述字 348字节
    RadiationSourceExtraInfo extraInfo; // 辐射源附属描述字
};

// 辐射源帧
struct PanoramaScanData
{
    quint8 frameHeader[8];               // 包头 41 56 41 56 41 56 41 56
    quint32 validDataLength;             // 有效数据长度 从“卫星编号”到“数据帧结束符”的字节长度
    quint16 satelliteId;                 // 卫星编号 01星=0x01 02星=0x02
    quint16 missionId;                   // 任务号
    quint32 secondTime;                  // 整秒时间 单位:s
    quint32 nanoSecondTime;              // 整纳秒时间 单位:4ns
    quint32 receiverCenterFreq;          // 接收机中心频率 单位:10Hz
    quint16 sampleType;                  // 采样类型 0=实采样 1=IQ采样
    quint16 channelId;                   // 通道号 1~16
    quint32 packetIndex;                 // 包序号
    quint16 workFreq;                    // 工作频率 单位:10MHz 10对应100MHz
    quint16 workMode;                    // 工作模式
    quint32 reserved1;                   // 保留
    quint8 platformInfo[480];            // 星务平台信息 480字节
    quint16 simulateRadiationSourceFlag; // 模拟辐射源标志
    quint16 radiationSourceCount;        // 辐射源个数
    quint32 back;                        // 新增4字节保留字段
};
struct FSYTail
{
    quint32 checkSum;   // 校验和
    quint8 frameEnd[8]; // 数据帧结束符 8A 8A 8A 8A 8A 8A 8A 8A
};
//-----------------------------------辐射源----------------------------//

//-----------------------------------中频数据--------------------------//
// 内存实际布局
/**
[SingleChannelFrameHeader]
[SingleChannelPacketHeader]
[IQData × N1]
[SingleChannelPacketTail]
[SingleChannelPacketHeader]
[IQData × N2]
[SingleChannelPacketTail]
...
[SingleChannelPacketHeader]
[IQData × NM]
[SingleChannelPacketTail]
[SingleChannelFrameTail]*/
// 单个IQ数据
struct IQData
{
    int16_t real; // 实部
    int16_t imag; // 虚部
};
Q_DECLARE_METATYPE(IQData)
// 单通道及盲采集数据包（表18）
struct SingleChannelPacketHeader
{
    quint32 packetHeader;     // 包头 0xAAAA5555
    quint32 pulseArrivalTime; // 脉冲到达时间 单位:ns
    quint16 storageIndex;     // 存储序号
    quint16 pulseIndex;       // 脉冲序号
    quint32 ifFlag;           // 中频标识 0xBBBB6666
    quint8 dataFlag;          // 数据标识
    quint8 reserved[3];       // 保留
};
// 单通道及盲采集数据包尾
struct SingleChannelPacketTail
{
    quint32 packetLength;   // 包长度
    quint32 packetTailFlag; // 包尾标识 0xAABBCCDD
};

// 单通道及盲采集主帧头
struct SingleChannelFrameHeader
{
    quint8 frameHeader[8];      // 包头 41 57 41 57 41 57 41 57
    quint32 validDataLength;    // 有效数据长度
    quint16 satelliteId;        // 卫星编号
    quint16 missionId;          // 保留
    quint32 secondTime;         // 整秒时间 单位:s
    quint32 nanoSecondTime;     // 整纳秒时间 单位:4ns
    quint32 receiverCenterFreq; // 接收机中心频率 单位:10MHz
    quint16 sampleType;         // 采样类型 0=实采样 1=IQ采样
    quint16 channelId;          // 通道号 1~16
    quint32 packetIndex;        // 包序号
    quint16 workFreq;           // 工作频率 单位:10MHz
    quint16 workMode;           // 工作模式
    quint32 reserved1;          // 保留       对应发送少俩字节待确定
    quint16 collectMode;        // 采集模式
    quint16 reserved2;          // 备份
    quint32 dataPacketCount;    // 数据包个数 M
};
// 单通道及盲采集主帧尾
struct SingleChannelFrameTail
{
    quint16 checkSum;   // 校验
    quint8 frameEnd[8]; // 数据帧结束符 8A 8A 8A 8A 8A 8A 8A 8A
};
//-----------------------------------中频数据--------------------------//

//-----------------------------------频谱数据--------------------------//
/**
[SpectrumFrameHeader]
[SpectrumBroadcastInfo]
[SpectrumWorkInfo]
[Amplitude512] * n
[SpectrumFrameTail]*/
// 频谱数据主帧头
struct SpectrumFrameHeader
{
    quint8 frameHeader[8];      // 包头 0x4158 4158 4158 4158
    quint32 validDataLength;    // 有效数据长度（卫星编号~帧尾）
    quint16 satelliteId;        // 卫星编号 0x01/0x02
    quint16 missionId;          // 保留字 0
    quint32 secondTime;         // 整秒时间 单位:s
    quint32 nanoSecondTime;     // 整纳秒时间 单位:4ns
    quint32 receiverCenterFreq; // 接收机中心频率 单位:10Hz
    quint16 sampleType;         // 0=实采样 1=IQ采样
    quint16 channelId;          // 通道号 1~16
    quint32 packetIndex;        // 包序号
};

// 广播信息   68
struct SpectrumBroadcastInfo
{
    quint32 broadcastData[16]; // 广播数据 64位
    quint32 broadcastTime;     // 广播时间（秒计数，每秒+1）
};

// 工作参数

struct SpectrumWorkInfo
{
    quint16 workFreq; // 工作频率（10MHz单位，10=100MHz）
    quint16 workMode; // 工作模式（bit定义同协议）
    /**
            bit7:常规检测模式（不使用，无意义）
            bit4~5：
            0x0：实时校正工作
            0x1：非实时校正工作(默认)
            0x2：不进行校正工作；
            其他：备份
            Bit0~3：
            0x0：雷达全景扫描
            0x1：重点频点驻留
            0x2：导航检测模式
            0x3：任务停止*/
    quint32 reserved1; // 保留
};

// 频谱幅度数组
// 512点频谱
struct SpectrumAmplitude512
{
    quint8 amp[512]; // 每个点1字节幅度
};
// 帧尾
struct SpectrumFrameTail
{
    quint32 xorCheck; // XOR校验（除校验+帧尾外）

    quint8 frameEnd[8]; // 0x8A8A 8A8A 8A8A 8A8A
};
//-----------------------------------频谱数据--------------------------//

//--------------------------------内部状态数据(784个字节) LDFrame--------------*/
struct LDFPGAData
{
    quint32 FPGAData[91]; // 364字节
};
struct LDARMData
{
    quint32 ARAMData[91]; // 364字节
};
struct LDFrame
{
    quint8 frameHeader[8];      // 包头 0x4159 4159 4159 4159
    quint16 validDataLength;    // 有效数据长度（卫星编号~帧尾）
    quint16 satelliteId;        // 卫星编号 0x01/0x02
    quint32 secondTime;         // 整秒时间（s）
    quint32 nanoSecondTime;     // 整纳秒时间（4ns）
    quint32 reserved0;          // 保留字（0填充）
    quint32 receiverCenterFreq; // 接收机中心频率（10Hz）
    quint16 sampleType;         // 0=实采样 1=IQ采样
    quint16 channelId;          // 通道号 1~16
    quint32 packetIndex;        // 包序号
    quint16 workFreq;           // 工作频率（10MHz单位，10=100MHz）
    quint16 workMode;           // 工作模式（bit定义）
    quint32 reserved1;          // 保留
    LDFPGAData FPGAData;        // FPGA数据 364字节
    LDARMData ARMData;          // ARM数据  364字节
    quint32 xorCheck;           // 异或校验（16bit）
    quint8 frameEnd[8];         // 帧结束符 0x8A8A 8A8A 8A8A 8A8A
};

/**
 * 轨道姿态广播数据参数
 * 固定长度：0x0075 = 117字节
 */
struct OrbitAttitudeBroadcastData
{
    quint16 length;           // LenH、LenL 固定0x0075（大端） 长度
    quint8 broadcastType;     // B0 固定0x11    广播类型
    quint8 validFlag;         // B1 00无效，55有效  有效标志
    quint32 orbitSecond;      // B2~B5 轨道时间秒值
    quint32 orbitMicrosecond; // B6~B9 轨道时间微秒值
    qint32 j2000PosX;         // B10~B13 单位0.01m   J2000坐标系位置X
    qint32 j2000PosY;         // B14~B17      J2000坐标系位置Y
    qint32 j2000PosZ;         // B18~B21      J2000坐标系位置Z
    qint32 j2000VelX;         // B22~B25 单位0.01m/s J2000坐标系速度X
    qint32 j2000VelY;         // B26~B29            J2000坐标系速度Y
    qint32 j2000VelZ;         // B30~B33            J2000坐标系速度Z
    qint32 wgs84PosX;         // B34~B37 单位0.01m  WGS84坐标系位置X
    qint32 wgs84PosY;         // B38~B41            WGS84坐标系位置Y
    qint32 wgs84PosZ;         // B42~B45            WGS84坐标系位置Z
    qint32 wgs84VelX;         // B46~B49 单位0.01m/s WGS84坐标系速度X
    qint32 wgs84VelY;         // B50~B53            WGS84坐标系速度Y
    qint32 wgs84VelZ;         // B54~B57            WGS84坐标系速度Z

    qint32 inertialQ0; // B58~B61 单位1/(2^30)  惯性系四元素-Q0
    qint32 inertialQ1; // B62~B65               惯性系四元素-Q1
    qint32 inertialQ2; // B66~B69               惯性系四元素-Q2
    qint32 inertialQ3; // B70~B73               惯性系四元素-Q3
    qint32 inertialWx; // B74~B77 单位0.00001rad/s  惯性系角速度wx
    qint32 inertialWy; // B78~B81                   惯性系角速度wy
    qint32 inertialWz; // B82~B85                   惯性系角速度wz
    qint32 orbitQ0;    // B86~B89 单位1/(2^30)         轨道系四元数Q0
    qint32 orbitQ1;    // B90~B93                         轨道系四元素Q1
    qint32 orbitQ2;    // B94~B97                      轨道系四元素Q2
    qint32 orbitQ3;    // B98~B101                     轨道系四元素Q3

    qint32 orbitWx; // B102~B105 单位0.00001rad/s   轨道系角速度wx
    qint32 orbitWy; // B106~B109                    轨道系角速度wy
    qint32 orbitWz; // B110~B113                    轨道系角速度wz

    quint8 beidouPacked; // B114：bit1~0 定姿方式；bit7~2 北斗转发报文计数

    quint8 cooperationFeedback; // B115 协同反馈
    /* bit0：协同是否可用 00：不可用 01：可用 bit2 ~bit1：协同不可用原因 00：姿态不满足连续2s小于0.5° 01：AI正在处理图像 10：没有光照 11：其他 bit4 ~bit3 : 协同成像成功标志 00：未成功 01：成功 10：未收到协同请求（默认） bit6 ~bit5 : 协同成像未成功原因 00：机动时间过短 01：目标在卫星后方 10：目标在卫星前方很远 11：其他 bit7：保留*/
    quint8 distributionFeedback; // B116 分发反馈（bit0 北斗可用；bit2~1 不可用原因；bit4~3 转发成功；bit6~5 未成功原因）
    quint8 checksum;             // SUM LenH~B116 累加和低 8 位
};

/**
 * 辅助数据
 */
struct OrbitSatelliteAttitudeFrame
{
    quint8 frameHeader[8]; // 4F 43 4F 43 4F 43 4F 43

    quint16 validDataLength; // 从“卫星编号”到“数据帧结束符”的长度

    quint16 satelliteId; // 卫星编号

    quint32 payloadSecond;     // 载荷整秒时间（s）
    quint32 payloadNanosecond; // 载荷整纳秒时间（4ns）

    quint32 satelliteSecond;      // 卫星整秒时间（s）
    quint32 satelliteMicrosecond; // 卫星整微秒时间（us）

    OrbitAttitudeBroadcastData orbitData;

    quint8 frameTail[8]; // 8A 8A 8A 8A 8A 8A 8A 8A
};

struct TargetStructNew
{                                // 暂定约定报文
    int id;                      // 目标 ID
    char cType[20];              // 型号
    char cTargetname[20];        // 名称
    char cCountry[20];           // 国家
    int cJM;                     // 0=民用 1=军用
    quint8 locationValidFlag;    // 定位有效标记 1有效 0无效
    quint8 locationType;         // 定位方式
    quint8 DeviceType;           // 0 飞机   1 舰船   2 卫星
    quint8 reserved0;            // 备份
    qint32 longitude;            // 经度 单位:10^-6 deg
    qint32 latitude;             // 纬度 单位:10^-6 deg
    quint32 altitude;            // 高度 单位:米
    quint32 locationError[3];    // 定位误差 单位:米
    quint8 reserved1[4];         // 预留
    quint32 azimuthRmsError;     // 方位角均方根误差 单位:10^-1 deg
    quint32 elevationRmsError;   // 俯仰角均方根误差 单位:10^-1 deg
    quint32 amplitudeRmsError;   // 幅度均方根误差 单位:0.5dB
    quint32 rfRmsError;          // 射频均方根误差 单位:0.1MHz
    quint32 priRmsError;         // 重频均方根误差 单位:ns
    quint32 pulseWidthRmsError;  // 脉宽均方根误差 单位:ns
    quint32 signalConfidence;    // 辐射源信号置信度
    quint32 batchNumber;         // 辐射源合批批号
    quint8 BeamFlag;             //  0:不存在波束   1:开启波束
    quint16 azimuth;             // 方位角(°)// 0=北     900=东    单位:10 = 1°
    qint16 elevation;            // 俯仰角(°)// 上正下负            单位:10 = 1°
    quint16 roll;                // 横滚角(°)                单位:10 = 1°
    quint16 horizontalBeamWidth; // 水平波束宽度(°)          单位:10 = 1°
    quint16 verticalBeamWidth;   // 垂直波束宽度(°)           单位:10 = 1°
    quint32 range;               // 最大探测距离(m)              单位:m
    quint16 nearRange;           // 起始探测距离(m)            单位:m
    quint8 enableScan;           // 是否扫描   0     停止扫描       1 开始扫描
    quint16 scanStart;           // 扫描起始角          单位:10 = 1°
    quint16 scanEnd;             // 扫描结束角         单位:10 = 1°
    quint16 scanSpeed;           // 扫描速度(°/s)     单位:10 = 1°
    quint8 back[16];             // 备份
};

#pragma pack(pop)

#endif // LOADDATA_H
