#ifndef MYCHARD_H
#define MYCHARD_H

#include <QWidget>
#include <QLabel>
#include <QLineEdit>
#include <QStringList>
#include <QList>
//用于显示数据类型少小的数据
//大致形状为
/*
 |================================|
 |           标题                 |
 |类型:           数据            |
 |类型:           数据            |
 |================================|*/
#pragma execution_character_set("utf-8")
class MyChard : public QWidget
{
    Q_OBJECT
public:
    explicit MyChard(const QString &title, const QStringList &labels, QWidget *parent = nullptr);

    // 设置指定行文本
    void setText(int row, const QString &text);
    // 追加文本
    void appendText(int row, const QString &text);
    // 清空内容
    void clear();
    // 获取行数
    int count() const;

private:
    QLabel *m_title;
    QList<QLabel*> m_labels;
    QList<QLineEdit*> m_edits;
};

#endif // MYCHARD_H
