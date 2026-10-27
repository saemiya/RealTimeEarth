#include "mydisplaytableview.h"
#include <QHeaderView>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QMenu>
#include <QContextMenuEvent>
#pragma execution_character_set("utf-8")

MyDisplayTableView::MyDisplayTableView(QWidget *parent)
    : QTableView(parent)
    , m_model(new QStandardItemModel(this))
{
    setModel(m_model);

    setEditTriggers(QAbstractItemView::NoEditTriggers);
    //setSelectionMode(QAbstractItemView::NoSelection);
    setSelectionBehavior(QAbstractItemView::SelectColumns);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setFocusPolicy(Qt::NoFocus);
    setAlternatingRowColors(true);
    setShowGrid(true);

    verticalHeader()->setVisible(false);
    horizontalHeader()->setStretchLastSection(true);
    horizontalHeader()->setHighlightSections(false);
}

void MyDisplayTableView::setRowNumberVisible(bool visible)
{
    verticalHeader()->setVisible(visible);
}

void MyDisplayTableView::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    QAction *exportAct =menu.addAction("导出选中列CSV");
    connect(exportAct,&QAction::triggered,this, &MyDisplayTableView::exportToCsv);
    menu.exec(event->globalPos());
}

void MyDisplayTableView::setHeaders(const QStringList &headers)
{
    m_model->clear();
    const int n = headers.size();
    m_model->setColumnCount(n);
    m_model->setHorizontalHeaderLabels(headers);
}

void MyDisplayTableView::clearRows()
{
    if (m_model->rowCount() > 0)
        m_model->removeRows(0, m_model->rowCount());
}

void MyDisplayTableView::insertRow(int row, const QStringList &values)
{
    const int cols = m_model->columnCount();
    if (cols <= 0)
        return;

    int r = row;
    if (r < 0)
        r = 0;
    if (r > m_model->rowCount())
        r = m_model->rowCount();

    QList<QStandardItem *> items;
    items.reserve(cols);
    for (int c = 0; c < cols; ++c) {
        const QString text = (c < values.size()) ? values.at(c) : QString();
        QStandardItem *it = new QStandardItem(text);
        it->setEditable(false);
        it->setTextAlignment(Qt::AlignCenter);
        items.append(it);
    }
    m_model->insertRow(r, items);
}

void MyDisplayTableView::appendRow(const QStringList &values)
{
    insertRow(m_model->rowCount(), values);
}

void MyDisplayTableView::updateRow(int row, const QStringList &values)
{
    if (row < 0 || row >= m_model->rowCount())
        return;

    const int cols = m_model->columnCount();
    for (int c = 0; c < cols; ++c) {
        const QString text = (c < values.size()) ? values.at(c) : QString();
        QStandardItem *it = m_model->item(row, c);
        if (it)
            it->setText(text);
        else {
            QStandardItem *ni = new QStandardItem(text);
            ni->setEditable(false);
            ni->setTextAlignment(Qt::AlignCenter);
            m_model->setItem(row, c, ni);
        }
    }
}

void MyDisplayTableView::setCell(int row, int col, const QString &text)
{
    if (row < 0 || row >= m_model->rowCount())
        return;
    if (col < 0 || col >= m_model->columnCount())
        return;

    QStandardItem *it = m_model->item(row, col);
    if (it)
        it->setText(text);
    else {
        QStandardItem *ni = new QStandardItem(text);
        ni->setEditable(false);
        ni->setTextAlignment(Qt::AlignCenter);
        m_model->setItem(row, col, ni);
    }
}

bool MyDisplayTableView::exportToCsv()
{
    if (!m_model)
        return false;
    QString filePath = QFileDialog::getSaveFileName(this,QStringLiteral("导出CSV"),QString(),QStringLiteral("CSV Files (*.csv)"));
    if (filePath.isEmpty())
        return false;
    if (!filePath.endsWith(".csv", Qt::CaseInsensitive))
        filePath += ".csv";
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    QTextStream out(&file);
    out.setCodec("UTF-8");
    out.setGenerateByteOrderMark(true);
    QList<int> exportColumns;
    QModelIndexList selectedCols =selectionModel()->selectedColumns();
    if (!selectedCols.isEmpty())
    {
        std::sort(selectedCols.begin(),selectedCols.end(),[](const QModelIndex &a,const QModelIndex &b)
        {
            return a.column() < b.column();
        });
        for (const QModelIndex &idx : selectedCols)
            exportColumns.append(idx.column());
    }
    else
    {
        for (int col = 0; col < m_model->columnCount(); ++col)
            exportColumns.append(col);
    }
    QStringList headers;
    for (int col : exportColumns)       //先写表头
    {
        QString text = m_model->headerData(col, Qt::Horizontal).toString();
        text.replace("\"", "\"\"");
        headers << QString("\"%1\"").arg(text);
    }
    out << headers.join(",") << "\n";       //表头结束
    for (int row = 0; row < m_model->rowCount(); ++row)
    {
        QStringList rowData;
        for (int col : exportColumns)       //遍历所有选中数据
        {
            QString text =m_model->index(row, col).data().toString();
            text.replace("\"", "\"\"");
            rowData << QString("\"%1\"").arg(text);
        }
        out << rowData.join(",") << "\n";       //每次遍历结束增加一次换行
    }
    file.close();
    return true;
}

int MyDisplayTableView::rowCount() const
{
    return m_model->rowCount();
}

int MyDisplayTableView::columnCount() const
{
    return m_model->columnCount();
}
