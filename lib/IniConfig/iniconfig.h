#ifndef INICONFIG_H
#define INICONFIG_H

#include <QString>

/**
 * 读取可执行程序目录下 Config/IniConfig.ini（INI 格式）。
 * 预留按「组名 + 键名」读取字符串值；插件是否加载由 Main 根据 [PluginConfig] 项判断。
 */
class IniConfig
{
public:
    /**
     * @param applicationDirPath 应用程序所在目录（通常 QCoreApplication::applicationDirPath()）。
     *        为空且已有 QCoreApplication 时自动使用该目录。
     */
    explicit IniConfig(const QString &applicationDirPath = QString());

    /** 单例：首次使用前须已创建 QCoreApplication。 */
    static IniConfig &instance();

    /** 当前使用的 INI 绝对路径：{应用目录}/Config/IniConfig.ini */
    QString absoluteIniPath() const { return m_iniPath; }

    /**
     * 读取指定组、键的值（字符串）。
     * @param groupName   INI 中的节名，例如 "PluginConfig"（不要带方括号）
     * @param keyName     键名，例如 "PluginChatSender"
     * @param defaultValue 键不存在或文件不可读时的默认返回值
     */
    QString readValue(const QString &groupName, const QString &keyName,
                      const QString &defaultValue = QString()) const;

private:
    QString m_iniPath;
};

#endif // INICONFIG_H
