#include "iniconfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>

IniConfig::IniConfig(const QString &applicationDirPath)
{
    QString root = applicationDirPath;
    if (root.isEmpty()) {
        if (QCoreApplication::instance())
            root = QCoreApplication::applicationDirPath();
    }
    m_iniPath = QDir(root).filePath(QStringLiteral("Config/IniConfig.ini"));
}

IniConfig &IniConfig::instance()
{
    static IniConfig s;
    return s;
}

QString IniConfig::readValue(const QString &groupName, const QString &keyName,
                             const QString &defaultValue) const
{
    QSettings store(m_iniPath, QSettings::IniFormat);
    store.beginGroup(groupName);
    //从 INI 配置文件中读取指定 key 的值，如果 key 不存在，则返回默认值 defaultValue。
    const QVariant v = store.value(keyName, defaultValue);
    store.endGroup();
    return v.toString();
}
