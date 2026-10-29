QT       += core network widgets webenginewidgets websockets sql concurrent

CONFIG   += c++17
CONFIG   += plugin          # 浣滀负鎻掍欢缂栬瘧

# MSVC 缂栬瘧鍣細鍚敤 UTF-8 婧愭枃浠剁紪鐮佹敮鎸?
msvc: QMAKE_CXXFLAGS += /utf-8

SOURCES += \
    AiChatService.cpp \
    GisServerPlugin.cpp \
    HttpServer.cpp \
    RadiationFileImporter.cpp \
    RadiationAiClassifier.cpp \
    RadiationBackendConfig.cpp \
    RadiationWorkflowHttp.cpp \
    KeepTrackFetcher.cpp \
    ReplayController.cpp \
    ReplayDialog.cpp \
    UdpRecorder.cpp \
    WsServer.cpp \
    TargetManager.cpp \
    AddDeviceDialog.cpp \
    DeviceManagerDialog.cpp \
    MainWindow.cpp \
    TaskPanel.cpp \
    TcpServer.cpp \
    UdpSocket.cpp \
    SocketManagerNew.cpp
HEADERS += \
    AiChatService.h \
    GisServerPlugin.h \
    HttpServer.h \
    RadiationFileImporter.h \
    RadiationAiClassifier.h \
    RadiationBackendConfig.h \
    KeepTrackFetcher.h \
    ReplayController.h \
    ReplayDialog.h \
    UdpRecorder.h \
    WsServer.h \
    TargetManager.h \
    AddDeviceDialog.h \
    DeviceManagerDialog.h \
    MainWindow.h \
    TaskPanel.h \
    TcpServer.h \
    UdpSocket.h \
    SocketManagerNew.h
INCLUDEPATH += $$PWD/include \
               $$PWD/TestSender \
               $$PWD/../../lib/MyPluginCore\
               $$PWD/../../lib/RealtimeGisMap \
               $$PWD/../../include

TARGET   = GisServer
TEMPLATE = lib

# 閾炬帴 MyPluginCore锛堟彃浠舵帴鍙?+ 娑堟伅鎬荤嚎锛?
MYPLUGIN_CORE_ROOT = $$PWD/../../lib/MyPluginCore
REALTIME_GIS_DB_ROOT = $$PWD/../../lib/RealtimeGisMap
CONFIG(debug, debug|release) {
    LIBS += -L$$MYPLUGIN_CORE_ROOT/Debug -lMyPluginCored \
            -L$$REALTIME_GIS_DB_ROOT/Debug -lRealtimeGisMapd
} else {
    LIBS += -L$$MYPLUGIN_CORE_ROOT/Release -lMyPluginCore \
            -L$$REALTIME_GIS_DB_ROOT/Release -lRealtimeGisMap
}

# Cesium 闈欐€佹枃浠舵牴鐩綍
DEFINES += CESIUM_ROOT=\\\"$$clean_path($$PWD/../../Main)\\\"

# 鎻掍欢杈撳嚭鐩綍
CONFIG(debug, debug|release) {
    DESTDIR = $$OUT_PWD
} else {
    DESTDIR = $$OUT_PWD
}

# 鏋勫缓鍚庡鍒?DLL 鍒?Main/{release|debug}/plugins/ 鐩綍锛堜緵 QPluginLoader 鍔犺浇锛?
win32 {
    CONFIG(debug, debug|release) {
        PLUGIN_DEST = $$OUT_PWD/../../Main/Debug/plugins
    } else {
        PLUGIN_DEST = $$OUT_PWD/../../Main/Release/plugins
    }
    PLUGIN_DEST = $$clean_path($$PLUGIN_DEST)
    SRC_DLL = $$shell_path($$DESTDIR/$${TARGET}.dll)
    DST_DIR = $$shell_path($$PLUGIN_DEST)

    QMAKE_POST_LINK += $$quote(cmd /c "if not exist $$DST_DIR mkdir $$DST_DIR & echo [GisSvr] $$SRC_DLL -^> $$DST_DIR & copy /Y $$SRC_DLL $$DST_DIR")
}

RESOURCES += \
    res.qrc

