#include "UdpRecorder.h"
#include <QFile>
#include <QDir>
#include <QDebug>



/////记录UDP端口数据用于数据回访
UdpRecorder::UdpRecorder(QObject *parent)
    : QObject(parent)
{
    m_outputDir = QDir::currentPath() + "/recordings";
}

UdpRecorder::~UdpRecorder()
{
    stop();
}

void UdpRecorder::setOutputDir(const QString &dir)
{
    m_outputDir = dir;
}

// ── 开始录制：启动后台线程 ──
void UdpRecorder::start()
{
    if (m_recording)
        return;

    m_recording = true;
    m_buffer.clear();

    // 子线程负责异步写文件，录制缓冲在主线程侧积累
    m_thread = new QThread();
    this->moveToThread(m_thread); // 写文件操作在子线程
    m_thread->start();

    qDebug() << "[Recorder] 开始录制, 输出目录:" << m_outputDir;
}

// ── 停止录制 → 写文件 ──
void UdpRecorder::stop()
{
    if (!m_recording)
        return;

    m_recording = false;

    // 如果缓冲区有数据，写入文件
    if (!m_buffer.isEmpty())
    {
        // 在子线程中写文件（避免阻塞主线程）
        QMetaObject::invokeMethod(this, "onFlushToFile", Qt::QueuedConnection);
    }
    // 注意：不立即销毁线程，等 onFlushToFile 完成后由 finished 信号处理
}

// ── 线程安全喂入数据 ──
void UdpRecorder::feed(const QByteArray &data)
{
    if (!m_recording)
        return;

    QMutexLocker lock(&m_mutex);
    m_buffer.append(data);

    // 检查是否超过 1GB
    if (static_cast<qint64>(m_buffer.size()) >= kMaxBufferSize)
    {
        lock.unlock();
        qDebug() << "[Recorder] 缓冲区满 1GB，自动停止";
        stop();
    }
}

bool UdpRecorder::isRecording() const
{
    return m_recording;
}

qint64 UdpRecorder::bufferSize() const
{
    QMutexLocker lock(&m_mutex);
    return m_buffer.size();
}

// ── 写文件（在子线程中执行）──
void UdpRecorder::onFlushToFile()
{
    QString filePath;
    {
        QMutexLocker lock(&m_mutex);
        if (m_buffer.isEmpty())
        {
            emit finished(QString());
            return;
        }

        // 确保目录存在
        QDir().mkpath(m_outputDir);
        filePath = m_outputDir + "/" + generateFileName();

        QFile file(filePath);
        if (file.open(QIODevice::WriteOnly))
        {
            qint64 written = file.write(m_buffer);
            file.close();
            qDebug() << "[Recorder] 写入文件:" << filePath
                     << "大小:" << written / (1024.0 * 1024.0) << "MB";
        }
        else
        {
            qWarning() << "[Recorder] 写入失败:" << filePath;
            filePath.clear();
        }
        m_buffer.clear();
    }

    // 清理线程
    if (m_thread)
    {
        m_thread->quit();
        m_thread->wait(5000);
        delete m_thread;
        m_thread = nullptr;
    }

    emit finished(filePath);
}

QString UdpRecorder::generateFileName() const
{
    return "udp_recording_" +
           QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") +
           ".bin";
}
