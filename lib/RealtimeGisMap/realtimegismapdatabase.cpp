#include "realtimegismapdatabase.h"

#include <QCryptographicHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

namespace {

// 清空上次错误；所有公开操作都以空字符串表示本次没有错误。
void clearError(QString *error)
{
    if (error)
        error->clear();
}

// 统一向调用方返回参数或 SQL 错误，避免只得到没有上下文的 false。
bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

// 校验数据库 CHAR(64) 所需的 SHA-256 十六进制文本。
bool isSha256(const QString &value)
{
    if (value.size() != 64)
        return false;
    for (const QChar character : value) {
        const ushort code = character.unicode();
        if (!((code >= '0' && code <= '9') ||
              (code >= 'a' && code <= 'f') ||
              (code >= 'A' && code <= 'F')))
            return false;
    }
    return true;
}

// 将特征字段绑定到预编译 SQL，保证写入时不拼接用户输入。
void bindFeature(QSqlQuery *query, const GisRadiationFeature &feature)
{
    query->bindValue(QStringLiteral(":profile_id"), feature.profileId);
    query->bindValue(QStringLiteral(":source_index"), feature.sourceIndex);
    query->bindValue(QStringLiteral(":image_id"), feature.imageId);
    query->bindValue(QStringLiteral(":rf_min"), feature.rfMinMhz);
    query->bindValue(QStringLiteral(":rf_max"), feature.rfMaxMhz);
    query->bindValue(QStringLiteral(":pw_min"), QVariant::fromValue(feature.pwMinNs));
    query->bindValue(QStringLiteral(":pw_max"), QVariant::fromValue(feature.pwMaxNs));
    query->bindValue(QStringLiteral(":pri_min"), QVariant::fromValue(feature.priMinNs));
    query->bindValue(QStringLiteral(":pri_max"), QVariant::fromValue(feature.priMaxNs));
    query->bindValue(QStringLiteral(":az_center"), feature.doaAzimuthCenterDeg);
    query->bindValue(QStringLiteral(":az_tolerance"), feature.doaAzimuthToleranceDeg);
    query->bindValue(QStringLiteral(":el_min"), feature.doaElevationMinDeg);
    query->bindValue(QStringLiteral(":el_max"), feature.doaElevationMaxDeg);
    query->bindValue(QStringLiteral(":count"), feature.observationCount);
    query->bindValue(QStringLiteral(":source_sha"), feature.sourceFileSha256.toLower());
    query->bindValue(QStringLiteral(":origin"), feature.featureOrigin);
    query->bindValue(QStringLiteral(":verified"), feature.verified);
}

// 把观测值与范围中心的距离转换为 0–1，供候选排序使用。
double relativeDistance(double value, double minimum, double maximum)
{
    const double halfWidth = (maximum - minimum) / 2.0;
    return halfWidth > 0.0
        ? std::min(1.0, std::abs(value - (minimum + maximum) / 2.0) / halfWidth)
        : 0.0;
}

} // namespace

RealtimeGisMapDatabase::RealtimeGisMapDatabase()
    : m_connectionName(QStringLiteral("realtime_gis_map_%1")
                           .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
}

RealtimeGisMapDatabase::~RealtimeGisMapDatabase()
{
    close();
}

bool RealtimeGisMapDatabase::open(const GisDatabaseConfig &config, QString *error)
{
    clearError(error);
    close();
    if (config.host.isEmpty() || config.databaseName.isEmpty() || config.userName.isEmpty() ||
        config.driver.isEmpty() || config.port == 0)
        return fail(error, QStringLiteral("数据库主机、名称、用户名、驱动和端口均不能为空"));

    QString driver = config.driver;
#ifdef Q_OS_WIN
    if (driver == QStringLiteral("QMYSQL") && !QSqlDatabase::isDriverAvailable(driver) &&
        QSqlDatabase::isDriverAvailable(QStringLiteral("QODBC")))
        driver = QStringLiteral("QODBC");
#endif
    if (!QSqlDatabase::isDriverAvailable(driver))
        return fail(error, QStringLiteral("Qt SQL 驱动 %1 不可用；请安装对应驱动插件")
                              .arg(driver));

    m_database = QSqlDatabase::addDatabase(driver, m_connectionName);
    m_database.setHostName(config.host);
    m_database.setPort(config.port);
    if (driver == QStringLiteral("QODBC")) {
        if (config.odbcDriverName.isEmpty()) {
            close();
            return fail(error, QStringLiteral("ODBC 驱动名称不能为空"));
        }
        // ODBC 连接串只包含非敏感地址信息；账号与密码仍分别传给 Qt SQL。
        m_database.setDatabaseName(
            QStringLiteral("DRIVER={%1};SERVER=%2;PORT=%3;DATABASE=%4;")
                .arg(config.odbcDriverName, config.host)
                .arg(config.port)
                .arg(config.databaseName));
    } else {
        m_database.setDatabaseName(config.databaseName);
    }
    m_database.setUserName(config.userName);
    m_database.setPassword(config.password);
    if (!m_database.open()) {
        const QString reason = m_database.lastError().text();
        close();
        return fail(error, QStringLiteral("连接 %1 失败：%2").arg(config.databaseName, reason));
    }
    return true;
}

void RealtimeGisMapDatabase::close()
{
    if (!m_database.isValid())
        return;
    m_database.close();
    m_database = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connectionName);
}

bool RealtimeGisMapDatabase::isOpen() const
{
    return m_database.isOpen();
}

bool RealtimeGisMapDatabase::requireOpen(QString *error) const
{
    if (isOpen())
        return true;
    return fail(error, QStringLiteral("数据库尚未连接"));
}

bool RealtimeGisMapDatabase::ensureSchema(QString *error)
{
    clearError(error);
    if (!requireOpen(error))
        return false;

    // 与 db/radiation_source_catalog.sql 保持相同表名、字段和关键索引。
    const QString imageSql = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS radiation_source_device_images ("
        "image_id SMALLINT UNSIGNED NOT NULL PRIMARY KEY,"
        "device_name_zh VARCHAR(80) NOT NULL,"
        "device_category VARCHAR(40) NOT NULL,"
        "image_file_name VARCHAR(200) NOT NULL,"
        "mime_type VARCHAR(32) NOT NULL,"
        "image_sha256 CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,"
        "image_bytes INT UNSIGNED NOT NULL,"
        "image_data LONGBLOB NOT NULL,"
        "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "UNIQUE KEY uq_radiation_image_sha256 (image_sha256)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
    const QString featureSql = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS radiation_source_feature_profiles ("
        "profile_id SMALLINT UNSIGNED NOT NULL PRIMARY KEY,"
        "radiation_source_index SMALLINT UNSIGNED NOT NULL,"
        "image_id SMALLINT UNSIGNED NOT NULL,"
        "rf_min_mhz DECIMAL(10,2) NOT NULL,"
        "rf_max_mhz DECIMAL(10,2) NOT NULL,"
        "pw_min_ns BIGINT UNSIGNED NOT NULL,"
        "pw_max_ns BIGINT UNSIGNED NOT NULL,"
        "pri_min_ns BIGINT UNSIGNED NOT NULL,"
        "pri_max_ns BIGINT UNSIGNED NOT NULL,"
        "doa_azimuth_center_deg DECIMAL(6,2) NOT NULL,"
        "doa_azimuth_tolerance_deg DECIMAL(6,2) NOT NULL,"
        "doa_elevation_min_deg DECIMAL(6,2) NOT NULL,"
        "doa_elevation_max_deg DECIMAL(6,2) NOT NULL,"
        "observation_count INT UNSIGNED NOT NULL,"
        "source_file_sha256 CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,"
        "feature_origin VARCHAR(32) NOT NULL DEFAULT 'synthetic_demo',"
        "is_verified BOOLEAN NOT NULL DEFAULT FALSE,"
        "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "UNIQUE KEY uq_radiation_source_index (radiation_source_index),"
        "KEY idx_radiation_rf_range (rf_min_mhz, rf_max_mhz),"
        "KEY idx_radiation_pw_range (pw_min_ns, pw_max_ns),"
        "KEY idx_radiation_pri_range (pri_min_ns, pri_max_ns),"
        "KEY idx_radiation_image_id (image_id),"
        "CONSTRAINT fk_radiation_feature_image FOREIGN KEY (image_id) "
        "REFERENCES radiation_source_device_images (image_id)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
    QSqlQuery query(m_database);
    if (!query.exec(imageSql) || !query.exec(featureSql))
        return fail(error, QStringLiteral("创建数据表失败：%1").arg(query.lastError().text()));
    return true;
}

bool RealtimeGisMapDatabase::saveImage(const GisDeviceImage &image, QString *error)
{
    clearError(error);
    if (!requireOpen(error))
        return false;
    if (image.imageId == 0 || image.deviceNameZh.isEmpty() || image.deviceCategory.isEmpty() ||
        image.fileName.isEmpty() || image.mimeType.isEmpty() || image.imageData.isEmpty())
        return fail(error, QStringLiteral("图片编号、名称、类别、文件名、类型和内容均不能为空"));
    if (image.deviceNameZh.size() > 80 || image.deviceCategory.size() > 40 ||
        image.fileName.size() > 200 || image.mimeType.size() > 32)
        return fail(error, QStringLiteral("图片元数据长度超出数据库字段限制"));

    const QString sha = QString::fromLatin1(
        QCryptographicHash::hash(image.imageData, QCryptographicHash::Sha256).toHex());
    if (!image.sha256.isEmpty() && image.sha256.compare(sha, Qt::CaseInsensitive) != 0)
        return fail(error, QStringLiteral("图片 SHA-256 与内容不一致"));

    // 先核对唯一哈希的归属，防止 ON DUPLICATE KEY UPDATE 改写其他图片编号。
    QSqlQuery existing(m_database);
    existing.prepare(QStringLiteral(
        "SELECT image_id FROM radiation_source_device_images WHERE image_sha256 = :sha"));
    existing.bindValue(QStringLiteral(":sha"), sha);
    if (!existing.exec())
        return fail(error, QStringLiteral("检查图片哈希失败：%1").arg(existing.lastError().text()));
    if (existing.next() && existing.value(0).toUInt() != image.imageId)
        return fail(error, QStringLiteral("同一图片内容已属于其他 imageId"));
    existing.finish();

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "INSERT INTO radiation_source_device_images "
        "(image_id, device_name_zh, device_category, image_file_name, mime_type, "
        "image_sha256, image_bytes, image_data) VALUES "
        "(:id, :name, :category, :file, :mime, :sha, :bytes, :data) "
        "ON DUPLICATE KEY UPDATE "
        "image_id=IF(image_id=VALUES(image_id), image_id, NULL), "
        "device_name_zh=VALUES(device_name_zh), "
        "device_category=VALUES(device_category), image_file_name=VALUES(image_file_name), "
        "mime_type=VALUES(mime_type), image_sha256=VALUES(image_sha256), "
        "image_bytes=VALUES(image_bytes), image_data=VALUES(image_data)"));
    query.bindValue(QStringLiteral(":id"), image.imageId);
    query.bindValue(QStringLiteral(":name"), image.deviceNameZh);
    query.bindValue(QStringLiteral(":category"), image.deviceCategory);
    query.bindValue(QStringLiteral(":file"), image.fileName);
    query.bindValue(QStringLiteral(":mime"), image.mimeType);
    query.bindValue(QStringLiteral(":sha"), sha);
    query.bindValue(QStringLiteral(":bytes"), image.imageData.size());
    query.bindValue(QStringLiteral(":data"), image.imageData);
    if (!query.exec())
        return fail(error, QStringLiteral("写入图片失败：%1").arg(query.lastError().text()));
    return true;
}

bool RealtimeGisMapDatabase::validateFeature(const GisRadiationFeature &feature,
                                              QString *error) const
{
    if (feature.profileId == 0 || feature.sourceIndex == 0 || feature.imageId == 0 ||
        !std::isfinite(feature.rfMinMhz) || !std::isfinite(feature.rfMaxMhz) ||
        feature.rfMinMhz < 0 || feature.rfMinMhz > feature.rfMaxMhz ||
        feature.rfMaxMhz > 99999999.99 ||
        feature.pwMinNs > feature.pwMaxNs || feature.priMinNs > feature.priMaxNs ||
        !std::isfinite(feature.doaAzimuthCenterDeg) ||
        feature.doaAzimuthCenterDeg < 0 || feature.doaAzimuthCenterDeg >= 360 ||
        !std::isfinite(feature.doaAzimuthToleranceDeg) ||
        feature.doaAzimuthToleranceDeg < 0 || feature.doaAzimuthToleranceDeg > 180 ||
        !std::isfinite(feature.doaElevationMinDeg) ||
        !std::isfinite(feature.doaElevationMaxDeg) ||
        feature.doaElevationMinDeg < -90 || feature.doaElevationMinDeg > feature.doaElevationMaxDeg ||
        feature.doaElevationMaxDeg > 90 || !isSha256(feature.sourceFileSha256) ||
        feature.featureOrigin.isEmpty() || feature.featureOrigin.size() > 32)
        return fail(error, QStringLiteral("辐射源特征编号、范围或来源哈希无效"));
    return true;
}

bool RealtimeGisMapDatabase::saveFeature(const GisRadiationFeature &feature, QString *error)
{
    clearError(error);
    if (!requireOpen(error) || !validateFeature(feature, error))
        return false;

    // 同一辐射源编号只能归属一个 profileId，避免唯一键冲突更新错行。
    QSqlQuery existing(m_database);
    existing.prepare(QStringLiteral(
        "SELECT profile_id FROM radiation_source_feature_profiles "
        "WHERE radiation_source_index = :source_index"));
    existing.bindValue(QStringLiteral(":source_index"), feature.sourceIndex);
    if (!existing.exec())
        return fail(error, QStringLiteral("检查辐射源编号失败：%1").arg(existing.lastError().text()));
    if (existing.next() && existing.value(0).toUInt() != feature.profileId)
        return fail(error, QStringLiteral("辐射源编号已属于其他 profileId"));
    existing.finish();

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "INSERT INTO radiation_source_feature_profiles "
        "(profile_id, radiation_source_index, image_id, rf_min_mhz, rf_max_mhz, "
        "pw_min_ns, pw_max_ns, pri_min_ns, pri_max_ns, doa_azimuth_center_deg, "
        "doa_azimuth_tolerance_deg, doa_elevation_min_deg, doa_elevation_max_deg, "
        "observation_count, source_file_sha256, feature_origin, is_verified) VALUES "
        "(:profile_id, :source_index, :image_id, :rf_min, :rf_max, :pw_min, :pw_max, "
        ":pri_min, :pri_max, :az_center, :az_tolerance, :el_min, :el_max, "
        ":count, :source_sha, :origin, :verified) "
        "ON DUPLICATE KEY UPDATE "
        "profile_id=IF(profile_id=VALUES(profile_id), profile_id, NULL), "
        "image_id=VALUES(image_id), rf_min_mhz=VALUES(rf_min_mhz), "
        "rf_max_mhz=VALUES(rf_max_mhz), pw_min_ns=VALUES(pw_min_ns), "
        "pw_max_ns=VALUES(pw_max_ns), pri_min_ns=VALUES(pri_min_ns), "
        "pri_max_ns=VALUES(pri_max_ns), "
        "doa_azimuth_center_deg=VALUES(doa_azimuth_center_deg), "
        "doa_azimuth_tolerance_deg=VALUES(doa_azimuth_tolerance_deg), "
        "doa_elevation_min_deg=VALUES(doa_elevation_min_deg), "
        "doa_elevation_max_deg=VALUES(doa_elevation_max_deg), "
        "observation_count=VALUES(observation_count), "
        "source_file_sha256=VALUES(source_file_sha256), "
        "feature_origin=VALUES(feature_origin), is_verified=VALUES(is_verified)"));
    bindFeature(&query, feature);
    if (!query.exec())
        return fail(error, QStringLiteral("写入特征失败：%1").arg(query.lastError().text()));
    return true;
}

bool RealtimeGisMapDatabase::saveImageAndFeature(const GisDeviceImage &image,
                                                  const GisRadiationFeature &feature,
                                                  QString *error)
{
    clearError(error);
    if (!requireOpen(error))
        return false;
    if (image.imageId != feature.imageId)
        return fail(error, QStringLiteral("图片和特征的 imageId 不一致"));
    if (!m_database.transaction())
        return fail(error, QStringLiteral("开启事务失败：%1").arg(m_database.lastError().text()));

    if (!saveImage(image, error) || !saveFeature(feature, error)) {
        m_database.rollback();
        return false;
    }
    if (!m_database.commit()) {
        const QString reason = m_database.lastError().text();
        m_database.rollback();
        return fail(error, QStringLiteral("提交事务失败：%1").arg(reason));
    }
    return true;
}

bool RealtimeGisMapDatabase::imageById(quint16 imageId, GisDeviceImage *image,
                                        QString *error) const
{
    clearError(error);
    if (!requireOpen(error))
        return false;
    if (!image || imageId == 0)
        return fail(error, QStringLiteral("图片输出参数或编号无效"));

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "SELECT image_id, device_name_zh, device_category, image_file_name, "
        "mime_type, image_sha256, image_data FROM radiation_source_device_images "
        "WHERE image_id = :id"));
    query.bindValue(QStringLiteral(":id"), imageId);
    if (!query.exec())
        return fail(error, QStringLiteral("查询图片失败：%1").arg(query.lastError().text()));
    if (!query.next())
        return fail(error, QStringLiteral("没有找到图片 imageId=%1").arg(imageId));

    image->imageId = quint16(query.value(0).toUInt());
    image->deviceNameZh = query.value(1).toString();
    image->deviceCategory = query.value(2).toString();
    image->fileName = query.value(3).toString();
    image->mimeType = query.value(4).toString();
    image->sha256 = query.value(5).toString();
    image->imageData = query.value(6).toByteArray();
    return true;
}

GisRadiationFeature RealtimeGisMapDatabase::featureFromQuery(const QSqlQuery &query)
{
    GisRadiationFeature feature;
    feature.profileId = quint16(query.value(0).toUInt());
    feature.sourceIndex = quint16(query.value(1).toUInt());
    feature.imageId = quint16(query.value(2).toUInt());
    feature.rfMinMhz = query.value(3).toDouble();
    feature.rfMaxMhz = query.value(4).toDouble();
    feature.pwMinNs = query.value(5).toULongLong();
    feature.pwMaxNs = query.value(6).toULongLong();
    feature.priMinNs = query.value(7).toULongLong();
    feature.priMaxNs = query.value(8).toULongLong();
    feature.doaAzimuthCenterDeg = query.value(9).toDouble();
    feature.doaAzimuthToleranceDeg = query.value(10).toDouble();
    feature.doaElevationMinDeg = query.value(11).toDouble();
    feature.doaElevationMaxDeg = query.value(12).toDouble();
    feature.observationCount = query.value(13).toUInt();
    feature.sourceFileSha256 = query.value(14).toString();
    feature.featureOrigin = query.value(15).toString();
    feature.verified = query.value(16).toBool();
    return feature;
}

bool RealtimeGisMapDatabase::featureBySourceIndex(quint16 sourceIndex,
                                                   GisRadiationFeature *feature,
                                                   QString *error) const
{
    clearError(error);
    if (!requireOpen(error))
        return false;
    if (!feature || sourceIndex == 0)
        return fail(error, QStringLiteral("特征输出参数或辐射源编号无效"));

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "SELECT profile_id, radiation_source_index, image_id, rf_min_mhz, rf_max_mhz, "
        "pw_min_ns, pw_max_ns, pri_min_ns, pri_max_ns, doa_azimuth_center_deg, "
        "doa_azimuth_tolerance_deg, doa_elevation_min_deg, doa_elevation_max_deg, "
        "observation_count, source_file_sha256, feature_origin, is_verified "
        "FROM radiation_source_feature_profiles WHERE radiation_source_index = :source_index"));
    query.bindValue(QStringLiteral(":source_index"), sourceIndex);
    if (!query.exec())
        return fail(error, QStringLiteral("查询特征失败：%1").arg(query.lastError().text()));
    if (!query.next())
        return fail(error, QStringLiteral("没有找到辐射源编号 %1").arg(sourceIndex));
    *feature = featureFromQuery(query);
    return true;
}

double RealtimeGisMapDatabase::angularDistance(double firstDeg, double secondDeg)
{
    double distance = std::fmod(std::abs(firstDeg - secondDeg), 360.0);
    if (distance > 180.0)
        distance = 360.0 - distance;
    return distance;
}

QVector<GisRadiationMatch> RealtimeGisMapDatabase::matchRadiation(
    const GisRadiationObservation &observation, int limit, bool verifiedOnly,
    QString *error) const
{
    clearError(error);
    QVector<GisRadiationMatch> matches;
    if (!requireOpen(error))
        return matches;
    if (!std::isfinite(observation.rfMhz) || observation.rfMhz < 0 ||
        !std::isfinite(observation.doaAzimuthDeg) ||
        (observation.hasElevation && (!std::isfinite(observation.doaElevationDeg) ||
                                      observation.doaElevationDeg < -90 ||
                                      observation.doaElevationDeg > 90)) ||
        limit <= 0) {
        fail(error, QStringLiteral("观测值或结果数量无效"));
        return matches;
    }

    // 先利用 RF/PW/PRI 的数据库范围索引缩小候选，再处理跨 0 度的 DOA。
    QSqlQuery query(m_database);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral(
        "SELECT p.profile_id, p.radiation_source_index, p.image_id, "
        "p.rf_min_mhz, p.rf_max_mhz, p.pw_min_ns, p.pw_max_ns, "
        "p.pri_min_ns, p.pri_max_ns, p.doa_azimuth_center_deg, "
        "p.doa_azimuth_tolerance_deg, p.doa_elevation_min_deg, "
        "p.doa_elevation_max_deg, p.observation_count, p.source_file_sha256, "
        "p.feature_origin, p.is_verified, i.device_name_zh, i.device_category, "
        "i.image_file_name FROM radiation_source_feature_profiles p "
        "JOIN radiation_source_device_images i ON i.image_id = p.image_id "
        "WHERE p.rf_min_mhz <= :rf_a AND p.rf_max_mhz >= :rf_b "
        "AND p.pw_min_ns <= :pw_a AND p.pw_max_ns >= :pw_b "
        "AND p.pri_min_ns <= :pri_a AND p.pri_max_ns >= :pri_b "
        "AND (:verified_only = 0 OR p.is_verified = 1)"));
    query.bindValue(QStringLiteral(":rf_a"), observation.rfMhz);
    query.bindValue(QStringLiteral(":rf_b"), observation.rfMhz);
    query.bindValue(QStringLiteral(":pw_a"), QVariant::fromValue(observation.pwNs));
    query.bindValue(QStringLiteral(":pw_b"), QVariant::fromValue(observation.pwNs));
    query.bindValue(QStringLiteral(":pri_a"), QVariant::fromValue(observation.priNs));
    query.bindValue(QStringLiteral(":pri_b"), QVariant::fromValue(observation.priNs));
    query.bindValue(QStringLiteral(":verified_only"), verifiedOnly ? 1 : 0);
    if (!query.exec()) {
        fail(error, QStringLiteral("匹配辐射源失败：%1").arg(query.lastError().text()));
        return matches;
    }

    while (query.next()) {
        GisRadiationMatch match;
        match.feature = featureFromQuery(query);
        const GisRadiationFeature &feature = match.feature;
        const double azDistance = angularDistance(observation.doaAzimuthDeg,
                                                  feature.doaAzimuthCenterDeg);
        if (azDistance > feature.doaAzimuthToleranceDeg ||
            (observation.hasElevation &&
             (observation.doaElevationDeg < feature.doaElevationMinDeg ||
              observation.doaElevationDeg > feature.doaElevationMaxDeg)))
            continue;

        match.deviceNameZh = query.value(17).toString();
        match.deviceCategory = query.value(18).toString();
        match.imageFileName = query.value(19).toString();
        double distance = relativeDistance(observation.rfMhz, feature.rfMinMhz,
                                           feature.rfMaxMhz) +
                          relativeDistance(double(observation.pwNs), double(feature.pwMinNs),
                                           double(feature.pwMaxNs)) +
                          relativeDistance(double(observation.priNs), double(feature.priMinNs),
                                           double(feature.priMaxNs)) +
                          (feature.doaAzimuthToleranceDeg > 0
                               ? azDistance / feature.doaAzimuthToleranceDeg : 0);
        int dimensions = 4;
        if (observation.hasElevation) {
            distance += relativeDistance(observation.doaElevationDeg,
                                         feature.doaElevationMinDeg,
                                         feature.doaElevationMaxDeg);
            ++dimensions;
        }
        match.rankingScore = 100.0 * (1.0 - distance / dimensions);
        matches.append(match);
    }
    if (query.lastError().isValid()) {
        matches.clear();
        fail(error, QStringLiteral("读取匹配结果失败：%1").arg(query.lastError().text()));
        return matches;
    }
    std::sort(matches.begin(), matches.end(),
              [](const GisRadiationMatch &a, const GisRadiationMatch &b) {
        if (a.rankingScore != b.rankingScore)
            return a.rankingScore > b.rankingScore;
        return a.feature.profileId < b.feature.profileId;
    });
    if (matches.size() > limit)
        matches.resize(limit);
    return matches;
}
