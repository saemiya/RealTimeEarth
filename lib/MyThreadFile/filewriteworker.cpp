#include "filewriteworker.h"

FileWriteWorker::FileWriteWorker(QObject *parent)
    : QObject(parent)
{
}

void FileWriteWorker::doOpen(const QString &path, bool append)
{
    if (m_file.isOpen())
        m_file.close();

    m_file.setFileName(path);
    QIODevice::OpenMode mode = QIODevice::WriteOnly;
    mode |= append ? QIODevice::Append : QIODevice::Truncate;
    const bool ok = m_file.open(mode);
    const QString err = ok ? QString() : m_file.errorString();
    emit opened(ok, err);
}

void FileWriteWorker::doWrite(const QByteArray &data)
{
    if (!m_file.isOpen()) {
        emit error(QStringLiteral("write: file is not open"));
        return;
    }
    const qint64 n = m_file.write(data);
    if (n != data.size())
        emit error(m_file.errorString().isEmpty() ? QStringLiteral("write: incomplete") : m_file.errorString());
}

void FileWriteWorker::doWriteAndFlush(const QByteArray &data)
{
    if (!m_file.isOpen()) {
        emit error(QStringLiteral("writeAndFlush: file is not open"));
        return;
    }
    const qint64 n = m_file.write(data);
    if (n != data.size()) {
        emit error(m_file.errorString().isEmpty() ? QStringLiteral("writeAndFlush: incomplete") : m_file.errorString());
        return;
    }
    if (!m_file.flush())
        emit error(m_file.errorString().isEmpty() ? QStringLiteral("writeAndFlush: flush failed") : m_file.errorString());
}

void FileWriteWorker::doFlush()
{
    if (!m_file.isOpen()) {
        emit error(QStringLiteral("flush: file is not open"));
        return;
    }
    if (!m_file.flush())
        emit error(m_file.errorString());
    emit flushed();
}

void FileWriteWorker::doClose()
{
    if (m_file.isOpen()) {
        m_file.flush();
        m_file.close();
    }
    emit closed();
}
