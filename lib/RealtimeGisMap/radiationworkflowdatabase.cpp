#include "realtimegismapdatabase.h"
#include <QJsonDocument>
#include <QDateTime>
#include <QHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <algorithm>

namespace {
bool failure(QString *error, const QString &message) { if (error) *error = message; return false; }
QString sqlError(const QSqlQuery &query) { return query.lastError().text(); }

/** Retain no more than 64 time-ordered positions as the durable track summary. */
QString trackSummary(const RadiationObservedGroup &group) {
    QVector<RadiationMapSample> sorted = group.samples;
    std::sort(sorted.begin(), sorted.end(), [](const RadiationMapSample &a, const RadiationMapSample &b) {
        return a.toa < b.toa || (a.toa == b.toa && a.observation < b.observation);
    });
    QJsonArray points;
    const int n = std::min(64, sorted.size());
    for (int i = 0; i < n; ++i) {
        const auto &point = sorted[(qint64(i) * (sorted.size() - 1)) / std::max(1, n - 1)];
        points.append(QJsonObject{{"lon", point.lon}, {"lat", point.lat}, {"toa", double(point.toa)}});
    }
    const auto &s = group.statistics;
    const QJsonObject stats{{"rfMinMHz", s.rfMinMhz}, {"rfMaxMHz", s.rfMaxMhz}, {"rfMeanMHz", s.rfMeanMhz},
        {"pwMinNs", s.pwMinNs}, {"pwMaxNs", s.pwMaxNs}, {"pwMeanNs", s.pwMeanNs},
        {"priMinNs", s.priMinNs}, {"priMaxNs", s.priMaxNs}, {"priMeanNs", s.priMeanNs}};
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"points", points}, {"statistics", stats}})
                                 .toJson(QJsonDocument::Compact));
}

/** Store suggestions in one JSON document so model output is preserved verbatim. */
QString aiCandidatesJson(const RadiationAiResult &result) {
    QJsonArray candidates;
    for (const auto &candidate : result.candidates)
        candidates.append(QJsonObject{{"category", candidate.category}, {"score", candidate.score},
                                      {"reason", candidate.reason}});
    return QString::fromUtf8(QJsonDocument(candidates).toJson(QJsonDocument::Compact));
}
}

bool RealtimeGisMapDatabase::ensureWorkflowSchema(QString *error) {
    if (error) error->clear();
    if (!requireOpen(error)) return false;
    const QStringList statements {
        QStringLiteral("CREATE TABLE IF NOT EXISTS import_batches ("
            "batch_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY, file_name VARCHAR(255) NOT NULL, "
            "file_sha256 CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL, "
            "total_records BIGINT UNSIGNED NOT NULL, invalid_records BIGINT UNSIGNED NOT NULL, "
            "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP, INDEX idx_file_hash(file_sha256)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS observed_source_groups ("
            "observation_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY, batch_id BIGINT UNSIGNED NOT NULL, "
            "source_index SMALLINT UNSIGNED NOT NULL, record_count BIGINT UNSIGNED NOT NULL, "
            "located_count BIGINT UNSIGNED NOT NULL, first_toa BIGINT UNSIGNED NOT NULL, "
            "last_toa BIGINT UNSIGNED NOT NULL, rf_mhz DOUBLE NOT NULL, pw_ns BIGINT UNSIGNED NOT NULL, "
            "pri_ns BIGINT UNSIGNED NOT NULL, doa_az_deg DOUBLE NOT NULL, doa_el_deg DOUBLE NOT NULL, "
            "center_lon DOUBLE NULL, center_lat DOUBLE NULL, track_summary_json LONGTEXT NOT NULL, "
            "db_profile_id SMALLINT UNSIGNED NULL, db_category VARCHAR(40) NULL, "
            "db_image_id SMALLINT UNSIGNED NULL, review_category VARCHAR(40) NULL, "
            "review_revision INT UNSIGNED NOT NULL DEFAULT 0, created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP, "
            "UNIQUE KEY uq_batch_source(batch_id,source_index), "
            "FOREIGN KEY(batch_id) REFERENCES import_batches(batch_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS classification_results ("
            "result_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY, observation_id BIGINT UNSIGNED NOT NULL, "
            "method VARCHAR(20) NOT NULL, model_version VARCHAR(100) NOT NULL, "
            "candidates_json LONGTEXT NOT NULL, explanation TEXT NOT NULL, "
            "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP, "
            "INDEX idx_classification_observation(observation_id,result_id), "
            "FOREIGN KEY(observation_id) REFERENCES observed_source_groups(observation_id)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS review_decisions ("
            "review_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY, observation_id BIGINT UNSIGNED NOT NULL, "
            "category VARCHAR(40) NOT NULL, reviewer VARCHAR(80) NOT NULL, reason TEXT NOT NULL, "
            "revision INT UNSIGNED NOT NULL, created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP, "
            "UNIQUE KEY uq_review_revision(observation_id,revision), "
            "FOREIGN KEY(observation_id) REFERENCES observed_source_groups(observation_id)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS priority_targets ("
            "target_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY, name VARCHAR(120) NOT NULL, "
            "category VARCHAR(40) NOT NULL, image_id SMALLINT UNSIGNED NULL, "
            "priority VARCHAR(20) NOT NULL, notes TEXT NOT NULL, created_by VARCHAR(80) NOT NULL, "
            "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS priority_target_observations ("
            "target_id BIGINT UNSIGNED NOT NULL, observation_id BIGINT UNSIGNED NOT NULL, "
            "linked_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP, "
            "PRIMARY KEY(target_id,observation_id), UNIQUE KEY uq_target_observation(observation_id), "
            "FOREIGN KEY(target_id) REFERENCES priority_targets(target_id), "
            "FOREIGN KEY(observation_id) REFERENCES observed_source_groups(observation_id)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS priority_target_edits ("
            "edit_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY, target_id BIGINT UNSIGNED NOT NULL, "
            "previous_name VARCHAR(120) NOT NULL, new_name VARCHAR(120) NOT NULL, "
            "previous_priority VARCHAR(20) NOT NULL, new_priority VARCHAR(20) NOT NULL, "
            "previous_notes TEXT NOT NULL, new_notes TEXT NOT NULL, "
            "editor VARCHAR(80) NOT NULL, reason TEXT NOT NULL, "
            "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP, "
            "INDEX idx_target_edits(target_id,edit_id), "
            "FOREIGN KEY(target_id) REFERENCES priority_targets(target_id)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4")
    };
    QSqlQuery query(m_database);
    for (const auto &statement : statements)
        if (!query.exec(statement)) return failure(error, QStringLiteral("创建工作流表失败：%1").arg(sqlError(query)));
    return true;
}

bool RealtimeGisMapDatabase::saveImportBatch(RadiationImportBatch *batch, QString *error) {
    if (error) error->clear();
    if (!requireOpen(error) || !batch || batch->groups.isEmpty() || batch->fileSha256.size() != 64)
        return failure(error, QStringLiteral("导入批次无效或数据库未连接"));
    if (!ensureWorkflowSchema(error)) return false;
    if (!m_database.transaction()) return failure(error, m_database.lastError().text());
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("INSERT INTO import_batches(file_name,file_sha256,total_records,invalid_records) "
                                 "VALUES(?,?,?,?)"));
    query.addBindValue(batch->fileName); query.addBindValue(batch->fileSha256);
    query.addBindValue(QVariant::fromValue(batch->totalRecords));
    query.addBindValue(QVariant::fromValue(batch->invalidRecords));
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    batch->batchId = query.lastInsertId().toLongLong();
    if (batch->batchId <= 0) { m_database.rollback(); return failure(error, QStringLiteral("无法获取导入批次编号")); }
    for (auto &group : batch->groups) {
        query.prepare(QStringLiteral("INSERT INTO observed_source_groups("
            "batch_id,source_index,record_count,located_count,first_toa,last_toa,rf_mhz,pw_ns,pri_ns,"
            "doa_az_deg,doa_el_deg,center_lon,center_lat,track_summary_json,db_profile_id,db_category,db_image_id) "
            "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"));
        query.addBindValue(batch->batchId); query.addBindValue(group.sourceId);
        query.addBindValue(QVariant::fromValue(group.count)); query.addBindValue(QVariant::fromValue(group.located));
        query.addBindValue(group.firstToa); query.addBindValue(group.lastToa);
        query.addBindValue(group.metrics.rfMhz); query.addBindValue(QVariant::fromValue(group.metrics.pwNs));
        query.addBindValue(QVariant::fromValue(group.metrics.priNs));
        query.addBindValue(group.metrics.doaAzimuthDeg); query.addBindValue(group.metrics.doaElevationDeg);
        query.addBindValue(group.hasCenter ? QVariant(group.centerLon) : QVariant());
        query.addBindValue(group.hasCenter ? QVariant(group.centerLat) : QVariant());
        query.addBindValue(trackSummary(group));
        query.addBindValue(group.hasDatabaseCandidate ? QVariant(group.databaseCandidate.feature.profileId) : QVariant());
        query.addBindValue(group.hasDatabaseCandidate ? QVariant(group.databaseCandidate.deviceCategory) : QVariant());
        query.addBindValue(group.hasDatabaseCandidate ? QVariant(group.databaseCandidate.feature.imageId) : QVariant());
        if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
        group.observationId = query.lastInsertId().toLongLong();
        group.observationBatchId = batch->batchId;
        if (group.observationId <= 0) { m_database.rollback(); return failure(error, QStringLiteral("无法获取观测组编号")); }
        if (group.hasDatabaseCandidate) {
            RadiationAiResult dbResult;
            dbResult.model = QStringLiteral("catalog-range-v1");
            dbResult.explanation = QStringLiteral("数据库特征范围命中；排序分不是概率");
            dbResult.candidates.append({group.databaseCandidate.deviceCategory,
                                        group.databaseCandidate.rankingScore,
                                        group.databaseCandidate.deviceNameZh});
            query.prepare(QStringLiteral("INSERT INTO classification_results("
                "observation_id,method,model_version,candidates_json,explanation) VALUES(?,?,?,?,?)"));
            query.addBindValue(group.observationId); query.addBindValue(QStringLiteral("database"));
            query.addBindValue(dbResult.model); query.addBindValue(aiCandidatesJson(dbResult));
            query.addBindValue(dbResult.explanation);
            if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
        }
    }
    if (!m_database.commit()) { m_database.rollback(); return failure(error, m_database.lastError().text()); }
    return true;
}

bool RealtimeGisMapDatabase::restoreImportBatch(RadiationImportBatch *batch, bool *restored,
                                                 QString *error) {
    if (error) error->clear();
    if (restored) *restored = false;
    if (!requireOpen(error) || !batch || batch->groups.isEmpty() || batch->fileSha256.size() != 64)
        return failure(error, QStringLiteral("导入文件或数据库连接无效"));
    if (!ensureWorkflowSchema(error)) return false;

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT batch_id,total_records,invalid_records FROM import_batches "
                                 "WHERE file_sha256=? ORDER BY batch_id DESC LIMIT 1"));
    query.addBindValue(batch->fileSha256);
    if (!query.exec()) return failure(error, sqlError(query));
    if (!query.next()) return true;
    batch->batchId = query.value(0).toLongLong();
    if (query.value(1).toULongLong() != batch->totalRecords ||
        query.value(2).toULongLong() != batch->invalidRecords)
        return failure(error, QStringLiteral("同一文件哈希的历史批次记录数不一致"));

    QHash<int, int> indexes;
    for (int i = 0; i < batch->groups.size(); ++i) indexes.insert(batch->groups[i].sourceId, i);
    // Join the persisted review, database classification and target relationship by observation ID.
    // Old duplicate imports are resolved per group by the latest human review, then batch ID.
    query.prepare(QStringLiteral("SELECT g.observation_id,g.batch_id,g.source_index,g.record_count,"
        "r.category,r.revision,r.reviewer,r.reason,r.created_at,"
        "g.db_profile_id,g.db_category,g.db_image_id,c.candidates_json,"
        "o.target_id,t.name "
        "FROM import_batches b JOIN observed_source_groups g ON g.batch_id=b.batch_id "
        "LEFT JOIN review_decisions r ON r.review_id=("
        " SELECT MAX(r2.review_id) FROM review_decisions r2 WHERE r2.observation_id=g.observation_id) "
        "LEFT JOIN classification_results c ON c.result_id=("
        " SELECT MAX(c2.result_id) FROM classification_results c2 "
        " WHERE c2.observation_id=g.observation_id AND c2.method='database') "
        "LEFT JOIN priority_target_observations o ON o.observation_id=g.observation_id "
        "LEFT JOIN priority_targets t ON t.target_id=o.target_id "
        "WHERE b.file_sha256=? "
        "ORDER BY g.source_index,COALESCE(r.review_id,0) DESC,g.batch_id DESC"));
    query.addBindValue(batch->fileSha256);
    if (!query.exec()) return failure(error, sqlError(query));
    while (query.next()) {
        const int index = indexes.value(query.value(2).toInt(), -1);
        if (index < 0) return failure(error, QStringLiteral("历史批次包含当前文件不存在的辐射源组"));
        RadiationObservedGroup &group = batch->groups[index];
        if (group.observationId) continue;
        if (query.value(3).toULongLong() != group.count)
            return failure(error, QStringLiteral("同一文件哈希的历史分组记录数不一致"));
        group.observationId = query.value(0).toLongLong();
        group.observationBatchId = query.value(1).toLongLong();
        group.reviewCategory = query.value(4).toString();
        group.reviewRevision = query.value(5).toInt();
        group.reviewer = query.value(6).toString();
        group.reviewReason = query.value(7).toString();
        group.reviewAt = query.value(8).toDateTime().toString(Qt::ISODate);
        group.targetId = query.value(13).toLongLong();
        group.targetName = query.value(14).toString();
        if (!query.value(9).isNull() && query.value(9).toInt() > 0) {
            group.hasDatabaseCandidate = true;
            group.databaseCandidate.feature.profileId = quint16(query.value(9).toUInt());
            group.databaseCandidate.feature.imageId = quint16(query.value(11).toUInt());
            group.databaseCandidate.deviceCategory = query.value(10).toString();
            const QJsonArray candidates = QJsonDocument::fromJson(query.value(12).toByteArray()).array();
            if (!candidates.isEmpty()) {
                const QJsonObject candidate = candidates.first().toObject();
                group.databaseCandidate.deviceNameZh = candidate.value(QStringLiteral("reason")).toString();
                group.databaseCandidate.rankingScore = candidate.value(QStringLiteral("score")).toDouble();
            }
            if (group.databaseCandidate.deviceNameZh.isEmpty())
                group.databaseCandidate.deviceNameZh = group.databaseCandidate.deviceCategory;
        }
    }
    for (const auto &group : batch->groups)
        if (group.observationId <= 0)
            return failure(error, QStringLiteral("历史批次缺少当前文件中的辐射源组"));
    batch->reused = true;
    if (restored) *restored = true;
    return true;
}

bool RealtimeGisMapDatabase::saveAiResult(qint64 observationId, const RadiationAiResult &result, QString *error) {
    if (error) error->clear();
    if (!requireOpen(error) || observationId <= 0 || result.model.isEmpty() || result.candidates.size() > 3)
        return failure(error, QStringLiteral("AI 结果或观测组编号无效"));
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("INSERT INTO classification_results("
        "observation_id,method,model_version,candidates_json,explanation) VALUES(?,?,?,?,?)"));
    query.addBindValue(observationId); query.addBindValue(QStringLiteral("ai"));
    query.addBindValue(result.model); query.addBindValue(aiCandidatesJson(result));
    query.addBindValue(result.explanation);
    if (!query.exec()) return failure(error, sqlError(query));
    return true;
}

bool RealtimeGisMapDatabase::imageForCategory(const QString &category, quint16 preferredImageId,
                                               quint16 *imageId, QString *deviceName, QString *error) const {
    if (imageId) *imageId = 0;
    if (deviceName) deviceName->clear();
    if (!requireOpen(error)) return false;
    if (category.isEmpty() || category == QStringLiteral("unknown")) return true;
    // 旧图片目录将舰船记作 vessel、直升机记作 aircraft；复核类别使用 ship/helicopter。
    const QString storedCategory = category == QStringLiteral("ship") ? QStringLiteral("vessel") : category;
    QSqlQuery query(m_database);
    if (category == QStringLiteral("helicopter")) {
        query.prepare(QStringLiteral("SELECT image_id,device_name_zh FROM radiation_source_device_images "
            "WHERE device_category='helicopter' OR (device_category='aircraft' "
            "AND (device_name_zh LIKE '%直升机%' OR image_file_name LIKE '%helicopter%')) "
            "ORDER BY CASE WHEN image_id=? THEN 0 ELSE 1 END,image_id LIMIT 1"));
    } else {
        query.prepare(QStringLiteral("SELECT image_id,device_name_zh FROM radiation_source_device_images "
            "WHERE device_category=? ORDER BY CASE WHEN image_id=? THEN 0 ELSE 1 END,image_id LIMIT 1"));
        query.addBindValue(storedCategory);
    }
    query.addBindValue(preferredImageId);
    if (!query.exec()) return failure(error, sqlError(query));
    if (query.next()) {
        if (imageId) *imageId = quint16(query.value(0).toUInt());
        if (deviceName) *deviceName = query.value(1).toString();
    }
    return true;
}

bool RealtimeGisMapDatabase::saveReviewDecision(const RadiationReviewDecision &decision,
                                                 int *newRevision, QString *error) {
    if (error) error->clear();
    if (!requireOpen(error) || decision.observationId <= 0 || decision.category.trimmed().isEmpty() ||
        decision.category.size() > 40 || decision.reviewer.trimmed().isEmpty() || decision.reviewer.size() > 80 ||
        decision.reason.trimmed().isEmpty() || decision.reason.size() > 2000 || decision.expectedRevision < 0)
        return failure(error, QStringLiteral("人工复核参数无效"));
    if (!m_database.transaction()) return failure(error, m_database.lastError().text());
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT review_revision,db_image_id FROM observed_source_groups WHERE observation_id=? FOR UPDATE"));
    query.addBindValue(decision.observationId);
    if (!query.exec() || !query.next()) { m_database.rollback(); return failure(error, QStringLiteral("观测组不存在")); }
    const int revision = query.value(0).toInt();
    if (revision != decision.expectedRevision) {
        m_database.rollback(); return failure(error, QStringLiteral("复核记录已被其他操作更新，请刷新后重试"));
    }
    const quint16 preferredImageId = quint16(query.value(1).toUInt());
    query.finish();
    quint16 reviewedImageId = 0;
    if (!imageForCategory(decision.category, preferredImageId,
                          &reviewedImageId, nullptr, error)) { m_database.rollback(); return false; }
    // A singly linked target follows a corrected review; shared targets need a separate reassociation.
    query.prepare(QStringLiteral("SELECT t.target_id,t.category,t.image_id FROM priority_target_observations o "
                                 "JOIN priority_targets t ON t.target_id=o.target_id "
                                 "WHERE o.observation_id=? FOR UPDATE"));
    query.addBindValue(decision.observationId);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    if (query.next()) {
        const qint64 targetId = query.value(0).toLongLong();
        const bool categoryChanged = query.value(1).toString() != decision.category;
        const bool missingImage = query.value(2).isNull();
        if (categoryChanged) {
            query.prepare(QStringLiteral("SELECT COUNT(*) FROM priority_target_observations WHERE target_id=?"));
            query.addBindValue(targetId);
            if (!query.exec() || !query.next()) { m_database.rollback(); return failure(error, sqlError(query)); }
            if (query.value(0).toInt() > 1) {
                m_database.rollback();
                return failure(error, QStringLiteral("该重点目标已关联多个观测组，需先调整目标关联后才能修改类型"));
            }
            query.prepare(QStringLiteral("UPDATE priority_targets SET category=?,image_id=? WHERE target_id=?"));
            query.addBindValue(decision.category);
            query.addBindValue(reviewedImageId ? QVariant(reviewedImageId) : QVariant());
            query.addBindValue(targetId);
            if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
        } else if (missingImage && reviewedImageId) {
            // 给旧版本留下的空图片编号补齐同类型示意图，不改动已选定的目标图片。
            query.prepare(QStringLiteral("UPDATE priority_targets SET image_id=? WHERE target_id=?"));
            query.addBindValue(reviewedImageId); query.addBindValue(targetId);
            if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
        }
    }
    query.prepare(QStringLiteral("INSERT INTO review_decisions("
        "observation_id,category,reviewer,reason,revision) VALUES(?,?,?,?,?)"));
    query.addBindValue(decision.observationId); query.addBindValue(decision.category);
    query.addBindValue(decision.reviewer); query.addBindValue(decision.reason); query.addBindValue(revision + 1);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    query.prepare(QStringLiteral("UPDATE observed_source_groups SET review_category=?,review_revision=? WHERE observation_id=?"));
    query.addBindValue(decision.category); query.addBindValue(revision + 1); query.addBindValue(decision.observationId);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    if (!m_database.commit()) { m_database.rollback(); return failure(error, m_database.lastError().text()); }
    if (newRevision) *newRevision = revision + 1;
    return true;
}

bool RealtimeGisMapDatabase::createPriorityTarget(RadiationPriorityTarget *target, QString *error) {
    if (error) error->clear();
    if (!requireOpen(error) || !target || target->observationId <= 0 || target->name.trimmed().isEmpty() ||
        target->name.size() > 120 || target->createdBy.trimmed().isEmpty() || target->createdBy.size() > 80 ||
        !QStringList{QStringLiteral("high"), QStringLiteral("medium"), QStringLiteral("low")}.contains(target->priority) ||
        target->notes.size() > 2000)
        return failure(error, QStringLiteral("重点目标参数无效"));
    if (!m_database.transaction()) return failure(error, m_database.lastError().text());
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT review_category,db_category,db_image_id FROM observed_source_groups "
                                 "WHERE observation_id=? FOR UPDATE"));
    query.addBindValue(target->observationId);
    if (!query.exec() || !query.next() || query.value(0).toString().isEmpty()) {
        m_database.rollback(); return failure(error, QStringLiteral("须先完成人工复核"));
    }
    const QString category = query.value(0).toString();
    const quint16 preferredImageId = quint16(query.value(2).toUInt());
    query.finish();
    quint16 reviewedImageId = 0;
    if (!imageForCategory(category, preferredImageId,
                          &reviewedImageId, nullptr, error)) { m_database.rollback(); return false; }
    query.prepare(QStringLiteral("INSERT INTO priority_targets(name,category,image_id,priority,notes,created_by) "
                                 "VALUES(?,?,?,?,?,?)"));
    query.addBindValue(target->name); query.addBindValue(category);
    query.addBindValue(reviewedImageId ? QVariant(reviewedImageId) : QVariant());
    query.addBindValue(target->priority);
    query.addBindValue(target->notes); query.addBindValue(target->createdBy);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    target->targetId = query.lastInsertId().toLongLong();
    query.prepare(QStringLiteral("INSERT INTO priority_target_observations(target_id,observation_id) VALUES(?,?)"));
    query.addBindValue(target->targetId); query.addBindValue(target->observationId);
    if (!query.exec()) { m_database.rollback(); return failure(error, QStringLiteral("该观测组已加入重点目标或关联失败：%1").arg(sqlError(query))); }
    if (!m_database.commit()) { m_database.rollback(); return failure(error, m_database.lastError().text()); }
    return true;
}

bool RealtimeGisMapDatabase::linkPriorityTarget(qint64 targetId, qint64 observationId, QString *error) {
    if (error) error->clear();
    if (!requireOpen(error) || targetId <= 0 || observationId <= 0)
        return failure(error, QStringLiteral("目标或观测组编号无效"));
    if (!m_database.transaction()) return failure(error, m_database.lastError().text());
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT review_category FROM observed_source_groups WHERE observation_id=? FOR UPDATE"));
    query.addBindValue(observationId);
    if (!query.exec() || !query.next() || query.value(0).toString().isEmpty()) {
        m_database.rollback(); return failure(error, QStringLiteral("观测组不存在或尚未人工复核"));
    }
    const QString reviewedCategory = query.value(0).toString();
    query.prepare(QStringLiteral("SELECT category FROM priority_targets WHERE target_id=? FOR UPDATE"));
    query.addBindValue(targetId);
    if (!query.exec() || !query.next()) { m_database.rollback(); return failure(error, QStringLiteral("重点目标不存在")); }
    if (reviewedCategory != query.value(0).toString()) {
        m_database.rollback(); return failure(error, QStringLiteral("目标与观测组的人工确认类型不一致"));
    }
    query.prepare(QStringLiteral("INSERT INTO priority_target_observations(target_id,observation_id) VALUES(?,?)"));
    query.addBindValue(targetId); query.addBindValue(observationId);
    if (!query.exec()) { m_database.rollback(); return failure(error, QStringLiteral("观测组已被关联：%1").arg(sqlError(query))); }
    if (!m_database.commit()) { m_database.rollback(); return failure(error, m_database.lastError().text()); }
    return true;
}

QJsonObject RealtimeGisMapDatabase::groupWorkflow(qint64 observationId, QString *error) const {
    if (error) error->clear();
    QJsonObject result;
    if (!requireOpen(error) || observationId <= 0) { failure(error, QStringLiteral("观测组编号无效")); return result; }
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT g.batch_id,g.source_index,g.db_category,g.db_profile_id,g.db_image_id,"
        "r.category,r.revision,r.reviewer,r.reason,r.created_at,o.target_id "
        "FROM observed_source_groups g "
        "LEFT JOIN review_decisions r ON r.review_id=("
        " SELECT MAX(r2.review_id) FROM review_decisions r2 WHERE r2.observation_id=g.observation_id) "
        "LEFT JOIN priority_target_observations o ON o.observation_id=g.observation_id "
        "WHERE g.observation_id=?"));
    query.addBindValue(observationId);
    if (!query.exec() || !query.next()) { failure(error, QStringLiteral("观测组不存在")); return result; }
    result = {{"observationId", double(observationId)}, {"batchId", double(query.value(0).toLongLong())},
              {"sourceId", query.value(1).toInt()}, {"databaseCategory", query.value(2).toString()},
              {"profileId", query.value(3).toInt()}, {"imageId", query.value(4).toInt()},
              {"reviewCategory", query.value(5).toString()}, {"reviewRevision", query.value(6).toInt()}};
    if (!query.value(5).isNull()) {
        result["reviewer"] = query.value(7).toString();
        result["reviewReason"] = query.value(8).toString();
        result["reviewAt"] = query.value(9).toDateTime().toString(Qt::ISODate);
    }
    if (!query.value(10).isNull()) result["targetId"] = double(query.value(10).toLongLong());
    query.finish();
    quint16 effectiveImageId = 0;
    QString effectiveImageName;
    const QString effectiveCategory = result["reviewCategory"].toString().isEmpty() ?
        result["databaseCategory"].toString() : result["reviewCategory"].toString();
    if (!imageForCategory(effectiveCategory, quint16(result["imageId"].toInt()),
                          &effectiveImageId, &effectiveImageName, error)) return QJsonObject();
    result["effectiveImageId"] = int(effectiveImageId);
    result["effectiveImageName"] = effectiveImageName;
    query.prepare(QStringLiteral("SELECT model_version,candidates_json,explanation,created_at "
        "FROM classification_results WHERE observation_id=? AND method='ai' ORDER BY result_id DESC LIMIT 1"));
    query.addBindValue(observationId);
    if (!query.exec()) { failure(error, sqlError(query)); return QJsonObject(); }
    if (query.next()) {
        result["aiModel"] = query.value(0).toString();
        result["aiCandidates"] = QJsonDocument::fromJson(query.value(1).toByteArray()).array();
        result["aiExplanation"] = query.value(2).toString();
        result["aiAt"] = query.value(3).toDateTime().toString(Qt::ISODate);
    }
    query.prepare(QStringLiteral("SELECT revision,category,reviewer,reason,created_at FROM review_decisions "
                                 "WHERE observation_id=? ORDER BY review_id DESC LIMIT 20"));
    query.addBindValue(observationId);
    if (!query.exec()) { failure(error, sqlError(query)); return QJsonObject(); }
    QJsonArray history;
    while (query.next()) history.append(QJsonObject{{"revision", query.value(0).toInt()},
        {"category", query.value(1).toString()}, {"reviewer", query.value(2).toString()},
        {"reason", query.value(3).toString()}, {"at", query.value(4).toDateTime().toString(Qt::ISODate)}});
    result["reviewHistory"] = history;
    result["effectiveCategory"] = result["reviewCategory"].toString().isEmpty() ?
        result["databaseCategory"] : result["reviewCategory"];
    return result;
}

QJsonArray RealtimeGisMapDatabase::priorityTargets(QString *error) const {
    if (error) error->clear();
    QJsonArray targets;
    if (!requireOpen(error)) return targets;
    QSqlQuery query(m_database);
    if (!query.exec(QStringLiteral("SELECT t.target_id,t.name,t.category,t.image_id,t.priority,t.notes,"
        "t.created_by,t.created_at,COUNT(o.observation_id) "
        "FROM priority_targets t LEFT JOIN priority_target_observations o ON o.target_id=t.target_id "
        "GROUP BY t.target_id ORDER BY t.target_id DESC LIMIT 500"))) {
        failure(error, sqlError(query)); return QJsonArray();
    }
    while (query.next()) targets.append(QJsonObject{
        {"targetId", double(query.value(0).toLongLong())}, {"name", query.value(1).toString()},
        {"category", query.value(2).toString()}, {"imageId", query.value(3).toInt()},
        {"priority", query.value(4).toString()}, {"notes", query.value(5).toString()},
        {"createdBy", query.value(6).toString()}, {"createdAt", query.value(7).toDateTime().toString(Qt::ISODate)},
        {"observationCount", query.value(8).toInt()}});
    return targets;
}

QJsonArray RealtimeGisMapDatabase::priorityTargetsForFile(const QString &fileSha256, QString *error) const {
    if (error) error->clear();
    QJsonArray targets;
    if (!requireOpen(error) || fileSha256.size() != 64) {
        failure(error, QStringLiteral("请先读取有效的辐射源文件")); return targets;
    }
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "SELECT t.target_id,t.name,t.category,t.image_id,t.priority,t.notes,t.created_by,t.created_at,"
        "COUNT(DISTINCT g.source_index),"
        "(SELECT COUNT(*) FROM priority_target_observations all_o WHERE all_o.target_id=t.target_id) "
        "FROM priority_targets t "
        "JOIN priority_target_observations o ON o.target_id=t.target_id "
        "JOIN observed_source_groups g ON g.observation_id=o.observation_id "
        "JOIN import_batches b ON b.batch_id=g.batch_id "
        "WHERE b.file_sha256=? GROUP BY t.target_id ORDER BY t.target_id DESC"));
    query.addBindValue(fileSha256);
    if (!query.exec()) { failure(error, sqlError(query)); return {}; }
    while (query.next()) targets.append(QJsonObject{
        {"targetId", double(query.value(0).toLongLong())}, {"name", query.value(1).toString()},
        {"category", query.value(2).toString()}, {"imageId", query.value(3).toInt()},
        {"priority", query.value(4).toString()}, {"notes", query.value(5).toString()},
        {"createdBy", query.value(6).toString()},
        {"createdAt", query.value(7).toDateTime().toString(Qt::ISODate)},
        {"fileObservationCount", query.value(8).toInt()}, {"observationCount", query.value(9).toInt()}});
    return targets;
}

bool RealtimeGisMapDatabase::updatePriorityTarget(const RadiationPriorityTargetEdit &edit, QString *error) {
    if (error) error->clear();
    if (!requireOpen(error) || edit.targetId <= 0 || edit.fileSha256.size() != 64 ||
        edit.name.trimmed().isEmpty() || edit.name.size() > 120 || edit.notes.size() > 2000 ||
        edit.editor.trimmed().isEmpty() || edit.editor.size() > 80 ||
        edit.reason.trimmed().isEmpty() || edit.reason.size() > 2000 ||
        !QStringList{QStringLiteral("high"), QStringLiteral("medium"), QStringLiteral("low")}.contains(edit.priority))
        return failure(error, QStringLiteral("重点目标修改参数无效"));
    if (!ensureWorkflowSchema(error)) return false;
    if (!m_database.transaction()) return failure(error, m_database.lastError().text());
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT name,priority,notes FROM priority_targets WHERE target_id=? FOR UPDATE"));
    query.addBindValue(edit.targetId);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    if (!query.next()) {
        m_database.rollback(); return failure(error, QStringLiteral("重点目标不存在"));
    }
    const QString oldName = query.value(0).toString();
    const QString oldPriority = query.value(1).toString();
    const QString oldNotes = query.value(2).toString();
    if (oldName != edit.expectedName || oldPriority != edit.expectedPriority || oldNotes != edit.expectedNotes) {
        m_database.rollback(); return failure(error, QStringLiteral("重点目标已被其他操作修改，请刷新后重试"));
    }
    query.prepare(QStringLiteral("SELECT 1 FROM priority_target_observations o "
        "JOIN observed_source_groups g ON g.observation_id=o.observation_id "
        "JOIN import_batches b ON b.batch_id=g.batch_id "
        "WHERE o.target_id=? AND b.file_sha256=? LIMIT 1"));
    query.addBindValue(edit.targetId); query.addBindValue(edit.fileSha256);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    if (!query.next()) {
        m_database.rollback(); return failure(error, QStringLiteral("该重点目标不属于当前打开的文件"));
    }
    if (oldName == edit.name && oldPriority == edit.priority && oldNotes == edit.notes) {
        m_database.rollback(); return failure(error, QStringLiteral("目标资料没有变化"));
    }
    query.prepare(QStringLiteral("UPDATE priority_targets SET name=?,priority=?,notes=? WHERE target_id=?"));
    query.addBindValue(edit.name); query.addBindValue(edit.priority);
    query.addBindValue(edit.notes); query.addBindValue(edit.targetId);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    query.prepare(QStringLiteral("INSERT INTO priority_target_edits("
        "target_id,previous_name,new_name,previous_priority,new_priority,previous_notes,new_notes,editor,reason) "
        "VALUES(?,?,?,?,?,?,?,?,?)"));
    query.addBindValue(edit.targetId); query.addBindValue(oldName); query.addBindValue(edit.name);
    query.addBindValue(oldPriority); query.addBindValue(edit.priority);
    query.addBindValue(oldNotes); query.addBindValue(edit.notes);
    query.addBindValue(edit.editor); query.addBindValue(edit.reason);
    if (!query.exec()) { m_database.rollback(); return failure(error, sqlError(query)); }
    if (!m_database.commit()) { m_database.rollback(); return failure(error, m_database.lastError().text()); }
    return true;
}

QJsonObject RealtimeGisMapDatabase::groupAiInput(qint64 observationId, QString *error) const {
    if (error) error->clear();
    if (!requireOpen(error) || observationId <= 0) { failure(error, QStringLiteral("观测组编号无效")); return {}; }
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT source_index,record_count,located_count,first_toa,last_toa,"
        "rf_mhz,pw_ns,pri_ns,doa_az_deg,doa_el_deg,center_lon,center_lat,track_summary_json,"
        "db_category FROM observed_source_groups WHERE observation_id=?"));
    query.addBindValue(observationId);
    if (!query.exec() || !query.next()) { failure(error, QStringLiteral("观测组不存在")); return {}; }
    const QJsonDocument track = QJsonDocument::fromJson(query.value(12).toByteArray());
    QJsonObject result{{"sourceId", query.value(0).toInt()}, {"count", double(query.value(1).toLongLong())},
            {"located", double(query.value(2).toLongLong())}, {"firstToa", double(query.value(3).toLongLong())},
            {"lastToa", double(query.value(4).toLongLong())}, {"rfMHz", query.value(5).toDouble()},
            {"pwNs", query.value(6).toDouble()}, {"priNs", query.value(7).toDouble()},
            {"doaAz", query.value(8).toDouble()}, {"doaEl", query.value(9).toDouble()},
            {"trackSummary", track.isObject() ? track.object().value(QStringLiteral("points")) : QJsonValue(track.array())},
            {"statistics", track.isObject() ? track.object().value(QStringLiteral("statistics")) : QJsonValue(QJsonObject{})},
            {"databaseCandidate", query.value(13).toString()}};
    if (!query.value(10).isNull() && !query.value(11).isNull()) {
        result["centerLon"] = query.value(10).toDouble();
        result["centerLat"] = query.value(11).toDouble();
    }
    return result;
}
