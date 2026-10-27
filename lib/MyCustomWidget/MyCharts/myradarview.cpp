#include "myradarview.h"
#include <QPainter>
#include <QTimer>
#include <QtMath>
#include <QPaintEvent>
#include <QResizeEvent>

#pragma execution_character_set("utf-8")

MyRadarView::MyRadarView(QWidget *parent)
    : QWidget(parent)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(33);
    connect(m_timer, &QTimer::timeout, this, &MyRadarView::onSweepTick);
    if (m_sweepEnabled)
        m_timer->start();
    applyMinimumSizeFromRadar();
}

void MyRadarView::applyMinimumSizeFromRadar()
{
    const int side = m_radarDiameter + 2 * m_labelRingDepth + 8;
    const int bottomExtra = m_rangeLabel.isEmpty() ? 6 : m_rangeLabelReserve;
    setMinimumSize(side, side + bottomExtra);
    updateGeometry();
}

void MyRadarView::setRadarDiameter(int diameterPixels)
{
    m_radarDiameter = qMax(80, diameterPixels);
    applyMinimumSizeFromRadar();
    update();
}

void MyRadarView::setAzimuthLabelStep(int degrees)
{
    m_azimuthLabelStepDeg = qBound(1, degrees, 90);
    update();
}

void MyRadarView::setAzimuthLabelsVisible(bool on)
{
    m_azimuthLabelsVisible = on;
    update();
}

QSize MyRadarView::minimumSizeHint() const
{
    const int side = m_radarDiameter + 2 * m_labelRingDepth + 8;
    const int bottomExtra = m_rangeLabel.isEmpty() ? 6 : m_rangeLabelReserve;
    return QSize(side, side + bottomExtra);
}

QSize MyRadarView::sizeHint() const
{
    return minimumSizeHint();
}

void MyRadarView::clearBlips()
{
    m_blips.clear();
    update();
}

void MyRadarView::addBlip(double azimuthDegrees, double distance01)
{
    const double d = qBound(0.0, distance01, 1.0);
    m_blips.append(QPointF(azimuthDegrees, d));
    update();
}

void MyRadarView::setBlips(const QVector<QPointF> &points)
{
    m_blips = points;
    update();
}

void MyRadarView::setSweepEnabled(bool on)
{
    m_sweepEnabled = on;
    if (on)
        m_timer->start();
    else
        m_timer->stop();
    update();
}

void MyRadarView::setSweepSpeed(double degreesPerSecond)
{
    m_sweepSpeedDps = qMax(0.0, degreesPerSecond);
}

void MyRadarView::setSweepIntervalMs(int ms)
{
    m_timer->setInterval(qMax(8, ms));
}

void MyRadarView::setRangeLabel(const QString &text)
{
    m_rangeLabel = text;
    applyMinimumSizeFromRadar();
    update();
}

void MyRadarView::onSweepTick()
{
    if (!m_sweepEnabled)
        return;
    const double dt = m_timer->interval() / 1000.0;
    m_sweepAngleDeg += m_sweepSpeedDps * dt;
    while (m_sweepAngleDeg >= 360.0)
        m_sweepAngleDeg -= 360.0;
    while (m_sweepAngleDeg < 0.0)
        m_sweepAngleDeg += 360.0;
    update();
}

QPointF MyRadarView::pointOnRay(const QPointF &center, double distanceFromCenter,
                                double azimuthDeg) const
{
    const double rad = qDegreesToRadians(azimuthDeg);
    return QPointF(center.x() + distanceFromCenter * qSin(rad),
                   center.y() - distanceFromCenter * qCos(rad));
}

QPointF MyRadarView::polarToScreen(const QPointF &center, double radiusPx,
                                   double azimuthDeg, double distance01) const
{
    const double d = qBound(0.0, distance01, 1.0) * radiusPx;
    return pointOnRay(center, d, azimuthDeg);
}

void MyRadarView::drawBackgroundDisk(QPainter &p, const QPointF &c, double r) const
{
    QRadialGradient rg(c, r);
    rg.setColorAt(0.0, QColor(5, 35, 12));
    rg.setColorAt(0.65, QColor(2, 22, 8));
    rg.setColorAt(1.0, QColor(0, 10, 4));
    p.setPen(Qt::NoPen);
    p.setBrush(rg);
    p.drawEllipse(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r));
}

void MyRadarView::drawGrid(QPainter &p, const QPointF &c, double r) const
{
    p.setPen(QPen(QColor(0, 160, 70, 140), 1));
    p.setBrush(Qt::NoBrush);

    for (int i = 1; i <= 4; ++i) {
        const double ri = r * i / 4.0;
        p.drawEllipse(QRectF(c.x() - ri, c.y() - ri, 2 * ri, 2 * ri));
    }

    for (int deg = 0; deg < 360; deg += m_azimuthLabelStepDeg) {
        const QPointF e = pointOnRay(c, r, deg);
        p.drawLine(c, e);
    }

    p.setPen(QPen(QColor(0, 200, 90, 200), 2));
    p.drawEllipse(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r));
}

void MyRadarView::drawAzimuthLabels(QPainter &p, const QPointF &c, double r) const
{
    if (!m_azimuthLabelsVisible || m_azimuthLabelStepDeg <= 0)
        return;

    QFont f = p.font();
    f.setPointSize(qMax(7, f.pointSize() - 1));
    p.setFont(f);
    p.setPen(QColor(170, 230, 190, 235));

    const double labelDist = r + m_labelRingDepth * 0.55;
    for (int deg = 0; deg < 360; deg += m_azimuthLabelStepDeg) {
        const QPointF pos = pointOnRay(c, labelDist, deg);
        const QString txt = QString::number(deg) + QStringLiteral("\u00B0");
        const QRect textRect(int(pos.x() - 22), int(pos.y() - 11), 44, 22);
        p.drawText(textRect, Qt::AlignCenter, txt);
    }
}

void MyRadarView::drawSweep(QPainter &p, const QPointF &c, double r) const
{
    const double beamDeg = 42.0;
    const double a0 = m_sweepAngleDeg - beamDeg;
    const double a1 = m_sweepAngleDeg;

    QPolygonF poly;
    poly << c;
    for (double a = a0; a <= a1; a += 1.5)
        poly << pointOnRay(c, r, a);
    poly << c;

    QLinearGradient lg(pointOnRay(c, r * 0.35, a1),
                       pointOnRay(c, r, a0));
    lg.setColorAt(0.0, QColor(80, 255, 120, 55));
    lg.setColorAt(0.55, QColor(40, 200, 90, 22));
    lg.setColorAt(1.0, QColor(0, 80, 40, 0));

    p.setPen(Qt::NoPen);
    p.setBrush(lg);
    p.drawPolygon(poly);

    const QPointF tip = pointOnRay(c, r, a1);
    p.setPen(QPen(QColor(140, 255, 160, 230), 2));
    p.drawLine(c, tip);
}

void MyRadarView::drawBlips(QPainter &p, const QPointF &c, double r) const
{
    const qreal dotR = qMax(3.5, r * 0.018);
    for (const QPointF &pt : m_blips) {
        const QPointF pos = polarToScreen(c, r, pt.x(), pt.y());
        QRadialGradient spot(pos, dotR * 2.2);
        spot.setColorAt(0.0, QColor(255, 80, 80, 240));
        spot.setColorAt(0.45, QColor(220, 30, 30, 160));
        spot.setColorAt(1.0, QColor(180, 0, 0, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(spot);
        p.drawEllipse(pos, dotR * 2.0, dotR * 2.0);

        p.setPen(QPen(QColor(90, 0, 0, 200), 1));
        p.setBrush(QColor(255, 40, 40));
        p.drawEllipse(pos, dotR, dotR);
    }
}

void MyRadarView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
}

void MyRadarView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const int bottomReserve = m_rangeLabel.isEmpty() ? 6 : m_rangeLabelReserve;
    const int lr = m_labelRingDepth + 4;
    const QRect plotRect(lr, lr, width() - 2 * lr, height() - lr - bottomReserve);

    if (plotRect.width() < 24 || plotRect.height() < 24)
        return;

    const QPointF c(plotRect.center());
    const double wantR = m_radarDiameter * 0.5;
    const double maxR = qMin(plotRect.width(), plotRect.height()) * 0.5 - 2.0;
    const double r = qMin(wantR, maxR);

    if (r <= 4.0)
        return;

    drawBackgroundDisk(p, c, r);
    drawGrid(p, c, r);
    drawAzimuthLabels(p, c, r);
    if (m_sweepEnabled)
        drawSweep(p, c, r);
    drawBlips(p, c, r);

    if (!m_rangeLabel.isEmpty()) {
        p.setPen(QColor(160, 220, 170));
        QFont f = p.font();
        f.setPointSize(qMax(8, f.pointSize()));
        p.setFont(f);
        p.drawText(rect().adjusted(8, 0, -8, -4), Qt::AlignHCenter | Qt::AlignBottom,
                   m_rangeLabel);
    }
}
