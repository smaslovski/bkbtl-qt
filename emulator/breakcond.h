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

#ifndef BREAKCOND_H
#define BREAKCOND_H

#include <QString>
#include <QVector>
#include "emubase/Emubase.h"

// Names which only some of the breakpoints have
enum BreakConditionNames
{
    CONDITION_VAL  = 1,
    CONDITION_OLD  = 2,
    CONDITION_ADDR = 4,
};

struct BreakConditionValues
{
    uint16_t val, old, addr;
};

// Condition of a breakpoint, like: r0=5 and @(r1+2)<>0
// All the values are unsigned words, the numbers are octal. From the lowest priority to the highest:
//   or ||, and &&, not !, comparison = == <> != < > <= >=, & (bits), + -, unary - @ b@
//   @x is the word of the memory or the port at the address x, b@x is the byte; r0..r7 sp pc ps n z v c; val old addr
class BreakCondition
{
public:
    // names - allowed BreakConditionNames; returns false and the message if the text is wrong
    bool parse(const QString& text, int names, QString* pError);
    bool isEmpty() const { return m_items.isEmpty(); }
    const QString& text() const { return m_text; }
    bool check(const CMotherboard* pBoard, const CProcessor* pProc, const BreakConditionValues& values) const;

private:
    struct Item
    {
        int      op;
        uint16_t value;  // A number, or a register number
    };
    QString m_text;
    QVector<Item> m_items;  // In the order of execution: first the operands, then the operation

    friend class BreakConditionParser;
};

#endif // BREAKCOND_H
