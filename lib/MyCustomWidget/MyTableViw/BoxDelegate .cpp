#ifndef MYTABLEVIEW_H
#define MYTABLEVIEW_H

#include <QTableView>
#include <QStyledItemDelegate>
#include <QSpinBox>
#include <QComboBox>
#include <QMap>
#include <QPair>

class BoxDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    enum BoxType
    {
        None,
        Spin,
        Combo
    };

    struct BoxInfo
    {
        BoxType type = None;
        int min = 0;
        int max = 100;
        QStringList items;
    };

    explicit BoxDelegate(QObject *parent=nullptr);

    void setBox(int row,int col,const BoxInfo &info);

protected:
    QWidget *createEditor(QWidget *parent,
                          const QStyleOptionViewItem &,
                          const QModelIndex &index) const override;

    void setEditorData(QWidget *editor,
                       const QModelIndex &index) const override;

    void setModelData(QWidget *editor,
                      QAbstractItemModel *model,
                      const QModelIndex &index) const override;

private:
    QMap<QPair<int,int>, BoxInfo> m_boxes;
};


class MyTableView : public QTableView
{
    Q_OBJECT
public:
    explicit MyTableView(QWidget *parent=nullptr);

    // 单个设置
    void setSpinBox(int row,int col,int min,int max);
    void setComboBox(int row,int col,const QStringList &items);

    // 区域设置
    void setSpinBoxRange(int row1,int col1,int row2,int col2,int min,int max);
    void setComboBoxRange(int row1,int col1,int row2,int col2,const QStringList &items);

    // 获取值
    int spinValue(int row,int col);
    QString comboValue(int row,int col);

    // 设置值
    void setSpinValue(int row,int col,int value);
    void setComboValue(int row,int col,const QString &text);

private:
    BoxDelegate *m_delegate;
};

#endif
