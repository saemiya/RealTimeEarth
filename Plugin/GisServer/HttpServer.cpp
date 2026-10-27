#include "HttpServer.h"
#include "AiChatService.h"
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QJsonParseError>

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
    else
    {
        serveStaticFile(socket, path);
    }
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
