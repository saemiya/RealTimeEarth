#ifndef FILEWRITEWORKER_H
#define FILEWRITEWORKER_H

#include <QByteArray>
#include <QFile>
#include <QObject>
#include <QString>

/**
 * 运行在 PersistentThreadFileWriter 的专用线程中，所有槽串行执行。
 */
class FileWriteWorker : public QObject
{
    Q_OBJECT

public:
    explicit FileWriteWorker(QObject *parent = nullptr);

public slots:
    void doOpen(const QString &path, bool append);
    void doWrite(const QByteArray &data);
    /** 写入后立即 flush，便于其它进程/本机列表实时看到文件增长。 */
    void doWriteAndFlush(const QByteArray &data);
    void doFlush();
    void doClose();

signals:
    void opened(bool success, const QString &errorMessage);
    void flushed();
    void closed();
    void error(const QString &errorMessage);

private:
    QFile m_file;
};

#endif // FILEWRITEWORKER_H
