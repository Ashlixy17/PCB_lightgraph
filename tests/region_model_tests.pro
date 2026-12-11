QT += core gui testlib
CONFIG += console testcase
greaterThan(QT_MAJOR_VERSION, 5): CONFIG += c++17
else: CONFIG += c++11
TEMPLATE = app
TARGET = region_model_tests

INCLUDEPATH += ..

SOURCES += tst_region_model.cpp \
           ../regionmodel.cpp

HEADERS += ../regionmodel.h
