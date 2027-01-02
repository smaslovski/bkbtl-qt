/*  This file is part of BKBTL.
    Copyright (C) 2027 Stanislav Maslovski
    BKBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    BKBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
BKBTL. If not, see <http://www.gnu.org/licenses/>. */

// mcptools.cpp  Tools of the MCP server
//

#include "stdafx.h"
#include <QApplication>
#include <QBuffer>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include "analysis.h"
#include "Emulator.h"
#include "faketape.h"
#include "mainwindow.h"
#include "mcptools.h"
#include "videorec.h"

const int MCP_MAXFRAMES = 30000;    // 10 minutes of the BK time
const int MCP_MAXRUNTIME = 30000;   // Milliseconds of the real time: the window doesn't respond meanwhile
const int MCP_MAXWAIT = 300;        // Seconds
const int MCP_MAXKEYFRAMES = 6000;  // The longest typing, 2 minutes
const int MCP_KEYFRAMES = 3;        // How long a key is pressed, and the pause after it

static const char* const MCP_INSTRUCTIONS =
    "This is a running emulator of the Soviet home computers BK-0010 and BK-0011M (processor 1801VM1, PDP-11 instructions), "
    "with a debugger. The user sees its window.\n"
    "All addresses and memory values are octal, given as strings: \"1000\", \"177716\". Counts and seconds are ordinary decimal numbers. "
    "Words are little-endian, instructions are at even addresses.\n"
    "Memory map of BK-0010: RAM 000000-077777, where the screen is 040000-077777, then ROM 100000-177577, ports 177600-177777. "
    "BK-0011M has 8 RAM pages of 16K, mapped at 040000-077777 and 100000-137777; 5:040000 means page 5 at this address. "
    "User programs are usually loaded at 1000.\n"
    "Two ways to run the program: \"run\" executes the given number of frames (50 in a second of the BK time) as fast as possible, "
    "returns when they are over or a breakpoint is hit, and leaves the emulator paused; this is best for the analysis. "
    "\"control\" with resume runs it in real time for the user to play or look; \"wait\" then waits for a breakpoint.\n"
    "\"console\" executes commands of the debugger console: breakpoints with conditions, memory search, snapshots to find variables, "
    "code coverage, labels, call stack, assembler. Give it the command ? to see all of them.\n"
    "To see what the program shows, use \"screenshot\". To type, use \"type_text\" and \"press_keys\".";

QString McpTools_GetInstructions()
{
    return MCP_INSTRUCTIONS;
}


//////////////////////////////////////////////////////////////////////
// Helpers

static QString Octal(quint16 value, int width = 6)
{
    return QString("%1").arg(value, width, 8, QLatin1Char('0'));
}

// Octal address, or a label with a point before it
static bool ParseAddress(const QJsonValue& value, quint16* pAddress, McpToolResult& result)
{
    const QString text = value.toString().trimmed();
    MemoryPlace place;
    if (text.startsWith('.') && Labels_FindByName(text.mid(1), &place))
    {
        *pAddress = place.address;
        return true;
    }
    bool ok = !text.isEmpty() && text[0].isDigit();
    if (ok)
        *pAddress = text.toUShort(&ok, 8);
    if (!ok)
    {
        result.error = true;
        result.text = QString("Invalid address: %1. It must be an octal number 0..177777, or a label as .NAME").arg(text);
    }
    return ok;
}

static void Fail(McpToolResult& result, const QString& text)
{
    result.error = true;
    result.text = text;
}

// Like: 001000  012737 000005 002000  MOV     #000005, @#002000  ; COUNT
static QString InstructionToString(quint16 address, const quint16* words, int* pLength)
{
    char strInstr[8];
    char strArgs[32];
    const int length = qMax(1, (int)DisassembleInstruction(words, address, strInstr, strArgs));
    QString codes;
    for (int i = 0; i < length; i++)
        codes += Octal(words[i]) + " ";
    QString text = QString("%1  %2 %3 %4").arg(Octal(address), codes.leftJustified(21), QString(strInstr).leftJustified(7), strArgs).trimmed();
    const QString names = Labels_FindInText(strArgs);
    if (!names.isEmpty())
        text += "  ; " + names;
    *pLength = length;
    return text;
}
static QString InstructionAt(quint16 address, int* pLength)
{
    quint16 words[3];
    int addrtype;
    for (int i = 0; i < 3; i++)
        words[i] = g_pBoard->GetWordView((quint16)(address + i * 2), true, &addrtype);
    return InstructionToString(address, words, pLength);
}

static QString GetStateText()
{
    const CProcessor* pProc = g_pBoard->GetCPU();
    QString text;
    for (int r = 0; r < 8; r++)
        text += QString("%1=%2 ").arg(REGISTER_NAME[r]).arg(Octal(pProc->GetReg(r)));
    const quint16 psw = pProc->GetPSW();
    text += QString("PS=%1 (N=%2 Z=%3 V=%4 C=%5)\n").arg(Octal(psw))
            .arg((psw & PSW_N) != 0).arg((psw & PSW_Z) != 0).arg((psw & PSW_V) != 0).arg((psw & PSW_C) != 0);
    int length;
    const QString label = Labels_Find(pProc->GetPC());
    text += "Next: " + (label.isEmpty() ? QString() : label + ": ") + InstructionAt(pProc->GetPC(), &length);
    if (pProc->IsWaiting())
        text += "\nThe processor is in WAIT, until an interrupt.";
    return text;
}

QString McpTools_GetStopText()
{
    if (g_okEmulatorRunning)
        return "The emulator is still running.\n" + GetStateText();
    return Emulator_GetStopMessage() + "\n" + GetStateText();
}

// Pause the program, if it runs in real time. The console of the debugger tells about it
static void Pause()
{
    if (g_okEmulatorRunning)
        Emulator_Stop();
}

// Run as fast as possible; the emulator must be started. Returns false if it has stopped by itself.
// pFrames - the frames to run, returns how many are left
static bool RunFrames(int* pFrames)
{
    QElapsedTimer timer;
    timer.start();
    Emulator_SetFast(true);
    bool result = true;
    for (; *pFrames > 0 && timer.elapsed() < MCP_MAXRUNTIME; (*pFrames)--)
    {
        McpTools_ProcessKeys();
        if (!Emulator_SystemFrame())
        {
            Emulator_Stop(Emulator_GetStopReason());
            result = false;
            break;
        }
    }
    Emulator_SetFast(false);
    return result;
}

// Run up to this number of frames and pause
static void RunAndPause(int frames, McpToolResult& result)
{
    if (!g_okEmulatorRunning)
        Emulator_Start();
    int left = frames;
    if (RunFrames(&left))
        Emulator_Stop(STOP_TIME);
    result.text = McpTools_GetStopText() + QString("\nFrames executed: %1").arg(frames - left);
    if (left > 0 && Emulator_GetStopReason() == STOP_TIME)
        result.text += QString(", it takes too long");
}


//////////////////////////////////////////////////////////////////////
// Tools

static const struct { const char* name; BKConfiguration configuration; } MACHINES[] =
{
    { "bk0010-basic", BK_CONF_BK0010_BASIC },
    { "bk0010-focal", BK_CONF_BK0010_FOCAL },
    { "bk0010-fdd",   BK_CONF_BK0010_FDD },
    { "bk0011",       BK_CONF_BK0011 },
    { "bk0011-fdd",   BK_CONF_BK0011_FDD },
};

static void Tool_Status(const QJsonObject&, McpToolResult& result)
{
    QString text = "Machine: ";
    for (const auto& item : MACHINES)
    {
        if (item.configuration == g_nEmulatorConfiguration)
            text += item.name;
    }
    if (Settings_GetVM1G())
        text += ", processor 1801VM1G";
    text += g_okEmulatorRunning ? "\nRunning in real time" : "\nPaused. " + (Emulator_GetStopMessage().isEmpty() ? QString("It has not run yet.") : Emulator_GetStopMessage());
    text += QString("\nBK uptime: %1 s\n").arg((double)Emulator_GetUptime(), 0, 'f', 1) + GetStateText();
    text += QString("\nCall stack depth: %1").arg(Emulator_GetCallStack().size());

    text += "\nBreakpoints:";
    if (Emulator_GetBreakpoints().isEmpty())
        text += " none";
    for (const EmulatorBreakpoint& bp : Emulator_GetBreakpoints())
        text += QString("\n  %1, hits: %2%3").arg(Emulator_BreakpointToString(bp)).arg(bp.hits).arg(bp.enabled ? "" : ", disabled");
    if ((g_nEmulatorConfiguration & BK_COPT_FDD) != 0)
    {
        for (int slot = 0; slot < 4; slot++)
        {
            text += QString("\nDrive %1: %2").arg(QChar('A' + slot)).arg(!g_pBoard->IsFloppyImageAttached(slot) ? QString("empty")
                    : Settings_GetFloppyFilePath(slot) + (g_pBoard->IsFloppyReadOnly(slot) ? " (read only)" : ""));
        }
    }
    text += "\nFolder of the tape files: " + Settings_GetTapeFolder();
    if (Analysis_IsCoverageOn())
        text += "\nThe coverage is being recorded";
    const VideoRecorder* pRecorder = Global_getMainWindow()->videoRecorder();
    if (pRecorder->isActive())
        text += QString("\nThe video is being recorded: %1 s, %2").arg(pRecorder->seconds(), 0, 'f', 1).arg(pRecorder->fileName());
    result.text = text;
}

static void Tool_Console(const QJsonObject& args, McpToolResult& result)
{
    QStringList lines;
    for (const QJsonValue& value : args.value("commands").toArray())
        lines += value.toString().split('\n');
    result.text = Global_getMainWindow()->consoleExecute(lines);
    if (g_okEmulatorRunning)
        result.text += "(The emulator is running in real time now)";
}

static void Tool_Run(const QJsonObject& args, McpToolResult& result)
{
    const int frames = args.value("frames").toInt(50);
    quint16 until = 0177777;
    if (args.contains("until") && !ParseAddress(args.value("until"), &until, result))
        return;
    Pause();
    Emulator_SetTempCPUBreakpoint(until);
    RunAndPause(frames, result);
}

static void Tool_Step(const QJsonObject& args, McpToolResult& result)
{
    const QString kind = args.value("kind").toString("into");
    const int count = args.value("count").toInt(1);
    const int frames = args.value("frames").toInt(500);
    Pause();
    if (kind == "out")
    {
        if (count != 1)
            Fail(result, "count is only for into and over");
        else if (!Emulator_StepOut())
            Fail(result, "The call stack is empty");
        else
            RunAndPause(frames, result);
        return;
    }

    QString text;
    for (int i = 0; i < count; i++)
    {
        int length;
        const quint16 pc = g_pBoard->GetCPU()->GetPC();
        text += InstructionAt(pc, &length) + "\n";
        if (kind == "into")
        {
            Emulator_StepInto();
            continue;
        }
        Emulator_StepOver();
        if (!g_okEmulatorRunning)
            continue;  // It was a jump
        RunAndPause(frames, result);
        if (Emulator_GetStopReason() != STOP_STEP)
        {
            result.text = text + result.text;  // A breakpoint, or too many frames
            return;
        }
    }
    result.text = text + GetStateText();
}

static void Tool_Control(const QJsonObject& args, McpToolResult& result)
{
    const QString action = args.value("action").toString();
    if (action == "resume")
    {
        if (!g_okEmulatorRunning)
            Emulator_Start();
        result.text = "The emulator is running in real time.";
    }
    else if (action == "pause")
    {
        const bool okWasRunning = g_okEmulatorRunning;
        Pause();
        result.text = (okWasRunning ? QString() : "It was paused already. ") + McpTools_GetStopText();
    }
    else
    {
        Pause();
        Emulator_Reset();
        result.text = "The computer is reset and paused.\n" + GetStateText();
    }
}

static void Tool_Wait(const QJsonObject& args, McpToolResult& result)
{
    if (g_okEmulatorRunning)
        result.waitSeconds = args.value("seconds").toInt(30);
    else
        result.text = McpTools_GetStopText();
}

static void Tool_Screenshot(const QJsonObject& args, McpToolResult& result)
{
    const int mode = args.value("color").toBool(true) ? 1 : 0;  // 512 x 256: the pixels as they are
    int width, height;
    Emulator_GetScreenSize(mode, &width, &height);
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::black);
    Emulator_PrepareScreenRGB32(image.bits(), mode);
    QBuffer buffer(&result.png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
}

//////////////////////////////////////////////////////////////////////
// Keyboard

static const struct { const char* name; quint8 scan; } KEYS[] =
{
    { "enter", 0012 }, { "space", 0040 }, { "backspace", 0030 }, { "tab", 0211 },
    { "left", 0010 }, { "right", 0031 }, { "up", 0032 }, { "down", 0033 },
    { "rus", 0016 }, { "lat", 0017 }, { "lower", BK_KEY_LOWER }, { "upper", BK_KEY_UPPER },
    { "stop", BK_KEY_STOP }, { "kt", 0003 }, { "sbr", 0014 }, { "vs", 0023 },
    { "insert", 0027 }, { "delete", 0026 }, { "repeat", BK_KEY_REPEAT },
    { "joy_left", BK_KEY_JOYSTICK_LEFT }, { "joy_right", BK_KEY_JOYSTICK_RIGHT },
    { "joy_up", BK_KEY_JOYSTICK_UP }, { "joy_down", BK_KEY_JOYSTICK_DOWN },
    { "joy_button1", BK_KEY_JOYSTICK_BUTTON1 }, { "joy_button2", BK_KEY_JOYSTICK_BUTTON2 },
    { "joy_button3", BK_KEY_JOYSTICK_BUTTON3 }, { "joy_button4", BK_KEY_JOYSTICK_BUTTON4 },
};

// Code of the character in the BK encoding, 7 bits; -1 if there is no such key
static int CharToBkCode(QChar ch, bool* pRussian)
{
    *pRussian = false;
    if (ch == '\n')
        return 0012;
    if (ch.unicode() >= 32 && ch.unicode() < 127)
        return ch.unicode();
    for (int code = 0300; code < 0400; code++)
    {
        if (Translate_BK_Unicode((quint8)code) == ch.unicode())
        {
            *pRussian = true;
            return code & 0177;
        }
    }
    return -1;
}

// The keys to press one after another. McpTools_ProcessKeys() goes through them, one step for each frame.
// If the program runs in real time, it does so meanwhile too: the user sees and hears it as usual
struct KeyStep
{
    quint8 scan, modifiers;
    int frames;     // How long it is pressed
    QString label;  // For the message, if it is interrupted; empty for the changes of the keyboard mode
};
static QVector<KeyStep> m_keySteps;
static int m_keyStep = 0;
static int m_keyFrame = 0;  // Frames since the key was pressed
static bool m_okKeyDown = false;

static void AddKey(quint8 scan, quint8 modifiers, int frames, const QString& label)
{
    m_keySteps.append({ scan, modifiers, frames, label });
}
// Change the modes of the keyboard, only if they are different: ЗАГЛ/СТР, РУС/ЛАТ
static void AddKeyboardMode(bool russian, bool lower, bool* pRussian, bool* pLower)
{
    if (*pRussian != russian)
        AddKey(russian ? 0016 : 0017, 0, MCP_KEYFRAMES, QString());
    if (*pLower != lower)
        AddKey(lower ? BK_KEY_LOWER : BK_KEY_UPPER, 0, MCP_KEYFRAMES, QString());
    *pRussian = russian;
    *pLower = lower;
}

static bool IsPressingKeys()
{
    return m_keyStep < m_keySteps.size();
}

void McpTools_ProcessKeys()
{
    if (!IsPressingKeys())
        return;
    const KeyStep& step = m_keySteps[m_keyStep];
    if (m_keyFrame == 0)
        Emulator_KeyEvent(step.scan, true, step.modifiers);
    else if (m_keyFrame == step.frames)
        Emulator_KeyEvent(step.scan, false, step.modifiers);
    m_okKeyDown = m_keyFrame < step.frames;
    m_keyFrame++;
    if (m_keyFrame >= step.frames + MCP_KEYFRAMES)
    {
        m_keyFrame = 0;
        m_keyStep++;
    }
}

void McpTools_CancelKeys()
{
    if (IsPressingKeys() && m_okKeyDown)
        Emulator_KeyEvent(m_keySteps[m_keyStep].scan, false, m_keySteps[m_keyStep].modifiers);
    m_keySteps.clear();
    m_keyStep = m_keyFrame = 0;
    m_okKeyDown = false;
}

bool McpTools_IsKeysOver()
{
    return !IsPressingKeys() || !g_okEmulatorRunning || FakeTape_IsBusy();
}

McpToolResult McpTools_GetKeysResult()
{
    McpToolResult result = { QString(), false, QByteArray(), 0, false };
    if (!IsPressingKeys())
        result.text = "Done. " + McpTools_GetStopText();
    else
    {
        QString done;
        for (int i = 0; i < m_keyStep; i++)
            done += m_keySteps[i].label;
        Fail(result, "Interrupted, typed before that: " + (done.isEmpty() ? QString("nothing") : done) + "\n"
                + (FakeTape_IsBusy() ? QString("The program uses the tape, the user has to choose the file in the dialog.\n") : QString())
                + McpTools_GetStopText());
    }
    McpTools_CancelKeys();
    return result;
}

static void StartKeys(McpToolResult& result)
{
    int frames = 0;
    for (const KeyStep& step : m_keySteps)
        frames += step.frames + MCP_KEYFRAMES;
    if (frames > MCP_MAXKEYFRAMES)
    {
        m_keySteps.clear();
        Fail(result, QString("It takes %1 frames, and the limit is %2: split it into parts").arg(frames).arg(MCP_MAXKEYFRAMES));
        return;
    }
    if (g_okEmulatorRunning)
    {
        result.waitKeys = true;
        result.waitSeconds = frames * 2 / FRAMERATE + 10;  // Twice the needed time, if this computer is slow
        return;
    }
    Emulator_Start();
    if (RunFrames(&frames))
        Emulator_Stop(STOP_TIME);
    result = McpTools_GetKeysResult();
}

static void Tool_TypeText(const QJsonObject& args, McpToolResult& result)
{
    const QString text = args.value("text").toString().remove('\r');
    bool russian;
    for (const QChar ch : text)
    {
        if (CharToBkCode(ch, &russian) < 0)
        {
            Fail(result, QString("The BK keyboard has no such character: %1").arg(ch));
            return;
        }
    }
    if (text.isEmpty())
    {
        Fail(result, "The text is empty");
        return;
    }

    const bool oldRussian = g_pBoard->IsKeyboardRussian(), oldLower = g_pBoard->IsKeyboardLower();
    bool nowRussian = oldRussian, nowLower = oldLower;
    for (const QChar ch : text)
    {
        int code = CharToBkCode(ch, &russian);
        if (code >= 0100)
        {
            // The letters. Small Latin ones have bit 040, the Russian ones are the other way round
            AddKeyboardMode(russian, ((code & 040) != 0) != russian, &nowRussian, &nowLower);
            code &= ~040;
        }
        AddKey((quint8)code, 0, MCP_KEYFRAMES, ch);
    }
    AddKeyboardMode(oldRussian, oldLower, &nowRussian, &nowLower);
    StartKeys(result);
}

static void Tool_PressKeys(const QJsonObject& args, McpToolResult& result)
{
    const int frames = args.value("frames").toInt(MCP_KEYFRAMES);
    for (const QJsonValue& value : args.value("keys").toArray())
    {
        QString name = value.toString();
        quint8 scan = 0, keyModifiers = 0;
        static const struct { const char* name; quint8 modifier; } MODIFIERS[] =
        {
            { "ar2+", BK_KEYMOD_AR2 }, { "shift+", BK_KEYMOD_SHIFT }, { "su+", BK_KEYMOD_SU },
        };
        for (const auto& item : MODIFIERS)
        {
            if (name.startsWith(item.name))
            {
                keyModifiers |= item.modifier;
                name = name.mid((int)strlen(item.name));
            }
        }
        for (const auto& item : KEYS)
        {
            if (name == item.name)
                scan = item.scan;
        }
        if (name.length() == 1 && name[0].unicode() > 32 && name[0].unicode() < 127)
            scan = (quint8)(name[0].isLower() ? name[0].unicode() - 040 : name[0].unicode());
        if (scan == 0)
        {
            m_keySteps.clear();
            Fail(result, "Unknown key: " + value.toString());
            return;
        }
        AddKey(scan, keyModifiers, frames, value.toString() + " ");
    }
    StartKeys(result);
}

//////////////////////////////////////////////////////////////////////
// Memory

static void Tool_ReadMemory(const QJsonObject& args, McpToolResult& result)
{
    quint16 start;
    if (!ParseAddress(args.value("address"), &start, result))
        return;
    const int length = args.value("length").toInt(128);
    const int page = args.value("page").toInt(-1);
    const bool okBytes = args.value("format").toString() == "bytes";
    if (page >= 0 && ((g_nEmulatorConfiguration & BK_COPT_BK0011) == 0 || start < 0040000 || start + length > 0140000))
    {
        Fail(result, "The RAM pages are only in BK-0011M, at addresses 040000..137777");
        return;
    }

    const int end = qMin(start + length, 0200000);
    QString text;
    for (int line = start & ~1; line < end; line += 16)
    {
        QString values, chars;
        for (int address = line; address < line + 16 && address < end; address += 2)
        {
            int addrtype = ADDRTYPE_RAM;
            quint16 word = page >= 0 ? g_pBoard->GetRAMWord((quint8)page, (quint16)(address & 037777))
                    : g_pBoard->GetWordView((quint16)address, false, &addrtype);
            addrtype &= ADDRTYPE_MASK;
            if (addrtype == ADDRTYPE_IO)
                word = g_pBoard->GetPortView((quint16)address);
            if (addrtype == ADDRTYPE_DENY)
                values += okBytes ? " --- ---" : " ------";
            else
                values += okBytes ? " " + Octal(word & 0377, 3) + " " + Octal(word >> 8, 3) : " " + Octal(word);
            for (int i = 0; i < 2; i++)
            {
                const quint8 ch = (quint8)(i == 0 ? word & 0377 : word >> 8);
                chars += ch < 32 ? QChar('.') : QChar(Translate_BK_Unicode(ch));
            }
        }
        text += Octal((quint16)line) + " " + values.leftJustified(okBytes ? 64 : 56) + "  " + chars + "\n";
    }
    result.text = text;
}

static void Tool_Disassemble(const QJsonObject& args, McpToolResult& result)
{
    quint16 address = g_pBoard->GetCPU()->GetPC();
    if (args.contains("address") && !ParseAddress(args.value("address"), &address, result))
        return;
    address &= ~1;
    const int count = args.value("count").toInt(30);
    for (int i = 0; i < count; i++)
    {
        const QString label = Labels_Find(address);
        if (!label.isEmpty())
            result.text += label + ":\n";
        int length;
        result.text += InstructionAt(address, &length) + "\n";
        address = (quint16)(address + length * 2);
    }
}

static void Tool_History(const QJsonObject& args, McpToolResult& result)
{
    const int count = qMin(args.value("count").toInt(50), Emulator_GetHistoryLength());
    for (int i = count - 1; i >= 0; i--)
    {
        const InstructionRecord& record = Emulator_GetHistoryRecord(i);
        int length;
        if (record.interrupt)
            result.text += QString("%1  interrupt %2 %3, the handler is %4\n").arg(Octal(record.pc), Octal(record.words[0], 3),
                    Emulator_GetInterruptName(record.words[0]), Octal(record.words[1]));
        else
            result.text += InstructionToString(record.pc, record.words, &length) + "\n";
    }
    if (count == 0)
        result.text = "The history is empty.";
}

//////////////////////////////////////////////////////////////////////
// Files and the configuration

static void Tool_LoadBin(const QJsonObject& args, McpToolResult& result)
{
    const QString path = args.value("path").toString();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        Fail(result, QString("Failed to open %1: %2").arg(path, file.errorString()));
        return;
    }
    const QByteArray data = file.read(4 + 65536 + 1);
    auto word = [&data](int pos) { return (quint8)data[pos] | ((quint8)data[pos + 1] << 8); };
    const int size = data.size() >= 4 ? word(2) : 0;
    quint16 address = data.size() >= 4 ? (quint16)word(0) : 0;
    if (size == 0 || data.size() < 4 + size)
    {
        Fail(result, "This is not a BK .BIN file: two words, the address and the length, and then the data are expected");
        return;
    }
    if (args.contains("address") && !ParseAddress(args.value("address"), &address, result))
        return;
    for (int i = 0; i < size; i++)
    {
        int addrtype;
        g_pBoard->GetWordView((quint16)((address + i) & ~1), false, &addrtype);
        if (address + i > 0177777 || (addrtype & ADDRTYPE_MASK) != ADDRTYPE_RAM)
        {
            Fail(result, QString("The file is for %1, length %2 (octal); there is no RAM at %3. Nothing is loaded")
                    .arg(Octal(address), Octal((quint16)size), Octal((quint16)(address + i))));
            return;
        }
    }
    Pause();
    for (int i = 0; i < size; i++)
        g_pBoard->SetByte((quint16)(address + i), (quint8)data[4 + i]);
    result.text = QString("Loaded at %1-%2.").arg(Octal(address), Octal((quint16)(address + size - 1)));
    if (args.value("set_pc").toBool(false))
        g_pBoard->GetCPU()->SetPC(address);
    result.text += " The emulator is paused.\n" + GetStateText();
}

static void Tool_State(const QJsonObject& args, McpToolResult& result)
{
    const QString path = args.value("path").toString();
    const bool okSave = args.value("action").toString() == "save";
    if (path.isEmpty())
        Fail(result, "The path is empty");
    else if (okSave && QFile::exists(path) && !args.value("overwrite").toBool(false))
        Fail(result, "The file exists already. Use overwrite to replace it: " + path);
    else if (!okSave && !QFile::exists(path))
        Fail(result, "No such file: " + path);
    else if (okSave ? !Emulator_SaveImage(path) : !Emulator_LoadImage(path))
        Fail(result, okSave ? "Failed to save the state" : "Failed to load the state");
    else
        result.text = okSave ? "The state is saved to " + QFileInfo(path).absoluteFilePath()
                : "The state is loaded, the emulator is paused.\n" + GetStateText();
}

static QString ScreenSizeToString(int mode)
{
    int width, height;
    Emulator_GetScreenSize(mode, &width, &height);
    return QString("%1x%2").arg(width).arg(height);
}

static void Tool_RecordVideo(const QJsonObject& args, McpToolResult& result)
{
    MainWindow* pWindow = Global_getMainWindow();
    const VideoRecorder* pRecorder = pWindow->videoRecorder();
    const QString path = args.value("path").toString();
    QString error;
    if (args.value("action").toString() == "start")
    {
        // It doesn't depend on the window, so the same request always makes the same video
        const QString size = args.value("size").toString("1024x768");
        const int scanlines = args.value("scanlines").toInt(0);
        int mode = 0;
        while (mode < 10 && ScreenSizeToString(mode) != size)
            mode += 2;
        if (args.value("color").toBool(true))  // The modes go in pairs: black and white, color
            mode++;
        if (path.isEmpty())
            Fail(result, "The path is empty");
        else if (scanlines > 0 && !Emulator_HasScanlines(mode))
            Fail(result, QString("There are no scanlines in the size %1, only in 1024x768 and 1536x1024").arg(ScreenSizeToString(mode)));
        else if (QFile::exists(path) && !args.value("overwrite").toBool(false))
            Fail(result, "The file exists already. Use overwrite to replace it: " + path);
        else if (!pWindow->startVideo(QFileInfo(path).absoluteFilePath(), mode, scanlines, &error))
            Fail(result, error);
        else
        {
            result.text = QString("Recording in %1, %2").arg((mode & 1) ? "color" : "black and white").arg(ScreenSizeToString(mode));
            if (Emulator_HasScanlines(mode))
                result.text += QString(", scanlines %1%").arg(scanlines);
            result.text += " to " + pRecorder->fileName();
        }
    }
    else if (!pRecorder->isActive())
        Fail(result, "No video is being recorded");
    else if (!pWindow->stopVideo(&error))
        Fail(result, error);
    else
        result.text = QString("The video is saved: %1 s, %2").arg(pRecorder->seconds(), 0, 'f', 2).arg(pRecorder->fileName());
}

static void Tool_Disk(const QJsonObject& args, McpToolResult& result)
{
    const int slot = args.value("drive").toString()[0].toLatin1() - 'A';
    const QString path = args.value("path").toString();
    if ((g_nEmulatorConfiguration & BK_COPT_FDD) == 0)
    {
        Fail(result, "This machine has no drives. Use configure to select bk0010-fdd or bk0011-fdd");
        return;
    }
    if (!path.isEmpty() && !QFile::exists(path))
    {
        Fail(result, "No such file: " + path);
        return;
    }
    if (g_pBoard->IsFloppyImageAttached(slot))
        g_pBoard->DetachFloppyImage(slot);
    Settings_SetFloppyFilePath(slot, nullptr);
    if (path.isEmpty())
        result.text = "The drive is empty now.";
    else if (!g_pBoard->AttachFloppyImage(slot, qPrintable(path)))
        Fail(result, "Failed to attach the disk image, the drive is empty");
    else
    {
        Settings_SetFloppyFilePath(slot, path);
        result.text = QString("Attached%1. Writing by the BK program changes this file.").arg(g_pBoard->IsFloppyReadOnly(slot) ? " as read only" : "");
    }
}

static void Tool_Configure(const QJsonObject& args, McpToolResult& result)
{
    const QString folder = args.value("tape_folder").toString();
    if (!folder.isEmpty())
    {
        if (!QFileInfo(folder).isDir())
        {
            Fail(result, "No such folder: " + folder);
            return;
        }
        Settings_SetTapeFolder(folder);
        result.text = "The tape files are in " + folder + "\n";
    }
    for (const auto& item : MACHINES)
    {
        if (args.value("machine").toString() != item.name)
            continue;
        Pause();
        if (!Emulator_InitConfiguration(item.configuration))
        {
            Fail(result, "Failed to change the machine");
            return;
        }
        Settings_SetConfiguration(item.configuration);
        Emulator_AttachRememberedFloppies();
        result.text += QString("The machine is %1 now. It is reset and paused.").arg(item.name);
    }
    if (result.text.isEmpty())
        Fail(result, "Nothing to change: machine or tape_folder is expected");
}


//////////////////////////////////////////////////////////////////////
// List of the tools

struct McpTool
{
    const char* name;
    bool readOnly;
    const char* description;
    const char* properties;  // JSON Schema of the arguments
    const char* required;
    void (*callback)(const QJsonObject& args, McpToolResult& result);
};
static const McpTool TOOLS[] =
{
    {
        "status", true,
        "State of the emulator: the machine, running or paused and why it has stopped, registers, next instruction, breakpoints, disks.",
        "{}", "[]", Tool_Status
    },
    {
        "console", false,
        "Execute commands of the debugger console, one after another, and get their output. The command ? lists all of them. "
        "Numbers are octal. The most useful: "
        "b1000 (breakpoint), bw2000 / br177716 (stop after writing / reading), b1000 if r0=5 and @2000<>0 (condition), bint60, bemt16, "
        "b (list), bc (remove all), bcw2000 (remove one); k (call stack); r (registers), r0 177 (set); m2000 (dump), m2000 123 (write a word); "
        "f 12737 ? 177716 (find words), fb (bytes), ft TEXT (text); "
        "ms (snapshot of RAM), mcb if val=old-1 (compare the bytes with it), mnb if val=old-1 (the same and keep only the found ones); "
        "v+ (start the coverage), v (executed), vr (read), vw (written), vn (executed for the first time since the last vn), v-; "
        "l1000 NAME (label), l (list), lw FILE, lr FILE (save, load); .NAME can replace an address in the commands. "
        "a1000 starts the assembler: the next items are instructions, one in each, like MOV #5, @#2000, an empty item ends it. "
        "o2000 in the same way takes lines of octal words, ob2000 of bytes. "
        "To run the program use the tools run and step: the commands g, so, sr leave it running in real time.",
        "{\"commands\": {\"type\": \"array\", \"items\": {\"type\": \"string\"}, \"description\": \"The commands, or the lines for the assembler and the data input\"}}",
        "[\"commands\"]", Tool_Console
    },
    {
        "run", false,
        "Run the program as fast as possible and pause it. It stops earlier at a breakpoint, or at the address until. "
        "A minute of the BK time takes about a second.",
        "{\"frames\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 30000, \"description\": \"How long to run, 50 frames are a second of the BK time. Default 50\"},"
        " \"until\": {\"type\": \"string\", \"description\": \"Octal address, or .LABEL: stop before the instruction there\"}}",
        "[]", Tool_Run
    },
    {
        "step", false,
        "Execute one or several instructions of the paused program and show them. "
        "into: one instruction, enters the subroutines; over: with the called subroutine as a whole; out: run until the return from the current subroutine or interrupt.",
        "{\"kind\": {\"type\": \"string\", \"enum\": [\"into\", \"over\", \"out\"], \"description\": \"Default into\"},"
        " \"count\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 500, \"description\": \"How many steps, default 1\"},"
        " \"frames\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 30000, \"description\": \"Limit for one step over or out, default 500\"}}",
        "[]", Tool_Step
    },
    {
        "control", false,
        "resume: run in real time, so that the user can play, until pause or a breakpoint; pause; reset: restart the computer, leaves it paused.",
        "{\"action\": {\"type\": \"string\", \"enum\": [\"resume\", \"pause\", \"reset\"]}}", "[\"action\"]", Tool_Control
    },
    {
        "wait", true,
        "Wait until the program running in real time stops at a breakpoint, or the user pauses it, or the time is over.",
        "{\"seconds\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 300, \"description\": \"Real time, default 30\"}}", "[]", Tool_Wait
    },
    {
        "screenshot", true,
        "Picture of the BK screen, 512 x 256. The real screen is 4:3, so the picture looks flattened.",
        "{\"color\": {\"type\": \"boolean\", \"description\": \"true: 4 colors, 256 dots in a line; false: black and white, 512 dots, better for small text. Default true\"}}",
        "[]", Tool_Screenshot
    },
    {
        "type_text", false,
        "Type the text on the BK keyboard, Latin or Russian; a new line is the key ENTER. The program runs while the keys are pressed, "
        "6 frames for each: in real time if it was running, otherwise fast, and then it is paused again.",
        "{\"text\": {\"type\": \"string\"}}", "[\"text\"]", Tool_TypeText
    },
    {
        "press_keys", false,
        "Press the keys one after another. Names: enter space backspace tab left right up down rus lat lower upper stop kt sbr vs insert delete repeat "
        "joy_left joy_right joy_up joy_down joy_button1..joy_button4, or one character of the key, like A or 1. "
        "With a modifier: ar2+1, shift+1, su+C. stop is the key СТОП, it interrupts the program. The program runs meanwhile, as in type_text. "
        "Many games look at the keyboard only from time to time, for example between the steps of the animation or the music: "
        "if a key seems to be ignored, hold it longer, with frames 15..75.",
        "{\"keys\": {\"type\": \"array\", \"items\": {\"type\": \"string\"}},"
        " \"frames\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 500, \"description\": \"How long to hold each key, 50 is a second. Default 3\"}}",
        "[\"keys\"]", Tool_PressKeys
    },
    {
        "read_memory", true,
        "Dump of the memory or the ports, in octal, with the text. ------ means that there is no memory.",
        "{\"address\": {\"type\": \"string\", \"description\": \"Octal address, or .LABEL\"},"
        " \"length\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 8192, \"description\": \"Decimal number of bytes, default 128\"},"
        " \"format\": {\"type\": \"string\", \"enum\": [\"words\", \"bytes\"], \"description\": \"Default words\"},"
        " \"page\": {\"type\": \"integer\", \"minimum\": 0, \"maximum\": 7, \"description\": \"BK-0011M: RAM page to read, even if it is not mapped now; the address is then 40000..137777\"}}",
        "[\"address\"]", Tool_ReadMemory
    },
    {
        "disassemble", true,
        "Disassemble the instructions from the address.",
        "{\"address\": {\"type\": \"string\", \"description\": \"Octal address, or .LABEL; default is the current PC\"},"
        " \"count\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 1000, \"description\": \"Number of instructions, default 30\"}}",
        "[]", Tool_Disassemble
    },
    {
        "history", true,
        "The last executed instructions and interrupts, the latest is at the end. It shows how the program came to the current place.",
        "{\"count\": {\"type\": \"integer\", \"minimum\": 1, \"maximum\": 256, \"description\": \"Default 50\"}}", "[]", Tool_History
    },
    {
        "load_bin", false,
        "Load a BK .BIN file from the disk of the user into the memory, and pause.",
        "{\"path\": {\"type\": \"string\", \"description\": \"Full path\"},"
        " \"address\": {\"type\": \"string\", \"description\": \"Octal address to load at, default is the one in the file\"},"
        " \"set_pc\": {\"type\": \"boolean\", \"description\": \"Also set PC to the load address, to start the program with run. Default false\"}}",
        "[\"path\"]", Tool_LoadBin
    },
    {
        "state", false,
        "Save the whole state of the computer to a file, or load it. Useful to repeat an experiment from the same moment. "
        "Loading also selects the machine of the state. The disks are not a part of it.",
        "{\"action\": {\"type\": \"string\", \"enum\": [\"save\", \"load\"]},"
        " \"path\": {\"type\": \"string\", \"description\": \"Full path, usually *.bkst\"},"
        " \"overwrite\": {\"type\": \"boolean\", \"description\": \"save: replace the existing file. Default false\"}}",
        "[\"action\", \"path\"]", Tool_State
    },
    {
        "record_video", false,
        "Record the screen and the sound to a video file, 50 frames a second. The time in the video is the BK time: "
        "with the tool run the video is made faster than the real time, and it is the same. Nothing is recorded on pause.",
        "{\"action\": {\"type\": \"string\", \"enum\": [\"start\", \"stop\"]},"
        " \"path\": {\"type\": \"string\", \"description\": \"start: full path. *.mp4 needs the program ffmpeg; *.avi is lossless and needs nothing\"},"
        " \"color\": {\"type\": \"boolean\", \"description\": \"start: true: 4 colors, false: black and white. Default true\"},"
        " \"size\": {\"type\": \"string\", \"enum\": [\"512x256\", \"512x384\", \"768x512\", \"896x512\", \"1024x768\", \"1536x1024\"],"
        " \"description\": \"start: default 1024x768, it has the proportions of the real screen. 512x256 is the pixels as they are, so it looks flattened\"},"
        " \"scanlines\": {\"type\": \"integer\", \"minimum\": 0, \"maximum\": 100, \"description\": \"start: only for 1024x768 and 1536x1024: opacity of the dark lines, 100 is black, 0 is none. Default 0\"},"
        " \"overwrite\": {\"type\": \"boolean\", \"description\": \"start: replace the existing file. Default false\"}}",
        "[\"action\"]", Tool_RecordVideo
    },
    {
        "disk", false,
        "Put a disk image into the drive, or take it out.",
        "{\"drive\": {\"type\": \"string\", \"enum\": [\"A\", \"B\", \"C\", \"D\"]},"
        " \"path\": {\"type\": \"string\", \"description\": \"Full path of the image; without it the drive becomes empty\"}}",
        "[\"drive\"]", Tool_Disk
    },
    {
        "configure", false,
        "Change the machine, this resets it, or the folder where the BK tape commands find their .BIN files.",
        "{\"machine\": {\"type\": \"string\", \"enum\": [\"bk0010-basic\", \"bk0010-focal\", \"bk0010-fdd\", \"bk0011\", \"bk0011-fdd\"]},"
        " \"tape_folder\": {\"type\": \"string\", \"description\": \"Full path\"}}",
        "[]", Tool_Configure
    },
};

static const McpTool* FindTool(const QString& name)
{
    for (const McpTool& tool : TOOLS)
    {
        if (name == tool.name)
            return &tool;
    }
    return nullptr;
}
static QJsonObject GetToolProperties(const McpTool& tool)
{
    const QJsonDocument document = QJsonDocument::fromJson(tool.properties);
    ASSERT(document.isObject());
    return document.object();
}

QJsonArray McpTools_GetList()
{
    QJsonArray list;
    for (const McpTool& tool : TOOLS)
    {
        const QJsonObject schema
        {
            { "type", "object" },
            { "properties", GetToolProperties(tool) },
            { "required", QJsonDocument::fromJson(tool.required).array() },
            { "additionalProperties", false },
        };
        const QJsonObject annotations { { "readOnlyHint", tool.readOnly }, { "openWorldHint", false } };
        list.append(QJsonObject { { "name", tool.name }, { "description", QString::fromUtf8(tool.description) },
            { "inputSchema", schema }, { "annotations", annotations } });
    }
    return list;
}

bool McpTools_Exists(const QString& name)
{
    return FindTool(name) != nullptr;
}

// Check the arguments against the schema; returns the message, empty if they are right
static QString CheckArguments(const McpTool& tool, const QJsonObject& arguments)
{
    const QJsonObject properties = GetToolProperties(tool);
    for (const QJsonValue& name : QJsonDocument::fromJson(tool.required).array())
    {
        if (!arguments.contains(name.toString()))
            return "A required argument is missing: " + name.toString();
    }
    for (const QString& name : arguments.keys())
    {
        if (!properties.contains(name))
            return QString("Unknown argument: %1. The arguments are: %2").arg(name, QStringList(properties.keys()).join(", "));
        const QJsonObject property = properties.value(name).toObject();
        const QString type = property.value("type").toString();
        const QJsonValue value = arguments.value(name);
        bool ok = type == "string" ? value.isString() : type == "boolean" ? value.isBool() : type == "array" ? value.isArray() : value.isDouble();
        if (!ok)
            return QString("The argument %1 must be %2").arg(name, type == "string" ? "a string" : type == "integer" ? "a number" : "of type " + type);
        if (type == "integer")
        {
            const double number = value.toDouble();
            if (number != (int)number || number < property.value("minimum").toInt() || number > property.value("maximum").toInt())
                return QString("The argument %1 must be a whole number %2..%3").arg(name)
                       .arg(property.value("minimum").toInt()).arg(property.value("maximum").toInt());
        }
        if (type == "array")
        {
            for (const QJsonValue& item : value.toArray())
                ok = ok && item.isString();
            if (!ok)
                return QString("The argument %1 must be an array of strings").arg(name);
        }
        const QJsonArray choices = property.value("enum").toArray();
        if (!choices.isEmpty() && !choices.contains(value))
        {
            QStringList names;
            for (const QJsonValue& choice : choices)
                names.append(choice.toString());
            return QString("The argument %1 must be one of: %2").arg(name, names.join(", "));
        }
    }
    return QString();
}

McpToolResult McpTools_Call(const QString& name, const QJsonObject& arguments)
{
    McpToolResult result = { QString(), false, QByteArray(), 0, false };
    const McpTool* pTool = FindTool(name);
    ASSERT(pTool != nullptr);
    const QString message = CheckArguments(*pTool, arguments);
    if (!message.isEmpty())
    {
        Fail(result, message);
        return result;
    }
    if (QApplication::activeModalWidget() != nullptr)
    {
        Fail(result, "A dialog is open in the emulator, the user has to close it first: " + QApplication::activeModalWidget()->windowTitle());
        return result;
    }

    if (!pTool->readOnly && IsPressingKeys())
    {
        Fail(result, "The keys of another request are still being pressed");
        return result;
    }

    // Nobody may be there to answer the dialogs
    QStringList alerts;
    Alert_SetCollector(&alerts);
    pTool->callback(arguments, result);
    Alert_SetCollector(nullptr);
    if (!alerts.isEmpty())
        result.text += "\nMessages of the emulator:\n" + alerts.join("\n");

    if (!pTool->readOnly)
    {
        Global_UpdateMenu();
        Global_UpdateAllViews();
    }
    return result;
}
