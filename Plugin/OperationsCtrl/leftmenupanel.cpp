#include "leftmenupanel.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QSpacerItem>
#include <QPropertyAnimation>
#include <QStyle>

// ═══════════════════════════════════════════════
//  颜色方案：逐级加深
//    一级  bg 透明（继承面板底色），文字 #c8d6e5
//    二级  bg rgba(0,0,0,0.18)，文字 #94a3b8
//    三级  bg rgba(0,0,0,0.30)，文字 #7f8c9a
// ═══════════════════════════════════════════════

static const int kLevel1PadLeft = 18;
static const int kLevel2PadLeft = 44;
static const int kLevel3PadLeft = 70;

static const char *kLevel1Base = R"(
    QPushButton {
        text-align:left; padding-left:%1px; padding-right:8px;
        color:#c8d6e5; font-size:14px;
        border:none; background:transparent; border-radius:0; margin:1px 0;
    }
    QPushButton:hover {
        color:#ffffff; background:rgba(56,189,248,0.12);
    }
    QPushButton[active="true"] {
        color:#ffffff; background:rgba(56,189,248,0.18);
        border-left:3px solid #38bdf8;
    }
)";

static const char *kLevel2Base = R"(
    QPushButton {
        text-align:left; padding-left:%1px; padding-right:8px;
        color:#94a3b8; font-size:13px;
        border:none; background:rgba(0,0,0,0.18); border-radius:0; margin:1px 0;
    }
    QPushButton:hover {
        color:#c8d6e5; background:rgba(56,189,248,0.08);
    }
    QPushButton[active="true"] {
        color:#ffffff; background:rgba(56,189,248,0.14);
        border-left:3px solid #38bdf8;
    }
)";

static const char *kLevel3Base = R"(
    QPushButton {
        text-align:left; padding-left:%1px; padding-right:8px;
        color:#7f8c9a; font-size:12px;
        border:none; background:rgba(0,0,0,0.30); border-radius:0; margin:1px 0;
    }
    QPushButton:hover {
        color:#a0aec0; background:rgba(56,189,248,0.06);
    }
    QPushButton[active="true"] {
        color:#ffffff; background:rgba(56,189,248,0.12);
        border-left:3px solid #38bdf8;
    }
)";

// ── 递归计算节点所有可见子孙的总高度（含自身按钮） ──
static int visibleHeight(const MenuNode *node)
{
    if (!node->expanded || node->children.isEmpty())
        return 0;

    int h = 0;
    for (const MenuNode *child : node->children)
    {
        h += 40;                   // 子按钮自身高度
        h += visibleHeight(child); // 递归孙子节点
    }
    return h;
}

// ═══════════════════════════════════════════════
LeftMenuPanel::LeftMenuPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
}

LeftMenuPanel::~LeftMenuPanel()
{
    qDeleteAll(m_topLevelNodes);
    m_topLevelNodes.clear();
}

// ═══════════════════════════════════════════════
void LeftMenuPanel::setupUi()
{
    setObjectName(QStringLiteral("leftMenuPanel"));
    setFixedWidth(240);
    setStyleSheet(
        "#leftMenuPanel {"
        "  background: #0f172a;"
        "  border-right: 1px solid #1e293b;"
        "}");

    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(0, 0, 0, 0);
    m_rootLayout->setSpacing(0);

    // ── 标题区 ──
    m_headerLabel = new QLabel(QString::fromUtf8(u8"地面系统分系统"), this);
    m_headerLabel->setObjectName(QStringLiteral("menuHeader"));
    m_headerLabel->setAlignment(Qt::AlignCenter);
    m_headerLabel->setFixedHeight(48);
    m_headerLabel->setStyleSheet(
        "QLabel#menuHeader {"
        "  color: #c8d6e5; font-size: 16px; font-weight: bold;"
        "  background: transparent;"
        "  border-bottom: 1px solid #1e293b;"
        "  padding-bottom: 2px;"
        "}");
    m_rootLayout->addWidget(m_headerLabel);

    // ── 可滚动菜单区 ──
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setStyleSheet(
        "QScrollArea{background:transparent;border:none;}"
        "QScrollBar:vertical{width:4px;background:transparent;}"
        "QScrollBar::handle:vertical{background:#334155;border-radius:2px;min-height:30px;}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical{height:0;}");

    m_menuContainer = new QWidget();
    m_menuContainer->setStyleSheet("background: transparent;");
    m_menuLayout = new QVBoxLayout(m_menuContainer);
    m_menuLayout->setContentsMargins(0, 4, 0, 4);
    m_menuLayout->setSpacing(0);
    m_menuLayout->addStretch(1);

    m_scrollArea->setWidget(m_menuContainer);
    m_rootLayout->addWidget(m_scrollArea, 1);
}

// ═══════════════════════════════════════════════
//  公开接口
// ═══════════════════════════════════════════════

int LeftMenuPanel::addTopLevelItem(const QString &icon, const QString &text)
{
    auto *node = new MenuNode;
    node->icon = icon;
    node->text = text;
    node->level = 1;
    node->pageId = generatePageId();
    m_pageIdMap[node->pageId] = node;
    m_topLevelNodes.append(node);

    // 不在此处 rebuild，由 commitMenu() 统一构建，确保子节点状态完整
    return m_topLevelNodes.size() - 1;
}

QString LeftMenuPanel::addSubItem(int topIndex, const QString &icon, const QString &text)
{
    if (topIndex < 0 || topIndex >= m_topLevelNodes.size())
        return QString();

    auto *parent = m_topLevelNodes[topIndex];
    auto *node = new MenuNode;
    node->icon = icon;
    node->text = text;
    node->level = 2;
    node->parent = parent;
    node->pageId = generatePageId();
    m_pageIdMap[node->pageId] = node;
    parent->children.append(node);

    return node->pageId;
}

QString LeftMenuPanel::addLeafItem(const QString &parentPageId, const QString &icon, const QString &text)
{
    MenuNode *parent = findNodeByPageId(parentPageId);
    if (!parent)
        return QString();

    auto *node = new MenuNode;
    node->icon = icon;
    node->text = text;
    node->level = parent->level + 1;
    node->parent = parent;
    node->pageId = generatePageId();
    m_pageIdMap[node->pageId] = node;
    parent->children.append(node);

    return node->pageId;
}

void LeftMenuPanel::commitMenu()
{
    rebuildMenu();
}

void LeftMenuPanel::setActivePage(const QString &pageId)
{
    // 清除旧高亮
    if (!m_activePageId.isEmpty())
    {
        MenuNode *oldNode = findNodeByPageId(m_activePageId);
        if (oldNode && oldNode->button)
        {
            oldNode->button->setProperty("active", QVariant());
            oldNode->button->style()->unpolish(oldNode->button);
            oldNode->button->style()->polish(oldNode->button);
        }
    }

    m_activePageId = pageId;

    // 设置新高亮
    MenuNode *newNode = findNodeByPageId(pageId);
    if (newNode && newNode->button)
    {
        newNode->button->setProperty("active", QStringLiteral("true"));
        newNode->button->style()->unpolish(newNode->button);
        newNode->button->style()->polish(newNode->button);
    }
}

// ═══════════════════════════════════════════════
//  内部构建
// ═══════════════════════════════════════════════

void LeftMenuPanel::rebuildMenu()
{
    // 移除底部弹簧（重建完成后重新添加）
    QSpacerItem *stretch = nullptr;
    if (m_menuLayout->count() > 0)
    {
        QLayoutItem *last = m_menuLayout->itemAt(m_menuLayout->count() - 1);
        if (last && last->spacerItem())
        {
            stretch = m_menuLayout->takeAt(m_menuLayout->count() - 1)->spacerItem();
        }
    }

    // 清空所有子控件
    while (m_menuLayout->count() > 0)
    {
        QLayoutItem *item = m_menuLayout->takeAt(0);
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }

    // 递归构建节点树（含完整子孙层级）
    std::function<void(MenuNode *, QVBoxLayout *)> buildTree =
        [&](MenuNode *node, QVBoxLayout *targetLayout)
    {
        QPushButton *btn = createNodeButton(node);
        node->button = btn;
        targetLayout->addWidget(btn);

        if (!node->children.isEmpty())
        {
            auto *childWidget = new QWidget();
            childWidget->setStyleSheet("background: transparent;");
            auto *childLay = new QVBoxLayout(childWidget);
            childLay->setContentsMargins(0, 0, 0, 0);
            childLay->setSpacing(0);

            for (MenuNode *child : node->children)
            {
                buildTree(child, childLay);
            }

            childWidget->setVisible(node->expanded);
            childWidget->setMaximumHeight(node->expanded ? visibleHeight(node) : 0);
            node->childContainer = childWidget;
            targetLayout->addWidget(childWidget);

            connect(btn, &QPushButton::clicked, this, [this, node]()
                    { toggleNode(node); });
        }
        else
        {
            connect(btn, &QPushButton::clicked, this, [this, node]()
                    {
                setActivePage(node->pageId);
                emit pageRequested(node->pageId, node->text); });
        }
    };

    for (MenuNode *top : m_topLevelNodes)
    {
        buildTree(top, m_menuLayout);
    }

    // 重新添加底部弹簧
    if (stretch)
    {
        m_menuLayout->addSpacerItem(stretch);
    }
    else
    {
        m_menuLayout->addStretch(1);
    }
}

QPushButton *LeftMenuPanel::createNodeButton(const MenuNode *node)
{
    QString label;
    bool hasChildren = !node->children.isEmpty();

    if (hasChildren)
    {
        QString arrow =
            node->expanded
                ? QStringLiteral("v")  // 展开状态
                : QStringLiteral(">"); // 折叠状态

        if (node->icon.isEmpty())
        {
            label =
                QString("%1 %2")
                    .arg(arrow, node->text);
        }
        else
        {
            label =
                QString("%1 %2 %3")
                    .arg(arrow, node->icon, node->text);
        }
    }
    else
    {
        if (node->icon.isEmpty())
        {
            label = node->text;
        }
        else
        {
            label =
                QString("%1 %2")
                    .arg(node->icon, node->text);
        }
    }

    auto *btn = new QPushButton(label);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFixedHeight(40);

    applyButtonStyle(btn, node->level, hasChildren);

    // 高亮当前活跃页
    if (!m_activePageId.isEmpty() &&
        node->pageId == m_activePageId)
    {
        btn->setProperty(
            "active",
            QStringLiteral("true"));

        btn->style()->unpolish(btn);
        btn->style()->polish(btn);
    }

    return btn;
}

void LeftMenuPanel::applyButtonStyle(QPushButton *btn, int level, bool hasChildren)
{
    Q_UNUSED(hasChildren);
    QString style;

    switch (level)
    {
    case 1:
        style = QString::fromUtf8(kLevel1Base).arg(kLevel1PadLeft);
        break;
    case 2:
        style = QString::fromUtf8(kLevel2Base).arg(kLevel2PadLeft);
        break;
    case 3:
    default:
        style = QString::fromUtf8(kLevel3Base).arg(kLevel3PadLeft);
        break;
    }

    btn->setStyleSheet(style);
}

void LeftMenuPanel::toggleNode(MenuNode *node)
{
    node->expanded = !node->expanded;

    // 更新箭头文字
    if (node->button)
    {
        QString arrow = node->expanded ? QStringLiteral("v") : QStringLiteral(">");
        if (node->icon.isEmpty())
            node->button->setText(QStringLiteral("%1 %2").arg(arrow, node->text));
        else
            node->button->setText(QStringLiteral("%1 %2 %3").arg(arrow, node->icon, node->text));
    }

    if (!node->childContainer)
        return;

    bool expand = node->expanded;
    int totalH = visibleHeight(node); // 递归计算所有可见子孙高度

    // 先显示容器（否则动画不可见）
    if (expand)
        node->childContainer->setVisible(true);

    auto *anim = new QPropertyAnimation(node->childContainer, "maximumHeight", this);
    anim->setDuration(200);
    anim->setEasingCurve(QEasingCurve::InOutCubic);
    anim->setStartValue(expand ? 0 : totalH);
    anim->setEndValue(expand ? totalH : 0);

    connect(anim, &QPropertyAnimation::finished, this, [node, expand]()
            {
        if (!expand)
            node->childContainer->setVisible(false); });

    anim->start(QAbstractAnimation::DeleteWhenStopped);

    // ── 向上递归更新所有父容器的 maximumHeight ──
    MenuNode *ancestor = node->parent;
    while (ancestor && ancestor->childContainer)
    {
        int ancestorH = visibleHeight(ancestor);
        ancestor->childContainer->setMaximumHeight(ancestorH > 0 ? ancestorH : 0);
        ancestor = ancestor->parent;
    }
}

// ═══════════════════════════════════════════════
//  内部工具
// ═══════════════════════════════════════════════

MenuNode *LeftMenuPanel::findNodeByPageId(const QString &pageId)
{
    return m_pageIdMap.value(pageId, nullptr);
}

QString LeftMenuPanel::generatePageId()
{
    return QStringLiteral("page_%1").arg(++m_pageIdCounter);
}
