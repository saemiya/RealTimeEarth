#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QDir>
#include "MainWindow.h"

int main(int argc, char *argv[])
{
    // ★ QWebEngine WebGL 支持：忽略 GPU 黑名单 + 启用 WebGL
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--ignore-gpu-blocklist --enable-webgl --disable-gpu-vsync");

    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);

    // 加载全局 QSS 样式
    QString qssPath = QCoreApplication::applicationDirPath() + "/../style.qss";
    QFile qssFile(qssPath);
    if (qssFile.open(QFile::ReadOnly))
    {
        app.setStyleSheet(qssFile.readAll());
        qssFile.close();
        qDebug() << "[样式] 已加载:" << qssPath;
    }
    else
    {
        qWarning() << "[样式] 未找到:" << qssPath;
    }

    qDebug() << "============================================";
    qDebug() << "  Cesium + Qt WebEngine 集成应用";
    qDebug() << "  内嵌 HTTP 服务 + 3D 地球渲染";
    qDebug() << "============================================";

    MainWindow window;
    window.show();

    return app.exec();
}
