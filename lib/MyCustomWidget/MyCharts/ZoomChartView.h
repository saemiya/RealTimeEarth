#ifndef ZOOMCHARTVIEW_H
#define ZOOMCHARTVIEW_H

//自定义的点线视图
#include <QtCharts/QChartView>
#include <QtCharts/QValueAxis>
#include <QPoint>
#pragma execution_character_set("utf-8")

QT_CHARTS_USE_NAMESPACE


class ZoomChartView : public QChartView
{
    Q_OBJECT
public:
    explicit ZoomChartView(QChart *chart, QWidget *parent = nullptr);


    void setWheel(bool on) { m_wheel = on; } // 允许滚轮缩放
    void setPan(bool on) { m_canPan = on; } // 允许拖拽平移


signals:
    void viewChanged(); // 改变视图
    void resetAsked(); // 复位


protected:
    void wheelEvent(::QWheelEvent *event) override;
    void mousePressEvent(::QMouseEvent *event) override;
    void mouseMoveEvent(::QMouseEvent *event) override;
    void mouseReleaseEvent(::QMouseEvent *event) override;
    void mouseDoubleClickEvent(::QMouseEvent *event) override;


private:
    void zoomAt(const QPoint &pos, double factor); // 指定像素点缩放
    void panBy(const QPoint &from, const QPoint &to); // 按像素偏移平移


private:
    bool m_wheel = true;
    bool m_canPan = true;
    bool m_panning = false;
    QPoint m_last; // 上一次鼠标像素
};


#endif // ZOOMCHARTVIEW_H
