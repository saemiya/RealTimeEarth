#include "mytableview.h"
#include <QMenu>
#include <QFile>
#include <QTextStream>
#pragma execution_character_set("utf-8")

BoxDelegate::BoxDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void BoxDelegate::setBox(int row,int col,const BoxInfo &info)
{
    m_boxes[{row,col}] = info;
}

bool BoxDelegate::hasBox(int row,int col) const
{
    return m_boxes.contains({row,col});
}

BoxDelegate::BoxInfo BoxDelegate::boxInfo(int row,int col) const
{
    return m_boxes.value({row,col});
}

QWidget *BoxDelegate::createEditor(QWidget *parent,
                                   const QStyleOptionViewItem &,
                                   const QModelIndex &index) const
{
    auto key = QPair<int,int>(index.row(), index.column());

    if(!m_boxes.contains(key))
        return QStyledItemDelegate::createEditor(parent, {}, index);

    const BoxInfo &info = m_boxes[key];

    if(info.type == Spin)
    {
        QSpinBox *spin = new QSpinBox(parent);
        spin->setRange(info.min,info.max);
        spin->setAlignment(Qt::AlignCenter);
//        spin->setStyleSheet(R"(
//                            QSpinBox {
//                            border: 1px solid #d0d7e2;
//                            border-radius: 4px;
//                            padding: 2px 4px;
//                            background: white;
//                            color: #2c3e50;
//                            }

//                            QSpinBox:hover {
//                            border: 1px solid #409eff;
//                            }

//                            QSpinBox:focus {
//                            border: 1px solid #ff8c00;
//                            }

//                            QSpinBox::up-button,
//                            QSpinBox::down-button {
//                            width: 16px;
//                            border: none;
//                            background: #f0f3f8;
//                            }

//                            QSpinBox::up-button:hover,
//                            QSpinBox::down-button:hover {
//                            background: #409eff;
//                            }
//                            )");
        return spin;
    }
    else if(info.type == Combo)
    {
        QComboBox *combo = new QComboBox(parent);
        combo->addItems(info.items);

        combo->setEditable(true);
        combo->lineEdit()->setAlignment(Qt::AlignCenter);
        combo->lineEdit()->setReadOnly(true);

//        combo->setStyleSheet(R"(
//                             QComboBox {
//                             border: 1px solid #d0d7e2;
//                             border-radius: 4px;
//                             padding: 2px 6px;
//                             background: white;
//                             color: #2c3e50;
//                             }

//                             QComboBox:hover {
//                             border: 1px solid #409eff;
//                             }

//                             QComboBox:focus {
//                             border: 1px solid #ff8c00;
//                             }

//                             QComboBox::drop-down {
//                             border: none;
//                             width: 18px;
//                             background: #f0f3f8;
//                             }

//                             QComboBox::down-arrow {
//                             image: none;
//                             border-left: 4px solid transparent;
//                             border-right: 4px solid transparent;
//                             border-top: 6px solid #409eff;
//                             }

//                             QComboBox QAbstractItemView {
//                             background: white;
//                             border: 1px solid #d0d7e2;
//                             selection-background-color: #409eff;
//                             selection-color: white;
//                             color: #2c3e50;
//                             }
//                             )");
        return combo;
    }
    else if(info.type == DoubleSpin)
    {
        QDoubleSpinBox *DoubleSpin = new QDoubleSpinBox(parent);
        DoubleSpin->setRange(info.min,info.max);
        DoubleSpin->setAlignment(Qt::AlignCenter);
        DoubleSpin->setDecimals(6);
//        DoubleSpin->setStyleSheet(R"(
//                                  QDoubleSpinBox {
//                                  border: 1px solid #d0d7e2;
//                                  border-radius: 4px;
//                                  padding: 2px 4px;
//                                  background: white;
//                                  color: #2c3e50;
//                                  }

//                                  QDoubleSpinBox:hover {
//                                  border: 1px solid #409eff;
//                                  }

//                                  QDoubleSpinBox:focus {
//                                  border: 1px solid #ff8c00;
//                                  }

//                                  QDoubleSpinBox::up-button,
//                                  QDoubleSpinBox::down-button {
//                                  width: 16px;
//                                  border: none;
//                                  background: #f0f3f8;
//                                  }

//                                  QDoubleSpinBox::up-button:hover,
//                                  QDoubleSpinBox::down-button:hover {
//                                  background: #409eff;
//                                  }
//                                  )");
        return DoubleSpin;
    }

    return QStyledItemDelegate::createEditor(parent, {}, index);
}

void BoxDelegate::setEditorData(QWidget *editor,
                                const QModelIndex &index) const
{
    auto key = QPair<int,int>(index.row(), index.column());

    if(!m_boxes.contains(key))
    {
        QStyledItemDelegate::setEditorData(editor,index);
        return;
    }

    const BoxInfo &info = m_boxes[key];

    if(info.type == Spin)
    {
        ((QSpinBox*)editor)->setValue(index.data().toInt());
    }
    else if(info.type == Combo)
    {
        ((QComboBox*)editor)->setCurrentText(index.data().toString());
    }
    else if(info.type == DoubleSpin)
    {
        ((QDoubleSpinBox*)editor)->setValue(index.data().toDouble());
    }
}

void BoxDelegate::setModelData(QWidget *editor,
                               QAbstractItemModel *model,
                               const QModelIndex &index) const
{
    auto key = QPair<int,int>(index.row(), index.column());

    if(!m_boxes.contains(key))
    {
        QStyledItemDelegate::setModelData(editor,model,index);
        return;
    }

    const BoxInfo &info = m_boxes[key];

    if(info.type == Spin)
    {
        model->setData(index, ((QSpinBox*)editor)->value());
    }
    else if(info.type == Combo)
    {
        model->setData(index, ((QComboBox*)editor)->currentText());
    }
    else if(info.type == DoubleSpin)
    {
        model->setData(index, ((QDoubleSpinBox*)editor)->value());
    }
}

void BoxDelegate::initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index) const
{
    QStyledItemDelegate::initStyleOption(option,index);
    option->displayAlignment = Qt::AlignCenter;
}


MyTableView::MyTableView(QWidget *parent)
    : QTableView(parent)
{
    m_delegate = new BoxDelegate(this);
    setItemDelegate(m_delegate);

    setEditTriggers(QAbstractItemView::AllEditTriggers);

    horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    setSelectionBehavior(QAbstractItemView::SelectRows);    //选中整行
    // 选择整列
    setSelectionBehavior(QAbstractItemView::SelectColumns);
    // 单列选择
    setSelectionMode(QAbstractItemView::SingleSelection);
    //    // 允许多选
    //    setSelectionMode(QAbstractItemView::ExtendedSelection);
    //    // 按单元格选择
    //    setSelectionBehavior(QAbstractItemView::SelectItems);

    setAlternatingRowColors(true);

    // 自动行高
    verticalHeader()->setDefaultSectionSize(28);

    // 居中
    horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);

    // 去除边框
    setFrameShape(QFrame::NoFrame);

    // 样式
//    setStyleSheet(R"(
//                  QTableView
//                  {
//                  background-color: #f7f9fc;
//                  alternate-background-color: #eef3fa;
//                  border: 1px solid #d0d7e2;
//                  gridline-color: #d0d7e2;
//                  color: #2c3e50;
//                  font-size: 13px;
//                  }

//                  QTableView::item
//                  {
//                  padding: 6px;
//                  }

//                  QTableView::item:hover
//                  {
//                  background-color: #e3f2fd;
//                  }

//                  QTableView::item:selected
//                  {
//                  background-color: #409eff;
//                  color: white;
//                  }

//                  QHeaderView::section
//                  {
//                  background-color: #ffffff;
//                  color: #34495e;
//                  padding: 7px;
//                  border: none;
//                  border-bottom: 2px solid #409eff;
//                  font-weight: bold;
//                  }

//                  QHeaderView::section:horizontal
//                  {
//                  border-right: 1px solid #e0e6ef;
//                  }

//                  QScrollBar:vertical
//                  {
//                  width: 10px;
//                  background: #f0f2f5;
//                  }

//                  QScrollBar::handle:vertical
//                  {
//                  background: #c0c6cf;
//                  border-radius: 5px;
//                  }

//                  QScrollBar::handle:vertical:hover
//                  {
//                  background: #409eff;
//                  }

//                  QScrollBar::add-line:vertical,
//                  QScrollBar::sub-line:vertical
//                  {
//                  height: 0px;
//                  }
//                  )");
}

void MyTableView::setSpinBox(int row,int col,double min,double max)
{
    BoxDelegate::BoxInfo info;
    info.type = BoxDelegate::Spin;
    info.min = min;
    info.max = max;

    m_delegate->setBox(row,col,info);
}

void MyTableView::setDoubleSpinBox(int row, int col, double min, double max)
{
    BoxDelegate::BoxInfo info;
    info.type = BoxDelegate::DoubleSpin;
    info.min = min;
    info.max = max;
    m_delegate->setBox(row,col,info);
}

void MyTableView::setComboBox(int row,int col,const QStringList &items)
{
    BoxDelegate::BoxInfo info;
    info.type = BoxDelegate::Combo;
    info.items = items;

    m_delegate->setBox(row,col,info);
}

void MyTableView::setHeader(const QStringList &headers)
{
    QStandardItemModel *Thismodel = qobject_cast<QStandardItemModel*>(model());

    if(!Thismodel)
    {
        Thismodel = new QStandardItemModel(this);
        setModel(Thismodel);
    }

    Thismodel->setColumnCount(headers.size());
    Thismodel->setHorizontalHeaderLabels(headers);

    horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);

    // ===== 数据变化时更新图表 =====
    connect(Thismodel,&QAbstractItemModel::dataChanged,this,&MyTableView::updateChart);     //数据变化
    connect(Thismodel,&QAbstractItemModel::rowsInserted,this,&MyTableView::updateChart);      //行插入时变化
    connect(Thismodel,&QAbstractItemModel::rowsRemoved,this,&MyTableView::updateChart);     //行移除时变化
}

QList<QVariant> MyTableView::rowValues(int row)
{
    QList<QVariant> values;

    for(int col=0; col<model()->columnCount(); col++)
    {
        values.append(model()->index(row,col).data());
    }

    return values;
}

bool MyTableView::exportCsv()
{
    QString filePath = QFileDialog::getSaveFileName(
                this,
                "导出CSV",
                "",
                "CSV Files (*.csv)");

    if(filePath.isEmpty())
        return false;

    if(!filePath.endsWith(".csv",Qt::CaseInsensitive))
        filePath += ".csv";

    QFile file(filePath);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;

    QTextStream out(&file);
    out.setCodec("UTF-8");
    out.setGenerateByteOrderMark(true);

    //    // Excel 识别 UTF8
    //    out << "\xEF\xBB\xBF";

    // 写表头
    QStringList headers;
    for(int col=0; col<model()->columnCount(); col++)
    {
        headers << model()->headerData(col, Qt::Horizontal).toString();
    }
    out << headers.join(",") << "\n";

    // 写数据
    for(int row=0; row<model()->rowCount(); row++)
    {
        QStringList rowData;

        for(int col=0; col<model()->columnCount(); col++)
        {
            QVariant v = model()->index(row,col).data();

            if(v.type() == QVariant::Double)
            {
                rowData << QString::number(v.toDouble(),'f',3);
            }
            else
            {
                rowData << v.toString();
            }
        }

        out << rowData.join(",") << "\n";
    }

    file.close();
    return true;
}

void MyTableView::copyBoxToRow(int srcRow,int dstRow)
{
    for(int col=0; col<model()->columnCount(); col++)
    {
        if(m_delegate->hasBox(srcRow,col))
        {
            auto info = m_delegate->boxInfo(srcRow,col);
            m_delegate->setBox(dstRow,col,info);
        }
    }
}

void MyTableView::contextMenuEvent(QContextMenuEvent *event)
{
    QModelIndex index = indexAt(event->pos());
    if(!index.isValid()) return;

    m_menuRow = index.row();

    QMenu menu;
//    menu.setStyleSheet(R"(
//                       QMenu {
//                       background-color: white;
//                       border: 1px solid #d0d7e2;
//                       padding: 4px;
//                       }

//                       QMenu::item {
//                       padding: 6px 25px 6px 20px;
//                       color: #2c3e50;
//                       border-radius: 3px;
//                       }

//                       QMenu::item:selected {
//                       background-color: #409eff;
//                       color: white;
//                       }

//                       QMenu::separator {
//                       height: 1px;
//                       background: #e0e6ef;
//                       margin: 4px 8px;
//                       }
//                       )");

    QAction *insertAbove = menu.addAction("在行前插入");
    QAction *insertBelow = menu.addAction("在行后插入");

    menu.addSeparator();

    QAction *deleteAct = menu.addAction("删除行");

    menu.addSeparator();

    QAction *moveUp = menu.addAction("上移行");
    QAction *moveDown = menu.addAction("下移行");

    menu.addSeparator();
    // 生成折线图
//    QAction *plotAct = menu.addAction("生成折线图");

//    // 点击生成折线图
//    connect(plotAct,&QAction::triggered,this,[=]()
//    {
//        // 记录当前列
//        m_chartColumn = index.column();
//        // 创建图表
//        createChart();
//    });
    connect(insertAbove,&QAction::triggered,this,&MyTableView::insertRowAbove);
    connect(insertBelow,&QAction::triggered,this,&MyTableView::insertRowBelow);
    connect(deleteAct,&QAction::triggered,this,&MyTableView::deleteRow);
    connect(moveUp,&QAction::triggered,this,&MyTableView::moveRowUp);
    connect(moveDown,&QAction::triggered,this,&MyTableView::moveRowDown);

    menu.exec(event->globalPos());
}

void MyTableView::insertRowAbove()
{
    model()->insertRow(m_menuRow);

    if(m_menuRow>0)
        copyBoxToRow(m_menuRow-1,m_menuRow);
}

void MyTableView::insertRowBelow()
{
    model()->insertRow(m_menuRow+1);
    copyBoxToRow(m_menuRow,m_menuRow+1);
}

void MyTableView::appendRowAtEnd()
{
    auto m = qobject_cast<QStandardItemModel*>(model());
    if(!m) return;

    int rowCount = m->rowCount();

    // 没有数据
    if(rowCount == 0)
    {
        m->insertRow(0);
    }
    else
    {
        // 在最后一行后插入
        m->insertRow(rowCount);
        copyBoxToRow(rowCount-1,rowCount);
    }
}

void MyTableView::deleteRow()
{
    model()->removeRow(m_menuRow);
}

void MyTableView::moveRowUp()
{
    if(m_menuRow <= 0) return;

    for(int col=0; col<model()->columnCount(); col++)
    {
        QVariant temp = model()->data(model()->index(m_menuRow,col));

        model()->setData(model()->index(m_menuRow,col),
                         model()->data(model()->index(m_menuRow-1,col)));

        model()->setData(model()->index(m_menuRow-1,col), temp);
    }

    selectRow(m_menuRow-1);
}

void MyTableView::moveRowDown()
{
    if(m_menuRow >= model()->rowCount()-1) return;

    for(int col=0; col<model()->columnCount(); col++)
    {
        QVariant temp = model()->data(model()->index(m_menuRow,col));

        model()->setData(model()->index(m_menuRow,col),
                         model()->data(model()->index(m_menuRow+1,col)));

        model()->setData(model()->index(m_menuRow+1,col), temp);
    }

    selectRow(m_menuRow+1);
}

void MyTableView::appendRow(const QStringList &row)
{
    auto m = qobject_cast<QStandardItemModel*>(model());
    if(!m) return;

    int rowIndex = m->rowCount();
    m->insertRow(rowIndex);

    for(int col=0; col<row.size(); col++)
    {
        m->setData(m->index(rowIndex,col), row[col]);
    }

    if(rowIndex>0)
        copyBoxToRow(rowIndex-1,rowIndex);
}

void MyTableView::insertRowData(int row, const QStringList &rowData)
{
    auto m = qobject_cast<QStandardItemModel*>(model());
    if(!m) return;

    m->insertRow(row);

    for(int col=0; col<rowData.size(); col++)
    {
        m->setData(m->index(row,col), rowData[col]);
    }

    if(row>0)
        copyBoxToRow(row-1,row);
}

void MyTableView::setItemValue(int row,int col,const QVariant &value)
{
    model()->setData(model()->index(row,col), value);
}

void MyTableView::createChart()
{
    if(!model()) return;

    if(!m_chart)
    {
        QString yTitle = model()->headerData(m_chartColumn, Qt::Horizontal).toString();
        m_chart = new MineChart(parentWidget());
        m_chart->init("表格数据曲线", "行号", "数值");
        m_chart->setLineName(yTitle);

        if(parentWidget() && parentWidget()->layout())
        {
            parentWidget()->layout()->addWidget(m_chart);
        }
    }

    updateChart();
}
void MyTableView::updateChart()
{
    if(!m_chart || !model()) return;

    QVector<QPointF> points;

    for(int row = 0; row < model()->rowCount(); ++row)
    {
        QModelIndex index = model()->index(row, m_chartColumn);

        bool ok = false;

        double y = index.data(Qt::EditRole).toDouble(&ok);

        if(!ok)
            y = index.data(Qt::DisplayRole).toDouble(&ok);

        if(ok)
        {
            // X = 行号
            points.append(QPointF(row, y));
        }
    }
    m_chart->setPlan(points);
}

void MyTableView::clearTable()
{
    auto m = qobject_cast<QStandardItemModel*>(model());
    if(!m) return;

    // 获取当前行数
    int rowCount = m->rowCount();

    // 如果有数据行，则删除所有行
    if(rowCount > 0) {
        // 删除所有行（从最后一行开始删除效率更高）
        m->removeRows(0, rowCount);
    }
    // 可选：重置当前选中的行和列
    m_menuRow = -1;
    m_chartColumn = -1;
}
