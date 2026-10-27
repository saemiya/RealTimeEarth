#include "DeviceManagerDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QCheckBox>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
////测试使用，已废弃
static const char *kDevMgrStyle = R"(
    QWidget#devMgrRoot {
        background: #1a1b24; border-radius: 10px;
    }
    QWidget#titleBar {
        background: #22232e; border-radius: 10px 10px 0 0;
        border-bottom: 1px solid rgba(79,195,247,0.15);
    }
    QLabel#titleLabel {
        color: #4fc3f7; font-size: 15px; font-weight: bold;
        font-family: "Microsoft YaHei"; padding-left: 14px;
    }
    QPushButton#btnClose {
        background: transparent; border: none; color: #888;
        font-size: 16px; font-weight: bold; padding: 4px 10px;
        border-radius: 0 9px 0 0;
    }
    QPushButton#btnClose:hover { background: #d32f2f; color: #fff; }

    QTableWidget {
        background: #12131a; color: #ccc; border: none;
        font-size: 12px; font-family: "Microsoft YaHei";
    }
    QTableWidget::item { padding: 4px 8px; }
    QTableWidget::item:selected { background: rgba(79,195,247,0.15); }
    QHeaderView::section {
        background: #1e1f2a; color: #888; border: none;
        padding: 6px 8px; font-size: 11px; font-weight: bold;
    }
    QScrollBar:vertical {
        width: 6px; background: transparent;
    }
    QScrollBar::handle:vertical {
        background: rgba(255,255,255,0.1); border-radius: 3px; min-height: 30px;
    }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
    QCheckBox { color: #ccc; }
    QPushButton.delBtn {
        color: #ef5350; background: transparent; border: 1px solid #6d2020;
        border-radius: 3px; padding: 2px 10px; font-size: 11px;
    }
    QPushButton.delBtn:hover { background: #3a2020; }
)";

DeviceManagerDialog::DeviceManagerDialog(QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowModality(Qt::ApplicationModal);
    setupUi();

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(24);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(0, 0, 0, 160));
    setGraphicsEffect(shadow);
}

void DeviceManagerDialog::setupUi()
{
    setWindowTitle("设备管理");
    setMinimumSize(460, 360);
    resize(460, 440);
    setStyleSheet(kDevMgrStyle);

    // ── 根容器 ──
    auto *rootContainer = new QWidget(this);
    rootContainer->setObjectName("devMgrRoot");
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(rootContainer);

    auto *mainLay = new QVBoxLayout(rootContainer);
    mainLay->setContentsMargins(0, 0, 0, 0);
    mainLay->setSpacing(0);

    // ── 标题栏 ──
    auto *titleBar = new QWidget();
    titleBar->setObjectName("titleBar");
    titleBar->setFixedHeight(40);
    auto *titleLay = new QHBoxLayout(titleBar);
    titleLay->setContentsMargins(0, 0, 0, 0);

    auto *titleLabel = new QLabel("设备管理");
    titleLabel->setObjectName("titleLabel");
    titleLay->addWidget(titleLabel);
    titleLay->addStretch();

    auto *btnClose = new QPushButton("✕");
    btnClose->setObjectName("btnClose");
    btnClose->setFixedSize(36, 36);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::close);
    titleLay->addWidget(btnClose);

    mainLay->addWidget(titleBar);

    // ── 内容区 ──
    auto *body = new QWidget();
    auto *bodyLay = new QVBoxLayout(body);
    bodyLay->setContentsMargins(14, 12, 14, 14);

    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({"类型", "名称", "显示", "操作"});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_table->setColumnWidth(0, 50);
    m_table->setColumnWidth(2, 50);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->verticalHeader()->setVisible(false);
    bodyLay->addWidget(m_table);

    mainLay->addWidget(body);

    refreshTable();

    // ── 拖拽 ──
    titleBar->installEventFilter(this);
}

bool DeviceManagerDialog::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::MouseButtonPress)
    {
        auto *me = static_cast<QMouseEvent *>(ev);
        if (me->button() == Qt::LeftButton)
        {
            m_dragPos = me->globalPos() - frameGeometry().topLeft();
            m_dragging = true;
            return true;
        }
    }
    else if (ev->type() == QEvent::MouseMove && m_dragging)
    {
        auto *me = static_cast<QMouseEvent *>(ev);
        move(me->globalPos() - m_dragPos);
        return true;
    }
    else if (ev->type() == QEvent::MouseButtonRelease)
    {
        m_dragging = false;
        return true;
    }
    return QDialog::eventFilter(obj, ev);
}

void DeviceManagerDialog::addDevice(const DeviceInfo &info)
{
    m_devices.append(info);
    refreshTable();
}

void DeviceManagerDialog::removeDevice(const QString &id)
{
    for (int i = 0; i < m_devices.size(); i++)
    {
        if (m_devices[i].id == id)
        {
            m_devices.removeAt(i);
            break;
        }
    }
    refreshTable();
}

void DeviceManagerDialog::clearAll()
{
    m_devices.clear();
    refreshTable();
}

void DeviceManagerDialog::refreshTable()
{
    m_table->setRowCount(0);
    for (int i = 0; i < m_devices.size(); i++)
    {
        const auto &d = m_devices[i];
        int row = m_table->rowCount();
        m_table->insertRow(row);

        auto *typeItem = new QTableWidgetItem(d.isSatellite ? "卫星" : "其他");
        typeItem->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(row, 0, typeItem);

        m_table->setItem(row, 1, new QTableWidgetItem(d.name + "  [" + d.id + "]"));

        auto *chk = new QCheckBox();
        chk->setChecked(d.visible);
        auto *chkWidget = new QWidget();
        auto *chkLay = new QHBoxLayout(chkWidget);
        chkLay->addWidget(chk);
        chkLay->setAlignment(Qt::AlignCenter);
        chkLay->setContentsMargins(0, 0, 0, 0);
        m_table->setCellWidget(row, 2, chkWidget);

        QString id = d.id;
        connect(chk, &QCheckBox::toggled, this, [this, id](bool v)
                {
            for (auto &dev : m_devices) {
                if (dev.id == id) { dev.visible = v; break; }
            }
            emit deviceVisibilityChanged(id, v); });

        auto *delBtn = new QPushButton("✕ 删除");
        delBtn->setProperty("class", "delBtn");
        delBtn->setStyleSheet("QPushButton{color:#ef5350;background:transparent;border:1px solid #6d2020;border-radius:3px;padding:2px 10px;font-size:11px;}QPushButton:hover{background:#3a2020;}");
        m_table->setCellWidget(row, 3, delBtn);

        connect(delBtn, &QPushButton::clicked, this, [this, id]()
                {
            removeDevice(id);
            emit deviceRemoved(id); });
    }
}
