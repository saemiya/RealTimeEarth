QT       += core network
CONFIG   += c++17 console
CONFIG   -= app_bundle

TARGET   = TestSender
TEMPLATE = app

INCLUDEPATH += $$PWD/..

SOURCES += main.cpp
HEADERS += TargetStruct.h
