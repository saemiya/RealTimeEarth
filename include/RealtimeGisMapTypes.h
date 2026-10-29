#ifndef REALTIME_GIS_MAP_TYPES_H
#define REALTIME_GIS_MAP_TYPES_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>

/** Runtime connection settings. Credentials are read from the ignored local INI. */
struct GisDatabaseConfig {
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 3306;
    QString databaseName = QStringLiteral("realtime_gis_map");
    QString userName;
    QString password;
    QString driver = QStringLiteral("QMYSQL");
    QString odbcDriverName = QStringLiteral("MySQL ODBC 8.0 Unicode Driver");
};

/** Stored device illustration and metadata. */
struct GisDeviceImage {
    quint16 imageId = 0;
    QString deviceNameZh;
    QString deviceCategory;
    QString fileName;
    QString mimeType;
    QByteArray imageData;
    QString sha256;
};

/** Catalog RF/PW/PRI/DOA range; units are MHz, ns and degrees. */
struct GisRadiationFeature {
    quint16 profileId = 0;
    quint16 sourceIndex = 0;
    quint16 imageId = 0;
    double rfMinMhz = 0;
    double rfMaxMhz = 0;
    quint64 pwMinNs = 0;
    quint64 pwMaxNs = 0;
    quint64 priMinNs = 0;
    quint64 priMaxNs = 0;
    double doaAzimuthCenterDeg = 0;
    double doaAzimuthToleranceDeg = 0;
    double doaElevationMinDeg = 0;
    double doaElevationMaxDeg = 0;
    quint32 observationCount = 0;
    QString sourceFileSha256;
    QString featureOrigin = QStringLiteral("synthetic_demo");
    bool verified = false;
};

/** One measured value passed to the catalog matcher. */
struct GisRadiationObservation {
    double rfMhz = 0;
    quint64 pwNs = 0;
    quint64 priNs = 0;
    double doaAzimuthDeg = 0;
    bool hasElevation = false;
    double doaElevationDeg = 0;
};

/** A catalog candidate. rankingScore is for ordering, not probability. */
struct GisRadiationMatch {
    GisRadiationFeature feature;
    QString deviceNameZh;
    QString deviceCategory;
    QString imageFileName;
    double rankingScore = 0;
};

#endif
