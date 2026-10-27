#include "applogger.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <cstdio>

namespace {

QMutex g_logMutex;
QFile *g_logFile = nullptr;

const char *msgTypeTag(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return "DBG";
    case QtInfoMsg:
        return "INF";
    case QtWarningMsg:
        return "WRN";
    case QtCriticalMsg:
        return "CRT";
    case QtFatalMsg:
        return "FTL";
    }
    return "???";
}

void fileMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz"));
    QString line = QStringLiteral("%1 [%2] %3").arg(ts, QString::fromLatin1(msgTypeTag(type)), msg);

    if (context.file && context.line > 0)
        line += QStringLiteral(" (%1:%2)").arg(QString::fromUtf8(context.file), QString::number(context.line));

    const QByteArray localLine = line.toLocal8Bit();
    fprintf(stderr, "%s\n", localLine.constData());

    QMutexLocker lock(&g_logMutex);
    if (!g_logFile || !g_logFile->isOpen())
        return;

    g_logFile->write(line.toUtf8());
    g_logFile->write("\n");
    g_logFile->flush();

    if (type == QtFatalMsg)
        abort();
}

} // namespace

QString AppLogger::logDirectory()
{
    QString root;
    if (QCoreApplication::instance())
        root = QCoreApplication::applicationDirPath();
    return QDir(root).filePath(QStringLiteral("Log"));
}

void AppLogger::install()
{
    const QString dir = AppLogger::logDirectory();
    QDir().mkpath(dir);

    const QString appName = QCoreApplication::applicationName().isEmpty()
                                ? QStringLiteral("App")
                                : QCoreApplication::applicationName();
    const QString fileName =
        QStringLiteral("%1_%2.log")
            .arg(appName, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QString path = QDir(dir).filePath(fileName);

    auto *file = new QFile(path);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        fprintf(stderr, "AppLogger: cannot open log file: %s\n", path.toLocal8Bit().constData());
        delete file;
    } else {
        g_logFile = file;
        const QString intro = QStringLiteral("=== Log started %1 exeDir=%2 ===\n")
                                  .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
                                       QCoreApplication::applicationDirPath());
        g_logFile->write(intro.toUtf8());
        g_logFile->flush();
        fprintf(stderr, "AppLogger: writing to %s\n", path.toLocal8Bit().constData());
    }

    qInstallMessageHandler(fileMessageHandler);
}
