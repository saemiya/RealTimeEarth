#include "TaskPanel.h"
#include <QVBoxLayout>

TaskPanel::TaskPanel(QWidget *parent) : QWidget(parent) { setupUi(); }

void TaskPanel::setupUi()
{
    setStyleSheet("background:#1e1e2a;");
    setFixedWidth(52);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 10, 6, 10);
    root->setSpacing(8);

    QString btnBase = "QPushButton{font-size:20px;padding:6px;border-radius:6px;"
                      "border:1px solid #3a3a4a;background:#252535;}"
                      "QPushButton:hover{background:#333345;}";

    m_btnAdd = new QPushButton("➕");
    m_btnAdd->setToolTip("添加设备");
    m_btnAdd->setStyleSheet(btnBase + "QPushButton:hover{border-color:#81c784;}");
    m_btnAdd->setFixedSize(40, 36);
    root->addWidget(m_btnAdd);

    m_btnMgr = new QPushButton("📋");
    m_btnMgr->setToolTip("设备管理");
    m_btnMgr->setStyleSheet(btnBase + "QPushButton:hover{border-color:#64b5f6;}");
    m_btnMgr->setFixedSize(40, 36);
    root->addWidget(m_btnMgr);

    m_btnClear = new QPushButton("🗑");
    m_btnClear->setToolTip("清除全部");
    m_btnClear->setStyleSheet(btnBase + "QPushButton:hover{border-color:#ffa726;}");
    m_btnClear->setFixedSize(40, 36);
    root->addWidget(m_btnClear);

    // 录制按钮（开始/停止）
    m_btnRecord = new QPushButton("⏺");
    m_btnRecord->setToolTip("开始录制");
    m_btnRecord->setStyleSheet(btnBase + "QPushButton:hover{border-color:#ef5350;}");
    m_btnRecord->setFixedSize(40, 36);
    root->addWidget(m_btnRecord);

    // 回放按钮
    m_btnReplay = new QPushButton("📼");
    m_btnReplay->setToolTip("数据回放");
    m_btnReplay->setStyleSheet(btnBase + "QPushButton:hover{border-color:#ba68c8;}");
    m_btnReplay->setFixedSize(40, 36);
    root->addWidget(m_btnReplay);

    root->addStretch();

    connect(m_btnAdd, &QPushButton::clicked, this, &TaskPanel::addDeviceClicked);
    connect(m_btnMgr, &QPushButton::clicked, this, &TaskPanel::manageDevicesClicked);
    connect(m_btnClear, &QPushButton::clicked, this, &TaskPanel::clearAllClicked);

    // 录制按钮：切换开始/停止
    connect(m_btnRecord, &QPushButton::clicked, this, [this, btnBase](bool /*checked*/)
            {
        m_recording = !m_recording;
        if (m_recording) {
            m_btnRecord->setText("⏹");
            m_btnRecord->setToolTip("停止录制");
            m_btnRecord->setStyleSheet(
                "QPushButton{font-size:20px;padding:6px;border-radius:6px;"
                "border:2px solid #ef5350;background:#4a2020;color:#ef5350;}"
                "QPushButton:hover{background:#5a2828;}");
                emit recordToggled(true);
        } else {
            m_btnRecord->setText("⏺");
            m_btnRecord->setToolTip("开始录制");
            // 使用捕获的 baseStyle
            m_btnRecord->setStyleSheet(btnBase + "QPushButton:hover{border-color:#ef5350;}");
                emit recordToggled(false);
        } });

    connect(m_btnReplay, &QPushButton::clicked, this, &TaskPanel::replayClicked);
}
