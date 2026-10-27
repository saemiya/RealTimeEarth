#ifndef MINECHART_H
#define MINECHART_H


#include <QWidget>
#include <QtCharts/QChart>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QScatterSeries>
#include <QPointF>
#include <QVector>
#include "ZoomChartView.h"
#pragma execution_character_set("utf-8")
//规划点与实时点显示
//规划点需要传入QVector<QPointF>
//自定义表格ZoomChartView

QT_CHARTS_USE_NAMESPACE


class MineChart : public QWidget
{
    Q_OBJECT
public:
    explicit MineChart(QWidget *parent = nullptr);
    ~MineChart();


    // 初始化（默认轴名为经/纬）
    void init(const QString &title = QString::fromUtf8("经纬度轨迹"));
    // 同名重载：重载为标题行，X轴名称,Y轴名称
    void init(const QString &title, const QString &xUnit, const QString &yUnit);

    void setLineName(const QString PlanLine  = "" ,const QString RealTimeLine = "", const QString RealTimePoint = "");


    // 设置规划路径
    void setPlan(const QVector<QPointF>& path);


    // 追加单点（lon, lat）
    void addPoint(double lon, double lat);


public slots:
    // 批量追加
    void addPoints(const QVector<QPointF>& pts);


public:
    void clearPlan();
    void clearRt();


    void setAutoFit(bool on);
    void setMaxPoints(int maxPoints);
    void showRtPoints(bool on);


    void resetFit();


private slots:
    void onViewChange();
    void onUserReset();


private:
    void ensure(); // 确保线与点已完全初始化
    void fitAll(double m = 0.001);
    void expandIfNeed(double lon, double lat, double pad = 0.0005);


private:
    QChart* m_chart = nullptr;
    ZoomChartView* m_view = nullptr;
    QValueAxis* m_ax = nullptr; // X
    QValueAxis* m_ay = nullptr; // Y


    QLineSeries* m_planLine = nullptr; // 规划线
    QLineSeries* m_rtLine = nullptr; // 实时划线
    QScatterSeries* m_rtDots = nullptr; // 实时点


    bool m_autoFit = true; // 自动拟合
    int m_maxPts = 0; // 滚动窗口上限（0=无限）
    bool m_lock = false;// 拖动后窗口锁死
};


#endif // MINECHART_H
