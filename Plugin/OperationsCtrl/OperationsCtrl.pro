QT       += core gui network

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11
CONFIG += plugin

msvc: QMAKE_CXXFLAGS += /utf-8

DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += \
            $$PWD/../../lib/MyPluginCore \
            $$PWD/../../lib/SocketManager \
            $$PWD/../../lib/IniConfig

TARGET = OperationsCtrl
TEMPLATE = lib

SOURCES += \
    operationmainwindow.cpp \
    operationsctrlplugin.cpp \
    leftmenupanel.cpp \
    DataReceivePage.cpp

HEADERS += \
    operationmainwindow.h \
    operationsctrlplugin.h \
    leftmenupanel.h \
    DataReceivePage.h

# ── 依赖库 ──
MYPLUGIN_CORE_ROOT     = $$PWD/../../lib/MyPluginCore
SOCKETMANAGER_ROOT     = $$PWD/../../lib/SocketManager
INICONFIG_ROOT         = $$PWD/../../lib/IniConfig

CONFIG(debug, debug|release) {
    LIBS += -L$$MYPLUGIN_CORE_ROOT/Debug -lMyPluginCored
    LIBS += -L$$SOCKETMANAGER_ROOT/Debug_MSVC -lSocketManager_MSVCd
    LIBS += -L$$INICONFIG_ROOT/Debug -lIniConfigd
} else {
    LIBS += -L$$MYPLUGIN_CORE_ROOT/Release -lMyPluginCore
    LIBS += -L$$SOCKETMANAGER_ROOT/Release_MSVC -lSocketManager_MSVC
    LIBS += -L$$INICONFIG_ROOT/Release -lIniConfig
}

# SocketManager / IniConfig 传递依赖（Npcap + Windows Sockets）
NPCAP_SDK = $$PWD/../../npcapsdk
INCLUDEPATH += $$NPCAP_SDK/Include
LIBS += -L$$NPCAP_SDK/Lib/x64
LIBS += -lwpcap -lPacket
LIBS += ws2_32.lib winmm.lib iphlpapi.lib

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
