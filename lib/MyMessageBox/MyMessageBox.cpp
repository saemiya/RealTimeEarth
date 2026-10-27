#include "MyMessageBox.h"
#include <QApplication>
#include <QScreen>
#include <QLayout>
#include <QLabel>
#include <QFontMetrics>
MyMessageBox* MyMessageBox::m_instance = nullptr;

MyMessageBox* MyMessageBox::instance(QWidget *parent) {
    if (!m_instance) {
        m_instance = new MyMessageBox(parent);
    }
    return m_instance;
}

MyMessageBox::MyMessageBox(QWidget *parent) : QMessageBox(parent) {
    //Qt::NonModal 允许用户同时与父窗口和其他窗口交互
      setWindowModality(Qt::NonModal);
    // 设置窗口属性：工具窗口（不占任务栏）、无边框、最顶层
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, false);
    // 禁用默认的按钮交互
    setStandardButtons(QMessageBox::NoButton);

    // 初始化自定义关闭按钮
    m_closeBtn = new QPushButton("×", this);
    m_closeBtn->setCursor(Qt::PointingHandCursor);
    m_closeBtn->setFixedSize(30, 30);
    m_closeBtn->setStyleSheet(
        "QPushButton { border: none; background: transparent; color: #7f8fa6; font-size: 20px; font-weight: bold; }"
        "QPushButton:hover { color: #e6edf7; background-color: rgba(255, 255, 255, 18); border-radius: 15px; }"
    );
    connect(m_closeBtn, &QPushButton::clicked, this, &MyMessageBox::hide);

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);

    connect(m_timer, &QTimer::timeout, this, [this]() {
        // 淡出动画
        QPropertyAnimation *fadeOut = new QPropertyAnimation(this, "windowOpacity");
        fadeOut->setDuration(400);
        fadeOut->setStartValue(1.0);
        fadeOut->setEndValue(0.0);
        connect(fadeOut, &QPropertyAnimation::finished, this, &MyMessageBox::hide);
        fadeOut->start(QAbstractAnimation::DeleteWhenStopped);
    });
}

void MyMessageBox::showAlert(const QString &message, const QString &type, const QString &position) {
    this->setText(message);
    this->setWindowOpacity(1.0);
    this->setAutoFillBackground(true);

    // 强制解除布局约束，否则 setFixedSize 会失效
    if (this->layout()) {
        this->layout()->setSizeConstraint(QLayout::SetNoConstraint);
    }

    // 1. 声明并配置颜色：匹配全局黑色现代主题
    QString barColor, borderColor, bgColor;
    if (type == "Success")      { barColor = "#37d67a"; borderColor = "#1d7f4f"; bgColor = "#101f1a"; }
    else if (type == "Error")    { barColor = "#ff5c7a"; borderColor = "#8d2d41"; bgColor = "#24151b"; }
    else if (type == "Warning")  { barColor = "#f6c85f"; borderColor = "#8a6a24"; bgColor = "#241f13"; }
    else                        { barColor = "#4da3ff"; borderColor = "#2b5f9d"; bgColor = "#101a28"; }

    // 2. 根据文本长度动态确定尺寸，避免长文本被固定高度截断
    const int minW = (position == "TopCenter") ? 600 : 380;
    const int maxW = (position == "TopCenter") ? 1200 : 620;
    const int minH = (position == "TopCenter") ? 60 : 100;
    const int maxH = 320;
    int w = qBound(minW, 240 + message.size() * 12, maxW);
    int labelWidth = w - 110;
    QFont textFont(QStringLiteral("Microsoft YaHei"), 14);
    QFontMetrics fm(textFont);
    QRect textRect = fm.boundingRect(QRect(0, 0, labelWidth - 20, maxH),
                                     Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignVCenter,
                                     message);
    int h = qBound(minH, textRect.height() + 34, maxH);
    this->setFixedSize(w, h);

    // 3. 锁定 Label 宽度并启用换行，预留右侧关闭按钮空间
    QString qss = QString(
        "QMessageBox { background-color: %1; border: 1px solid %2; border-left: 8px solid %3; border-radius: 10px; }"
        "QMessageBox QLabel { color: #e6edf7; font-family: 'Microsoft YaHei'; font-size: 14pt; "
        "         min-width: %4px; max-width: %4px; "
        "         padding-left: 15px; padding-right: 50px !important; background: transparent; }"
    ).arg(bgColor, borderColor, barColor).arg(labelWidth);
    this->setStyleSheet(qss);
    QPalette pal = this->palette();
    pal.setColor(QPalette::Window, QColor(bgColor));
    pal.setColor(QPalette::Base, QColor(bgColor));
    pal.setColor(QPalette::Text, QColor(QStringLiteral("#e6edf7")));
    pal.setColor(QPalette::WindowText, QColor(QStringLiteral("#e6edf7")));
    this->setPalette(pal);

    const QList<QLabel *> labels = this->findChildren<QLabel *>();
    for (QLabel *label : labels)
    {
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setMinimumHeight(textRect.height() + 8);
        label->setAutoFillBackground(false);
        label->setStyleSheet(QStringLiteral("color: #e6edf7; background: transparent;"));
    }

    // 4. 按钮定位与层级提升，防止按钮被隐藏
    m_closeBtn->setParent(this);
    m_closeBtn->move(w - 45, (h - 30) / 2);
    m_closeBtn->show();
    m_closeBtn->raise();

    // 5. 坐标计算
    QWidget* p = parentWidget();
    QPoint targetPos;
    int margin = 40;

    if (p && p->isVisible()) {
        QRect pRect = p->rect();
        QPoint gTopLeft = p->mapToGlobal(QPoint(0, 0)); // 获取父窗口全局起点

        if (position == "TopCenter") {
            targetPos.setX(gTopLeft.x() + (pRect.width() - w) / 2);
            targetPos.setY(gTopLeft.y() + margin);
        } else if (position == "TopRight") {
            targetPos.setX(gTopLeft.x() + pRect.width() - w - margin);
            targetPos.setY(gTopLeft.y() + margin);
        } else {
            targetPos.setX(gTopLeft.x() + pRect.width() - w - margin);
            targetPos.setY(gTopLeft.y() + pRect.height() - h - margin);
        }
    } else {
        QRect sRect = QApplication::primaryScreen()->geometry();
        targetPos.setX(sRect.center().x() - w / 2);
        targetPos.setY(sRect.top() + margin);
    }

    // 6. 执行动画
    this->hide();
    QPoint startPos = targetPos - QPoint(0, 30);
    this->move(startPos);
    this->show();
    m_closeBtn->raise(); // 确保在按钮在最前

    QPropertyAnimation *posAnim = new QPropertyAnimation(this, "pos");
    posAnim->setDuration(450);
    posAnim->setStartValue(startPos);
    posAnim->setEndValue(targetPos);
    posAnim->setEasingCurve(QEasingCurve::OutBack);
    posAnim->start(QAbstractAnimation::DeleteWhenStopped);

    m_timer->start(message.size() > 60 ? 3000 : 1500);
}

// 接口实现
void MyMessageBox::showTopCenter(const QString &m, const QString &t) { showAlert(m, t, "TopCenter"); }
void MyMessageBox::showTopRight(const QString &m, const QString &t)  { showAlert(m, t, "TopRight"); }
void MyMessageBox::showBottomRight(const QString &m, const QString &t) { showAlert(m, t, "BottomRight"); }
