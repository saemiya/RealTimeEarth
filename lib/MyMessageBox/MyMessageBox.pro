QT += gui
QT += core widgets

TEMPLATE = lib
CONFIG += c++11

DEFINES += MYMESSAGEBOX_LIBRARY
DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    MyMessageBox.cpp
INCLUDEPATH += $$QTDIR/include

HEADERS += \
    MyMessageBox.h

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
        TARGET = MyMessageBoxd
    } else {
        TARGET = MyMessageBox
    }
}

unix {
    target.path = /usr/lib
}

!isEmpty(target.path): INSTALLS += target
