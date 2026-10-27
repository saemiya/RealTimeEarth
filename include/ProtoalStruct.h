#ifndef TARGET_STRUCT_H
#define TARGET_STRUCT_H

#include "TargetManager.h" // 复用 TargetType 枚举定义

#pragma pack(push, 1)
struct TargetStruct
{
    int id;               // 目标 ID
    char cType[20];       // 型号
    char cTargetname[20]; // 名称
    char cCountry[20];    // 国家
    int cJM;              // 0=民用 1=军用
    double dlat;          // 纬度 (度)
    double dlng;          // 经度 (度)
    double dalt;          // 高度 (km)
    long long lltime;     // 时间戳 (ms)
    int type;             // TargetType 枚举
    double dheading;      // 航向角 (度)
    double dpitch;        // 俯仰角 (度)
    double droll;         // 滚转角 (度)
    double dspeed;        // 速度 (m/s)
    // 卫星 Kepler 六根数
    double dsemi_major;   // 半长轴 (km)
    double deccentricity; // 偏心率
    double dinclination;  // 倾角 (度)
    double draan;         // 升交点赤经 (度)
    double darg_perigee;  // 近地点幅角 (度)
    double dmeanAnomaly;  // 平近点角 (度)
};
struct TargetStructNew
{
    int id;                      // 目标 ID
    char cType[20];              // 型号
    char cTargetname[20];        // 名称
    char cCountry[20];           // 国家
    int cJM;                     // 0=民用 1=军用
    quint8 locationValidFlag;    // 定位有效标记 1有效 0无效
    quint8 locationType;         // 定位方式
    quint8 DeviceType;           //0 飞机   1 舰船   2 卫星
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

#endif // TARGET_STRUCT_H
