/*  This file is part of BKBTL.
    BKBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    BKBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
BKBTL. If not, see <http://www.gnu.org/licenses/>. */

// Emulator.cpp

#include "stdafx.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include "main.h"
#include "mainwindow.h"
#include "Emulator.h"
#include "faketape.h"
#include "emubase/Emubase.h"
#include "qsoundout.h"
#include "videorec.h"
#include <QTime>
#include <algorithm>
#include <cmath>
#include <QFile>
#include <QRegularExpression>
#include "analysis.h"


//////////////////////////////////////////////////////////////////////


CMotherboard* g_pBoard = nullptr;
static QSoundOut * g_sound = nullptr;
BKConfiguration g_nEmulatorConfiguration;  // Current configuration

static bool g_okEmulatorInitialized = false;
bool g_okEmulatorRunning = false;

static QVector<EmulatorBreakpoint> m_EmulatorBreakpoints;
static quint16 m_wEmulatorTempCPUBreakpoint = 0177777;
static bool m_okEmulatorStepOver = false;  // The temporary breakpoint is the end of Step Over
static EmulatorStopReason m_EmulatorStopReason = STOP_USER;
static EmulatorBreakpointStop m_EmulatorBreakpointStop;
static EmulatorStopReason m_EmulatorEventReason = STOP_MEMORY;  // For the stop which is asked, but not done yet
static int m_EmulatorStepOutSP = -1;  // Step Out is done when SP is above this; -1 = no Step Out
static quint16 m_wEmulatorStepOutAddress = 0;  // The subroutine to return from
static bool m_okEmulatorStepInto = false;  // Inside Emulator_StepInto(), only the ordinary history callbacks work
int m_wEmulatorWatchesCount = 0;
quint16 m_EmulatorWatches[MAX_WATCHESCOUNT + 1];  // The last element is always 0177777, the end of the list

static bool m_okEmulatorSound = false;
static VideoRecorder* m_pEmulatorVideoRecorder = nullptr;
static int m_nEmulatorCovox = COVOX_OFF;
static int m_nEmulatorScanlines = 100;

static long m_nFrameCount = 0;
static QElapsedTimer m_emulatorTime;
static int m_nTickCount = 0;
static quint32 m_dwEmulatorUptime = 0;  // BK uptime, seconds, from turn on or reset, increments every FRAMERATE frames
static long m_nUptimeFrameCount = 0;

quint8* g_pEmulatorRam;  // RAM values - for change tracking
quint8* g_pEmulatorChangedRam;  // RAM change flags
quint16 g_wEmulatorCpuPC = 0177777;      // Current PC value
quint16 g_wEmulatorPrevCpuPC = 0177777;  // Previous PC value

static const int KEYEVENT_QUEUE_SIZE = 32;
static quint16 m_EmulatorKeyQueue[KEYEVENT_QUEUE_SIZE];
static int m_EmulatorKeyQueueTop = 0;
static int m_EmulatorKeyQueueBottom = 0;
static int m_EmulatorKeyQueueCount = 0;

void CALLBACK Emulator_TeletypeCallback(quint8 symbol);

void CALLBACK Emulator_FeedDAC(unsigned short l, unsigned short r);
static void Emulator_UpdateSoundCallback();

//Прототип функции преобразования экрана
// Input:
//   pVideoBuffer   Исходные данные, биты экрана БК
//   okSmallScreen  Признак "малого" экрана
//   pPalette       Палитра
//   scroll         Текущее значение скроллинга
//   pImageBits     Результат, 32-битный цвет, размер для каждой функции свой
typedef void (CALLBACK* PREPARE_SCREEN_CALLBACK)(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);

void CALLBACK Emulator_PrepareScreenBW512x256(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenColor512x256(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenBW512x384(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenColor512x384(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenBW768x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenColor768x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenBW896x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenColor896x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenBW1024x768(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenColor1024x768(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenBW1536x1024(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);
void CALLBACK Emulator_PrepareScreenColor1536x1024(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits);

struct ScreenModeStruct
{
    int width;
    int height;
    PREPARE_SCREEN_CALLBACK callback;
    int lineHeight;  // For the modes with the scanlines: height of a BK line together with the dark lines below it
    int darkLines;
    double scanlinesPower;  // How the lightness of the dark lines depends on the setting, see Emulator_FillScanlines()
}
static ScreenModeReference[] =
{
    { 512, 256, Emulator_PrepareScreenBW512x256, 0, 0, 0 },
    { 512, 256, Emulator_PrepareScreenColor512x256, 0, 0, 0 },
    { 512, 384, Emulator_PrepareScreenBW512x384, 0, 0, 0 },
    { 512, 384, Emulator_PrepareScreenColor512x384, 0, 0, 0 },
    { 768, 512, Emulator_PrepareScreenBW768x512, 0, 0, 0 },
    { 768, 512, Emulator_PrepareScreenColor768x512, 0, 0, 0 },
    { 896, 512, Emulator_PrepareScreenBW896x512, 0, 0, 0 },
    { 896, 512, Emulator_PrepareScreenColor896x512, 0, 0, 0 },
    { 1024, 768, Emulator_PrepareScreenBW1024x768, 3, 1, 1.0 },
    { 1024, 768, Emulator_PrepareScreenColor1024x768, 3, 1, 1.0 },
    { 1536, 1024, Emulator_PrepareScreenBW1536x1024, 4, 2, 0.48 },
    { 1536, 1024, Emulator_PrepareScreenColor1536x1024, 4, 2, 0.48 },
};

//////////////////////////////////////////////////////////////////////


static const char * FILENAME_BKROM_MONIT10    = "monit10.rom";
static const char * FILENAME_BKROM_FOCAL      = "focal.rom";
static const char * FILENAME_BKROM_TESTS      = "tests.rom";
static const char * FILENAME_BKROM_BASIC10_1  = "basic10_1.rom";
static const char * FILENAME_BKROM_BASIC10_2  = "basic10_2.rom";
static const char * FILENAME_BKROM_BASIC10_3  = "basic10_3.rom";
static const char * FILENAME_BKROM_DISK_326   = "disk_326.rom";
static const char * FILENAME_BKROM_BK11M_BOS  = "b11m_bos.rom";
static const char * FILENAME_BKROM_BK11M_EXT  = "b11m_ext.rom";
static const char * FILENAME_BKROM_BASIC11M_0 = "basic11m_0.rom";
static const char * FILENAME_BKROM_BASIC11M_1 = "basic11m_1.rom";
static const char * FILENAME_BKROM_BK11M_MSTD = "b11m_mstd.rom";


//////////////////////////////////////////////////////////////////////
// Colors

//const quint32 ScreenView_BWPalette[4] =
//{
//    0xFF000000, 0xFFFFFFFF, 0xFF000000, 0xFFFFFFFF
//};

const quint32 ScreenView_ColorPalette[4] =
{
    0xFF000000, 0xFF0000FF, 0xFF00FF00, 0xFFFF0000
};

const quint32 ScreenView_ColorPalettes[16][4] =
{
    //                                         Palette#     01           10          11
    { 0xFF000000, 0xFF0000FF, 0xFF00FF00, 0xFFFF0000 },  // 00    синий   |   зеленый  |  красный
    { 0xFF000000, 0xFFFFFF00, 0xFFFF00FF, 0xFFFF0000 },  // 01   желтый   |  сиреневый |  красный
    { 0xFF000000, 0xFF00FFFF, 0xFF0000FF, 0xFFFF00FF },  // 02   голубой  |    синий   | сиреневый
    { 0xFF000000, 0xFF00FF00, 0xFF00FFFF, 0xFFFFFF00 },  // 03   зеленый  |   голубой  |  желтый
    { 0xFF000000, 0xFFFF00FF, 0xFF00FFFF, 0xFFFFFFFF },  // 04  сиреневый |   голубой  |   белый
    { 0xFF000000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF },  // 05    белый   |    белый   |   белый
    { 0xFF000000, 0xFFC00000, 0xFF8E0000, 0xFFFF0000 },  // 06  темн-красн| красн-корич|  красный
    { 0xFF000000, 0xFFC0FF00, 0xFF8EFF00, 0xFFFFFF00 },  // 07  салатовый | светл-зелен|  желтый
    { 0xFF000000, 0xFFC000FF, 0xFF8E00FF, 0xFFFF00FF },  // 08  фиолетовый| фиол-синий | сиреневый
    { 0xFF000000, 0xFF8EFF00, 0xFF8E00FF, 0xFF8E0000 },  // 09 светл-зелен| фиол-синий |красн-корич
    { 0xFF000000, 0xFFC0FF00, 0xFFC000FF, 0xFFC00000 },  // 10  салатовый | фиолетовый |темн-красный
    { 0xFF000000, 0xFF00FFFF, 0xFFFFFF00, 0xFFFF0000 },  // 11   голубой  |   желтый   |  красный
    { 0xFF000000, 0xFFFF0000, 0xFF00FF00, 0xFF00FFFF },  // 12   красный  |   зеленый  |  голубой
    { 0xFF000000, 0xFF00FFFF, 0xFFFFFF00, 0xFFFFFFFF },  // 13   голубой  |   желтый   |   белый
    { 0xFF000000, 0xFFFFFF00, 0xFF00FF00, 0xFFFFFFFF },  // 14   желтый   |   зеленый  |   белый
    { 0xFF000000, 0xFF00FFFF, 0xFF00FF00, 0xFFFFFFFF },  // 15   голубой  |   зеленый  |   белый
};


//////////////////////////////////////////////////////////////////////

bool Emulator_LoadRomFile(const char * strFileName, quint8* buffer, quint32 fileOffset, quint32 bytesToRead)
{
    FILE* fpRomFile = ::fopen(strFileName, "rb");
    if (fpRomFile == nullptr)
        return false;

    ASSERT(bytesToRead <= 8192);
    ::memset(buffer, 0, 8192);

    if (fileOffset > 0)
    {
        ::fseek(fpRomFile, fileOffset, SEEK_SET);
    }

    quint32 dwBytesRead = ::fread(buffer, 1, bytesToRead, fpRomFile);
    if (dwBytesRead != bytesToRead)
    {
        ::fclose(fpRomFile);
        return false;
    }

    ::fclose(fpRomFile);

    return true;
}

void CALLBACK Emulator_Instruction_Callback(const CProcessor* pProc, uint16_t address, uint16_t opcode);
bool CALLBACK Emulator_Interrupt_Callback(const CProcessor* pProc, uint16_t oldPc, uint16_t vector);

static void Emulator_SaveBreakpoints()
{
    QStringList list;
    for (const EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
        list.append(Emulator_BreakpointToString(bp) + (bp.enabled ? "" : " off"));
    Settings_SetDebugBreakpoints(list);
}
static void Emulator_LoadBreakpoints()
{
    Emulator_RemoveAllBreakpoints();
    for (QString item : Settings_GetDebugBreakpoints())
    {
        bool okOff = item.endsWith(" off");
        if (okOff)
            item.chop(4);
        EmulatorBreakpoint bp;
        QString error;
        if (Emulator_BreakpointFromString(item, &bp, &error))
        {
            bp.enabled = !okOff;
            Emulator_AddBreakpoint(bp);
        }
    }
}

bool Emulator_Init()
{
    ASSERT(g_pBoard == nullptr);

    CProcessor::Init();

    Emulator_LoadBreakpoints();

    Emulator_RemoveAllWatches();

    g_pBoard = new CMotherboard();

    // Allocate memory for old RAM values
    g_pEmulatorRam = (quint8*) ::malloc(65536);  ::memset(g_pEmulatorRam, 0, 65536);
    g_pEmulatorChangedRam = (quint8*) ::malloc(65536);  ::memset(g_pEmulatorChangedRam, 0, 65536);

    g_pBoard->SetInstructionCallback(Emulator_Instruction_Callback);
    g_pBoard->SetInterruptCallback(Emulator_Interrupt_Callback);

    g_pBoard->Reset();
    Emulator_ClearHistory();

    g_sound = new QSoundOut();
    Emulator_UpdateSoundCallback();

    m_nUptimeFrameCount = 0;
    m_dwEmulatorUptime = 0;

    g_pBoard->SetTeletypeCallback(Emulator_TeletypeCallback);

    Emulator_OnUpdate();

    g_okEmulatorInitialized = true;
    return true;
}

void Emulator_Done()
{
    ASSERT(g_pBoard != nullptr);

    Emulator_SaveBreakpoints();

    CProcessor::Done();

    g_pBoard->SetInstructionCallback(nullptr);
    g_pBoard->SetInterruptCallback(nullptr);
    g_pBoard->SetSoundGenCallback(nullptr);
    if (g_sound)
    {
        delete g_sound;
        g_sound = nullptr;
    }

    delete g_pBoard;
    g_pBoard = nullptr;

    // Free memory used for old RAM values
    ::free(g_pEmulatorRam);
    ::free(g_pEmulatorChangedRam);

    g_okEmulatorInitialized = false;
}

bool Emulator_InitConfiguration(BKConfiguration configuration)
{
    // The processor variant is a separate setting, it is not part of g_nEmulatorConfiguration
    quint16 boardConf = (quint16)configuration;
    if (Settings_GetVM1G())
        boardConf |= BK_COPT_VM1G;
    g_pBoard->SetConfiguration(boardConf);

    quint8 buffer[8192];

    if ((configuration & BK_COPT_BK0011) == 0)
    {
        // Load Monitor ROM file
        if (!Emulator_LoadRomFile(FILENAME_BKROM_MONIT10, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load Monitor ROM file."));
            return false;
        }
        g_pBoard->LoadROM(0, buffer);
    }

    // BK-0010 BASIC ROMs; with the floppy controller, port 177130 maps them instead of the extra RAM and the disk ROM
    if ((configuration & BK_COPT_BK0011) == 0 && (configuration & (BK_COPT_ROM_BASIC | BK_COPT_FDD)) != 0)
    {
        // Load BASIC ROM 1 file
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BASIC10_1, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BASIC ROM 1 file."));
            return false;
        }
        g_pBoard->LoadROM(1, buffer);
        // Load BASIC ROM 2 file
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BASIC10_2, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BASIC ROM 2 file."));
            return false;
        }
        g_pBoard->LoadROM(2, buffer);
        // Load BASIC ROM 3 file
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BASIC10_3, buffer, 0, 8064))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BASIC ROM 3 file."));
            return false;
        }
        g_pBoard->LoadROM((configuration & BK_COPT_FDD) ? 4 : 3, buffer);  // The disk ROM occupies the bank 3
    }
    else if (configuration & BK_COPT_ROM_FOCAL)
    {
        // Load Focal ROM file
        if (!Emulator_LoadRomFile(FILENAME_BKROM_FOCAL, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load Focal ROM file."));
            return false;
        }
        g_pBoard->LoadROM(1, buffer);
        // Unused 8KB
        ::memset(buffer, 0, 8192);
        g_pBoard->LoadROM(2, buffer);
        // Load Tests ROM file
        if (!Emulator_LoadRomFile(FILENAME_BKROM_TESTS, buffer, 0, 8064))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load Tests ROM file."));
            return false;
        }
        g_pBoard->LoadROM(3, buffer);
    }

    if (configuration & BK_COPT_BK0011)
    {
        // Load BK0011M BASIC 0, part 1
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BASIC11M_0, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BK11M BASIC 0 ROM file."));
            return false;
        }
        g_pBoard->LoadROM(0, buffer);
        // Load BK0011M BASIC 0, part 2
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BASIC11M_0, buffer, 8192, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BK11M BASIC 0 ROM file."));
            return false;
        }
        g_pBoard->LoadROM(1, buffer);
        // Load BK0011M BASIC 1
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BASIC11M_1, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BK11M BASIC 1 ROM file."));
            return false;
        }
        g_pBoard->LoadROM(2, buffer);

        // Load BK0011M EXT
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BK11M_EXT, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BK11M EXT ROM file."));
            return false;
        }
        g_pBoard->LoadROM(3, buffer);
        // Load BK0011M BOS
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BK11M_BOS, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BK11M BOS ROM file."));
            return false;
        }
        g_pBoard->LoadROM(4, buffer);
    }

    if (configuration & BK_COPT_FDD)
    {
        // Load disk driver ROM file
        ::memset(buffer, 0, 8192);
        if (!Emulator_LoadRomFile(FILENAME_BKROM_DISK_326, buffer, 0, 4096))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load DISK ROM file."));
            return false;
        }
        g_pBoard->LoadROM((configuration & BK_COPT_BK0011) ? 5 : 3, buffer);
    }

    if ((configuration & BK_COPT_BK0011) && (configuration & BK_COPT_FDD) == 0)
    {
        // Load BK0011M MSTD
        if (!Emulator_LoadRomFile(FILENAME_BKROM_BK11M_MSTD, buffer, 0, 8192))
        {
            AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load BK11M MSTD ROM file."));
            return false;
        }
        g_pBoard->LoadROM(5, buffer);
    }

    g_nEmulatorConfiguration = configuration;

    g_pBoard->Reset();
    Emulator_ClearHistory();

#if 0  //DEBUG: CPU and memory tests
    //Emulator_LoadRomFile("791401", buffer, 8192);
    //g_pBoard->LoadRAM(0, buffer, 8192);
    //Emulator_LoadRomFile("791404", buffer, 6144);
    //g_pBoard->LoadRAM(0, buffer, 6144);
    Emulator_LoadRomFile("791323", buffer, 4096);
    g_pBoard->LoadRAM(0, buffer, 4096);

    g_pBoard->GetCPU()->SetPC(0200);  //DEBUG
    g_pBoard->GetCPU()->SetPSW(0000);  //DEBUG
#endif

    m_nUptimeFrameCount = 0;
    m_dwEmulatorUptime = 0;

    return true;
}

static QString m_EmulatorStopMessage;
static bool m_okEmulatorFast = false;

QString Emulator_GetStopMessage()
{
    return m_EmulatorStopMessage;
}
void Emulator_SetFast(bool fast)
{
    m_okEmulatorFast = fast;
}

void Emulator_Start()
{
    g_okEmulatorRunning = true;

    // Set title bar text
    Global_getMainWindow()->updateWindowText();

    m_nFrameCount = 0;
    m_emulatorTime.restart();
    m_nTickCount = 0;

    g_pBoard->SkipBreakpoint();  // Leave the breakpoint we are at
}
void Emulator_Stop(EmulatorStopReason reason)
{
    bool okWasRunning = g_okEmulatorRunning;
    g_okEmulatorRunning = false;
    m_EmulatorStopReason = reason;

    Emulator_SetTempCPUBreakpoint(0177777);
    m_okEmulatorStepOver = false;
    m_EmulatorStepOutSP = -1;

    if (okWasRunning)
    {
        QString message;
        switch (reason)
        {
        case STOP_BREAKPOINT:
        case STOP_MEMORY:
        case STOP_INTERRUPT:
            message = QCoreApplication::translate("Emulator", "  Stopped at %1: breakpoint %2.")
                    .arg("%1", Emulator_BreakpointToString(m_EmulatorBreakpointStop.breakpoint));
            break;
        case STOP_ADDRESS:    message = QCoreApplication::translate("Emulator", "  Stopped at %1: address reached."); break;
        case STOP_RETURN:
            message = QCoreApplication::translate("Emulator", "  Stopped at %1: returned from %2.")
                    .arg("%1", QString("%1").arg(m_wEmulatorStepOutAddress, 6, 8, QLatin1Char('0')));
            break;
        case STOP_STEP:       message = QCoreApplication::translate("Emulator", "  Stopped at %1: the step is done."); break;
        case STOP_TIME:       message = QCoreApplication::translate("Emulator", "  Stopped at %1: the time is over."); break;
        default:              message = QCoreApplication::translate("Emulator", "  Stopped at %1 by user."); break;
        }
        const QString address = QString("%1").arg(g_pBoard->GetCPU()->GetPC(), 6, 8, QLatin1Char('0'));
        if (reason == STOP_BREAKPOINT && Emulator_BreakpointToString(m_EmulatorBreakpointStop.breakpoint) == address)
            message = QCoreApplication::translate("Emulator", "  Stopped at %1: breakpoint.");  // Don't repeat the address
        message.replace("%1", address);
        if (reason == STOP_MEMORY)
            message += "\r\n  " + Emulator_MemoryStopToString(m_EmulatorBreakpointStop);
        if (reason == STOP_INTERRUPT)
            message += "\r\n  " + QCoreApplication::translate("Emulator", "Interrupt %1 at %2")
                    .arg(m_EmulatorBreakpointStop.vector, 6, 8, QLatin1Char('0'))
                    .arg(m_EmulatorBreakpointStop.interruptPC, 6, 8, QLatin1Char('0'));
        m_EmulatorStopMessage = message.trimmed();
        if (reason != STOP_STEP)
            Global_getMainWindow()->consolePrint(message);
    }

    // Set title bar text
    Global_getMainWindow()->updateWindowText();

    // Reset FPS indicator
    Global_showFps(-1.0);

    Global_UpdateAllViews();
}

EmulatorStopReason Emulator_GetStopReason()
{
    return m_EmulatorStopReason;
}

static bool Emulator_IsMemoryBreakpoint(const EmulatorBreakpoint& breakpoint)
{
    return breakpoint.type >= BREAKPOINT_READ && breakpoint.type <= BREAKPOINT_ACCESS;
}

static void Emulator_FrameCompleted();
static bool CALLBACK Emulator_Breakpoint_Callback(const CProcessor* pProc, uint16_t address);
static bool CALLBACK Emulator_MemoryAccess_Callback(const CProcessor* pProc, const MemoryAccess& access);

// Run the next frame, or the rest of the current one
static FrameResult Emulator_RunFrame()
{
    if (g_pBoard->IsFrameStart())
        Emulator_ProcessKeyEvent();

    bool okBreakpoints = !m_EmulatorBreakpoints.isEmpty() || m_wEmulatorTempCPUBreakpoint != 0177777 || m_EmulatorStepOutSP >= 0;
    g_pBoard->SetBreakpointCallback(okBreakpoints ? Emulator_Breakpoint_Callback : nullptr);

    bool okMemory = false;
    for (const EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
        okMemory = okMemory || (Emulator_IsMemoryBreakpoint(bp) && bp.enabled);
    g_pBoard->SetMemoryAccessCallback((okMemory && !m_okEmulatorStepInto) || Analysis_IsCoverageOn() ? Emulator_MemoryAccess_Callback : nullptr);

    FrameResult result = g_pBoard->SystemFrame();
    if (result == FRAME_EVENT)
        m_EmulatorStopReason = m_EmulatorEventReason;
    if (result == FRAME_COMPLETED)
        Emulator_FrameCompleted();
    return result;
}

void Emulator_StepInto()
{
    g_pBoard->StartStep();
    bool okWasWaiting = false;
    m_okEmulatorStepInto = true;
    while (Emulator_RunFrame() == FRAME_COMPLETED)
    {
        // The interrupt may never come, or the interrupts may never end: don't wait longer than one whole frame
        const CProcessor* pProc = g_pBoard->GetCPU();
        bool okWaiting = pProc->IsWaiting() || pProc->IsInterruptRow();
        if (okWaiting && okWasWaiting)
        {
            g_pBoard->CancelStep();
            break;
        }
        okWasWaiting = okWaiting;
    }
    m_okEmulatorStepInto = false;
    m_EmulatorStopReason = STOP_STEP;
}

void Emulator_StepOver()
{
    const quint16 pc = g_pBoard->GetCPU()->GetPC();
    quint16 memory[3];
    int addrtype;
    for (int i = 0; i < 3; i++)
        memory[i] = g_pBoard->GetWordView((quint16)(pc + i * 2), true, &addrtype);

    // Jumps and returns don't come back to the next instruction: use the Step Into logic
    const quint16 instr = memory[0];
    if ((instr & ~(quint16)077) == PI_JMP || (instr & ~(quint16)0377) == PI_BR ||
        (instr & ~(quint16)7) == PI_RTS || instr == PI_RTI || instr == PI_RTT)
    {
        Emulator_StepInto();
        return;
    }

    char strInstr[8];
    char strArgs[32];
    int length = DisassembleInstruction(memory, pc, strInstr, strArgs);
    Emulator_SetTempCPUBreakpoint((quint16)(pc + length * 2));
    m_okEmulatorStepOver = true;
    Emulator_Start();
}

bool Emulator_StepOut()
{
    const QVector<EmulatorCall>& calls = Emulator_GetCallStack();
    if (calls.isEmpty())
        return false;
    m_EmulatorStepOutSP = calls.last().sp;
    m_wEmulatorStepOutAddress = calls.last().address;
    Emulator_Start();
    return true;
}

void Emulator_Reset()
{
    ASSERT(g_pBoard != nullptr);

    g_pBoard->Reset();
    Emulator_ClearHistory();

    m_nUptimeFrameCount = 0;
    m_dwEmulatorUptime = 0;
    Global_showUptime(0);

    Global_UpdateAllViews();
}

// The end address of the breakpoint set without it: a word of the memory, if the address is even
static quint16 Emulator_GetDefaultEnd(EmulatorBreakpointType type, quint16 address)
{
    bool okMemory = (type >= BREAKPOINT_READ && type <= BREAKPOINT_ACCESS);
    return okMemory ? (quint16)(address | 1) : address;
}
static const struct
{
    const char* prefix;
    int maxNumber;  // Vector or instruction number of the event; 0 = no numbers, -1 = it is not an event
    int names;      // BreakConditionNames
}
BREAKPOINT_TYPES[] =  // In the order of EmulatorBreakpointType
{
    { "",     -1,      0 },
    { "r",    -1,      CONDITION_VAL | CONDITION_ADDR },
    { "w",    -1,      CONDITION_VAL | CONDITION_ADDR | CONDITION_OLD },
    { "rw",   -1,      CONDITION_VAL | CONDITION_ADDR | CONDITION_OLD },
    { "int",  0177777, CONDITION_VAL },
    { "emt",  0377,    CONDITION_VAL },
    { "trap", 0377,    CONDITION_VAL },
    { "halt", 0,       0 },
};

QString Emulator_BreakpointToString(const EmulatorBreakpoint& breakpoint, bool okCondition)
{
    const int maxNumber = BREAKPOINT_TYPES[breakpoint.type].maxNumber;
    const int width = maxNumber < 0 ? 6 : 1;  // Like emt16, int60
    QString text = BREAKPOINT_TYPES[breakpoint.type].prefix;
    if (breakpoint.page != BREAKPOINT_ANYPAGE)
        text += QString("%1:").arg(breakpoint.page);
    if (maxNumber < 0 || breakpoint.address != 0 || breakpoint.endAddress != maxNumber)
    {
        text += QString("%1").arg(breakpoint.address, width, 8, QLatin1Char('0'));
        if (breakpoint.endAddress != Emulator_GetDefaultEnd(breakpoint.type, breakpoint.address))
            text += QString("-%1").arg(breakpoint.endAddress, width, 8, QLatin1Char('0'));
    }
    if (okCondition && !breakpoint.condition.isEmpty())
        text += " if " + breakpoint.condition.text();
    return text;
}
bool Emulator_BreakpointFromString(const QString& text, EmulatorBreakpoint* pBreakpoint, QString* pError)
{
    pError->clear();
    static const QRegularExpression regex("^\\s*(rw|r|w|int|emt|trap|halt)?\\s*(?:(?:(\\d\\w*):)?(\\d\\w*)(?:-(\\d\\w*))?)?(?:\\s+if\\b(.*))?\\s*$");
    const QRegularExpressionMatch match = regex.match(text);
    if (!match.hasMatch())
        return false;

    EmulatorBreakpoint bp = { BREAKPOINT_EXEC, 0, 0, BREAKPOINT_ANYPAGE, true, 0, BreakCondition() };
    for (int type = BREAKPOINT_EXEC; type <= BREAKPOINT_HALT; type++)
    {
        if (match.captured(1) == BREAKPOINT_TYPES[type].prefix)
            bp.type = (EmulatorBreakpointType)type;
    }
    const int maxNumber = BREAKPOINT_TYPES[bp.type].maxNumber;
    const bool okNumber = !match.captured(3).isEmpty();
    if (okNumber ? maxNumber == 0 : maxNumber < 0)
        return false;  // HALT with a number, or no address
    if (maxNumber >= 0 && !match.captured(2).isEmpty())
        return false;  // An event with a memory page

    bool ok;
    if (!match.captured(2).isEmpty())
    {
        bp.page = match.captured(2).toInt(&ok, 8);
        if (!ok || bp.page > 7)
        {
            *pError = QCoreApplication::translate("Emulator", "Invalid memory page: %1, 0..7 expected.").arg(match.captured(2));
            return false;
        }
    }
    const bool okRange = !match.captured(4).isEmpty();
    quint16* const addresses[2] = { &bp.address, &bp.endAddress };
    for (int i = 0; i < (okRange ? 2 : okNumber ? 1 : 0); i++)
    {
        const int maxValue = maxNumber < 0 ? 0177777 : maxNumber;
        *addresses[i] = match.captured(3 + i).toUShort(&ok, 8);
        if (!ok || *addresses[i] > maxValue)
        {
            *pError = QCoreApplication::translate("Emulator", "Invalid value: %1, octal 0..%2 expected.")
                    .arg(match.captured(3 + i), QString::number(maxValue, 8));
            return false;
        }
    }
    if (!okNumber)
        bp.endAddress = (quint16)maxNumber;  // Any
    else if (!okRange)
        bp.endAddress = Emulator_GetDefaultEnd(bp.type, bp.address);
    if (bp.endAddress < bp.address)
    {
        *pError = QCoreApplication::translate("Emulator", "The end address is less than the start address.");
        return false;
    }
    if (bp.page != BREAKPOINT_ANYPAGE && (bp.address < 0040000 || bp.endAddress >= 0140000))
    {
        *pError = QCoreApplication::translate("Emulator", "The memory pages are at addresses 040000..137777 only.");
        return false;
    }
    if (match.capturedStart(5) >= 0 && !bp.condition.parse(match.captured(5), BREAKPOINT_TYPES[bp.type].names, pError))
        return false;
    *pBreakpoint = bp;
    return true;
}

bool Emulator_AddBreakpoint(const EmulatorBreakpoint& breakpoint)
{
    for (EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
    {
        if (bp.type == breakpoint.type && bp.page == breakpoint.page &&
            bp.address == breakpoint.address && bp.endAddress == breakpoint.endAddress)
        {
            if (bp.condition.text() == breakpoint.condition.text())
                return false;  // Already in the list
            bp = breakpoint;
            return true;
        }
    }
    m_EmulatorBreakpoints.append(breakpoint);
    return true;
}
// For the commands which remove or enable the breakpoints
static bool Emulator_IsSameBreakpoint(const EmulatorBreakpoint& bp, const EmulatorBreakpoint& wanted)
{
    return bp.type == wanted.type && bp.address == wanted.address &&
            (wanted.page == BREAKPOINT_ANYPAGE || bp.page == wanted.page) &&
            (wanted.endAddress == Emulator_GetDefaultEnd(wanted.type, wanted.address) || bp.endAddress == wanted.endAddress);
}
bool Emulator_RemoveBreakpoint(const EmulatorBreakpoint& breakpoint)
{
    const EmulatorBreakpoint wanted = breakpoint;  // It can be in the list
    bool result = false;
    for (int i = m_EmulatorBreakpoints.size() - 1; i >= 0; i--)
    {
        if (Emulator_IsSameBreakpoint(m_EmulatorBreakpoints.at(i), wanted))
        {
            m_EmulatorBreakpoints.remove(i);
            result = true;
        }
    }
    return result;
}
bool Emulator_EnableBreakpoint(const EmulatorBreakpoint& breakpoint, bool enable)
{
    bool result = false;
    for (EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
    {
        if (Emulator_IsSameBreakpoint(bp, breakpoint))
        {
            bp.enabled = enable;
            result = true;
        }
    }
    return result;
}
bool Emulator_AddCPUBreakpoint(quint16 address)
{
    return Emulator_AddBreakpoint({ BREAKPOINT_EXEC, address, address, BREAKPOINT_ANYPAGE, true, 0, BreakCondition() });
}
bool Emulator_RemoveCPUBreakpoint(quint16 address)
{
    return Emulator_RemoveBreakpoint({ BREAKPOINT_EXEC, address, address, BREAKPOINT_ANYPAGE, true, 0, BreakCondition() });
}
void Emulator_RemoveAllBreakpoints()
{
    m_EmulatorBreakpoints.clear();
}
void Emulator_EnableAllBreakpoints(bool enable)
{
    for (EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
        bp.enabled = enable;
}
const QVector<EmulatorBreakpoint>& Emulator_GetBreakpoints()
{
    return m_EmulatorBreakpoints;
}
// Is the page of the breakpoint mapped there; addrtype is for the address, see CMotherboard::GetWordView()
static bool Emulator_IsBreakpointPage(const EmulatorBreakpoint& breakpoint, int addrtype)
{
    return breakpoint.page == BREAKPOINT_ANYPAGE ||
            ((g_pBoard->GetConfiguration() & BK_COPT_BK0011) != 0 &&
             (addrtype & ADDRTYPE_MASK) == ADDRTYPE_RAM && (addrtype & ADDRTYPE_RAMMASK) == breakpoint.page);
}
const EmulatorBreakpoint* Emulator_FindCPUBreakpoint(quint16 address)
{
    const EmulatorBreakpoint* pFound = nullptr;
    for (const EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
    {
        if (bp.type != BREAKPOINT_EXEC || address < bp.address || address > bp.endAddress ||
            (pFound != nullptr && !bp.enabled))
            continue;
        int addrtype;
        g_pBoard->GetWordView(address, true, &addrtype);
        if (!Emulator_IsBreakpointPage(bp, addrtype))
            continue;
        pFound = &bp;
        if (bp.enabled)
            break;
    }
    return pFound;
}
bool Emulator_IsBreakpoint()
{
    const EmulatorBreakpoint* pbp = Emulator_FindCPUBreakpoint(g_pBoard->GetCPU()->GetPC());
    return pbp != nullptr && pbp->enabled;
}
void Emulator_SetTempCPUBreakpoint(quint16 address)
{
    m_wEmulatorTempCPUBreakpoint = address;
}

// Called by the board before each instruction; returns true to stop there
static bool CALLBACK Emulator_Breakpoint_Callback(const CProcessor* pProc, uint16_t address)
{
    int addrtype;
    const uint16_t instr = g_pBoard->GetWordView(address & ~1, true, &addrtype);
    for (EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
    {
        if (!bp.enabled)
            continue;
        uint16_t number = instr & 0377;
        bool okType = false;
        switch (bp.type)
        {
        case BREAKPOINT_EXEC: okType = true;  number = address; break;
        case BREAKPOINT_EMT:  okType = (instr & 0177400) == PI_EMT; break;
        case BREAKPOINT_TRAP: okType = (instr & 0177400) == PI_TRAP; break;
        case BREAKPOINT_HALT: okType = (instr == PI_HALT) && (addrtype & ADDRTYPE_MASK) <= ADDRTYPE_ROM; break;
        default: break;
        }
        if (!okType || number < bp.address || number > bp.endAddress || !Emulator_IsBreakpointPage(bp, addrtype))
            continue;
        if (!bp.condition.check(g_pBoard, pProc, { number, 0, address }))
            continue;

        bp.hits++;
        m_EmulatorBreakpointStop.breakpoint = bp;
        m_EmulatorStopReason = STOP_BREAKPOINT;
        return true;
    }
    if (address == m_wEmulatorTempCPUBreakpoint && address != 0177777)
    {
        m_EmulatorStopReason = m_okEmulatorStepOver ? STOP_STEP : STOP_ADDRESS;
        return true;
    }
    if (m_EmulatorStepOutSP >= 0 && pProc->GetSP() > m_EmulatorStepOutSP)
    {
        m_EmulatorStopReason = STOP_RETURN;
        return true;
    }
    return false;
}

// Called after each memory or port access of the program; returns true to stop after the instruction
static bool CALLBACK Emulator_MemoryAccess_Callback(const CProcessor* pProc, const MemoryAccess& access)
{
    Analysis_CoverAccess(access);
    if (m_okEmulatorStepInto)
        return false;

    // One stop for an instruction; if it has read and then written, show the writing
    if (pProc->IsStopRequested() && (m_EmulatorEventReason != STOP_MEMORY || m_EmulatorBreakpointStop.access.okWrite || !access.okWrite))
        return true;

    const int first = access.address, last = first + (access.okByte ? 0 : 1);
    for (EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
    {
        if (!bp.enabled || !Emulator_IsMemoryBreakpoint(bp) || bp.type == (access.okWrite ? BREAKPOINT_READ : BREAKPOINT_WRITE))
            continue;
        if (last < bp.address || first > bp.endAddress)
            continue;
        if (!Emulator_IsBreakpointPage(bp, access.addrtype))
            continue;
        if (!bp.condition.check(g_pBoard, pProc, { access.value, access.oldValue, access.address }))
            continue;

        bp.hits++;
        m_EmulatorEventReason = STOP_MEMORY;
        m_EmulatorBreakpointStop.breakpoint = bp;
        m_EmulatorBreakpointStop.access = access;
        m_EmulatorBreakpointStop.instruction = pProc->GetInstructionPC();
        quint16 memory[3];
        int addrtype;
        for (int i = 0; i < 3; i++)
            memory[i] = g_pBoard->GetWordView((quint16)(m_EmulatorBreakpointStop.instruction + i * 2), true, &addrtype);
        char strInstr[8];
        char strArgs[32];
        DisassembleInstruction(memory, m_EmulatorBreakpointStop.instruction, strInstr, strArgs);
        m_EmulatorBreakpointStop.text = QString("%1 %2").arg(strInstr, strArgs).trimmed();
        return true;
    }
    return false;
}

const EmulatorBreakpointStop& Emulator_GetBreakpointStop()
{
    return m_EmulatorBreakpointStop;
}
// Like: 001002 MOV R0, @#001000 wrote 001000: 000005 -> 000006
QString Emulator_MemoryStopToString(const EmulatorBreakpointStop& stop)
{
    const MemoryAccess& access = stop.access;
    const int addrtype = access.addrtype & ADDRTYPE_MASK;
    auto octal = [](int value, int width) { return QString("%1").arg(value, width, 8, QLatin1Char('0')); };
    const int width = access.okByte ? 3 : 6;

    QString place = octal(access.address, 6);
    if (addrtype == ADDRTYPE_IO)
        place = QCoreApplication::translate("Emulator", "port %1").arg(place);
    else if (addrtype == ADDRTYPE_RAM && access.address >= 0040000 && (g_pBoard->GetConfiguration() & BK_COPT_BK0011) != 0)
        place = QString("%1:%2").arg(access.addrtype & ADDRTYPE_RAMMASK).arg(place);

    QString text = stop.access.okInterrupt
            ? QCoreApplication::translate("Emulator", "Interrupt after %1").arg(octal(stop.instruction, 6))
            : octal(stop.instruction, 6) + " " + stop.text;
    text += " " + (access.okWrite ? QCoreApplication::translate("Emulator", "wrote") : QCoreApplication::translate("Emulator", "read"));
    text += " " + place;
    if (access.okError)
    {
        if (access.okWrite)
            text += ": " + octal(access.value, width);
        return text + QCoreApplication::translate("Emulator", ", bus error");
    }
    text += ": ";
    if (access.okWrite && addrtype != ADDRTYPE_IO)
        text += octal(access.oldValue, width) + " -> ";
    return text + octal(access.value, width);
}

bool Emulator_AddWatch(quint16 address)
{
    if (m_wEmulatorWatchesCount == MAX_WATCHESCOUNT || address == 0177777)
        return false;
    for (int i = 0; i < m_wEmulatorWatchesCount; i++)  // Check if the watch exists
    {
        if (m_EmulatorWatches[i] == address)
            return false;  // Already in the list
    }
    m_EmulatorWatches[m_wEmulatorWatchesCount++] = address;
    return true;
}
const quint16* Emulator_GetWatchList() { return m_EmulatorWatches; }
bool Emulator_RemoveWatch(quint16 address)
{
    for (int i = 0; i < m_wEmulatorWatchesCount; i++)
    {
        if (m_EmulatorWatches[i] == address)
        {
            m_wEmulatorWatchesCount--;
            for (; i < m_wEmulatorWatchesCount; i++)  // Keep the order of the others
                m_EmulatorWatches[i] = m_EmulatorWatches[i + 1];
            m_EmulatorWatches[m_wEmulatorWatchesCount] = 0177777;
            return true;
        }
    }
    return false;
}
void Emulator_RemoveAllWatches()
{
    for (int i = 0; i <= MAX_WATCHESCOUNT; i++)
        m_EmulatorWatches[i] = 0177777;
    m_wEmulatorWatchesCount = 0;
}

// Instruction history: ring buffer filled by Emulator_Instruction_Callback
static InstructionRecord m_InstrHistory[INSTR_HISTORY_SIZE];
static int m_InstrHistoryHead = 0;    // Index of the next record to write
static int m_InstrHistoryLength = 0;  // Number of valid records

int Emulator_GetHistoryLength()
{
    return m_InstrHistoryLength;
}

// Index 0 is the most recent instruction
const InstructionRecord& Emulator_GetHistoryRecord(int index)
{
    ASSERT(index >= 0 && index < m_InstrHistoryLength);
    return m_InstrHistory[(m_InstrHistoryHead - 1 - index) & (INSTR_HISTORY_SIZE - 1)];
}

// Call stack, see Emulator_GetCallStack()
static QVector<EmulatorCall> m_EmulatorCalls;
static bool m_okEmulatorNewCall = false;  // The last instruction was JSR, it is not in the call stack yet
static EmulatorCall m_EmulatorNewCall;
static int m_EmulatorNewCallLink = 0;     // Link register of JSR

void Emulator_ClearHistory()
{
    m_InstrHistoryHead = 0;
    m_InstrHistoryLength = 0;
    m_EmulatorCalls.clear();
    m_okEmulatorNewCall = false;
}

// Remove the calls which have returned
static void Emulator_DropCalls(quint16 sp)
{
    while (!m_EmulatorCalls.isEmpty() && sp > m_EmulatorCalls.last().sp)
        m_EmulatorCalls.removeLast();
}
static void Emulator_AddCall(const EmulatorCall& call)
{
    // A call from the same stack level replaces the old one, like JSR PC, @(SP)+
    while (!m_EmulatorCalls.isEmpty() && call.sp >= m_EmulatorCalls.last().sp)
        m_EmulatorCalls.removeLast();
    m_EmulatorCalls.append(call);
}
// JSR is seen before it is executed, the address of the subroutine is known only after that
static void Emulator_FinishNewCall(const CProcessor* pProc, quint16 pc, quint16 sp)
{
    if (!m_okEmulatorNewCall)
        return;
    m_okEmulatorNewCall = false;

    // JSR could fail with a bus error: check that the return address is in its place
    int addrtype;
    const quint16 link = m_EmulatorNewCallLink == 7 ? g_pBoard->GetWordView(sp, false, &addrtype) : pProc->GetReg(m_EmulatorNewCallLink);
    if (link != m_EmulatorNewCall.returnAddress)
        return;
    m_EmulatorNewCall.address = pc;
    m_EmulatorNewCall.sp = sp;
    Emulator_AddCall(m_EmulatorNewCall);
}
const QVector<EmulatorCall>& Emulator_GetCallStack()
{
    const CProcessor* pProc = g_pBoard->GetCPU();
    Emulator_FinishNewCall(pProc, pProc->GetPC(), pProc->GetSP());
    Emulator_DropCalls(pProc->GetSP());
    return m_EmulatorCalls;
}

// Take the next slot of the history ring; the caller fills the record
static InstructionRecord& Emulator_AddHistoryRecord()
{
    InstructionRecord& record = m_InstrHistory[m_InstrHistoryHead];
    m_InstrHistoryHead = (m_InstrHistoryHead + 1) & (INSTR_HISTORY_SIZE - 1);
    if (m_InstrHistoryLength < INSTR_HISTORY_SIZE)
        m_InstrHistoryLength++;
    return record;
}

// Short name of the interrupt vector
LPCTSTR Emulator_GetInterruptName(quint16 vector)
{
    switch (vector)
    {
    case 0004: return "STOP/BUS";  // STOP key and bus timeout share the vector
    case 0010: return "RSVD";
    case 0014: return "BPT/TBIT";
    case 0020: return "IOT";
    case 0024: return "ACLO";
    case 0030: return "EMT";
    case 0034: return "TRAP";
    case 0060: return "KEYB";
    case 0064: return "TTY";
    case 0100: return "EVNT";
    case 0270: return "TIMER";  // K1801VM1G timer expiry
    case 0274: return "KEYB2";
    default:   return "VIRQ";
    }
}

// Called by the CPU before each instruction is executed; records the history and writes the trace
void CALLBACK Emulator_Instruction_Callback(const CProcessor* pProc, uint16_t address, uint16_t opcode)
{
    // Instruction is at most 3 words long
    int addrtype = ADDRTYPE_RAM;
    InstructionRecord& record = Emulator_AddHistoryRecord();
    record.pc = address;
    record.words[0] = opcode;
    record.words[1] = g_pBoard->GetWordView((quint16)(address + 1 * 2), true, &addrtype);
    record.words[2] = g_pBoard->GetWordView((quint16)(address + 2 * 2), true, &addrtype);
    record.psw = pProc->GetPSW();
    record.interrupt = false;

    Analysis_CoverInstruction(address);

    Emulator_FinishNewCall(pProc, address, pProc->GetSP());
    Emulator_DropCalls(pProc->GetSP());
    if ((opcode & 0177000) == PI_JSR)
    {
        const bool okLong = (opcode & 060) == 060 || (opcode & 027) == 027;  // The second word: X(R), @X(R), #X, @#X
        m_EmulatorNewCall = { 0, address, (quint16)(address + (okLong ? 4 : 2)), 0, false, 0 };
        m_EmulatorNewCallLink = (opcode >> 6) & 7;
        m_okEmulatorNewCall = true;
    }

#if !defined(PRODUCT)
    quint32 dwTrace = g_pBoard->GetTrace();
    if ((dwTrace & TRACE_CPU) == 0)
        return;

    int instrtype = ADDRTYPE_RAM;  // Address type of the instruction itself
    g_pBoard->GetWordView(address, true, &instrtype);
    int memtype = instrtype & ADDRTYPE_MASK;  // Without the RAM page number
    if (!(memtype == ADDRTYPE_RAM && (dwTrace & TRACE_CPURAM)) &&
        !(memtype == ADDRTYPE_ROM && (dwTrace & TRACE_CPUROM)))
        return;

    char instr[8];
    char args[32];
    DisassembleInstruction(record.words, address, instr, args);
    if ((g_pBoard->GetConfiguration() & BK_COPT_BK0011) != 0 && memtype == ADDRTYPE_RAM)
        DebugLogFormat("%d:%06o\t%s\t%s\r\n", instrtype & ADDRTYPE_RAMMASK, address, instr, args);
    else
        DebugLogFormat("%06o\t%s\t%s\r\n", address, instr, args);
#endif // !PRODUCT
}

// Called by the CPU when an interrupt has been taken, the new PC/PSW are already loaded
bool CALLBACK Emulator_Interrupt_Callback(const CProcessor* pProc, uint16_t oldPc, uint16_t vector)
{
    InstructionRecord& record = Emulator_AddHistoryRecord();
    record.pc = oldPc;
    record.words[0] = vector;
    record.words[1] = pProc->GetPC();
    record.words[2] = pProc->GetPSW();
    record.psw = pProc->GetPSW();
    record.interrupt = true;

    const quint16 sp = pProc->GetSP();
    Emulator_FinishNewCall(pProc, oldPc, (quint16)(sp + 4));  // Without PC and PSW put by the interrupt
    Emulator_DropCalls((quint16)(sp + 4));
    Emulator_AddCall({ pProc->GetPC(), oldPc, oldPc, sp, true, vector });

#if !defined(PRODUCT)
    if ((g_pBoard->GetTrace() & TRACE_CPUINT) != 0)
        DebugLogFormat("%06o\tINT\t%06o\t%s\t%06o\r\n",
                oldPc, vector, Emulator_GetInterruptName(vector), pProc->GetPC());
#endif // !PRODUCT

    if (m_okEmulatorStepInto || pProc->IsStopRequested())
        return false;
    for (EmulatorBreakpoint& bp : m_EmulatorBreakpoints)
    {
        if (!bp.enabled || bp.type != BREAKPOINT_INTERRUPT || vector < bp.address || vector > bp.endAddress)
            continue;
        if (!bp.condition.check(g_pBoard, pProc, { vector, 0, 0 }))
            continue;

        bp.hits++;
        m_EmulatorBreakpointStop.breakpoint = bp;
        m_EmulatorBreakpointStop.vector = vector;
        m_EmulatorBreakpointStop.interruptPC = oldPc;
        m_EmulatorEventReason = STOP_INTERRUPT;
        return true;
    }
    return false;
}

#if !defined(PRODUCT)
void Emulator_SetTrace(quint32 dwTrace)
{
    g_pBoard->SetTrace(dwTrace);
}
#endif // !PRODUCT

bool Emulator_SystemFrame()
{
    return Emulator_RunFrame() == FRAME_COMPLETED;  // Otherwise the stop reason is already set
}

// The work to do after each completed frame
static void Emulator_FrameCompleted()
{
    if (m_pEmulatorVideoRecorder != nullptr)
        m_pEmulatorVideoRecorder->addFrame();

    FakeTape_Process();

    // Calculate frames per second
    m_nFrameCount++;
    int nCurrentTicks = m_emulatorTime.elapsed();
    long nTicksElapsed = nCurrentTicks - m_nTickCount;
    if (nTicksElapsed >= 1200)
    {
        double dFramesPerSecond = m_nFrameCount * 1000.0 / nTicksElapsed;
        Global_showFps(dFramesPerSecond);

        m_nFrameCount = 0;
        m_nTickCount = nCurrentTicks;
    }

    // Calculate emulator uptime (FRAMERATE frames per second)
    m_nUptimeFrameCount++;
    if (m_nUptimeFrameCount >= FRAMERATE)
    {
        m_dwEmulatorUptime++;
        m_nUptimeFrameCount = 0;

        Global_showUptime(m_dwEmulatorUptime);
    }
}

float Emulator_GetUptime()
{
    return (float)m_dwEmulatorUptime + float(m_nUptimeFrameCount) / (float)FRAMERATE;
}

// Update cached values after Run or Step
void Emulator_OnUpdate()
{
    // Update stored PC value
    g_wEmulatorPrevCpuPC = g_wEmulatorCpuPC;
    g_wEmulatorCpuPC = g_pBoard->GetCPU()->GetPC();

    // Update memory change flags
    {
        quint8* pOld = g_pEmulatorRam;
        quint8* pChanged = g_pEmulatorChangedRam;
        quint16 addr = 0;
        do
        {
            quint8 newvalue = g_pBoard->GetRAMByte(addr);
            quint8 oldvalue = *pOld;
            *pChanged = (newvalue != oldvalue) ? 255 : 0;
            *pOld = newvalue;
            addr++;
            pOld++;  pChanged++;
        }
        while (addr < 65535);
    }
}

// Get RAM change flag
//   addrtype - address mode - see ADDRTYPE_XXX constants
quint16 Emulator_GetChangeRamStatus(quint16 address)
{
    return *((quint16*)(g_pEmulatorChangedRam + address));
}

void Emulator_GetScreenSize(int scrmode, int* pwid, int* phei)
{
    if (scrmode < 0 || scrmode >= int(sizeof(ScreenModeReference) / sizeof(ScreenModeStruct)))
        return;
    ScreenModeStruct* pinfo = ScreenModeReference + scrmode;
    *pwid = pinfo->width;
    *phei = pinfo->height;
}

// Average of two color components by the light, not by the value: then the filled lines are as bright as their neighbours
static const double SCREEN_GAMMA = 2.2;
static quint8 Emulator_AverageLight(quint8 a, quint8 b)
{
    static quint8 table[256][256];
    static bool okReady = false;
    if (!okReady)
    {
        for (int i = 0; i < 256; i++)
        {
            for (int j = 0; j < 256; j++)
                table[i][j] = (quint8)qRound(255 * pow((pow(i / 255.0, SCREEN_GAMMA) + pow(j / 255.0, SCREEN_GAMMA)) / 2, 1 / SCREEN_GAMMA));
        }
        okReady = true;
    }
    return table[a][b];
}

// The modes draw the scanlines black. Fill them with the average of the lines above and below, as if it is seen through them.
// The dark lines take a third of the picture in one mode and a half in the other, so with the same lightness of the lines
// the second picture would be darker. The powers make the brightness equal at the opacity 50%: the eye averages the light,
// which is the pixel value to the power 2.2, so 2/3 + 0.5^2.2 / 3 = 1/2 + (0.5^0.48)^2.2 / 2
static void Emulator_FillScanlines(quint32* pImageBits, const ScreenModeStruct& mode, int opacity)
{
    const quint32 light = qRound(pow((100 - opacity) / 100.0, mode.scanlinesPower) * 256);  // 256 = the full brightness
    for (int y = 0; y < mode.height; y += mode.lineHeight)
    {
        quint32* pDark = pImageBits + (y + mode.lineHeight - mode.darkLines) * mode.width;
        const quint32* pAbove = pDark - mode.width;
        const quint32* pBelow = (y + mode.lineHeight < mode.height) ? pDark + mode.darkLines * mode.width : pAbove;
        for (int x = 0; x < mode.width; x++)
        {
            const quint32 a = pAbove[x], b = pBelow[x];
            quint32 color = a;
            if (a != b)
            {
                color = (Emulator_AverageLight((quint8)(a >> 16), (quint8)(b >> 16)) << 16) |
                        (Emulator_AverageLight((quint8)(a >> 8), (quint8)(b >> 8)) << 8) | Emulator_AverageLight((quint8)a, (quint8)b);
            }
            pDark[x] = 0xff000000 | (((color & 0xff00ff) * light >> 8) & 0xff00ff) | (((color & 0x00ff00) * light >> 8) & 0x00ff00);
        }
        for (int i = 1; i < mode.darkLines; i++)
            ::memcpy(pDark + i * mode.width, pDark, mode.width * sizeof(quint32));
    }
}

void Emulator_PrepareScreenRGB32(void* pImageBits, int screenMode, int scanlines)
{
    if (pImageBits == nullptr) return;
    if (!g_okEmulatorInitialized) return;

    // Get scroll value
    quint16 scroll = g_pBoard->GetPortView(0177664);
    bool okSmallScreen = ((scroll & 01000) == 0);
    scroll &= 0377;
    scroll = (scroll >= 0330) ? scroll - 0330 : 050 + scroll;

    // Get palette
    quint32* pPalette;
    if ((g_nEmulatorConfiguration & BK_COPT_BK0011) == 0)
        pPalette = (quint32*)ScreenView_ColorPalette;
    else
        pPalette = (quint32*)ScreenView_ColorPalettes[g_pBoard->GetPalette()];

    const quint8* pVideoBuffer = g_pBoard->GetVideoBuffer();
    ASSERT(pVideoBuffer != nullptr);

    // Render to bitmap
    PREPARE_SCREEN_CALLBACK callback = ScreenModeReference[screenMode].callback;
    callback(pVideoBuffer, okSmallScreen, pPalette, scroll, pImageBits);

    // Extended memory mode: only the upper quarter of the screen is shown
    if (okSmallScreen)
    {
        const ScreenModeStruct& mode = ScreenModeReference[screenMode];
        quint32* pImage = (quint32*)pImageBits;
        std::fill(pImage + mode.width * mode.height / 4, pImage + mode.width * mode.height, 0xff000000);
    }

    if (scanlines < 0)
        scanlines = m_nEmulatorScanlines;
    if (Emulator_HasScanlines(screenMode) && scanlines < 100)
        Emulator_FillScanlines((quint32*)pImageBits, ScreenModeReference[screenMode], scanlines);
}

bool Emulator_HasScanlines(int screenMode)
{
    return screenMode >= 0 && screenMode < int(sizeof(ScreenModeReference) / sizeof(ScreenModeStruct)) &&
            ScreenModeReference[screenMode].darkLines > 0;
}

void Emulator_SetScanlines(int opacity)
{
    m_nEmulatorScanlines = qBound(0, opacity, 100);
}

#define AVERAGERGB(a, b)  ( ((((a) & 0x00fefeffUL) + ((b) & 0x00fefeffUL)) >> 1) | 0xff000000 )

void CALLBACK Emulator_PrepareScreenBW512x256(const quint8* pVideoBuffer, int okSmallScreen, const quint32* /*pPalette*/, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 512;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit++)
            {
                quint32 color = (src & 1) ? 0xffffffff : 0xff000000;
                *pBits = color;
                pBits++;
                src = src >> 1;
            }

            pVideo++;
        }
    }
}

void CALLBACK Emulator_PrepareScreenColor512x256(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 512;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit += 2)
            {
                quint32 color = pPalette[src & 3];
                *pBits = color;
                pBits++;
                *pBits = color;
                pBits++;
                src = src >> 2;
            }

            pVideo++;
        }
    }
}

void CALLBACK Emulator_PrepareScreenBW512x384(const quint8* pVideoBuffer, int okSmallScreen, const quint32* /*pPalette*/, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    int bky = 0;
    for (int y = 0; y < 384; y++)
    {
        quint32* pBits = (quint32*)pImageBits + y * 512;
        if (y % 3 == 1)
            continue;  // Skip, fill later

        int yy = (bky + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit++)
            {
                quint32 color = (src & 1) ? 0xffffffff : 0xff000000;
                *pBits = color;
                pBits++;
                src = src >> 1;
            }

            pVideo++;
        }

        if (y % 3 == 2)  // Fill skipped line
        {
            quint8* pBits2 = (quint8*)((quint32*)pImageBits + (y - 0) * 512);
            quint8* pBits1 = (quint8*)((quint32*)pImageBits + (y - 1) * 512);
            quint8* pBits0 = (quint8*)((quint32*)pImageBits + (y - 2) * 512);
            for (int x = 0; x < 512 * 4; x++)
            {
                *pBits1 = (quint8)((((quint16) * pBits0) + ((quint16) * pBits2)) / 2);
                pBits2++;  pBits1++;  pBits0++;
            }
        }

        bky++;
        if (bky >= linesToShow) break;
    }
}

void CALLBACK Emulator_PrepareScreenColor512x384(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    int bky = 0;
    for (int y = 0; y < 384; y++)
    {
        quint32* pBits = (quint32*)pImageBits + y * 512;
        if (y % 3 == 1)
            continue;  // Skip, fill later

        int yy = (bky + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit += 2)
            {
                quint32 color = pPalette[src & 3];
                *pBits = color;
                pBits++;
                *pBits = color;
                pBits++;
                src = src >> 2;
            }

            pVideo++;
        }

        if (y % 3 == 2)  // Fill skipped line
        {
            quint8* pBits2 = (quint8*)((quint32*)pImageBits + (y - 0) * 512);
            quint8* pBits1 = (quint8*)((quint32*)pImageBits + (y - 1) * 512);
            quint8* pBits0 = (quint8*)((quint32*)pImageBits + (y - 2) * 512);
            for (int x = 0; x < 512 * 4; x++)
            {
                *pBits1 = (quint8)((((quint16) * pBits0) + ((quint16) * pBits2)) / 2);
                pBits2++;  pBits1++;  pBits0++;
            }
        }

        bky++;
        if (bky >= linesToShow) break;
    }
}

void CALLBACK Emulator_PrepareScreenBW768x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* /*pPalette*/, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 768 * 2;
        quint32* pBits2 = pBits + 768;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit += 2)
            {
                quint32 c1 = (src & 1) ? 0xffffffff : 0xff000000;
                quint32 c2 = (src & 2) ? 0xffffffff : 0xff000000;
                *(pBits++) = *(pBits2++) = c1;
                *(pBits++) = *(pBits2++) = AVERAGERGB(c1, c2);
                *(pBits++) = *(pBits2++) = c2;
                src = src >> 2;
            }

            pVideo++;
        }
    }
}

void CALLBACK Emulator_PrepareScreenColor768x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 768 * 2;
        quint32* pBits2 = pBits + 768;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit += 4)
            {
                quint32 c1 = pPalette[src & 3];  src = src >> 2;
                quint32 c2 = pPalette[src & 3];  src = src >> 2;
                quint32 c12 = AVERAGERGB(c1, c2);
                *(pBits++) = *(pBits2++) = c1;
                *(pBits++) = *(pBits2++) = c1;
                *(pBits++) = *(pBits2++) = c12;
                *(pBits++) = *(pBits2++) = c12;
                *(pBits++) = *(pBits2++) = c2;
                *(pBits++) = *(pBits2++) = c2;
            }

            pVideo++;
        }
    }
}

void CALLBACK Emulator_PrepareScreenBW896x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* /*pPalette*/, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 896 * 2;
        quint32* pBits2 = pBits + 896;
        for (int x = 0; x < 512 / 16; x++)
        {
            uint16_t src = *pVideo;

            for (int bit = 0; bit < 16; bit += 4)
            {
                quint32 c1 = (src & 1) ? 0xffffffff : 0xff000000;
                quint32 c2 = (src & 2) ? 0xffffffff : 0xff000000;
                quint32 c3 = (src & 4) ? 0xffffffff : 0xff000000;
                quint32 c4 = (src & 8) ? 0xffffffff : 0xff000000;
                *(pBits++) = *(pBits2++) = c1;
                *(pBits++) = *(pBits2++) = AVERAGERGB(c1, c2);
                *(pBits++) = *(pBits2++) = c2;
                *(pBits++) = *(pBits2++) = AVERAGERGB(c2, c3);
                *(pBits++) = *(pBits2++) = c3;
                *(pBits++) = *(pBits2++) = AVERAGERGB(c3, c4);
                *(pBits++) = *(pBits2++) = c4;
                src = src >> 4;
            }

            pVideo++;
        }
    }
}

void CALLBACK Emulator_PrepareScreenColor896x512(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 896 * 2;
        quint32* pBits2 = pBits + 896;
        for (int x = 0; x < 512 / 16; x++)
        {
            uint16_t src = *pVideo;

            for (int bit = 0; bit < 16; bit += 8)
            {
                quint32 c1 = pPalette[src & 3];  src = src >> 2;
                quint32 c2 = pPalette[src & 3];  src = src >> 2;
                quint32 c3 = pPalette[src & 3];  src = src >> 2;
                quint32 c4 = pPalette[src & 3];  src = src >> 2;
                quint32 c12 = AVERAGERGB(c1, c2);
                quint32 c23 = AVERAGERGB(c2, c3);
                quint32 c34 = AVERAGERGB(c3, c4);
                *(pBits++) = *(pBits2++) = c1;
                *(pBits++) = *(pBits2++) = c1;
                *(pBits++) = *(pBits2++) = c12;
                *(pBits++) = *(pBits2++) = c12;
                *(pBits++) = *(pBits2++) = c2;
                *(pBits++) = *(pBits2++) = c2;
                *(pBits++) = *(pBits2++) = c23;
                *(pBits++) = *(pBits2++) = c23;
                *(pBits++) = *(pBits2++) = c3;
                *(pBits++) = *(pBits2++) = c3;
                *(pBits++) = *(pBits2++) = c34;
                *(pBits++) = *(pBits2++) = c34;
                *(pBits++) = *(pBits2++) = c4;
                *(pBits++) = *(pBits2++) = c4;
            }

            pVideo++;
        }
    }
}

void CALLBACK Emulator_PrepareScreenBW1024x768(const quint8* pVideoBuffer, int okSmallScreen, const quint32* /*pPalette*/, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 1024 * 3;
        quint32* pBits2 = pBits + 1024;
        quint32* pBits3 = pBits2 + 1024;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit++)
            {
                quint32 color = (src & 1) ? 0xffffffff : 0xff000000;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                src = src >> 1;
            }

            pVideo++;
        }
        for (int i = 0; i < 1024; i++)
            *pBits3++ = 0xff000000;
    }
}

void CALLBACK Emulator_PrepareScreenColor1024x768(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 1024 * 3;
        quint32* pBits2 = pBits + 1024;
        quint32* pBits3 = pBits2 + 1024;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit += 2)
            {
                quint32 color = pPalette[src & 3];
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                src = src >> 2;
            }

            pVideo++;
        }
        for (int i = 0; i < 1024; i++)
            *pBits3++ = 0xff000000;
    }
}

void CALLBACK Emulator_PrepareScreenBW1536x1024(const quint8* pVideoBuffer, int okSmallScreen, const quint32* /*pPalette*/, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 1536 * 4;
        quint32* pBits2 = pBits + 1536;
        quint32* pBits3 = pBits2 + 1536;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit++)
            {
                quint32 color = (src & 1) ? 0xffffffff : 0xff000000;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                src = src >> 1;
            }

            pVideo++;
        }
        for (int i = 0; i < 1536 * 2; i++)
            *pBits3++ = 0xff000000;
    }
}

void CALLBACK Emulator_PrepareScreenColor1536x1024(const quint8* pVideoBuffer, int okSmallScreen, const quint32* pPalette, int scroll, void* pImageBits)
{
    int linesToShow = okSmallScreen ? 64 : 256;
    for (int y = 0; y < linesToShow; y++)
    {
        int yy = (y + scroll) & 0377;
        const quint16* pVideo = (quint16*)(pVideoBuffer + yy * 0100);
        quint32* pBits = (quint32*)pImageBits + y * 1536 * 4;
        quint32* pBits2 = pBits + 1536;
        quint32* pBits3 = pBits2 + 1536;
        for (int x = 0; x < 512 / 16; x++)
        {
            quint16 src = *pVideo;

            for (int bit = 0; bit < 16; bit += 2)
            {
                quint32 color = pPalette[src & 3];
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                *pBits = *pBits2 = color;
                pBits++;  pBits2++;
                src = src >> 2;
            }

            pVideo++;
        }
        for (int i = 0; i < 1536 * 2; i++)
            *pBits3++ = 0xff000000;
    }
}


void Emulator_KeyEvent(quint8 keyscan, bool pressed, quint8 modifiers)
{
    if (m_EmulatorKeyQueueCount == KEYEVENT_QUEUE_SIZE) return;  // Full queue

    quint16 keyflags = (pressed ? 0200 : 0) | (modifiers & 0177);
    quint16 keyevent = ((quint16)keyscan) | (keyflags << 8);

    m_EmulatorKeyQueue[m_EmulatorKeyQueueTop] = keyevent;
    m_EmulatorKeyQueueTop++;
    if (m_EmulatorKeyQueueTop >= KEYEVENT_QUEUE_SIZE)
        m_EmulatorKeyQueueTop = 0;
    m_EmulatorKeyQueueCount++;
}

// Shift is НР, Ctrl is АР2, Alt is СУ
quint8 QtModifiersToBk(Qt::KeyboardModifiers modifiers)
{
    quint8 result = 0;
    if (modifiers & Qt::ShiftModifier)
        result |= BK_KEYMOD_SHIFT;
    if (modifiers & Qt::ControlModifier)
        result |= BK_KEYMOD_AR2;
    if (modifiers & Qt::AltModifier)
        result |= BK_KEYMOD_SU;
    return result;
}

quint16 Emulator_GetKeyEventFromQueue()
{
    if (m_EmulatorKeyQueueCount == 0) return 0;  // Empty queue

    quint16 keyevent = m_EmulatorKeyQueue[m_EmulatorKeyQueueBottom];
    m_EmulatorKeyQueueBottom++;
    if (m_EmulatorKeyQueueBottom >= KEYEVENT_QUEUE_SIZE)
        m_EmulatorKeyQueueBottom = 0;
    m_EmulatorKeyQueueCount--;

    return keyevent;
}

void Emulator_ProcessKeyEvent()
{
    // Process next event in the keyboard queue
    quint16 keyevent = Emulator_GetKeyEventFromQueue();
    if (keyevent != 0)
    {
        bool pressed = ((keyevent & 0x8000) != 0);
        quint8 modifiers = (quint8)((keyevent >> 8) & 0177);
        quint8 bkscan = (quint8)(keyevent & 0xff);
        g_pBoard->KeyboardEvent(bkscan, pressed, modifiers);
    }
}

// COVOX: an R-2R DAC on the outputs of the parallel port, register 177714.
// Mono: the low byte, on both channels. Stereo: the low byte on the left channel, the high byte on the right.
// The beeper and AY level comes as 0 to 8160; a COVOX byte adds up to 32640, as in the Windows BKBTL,
// so the sum is clipped to the 16-bit sample range.
static unsigned short Emulator_MixCovox(unsigned short value, quint8 covox)
{
    int sum = value + (covox << 7);
    return (unsigned short)(sum > 32767 ? 32767 : sum);
}

void CALLBACK Emulator_FeedDAC(unsigned short l, unsigned short r)
{
    if (m_nEmulatorCovox != COVOX_OFF)
    {
        quint16 port = g_pBoard->GetPrinterOutPort();
        quint8 left = (quint8)(port & 0xff);
        quint8 right = (m_nEmulatorCovox == COVOX_STEREO) ? (quint8)(port >> 8) : left;
        l = Emulator_MixCovox(l, left);
        r = Emulator_MixCovox(r, right);
    }

    if (m_pEmulatorVideoRecorder != nullptr)
        m_pEmulatorVideoRecorder->addSample((qint16)l, (qint16)r);
    if (g_sound != nullptr && m_okEmulatorSound && !m_okEmulatorFast)
        g_sound->FeedDAC(l, r);
}

void Emulator_SetCovox(int mode)
{
    m_nEmulatorCovox = mode;
}

void Emulator_SetSoundAY(bool enable)
{
    if (g_pBoard != nullptr)
        g_pBoard->SetSoundAY(enable);
}

void Emulator_SetSound(bool enable)
{
    m_okEmulatorSound = enable;
    Emulator_UpdateSoundCallback();
}

void Emulator_SetVideoRecorder(VideoRecorder* pRecorder)
{
    m_pEmulatorVideoRecorder = pRecorder;
    Emulator_UpdateSoundCallback();
}

static void Emulator_UpdateSoundCallback()
{
    if (g_pBoard != nullptr)
        g_pBoard->SetSoundGenCallback((m_okEmulatorSound || m_pEmulatorVideoRecorder != nullptr) ? Emulator_FeedDAC : nullptr);
}

void CALLBACK Emulator_TeletypeCallback(quint8 symbol)
{
    if (symbol >= 32 || symbol == 13 || symbol == 10)
    {
        Global_getMainWindow()->printToTeletype(QString((TCHAR)symbol));
    }
    else
    {
        char buffer[32];
        _snprintf(buffer, 32, "<%02x>", symbol);
        Global_getMainWindow()->printToTeletype(buffer);
    }
}


void Emulator_AttachRememberedFloppies()
{
    if ((g_nEmulatorConfiguration & BK_COPT_FDD) == 0)
        return;
    for (int slot = 0; slot < 4; slot++)
    {
        const QString path = Settings_GetFloppyFilePath(slot);
        if (!path.isEmpty() && !g_pBoard->IsFloppyImageAttached(slot))
            g_pBoard->AttachFloppyImage(slot, qPrintable(path));
    }
}


//////////////////////////////////////////////////////////////////////
//
// Emulator image format - see CMotherboard::SaveToImage()
// Image header format (32 bytes):
//   4 bytes        BK_IMAGE_HEADER1
//   4 bytes        BK_IMAGE_HEADER2
//   4 bytes        BK_IMAGE_VERSION
//   4 bytes        BK_IMAGE_SIZE
//   4 bytes        BK uptime
//   12 bytes       Not used

bool Emulator_SaveImage(const QString &sFilePath)
{
    QFile file(sFilePath);
    if (! file.open(QIODevice::Truncate | QIODevice::WriteOnly))
    {
        AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to save image file."));
        return false;
    }

    // Allocate memory
    quint8* pImage = (quint8*) ::calloc(BKIMAGE_SIZE, 1);
    if (pImage == nullptr)
    {
        file.close();
        return false;
    }
    // Prepare header
    quint32* pHeader = (quint32*) pImage;
    *pHeader++ = BKIMAGE_HEADER1;
    *pHeader++ = BKIMAGE_HEADER2;
    *pHeader++ = BKIMAGE_VERSION;
    *pHeader++ = BKIMAGE_SIZE;
    // Store emulator state to the image
    g_pBoard->SaveToImage(pImage);
    *(quint32*)(pImage + 16) = m_dwEmulatorUptime;

    // Save image to the file
    qint64 bytesWritten = file.write((const char *)pImage, BKIMAGE_SIZE);
    if (bytesWritten != BKIMAGE_SIZE)
    {
        AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to save image file data."));
        return false;
    }

    // Free memory, close file
    ::free(pImage);
    file.close();

    return true;
}

bool Emulator_LoadImage(const QString &sFilePath)
{
    Emulator_Stop();

    QFile file(sFilePath);
    if (! file.open(QIODevice::ReadOnly))
    {
        AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load image file."));
        return false;
    }

    // Read header
    quint32 bufHeader[BKIMAGE_HEADER_SIZE / sizeof(quint32)];
    qint64 bytesRead = file.read((char*)bufHeader, BKIMAGE_HEADER_SIZE);
    if (bytesRead != BKIMAGE_HEADER_SIZE)
    {
        file.close();
        return false;
    }

    //TODO: Check version and size

    // Allocate memory
    quint8* pImage = (quint8*) ::malloc(BKIMAGE_SIZE);
    if (pImage == nullptr)
    {
        file.close();
        return false;
    }

    // Read image
    file.seek(0);
    bytesRead = file.read((char*)pImage, BKIMAGE_SIZE);
    if (bytesRead != BKIMAGE_SIZE)
    {
        ::free(pImage);
        file.close();
        AlertWarning(QT_TRANSLATE_NOOP("Emulator", "Failed to load image file data."));
        return false;
    }

    // Restore emulator state from the image
    g_pBoard->LoadFromImage(pImage);
    // Keep the settings and the menu in sync with the state
    const quint16 configuration = g_pBoard->GetConfiguration();
    Settings_SetVM1G((configuration & BK_COPT_VM1G) != 0);
    g_nEmulatorConfiguration = (BKConfiguration)(configuration & ~BK_COPT_VM1G);
    Settings_SetConfiguration(g_nEmulatorConfiguration);
    Emulator_AttachRememberedFloppies();  // The machine before could be without the drives
    Emulator_ClearHistory();

    m_dwEmulatorUptime = *(quint32*)(pImage + 16);
    g_wEmulatorCpuPC = g_pBoard->GetCPU()->GetPC();

    // Free memory, close file
    ::free(pImage);
    file.close();

    return true;
}


//////////////////////////////////////////////////////////////////////
