# -------------------------------------------------
# Project created by QtCreator 2010-05-11T20:45:54
# -------------------------------------------------
TARGET = QtBkBtl
TEMPLATE = app
SOURCES += main.cpp \
    mainwindow.cpp \
    util/WavPcmFile.cpp \
    Common.cpp \
    emubase/Processor.cpp \
    emubase/Floppy.cpp \
    emubase/Disasm.cpp \
    emubase/Asm.cpp \
    emubase/Board.cpp \
    emubase/SoundAY.cpp \
    Emulator.cpp \
    breakcond.cpp \
    analysis.cpp \
    mcpserver.cpp \
    mcptools.cpp \
    videorec.cpp \
    qscreen.cpp \
    qkeyboardview.cpp \
    qdebugview.cpp \
    qdisasmview.cpp \
    qinstrhistoryview.cpp \
    qconsoleview.cpp \
    qmemoryview.cpp \
    qmemorymapview.cpp \
    qspriteview.cpp \
    qteletypeview.cpp \
    qtapeview.cpp \
    faketape.cpp \
    qsoundout.cpp \
    qscripting.cpp \
    qdialogs.cpp \    
    settings.cpp
HEADERS += mainwindow.h \
    stdafx.h \
    util/WavPcmFile.h \
    Common.h \
    emubase/Processor.h \
    emubase/Emubase.h \
    emubase/Defines.h \
    emubase/Board.h \
    Emulator.h \
    breakcond.h \
    analysis.h \
    mcpserver.h \
    mcptools.h \
    videorec.h \
    main.h \
    qscreen.h \
    qkeyboardview.h \
    qdebugview.h \
    qdisasmview.h \
    qinstrhistoryview.h \
    qconsoleview.h \
    qmemoryview.h \
    qmemorymapview.h \
    qspriteview.h \
    qteletypeview.h \
    qtapeview.h \
    faketape.h \
    qsoundout.h \
    qscripting.h \
    qdialogs.h
FORMS += mainwindow.ui
RESOURCES += QtBkBtl.qrc
QT += widgets
QT += script
QT += multimedia
QT += network
DEFINES -= UNICODE _UNICODE
TRANSLATIONS = bkbtl_en.ts
CONFIG += c++11
CONFIG += utf8_source  # The sources are UTF-8 without BOM, MSVC needs an option for that
QMAKE_CXXFLAGS += -std=c++11
