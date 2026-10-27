#include "KeepTrackFetcher.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkRequest>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTextStream>
#include <QtMath>

///从KeepTrack网站中获取实时卫星数据

namespace {
const char *kApiUrl = "https://api.keeptrack.space/v4/sats";
const int kBatchSize = 1500;
const int kBatchDelayMs = 90;
const double kMu = 398600.4418;
const double kEarthRadius = 6378.135;

QString tleExpToDecimal(const QString &raw)
{
    QString s = raw.trimmed();
    if (s.isEmpty()) return QString();
    QRegularExpression re("^([+-]?)(\\d*\\.?\\d+)([+-]\\d+)$");
    QRegularExpressionMatch m = re.match(s);
    if (!m.hasMatch()) return s;
    QString mant = m.captured(2);
    if (!mant.contains('.')) mant = QStringLiteral("0.") + mant;
    return m.captured(1) + mant + QStringLiteral("e") + m.captured(3);
}

double parseTleNumber(const QString &raw)
{
    bool ok = false;
    double v = raw.trimmed().toDouble(&ok);
    if (ok) return v;
    v = tleExpToDecimal(raw).toDouble(&ok);
    return ok ? v : 0.0;
}

double normalizeDeg(double v)
{
    while (v < -180.0) v += 360.0;
    while (v > 180.0) v -= 360.0;
    return v;
}

double normalizeRad(double v)
{
    const double twoPi = 2.0 * M_PI;
    while (v < 0.0) v += twoPi;
    while (v >= twoPi) v -= twoPi;
    return v;
}

double julianDateUtc(const QDateTime &utc)
{
    const QDateTime t = utc.toUTC();
    QDate d = t.date();
    QTime tm = t.time();
    int year = d.year();
    int month = d.month();
    int day = d.day();
    if (month <= 2) { year -= 1; month += 12; }
    int A = year / 100;
    int B = 2 - A + A / 4;
    double hour = tm.hour() + tm.minute() / 60.0 + tm.second() / 3600.0 + tm.msec() / 3600000.0;
    return qFloor(365.25 * (year + 4716)) + qFloor(30.6001 * (month + 1)) + day + B - 1524.5 + hour / 24.0;
}

double gmstRad(const QDateTime &utc)
{
    double jd = julianDateUtc(utc);
    double T = (jd - 2451545.0) / 36525.0;
    double gmstDeg = 280.46061837 + 360.98564736629 * (jd - 2451545.0) + 0.000387933 * T * T - T * T * T / 38710000.0;
    gmstDeg = normalizeDeg(gmstDeg);
    if (gmstDeg < 0.0) gmstDeg += 360.0;
    return gmstDeg * M_PI / 180.0;
}

bool ecefToGeodetic(double xKm, double yKm, double zKm, KeepTrackFetcher::GeoPosition &pos)
{
    const double a = 6378.137;
    const double f = 1.0 / 298.257223563;
    const double e2 = f * (2.0 - f);
    double lon = qAtan2(yKm, xKm);
    double p = qSqrt(xKm * xKm + yKm * yKm);
    if (p <= 0.0) return false;
    double lat = qAtan2(zKm, p * (1.0 - e2));
    double h = 0.0;
    for (int i = 0; i < 10; ++i) {
        double sinLat = qSin(lat);
        double N = a / qSqrt(1.0 - e2 * sinLat * sinLat);
        h = p / qCos(lat) - N;
        lat = qAtan2(zKm, p * (1.0 - e2 * N / (N + h)));
    }
    double sinLat = qSin(lat);
    double N = a / qSqrt(1.0 - e2 * sinLat * sinLat);
    h = p / qCos(lat) - N;
    pos.longitudeDeg = normalizeDeg(lon * 180.0 / M_PI);
    pos.latitudeDeg = lat * 180.0 / M_PI;
    pos.altitudeKm = h;
    pos.valid = true;
    return true;
}
}

KeepTrackFetcher::KeepTrackFetcher(QObject *parent) : QObject(parent)
{
    m_timeoutTimer.setSingleShot(true);
    connect(&m_timeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_reply && m_reply->isRunning()) m_reply->abort();
    });
    connect(&m_batchTimer, &QTimer::timeout, this, &KeepTrackFetcher::sendNextBatch);
}

void KeepTrackFetcher::setSatelliteDb(QHash<int, QJsonObject> *db)
{
    m_satelliteDb = db;
}

bool KeepTrackFetcher::isRunning() const
{
    return m_running;
}

QString KeepTrackFetcher::apiKey() const
{
    QString env = QProcessEnvironment::systemEnvironment().value(QStringLiteral("KEEPTRACK_API_KEY")).trimmed();
    if (!env.isEmpty()) return env;
    return QStringLiteral("kt_fc9e9b841f308e034ac8868848a097d9");
}

QString KeepTrackFetcher::outputCsvPath() const
{
    return QStringLiteral("E:/QtProject/KeepTrackDemo/keeptrack_satellites_orbit.csv");
}

void KeepTrackFetcher::startFetch()
{
    if (m_running) {
        emit statusChanged({ {"action", "keepTrackStatus"}, {"status", "running"}, {"message", "KeepTrack fetch is already running"} });
        return;
    }

    resetState();
    m_running = true;
    QNetworkRequest request(QUrl(QString::fromLatin1(kApiUrl)));
    request.setRawHeader("X-API-Key", apiKey().toUtf8());
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("GisServerKeepTrack/1.0"));

    emit statusChanged({ {"action", "keepTrackStatus"}, {"status", "requesting"}, {"message", "requesting KeepTrack satellites"} });
    m_reply = m_network.get(request);
    connect(m_reply, &QNetworkReply::finished, this, &KeepTrackFetcher::onReplyFinished);
    m_timeoutTimer.start(120000);
}

void KeepTrackFetcher::onReplyFinished()
{
    m_timeoutTimer.stop();
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray payload = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
        QString msg = QStringLiteral("KeepTrack request failed, http=%1, error=%2").arg(httpStatus).arg(reply->errorString());
        reply->deleteLater();
        m_running = false;
        emit failed(msg);
        emit statusChanged({ {"action", "keepTrackStatus"}, {"status", "error"}, {"message", msg} });
        return;
    }
    reply->deleteLater();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        QString msg = QStringLiteral("KeepTrack JSON parse failed: %1").arg(parseError.errorString());
        m_running = false;
        emit failed(msg);
        emit statusChanged({ {"action", "keepTrackStatus"}, {"status", "error"}, {"message", msg} });
        return;
    }

    QJsonArray satellites;
    if (!extractSatelliteArray(doc, satellites)) {
        QString msg = QStringLiteral("KeepTrack response does not contain satellite array");
        m_running = false;
        emit failed(msg);
        emit statusChanged({ {"action", "keepTrackStatus"}, {"status", "error"}, {"message", msg} });
        return;
    }

    QFileInfo csvInfo(outputCsvPath());
    QDir().mkpath(csvInfo.absolutePath());
    QFile file(outputCsvPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QString msg = QStringLiteral("Cannot write CSV: %1").arg(outputCsvPath());
        m_running = false;
        emit failed(msg);
        emit statusChanged({ {"action", "keepTrackStatus"}, {"status", "error"}, {"message", msg} });
        return;
    }

    file.write("\xEF\xBB\xBF");
    QTextStream csv(&file);
    csv.setCodec("UTF-8");
    csv << "NORAD_ID,SATELLITE_NAME,SATELLITE_TYPE,COUNTRY,LAUNCH_DATE,DECAY_DATE,RCS_M2,STATUS,"
        << "SEMI_MAJOR_AXIS_KM,ECCENTRICITY,INCLINATION_DEG,RAAN_DEG,ARGUMENT_OF_PERIGEE_DEG,MEAN_ANOMALY_DEG,"
        << "TLE_MEAN_MOTION,MEAN_MOTION_REV_PER_DAY,ORBIT_PERIOD_MIN,PERIGEE_HEIGHT_KM,APOGEE_HEIGHT_KM,"
        << "CURRENT_LONGITUDE_DEG,CURRENT_LATITUDE_DEG,CURRENT_ALTITUDE_KM,TLE_LINE_1,TLE_LINE_2\n";

    int orbitValid = 0;
    int orbitInvalid = 0;
    int geoValid = 0;
    int geoInvalid = 0;
    int processed = 0;
    m_pendingTargets = QJsonArray();

    for (int i = 0; i < satellites.size(); ++i) {
        if (!satellites.at(i).isObject()) continue;
        QJsonObject target = satelliteToTarget(satellites.at(i).toObject(), i + 1, csv, orbitValid, orbitInvalid, geoValid, geoInvalid);
        if (!target.isEmpty()) {
            m_pendingTargets.append(target);
            storeTarget(target);
            ++processed;
        }
    }
    file.close();

    m_totalTargets = m_pendingTargets.size();
    m_sentTargets = 0;
    emit statusChanged({ {"action", "keepTrackStatus"}, {"status", "csvReady"}, {"total", m_totalTargets}, {"csvPath", outputCsvPath()} });

    if (m_totalTargets == 0) {
        QJsonObject summary { {"action", "keepTrackFinished"}, {"total", 0}, {"csvPath", outputCsvPath()} };
        m_running = false;
        emit finished(summary);
        emit statusChanged(summary);
        return;
    }

    m_batchTimer.start(kBatchDelayMs);
    sendNextBatch();
}

void KeepTrackFetcher::sendNextBatch()
{
    if (m_sentTargets >= m_totalTargets) {
        m_batchTimer.stop();
        QJsonObject summary {
            {"action", "keepTrackFinished"},
            {"status", "done"},
            {"total", m_totalTargets},
            {"csvPath", outputCsvPath()}
        };
        m_pendingTargets = QJsonArray();
        m_running = false;
        emit finished(summary);
        emit statusChanged(summary);
        return;
    }

    QJsonArray batch;
    int end = qMin(m_sentTargets + kBatchSize, m_totalTargets);
    for (int i = m_sentTargets; i < end; ++i) batch.append(m_pendingTargets.at(i));

    QJsonObject msg;
    msg["action"] = "keepTrackBatch";
    msg["targets"] = batch;
    msg["offset"] = m_sentTargets;
    msg["count"] = batch.size();
    msg["total"] = m_totalTargets;
    msg["csvPath"] = outputCsvPath();
    m_sentTargets = end;
    emit batchReady(msg);
}

bool KeepTrackFetcher::extractSatelliteArray(const QJsonDocument &doc, QJsonArray &satellites) const
{
    if (doc.isArray()) { satellites = doc.array(); return true; }
    if (!doc.isObject()) return false;
    QJsonObject root = doc.object();
    const QStringList keys { "sats", "satellites", "data", "payload", "results", "objects" };
    for (const QString &key : keys) {
        QJsonValue v = root.value(key);
        if (v.isArray()) { satellites = v.toArray(); return true; }
        if (v.isObject()) {
            QJsonObject nested = v.toObject();
            for (const QString &nestedKey : keys) {
                if (nested.value(nestedKey).isArray()) { satellites = nested.value(nestedKey).toArray(); return true; }
            }
        }
    }
    return false;
}

QJsonObject KeepTrackFetcher::satelliteToTarget(const QJsonObject &obj, int index, QTextStream &csv, int &orbitValid, int &orbitInvalid, int &geoValid, int &geoInvalid) const
{
    QString noradId = field(obj, { "NORAD_ID", "NORAD_CAT_ID", "NORAD", "norad", "noradId", "satId", "satid", "id" });
    QString name = field(obj, { "NAME", "OBJECT_NAME", "name", "objectName" });
    if (name.isEmpty()) name = QStringLiteral("SAT-%1").arg(noradId.isEmpty() ? QString::number(index) : noradId);
    QString satType = satelliteTypeFromName(name);
    QString country = field(obj, { "COUNTRY", "COUNTRY_CODE", "country", "countryCode" });
    QString launchDate = formatDateTimeToStandard(field(obj, { "LAUNCH_DATE", "LAUNCH", "launchDate" }));
    QString decayDate = formatDateTimeToStandard(field(obj, { "DECAY_DATE", "DECAY", "decayDate" }));
    QString rcs = field(obj, { "RCS", "rcs", "RCS_SIZE", "rcsSize" });
    QString status = field(obj, { "STATUS", "status", "OPS_STATUS_CODE", "opsStatusCode" });
    QString tle1 = field(obj, { "TLE_LINE_1", "tle1", "TLE1", "line1" });
    QString tle2 = field(obj, { "TLE_LINE_2", "tle2", "TLE2", "line2" });
    QString objectId = field(obj, { "OBJECT_ID", "INTLDES", "INTERNATIONAL_DESIGNATOR", "internationalDesignator", "objectId" });
    if (objectId.isEmpty() && tle1.size() >= 17) objectId = tle1.mid(9, 8).trimmed();

    int cosparYear = 0;
    int cosparLaunchNo = 0;
    QString cosparPart;
    QString normalizedObjectId = objectId.trimmed();
    QRegularExpressionMatch cosparMatch = QRegularExpression(QStringLiteral("^(\\d{2}|\\d{4})[- ]?(\\d{3})([A-Z]{1,3})?$"), QRegularExpression::CaseInsensitiveOption).match(normalizedObjectId);
    if (cosparMatch.hasMatch()) {
        int year = cosparMatch.captured(1).toInt();
        cosparYear = year < 100 ? (year >= 57 ? 1900 + year : 2000 + year) : year;
        cosparLaunchNo = cosparMatch.captured(2).toInt();
        cosparPart = cosparMatch.captured(3).toUpper();
        normalizedObjectId = QStringLiteral("%1-%2%3")
            .arg(cosparYear, 4, 10, QChar('0'))
            .arg(cosparLaunchNo, 3, 10, QChar('0'))
            .arg(cosparPart);
    }

    OrbitalElements ele;
    bool orbitOk = calculateOrbitalElementsFromTle(tle2, ele);
    GeoPosition geo;
    bool geoOk = calculateCurrentGeoPositionFromTle(tle1, tle2, geo);
    if (orbitOk) { ++orbitValid; if (noradId.isEmpty()) noradId = ele.noradId; } else { ++orbitInvalid; }
    if (geoOk) ++geoValid; else ++geoInvalid;

    csv << csvEscape(noradId) << "," << csvEscape(name) << "," << csvEscape(satType) << "," << csvEscape(country) << ","
        << csvEscape(launchDate) << "," << csvEscape(decayDate) << "," << csvEscape(rcs) << "," << csvEscape(status) << ","
        << csvEscape(orbitOk ? numberToString(ele.semiMajorAxisKm, 6) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.eccentricity, 10) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.inclinationDeg, 6) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.raanDeg, 6) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.argPerigeeDeg, 6) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.meanAnomalyDeg, 6) : QString()) << ","
        << csvEscape(orbitOk ? ele.tleMeanMotionText : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.meanMotionRevPerDay, 8) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.periodMinutes, 6) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.perigeeHeightKm, 6) : QString()) << ","
        << csvEscape(orbitOk ? numberToString(ele.apogeeHeightKm, 6) : QString()) << ","
        << csvEscape(geoOk ? numberToString(geo.longitudeDeg, 6) : QString()) << ","
        << csvEscape(geoOk ? numberToString(geo.latitudeDeg, 6) : QString()) << ","
        << csvEscape(geoOk ? numberToString(geo.altitudeKm, 6) : QString()) << ","
        << csvEscape(tle1) << "," << csvEscape(tle2) << "\n";

    if (!orbitOk) return QJsonObject();
    int id = noradId.toInt();
    if (id <= 0) id = index;
    double epochSeconds = tleEpochUnixSeconds(tle1);
    if (epochSeconds <= 0) epochSeconds = QDateTime::currentDateTimeUtc().toSecsSinceEpoch();

    QJsonObject sgp4Elements;
    sgp4Elements["epochJD"] = epochSeconds / 86400.0 + 2440587.5;
    sgp4Elements["bstar"] = tle1.size() >= 61 ? parseTleNumber(tle1.mid(53, 8)) : 0.0;
    sgp4Elements["ndot"] = tle1.size() >= 43 ? parseTleNumber(tle1.mid(33, 10)) : 0.0;
    sgp4Elements["nddot"] = tle1.size() >= 52 ? parseTleNumber(tle1.mid(44, 8)) : 0.0;
    sgp4Elements["no_kozai"] = ele.meanMotionRevPerDay * 2.0 * M_PI / 1440.0;
    sgp4Elements["ecco"] = ele.eccentricity;
    sgp4Elements["inclo"] = ele.inclinationDeg * M_PI / 180.0;
    sgp4Elements["nodeo"] = ele.raanDeg * M_PI / 180.0;
    sgp4Elements["argpo"] = ele.argPerigeeDeg * M_PI / 180.0;
    sgp4Elements["mo"] = ele.meanAnomalyDeg * M_PI / 180.0;

    QJsonObject target;
    target["id"] = id;
    target["noradId"] = id;
    target["alias"] = name;
    target["name"] = name;
    target["source"] = 6;
    target["confidence"] = 90;
    target["deviceType"] = 2;
    target["typeIdx"] = 2;
    target["objectType"] = objectTypeFromName(name, satType);
    target["country"] = country;
    target["objectId"] = normalizedObjectId;
    target["internationalDesignator"] = normalizedObjectId;
    if (cosparYear > 0) target["cosparYear"] = cosparYear;
    if (cosparLaunchNo > 0) target["cosparLaunchNo"] = cosparLaunchNo;
    if (!cosparPart.isEmpty()) target["cosparPart"] = cosparPart;
    target["missionStatusCode"] = status;
    target["missionStatus"] = (status == "+" || status.compare("active", Qt::CaseInsensitive) == 0) ? 1 : 3;
    target["semiMajorAxis"] = ele.semiMajorAxisKm;
    target["eccentricity"] = ele.eccentricity;
    target["inclination"] = ele.inclinationDeg;
    target["raan"] = ele.raanDeg;
    target["argPerigee"] = ele.argPerigeeDeg;
    target["meanAnomaly"] = ele.meanAnomalyDeg;
    target["meanMotion"] = ele.meanMotionRevPerDay;
    target["epochTime"] = epochSeconds;
    target["perigeeAlt"] = ele.perigeeHeightKm;
    target["apogeeAlt"] = ele.apogeeHeightKm;
    target["period"] = static_cast<int>(qRound(ele.periodMinutes * 60.0));
    target["orbitType"] = orbitTypeFromElements(ele);
    target["orbitAge"] = 0;
    target["orbitUncertainty"] = 8;
    target["lat"] = geoOk ? geo.latitudeDeg : 0.0;
    target["lng"] = geoOk ? geo.longitudeDeg : 0.0;
    target["alt"] = geoOk ? geo.altitudeKm : ele.perigeeHeightKm;
    target["type"] = satType;
    target["missionPurpose"] = satType;
    target["missionOwner"] = country;
    target["constellation"] = constellationFromName(name, satType);
    target["radarCrossSection"] = rcs.toDouble();
    target["launchDate"] = launchDate;
    target["decayDate"] = decayDate;
    target["tleLine1"] = tle1;
    target["tleLine2"] = tle2;
    target["sgp4Elements"] = sgp4Elements;
    int now = static_cast<int>(QDateTime::currentSecsSinceEpoch());
    target["createTime"] = now;
    target["updateTime"] = now;
    target["dataReceiveTime"] = now;
    target["launchMass"] = 0;
    target["dryMass"] = 0;
    target["length"] = 0;
    target["diameter"] = 0;
    target["wingspan"] = 0;
    target["payloadMass"] = 0;
    target["powerBudget"] = 0;
    target["designLife"] = 0;
    target["propulsionType"] = 0;
    target["attitudeControl"] = 0;
    target["launchVehicle"] = QString();
    target["launchSiteId"] = 0;
    target["opticalMagnitude"] = 0;
    target["spinRate"] = 0;
    target["constellationSlot"] = 0;
    target["constellationRole"] = 0;
    return target;
}

void KeepTrackFetcher::storeTarget(const QJsonObject &target)
{
    if (!m_satelliteDb) return;
    int id = target.value("id").toInt(target.value("noradId").toInt());
    if (id > 0) m_satelliteDb->insert(id, target);
}

void KeepTrackFetcher::resetState()
{
    m_batchTimer.stop();
    m_pendingTargets = QJsonArray();
    m_totalTargets = 0;
    m_sentTargets = 0;
}

QString KeepTrackFetcher::jsonValueToString(const QJsonValue &value)
{
    if (value.isString()) return value.toString();
    if (value.isDouble()) return QString::number(value.toDouble(), 'g', 15);
    if (value.isBool()) return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return QString();
}

QString KeepTrackFetcher::field(const QJsonObject &obj, const QStringList &keys)
{
    for (const QString &key : keys) {
        if (obj.contains(key)) {
            QString value = jsonValueToString(obj.value(key)).trimmed();
            if (!value.isEmpty()) return value;
        }
    }
    return QString();
}

QString KeepTrackFetcher::csvEscape(const QString &value)
{
    QString v = value;
    v.replace('"', "\"\"");
    if (v.contains(',') || v.contains('"') || v.contains('\n') || v.contains('\r')) return QStringLiteral("\"") + v + QStringLiteral("\"");
    return v;
}

QString KeepTrackFetcher::numberToString(double value, int precision)
{
    if (!qIsFinite(value)) return QString();
    return QString::number(value, 'f', precision);
}

QString KeepTrackFetcher::formatDateTimeToStandard(const QString &value)
{
    QString s = value.trimmed();
    if (s.isEmpty()) return QString();
    QDateTime dt = QDateTime::fromString(s, Qt::ISODate);
    if (!dt.isValid()) dt = QDateTime::fromString(s, QStringLiteral("yyyy-MM-dd hh:mm:ss"));
    if (!dt.isValid()) dt = QDateTime::fromString(s, QStringLiteral("yyyy-MM-dd"));
    if (!dt.isValid()) return s;
    return dt.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"));
}

QString KeepTrackFetcher::satelliteTypeFromName(const QString &name)
{
    QString n = name.toUpper();
    if (n.contains("DEB") || n.contains("DEBRIS") || n.contains("FRAGMENT")) return QStringLiteral("Debris");
    if (n.contains("R/B") || n.contains("ROCKET")) return QStringLiteral("Rocket Body");
    if (n.contains("ISS") || n.contains("CSS") || n.contains("TIANGONG") || n.contains("TIANHE") || n.contains("WENTIAN") || n.contains("MENGTIAN")) return QStringLiteral("Space Station");
    if (n.contains("STARLINK") || n.contains("ONEWEB") || n.contains("IRIDIUM") || n.contains("ORBCOMM") || n.contains("INTELSAT") || n.contains("SES") || n.contains("GLOBALSTAR")) return QStringLiteral("Communication");
    if (n.contains("GPS") || n.contains("BEIDOU") || n.contains("GALILEO") || n.contains("GLONASS")) return QStringLiteral("Navigation");
    if (n.contains("NOAA") || n.contains("METEOR") || n.contains("FENGYUN") || n.contains("GOES") || n.contains("METEOSAT")) return QStringLiteral("Weather/Climate");
    if (n.contains("LANDSAT") || n.contains("SENTINEL") || n.contains("GAOFEN") || n.contains("YAOGAN") || n.contains("CBERS") || n.contains("SAR")) return QStringLiteral("Earth Observation/Remote Sensing");
    if (n.contains("COSMOS") || n.contains("USA ") || n.contains("NROL")) return QStringLiteral("Military/Unknown Purpose");
    if (n.contains("CUBESAT") || n.contains("TECH") || n.contains("TEST")) return QStringLiteral("Technology/Test/SmallSat");
    return QStringLiteral("Other/Unknown");
}

QString KeepTrackFetcher::constellationFromName(const QString &name, const QString &satType)
{
    QString n = name.toUpper();
    const QStringList brands { "STARLINK", "ONEWEB", "GPS", "BEIDOU", "GALILEO", "GLONASS", "IRIDIUM", "ORBCOMM", "GLOBALSTAR" };
    for (const QString &brand : brands) if (n.contains(brand)) return brand;
    if (satType == QStringLiteral("Debris") || satType == QStringLiteral("Rocket Body") || satType == QStringLiteral("Other/Unknown")) return QString();
    return satType;
}

int KeepTrackFetcher::objectTypeFromName(const QString &name, const QString &satType)
{
    QString n = name.toUpper();
    if (satType == QStringLiteral("Space Station")) return 6;
    if (satType == QStringLiteral("Debris")) return 3;
    if (satType == QStringLiteral("Rocket Body") || n.contains("R/B")) return 2;
    return 1;
}

int KeepTrackFetcher::orbitTypeFromElements(const OrbitalElements &ele)
{
    double periodSec = ele.periodMinutes * 60.0;
    if (periodSec > 0 && periodSec < 13500.0) return 0;
    if (periodSec >= 13500.0 && periodSec < 72000.0) return 1;
    if (periodSec >= 82800.0 && periodSec <= 100800.0) return 2;
    if (ele.eccentricity > 0.2) return 3;
    if (qAbs(ele.inclinationDeg - 63.4) < 2.0) return 6;
    return 0;
}

bool KeepTrackFetcher::calculateOrbitalElementsFromTle(const QString &line2, OrbitalElements &ele)
{
    ele = OrbitalElements();
    QString l = line2.trimmed();
    bool ok = l.size() >= 63;
    if (ok) {
        bool okNorad=false, okInc=false, okRaan=false, okEcc=false, okArg=false, okMean=false, okMotion=false;
        ele.noradId = l.mid(2, 5).trimmed();
        ele.noradId.toInt(&okNorad);
        ele.inclinationDeg = l.mid(8, 8).trimmed().toDouble(&okInc);
        ele.raanDeg = l.mid(17, 8).trimmed().toDouble(&okRaan);
        QString eccText = l.mid(26, 7).trimmed();
        ele.eccentricity = (QStringLiteral("0.") + eccText).toDouble(&okEcc);
        ele.argPerigeeDeg = l.mid(34, 8).trimmed().toDouble(&okArg);
        ele.meanAnomalyDeg = l.mid(43, 8).trimmed().toDouble(&okMean);
        ele.tleMeanMotionText = l.mid(52, 11).trimmed();
        ele.meanMotionRevPerDay = ele.tleMeanMotionText.toDouble(&okMotion);
        ok = okNorad && okInc && okRaan && okEcc && okArg && okMean && okMotion;
    }
    if (!ok) {
        QStringList p = l.split(QRegularExpression("\\s+"), QString::SkipEmptyParts);
        if (p.size() < 8) return false;
        bool okInc=false, okRaan=false, okEcc=false, okArg=false, okMean=false, okMotion=false;
        ele.noradId = p.value(1);
        ele.inclinationDeg = p.value(2).toDouble(&okInc);
        ele.raanDeg = p.value(3).toDouble(&okRaan);
        ele.eccentricity = (QStringLiteral("0.") + p.value(4)).toDouble(&okEcc);
        ele.argPerigeeDeg = p.value(5).toDouble(&okArg);
        ele.meanAnomalyDeg = p.value(6).toDouble(&okMean);
        ele.tleMeanMotionText = p.value(7);
        ele.meanMotionRevPerDay = ele.tleMeanMotionText.toDouble(&okMotion);
        ok = okInc && okRaan && okEcc && okArg && okMean && okMotion;
    }
    if (!ok || ele.meanMotionRevPerDay <= 0.0) return false;
    double nRadPerSec = ele.meanMotionRevPerDay * 2.0 * M_PI / 86400.0;
    ele.semiMajorAxisKm = qPow(kMu / (nRadPerSec * nRadPerSec), 1.0 / 3.0);
    ele.periodMinutes = 1440.0 / ele.meanMotionRevPerDay;
    ele.perigeeHeightKm = ele.semiMajorAxisKm * (1.0 - ele.eccentricity) - kEarthRadius;
    ele.apogeeHeightKm = ele.semiMajorAxisKm * (1.0 + ele.eccentricity) - kEarthRadius;
    ele.valid = true;
    return true;
}

QDateTime KeepTrackFetcher::parseTleEpochUtc(const QString &line1)
{
    if (line1.size() < 32) return QDateTime();
    bool okYear = false, okDay = false;
    int yy = line1.mid(18, 2).toInt(&okYear);
    double dayOfYear = line1.mid(20, 12).trimmed().toDouble(&okDay);
    if (!okYear || !okDay) return QDateTime();
    int year = yy >= 57 ? 1900 + yy : 2000 + yy;
    int dayInteger = static_cast<int>(qFloor(dayOfYear));
    double dayFraction = dayOfYear - dayInteger;
    QDate date(year, 1, 1);
    if (!date.isValid()) return QDateTime();
    QDateTime dt(date.addDays(dayInteger - 1), QTime(0, 0, 0), Qt::UTC);
    return dt.addMSecs(static_cast<qint64>(dayFraction * 86400.0 * 1000.0));
}

double KeepTrackFetcher::tleEpochUnixSeconds(const QString &line1)
{
    QDateTime dt = parseTleEpochUtc(line1);
    return dt.isValid() ? static_cast<double>(dt.toSecsSinceEpoch()) + dt.time().msec() / 1000.0 : 0.0;
}

bool KeepTrackFetcher::calculateCurrentGeoPositionFromTle(const QString &line1, const QString &line2, GeoPosition &pos)
{
    pos = GeoPosition();
    OrbitalElements ele;
    if (!calculateOrbitalElementsFromTle(line2, ele)) return false;
    QDateTime epochUtc = parseTleEpochUtc(line1);
    if (!epochUtc.isValid()) return false;
    QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    double dtSec = epochUtc.secsTo(nowUtc);
    double a = ele.semiMajorAxisKm;
    double e = ele.eccentricity;
    double inc = ele.inclinationDeg * M_PI / 180.0;
    double raan = ele.raanDeg * M_PI / 180.0;
    double argPerigee = ele.argPerigeeDeg * M_PI / 180.0;
    double meanAnomaly0 = ele.meanAnomalyDeg * M_PI / 180.0;
    double nRadPerSec = ele.meanMotionRevPerDay * 2.0 * M_PI / 86400.0;
    double M = normalizeRad(meanAnomaly0 + nRadPerSec * dtSec);
    double E = M;
    for (int i = 0; i < 20; ++i) {
        double dE = -(E - e * qSin(E) - M) / (1.0 - e * qCos(E));
        E += dE;
        if (qAbs(dE) < 1e-12) break;
    }
    double xOrb = a * (qCos(E) - e);
    double yOrb = a * qSqrt(qMax(0.0, 1.0 - e * e)) * qSin(E);
    double cosO = qCos(raan), sinO = qSin(raan), cosI = qCos(inc), sinI = qSin(inc), cosW = qCos(argPerigee), sinW = qSin(argPerigee);
    double xEci = (cosO * cosW - sinO * sinW * cosI) * xOrb + (-cosO * sinW - sinO * cosW * cosI) * yOrb;
    double yEci = (sinO * cosW + cosO * sinW * cosI) * xOrb + (-sinO * sinW + cosO * cosW * cosI) * yOrb;
    double zEci = (sinW * sinI) * xOrb + (cosW * sinI) * yOrb;
    double theta = gmstRad(nowUtc);
    double xEcef = qCos(theta) * xEci + qSin(theta) * yEci;
    double yEcef = -qSin(theta) * xEci + qCos(theta) * yEci;
    return ecefToGeodetic(xEcef, yEcef, zEci, pos);
}
