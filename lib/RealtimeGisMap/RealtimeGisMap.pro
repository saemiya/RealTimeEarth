QT -= gui
QT += core sql

TEMPLATE = lib
CONFIG += c++11 staticlib
DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += realtimegismapdatabase.cpp
HEADERS += realtimegismapdatabase.h

CONFIG(debug, debug|release) {
    DESTDIR = $$PWD/Debug
    OBJECTS_DIR = $$PWD/Debug/obj
    TARGET = RealtimeGisMapd
} else {
    DESTDIR = $$PWD/Release
    OBJECTS_DIR = $$PWD/Release/obj
    TARGET = RealtimeGisMap
}
