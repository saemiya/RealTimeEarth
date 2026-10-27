#include "operationmainwindow.h"
#include "leftmenupanel.h"
#include "DataReceivePage.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QVariant>

OperationMainWindow::OperationMainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setupUi();
    setupMenuItems();
}

OperationMainWindow::~OperationMainWindow() {}

void OperationMainWindow::setupUi()
{
    auto *central = new QWidget(this);
    central->setStyleSheet("background: #0b1020;");
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ── 左侧功能菜单 ──
    m_leftMenu = new LeftMenuPanel();
    root->addWidget(m_leftMenu);

    // ── 右侧内容区 ──
    m_pages = new QStackedWidget();
    m_pages->setObjectName("pageArea");
    root->addWidget(m_pages, 1);

    setCentralWidget(central);

    // ── 默认首页 ──
    auto *defaultPage = new QWidget();
    auto *defLay = new QVBoxLayout(defaultPage);
    defLay->setAlignment(Qt::AlignCenter);
    auto *defTitle = new QLabel(QString::fromUtf8(u8"运控系统"));
    defTitle->setStyleSheet("color:#f1f5f9;font-size:28px;font-weight:bold;font-family:Microsoft YaHei;");
    defTitle->setAlignment(Qt::AlignCenter);
    defLay->addWidget(defTitle);
    auto *defSub = new QLabel(QString::fromUtf8(u8"请从左侧菜单选择功能模块"));
    defSub->setStyleSheet("color:#64748b;font-size:14px;font-family:Microsoft YaHei;");
    defSub->setAlignment(Qt::AlignCenter);
    defLay->addWidget(defSub);
    addPage("_home", defaultPage);

    // ── 菜单点击 → 切换页面 ──
    connect(m_leftMenu, &LeftMenuPanel::pageRequested, this, [this](const QString &pageId, const QString &)
            { switchToPage(pageId); });
}

void OperationMainWindow::setupMenuItems()
{
    // ════════════════════════════════════════
    //  1. 检测管理
    // ════════════════════════════════════════
    int idx0 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"检测管理"));
    QString p1_0 = m_leftMenu->addSubItem(idx0, QString(), QString::fromUtf8(u8"数据接受"));
    addPage(p1_0, new DataReceivePage()); // 数据接受 → 网络数据接收页面
    QString p1_1 = m_leftMenu->addSubItem(idx0, QString(), QString::fromUtf8(u8"信号检测"));
    m_leftMenu->addLeafItem(p1_1, QString(), QString::fromUtf8(u8"频谱监测"));
    m_leftMenu->addLeafItem(p1_1, QString(), QString::fromUtf8(u8"信号识别"));
    m_leftMenu->addLeafItem(p1_1, QString(), QString::fromUtf8(u8"参数测量"));
    QString p1_2 = m_leftMenu->addSubItem(idx0, QString(), QString::fromUtf8(u8"目标管理"));
    m_leftMenu->addLeafItem(p1_2, QString(), QString::fromUtf8(u8"目标列表"));
    m_leftMenu->addLeafItem(p1_2, QString(), QString::fromUtf8(u8"目标跟踪"));
    m_leftMenu->addSubItem(idx0, QString(), QString::fromUtf8(u8"告警配置"));

    // ════════════════════════════════════════
    //  2. 任务筹划
    // ════════════════════════════════════════
    int idx1 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"任务筹划"));
    QString p2_1 = m_leftMenu->addSubItem(idx1, QString(), QString::fromUtf8(u8"任务创建"));
    m_leftMenu->addLeafItem(p2_1, QString(), QString::fromUtf8(u8"新建任务"));
    m_leftMenu->addLeafItem(p2_1, QString(), QString::fromUtf8(u8"任务模板"));
    m_leftMenu->addSubItem(idx1, QString(), QString::fromUtf8(u8"任务列表"));
    QString p2_3 = m_leftMenu->addSubItem(idx1, QString(), QString::fromUtf8(u8"任务执行"));
    m_leftMenu->addLeafItem(p2_3, QString(), QString::fromUtf8(u8"执行状态"));
    m_leftMenu->addLeafItem(p2_3, QString(), QString::fromUtf8(u8"执行日志"));

    // ════════════════════════════════════════
    //  3. 星座状态检测
    // ════════════════════════════════════════
    int idx2 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"星座状态检测"));
    QString p3_1 = m_leftMenu->addSubItem(idx2, QString(), QString::fromUtf8(u8"轨道信息"));
    m_leftMenu->addLeafItem(p3_1, QString(), QString::fromUtf8(u8"轨道参数"));
    m_leftMenu->addLeafItem(p3_1, QString(), QString::fromUtf8(u8"星历数据"));
    m_leftMenu->addSubItem(idx2, QString(), QString::fromUtf8(u8"星座健康"));
    QString p3_3 = m_leftMenu->addSubItem(idx2, QString(), QString::fromUtf8(u8"链路状态"));
    m_leftMenu->addLeafItem(p3_3, QString(), QString::fromUtf8(u8"上行链路"));
    m_leftMenu->addLeafItem(p3_3, QString(), QString::fromUtf8(u8"下行链路"));
    m_leftMenu->addLeafItem(p3_3, QString(), QString::fromUtf8(u8"星间链路"));

    // ════════════════════════════════════════
    //  4. 数据接受管理与统计
    // ════════════════════════════════════════
    int idx3 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"数据接受管理与统计"));
    QString p4_1 = m_leftMenu->addSubItem(idx3, QString(), QString::fromUtf8(u8"数据接收"));
    m_leftMenu->addLeafItem(p4_1, QString(), QString::fromUtf8(u8"实时数据"));
    m_leftMenu->addLeafItem(p4_1, QString(), QString::fromUtf8(u8"历史数据"));
    m_leftMenu->addSubItem(idx3, QString(), QString::fromUtf8(u8"数据统计"));
    QString p4_3 = m_leftMenu->addSubItem(idx3, QString(), QString::fromUtf8(u8"报表管理"));
    m_leftMenu->addLeafItem(p4_3, QString(), QString::fromUtf8(u8"日报"));
    m_leftMenu->addLeafItem(p4_3, QString(), QString::fromUtf8(u8"周报"));
    m_leftMenu->addLeafItem(p4_3, QString(), QString::fromUtf8(u8"月报"));

    m_leftMenu->commitMenu();
}

void OperationMainWindow::addPage(const QString &pageId, QWidget *page)
{
    page->setProperty("pageId", QVariant(pageId));
    int idx = m_pages->addWidget(page);
    m_pageIndexMap[pageId] = idx;
}

void OperationMainWindow::switchToPage(const QString &pageId)
{
    if (!m_pageIndexMap.contains(pageId))
    {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setAlignment(Qt::AlignCenter);
        l->setSpacing(10);
        auto *lb = new QLabel(QString::fromUtf8(u8"功能页"));
        lb->setStyleSheet("color:#f1f5f9;font-size:20px;font-weight:bold;font-family:Microsoft YaHei;");
        lb->setAlignment(Qt::AlignCenter);
        l->addWidget(lb);
        auto *idLabel = new QLabel(QStringLiteral("ID: %1").arg(pageId));
        idLabel->setStyleSheet("color:#64748b;font-size:12px;font-family:Consolas,Microsoft YaHei;");
        idLabel->setAlignment(Qt::AlignCenter);
        l->addWidget(idLabel);
        auto *sub = new QLabel(QString::fromUtf8(u8"该功能模块正在开发中..."));
        sub->setStyleSheet("color:#475569;font-size:13px;font-family:Microsoft YaHei;");
        sub->setAlignment(Qt::AlignCenter);
        l->addWidget(sub);
        addPage(pageId, p);
    }

    int idx = m_pageIndexMap.value(pageId, 0);
    m_pages->setCurrentIndex(idx);
}
