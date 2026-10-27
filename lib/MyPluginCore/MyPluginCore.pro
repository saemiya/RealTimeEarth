QT -= gui
QT += core

TEMPLATE = lib
CONFIG += c++11

DEFINES += MYPLUGINCORE_LIBRARY
DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    pluginmessagebus.cpp

HEADERS += \
    myplugincore_global.h \
    plugininterface.h \
    pluginmessagebus.h

CONFIG(debug, debug|release) {
    DESTDIR = $$PWD/Debug
    OBJECTS_DIR = $$PWD/Debug/obj
    MOC_DIR = $$PWD/Debug/moc
} else {
    DESTDIR = $$PWD/Release
    OBJECTS_DIR = $$PWD/Release/obj
    MOC_DIR = $$PWD/Release/moc
}

win32 {
    CONFIG(debug, debug|release) {
        TARGET = MyPluginCored
    } else {
        TARGET = MyPluginCore
    }
}

# Linux 安装目录
unix {
    target.path = /usr/lib
}

!isEmpty(target.path): INSTALLS += targetc