#include "ReplayDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QDebug>

static const char *kReplayStyle = R"(
    QWidget#replayRoot {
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

    QLabel { color: #ccc; font-size: 13px; font-family: "Microsoft YaHei"; }
    QListWidget {
        background: #12131a; color: #ccc;
        border: 1px solid rgba(255,255,255,0.08); border-radius: 6px;
        font-size: 12px; padding: 4px; outline: none;
    }
    QListWidget::item {
        padding: 8px 12px; border-bottom: 1px solid rgba(255,255,255,0.04);
    }
    QListWidget::item:selected { background: rgba(79,195,247,0.25); color: #fff; }
    QListWidget::item:hover { background: rgba(255,255,255,0.05); }

    QSlider::groove:horizontal {
        height: 6px; background: #2a2a38; border-radius: 3px;
    }
    QSlider::handle:horizontal {
        width: 18px; height: 18px; margin: -6px 0;
        background: #4fc3f7; border-radius: 9px;
    }
    QSlider::sub-page:horizontal { background: #4fc3f7; border-radius: 3px; }

    QPushButton {
        padding: 8px 18px; border-radius: 6px; font-size: 13px;
        border: none; font-family: "Microsoft YaHei";
    }
    QPushButton:disabled { color: #555; background: #1e1e2a; }
    QPushButton#btnStart {
        background: #1b5e20; color: #66bb6a;
    }
    QPushButton#btnStart:hover { background: #2e7d32; }
    QPushButton#btnPause {
        background: #4a3a00; color: #ffaa00;
    }
    QPushButton#btnPause:hover { background: #6d5200; }
    QPushButton#btnStop {
        background: #4a1515; color: #ef5350;
    }
    QPushButton#btnStop:hover { background: #6d2020; }
)";

ReplayDialog::ReplayDialog(QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowModality(Qt::ApplicationModal);

    m_controller = new ReplayController(this);
    setupUi();

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(24);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(0, 0, 0, 160));
    setGraphicsEffect(shadow);

    // ── 控制器信号 → UI ──
    connect(m_controller, &ReplayController::fileList, this, [this](const QStringList &files)
            {
        m_fileList->clear();
        for (const QString &f : files)
        {
            QFileInfo fi(f);
            QListWidgetItem *item = new QListWidgetItem(fi.fileName());
            item->setData(Qt::UserRole, f);
            item->setToolTip(f);
            m_fileList->addItem(item);
        } });

    connect(m_controller, &ReplayController::fileLoaded, this, [this](int total)
            { m_lblSelectedFile->setText(
                  QString("📁 已选择: %1  (%2 帧)")
                      .arg(QFileInfo(m_selectedFilePath).fileName())
                      .arg(total)); });

    connect(m_controller, &ReplayController::stateChanged, this,
            &ReplayDialog::updateButtonState);

    connect(m_controller, &ReplayController::finished, this, [this]()
            {
                m_isPlaying = false;
                m_isPaused = false;
                updateButtonState("stopped");
                accept(); });
}

ReplayDialog::~ReplayDialog()
{
    m_controller->stop();
}

void ReplayDialog::setOutputDir(const QString &dir)
{
    m_controller->setOutputDir(dir);
    m_controller->scanFiles();
}

void ReplayDialog::setupUi()
{
    setWindowTitle("UDP 数据回放");
    setMinimumSize(440, 480);
    resize(440, 520);
    setStyleSheet(kReplayStyle);

    // ── 根容器 ──
    auto *rootContainer = new QWidget(this);
    rootContainer->setObjectName("replayRoot");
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

    auto *titleLabel = new QLabel("📼 UDP 数据回放");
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
    auto *root = new QVBoxLayout(body);
    root->setContentsMargins(16, 12, 16, 14);
    root->setSpacing(10);

    m_lblSelectedFile = new QLabel("📁 请从下方列表选择回放文件");
    m_lblSelectedFile->setStyleSheet("color:#4fc3f7;font-size:13px;padding:4px 0;");
    root->addWidget(m_lblSelectedFile);

    // 倍速
    auto *speedRow = new QHBoxLayout();
    auto *speedLabel = new QLabel("⚡ 倍速:");
    speedLabel->setFixedWidth(50);
    speedRow->addWidget(speedLabel);

    m_speedSlider = new QSlider(Qt::Horizontal);
    m_speedSlider->setRange(1, 5);
    m_speedSlider->setValue(1);
    m_speedSlider->setTickPosition(QSlider::TicksBelow);
    m_speedSlider->setTickInterval(1);
    speedRow->addWidget(m_speedSlider);

    m_lblSpeed = new QLabel("1x");
    m_lblSpeed->setFixedWidth(30);
    m_lblSpeed->setStyleSheet("color:#4fc3f7;font-weight:bold;");
    speedRow->addWidget(m_lblSpeed);
    root->addLayout(speedRow);

    connect(m_speedSlider, &QSlider::valueChanged, this, &ReplayDialog::onSpeedChanged);

    // 文件列表
    auto *listLabel = new QLabel("回放文件列表:");
    listLabel->setStyleSheet("color:#888;font-size:11px;");
    root->addWidget(listLabel);

    m_fileList = new QListWidget();
    m_fileList->setMinimumHeight(180);
    root->addWidget(m_fileList);

    connect(m_fileList, &QListWidget::itemClicked, this, &ReplayDialog::onFileSelected);

    // 按钮
    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(10);

    m_btnStart = new QPushButton("▶ 开始");
    m_btnStart->setObjectName("btnStart");
    btnRow->addWidget(m_btnStart);

    m_btnPause = new QPushButton("⏸ 暂停");
    m_btnPause->setObjectName("btnPause");
    m_btnPause->setEnabled(false);
    btnRow->addWidget(m_btnPause);

    m_btnStop = new QPushButton("⏹ 停止");
    m_btnStop->setObjectName("btnStop");
    m_btnStop->setEnabled(false);
    btnRow->addWidget(m_btnStop);

    root->addLayout(btnRow);

    mainLay->addWidget(body);

    connect(m_btnStart, &QPushButton::clicked, this, &ReplayDialog::onStartClicked);
    connect(m_btnPause, &QPushButton::clicked, this, &ReplayDialog::onPauseClicked);
    connect(m_btnStop, &QPushButton::clicked, this, &ReplayDialog::onStopClicked);

    // ── 拖拽 ──
    titleBar->installEventFilter(this);
}

bool ReplayDialog::eventFilter(QObject *obj, QEvent *ev)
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

// ── 文件选择 ──
void ReplayDialog::onFileSelected(QListWidgetItem *item)
{
    m_selectedFilePath = item->data(Qt::UserRole).toString();
    m_controller->loadFile(m_selectedFilePath);
}

// ── 倍速改变 ──
void ReplayDialog::onSpeedChanged(int value)
{
    m_lblSpeed->setText(QString::number(value) + "x");
    m_controller->setSpeed(value);
}

// ── 开始 ──
void ReplayDialog::onStartClicked()
{
    if (m_selectedFilePath.isEmpty())
    {
        qWarning() << "[ReplayDialog] 未选择文件";
        return;
    }

    if (m_isPaused)
    {
        // 恢复
        m_controller->resume();
        emit replayResumeRequested();
    }
    else
    {
        // 首次开始
        m_isPlaying = true;
        m_isPaused = false;
        int speed = m_speedSlider->value();
        emit replayStartRequested(m_selectedFilePath, speed);
        // 控制器延迟启动由 MainWindow 控制
    }
}

// ── 暂停 ──
void ReplayDialog::onPauseClicked()
{
    m_isPaused = true;
    m_controller->pause();
    emit replayPauseRequested();
}

// ── 停止 ──
void ReplayDialog::onStopClicked()
{
    m_isPlaying = false;
    m_isPaused = false;
    m_controller->stop();
    emit replayStopRequested();
    accept(); // 关闭
}

// ── 按钮状态更新 ──
void ReplayDialog::updateButtonState(const QString &state)
{
    if (state == "playing")
    {
        m_btnStart->setText("▶ 播放中");
        m_btnStart->setEnabled(false);
        m_btnPause->setEnabled(true);
        m_btnStop->setEnabled(true);
    }
    else if (state == "paused")
    {
        m_btnStart->setText("▶ 继续");
        m_btnStart->setEnabled(true);
        m_btnPause->setEnabled(false);
        m_btnStop->setEnabled(true);
    }
    else // stopped / loaded
    {
        m_btnStart->setText("▶ 开始");
        m_btnStart->setEnabled(true);
        m_btnPause->setEnabled(false);
        m_btnStop->setEnabled(false);
    }
}
