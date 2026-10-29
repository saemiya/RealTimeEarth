QT -= gui
QT += core sql

TEMPLATE = lib
CONFIG += c++11 staticlib
msvc: QMAKE_CXXFLAGS += /utf-8
DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += $$PWD/../../include
SOURCES += realtimegismapdatabase.cpp radiationworkflowdatabase.cpp
HEADERS += realtimegismapdatabase.h $$PWD/../../include/RealtimeGisMapTypes.h $$PWD/../../include/RadiationWorkflowTypes.h

CONFIG(debug, debug|release) {
    DESTDIR = $$PWD/Debug
    OBJECTS_DIR = $$PWD/Debug/obj
    TARGET = RealtimeGisMapd
} else {
    DESTDIR = $$PWD/Release
    OBJECTS_DIR = $$PWD/Release/obj
    TARGET = RealtimeGisMap
}
