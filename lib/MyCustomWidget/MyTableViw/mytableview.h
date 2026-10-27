#ifndef MYTABLEVIEW_H
#define MYTABLEVIEW_H

#include "MyCustomWidget_global.h"
#include <QTableView>
#include <QStyledItemDelegate>
#include <QSpinBox>
#include <QComboBox>
#include <QMap>
#include <QPair>
#include <QHeaderView>
#include <QContextMenuEvent>
#include <QStandardItemModel>
#include <QDebug>
#include <QFileDialog>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QtCharts>
#include "MyCharts/minechart.h"

//可编辑表格，包含右键菜单栏，导出CSV文件等功能

/*
 * 自定义代理类
 * 用于在指定行列创建 SpinBox 或 ComboBox 编辑器
 */
class MYCUSTOMWIDGET_EXPORT BoxDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    /*
     * 单元格控件类型
     */
    enum BoxType
    {
        None,   // 普通文本
        Spin,   // QSpinBox
        Combo,  // QComboBox
        DoubleSpin  //QDoubleSpinBox
    };

    /*
     * 单元格控件参数信息
     */
    struct BoxInfo
    {
        BoxType type = None;   // 控件类型
        double min = 0;           // SpinBox 最小值
        double max = 100;         // SpinBox 最大值
        QStringList items;     // ComboBox 下拉列表
    };

    explicit BoxDelegate(QObject *parent=nullptr);

    /*
     * 设置指定行列为控件
     * row 行
     * col 列
     * info 控件信息
     */
    void setBox(int row,int col,const BoxInfo &info);

    /*
     * 判断某行某列是否有控件
     */
    bool hasBox(int row,int col) const;

    /*
     * 获取某行某列控件信息
     */
    BoxInfo boxInfo(int row,int col) const;

protected:
    /*
     * 根据设置创建 SpinBox , ComboBox或其他控件
     */
    QWidget *createEditor(QWidget *parent,const QStyleOptionViewItem &,const QModelIndex &index) const override;

    /*
     * 设置编辑器数据
     */
    void setEditorData(QWidget *editor,const QModelIndex &index) const override;

    /*
     * 将编辑器数据写回模型
     */
    void setModelData(QWidget *editor,QAbstractItemModel *model, const QModelIndex &index) const override;

    /*
     *  设置表中数据全部居中
     */
    void initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index) const override;

private:
    // 保存 (row,col) -> 控件信息即初始化时是正常的文本框、单选栏还是数字栏
    QMap<QPair<int,int>, BoxInfo> m_boxes;
};


/*
 * 自定义表格类
 * 1. SpinBox / ComboBox
 * 2. 右键菜单
 * 3. 行插入删除
 * 4. 行移动
 * 5. CSV导出
 */
class MYCUSTOMWIDGET_EXPORT MyTableView : public QTableView
{
    Q_OBJECT
public:
    explicit MyTableView(QWidget *parent=nullptr);

    /*
     * 设置某行某列为 SpinBox
     * row 行
     * col 列
     * min 最小值
     * max 最大值
     */
    void setSpinBox(int row,int col,double min,double max);

    /**
     设置某行某列为DoubleSpinBox
     * row 行
     * col 列
     * min 最小值
     * max 最大值
    */
    void setDoubleSpinBox(int row,int col,double min,double max);

    /*
     * 设置某行某列为 ComboBox
     * items 下拉选项
     */
    void setComboBox(int row,int col,const QStringList &items);

    /*
     * 设置表头
     */
    void setHeader(const QStringList &headers);

    /*
     * 获取某一行的所有值
     * 返回 QVariant 列表
     */
    QList<QVariant> rowValues(int row);

    /*
     * 导出CSV文件
     */
    bool exportCsv();

    /*
     * 在末尾追加一行数据
     */
    void appendRow(const QStringList &row);

    /*
     * 在指定位置插入一行
     */
    void insertRowData(int row, const QStringList &rowData);

    /*
     * 设置某单元格值
     */
    void setItemValue(int row,int col,const QVariant &value);

    /**
     *清空表中数据
    */
    void clearTable();
public slots:
    /*
     * 在表中最后一行插入，若表中没有数据则直接插入
     */
    void appendRowAtEnd();

protected:
    /*
     * 右键菜单事件
     */
    void contextMenuEvent(QContextMenuEvent *event) override;


private slots:
    /*
     * 在当前行上方插入
     */
    void insertRowAbove();

    /*
     * 在当前行下方插入
     */
    void insertRowBelow();

    /*
     * 删除当前行
     */
    void deleteRow();

    /*
     * 上移当前行
     */
    void moveRowUp();

    /*
     * 下移当前行
     */
    void moveRowDown();

    /*
     * 创建图表
     */
    void createChart();
    /*
     * 更新图表数据
     */
    void updateChart();


private:
    /*
     * 复制某一行的控件类型到另一行
     * 用于插入行时继承 SpinBox / ComboBox
     */
    void copyBoxToRow(int srcRow,int dstRow);

private:
    BoxDelegate *m_delegate;   // 自定义代理
    int m_menuRow = -1;        // 右键选中的行
    int m_chartColumn = -1;   // 当前绘图列
   MineChart*       m_chart = nullptr;

};

#endif
