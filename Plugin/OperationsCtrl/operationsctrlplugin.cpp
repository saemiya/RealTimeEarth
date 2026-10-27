#include "operationsctrlplugin.h"
#include "pluginmessagebus.h"
#include "QDebug"
#include "operationmainwindow.h"

OperationsCtrlPlugin::OperationsCtrlPlugin(QObject *parent)
    : QObject(parent)
{
    qDebug() << "[OperationsCtrlPlugin] 插件构造完成, pluginId:" << pluginId();
}

OperationsCtrlPlugin::~OperationsCtrlPlugin()
{
    if (m_mainWindow)
    {
        m_mainWindow->close();
        delete m_mainWindow;
        m_mainWindow = nullptr;
    }
}

QWidget *OperationsCtrlPlugin::createWidget(QWidget *parent)
{
    qDebug() << "[OperationsCtrlPlugin] createWidget called, parent:" << parent;
    if (!m_mainWindow)
    {
        qDebug() << "[OperationsCtrlPlugin] 正在创建 MainWindow...";
        m_mainWindow = new OperationMainWindow(parent);
        qDebug() << "[OperationsCtrlPlugin] MainWindow 创建完成:" << m_mainWindow;
    }
    return m_mainWindow;
}

void OperationsCtrlPlugin::attachMessageBus(PluginMessageBus *bus)
{
    if (bus)
    {
        connect(bus, &PluginMessageBus::messagePosted,
                this, [this](const QString &topic, const QVariantMap &payload, const QString &source)
                {
                    qDebug() << "[OperationsCtrlPlugin] 收到消息 topic:" << topic
                             << "source:" << source;
                    // 可根据 topic 处理消息，例如：
                    // if (topic == "replay.start") { ... }
                });
    }
}
