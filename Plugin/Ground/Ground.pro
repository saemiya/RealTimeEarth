QT       += core gui webenginewidgets network

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11
CONFIG += plugin

msvc: QMAKE_CXXFLAGS += /utf-8

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += \
            $$PWD/../../lib/MyPluginCore \
            $$PWD/../../include

TARGET = GroundPlugin
TEMPLATE = lib
# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    dataparsetool.cpp \
    groundplugin.cpp \
    mainwindow.cpp \
    leftmenupanel.cpp \
    DataParsePage.cpp \
    CesiumParseView.cpp

HEADERS += \
    dataparsetool.h \
    groundplugin.h \
    mainwindow.h \
    leftmenupanel.h \
    DataParsePage.h \
    CesiumParseView.h

MYPLUGIN_CORE_ROOT = $$PWD/../../lib/MyPluginCore
CONFIG(debug, debug|release) {
    LIBS += -L$$MYPLUGIN_CORE_ROOT/Debug -lMyPluginCored
} else {
    LIBS += -L$$MYPLUGIN_CORE_ROOT/Release -lMyPluginCore
}

# 插件输出目录
CONFIG(debug, debug|release) {
    DESTDIR = $$OUT_PWD
} else {
    DESTDIR = $$OUT_PWD
}

# 构建后复制 DLL 到 Main/{release|debug}/plugins/ 目录
win32 {
    CONFIG(debug, debug|release) {
        PLUGIN_DEST = $$OUT_PWD/../../Main/Debug/plugins
    } else {
        PLUGIN_DEST = $$OUT_PWD/../../Main/Release/plugins
    }
    PLUGIN_DEST = $$clean_path($$PLUGIN_DEST)

    SRC_DLL = $$shell_path($$clean_path($$DESTDIR/$${TARGET}.dll))
    DST_DIR = $$shell_path($$PLUGIN_DEST)

    # 确保目标目录存在并复制 DLL
    QMAKE_POST_LINK += $$quote(if not exist $$DST_DIR mkdir $$DST_DIR & $$QMAKE_COPY $$SRC_DLL $$DST_DIR)
}

# 显式生成 CesiumParseView.moc（内嵌 Q_OBJECT 类需要）
CONFIG(debug, debug|release) {
    MOC_DEST = $$OUT_PWD/debug
} else {
    MOC_DEST = $$OUT_PWD/release
}
moc_parseview.target = $$MOC_DEST/CesiumParseView.moc
moc_parseview.commands = $$QMAKE_MOC $$PWD/CesiumParseView.cpp -o $$MOC_DEST/CesiumParseView.moc
moc_parseview.depends = $$PWD/CesiumParseView.cpp
QMAKE_EXTRA_TARGETS += moc_parseview
PRE_TARGETDEPS += $$MOC_DEST/CesiumParseView.moc

# Default rules for deployment.
#qnx: target.path = /tmp/$${TARGET}/bin
#else: unix:!android: target.path = /opt/$${TARGET}/bin
#!isEmpty(target.path): INSTALLS += target
