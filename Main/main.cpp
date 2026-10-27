#include "mainwindow.h"
#include "applogger.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QWebEngineProfile>
int main(int argc, char *argv[])
{
    // WebGL: 必须在 QApplication 之前设置
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    // ★ 内存优化：限制 Chromium JS 堆 512MB、单光栅线程、禁用 Shader 磁盘缓存
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--ignore-gpu-blacklist --enable-webgl --max-old-space-size=512 --disable-gpu-program-cache --num-raster-threads=1 --disable-accelerated-2d-canvas --disable-background-networking");

    QApplication a(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("DemoMain"));
    QCoreApplication::setOrganizationName(QStringLiteral("MyLib"));

    AppLogger::install();

    // ★ WebEngine 内存优化：限制 HTTP 缓存大小（默认 50MB → 10MB），使用内存缓存
    {
        QWebEngineProfile *profile = QWebEngineProfile::defaultProfile();
        profile->setHttpCacheType(QWebEngineProfile::MemoryHttpCache);
        profile->setHttpCacheMaximumSize(10 * 1024 * 1024);  // 10 MB
    }

    QFile themeFile(QStringLiteral(":/theme/resources/qss/dark-modern.qss"));
    if (themeFile.open(QIODevice::ReadOnly | QIODevice::Text))
        a.setStyleSheet(QString::fromUtf8(themeFile.readAll()));

    MainWindow w;
    w.showMaximized();
    return a.exec();
}
