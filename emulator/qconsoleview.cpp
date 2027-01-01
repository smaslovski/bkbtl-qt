#include "stdafx.h"
#include "qconsoleview.h"
#include <QFile>
#include <QFileInfo>
#include <QVector>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QTextEdit>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include "main.h"
#include "Emulator.h"
#include "emubase/Emubase.h"

const int CONSOLE_HISTORY_SIZE = 32;  // Commands kept in memory

typedef QString(QConsoleView::* CONSOLE_MODE_TEXT_CALLBACK)();
typedef void(QConsoleView::* CONSOLE_MODE_EXEC_CALLBACK)(const QString& text);

// Modes of the input line; Esc returns to the command mode from any other mode
struct ConsoleModeStruct
{
    CONSOLE_MODE_TEXT_CALLBACK prompt;     // Text of the prompt
    CONSOLE_MODE_TEXT_CALLBACK inputText;  // Initial text of the input line
    CONSOLE_MODE_EXEC_CALLBACK execute;    // Enter pressed
}
static const ConsoleModes[] =  // Indexed by ConsoleMode
{
    { &QConsoleView::promptCommand, &QConsoleView::inputTextCommand, &QConsoleView::execCommand },
    { &QConsoleView::promptAssemble, &QConsoleView::inputTextAssemble, &QConsoleView::execAssemble },
    { &QConsoleView::promptData, &QConsoleView::inputTextData, &QConsoleView::execData },  // Octal words
    { &QConsoleView::promptData, &QConsoleView::inputTextData, &QConsoleView::execData },  // Octal bytes
    { &QConsoleView::promptData, &QConsoleView::inputTextData, &QConsoleView::execData },  // Hex words
    { &QConsoleView::promptData, &QConsoleView::inputTextData, &QConsoleView::execData },  // Hex bytes
};

QString QConsoleView::MESSAGE_UNKNOWN_COMMAND;
QString QConsoleView::MESSAGE_WRONG_VALUE;
QString QConsoleView::MESSAGE_INVALID_REGNUM;

QConsoleView::QConsoleView()
{
    MESSAGE_UNKNOWN_COMMAND = QConsoleView::tr("  Unknown command or invalid arguments. Use ? for help.\r\n");
    MESSAGE_WRONG_VALUE = QConsoleView::tr("  Invalid value.\r\n");
    MESSAGE_INVALID_REGNUM = QConsoleView::tr("  Invalid register number, 0..7 expected.\r\n");

    setMinimumSize(320, 120);

    m_log = new QTextEdit();
    m_prompt = new QLabel();
    m_edit = new QLineEdit();

    QVBoxLayout *vboxlayout = new QVBoxLayout;
    vboxlayout->setMargin(0);
    vboxlayout->setSpacing(4);
    vboxlayout->addWidget(m_log);
    QHBoxLayout *hboxlayout = new QHBoxLayout;
    hboxlayout->addWidget(m_prompt);
    hboxlayout->addWidget(m_edit);
    vboxlayout->addLayout(hboxlayout);
    this->setLayout(vboxlayout);

    QFont font = Common_GetMonospacedFont();
    m_log->setReadOnly(true);
    m_log->setFont(font);
    m_prompt->setFont(font);
    m_edit->setFont(font);

    m_mode = CONSOLE_MODE_COMMAND;
    m_asmAddress = 0;
    m_dataAddress = -1;
    m_historyPos = -1;
    m_edit->installEventFilter(this);  // For Up/Down keys: command history
    QObject::connect(m_edit, SIGNAL(returnPressed()), this, SLOT(execInputLine()));
    QObject::connect(m_edit, SIGNAL(textEdited(QString)), this, SLOT(commandEdited()));

    this->print(tr("Use the '?' command to show help.\r\n\r\n"));
}

QConsoleView::~QConsoleView()
{
    delete m_log;
    delete m_prompt;
    delete m_edit;
}

CProcessor* QConsoleView::getCurrentProcessor()
{
    return g_pBoard->GetCPU();
}

void QConsoleView::clear()
{
    m_log->clear();
}

// Move the keyboard focus to the command line
void QConsoleView::activate()
{
    if (!isVisible()) return;
    window()->activateWindow();  // For the console in its own window
    m_edit->setFocus();
}

void QConsoleView::updatePrompt()
{
    if (g_pBoard == nullptr) return;

    // The text is made from the memory, that could change; keep it if the user is editing it already
    if (m_mode != CONSOLE_MODE_COMMAND && m_edit->text() == m_modeText)
    {
        QString text = (this->*(ConsoleModes[m_mode].inputText))();
        if (text != m_modeText)
        {
            m_modeText = text;
            m_edit->setText(text);
        }
    }

    m_prompt->setText((this->*(ConsoleModes[m_mode].prompt))());
}

void QConsoleView::setMode(ConsoleMode mode)
{
    m_mode = mode;
    m_historyPos = -1;
    showModeLine();
}

// Start a new input line in the current mode
void QConsoleView::showModeLine()
{
    m_modeText = (this->*(ConsoleModes[m_mode].inputText))();
    m_edit->setText(m_modeText);  // Caret to the end
    updatePrompt();
}

QString QConsoleView::promptCommand()
{
    return QString::asprintf(" %06o> ", getCurrentProcessor()->GetPC());
}

QString QConsoleView::inputTextCommand()
{
    return QString();
}

QString QConsoleView::promptAssemble()
{
    int addrtype;
    quint16 value = g_pBoard->GetWordView(m_asmAddress, true, &addrtype);
    return QString::asprintf(" %06o  %06o: ", m_asmAddress, value);
}

void QConsoleView::print(const QString &message)
{
    m_log->moveCursor(QTextCursor::End);
    m_log->insertPlainText(message);
    m_log->moveCursor(QTextCursor::End);
}
void QConsoleView::printLine(const QString &message)
{
    m_log->moveCursor(QTextCursor::End);
    m_log->insertPlainText(message);
    m_log->insertPlainText("\r\n");
    m_log->moveCursor(QTextCursor::End);
}

void QConsoleView::printConsolePrompt()
{
    CProcessor* pProc = getCurrentProcessor();
    char buffer[14];
    _snprintf(buffer, 14, "%06o> ", pProc->GetPC());
    this->print(buffer);
}

// Print register name, octal, hex and binary value
void QConsoleView::printRegister(const char * strName, quint16 value)
{
    char bufoct[7], bufhex[5], bufbin[17];
    PrintOctalValue(bufoct, value);
    PrintHexValue(bufhex, value);
    PrintBinaryValue(bufbin, value);
    this->print(QString::asprintf("  %s %s %s %s\r\n", strName, bufoct, bufhex, bufbin));
}

void QConsoleView::printMemoryDump(quint16 address, int lines)
{
    address &= ~1;  // Line up to even address

    for (int line = 0; line < lines; line++)
    {
        QString values = QString::asprintf("  %06o  ", address);
        QString chars;
        for (int i = 0; i < 8; i++)
        {
            // The debugger view of memory: no side effects on the ports, no bus timeouts
            int addrtype;
            quint16 word = g_pBoard->GetWordView((quint16)(address + i * 2), false, &addrtype);
            values += QString::asprintf("%06o ", word);

            quint8 ch1 = (quint8)(word & 0xff);
            chars += QChar(ch1 < 32 ? (quint16)0x00b7 : Translate_BK_Unicode(ch1));
            quint8 ch2 = (quint8)(word >> 8);
            chars += QChar(ch2 < 32 ? (quint16)0x00b7 : Translate_BK_Unicode(ch2));
        }

        this->print(values + " " + chars + "\r\n");

        address += 16;
    }
}

// Text of the instruction at the current address, in the form that the assembler accepts
QString QConsoleView::inputTextAssemble()
{
    quint16 memory[3];
    int addrtype;
    for (int i = 0; i < 3; i++)
        memory[i] = g_pBoard->GetWordView((quint16)(m_asmAddress + i * 2), true, &addrtype);

    char instr[8];
    char args[32];
    DisassembleInstruction(memory, m_asmAddress, instr, args);
    if (strcmp(instr, "unknown") == 0)
        return QString::asprintf(".WORD %06o", memory[0]);
    return (args[0] == 0) ? QString(instr) : QString("%1 %2").arg(instr, args);
}

// Print disassembled instructions
// Return value: number of words disassembled
int QConsoleView::printDisassemble(quint16 address, bool okOneInstr, bool okShort)
{
    const int nWindowSize = 30;
    quint16 memory[nWindowSize + 2];
    int addrtype;
    for (int i = 0; i < nWindowSize + 2; i++)
        memory[i] = g_pBoard->GetWordView(address + i * 2, true, &addrtype);

    char bufaddr[7];
    char bufvalue[7];
    char buffer[64];

    int lastLength = 0;
    int length = 0;
    for (int index = 0; index < nWindowSize; index++)  // Draw strings
    {
        PrintOctalValue(bufaddr, address);
        quint16 value = memory[index];
        PrintOctalValue(bufvalue, value);

        if (length > 0)
        {
            if (!okShort)
            {
                _snprintf(buffer, 64, "  %s  %s\r\n", bufaddr, bufvalue);
                this->print(buffer);
            }
        }
        else
        {
            if (okOneInstr && index > 0)
                break;
            char instr[8];
            char args[32];
            length = DisassembleInstruction(memory + index, address, instr, args);
            lastLength = length;
            if (index + length > nWindowSize)
                break;
            if (okShort)
                _snprintf(buffer, 64, "  %s  %-7s %s\r\n", bufaddr, instr, args);
            else
                _snprintf(buffer, 64, "  %s  %s  %-7s %s\r\n", bufaddr, bufvalue, instr, args);
            this->print(buffer);
        }
        length--;
        address += 2;
    }

    return lastLength;
}

void QConsoleView::cmdShowHelp(const ConsoleCommandParams& /*params*/)
{
    this->print(tr("Console command list:\r\n"
            "  ?          Show this help\r\n"
            "  a          Assemble from PC\r\n"
            "  aXXXXXX    Assemble from address XXXXXX; edit the instruction and press Enter,\r\n"
            "             Enter without changes goes to the next instruction,\r\n"
            "             Esc or an empty line to exit\r\n"
            "  b          List the breakpoints\r\n"
            "  bXXXXXX    Set breakpoint at address XXXXXX\r\n"
            "  bc         Remove all breakpoints\r\n"
            "  bcXXXXXX   Remove breakpoint at address XXXXXX\r\n"
            "  brXXXXXX, bwXXXXXX, brwXXXXXX  Stop after reading, writing, or both at address XXXXXX:\r\n"
            "             a word or a port, for an odd address a byte\r\n"
            "  bint, bintXXX      Stop at the handler of any interrupt, of the interrupt with vector XXX\r\n"
            "  bemt, bemtXXX, btrap, btrapXXX, bhalt  Stop before instruction EMT, TRAP, HALT; XXX is its number\r\n"
            "  b... if CONDITION  Stop only if the condition is true: b1000 if r0=5 and @(r1+2)<>0\r\n"
            "             Numbers are octal; r0..r7 sp pc ps n z v c; @X is the word at address X, b@X is the byte;\r\n"
            "             val is the value read or written, the vector, the EMT number; old is the value before\r\n"
            "             writing; addr is the address; = <> < > <= >= + - & (bits) and or not ( )\r\n"
            "  bd, be     Disable, enable all breakpoints\r\n"
            "  bdXXXXXX, beXXXXXX  Disable, enable breakpoint at address XXXXXX\r\n"
            "             All of these take a range too: bw1000-1777; bc, bd, be take br, bw, brw as r, w, rw: bcw1000\r\n"
            "             BK-0011M: P:XXXXXX instead of XXXXXX is for RAM page P only, P=0..7: b5:40000\r\n"
            "  c          Clear console log\r\n"
            "  d          Disassemble from PC; use D for short format\r\n"
            "  dXXXXXX    Disassemble from address XXXXXX\r\n"
            "  g          Go; free run\r\n"
            "  gXXXXXX    Go; run the processor until a breakpoint at address XXXXXX\r\n"
            "  h          Enter hex words to the memory from where the last input ended; hb for bytes\r\n"
            "  hXXXX      Enter hex words from hex address XXXX; hbXXXX for bytes.\r\n"
            "             If the address of words starts with b, put a space or 0 before it: h b100\r\n"
            "             Values are separated by spaces or commas, Esc or an empty line to exit\r\n"
            "  k          Show the call stack: subroutines and interrupts, the current one is the first\r\n"
            "  m          Memory dump at current address\r\n"
            "  mXXXXXX    Memory dump at address XXXXXX\r\n"
            "  mXXXXXX YYYYYY  Set memory value at address XXXXXX\r\n"
            "  mo         Type MO<Enter> (BASIC) or P M<Enter> (FOCAL) to exit to Monitor\r\n"
            "  mrN        Memory dump at the address in register N; N=0..7\r\n"
            "  o          Enter octal words to the memory from where the last input ended; ob for bytes\r\n"
            "  oXXXXXX    Enter octal words from address XXXXXX; obXXXXXX for bytes.\r\n"
            "             Values are separated by spaces or commas, Esc or an empty line to exit\r\n"
            "  r          Show register values\r\n"
            "  rN         Show the value of register N; N=0..7,ps\r\n"
            "  rN XXXXXX  Set register N to value XXXXXX; N=0..7,ps\r\n"
            "  s          Step Into; execute one instruction\r\n"
            "  so         Step Over; run and stop after the current instruction\r\n"
            "  sr         Step Out; run until the return from the current subroutine or interrupt\r\n"
#if !defined(PRODUCT)
            "  t          Trace on/off to trace.log file\r\n"
            "  tXXXXXX    Set the trace flags: 1=ROM, 2=RAM instructions, 4=interrupts, 100=floppy\r\n"
            "  tc         Clear trace.log file\r\n"
#endif
            "  u          Save a memory dump to file memdump.bin\r\n"
            "  uXXXXXX YYYYYY  Save a memory fragment to file memdump.bin\r\n"
            "  w          List the watches\r\n"
            "  wXXXXXX    Set watch at address XXXXXX\r\n"
            "  wc         Remove all watches\r\n"
            "  wcXXXXXX   Remove watch at address XXXXXX\r\n"
                  ));
}

void QConsoleView::cmdClearConsoleLog(const ConsoleCommandParams& /*params*/)
{
    this->clear();
}

void QConsoleView::cmdSetRegisterValue(const ConsoleCommandParams & params)
{
    int r = params.paramReg1;
    quint16 value = params.paramOct1;

    CProcessor* pProc = getCurrentProcessor();

    pProc->SetReg(r, value);
    LPCTSTR name = REGISTER_NAME[r];
    this->printRegister(name, value);

    Global_UpdateAllViews();
}

void QConsoleView::cmdPrintRegister(const ConsoleCommandParams & params)
{
    int r = params.paramReg1;

    const CProcessor* pProc = getCurrentProcessor();

    quint16 value = pProc->GetReg(r);
    LPCTSTR name = REGISTER_NAME[r];
    this->printRegister(name, value);
}

void QConsoleView::cmdPrintAllRegisters(const ConsoleCommandParams &)
{
    const CProcessor* pProc = getCurrentProcessor();

    for (int r = 0; r < 8; r++)
    {
        LPCTSTR name = REGISTER_NAME[r];
        quint16 value = pProc->GetReg(r);
        this->printRegister(name, value);
    }
    this->printRegister("PS", pProc->GetPSW());
}

void QConsoleView::cmdSetRegisterPSW(const ConsoleCommandParams & params)
{
    quint16 value = params.paramOct1;

    CProcessor* pProc = getCurrentProcessor();

    pProc->SetPSW(value);
    this->printRegister("PS", value);
    Global_UpdateAllViews();
}

void QConsoleView::cmdPrintRegisterPSW(const ConsoleCommandParams &)
{
    const CProcessor* pProc = getCurrentProcessor();

    quint16 value = pProc->GetPSW();
    this->printRegister("PS", value);
}

// Print the message if the emulator is running: the step commands make no sense then
bool QConsoleView::checkStopped()
{
    if (!g_okEmulatorRunning)
        return true;
    this->print(tr("  The emulator is running. Stop it first.\r\n"));
    return false;
}

void QConsoleView::cmdStepInto(const ConsoleCommandParams &)
{
    if (!checkStopped()) return;

    const CProcessor* pProc = getCurrentProcessor();
    if (!pProc->IsWaiting() && !pProc->IsInterruptRow())  // Otherwise the instruction at PC is not executed yet
        this->printDisassemble(pProc->GetPC(), true, false);

    Emulator_StepInto();

    if (pProc->IsInterruptRow())
        this->print(tr("  T-bit traps one after another, no instruction is executed: the PSW in the vector 14 has the T bit set.\r\n"));
    if (pProc->IsWaiting())
        this->print(tr("  WAIT: no interrupt yet.\r\n"));

    Global_UpdateAllViews();
}

void QConsoleView::cmdStepOver(const ConsoleCommandParams &)
{
    if (!checkStopped()) return;

    this->printDisassemble(getCurrentProcessor()->GetPC(), true, false);

    Emulator_StepOver();

    if (g_okEmulatorRunning)
        Global_UpdateMenu();
    else
        Global_UpdateAllViews();
}

void QConsoleView::cmdStepOut(const ConsoleCommandParams &)
{
    if (!checkStopped()) return;

    if (Emulator_StepOut())
        Global_UpdateMenu();
    else
        this->print(tr("  The call stack is empty.\r\n"));
}

void QConsoleView::cmdPrintCallStack(const ConsoleCommandParams &)
{
    const int MAX_LINES = 20;  // An endless recursion can have thousands

    const QVector<EmulatorCall>& calls = Emulator_GetCallStack();
    if (calls.isEmpty())
        this->print(tr("  The call stack is empty.\r\n"));

    for (int i = calls.size() - 1; i >= 0; i--)
    {
        if (calls.size() - 1 - i >= MAX_LINES)
        {
            this->printLine(tr("  ... and %1 more").arg(i + 1));
            break;
        }
        const EmulatorCall& call = calls.at(i);
        if (call.interrupt)
            this->printLine(QString::asprintf("  %06ho  INT %03ho %s ", call.address, call.vector, Emulator_GetInterruptName(call.vector))
                    + tr("at %1").arg(call.caller, 6, 8, QLatin1Char('0')));
        else
            this->printLine(QString::asprintf("  %06ho  ", call.address)
                    + tr("called from %1, return to %2").arg(call.caller, 6, 8, QLatin1Char('0')).arg(call.returnAddress, 6, 8, QLatin1Char('0')));
    }
}

void QConsoleView::cmdPrintDisassembleAtAddress(const ConsoleCommandParams & params)
{
    quint16 address = params.paramOct1;
    bool okShort = (params.commandText[0] == _T('D'));

    printDisassemble(address, false, okShort);
}

void QConsoleView::cmdPrintDisassembleAtPC(const ConsoleCommandParams & params)
{
    CProcessor* pProc = getCurrentProcessor();

    uint16_t address = pProc->GetPC();
    bool okShort = (params.commandText[0] == _T('D'));

    printDisassemble(address, false, okShort);
}

void QConsoleView::cmdAssembleAtAddress(const ConsoleCommandParams & params)
{
    m_asmAddress = params.paramOct1 & ~1;  // Instructions are at even addresses
    setMode(CONSOLE_MODE_ASSEMBLE);
}

void QConsoleView::cmdAssembleAtPC(const ConsoleCommandParams &)
{
    m_asmAddress = getCurrentProcessor()->GetPC() & ~1;
    setMode(CONSOLE_MODE_ASSEMBLE);
}

// Assemble mode, Enter pressed: put the instruction to the memory and go to the next one.
// After an error the text stays in the input line to be corrected.
void QConsoleView::execAssemble(const QString &text)
{
    if (text.trimmed().isEmpty())  // Empty line: exit, the same as Esc
    {
        setMode(CONSOLE_MODE_COMMAND);
        return;
    }

    if (text != m_modeText)  // Without changes nothing is written, so it is possible to walk through ROM too
    {
        quint16 words[3];
        int count;
        AsmResult result = AssembleInstruction(text.toLatin1(), m_asmAddress, words, &count);
        QString message;
        switch (result)
        {
        case ASM_OK:
            break;
        case ASM_UNKNOWN_INSTRUCTION:
            message = tr("  Unknown instruction.\r\n");
            break;
        case ASM_WRONG_OPERANDS:
            message = tr("  Invalid operands.\r\n");
            break;
        case ASM_WRONG_NUMBER:
            message = tr("  Invalid number, or the number is out of range.\r\n");
            break;
        case ASM_ODD_TARGET:
            message = tr("  The branch address must be even.\r\n");
            break;
        case ASM_TARGET_TOO_FAR:
            message = tr("  The branch address is out of range.\r\n");
            break;
        }
        if (result != ASM_OK)
        {
            this->printLine(QString::asprintf("  %06o  ", m_asmAddress) + text);
            this->print(message);
            return;
        }
        if (!setMemory(m_asmAddress, words, count, false))
            return;
    }

    int length = printDisassemble(m_asmAddress, true, false);
    m_asmAddress += length * 2;
    showModeLine();

    Global_UpdateAllViews();
}

static bool isByteMode(ConsoleMode mode)
{
    return mode == CONSOLE_MODE_OCT_BYTES || mode == CONSOLE_MODE_HEX_BYTES;
}
static bool isHexMode(ConsoleMode mode)
{
    return mode == CONSOLE_MODE_HEX_WORDS || mode == CONSOLE_MODE_HEX_BYTES;
}

// o, ob, h, hb: enter values from the current address of these modes; for the first time it is PC
void QConsoleView::cmdEnterData(const ConsoleCommandParams & params)
{
    bool okHex = params.commandText.startsWith('h');
    bool okBytes = params.commandText.mid(1, 1) == "b";

    if (m_dataAddress < 0)
        m_dataAddress = getCurrentProcessor()->GetPC();
    if (!okBytes)
        m_dataAddress &= ~1;  // Words are at even addresses

    if (okHex)
        setMode(okBytes ? CONSOLE_MODE_HEX_BYTES : CONSOLE_MODE_HEX_WORDS);
    else
        setMode(okBytes ? CONSOLE_MODE_OCT_BYTES : CONSOLE_MODE_OCT_WORDS);
}

void QConsoleView::cmdEnterDataAtAddress(const ConsoleCommandParams & params)
{
    m_dataAddress = params.paramOct1;
    cmdEnterData(params);
}

// Address in the format of the current input mode
QString QConsoleView::dataAddressText(quint16 address)
{
    return QString::asprintf(isHexMode(m_mode) ? "%04X" : "%06o", address);
}

// Memory value in the format of the current input mode
QString QConsoleView::memoryValueText(quint16 address)
{
    int addrtype;
    quint16 value = g_pBoard->GetWordView(address & ~1, false, &addrtype);
    if (isByteMode(m_mode))
    {
        value = (address & 1) ? (value >> 8) : (value & 0xff);
        return QString::asprintf(isHexMode(m_mode) ? "%02X" : "%03o", value);
    }
    return QString::asprintf(isHexMode(m_mode) ? "%04X" : "%06o", value);
}

QString QConsoleView::promptData()
{
    quint16 address = (quint16)m_dataAddress;
    return " " + dataAddressText(address) + "  " + memoryValueText(address) + ": ";
}

QString QConsoleView::inputTextData()
{
    return QString();
}

// Octal and hex input modes, Enter pressed: put the values to the memory and go to the address after them.
// After an error nothing is written and the text stays in the input line to be corrected.
void QConsoleView::execData(const QString &text)
{
    if (text.trimmed().isEmpty())  // Empty line: exit, the same as Esc
    {
        setMode(CONSOLE_MODE_COMMAND);
        return;
    }

    bool okBytes = isByteMode(m_mode);
    QVector<quint16> values;
    const QString line = QString(text).replace(',', ' ').simplified();
    if (line.isEmpty())  // Only commas
    {
        this->print(MESSAGE_WRONG_VALUE);
        return;
    }
    const QStringList items = line.split(' ');
    for (const QString &item : items)
    {
        bool okValue;
        uint value = item.toUInt(&okValue, isHexMode(m_mode) ? 16 : 8);
        if (!okValue || value > (okBytes ? 0xffu : 0xffffu))
        {
            QString range;
            if (isHexMode(m_mode))
                range = okBytes ? tr("hex 0..FF") : tr("hex 0..FFFF");
            else
                range = okBytes ? tr("octal 0..377") : tr("octal 0..177777");
            this->print(tr("  Invalid value: %1, %2 expected.\r\n").arg(item, range));
            return;
        }
        values.append((quint16)value);
    }

    quint16 address = (quint16)m_dataAddress;
    if (!setMemory(address, values.constData(), values.size(), okBytes))
        return;

    // Show the new content of the memory
    int step = okBytes ? 1 : 2;
    QString output;
    for (int i = 0; i < values.size(); i++)
    {
        if (i % 8 == 0)
            output = "  " + dataAddressText(address) + " ";
        output += " " + memoryValueText(address);
        address += step;
        if (i % 8 == 7 || i == values.size() - 1)
            this->printLine(output);
    }

    m_dataAddress = address;
    showModeLine();

    Global_UpdateAllViews();
}

void QConsoleView::saveMemoryDump(quint16 addr1, quint16 addr2)
{
    if (addr2 <= addr1)
    {
        print(tr("  The end address must be greater than the start address.\r\n"));
        return;
    }

    quint32 bsize = (quint32)addr2 - addr1 + 1;
    QByteArray buf(bsize, '\0');
    for (quint32 i = 0; i < bsize; i++)
    {
        quint16 address = (quint16)(addr1 + i);
        int addrtype;
        quint16 word = g_pBoard->GetWordView(address & ~1, false, &addrtype);
        quint8 value = (address & 1) ? (quint8)(word >> 8) : (quint8)(word & 0xff);
        buf[(int)i] = (char)value;
    }

    QFile file("memdump.bin");
    if (!file.open(QIODevice::WriteOnly))
    {
        print(tr("  Failed to save memory dump to %1: %2\r\n")
              .arg(QFileInfo(file).absoluteFilePath(), file.errorString()));
        return;
    }
    file.write(buf);
    file.close();

    print(tr("  Memory saved to memdump.bin\r\n"));
}

void QConsoleView::cmdSaveMemoryDump(const ConsoleCommandParams &)
{
    saveMemoryDump(0, 0xffff);
}

void QConsoleView::cmdSaveMemoryFragment(const ConsoleCommandParams & params)
{
    saveMemoryDump(params.paramOct1, params.paramOct2);
}

// Write the words or the bytes to RAM; if any of them is not in RAM, print the message and write nothing
bool QConsoleView::setMemory(quint16 address, const quint16* values, int count, bool okBytes)
{
    int step = okBytes ? 1 : 2;
    for (int i = 0; i < count; i++)
    {
        int addrtype;
        quint16 itemAddress = (quint16)(address + i * step);
        g_pBoard->GetWordView(itemAddress & ~1, false, &addrtype);
        addrtype &= ADDRTYPE_MASK;
        if (addrtype != ADDRTYPE_RAM)
        {
            QString message;
            if (addrtype == ADDRTYPE_ROM)
                message = tr("  Can't write to %1: it is ROM.\r\n");
            else if (addrtype == ADDRTYPE_IO)
                message = tr("  Can't write to %1: it is an I/O port.\r\n");
            else
                message = tr("  Can't write to %1: there is no memory at this address.\r\n");
            this->print(message.arg(dataAddressText(itemAddress)));
            return false;
        }
    }

    for (int i = 0; i < count; i++)
    {
        if (okBytes)
            g_pBoard->SetByte((quint16)(address + i), (quint8)values[i]);
        else
            g_pBoard->SetWord((quint16)(address + i * 2), values[i]);
    }
    return true;
}

void QConsoleView::cmdSetMemoryAtAddress(const ConsoleCommandParams & params)
{
    if (setMemory(params.paramOct1, &params.paramOct2, 1, false))
        Global_UpdateAllViews();
}

void QConsoleView::cmdPrintMemoryDumpAtAddress(const ConsoleCommandParams & params)
{
    quint16 address = params.paramOct1;

    printMemoryDump(address);
}

void QConsoleView::cmdPrintMemoryDumpAtRegister(const ConsoleCommandParams & params)
{
    int r = params.paramReg1;

    CProcessor* pProc = getCurrentProcessor();
    quint16 address = pProc->GetReg(r);

    printMemoryDump(address);
}

void QConsoleView::cmdPrintMemoryDumpAtPC(const ConsoleCommandParams &)
{
    CProcessor* pProc = getCurrentProcessor();
    quint16 address = pProc->GetPC();

    printMemoryDump(address);
}

void QConsoleView::cmdGotoMonitor(const ConsoleCommandParams &)
{
    if ((g_nEmulatorConfiguration & BK_COPT_ROM_BASIC) != 0)
    {
        Emulator_KeyEvent(0115, true);  // M
        Emulator_KeyEvent(0115, false);
        Emulator_KeyEvent(0117, true);  // O
        Emulator_KeyEvent(0117, false);
    }
    else if ((g_nEmulatorConfiguration & BK_COPT_ROM_FOCAL) != 0)
    {
        Emulator_KeyEvent(0120, true);  // P
        Emulator_KeyEvent(0120, false);
        Emulator_KeyEvent(0040, true);  // SPACE
        Emulator_KeyEvent(0040, false);
        Emulator_KeyEvent(0115, true);  // M
        Emulator_KeyEvent(0115, false);
    }

    Global_focusScreen();  // Move focus to the screen
}

void QConsoleView::cmdRunToAddress(const ConsoleCommandParams & params)
{
    quint16 value = params.paramOct1;
    if (value == 0177777)  // This value means no breakpoint
    {
        this->print(tr("  Can't run to address 177777.\r\n"));
        return;
    }

    Emulator_SetTempCPUBreakpoint(value);
    if (!g_okEmulatorRunning)
        Emulator_Start();

    Global_UpdateMenu();
}

void QConsoleView::cmdRun(const ConsoleCommandParams &)
{
    if (g_okEmulatorRunning) return;

    Emulator_Start();
    Global_UpdateAllViews();
}

void QConsoleView::cmdSetBreakpoint(const ConsoleCommandParams & params)
{
    const EmulatorBreakpoint& bp = params.paramBreakpoint;
    if (bp.page != BREAKPOINT_ANYPAGE && (g_pBoard->GetConfiguration() & BK_COPT_BK0011) == 0)
    {
        this->print(tr("  Only BK-0011M has the memory pages.\r\n"));
        return;
    }

    if (!Emulator_AddBreakpoint(bp))
        this->print(tr("  Breakpoint at %1 is already set.\r\n").arg(Emulator_BreakpointToString(bp)));
    Global_RedrawDebugView();
    Global_RedrawDisasmView();
}

void QConsoleView::cmdPrintAllBreakpoints(const ConsoleCommandParams &)
{
    const QVector<EmulatorBreakpoint>& bps = Emulator_GetBreakpoints();
    if (bps.isEmpty())
    {
        this->print(tr("  No breakpoints.\r\n"));
        return;
    }

    for (const EmulatorBreakpoint& bp : bps)
    {
        QString line = "  " + Emulator_BreakpointToString(bp).rightJustified(8);
        if (bp.hits > 0)
            line += tr("  hits: %1").arg(bp.hits);
        if (!bp.enabled)
            line += tr("  disabled");
        this->printLine(line);
    }
}

void QConsoleView::cmdRemoveBreakpoint(const ConsoleCommandParams & params)
{
    if (!Emulator_RemoveBreakpoint(params.paramBreakpoint))
        this->print(tr("  No breakpoint at %1.\r\n").arg(Emulator_BreakpointToString(params.paramBreakpoint, false)));
    Global_RedrawDebugView();
    Global_RedrawDisasmView();
}

void QConsoleView::cmdRemoveAllBreakpoints(const ConsoleCommandParams &)
{
    Emulator_RemoveAllBreakpoints();
    Global_RedrawDebugView();
    Global_RedrawDisasmView();
}

void QConsoleView::cmdEnableBreakpoint(const ConsoleCommandParams & params)
{
    bool enable = params.commandText.startsWith("be");
    if (!Emulator_EnableBreakpoint(params.paramBreakpoint, enable))
        this->print(tr("  No breakpoint at %1.\r\n").arg(Emulator_BreakpointToString(params.paramBreakpoint, false)));
    Global_RedrawDebugView();
    Global_RedrawDisasmView();
}

void QConsoleView::cmdEnableAllBreakpoints(const ConsoleCommandParams & params)
{
    Emulator_EnableAllBreakpoints(params.commandText.startsWith("be"));
    Global_RedrawDebugView();
    Global_RedrawDisasmView();
}

void QConsoleView::cmdPrintAllWatches(const ConsoleCommandParams &)
{
    const quint16* pws = Emulator_GetWatchList();
    if (*pws == 0177777)
    {
        this->print(tr("  No watches defined.\r\n"));
        return;
    }

    for (; *pws != 0177777; pws++)
    {
        int addrtype;
        quint16 value = g_pBoard->GetWordView(*pws, false, &addrtype);
        if ((addrtype & ADDRTYPE_MASK) == ADDRTYPE_IO)
            value = g_pBoard->GetPortView(*pws);
        this->print(QString::asprintf("  %06o %06o\r\n", *pws, value));
    }
}

void QConsoleView::cmdSetWatchAtAddress(const ConsoleCommandParams & params)
{
    quint16 address = params.paramOct1 & ~1;  // Watches show words
    if (!Emulator_AddWatch(address))
    {
        const quint16* pws = Emulator_GetWatchList();
        while (*pws != 0177777 && *pws != address)
            pws++;
        if (*pws == address)
            this->print(tr("  Watch at %1 is already set.\r\n").arg(address, 6, 8, QLatin1Char('0')));
        else
            this->print(tr("  Failed to add watch: the list is full (%1 watches). Use wcXXXXXX to remove one, wc to remove all.\r\n").arg(MAX_WATCHESCOUNT));
    }
    Global_RedrawDebugView();
}

void QConsoleView::cmdRemoveWatchAtAddress(const ConsoleCommandParams & params)
{
    quint16 address = params.paramOct1 & ~1;
    if (!Emulator_RemoveWatch(address))
        this->print(tr("  No watch at %1.\r\n").arg(address, 6, 8, QLatin1Char('0')));
    Global_RedrawDebugView();
}

void QConsoleView::cmdRemoveAllWatches(const ConsoleCommandParams &)
{
    Emulator_RemoveAllWatches();
    Global_RedrawDebugView();
}

#if !defined(PRODUCT)
void QConsoleView::setTrace(quint32 dwTrace)
{
    Emulator_SetTrace(dwTrace);
    if (dwTrace != TRACE_NONE)
        this->print(tr("  Trace ON, trace flags %1\r\n").arg(dwTrace, 6, 8, QLatin1Char('0')));
    else
    {
        this->print(tr("  Trace OFF.\r\n"));
        DebugLogCloseFile();
    }
}

void QConsoleView::cmdTraceLogWithMask(const ConsoleCommandParams & params)
{
    setTrace(params.paramOct1);
}

void QConsoleView::cmdTraceLogOnOff(const ConsoleCommandParams &)
{
    setTrace(g_pBoard->GetTrace() == TRACE_NONE ? TRACE_ALL : TRACE_NONE);
}

void QConsoleView::cmdClearTraceLog(const ConsoleCommandParams &)
{
    DebugLogClear();
    this->print(tr("  Trace log cleared.\r\n"));
}
#endif


typedef void(QConsoleView::* CONSOLE_COMMAND_CALLBACK)(const ConsoleCommandParams& params);

struct ConsoleCommandStruct
{
    LPCTSTR pattern;  // %d is a register number, %b is a breakpoint up to the end of the command, %ho is an octal value, %hx is a hex value; see matchCommand()
    CONSOLE_COMMAND_CALLBACK callback;
}
static ConsoleCommands[] =
{
    // IMPORTANT! First list more complex forms with more arguments, then less complex forms
    { _T("?"), &QConsoleView::cmdShowHelp },
    { _T("c"), &QConsoleView::cmdClearConsoleLog },
    { _T("r%d=%ho"), &QConsoleView::cmdSetRegisterValue },
    { _T("r%d %ho"), &QConsoleView::cmdSetRegisterValue },
    { _T("r%d"), &QConsoleView::cmdPrintRegister },
    { _T("r"), &QConsoleView::cmdPrintAllRegisters },
    { _T("rps=%ho"), &QConsoleView::cmdSetRegisterPSW },
    { _T("rps %ho"), &QConsoleView::cmdSetRegisterPSW },
    { _T("rps"), &QConsoleView::cmdPrintRegisterPSW },
    { _T("s"), &QConsoleView::cmdStepInto },
    { _T("so"), &QConsoleView::cmdStepOver },
    { _T("sr"), &QConsoleView::cmdStepOut },
    { _T("k"), &QConsoleView::cmdPrintCallStack },
    { _T("d%ho"), &QConsoleView::cmdPrintDisassembleAtAddress },
    { _T("D%ho"), &QConsoleView::cmdPrintDisassembleAtAddress },
    { _T("d"), &QConsoleView::cmdPrintDisassembleAtPC },
    { _T("D"), &QConsoleView::cmdPrintDisassembleAtPC },
    { _T("a%ho"), &QConsoleView::cmdAssembleAtAddress },
    { _T("a"), &QConsoleView::cmdAssembleAtPC },
    { _T("o%ho"), &QConsoleView::cmdEnterDataAtAddress },
    { _T("ob%ho"), &QConsoleView::cmdEnterDataAtAddress },
    { _T("o"), &QConsoleView::cmdEnterData },
    { _T("ob"), &QConsoleView::cmdEnterData },
    // The hex address can start with b, so hb goes before h
    { _T("hb"), &QConsoleView::cmdEnterData },
    { _T("hb%hx"), &QConsoleView::cmdEnterDataAtAddress },
    { _T("h"), &QConsoleView::cmdEnterData },
    { _T("h%hx"), &QConsoleView::cmdEnterDataAtAddress },
    { _T("u%ho %ho"), &QConsoleView::cmdSaveMemoryFragment },
    { _T("u"), &QConsoleView::cmdSaveMemoryDump },
    { _T("m%ho %ho"), &QConsoleView::cmdSetMemoryAtAddress },
    { _T("m%ho=%ho"), &QConsoleView::cmdSetMemoryAtAddress },
    { _T("m%ho"), &QConsoleView::cmdPrintMemoryDumpAtAddress },
    { _T("mr%d"), &QConsoleView::cmdPrintMemoryDumpAtRegister },
    { _T("m"), &QConsoleView::cmdPrintMemoryDumpAtPC },
    { _T("mo"), &QConsoleView::cmdGotoMonitor },
    { _T("g%ho"), &QConsoleView::cmdRunToAddress },
    { _T("g"), &QConsoleView::cmdRun },
    { _T("b%b"), &QConsoleView::cmdSetBreakpoint },
    { _T("b"), &QConsoleView::cmdPrintAllBreakpoints },
    { _T("bc%b"), &QConsoleView::cmdRemoveBreakpoint },
    { _T("bc"), &QConsoleView::cmdRemoveAllBreakpoints },
    { _T("bd%b"), &QConsoleView::cmdEnableBreakpoint },
    { _T("bd"), &QConsoleView::cmdEnableAllBreakpoints },
    { _T("be%b"), &QConsoleView::cmdEnableBreakpoint },
    { _T("be"), &QConsoleView::cmdEnableAllBreakpoints },
    { _T("w%ho"), &QConsoleView::cmdSetWatchAtAddress },
    { _T("w"), &QConsoleView::cmdPrintAllWatches },
    { _T("wc%ho"), &QConsoleView::cmdRemoveWatchAtAddress },
    { _T("wc"), &QConsoleView::cmdRemoveAllWatches },
#if !defined(PRODUCT)
    { _T("t%ho"), &QConsoleView::cmdTraceLogWithMask },
    { _T("t"), &QConsoleView::cmdTraceLogOnOff },
    { _T("tc"), &QConsoleView::cmdClearTraceLog },
#endif
};
const size_t ConsoleCommandsCount = sizeof(ConsoleCommands) / sizeof(ConsoleCommands[0]);

bool QConsoleView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_edit && event->type() == QEvent::KeyPress)
    {
        int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Up && m_mode == CONSOLE_MODE_COMMAND)
        {
            historyUp();
            return true;
        }
        if (key == Qt::Key_Down && m_mode == CONSOLE_MODE_COMMAND)
        {
            historyDown();
            return true;
        }
        if (key == Qt::Key_Escape && m_mode != CONSOLE_MODE_COMMAND)  // Return to the command mode
        {
            setMode(CONSOLE_MODE_COMMAND);
            return true;
        }
        if (key == Qt::Key_Escape)  // Clear the command; if there is nothing to clear, go to the screen
        {
            m_historyPos = -1;
            if (m_edit->text().isEmpty())
                Global_focusScreen();
            else
                m_edit->clear();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void QConsoleView::commandEdited()
{
    m_historyPos = -1;
}

void QConsoleView::historyAdd(const QString &command)
{
    m_historyPos = -1;
    if (command.isEmpty()) return;

    m_history.removeAll(command);  // No duplicates: an existing copy moves to the newest position
    m_history.append(command);
    if (m_history.size() > CONSOLE_HISTORY_SIZE)
        m_history.removeFirst();
}

void QConsoleView::historyShow()
{
    // setText() does not emit textEdited(), so the position stays
    m_edit->setText(m_historyPos >= 0 ? m_history.at(m_history.size() - 1 - m_historyPos) : QString());
    m_edit->end(false);  // Caret to the end
}

void QConsoleView::historyUp()
{
    if (m_history.isEmpty()) return;
    if (m_historyPos < m_history.size() - 1)
        m_historyPos++;
    historyShow();
}

void QConsoleView::historyDown()
{
    if (m_historyPos == -1) return;
    m_historyPos--;
    historyShow();
}

void QConsoleView::execInputLine()
{
    QString text = m_edit->text();
    (this->*(ConsoleModes[m_mode].execute))(text);
}

// Command mode, Enter pressed
void QConsoleView::execCommand(const QString &text)
{
    m_edit->clear();
    historyAdd(text);  // Added before the execution, so a rejected command can be edited and retried
    this->execConsoleCommand(text);
}

// Parse the number, all of its characters should be digits of the base; max is 0xffff or less
static bool parseNumber(const QString &text, int base, uint max, uint *value)
{
    if (text.isEmpty()) return false;

    uint result = 0;
    for (const QChar ch : text)
    {
        const char c = ch.toLower().toLatin1();
        int digit = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : base;
        if (digit >= base) return false;
        result = result * base + digit;
        if (result > max) return false;
    }
    *value = result;
    return true;
}

// Compare the whole command with the pattern and get the parameters. A space in the pattern is any number of spaces,
// also none; spaces are allowed before the numbers and at the end of the command.
// If the command looks like this one but has a wrong number, the message goes to error, unless there is one already.
bool QConsoleView::matchCommand(const QString &command, const char *pattern, ConsoleCommandParams &params, QString &error)
{
    int pos = 0;
    int octCount = 0;
    bool hasNumber = false;
    while (*pattern != 0)
    {
        if (*pattern == ' ')
        {
            while (pos < command.length() && command[pos].isSpace()) pos++;
            pattern++;
            continue;
        }
        if (*pattern != '%')
        {
            if (pos >= command.length() || command[pos] != QLatin1Char(*pattern))
                return false;
            pos++;
            pattern++;
            continue;
        }

        if (pattern[1] == 'b')
        {
            QString message;
            if (Emulator_BreakpointFromString(command.mid(pos), &params.paramBreakpoint, &message))
                return true;
            if (!message.isEmpty() && error.isEmpty())
                error = "  " + message + "\r\n";
            return false;
        }

        const bool okReg = (pattern[1] == 'd');
        const bool okHex = (!okReg && pattern[2] == 'x');
        pattern += okReg ? 2 : 3;

        while (pos < command.length() && command[pos].isSpace()) pos++;
        const int start = pos;
        while (pos < command.length() && !command[pos].isSpace() && command[pos] != '=') pos++;
        const QString text = command.mid(start, pos - start);
        if (text.isEmpty())
            return false;

        uint value;
        if (!parseNumber(text, okHex ? 16 : okReg ? 10 : 8, okReg ? 7 : 0xffff, &value))
        {
            // Text without digits right after the command name can be just another command
            const char c = text[0].toLower().toLatin1();
            const bool okNumber = hasNumber || (c >= '0' && c <= '9') || (okHex && c >= 'a' && c <= 'f');
            if (okNumber && error.isEmpty())
            {
                if (okReg)
                    error = MESSAGE_INVALID_REGNUM;
                else
                    error = tr("  Invalid value: %1, %2 expected.\r\n")
                            .arg(text, okHex ? tr("hex 0..FFFF") : tr("octal 0..177777"));
            }
            return false;
        }

        hasNumber = true;
        if (okReg)
            params.paramReg1 = (int)value;
        else if (octCount++ == 0)
            params.paramOct1 = (quint16)value;
        else
            params.paramOct2 = (quint16)value;
    }

    while (pos < command.length() && command[pos].isSpace()) pos++;
    return pos == command.length();
}

void QConsoleView::execConsoleCommand(const QString &command)
{
    m_historyPos = -1;  // Also covers the commands put by toolbar and menu
    if (command.isNull() || command.isEmpty()) return;  // Nothing to do

    // Echo command to the log
    this->printConsolePrompt();
    this->printLine(command);

    ConsoleCommandParams params;
    params.commandText = command;
    params.paramReg1 = -1;
    params.paramBreakpoint = { BREAKPOINT_EXEC, 0, 0, BREAKPOINT_ANYPAGE, true, 0, BreakCondition() };
    params.paramOct1 = 0;
    params.paramOct2 = 0;

    // Find matching console command from the list, parse and execute the command
    QString error;
    for (size_t i = 0; i < ConsoleCommandsCount; i++)
    {
        const ConsoleCommandStruct& cmd = ConsoleCommands[i];
        if (matchCommand(command, cmd.pattern, params, error))
        {
            (this->*(cmd.callback))(params);  // Execute the command
            return;
        }
    }

    print(error.isEmpty() ? MESSAGE_UNKNOWN_COMMAND : error);

    //printConsolePrompt();
}
