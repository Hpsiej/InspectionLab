QT += widgets network # 使用窗口控件和网络模块。

CONFIG += c++17 # 使用 C++17 标准。

TEMPLATE = app # 当前工程生成应用程序。
TARGET = InspectionLab # 指定应用程序名称。

INCLUDEPATH += $$PWD/src # 允许通过 camera/xxx.h 等路径引用源码头文件。

SOURCES += src/app/main.cpp \ # 程序入口。
    src/camera/cameracontroller.cpp \
    src/camera/rawstreamclient.cpp \
    src/camera/rawstreamworker.cpp \
    src/processing/temperatureframeprocessor.cpp
SOURCES += src/app/mainwindow.cpp # 主窗口实现。
SOURCES += src/network/httpclient.cpp # HTTP 请求实现。
SOURCES += src/camera/rawframeassembler.cpp # RAW 拆包和组帧实现。

HEADERS += src/app/mainwindow.h \ # 主窗口声明。
    src/camera/cameracontroller.h \
    src/camera/rawframe.h \
    src/camera/rawstreamclient.h \
    src/camera/rawstreamworker.h \
    src/core/framequeue.h \
    src/processing/temperatureframeprocessor.h
HEADERS += src/network/httpclient.h # HTTP 请求类声明。
HEADERS += src/camera/cameraendpoints.h # 相机接口地址定义。
HEADERS += src/camera/rawframeassembler.h # RAW 组帧器声明。

FORMS += ui/mainwindow.ui # 由 Qt 的界面编译工具处理此 UI 文件。

qnx: target.path = /tmp/$${TARGET}/bin # 保留原工程的 QNX 安装路径规则。
else: unix:!android: target.path = /opt/$${TARGET}/bin # 保留 Linux 等平台的安装路径规则。
!isEmpty(target.path): INSTALLS += target # 有安装路径时，添加安装目标。