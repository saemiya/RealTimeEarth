#ifndef IQCURVECHARTVIEW_H
#define IQCURVECHARTVIEW_H

#include "MyCustomWidget_global.h"
#include <QtCharts/QChartView>
#include <QPaintEvent>

QT_CHARTS_USE_NAMESPACE

/**
 * 中频 / IQ 类曲线图：滚轮缩放、左键拖拽平移、Ctrl+左键框选放大、双击拟合全部数据范围。
 * 输入在 viewport 上通过 eventFilter 处理，避免部分 Qt 版本下 QChartView::wheelEvent 与 override 声明不一致。
 */
class MYCUSTOMWIDGET_EXPORT IqCurveChartView : public QChartView
{
    Q_OBJECT
public:
    explicit IqCurveChartView(QChart *chart, QWidget *parent = nullptr);

    void setWheel(bool on) { m_wheel = on; }
    void setPan(bool on) { m_pan = on; }
    /** Ctrl + 左键拖动矩形框选放大到该区域 */
    void setBoxZoom(bool on) { m_boxZoom = on; }

signals:
    void viewChanged();
    void resetAsked();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(::QWheelEvent *event);

private:
    QPoint viewportToView(const QPoint &viewportPos) const;
    void zoomAtViewPos(const QPoint &viewPos, double factor);
    void panByView(const QPoint &viewFrom, const QPoint &viewTo);
    void applyBoxZoomFromRubber();
    void fitAllLineSeriesToAxes();

    bool m_wheel = true;
    bool m_pan = true;
    bool m_boxZoom = true;
    bool m_panning = false;
    bool m_boxSelecting = false;
    QPoint m_lastViewPos;
    QPoint m_boxOriginView;
    QRect m_rubberViewRect;
};

#endif // IQCURVECHARTVIEW_H
