QT += core gui network quick testlib
CONFIG += c++17 testcase
TARGET = proxview_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/config.h ../src/poller.h ../src/snapshot.h ../src/theme.h ../src/translator.h
SOURCES += proxview_tests.cpp ../src/backend.cpp ../src/config.cpp ../src/poller.cpp ../src/snapshot.cpp ../src/theme.cpp ../src/translator.cpp
RESOURCES += ../src/resources.qrc
