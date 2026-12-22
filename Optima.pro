QT += widgets concurrent
CONFIG += c++17
TEMPLATE = app
TARGET = Optima
SOURCES += main.cpp
HEADERS += optimization.h plot.h
msvc: QMAKE_CXXFLAGS += /utf-8
