#ifndef GISSERVERPLUGIN_H
#define GISSERVERPLUGIN_H

#include <QObject>
#include "plugininterface.h"

class PluginMessageBus;
class MainWindow;

/**
 * GisServer 插件 — 实现 PluginInterface
 *   由 Main 通过 QPluginLoader 加载，提供 Cesium 3D 地球后端服务
 */
class GisServerPlugin : public QObject, public PluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID MYLIB_PLUGIN_INTERFACE_IID FILE "gisserver.json")
    Q_INTERFACES(PluginInterface)

public:
    explicit GisServerPlugin(QObject *parent = nullptr);
    ~GisServerPlugin();

    QString pluginId() const override { return "com.rtgis.GisServer"; }
    QString pluginTitle() const override { return "GisServer"; }

    /** 返回主窗口控件（嵌入到 Main 的布局中） */
    QWidget *createWidget(QWidget *parent) override;

    /** 注入消息总线 */
    void attachMessageBus(PluginMessageBus *bus) override;

private:
    MainWindow *m_mainWindow = nullptr;
};

#endif // GISSERVERPLUGIN_H
