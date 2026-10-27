#include <QCoreApplication>
#include <QUdpSocket>
#include <QTimer>
#include <QDebug>
#include <QDateTime>
#include <cstring>
#include <cmath>
#include "TargetStruct.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QUdpSocket udp;
    const quint16 kTargetPort = 60003;
    const QString kTargetHost = "127.0.0.1";

    qDebug() << "=== TestSender ===";
    qDebug() << "目标:" << kTargetHost << ":" << kTargetPort;
    qDebug() << "频率: 每秒 1 次，每次 3 个结构体（经纬度动态变化）";
    qDebug() << "sizeof(TargetStruct):" << sizeof(TargetStruct) << "bytes";

    // 动态步数（每秒递增，位置随之变化）
    int step = 0;

    auto buildPacket = [&step]() -> QByteArray
    {
        ++step;
        TargetStruct t[3];
        memset(t, 0, sizeof(t));

        // 卫星每次移动约 0.05°（轨道速度模拟）
        double satLng = 110.0 + step * 0.05;
        double satLat = 35.0 + step * 0.002;

        t[0].id = 1;
        strcpy(t[0].cType, "Yaogan-30");
        strcpy(t[0].cTargetname, "遥感三十号");
        strcpy(t[0].cCountry, "中国");
        t[0].cJM = 1;
        t[0].dlat = satLat;
        t[0].dlng = satLng;
        t[0].dalt = 600.0;
        t[0].lltime = QDateTime::currentMSecsSinceEpoch();
        t[0].type = TARGET_SATELLITE;
        t[0].dheading = fmod(45.0 + step * 0.5, 360.0);
        t[0].dspeed = 7600.0;
        t[0].dsemi_major = 6978.0;
        t[0].deccentricity = 0.001;
        t[0].dinclination = 63.4;
        t[0].draan = 120.0;
        t[0].darg_perigee = 270.0;
        t[0].dmeanAnomaly = fmod(step * 1.0, 360.0);

        // 飞机向东飞行
        double planeLng = 115.2 - step * 0.1;
        double planeLat = 36.5 + step * 0.005;

        t[1].id = 2;
        strcpy(t[1].cType, "J-20");
        strcpy(t[1].cTargetname, "歼-20");
        strcpy(t[1].cCountry, "中国");
        t[1].cJM = 1;
        t[1].dlat = planeLat;
        t[1].dlng = planeLng;
        t[1].dalt = 10.0;
        t[1].lltime = QDateTime::currentMSecsSinceEpoch();
        t[1].type = TARGET_PLANE;
        t[1].dheading = 90.0;
        t[1].dspeed = 680.0;

        // 舰船向南航行
        double shipLat = 24.5 - step * 0.003;
        double shipLng = 118.0 + step * 0.002;

        t[2].id = 3;
        strcpy(t[2].cType, "Type-055");
        strcpy(t[2].cTargetname, "055 大驱");
        strcpy(t[2].cCountry, "中国");
        t[2].cJM = 1;
        t[2].dlat = shipLat;
        t[2].dlng = shipLng;
        t[2].dalt = 0.0;
        t[2].lltime = QDateTime::currentMSecsSinceEpoch();
        t[2].type = TARGET_SHIP;
        t[2].dheading = 180.0;
        t[2].dspeed = 15.4;

        return QByteArray(reinterpret_cast<char *>(t), sizeof(t));
    };

    // 定时发送
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]()
                     {
        QByteArray packet = buildPacket();
        qint64 sent = udp.writeDatagram(packet, QHostAddress(kTargetHost), kTargetPort);
        qDebug() << "[发送]" << packet.size() << "字节 →" << kTargetHost << ":" << kTargetPort
                 << "结果:" << (sent > 0 ? "OK" : "FAIL"); });
    timer.start(1000);

    // 立即发送一次
    QByteArray packet = buildPacket();
    udp.writeDatagram(packet, QHostAddress(kTargetHost), kTargetPort);

    return app.exec();
}
