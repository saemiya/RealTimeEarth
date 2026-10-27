#ifndef LEFTMENUPANEL_H
#define LEFTMENUPANEL_H

#include <QWidget>
#include <QVector>
#include <QMap>
#include <QString>

class QVBoxLayout;
class QPushButton;
class QLabel;
class QScrollArea;

/**
 * 左侧多级可展开功能菜单面板（独立类，供 GroundMainWindow 使用）
 *
 * 支持三级树形菜单：
 *   - 一级：可展开/折叠的父节点（▶/▼ 箭头）
 *   - 二级：可展开/折叠的子节点
 *   - 三级：叶子节点，点击触发 pageRequested 信号
 *
 * 颜色逐级加深：一级最亮 → 二级较暗 → 三级最暗
 */

struct MenuNode
{
    QString icon;
    QString text;
    QString pageId; // 页面唯一 ID（叶子有效，父节点为空）
    int level = 1;  // 1 / 2 / 3
    QPushButton *button = nullptr;
    QWidget *childContainer = nullptr;
    QVector<MenuNode *> children;
    MenuNode *parent = nullptr;
    bool expanded = false;
};

class LeftMenuPanel : public QWidget
{
    Q_OBJECT

public:
    explicit LeftMenuPanel(QWidget *parent = nullptr);
    ~LeftMenuPanel() override;

    // ════════════════════════════════════════════
    //  公开接口：动态添加菜单项
    // ════════════════════════════════════════════

    /// 添加一级菜单项（顶层可展开节点），返回节点在顶层列表中的索引
    int addTopLevelItem(const QString &icon, const QString &text);

    /// 在一级菜单下添加二级菜单项（可展开），返回 pageId
    QString addSubItem(int topIndex, const QString &icon, const QString &text);

    /// 在二级菜单下添加三级叶子菜单项（点击即跳转），返回 pageId
    QString addLeafItem(const QString &parentPageId, const QString &icon, const QString &text);

    /// 所有菜单项添加完毕后调用，一次性构建 UI（仅需调用一次）
    void commitMenu();

    /// 设置当前高亮的页面 ID
    void setActivePage(const QString &pageId);

    /// 获取当前高亮页面 ID
    QString activePageId() const { return m_activePageId; }

signals:
    /// 叶子节点被点击，携带 pageId 和标题
    void pageRequested(const QString &pageId, const QString &title);

private:
    void setupUi();
    void rebuildMenu();

    QPushButton *createNodeButton(const MenuNode *node);
    void applyButtonStyle(QPushButton *btn, int level, bool hasChildren);
    void toggleNode(MenuNode *node);

    MenuNode *findNodeByPageId(const QString &pageId);
    QString generatePageId();

    // ── 布局 ──
    QVBoxLayout *m_rootLayout = nullptr;
    QLabel *m_headerLabel = nullptr;
    QScrollArea *m_scrollArea = nullptr;
    QWidget *m_menuContainer = nullptr;
    QVBoxLayout *m_menuLayout = nullptr;

    // ── 数据 ──
    QVector<MenuNode *> m_topLevelNodes;
    QMap<QString, MenuNode *> m_pageIdMap;
    int m_pageIdCounter = 0;
    QString m_activePageId;
};

#endif // LEFTMENUPANEL_H
