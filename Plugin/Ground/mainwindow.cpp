#include "mainwindow.h"
#include "leftmenupanel.h"
#include "DataParsePage.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QVariant>

static const char *kStyle = R"(
    /* ── 右侧页面区 ── */
    QWidget#pageArea {
        background: #0b1020;
    }
)";

GroundMainWindow::GroundMainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setStyleSheet(kStyle);
    setupUi();
    setupMenuItems();
}

GroundMainWindow::~GroundMainWindow() {}

void GroundMainWindow::setupUi()
{
    auto *central = new QWidget(this);
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ═══════════════════════════════════════════════
    //  左侧功能菜单（可展开树形结构）
    // ═══════════════════════════════════════════════
    m_leftMenu = new LeftMenuPanel();
    root->addWidget(m_leftMenu);

    // ═══════════════════════════════════════════════
    //  右侧内容区
    // ═══════════════════════════════════════════════
    m_pages = new QStackedWidget();
    m_pages->setObjectName("pageArea");
    root->addWidget(m_pages, 1);

    setCentralWidget(central);

    // ── 默认首页 ──
    auto *defaultPage = new QWidget();
    auto *defLay = new QVBoxLayout(defaultPage);
    defLay->setAlignment(Qt::AlignCenter);
    auto *defTitle = new QLabel(QString::fromUtf8(u8"地面系统"));
    defTitle->setStyleSheet("color:#f1f5f9;font-size:28px;font-weight:bold;font-family:Microsoft YaHei;");
    defTitle->setAlignment(Qt::AlignCenter);
    defLay->addWidget(defTitle);
    auto *defSub = new QLabel(QString::fromUtf8(u8"请从左侧菜单选择功能模块"));
    defSub->setStyleSheet("color:#64748b;font-size:14px;font-family:Microsoft YaHei;");
    defSub->setAlignment(Qt::AlignCenter);
    defLay->addWidget(defSub);
    addPage("_home", defaultPage);

    // ── 菜单点击 → 切换页面 ──
    connect(m_leftMenu, &LeftMenuPanel::pageRequested, this, [this](const QString &pageId, const QString & /*title*/)
            { switchToPage(pageId); });
}

// ═══════════════════════════════════════════════
//  构建三级菜单树（9 个一级 + 随机二级 + 部分三级）
// ═══════════════════════════════════════════════
void GroundMainWindow::setupMenuItems()
{
    // ════════════════════════════════════════
    //  1. 业务监控
    // ════════════════════════════════════════
    int idx0 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"业务监控"));
    QString p1_1 = m_leftMenu->addSubItem(idx0, QString(), QString::fromUtf8(u8"实时监测"));
    m_leftMenu->addLeafItem(p1_1, QString(), QString::fromUtf8(u8"信号监测"));
    m_leftMenu->addLeafItem(p1_1, QString(), QString::fromUtf8(u8"频谱扫描"));
    m_leftMenu->addLeafItem(p1_1, QString(), QString::fromUtf8(u8"频段分析"));
    QString p1_2 = m_leftMenu->addSubItem(idx0, QString(), QString::fromUtf8(u8"告警管理"));
    m_leftMenu->addLeafItem(p1_2, QString(), QString::fromUtf8(u8"告警规则"));
    m_leftMenu->addLeafItem(p1_2, QString(), QString::fromUtf8(u8"告警记录"));
    m_leftMenu->addSubItem(idx0, QString(), QString::fromUtf8(u8"任务调度"));

    // ════════════════════════════════════════
    //  2. 服务监控
    // ════════════════════════════════════════
    int idx1 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"服务监控"));
    QString p2_1 = m_leftMenu->addSubItem(idx1, QString(), QString::fromUtf8(u8"服务状态"));
    m_leftMenu->addLeafItem(p2_1, QString(), QString::fromUtf8(u8"在线状态"));
    m_leftMenu->addLeafItem(p2_1, QString(), QString::fromUtf8(u8"健康检查"));
    m_leftMenu->addSubItem(idx1, QString(), QString::fromUtf8(u8"性能指标"));
    m_leftMenu->addSubItem(idx1, QString(), QString::fromUtf8(u8"调用链路"));

    // ════════════════════════════════════════
    //  3. 资源监控
    // ════════════════════════════════════════
    int idx2 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"资源监控"));
    m_leftMenu->addSubItem(idx2, QString(), QString::fromUtf8(u8"内存监控"));
    m_leftMenu->addSubItem(idx2, QString(), QString::fromUtf8(u8"数据库监控"));
    QString p3_4 = m_leftMenu->addSubItem(idx2, QString(), QString::fromUtf8(u8"网络监控"));
    m_leftMenu->addLeafItem(p3_4, QString(), QString::fromUtf8(u8"带宽使用"));
    m_leftMenu->addLeafItem(p3_4, QString(), QString::fromUtf8(u8"连接数"));
    // ════════════════════════════════════════
    //  4. 流程监控
    // ════════════════════════════════════════
    int idx3 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"流程监控"));
    QString p4_1 = m_leftMenu->addSubItem(idx3, QString(), QString::fromUtf8(u8"流程定义"));
    m_leftMenu->addLeafItem(p4_1, QString(), QString::fromUtf8(u8"流程模板"));
    m_leftMenu->addLeafItem(p4_1, QString(), QString::fromUtf8(u8"节点配置"));
    m_leftMenu->addSubItem(idx3, QString(), QString::fromUtf8(u8"流程实例"));
    m_leftMenu->addSubItem(idx3, QString(), QString::fromUtf8(u8"流程日志"));
    // ════════════════════════════════════════
    //  5. 原始数据管理
    // ════════════════════════════════════════
    int idx4 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"原始数据管理"));
    QString p5_1 = m_leftMenu->addSubItem(idx4, QString(), QString::fromUtf8(u8"数据接入"));
    QString p5_parse = m_leftMenu->addLeafItem(p5_1, QString(), QString::fromUtf8(u8"数据解析")); // 从数据库中读取数据，在后台线程中进行解析
    addPage(p5_parse, new DataParsePage());
    m_leftMenu->addLeafItem(p5_1, QString(), QString::fromUtf8(u8"文件导入")); // 文件数据读取
    m_leftMenu->addSubItem(idx4, QString(), QString::fromUtf8(u8"数据分发"));  // 数据发送至其他
    QString p5_3 = m_leftMenu->addSubItem(idx4, QString(), QString::fromUtf8(u8"数据存储"));
    m_leftMenu->addLeafItem(p5_3, QString(), QString::fromUtf8(u8"存储策略"));
    m_leftMenu->addLeafItem(p5_3, QString(), QString::fromUtf8(u8"数据清理"));

    // ════════════════════════════════════════
    //  6. 统计分析
    // ════════════════════════════════════════
    int idx5 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"统计分析"));
    QString p6_1 = m_leftMenu->addSubItem(idx5, QString(), QString::fromUtf8(u8"实时统计"));
    m_leftMenu->addLeafItem(p6_1, QString(), QString::fromUtf8(u8"频次统计"));
    m_leftMenu->addLeafItem(p6_1, QString(), QString::fromUtf8(u8"时长统计"));
    m_leftMenu->addSubItem(idx5, QString(), QString::fromUtf8(u8"历史报表"));
    QString p6_3 = m_leftMenu->addSubItem(idx5, QString(), QString::fromUtf8(u8"趋势分析"));
    m_leftMenu->addLeafItem(p6_3, QString(), QString::fromUtf8(u8"日报"));
    m_leftMenu->addLeafItem(p6_3, QString(), QString::fromUtf8(u8"周报"));
    m_leftMenu->addLeafItem(p6_3, QString(), QString::fromUtf8(u8"月报"));

    // ════════════════════════════════════════
    //  7. 知识库
    // ════════════════════════════════════════
    int idx6 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"知识库"));
    m_leftMenu->addSubItem(idx6, QString(), QString::fromUtf8(u8"文档管理"));
    QString p7_2 = m_leftMenu->addSubItem(idx6, QString(), QString::fromUtf8(u8"案例库"));
    m_leftMenu->addLeafItem(p7_2, QString(), QString::fromUtf8(u8"典型案例"));
    m_leftMenu->addLeafItem(p7_2, QString(), QString::fromUtf8(u8"故障案例"));
    m_leftMenu->addSubItem(idx6, QString(), QString::fromUtf8(u8"FAQ"));

    // ════════════════════════════════════════
    //  8. 基础支撑
    // ════════════════════════════════════════
    int idx7 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"基础支撑"));
    QString p8_1 = m_leftMenu->addSubItem(idx7, QString(), QString::fromUtf8(u8"认证授权"));
    m_leftMenu->addLeafItem(p8_1, QString(), QString::fromUtf8(u8"用户认证"));
    m_leftMenu->addLeafItem(p8_1, QString(), QString::fromUtf8(u8"权限管理"));
    QString p8_2 = m_leftMenu->addSubItem(idx7, QString(), QString::fromUtf8(u8"日志审计"));
    m_leftMenu->addLeafItem(p8_2, QString(), QString::fromUtf8(u8"操作日志"));
    m_leftMenu->addLeafItem(p8_2, QString(), QString::fromUtf8(u8"安全审计"));
    m_leftMenu->addSubItem(idx7, QString(), QString::fromUtf8(u8"消息队列"));

    // ════════════════════════════════════════
    //  9. 系统管理
    // ════════════════════════════════════════
    int idx8 = m_leftMenu->addTopLevelItem(QString(), QString::fromUtf8(u8"系统管理"));
    m_leftMenu->addSubItem(idx8, QString(), QString::fromUtf8(u8"用户管理"));
    QString p9_2 = m_leftMenu->addSubItem(idx8, QString(), QString::fromUtf8(u8"角色管理"));
    m_leftMenu->addLeafItem(p9_2, QString(), QString::fromUtf8(u8"角色列表"));
    m_leftMenu->addLeafItem(p9_2, QString(), QString::fromUtf8(u8"权限分配"));
    QString p9_3 = m_leftMenu->addSubItem(idx8, QString(), QString::fromUtf8(u8"系统配置"));
    m_leftMenu->addLeafItem(p9_3, QString(), QString::fromUtf8(u8"基础参数"));
    m_leftMenu->addLeafItem(p9_3, QString(), QString::fromUtf8(u8"通知设置"));
    m_leftMenu->addSubItem(idx8, QString(), QString::fromUtf8(u8"操作日志"));

    // ── 一次性构建全部菜单 UI ──
    m_leftMenu->commitMenu();
}

void GroundMainWindow::addPage(const QString &pageId, QWidget *page)
{
    page->setProperty("pageId", QVariant(pageId));
    int idx = m_pages->addWidget(page);
    m_pageIndexMap[pageId] = idx;
}

void GroundMainWindow::switchToPage(const QString &pageId)
{
    // 如果页面不存在，动态创建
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
