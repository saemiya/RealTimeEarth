#ifndef GROUNDPLUGIN_H
#define GROUNDPLUGIN_H

#include <QObject>
#include "plugininterface.h"
class PluginInterface;
class GroundMainWindow;

/**
    GroundPlugin插件 -- 实现PluginInterface
    由Main通过QPuginLoader 加载，提供仿照 网页管理，数据分析服务*/
class GroundPlugin : public QObject, public PluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID MYLIB_PLUGIN_INTERFACE_IID FILE "GroundPlugin.json")
    Q_INTERFACES(PluginInterface)

public:
    explicit GroundPlugin(QObject *parent = nullptr);
    ~GroundPlugin();
    QString pluginId() const override { return "com.rtgis.GroundPlugin"; }
    QString pluginTitle() const override { return "GroundPlugin"; }

    /** 返回主窗口控件（嵌入到 Main 的布局中） */
    QWidget *createWidget(QWidget *parent) override;

    /** 注入消息总线 */
    void attachMessageBus(PluginMessageBus *bus) override;

private:
    GroundMainWindow *m_mainWindow = nullptr;
};

#endif // GROUNDPLUGIN_H
