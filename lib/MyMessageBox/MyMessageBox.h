#ifndef MYMESSAGEBOX_H
#define MYMESSAGEBOX_H

#include "MyMessageBox_global.h"
#include <QMessageBox>
#include <QTimer>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QEasingCurve>
// 消息提示窗口
// 存在问题，当文本个数太多右下与右上文字显示不全
class MYMESSAGEBOX_EXPORT MyMessageBox : public QMessageBox
{
    Q_OBJECT

public:
    // 获取单例
    static MyMessageBox *instance(QWidget *parent = nullptr);

    // 位置调用接口
    void showTopCenter(const QString &message, const QString &type = "Info");
    void showTopRight(const QString &message, const QString &type = "Info");
    void showBottomRight(const QString &message, const QString &type = "Info");

    // 快捷状态调用 (默认居中显示)
    void showSuccess(const QString &msg) { showTopCenter(msg, "Success"); }
    void showError(const QString &msg) { showTopCenter(msg, "Error"); }
    void showWarning(const QString &msg) { showTopCenter(msg, "Warning"); }
    void showInfo(const QString &msg) { showTopCenter(msg, "Info"); }

private:
    explicit MyMessageBox(QWidget *parent = nullptr);
    ~MyMessageBox() = default;

    // 核心显示逻辑
    void showAlert(const QString &message, const QString &type, const QString &position);

    static MyMessageBox *m_instance;
    QTimer *m_timer;
    QPushButton *m_closeBtn; // 右上角手动关闭按钮
};

#endif // MYMESSAGEBOX_H
