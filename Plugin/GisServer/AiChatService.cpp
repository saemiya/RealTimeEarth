#include "AiChatService.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTimer>
#include <QUrl>
/// 用于前端Ai窗口，发送指令给Ai后生成对应的Json指令返回，前端解析后执行相应指令

AiChatService::AiChatService(QObject *parent)
    : QObject(parent)
{
}

//发送一条消息后解析
void AiChatService::sendMessage(const QString &message, ReplyCallback callback)
{
    const QString trimmed = message.trimmed();
    if (trimmed.isEmpty()) {
        callback(400, {{"status", "error"}, {"error", "message is empty"}});
        return;
    }

    Config cfg = loadConfig();
    if (cfg.baseUrl.isEmpty()) cfg.baseUrl = QStringLiteral("https://api.openai.com/v1");
    if (cfg.model.isEmpty()) cfg.model = QStringLiteral("DeepSeek_v4");
    if (cfg.timeoutMs <= 0) cfg.timeoutMs = 30000;

    if (cfg.apiKey.isEmpty() || isPlaceholderKey(cfg.apiKey)) {
        callback(500, {
            {"status", "error"},
            {"error", QStringLiteral("AI API Key 未配置，请在 Config/IniConfig.ini 的 [AiConfig] 中设置 ApiKey")},
            {"configPath", configPath()}
        });
        return;
    }

    QNetworkRequest request(QUrl(completionUrl(cfg.baseUrl)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(cfg.apiKey).toUtf8());
    request.setRawHeader("Accept", "application/json");

    QByteArray body = QJsonDocument(buildRequestBody(trimmed, cfg.model)).toJson(QJsonDocument::Compact);
    QNetworkReply *reply = m_network.post(request, body);
    QTimer *timer = new QTimer(reply);
    timer->setSingleShot(true);
    timer->setInterval(cfg.timeoutMs);
    QObject::connect(timer, &QTimer::timeout, reply, [reply]() {
        reply->setProperty("timedOut", true);
        reply->abort();
    });
    timer->start();

    QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, timer, callback]() {
        timer->stop();
        const bool timedOut = reply->property("timedOut").toBool();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            QJsonObject result {
                {"status", "error"},
                {"error", timedOut ? QStringLiteral("AI request timeout") : reply->errorString()},
                {"httpStatus", httpStatus}
            };
            reply->deleteLater();
            callback(timedOut ? 504 : 502, result);
            return;
        }

        QString error;
        QString content = extractAssistantContent(payload, error);
        if (!error.isEmpty()) {
            reply->deleteLater();
            callback(502, {{"status", "error"}, {"error", error}, {"httpStatus", httpStatus}});
            return;
        }

        QJsonObject command = parseCommand(content, error);
        if (!error.isEmpty()) {
            reply->deleteLater();
            callback(502, {{"status", "error"}, {"error", error}, {"raw", content}});
            return;
        }

        if (!validateCommand(command, error)) {
            reply->deleteLater();
            callback(502, {{"status", "error"}, {"error", error}, {"command", command}});
            return;
        }

        QString replyText = command.value("reply").toString();
        if (replyText.isEmpty()) replyText = QStringLiteral("已生成地图控制指令");

        QJsonObject result {
            {"status", "ok"},
            {"reply", replyText},
            {"command", command}
        };
        reply->deleteLater();
        callback(200, result);
    });
}

AiChatService::Config AiChatService::loadConfig() const
{
    QSettings settings(configPath(), QSettings::IniFormat);
    settings.setIniCodec("UTF-8");

    Config cfg;
    cfg.baseUrl = settings.value(QStringLiteral("AiConfig/BaseUrl"), QStringLiteral("https://api.openai.com/v1")).toString().trimmed();
    cfg.apiKey = settings.value(QStringLiteral("AiConfig/ApiKey")).toString().trimmed();
    cfg.model = settings.value(QStringLiteral("AiConfig/Model"), QStringLiteral("gpt-4o-mini")).toString().trimmed();
    cfg.timeoutMs = settings.value(QStringLiteral("AiConfig/TimeoutMs"), 30000).toInt();
    return cfg;
}

QString AiChatService::configPath() const
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("Config/IniConfig.ini"));
}

QString AiChatService::completionUrl(const QString &baseUrl) const
{
    QString url = baseUrl.trimmed();
    while (url.endsWith('/')) url.chop(1);
    if (url.endsWith(QStringLiteral("/chat/completions"))) return url;
        return url + QStringLiteral("/chat/completions");
}

QJsonObject AiChatService::buildRequestBody(const QString &message, const QString &model) const
{
    /**     构建内容如下所示
    {
        "model": "模型名称",
        "temperature": 0.1,
        "messages": [
            {
                "role": "system",                               //此段是给AI的回答要求
                "content": "systemPrompt生成的系统提示词内容"
            },
            {
                "role": "user",                                 //此段是用户问题输入
                "content": "用户输入的消息"
            }
        ]
    }*/
    QJsonArray messages;
    messages.append(QJsonObject{{"role", "system"}, {"content", systemPrompt()}});
    messages.append(QJsonObject{{"role", "user"}, {"content", message}});

    return QJsonObject{
        {"model", model},
        {"temperature", 0.1},           //ai回答的随机性，需要一个值，0.1一般用于生成指令
        {"messages", messages}
    };
}

QString AiChatService::systemPrompt() const
{
    return QStringLiteral(
        "你是实时三维地球系统的命令解析器。只能返回一个 JSON 对象，不要 Markdown，不要解释。"
        "允许的 action: flyToLocation, followSatellite, cancelFollow, predictSatellitePasses, explain。"
        "格式必须是 {\"action\":string, \"args\":object, \"reply\":string}。"
        "flyToLocation 需要 args.lng 和 args.lat，可选 args.alt 和 args.name；经度范围 [-180,180]，纬度范围 [-90,90]。"
        "followSatellite 需要 args.noradId 或 args.query。"
        "cancelFollow 用于取消卫星跟随。"
        "predictSatellitePasses 用于预测未来一段时间内途经指定地点附近的卫星，需要 args.lng、args.lat，"
        "可选 args.locationName、args.durationHours、args.radiusKm、args.maxResults；"
        "durationHours 默认 3，表示从当前时刻起未来三小时；radiusKm 默认 300，表示距地点地面距离 300 公里内算途经。"
        "例如用户说‘预测未来三小时途经南京的卫星’，返回 "
        "{\"action\":\"predictSatellitePasses\",\"args\":{\"locationName\":\"南京\",\"lng\":118.7969,\"lat\":32.0603,\"durationHours\":3,\"radiusKm\":300,\"maxResults\":30},\"reply\":\"正在计算未来三小时途经南京的卫星\"}。"
        "无法形成控制命令时返回 action=explain，并在 reply 中说明。"
        "不要返回 JavaScript、HTML、URL 或额外字段。"
    );
}

QString AiChatService::extractAssistantContent(const QByteArray &payload, QString &error) const
{
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("AI 回复解析失败: %1").arg(parseError.errorString());
        return QString();
    }

    QJsonObject root = doc.object();
    if (root.contains("error")) {
        QJsonObject err = root.value("error").toObject();
        error = err.value("message").toString(QStringLiteral("AI service returned error"));
        return QString();
    }

    QJsonArray choices = root.value("choices").toArray();
    if (choices.isEmpty()) {
        error = QStringLiteral("AI response has no choices");
        return QString();
    }

    QJsonObject message = choices.first().toObject().value("message").toObject();
    QString content = message.value("content").toString().trimmed();
    if (content.isEmpty()) error = QStringLiteral("AI response content is empty");
    return content;
}

QJsonObject AiChatService::parseCommand(const QString &content, QString &error) const
{
    QString jsonText = stripJsonFence(content);
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(jsonText.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("AI command JSON parse failed: %1").arg(parseError.errorString());
        return QJsonObject();
    }

    QJsonObject obj = doc.object();
    if (obj.contains("command") && obj.value("command").isObject()) {
        QJsonObject command = obj.value("command").toObject();
        if (!command.contains("reply") && obj.contains("reply")) command.insert("reply", obj.value("reply"));
        return command;
    }
    return obj;
}

bool AiChatService::validateCommand(QJsonObject &command, QString &error) const
{
    const QString action = command.value("action").toString();
    const QStringList allowed {"flyToLocation", "followSatellite", "cancelFollow", "predictSatellitePasses", "explain"};
    if (!allowed.contains(action)) {
        error = QStringLiteral("AI command action is not allowed: %1").arg(action);
        return false;
    }

    if (!command.value("args").isObject()) command.insert("args", QJsonObject{});
    QJsonObject args = command.value("args").toObject();

    if (action == "flyToLocation") {
        const double lng = args.value("lng").toDouble(999.0);
        const double lat = args.value("lat").toDouble(999.0);
        if (lng < -180.0 || lng > 180.0 || lat < -90.0 || lat > 90.0) {
            error = QStringLiteral("flyToLocation requires valid lng/lat");
            return false;
        }
        double alt = args.value("alt").toDouble(500000.0);
        if (alt < 1000.0) alt = 1000.0;
        if (alt > 50000000.0) alt = 50000000.0;
        args.insert("alt", alt);
        command.insert("args", args);
    }

    if (action == "followSatellite") {
        const int noradId = args.value("noradId").toInt(0);
        const QString query = args.value("query").toString().trimmed();
        if (noradId <= 0 && query.isEmpty()) {
            error = QStringLiteral("followSatellite requires noradId or query");
            return false;
        }
    }

    if (action == "predictSatellitePasses") {
        const double lng = args.value("lng").toDouble(999.0);
        const double lat = args.value("lat").toDouble(999.0);
        if (lng < -180.0 || lng > 180.0 || lat < -90.0 || lat > 90.0) {
            error = QStringLiteral("predictSatellitePasses requires valid lng/lat");
            return false;
        }

        double durationHours = args.value("durationHours").toDouble(3.0);
        double radiusKm = args.value("radiusKm").toDouble(300.0);
        int maxResults = args.value("maxResults").toInt(30);
        durationHours = qBound(0.25, durationHours, 24.0);
        radiusKm = qBound(20.0, radiusKm, 2000.0);
        maxResults = qBound(1, maxResults, 100);
        args.insert("durationHours", durationHours);
        args.insert("radiusKm", radiusKm);
        args.insert("maxResults", maxResults);
        command.insert("args", args);
    }

    if (!command.contains("reply")) command.insert("reply", QStringLiteral("已生成地图控制指令"));
    return true;
}

QString AiChatService::stripJsonFence(const QString &text)
{
    QString s = text.trimmed();
    if (s.startsWith(QStringLiteral("```"))) {
        int firstLineEnd = s.indexOf('\n');
        if (firstLineEnd >= 0) s = s.mid(firstLineEnd + 1);
        int fence = s.lastIndexOf(QStringLiteral("```"));
        if (fence >= 0) s = s.left(fence);
    }
    return s.trimmed();
}

bool AiChatService::isPlaceholderKey(const QString &apiKey)
{
    QString key = apiKey.trimmed();
    return key == QStringLiteral("你的key")
        || key == QStringLiteral("YOUR_API_KEY")
        || key == QStringLiteral("sk-xxx")
        || key == QStringLiteral("changeme");
}
