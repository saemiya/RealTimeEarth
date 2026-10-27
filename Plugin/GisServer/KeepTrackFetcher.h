#ifndef KEEPTRACKFETCHER_H
#define KEEPTRACKFETCHER_H

#include <QObject>
#include <QDateTime>
#include <QHash>
#include <QStringList>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>

class QTextStream;

class KeepTrackFetcher : public QObject
{
    Q_OBJECT
public:
    struct OrbitalElements
    {
        bool valid = false;
        QString noradId;
        QString tleMeanMotionText;
        double semiMajorAxisKm = 0.0;
        double eccentricity = 0.0;
        double inclinationDeg = 0.0;
        double raanDeg = 0.0;
        double argPerigeeDeg = 0.0;
        double meanAnomalyDeg = 0.0;
        double meanMotionRevPerDay = 0.0;
        double periodMinutes = 0.0;
        double perigeeHeightKm = 0.0;
        double apogeeHeightKm = 0.0;
    };

    struct GeoPosition
    {
        bool valid = false;
        double longitudeDeg = 0.0;
        double latitudeDeg = 0.0;
        double altitudeKm = 0.0;
    };

    explicit KeepTrackFetcher(QObject *parent = nullptr);

    void setSatelliteDb(QHash<int, QJsonObject> *db);
    bool isRunning() const;

public slots:
    void startFetch();  //开始分发

signals:
    void batchReady(const QJsonObject &message);
    void statusChanged(const QJsonObject &message);
    void finished(const QJsonObject &summary);
    void failed(const QString &message);

private slots:
    void onReplyFinished();
    void sendNextBatch();

private:
    QString apiKey() const;
    QString outputCsvPath() const;
    bool extractSatelliteArray(const QJsonDocument &doc, QJsonArray &satellites) const;
    QJsonObject satelliteToTarget(const QJsonObject &obj, int index, QTextStream &csv, int &orbitValid, int &orbitInvalid, int &geoValid, int &geoInvalid) const;
    void storeTarget(const QJsonObject &target);
    void resetState();

    static QString field(const QJsonObject &obj, const QStringList &keys);
    static QString jsonValueToString(const QJsonValue &value);
    static QString csvEscape(const QString &value);
    static QString numberToString(double value, int precision);
    static QString formatDateTimeToStandard(const QString &value);
    static QString satelliteTypeFromName(const QString &name);
    static QString constellationFromName(const QString &name, const QString &satType);
    static int objectTypeFromName(const QString &name, const QString &satType);
    static int orbitTypeFromElements(const OrbitalElements &ele);
    static bool calculateOrbitalElementsFromTle(const QString &line2, OrbitalElements &ele);
    static bool calculateCurrentGeoPositionFromTle(const QString &line1, const QString &line2, GeoPosition &pos);
    static QDateTime parseTleEpochUtc(const QString &line1);
    static double tleEpochUnixSeconds(const QString &line1);

    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    QTimer m_timeoutTimer;
    QTimer m_batchTimer;
    QJsonArray m_pendingTargets;
    int m_totalTargets = 0;
    int m_sentTargets = 0;
    bool m_running = false;
    QHash<int, QJsonObject> *m_satelliteDb = nullptr;
};

#endif // KEEPTRACKFETCHER_H
