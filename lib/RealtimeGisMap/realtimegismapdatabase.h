#ifndef REALTIMEGISMAPDATABASE_H
#define REALTIMEGISMAPDATABASE_H

#include "RealtimeGisMapTypes.h"
#include "RadiationWorkflowTypes.h"
#include <QByteArray>
#include <QJsonObject>
#include <QJsonArray>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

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

    /** Create workflow tables without changing the existing image/feature catalog. */
    bool ensureWorkflowSchema(QString *error = nullptr);
    /** Atomically save import, groups, trajectory summaries and DB candidates. */
    bool saveImportBatch(RadiationImportBatch *batch, QString *error = nullptr);
    /** Reuse saved observations and human conclusions for identical file bytes. */
    bool restoreImportBatch(RadiationImportBatch *batch, bool *restored, QString *error = nullptr);
    /** Append an AI suggestion with its model version and three ranked candidates. */
    bool saveAiResult(qint64 observationId, const RadiationAiResult &result, QString *error = nullptr);
    /** Append a human decision and update the effective type using revision control. */
    bool saveReviewDecision(const RadiationReviewDecision &decision, int *newRevision,
                            QString *error = nullptr);
    /** Create one target and link its first reviewed observation atomically. */
    bool createPriorityTarget(RadiationPriorityTarget *target, QString *error = nullptr);
    /** Explicitly link another reviewed group to an existing same-type target. */
    bool linkPriorityTarget(qint64 targetId, qint64 observationId, QString *error = nullptr);
    /** Load DB, AI and human decisions for one observed group. */
    QJsonObject groupWorkflow(qint64 observationId, QString *error = nullptr) const;
    /** Return only aggregate numeric evidence for the selected group's AI request. */
    QJsonObject groupAiInput(qint64 observationId, QString *error = nullptr) const;
    /** Return the saved target register with the associated reviewed type. */
    QJsonArray priorityTargets(QString *error = nullptr) const;
    /** Join file batches, observations and targets to list targets linked to one file's bytes. */
    QJsonArray priorityTargetsForFile(const QString &fileSha256, QString *error = nullptr) const;
    /** Change target metadata only when linked to the opened file; append an edit audit row. */
    bool updatePriorityTarget(const RadiationPriorityTargetEdit &edit, QString *error = nullptr);

private:
    /** 检查连接状态，并将失败原因写入 error。 */
    bool requireOpen(QString *error) const;

    /** 检查特征数值范围，防止无效数据写入数据库。 */
    bool validateFeature(const GisRadiationFeature &feature, QString *error) const;

    /** 计算 0–360 度内的最小方位角差，支持跨越 0 度边界。 */
    static double angularDistance(double firstDeg, double secondDeg);

    /** 将 SQL 查询行转换为特征结构，列顺序由实现中的 SELECT 固定。 */
    static GisRadiationFeature featureFromQuery(const class QSqlQuery &query);

    /** 按人工确认类别查找数据库示意图；优先沿用同类别的原候选图片。 */
    bool imageForCategory(const QString &category, quint16 preferredImageId,
                          quint16 *imageId, QString *deviceName, QString *error) const;

    QString m_connectionName;
    QSqlDatabase m_database;
};

#endif // REALTIMEGISMAPDATABASE_H
