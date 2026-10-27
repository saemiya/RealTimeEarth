#ifndef OPERATIONMAINWINDOW_H
#define OPERATIONMAINWINDOW_H

#include <QMainWindow>
#include <QStackedWidget>
#include <QMap>

class LeftMenuPanel;

class OperationMainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit OperationMainWindow(QWidget *parent = nullptr);
    ~OperationMainWindow();

private:
    void setupUi();
    void setupMenuItems();
    void addPage(const QString &pageId, QWidget *page);
    void switchToPage(const QString &pageId);

    LeftMenuPanel *m_leftMenu = nullptr;
    QStackedWidget *m_pages = nullptr;
    QMap<QString, int> m_pageIndexMap;
};

#endif // OPERATIONMAINWINDOW_H
