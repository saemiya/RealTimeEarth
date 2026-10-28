#ifndef REALTIMEGISMAPDATABASE_H
#define REALTIMEGISMAPDATABASE_H

#include <QByteArray>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

/** 连接现有 realtime_gis_map 数据库所需的运行时配置；密码不保存在源码中。 */
struct GisDatabaseConfig
{
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 3306;
    QString databaseName = QStringLiteral("realtime_gis_map");
    QString userName;
    QString password;
    QString driver = QStringLiteral("QMYSQL");
    QString odbcDriverName = QStringLiteral("MySQL ODBC 8.0 Unicode Driver");
};

/** 数据库中的设备图片；imageData 是 PNG/JPEG 等原始文件字节。 */
struct GisDeviceImage
{
    quint16 imageId = 0;
    QString deviceNameZh;
    QString deviceCategory;
    QString fileName;
    QString mimeType;
    QByteArray imageData;
    QString sha256;
};

/** 辐射源特征范围。RF 用 MHz，PW/PRI 用 ns，DOA 用度。 */
struct GisRadiationFeature
{
    quint16 profileId = 0;
    quint16 sourceIndex = 0;
    quint16 imageId = 0;
    double rfMinMhz = 0;
    double rfMaxMhz = 0;
    quint64 pwMinNs = 0;
    quint64 pwMaxNs = 0;
    quint64 priMinNs = 0;
    quint64 priMaxNs = 0;
    double doaAzimuthCenterDeg = 0;
    double doaAzimuthToleranceDeg = 0;
    double doaElevationMinDeg = 0;
    double doaElevationMaxDeg = 0;
    quint32 observationCount = 0;
    QString sourceFileSha256;
    QString featureOrigin = QStringLiteral("synthetic_demo");
    bool verified = false;
};

/** 待匹配的单次辐射源观测值；没有俯仰角时将 hasElevation 设为 false。 */
struct GisRadiationObservation
{
    double rfMhz = 0;
    quint64 pwNs = 0;
    quint64 priNs = 0;
    double doaAzimuthDeg = 0;
    bool hasElevation = false;
    double doaElevationDeg = 0;
};

/** 匹配结果只包含图片元数据，不会在普通查询中读取图片 BLOB。 */
struct GisRadiationMatch
{
    GisRadiationFeature feature;
    QString deviceNameZh;
    QString deviceCategory;
    QString imageFileName;
    double rankingScore = 0;
};

/**
 * realtime_gis_map 的 Qt SQL 访问模块。
 * 每个实例持有独立连接；请在创建该实例的线程内调用所有方法。
 * 匹配分数仅用于候选排序，不是设备识别置信度。
 */
class RealtimeGisMapDatabase
{
public:
    /** 创建独立的 Qt SQL 连接名；此时尚未连接数据库。 */
    RealtimeGisMapDatabase();

    /** 关闭连接并从 Qt 连接池移除本实例的连接。 */
    ~RealtimeGisMapDatabase();

    RealtimeGisMapDatabase(const RealtimeGisMapDatabase &) = delete;
    RealtimeGisMapDatabase &operator=(const RealtimeGisMapDatabase &) = delete;

    /** 使用运行时配置连接数据库；无 QMYSQL 时在 Windows 上尝试 MySQL ODBC。 */
    bool open(const GisDatabaseConfig &config, QString *error = nullptr);

    /** 关闭当前实例的数据库连接。 */
    void close();

    /** 返回当前连接是否已成功打开。 */
    bool isOpen() const;

    /** 创建图片表和特征表（若尚不存在），不会删除或清空已有记录。 */
    bool ensureSchema(QString *error = nullptr);

    /** 按 imageId 新增或更新图片，并自动计算 SHA-256。 */
    bool saveImage(const GisDeviceImage &image, QString *error = nullptr);

    /** 按 profileId 新增或更新特征；imageId 必须已在图片表中存在。 */
    bool saveFeature(const GisRadiationFeature &feature, QString *error = nullptr);

    /** 在同一事务中写入图片和特征；任一步失败则回滚。 */
    bool saveImageAndFeature(const GisDeviceImage &image,
                             const GisRadiationFeature &feature,
                             QString *error = nullptr);

    /** 按图片编号读取图片元数据和原始字节；未找到时返回 false。 */
    bool imageById(quint16 imageId, GisDeviceImage *image, QString *error = nullptr) const;

    /** 按辐射源编号读取特征；未找到时返回 false。 */
    bool featureBySourceIndex(quint16 sourceIndex, GisRadiationFeature *feature,
                              QString *error = nullptr) const;

    /**
     * 按 RF/PW/PRI/DOA 范围筛选特征并返回排序后的候选图片元数据。
     * 返回空列表且 error 为空表示无匹配；返回空列表且 error 非空表示查询失败。
     */
    QVector<GisRadiationMatch> matchRadiation(const GisRadiationObservation &observation,
                                             int limit = 10, bool verifiedOnly = false,
                                             QString *error = nullptr) const;

private:
    /** 检查连接状态，并将失败原因写入 error。 */
    bool requireOpen(QString *error) const;

    /** 检查特征数值范围，防止无效数据写入数据库。 */
    bool validateFeature(const GisRadiationFeature &feature, QString *error) const;

    /** 计算 0–360 度内的最小方位角差，支持跨越 0 度边界。 */
    static double angularDistance(double firstDeg, double secondDeg);

    /** 将 SQL 查询行转换为特征结构，列顺序由实现中的 SELECT 固定。 */
    static GisRadiationFeature featureFromQuery(const class QSqlQuery &query);

    QString m_connectionName;
    QSqlDatabase m_database;
};

#endif // REALTIMEGISMAPDATABASE_H
