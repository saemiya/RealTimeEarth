#ifndef MYCUSTOMWIDGET_H
#define MYCUSTOMWIDGET_H

#include "MyCustomWidget_global.h"
#include <QObject>
#include "MyCharts/minechart.h"
#include "MyCharts/IqCurveChartView.h"
#include "MyCharts/myradarview.h"
#include "MyTableViw/mytableview.h"
#include "MyTableViw/mydisplaytableview.h"
#include <QStandardItemModel>
#include "MyCard/MyChard.h"
#pragma execution_character_set("utf-8")
class MYCUSTOMWIDGET_EXPORT  MyCustomWidget : public QObject
{
        Q_OBJECT
public:
    static MyCustomWidget* instance();

    MineChart* initMyChart(const QString &title, const QString &xUnit, const QString &yUnit);       //规划点与实时点的图
    /** IQ / 中频类曲线：滚轮缩放、拖拽平移、Ctrl+框选放大（内部 QChart 由调用方传入或新建后 setChart） */
    IqCurveChartView *initIqCurveChartView(QChart *chart, QWidget *parent = nullptr);
    /** 雷达扫描图：扫描线 + 红点目标（极坐标） */
    MyRadarView *initMyRadarView();
    MyTableView*    initMyTableViewByHeader(QStringList listHead);                                                  //根据表名初始化表
    /** 只读展示表格：表头、插入、原位更新、追加（无编辑与交互） */
    MyDisplayTableView *initDisplayTable(const QStringList &headers = QStringList());
    MyChard*           initMyChard(const QString title,const QStringList property);                             //根据标题和属性初始化卡片
private:
    explicit MyCustomWidget(QObject *parent = nullptr);
    ~MyCustomWidget();
    MyCustomWidget(const MyCustomWidget&) = delete;
    MyCustomWidget& operator=(const MyCustomWidget&) = delete;

private:
    static MyCustomWidget* m_instance;
};

#endif // MYCUSTOMWIDGET_H
