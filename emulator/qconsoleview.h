#ifndef QCONSOLEVIEW_H
#define QCONSOLEVIEW_H

#include "Emulator.h"
#include "analysis.h"
#include <QWidget>
#include <QStringList>
#include "Common.h"

class QTextEdit;
class QLabel;
class QLineEdit;
class CProcessor;


struct ConsoleCommandParams
{
    QString     commandText;
    int         paramReg1;
    EmulatorBreakpoint paramBreakpoint;
    QString     paramText;  // The rest of the command
    quint16     paramOct1, paramOct2;
};

// Mode of the input line, see ConsoleModes in qconsoleview.cpp
enum ConsoleMode
{
    CONSOLE_MODE_COMMAND,   // Normal mode: console commands
    CONSOLE_MODE_ASSEMBLE,  // Edit the instructions one by one
    CONSOLE_MODE_OCT_WORDS, // Enter octal words to the memory
    CONSOLE_MODE_OCT_BYTES,
    CONSOLE_MODE_HEX_WORDS,
    CONSOLE_MODE_HEX_BYTES,
};

class QConsoleView : public QWidget
{
    Q_OBJECT
public:
    QConsoleView();
    ~QConsoleView();

    CProcessor* getCurrentProcessor();

    void print(const QString &message);
    void printLine(const QString &message);
    void clear();
    void updatePrompt();
    void activate();
    QString execute(const QStringList &lines);  // As if they were entered one by one; returns the output

public slots:
    void execConsoleCommand(const QString &command);

private slots:
    void execInputLine();  // Enter pressed
    void commandEdited();  // The user edits the line: the next Up starts from the newest command

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

    static QString MESSAGE_UNKNOWN_COMMAND;
    static QString MESSAGE_WRONG_VALUE;
    static QString MESSAGE_INVALID_REGNUM;

private:
    static bool matchCommand(const QString &command, const char *pattern, ConsoleCommandParams &params, QString &error);
    bool parseMemoryRange(const QString &text, bool okCondition, EmulatorBreakpoint &range);  // Prints the message if it is wrong
    void printPlaces(const QVector<MemoryPlace> &places);
    bool replaceLabels(QString &command);

    QTextEdit *m_log;
    QLabel *m_prompt;
    QLineEdit *m_edit;

    QString *m_pOutput;  // Copy of the output for execute(), or nullptr

    QStringList m_history;  // Oldest first, the newest command is the last element
    int m_historyPos;       // -1 = editing a new line; 0 = newest stored command, 1 = the one before, ...

    ConsoleMode m_mode;
    QString m_modeText;     // The text put to the input line by the current mode, to see if the user changed it
    quint16 m_asmAddress;   // Assemble mode: address of the instruction being edited
    int m_dataAddress;      // Octal and hex input modes: current address, common for them; -1 = not set yet

    void setMode(ConsoleMode mode);
    void showModeLine();

    void historyAdd(const QString &command);
    void historyShow();
    void historyUp();
    void historyDown();

    bool setMemory(quint16 address, const quint16* values, int count, bool okBytes);
    QString dataAddressText(quint16 address);
    QString memoryValueText(quint16 address);
    void printConsolePrompt();
    int printDisassemble(quint16 address, bool okOneInstr, bool okShort);
    void printRegister(const char * strName, quint16 value);
    void printMemoryDump(quint16 address, int lines = 8);
    void saveMemoryDump(quint16 addr1, quint16 addr2);
    bool checkStopped();
#if !defined(PRODUCT)
    void setTrace(quint32 dwTrace);
#endif

public:
    // Implementation of the modes
    QString promptCommand();
    QString inputTextCommand();
    void execCommand(const QString &text);
    QString promptAssemble();
    QString inputTextAssemble();
    void execAssemble(const QString &text);
    QString promptData();
    QString inputTextData();
    void execData(const QString &text);

    void cmdShowHelp(const ConsoleCommandParams& params);
    void cmdClearConsoleLog(const ConsoleCommandParams& params);
    void cmdSetRegisterValue(const ConsoleCommandParams& params);
    void cmdPrintRegister(const ConsoleCommandParams & params);
    void cmdPrintAllRegisters(const ConsoleCommandParams & params);
    void cmdSetRegisterPSW(const ConsoleCommandParams& params);
    void cmdPrintRegisterPSW(const ConsoleCommandParams& params);
    void cmdStepInto(const ConsoleCommandParams& params);
    void cmdStepOver(const ConsoleCommandParams& params);
    void cmdStepOut(const ConsoleCommandParams& params);
    void cmdPrintCallStack(const ConsoleCommandParams& params);
    void cmdSearchNumbers(const ConsoleCommandParams& params);  // f, fb
    void cmdSearchText(const ConsoleCommandParams& params);
    void cmdTakeSnapshot(const ConsoleCommandParams& params);
    void cmdCompareMemory(const ConsoleCommandParams& params);  // mc, mcb, mn, mnb
    void cmdStartCoverage(const ConsoleCommandParams& params);
    void cmdStopCoverage(const ConsoleCommandParams& params);
    void cmdPrintCoverage(const ConsoleCommandParams& params);  // v, vr, vw, vn
    void cmdSetLabel(const ConsoleCommandParams& params);
    void cmdPrintAllLabels(const ConsoleCommandParams& params);
    void cmdRemoveLabel(const ConsoleCommandParams& params);
    void cmdRemoveAllLabels(const ConsoleCommandParams& params);
    void cmdSaveLabels(const ConsoleCommandParams& params);
    void cmdLoadLabels(const ConsoleCommandParams& params);
    void cmdPrintDisassembleAtAddress(const ConsoleCommandParams& params);
    void cmdPrintDisassembleAtPC(const ConsoleCommandParams& params);
    void cmdAssembleAtAddress(const ConsoleCommandParams& params);
    void cmdAssembleAtPC(const ConsoleCommandParams& params);
    void cmdEnterData(const ConsoleCommandParams& params);
    void cmdEnterDataAtAddress(const ConsoleCommandParams& params);
    void cmdSaveMemoryDump(const ConsoleCommandParams& params);
    void cmdSaveMemoryFragment(const ConsoleCommandParams& params);
    void cmdSetMemoryAtAddress(const ConsoleCommandParams& params);
    void cmdPrintMemoryDumpAtAddress(const ConsoleCommandParams& params);
    void cmdPrintMemoryDumpAtRegister(const ConsoleCommandParams& params);
    void cmdPrintMemoryDumpAtPC(const ConsoleCommandParams& params);
    void cmdGotoMonitor(const ConsoleCommandParams& params);
    void cmdRunToAddress(const ConsoleCommandParams& params);
    void cmdRun(const ConsoleCommandParams& params);
    void cmdSetBreakpoint(const ConsoleCommandParams& params);
    void cmdPrintAllBreakpoints(const ConsoleCommandParams& params);
    void cmdRemoveBreakpoint(const ConsoleCommandParams& params);
    void cmdRemoveAllBreakpoints(const ConsoleCommandParams& params);
    void cmdEnableBreakpoint(const ConsoleCommandParams& params);  // be, bd
    void cmdEnableAllBreakpoints(const ConsoleCommandParams& params);
    void cmdPrintAllWatches(const ConsoleCommandParams& params);
    void cmdSetWatchAtAddress(const ConsoleCommandParams& params);
    void cmdRemoveWatchAtAddress(const ConsoleCommandParams& params);
    void cmdRemoveAllWatches(const ConsoleCommandParams& params);
#if !defined(PRODUCT)
    void cmdTraceLogWithMask(const ConsoleCommandParams& params);
    void cmdTraceLogOnOff(const ConsoleCommandParams& params);
    void cmdClearTraceLog(const ConsoleCommandParams& params);
#endif
};

#endif // QCONSOLEVIEW_H
