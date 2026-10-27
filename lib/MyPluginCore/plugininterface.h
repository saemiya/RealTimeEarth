#ifndef PLUGININTERFACE_H
#define PLUGININTERFACE_H

#include <QtPlugin>
#include <QString>

class PluginMessageBus;
class QWidget;

/**
 * 所有界面插件需实现的接口
 *   注意：不导出（无 MYPLUGINCORE_EXPORT），跨 DLL 的 qobject_cast
 *   通过 Q_DECLARE_INTERFACE / Q_INTERFACES 元对象系统完成
 */
class PluginInterface
{
public:
    virtual ~PluginInterface() = default;

    virtual QString pluginId() const = 0;
    virtual QString pluginTitle() const = 0;
    virtual QWidget *createWidget(QWidget *parent) = 0;
    virtual void attachMessageBus(PluginMessageBus *bus) = 0;
};

#define MYLIB_PLUGIN_INTERFACE_IID "com.mylib.PluginInterface/1.0"
Q_DECLARE_INTERFACE(PluginInterface, MYLIB_PLUGIN_INTERFACE_IID)

#endif // PLUGININTERFACE_H
