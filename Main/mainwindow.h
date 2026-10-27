#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QList>
#include <QMainWindow>
#include <QPoint>

class QCloseEvent;
class QMouseEvent;
class PluginMessageBus;
class QPluginLoader;
class QVBoxLayout;
class QWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void loadPlugins();
    void setupFramelessUi();

    QWidget *m_titleBar = nullptr;
    QVBoxLayout *m_pluginLayout = nullptr;
    PluginMessageBus *m_bus = nullptr;
    QList<QPluginLoader *> m_loaders;

    bool m_dragging = false;
    QPoint m_dragOffset;
};

#endif // MAINWINDOW_H
