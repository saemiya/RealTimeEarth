#include "ZoomChartView.h"
#include <QWheelEvent>
#include <QMouseEvent>
#include <QLineSeries>
#pragma execution_character_set("utf-8")

ZoomChartView::ZoomChartView(QChart *chart, QWidget *parent)
    : QChartView(chart, parent)
{
    setRubberBand(QChartView::NoRubberBand);
    setRenderHint(QPainter::Antialiasing);
    setMouseTracking(true);
}


void ZoomChartView::wheelEvent(::QWheelEvent *event)
{
    if (!m_wheel || !chart()) { QChartView::wheelEvent(event); return; }
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    const int delta = event->angleDelta().y();
#else
    const int delta = event->delta();
#endif
    const double step = 1.15;
    const double factor = (delta > 0) ? step : (1.0 / step);
    zoomAt(event->pos(), factor);
    emit viewChanged();
    event->accept();
}


void ZoomChartView::mousePressEvent(::QMouseEvent *event)
{
    if (m_canPan && event->button() == Qt::LeftButton) {
        m_panning = true; m_last = event->pos(); setCursor(Qt::ClosedHandCursor);
        event->accept(); return;
    }
    QChartView::mousePressEvent(event);
}


void ZoomChartView::mouseMoveEvent(::QMouseEvent *event)
{
    if (m_panning && chart()) {
        panBy(m_last, event->pos()); m_last = event->pos(); emit viewChanged();
        event->accept(); return;
    }
    QChartView::mouseMoveEvent(event);
}


void ZoomChartView::mouseReleaseEvent(::QMouseEvent *event)
{
    if (m_panning && event->button() == Qt::LeftButton) {
        m_panning = false; unsetCursor(); event->accept(); return;
    }
    QChartView::mouseReleaseEvent(event);
}


void ZoomChartView::mouseDoubleClickEvent(::QMouseEvent *event)
{
    if (!chart()) return;


    double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300;
    const auto list = chart()->series();
    for (int i = 0; i < list.size(); ++i) {
        QLineSeries *ls = qobject_cast<QLineSeries*>(list.at(i));
        if (!ls) continue;
        const QVector<QPointF> pts = ls->pointsVector();
        for (int j = 0; j < pts.size(); ++j) {
            const QPointF &p = pts.at(j);
            if (p.x() < minX) minX = p.x(); if (p.x() > maxX) maxX = p.x();
            if (p.y() < minY) minY = p.y(); if (p.y() > maxY) maxY = p.y();
        }
    }


    if (minX < maxX && minY < maxY) {
        QValueAxis *ax = qobject_cast<QValueAxis*>(chart()->axes(Qt::Horizontal).value(0));
        QValueAxis *ay = qobject_cast<QValueAxis*>(chart()->axes(Qt::Vertical).value(0));
        if (ax && ay) { ax->setRange(minX, maxX); ay->setRange(minY, maxY); }
    }


    emit resetAsked();
    event->accept();
}


void ZoomChartView::zoomAt(const QPoint &pos, double factor)
{
    if (!chart()) return;
    QValueAxis *ax = qobject_cast<QValueAxis*>(chart()->axes(Qt::Horizontal).value(0));
    QValueAxis *ay = qobject_cast<QValueAxis*>(chart()->axes(Qt::Vertical).value(0));
    if (!ax || !ay) return;


    const QPointF v = chart()->mapToValue(pos);
    const double minX = ax->min(), maxX = ax->max();
    const double minY = ay->min(), maxY = ay->max();


    const double nMinX = v.x() - (v.x() - minX) / factor;
    const double nMaxX = v.x() + (maxX - v.x()) / factor;
    const double nMinY = v.y() - (v.y() - minY) / factor;
    const double nMaxY = v.y() + (maxY - v.y()) / factor;


    ax->setRange(nMinX, nMaxX); ay->setRange(nMinY, nMaxY);
}


void ZoomChartView::panBy(const QPoint &from, const QPoint &to)
{
    if (!chart()) return;
    QValueAxis *ax = qobject_cast<QValueAxis*>(chart()->axes(Qt::Horizontal).value(0));
    QValueAxis *ay = qobject_cast<QValueAxis*>(chart()->axes(Qt::Vertical).value(0));
    if (!ax || !ay) return;


    const QPointF v1 = chart()->mapToValue(from);
    const QPointF v2 = chart()->mapToValue(to);
    const QPointF dv = v1 - v2;


    ax->setRange(ax->min() + dv.x(), ax->max() + dv.x());
    ay->setRange(ay->min() + dv.y(), ay->max() + dv.y());
}
