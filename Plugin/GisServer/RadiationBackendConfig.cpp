#include "RadiationBackendConfig.h"
#include <QCoreApplication>
#include <QDir>
#include <QSettings>

GisDatabaseConfig radiationDatabaseConfig() {
    QSettings settings(QDir(QCoreApplication::applicationDirPath())
                           .filePath(QStringLiteral("Config/IniConfig.ini")), QSettings::IniFormat);
    settings.setIniCodec("UTF-8");
    GisDatabaseConfig config;
    config.host = settings.value(QStringLiteral("DatabaseConfig/Host"), config.host).toString().trimmed();
    config.port = quint16(settings.value(QStringLiteral("DatabaseConfig/Port"), config.port).toUInt());
    config.databaseName = settings.value(QStringLiteral("DatabaseConfig/Database"),
                                         config.databaseName).toString().trimmed();
    const QString databaseOverride = qEnvironmentVariable("GIS_DB_DATABASE").trimmed();
    if (!databaseOverride.isEmpty()) config.databaseName = databaseOverride;
    config.userName = qEnvironmentVariable("GIS_DB_USER");
    if (config.userName.isEmpty())
        config.userName = settings.value(QStringLiteral("DatabaseConfig/User"),
                                         QStringLiteral("root")).toString().trimmed();
    config.password = qEnvironmentVariable("GIS_DB_PASSWORD");
    if (config.password.isEmpty())
        config.password = settings.value(QStringLiteral("DatabaseConfig/Password")).toString();
    return config;
}
