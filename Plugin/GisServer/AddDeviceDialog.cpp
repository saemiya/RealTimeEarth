#include "AddDeviceDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QPushButton>
#include <QGroupBox>
#include <QScrollArea>
#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QMouseEvent>
#include <QApplication>

// ── 全局深色样式表 ──
static const char *kDarkStyle = R"(
    QWidget#addDevRoot {
        background: #1a1b24; border-radius: 10px;
    }
    /* 标题栏 */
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

    /* 分组框 */
    QGroupBox {
        color: #aaa; font-size: 12px; font-weight: bold;
        font-family: "Microsoft YaHei";
        border: 1px solid rgba(255,255,255,0.06);
        border-radius: 6px; margin-top: 14px; padding: 14px 10px 8px 10px;
        background: rgba(255,255,255,0.02);
    }
    QGroupBox::title {
        subcontrol-origin: margin;
        left: 12px; padding: 0 6px;
        color: #4fc3f7;
    }

    /* 输入框 & 下拉框 */
    QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
        background: #12131a; border: 1px solid rgba(255,255,255,0.08);
        border-radius: 4px; padding: 5px 8px; color: #ddd;
        font-size: 13px; font-family: "Consolas","Microsoft YaHei";
        selection-background-color: #4fc3f7; selection-color: #111;
    }
    QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
        border-color: #4fc3f7;
    }
    QComboBox::drop-down {
        border: none; width: 20px;
    }
    QComboBox::down-arrow {
        image: none; border-left: 4px solid transparent;
        border-right: 4px solid transparent;
        border-top: 5px solid #888;
        margin-right: 6px;
    }
    QComboBox QAbstractItemView {
        background: #1a1b24; border: 1px solid #4fc3f7;
        color: #ccc; selection-background-color: #4fc3f7;
        selection-color: #111; outline: none;
    }
    QSpinBox::up-button, QDoubleSpinBox::up-button,
    QSpinBox::down-button, QDoubleSpinBox::down-button {
        width: 16px; background: #22232e; border: none;
    }
    QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
        border-left: 3px solid transparent; border-right: 3px solid transparent;
        border-bottom: 4px solid #888; margin-bottom: 1px;
    }
    QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
        border-left: 3px solid transparent; border-right: 3px solid transparent;
        border-top: 4px solid #888; margin-top: 1px;
    }

    /* 复选框 */
    QCheckBox {
        color: #ccc; font-size: 13px; font-family: "Microsoft YaHei";
        spacing: 8px;
    }
    QCheckBox::indicator {
        width: 16px; height: 16px; border: 1px solid rgba(255,255,255,0.15);
        border-radius: 3px; background: #12131a;
    }
    QCheckBox::indicator:checked {
        background: #4fc3f7; border-color: #4fc3f7;
    }

    /* 滚动条 */
    QScrollArea { border: none; background: transparent; }
    QScrollBar:vertical {
        width: 6px; background: transparent;
    }
    QScrollBar::handle:vertical {
        background: rgba(255,255,255,0.1); border-radius: 3px; min-height: 30px;
    }
    QScrollBar::handle:vertical:hover { background: rgba(255,255,255,0.2); }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }

    /* 表单标签 */
    QFormLayout QLabel {
        color: #999; font-size: 12px; font-family: "Microsoft YaHei";
    }

    /* 按钮 */
    QPushButton#btnOk {
        background: #4fc3f7; color: #111; border: none;
        border-radius: 4px; padding: 7px 28px;
        font-size: 13px; font-weight: bold; font-family: "Microsoft YaHei";
    }
    QPushButton#btnOk:hover { background: #66d0fb; }
    QPushButton#btnCancel {
        background: rgba(255,255,255,0.06); color: #aaa; border: none;
        border-radius: 4px; padding: 7px 20px;
        font-size: 13px; font-family: "Microsoft YaHei";
    }
    QPushButton#btnCancel:hover { background: rgba(255,255,255,0.12); color: #fff; }
)";

AddDeviceDialog::AddDeviceDialog(QWidget *parent)
    : QWidget(parent, Qt::Dialog | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowModality(Qt::ApplicationModal);
    setupUi();

    // 外阴影
    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(24);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(0, 0, 0, 160));
    setGraphicsEffect(shadow);
}

void AddDeviceDialog::setupUi()
{
    setWindowTitle("添加设备");
    setMinimumSize(480, 560);
    setStyleSheet(kDarkStyle);

    // ── 根容器（圆角 + 深色背景） ──
    auto *rootContainer = new QWidget(this);
    rootContainer->setObjectName("addDevRoot");
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(rootContainer);

    auto *mainLay = new QVBoxLayout(rootContainer);
    mainLay->setContentsMargins(0, 0, 0, 0);
    mainLay->setSpacing(0);

    // ── 自定义标题栏（无边框窗口必需） ──
    auto *titleBar = new QWidget();
    titleBar->setObjectName("titleBar");
    titleBar->setFixedHeight(40);
    auto *titleLay = new QHBoxLayout(titleBar);
    titleLay->setContentsMargins(0, 0, 0, 0);

    auto *titleLabel = new QLabel("添加设备 — TargetStructNew");
    titleLabel->setObjectName("titleLabel");
    titleLay->addWidget(titleLabel);
    titleLay->addStretch();

    auto *btnClose = new QPushButton("✕");
    btnClose->setObjectName("btnClose");
    btnClose->setFixedSize(36, 36);
    connect(btnClose, &QPushButton::clicked, this, &AddDeviceDialog::rejected);
    titleLay->addWidget(btnClose);

    mainLay->addWidget(titleBar);

    // ── 可滚动内容区 ──
    auto *scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    auto *rootW = new QWidget();
    auto *root = new QVBoxLayout(rootW);
    root->setContentsMargins(14, 8, 14, 14);
    root->setSpacing(6);

    // ═══════════════════════════════════════════════
    //  基本信息
    // ═══════════════════════════════════════════════
    QGroupBox *grpBasic = new QGroupBox("基本信息");
    auto *fBasic = new QFormLayout(grpBasic);
    fBasic->setSpacing(5);

    m_idSpin = new QSpinBox();
    m_idSpin->setRange(1, 9999);
    m_idSpin->setValue(1);
    m_typeEdit = new QLineEdit("TypeX");
    m_nameEdit = new QLineEdit("目标-1");
    m_countryEdit = new QLineEdit("CHN");
    m_jmCombo = new QComboBox();
    m_jmCombo->addItems({"民用", "军用"});
    m_devTypeCombo = new QComboBox();
    m_devTypeCombo->addItems({"飞机", "舰船", "卫星"});

    fBasic->addRow("ID:", m_idSpin);
    fBasic->addRow("型号:", m_typeEdit);
    fBasic->addRow("名称:", m_nameEdit);
    fBasic->addRow("国家:", m_countryEdit);
    fBasic->addRow("军民:", m_jmCombo);
    fBasic->addRow("设备类型:", m_devTypeCombo);
    root->addWidget(grpBasic);

    // ═══════════════════════════════════════════════
    //  位置信息
    // ═══════════════════════════════════════════════
    QGroupBox *grpLoc = new QGroupBox("位置信息");
    auto *fLoc = new QFormLayout(grpLoc);
    fLoc->setSpacing(5);

    m_locValidCombo = new QComboBox();
    m_locValidCombo->addItems({"无效", "有效"});
    m_locTypeCombo = new QComboBox();
    m_locTypeCombo->addItems({"未知", "GPS", "北斗", "GLONASS", "伽利略", "其他"});
    m_lngSpin = new QDoubleSpinBox();
    m_lngSpin->setRange(-180, 180);
    m_lngSpin->setDecimals(6);
    m_lngSpin->setValue(116.4);
    m_latSpin = new QDoubleSpinBox();
    m_latSpin->setRange(-90, 90);
    m_latSpin->setDecimals(6);
    m_latSpin->setValue(39.9);
    m_altSpin = new QDoubleSpinBox();
    m_altSpin->setRange(0, 1e7);
    m_altSpin->setDecimals(0);
    m_altSpin->setValue(500000);
    m_altSpin->setSuffix(" m");

    fLoc->addRow("定位有效:", m_locValidCombo);
    fLoc->addRow("定位方式:", m_locTypeCombo);
    fLoc->addRow("经度 (°):", m_lngSpin);
    fLoc->addRow("纬度 (°):", m_latSpin);
    fLoc->addRow("高度:", m_altSpin);
    root->addWidget(grpLoc);

    // ═══════════════════════════════════════════════
    //  波束参数
    // ═══════════════════════════════════════════════
    QGroupBox *grpBeam = new QGroupBox("波束参数");
    auto *fBeam = new QFormLayout(grpBeam);
    fBeam->setSpacing(5);

    m_beamCheck = new QCheckBox("开启波束");
    m_azimuthSpin = new QDoubleSpinBox();
    m_azimuthSpin->setRange(0, 360);
    m_azimuthSpin->setDecimals(1);
    m_azimuthSpin->setValue(0);
    m_azimuthSpin->setSuffix(" °");
    m_elevationSpin = new QDoubleSpinBox();
    m_elevationSpin->setRange(-90, 90);
    m_elevationSpin->setDecimals(1);
    m_elevationSpin->setValue(0);
    m_elevationSpin->setSuffix(" °");
    m_hbwSpin = new QDoubleSpinBox();
    m_hbwSpin->setRange(0, 180);
    m_hbwSpin->setDecimals(1);
    m_hbwSpin->setValue(10);
    m_hbwSpin->setSuffix(" °");
    m_vbwSpin = new QDoubleSpinBox();
    m_vbwSpin->setRange(0, 180);
    m_vbwSpin->setDecimals(1);
    m_vbwSpin->setValue(10);
    m_vbwSpin->setSuffix(" °");
    m_rangeSpin = new QDoubleSpinBox();
    m_rangeSpin->setRange(0, 1e6);
    m_rangeSpin->setDecimals(1);
    m_rangeSpin->setValue(100);
    m_rangeSpin->setSuffix(" km");
    m_nearRangeSpin = new QDoubleSpinBox();
    m_nearRangeSpin->setRange(0, 1e6);
    m_nearRangeSpin->setDecimals(1);
    m_nearRangeSpin->setValue(0);
    m_nearRangeSpin->setSuffix(" km");
    m_scanCheck = new QCheckBox("开启扫描");
    m_scanStartSpin = new QDoubleSpinBox();
    m_scanStartSpin->setRange(-180, 180);
    m_scanStartSpin->setDecimals(1);
    m_scanStartSpin->setValue(-30);
    m_scanStartSpin->setSuffix(" °");
    m_scanEndSpin = new QDoubleSpinBox();
    m_scanEndSpin->setRange(-180, 180);
    m_scanEndSpin->setDecimals(1);
    m_scanEndSpin->setValue(30);
    m_scanEndSpin->setSuffix(" °");
    m_scanSpeedSpin = new QDoubleSpinBox();
    m_scanSpeedSpin->setRange(0, 3600);
    m_scanSpeedSpin->setDecimals(1);
    m_scanSpeedSpin->setValue(10);
    m_scanSpeedSpin->setSuffix(" °/s");

    fBeam->addRow(m_beamCheck);
    fBeam->addRow("方位角:", m_azimuthSpin);
    fBeam->addRow("俯仰角:", m_elevationSpin);
    fBeam->addRow("水平波宽:", m_hbwSpin);
    fBeam->addRow("垂直波宽:", m_vbwSpin);
    fBeam->addRow("作用距离:", m_rangeSpin);
    fBeam->addRow("近距:", m_nearRangeSpin);
    fBeam->addRow(m_scanCheck);
    fBeam->addRow("扫描起始:", m_scanStartSpin);
    fBeam->addRow("扫描结束:", m_scanEndSpin);
    fBeam->addRow("扫描速度:", m_scanSpeedSpin);
    root->addWidget(grpBeam);

    // ═══════════════════════════════════════════════
    //  辐射源测量
    // ═══════════════════════════════════════════════
    QGroupBox *grpRad = new QGroupBox("辐射源测量");
    auto *fRad = new QFormLayout(grpRad);
    fRad->setSpacing(5);

    m_azErrSpin = new QDoubleSpinBox();
    m_azErrSpin->setRange(0, 360);
    m_azErrSpin->setDecimals(2);
    m_azErrSpin->setValue(0.5);
    m_azErrSpin->setSuffix(" °");
    m_elErrSpin = new QDoubleSpinBox();
    m_elErrSpin->setRange(0, 180);
    m_elErrSpin->setDecimals(2);
    m_elErrSpin->setValue(0.3);
    m_elErrSpin->setSuffix(" °");
    m_ampErrSpin = new QDoubleSpinBox();
    m_ampErrSpin->setRange(0, 100);
    m_ampErrSpin->setDecimals(2);
    m_ampErrSpin->setValue(1.5);
    m_ampErrSpin->setSuffix(" dB");
    m_rfErrSpin = new QDoubleSpinBox();
    m_rfErrSpin->setRange(0, 1e6);
    m_rfErrSpin->setDecimals(2);
    m_rfErrSpin->setValue(5.0);
    m_rfErrSpin->setSuffix(" MHz");
    m_priErrSpin = new QDoubleSpinBox();
    m_priErrSpin->setRange(0, 1e6);
    m_priErrSpin->setDecimals(1);
    m_priErrSpin->setValue(100);
    m_priErrSpin->setSuffix(" ns");
    m_pwErrSpin = new QDoubleSpinBox();
    m_pwErrSpin->setRange(0, 1e6);
    m_pwErrSpin->setDecimals(1);
    m_pwErrSpin->setValue(50);
    m_pwErrSpin->setSuffix(" ns");
    m_confSpin = new QDoubleSpinBox();
    m_confSpin->setRange(0, 100);
    m_confSpin->setDecimals(1);
    m_confSpin->setValue(80);
    m_batchSpin = new QSpinBox();
    m_batchSpin->setRange(0, 9999);
    m_batchSpin->setValue(1);

    fRad->addRow("方位角误差:", m_azErrSpin);
    fRad->addRow("俯仰角误差:", m_elErrSpin);
    fRad->addRow("幅度误差:", m_ampErrSpin);
    fRad->addRow("射频误差:", m_rfErrSpin);
    fRad->addRow("重频误差:", m_priErrSpin);
    fRad->addRow("脉宽误差:", m_pwErrSpin);
    fRad->addRow("置信度:", m_confSpin);
    fRad->addRow("批号:", m_batchSpin);
    root->addWidget(grpRad);

    // ═══════════════════════════════════════════════
    //  按钮
    // ═══════════════════════════════════════════════
    auto *btnLay = new QHBoxLayout();
    btnLay->setContentsMargins(0, 4, 0, 0);
    auto *btnOk = new QPushButton("确认添加");
    btnOk->setObjectName("btnOk");
    auto *btnCancel = new QPushButton("取消");
    btnCancel->setObjectName("btnCancel");
    btnLay->addStretch();
    btnLay->addWidget(btnCancel);
    btnLay->addWidget(btnOk);
    root->addLayout(btnLay);

    scroll->setWidget(rootW);
    mainLay->addWidget(scroll);

    connect(btnOk, &QPushButton::clicked, this, &AddDeviceDialog::accepted);
    connect(btnCancel, &QPushButton::clicked, this, &AddDeviceDialog::rejected);

    // ── 支持拖拽移动（无边框窗口） ──
    titleBar->installEventFilter(this);
}

// ═══════════════════════════════════════════════
//  无边框窗口拖拽移动
// ═══════════════════════════════════════════════
bool AddDeviceDialog::eventFilter(QObject *obj, QEvent *ev)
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
    return QWidget::eventFilter(obj, ev);
}

QJsonObject AddDeviceDialog::deviceData() const
{
    QJsonObject t;

    // ── 基本信息 ──
    t["id"] = m_idSpin->value();
    t["name"] = m_nameEdit->text();
    t["type"] = m_typeEdit->text();
    t["country"] = m_countryEdit->text();
    t["jm"] = m_jmCombo->currentIndex();          // 0=民用 1=军用
    int devType = m_devTypeCombo->currentIndex(); // 0=飞机 1=舰船 2=卫星
    t["deviceType"] = devType;
    t["typeIdx"] = devType;

    // ── 位置 ──
    t["locValid"] = m_locValidCombo->currentIndex(); // 0=无效 1=有效
    t["locType"] = m_locTypeCombo->currentIndex();
    t["lng"] = m_lngSpin->value(); // 度
    t["lat"] = m_latSpin->value();
    t["alt"] = m_altSpin->value() / 1000.0; // m → km

    // ── 波束 ──
    t["BeamFlag"] = m_beamCheck->isChecked() ? 1 : 0;
    t["azimuth"] = m_azimuthSpin->value();
    t["elevation"] = m_elevationSpin->value();
    t["horizontalBeamWidth"] = m_hbwSpin->value();
    t["verticalBeamWidth"] = m_vbwSpin->value();
    t["range"] = m_rangeSpin->value() * 1000.0; // km → m
    t["nearRange"] = m_nearRangeSpin->value() * 1000.0;
    t["enableScan"] = m_scanCheck->isChecked() ? 1 : 0;
    t["scanStart"] = m_scanStartSpin->value();
    t["scanEnd"] = m_scanEndSpin->value();
    t["scanSpeed"] = m_scanSpeedSpin->value();

    // ── 辐射源（一条记录） ──
    QJsonObject rad;
    rad["idx"] = 0;
    rad["locValid"] = m_locValidCombo->currentIndex();
    rad["locType"] = m_locTypeCombo->currentIndex();
    rad["lng"] = m_lngSpin->value();
    rad["lat"] = m_latSpin->value();
    rad["alt"] = m_altSpin->value() / 1000.0;
    rad["azimuthErr"] = m_azErrSpin->value();
    rad["elevationErr"] = m_elErrSpin->value();
    rad["amplitudeErr"] = m_ampErrSpin->value();
    rad["rfErr"] = m_rfErrSpin->value();
    rad["priErr"] = m_priErrSpin->value();
    rad["pulseWidthErr"] = m_pwErrSpin->value();
    rad["confidence"] = m_confSpin->value();
    rad["batchNumber"] = m_batchSpin->value();

    QJsonArray rads;
    rads.append(rad);
    t["radiations"] = rads;
    t["radCount"] = 1;

    return t;
}
