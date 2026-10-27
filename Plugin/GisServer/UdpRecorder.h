#ifndef UDPRECORDER_H
#define UDPRECORDER_H

#include <QObject>
#include <QThread>
#include <QByteArray>
#include <QString>
#include <QMutex>
#include <QDateTime>
#include <QMutexLocker>

///测试使用，已废弃
/**
 * UdpRecorder — UDP 数据录制器
 *
 *   使用方式：
 *     1. setOutputDir()  设置输出目录
 *     2. start()         开始录制（启动子线程接收数据）
 *     3. feed()          从主线程喂入 UDP 数据（线程安全）
 *     4. stop()          停止录制 → 写文件 → 发射 finished 信号
 *
 *   内存限制：缓冲区达到 1GB 自动停止并写文件
 */
class UdpRecorder : public QObject
{
    Q_OBJECT

public:
    explicit UdpRecorder(QObject *parent = nullptr);
    ~UdpRecorder();

    /** 设置输出目录（默认 ./recordings） */
    void setOutputDir(const QString &dir);

    /** 开始录制，启动后台线程 */
    void start();

    /** 停止录制，触发写文件 */
    void stop();

    /** 喂入 UDP 数据（线程安全，可在任意线程调用） */
    void feed(const QByteArray &data);

    /** 是否正在录制 */
    bool isRecording() const;

    /** 当前缓冲区大小（字节） */
    qint64 bufferSize() const;

signals:
    /** 录制完成，参数为文件路径 */
    void finished(const QString &filePath);

private slots:
    void onFlushToFile();

private:
    QString generateFileName() const;

    QThread *m_thread = nullptr;
    QByteArray m_buffer;
    mutable QMutex m_mutex;
    QString m_outputDir;
    bool m_recording = false;

    static constexpr qint64 kMaxBufferSize = 1024LL * 1024 * 1024; // 1 GB
};

#endif // UDPRECORDER_H
