#ifndef APPLOGGER_H
#define APPLOGGER_H

/** 将 qDebug/qWarning 等重定向到「可执行文件目录/Log/*.log」 */

#include <QString>
class AppLogger
{
public:
    static void install();

    /** 例如 .../DemoMain.exe 同级的 Log 目录 */
    static QString logDirectory();
};

#endif // APPLOGGER_H
