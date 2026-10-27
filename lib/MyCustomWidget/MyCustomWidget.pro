QT -= gui
QT += core widgets charts

TEMPLATE = lib
CONFIG += c++11 dll        # ✅ 必须 DLL

TARGET = MyCustomWidget

DEFINES += MYCUSTOMWIDGET_LIBRARY
DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    MyCard/MyChard.cpp \
    MyCharts/ZoomChartView.cpp \
    MyCharts/IqCurveChartView.cpp \
    MyCharts/myradarview.cpp \
    MyCharts/minechart.cpp \
    MyTableViw/mytableview.cpp \
    MyTableViw/mydisplaytableview.cpp \
    mycustomwidget.cpp

HEADERS += \
    MyCard/MyChard.h \
    MyCharts/ZoomChartView.h \
    MyCharts/IqCurveChartView.h \
    MyCharts/myradarview.h \
    MyCharts/minechart.h \
    MyCustomWidget_global.h \
    MyTableViw/mytableview.h \
    MyTableViw/mydisplaytableview.h \
    mycustomwidget.h

unix {
    QMAKE_CXXFLAGS += -fPIC
}

# 与 SocketManager 等子工程一致：输出到源码树 Lib/MyCustomWidget/{Debug|Release}，
# 便于 Plugin 中 $$MYCUSTOMWIDGET_ROOT/Release 在影子构建下仍能链到最新 .lib/.dll。
CONFIG(debug, debug|release) {
    DESTDIR = $$PWD/Debug
    OBJECTS_DIR = $$OUT_PWD/Debug/obj
    MOC_DIR = $$OUT_PWD/Debug/moc
} else {
    DESTDIR = $$PWD/Release
    OBJECTS_DIR = $$OUT_PWD/Release/obj
    MOC_DIR = $$OUT_PWD/Release/moc
}
