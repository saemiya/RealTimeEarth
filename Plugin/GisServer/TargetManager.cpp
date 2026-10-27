#include "targetmanager.h"
#include <QDebug>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtMath>
#include <cstdlib>
#include <ctime>
#include <cstring>

TargetManager::TargetManager(QObject *parent)
    : QObject(parent)
{
    srand(static_cast<unsigned>(time(nullptr)));
}

void TargetManager::init()
{
    m_targets.clear();
    m_stepStore.clear();
    m_prevPosStore.clear();
    m_simTime = 0.0;

    // 卫星：类 ISS 轨道
//    Target s;
//    memset(&s, 0, sizeof(s));
//    s.id = 4;
//    strncpy(s.cTargetname, "卫星-D", sizeof(s.cTargetname) - 1);
//    strncpy(s.cType, "侦察卫星", sizeof(s.cType) - 1);
//    strncpy(s.cCountry, "中国", sizeof(s.cCountry) - 1);
//    s.type = TARGET_SATELLITE;
//    s.dsemi_major = EARTH_RADIUS_KM + 420.0;
//    s.deccentricity = 0.0005;
//    s.dinclination = 51.6;
//    s.draan = 60.0;
//    s.darg_perigee = 0.0;
//    s.dmeanAnomaly = 0.0;
//    s.lltime = QDateTime::currentSecsSinceEpoch();
//    computeGroundTrack(s, 0.0);
//    m_targets.append(s);

//    qDebug() << "[TargetManager] 初始化" << m_targets.size() << "个目标";
}

void TargetManager::addSatellite(int id, const QString &name, double lng, double lat)
{
    Target s;
    memset(&s, 0, sizeof(s));
    s.id = id;
    strncpy(s.cTargetname, name.toUtf8().constData(), sizeof(s.cTargetname) - 1);
    strncpy(s.cType, "卫星", sizeof(s.cType) - 1);
    strncpy(s.cCountry, "中国", sizeof(s.cCountry) - 1);
    s.type = TARGET_SATELLITE;
    s.dsemi_major = EARTH_RADIUS_KM + 420.0;
    s.deccentricity = 0.0005;
    s.dinclination = 51.6;
    s.draan = lng + (m_targets.size() * 30.0); // 升交点按经度偏移
    s.darg_perigee = 0.0;
    s.dmeanAnomaly = 0.0;
    s.lltime = QDateTime::currentSecsSinceEpoch();
    computeGroundTrack(s, 0.0);
    m_targets.append(s);
    qDebug() << "[TargetManager] 添加卫星:" << id << name;
}

void TargetManager::addVehicle(int id, const QString &name, double lng, double lat)
{
    Target v;
    memset(&v, 0, sizeof(v));
    v.id = id;
    strncpy(v.cTargetname, name.toUtf8().constData(), sizeof(v.cTargetname) - 1);
    strncpy(v.cType, "车辆", sizeof(v.cType) - 1);
    strncpy(v.cCountry, "中国", sizeof(v.cCountry) - 1);
    v.cJM = 1;
    v.type = TARGET_CAR;
    v.dlat = lat + (rand() % 100) / 1000.0;
    v.dlng = lng + (rand() % 100) / 1000.0;
    v.dalt = 0.0;
    v.lltime = QDateTime::currentSecsSinceEpoch();
    m_stepStore[id] = qMakePair(-0.03, 0.015);
    m_prevPosStore[id] = qMakePair(v.dlat, v.dlng);
    m_targets.append(v);
    qDebug() << "[TargetManager] 添加车辆:" << id << name;
}

void TargetManager::clearAll()
{
    m_targets.clear();
    m_stepStore.clear();
    m_prevPosStore.clear();
    // 重新初始化默认卫星
    Target s;
    memset(&s, 0, sizeof(s));
    s.id = 4;
    strncpy(s.cTargetname, "卫星-D", sizeof(s.cTargetname) - 1);
    strncpy(s.cType, "侦察卫星", sizeof(s.cType) - 1);
    strncpy(s.cCountry, "中国", sizeof(s.cCountry) - 1);
    s.type = TARGET_SATELLITE;
    s.dsemi_major = EARTH_RADIUS_KM + 420.0;
    s.deccentricity = 0.0005;
    s.dinclination = 51.6;
    s.draan = 60.0;
    s.darg_perigee = 0.0;
    s.dmeanAnomaly = 0.0;
    s.lltime = QDateTime::currentSecsSinceEpoch();
    computeGroundTrack(s, 0.0);
    m_targets.append(s);
    qDebug() << "[TargetManager] 已清除所有目标（保留默认卫星）";
    m_hiddenIds.clear();
}

void TargetManager::removeDevice(int id)
{
    for (int i = 0; i < m_targets.size(); i++)
    {
        if (m_targets[i].id == id)
        {
            m_targets.removeAt(i);
            m_stepStore.remove(id);
            m_prevPosStore.remove(id);
            m_hiddenIds.remove(id);
            qDebug() << "[TargetManager] 移除设备:" << id;
            return;
        }
    }
}

void TargetManager::setDeviceVisible(int id, bool visible)
{
    if (visible)
        m_hiddenIds.remove(id);
    else
        m_hiddenIds.insert(id);
    qDebug() << "[TargetManager] 设备" << id << (visible ? "显示" : "隐藏");
}

// ============================================================
void TargetManager::moveTarget(Target &t, double dtSec)
{
    auto step = m_stepStore.value(t.id, qMakePair(0.0, 0.0));
    double latStep = step.first, lngStep = step.second;
    double prevLat = t.dlat, prevLng = t.dlng;
    t.dlat += latStep;
    t.dlng += lngStep;
    if (t.dlat > 42.0)
    {
        t.dlat = 42.0;
        latStep = -latStep;
    }
    else if (t.dlat < 18.0)
    {
        t.dlat = 18.0;
        latStep = -latStep;
    }
    if (t.dlng > 125.0)
    {
        t.dlng = 125.0;
        lngStep = -lngStep;
    }
    else if (t.dlng < 108.0)
    {
        t.dlng = 108.0;
        lngStep = -lngStep;
    }
    m_stepStore[t.id] = qMakePair(latStep, lngStep);
    double dLatDeg = t.dlat - prevLat, dLngDeg = t.dlng - prevLng;
    double cosLat = cos(deg2rad(t.dlat));
    t.dspeed = sqrt(pow(dLatDeg * 111320.0, 2) +
                    pow(dLngDeg * 111320.0 * cosLat, 2)) /
               dtSec;
    t.dheading = rad2deg(atan2(dLngDeg * 111320.0 * cosLat, dLatDeg * 111320.0));
    if (t.dheading < 0)
        t.dheading += 360.0;
}

void TargetManager::update()
{
    qint64 nowSec = QDateTime::currentSecsSinceEpoch();
    for (int i = 0; i < m_targets.size(); i++)
    {
        Target &t = m_targets[i];
        if (t.type == TARGET_SATELLITE)
        {
            m_simTime += SIM_TIME_STEP;
            computeGroundTrack(t, m_simTime);
        }
        else
        {
            qint64 dt = nowSec - t.lltime;
            if (dt > 0)
                moveTarget(t, static_cast<double>(dt));
        }
        t.lltime = nowSec;
    }
}

QByteArray TargetManager::toJson() const
{
    QJsonArray arr;
    for (const auto &t : m_targets)
    {
        QJsonObject obj;
        obj["id"] = t.id;
        obj["name"] = QString::fromUtf8(t.cTargetname);
        obj["type"] = QString::fromUtf8(t.cType);
        obj["typeIdx"] = static_cast<int>(t.type);
        obj["country"] = QString::fromUtf8(t.cCountry);
        obj["jm"] = t.cJM;
        obj["lat"] = QString::number(t.dlat, 'f', 4);
        obj["lng"] = QString::number(t.dlng, 'f', 4);
        obj["alt"] = QString::number(t.dalt, 'f', 1);
        obj["heading"] = QString::number(t.dheading, 'f', 1);
        obj["pitch"] = QString::number(t.dpitch, 'f', 1);
        obj["roll"] = QString::number(t.droll, 'f', 1);
        obj["speed"] = QString::number(t.dspeed, 'f', 1);
        obj["time"] = static_cast<double>(t.lltime);
        arr.append(obj);
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);
}

// ============================================================
double TargetManager::solveKepler(double M, double e)
{
    double E = M;
    for (int i = 0; i < 10; i++)
    {
        double dE = (E - e * sin(E) - M) / (1.0 - e * cos(E));
        E -= dE;
        if (fabs(dE) < 1e-12)
            break;
    }
    return E;
}

void TargetManager::computeGroundTrack(Target &sat, double simTime)
{
    double a = sat.dsemi_major, e = sat.deccentricity;
    double i = deg2rad(sat.dinclination), Om = deg2rad(sat.draan);
    double w = deg2rad(sat.darg_perigee), M0 = deg2rad(sat.dmeanAnomaly);
    double n = sqrt(EARTH_MU / (a * a * a));
    double M = fmod(M0 + n * simTime, 2.0 * PI);
    if (M < 0)
        M += 2.0 * PI;

    double Ev = (e < 0.001) ? M : solveKepler(M, e);
    double sn, cn;
    if (e < 0.001)
    {
        sn = sin(M);
        cn = cos(M);
    }
    else
    {
        double sE = sin(Ev), cE = cos(Ev), sq = sqrt(1 - e * e);
        sn = sq * sE / (1 - e * cE);
        cn = (cE - e) / (1 - e * cE);
    }
    double r = a * (1 - e * cos(Ev));
    double xo = r * cn, yo = r * sn;
    double cw = cos(-w), sw = sin(-w);
    double x1 = xo * cw - yo * sw, y1 = xo * sw + yo * cw;
    double ci = cos(-i), si = sin(-i);
    double y2 = y1 * ci, z2 = y1 * si;
    double cOm = cos(-Om), sOm = sin(-Om);
    double xe = x1 * cOm - y2 * sOm, ye = x1 * sOm + y2 * cOm, ze = z2;
    double gmst = EARTH_OMEGA * simTime;
    double cG = cos(-gmst), sG = sin(-gmst);
    double xf = xe * cG - ye * sG, yf = xe * sG + ye * cG, zf = ze;
    double rxy = sqrt(xf * xf + yf * yf);
    sat.dlng = rad2deg(atan2(yf, xf));
    sat.dlat = rad2deg(atan2(zf, rxy));
    sat.dalt = r - EARTH_RADIUS_KM;
    sat.dheading = fmod(rad2deg(atan2(yf, xf)) + 90.0, 360.0);
    if (sat.dheading < 0)
        sat.dheading += 360.0;
    sat.dspeed = sqrt(EARTH_MU / a) * 1000.0;
}
