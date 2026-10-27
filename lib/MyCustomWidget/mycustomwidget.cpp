#include "mycustomwidget.h"
#include <QDebug>
#pragma execution_character_set("utf-8")
MyCustomWidget* MyCustomWidget::m_instance = nullptr;

MyCustomWidget *MyCustomWidget::instance()
{
    if(!m_instance)
    {
        m_instance = new MyCustomWidget();
    }
    return m_instance;
}

MineChart *MyCustomWidget::initMyChart(const QString &title, const QString &xUnit, const QString &yUnit)
{
    MineChart*      newLineChart;
    newLineChart = new MineChart;
    newLineChart->init(title,xUnit,yUnit);
    return  newLineChart;
}

IqCurveChartView *MyCustomWidget::initIqCurveChartView(QChart *chart, QWidget *parent)
{
    auto *v = new IqCurveChartView(chart, parent);
    v->setWheel(true);
    v->setPan(true);
    v->setBoxZoom(true);
    return v;
}

MyRadarView *MyCustomWidget::initMyRadarView()
{
    return new MyRadarView();
}

MyTableView *MyCustomWidget::initMyTableViewByHeader(QStringList listHead)
{
    MyTableView *table = new MyTableView();

    table->setHeader(listHead);

    return table;
}

MyDisplayTableView *MyCustomWidget::initDisplayTable(const QStringList &headers)
{
    MyDisplayTableView *table = new MyDisplayTableView();
    if (!headers.isEmpty())
        table->setHeaders(headers);
    return table;
}

MyChard *MyCustomWidget::initMyChard(const QString title, const QStringList property)
{
    MyChard*    newChard = new MyChard(title,property);
    return  newChard;
}

MyCustomWidget::MyCustomWidget(QObject *parent)
 : QObject(parent)
{

}

MyCustomWidget::~MyCustomWidget()
{
    if (m_instance == this)
        m_instance = nullptr;
}
