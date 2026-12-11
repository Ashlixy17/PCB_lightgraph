QT += core gui testlib
CONFIG += console testcase
greaterThan(QT_MAJOR_VERSION, 5): CONFIG += c++17
else: CONFIG += c++11
TEMPLATE = app
TARGET = layer_generator_tests

INCLUDEPATH += ..

SOURCES += tst_layer_generator.cpp ../layergenerator.cpp
HEADERS += ../layergenerator.h ../ledstrip.h
