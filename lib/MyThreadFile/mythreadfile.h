#ifndef MYTHREADFILE_H
#define MYTHREADFILE_H

#include "MyThreadFile_global.h"
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QThread>
#include <functional>

class FileWriteWorker;

/**
 * 在线程池中异步读取整个文件，完成后通过 readFinished 返回数据。
 * 可同时创建多个 ThreadFileReader 实例并发读取不同文件。
 */
class MYTHREADFILE_EXPORT ThreadFileReader : public QObject
{
    Q_OBJECT

public:
    explicit ThreadFileReader(QObject *parent = nullptr);
    ~ThreadFileReader() override;

    /** 在后台线程读取 path；成功时 errorMessage 为空，失败时 data 为空。 */
    void readAsync(const QString &path);

    /** maxBytes < 0 时读取整个文件；否则最多读取 maxBytes 字节（用于大文件预览）。 */
    void readAsync(const QString &path, qint64 maxBytes);

signals:
    void readFinished(const QByteArray &data, const QString &errorMessage);

private slots:
    void deliverReadResult(const QByteArray &data, const QString &errorMessage);
};

/**
 * 在线程池中一次性写入并关闭文件（写完后立即关闭）。
 */
class MYTHREADFILE_EXPORT ThreadFileWriterOnce : public QObject
{
    Q_OBJECT

public:
    explicit ThreadFileWriterOnce(QObject *parent = nullptr);
    ~ThreadFileWriterOnce() override;

    /**
     * @param append 为 true 时使用 Append，否则截断或创建新文件。
     * 完成后 errorMessage 非空表示失败。
     * @param data 按值传入以便调用方 std::move 整块缓冲，避免额外整段拷贝。
     */
    void writeAsync(const QString &path, QByteArray data, bool append = false);

    /**
     * 在线程池中调用 makeBody 生成待写字节（避免在 GUI 线程大块 memcpy），再写入 path。
     * 适用于「未满盘刷盘」等需在后台从接收缓冲切片拷贝的场景。
     */
    void writeAsyncWithBodyFactory(const QString &path, std::function<QByteArray()> makeBody, bool append = false);

    void writeTextAsync(const QString &path, const QString &text, bool append = false);

signals:
    void writeFinished(const QString &errorMessage);

private slots:
    void deliverWriteResult(const QString &errorMessage);
};

/**
 * 在独立线程中打开文件并保持打开；可多次 write，直到调用 close() 或析构才关闭。
 * 适合“多次追加，最后统一结束”的场景。每个实例一条写线程，可多实例并发写不同文件。
 */
class MYTHREADFILE_EXPORT PersistentThreadFileWriter : public QObject
{
    Q_OBJECT

public:
    explicit PersistentThreadFileWriter(QObject *parent = nullptr);
    ~PersistentThreadFileWriter() override;

    /** 若已有打开文件会先关闭再打开。结果通过 opened 信号返回。 */
    void open(const QString &path, bool append);

    void write(const QByteArray &data);
    /** 异步写入并立即在写线程中 flush，适合需要落盘即可见的日志/采集。 */
    void writeAndFlush(const QByteArray &data);
    void writeText(const QString &text);

    void flush();
    /** 结束信号：关闭文件，线程仍可再次 open。 */
    void close();

    bool isOpen() const;

signals:
    void opened(bool success, const QString &errorMessage);
    void flushed();
    void closed();
    void error(const QString &errorMessage);

private:
    QThread *m_thread;
    FileWriteWorker *m_worker;
    bool m_open;
};

#endif // MYTHREADFILE_H
