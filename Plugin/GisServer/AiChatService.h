#ifndef AICHATSERVICE_H
#define AICHATSERVICE_H

#include <QObject>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <functional>

class AiChatService : public QObject
{
    Q_OBJECT
public:
    using ReplyCallback = std::function<void(int statusCode, const QJsonObject &response)>;

    explicit AiChatService(QObject *parent = nullptr);
    /// 向 AI 发送一条消息。message为前端传递文件，callback为Ai解析后的回传状态和回传的Json内容
    void sendMessage(const QString &message, ReplyCallback callback);

private:
    struct Config
    {
        QString baseUrl;
        QString apiKey;
        QString model;
        int timeoutMs = 30000;
    };

    Config loadConfig() const;      //读取Ai配置
    QString configPath() const;     //设置Ai配置文件路径
    QString completionUrl(const QString &baseUrl) const;    //完善完整的对话请求地址
    QJsonObject buildRequestBody(const QString &message, const QString &model) const;   //构造发送给 AI 的 JSON 数据。
    QString systemPrompt() const;       //这是给AI的前提内容，规定AI的回答方式和内容，防止Ai回答混乱
    QString extractAssistantContent(const QByteArray &payload, QString &error) const;//从 AI 返回的原始数据中提取回复内容
    QJsonObject parseCommand(const QString &content, QString &error) const;     //解析回复内容的指令
    bool validateCommand(QJsonObject &command, QString &error) const;           //校验指令是否合法

    /*Tip:
            DeepSeek有时返回的内容是带MarkDown格式的代码块
            在网页中的表现就是回答问题是灰色的代码快，此处需要去除，否则解析会发送错误*/
    static QString stripJsonFence(const QString &text); //  去除 Markdown JSON 代码块，
    ///判断 API Key 是否仍然是占位符  (测试时使用，防止没读取到Config.ini中的内容)
    static bool isPlaceholderKey(const QString &apiKey);

    QNetworkAccessManager m_network;
};

#endif // AICHATSERVICE_H
