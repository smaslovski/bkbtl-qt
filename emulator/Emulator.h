// Emulator.h

#pragma once

#include <QVector>
#include "main.h"
#include "emubase/Board.h"
#include "breakcond.h"

class VideoRecorder;

//////////////////////////////////////////////////////////////////////

const int MAX_WATCHESCOUNT = 16;

extern CMotherboard* g_pBoard;
extern BKConfiguration g_nEmulatorConfiguration;  // Current configuration
extern bool g_okEmulatorRunning;

extern quint8* g_pEmulatorRam;  // RAM values - for change tracking
extern quint8* g_pEmulatorChangedRam;  // RAM change flags
extern quint16 g_wEmulatorCpuPC;      // Current PC value
extern quint16 g_wEmulatorPrevCpuPC;  // Previous PC value
extern quint16 g_wEmulatorPpuPC;      // Current PC value
extern quint16 g_wEmulatorPrevPpuPC;  // Previous PC value


//////////////////////////////////////////////////////////////////////

void Emulator_SetSound(bool enable);
void Emulator_SetCovox(int mode);  // COVOX_OFF, COVOX_MONO or COVOX_STEREO
void Emulator_SetSoundAY(bool enable);

// It gets the sound and the screen of each frame, with any speed and even if the sound is off; nullptr = none
void Emulator_SetVideoRecorder(VideoRecorder* pRecorder);
bool Emulator_Init();
bool Emulator_InitConfiguration(BKConfiguration configuration);
void Emulator_Done();

// Breakpoints
enum EmulatorBreakpointType
{
    BREAKPOINT_EXEC,    // Stop before the instruction at the address
    BREAKPOINT_READ,    // Stop after the instruction, or the interrupt, which has read the memory or the port
    BREAKPOINT_WRITE,   // The same for writing
    BREAKPOINT_ACCESS,  // Reading or writing
    BREAKPOINT_INTERRUPT,  // Stop before the first instruction of the handler; the address is the vector
    BREAKPOINT_EMT,     // Stop before the instruction EMT; the address is its number
    BREAKPOINT_TRAP,    // The same for TRAP
    BREAKPOINT_HALT,    // Stop before HALT, the address is not used
};
const int BREAKPOINT_ANYPAGE = -1;

struct EmulatorBreakpoint
{
    EmulatorBreakpointType type;
    quint16 address, endAddress;  // The range, both are included
    int     page;     // BK-0011M: stop only if this RAM page, 0..7, is mapped at the address; or BREAKPOINT_ANYPAGE
    bool    enabled;
    quint32 hits;     // How many times it has stopped the emulator
    BreakCondition condition;  // Stop only if it is true; it is always true if empty
};

// Text form: [r|w|rw][page:]address[-endaddress] [if condition], like 001000, 5:040000, w001000-001777 if val=5.
// For the events: int[vector[-endvector]], emt[number[-endnumber]], trap[...], halt; no number means any.
// Without the end address: one instruction; for the memory one word, or one byte if the address is odd
QString Emulator_BreakpointToString(const EmulatorBreakpoint& breakpoint, bool okCondition = true);
bool Emulator_BreakpointFromString(const QString& text, EmulatorBreakpoint* pBreakpoint, QString* pError);  // pError is empty if the text doesn't look like a breakpoint

bool Emulator_AddBreakpoint(const EmulatorBreakpoint& breakpoint);  // Returns false if it is already in the list; only the condition changes, if it is another one
// These two find the breakpoints by the type and the start address; without the page, or the end address,
// all of them with this start; return false if there are none
bool Emulator_RemoveBreakpoint(const EmulatorBreakpoint& breakpoint);
bool Emulator_EnableBreakpoint(const EmulatorBreakpoint& breakpoint, bool enable);
void Emulator_RemoveAllBreakpoints();
void Emulator_EnableAllBreakpoints(bool enable);
const QVector<EmulatorBreakpoint>& Emulator_GetBreakpoints();

// The same for the breakpoints on the instruction
bool Emulator_AddCPUBreakpoint(quint16 address);
bool Emulator_RemoveCPUBreakpoint(quint16 address);
// The breakpoint for this address in the current memory mapping, nullptr if none; an enabled one if there are several
const EmulatorBreakpoint* Emulator_FindCPUBreakpoint(quint16 address);
bool Emulator_IsBreakpoint();  // There is an enabled breakpoint at the current PC
void Emulator_SetTempCPUBreakpoint(quint16 address);  // Stop there once; 0177777 to cancel

// What has happened at the breakpoint
struct EmulatorBreakpointStop
{
    EmulatorBreakpoint breakpoint;
    // Only for the memory
    quint16 instruction;  // Address of the instruction; for an interrupt, of the last one before it
    QString text;         // The disassembled instruction
    MemoryAccess access;
    // Only for the interrupts
    quint16 vector;
    quint16 interruptPC;  // Where the program was
};
const EmulatorBreakpointStop& Emulator_GetBreakpointStop();  // Valid if the stop reason is STOP_BREAKPOINT, STOP_MEMORY, STOP_INTERRUPT
QString Emulator_MemoryStopToString(const EmulatorBreakpointStop& stop);

// Watches: addresses shown in the debug view with their values
bool Emulator_AddWatch(quint16 address);
const quint16* Emulator_GetWatchList();  // The list ends with 0177777
bool Emulator_RemoveWatch(quint16 address);
void Emulator_RemoveAllWatches();

#if !defined(PRODUCT)
void Emulator_SetTrace(quint32 dwTrace);  // TRACE_XXX flags; the trace goes to trace.log
#endif

// Why the emulation has stopped
enum EmulatorStopReason
{
    STOP_USER,        // Stopped with the menu, the toolbar, or by the emulator itself to load a state
    STOP_BREAKPOINT,  // Before the instruction
    STOP_MEMORY,      // After a memory or port access, see Emulator_GetBreakpointStop()
    STOP_INTERRUPT,   // Before the first instruction of the interrupt handler
    STOP_ADDRESS,     // Reached the address given to Emulator_SetTempCPUBreakpoint()
    STOP_STEP,        // Step Into or Step Over is done
    STOP_RETURN,      // Step Out is done
    STOP_TIME,        // The time given to run is over
};

void Emulator_Start();
void Emulator_Stop(EmulatorStopReason reason = STOP_USER);
EmulatorStopReason Emulator_GetStopReason();  // The reason of the last stop
QString Emulator_GetStopMessage();  // The same as a text, like in the console
void Emulator_SetFast(bool fast);  // The frames will run faster than the real time: no sound
void Emulator_StepInto();  // Execute one instruction; the devices get the time it takes. In WAIT: go to the next interrupt
void Emulator_StepOver();  // The same, but a call or a loop is executed as a whole: then the emulator is left running
// Run until the return from the current subroutine or interrupt handler; the emulator is left running.
// Returns false if the call stack is empty
bool Emulator_StepOut();

// Call stack: the subroutines and the interrupt handlers which have not returned yet.
// It is collected while the program runs, since the reset or since the state was loaded. A call ends when SP goes
// above the place where the return address was put, no matter which instruction does it
struct EmulatorCall
{
    quint16 address;        // The subroutine or the handler
    quint16 caller;         // The instruction JSR; for an interrupt, the address where the program was
    quint16 returnAddress;
    quint16 sp;             // SP after the call
    bool    interrupt;
    quint16 vector;         // For an interrupt
};
const QVector<EmulatorCall>& Emulator_GetCallStack();  // The current one is the last
void Emulator_Reset();
bool Emulator_SystemFrame();  // Returns false if stopped in the middle, see Emulator_GetStopReason(); the next call continues
float Emulator_GetUptime();  // BK uptime, in seconds

void Emulator_GetScreenSize(int scrmode, int* pwid, int* phei);
void Emulator_PrepareScreenRGB32(void* pBits, int screenMode, int scanlines = -1);  // -1: as set with Emulator_SetScanlines()
bool Emulator_HasScanlines(int screenMode);  // The big modes have dark lines between the lines of the BK screen
void Emulator_SetScanlines(int opacity);     // 100 = black, 0 = the average of the lines above and below

// Instruction history, always recorded
const int INSTR_HISTORY_SIZE = 256;  // Must be a power of two

// A record is either an executed instruction or an interrupt taken by the processor
struct InstructionRecord
{
    quint16 pc;        // Instruction: its address; interrupt: PC where the interrupt appeared
    quint16 words[3];  // Instruction: opcode and two next words, the instruction is at most 3 words long;
    // interrupt: vector, new PC, new PSW
    quint16 psw;       // Instruction: PSW before it; interrupt: new PSW
    bool    interrupt; // true = interrupt record
};

int Emulator_GetHistoryLength();
const InstructionRecord& Emulator_GetHistoryRecord(int index);  // index 0 = most recent
void Emulator_ClearHistory();
LPCTSTR Emulator_GetInterruptName(quint16 vector);  // Short name of the interrupt vector

void Emulator_KeyEvent(quint8 keyscan, bool pressed, quint8 modifiers = 0);  // modifiers: BK_KEYMOD_*
quint8 QtModifiersToBk(Qt::KeyboardModifiers modifiers);  // BK_KEYMOD_* of the host keyboard modifiers
quint16 Emulator_GetKeyEventFromQueue();
void Emulator_ProcessKeyEvent();

// Update cached values after Run or Step
void Emulator_OnUpdate();
quint16 Emulator_GetChangeRamStatus(quint16 address);

// After the change of the machine: the same disks as before, for the empty drives
void Emulator_AttachRememberedFloppies();

bool Emulator_SaveImage(const QString &sFilePath);
bool Emulator_LoadImage(const QString &sFilePath);


//////////////////////////////////////////////////////////////////////
