#ifndef HTTPSERVER_H
#define HTTPSERVER_H

#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QHash>
#include "RadiationWorkflowTypes.h"

class AiChatService;
class RadiationAiClassifier;

class HttpServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit HttpServer(QObject *parent = nullptr);
    void start(quint16 port = 9090);
    void setStaticRootDir(const QString &dirPath);
    void setSatelliteDb(QHash<int, QJsonObject> *db) { m_satelliteDb = db; }

    void setOmmFilePath(const QString &path);
    QByteArray ommCache() const { return m_ommCache; }

signals:
    void keepTrackFetchRequested();

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private:
    void handleRequest(QTcpSocket *socket, const QByteArray &requestData);
    void handlePostData(QTcpSocket *socket, const QString &body);
    void handlePing(QTcpSocket *socket);
    void handleClear(QTcpSocket *socket);
    void handleSatelliteQuery(QTcpSocket *socket, const QString &queryString);
    void handleSatelliteBatch(QTcpSocket *socket, const QString &body);
    void handleCatalog(QTcpSocket *socket);
    void handleKeepTrackFetch(QTcpSocket *socket);
    void handleAiChat(QTcpSocket *socket, const QString &body);
    void handleRadiationMeta(QTcpSocket *socket);
    void handleRadiationPoints(QTcpSocket *socket, const QString &queryString);
    /** 按图片编号从数据库取出原始图片供右侧详情面板显示。 */
    void handleRadiationImage(QTcpSocket *socket, const QString &queryString);
    /** Open the native file chooser or import the bundled sample, then parse and save in a worker. */
    void handleRadiationImport(QTcpSocket *socket, bool bundledSample);
    /** Read one page of original RadiationSourceDesc values from the active imported file. */
    void handleRadiationRawPage(QTcpSocket *socket, const QString &queryString);
    /** Start AI classification for one saved group; save suggestions asynchronously. */
    void handleRadiationAi(QTcpSocket *socket, const QString &body);
    /** Read one group's DB/AI/human workflow state. */
    void handleRadiationWorkflow(QTcpSocket *socket, const QString &queryString);
    /** Append a human decision to the database. */
    void handleRadiationReview(QTcpSocket *socket, const QString &body);
    /** List all or current-file targets, or create a reviewed priority target. */
    void handlePriorityTargets(QTcpSocket *socket, const QString &method, const QString &body,
                               const QString &queryString);
    /** Validate and save an edit to a target linked to the opened file. */
    void handlePriorityTargetUpdate(QTcpSocket *socket, const QString &body);
    /** Link a reviewed observation to an existing same-type target after user choice. */
    void handlePriorityTargetLink(QTcpSocket *socket, const QString &body);
    /** 发送数据库图片的二进制响应。 */
    void sendRadiationImage(QTcpSocket *socket, const QByteArray &body, const QByteArray &mimeType);
    void sendBinaryResponse(QTcpSocket *socket, const QByteArray &body);
    void sendResponse(QTcpSocket *socket, int statusCode, const QJsonObject &json, bool isCors);
    void sendMission(QTcpSocket *socket, int statusCode, const QJsonObject &json);
    void serveStaticFile(QTcpSocket *socket, const QString &path);
    QString getMimeType(const QString &filePath);

    QString m_staticRoot;
    QString m_radiationBinaryPath;
    QString m_radiationManifestPath;
    RadiationImportBatch m_radiationRawBatch;
    quint64 m_radiationImportSerial = 0;
    QByteArray m_ommCache;
    QHash<int, QJsonObject> *m_satelliteDb = nullptr;
    AiChatService *m_aiChatService = nullptr;
    RadiationAiClassifier *m_radiationAiClassifier = nullptr;
};

#endif // HTTPSERVER_H
