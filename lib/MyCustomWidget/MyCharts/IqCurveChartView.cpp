#include "IqCurveChartView.h"
#include <QWheelEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QBrush>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QAbstractSeries>
#include <QtMath>
#pragma execution_character_set("utf-8")

IqCurveChartView::IqCurveChartView(QChart *chart, QWidget *parent)
    : QChartView(chart, parent)
{
    setRubberBand(QChartView::NoRubberBand);
    setRenderHint(QPainter::Antialiasing);
    setMouseTracking(true);
    if (viewport())
        viewport()->installEventFilter(this);
}

QPoint IqCurveChartView::viewportToView(const QPoint &viewportPos) const
{
    if (!viewport())
        return viewportPos;
    return viewport()->mapTo(this, viewportPos);
}

void IqCurveChartView::zoomAtViewPos(const QPoint &viewPos, double factor)
{
    if (!chart())
        return;
    auto *ax = qobject_cast<QValueAxis *>(chart()->axes(Qt::Horizontal).value(0));
    auto *ay = qobject_cast<QValueAxis *>(chart()->axes(Qt::Vertical).value(0));
    if (!ax || !ay)
        return;

    const QPointF v = chart()->mapToValue(viewPos);
    const double minX = ax->min(), maxX = ax->max();

    const double nMinX = v.x() - (v.x() - minX) / factor;
    const double nMaxX = v.x() + (maxX - v.x()) / factor;

    ax->setRange(nMinX, nMaxX);
}

void IqCurveChartView::panByView(const QPoint &viewFrom, const QPoint &viewTo)
{
    if (!chart())
        return;
    auto *ax = qobject_cast<QValueAxis *>(chart()->axes(Qt::Horizontal).value(0));
    auto *ay = qobject_cast<QValueAxis *>(chart()->axes(Qt::Vertical).value(0));
    if (!ax || !ay)
        return;

    const QPointF v1 = chart()->mapToValue(viewFrom);
    const QPointF v2 = chart()->mapToValue(viewTo);
    const QPointF dv = v1 - v2;

    ax->setRange(ax->min() + dv.x(), ax->max() + dv.x());
    ay->setRange(ay->min() + dv.y(), ay->max() + dv.y());
}

void IqCurveChartView::fitAllLineSeriesToAxes()
{
    if (!chart())
        return;

    double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300;
    const auto list = chart()->series();
    for (QAbstractSeries *s : list) {
        auto *ls = qobject_cast<QLineSeries *>(s);
        if (!ls)
            continue;
        const QVector<QPointF> pts = ls->pointsVector();
        for (const QPointF &p : pts) {
            minX = qMin(minX, p.x());
            maxX = qMax(maxX, p.x());
            minY = qMin(minY, p.y());
            maxY = qMax(maxY, p.y());
        }
    }

    if (minX < maxX && minY < maxY) {
        auto *ax = qobject_cast<QValueAxis *>(chart()->axes(Qt::Horizontal).value(0));
        auto *ay = qobject_cast<QValueAxis *>(chart()->axes(Qt::Vertical).value(0));
        if (ax && ay) {
            ax->setRange(minX, maxX);
            ay->setRange(minY, maxY);
        }
    }
    emit resetAsked();
}

void IqCurveChartView::applyBoxZoomFromRubber()
{
    if (!chart() || m_rubberViewRect.width() < 4 || m_rubberViewRect.height() < 4)
        return;

    auto *ax = qobject_cast<QValueAxis *>(chart()->axes(Qt::Horizontal).value(0));
    auto *ay = qobject_cast<QValueAxis *>(chart()->axes(Qt::Vertical).value(0));
    if (!ax || !ay)
        return;

    const QRect r = m_rubberViewRect.normalized();
    const QPointF v1 = chart()->mapToValue(r.topLeft());
    const QPointF v2 = chart()->mapToValue(r.bottomRight());
    const double minX = qMin(v1.x(), v2.x());
    const double maxX = qMax(v1.x(), v2.x());
    const double minY = qMin(v1.y(), v2.y());
    const double maxY = qMax(v1.y(), v2.y());
    if (minX < maxX && minY < maxY) {
        ax->setRange(minX, maxX);
        ay->setRange(minY, maxY);
        emit viewChanged();
    }
}

bool IqCurveChartView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != viewport())
        return QChartView::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *me = static_cast<QMouseEvent *>(event);
        const QPoint viewPos = viewportToView(me->pos());
        const bool ctrl = (me->modifiers() & Qt::ControlModifier) != 0;

        if (me->button() == Qt::LeftButton) {
            if (m_boxZoom && ctrl) {
                m_boxSelecting = true;
                m_boxOriginView = viewPos;
                m_rubberViewRect = QRect(viewPos, QSize());
                update();
                return true;
            }
            if (m_pan) {
                m_panning = true;
                m_lastViewPos = viewPos;
                setCursor(Qt::ClosedHandCursor);
                return true;
            }
        }
        break;
    }
    case QEvent::MouseMove: {
        auto *me = static_cast<QMouseEvent *>(event);
        const QPoint viewPos = viewportToView(me->pos());
        if (m_boxSelecting) {
            m_rubberViewRect = QRect(m_boxOriginView, viewPos).normalized();
            update();
            return true;
        }
        if (m_panning && chart()) {
            panByView(m_lastViewPos, viewPos);
            m_lastViewPos = viewPos;
            emit viewChanged();
            return true;
        }
        break;
    }
    case QEvent::MouseButtonRelease: {
        auto *me = static_cast<QMouseEvent *>(event);
        const QPoint viewPos = viewportToView(me->pos());
        if (me->button() == Qt::LeftButton) {
            if (m_boxSelecting) {
                m_boxSelecting = false;
                m_rubberViewRect = QRect(m_boxOriginView, viewPos).normalized();
                applyBoxZoomFromRubber();
                m_rubberViewRect = QRect();
                update();
                unsetCursor();
                return true;
            }
            if (m_panning) {
                m_panning = false;
                unsetCursor();
                return true;
            }
        }
        break;
    }
    case QEvent::MouseButtonDblClick: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            fitAllLineSeriesToAxes();
            event->accept();
            return true;
        }
        break;
    }
    case QEvent::Wheel: {
        auto *we = static_cast<QWheelEvent *>(event);
        if (!m_wheel || !chart())
            break;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const int delta = we->angleDelta().y();
        const QPoint viewPos = viewportToView(we->position().toPoint());
#else
        const int delta = we->delta();
        const QPoint viewPos = viewportToView(we->pos());
#endif
        if (delta == 0)
            break;
        const double step = 1.15;
        const double factor = (delta > 0) ? step : (1.0 / step);
        zoomAtViewPos(viewPos, factor);
        emit viewChanged();
        event->accept();
        return true;
    }
    default:
        break;
    }

    return QChartView::eventFilter(watched, event);
}

void IqCurveChartView::wheelEvent(::QWheelEvent *event)
{
    if (!m_wheel || !chart()) {
        QChartView::wheelEvent(event);
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const int delta = event->angleDelta().y();
    const QPoint viewPos = event->position().toPoint();
#else
    const int delta = event->delta();
    const QPoint viewPos = event->pos();
#endif
    const double step = 1.15;
    const double factor = (delta > 0) ? step : (1.0 / step);
    zoomAtViewPos(viewPos, factor);
    emit viewChanged();
    event->accept();
}

void IqCurveChartView::paintEvent(QPaintEvent *event)
{
    QChartView::paintEvent(event);
    if (!m_boxSelecting && m_rubberViewRect.isNull())
        return;
    if (m_rubberViewRect.width() < 2 && m_rubberViewRect.height() < 2)
        return;

    QPainter p(this);
    p.setPen(QPen(QColor(255, 220, 0), 1, Qt::DashLine));
    p.setBrush(QColor(255, 220, 0, 35));
    p.drawRect(m_rubberViewRect);
}
