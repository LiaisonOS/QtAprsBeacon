QT += core gui widgets network

TARGET   = QtAprsBeacon
TEMPLATE = app

CONFIG  += c++17

SOURCES += \
    main.cpp \
    MainWindow.cpp \
    BeaconConfig.cpp \
    GpsClient.cpp \
    KissTx.cpp \
    BeaconEngine.cpp \
    CoordParser.cpp \
    MessageDialog.cpp \
    MessageTracker.cpp \
    AprsFormat.cpp \
    AprsPasscode.cpp \
    AprsIsClient.cpp \
    TransportHub.cpp \
    IgateService.cpp

HEADERS += Theme.h \
 \
    MainWindow.h \
    BeaconConfig.h \
    GpsClient.h \
    KissTx.h \
    BeaconEngine.h \
    CoordParser.h \
    MessageDialog.h \
    MessageTracker.h \
    AprsFormat.h \
    AprsPasscode.h \
    AprsIsClient.h \
    TransportHub.h \
    IgateService.h
