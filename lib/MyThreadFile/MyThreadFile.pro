QT -= gui
QT += core concurrent

TEMPLATE = lib
CONFIG += c++11

DEFINES += MYTHREADFILE_LIBRARY
DEFINES += QT_DEPRECATED_WARNINGS

CONFIG += staticlib

SOURCES += \
    filewriteworker.cpp \
    mythreadfile.cpp

HEADERS += \
    MyThreadFile_global.h \
    filewriteworker.h \
    mythreadfile.h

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
        TARGET = MyThreadFiled
    } else {
        TARGET = MyThreadFile
    }
}

unix {
    CONFIG(debug, debug|release) {
        TARGET = MyThreadFiled
    } else {
        TARGET = MyThreadFile
    }
    target.path = /usr/lib
}

!isEmpty(target.path): INSTALLS += target
