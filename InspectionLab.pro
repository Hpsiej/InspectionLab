QT += core gui widgets network concurrent

CONFIG += c++17 utf8_source
QMAKE_CXXFLAGS += -Wall -Wextra
win32: LIBS += -ldwmapi
TEMPLATE = app
TARGET = InspectionLab

INCLUDEPATH += $$PWD/src

GENERATED_ROOT = $$OUT_PWD/generated
UI_DIR         = $$GENERATED_ROOT/inspection_ui
MOC_DIR        = $$GENERATED_ROOT/moc
OBJECTS_DIR    = $$GENERATED_ROOT/obj
INCLUDEPATH   += $$GENERATED_ROOT

SOURCES += \
    src/algorithms/thermal/temperatureconverter.cpp \
    src/algorithms/thermal/thermalpalette.cpp \
    src/algorithms/thermal/thermalrenderer.cpp \
    src/app/application.cpp \
    src/app/main.cpp \
    src/core/log/logger.cpp \
    src/core/stream/latestframestore.cpp \
    src/devices/camera/cameralutclient.cpp \
    src/devices/camera/cameraservice.cpp \
    src/devices/camera/httpclient.cpp \
    src/devices/camera/rawframeassembler.cpp \
    src/devices/camera/rawstreamreceiver.cpp \
    src/ui/mainwindow.cpp \
    src/ui/widgets/logpanel.cpp \
    src/ui/widgets/temperaturelegend.cpp \
    src/workflows/previewcontroller.cpp

HEADERS += \
    src/algorithms/thermal/temperatureconverter.h \
    src/algorithms/thermal/thermalpalette.h \
    src/algorithms/thermal/thermalrenderer.h \
    src/app/application.h \
    src/core/log/logger.h \
    src/core/memory/alignedbuffer.h \
    src/core/memory/objectpool.h \
    src/core/stream/latestframestore.h \
    src/core/types/rawframe.h \
    src/core/types/temperaturelut.h \
    src/devices/camera/cameraconfig.h \
    src/devices/camera/cameralutclient.h \
    src/devices/camera/cameraservice.h \
    src/devices/camera/httpclient.h \
    src/devices/camera/rawframeassembler.h \
    src/devices/camera/rawstreamreceiver.h \
    src/resources/officialpalettedata.h \
    src/ui/mainwindow.h \
    src/ui/widgets/logpanel.h \
    src/ui/widgets/temperaturelegend.h \
    src/workflows/previewcontroller.h

FORMS += \
    ui/mainwindow.ui

qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

INCLUDEPATH += $$PWD
