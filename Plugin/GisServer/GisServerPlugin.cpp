#include "GisServerPlugin.h"
#include "MainWindow.h"
#include "pluginmessagebus.h"
#include <QDebug>

///构建插件并添加插件总线通信

GisServerPlugin::GisServerPlugin(QObject *parent)
    : QObject(parent)
{
    qDebug() << "[GisServerPlugin] 插件构造完成, pluginId:" << pluginId();
}

GisServerPlugin::~GisServerPlugin()
{
    if (m_mainWindow)
    {
        m_mainWindow->close();
        delete m_mainWindow;
        m_mainWindow = nullptr;
    }
}

QWidget *GisServerPlugin::createWidget(QWidget *parent)
{
    qDebug() << "[GisServerPlugin] createWidget called, parent:" << parent;
    if (!m_mainWindow)
    {
        qDebug() << "[GisServerPlugin] 正在创建 MainWindow...";
        m_mainWindow = new MainWindow(parent);
        qDebug() << "[GisServerPlugin] MainWindow 创建完成:" << m_mainWindow;
    }
    return m_mainWindow;
}

void GisServerPlugin::attachMessageBus(PluginMessageBus *bus)
{
    if (bus)
    {
        connect(bus, &PluginMessageBus::messagePosted,
                this, [this](const QString &topic, const QVariantMap &payload, const QString &source)
                {
                    qDebug() << "[GisServer] 收到消息 topic:" << topic
                             << "source:" << source;
                    // 可根据 topic 处理消息，例如：
                    // if (topic == "replay.start") { ... }
                });
    }
}
