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

// analysis.cpp  Tools to find out how a program works
//

#include "stdafx.h"
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>
#include "analysis.h"

const int RAM_SIZE = 128 * 1024;
const int ROM_SIZE = 64 * 1024;


//////////////////////////////////////////////////////////////////////

static bool IsBK11()
{
    return (g_pBoard->GetConfiguration() & BK_COPT_BK0011) != 0;
}

// Index of the byte: RAM first, ROM after it; -1 if there is no memory
static int GetMemoryIndex(const MemoryPlace& place)
{
    if (place.page != BREAKPOINT_ANYPAGE)
        return (place.page << 14) + (place.address & 037777);

    int addrtype;
    const int offset = (int)g_pBoard->GetMemoryOffset(place.address, &addrtype);
    switch (addrtype & ADDRTYPE_MASK)
    {
    case ADDRTYPE_RAM: return offset;
    case ADDRTYPE_ROM: return RAM_SIZE + offset;
    default:           return -1;
    }
}
static int GetMemoryByte(int index)
{
    return index < RAM_SIZE
            ? g_pBoard->GetRAMByte((uint8_t)(index >> 14), (uint16_t)(index & 037777))
            : g_pBoard->GetROMByte((uint16_t)(index - RAM_SIZE));
}

QString Analysis_PlaceToString(const MemoryPlace& place)
{
    int page = place.page;
    if (page == BREAKPOINT_ANYPAGE && IsBK11() && place.address >= 0040000 && place.address < 0140000)
    {
        int addrtype;
        g_pBoard->GetMemoryOffset(place.address, &addrtype);
        if ((addrtype & ADDRTYPE_MASK) == ADDRTYPE_RAM)
            page = addrtype & ADDRTYPE_RAMMASK;
    }
    const QString address = QString("%1").arg(place.address, 6, 8, QLatin1Char('0'));
    return page == BREAKPOINT_ANYPAGE ? address : QString("%1:%2").arg(page).arg(address);
}

// The ranges to look at: for the whole memory also the RAM pages which are not mapped now
static QVector<MemoryRange> GetRanges(const MemoryRange& range)
{
    QVector<MemoryRange> ranges;
    ranges.append(range);
    if (!IsBK11() || range.page != BREAKPOINT_ANYPAGE || range.address != 0 || range.endAddress != 0177777)
        return ranges;

    bool okMapped[8] = { true };  // Page 0 is always at address 0
    for (int address = 0040000; address < 0140000; address += 0040000)
    {
        int addrtype;
        g_pBoard->GetMemoryOffset((quint16)address, &addrtype);
        if ((addrtype & ADDRTYPE_MASK) == ADDRTYPE_RAM)
            okMapped[addrtype & ADDRTYPE_RAMMASK] = true;
    }
    for (int page = 0; page < 8; page++)
    {
        if (!okMapped[page])
            ranges.append({ page, 0040000, 0077777 });
    }
    return ranges;
}


//////////////////////////////////////////////////////////////////////
// Search

QVector<MemoryPlace> Analysis_Search(const QVector<int>& bytes, bool okWords, const MemoryRange& range)
{
    QVector<MemoryPlace> result;
    if (bytes.isEmpty())
        return result;

    for (const MemoryRange& item : GetRanges(range))
    {
        // Values of the whole range, -2 = no memory
        QVector<int> memory(item.endAddress - item.address + 1);
        for (int i = 0; i < memory.size(); i++)
        {
            const int index = GetMemoryIndex({ item.page, (quint16)(item.address + i) });
            memory[i] = index < 0 ? -2 : GetMemoryByte(index);
        }
        for (int i = (okWords ? item.address & 1 : 0); i + bytes.size() <= memory.size(); i += (okWords ? 2 : 1))
        {
            int k = 0;
            while (k < bytes.size() && (bytes[k] == memory[i + k] || (bytes[k] == SEARCH_ANY && memory[i + k] >= 0))) k++;
            if (k == bytes.size())
                result.append({ item.page, (quint16)(item.address + i) });
        }
    }
    return result;
}


//////////////////////////////////////////////////////////////////////
// Comparison

static QVector<quint8> m_Snapshot;       // Empty if there is no snapshot
static QVector<bool> m_SnapshotWanted;   // Bytes of RAM to look at

void Analysis_TakeSnapshot()
{
    m_Snapshot.resize(RAM_SIZE);
    for (int i = 0; i < RAM_SIZE; i++)
        m_Snapshot[i] = (quint8)GetMemoryByte(i);
    m_SnapshotWanted.fill(true, RAM_SIZE);
}
bool Analysis_HasSnapshot()
{
    return !m_Snapshot.isEmpty();
}

QVector<MemoryChange> Analysis_Compare(bool okBytes, const MemoryRange& range, const BreakCondition& condition, bool okNarrow)
{
    QVector<MemoryChange> result;
    if (m_Snapshot.isEmpty())
        return result;

    QVector<bool> wanted(okNarrow ? RAM_SIZE : 0, false);
    const int step = okBytes ? 1 : 2;
    for (const MemoryRange& item : GetRanges(range))
    {
        for (int address = okBytes ? item.address : (item.address + 1) & ~1; address + step - 1 <= item.endAddress; address += step)
        {
            const MemoryPlace place = { item.page, (quint16)address };
            const int index = GetMemoryIndex(place);
            if (index < 0 || index >= RAM_SIZE || !m_SnapshotWanted[index] || !m_SnapshotWanted[index + step - 1])
                continue;
            quint16 value = (quint16)GetMemoryByte(index), oldValue = m_Snapshot[index];
            if (!okBytes)
            {
                value = (quint16)(value | (GetMemoryByte(index + 1) << 8));
                oldValue = (quint16)(oldValue | (m_Snapshot[index + 1] << 8));
            }
            if (condition.isEmpty() ? value == oldValue
                : !condition.check(g_pBoard, g_pBoard->GetCPU(), { value, oldValue, place.address }))
                continue;
            result.append({ place, oldValue, value });
            for (int i = 0; okNarrow && i < step; i++)
                wanted[index + i] = true;
        }
    }

    if (okNarrow)
    {
        Analysis_TakeSnapshot();
        m_SnapshotWanted = wanted;
    }
    return result;
}


//////////////////////////////////////////////////////////////////////
// Coverage

const quint8 COVERAGE_START = 16;  // The first word of an instruction

static bool m_okCoverage = false;
static QVector<quint8> m_Coverage;  // CoverageType and COVERAGE_START for each byte, empty if it was never started

void Analysis_StartCoverage()
{
    m_Coverage.fill(0, RAM_SIZE + ROM_SIZE);
    m_okCoverage = true;
}
void Analysis_StopCoverage()
{
    m_okCoverage = false;
}
bool Analysis_IsCoverageOn()
{
    return m_okCoverage;
}
bool Analysis_HasCoverage()
{
    return !m_Coverage.isEmpty();
}

void Analysis_CoverInstruction(quint16 address)
{
    if (!m_okCoverage)
        return;
    address &= ~1;
    const int index = GetMemoryIndex({ BREAKPOINT_ANYPAGE, address });
    if (index < 0 || (m_Coverage[index] & COVERAGE_START) != 0)
        return;
    m_Coverage[index] |= COVERAGE_START;

    quint16 memory[3];
    int addrtype;
    for (int i = 0; i < 3; i++)
        memory[i] = g_pBoard->GetWordView((quint16)(address + i * 2), true, &addrtype);
    char strInstr[8];
    char strArgs[32];
    const int length = DisassembleInstruction(memory, address, strInstr, strArgs) * 2;
    for (int i = 0; i < length; i++)
    {
        const int byteIndex = GetMemoryIndex({ BREAKPOINT_ANYPAGE, (quint16)(address + i) });
        if (byteIndex >= 0 && (m_Coverage[byteIndex] & COVERAGE_EXEC) == 0)
            m_Coverage[byteIndex] |= COVERAGE_EXEC | COVERAGE_NEW;
    }
}
void Analysis_CoverAccess(const MemoryAccess& access)
{
    if (!m_okCoverage || access.okError)
        return;
    // The write can change the memory mapping only if it is to a port
    for (int i = 0; i < (access.okByte ? 1 : 2); i++)
    {
        const int index = GetMemoryIndex({ BREAKPOINT_ANYPAGE, (quint16)(access.address + i) });
        if (index >= 0)
            m_Coverage[index] |= access.okWrite ? COVERAGE_WRITE : COVERAGE_READ;
    }
}

QVector<MemoryRange> Analysis_GetCoverage(CoverageType type, const MemoryRange& range)
{
    QVector<MemoryRange> result;
    if (m_Coverage.isEmpty())
        return result;

    for (const MemoryRange& item : GetRanges(range))
    {
        bool okOpen = false;
        for (int address = item.address; address <= item.endAddress; address++)
        {
            const int index = GetMemoryIndex({ item.page, (quint16)address });
            const bool okCovered = index >= 0 && (m_Coverage[index] & type) != 0;
            if (IsBK11() && (address & 037777) == 0)
                okOpen = false;  // Another page
            if (okCovered && okOpen)
                result.last().endAddress = (quint16)address;
            else if (okCovered)
                result.append({ item.page, (quint16)address, (quint16)address });
            okOpen = okCovered;
        }
    }
    return result;
}
void Analysis_ForgetNewCoverage()
{
    for (quint8& flags : m_Coverage)
        flags &= ~COVERAGE_NEW;
}


//////////////////////////////////////////////////////////////////////
// Labels

static QMap<quint32, MemoryLabel> m_Labels;  // The key is for the order: the address, then the page

static quint32 GetLabelKey(const MemoryPlace& place)
{
    return ((quint32)place.address << 4) | (quint32)(place.page + 1);
}

bool Labels_IsValidName(const QString& name)
{
    static const QRegularExpression regex("^[\\p{L}_$][\\p{L}\\d_$]*$");
    return name.length() <= 31 && regex.match(name).hasMatch();
}
void Labels_Set(const MemoryPlace& place, const QString& name)
{
    MemoryPlace old;
    if (Labels_FindByName(name, &old))
        Labels_Remove(old);
    m_Labels.insert(GetLabelKey(place), { place, name });
}
bool Labels_Remove(const MemoryPlace& place)
{
    return m_Labels.remove(GetLabelKey(place)) > 0;
}
void Labels_Clear()
{
    m_Labels.clear();
}
QVector<MemoryLabel> Labels_GetAll()
{
    QVector<MemoryLabel> result;
    for (const MemoryLabel& label : m_Labels)
        result.append(label);
    return result;
}
QString Labels_Find(quint16 address)
{
    if (m_Labels.isEmpty())
        return QString();
    int addrtype;
    g_pBoard->GetMemoryOffset(address, &addrtype);
    if (IsBK11() && (addrtype & ADDRTYPE_MASK) == ADDRTYPE_RAM)
    {
        auto it = m_Labels.constFind(GetLabelKey({ addrtype & ADDRTYPE_RAMMASK, address }));
        if (it != m_Labels.constEnd())
            return it->name;
    }
    auto it = m_Labels.constFind(GetLabelKey({ BREAKPOINT_ANYPAGE, address }));
    return it != m_Labels.constEnd() ? it->name : QString();
}
bool Labels_FindByName(const QString& name, MemoryPlace* pPlace)
{
    for (const MemoryLabel& label : m_Labels)
    {
        if (label.name == name)
        {
            *pPlace = label.place;
            return true;
        }
    }
    return false;
}
QString Labels_FindInText(const QString& text)
{
    QStringList names;
    if (!m_Labels.isEmpty())
    {
        static const QRegularExpression regex("(?<!\\d)[0-7]{6}(?!\\d)");
        QRegularExpressionMatchIterator it = regex.globalMatch(text);
        while (it.hasNext())
        {
            const QString name = Labels_Find((quint16)it.next().captured(0).toUInt(nullptr, 8));
            if (!name.isEmpty())
                names.append(name);
        }
    }
    return names.join(", ");
}

bool Labels_Save(const QString& fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    QTextStream stream(&file);
    stream.setCodec("UTF-8");
    for (const MemoryLabel& label : m_Labels)
    {
        if (label.place.page != BREAKPOINT_ANYPAGE)
            stream << label.place.page << ":";
        stream << QString("%1 %2\n").arg(label.place.address, 6, 8, QLatin1Char('0')).arg(label.name);
    }
    stream.flush();
    return stream.status() == QTextStream::Ok && file.error() == QFile::NoError;
}
int Labels_Load(const QString& fileName, int* pWrongLines)
{
    *pWrongLines = 0;
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return -1;
    static const QRegularExpression regexAddress("^(?:([0-7]):)?([0-7]{1,6})\\s+(\\S+)$");
    static const QRegularExpression regexName("^(\\S+?)\\s*=\\s*(?:([0-7]):)?([0-7]{1,6})$");
    QTextStream stream(&file);
    stream.setCodec("UTF-8");
    int count = 0;
    while (!stream.atEnd())
    {
        const QString line = stream.readLine().section(';', 0, 0).trimmed();
        if (line.isEmpty())
            continue;
        QString page, address, name;
        QRegularExpressionMatch match = regexAddress.match(line);
        if (match.hasMatch())
        {
            page = match.captured(1);  address = match.captured(2);  name = match.captured(3);
        }
        else
        {
            match = regexName.match(line);
            name = match.captured(1);  page = match.captured(2);  address = match.captured(3);
        }
        const uint value = address.toUInt(nullptr, 8);
        if (!match.hasMatch() || value > 0177777 || !Labels_IsValidName(name) ||
            (!page.isEmpty() && (value < 0040000 || value >= 0140000)))
        {
            (*pWrongLines)++;
            continue;
        }
        Labels_Set({ page.isEmpty() ? BREAKPOINT_ANYPAGE : page.toInt(), (quint16)value }, name);
        count++;
    }
    return count;
}
