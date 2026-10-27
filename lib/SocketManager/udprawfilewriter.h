#ifndef UDPRAWFILEWRITER_H
#define UDPRAWFILEWRITER_H

#include "IUdpReceiveSink.h"
#include "SocketManager_global.h"

#include <QByteArray>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QVector>
#include <atomic>

class SOCKETMANAGER_EXPORT UdpRawFileWriter final : public QObject, public IUdpReceiveSink
{
    Q_OBJECT

public:
    explicit UdpRawFileWriter(QObject *parent = nullptr);
    ~UdpRawFileWriter() override;

    void setOutputDir(const QString &dir);

    void ingestUdpDatagram(quint16 localPort, quint32 peerIpv4, quint16 peerPort,
                           const char *data, int size) override;
    void ingestUdpBatch(const char *batchData, qint64 batchLen) override;
    void flushLocalPort(quint16 localPort) override;

public slots:
    void prepareStopLocalPort(quint16 localPort);
    void requestFlushPortAndWait(quint16 localPort);
    void shutdown();

signals:
    void sigCreateUdpSession(const QString &sessionKey, quint16 localPort, const QString &peerHost, quint16 peerPort);
    void sigUdpProgress(const QString &sessionKey, int percent, bool writing);
    void sigUdpStatus(const QString &sessionKey, const QString &text);
    void sigUdpSavedFile(const QString &absolutePath);
    void sigUdpRemoveSession(const QString &sessionKey);
    void sigUdpWarning(const QString &title, const QString &message);

private:
    struct Session
    {
        QString key;
        quint16 localPort = 0;
        quint32 peerIpv4 = 0;
        quint16 peerPort = 0;
        QString peerHost;

        QVector<QByteArray> blocks;
        qint64 used = 0;
        bool writing = false;
        QQueue<QByteArray> queuedFullChunks;

        QDateTime firstDataExact;
        bool hasFirstData = false;
        bool receiveStopped = false;
        bool disconnectFlushPending = false;
        QString flushPartialTag;

        qint64 lastUiBytes = 0;
        QElapsedTimer uiTimer;
        QMutex mutex;
    };

    static constexpr qint64 kBufferBytes = 1024LL * 1024LL * 1024LL;
    static constexpr int kBlockBytes = 4 * 1024 * 1024;
    static constexpr int kMaxQueuedFullChunks = 16;

    QString sessionKey(quint16 localPort, const QString &peerHost, quint16 peerPort) const;
    QString makeOutputPath(quint16 port, const QDateTime &t, qint64 seq) const;
    QString makePartialPath(const QString &fullPath, const QString &tag) const;
    Session *ensureSession(quint16 localPort, quint32 peerIpv4, quint16 peerPort);
    void removeSessionLocked(Session *s);
    void appendPayloadRaw(Session *s, const char *data, int size, bool emitProgress = true);
    QByteArray takeBufferedData(Session *s, qint64 bytesToTake);
    bool enqueueFullChunk(Session *s);
    void beginFullWrite(Session *s);
    void beginPartialWrite(Session *s, const QString &reasonTag);
    void startAsyncWrite(Session *s, QByteArray body, const QString &path, bool fullChunk);
    void tryStartNextQueuedFullWrite(Session *s);
    bool applyEndFlush(Session *s, const QString &partialReasonTag);
    bool onWriteFinished(Session *s, const QString &errorMessage, bool wasFull, const QString &outputPath);
    void waitSessionWritesFinished(const QString &sessionKey);
    void tryEmitProgress(Session *s, bool force = false);
    int progressPercentForSession(const Session *s) const;
    void markProgressDirty(Session *s);

    QString m_outputDir;
    qint64 m_fileSeq = 0;
    QMutex m_sessionsMutex{QMutex::Recursive};
    QHash<QString, Session *> m_sessions;
    QHash<quint64, Session *> m_sessionsByPeer;
    std::atomic<bool> m_shuttingDown{false};
};

#endif // UDPRAWFILEWRITER_H
