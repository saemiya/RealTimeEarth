#include "minechart.h"
#include <QVBoxLayout>
#include <QtMath>
#include <QPen>
#include <QLinearGradient>
#pragma execution_character_set("utf-8")
MineChart::MineChart(QWidget *parent)
    : QWidget(parent)
    , m_chart(new QChart())
    , m_view(new ZoomChartView(m_chart, this))
    , m_ax(new QValueAxis())
    , m_ay(new QValueAxis())
{
    // 视图/布局/交互
    m_view->setRenderHint(QPainter::Antialiasing);
    m_view->setWheel(true);
    m_view->setPan(true);


    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(m_view);
    setLayout(lay);


    // 暗色主题 + 渐变绘图区
    m_chart->setTheme(QChart::ChartThemeDark);
    m_chart->setBackgroundBrush(QBrush(QColor(14, 17, 22)));
    {
        QLinearGradient g; g.setStart(0, 0); g.setFinalStop(0, 1);
        g.setCoordinateMode(QGradient::ObjectBoundingMode);
        g.setColorAt(0.0, QColor(16, 19, 24));
        g.setColorAt(1.0, QColor(10, 12, 16));
        m_chart->setPlotAreaBackgroundBrush(QBrush(g));
        m_chart->setPlotAreaBackgroundVisible(true);
    }


    QFont tf;
#ifdef Q_OS_WIN
    tf = QFont(QStringLiteral("Microsoft YaHei"), 11, QFont::DemiBold);
#else
    tf = QFont(QStringLiteral("Arial"), 11, QFont::DemiBold);
#endif
    m_chart->setTitleFont(tf);
    m_chart->setTitleBrush(QBrush(QColor(235, 238, 245)));


    m_chart->legend()->setVisible(true);
    m_chart->legend()->setAlignment(Qt::AlignBottom);
    m_chart->legend()->setLabelColor(QColor(220, 225, 233));
    {
        QFont lf = m_chart->legend()->font(); lf.setPointSize(9); m_chart->legend()->setFont(lf);
    }
    m_chart->setAnimationOptions(QChart::NoAnimation);
    m_chart->setMargins(QMargins(10, 12, 10, 10));


    // 坐标轴
    m_ax->setTitleText(QStringLiteral("经度(°)"));
    m_ay->setTitleText(QStringLiteral("纬度(°)"));
    m_ax->setRange(0, 10); m_ay->setRange(0, 10);
    m_ax->setTickCount(6); m_ay->setTickCount(6);
    m_ax->setMinorTickCount(3); m_ay->setMinorTickCount(3);


    QPen ap(QColor(210, 215, 223)); ap.setWidthF(1.0);
    m_ax->setLinePen(ap); m_ay->setLinePen(ap);


    m_ax->setTitleBrush(QBrush(QColor(235, 238, 245)));
    m_ay->setTitleBrush(QBrush(QColor(235, 238, 245)));
    m_ax->setLabelsBrush(QBrush(QColor(220, 225, 233)));
    m_ay->setLabelsBrush(QBrush(QColor(220, 225, 233)));


    m_ax->setLabelFormat("%.5f");
    m_ay->setLabelFormat("%.5f");
#if QT_VERSION >= QT_VERSION_CHECK(5, 8, 0)
    m_ax->setGridLineColor(QColor(60, 66, 78));
    m_ay->setGridLineColor(QColor(60, 66, 78));
    m_ax->setMinorGridLineColor(QColor(40, 44, 54));
    m_ay->setMinorGridLineColor(QColor(40, 44, 54));
#endif
    m_ax->setGridLineVisible(true);
    m_ay->setGridLineVisible(true);
    m_ax->setMinorGridLineVisible(true);
    m_ay->setMinorGridLineVisible(true);


    m_chart->addAxis(m_ax, Qt::AlignBottom);
    m_chart->addAxis(m_ay, Qt::AlignLeft);


    // 交互信号
    connect(m_view, SIGNAL(viewChanged()), this, SLOT(onViewChange()));
    connect(m_view, SIGNAL(resetAsked()), this, SLOT(onUserReset()));
}


MineChart::~MineChart() {}


void MineChart::init(const QString &title)
{
    m_chart->setTitle(title);
    ensure();
}


void MineChart::init(const QString &title, const QString &xUnit, const QString &yUnit)
{
    m_chart->setTitle(title);
    m_ax->setTitleText(xUnit);
    m_ay->setTitleText(yUnit);
    ensure();       //每次初始化胡确保规划，实时路径与实时点的样式加载完毕
}

void MineChart::setLineName(const QString PlanLine, const QString RealTimeLine, const QString RealTimePoint)
{
    ensure();
    m_planLine->setName(PlanLine);
    m_rtLine->setName(RealTimeLine);
    m_rtDots->setName(RealTimePoint);
}


void MineChart::ensure()
{
    // 规划线（蓝色虚线）
    if (!m_planLine) {
        m_planLine = new QLineSeries();
        m_planLine->setName(QStringLiteral("规划路径"));
        QPen p(QColor(64, 156, 255)); p.setWidthF(2.2); p.setStyle(Qt::DashLine);
        p.setCapStyle(Qt::RoundCap); p.setJoinStyle(Qt::RoundJoin);
        m_planLine->setPen(p); m_planLine->setPointsVisible(false);
        m_chart->addSeries(m_planLine); m_planLine->attachAxis(m_ax); m_planLine->attachAxis(m_ay);
    }


    // 实时线（红色）
    if (!m_rtLine) {
        m_rtLine = new QLineSeries();
        m_rtLine->setName(QStringLiteral("实时轨迹"));
        QPen p(QColor(255, 92, 92)); p.setWidthF(2.4); p.setStyle(Qt::SolidLine);
        p.setCapStyle(Qt::RoundCap); p.setJoinStyle(Qt::RoundJoin);
        m_rtLine->setPen(p); m_rtLine->setPointsVisible(false);
        m_chart->addSeries(m_rtLine); m_rtLine->attachAxis(m_ax); m_rtLine->attachAxis(m_ay);
    }


    // 实时点（QScatterSeries）
    if (!m_rtDots) {
        m_rtDots = new QScatterSeries();
        m_rtDots->setName(QStringLiteral("实时点"));
        m_rtDots->setMarkerShape(QScatterSeries::MarkerShapeCircle);
        m_rtDots->setMarkerSize(6.0);
        m_rtDots->setColor(QColor(255, 92, 92));
        m_chart->addSeries(m_rtDots); m_rtDots->attachAxis(m_ax); m_rtDots->attachAxis(m_ay);
    }
}
void MineChart::setPlan(const QVector<QPointF>& path)
{
    ensure();
    m_planLine->replace(path);
    if (m_autoFit && !m_lock) fitAll();
}


void MineChart::addPoint(double lon, double lat)
{
    ensure();
    if (m_maxPts > 0 && m_rtLine->count() >= m_maxPts) {
        QVector<QPointF> v = m_rtLine->pointsVector();
        if (!v.isEmpty()) v.pop_front();
        v.append(QPointF(lon, lat));
        m_rtLine->replace(v);


        QVector<QPointF> d = m_rtDots->pointsVector();
        if (!d.isEmpty()) d.pop_front();
        d.append(QPointF(lon, lat));
        m_rtDots->replace(d);
    } else {
        m_rtLine->append(lon, lat);
        m_rtDots->append(lon, lat);
    }


    if (m_autoFit && !m_lock) expandIfNeed(lon, lat);
}


void MineChart::addPoints(const QVector<QPointF>& pts)
{
    if (pts.isEmpty()) return;
    ensure();


    QVector<QPointF> cur = m_rtLine->pointsVector();
    cur += pts;
    if (m_maxPts > 0 && cur.size() > m_maxPts)
        cur = cur.mid(cur.size() - m_maxPts);
    m_rtLine->replace(cur);


    QVector<QPointF> dots = m_rtDots->pointsVector();
    dots += pts;
    if (m_maxPts > 0 && dots.size() > m_maxPts)
        dots = dots.mid(dots.size() - m_maxPts);
    m_rtDots->replace(dots);


    if (m_autoFit && !m_lock) {
        const QPointF &p = pts.last();
        expandIfNeed(p.x(), p.y());
    }
}


void MineChart::clearPlan()
{
    ensure();
    m_planLine->clear();
    if (m_autoFit && !m_lock) fitAll();
}


void MineChart::clearRt()
{
    ensure();
    m_rtLine->clear();
    if (m_rtDots) m_rtDots->clear();
    if (m_autoFit && !m_lock) fitAll();
}


void MineChart::setAutoFit(bool on)
{
    m_autoFit = on;
    if (m_autoFit && !m_lock) fitAll();
}


void MineChart::setMaxPoints(int maxPoints)
{
    m_maxPts = maxPoints;
}


void MineChart::showRtPoints(bool on)
{
    ensure();
    if (m_rtDots) m_rtDots->setVisible(on);
}


void MineChart::resetFit()
{
    m_lock = false;
    if (m_autoFit) fitAll();
}


void MineChart::onViewChange()
{
    m_lock = true;
}


void MineChart::onUserReset()
{
    resetFit();
}
void MineChart::fitAll(double margin)
{
    ensure();
    const bool hasAny = (m_planLine->count() > 0) || (m_rtLine->count() > 0) || (m_rtDots && !m_rtDots->points().isEmpty());
    if (!hasAny) return;


    double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300;


    const QVector<QPointF> a = m_planLine->pointsVector();
    for (int i = 0; i < a.size(); ++i) {
        const QPointF &p = a.at(i);
        if (p.x() < minX) minX = p.x(); if (p.x() > maxX) maxX = p.x();
        if (p.y() < minY) minY = p.y(); if (p.y() > maxY) maxY = p.y();
    }
    const QVector<QPointF> b = m_rtLine->pointsVector();
    for (int i = 0; i < b.size(); ++i) {
        const QPointF &p = b.at(i);
        if (p.x() < minX) minX = p.x(); if (p.x() > maxX) maxX = p.x();
        if (p.y() < minY) minY = p.y(); if (p.y() > maxY) maxY = p.y();
    }
    if (m_rtDots) {
        const QVector<QPointF> c = m_rtDots->pointsVector();
        for (int i = 0; i < c.size(); ++i) {
            const QPointF &p = c.at(i);
            if (p.x() < minX) minX = p.x(); if (p.x() > maxX) maxX = p.x();
            if (p.y() < minY) minY = p.y(); if (p.y() > maxY) maxY = p.y();
        }
    }


    double dx = qMax(1e-9, (maxX - minX));
    double dy = qMax(1e-9, (maxY - minY));
    minX -= dx * margin; maxX += dx * margin;
    minY -= dy * margin; maxY += dy * margin;
    if (qFuzzyCompare(maxX, minX)) { minX -= 0.001; maxX += 0.001; }
    if (qFuzzyCompare(maxY, minY)) { minY -= 0.001; maxY += 0.001; }
    m_ax->setRange(minX, maxX); m_ay->setRange(minY, maxY);
}


void MineChart::expandIfNeed(double lon, double lat, double pad)
{
    double minX = m_ax->min(), maxX = m_ax->max();
    double minY = m_ay->min(), maxY = m_ay->max();
    bool ch = false;
    if (lon < minX) { minX = lon - pad; ch = true; }
    if (lon > maxX) { maxX = lon + pad; ch = true; }
    if (lat < minY) { minY = lat - pad; ch = true; }
    if (lat > maxY) { maxY = lat + pad; ch = true; }
    if (ch) { m_ax->setRange(minX, maxX); m_ay->setRange(minY, maxY); }
}
