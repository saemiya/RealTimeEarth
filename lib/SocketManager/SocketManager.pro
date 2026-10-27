QT -= gui
QT += core network

TEMPLATE = lib
CONFIG += c++11

msvc: QMAKE_CXXFLAGS += /utf-8

DEFINES += SOCKETMANAGER_LIBRARY
DEFINES += QT_DEPRECATED_WARNINGS

CONFIG += staticlib

INCLUDEPATH += $$PWD/../IniConfig

SOURCES += \
    ../IniConfig/iniconfig.cpp \
    TCPClient/tcpclient.cpp \
    TCPServer/TCPServer.cpp \
    UDPSocket/UdpSocket.cpp \
    UDPSocket/UdpPcapReceiver.cpp \
    socketmanager.cpp \
    udprawfilewriter.cpp

HEADERS += \
    IUdpReceiveSink.h \
    UDPSocket/UdpSocket.h \
    UDPSocket/UdpPcapReceiver.h \
    UDPSocket/riowinsock.h \
    SocketManager_global.h \
    TCPClient/tcpclient.h \
    TCPServer/TCPServer.h \
    socketmanager.h \
    udprawfilewriter.h \
    udprecvconfig.h

# ── 输出目录（MinGW / MSVC 分离） ──
msvc {
    CONFIG(debug, debug|release) {
        DESTDIR = $$PWD/Debug_MSVC
        OBJECTS_DIR = $$PWD/Debug_MSVC/obj
        MOC_DIR = $$PWD/Debug_MSVC/moc
    } else {
        DESTDIR = $$PWD/Release_MSVC
        OBJECTS_DIR = $$PWD/Release_MSVC/obj
        MOC_DIR = $$PWD/Release_MSVC/moc
    }
} else {
    CONFIG(debug, debug|release) {
        DESTDIR = $$PWD/Debug
        OBJECTS_DIR = $$PWD/Debug/obj
        MOC_DIR = $$PWD/Debug/moc
    } else {
        DESTDIR = $$PWD/Release
        OBJECTS_DIR = $$PWD/Release/obj
        MOC_DIR = $$PWD/Release/moc
    }
}

win32 {

    # ── MSVC 分支 ──
    msvc {
        CONFIG(debug, debug|release) {
            TARGET = SocketManager_MSVCd
        } else {
            TARGET = SocketManager_MSVC
        }
        NPCAP_SDK = $$PWD/../../npcapsdk
        INCLUDEPATH += $$NPCAP_SDK/Include
        LIBS += -L$$NPCAP_SDK/Lib/x64
        LIBS += -lwpcap -lPacket
        LIBS += ws2_32.lib winmm.lib iphlpapi.lib
    }

    # ── MinGW 分支 ──
    win32-g++ {
        CONFIG(debug, debug|release) {
            TARGET = SocketManagerd
        } else {
            TARGET = SocketManager
        }
        NPCAP_SDK = $$PWD/../../npcapsdk
        INCLUDEPATH += $$NPCAP_SDK/Include
        LIBS += -L$$NPCAP_SDK/Lib/mingw64
        LIBS += -lwpcap -lPacket
        LIBS += -lws2_32 -lwinmm
    }

}

unix {
    target.path = /usr/lib
}
!isEmpty(target.path): INSTALLS += target
