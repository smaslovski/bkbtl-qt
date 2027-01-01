/*  This file is part of BKBTL.
    Copyright (C) 2026 Stanislav Maslovski
    BKBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    BKBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
BKBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "stdafx.h"
#include "main.h"
#include "mainwindow.h"
#include "Emulator.h"
#include "emubase/Emubase.h"
#include "faketape.h"
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QRegularExpression>

// The tape driver is left to do its own work before and after the exchange: we step in when it waits for
// the pilot tone (reading) or makes it (writing), move the data, and let it continue from the place where
// it comes after a real tape. So the registers, the vector 4, the motor and the answer are all handled by the ROM.

//////////////////////////////////////////////////////////////////////

// Answer codes of the tape driver
enum
{
    TAPE_OK = 0,
    TAPE_CHECKSUM = 2,  // Also a damaged or a short file
    TAPE_BADADDRESS = 3,  // BK-0011M only
    TAPE_STOP = 4,      // Stopped with the СТОП key; for BK-0010 also a wrong address
};

static bool m_okFakeTapeBusy = false;
static int m_nFakeTapeKeyWait = 0;  // Frames spent waiting for the key release

bool FakeTape_IsBusy()
{
    return m_okFakeTapeBusy;
}

//////////////////////////////////////////////////////////////////////
// BK memory, in the current memory mapping, without side effects of the access

static quint16 PeekWord(quint16 address)
{
    int addrtype;
    return g_pBoard->GetWordView(address, false, &addrtype);
}
static bool PeekByte(quint16 address, quint8* pValue)
{
    int addrtype;
    quint16 word = g_pBoard->GetWordView(address & 0177776, false, &addrtype);
    addrtype &= ADDRTYPE_MASK;
    if (addrtype != ADDRTYPE_RAM && addrtype != ADDRTYPE_ROM)
        return false;
    *pValue = (address & 1) ? (word >> 8) : (word & 0xff);
    return true;
}
static bool PokeByte(quint16 address, quint8 value)
{
    int addrtype;
    g_pBoard->GetWordView(address & 0177776, false, &addrtype);
    if ((addrtype & ADDRTYPE_MASK) != ADDRTYPE_RAM)
        return false;
    g_pBoard->SetByte(address, value);
    return true;
}

static bool ReadMemory(quint16 address, quint16 length, QByteArray& data)
{
    data.resize(length);
    for (int i = 0; i < length; i++)
    {
        quint8 value;
        if (!PeekByte(quint16(address + i), &value))
            return false;
        data[i] = char(value);
    }
    return true;
}
static bool WriteMemory(quint16 address, const QByteArray& data)
{
    for (int i = 0; i < data.length(); i++)
    {
        if (!PokeByte(quint16(address + i), quint8(data[i])))
            return false;
    }
    return true;
}

//////////////////////////////////////////////////////////////////////
// File names

const int TAPE_NAME_LENGTH = 16;

// The name from the parameter block, empty for "any file"
static QString DecodeTapeName(const QByteArray& name)
{
    QString result;
    for (int i = 0; i < name.length() && name[i] != 0; i++)
    {
        quint8 ch = quint8(name[i]);
        result.append(ch < 32 ? QChar(' ') : QChar(Translate_BK_Unicode(ch)));
    }
    // BASIC pads the name before the extension: "GAME  .COD"
    int dot = result.lastIndexOf('.');
    if (dot >= 0)
        result = result.left(dot).trimmed() + result.mid(dot);
    return result.trimmed();
}

// BASIC writes a text (SAVE, PRINT #) in pieces of 256 bytes, each one is a separate file on the tape:
// "NAME  .ASC #000", "NAME  .ASC #001" and so on, then the last one without a number. On the disk they are
// NAME.ASC.000, NAME.ASC.001 and NAME.ASC, so that one file name is enough for all of them.
const int PIECE_NAME_LENGTH = 10;  // The part of the tape name that is the same in all the pieces
const int PIECE_NONE = -1;  // An ordinary file
const int PIECE_LAST = -2;  // No number: the last piece

static int GetPieceNumber(const QByteArray& name)
{
    const QByteArray tail = name.mid(PIECE_NAME_LENGTH);
    if (tail == QByteArray("  \0\0\0\0", 6))
        return PIECE_LAST;
    if (tail.length() == 6 && tail.startsWith(" #") && tail[5] == '\032')
    {
        bool ok;
        int number = tail.mid(2, 3).toInt(&ok);
        if (ok && number >= 0)
            return number;
    }
    return PIECE_NONE;
}

// The file name of a piece
static QString GetPiecePath(const QString& path, int piece)
{
    return (piece < 0) ? path : path + QString(".%1").arg(piece, 3, 10, QChar('0'));
}

// Split the number of a piece off the file name; returns PIECE_NONE if there is no number
static int SplitPiecePath(QString& path)
{
    QRegularExpressionMatch match = QRegularExpression("\\.([0-9]{3})$").match(path);
    if (!match.hasMatch())
        return PIECE_NONE;
    path.chop(4);
    return match.captured(1).toInt();
}

// The text that is being loaded or saved now
struct PieceSeries
{
    QByteArray name;  // The common part of the tape name
    QString path;     // The file path without a number; empty if there is no text in work

    void start(const QByteArray& tapename, const QString& sPath)
    {
        name = tapename.left(PIECE_NAME_LENGTH);
        path = sPath;
    }
    void stop() { path.clear(); }
    // Is it the next piece of the text? The piece 0 begins a new one.
    bool has(const QByteArray& tapename, int piece) const
    {
        return !path.isEmpty() && piece != 0 && piece != PIECE_NONE && tapename.startsWith(name);
    }
};
static PieceSeries m_FakeTapeLoading;
static PieceSeries m_FakeTapeSaving;

// The name for the tape header, when the program has asked for any file
static QByteArray EncodeTapeName(const QString& filename)
{
    QString name = filename;
    int piece = SplitPiecePath(name);
    if (name.endsWith(".bin", Qt::CaseInsensitive))
        name.chop(4);
    int dot = name.lastIndexOf('.');
    if (dot >= 0 && dot < 6)  // As BASIC does: "GAME  .COD"
        name.insert(dot, QString(6 - dot, ' '));
    QByteArray result(TAPE_NAME_LENGTH, ' ');
    for (int i = 0; i < name.length() && i < TAPE_NAME_LENGTH; i++)
    {
        result[i] = '_';
        for (int ch = 32; ch < 256; ch++)
        {
            if (ch >= 127 && ch < 160) continue;
            if (Translate_BK_Unicode(quint8(ch)) == name[i].unicode())
            {
                result[i] = char(ch);
                break;
            }
        }
    }
    if (piece >= 0)
        result = result.left(PIECE_NAME_LENGTH) + " #" + QByteArray::number(piece).rightJustified(3, '0') + '\032';
    return result;
}

static QString GetTapeFolder()
{
    QString folder = Settings_GetTapeFolder();
    return (folder.isEmpty() || !QDir(folder).exists()) ? QDir::currentPath() : folder;
}

// Find the file by its tape name in the tape folder, the letter case does not matter
static QString FindTapeFile(const QString& name)
{
    if (name.isEmpty())
        return QString();

    const QFileInfoList files = QDir(GetTapeFolder()).entryInfoList(QDir::Files, QDir::Name);
    const QString candidates[2] = { name + ".bin", name };
    for (const QString& candidate : candidates)
    {
        for (const QFileInfo& file : files)
        {
            if (file.fileName().compare(candidate, Qt::CaseInsensitive) == 0)
                return file.absoluteFilePath();
        }
    }
    return QString();
}

// The filter for a file dialog; the name can have its own extension, as BASIC programs have .COD
static QString GetFileFilter(const QString& name)
{
    // Both cases: the GTK dialog matches case-sensitively
    QString filter = QObject::tr("BK binary images (*.bin *.BIN);;All files (*)");
    QString ext = QFileInfo(name).suffix();
    bool okPlain = !ext.isEmpty() && ext.compare("bin", Qt::CaseInsensitive) != 0;
    for (QChar ch : ext)
        okPlain = okPlain && ch.isLetterOrNumber();
    if (okPlain)
        filter = QString("*.%1 (*.%2 *.%1);;").arg(ext.toUpper(), ext.toLower()) + filter;
    return filter;
}

static QString AskTapeFile(const QString& name)
{
    if (Alert_IsCollecting())
    {
        AlertWarning(QObject::tr("The program loads %1 from the tape, there is no such file in %2")
                .arg(name.isEmpty() ? QObject::tr("any file") : name, GetTapeFolder()));
        return QString();
    }
    QString title = name.isEmpty() ? QObject::tr("Load from Tape") : QObject::tr("Load from Tape: %1").arg(name);
    return QFileDialog::getOpenFileName(Global_getMainWindow(), title, GetTapeFolder(), GetFileFilter(name));
}

static QString AskTapeFileToSave(const QString& name)
{
    if (Alert_IsCollecting())
    {
        AlertWarning(QObject::tr("The program saves %1 to the tape: not saved, the user has to choose the file").arg(name));
        return QString();
    }
    QString filename = name.isEmpty() ? QString("TAPE") : name;
    for (QChar& ch : filename)
    {
        if (QString("/\\:*?\"<>|").contains(ch))
            ch = '_';
    }
    if (!filename.contains('.'))
        filename += ".BIN";
    return QFileDialog::getSaveFileName(Global_getMainWindow(), QObject::tr("Save to Tape: %1").arg(name),
            QDir(GetTapeFolder()).filePath(filename), GetFileFilter(name));
}

//////////////////////////////////////////////////////////////////////

struct TapeFile
{
    quint16 address;
    QByteArray name;   // TAPE_NAME_LENGTH bytes
    QByteArray data;
    quint16 length;    // As the file header says; the data are shorter if the file is damaged
};

// Find or ask for the file to load; empty if the user has cancelled
static QString GetPathToLoad(const QByteArray& tapename)
{
    const int piece = GetPieceNumber(tapename);
    if (m_FakeTapeLoading.has(tapename, piece))
    {
        QString path = GetPiecePath(m_FakeTapeLoading.path, piece);
        if (piece == PIECE_LAST)
            m_FakeTapeLoading.stop();
        if (QFile::exists(path))
            return path;
    }
    m_FakeTapeLoading.stop();

    const QString name = DecodeTapeName(piece == PIECE_NONE ? tapename : tapename.left(PIECE_NAME_LENGTH));
    QString path = FindTapeFile(name.isEmpty() ? name : GetPiecePath(name, piece));
    if (path.isEmpty())
    {
        path = AskTapeFile(name);
        if (path.isEmpty())
            return path;
        Settings_SetTapeFolder(QFileInfo(path).absolutePath());
        // Any piece of the text can be selected, or its name without a number
        QString textpath = path;
        SplitPiecePath(textpath);
        if (piece >= 0 && QFile::exists(GetPiecePath(textpath, piece)))
            path = GetPiecePath(textpath, piece);
    }

    QString textpath = path;
    if (SplitPiecePath(textpath) >= 0)
        m_FakeTapeLoading.start(name.isEmpty() ? EncodeTapeName(QFileInfo(path).fileName()) : tapename, textpath);
    return path;
}

// Get the file for the tape name; false if the user has cancelled
static bool LoadTapeFile(const QByteArray& tapename, TapeFile& tape)
{
    QString path = GetPathToLoad(tapename);
    if (path.isEmpty())
        return false;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        AlertWarning(QObject::tr("Failed to open file."));
        return false;
    }
    QByteArray header = file.read(4);
    if (header.length() != 4)
    {
        AlertWarning(QObject::tr("Failed to read file."));
        return false;
    }
    tape.address = quint16(quint8(header[0]) | (quint8(header[1]) << 8));
    tape.length = quint16(quint8(header[2]) | (quint8(header[3]) << 8));
    tape.data = file.read(tape.length);
    tape.name = DecodeTapeName(tapename).isEmpty() ? EncodeTapeName(QFileInfo(path).fileName()) : tapename;
    return true;
}

// Save the file; false if the user has cancelled or the file is not written
static bool SaveTapeFile(const QByteArray& tapename, quint16 address, const QByteArray& data)
{
    const int piece = GetPieceNumber(tapename);
    QString path;
    if (m_FakeTapeSaving.has(tapename, piece))
        path = m_FakeTapeSaving.path;
    else
    {
        m_FakeTapeSaving.stop();
        path = AskTapeFileToSave(DecodeTapeName(piece == PIECE_NONE ? tapename : tapename.left(PIECE_NAME_LENGTH)));
        if (path.isEmpty())
            return false;
        Settings_SetTapeFolder(QFileInfo(path).absolutePath());
        if (piece >= 0)
            m_FakeTapeSaving.start(tapename, path);
    }
    if (piece == PIECE_LAST)
        m_FakeTapeSaving.stop();
    path = GetPiecePath(path, piece);

    const quint16 length = quint16(data.length());
    QByteArray contents;
    contents.append(char(address & 0xff)).append(char(address >> 8));
    contents.append(char(length & 0xff)).append(char(length >> 8));
    contents.append(data);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.length() || !file.flush())
    {
        m_FakeTapeSaving.stop();
        AlertWarning(QObject::tr("Failed to write file."));
        return false;
    }
    return true;
}

// The sum of the bytes with the carry added back, as the tape driver counts it
static quint16 TapeChecksum(const QByteArray& data)
{
    quint32 sum = 0;
    for (int i = 0; i < data.length(); i++)
    {
        sum += quint8(data[i]);
        if (sum > 0xffff)
            sum -= 0xffff;
    }
    return quint16(sum);
}

//////////////////////////////////////////////////////////////////////
// BK-0010: EMT 36 handler at 116076 in the monitor ROM

// Cells: 264 address, 266 length, 301 answer, 302 fake read flag, 306 parameter block address, 310 stack pointer, 312 checksum
static void FakeTape_Read10()
{
    CProcessor* pCPU = g_pBoard->GetCPU();
    const quint16 block = PeekWord(0306);

    QByteArray tapename;
    TapeFile tape;
    if (!ReadMemory(block + 6, TAPE_NAME_LENGTH, tapename) || !LoadTapeFile(tapename, tape))
    {
        pCPU->SetPC(0116214);  // As with the СТОП key: the answer 4
        return;
    }

    // The header read from the tape
    g_pBoard->SetWord(block + 026, tape.address);
    g_pBoard->SetWord(block + 030, tape.length);
    WriteMemory(block + 032, tape.name);
    quint16 address = PeekWord(block + 2);
    if (address == 0)
        address = tape.address;
    g_pBoard->SetWord(0264, address);
    g_pBoard->SetWord(0266, tape.length);

    // The data. The driver is three calls deep when it reads them; a file loaded over the stack replaces
    // the return addresses, and so starts itself.
    const quint16 stack = pCPU->GetSP() - 2;
    if (PeekWord(0302) == 0)
    {
        g_pBoard->SetWord(0312, TapeChecksum(tape.data));
        g_pBoard->SetWord(stack + 2, 0116704);
        g_pBoard->SetWord(stack, 0117204);
        if (!WriteMemory(address, tape.data))
        {
            pCPU->SetPC(0116214);
            return;
        }
        quint16 pc = PeekWord(stack);
        pCPU->SetSP(stack + 2);
        if (pc != 0117204)
        {
            pCPU->SetPC(pc);
            return;
        }
        pc = PeekWord(stack + 2);
        pCPU->SetSP(stack + 4);
        if (pc != 0116704)
        {
            pCPU->SetPC(pc);
            return;
        }
    }
    else
        pCPU->SetSP(stack + 4);

    if (tape.length == 0 || tape.data.length() != tape.length)
        g_pBoard->SetByte(0301, TAPE_CHECKSUM);
    pCPU->SetPC(0116704);  // Turn the motor off and return
}

static void FakeTape_Write10()
{
    CProcessor* pCPU = g_pBoard->GetCPU();
    const quint16 block = PeekWord(0306);
    const quint16 address = PeekWord(block + 2);

    QByteArray tapename, data;
    if (!ReadMemory(block + 6, TAPE_NAME_LENGTH, tapename) ||
        !ReadMemory(address, PeekWord(block + 4), data) ||
        !SaveTapeFile(tapename, address, data))
    {
        pCPU->SetPC(0116214);
        return;
    }

    pCPU->SetSP(PeekWord(0310));
    pCPU->SetPC(0116226);  // Turn the motor off and return the answer, it is zero
}

//////////////////////////////////////////////////////////////////////
// BK-0011M: .BMB10 handler at 154614 in the BOS ROM

// The driver has a copy of the parameter block in its own memory page, which is on while it waits:
// 042602 command, 042604 address, 042606 length, 042610 name, 042632 address, length and name from the tape;
// 042657 answer, 042661 read the header only, 042662 fake read, 042664 stack pointer, 042666 memory mapping for the data
static const quint16 DRIVER_MAPPING_11 = 054002;

static void FakeTape_Finish11(int answer, quint16 pc)
{
    g_pBoard->SetByte(042657, quint8(answer));
    g_pBoard->GetCPU()->SetSP(PeekWord(042664));
    g_pBoard->GetCPU()->SetPC(pc);
}

static void FakeTape_Read11()
{
    QByteArray tapename;
    TapeFile tape;
    if (!ReadMemory(042610, TAPE_NAME_LENGTH, tapename) || !LoadTapeFile(tapename, tape))
    {
        FakeTape_Finish11(TAPE_STOP, 0155022);
        return;
    }

    g_pBoard->SetWord(042632, tape.address);
    g_pBoard->SetWord(042634, tape.length);
    WriteMemory(042636, tape.name);

    if (PeekWord(042660) & 0177400)  // Read the header only
    {
        FakeTape_Finish11(TAPE_OK, 0155652);  // Sets its own answer
        return;
    }

    int answer = TAPE_OK;
    if (PeekWord(042662) == 0)
    {
        quint16 address = PeekWord(042604);
        if (address == 0)
            address = tape.address;

        g_pBoard->SetWord(0177716, PeekWord(042666));
        bool okWritten = WriteMemory(address, tape.data);
        g_pBoard->SetWord(0177716, DRIVER_MAPPING_11);
        if (!okWritten)
            answer = TAPE_BADADDRESS;
    }
    if (answer == TAPE_OK && (tape.length == 0 || tape.data.length() != tape.length))
        answer = TAPE_CHECKSUM;
    FakeTape_Finish11(answer, 0155642);  // Turn the motor off and return
}

static void FakeTape_Write11()
{
    const quint16 address = PeekWord(042604);
    const quint16 length = PeekWord(042606);

    QByteArray tapename, data;
    ReadMemory(042610, TAPE_NAME_LENGTH, tapename);

    g_pBoard->SetWord(0177716, PeekWord(042666));
    bool okRead = ReadMemory(address, length, data);
    g_pBoard->SetWord(0177716, DRIVER_MAPPING_11);

    if (!okRead)
        FakeTape_Finish11(TAPE_BADADDRESS, 0155022);
    else if (!SaveTapeFile(tapename, address, data))
        FakeTape_Finish11(TAPE_STOP, 0155022);
    else
        FakeTape_Finish11(TAPE_OK, 0155642);
}

//////////////////////////////////////////////////////////////////////

typedef void (*FAKETAPEHANDLER)();

// Is the CPU in the pilot tone loop of a tape driver? Look at the code too: the memory at this address
// can be another ROM page, or RAM with another program, or with a copy of the BK-0010 monitor.
static FAKETAPEHANDLER FindTapeHandler()
{
    const quint16 pc = g_pBoard->GetCPU()->GetPC();
    const quint16 sp = g_pBoard->GetCPU()->GetSP();

    if (pc >= 0116712 && pc <= 0116750 &&  // BK-0010, reading
        PeekWord(0116712) == 0012702 && PeekWord(0116722) == 0030513 && PeekWord(sp) == 0116666)
        return FakeTape_Read10;
    if (pc >= 0116404 && pc <= 0116430 &&  // BK-0010, writing
        PeekWord(0116404) == 0012713 && PeekWord(0116406) == 0000160 && PeekWord(sp) == 0116314)
        return FakeTape_Write10;

    if (pc >= 0155666 && pc <= 0155724 &&  // BK-0011M, reading
        PeekWord(0155666) == 0012702 && PeekWord(0155676) == 0030513 && PeekWord(sp) == 0155622)
        return FakeTape_Read11;
    if (pc >= 0155316 && pc <= 0155342 &&  // BK-0011M, writing
        PeekWord(0155316) == 0012713 && PeekWord(0155320) == 0000140 && PeekWord(sp) == 0155216)
        return FakeTape_Write11;

    return nullptr;
}

void FakeTape_Process()
{
    if (m_okFakeTapeBusy)
        return;

    FAKETAPEHANDLER handler = FindTapeHandler();
    if (handler == nullptr || Global_getMainWindow()->isWavTapeInUse())
    {
        m_nFakeTapeKeyWait = 0;
        return;
    }

    // The ВВОД key that has started the command is probably still down, and a file dialog would take
    // its auto-repeat for the answer. Wait for the release, but not forever: it can be lost.
    bool okKeyPressed = (g_pBoard->GetSelRegister() & 0100) == 0;
    if (okKeyPressed && m_nFakeTapeKeyWait < FRAMERATE * 2)
    {
        m_nFakeTapeKeyWait++;
        return;
    }
    m_nFakeTapeKeyWait = 0;

    m_okFakeTapeBusy = true;
    handler();
    m_okFakeTapeBusy = false;
}
