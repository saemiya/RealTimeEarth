#include "DataReceivePage.h"
#include "socketmanager.h"
#include "udprawfilewriter.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>

DataReceivePage::DataReceivePage(QWidget *parent)
    : QWidget(parent)
{
    setupUi();

    auto *sm = SocketManager::instance();
    sm->setUdpOutputDir(fileRsvDir());

    // ── 连接 SocketManager 信号 ──
    connect(sm, &SocketManager::sigUdpData,
            this, &DataReceivePage::onUdpData);
    connect(sm, &SocketManager::sigTcpServerData,
            this, &DataReceivePage::onTcpServerData);
    connect(sm, &SocketManager::sigTcpClientData,
            this, &DataReceivePage::onTcpClientData);

    // ── 连接 UdpRawFileWriter 文件写入完成信号 ──
    auto *writer = sm->udpRawFileWriter();
    if (writer)
    {
        connect(writer, &UdpRawFileWriter::sigUdpSavedFile,
                this, [this](const QString &path)
                { appendLog(QString::fromUtf8(u8"[文件写入完成] %1").arg(QDir::toNativeSeparators(path))); });
        connect(writer, &UdpRawFileWriter::sigUdpStatus,
                this, [this](const QString &sessionKey, const QString &text)
                { appendLog(QStringLiteral("[状态] %1: %2").arg(sessionKey, text)); });
        connect(writer, &UdpRawFileWriter::sigUdpProgress,
                this, [this](const QString &sessionKey, int percent, bool writing)
                {
            if (writing && percent == 100)
                appendLog(QStringLiteral("[进度] %1: 写入完成 100%%").arg(sessionKey)); });
    }

    appendLog(QString::fromUtf8(u8"数据接收模块已初始化，存储目录: %1").arg(fileRsvDir()));
}

DataReceivePage::~DataReceivePage() {}

QString DataReceivePage::fileRsvDir() const
{
    QString dir = QCoreApplication::applicationDirPath() + QStringLiteral("/FileRsv");
    QDir().mkpath(dir);
    return QDir::toNativeSeparators(dir);
}

void DataReceivePage::setupUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // ════════════════════════════════════════
    //  标题
    // ════════════════════════════════════════
    auto *title = new QLabel(QString::fromUtf8(u8"数据接收管理"));
    title->setStyleSheet("color:#f1f5f9;font-size:18px;font-weight:bold;font-family:Microsoft YaHei;");
    root->addWidget(title);

    // ════════════════════════════════════════
    //  控制区（UDP / TCP Server / TCP Client）
    // ════════════════════════════════════════
    auto *ctrlGroup = new QGroupBox(QString::fromUtf8(u8"网络端口控制"));
    ctrlGroup->setStyleSheet(
        "QGroupBox{color:#94a3b8;font-size:13px;font-family:Microsoft YaHei;"
        "border:1px solid #1e293b;border-radius:6px;margin-top:12px;padding-top:16px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:12px;padding:0 4px;}");
    auto *ctrlLay = new QVBoxLayout(ctrlGroup);
    ctrlLay->setSpacing(8);

    // ── UDP ──
    {
        auto *row = new QHBoxLayout();
        auto *lbl = new QLabel(QString::fromUtf8(u8"UDP 端口:"));
        lbl->setStyleSheet("color:#c8d6e5;font-size:13px;font-family:Microsoft YaHei;");
        lbl->setFixedWidth(110);
        row->addWidget(lbl);

        m_udpPortEdit = new QLineEdit("12345");
        m_udpPortEdit->setFixedWidth(100);
        m_udpPortEdit->setStyleSheet(
            "QLineEdit{background:#1e293b;color:#e2e8f0;border:1px solid #334155;"
            "border-radius:4px;padding:4px 8px;font-size:13px;font-family:Consolas;}");
        row->addWidget(m_udpPortEdit);

        m_udpToggleBtn = new QPushButton(QString::fromUtf8(u8"启动"));
        m_udpToggleBtn->setFixedWidth(70);
        m_udpToggleBtn->setCursor(Qt::PointingHandCursor);
        m_udpToggleBtn->setStyleSheet(
            "QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;"
            "border-radius:4px;padding:4px 8px;font-size:12px;font-family:Microsoft YaHei;}"
            "QPushButton:hover{background:#2563eb;color:#fff;}");
        connect(m_udpToggleBtn, &QPushButton::clicked, this, &DataReceivePage::toggleUdp);
        row->addWidget(m_udpToggleBtn);

        m_udpStatus = new QLabel(QString::fromUtf8(u8"● 已停止"));
        m_udpStatus->setFixedWidth(80);
        m_udpStatus->setStyleSheet("color:#ef4444;font-size:12px;font-family:Microsoft YaHei;");
        row->addWidget(m_udpStatus);
        row->addStretch();
        ctrlLay->addLayout(row);
    }

    // ── TCP Server ──
    {
        auto *row = new QHBoxLayout();
        auto *lbl = new QLabel(QString::fromUtf8(u8"TCP Server 端口:"));
        lbl->setStyleSheet("color:#c8d6e5;font-size:13px;font-family:Microsoft YaHei;");
        lbl->setFixedWidth(110);
        row->addWidget(lbl);

        m_tcpServerPortEdit = new QLineEdit("12346");
        m_tcpServerPortEdit->setFixedWidth(100);
        m_tcpServerPortEdit->setStyleSheet(
            "QLineEdit{background:#1e293b;color:#e2e8f0;border:1px solid #334155;"
            "border-radius:4px;padding:4px 8px;font-size:13px;font-family:Consolas;}");
        row->addWidget(m_tcpServerPortEdit);

        m_tcpServerToggleBtn = new QPushButton(QString::fromUtf8(u8"启动"));
        m_tcpServerToggleBtn->setFixedWidth(70);
        m_tcpServerToggleBtn->setCursor(Qt::PointingHandCursor);
        m_tcpServerToggleBtn->setStyleSheet(
            "QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;"
            "border-radius:4px;padding:4px 8px;font-size:12px;font-family:Microsoft YaHei;}"
            "QPushButton:hover{background:#2563eb;color:#fff;}");
        connect(m_tcpServerToggleBtn, &QPushButton::clicked, this, &DataReceivePage::toggleTcpServer);
        row->addWidget(m_tcpServerToggleBtn);

        m_tcpServerStatus = new QLabel(QString::fromUtf8(u8"● 已停止"));
        m_tcpServerStatus->setFixedWidth(80);
        m_tcpServerStatus->setStyleSheet("color:#ef4444;font-size:12px;font-family:Microsoft YaHei;");
        row->addWidget(m_tcpServerStatus);
        row->addStretch();
        ctrlLay->addLayout(row);
    }

    // ── TCP Client ──
    {
        auto *row = new QHBoxLayout();
        auto *lblIp = new QLabel(QString::fromUtf8(u8"TCP Client:"));
        lblIp->setStyleSheet("color:#c8d6e5;font-size:13px;font-family:Microsoft YaHei;");
        lblIp->setFixedWidth(110);
        row->addWidget(lblIp);

        m_tcpClientIpEdit = new QLineEdit("127.0.0.1");
        m_tcpClientIpEdit->setFixedWidth(110);
        m_tcpClientIpEdit->setStyleSheet(
            "QLineEdit{background:#1e293b;color:#e2e8f0;border:1px solid #334155;"
            "border-radius:4px;padding:4px 8px;font-size:13px;font-family:Consolas;}");
        row->addWidget(m_tcpClientIpEdit);

        auto *lblPort = new QLabel(QString::fromUtf8(u8":"));
        lblPort->setStyleSheet("color:#94a3b8;font-size:12px;font-family:Microsoft YaHei;");
        lblPort->setFixedWidth(12);
        row->addWidget(lblPort);

        m_tcpClientPortEdit = new QLineEdit("12346");
        m_tcpClientPortEdit->setFixedWidth(80);
        m_tcpClientPortEdit->setStyleSheet(
            "QLineEdit{background:#1e293b;color:#e2e8f0;border:1px solid #334155;"
            "border-radius:4px;padding:4px 8px;font-size:13px;font-family:Consolas;}");
        row->addWidget(m_tcpClientPortEdit);

        m_tcpClientToggleBtn = new QPushButton(QString::fromUtf8(u8"启动"));
        m_tcpClientToggleBtn->setFixedWidth(70);
        m_tcpClientToggleBtn->setCursor(Qt::PointingHandCursor);
        m_tcpClientToggleBtn->setStyleSheet(
            "QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;"
            "border-radius:4px;padding:4px 8px;font-size:12px;font-family:Microsoft YaHei;}"
            "QPushButton:hover{background:#2563eb;color:#fff;}");
        connect(m_tcpClientToggleBtn, &QPushButton::clicked, this, &DataReceivePage::toggleTcpClient);
        row->addWidget(m_tcpClientToggleBtn);

        m_tcpClientStatus = new QLabel(QString::fromUtf8(u8"● 已停止"));
        m_tcpClientStatus->setFixedWidth(80);
        m_tcpClientStatus->setStyleSheet("color:#ef4444;font-size:12px;font-family:Microsoft YaHei;");
        row->addWidget(m_tcpClientStatus);
        row->addStretch();
        ctrlLay->addLayout(row);
    }

    root->addWidget(ctrlGroup);

    // ════════════════════════════════════════
    //  日志区
    // ════════════════════════════════════════
    auto *logGroup = new QGroupBox(QString::fromUtf8(u8"存写日志"));
    logGroup->setStyleSheet(
        "QGroupBox{color:#94a3b8;font-size:13px;font-family:Microsoft YaHei;"
        "border:1px solid #1e293b;border-radius:6px;margin-top:12px;padding-top:16px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:12px;padding:0 4px;}");
    auto *logLay = new QVBoxLayout(logGroup);

    m_logView = new QTextEdit();
    m_logView->setReadOnly(true);
    m_logView->setStyleSheet(
        "QTextEdit{background:#0f172a;color:#a0aec0;border:1px solid #1e293b;"
        "border-radius:4px;font-size:13px;font-family:Consolas,Microsoft YaHei;"
        "padding:8px;}");
    logLay->addWidget(m_logView);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto *btnClear = new QPushButton(QString::fromUtf8(u8"清空日志"));
    btnClear->setFixedWidth(80);
    btnClear->setCursor(Qt::PointingHandCursor);
    btnClear->setStyleSheet(
        "QPushButton{background:transparent;color:#64748b;border:1px solid #334155;"
        "border-radius:4px;padding:4px 12px;font-size:12px;font-family:Microsoft YaHei;}"
        "QPushButton:hover{color:#94a3b8;border-color:#64748b;}");
    connect(btnClear, &QPushButton::clicked, this, [this]()
            { m_logView->clear(); });
    btnRow->addWidget(btnClear);
    logLay->addLayout(btnRow);

    root->addWidget(logGroup, 1);
}

// ════════════════════════════════════════
//  UDP 启停
// ════════════════════════════════════════
void DataReceivePage::toggleUdp()
{
    auto *sm = SocketManager::instance();
    quint16 port = static_cast<quint16>(m_udpPortEdit->text().toUShort());

    if (!m_udpRunning)
    {
        sm->setUdpOutputDir(fileRsvDir());
        bool ok = sm->startUdp(port);
        if (ok)
        {
            m_udpRunning = true;
            m_udpToggleBtn->setText(QString::fromUtf8(u8"停止"));
            m_udpToggleBtn->setStyleSheet(
                "QPushButton{background:#7f1d1d;color:#fca5a5;border:1px solid #ef4444;"
                "border-radius:4px;padding:4px 12px;font-size:12px;font-family:Microsoft YaHei;}"
                "QPushButton:hover{background:#dc2626;color:#fff;}");
            m_udpStatus->setText(QString::fromUtf8(u8"● 运行中"));
            m_udpStatus->setStyleSheet("color:#22c55e;font-size:12px;font-family:Microsoft YaHei;");
            appendLog(QString::fromUtf8(u8"[UDP] 端口 %1 已启动").arg(port));
        }
        else
        {
            appendLog(QString::fromUtf8(u8"[UDP] 端口 %1 启动失败").arg(port));
        }
    }
    else
    {
        sm->stopUdp(port);
        m_udpRunning = false;
        m_udpToggleBtn->setText(QString::fromUtf8(u8"启动"));
        m_udpToggleBtn->setStyleSheet(
            "QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;"
            "border-radius:4px;padding:4px 12px;font-size:12px;font-family:Microsoft YaHei;}"
            "QPushButton:hover{background:#2563eb;color:#fff;}");
        m_udpStatus->setText(QString::fromUtf8(u8"● 已停止"));
        m_udpStatus->setStyleSheet("color:#ef4444;font-size:12px;font-family:Microsoft YaHei;");
        appendLog(QString::fromUtf8(u8"[UDP] 端口 %1 已停止").arg(port));
    }
}

// ════════════════════════════════════════
//  TCP Server 启停
// ════════════════════════════════════════
void DataReceivePage::toggleTcpServer()
{
    auto *sm = SocketManager::instance();
    quint16 port = static_cast<quint16>(m_tcpServerPortEdit->text().toUShort());

    if (!m_tcpServerRunning)
    {
        bool ok = sm->startTcpServer(port);
        if (ok)
        {
            m_tcpServerRunning = true;
            m_tcpServerToggleBtn->setText(QString::fromUtf8(u8"停止"));
            m_tcpServerToggleBtn->setStyleSheet(
                "QPushButton{background:#7f1d1d;color:#fca5a5;border:1px solid #ef4444;"
                "border-radius:4px;padding:4px 12px;font-size:12px;font-family:Microsoft YaHei;}"
                "QPushButton:hover{background:#dc2626;color:#fff;}");
            m_tcpServerStatus->setText(QString::fromUtf8(u8"● 运行中"));
            m_tcpServerStatus->setStyleSheet("color:#22c55e;font-size:12px;font-family:Microsoft YaHei;");
            appendLog(QString::fromUtf8(u8"[TCP Server] 端口 %1 已启动").arg(port));
        }
        else
        {
            appendLog(QString::fromUtf8(u8"[TCP Server] 端口 %1 启动失败").arg(port));
        }
    }
    else
    {
        sm->stopTcpServer(port);
        m_tcpServerRunning = false;
        m_tcpServerToggleBtn->setText(QString::fromUtf8(u8"启动"));
        m_tcpServerToggleBtn->setStyleSheet(
            "QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;"
            "border-radius:4px;padding:4px 12px;font-size:12px;font-family:Microsoft YaHei;}"
            "QPushButton:hover{background:#2563eb;color:#fff;}");
        m_tcpServerStatus->setText(QString::fromUtf8(u8"● 已停止"));
        m_tcpServerStatus->setStyleSheet("color:#ef4444;font-size:12px;font-family:Microsoft YaHei;");
        appendLog(QString::fromUtf8(u8"[TCP Server] 端口 %1 已停止").arg(port));
    }
}

// ════════════════════════════════════════
//  TCP Client 启停
// ════════════════════════════════════════
void DataReceivePage::toggleTcpClient()
{
    auto *sm = SocketManager::instance();
    QString ip = m_tcpClientIpEdit->text().trimmed();
    quint16 port = static_cast<quint16>(m_tcpClientPortEdit->text().toUShort());

    if (!m_tcpClientRunning)
    {
        bool ok = sm->startTcpClient(ip, port);
        if (ok)
        {
            m_tcpClientRunning = true;
            m_tcpClientToggleBtn->setText(QString::fromUtf8(u8"停止"));
            m_tcpClientToggleBtn->setStyleSheet(
                "QPushButton{background:#7f1d1d;color:#fca5a5;border:1px solid #ef4444;"
                "border-radius:4px;padding:4px 12px;font-size:12px;font-family:Microsoft YaHei;}"
                "QPushButton:hover{background:#dc2626;color:#fff;}");
            m_tcpClientStatus->setText(QString::fromUtf8(u8"● 运行中"));
            m_tcpClientStatus->setStyleSheet("color:#22c55e;font-size:12px;font-family:Microsoft YaHei;");
            appendLog(QString::fromUtf8(u8"[TCP Client] %1:%2 已连接").arg(ip).arg(port));
        }
        else
        {
            appendLog(QString::fromUtf8(u8"[TCP Client] %1:%2 连接失败").arg(ip).arg(port));
        }
    }
    else
    {
        sm->stopTcpClient(ip, port);
        m_tcpClientRunning = false;
        m_tcpClientToggleBtn->setText(QString::fromUtf8(u8"启动"));
        m_tcpClientToggleBtn->setStyleSheet(
            "QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;"
            "border-radius:4px;padding:4px 12px;font-size:12px;font-family:Microsoft YaHei;}"
            "QPushButton:hover{background:#2563eb;color:#fff;}");
        m_tcpClientStatus->setText(QString::fromUtf8(u8"● 已停止"));
        m_tcpClientStatus->setStyleSheet("color:#ef4444;font-size:12px;font-family:Microsoft YaHei;");
        appendLog(QString::fromUtf8(u8"[TCP Client] %1:%2 已断开").arg(ip).arg(port));
    }
}

// ════════════════════════════════════════
//  SocketManager 数据回调
// ════════════════════════════════════════
void DataReceivePage::onUdpData(quint16 localPort, QString ip, quint16 port, QByteArray data)
{
    QString hex = data.left(64).toHex(' ');
    if (data.size() > 64)
        hex += QStringLiteral(" ... (%1 bytes)").arg(data.size());
    appendLog(QStringLiteral("[UDP %1] %2:%3 → %4")
                  .arg(localPort)
                  .arg(ip)
                  .arg(port)
                  .arg(hex));
}

void DataReceivePage::onTcpServerData(quint16 port, QByteArray data)
{
    QString hex = data.left(64).toHex(' ');
    if (data.size() > 64)
        hex += QStringLiteral(" ... (%1 bytes)").arg(data.size());
    appendLog(QStringLiteral("[TCP Server :%1] %2").arg(port).arg(hex));
}

void DataReceivePage::onTcpClientData(const QString &serverIp, quint16 serverPort, QByteArray data)
{
    QString hex = data.left(64).toHex(' ');
    if (data.size() > 64)
        hex += QStringLiteral(" ... (%1 bytes)").arg(data.size());
    appendLog(QStringLiteral("[TCP Client %1:%2] %3").arg(serverIp).arg(serverPort).arg(hex));
}

// ════════════════════════════════════════
//  工具
// ════════════════════════════════════════
void DataReceivePage::appendLog(const QString &msg)
{
    QString ts = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
    m_logView->append(QStringLiteral("[%1] %2").arg(ts, msg));
}
