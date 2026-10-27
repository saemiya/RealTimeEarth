#include "mythreadfile.h"
#include "filewriteworker.h"

#include <QFile>
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <QtConcurrent>
#include <utility>



ThreadFileReader::ThreadFileReader(QObject *parent)
    : QObject(parent)
{
}

ThreadFileReader::~ThreadFileReader() = default;

void ThreadFileReader::readAsync(const QString &path)
{
    readAsync(path, -1);
}

void ThreadFileReader::readAsync(const QString &path, qint64 maxBytes)
{
    QPointer<ThreadFileReader> self(this);
    QtConcurrent::run([self, path, maxBytes]() {
        QByteArray data;
        QString err;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            err = f.errorString();
        } else {
            if (maxBytes < 0)
                data = f.readAll();
            else
                data = f.read(maxBytes);
            f.close();
        }
        if (self) {
            QMetaObject::invokeMethod(self.data(), "deliverReadResult", Qt::QueuedConnection,
                Q_ARG(QByteArray, data), Q_ARG(QString, err));
        }
    });
}

void ThreadFileReader::deliverReadResult(const QByteArray &data, const QString &errorMessage)
{
    emit readFinished(data, errorMessage);
}

// ---------------------------------------------------------------------------
// ThreadFileWriterOnce
// ---------------------------------------------------------------------------

ThreadFileWriterOnce::ThreadFileWriterOnce(QObject *parent)
    : QObject(parent)
{
}

ThreadFileWriterOnce::~ThreadFileWriterOnce() = default;

void ThreadFileWriterOnce::writeAsync(const QString &path, QByteArray data, bool append)
{
    QPointer<ThreadFileWriterOnce> self(this);
    QtConcurrent::run([self, path, data = std::move(data), append]() mutable {
        QString err;
        QFile f(path);
        QIODevice::OpenMode mode = QIODevice::WriteOnly;
        mode |= append ? QIODevice::Append : QIODevice::Truncate;
        if (!f.open(mode)) {
            err = f.errorString();
        } else {
            if (f.write(data) != data.size())
                err = f.errorString().isEmpty() ? QStringLiteral("incomplete write") : f.errorString();
            f.flush();
            f.close();
        }
        data.clear();
        data.squeeze();
        if (self) {
            QMetaObject::invokeMethod(self.data(), "deliverWriteResult", Qt::QueuedConnection,
                Q_ARG(QString, err));
        }
    });
}

void ThreadFileWriterOnce::writeAsyncWithBodyFactory(const QString &path, std::function<QByteArray()> makeBody,
                                                     bool append)
{
    QPointer<ThreadFileWriterOnce> self(this);
    QtConcurrent::run([self, path, makeBody = std::move(makeBody), append]() mutable {
        QByteArray data = makeBody();
        QString err;
        QFile f(path);
        QIODevice::OpenMode mode = QIODevice::WriteOnly;
        mode |= append ? QIODevice::Append : QIODevice::Truncate;
        if (!f.open(mode)) {
            err = f.errorString();
        } else {
            if (f.write(data) != data.size())
                err = f.errorString().isEmpty() ? QStringLiteral("incomplete write") : f.errorString();
            f.flush();
            f.close();
        }
        data.clear();
        data.squeeze();
        if (self) {
            QMetaObject::invokeMethod(self.data(), "deliverWriteResult", Qt::QueuedConnection,
                                      Q_ARG(QString, err));
        }
    });
}

void ThreadFileWriterOnce::writeTextAsync(const QString &path, const QString &text, bool append)
{
    writeAsync(path, text.toUtf8(), append);
}

void ThreadFileWriterOnce::deliverWriteResult(const QString &errorMessage)
{
    emit writeFinished(errorMessage);
}

// ---------------------------------------------------------------------------
// PersistentThreadFileWriter
// ---------------------------------------------------------------------------

PersistentThreadFileWriter::PersistentThreadFileWriter(QObject *parent)
    : QObject(parent)
    , m_thread(new QThread(this))
    , m_worker(new FileWriteWorker())
    , m_open(false)
{
    m_worker->moveToThread(m_thread);
    connect(m_worker, &FileWriteWorker::opened, this, [this](bool ok, const QString &err) {
        m_open = ok;
        emit opened(ok, err);
    });
    connect(m_worker, &FileWriteWorker::flushed, this, &PersistentThreadFileWriter::flushed);
    connect(m_worker, &FileWriteWorker::closed, this, [this]() {
        m_open = false;
        emit closed();
    });
    connect(m_worker, &FileWriteWorker::error, this, &PersistentThreadFileWriter::error);
    m_thread->start();
}

PersistentThreadFileWriter::~PersistentThreadFileWriter()
{
    if (m_worker && m_thread) {
        QMetaObject::invokeMethod(m_worker, "doClose", Qt::BlockingQueuedConnection);
        m_thread->quit();
        m_thread->wait();
        delete m_worker;
        m_worker = nullptr;
    }
}

void PersistentThreadFileWriter::open(const QString &path, bool append)
{
    if (!m_worker)
        return;
    QMetaObject::invokeMethod(m_worker, "doOpen", Qt::QueuedConnection,
        Q_ARG(QString, path), Q_ARG(bool, append)); //   A_ARG  将参数类型 + 参数值包装成 Qt 元对象系统认识的数据，防止读取线程获取或识别不到传递数据
}

void PersistentThreadFileWriter::write(const QByteArray &data)
{
    if (!m_worker)
        return;
    QMetaObject::invokeMethod(m_worker, "doWrite", Qt::QueuedConnection,
        Q_ARG(QByteArray, data));
}

void PersistentThreadFileWriter::writeAndFlush(const QByteArray &data)
{
    if (!m_worker)
        return;
    QMetaObject::invokeMethod(m_worker, "doWriteAndFlush", Qt::QueuedConnection,
        Q_ARG(QByteArray, data));
}

void PersistentThreadFileWriter::writeText(const QString &text)
{
    write(text.toUtf8());
}

void PersistentThreadFileWriter::flush()
{
    if (!m_worker)
        return;
    QMetaObject::invokeMethod(m_worker, "doFlush", Qt::QueuedConnection);
}

void PersistentThreadFileWriter::close()
{
    if (!m_worker)
        return;
    QMetaObject::invokeMethod(m_worker, "doClose", Qt::QueuedConnection);
}

bool PersistentThreadFileWriter::isOpen() const
{
    return m_open;
}
