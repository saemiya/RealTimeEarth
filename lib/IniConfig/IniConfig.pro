QT -= gui
QT += core
TEMPLATE = lib
CONFIG += staticlib

CONFIG += c++11
DEFINES += QT_DEPRECATED_WARNINGS
DEFINES += INICONFIG_LIBRARY
DEFINES += INICONFIG_STATIC

INCLUDEPATH += $$QTDIR/include
# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    iniconfig.cpp

HEADERS += \
    IniConfig_global.h \
    iniconfig.h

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
        TARGET = IniConfigd
    } else {
        TARGET = IniConfig
    }
}

# Default rules for deployment.
unix {
    target.path = /usr/lib
}

!isEmpty(target.path): INSTALLS += target