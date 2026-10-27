#ifndef REPLAYCONTROLLER_H
#define REPLAYCONTROLLER_H

#include <QObject>
#include <QTimer>
#include <QVector>
#include <QJsonDocument>

//// 测试使用已废弃


/**
 * ReplayController — UDP 数据回放控制器
 *
 *   职责：
 *     1. 扫描 recordings/ 目录，列出可回放的 .bin 文件
 *     2. 加载指定文件，将二进制数据按 TargetStruct 帧切分
 *     3. 按设定速率（1~5x）逐帧吐出 JSON，通过信号发送
 *     4. 支持 播放 / 暂停 / 恢复 / 停止 / 进度拖动
 *
 *   使用方式：
 *     scanFiles()            → fileList(files) 信号返回文件列表
 *     loadFile(filePath)     → fileLoaded(totalFrames) 信号
 *     setSpeed(1~5)          → 设置播放倍速
 *     start()                → 开始逐帧输出
 *     pause() / resume()     → 暂停 / 恢复
 *     stop()                 → 停止并重置
 *     seekTo(percent 0~100)  → 跳转到指定进度
 */
class ReplayController : public QObject
{
    Q_OBJECT

public:
    explicit ReplayController(QObject *parent = nullptr);
    ~ReplayController();

    /** 设置录制文件所在目录 */
    void setOutputDir(const QString &dir) { m_outputDir = dir; }
    QString outputDir() const { return m_outputDir; }

    /** 扫描输出目录，返回 .bin 文件列表（通过 fileList 信号） */
    void scanFiles();

    /** 加载指定 .bin 文件 → 解析帧数据 */
    bool loadFile(const QString &filePath);

    /** 设置播放倍速（1~5），默认 1 */
    void setSpeed(int speed);

    /** 返回当前倍速 */
    int speed() const { return m_speed; }

    /** 开始播放 */
    void start();

    /** 暂停播放 */
    void pause();

    /** 恢复播放 */
    void resume();

    /** 停止播放（重置进度） */
    void stop();

    /** 跳转到指定百分比 (0~100) */
    void seekTo(int percent);

    /** 是否正在播放 */
    bool isPlaying() const { return m_playing; }

    /** 是否暂停中 */
    bool isPaused() const { return m_paused; }

    /** 总帧数 */
    int totalFrames() const { return m_totalFrames; }

    /** 当前帧索引 */
    int currentFrame() const { return m_currentFrame; }

signals:
    /** 扫描完成，返回 .bin 文件完整路径列表 */
    void fileList(const QStringList &files);

    /** 文件加载完成，返回总帧数 */
    void fileLoaded(int totalFrames);

    /** 输出一帧数据（JSON），frameIndex 从 0 开始 */
    void frameReady(const QJsonDocument &doc, int frameIndex);

    /** 进度变化 (percent 0~100, currentFrame, totalFrames) */
    void progressChanged(int percent, int currentFrame, int totalFrames);

    /** 播放完成 */
    void finished();

    /** 状态变化 (playing / paused / stopped / error) */
    void stateChanged(const QString &state);

private slots:
    void onTick();

private:
    /**
     * 将文件原始字节按 TargetStruct 帧切分
     *   每帧 = 一个 UDP 包的数据（N 个 TargetStruct）
     *   但录制文件是连续追加的，没有帧边界标记。
     *
     *   策略：按 TargetStruct 大小切分，将相邻的 N 个结构体编为一帧。
     *   实际 UDP 包中通常固定为 3 个结构体/包（552 字节）。
     *   为兼容性，按固定结构体数（PER_FRAME_COUNT）切分。
     */
    void parseFrames(const QByteArray &rawData);

    QString m_outputDir;          // 扫描目录
    QVector<QByteArray> m_frames; // 每帧的原始字节（用于 seek）
    QTimer *m_timer = nullptr;
    int m_speed = 1; // 倍速 1~5
    int m_currentFrame = 0;
    int m_totalFrames = 0;
    bool m_playing = false;
    bool m_paused = false;
    QString m_currentFile; // 当前加载的文件路径

    /// TargetStruct 结构体大小（与 TestSender/TargetStruct.h 保持一致）
    static constexpr int kStructSize = 184;
    /// 每帧包含的结构体数（与 UDP 发送端一致，通常 3 个/包）
    static constexpr int kPerFrameCount = 3;
};

#endif // REPLAYCONTROLLER_H
