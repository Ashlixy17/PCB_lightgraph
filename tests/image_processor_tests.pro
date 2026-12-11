QT += core gui testlib
CONFIG += console testcase
greaterThan(QT_MAJOR_VERSION, 5): CONFIG += c++17
else: CONFIG += c++11
TEMPLATE = app
TARGET = image_processor_tests

INCLUDEPATH += ..

SOURCES += tst_image_processor.cpp \
           ../imageprocessor.cpp

HEADERS += ../imageprocessor.h \
           ../regionmodel.h \
           ../ledstrip.h
