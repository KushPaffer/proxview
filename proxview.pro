QT += core gui network qml quick quickcontrols2

CONFIG += c++17 release
TARGET = proxview
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/config.h \
    src/poller.h \
    src/snapshot.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/config.cpp \
    src/poller.cpp \
    src/snapshot.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
