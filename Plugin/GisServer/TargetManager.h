#ifndef TARGETMANAGER_H
#define TARGETMANAGER_H

#include <QObject>
#include <QList>
#include <QHash>
#include <QPair>
#include <QSet>
#include <QJsonArray>

enum TargetType
{
    TARGET_PLANE,     // 0
    TARGET_SHIP,      // 1
    TARGET_CAR,       // 2
    TARGET_PERSON,    // 3
    TARGET_STATIC,    // 4
    TARGET_SATELLITE, // 5
    TARGET_OTHER      // 6
};

struct Target
{
    int id;
    char cType[20];
    char cTargetname[20];
    char cCountry[20];
    int cJM;
    double dlat;
    double dlng;
    double dalt; // km
    long long lltime;
    TargetType type;
    double dheading;
    double dpitch;
    double droll;
    double dspeed;

    // 卫星 Kepler 六根数
    double dsemi_major;
    double deccentricity;
    double dinclination;
    double draan;
    double darg_perigee;
    double dmeanAnomaly;
};

class TargetManager : public QObject
{
    Q_OBJECT
public:
    explicit TargetManager(QObject *parent = nullptr);

    void init();
    void update();
    QByteArray toJson() const;
    const QList<Target> &targets() const { return m_targets; }

    // 动态添加目标
    void addSatellite(int id, const QString &name, double lng, double lat);
    void addVehicle(int id, const QString &name, double lng, double lat);
    void removeDevice(int id);
    void setDeviceVisible(int id, bool visible);
    void clearAll();

private:
    void moveTarget(Target &t, double dtSec);

    static constexpr double PI = 3.14159265358979323846;
    static constexpr double EARTH_RADIUS_KM = 6371.0;
    static constexpr double EARTH_MU = 398600.4418;
    static constexpr double EARTH_OMEGA = 7.2921159e-5;
    static constexpr double SIM_TIME_STEP = 10.0;
    static double deg2rad(double d) { return d * PI / 180.0; }
    static double rad2deg(double r) { return r * 180.0 / PI; }
    static double solveKepler(double M, double e);
    void computeGroundTrack(Target &sat, double simTime);

    QHash<int, QPair<double, double>> m_stepStore;
    QHash<int, QPair<double, double>> m_prevPosStore;
    QSet<int> m_hiddenIds;
    QList<Target> m_targets;
    double m_simTime = 0.0;
};

#endif // TARGETMANAGER_H
