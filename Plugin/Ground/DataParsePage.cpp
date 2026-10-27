#include "DataParsePage.h"
#include "LoadData.h"
#include "CesiumParseView.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDateEdit>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QWheelEvent>
#include <QScrollBar>
#include <QEasingCurve>
#include <QScrollArea>
#include <QSplitter>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QFileSystemWatcher>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <cstring>

// ══════════════════════════════════════════════
//  数据帧头常量（与 NetworkRecvFilePanel 一致）
// ══════════════════════════════════════════════
static constexpr quint64 FULLHEAD = 0x4155415541554155ULL;        // 全脉冲     "AUAUAUAU"
static constexpr quint64 TransDataHead = 0x494F494F494F494FULL;   // 数传       "IOIOIOIO"
static constexpr quint64 SpectrumHead = 0x4158415841584158ULL;    // 频谱       "AXAXAXAX"
static constexpr quint64 RADARFSYHead = 0x4156415641564156ULL;    // 辐射源     "AVAVAVAV"
static constexpr quint64 MIDHead = 0x4157415741574157ULL;         // 中频       "AWAWAWAW"
static constexpr quint64 INTERSTATUSHead = 0x4159415941594159ULL; // 内部状态   "AYAYAYAY"
static constexpr quint64 ASSISTIVEHead = 0x4F434F434F434F43ULL;   // 辅助数据   "OCOCOCOC"

static constexpr quint32 TotalHeadFrame = 0xEB905716;      // 统一报文包头（与 TotalHead2.header 一致）
static constexpr quint32 TotalTailFrame = 0x1657901B;      // 统一报文包尾
static constexpr quint64 DataTail = 0x8A8A8A8A8A8A8A8AULL; // 所有业务帧

namespace
{
    /// 单个统一大包 payload 内的业务帧头/中/尾标记
    struct PayloadPacketMarker
    {
        int head = -1; // 业务帧头偏移
        int mid = -1;  // 无帧头也无帧尾时的起始偏
        int tail = -1; // 业务帧尾偏移
    };
}

DataParsePage::DataParsePage(QWidget *parent)
    : QWidget(parent)
{
    m_networkMgr = new QNetworkAccessManager(this);
    setupUi();
    loadAllFiles();
    setupWatcher();
    refreshTable();
}

DataParsePage::~DataParsePage() {}

QString DataParsePage::fileRsvDir() const
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/FileRsv");
}

void DataParsePage::loadAllFiles()
{
    m_allFiles.clear();
    m_knownFiles.clear();
    QDir dir(fileRsvDir());
    if (!dir.exists())
        return;
    QFileInfoList list = dir.entryInfoList(QDir::Files, QDir::Time | QDir::Reversed);
    for (const QFileInfo &fi : list)
    {
        FileRecord rec;
        rec.fileName = fi.fileName();
        rec.receiveTime = fi.lastModified();
        rec.fileSize = fi.size();
        m_allFiles.append(rec);
        m_knownFiles.insert(fi.fileName());
    }
}

QVector<FileRecord> DataParsePage::filterFiles(const QVector<FileRecord> &allFiles) const
{
    QVector<FileRecord> result;
    QString nameFilter = m_searchName->text().trimmed();
    QDateTime startDt = m_dateStart->dateTime();
    QDateTime endDt = m_dateEnd->dateTime();
    endDt.setTime(QTime(23, 59, 59, 999));
    for (const auto &f : allFiles)
    {
        if (!nameFilter.isEmpty() && !f.fileName.contains(nameFilter, Qt::CaseInsensitive))
            continue;
        if (f.receiveTime < startDt || f.receiveTime > endDt)
            continue;
        result.append(f);
    }
    return result;
}

// ═════════════════════════════════════════════
//  UI 构建（可滚动：上屏=搜索+表+日志，下屏=Cesium地球）
// ═════════════════════════════════════════════
void DataParsePage::setupUi()
{
    // 外层滚动区域
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true); // 自动调整内容大小，产生滚动条
    m_scrollArea->setStyleSheet("QScrollArea{background:#0b1020;border:none;}");
    auto *outerLay = new QVBoxLayout(this);
    outerLay->setContentsMargins(0, 0, 0, 0);
    outerLay->addWidget(m_scrollArea);

    // 内容容器
    auto *content = new QWidget();
    auto *root = new QVBoxLayout(content);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(6);

    // ── 标题 ──
    auto *title = new QLabel(QString::fromUtf8(u8"数据解析"));
    title->setStyleSheet("color:#f1f5f9;font-size:18px;font-weight:bold;font-family:Microsoft YaHei;");
    root->addWidget(title);

    // ── 搜索栏 ──
    auto *searchRow = new QHBoxLayout();
    searchRow->setSpacing(8);
    auto *lblName = new QLabel(QString::fromUtf8(u8"文件名称:"));
    lblName->setStyleSheet("color:#c8d6e5;font-size:13px;font-family:Microsoft YaHei;");
    searchRow->addWidget(lblName);
    m_searchName = new QLineEdit();
    m_searchName->setPlaceholderText(QString::fromUtf8(u8"输入文件名关键字"));
    m_searchName->setFixedWidth(150);
    m_searchName->setStyleSheet("QLineEdit{background:#1e293b;color:#e2e8f0;border:1px solid #334155;border-radius:4px;padding:4px 8px;font-size:13px;}");
    searchRow->addWidget(m_searchName);

    auto *lblDate = new QLabel(QString::fromUtf8(u8"接收时间:"));
    lblDate->setStyleSheet("color:#c8d6e5;font-size:13px;font-family:Microsoft YaHei;");
    searchRow->addWidget(lblDate);
    m_dateStart = new QDateEdit(QDate::currentDate().addDays(-7));
    m_dateStart->setCalendarPopup(true);
    m_dateStart->setDisplayFormat("yyyy-MM-dd");
    m_dateStart->setFixedWidth(120);
    m_dateStart->setStyleSheet("QDateEdit{background:#1e293b;color:#e2e8f0;border:1px solid #334155;border-radius:4px;padding:4px 6px;font-size:13px;}QCalendarWidget{background:#1e293b;color:#e2e8f0;}");
    searchRow->addWidget(m_dateStart);
    auto *lblTo = new QLabel(QString("--"));
    lblTo->setStyleSheet("color:#64748b;");
    searchRow->addWidget(lblTo);
    m_dateEnd = new QDateEdit(QDate::currentDate());
    m_dateEnd->setCalendarPopup(true);
    m_dateEnd->setDisplayFormat("yyyy-MM-dd");
    m_dateEnd->setFixedWidth(120);
    m_dateEnd->setStyleSheet("QDateEdit{background:#1e293b;color:#e2e8f0;border:1px solid #334155;border-radius:4px;padding:4px 6px;font-size:13px;}");
    searchRow->addWidget(m_dateEnd);

    m_btnSearch = new QPushButton(QString::fromUtf8(u8"搜索"));
    m_btnSearch->setFixedWidth(55);
    m_btnSearch->setCursor(Qt::PointingHandCursor);
    m_btnSearch->setStyleSheet("QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;border-radius:4px;padding:4px 8px;font-size:13px;}QPushButton:hover{background:#2563eb;color:#fff;}");
    connect(m_btnSearch, &QPushButton::clicked, this, &DataParsePage::onSearch);
    searchRow->addWidget(m_btnSearch);
    m_btnReset = new QPushButton(QString::fromUtf8(u8"重置"));
    m_btnReset->setFixedWidth(55);
    m_btnReset->setCursor(Qt::PointingHandCursor);
    m_btnReset->setStyleSheet("QPushButton{background:transparent;color:#94a3b8;border:1px solid #334155;border-radius:4px;padding:4px 8px;font-size:13px;}QPushButton:hover{color:#e2e8f0;}");
    connect(m_btnReset, &QPushButton::clicked, this, &DataParsePage::onReset);
    searchRow->addWidget(m_btnReset);
    searchRow->addStretch();
    root->addLayout(searchRow);

    // ════════════════════════════════════════
    //  上屏：表格区 + 日志
    // ════════════════════════════════════════
    m_topPanel = new QSplitter(Qt::Vertical);

    // ── 表格区 ──
    auto *tableArea = new QWidget();
    auto *tableLay = new QVBoxLayout(tableArea);
    tableLay->setContentsMargins(0, 0, 0, 0);

    // 全选 + 解析按钮行
    auto *actionRow = new QHBoxLayout();
    m_selectAllCb = new QCheckBox(QString::fromUtf8(u8"全选"));
    m_selectAllCb->setStyleSheet("color:#94a3b8;font-size:12px;");
    connect(m_selectAllCb, &QCheckBox::toggled, this, &DataParsePage::onSelectAllToggled);
    actionRow->addWidget(m_selectAllCb);
    m_btnParse = new QPushButton(QString::fromUtf8(u8"解析选中"));
    m_btnParse->setFixedWidth(80);
    m_btnParse->setCursor(Qt::PointingHandCursor);
    m_btnParse->setStyleSheet("QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;border-radius:4px;padding:2px 8px;font-size:12px;}QPushButton:hover{background:#2563eb;color:#fff;}");
    connect(m_btnParse, &QPushButton::clicked, this, &DataParsePage::onBtnParseClicked);
    actionRow->addWidget(m_btnParse);
    actionRow->addStretch();
    tableLay->addLayout(actionRow);

    // 文件表格
    m_table = new QTableWidget(0, 4);
    m_table->setStyleSheet(
        "QTableWidget{background:#0f172a;color:#c8d6e5;border:1px solid #1e293b;gridline-color:#1e293b;font-size:13px;}"
        "QHeaderView::section{background:#1e293b;color:#94a3b8;border:none;padding:6px 8px;font-size:12px;font-weight:bold;}");
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setColumnWidth(0, 50); // 复选框列
    m_table->setColumnWidth(1, 50);
    m_table->setColumnWidth(2, 260);
    QFont font;
    font.setPointSize(14);
    m_table->setHorizontalHeaderLabels({QString(), QString::fromUtf8(u8"序号"), QString::fromUtf8(u8"文件名"), QString::fromUtf8(u8"接收时间")});
    m_table->setFont(font);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &DataParsePage::onTableDoubleClicked);

    // ── 统计面板（文件列表右侧，解析完成后动态填充） ──
    m_statsTable = new QTableWidget(0, 3);
    m_statsTable->setMinimumWidth(200);
    m_statsTable->setStyleSheet(
        "QTableWidget{background:#0f172a;color:#c8d6e5;border:1px solid #1e293b;gridline-color:#1e293b;font-size:12px;}"
        "QHeaderView::section{background:#1e293b;color:#94a3b8;border:none;padding:4px 6px;font-size:11px;font-weight:bold;}");
    m_statsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_statsTable->verticalHeader()->setVisible(false);
    m_statsTable->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_statsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_statsTable->setHorizontalHeaderLabels({QString::fromUtf8(u8"帧类型"), QString::fromUtf8(u8"数量"), QString()});
    m_statsTable->setFont(font);

    // 文件表格 + 统计面板 → 水平拆分器（各占 1/2）
    auto *tableStatsSplitter = new QSplitter(Qt::Horizontal);
    tableStatsSplitter->addWidget(m_table);
    tableStatsSplitter->addWidget(m_statsTable);
    tableStatsSplitter->setStretchFactor(0, 1);
    tableStatsSplitter->setStretchFactor(1, 1);
    tableLay->addWidget(tableStatsSplitter);

    // 双击触发解析

    // 分页
    auto *pageRow = new QHBoxLayout();
    pageRow->setSpacing(6);
    m_pageInfo = new QLabel();
    m_pageInfo->setStyleSheet("color:#94a3b8;font-size:12px;");
    pageRow->addWidget(m_pageInfo);
    pageRow->addStretch();
    m_btnPrev = new QPushButton("<");
    m_btnPrev->setFixedSize(28, 28);
    m_btnPrev->setCursor(Qt::PointingHandCursor);
    m_btnPrev->setStyleSheet("QPushButton{background:#1e293b;color:#94a3b8;border:1px solid #334155;border-radius:4px;}QPushButton:hover{color:#e2e8f0;}QPushButton:disabled{color:#475569;}");
    connect(m_btnPrev, &QPushButton::clicked, this, [this]()
            { goToPage(m_currentPage - 1); });
    pageRow->addWidget(m_btnPrev);
    m_pageNums = new QLabel();
    m_pageNums->setStyleSheet("color:#c8d6e5;font-size:12px;font-family:Consolas;");
    pageRow->addWidget(m_pageNums);
    m_btnNext = new QPushButton(">");
    m_btnNext->setFixedSize(28, 28);
    m_btnNext->setCursor(Qt::PointingHandCursor);
    m_btnNext->setStyleSheet("QPushButton{background:#1e293b;color:#94a3b8;border:1px solid #334155;border-radius:4px;}QPushButton:hover{color:#e2e8f0;}QPushButton:disabled{color:#475569;}");
    connect(m_btnNext, &QPushButton::clicked, this, [this]()
            { goToPage(m_currentPage + 1); });
    pageRow->addWidget(m_btnNext);
    auto *lblGo = new QLabel(QString::fromUtf8(u8"前往"));
    lblGo->setStyleSheet("color:#64748b;font-size:12px;");
    pageRow->addWidget(lblGo);
    m_goToPage = new QSpinBox();
    m_goToPage->setMinimum(1);
    m_goToPage->setFixedWidth(60);
    m_goToPage->setStyleSheet("QSpinBox{background:#1e293b;color:#e2e8f0;border:1px solid #334155;border-radius:4px;padding:2px 4px;font-size:12px;}");
    pageRow->addWidget(m_goToPage);
    auto *lblPage = new QLabel(QString::fromUtf8(u8"页"));
    lblPage->setStyleSheet("color:#64748b;font-size:12px;");
    pageRow->addWidget(lblPage);
    m_btnGo = new QPushButton(QString::fromUtf8(u8"跳转"));
    m_btnGo->setFixedWidth(50);
    m_btnGo->setCursor(Qt::PointingHandCursor);
    m_btnGo->setStyleSheet("QPushButton{background:#1e3a5f;color:#38bdf8;border:1px solid #38bdf8;border-radius:4px;padding:2px 8px;font-size:12px;}QPushButton:hover{background:#2563eb;color:#fff;}");
    connect(m_btnGo, &QPushButton::clicked, this, &DataParsePage::onGoToPage);
    pageRow->addWidget(m_btnGo);
    tableLay->addLayout(pageRow);
    m_topPanel->addWidget(tableArea);

    // ── 日志区 ──
    auto *logArea = new QWidget();
    auto *logLay = new QVBoxLayout(logArea);
    logLay->setContentsMargins(0, 4, 0, 0);
    auto *logTitle = new QLabel(QString::fromUtf8(u8"解析日志"));
    logTitle->setStyleSheet("color:#94a3b8;font-size:12px;font-weight:bold;font-family:Microsoft YaHei;");
    logLay->addWidget(logTitle);
    m_parseLog = new QTextEdit();
    m_parseLog->setReadOnly(true);
    m_parseLog->setStyleSheet("QTextEdit{background:#0f172a;color:#a0aec0;border:1px solid #1e293b;border-radius:4px;font-size:12px;font-family:Consolas,Microsoft YaHei;padding:6px;}");
    logLay->addWidget(m_parseLog);
    m_topPanel->addWidget(logArea);
    m_topPanel->setStretchFactor(0, 3);
    m_topPanel->setStretchFactor(1, 1);
    root->addWidget(m_topPanel);

    // ════════════════════════════════════════
    //  下屏：Cesium 地球
    // ════════════════════════════════════════
    m_cesiumView = CesiumParseView::instance();
    root->addWidget(m_cesiumView);

    m_scrollArea->setWidget(content);

    // 安装事件过滤器，拦截滚轮实现吸附滚动
    m_scrollArea->viewport()->installEventFilter(this);

    // 初始高度（resizeEvent 会在首次显示时修正为 viewport 高度）
    m_topPanel->setMinimumHeight(600);
    m_cesiumView->setMinimumHeight(800);
}

// ══════════════════════════════════════════════
//  表格刷新 & 基础事件
// ══════════════════════════════════════════════
void DataParsePage::refreshTable()
{
    m_updatingChecks = true;
    int total = m_filteredFiles.size();
    int totalPages = qMax(1, (total + m_pageSize - 1) / m_pageSize);
    if (m_currentPage > totalPages)
        m_currentPage = totalPages;
    if (m_currentPage < 1)
        m_currentPage = 1;
    int start = (m_currentPage - 1) * m_pageSize;
    int end = qMin(start + m_pageSize, total);

    m_table->setRowCount(0);
    m_table->setRowCount(end - start);
    for (int i = start; i < end; ++i)
    {
        int row = i - start, globalIdx = i;
        const auto &f = m_filteredFiles[i];
        auto *cb = new QCheckBox();
        cb->setStyleSheet("margin-left:10px;");
        cb->setChecked(m_checkedIndices.contains(globalIdx));
        connect(cb, &QCheckBox::toggled, this, [this, globalIdx](bool checked)
                {
            if (m_updatingChecks) return;
            if (checked) m_checkedIndices.insert(globalIdx);
            else { m_checkedIndices.remove(globalIdx); m_selectAllCb->blockSignals(true); m_selectAllCb->setChecked(false); m_selectAllCb->blockSignals(false); } });
        m_table->setCellWidget(row, 0, cb);
        auto *seq = new QTableWidgetItem(QString::number(i + 1));
        seq->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(row, 1, seq);
        auto *name = new QTableWidgetItem(f.fileName);
        m_table->setItem(row, 2, name);
        auto *time = new QTableWidgetItem(f.receiveTime.toString("yyyy-MM-dd hh:mm:ss"));
        time->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(row, 3, time);
    }
    m_pageInfo->setText(QString::fromUtf8(u8"共 %1 条  %2条/页").arg(total).arg(m_pageSize));
    int maxShow = 7, half = maxShow / 2;
    int pStart = qMax(1, m_currentPage - half), pEnd = qMin(totalPages, pStart + maxShow - 1);
    if (pEnd - pStart < maxShow - 1)
        pStart = qMax(1, pEnd - maxShow + 1);
    QString nums;
    for (int p = pStart; p <= pEnd; ++p)
        nums += (p == m_currentPage) ? QStringLiteral(" <b style='color:#38bdf8;'>%1</b> ").arg(p) : QStringLiteral(" %1 ").arg(p);
    m_pageNums->setText(nums);
    m_btnPrev->setEnabled(m_currentPage > 1);
    m_btnNext->setEnabled(m_currentPage < totalPages);
    m_goToPage->setMaximum(totalPages);
    m_goToPage->setValue(m_currentPage);
    m_updatingChecks = false;
}

void DataParsePage::onSearch()
{
    m_filteredFiles = filterFiles(m_allFiles);
    m_currentPage = 1;
    m_checkedIndices.clear();
    m_selectAllCb->setChecked(false);
    refreshTable();
}
void DataParsePage::onReset()
{
    m_searchName->clear();
    m_dateStart->setDate(QDate::currentDate().addDays(-7));
    m_dateEnd->setDate(QDate::currentDate());
    m_filteredFiles = m_allFiles;
    m_currentPage = 1;
    m_checkedIndices.clear();
    m_selectAllCb->setChecked(false);
    refreshTable();
}
void DataParsePage::onSelectAllToggled(bool checked)
{
    m_checkedIndices.clear();
    if (checked)
        for (int i = 0; i < m_filteredFiles.size(); ++i)
            m_checkedIndices.insert(i);
    refreshTable();
}
void DataParsePage::onCellCheckChanged(int, int) {}
void DataParsePage::goToPage(int page)
{
    int tp = qMax(1, (m_filteredFiles.size() + m_pageSize - 1) / m_pageSize);
    if (page >= 1 && page <= tp)
    {
        m_currentPage = page;
        refreshTable();
    }
}
void DataParsePage::onGoToPage() { goToPage(m_goToPage->value()); }

/// 双击表格行 → 解析该文件
void DataParsePage::onTableDoubleClicked(int row, int)
{
    int globalIdx = (m_currentPage - 1) * m_pageSize + row;
    if (globalIdx < 0 || globalIdx >= m_filteredFiles.size())
        return;
    QString path = fileRsvDir() + "/" + m_filteredFiles[globalIdx].fileName;
    parseFile(path);
}

/// 解析按钮 → 解析所有勾选文件
void DataParsePage::onBtnParseClicked()
{
    for (int idx : m_checkedIndices)
    {
        if (idx < 0 || idx >= m_filteredFiles.size())
            continue;
        parseFile(fileRsvDir() + "/" + m_filteredFiles[idx].fileName);
    }
}

// ══════════════════════════════════════════════════════════
//  解析链入
//  读取文件 → 判断解析模式 → 剥离统一包 → 拼接payload → 业务帧解析
// ══════════════════════════════════════════════════════════
void DataParsePage::parseFile(const QString &absolutePath)
{
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly))
    {
        appendParseLog(QString::fromUtf8(u8"[错误] 无法打开: %1").arg(absolutePath));
        return;
    }
    QByteArray data = file.readAll();
    file.close();
    if (data.isEmpty())
    {
        appendParseLog(QString::fromUtf8(u8"[警告] 文件为空: %1").arg(absolutePath));
        return;
    }
    QString fileName = QFileInfo(absolutePath).fileName();
    appendParseLog(QString::fromUtf8(u8"══════ 开始解析: %1 (%2 bytes) ══════").arg(fileName).arg(data.size()));

    // 重置统计
    resetStats();
    // 默认使用统一大包模式（TotalHead2 → payload 拼接 → 业务帧解析）
    parseAndDispatchNewFrames(absolutePath, data);

    // 刷新统计面板
    refreshStats();
    appendParseLog(QString::fromUtf8(u8"══════ 解析完成 ══════"));
}

// ══════════════════════════════════════════════════════════
//  第一阶段：校验并剥离单个统一大包 TotalHead2
//  返回 payload[784]、包大小、业务类
// ══════════════════════════════════════════════════════════
bool DataParsePage::parseNewDataFrame(const QByteArray &buffer, int &offset,
                                      QByteArray &payload, int &packetSize, int &packetType)
{
    payload.clear();
    packetSize = 0;
    packetType = -1;
    if (offset < 0 || buffer.size() - offset < int(sizeof(TotalHead2)))
        return false;

    const char *base = buffer.constData() + offset;
    // 校验包头 0xEB905716
    quint32 hdr = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(base + offsetof(TotalHead2, header)));
    if (hdr != TotalHeadFrame)
        return false;
    // 校验包尾 0x1657901B
    quint32 tailVal = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(base + offsetof(TotalHead2, tail)));
    if (tailVal != TotalTailFrame)
        return false;

    // 提取中间 784 字节有效载荷
    payload = QByteArray(base + offsetof(TotalHead2, data), int(sizeof(TotalHead2::data)));
    packetSize = int(sizeof(TotalHead2));
    packetType = static_cast<int>(*(base + offsetof(TotalHead2, type)));
    offset += packetSize;
    return true;
}

// ══════════════════════════════════════════════════════════
//  第二阶段：拼接 payload 后逐帧解析业务数据
//  流程
//    1. 遍历原始 buffer，逐包剥离 TotalHead2 → 得到 data[784]
//    2. 将所有有效 payload 拼接为 payloadBuffer
//    3. 在 payloadBuffer 上按业务帧头逐帧解析，计算丢包率
// ══════════════════════════════════════════════════════════
void DataParsePage::parseAndDispatchNewFrames(const QString &absolutePath, const QByteArray &data)
{
    QByteArray payloadBuffer; // 拼接后的业务大缓冲区
    int totalPackets = 0;     // 有效统一包总数
    int droppedPackets = 0;   // 外层丢弃包数
    int lostPackets = 0;      // 业务层估算丢失包
    int errorFrames = 0;      // 数据错误帧数
    int totalFrames = 0;      // 成功解析的业务帧
    int offset = 0;

    // ── 判断给定 8 字节是否为已知业务帧头 ──
    auto isBizHead = [](quint64 v) -> bool
    {
        return v == FULLHEAD || v == TransDataHead || v == SpectrumHead || v == RADARFSYHead || v == MIDHead || v == INTERSTATUSHead || v == ASSISTIVEHead;
    };

    // ── 根据帧头类型估算完整帧大小 ──
    auto estimateFrameSize = [](const QByteArray &buf, int pos, int &fs, int &type) -> bool
    {
        fs = 0;
        type = -1;
        if (buf.size() - pos < 12)
            return false;
        quint64 h = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + pos));
        if (h == FULLHEAD)
        {
            quint32 vl = qFromBigEndian<quint32>(buf.constData() + pos + 8);
            fs = 12 + int(vl);
            type = 0;
            return true;
        }
        if (h == TransDataHead)
        {
            quint16 vl = qFromBigEndian<quint16>(buf.constData() + pos + 8);
            fs = 22 + int(vl);
            type = 1;
            return true;
        }
        if (h == SpectrumHead)
        {
            quint16 vl = qFromBigEndian<quint16>(buf.constData() + pos + 8);
            fs = 10 + int(vl);
            type = 2;
            return true;
        }
        if (h == RADARFSYHead)
        {
            quint32 vl = qFromBigEndian<quint32>(buf.constData() + pos + 8);
            fs = 8 + 4 + int(vl); // vl 已含帧尾 8 字节
            type = 3;
            return true;
        }
        if (h == MIDHead)
        {
            quint16 vl = qFromBigEndian<quint16>(buf.constData() + pos + 8);
            fs = 10 + int(vl);
            type = 4;
            return true;
        }
        if (h == INTERSTATUSHead)
        {
            quint16 vl = qFromBigEndian<quint16>(buf.constData() + pos + 8);
            fs = 10 + int(vl);
            type = 5;
            return true;
        }
        if (h == ASSISTIVEHead)
        {
            quint16 vl = qFromBigEndian<quint16>(buf.constData() + pos + 8);
            fs = 10 + int(vl);
            type = 6;
            return true;
        }
        return false;
    };

    // ═══ 阶段 A：剥离统一大包，拼接 payload ═══
    while (data.size() - offset >= int(sizeof(TotalHead2)))
    {
        QByteArray payload;
        int pktSize = 0, pktType = -1;
        if (!parseNewDataFrame(data, offset, payload, pktSize, pktType))
        {
            // 跳过无效数据：遇到疑似包头则丢弃一整个包大小，否则逐字节滑动
            quint32 h = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + offset));
            if (h == TotalHeadFrame)
            {
                ++droppedPackets;
                offset += int(sizeof(TotalHead2));
            }
            else
            {
                ++offset;
            }
            continue;
        }
        payloadBuffer.append(payload); // 拼接有效 payload
        ++totalPackets;
    }

    // ═══ 阶段 B：在拼接缓冲区上逐帧解析业务帧 ═══
    int payOff = 0;
    while (payloadBuffer.size() - payOff >= 10)
    {
        quint64 hdr = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(payloadBuffer.constData() + payOff));
        QByteArray frame;
        int fs = 0, type = -1;
        bool ok = false;

        // 根据帧头分发到对应解析函
        if (hdr == FULLHEAD)
        {
            type = 0;
            ok = parseFullDataFrame(payloadBuffer, payOff, frame, fs);
        }
        else if (hdr == TransDataHead)
        {
            type = 1;
            ok = parseTransDataFrame(payloadBuffer, payOff, frame, fs);
        }
        else if (hdr == SpectrumHead)
        {
            type = 2;
            ok = parseSpectrumFrame(payloadBuffer, payOff, frame, fs);
        }
        else if (hdr == RADARFSYHead)
        {
            type = 3;
            ok = parsePanoramaScanFrame(payloadBuffer, payOff, frame, fs);
        }
        else if (hdr == MIDHead)
        {
            type = 4;
            ok = parseMidFrequencyFrame(payloadBuffer, payOff, frame, fs);
        }
        else if (hdr == INTERSTATUSHead)
        {
            type = 5;
            ok = parseInternalStateFrame(payloadBuffer, payOff, frame, fs);
        }
        else if (hdr == ASSISTIVEHead)
        {
            type = 6;
            ok = parseAssistiveFrame(payloadBuffer, payOff, frame, fs);
        }

        if (ok)
        {
            // 解析成功 → 分发帧 + 移动偏移
            sendFrameByType(absolutePath, frame, type);
            payOff += fs;
            ++totalFrames;
            continue;
        }

        // 解析失败：尝试通过帧头估算帧尾位置，计算丢
        if (type >= 0)
        {
            int estSize = 0, estType = -1;
            if (estimateFrameSize(payloadBuffer, payOff, estSize, estType) && estSize > 0)
            {
                int expectTail = payOff + estSize - 8;
                int actualTail = -1;
                // 在预期帧尾附近搜索实际的 DataTail
                int searchSt = qMax(payOff, expectTail - int(sizeof(TotalHead2::data)) * 16);
                for (int i = searchSt; i + 8 <= payloadBuffer.size() && i <= expectTail; ++i)
                {
                    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(payloadBuffer.constData() + i)) == DataTail)
                    {
                        actualTail = i;
                        break;
                    }
                }
                if (actualTail >= payOff && actualTail < expectTail)
                {
                    // 帧尾提前出现 → 数据不完整，计算丢失的统一包数
                    int recvBytes = actualTail + 8 - payOff;
                    int blk = int(sizeof(TotalHead2::data)); // 784
                    int expPkts = (estSize + blk - 1) / blk;
                    int recvPkts = (recvBytes + blk - 1) / blk;
                    lostPackets += qMax(1, expPkts - recvPkts);
                    payOff = actualTail + 8;
                    continue;
                }
                if (actualTail > expectTail)
                {
                    ++errorFrames;
                    payOff = actualTail + 8;
                    continue;
                }
            }
        }
        // 无法识别 → 逐字节滑动
        ++payOff;
    }

    // ── 输出解析统计 ──
    int totalLost = droppedPackets + lostPackets;
    double lossRate = (totalPackets + totalLost) > 0
                          ? double(totalLost) * 100.0 / double(totalPackets + totalLost)
                          : 0.0;
    appendParseLog(QString::fromUtf8(u8"[统计] 统一报文 %1 | 外层丢弃 %2 | 业务估算丢失 %3 | 丢包%4%")
                       .arg(totalPackets)
                       .arg(droppedPackets)
                       .arg(lostPackets)
                       .arg(QString::number(lossRate, 'f', 2)));
    appendParseLog(QString::fromUtf8(u8"[统计] 数据错误 %1 帧 | 成功解析业务帧 %2 帧")
                       .arg(errorFrames)
                       .arg(totalFrames));
}

// ══════════════════════════════════════════════════════════
//  各类型帧解析函数
//  所有帧统一格式：[8B帧头] [2~4B有效长度] [数据区] [8B帧尾 0x8A...]
// ══════════════════════════════════════════════════════════

/// 全脉冲帧：PulseInfoData + PulseInfo*N + PulseInfoDataTail
/// 帧长度 = 12 + validDataLength（32bit）
bool DataParsePage::parseFullDataFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize)
{
    frameSize = 0;
    if (buf.size() - offset < 12)
        return false;
    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + offset)) != FULLHEAD)
        return false;
    quint32 vl = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buf.constData() + offset + 8));
    qint64 total = qint64(12) + vl;
    if (total < 12 || total > 64LL * 1024 * 1024)
        return false; // 上限 64MB
    frameSize = int(total);
    if (buf.size() - offset < frameSize)
        return false;
    quint64 tail = 0;
    memcpy(&tail, buf.constData() + offset + frameSize - 8, 8);
    if (tail != DataTail)
        return false;
    frame = QByteArray(buf.constData() + offset, frameSize);
    return true;
}

/// 数传帧：帧头8B + validDataLength(2B) + 卫星编号等(12B) + 填充数据(816B) + 帧尾8B
/// 帧长度 = 22 + validDataLength
bool DataParsePage::parseTransDataFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize)
{
    frameSize = 0;
    if (buf.size() - offset < 10)
        return false;
    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + offset)) != TransDataHead)
        return false;
    quint16 vl = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(buf.constData() + offset + 8));
    frameSize = 22 + vl;
    if (buf.size() - offset < frameSize)
        return false;
    quint64 tail = 0;
    memcpy(&tail, buf.constData() + offset + frameSize - 8, 8);
    if (tail != DataTail)
        return false;
    frame = QByteArray(buf.constData() + offset, frameSize);
    return true;
}

/// 频谱帧：帧头8B + validDataLength(2B) + 广播+工作信息 + SpectrumAmplitude512*N + 帧尾8B
/// 帧长度 = 12 + validDataLength (32bit)
bool DataParsePage::parseSpectrumFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize)
{
    frameSize = 0;
    if (buf.size() - offset < 12)
        return false;
    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + offset)) != SpectrumHead)
        return false;
    quint32 vl = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buf.constData() + offset + 8));
    qint64 total = qint64(12) + vl;
    if (total < 12 || total > 64LL * 1024 * 1024)
        return false;
    frameSize = int(total);
    if (buf.size() - offset < frameSize)
        return false;
    quint64 tail = 0;
    memcpy(&tail, buf.constData() + offset + frameSize - 8, 8);
    if (tail != DataTail)
        return false;
    frame = QByteArray(buf.constData() + offset, frameSize);
    return true;
}

/// 辐射源帧：帧头8B + validDataLength(4B) + RadiationSourceInfo*32 + 帧尾8B
/// 帧长度 = 20 + validDataLength
bool DataParsePage::parsePanoramaScanFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize)
{
    frameSize = 0;
    if (buf.size() - offset < 12)
        return false;
    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + offset)) != RADARFSYHead)
        return false;
    quint32 vl = qFromBigEndian<quint32>(buf.constData() + offset + 8);
    qint64 total = 8 + 4 + vl;
    if (total < 12 || total > 64LL * 1024 * 1024)
        return false;
    frameSize = int(total);
    if (buf.size() - offset < frameSize)
        return false;
    quint64 tail = 0;
    memcpy(&tail, buf.constData() + offset + frameSize - 8, 8);
    if (tail != DataTail)
        return false;
    frame = QByteArray(buf.constData() + offset, frameSize);
    return true;
}

/// 中频帧：帧头8B + validDataLength(2B) + SingleChannelFrameHeader + N*子包 + SingleChannelFrameTail + 帧尾8B
/// 帧长度 = 12 + validDataLength (32bit)
bool DataParsePage::parseMidFrequencyFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize)
{
    frameSize = 0;
    if (buf.size() - offset < 12)
        return false;
    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + offset)) != MIDHead)
        return false;
    quint32 vl = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buf.constData() + offset + 8));
    qint64 total = qint64(12) + vl;
    if (total < int(sizeof(SingleChannelFrameHeader)) + int(sizeof(SingleChannelFrameTail)) || total > 64LL * 1024 * 1024)
        return false;
    frameSize = int(total);
    if (buf.size() - offset < frameSize)
        return false;
    quint64 tail = 0;
    memcpy(&tail, buf.constData() + offset + frameSize - 8, 8);
    if (tail != DataTail)
        return false;
    frame = QByteArray(buf.constData() + offset, frameSize);
    return true;
}

/// 内部状态帧：帧头8B + validDataLength(2B) + 数据 + 帧尾8B
/// 帧长度 = 10 + validDataLength
bool DataParsePage::parseInternalStateFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize)
{
    frameSize = 0;
    if (buf.size() - offset < 10)
        return false;
    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + offset)) != INTERSTATUSHead)
        return false;
    quint16 vl = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(buf.constData() + offset + 8));
    frameSize = 10 + vl;
    if (buf.size() - offset < frameSize)
        return false;
    quint64 tail = 0;
    memcpy(&tail, buf.constData() + offset + frameSize - 8, 8);
    if (tail != DataTail)
        return false;
    frame = QByteArray(buf.constData() + offset, frameSize);
    return true;
}

/// 辅助数据帧：帧头8B + validDataLength(2B) + 数据 + 帧尾8B
/// 帧长度 = 10 + validDataLength
bool DataParsePage::parseAssistiveFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize)
{
    frameSize = 0;
    if (buf.size() - offset < 10)
        return false;
    if (qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(buf.constData() + offset)) != ASSISTIVEHead)
        return false;
    quint16 vl = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(buf.constData() + offset + 8));
    frameSize = 10 + vl;
    if (buf.size() - offset < frameSize)
        return false;
    quint64 tail = 0;
    memcpy(&tail, buf.constData() + offset + frameSize - 8, 8);
    if (tail != DataTail)
        return false;
    frame = QByteArray(buf.constData() + offset, frameSize);
    return true;
}

// ══════════════════════════════════════════════════════════
//  帧分发 & 日志
// ══════════════════════════════════════════════════════════
void DataParsePage::sendFrameByType(const QString &, const QByteArray &frame, int type)
{
    if (type >= 0 && type < 7)
    {
        m_frameCounts[type]++;
        m_totalFrames++;
    }

    // ── 辐射源帧：提取经纬高 ──
    if (type == 3 && frame.size() >= int(sizeof(PanoramaScanData))) // 至少包含 PanoramaScanData 结构
    {
        const char *base = frame.constData();
        // 帧数据起始就是 PanoramaScanData 结构（frameHeader[8] 即 8B 帧头）
        const PanoramaScanData *pano = reinterpret_cast<const PanoramaScanData *>(base);
        quint16 srcCount = qFromBigEndian<quint16>(pano->radiationSourceCount);
        // RadiationSourceInfo 数组紧接 PanoramaScanData 之后
        // sizeof(PanoramaScanData) = 532 字节
        int infoStart = int(sizeof(PanoramaScanData));                     // 532
        int infoSize = int(sizeof(RadiationSourceInfo));                   // 4960
        int descLocOff = int(offsetof(RadiationSourceDesc, locationInfo)); // 284

        for (int i = 0; i < srcCount && infoStart + (i + 1) * infoSize <= frame.size(); ++i)
        {
            int riOff = infoStart + i * infoSize;
            int locOff = riOff + descLocOff;
            if (locOff + int(sizeof(LocationInfo)) > frame.size())
                break;

            const uchar *loc = reinterpret_cast<const uchar *>(base + locOff);
            quint8 validFlag = loc[0];

            RadarPoint pt;
            pt.valid = (validFlag == 1);
            // longitude / latitude 是 qint32 大端，单位 10^-6 度
            qint32 lonRaw = qFromBigEndian<qint32>(loc + 4);
            qint32 latRaw = qFromBigEndian<qint32>(loc + 8);
            quint32 altRaw = qFromBigEndian<quint32>(loc + 12);
            pt.lon = lonRaw / 1e6;
            pt.lat = latRaw / 1e6;
            pt.alt = static_cast<double>(altRaw); // 单位：米
            m_radarPoints.append(pt);
        }
        appendParseLog(QString::fromUtf8(u8"  提取 %1 个辐射源经纬高").arg(srcCount));
    }

    appendParseLog(QString::fromUtf8(u8"  解析 %1  大小 %2 bytes").arg(frameTypeName(type)).arg(frame.size()));
}

QString DataParsePage::frameTypeName(int type) const
{
    switch (type)
    {
    case 0:
        return QString::fromUtf8(u8"全脉冲");
    case 1:
        return QString::fromUtf8(u8"数传");
    case 2:
        return QString::fromUtf8(u8"频谱");
    case 3:
        return QString::fromUtf8(u8"辐射源");
    case 4:
        return QString::fromUtf8(u8"中频");
    case 5:
        return QString::fromUtf8(u8"内部状态");
    case 6:
        return QString::fromUtf8(u8"辅助数据");
    default:
        return QString::fromUtf8(u8"未知");
    }
}

void DataParsePage::appendParseLog(const QString &msg)
{
    if (m_parseLog)
        m_parseLog->append(msg);
}

void DataParsePage::resetStats()
{
    for (int i = 0; i < 7; ++i)
        m_frameCounts[i] = 0;
    m_totalFrames = 0;
    m_radarPoints.clear();
    refreshStats();
}

// ══════════════════════════════════════════════════════════
//  辐射源数据 HTTP POST → 8088 地球
// ══════════════════════════════════════════════════════════
void DataParsePage::sendRadarToGlobe()
{
    if (m_radarPoints.isEmpty())
    {
        appendParseLog(QString::fromUtf8(u8"[雷达] 无辐射源定位数据"));
        return;
    }

    // 构建 JSON
    QJsonArray arr;
    for (const auto &pt : m_radarPoints)
    {
        QJsonObject obj;
        obj["lon"] = pt.lon;
        obj["lat"] = pt.lat;
        obj["alt"] = pt.alt;
        obj["valid"] = pt.valid;
        arr.append(obj);
    }
    QJsonObject root;
    root["points"] = arr;
    QJsonDocument doc(root);
    QByteArray json = doc.toJson(QJsonDocument::Compact);

    // ── POST 到 8088（9091 地球自动轮询 8088 获取数据） ──
    QNetworkRequest req(QUrl("http://127.0.0.1:8088/api/radiation"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = m_networkMgr->post(req, json);

    connect(reply, &QNetworkReply::finished, this, [this, reply]()
            {
        if (reply->error() == QNetworkReply::NoError)
        {
            appendParseLog(QString::fromUtf8(u8"[雷达] 已发送 %1 个辐射源至 8088，9091 地球将自动标注").arg(m_radarPoints.size()));
        }
        else
        {
            appendParseLog(QString::fromUtf8(u8"[雷达] 8088 发送失败: %1").arg(reply->errorString()));
        }
        reply->deleteLater(); });

    appendParseLog(QString::fromUtf8(u8"[雷达] 正在发送 %1 个辐射源至 8088...").arg(m_radarPoints.size()));
}

void DataParsePage::refreshStats()
{
    if (!m_statsTable)
        return;

    m_statsTable->setRowCount(0);
    int row = 0;

    // 仅显示解析到帧的类型
    for (int i = 0; i < 7; ++i)
    {
        if (m_frameCounts[i] == 0)
            continue;
        m_statsTable->insertRow(row);
        m_statsTable->setRowHeight(row, 26);
        auto *t = new QTableWidgetItem(frameTypeName(i));
        t->setTextAlignment(Qt::AlignCenter);
        m_statsTable->setItem(row, 0, t);
        auto *c = new QTableWidgetItem(QString::number(m_frameCounts[i]));
        c->setTextAlignment(Qt::AlignCenter);
        m_statsTable->setItem(row, 1, c);
        // 上显到地球按
        auto *btnGlobe = new QPushButton(QString::fromUtf8(u8"上显到地球"));
        btnGlobe->setFixedSize(80, 22);
        btnGlobe->setCursor(Qt::PointingHandCursor);
        btnGlobe->setToolTip(QString::fromUtf8(u8"将 %1 数据展示到地球").arg(frameTypeName(i)));
        btnGlobe->setStyleSheet("QPushButton{background:transparent;color:#38bdf8;border:1px solid #38bdf8;border-radius:4px;font-size:11px;font-family:Microsoft YaHei;}"
                                "QPushButton:hover{background:#2563eb;color:#fff;}");
        connect(btnGlobe, &QPushButton::clicked, this, [this, i]()
                {
            appendParseLog(QString::fromUtf8(u8"[操作] 将 %1 数据上显到地球").arg(frameTypeName(i)));
            CesiumParseView *cv = CesiumParseView::instance();
            switch (i) {
            case 0: cv->runJavaScript("CesiumParse.showFullPulse();");  break;
            case 1: cv->runJavaScript("CesiumParse.showTransData();");  break;
            case 2: cv->runJavaScript("CesiumParse.showSpectrum();");   break;
            case 3:
            {
                sendRadarToGlobe();
                break;
            }
            case 4: cv->runJavaScript("CesiumParse.showMidFreq();");    break;
            case 5: cv->runJavaScript("CesiumParse.showInterStatus();"); break;
            case 6: cv->runJavaScript("CesiumParse.showAssistive();");  break;
            } });
        m_statsTable->setCellWidget(row, 2, btnGlobe);
        ++row;
    }

    // 合计
    m_statsTable->insertRow(row);
    m_statsTable->setRowHeight(row, 26);
    QFont boldFont;
    boldFont.setBold(true);
    auto *totalLabel = new QTableWidgetItem(QString::fromUtf8(u8"合计"));
    totalLabel->setTextAlignment(Qt::AlignCenter);
    totalLabel->setFont(boldFont);
    totalLabel->setForeground(QColor("#38bdf8"));
    m_statsTable->setItem(row, 0, totalLabel);
    auto *totalVal = new QTableWidgetItem(QString::number(m_totalFrames));
    totalVal->setTextAlignment(Qt::AlignCenter);
    totalVal->setFont(boldFont);
    totalVal->setForeground(QColor("#38bdf8"));
    m_statsTable->setItem(row, 1, totalVal);
}

void DataParsePage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (!m_scrollArea)
        return;
    int viewportH = m_scrollArea->viewport()->height();
    if (viewportH > 0)
    {
        m_topPanel->setMinimumHeight(viewportH);
        m_cesiumView->setMinimumHeight(viewportH);
    }
}

void DataParsePage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]()
    {
        if (!m_scrollArea)
            return;
        int viewportH = m_scrollArea->viewport()->height();
        if (viewportH > 0)
        {
            m_topPanel->setMinimumHeight(viewportH);
            m_cesiumView->setMinimumHeight(viewportH);
        }
    });
}

// ══════════════════════════════════════════════
//  文件监控：检测 FileRsv 目录新增文件，自动加入列表
// ══════════════════════════════════════════════
void DataParsePage::setupWatcher()
{
    QString dirPath = fileRsvDir();
    QDir().mkpath(dirPath); // 确保目录存在

    // 防抖定时器：目录变化后延迟 250ms 再扫描，避免频繁刷新
    m_rescanTimer = new QTimer(this);
    m_rescanTimer->setSingleShot(true);
    m_rescanTimer->setInterval(250);
    connect(m_rescanTimer, &QTimer::timeout, this, &DataParsePage::scanNewFiles);

    m_fileWatcher = new QFileSystemWatcher(this);
    if (m_fileWatcher->addPath(dirPath))
    {
        connect(m_fileWatcher, &QFileSystemWatcher::directoryChanged,
                this, &DataParsePage::onDirectoryChanged);
    }
}

void DataParsePage::onDirectoryChanged(const QString &)
{
    // 目录变化后通过防抖定时器延迟扫描，避免连续创建文件时过度刷
    if (m_rescanTimer)
        m_rescanTimer->start();
}

void DataParsePage::scanNewFiles()
{
    QDir dir(fileRsvDir());
    if (!dir.exists())
        return;

    QFileInfoList list = dir.entryInfoList(QDir::Files, QDir::Time);
    bool hasNew = false;

    for (const QFileInfo &fi : list)
    {
        // 跳过已记录的文件
        if (m_knownFiles.contains(fi.fileName()))
            continue;

        FileRecord rec;
        rec.fileName = fi.fileName();
        rec.receiveTime = fi.lastModified();
        rec.fileSize = fi.size();

        m_allFiles.prepend(rec); // 新文件放在列表最
        m_knownFiles.insert(fi.fileName());
        hasNew = true;
    }

    if (hasNew)
    {
        // 如果当前没有搜索条件，则刷新显示（包括新文件）
        if (m_searchName->text().trimmed().isEmpty() &&
            m_dateStart->date() == QDate::currentDate().addDays(-7) &&
            m_dateEnd->date() == QDate::currentDate())
        {
            m_filteredFiles = m_allFiles;
        }
        else
        {
            m_filteredFiles = filterFiles(m_allFiles);
        }
        m_currentPage = 1;
        refreshTable();
    }
}

// ══════════════════════════════════════════════
//  吸附滚动：拦截滚轮 → 平滑动画切换上下屏
// ══════════════════════════════════════════════
bool DataParsePage::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_scrollArea->viewport())
    {
        if (event->type() == QEvent::Wheel)
        {
            if (m_animating)
                return true;

            auto *e = static_cast<QWheelEvent *>(event);

            if (e->angleDelta().y() < 0) // 向下
            {
                if (m_pageIndex < 1)
                {
                    ++m_pageIndex;
                    scrollToPage(m_pageIndex);
                }
            }
            else // 向上
            {
                if (m_pageIndex > 0)
                {
                    --m_pageIndex;
                    scrollToPage(m_pageIndex);
                }
            }
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

void DataParsePage::scrollToPage(int index)
{
    auto *bar = m_scrollArea->verticalScrollBar();
    int target = 0;

    if (index == 1)
    {
        // 第二屏：Cesium 地球顶部坐标
        target = m_cesiumView->mapTo(m_scrollArea->widget(), QPoint(0, 0)).y();
    }
    // index == 0 → target = 0（第一屏顶部）

    m_animating = true;

    auto *ani = new QPropertyAnimation(bar, "value", this);
    ani->setDuration(500);
    ani->setStartValue(bar->value());
    ani->setEndValue(target);
    ani->setEasingCurve(QEasingCurve::OutCubic);

    connect(ani, &QPropertyAnimation::finished, this, [this, ani]()
            {
        m_animating = false;
        ani->deleteLater(); });

    ani->start();
}
