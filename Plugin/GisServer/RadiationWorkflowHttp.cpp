#include "HttpServer.h"
#include "RadiationAiClassifier.h"
#include "RadiationFileImporter.h"
#include "RadiationBackendConfig.h"
#include "realtimegismapdatabase.h"
#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QUrlQuery>
#include <QtConcurrent>

namespace { QMutex radiationImportMutex; }

void HttpServer::handleRadiationImport(QTcpSocket *socket, bool bundledSample)
{
    const quint64 serial = ++m_radiationImportSerial;
    const QString path = bundledSample ? m_radiationBinaryPath :
        QFileDialog::getOpenFileName(QApplication::activeWindow(), QStringLiteral("选择 RadiationSourceDesc 文件"),
                                     QString(), QStringLiteral("辐射源文件 (*.bin *.dat);;所有文件 (*)"));
    if (path.isEmpty()) {
        sendResponse(socket, 400, {{"error", bundledSample ? QStringLiteral("项目样例文件不存在") :
                                                QStringLiteral("已取消文件选择")}}, false);
        return;
    }
    if (!QFileInfo(path).isFile()) {
        sendResponse(socket, 404, {{"error", QStringLiteral("辐射源文件不存在")}}, false);
        return;
    }
    const GisDatabaseConfig config = radiationDatabaseConfig();
    auto *watcher = new QFutureWatcher<RadiationImportOutcome>(this);
    QPointer<QTcpSocket> guardedSocket(socket);
    connect(watcher, &QFutureWatcher<RadiationImportOutcome>::finished, this, [this, watcher, guardedSocket, serial]() {
        const RadiationImportOutcome outcome = watcher->result();
        watcher->deleteLater();
        if (!guardedSocket) return;
        if (!outcome.error.isEmpty()) {
            sendResponse(guardedSocket, 503, {{"error", outcome.error}}, false);
            return;
        }
        if (serial == m_radiationImportSerial) m_radiationRawBatch = outcome.batch;
        sendResponse(guardedSocket, 200, RadiationFileImporter::toJson(outcome.batch), false);
    });
    watcher->setFuture(QtConcurrent::run([path, config]() {
        RadiationImportOutcome outcome;
        outcome.batch = RadiationFileImporter::parseFile(path, &outcome.error);
        if (!outcome.error.isEmpty()) return outcome;
        // Serialize same-process imports so a double click cannot create two batches for one SHA-256.
        QMutexLocker importLock(&radiationImportMutex);
        RealtimeGisMapDatabase database;
        if (!database.open(config, &outcome.error)) return outcome;
        bool restored = false;
        if (!database.restoreImportBatch(&outcome.batch, &restored, &outcome.error)) return outcome;
        if (restored) return outcome;
        if (!database.ensureSchema(&outcome.error)) return outcome;
        for (auto &group : outcome.batch.groups) {
            QHash<int, int> hits;
            QHash<int, double> scores;
            QHash<int, GisRadiationMatch> candidates;
            for (const auto &observation : group.matchObservations) {
                const auto matches = database.matchRadiation(observation, 1, false, &outcome.error);
                if (!outcome.error.isEmpty()) return outcome;
                ++group.testedObservations;
                if (matches.isEmpty()) continue;
                const int profileId = matches.first().feature.profileId;
                ++hits[profileId]; scores[profileId] += matches.first().rankingScore;
                candidates[profileId] = matches.first();
            }
            int bestId = 0;
            for (auto it = hits.cbegin(); it != hits.cend(); ++it)
                if (!bestId || it.value() > hits.value(bestId) ||
                    (it.value() == hits.value(bestId) && scores.value(it.key()) > scores.value(bestId)))
                    bestId = it.key();
            if (bestId) {
                group.hasDatabaseCandidate = true;
                group.databaseCandidate = candidates.value(bestId);
                group.databaseCandidate.rankingScore = scores.value(bestId) / hits.value(bestId);
                group.matchedObservations = hits.value(bestId);
            }
        }
        database.saveImportBatch(&outcome.batch, &outcome.error);
        return outcome;
    }));
}

void HttpServer::handleRadiationWorkflow(QTcpSocket *socket, const QString &queryString)
{
    bool valid = false;
    const qint64 id = QUrlQuery(queryString).queryItemValue(QStringLiteral("observationId")).toLongLong(&valid);
    if (!valid || id <= 0) { sendResponse(socket, 400, {{"error", "invalid observationId"}}, false); return; }
    RealtimeGisMapDatabase database;
    QString error;
    if (!database.open(radiationDatabaseConfig(), &error)) {
        sendResponse(socket, 503, {{"error", error}}, false); return;
    }
    const QJsonObject result = database.groupWorkflow(id, &error);
    sendResponse(socket, error.isEmpty() ? 200 : 404, error.isEmpty() ? result : QJsonObject{{"error", error}}, false);
}

void HttpServer::handleRadiationAi(QTcpSocket *socket, const QString &body)
{
    const QJsonObject input = QJsonDocument::fromJson(body.toUtf8()).object();
    const qint64 id = qint64(input.value(QStringLiteral("observationId")).toDouble());
    if (id <= 0) { sendResponse(socket, 400, {{"error", "invalid observationId"}}, false); return; }
    RealtimeGisMapDatabase database;
    QString error;
    if (!database.open(radiationDatabaseConfig(), &error)) {
        sendResponse(socket, 503, {{"error", error}}, false); return;
    }
    const QJsonObject features = database.groupAiInput(id, &error);
    if (!error.isEmpty()) { sendResponse(socket, 404, {{"error", error}}, false); return; }
    QPointer<QTcpSocket> guardedSocket(socket);
    m_radiationAiClassifier->classify(features, [this, guardedSocket, id](const RadiationAiResult &result,
                                                                         const QString &aiError) {
        if (!guardedSocket) return;
        if (!aiError.isEmpty()) { sendResponse(guardedSocket, 502, {{"error", aiError}}, false); return; }
        RealtimeGisMapDatabase store;
        QString error;
        if (!store.open(radiationDatabaseConfig(), &error) || !store.saveAiResult(id, result, &error)) {
            sendResponse(guardedSocket, 503, {{"error", error}}, false); return;
        }
        const QJsonObject workflow = store.groupWorkflow(id, &error);
        sendResponse(guardedSocket, error.isEmpty() ? 200 : 503,
                     error.isEmpty() ? workflow : QJsonObject{{"error", error}}, false);
    });
}

void HttpServer::handleRadiationReview(QTcpSocket *socket, const QString &body)
{
    const QJsonObject input = QJsonDocument::fromJson(body.toUtf8()).object();
    RadiationReviewDecision decision;
    decision.observationId = qint64(input.value(QStringLiteral("observationId")).toDouble());
    decision.category = input.value(QStringLiteral("category")).toString().trimmed();
    decision.reviewer = input.value(QStringLiteral("reviewer")).toString().trimmed();
    decision.reason = input.value(QStringLiteral("reason")).toString().trimmed();
    decision.expectedRevision = input.value(QStringLiteral("expectedRevision")).toInt(-1);
    const QStringList allowed{QStringLiteral("aircraft"), QStringLiteral("ship"), QStringLiteral("uav"),
        QStringLiteral("usv"), QStringLiteral("helicopter"), QStringLiteral("satellite"),
        QStringLiteral("ground_radar"), QStringLiteral("unknown")};
    if (!allowed.contains(decision.category)) {
        sendResponse(socket, 400, {{"error", QStringLiteral("无效的设备类型")}}, false); return;
    }
    RealtimeGisMapDatabase database;
    QString error;
    int revision = 0;
    if (!database.open(radiationDatabaseConfig(), &error) ||
        !database.saveReviewDecision(decision, &revision, &error)) {
        sendResponse(socket, 409, {{"error", error}}, false); return;
    }
    const QJsonObject workflow = database.groupWorkflow(decision.observationId, &error);
    sendResponse(socket, error.isEmpty() ? 200 : 503,
                 error.isEmpty() ? workflow : QJsonObject{{"error", error}}, false);
}

void HttpServer::handlePriorityTargets(QTcpSocket *socket, const QString &method, const QString &body,
                                       const QString &queryString)
{
    RealtimeGisMapDatabase database;
    QString error;
    if (!database.open(radiationDatabaseConfig(), &error) || !database.ensureWorkflowSchema(&error)) {
        sendResponse(socket, 503, {{"error", error}}, false); return;
    }
    if (method == QStringLiteral("GET")) {
        const QString sha256 = QUrlQuery(queryString).queryItemValue(QStringLiteral("sha256"));
        const QJsonArray targets = sha256.isEmpty() ? database.priorityTargets(&error) :
                                                   database.priorityTargetsForFile(sha256, &error);
        sendResponse(socket, error.isEmpty() ? 200 : 503,
                     error.isEmpty() ? QJsonObject{{"targets", targets}} : QJsonObject{{"error", error}}, false);
        return;
    }
    const QJsonObject input = QJsonDocument::fromJson(body.toUtf8()).object();
    RadiationPriorityTarget target;
    target.observationId = qint64(input.value(QStringLiteral("observationId")).toDouble());
    target.name = input.value(QStringLiteral("name")).toString().trimmed();
    target.priority = input.value(QStringLiteral("priority")).toString();
    target.notes = input.value(QStringLiteral("notes")).toString().trimmed();
    target.createdBy = input.value(QStringLiteral("createdBy")).toString().trimmed();
    if (!database.createPriorityTarget(&target, &error)) {
        sendResponse(socket, 409, {{"error", error}}, false); return;
    }
    sendResponse(socket, 200, {{"targetId", double(target.targetId)},
                               {"observationId", double(target.observationId)}}, false);
}

void HttpServer::handleRadiationRawPage(QTcpSocket *socket, const QString &queryString)
{
    const QUrlQuery query(queryString);
    bool sourceOk = false, pageOk = false, sizeOk = false, batchOk = false;
    const int sourceId = query.queryItemValue(QStringLiteral("sourceId")).toInt(&sourceOk);
    const int page = query.queryItemValue(QStringLiteral("page")).toInt(&pageOk);
    const int pageSize = query.queryItemValue(QStringLiteral("pageSize")).toInt(&sizeOk);
    const qint64 batchId = query.queryItemValue(QStringLiteral("batchId")).toLongLong(&batchOk);
    const QString sha256 = query.queryItemValue(QStringLiteral("sha256"));
    if (!sourceOk || sourceId < 1 || sourceId > 65535 || !pageOk || page < 1 ||
        !sizeOk || pageSize < 1 || pageSize > 200 || !batchOk || batchId <= 0 || sha256.size() != 64) {
        sendResponse(socket, 400, {{"error", QStringLiteral("原始记录查询参数无效")}}, false);
        return;
    }
    if (m_radiationRawBatch.batchId != batchId || m_radiationRawBatch.fileSha256 != sha256) {
        sendResponse(socket, 409, {{"error", QStringLiteral("当前打开的文件已改变，请重新读取辐射源文件")}}, false);
        return;
    }
    const RadiationImportBatch batch = m_radiationRawBatch;
    auto *watcher = new QFutureWatcher<QPair<QJsonObject, QString>>(this);
    QPointer<QTcpSocket> guardedSocket(socket);
    connect(watcher, &QFutureWatcher<QPair<QJsonObject, QString>>::finished, this,
            [this, watcher, guardedSocket]() {
        const auto result = watcher->result();
        watcher->deleteLater();
        if (guardedSocket) sendResponse(guardedSocket, result.second.isEmpty() ? 200 : 409,
                                       result.second.isEmpty() ? result.first : QJsonObject{{"error", result.second}}, false);
    });
    watcher->setFuture(QtConcurrent::run([batch, sourceId, page, pageSize]() {
        QString error;
        const QJsonObject data = RadiationFileImporter::rawPage(batch, quint16(sourceId), page, pageSize, &error);
        return qMakePair(data, error);
    }));
}

void HttpServer::handlePriorityTargetUpdate(QTcpSocket *socket, const QString &body)
{
    const QJsonObject input = QJsonDocument::fromJson(body.toUtf8()).object();
    RadiationPriorityTargetEdit edit;
    edit.targetId = qint64(input.value(QStringLiteral("targetId")).toDouble());
    edit.fileSha256 = input.value(QStringLiteral("fileSha256")).toString();
    edit.name = input.value(QStringLiteral("name")).toString().trimmed();
    edit.priority = input.value(QStringLiteral("priority")).toString();
    edit.notes = input.value(QStringLiteral("notes")).toString().trimmed();
    edit.editor = input.value(QStringLiteral("editor")).toString().trimmed();
    edit.reason = input.value(QStringLiteral("reason")).toString().trimmed();
    edit.expectedName = input.value(QStringLiteral("expectedName")).toString();
    edit.expectedPriority = input.value(QStringLiteral("expectedPriority")).toString();
    edit.expectedNotes = input.value(QStringLiteral("expectedNotes")).toString();
    RealtimeGisMapDatabase database;
    QString error;
    if (!database.open(radiationDatabaseConfig(), &error)) {
        sendResponse(socket, 503, {{"error", error}}, false); return;
    }
    if (!database.updatePriorityTarget(edit, &error)) {
        sendResponse(socket, 409, {{"error", error}}, false); return;
    }
    const QJsonArray targets = database.priorityTargetsForFile(edit.fileSha256, &error);
    sendResponse(socket, error.isEmpty() ? 200 : 503,
                 error.isEmpty() ? QJsonObject{{"targets", targets}} : QJsonObject{{"error", error}}, false);
}

void HttpServer::handlePriorityTargetLink(QTcpSocket *socket, const QString &body)
{
    const QJsonObject input = QJsonDocument::fromJson(body.toUtf8()).object();
    const qint64 targetId = qint64(input.value(QStringLiteral("targetId")).toDouble());
    const qint64 observationId = qint64(input.value(QStringLiteral("observationId")).toDouble());
    RealtimeGisMapDatabase database;
    QString error;
    if (!database.open(radiationDatabaseConfig(), &error) ||
        !database.linkPriorityTarget(targetId, observationId, &error)) {
        sendResponse(socket, 409, {{"error", error}}, false); return;
    }
    sendResponse(socket, 200, {{"targetId", double(targetId)}, {"observationId", double(observationId)}}, false);
}
