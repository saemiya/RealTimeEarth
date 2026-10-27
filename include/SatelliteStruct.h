#ifndef SATELLITE_STRUCT_H
#define SATELLITE_STRUCT_H

#include <QtGlobal>
#include <QString>
#include <QVector>

#pragma pack(push, 1)

// ═══════════════════════════════════════════════════════════════
//  SatelliteStruct — 卫星监控系统通用卫星数据结构体
//
//  设计原则：
//    1. 字节对齐 (pack(1))，保证跨平台二进制兼容
//    2. 定长 char[] 存放字符串，避免动态内存
//    3. 整数量化存储浮点数（精度 × 倍率），节省空间
//    4. 预留备份区，向前兼容
// ═══════════════════════════════════════════════════════════════

struct SatelliteStruct
{
    // ────────────────────────────────────────────────────────
    //  一、标识符 (56 bytes)
    // ────────────────────────────────────────────────────────
    qint32  noradId;            // NORAD 目录编号 (e.g. 25544)
    quint16 cosparYear;         // COSPAR 发射年   (e.g. 2024)
    quint16 cosparLaunchNo;     // COSPAR 当年发射序号 (e.g. 1 → 第1发)
    char    cosparPart;         // COSPAR 部件代码 ('A'=载荷, 'B'=火箭体, 'C'=碎片…)
    char    alias[32];          // 别名/常用名 (e.g. "天宫一号", "ISS")
    quint8  source;             // 数据来源: 0=未知 1=TLE公开 2=雷达跟踪 3=光学观测
                                //           4=多源融合 5=仿真生成 6=外部系统
    quint8  confidence;         // 置信度 0-100 (百分比)
    quint8  reserved_id[6];     // 保留

    // ────────────────────────────────────────────────────────
    //  二、轨道数据 (128 bytes)
    //   浮点数采用 ×1000 整数存储，精度 0.001
    // ────────────────────────────────────────────────────────
    // --- Kepler 轨道根数 (经典六根数) ---
    qint32  semiMajorAxis;      // 半长轴 (km × 1000)          e.g. 6785.123 km → 6785123
    quint32 eccentricity;        // 偏心率 × 10^9               e.g. 0.0012345 → 1234500
    qint32  inclination;        // 倾角 (deg × 1000)           e.g. 51.639° → 51639
    qint32  raan;               // 升交点赤经 (deg × 1000)      e.g. 120.456° → 120456
    qint32  argPerigee;         // 近地点幅角 (deg × 1000)      e.g. 45.000° → 45000
    qint32  meanAnomaly;        // 平近点角 (deg × 1000)        e.g. 180.500° → 180500
    quint32 epochTime;          // 历元时间 (Unix timestamp, 秒)

    // --- 导出轨道量 ---
    qint32  perigeeAlt;         // 近地点高度 (km × 1000)        e.g. 400.000 km → 400000
    qint32  apogeeAlt;          // 远地点高度 (km × 1000)        e.g. 420.000 km → 420000
    quint32 period;              // 轨道周期 (秒)                  e.g. 5555.0 s → 5555
    quint32 velocity;            // 平均速率 (m/s × 10)           e.g. 7660.5 m/s → 76605

    // --- 瞬态位置 (J2000 / ECEF，与历元对应) ---
    qint32  currentLat;         // 当前纬度 (deg × 10^6)
    qint32  currentLng;         // 当前经度 (deg × 10^6)
    qint32  currentAlt;         // 当前高度 (m)

    // --- 轨道元数据 ---
    quint16 orbitAge;           // 轨道数据年龄 (小时)           距 TLE 发布时间
    quint16 orbitUncertainty;   // 轨道不确定度 (m × 10)         位置误差椭球半径
    quint8  orbitType;          // 轨道类型: 0=LEO 1=MEO 2=GEO 3=HEO 4=IGSO 5=SSO 6=Molniya
    quint8  decayRate;          // 轨道衰减速率的指数部分 (e.g. -4 表示 ×10⁻⁴)
    quint8  reserved_orb[4];    // 保留

    // ────────────────────────────────────────────────────────
    //  三、对象数据 (64 bytes)
    // ────────────────────────────────────────────────────────
    quint8  objectType;         // 对象类型: 0=未知 1=有效载荷 2=火箭体 3=碎片
                                //           4=任务相关 5=未标识 6=空间站
    quint8  countryCode;        // 国家/实体代码: 0=未知 1=美国 2=俄罗斯 3=中国 4=ESA
                                //           5=日本 6=印度 7=英国 8=加拿大 … (ISO 3166 可扩展)
    quint8  launchSiteId;       // 发射场编号: 0=未知 1=酒泉 2=太原 3=西昌 4=文昌
                                //           10=卡纳维拉尔角 11=范登堡 12=拜科努尔 …
    quint8  missionStatus;      // 任务状态: 0=未知 1=在轨运行 2=已离轨 3=失效
                                //           4=待机 5=机动中 6=再入大气层
    char    launchVehicle[24];  // 运载工具名称 (e.g. "长征五号", "Falcon 9 Block 5")
    qint16  configuration;       // 构型编号 (卫星具体构型版本)
    quint16 radarCrossSection;   // 雷达截面 RCS (m² × 100)       e.g. 2.5 m² → 250
    quint8  opticalMagnitude;   // 光学星等 × 10                 e.g. 3.5 → 35
    quint8  spinRate;           // 自旋速率 (rpm)
    char    reserved_obj[14];   // 保留

    // ────────────────────────────────────────────────────────
    //  四、任务数据 (64 bytes)
    // ────────────────────────────────────────────────────────
    char    missionOwner[24];   // 所属用户 / 运营方 (e.g. "中国航天科技集团", "NASA")
    char    missionPurpose[16]; // 任务用途 (e.g. "通信", "遥感", "导航", "科学实验", "侦察")
    quint16 launchMass;         // 起飞质量 (kg)                  e.g. 2500 kg
    quint16 dryMass;            // 干质量 (kg)                    e.g. 1500 kg
    quint16 length;             // 长度 (cm)                     e.g. 520 cm
    quint16 diameter;           // 直径 (cm)                     e.g. 235 cm
    quint16 wingspan;           // 翼展 (cm)                     e.g. 0 cm (无展开结构)
    quint16 payloadMass;        // 载荷质量 (kg)                  e.g. 800 kg
    quint16 powerBudget;        // 功率预算 (W)                   e.g. 2000 W
    quint16 designLife;         // 设计寿命 (月)                  e.g. 60 月 → 5年
    quint8  propulsionType;     // 推进类型: 0=无 1=化学 2=电推 3=混合 4=冷气 5=核
    quint8  attitudeControl;    // 姿态控制: 0=未知 1=三轴稳定 2=自旋稳定 3=重力梯度
    quint8  reserved_mission[3];// 保留

    // ────────────────────────────────────────────────────────
    //  五、星座/编队 (32 bytes)
    // ────────────────────────────────────────────────────────
    char    constellation[24];  // 所属星座名称 (e.g. "星链", "北斗三号", "OneWeb", "GPS")
    quint16 constellationSlot;  // 星座内轨道面/槽位编号
    quint8  constellationRole;  // 在星座中的角色: 0=通用 1=主星 2=备份星 3=组网星 4=试验星
    quint8  reserved_const[5];  // 保留

    // ────────────────────────────────────────────────────────
    //  六、时间戳 (16 bytes)
    // ────────────────────────────────────────────────────────
    quint32 createTime;         // 记录创建时间 (Unix timestamp)
    quint32 updateTime;         // 记录最后更新时间 (Unix timestamp)
    quint32 dataReceiveTime;    // 原始数据接收时间 (Unix timestamp)
    quint32 reserved_time;      // 保留

    // ────────────────────────────────────────────────────────
    //  七、扩展备份区 (64 bytes)
    //   供未来新增字段使用，保持结构体向后兼容
    // ────────────────────────────────────────────────────────
    quint8  backup[64];

};  // 总计: 56 + 128 + 64 + 64 + 32 + 16 + 64 = 424 bytes




// ═══════════════════════════════════════════════════════════════
//  KeepTrack JSON 数据映射结构体
//  当前运行链路中的真实数据位置：
//    1. 后端内存缓存：QHash<int, QJsonObject> m_satelliteDb
//       - value 里的 QJsonObject 对应 KeepTrackTargetDto。
//       - 该对象由 KeepTrackFetcher::satelliteToTarget(...) 组装。
//       - 该对象通过 KeepTrackFetcher::storeTarget(...) 写入 m_satelliteDb。
//    2. 发往前端的数据：WebSocket JSON 消息
//       - keepTrackBatch 外层消息对应 KeepTrackBatchMessageDto。
//       - keepTrackBatch.targets[] 中每个元素仍对应 KeepTrackTargetDto。
//       - keepTrackStatus 对应 KeepTrackStatusMessageDto。
//       - keepTrackFinished 对应 KeepTrackFinishedMessageDto。
//    3. HTTP 启动响应：/api/keeptrack/fetch
//       - 只表示任务已开始，对应 KeepTrackFetchStartResponseDto，不包含卫星列表。
//  说明：
//    1. 以下结构体是 JSON 协议/缓存对象的字段映射，不是二进制网络包。
//    2. 它们不参与上方 SatelliteStruct 的 pack(1) 定长布局。
//    3. 当前运行链路仍由 KeepTrackFetcher.cpp 直接组装 QJsonObject；这些 DTO 用于固定字段语义，
//       后续可作为 QJsonObject 序列化/反序列化的唯一数据模型。
// ═══════════════════════════════════════════════════════════════

// SGP4 子对象映射：对应 KeepTrackTargetDto::sgp4Elements，
// 即 QJsonObject target["sgp4Elements"]，同时也是发往前端 targets[].sgp4Elements 的结构。
struct KeepTrackSgp4ElementsDto
{
    double epochJD = 0.0;        // TLE 历元对应的儒略日 Julian Date
    double bstar = 0.0;          // SGP4 大气阻力项 BSTAR
    double ndot = 0.0;           // 平均运动一阶导数，来自 TLE Line 1
    double nddot = 0.0;          // 平均运动二阶导数，来自 TLE Line 1
    double no_kozai = 0.0;       // Kozai 平均运动，单位 rad/min
    double ecco = 0.0;           // 轨道偏心率，无量纲
    double inclo = 0.0;          // 轨道倾角，单位 rad
    double nodeo = 0.0;          // 升交点赤经 RAAN，单位 rad
    double argpo = 0.0;          // 近地点幅角，单位 rad
    double mo = 0.0;             // 平近点角，单位 rad
};

// 单颗卫星对象映射：
//   - 对应 QHash<int, QJsonObject> m_satelliteDb 中 value 的 QJsonObject。
//   - 也对应发往前端 keepTrackBatch.targets[] 中的单个卫星对象。
//   - 这是当前 KeepTrack 数据链路的“单星数据核心结构”。
struct KeepTrackTargetDto
{
    // ────────────────────────────────────────────────────────
    //  一、基础标识
    // ────────────────────────────────────────────────────────
    int id = 0;                         // 前端目标主键；当前等同 NORAD ID，缺失时用导入序号兜底
    int noradId = 0;                    // NORAD 目录编号
    QString alias;                      // 卫星别名/常用名，来自 KeepTrack 名称字段
    QString name;                       // 卫星显示名称，通常与 alias 相同
    int source = 6;                     // 数据来源；6 表示外部系统导入，KeepTrack 属于外部系统
    int confidence = 90;                // 数据置信度，0-100
    int deviceType = 2;                 // 目标类型标记；2 表示卫星
    int typeIdx = 2;                    // 前端兼容字段；2 表示卫星
    // ────────────────────────────────────────────────────────
    //  二、国际标识与对象属性
    // ────────────────────────────────────────────────────────
    int objectType = 0;                 // 对象类型：有效载荷、火箭体、碎片、空间站等；0 表示未知
    QString country;                    // 国家/组织代码，来自 KeepTrack COUNTRY 字段
    QString objectId;                   // COSPAR/国际编号标准化结果，例如 1998-067A
    QString internationalDesignator;    // 国际编号，当前与 objectId 保持一致
    int cosparYear = 0;                 // COSPAR 发射年份，例如 1998
    int cosparLaunchNo = 0;             // COSPAR 当年发射序号，例如 67
    QString cosparPart;                 // COSPAR 部件编号，例如 A/B/C
    QString missionStatusCode;          // KeepTrack 原始状态码，例如 + 或 inactive
    int missionStatus = 0;              // 项目内部任务状态枚举；0 表示未知
    // ────────────────────────────────────────────────────────
    //  三、轨道根数与导出轨道量
    // ────────────────────────────────────────────────────────
    double semiMajorAxis = 0.0;         // 半长轴，单位 km
    double eccentricity = 0.0;          // 偏心率，无量纲
    double inclination = 0.0;           // 倾角，单位 deg
    double raan = 0.0;                  // 升交点赤经，单位 deg
    double argPerigee = 0.0;            // 近地点幅角，单位 deg
    double meanAnomaly = 0.0;           // 平近点角，单位 deg
    double meanMotion = 0.0;            // 平均运动，单位 rev/day
    qint64 epochTime = 0;               // TLE 历元时间，Unix 秒
    double perigeeAlt = 0.0;            // 近地点高度，单位 km
    double apogeeAlt = 0.0;             // 远地点高度，单位 km
    int period = 0;                     // 轨道周期，单位秒
    int orbitType = 0;                  // 轨道类型：LEO/MEO/GEO/HEO/IGSO/SSO/Molniya；0 表示 LEO
    int orbitAge = 0;                   // 轨道数据年龄，当前 KeepTrack 链路固定为 0
    int orbitUncertainty = 8;           // 轨道不确定度，当前 KeepTrack 链路默认 8
    // ────────────────────────────────────────────────────────
    //  四、当前显示位置
    // ────────────────────────────────────────────────────────
    double lat = 0.0;                   // 当前纬度，单位 deg
    double lng = 0.0;                   // 当前经度，单位 deg
    double alt = 0.0;                   // 当前高度，单位 km；前端转换为 m 后进入 Cesium
    // ────────────────────────────────────────────────────────
    //  五、任务分类与星座信息
    // ────────────────────────────────────────────────────────
    QString type;                       // 卫星类型，例如 Communication、Debris、Space Station
    QString missionPurpose;             // 任务用途；当前与 type 一致
    QString missionOwner;               // 运营方/归属方；当前使用 country
    QString constellation;              // 星座名称，例如 STARLINK、GPS、BEIDOU
    double radarCrossSection = 0.0;     // 雷达散射截面 RCS，单位 m²
    QString launchDate;                 // 发射日期，格式 yyyy-MM-dd hh:mm:ss 或原始字符串
    QString decayDate;                  // 衰减/再入日期，格式 yyyy-MM-dd hh:mm:ss 或原始字符串
    // ────────────────────────────────────────────────────────
    //  六、TLE 与 SGP4 初始化参数
    // ────────────────────────────────────────────────────────
    QString tleLine1;                   // TLE 第一行，包含历元、BSTAR 等
    QString tleLine2;                   // TLE 第二行，包含轨道六根数
    KeepTrackSgp4ElementsDto sgp4Elements; // 前端 App.SGP4.init 使用的初始化参数
    // ────────────────────────────────────────────────────────
    //  七、时间戳
    // ────────────────────────────────────────────────────────
    qint64 createTime = 0;              // 后端生成该记录的 Unix 秒
    qint64 updateTime = 0;              // 后端最后更新该记录的 Unix 秒
    qint64 dataReceiveTime = 0;         // 后端接收/处理原始数据的 Unix 秒
    // ────────────────────────────────────────────────────────
    //  八、平台物理与工程属性；KeepTrack 当前无法提供时填 0 或空字符串
    // ────────────────────────────────────────────────────────
    int launchMass = 0;                 // 起飞质量，单位 kg
    int dryMass = 0;                    // 干质量，单位 kg
    int length = 0;                     // 长度，单位 cm
    int diameter = 0;                   // 直径，单位 cm
    int wingspan = 0;                   // 翼展，单位 cm
    int payloadMass = 0;                // 载荷质量，单位 kg
    int powerBudget = 0;                // 功率预算，单位 W
    int designLife = 0;                 // 设计寿命，单位月
    int propulsionType = 0;             // 推进类型；0 表示无推进或未知
    int attitudeControl = 0;            // 姿态控制类型；0 表示未知
    QString launchVehicle;              // 运载火箭/发射工具名称
    int launchSiteId = 0;               // 发射场编号
    int opticalMagnitude = 0;           // 光学星等 × 10；KeepTrack 当前默认 0
    int spinRate = 0;                   // 自旋速率，单位 rpm
    int constellationSlot = 0;          // 星座内轨道面/槽位编号
    int constellationRole = 0;          // 星座角色：主星、备份星、组网星等
};

// WebSocket 批量发送消息映射：对应发往前端的 keepTrackBatch 外层 JSON。
// 注意：该结构体不是 m_satelliteDb 的 value；m_satelliteDb 只保存 KeepTrackTargetDto 对应的单星对象。
struct KeepTrackBatchMessageDto
{
    QString action;                     // WebSocket 动作名；固定为 keepTrackBatch
    QVector<KeepTrackTargetDto> targets;// 当前批次卫星数组
    int offset = 0;                     // 当前批次在全量数据中的起始下标
    int count = 0;                      // 当前批次包含的卫星数量
    int total = 0;                      // 本次 KeepTrack 导入的卫星总数
    QString csvPath;                    // 后端同步导出的 CSV 文件路径
};

// WebSocket 状态消息映射：对应发往前端的 keepTrackStatus 外层 JSON。
// 用于通知 requesting/csvReady/error/running 等状态，不保存到 m_satelliteDb。
struct KeepTrackStatusMessageDto
{
    QString action;                     // WebSocket 动作名；固定为 keepTrackStatus
    QString status;                     // 状态：requesting/csvReady/error/running 等
    QString message;                    // 状态说明或错误信息
    int total = 0;                      // csvReady 时表示总卫星数；其他状态可为 0
    QString csvPath;                    // csvReady 时表示 CSV 文件路径
};

// WebSocket 完成消息映射：对应发往前端的 keepTrackFinished 外层 JSON。
// 用于通知本次 KeepTrack 导入完成，不保存到 m_satelliteDb。
struct KeepTrackFinishedMessageDto
{
    QString action;                     // WebSocket 动作名；固定为 keepTrackFinished
    QString status;                     // 完成状态；正常完成时为 done
    int total = 0;                      // 已处理并推送的卫星总数
    QString csvPath;                    // 后端同步导出的 CSV 文件路径
};

// HTTP 启动响应映射：对应 /api/keeptrack/fetch 返回给前端的 202 JSON。
// 该响应只表示后端已启动 KeepTrack 拉取任务，不包含卫星数据，不保存到 m_satelliteDb。
struct KeepTrackFetchStartResponseDto
{
    QString status;                     // HTTP 启动响应状态；正常为 ok
    QString message;                    // HTTP 启动响应说明；正常为 KeepTrack fetch started
    QString time;                       // 后端接收启动请求的 UTC ISO 时间字符串
};


// ═══════════════════════════════════════════════════════════════
//  辅助枚举定义
// ═══════════════════════════════════════════════════════════════

// 数据来源
namespace SatelliteSource {
    enum {
        Unknown     = 0,
        TLE_Public  = 1,    // 公开 TLE 数据
        Radar_Track = 2,    // 雷达跟踪
        Optical_Obs = 3,    // 光学观测
        Multi_Fusion= 4,    // 多源融合
        Simulation  = 5,    // 仿真生成
        External    = 6     // 外部系统导入
    };
}

// 轨道类型
namespace OrbitType {
    enum {
        LEO     = 0,    // 低地球轨道 (200-2000 km)
        MEO     = 1,    // 中地球轨道 (2000-35786 km)
        GEO     = 2,    // 地球同步轨道 (~35786 km)
        HEO     = 3,    // 高椭圆轨道
        IGSO    = 4,    // 倾斜地球同步轨道
        SSO     = 5,    // 太阳同步轨道
        Molniya = 6     // 闪电轨道 (大椭圆 63.4°倾角)
    };
}

// 对象类型
namespace ObjectType {
    enum {
        Unknown         = 0,
        Payload         = 1,    // 有效载荷 (卫星本体)
        RocketBody      = 2,    // 火箭残骸/上面级
        Debris          = 3,    // 空间碎片
        MissionRelated  = 4,    // 任务相关物体
        Unidentified    = 5,    // 未标识
        SpaceStation    = 6     // 空间站
    };
}

// 任务状态
namespace MissionStatus {
    enum {
        Unknown     = 0,
        Operational = 1,    // 在轨运行
        Deorbited   = 2,    // 已离轨
        Failed      = 3,    // 失效
        Standby     = 4,    // 待机
        Maneuvering = 5,    // 机动中
        Reentered   = 6     // 再入大气层
    };
}

// 推进类型
namespace PropulsionType {
    enum {
        None        = 0,
        Chemical    = 1,    // 化学推进 (液体/固体)
        Electric    = 2,    // 电推进 (离子/霍尔)
        Hybrid      = 3,    // 混合推进
        ColdGas     = 4,    // 冷气推进
        Nuclear     = 5     // 核推进
    };
}

// 姿态控制
namespace AttitudeControl {
    enum {
        Unknown         = 0,
        ThreeAxisStab   = 1,    // 三轴稳定
        SpinStab        = 2,    // 自旋稳定
        GravityGradient = 3     // 重力梯度稳定
    };
}

#pragma pack(pop)
#endif // SATELLITE_STRUCT_H
