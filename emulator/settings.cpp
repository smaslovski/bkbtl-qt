#include "stdafx.h"
#include <QSettings>
#include "main.h"
#include "mcpserver.h"


//////////////////////////////////////////////////////////////////////
// Options

bool Option_ShowHelp = false;
int Option_Mcp = -1;
int Option_Debug = -1;  // Tri-state: -1 = undefined, 1 = Debug mode on, 0 = Debug mode off


//////////////////////////////////////////////////////////////////////


void Settings_SetConfiguration(int configuration)
{
    Global_getSettings()->setValue("Configuration", configuration);
}
int Settings_GetConfiguration()
{
    QVariant value = Global_getSettings()->value("Configuration", 0);
    return value.toInt();
}

void Settings_SetFloppyFilePath(int slot, const QString & sFilePath)
{
    char bufValueName[] = "Floppy0";
    bufValueName[6] = slot + '0';
    Global_getSettings()->setValue(bufValueName, sFilePath);
}
QString Settings_GetFloppyFilePath(int slot)
{
    char bufValueName[] = "Floppy0";
    bufValueName[6] = slot + '0';
    QVariant value = Global_getSettings()->value(bufValueName, "");
    return value.toString();
}

void Settings_SetAutostart(bool flag)
{
    Global_getSettings()->setValue("Autostart", flag);
}
bool Settings_GetAutostart()
{
    QVariant value = Global_getSettings()->value("Autostart", false);
    return value.toBool();
}

void Settings_SetSound(bool flag)
{
    Global_getSettings()->setValue("Sound", flag);
}
bool Settings_GetSound()
{
    QVariant value = Global_getSettings()->value("Sound", false);
    return value.toBool();
}

void Settings_SetSoundCovox(int mode)
{
    Global_getSettings()->setValue("SoundCovox", mode);
}
int Settings_GetSoundCovox()
{
    int mode = Global_getSettings()->value("SoundCovox", COVOX_OFF).toInt();
    return (mode == COVOX_MONO || mode == COVOX_STEREO) ? mode : COVOX_OFF;
}

void Settings_SetSoundAY(bool flag)
{
    Global_getSettings()->setValue("SoundAY", flag);
}
bool Settings_GetSoundAY()
{
    QVariant value = Global_getSettings()->value("SoundAY", false);
    return value.toBool();
}

void Settings_SetScanlines(bool flag)
{
    Global_getSettings()->setValue("Scanlines", flag);
}
bool Settings_GetScanlines()
{
    return Global_getSettings()->value("Scanlines", true).toBool();
}

void Settings_SetScanlineOpacity(int opacity)
{
    Global_getSettings()->setValue("ScanlineOpacity", opacity);
}
int Settings_GetScanlineOpacity()
{
    return qBound(0, Global_getSettings()->value("ScanlineOpacity", 100).toInt(), 100);
}

void Settings_SetNumPadJoystick(bool flag)
{
    Global_getSettings()->setValue("NumPadJoystick", flag);
}
bool Settings_GetNumPadJoystick()
{
    QVariant value = Global_getSettings()->value("NumPadJoystick", false);
    return value.toBool();
}

void Settings_SetTapeFolder(const QString &sFolder)
{
    Global_getSettings()->setValue("TapeFolder", sFolder);
}
QString Settings_GetTapeFolder()
{
    return Global_getSettings()->value("TapeFolder").toString();
}

void Settings_SetVM1G(bool flag)
{
    Global_getSettings()->setValue("VM1G", flag);
}
bool Settings_GetVM1G()
{
    QVariant value = Global_getSettings()->value("VM1G", false);
    return value.toBool();
}

// The older versions had a value for each breakpoint: DebugBreakpt0..DebugBreakptF
static QString GetOldBreakpointName(int bpno)
{
    return QString("DebugBreakpt%1").arg(QString::number(bpno, 16).toUpper());
}
void Settings_SetDebugBreakpoints(const QStringList &list)
{
    Global_getSettings()->setValue("DebugBreakpoints", list);
    for (int i = 0; i < 16; i++)
        Global_getSettings()->remove(GetOldBreakpointName(i));
}
QStringList Settings_GetDebugBreakpoints()
{
    if (Global_getSettings()->contains("DebugBreakpoints"))
        return Global_getSettings()->value("DebugBreakpoints").toStringList();

    QStringList list;
    for (int i = 0; i < 16; i++)
    {
        QVariant value = Global_getSettings()->value(GetOldBreakpointName(i));
        if (value.isValid())
            list.append(QString::number(value.toUInt(), 8));
    }
    return list;
}

void Settings_SetDebugMemoryAddress(quint16 mode)
{
    Global_getSettings()->setValue("DebugMemoryAddress", mode);
}
quint16 Settings_GetDebugMemoryAddress()
{
    QVariant value = Global_getSettings()->value("DebugMemoryAddress", 0);
    return (quint16)value.toUInt();
}

void Settings_SetDebugMemoryBase(quint16 address)
{
    Global_getSettings()->setValue("DebugMemoryBase", address);
}
quint16 Settings_GetDebugMemoryBase()
{
    QVariant value = Global_getSettings()->value("DebugMemoryBase", Settings_GetDebugMemoryAddress());
    return (quint16)value.toUInt();
}

void Settings_SetDebugMemoryByte(bool flag)
{
    Global_getSettings()->setValue("DebugMemoryByte", flag);
}
bool Settings_GetDebugMemoryByte()
{
    QVariant value = Global_getSettings()->value("DebugMemoryByte", false);
    return value.toBool();
}

void Settings_SetDebugMemoryNumeral(quint16 mode)
{
    Global_getSettings()->setValue("DebugMemoryNumeral", mode);
}
quint16 Settings_GetDebugMemoryNumeral()
{
    QVariant value = Global_getSettings()->value("DebugMemoryNumeral", 0);
    return (quint16)value.toUInt();
}

void Settings_SetSpriteAddress(quint16 value)
{
    Global_getSettings()->setValue("SpriteAddress", value);
}
quint16 Settings_GetSpriteAddress()
{
    QVariant value = Global_getSettings()->value("SpriteAddress", 0);
    return (quint16)value.toUInt();
}

void Settings_SetSpriteWidth(quint16 value)
{
    Global_getSettings()->setValue("SpriteWidth", value);
}
quint16 Settings_GetSpriteWidth()
{
    QVariant value = Global_getSettings()->value("SpriteWidth", 2);
    return (quint16)value.toUInt();
}

void Settings_SetMcpServer(bool flag)
{
    Global_getSettings()->setValue("McpServer", flag);
}
bool Settings_GetMcpServer()
{
    return Global_getSettings()->value("McpServer", false).toBool();
}
quint16 Settings_GetMcpPort()
{
    const uint port = Global_getSettings()->value("McpPort", MCP_DEFAULT_PORT).toUInt();
    return (quint16)(port > 0 && port <= 65535 ? port : MCP_DEFAULT_PORT);
}


//////////////////////////////////////////////////////////////////////
