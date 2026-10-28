# ===============================
# DemoMain.pro
# ===============================

QT += core widgets charts network concurrent webenginewidgets
TEMPLATE = app
CONFIG += c++11
msvc: QMAKE_CXXFLAGS += /utf-8

TARGET = DemoMain
DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    applogger.cpp

HEADERS += \
    mainwindow.h \
    applogger.h

RESOURCES += \
    resources.qrc

# ===============================
# Include Paths
# ===============================
INCLUDEPATH += $$PWD/../lib/MyPluginCore
INCLUDEPATH += $$PWD/../lib/IniConfig
INCLUDEPATH += $$PWD/../lib/MyCustomWidget
INCLUDEPATH += $$PWD/../lib/MyMessageBox
INCLUDEPATH += $$PWD/../npcapsdk/Include

# ===============================
# Library Paths
# ===============================
MYPLUGIN_CORE_ROOT = $$PWD/../lib/MyPluginCore
MYINICONFIG_ROOT   = $$PWD/../lib/IniConfig
MYCUSTOMWIDGET_ROOT= $$PWD/../lib/MyCustomWidget
MYMESSAGEBOX_ROOT  = $$PWD/../lib/MyMessageBox

CONFIG(debug, debug|release) {
    MYPLUGIN_CORE_BUILD = $$MYPLUGIN_CORE_ROOT/Debug
    MYINICONFIG_BUILD   = $$MYINICONFIG_ROOT/Debug
    MYCUSTOMWIDGET_BUILD= $$MYCUSTOMWIDGET_ROOT/Debug
    MYMESSAGEBOX_BUILD  = $$MYMESSAGEBOX_ROOT/Debug
    MYPLUGIN_CORE_DLL   = MyPluginCored.dll
    MYMESSAGEBOX_DLL    = MyMessageBoxd.dll
    MYCUSTOMWIDGET_DLL  = MyCustomWidget.dll
} else {
    MYPLUGIN_CORE_BUILD = $$MYPLUGIN_CORE_ROOT/Release
    MYINICONFIG_BUILD   = $$MYINICONFIG_ROOT/Release
    MYCUSTOMWIDGET_BUILD= $$MYCUSTOMWIDGET_ROOT/Release
    MYMESSAGEBOX_BUILD  = $$MYMESSAGEBOX_ROOT/Release
    MYPLUGIN_CORE_DLL   = MyPluginCore.dll
    MYMESSAGEBOX_DLL    = MyMessageBox.dll
    MYCUSTOMWIDGET_DLL  = MyCustomWidget.dll
}

# ===============================
# Libraries (MSVC)
# ===============================
win32:!win32-g++ {
    CONFIG(debug, debug|release) {
        LIBS += -L$$MYPLUGIN_CORE_BUILD -lMyPluginCored
        LIBS += -L$$MYINICONFIG_BUILD -lIniConfigd
        LIBS += -L$$MYCUSTOMWIDGET_BUILD -lMyCustomWidget
        LIBS += -L$$MYMESSAGEBOX_BUILD -lMyMessageBoxd
    } else {
        LIBS += -L$$MYPLUGIN_CORE_BUILD -lMyPluginCore
        LIBS += -L$$MYINICONFIG_BUILD -lIniConfig
        LIBS += -L$$MYCUSTOMWIDGET_BUILD -lMyCustomWidget
        LIBS += -L$$MYMESSAGEBOX_BUILD -lMyMessageBox
    }

    NPCAP_SDK = $$PWD/../npcapsdk
    INCLUDEPATH += $$NPCAP_SDK/Include
    LIBS += -L$$NPCAP_SDK/Lib/x64
    LIBS += -lwpcap -lPacket
    LIBS += ws2_32.lib winmm.lib
}

# ===============================
# Libraries (MinGW)
# ===============================
win32-g++ {
    CONFIG(debug, debug|release) {
        LIBS += -L$$MYPLUGIN_CORE_BUILD -lMyPluginCored
        LIBS += -L$$MYINICONFIG_BUILD   -lIniConfigd
        LIBS += -L$$MYCUSTOMWIDGET_BUILD -lMyCustomWidget
        LIBS += -L$$MYMESSAGEBOX_BUILD   -lMyMessageBoxd
    } else {
        LIBS += -L$$MYPLUGIN_CORE_BUILD -lMyPluginCore
        LIBS += -L$$MYINICONFIG_BUILD   -lIniConfig
        LIBS += -L$$MYCUSTOMWIDGET_BUILD -lMyCustomWidget
        LIBS += -L$$MYMESSAGEBOX_BUILD   -lMyMessageBox
    }

    NPCAP_SDK = $$PWD/../npcapsdk
    LIBS += -L$$NPCAP_SDK/Lib/mingw64
    LIBS += -lwpcap -lPacket
    LIBS += -lws2_32 -lwinmm
}

# ===============================
# Build directories
# ===============================
CONFIG(debug, debug|release) {
    DESTDIR = $$OUT_PWD/Debug
    OBJECTS_DIR = $$OUT_PWD/Debug/obj
    MOC_DIR = $$OUT_PWD/Debug/moc
} else {
    DESTDIR = $$OUT_PWD/Release
    OBJECTS_DIR = $$OUT_PWD/Release/obj
    MOC_DIR = $$OUT_PWD/Release/moc
}

# ===============================
# Post link: Copy dependent DLLs to exe dir, plugin DLLs handled by Plugin project
# ===============================
win32 {
    QMAKE_POST_LINK += copy /Y $$shell_path($$MYPLUGIN_CORE_BUILD/$$MYPLUGIN_CORE_DLL) $$shell_path($$DESTDIR) &&
    QMAKE_POST_LINK += copy /Y $$shell_path($$MYCUSTOMWIDGET_BUILD/$$MYCUSTOMWIDGET_DLL) $$shell_path($$DESTDIR) &&
    QMAKE_POST_LINK += copy /Y $$shell_path($$MYMESSAGEBOX_BUILD/$$MYMESSAGEBOX_DLL) $$shell_path($$DESTDIR) &&

    CONFIG_DIR  = $$shell_path($$DESTDIR/Config)
    QMAKE_POST_LINK += if not exist $$CONFIG_DIR mkdir $$CONFIG_DIR &&
    QMAKE_POST_LINK += copy /Y $$shell_path($$PWD/Config/IniConfig.ini) $$CONFIG_DIR &&

    # GisServer 通过 Qt SQL/ODBC 读取辐射源特征和图片，运行目录也需要驱动文件。
    CONFIG(debug, debug|release) {
        SQL_DLL = Qt5Sqld.dll
        ODBC_DLL = qsqlodbcd.dll
    } else {
        SQL_DLL = Qt5Sql.dll
        ODBC_DLL = qsqlodbc.dll
    }
    SQL_DRIVER_DIR = $$shell_path($$DESTDIR/sqldrivers)
    QMAKE_POST_LINK += copy /Y $$shell_path($$[QT_INSTALL_BINS]/$$SQL_DLL) $$shell_path($$DESTDIR) &&
    QMAKE_POST_LINK += if not exist $$SQL_DRIVER_DIR mkdir $$SQL_DRIVER_DIR &&
    QMAKE_POST_LINK += copy /Y $$shell_path($$[QT_INSTALL_PLUGINS]/sqldrivers/$$ODBC_DLL) $$SQL_DRIVER_DIR &&

}

# ===============================
# Windeployqt for runtime dependencies
# ===============================
win32 {
    WINDEPLOYQT = $$shell_path($$[QT_INSTALL_BINS]/windeployqt.exe)
    QMAKE_POST_LINK += $$quote(if exist \"$$WINDEPLOYQT\" \"$$WINDEPLOYQT\" --no-translations --compiler-runtime --webengine \"$$shell_path($$DESTDIR/$${TARGET}.exe)\") &&

    # Qt 5.12 windeployqt --webengine does NOT deploy QtWebEngineProcess.exe
    # or the resources directory, both of which are required by QWebEngineView.
    # Manually copy them from the Qt installation.
    QMAKE_POST_LINK += $$quote(copy /Y \"$$shell_path($$[QT_INSTALL_BINS]/QtWebEngineProcess.exe)\" \"$$shell_path($$DESTDIR)\" > nul) &&
    QMAKE_POST_LINK += $$quote(if not exist \"$$shell_path($$DESTDIR/resources)\" mkdir \"$$shell_path($$DESTDIR/resources)\") &&
    QMAKE_POST_LINK += $$quote(copy /Y \"$$shell_path($$[QT_INSTALL_PREFIX]/resources/icudtl.dat)\" \"$$shell_path($$DESTDIR/resources)\" > nul) &&
    QMAKE_POST_LINK += $$quote(copy /Y \"$$shell_path($$[QT_INSTALL_PREFIX]/resources/qtwebengine_*.pak)\" \"$$shell_path($$DESTDIR/resources)\" > nul) &&
    QMAKE_POST_LINK += $$quote(if not exist \"$$shell_path($$DESTDIR/translations/qtwebengine_locales)\" mkdir \"$$shell_path($$DESTDIR/translations/qtwebengine_locales)\") &&
    QMAKE_POST_LINK += $$quote(copy /Y \"$$shell_path($$[QT_INSTALL_PREFIX]/translations/qtwebengine_locales/*.pak)\" \"$$shell_path($$DESTDIR/translations/qtwebengine_locales)\" > nul)
}
