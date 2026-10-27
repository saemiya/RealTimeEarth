#include "udprawfilewriter.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <cstring>


constexpr qint64 UdpRawFileWriter::kBufferBytes;
constexpr int UdpRawFileWriter::kBlockBytes;
constexpr int UdpRawFileWriter::kMaxQueuedFullChunks;

UdpRawFileWriter::UdpRawFileWriter(QObject *parent)
    : QObject(parent)
{
}

UdpRawFileWriter::~UdpRawFileWriter()
{
    shutdown();
    QMutexLocker lock(&m_sessionsMutex);
    qDeleteAll(m_sessions);
    m_sessions.clear();
    m_sessionsByPeer.clear();
}

void UdpRawFileWriter::setOutputDir(const QString &dir)
{
    m_outputDir = dir;
    if (!m_outputDir.isEmpty())
        QDir().mkpath(m_outputDir);
}

QString UdpRawFileWriter::sessionKey(quint16 localPort, const QString &peerHost, quint16 peerPort) const
{
    return QStringLiteral("udp:%1:%2:%3").arg(localPort).arg(peerHost).arg(peerPort);
}

QString UdpRawFileWriter::makeOutputPath(quint16 port, const QDateTime &t, qint64 seq) const
{
    const QString dir = m_outputDir.isEmpty()
                            ? QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("FileRsv"))
                            : m_outputDir;
    QDir().mkpath(dir);
    const QString timePart = t.toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    QString full = QDir(dir).filePath(QStringLiteral("p%1_%2_%3.bin").arg(port).arg(timePart).arg(seq));
    int i = 0;
    while (QFile::exists(full))
        full = QDir(dir).filePath(QStringLiteral("p%1_%2_%3_%4.bin").arg(port).arg(timePart).arg(seq).arg(++i));
    return full;
}

QString UdpRawFileWriter::makePartialPath(const QString &fullPath, const QString &tag) const
{
    const QString dir = QFileInfo(fullPath).absolutePath();
    const QString stem = QFileInfo(fullPath).completeBaseName();
    QString path = QDir(dir).filePath(stem + QStringLiteral("_") + tag + QStringLiteral(".bin"));
    int i = 1;
    while (QFile::exists(path))
        path = QDir(dir).filePath(stem + QStringLiteral("_") + tag + QStringLiteral("_") + QString::number(i++) + QStringLiteral(".bin"));
    return path;
}

UdpRawFileWriter::Session *UdpRawFileWriter::ensureSession(quint16 localPort, quint32 peerIpv4, quint16 peerPort)
{
    const quint64 peerKey = (quint64(localPort) << 48) | (quint64(peerIpv4) << 16) | quint64(peerPort);
    if (Session *ex = m_sessionsByPeer.value(peerKey, nullptr))
        return ex;

    auto *s = new Session;
    s->localPort = localPort;
    s->peerIpv4 = peerIpv4;
    s->peerPort = peerPort;
    s->peerHost = QHostAddress(peerIpv4).toString();
    s->key = sessionKey(localPort, s->peerHost, peerPort);
    s->uiTimer.start();
    m_sessions.insert(s->key, s);
    m_sessionsByPeer.insert(peerKey, s);
    emit sigCreateUdpSession(s->key, localPort, s->peerHost, peerPort);
    return s;
}

void UdpRawFileWriter::removeSessionLocked(Session *s)
{
    if (!s)
        return;
    const quint64 peerKey = (quint64(s->localPort) << 48) | (quint64(s->peerIpv4) << 16) | quint64(s->peerPort);
    const QString key = s->key;
    m_sessions.remove(key);
    m_sessionsByPeer.remove(peerKey);
    emit sigUdpRemoveSession(key);
    delete s;
}

void UdpRawFileWriter::ingestUdpDatagram(quint16 localPort, quint32 peerIpv4, quint16 peerPort,
                                         const char *data, int size)
{
    if (!data || size <= 0 || m_shuttingDown.load(std::memory_order_acquire))
        return;

    Session *s = nullptr;
    {
        QMutexLocker lock(&m_sessionsMutex);
        s = ensureSession(localPort, peerIpv4, peerPort);
    }
    if (!s)
        return;

    QMutexLocker slotLock(&s->mutex);
    if (s->receiveStopped)
        return;
    if (!s->hasFirstData) {
        s->hasFirstData = true;
        s->firstDataExact = QDateTime::currentDateTime();
    }
    appendPayloadRaw(s, data, size);
    markProgressDirty(s);
}

void UdpRawFileWriter::ingestUdpBatch(const char *batchData, qint64 batchLen)
{
    if (!batchData || batchLen <= 0 || m_shuttingDown.load(std::memory_order_acquire))
        return;

    qint64 offset = 0;
    quint64 batchPeerKey = 0;
    Session *batchSession = nullptr;
    QMutexLocker *slotLock = nullptr;

    auto releaseSession = [&]() {
        if (batchSession)
            tryEmitProgress(batchSession);
        delete slotLock;
        slotLock = nullptr;
    };

    while (offset + 12 <= batchLen)
    {
        quint16 localPort = 0;
        quint32 peerIpv4 = 0;
        quint16 peerPort = 0;
        quint16 len = 0;
        std::memcpy(&localPort, batchData + offset + 0, 2);
        std::memcpy(&peerIpv4, batchData + offset + 2, 4);
        std::memcpy(&peerPort, batchData + offset + 6, 2);
        std::memcpy(&len, batchData + offset + 8, 2);
        if (len == 0 || offset + 12 + len > batchLen)
            break;

        const quint64 peerKey = (quint64(localPort) << 48) | (quint64(peerIpv4) << 16) | quint64(peerPort);
        if (peerKey != batchPeerKey)
        {
            releaseSession();
            batchPeerKey = peerKey;
            {
                QMutexLocker lock(&m_sessionsMutex);
                batchSession = ensureSession(localPort, peerIpv4, peerPort);
            }
            if (batchSession)
                slotLock = new QMutexLocker(&batchSession->mutex);
        }

        if (batchSession && !batchSession->receiveStopped)
        {
            if (!batchSession->hasFirstData) {
                batchSession->hasFirstData = true;
                batchSession->firstDataExact = QDateTime::currentDateTime();
            }
            appendPayloadRaw(batchSession, batchData + offset + 12, len, false);
        }

        offset += 12 + len;
    }

    releaseSession();
}

void UdpRawFileWriter::appendPayloadRaw(Session *s, const char *data, int size, bool emitProgress)
{
    int offset = 0;
    while (offset < size)
    {
        if (s->blocks.isEmpty() || s->blocks.last().size() >= kBlockBytes)
        {
            s->blocks.append(QByteArray());
            s->blocks.last().reserve(kBlockBytes);
        }

        QByteArray &tail = s->blocks.last();
        const int space = kBlockBytes - tail.size();
        const int chunk = qMin(space, size - offset);
        tail.append(data + offset, chunk);
        s->used += chunk;
        offset += chunk;

        if (s->used >= kBufferBytes)
        {
            if (s->writing)
                enqueueFullChunk(s);
            else
                beginFullWrite(s);
        }
    }
    if (emitProgress)
        tryEmitProgress(s);
}

void UdpRawFileWriter::markProgressDirty(Session *s)
{
    if (!s)
        return;
    if (!s->uiTimer.isValid())
        s->uiTimer.start();
    if (s->uiTimer.elapsed() >= 50 || s->used == kBufferBytes)
        tryEmitProgress(s);
}

QByteArray UdpRawFileWriter::takeBufferedData(Session *s, qint64 bytesToTake)
{
    QByteArray body;
    body.resize(static_cast<int>(bytesToTake));
    qint64 copied = 0;
    while (copied < bytesToTake && !s->blocks.isEmpty())
    {
        QByteArray &front = s->blocks.front();
        const int chunk = static_cast<int>(qMin<qint64>(front.size(), bytesToTake - copied));
        std::memcpy(body.data() + copied, front.constData(), static_cast<size_t>(chunk));
        copied += chunk;
        if (chunk == front.size())
            s->blocks.removeFirst();
        else
            front.remove(0, chunk);
    }
    s->used -= copied;
    if (copied < bytesToTake)
        body.resize(static_cast<int>(copied));
    return body;
}

bool UdpRawFileWriter::enqueueFullChunk(Session *s)
{
    if (s->used < kBufferBytes || s->queuedFullChunks.size() >= kMaxQueuedFullChunks)
        return false;
    QByteArray chunk = takeBufferedData(s, kBufferBytes);
    if (chunk.size() != static_cast<int>(kBufferBytes))
        return false;
    s->queuedFullChunks.enqueue(std::move(chunk));
    return true;
}

void UdpRawFileWriter::beginFullWrite(Session *s)
{
    if (!s || s->writing || s->used < kBufferBytes)
        return;
    QByteArray body = takeBufferedData(s, kBufferBytes);
    if (body.size() != static_cast<int>(kBufferBytes))
        return;
    const QString path = makeOutputPath(s->localPort, s->hasFirstData ? s->firstDataExact : QDateTime::currentDateTime(), ++m_fileSeq);
    startAsyncWrite(s, std::move(body), path, true);
}

void UdpRawFileWriter::beginPartialWrite(Session *s, const QString &reasonTag)
{
    if (!s || s->writing || s->used <= 0)
        return;
    QByteArray body = takeBufferedData(s, s->used);
    if (body.isEmpty())
        return;
    QString path = makeOutputPath(s->localPort, s->hasFirstData ? s->firstDataExact : QDateTime::currentDateTime(), ++m_fileSeq);
    path = makePartialPath(path, reasonTag);
    startAsyncWrite(s, std::move(body), path, false);
}

void UdpRawFileWriter::startAsyncWrite(Session *s, QByteArray body, const QString &path, bool fullChunk)
{
    if (!s || body.isEmpty())
        return;
    s->writing = true;
    emit sigUdpProgress(s->key, fullChunk ? 100 : progressPercentForSession(s), true);
    emit sigUdpStatus(s->key, QString::fromUtf8("正在写入…"));

    auto *writer = new QObject;
    QPointer<QObject> guard(writer);
    const QString key = s->key;
    QThread *thread = QThread::create([body = std::move(body), path]() mutable {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            return;
        f.write(body);
        f.close();
    });
    connect(thread, &QThread::finished, this, [this, key, path, fullChunk, thread, guard]() {
        if (guard)
            guard->deleteLater();
        thread->deleteLater();
        Session *s = nullptr;
        {
            QMutexLocker lock(&m_sessionsMutex);
            s = m_sessions.value(key, nullptr);
        }
        if (!s)
            return;
        bool removeNow = false;
        {
            QMutexLocker slotLock(&s->mutex);
            removeNow = onWriteFinished(s, QString(), fullChunk, path);
        }
        if (removeNow) {
            QMutexLocker lock(&m_sessionsMutex);
            if (Session *rs = m_sessions.value(key, nullptr))
                removeSessionLocked(rs);
        }
    });
    thread->start();
}

void UdpRawFileWriter::tryStartNextQueuedFullWrite(Session *s)
{
    if (!s || s->writing || s->queuedFullChunks.isEmpty())
        return;
    QByteArray next = std::move(s->queuedFullChunks.dequeue());
    const QString path = makeOutputPath(s->localPort, s->hasFirstData ? s->firstDataExact : QDateTime::currentDateTime(), ++m_fileSeq);
    startAsyncWrite(s, std::move(next), path, true);
}

bool UdpRawFileWriter::onWriteFinished(Session *s, const QString &errorMessage, bool, const QString &outputPath)
{
    s->writing = false;
    if (errorMessage.isEmpty()) {
        emit sigUdpSavedFile(outputPath);
        emit sigUdpStatus(s->key, s->receiveStopped ? QString::fromUtf8("已保存") : QString::fromUtf8("接收中"));
    } else {
        emit sigUdpWarning(QString::fromUtf8("写入UDP数据"), errorMessage);
    }

    if (!s->queuedFullChunks.isEmpty()) {
        tryStartNextQueuedFullWrite(s);
        return false;
    }
    if (s->disconnectFlushPending) {
        s->disconnectFlushPending = false;
        if (s->used > 0) {
            beginPartialWrite(s, s->flushPartialTag.isEmpty() ? QStringLiteral("udp_stop") : s->flushPartialTag);
            return false;
        }
        return true;
    }
    tryEmitProgress(s, true);
    return false;
}

void UdpRawFileWriter::prepareStopLocalPort(quint16 localPort)
{
    QMutexLocker lock(&m_sessionsMutex);
    for (Session *s : m_sessions) {
        if (s && s->localPort == localPort) {
            QMutexLocker slotLock(&s->mutex);
            s->receiveStopped = true;
            emit sigUdpStatus(s->key, QString::fromUtf8("正在保存…"));
        }
    }
}

void UdpRawFileWriter::flushLocalPort(quint16 localPort)
{
    requestFlushPortAndWait(localPort);
}

void UdpRawFileWriter::requestFlushPortAndWait(quint16 localPort)
{
    QStringList keys;
    {
        QMutexLocker lock(&m_sessionsMutex);
        for (Session *s : m_sessions)
            if (s && s->localPort == localPort)
                keys.append(s->key);
    }

    for (const QString &key : keys) {
        Session *s = nullptr;
        {
            QMutexLocker lock(&m_sessionsMutex);
            s = m_sessions.value(key, nullptr);
        }
        if (!s)
            continue;
        bool removeNow = false;
        {
            QMutexLocker slotLock(&s->mutex);
            removeNow = applyEndFlush(s, QStringLiteral("udp_stop"));
        }
        if (removeNow) {
            QMutexLocker lock(&m_sessionsMutex);
            if (Session *rs = m_sessions.value(key, nullptr))
                removeSessionLocked(rs);
        }
    }
}

bool UdpRawFileWriter::applyEndFlush(Session *s, const QString &partialReasonTag)
{
    s->flushPartialTag = partialReasonTag;
    s->disconnectFlushPending = true;
    if (!s->writing) {
        if (!s->queuedFullChunks.isEmpty()) {
            tryStartNextQueuedFullWrite(s);
            return false;
        }
        if (s->used > 0) {
            beginPartialWrite(s, partialReasonTag);
            return false;
        }
        s->disconnectFlushPending = false;
        return true;
    }
    return false;
}

void UdpRawFileWriter::waitSessionWritesFinished(const QString &key)
{
    for (int i = 0; i < 60000; ++i) {
        bool done = false;
        {
            QMutexLocker lock(&m_sessionsMutex);
            Session *s = m_sessions.value(key, nullptr);
            if (!s)
                done = true;
            else {
                QMutexLocker slotLock(&s->mutex);
                done = !s->writing && !s->disconnectFlushPending;
            }
        }
        if (done)
            return;
        QEventLoop loop;
        QTimer::singleShot(5, &loop, &QEventLoop::quit);
        loop.exec();
    }
}

void UdpRawFileWriter::shutdown()
{
    m_shuttingDown.store(true, std::memory_order_release);
    QList<quint16> ports;
    {
        QMutexLocker lock(&m_sessionsMutex);
        for (Session *s : m_sessions)
            if (s && !ports.contains(s->localPort))
                ports.append(s->localPort);
    }
    for (quint16 port : ports)
        requestFlushPortAndWait(port);
}

int UdpRawFileWriter::progressPercentForSession(const Session *s) const
{
    if (!s)
        return 0;
    return static_cast<int>(qMin<qint64>(100, (s->used % kBufferBytes) * 100 / kBufferBytes));
}

void UdpRawFileWriter::tryEmitProgress(Session *s, bool force)
{
    if (!s)
        return;
    if (!force && s->uiTimer.elapsed() < 50 && s->used - s->lastUiBytes < 512 * 1024)
        return;
    s->lastUiBytes = s->used;
    s->uiTimer.restart();
    emit sigUdpProgress(s->key, progressPercentForSession(s), s->writing || !s->queuedFullChunks.isEmpty());
}
