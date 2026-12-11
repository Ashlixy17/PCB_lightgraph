QT += core gui testlib
CONFIG += console testcase c++11
TEMPLATE = app
TARGET = edge_masks_tests

INCLUDEPATH += ..

SOURCES += \
    tst_edge_masks.cpp \
    ../edgesharpener.cpp \
    ../gaussian_blur.cpp \
    ../dp_simplify.cpp
