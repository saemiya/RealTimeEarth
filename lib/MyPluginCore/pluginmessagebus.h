#ifndef PLUGINMESSAGEBUS_H
#define PLUGINMESSAGEBUS_H

#include "myplugincore_global.h"
#include <QObject>
#include <QString>
#include <QVariantMap>

/**
 * 进程内插件间通信：由 Main 创建唯一实例，各插件通过 attachMessageBus 获得同一指针。
 * publish 会同步发出 messagePosted，订阅方使用 connect 接受信号即可。
 */
class MYPLUGINCORE_EXPORT PluginMessageBus : public QObject
{
    Q_OBJECT

public:
    explicit PluginMessageBus(QObject *parent = nullptr);

    void publish(const QString &topic, const QVariantMap &payload, const QString &sourcePluginId = QString());

signals:
    void messagePosted(const QString &topic, const QVariantMap &payload, const QString &sourcePluginId);
};

#endif // PLUGINMESSAGEBUS_H
