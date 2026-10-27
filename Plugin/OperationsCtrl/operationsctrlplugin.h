#ifndef OPERATIONSCTRLPLUGIN_H
#define OPERATIONSCTRLPLUGIN_H

#include <QObject>
#include "plugininterface.h"
class PluginInterface;
class OperationMainWindow;

class OperationsCtrlPlugin : public QObject, public PluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID MYLIB_PLUGIN_INTERFACE_IID FILE "OperationsCtrlPlugin.json")
    Q_INTERFACES(PluginInterface)
public:
    explicit OperationsCtrlPlugin(QObject *parent = nullptr);
    ~OperationsCtrlPlugin();
    QString pluginId() const override { return "com.rtgis.OperationsCtrlPlugin"; }
    QString pluginTitle() const override { return "OperationsCtrlPlugin"; }

    /** 返回主窗口控件（嵌入到 Main 的布局中） */
    QWidget *createWidget(QWidget *parent) override;

    /** 注入消息总线 */
    void attachMessageBus(PluginMessageBus *bus) override;

private:
    OperationMainWindow *m_mainWindow = nullptr;
};

#endif // OPERATIONSCTRLPLUGIN_H
