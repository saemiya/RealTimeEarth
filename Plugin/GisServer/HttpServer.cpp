#include "HttpServer.h"
#include "AiChatService.h"
#include "realtimegismapdatabase.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QJsonParseError>
#include <QUrlQuery>
#include <QVector>
#include <QSettings>
#include <cmath>

HttpServer::HttpServer(QObject *parent)
    : QTcpServer(parent),
      m_aiChatService(new AiChatService(this))
{
}

void HttpServer::start(quint16 port)
{
    if (listen(QHostAddress::LocalHost, port))
    {
        qDebug() << "[HTTP] server started: http://localhost:" << port;
    }
    else
    {
        qDebug() << "[HTTP] start failed:" << errorString();
    }
}

void HttpServer::setOmmFilePath(const QString &path)
{
    QFile file(path);
    if (!file.exists())
    {
        qWarning() << "[HTTP] OMM file does not exist:" << path;
        return;
    }
    if (!file.open(QIODevice::ReadOnly))
    {
        qWarning() << "[HTTP] cannot open OMM file:" << path;
        return;
    }
    m_ommCache = file.readAll();
    file.close();
    qDebug() << "[HTTP] OMM loaded into cache:" << path << "size:" << m_ommCache.size() << "bytes";
}

void HttpServer::setStaticRootDir(const QString &dirPath)
{
    m_staticRoot = QDir::cleanPath(dirPath);
    // Main 的上级 data 目录保存 348 字节定长记录，绝不作为静态文件直接暴露。
    QDir parent(m_staticRoot);
    m_radiationBinaryPath = QDir::cleanPath(parent.filePath("../data/radiation_sources_desc.bin"));
    m_radiationManifestPath = QDir::cleanPath(parent.filePath("../data/radiation_sources_manifest.json"));
    qDebug() << "[HTTP] static root:" << m_staticRoot;
}

void HttpServer::incomingConnection(qintptr socketDescriptor)
{
    auto *socket = new QTcpSocket(this);
    socket->setSocketDescriptor(socketDescriptor);
    socket->setReadBufferSize(16 * 1024 * 1024);

    auto *buffer = new QByteArray();
    bool *handled = new bool(false);

    connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, handled]()
            {
                if (*handled) return;
                buffer->append(socket->readAll());
                int headerEnd = buffer->indexOf("\r\n\r\n");
                if (headerEnd == -1) return;

                int contentLength = 0;
                QString header = QString::fromUtf8(buffer->left(headerEnd));
                for (const QString &line : header.split("\r\n"))
                {
                    if (line.startsWith("Content-Length:", Qt::CaseInsensitive))
                    {
                        contentLength = line.mid(15).trimmed().toInt();
                        break;
                    }
                }

                int totalNeeded = headerEnd + 4 + contentLength;
                if (buffer->size() < totalNeeded) return;

                *handled = true;
                QByteArray request = *buffer;
                delete buffer;
                handleRequest(socket, request);
            });

    connect(socket, &QTcpSocket::disconnected, this, [buffer, handled, socket]()
            {
                if (!*handled) delete buffer;
                delete handled;
                socket->deleteLater();
            });
}

void HttpServer::handleRequest(QTcpSocket *socket, const QByteArray &data)
{
    QString request = QString::fromUtf8(data);

    QString method;
    QString path;
    QString body;

    QStringList lines = request.split("\r\n");
    if (!lines.isEmpty())
    {
        QStringList firstLine = lines[0].split(" ");
        if (firstLine.size() >= 2)
        {
            method = firstLine[0];
            path = firstLine[1];
        }
    }

    QString queryString;
    int qi = path.indexOf('?');
    if (qi != -1)
    {
        queryString = path.mid(qi + 1);
        path = path.left(qi);
    }

    int bodyIndex = request.indexOf("\r\n\r\n");
    if (bodyIndex != -1)
    {
        body = request.mid(bodyIndex + 4);
    }

    if (method == "OPTIONS")
    {
        sendResponse(socket, 200, QJsonObject{}, true);
        return;
    }

    if (path == "/api/data" && method == "POST")
    {
        handlePostData(socket, body);
    }
    else if (path == "/api/ping")
    {
        handlePing(socket);
    }
    else if (path == "/api/clear")
    {
        handleClear(socket);
    }
    else if (path == "/api/satellite" && method == "GET")
    {
        handleSatelliteQuery(socket, queryString);
    }
    else if (path == "/api/satellites" && method == "POST")
    {
        handleSatelliteBatch(socket, body);
    }
    else if (path == "/api/catalog" && method == "GET")
    {
        handleCatalog(socket);
    }
    else if (path == "/api/keeptrack/fetch" && (method == "POST" || method == "GET"))
    {
        handleKeepTrackFetch(socket);
    }
    else if (path == "/api/ai/chat" && method == "POST")
    {
        handleAiChat(socket, body);
    }
    else if (path == "/api/radiation/meta" && method == "GET")
    {
        handleRadiationMeta(socket);
    }
    else if (path == "/api/radiation/points" && method == "GET")
    {
        handleRadiationPoints(socket, queryString);
    }
    else if (path == "/api/radiation/classify" && method == "POST")
    {
        handleRadiationClassify(socket, body);
    }
    else if (path == "/api/radiation/image" && method == "GET")
    {
        handleRadiationImage(socket, queryString);
    }
    else
    {
        serveStaticFile(socket, path);
    }
}

namespace {
// 从未提交的本地 INI 或进程环境读取连接参数，避免在前端或源码中暴露密码。
GisDatabaseConfig radiationDatabaseConfig() {
    QSettings settings(QDir(QCoreApplication::applicationDirPath())
                           .filePath(QStringLiteral("Config/IniConfig.ini")), QSettings::IniFormat);
    settings.setIniCodec("UTF-8");
    GisDatabaseConfig config;
    config.host = settings.value(QStringLiteral("DatabaseConfig/Host"), config.host).toString().trimmed();
    config.port = quint16(settings.value(QStringLiteral("DatabaseConfig/Port"), config.port).toUInt());
    config.databaseName = settings.value(QStringLiteral("DatabaseConfig/Database"),
                                         config.databaseName).toString().trimmed();
    config.userName = qEnvironmentVariable("GIS_DB_USER");
    if (config.userName.isEmpty())
        config.userName = settings.value(QStringLiteral("DatabaseConfig/User"),
                                         QStringLiteral("root")).toString().trimmed();
    config.password = qEnvironmentVariable("GIS_DB_PASSWORD");
    if (config.password.isEmpty())
        config.password = settings.value(QStringLiteral("DatabaseConfig/Password")).toString();
    return config;
}

quint16 readBe16(const char *p) {
    return (quint16(quint8(p[0])) << 8) | quint8(p[1]);
}
quint32 readBe32(const char *p) {
    return (quint32(quint8(p[0])) << 24) | (quint32(quint8(p[1])) << 16) |
           (quint32(quint8(p[2])) << 8) | quint8(p[3]);
}
void appendLe32(QByteArray &out, quint32 value) {
    for (int i = 0; i < 4; ++i) out.append(char((value >> (8 * i)) & 0xff));
}
bool validRadiationManifest(const QJsonObject &meta, qint64 binarySize) {
    const QJsonArray sources = meta.value("sources").toArray();
    if (meta.value("recordSize").toInt() != 348 || meta.value("sourceCount").toInt() != 32 ||
        sources.size() != 32) return false;
    int cursor = 0;
    for (int i = 0; i < sources.size(); ++i) {
        const QJsonObject source = sources.at(i).toObject();
        const int count = source.value("count").toInt();
        if (source.value("id").toInt() != i + 1 || source.value("startRecord").toInt() != cursor ||
            count < 12 || count > 30) return false;
        cursor += count;
    }
    return cursor == meta.value("totalRecords").toInt() && binarySize == qint64(cursor) * 348;
}
}

void HttpServer::handleRadiationClassify(QTcpSocket *socket, const QString &body)
{
    if (body.toUtf8().size() > 256 * 1024) {
        sendResponse(socket, 413, {{"error", "classification request is too large"}}, false);
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(body.toUtf8());
    const QJsonArray groups = document.object().value(QStringLiteral("groups")).toArray();
    if (!document.isObject() || groups.isEmpty() || groups.size() > 64) {
        sendResponse(socket, 400, {{"error", "groups must contain 1 to 64 items"}}, false);
        return;
    }

    RealtimeGisMapDatabase database;
    QString error;
    if (!database.open(radiationDatabaseConfig(), &error)) {
        sendResponse(socket, 503, {{"error", QStringLiteral("辐射源数据库连接失败：%1").arg(error)}}, false);
        return;
    }

    QJsonArray results;
    for (const QJsonValue &groupValue : groups) {
        const QJsonObject group = groupValue.toObject();
        const int sourceId = group.value(QStringLiteral("id")).toInt();
        const QJsonArray observations = group.value(QStringLiteral("observations")).toArray();
        if (sourceId < 1 || sourceId > 65535 || observations.isEmpty() || observations.size() > 8) {
            sendResponse(socket, 400, {{"error", "invalid source id or observations"}}, false);
            return;
        }

        // 以多条代表观测的命中次数选择特征；组号不参与匹配，避免演示数据误认。
        struct Candidate {
            GisRadiationMatch match;
            int hits = 0;
            double scoreSum = 0;
        };
        QHash<int, Candidate> candidates;
        int tested = 0;
        for (const QJsonValue &value : observations) {
            const QJsonObject item = value.toObject();
            const double rf = item.value(QStringLiteral("rfMHz")).toDouble(-1);
            const double pw = item.value(QStringLiteral("pwNs")).toDouble(-1);
            const double pri = item.value(QStringLiteral("priNs")).toDouble(-1);
            const double az = item.value(QStringLiteral("doaAz")).toDouble(-1000);
            const double el = item.value(QStringLiteral("doaEl")).toDouble(-1000);
            if (!std::isfinite(rf) || !std::isfinite(pw) || !std::isfinite(pri) ||
                !std::isfinite(az) || !std::isfinite(el) || rf < 0 || pw < 0 || pri < 0 ||
                std::floor(pw) != pw || std::floor(pri) != pri ||
                pw > 4294967295.0 || pri > 4294967295.0 || el < -90 || el > 90) {
                sendResponse(socket, 400, {{"error", "invalid radiation observation"}}, false);
                return;
            }
            GisRadiationObservation observation;
            observation.rfMhz = rf;
            observation.pwNs = quint64(pw);
            observation.priNs = quint64(pri);
            observation.doaAzimuthDeg = std::fmod(std::fmod(az, 360.0) + 360.0, 360.0);
            observation.hasElevation = true;
            observation.doaElevationDeg = el;
            const QVector<GisRadiationMatch> matches = database.matchRadiation(observation, 1, false, &error);
            if (!error.isEmpty()) {
                sendResponse(socket, 503, {{"error", QStringLiteral("数据库匹配失败：%1").arg(error)}}, false);
                return;
            }
            ++tested;
            if (!matches.isEmpty()) {
                Candidate &candidate = candidates[matches.first().feature.profileId];
                candidate.match = matches.first();
                ++candidate.hits;
                candidate.scoreSum += matches.first().rankingScore;
            }
        }

        QJsonObject result{{"id", sourceId}, {"matched", false},
                           {"testedObservations", tested}};
        Candidate best;
        for (auto candidate = candidates.cbegin(); candidate != candidates.cend(); ++candidate) {
            if (candidate.value().hits > best.hits ||
                (candidate.value().hits == best.hits &&
                 candidate.value().scoreSum > best.scoreSum))
                best = candidate.value();
        }
        if (best.hits > 0) {
            result["matched"] = true;
            result["profileId"] = best.match.feature.profileId;
            result["imageId"] = best.match.feature.imageId;
            result["deviceNameZh"] = best.match.deviceNameZh;
            result["deviceCategory"] = best.match.deviceCategory;
            result["featureOrigin"] = best.match.feature.featureOrigin;
            result["verified"] = best.match.feature.verified;
            result["rankingScore"] = best.scoreSum / best.hits;
            result["matchedObservations"] = best.hits;
        }
        results.append(result);
    }
    sendResponse(socket, 200, {{"status", "ok"}, {"groups", results}}, false);
}

void HttpServer::handleRadiationImage(QTcpSocket *socket, const QString &queryString)
{
    bool validId = false;
    const int imageId = QUrlQuery(queryString).queryItemValue(QStringLiteral("id"))
                            .toInt(&validId);
    if (!validId || imageId < 1 || imageId > 65535) {
        sendResponse(socket, 400, {{"error", "invalid image id"}}, false);
        return;
    }
    RealtimeGisMapDatabase database;
    QString error;
    if (!database.open(radiationDatabaseConfig(), &error)) {
        sendResponse(socket, 503, {{"error", QStringLiteral("辐射源数据库连接失败：%1").arg(error)}}, false);
        return;
    }
    GisDeviceImage image;
    if (!database.imageById(quint16(imageId), &image, &error)) {
        sendResponse(socket, 404, {{"error", error}}, false);
        return;
    }
    const QByteArray mime = image.mimeType.toLatin1();
    if (mime != "image/png" && mime != "image/jpeg" && mime != "image/webp" &&
        mime != "image/gif") {
        sendResponse(socket, 415, {{"error", "unsupported image MIME type"}}, false);
        return;
    }
    sendRadiationImage(socket, image.imageData, mime);
}

void HttpServer::sendRadiationImage(QTcpSocket *socket, const QByteArray &body,
                                    const QByteArray &mimeType)
{
    QByteArray header = "HTTP/1.1 200 OK\r\nContent-Type: " + mimeType + "\r\n";
    header += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    header += "X-Content-Type-Options: nosniff\r\nCache-Control: private, no-store\r\n";
    header += "Connection: close\r\n\r\n";
    socket->write(header);
    socket->write(body);
    socket->disconnectFromHost();
}

void HttpServer::handleRadiationMeta(QTcpSocket *socket)
{
    QFile file(m_radiationManifestPath);
    QFileInfo binary(m_radiationBinaryPath);
    if (!file.open(QIODevice::ReadOnly) || !binary.exists()) {
        sendResponse(socket, 404, {{"error", "radiation data is missing; run the generator"}}, false);
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    QJsonObject meta = doc.object();
    if (!validRadiationManifest(meta, binary.size())) {
        sendResponse(socket, 500, {{"error", "radiation data and manifest do not match"}}, false);
        return;
    }
    meta["pointRecordSize"] = 21;
    sendResponse(socket, 200, meta, false);
}

void HttpServer::handleRadiationPoints(QTcpSocket *socket, const QString &queryString)
{
    QFile manifestFile(m_radiationManifestPath);
    QFile dataFile(m_radiationBinaryPath);
    if (!manifestFile.open(QIODevice::ReadOnly) || !dataFile.open(QIODevice::ReadOnly)) {
        sendResponse(socket, 404, {{"error", "radiation data is missing; run the generator"}}, false);
        return;
    }
    const QJsonObject meta = QJsonDocument::fromJson(manifestFile.readAll()).object();
    if (!validRadiationManifest(meta, dataFile.size())) {
        sendResponse(socket, 500, {{"error", "radiation data and manifest do not match"}}, false);
        return;
    }
    const QUrlQuery query(queryString);
    const QStringList names = {"west", "south", "east", "north"};
    double bounds[] = {-180, -90, 180, 90};
    bool anyBound = false;
    for (const QString &name : names) anyBound |= query.hasQueryItem(name);
    if (anyBound) {
        for (int i = 0; i < 4; ++i) {
            bool ok = false;
            bounds[i] = query.queryItemValue(names[i]).toDouble(&ok);
            if (!ok || !std::isfinite(bounds[i])) {
                sendResponse(socket, 400, {{"error", "invalid bounds"}}, false);
                return;
            }
        }
    }
    const double west = bounds[0], south = bounds[1], east = bounds[2], north = bounds[3];
    if (west < -180 || east > 180 || south < -90 || north > 90 || west >= east || south >= north) {
        sendResponse(socket, 400, {{"error", "invalid bounds"}}, false);
        return;
    }
    bool limitOk = true;
    const int requested = query.hasQueryItem("maxPoints")
        ? query.queryItemValue("maxPoints").toInt(&limitOk) : 80000;
    if (!limitOk) {
        sendResponse(socket, 400, {{"error", "invalid maxPoints"}}, false);
        return;
    }
    const int limit = qBound(1, requested, 80000);
    QVector<QJsonObject> visible;
    for (const QJsonValue &value : meta.value("sources").toArray()) {
        const QJsonObject source = value.toObject();
        const double lon = source.value("centerLon").toDouble();
        const double lat = source.value("centerLat").toDouble();
        const double rx = source.value("lonRadius").toDouble();
        const double ry = source.value("latRadius").toDouble();
        if (rx > 0 && ry > 0 && lon + rx >= west && lon - rx <= east &&
            lat + ry >= south && lat - ry <= north) visible.append(source);
    }
    QByteArray out;
    // Match the Node endpoint's 21-byte point record, including time and altitude.
    out.reserve(limit * 21);
    char record[348];
    int written = 0;
    for (const QJsonObject &source : visible) {
        const int id = source.value("id").toInt();
        const int count = source.value("count").toInt();
        if (id < 1 || id > 32 || count < 12 || count > 30) continue;
        const double lon = source.value("centerLon").toDouble();
        const double lat = source.value("centerLat").toDouble();
        const double rx = source.value("lonRadius").toDouble();
        const double ry = source.value("latRadius").toDouble();
        const double dx = qMax(0.0, qMin(east, lon + rx) - qMax(west, lon - rx));
        const double dy = qMax(0.0, qMin(north, lat + ry) - qMax(south, lat - ry));
        const double fraction = dx * dy / (4 * rx * ry);
        const int budget = qMax(1, limit / visible.size());
        const int stride = qMax(1, int(std::ceil(count * fraction / budget)));
        for (int observation = 0; observation < count && written < limit; observation += stride) {
            const qint64 offset = (qint64(source.value("startRecord").toInt()) + observation) * 348;
            if (!dataFile.seek(offset) || dataFile.read(record, 348) != 348) {
                sendResponse(socket, 500, {{"error", "radiation record read failed"}}, false);
                return;
            }
            if (readBe16(record) != 0x55aa || readBe16(record + 346) != 0xaa55 ||
                readBe16(record + 2) != id || quint8(record[284]) != 1) continue;
            const qint32 recordLon = qint32(readBe32(record + 288));
            const qint32 recordLat = qint32(readBe32(record + 292));
            if (recordLon < west * 1e6 || recordLon > east * 1e6 ||
                recordLat < south * 1e6 || recordLat > north * 1e6) continue;
            out.append(char(id));
            appendLe32(out, quint32(recordLon));
            appendLe32(out, quint32(recordLat));
            appendLe32(out, readBe32(record + 4));
            appendLe32(out, readBe32(record + 8));
            appendLe32(out, readBe32(record + 296));
            ++written;
        }
    }
    sendBinaryResponse(socket, out);
}

void HttpServer::sendBinaryResponse(QTcpSocket *socket, const QByteArray &body)
{
    QByteArray headers = "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n";
    headers += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    headers += "Access-Control-Allow-Origin: *\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    socket->write(headers);
    socket->write(body);
    socket->disconnectFromHost();
}

void HttpServer::handlePostData(QTcpSocket *socket, const QString &body)
{
    QJsonDocument doc = QJsonDocument::fromJson(body.toUtf8());
    if (doc.isNull() || !doc.isObject())
    {
        sendResponse(socket, 400, {{"error", "Invalid JSON"}}, false);
        return;
    }

    QJsonObject obj = doc.object();
    QString type = obj.value("type").toString();
    double lng = obj.value("lng").toDouble();
    double lat = obj.value("lat").toDouble();
    double alt = obj.value("alt").toDouble();
    QString timestamp = obj.value("timestamp").toString();

    qDebug() << "[HTTP] data received type=" << type
             << "lng=" << lng << "lat=" << lat << "alt=" << alt
             << "timestamp=" << timestamp;

    QJsonObject result;
    result["status"] = "ok";
    result["message"] = QString("Received %1 coordinate: (%2, %3)")
                            .arg(type)
                            .arg(lng, 0, 'f', 6)
                            .arg(lat, 0, 'f', 6);
    result["receivedAt"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    sendResponse(socket, 200, result, false);
}

void HttpServer::handlePing(QTcpSocket *socket)
{
    QJsonObject result;
    result["status"] = "ok";
    result["message"] = "Qt backend service is running";
    result["time"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    sendResponse(socket, 200, result, false);
}

void HttpServer::handleClear(QTcpSocket *socket)
{
    qDebug() << "[HTTP] clear requested";
    sendResponse(socket, 200, {{"status", "ok"}, {"message", "cleared"}}, false);
}

void HttpServer::handleSatelliteQuery(QTcpSocket *socket, const QString &queryString)
{
    if (!m_satelliteDb)
    {
        sendResponse(socket, 500, {{"error", "satellite database is not initialized"}}, false);
        return;
    }

    int satId = -1;
    QStringList params = queryString.split('&');
    for (const QString &p : params)
    {
        if (p.startsWith("id="))
        {
            satId = p.mid(3).toInt();
            break;
        }
    }

    if (satId < 0)
    {
        sendResponse(socket, 400, {{"error", "missing id parameter"}}, false);
        return;
    }

    if (!m_satelliteDb->contains(satId))
    {
        sendResponse(socket, 404, {{"error", QString("satellite %1 not found").arg(satId)}}, false);
        return;
    }

    QJsonObject result;
    result["status"] = "ok";
    result["satellite"] = m_satelliteDb->value(satId);
    sendResponse(socket, 200, result, false);
}

void HttpServer::handleSatelliteBatch(QTcpSocket *socket, const QString &body)
{
    if (!m_satelliteDb)
    {
        sendResponse(socket, 500, {{"error", "satellite database is not initialized"}}, false);
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(body.toUtf8());
    if (doc.isNull() || !doc.isArray())
    {
        sendResponse(socket, 400, {{"error", "JSON array required"}}, false);
        return;
    }

    QJsonArray arr = doc.array();
    int stored = 0;
    for (const QJsonValue &val : arr)
    {
        QJsonObject sat = val.toObject();
        int id = sat.value("id").toInt(sat.value("noradId").toInt());
        if (id > 0)
        {
            m_satelliteDb->insert(id, sat);
            stored++;
        }
    }

    qDebug() << "[HTTP] satellite batch cached:" << stored << "database total:" << m_satelliteDb->size();
    sendResponse(socket, 200, {{"status", "ok"}, {"stored", stored}, {"total", m_satelliteDb->size()}}, false);
}

void HttpServer::handleCatalog(QTcpSocket *socket)
{
    if (m_ommCache.isEmpty())
    {
        sendResponse(socket, 500, {{"error", "OMM cache is empty"}}, false);
        return;
    }

    QByteArray response;
    response += "HTTP/1.1 200 OK\r\n";
    response += "Content-Type: text/plain; charset=utf-8\r\n";
    response += "Content-Length: " + QByteArray::number(m_ommCache.size()) + "\r\n";
    response += "Access-Control-Allow-Origin: *\r\n";
    response += "Connection: close\r\n";
    response += "\r\n";
    response += m_ommCache;

    socket->write(response);
    socket->flush();
    socket->disconnectFromHost();
}

void HttpServer::handleKeepTrackFetch(QTcpSocket *socket)
{
    emit keepTrackFetchRequested();
    QJsonObject result;
    result["status"] = "ok";
    result["message"] = "KeepTrack fetch started";
    result["time"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    sendResponse(socket, 202, result, false);
}

void HttpServer::handleAiChat(QTcpSocket *socket, const QString &body)
{
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(body.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
    {
        sendResponse(socket, 400, {{"status", "error"}, {"error", "Invalid JSON"}}, false);
        return;
    }

    QString message = doc.object().value("message").toString().trimmed();
    if (message.isEmpty())
    {
        sendResponse(socket, 400, {{"status", "error"}, {"error", "message is required"}}, false);
        return;
    }

    m_aiChatService->sendMessage(message, [this, socket](int statusCode, const QJsonObject &response)
    {
        sendResponse(socket, statusCode, response, false);
    });
}

void HttpServer::sendResponse(QTcpSocket *socket, int statusCode, const QJsonObject &json, bool /*isCors*/)
{
    QByteArray body = QJsonDocument(json).toJson(QJsonDocument::Compact);
    QByteArray response;
    response += "HTTP/1.1 " + QByteArray::number(statusCode) + " OK\r\n";
    response += "Content-Type: application/json; charset=utf-8\r\n";
    response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    response += "Access-Control-Allow-Origin: *\r\n";
    response += "Access-Control-Allow-Methods: POST, GET, OPTIONS\r\n";
    response += "Access-Control-Allow-Headers: Content-Type\r\n";
    response += "Connection: close\r\n";
    response += "\r\n";
    response += body;

    socket->write(response);
    socket->flush();
    socket->disconnectFromHost();
}

void HttpServer::sendMission(QTcpSocket *socket, int statusCode, const QJsonObject &json)
{
    sendResponse(socket, statusCode, json, false);
}

void HttpServer::serveStaticFile(QTcpSocket *socket, const QString &path)
{
    QString filePath = (path == "/") ? "/index.html" : path;
    if (filePath.contains(".."))
    {
        sendResponse(socket, 403, {{"error", "Forbidden"}}, false);
        return;
    }

    QString fullPath = QDir::cleanPath(m_staticRoot + filePath);
    if (!fullPath.startsWith(m_staticRoot))
    {
        sendResponse(socket, 403, {{"error", "Forbidden"}}, false);
        return;
    }

    QFile file(fullPath);
    if (!file.exists())
    {
        sendResponse(socket, 404, {{"error", "File not found: " + filePath}}, false);
        return;
    }
    if (!file.open(QIODevice::ReadOnly))
    {
        sendResponse(socket, 500, {{"error", "Cannot read file"}}, false);
        return;
    }

    QByteArray content = file.readAll();
    file.close();

    QString mimeType = getMimeType(fullPath);
    QByteArray response;
    response += "HTTP/1.1 200 OK\r\n";
    response += "Content-Type: " + mimeType.toUtf8() + "\r\n";
    response += "Content-Length: " + QByteArray::number(content.size()) + "\r\n";
    response += "Access-Control-Allow-Origin: *\r\n";
    response += "Cache-Control: no-cache\r\n";
    response += "Connection: close\r\n";
    response += "\r\n";
    response += content;

    socket->write(response);
    socket->flush();
    socket->disconnectFromHost();
}

QString HttpServer::getMimeType(const QString &filePath)
{
    static QHash<QString, QString> customMimeTypes = {
        {".html", "text/html; charset=utf-8"},
        {".js", "application/javascript; charset=utf-8"},
        {".css", "text/css; charset=utf-8"},
        {".json", "application/json"},
        {".png", "image/png"},
        {".jpg", "image/jpeg"},
        {".jpeg", "image/jpeg"},
        {".gif", "image/gif"},
        {".svg", "image/svg+xml"},
        {".wasm", "application/wasm"},
        {".glb", "model/gltf-binary"},
        {".gltf", "model/gltf+json"},
        {".bin", "application/octet-stream"},
        {".ico", "image/x-icon"},
        {".xml", "application/xml"},
        {".txt", "text/plain; charset=utf-8"},
    };

    QFileInfo fi(filePath);
    QString ext = fi.suffix().toLower();
    if (!ext.isEmpty())
    {
        ext = "." + ext;
        if (customMimeTypes.contains(ext))
            return customMimeTypes[ext];
    }

    QMimeDatabase db;
    return db.mimeTypeForFile(filePath).name();
}
