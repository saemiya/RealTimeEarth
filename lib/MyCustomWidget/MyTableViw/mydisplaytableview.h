#ifndef MYDISPLAYTABLEVIEW_H
#define MYDISPLAYTABLEVIEW_H

#include "MyCustomWidget_global.h"
#include <QTableView>
#include <QStandardItemModel>
#include <QStringList>

/*
 * 只读展示表格：设置表头、插入行、按行原位更新、末尾追加。
 * 不可编辑、无选择高亮、无右键菜单，仅用于数据展示。
 */
class MYCUSTOMWIDGET_EXPORT MyDisplayTableView : public QTableView
{
    Q_OBJECT
public:
    explicit MyDisplayTableView(QWidget *parent = nullptr);

    /** 设置表头 */
    void setHeaders(const QStringList &headers);

    /** 清空所有数据行，保留当前表头与列数 */
    void clearRows();

    /** 在 row 位置插入一行；*/
    void insertRow(int row, const QStringList &values);

    /** 在表格末尾追加一行 */
    void appendRow(const QStringList &values);

    /** 用 values 替换第 row 行内容 */
    void updateRow(int row, const QStringList &values);

    /** 更新单个单元格 */
    void setCell(int row, int col, const QString &text);

    bool exportToCsv();

    int rowCount() const;
    int columnCount() const;

    /** 是否显示左侧行号，默认不显示 */
    void setRowNumberVisible(bool visible);
protected:
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    QStandardItemModel *m_model;
};

#endif // MYDISPLAYTABLEVIEW_H
