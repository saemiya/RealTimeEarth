#ifndef GROUND_MAINWINDOW_H
#define GROUND_MAINWINDOW_H

#include <QMainWindow>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QMap>
#include <QList>

class QLabel;
class LeftMenuPanel;

class GroundMainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit GroundMainWindow(QWidget *parent = nullptr);
    ~GroundMainWindow() override;

private:
    void setupUi();
    void setupMenuItems(); // 构建三级菜单树
    void addPage(const QString &pageId, QWidget *page);
    void switchToPage(const QString &pageId); // 切换到指定页面

    // ── 布局 ──
    LeftMenuPanel *m_leftMenu = nullptr;
    QStackedWidget *m_pages = nullptr;

    // ── 页面映射 ──
    QMap<QString, int> m_pageIndexMap; // pageId → stack index
};

#endif // GROUND_MAINWINDOW_H
