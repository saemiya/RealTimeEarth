QT       += core network widgets webenginewidgets websockets

CONFIG   += c++17

# MSVC 编译器：启用 UTF-8 源文件编码支持
msvc: QMAKE_CXXFLAGS += /utf-8

SOURCES += main.cpp \
    AiChatService.cpp \
    HttpServer.cpp \
    WsServer.cpp \
    MainWindow.cpp \
    ReplayController.cpp \
    ReplayDialog.cpp
HEADERS += AiChatService.h \
    HttpServer.h \
    WsServer.h \
    MainWindow.h \
    ReplayController.h \
    ReplayDialog.h
INCLUDEPATH += $$PWD/include
INCLUDEPATH += $$PWD/../../include

TARGET   = GisServer
TEMPLATE = app

# Cesium 静态文件根目录（RealTimeGISMap/Main/）
DEFINES += CESIUM_ROOT=\\\"$$clean_path($$PWD/../../Main)\\\"
