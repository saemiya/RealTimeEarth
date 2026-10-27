#ifndef JSONSTRUCT_H
#define JSONSTRUCT_H

#pragma pack(push, 1)

#include <QtGlobal>

struct DeviceBase{
    quint8 deviceID;                    //设备Id
    quint8 DeviceType;                  //设备类型
    double m_longitude;                 //经度
    double m_latitude;                  //纬度
    double m_height;                    //高度
    double m_scale;                     //模型缩放比例
    double m_azimuth;                   //方位角
    double m_pitch;                     //俯仰角
    double m_yaw;                       //偏航角
    double m_beam;                      //波束指向
};

#pragma pack(pop)

#endif
