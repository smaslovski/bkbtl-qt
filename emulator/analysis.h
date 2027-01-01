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

// analysis.h  Tools to find out how a program works: memory search and comparison, code coverage, labels
//

#ifndef ANALYSIS_H
#define ANALYSIS_H

#include <QMap>
#include <QString>
#include <QVector>
#include "Emulator.h"

// Place in the memory. The page is BREAKPOINT_ANYPAGE for the current memory mapping, or a RAM page of BK-0011M;
// then the address is 040000..137777, each of the two 16K windows shows the same page
struct MemoryPlace
{
    int page;
    quint16 address;
};
QString Analysis_PlaceToString(const MemoryPlace& place);  // Like 001000, 5:040000; the page is shown if there is one

struct MemoryRange
{
    int page;
    quint16 address, endAddress;  // Both are included
};
// The whole memory: all the mapped one, and all the other RAM pages
const MemoryRange MEMORYRANGE_ALL = { BREAKPOINT_ANYPAGE, 0, 0177777 };


//////////////////////////////////////////////////////////////////////
// Search

const int SEARCH_ANY = -1;  // Any byte fits here
// Find the bytes; okWords - at the even addresses only
QVector<MemoryPlace> Analysis_Search(const QVector<int>& bytes, bool okWords, const MemoryRange& range);


//////////////////////////////////////////////////////////////////////
// Comparison of RAM with its snapshot

struct MemoryChange
{
    MemoryPlace place;
    quint16 oldValue, value;
};
void Analysis_TakeSnapshot();
bool Analysis_HasSnapshot();
// Words or bytes for which the condition is true: val is the value now, old is in the snapshot, addr is the address.
// Without the condition: all the changed ones.
// okNarrow - remember the result and take a new snapshot; the next calls look only there, until Analysis_TakeSnapshot()
QVector<MemoryChange> Analysis_Compare(bool okBytes, const MemoryRange& range, const BreakCondition& condition, bool okNarrow);


//////////////////////////////////////////////////////////////////////
// Coverage: what the program has executed, read and written since the start of the recording

enum CoverageType
{
    COVERAGE_EXEC  = 1,
    COVERAGE_READ  = 2,
    COVERAGE_WRITE = 4,
    COVERAGE_NEW   = 8,  // Executed, but not seen by Analysis_ForgetNewCoverage() yet
};
void Analysis_StartCoverage();  // Also clears the old data
void Analysis_StopCoverage();   // The data are kept
bool Analysis_IsCoverageOn();
bool Analysis_HasCoverage();
QVector<MemoryRange> Analysis_GetCoverage(CoverageType type, const MemoryRange& range);
void Analysis_ForgetNewCoverage();
// Called by the emulator
void Analysis_CoverInstruction(quint16 address);
void Analysis_CoverAccess(const MemoryAccess& access);


//////////////////////////////////////////////////////////////////////
// Labels: names of the addresses

struct MemoryLabel
{
    MemoryPlace place;
    QString name;
};
bool Labels_IsValidName(const QString& name);
void Labels_Set(const MemoryPlace& place, const QString& name);  // One name for a place, one place for a name
bool Labels_Remove(const MemoryPlace& place);
void Labels_Clear();
QVector<MemoryLabel> Labels_GetAll();       // In the order of addresses
QString Labels_Find(quint16 address);       // For the current memory mapping; empty if none
bool Labels_FindByName(const QString& name, MemoryPlace* pPlace);
QString Labels_FindInText(const QString& text);  // Labels of the addresses in the disassembled arguments, for a comment
// Text file, a label in a line: 001000 NAME, or NAME = 001000; a comment begins with ;
bool Labels_Save(const QString& fileName);
int Labels_Load(const QString& fileName, int* pWrongLines);  // Adds to the list; returns the number of labels, -1 if failed to read

#endif // ANALYSIS_H
