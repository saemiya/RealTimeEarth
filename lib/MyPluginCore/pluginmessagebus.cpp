#include "pluginmessagebus.h"

PluginMessageBus::PluginMessageBus(QObject *parent)
    : QObject(parent)
{
}

void PluginMessageBus::publish(const QString &topic, const QVariantMap &payload, const QString &sourcePluginId)
{
    emit messagePosted(topic, payload, sourcePluginId);
}
