#include "RadiationAiClassifier.h"
#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <cmath>

RadiationAiClassifier::RadiationAiClassifier(QObject *parent) : QObject(parent) {}

void RadiationAiClassifier::classify(const QJsonObject &features, Callback callback) {
    QSettings settings(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("Config/IniConfig.ini")), QSettings::IniFormat);
    settings.setIniCodec("UTF-8");
    //拼接DeepSeek的API请求Key
    QString base = settings.value(QStringLiteral("AiConfig/BaseUrl")).toString().trimmed();
    QString key = settings.value(QStringLiteral("AiConfig/ApiKey")).toString().trimmed();
    QString model = settings.value(QStringLiteral("AiConfig/Model")).toString().trimmed();
    if (!qEnvironmentVariableIsEmpty("GIS_AI_BASE_URL")) base = qEnvironmentVariable("GIS_AI_BASE_URL").trimmed();
    if (!qEnvironmentVariableIsEmpty("GIS_AI_API_KEY")) key = qEnvironmentVariable("GIS_AI_API_KEY").trimmed();
    if (!qEnvironmentVariableIsEmpty("GIS_AI_MODEL")) model = qEnvironmentVariable("GIS_AI_MODEL").trimmed();
    if (base.isEmpty() || key.isEmpty() || model.isEmpty()) {
        callback({}, QStringLiteral("请先在本地 Config/IniConfig.ini 配置 AI 接口"));
        return;
    }
    while (base.endsWith('/')) base.chop(1);
    if (!base.endsWith(QStringLiteral("/chat/completions"))) base += QStringLiteral("/chat/completions");
    const QUrl url(base);
    if (url.scheme() != QStringLiteral("https") &&
        !(url.scheme() == QStringLiteral("http") && url.host() == QStringLiteral("127.0.0.1"))) {
        callback({}, QStringLiteral("AI 接口必须使用 HTTPS 或本机 HTTP"));
        return;
    }
    const QString system = QStringLiteral(
        "根据辐射源观测摘要给出至多 3 个设备类别候选。只返回 JSON："
        "{\"candidates\":[{\"category\":\"aircraft|ship|uav|usv|helicopter|satellite|ground_radar|unknown\","
        "\"score\":0.0,\"reason\":\"简短依据\"}],\"explanation\":\"局限说明\"}。"
        "score 只是排序分，不是概率。无法区分时返回 unknown。数据库候选只是未核实的参考，禁止当作真值。");
    const QJsonObject requestBody{{"model", model}, {"temperature", 0.1},
        {"messages", QJsonArray{QJsonObject{{"role", "system"}, {"content", system}},
                                 QJsonObject{{"role", "user"},
                                             {"content", QString::fromUtf8(QJsonDocument(features).toJson(QJsonDocument::Compact))}}}}};
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(key).toUtf8());
    QNetworkReply *reply = m_network.post(request, QJsonDocument(requestBody).toJson(QJsonDocument::Compact));
    QTimer *timer = new QTimer(reply);
    timer->setSingleShot(true);
    timer->setInterval(qBound(3000, settings.value(QStringLiteral("AiConfig/TimeoutMs"), 30000).toInt(), 120000));
    connect(timer, &QTimer::timeout, reply, [reply]() { reply->abort(); });
    timer->start();
    connect(reply, &QNetworkReply::finished, this, [reply, timer, model, callback]() {
        timer->stop();
        const QByteArray payload = reply->readAll();
        const auto networkError = reply->error();
        const QString networkMessage = reply->errorString();
        reply->deleteLater();
        if (networkError != QNetworkReply::NoError) { callback({}, networkMessage); return; }
        const auto envelope = QJsonDocument::fromJson(payload).object();
        const auto choices = envelope.value(QStringLiteral("choices")).toArray();
        if (choices.isEmpty()) { callback({}, QStringLiteral("AI 未返回候选")); return; }
        QString content = choices.first().toObject().value(QStringLiteral("message")).toObject()
                              .value(QStringLiteral("content")).toString().trimmed();
        if (content.startsWith(QStringLiteral("```"))) {
            const int newline = content.indexOf('\n');
            const int end = content.lastIndexOf(QStringLiteral("```"));
            if (newline >= 0 && end > newline) content = content.mid(newline + 1, end - newline - 1).trimmed();
        }
        const auto object = QJsonDocument::fromJson(content.toUtf8()).object();
        const auto entries = object.value(QStringLiteral("candidates")).toArray();
        if (entries.isEmpty() || entries.size() > 3) { callback({}, QStringLiteral("AI 候选格式无效")); return; }
        RadiationAiResult result;
        result.model = envelope.value(QStringLiteral("model")).toString(model).left(100);
        result.explanation = object.value(QStringLiteral("explanation")).toString().left(1000);
        const QStringList allowed{QStringLiteral("aircraft"), QStringLiteral("ship"), QStringLiteral("uav"),
            QStringLiteral("usv"), QStringLiteral("helicopter"), QStringLiteral("satellite"),
            QStringLiteral("ground_radar"), QStringLiteral("unknown")};
        for (const auto &entry : entries) {
            const auto item = entry.toObject();
            RadiationAiCandidate candidate;
            candidate.category = item.value(QStringLiteral("category")).toString();
            candidate.score = item.value(QStringLiteral("score")).toDouble(-1);
            candidate.reason = item.value(QStringLiteral("reason")).toString().left(300);
            if (!allowed.contains(candidate.category) || !std::isfinite(candidate.score) ||
                candidate.score < 0 || candidate.score > 1) {
                callback({}, QStringLiteral("AI 候选包含无效类型或排序分")); return;
            }
            result.candidates.append(candidate);
        }
        callback(result, {});
    });
}
