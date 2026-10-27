#include "groundplugin.h"
#include "mainwindow.h"
#include "pluginmessagebus.h"
#include "QDebug"

GroundPlugin::GroundPlugin(QObject *parent)
    : QObject(parent)
{
    qDebug() << "[GroundPlugin] 插件构造完成, pluginId:" << pluginId();
}

GroundPlugin::~GroundPlugin()
{
    if (m_mainWindow)
    {
        m_mainWindow->close();
        delete m_mainWindow;
        m_mainWindow = nullptr;
    }
}

QWidget *GroundPlugin::createWidget(QWidget *parent)
{
    qDebug() << "[GroundPlugin] createWidget called, parent:" << parent;
    if (!m_mainWindow)
    {
        qDebug() << "[GroundPlugin] 正在创建 MainWindow...";
        m_mainWindow = new GroundMainWindow(parent);
        qDebug() << "[GroundPlugin] MainWindow 创建完成:" << m_mainWindow;
    }
    return m_mainWindow;
}

void GroundPlugin::attachMessageBus(PluginMessageBus *bus)
{
    if (bus)
    {
        connect(bus, &PluginMessageBus::messagePosted,
                this, [this](const QString &topic, const QVariantMap &payload, const QString &source)
                {
                    qDebug() << "[GroundPlugin] 收到消息 topic:" << topic
                             << "source:" << source;
                    // 可根据 topic 处理消息，例如：
                    // if (topic == "replay.start") { ... }
                });
    }
}
