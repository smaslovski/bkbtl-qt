#ifndef MAIN_H
#define MAIN_H

#include <QtGlobal>
#include <QString>
#include <QStringList>
#include "Common.h"


//////////////////////////////////////////////////////////////////////

#define FRAMERATE 50  // Frames per second

// COVOX modes
enum
{
    COVOX_OFF = 0,
    COVOX_MONO = 1,    // The low byte of port 177714 on both channels
    COVOX_STEREO = 2,  // The low byte on the left channel, the high byte on the right
};

//////////////////////////////////////////////////////////////////////


class QApplication;
class MainWindow;
class QSettings;


QApplication* Global_getApplication();
MainWindow* Global_getMainWindow();
QSettings* Global_getSettings();
void Global_UpdateAllViews();
void Global_UpdateMenu();
void Global_RedrawDebugView();
void Global_RedrawDisasmView();
void Global_focusScreen();
void Global_showUptime(int uptimeMillisec);
void Global_showFps(double framesPerSecond);


//////////////////////////////////////////////////////////////////////
// Settings

void Settings_SetConfiguration(int configuration);
int  Settings_GetConfiguration();
void Settings_SetFloppyFilePath(int slot, const QString &sFilePath);
QString Settings_GetFloppyFilePath(int slot);
void Settings_SetAutostart(bool flag);
bool Settings_GetAutostart();
void Settings_SetSound(bool flag);
bool Settings_GetSound();
void Settings_SetSoundCovox(int mode);  // COVOX_OFF, COVOX_MONO or COVOX_STEREO
int  Settings_GetSoundCovox();
void Settings_SetSoundAY(bool flag);
bool Settings_GetSoundAY();
void Settings_SetNumPadJoystick(bool flag);  // The numeric keypad is the joystick on port 177714
bool Settings_GetNumPadJoystick();
void Settings_SetScanlines(bool flag);
bool Settings_GetScanlines();
void Settings_SetScanlineOpacity(int opacity);  // Percent, see Emulator_SetScanlines()
int  Settings_GetScanlineOpacity();
void Settings_SetTapeFolder(const QString &sFolder);  // Where the .BIN files for the BK tape are
QString Settings_GetTapeFolder();
void Settings_SetVM1G(bool flag);  // Emulate K1801VM1G processor: MUL and timer interrupt
bool Settings_GetVM1G();
void Settings_SetDebugBreakpoints(const QStringList &list);  // See Emulator_BreakpointToString(), "off" after it: disabled
QStringList Settings_GetDebugBreakpoints();
void Settings_SetDebugMemoryAddress(quint16 address);
quint16 Settings_GetDebugMemoryAddress();
bool Settings_GetDebugMemoryByte();
void Settings_SetDebugMemoryBase(quint16 address);  // First address shown in the memory view
quint16 Settings_GetDebugMemoryBase();
void Settings_SetDebugMemoryByte(bool flag);
void Settings_SetDebugMemoryNumeral(quint16 mode);
quint16 Settings_GetDebugMemoryNumeral();
void Settings_SetSpriteAddress(quint16 value);
quint16 Settings_GetSpriteAddress();
void Settings_SetSpriteWidth(quint16 value);  // Width of the sprites, in bytes
quint16 Settings_GetSpriteWidth();
void Settings_SetMcpServer(bool flag);  // MCP server for AI assistants, see mcpserver.h
bool Settings_GetMcpServer();
quint16 Settings_GetMcpPort();


//////////////////////////////////////////////////////////////////////
// Options

extern bool Option_ShowHelp;
extern int Option_Mcp;  // MCP server: -1 = as in the settings, 0 = off, >0 = on, this is the port
extern int Option_Debug;  // Tri-state: -1 = undefined, >0 = Debug mode on, 0 = Debug mode off


//////////////////////////////////////////////////////////////////////
#endif // MAIN_H
