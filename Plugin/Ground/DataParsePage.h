#ifndef DATAPARSEPAGE_H
#define DATAPARSEPAGE_H

#include <QWidget>
#include <QVector>
#include <QSet>
#include <QDateTime>
#include <QString>
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QtEndian>
#include <QFont>
class QLineEdit;
class QDateEdit;
class QPushButton;
class QTableWidget;
class QLabel;
class QSpinBox;
class QCheckBox;
class QTextEdit;
class QSplitter;
class QFileSystemWatcher;
class QTimer;
class QScrollArea;
class QNetworkAccessManager;

/// 辐射源经纬高（用于发送至地球标注）
struct RadarPoint
{
    double lon = 0;     // 经度 (度)
    double lat = 0;     // 纬度 (度)
    double alt = 0;     // 高度 (米)
    bool valid = false; // 定位是否有效
};

/// 文件信息结构
struct FileRecord
{
    QString fileName;
    QDateTime receiveTime;
    qint64 fileSize = 0;
};

class DataParsePage : public QWidget
{
    Q_OBJECT

public:
    explicit DataParsePage(QWidget *parent = nullptr);
    ~DataParsePage() override;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onSearch();
    void onReset();
    void onSelectAllToggled(bool checked);
    void onCellCheckChanged(int row, int col);
    void goToPage(int page);
    void onGoToPage();
    void onTableDoubleClicked(int row, int col);
    void onBtnParseClicked();
    void onDirectoryChanged(const QString &path);

private:
    void setupUi();
    void setupWatcher();
    void loadAllFiles();
    void refreshTable();
    void scanNewFiles();
    void scrollToPage(int index);
    //void updatePageHeight();

    /// 将辐射源数据 JSON POST 到 8088 地球
    void sendRadarToGlobe();
    QVector<FileRecord> filterFiles(const QVector<FileRecord> &allFiles) const;
    QString fileRsvDir() const;

    // ════════════════════════════════════════
    //  数据解析链
    // ════════════════════════════════════════
    void parseFile(const QString &absolutePath);

    /// 第一阶段：剥离统一大包（TotalHead2），拼接 784 字节 payload
    bool parseNewDataFrame(const QByteArray &buffer, int &offset,
                           QByteArray &payload, int &packetSize, int &packetType);

    /// 第二阶段：在拼接后的 payload 上逐帧解析业务帧
    void parseAndDispatchNewFrames(const QString &absolutePath, const QByteArray &data);

    /// 根据业务帧头类型分发到对应解析函数
    void parseAndDispatchFrames(const QString &absolutePath, const QByteArray &data);

    /// 发送解析完成的帧（此处仅记录日志）
    void sendFrameByType(const QString &absolutePath, const QByteArray &frame, int type);

    // ── 各类型帧解析 ──
    bool parseFullDataFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize);
    bool parseTransDataFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize);
    bool parseSpectrumFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize);
    bool parsePanoramaScanFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize);
    bool parseMidFrequencyFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize);
    bool parseInternalStateFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize);
    bool parseAssistiveFrame(const QByteArray &buf, int offset, QByteArray &frame, int &frameSize);

    void appendParseLog(const QString &msg);
    void resetStats();
    void refreshStats();
    QString frameTypeName(int type) const;

    // ── 搜索栏 ──
    QLineEdit *m_searchName = nullptr;
    QDateEdit *m_dateStart = nullptr;
    QDateEdit *m_dateEnd = nullptr;
    QPushButton *m_btnSearch = nullptr;
    QPushButton *m_btnReset = nullptr;

    // ── 表格 ──
    QTableWidget *m_table = nullptr;
    QCheckBox *m_selectAllCb = nullptr;

    // ── 分页 ──
    QLabel *m_pageInfo = nullptr;
    QPushButton *m_btnPrev = nullptr;
    QPushButton *m_btnNext = nullptr;
    QLabel *m_pageNums = nullptr;
    QSpinBox *m_goToPage = nullptr;
    QPushButton *m_btnGo = nullptr;

    // ── 数据 ──
    QVector<FileRecord> m_allFiles;
    QVector<FileRecord> m_filteredFiles;
    QSet<int> m_checkedIndices;
    int m_currentPage = 1;
    int m_pageSize = 10;
    bool m_updatingChecks = false;

    // ── 解析结果区 ──
    QScrollArea *m_scrollArea = nullptr;
    QSplitter *m_topPanel = nullptr;
    QPushButton *m_btnParse = nullptr;
    QTextEdit *m_parseLog = nullptr;
    QTableWidget *m_statsTable = nullptr;
    QWidget *m_cesiumView = nullptr; // CesiumParseView 单例容器
    QString m_currentFilePath;

    // ── 统计计数（7 种类型） ──
    int m_frameCounts[7] = {}; // 索引 0~6 对应各业务帧类型
    int m_totalFrames = 0;

    // ── 文件监控 ──
    QFileSystemWatcher *m_fileWatcher = nullptr;
    QTimer *m_rescanTimer = nullptr;
    QSet<QString> m_knownFiles; // 已知文件名集合，用于判断新增

    // ── 吸附滚动 ──
    bool m_animating = false;
    int m_pageIndex = 0;

    // ── 辐射源定位数据 ──
    QVector<RadarPoint> m_radarPoints;
    QNetworkAccessManager *m_networkMgr = nullptr;
};

#endif // DATAPARSEPAGE_H
