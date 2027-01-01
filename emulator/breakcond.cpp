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

// breakcond.cpp  Conditions of the breakpoints
//

#include "stdafx.h"
#include <QCoreApplication>
#include "breakcond.h"

const int CONDITION_MAXITEMS = 64;  // Also the size of the stack
const int CONDITION_MAXDEPTH = 32;  // Nested parentheses and unary operations

enum ConditionOperation
{
    // Put a value
    OP_NUMBER, OP_REG, OP_PSW, OP_FLAG, OP_VAL, OP_OLD, OP_ADDR,
    // Replace the last value
    OP_NOT, OP_NEG, OP_WORD, OP_BYTE,
    // Replace the last two values
    OP_OR, OP_AND, OP_EQ, OP_NE, OP_LT, OP_GT, OP_LE, OP_GE, OP_BITAND, OP_ADD, OP_SUB,
};

static const struct
{
    const char* name;
    int op;
    uint16_t value;
    int names;  // Only if this one of BreakConditionNames is allowed; 0 = always
}
CONDITION_NAMES[] =
{
    { "r0", OP_REG, 0, 0 }, { "r1", OP_REG, 1, 0 }, { "r2", OP_REG, 2, 0 }, { "r3", OP_REG, 3, 0 },
    { "r4", OP_REG, 4, 0 }, { "r5", OP_REG, 5, 0 }, { "r6", OP_REG, 6, 0 }, { "r7", OP_REG, 7, 0 },
    { "sp", OP_REG, 6, 0 }, { "pc", OP_REG, 7, 0 }, { "ps", OP_PSW, 0, 0 }, { "psw", OP_PSW, 0, 0 },
    { "n", OP_FLAG, PSW_N, 0 }, { "z", OP_FLAG, PSW_Z, 0 }, { "v", OP_FLAG, PSW_V, 0 }, { "c", OP_FLAG, PSW_C, 0 },
    { "val", OP_VAL, 0, CONDITION_VAL }, { "old", OP_OLD, 0, CONDITION_OLD }, { "addr", OP_ADDR, 0, CONDITION_ADDR },
};


//////////////////////////////////////////////////////////////////////
// Parser

class BreakConditionParser
{
public:
    BreakConditionParser(const QString& text, int names, QVector<BreakCondition::Item>& items)
        : m_text(text), m_pos(0), m_names(names), m_depth(0), m_items(items)
    {
        next();
    }

    bool parse()
    {
        if (!parseOr())
            return false;
        return m_token.isEmpty() || fail();
    }
    const QString& error() const { return m_error; }

private:
    QString m_text;
    int     m_pos;
    int     m_names;
    int     m_depth;
    QString m_token;  // The current one, empty at the end
    QString m_error;
    QVector<BreakCondition::Item>& m_items;

    static bool isWordChar(QChar ch) { return ch.isLetterOrNumber() || ch == '_'; }

    void next()
    {
        while (m_pos < m_text.length() && m_text[m_pos].isSpace()) m_pos++;
        const int start = m_pos;
        if (m_pos < m_text.length())
        {
            if (isWordChar(m_text[m_pos]))
                while (m_pos < m_text.length() && isWordChar(m_text[m_pos])) m_pos++;
            else
            {
                static const char* const DOUBLES[] = { "==", "<>", "!=", "<=", ">=", "&&", "||" };
                m_pos++;
                for (const char* name : DOUBLES)
                    if (m_text.mid(start, 2) == name) m_pos = start + 2;
            }
        }
        m_token = m_text.mid(start, m_pos - start).toLower();
        if (m_token == "b" && m_pos < m_text.length() && m_text[m_pos] == '@')
        {
            m_pos++;
            m_token = "b@";
        }
    }

    bool fail()
    {
        if (m_error.isEmpty())
            m_error = m_token.isEmpty()
                    ? QCoreApplication::translate("Emulator", "The condition is not complete.")
                    : QCoreApplication::translate("Emulator", "Wrong condition at: %1").arg(m_token);
        return false;
    }
    bool add(int op, uint16_t value = 0)
    {
        if (m_items.size() >= CONDITION_MAXITEMS)
        {
            m_error = QCoreApplication::translate("Emulator", "The condition is too long.");
            return false;
        }
        m_items.append({ op, value });
        return true;
    }

    bool parseOr()
    {
        if (!parseAnd()) return false;
        while (m_token == "or" || m_token == "||")
        {
            next();
            if (!parseAnd() || !add(OP_OR)) return false;
        }
        return true;
    }
    bool parseAnd()
    {
        if (!parseNot()) return false;
        while (m_token == "and" || m_token == "&&")
        {
            next();
            if (!parseNot() || !add(OP_AND)) return false;
        }
        return true;
    }
    bool parseNot()
    {
        int count = 0;
        for (; m_token == "not" || m_token == "!"; next()) count++;
        if (!parseComparison()) return false;
        for (; count > 0; count--)
            if (!add(OP_NOT)) return false;
        return true;
    }
    bool parseComparison()
    {
        static const struct { const char* name; int op; } OPS[] =
        {
            { "=", OP_EQ }, { "==", OP_EQ }, { "<>", OP_NE }, { "!=", OP_NE },
            { "<", OP_LT }, { ">", OP_GT }, { "<=", OP_LE }, { ">=", OP_GE },
        };
        if (!parseBits()) return false;
        for (const auto& item : OPS)
        {
            if (m_token == item.name)
            {
                next();
                return parseBits() && add(item.op);
            }
        }
        return true;
    }
    bool parseBits()
    {
        if (!parseSum()) return false;
        while (m_token == "&")
        {
            next();
            if (!parseSum() || !add(OP_BITAND)) return false;
        }
        return true;
    }
    bool parseSum()
    {
        if (!parseUnary()) return false;
        while (m_token == "+" || m_token == "-")
        {
            const int op = (m_token == "+") ? OP_ADD : OP_SUB;
            next();
            if (!parseUnary() || !add(op)) return false;
        }
        return true;
    }
    bool parseUnary()
    {
        if (m_depth >= CONDITION_MAXDEPTH)
        {
            m_error = QCoreApplication::translate("Emulator", "The condition is too long.");
            return false;
        }
        m_depth++;
        bool result;
        const int op = (m_token == "-") ? OP_NEG : (m_token == "@") ? OP_WORD : (m_token == "b@") ? OP_BYTE : -1;
        if (op >= 0)
        {
            next();
            result = parseUnary() && add(op);
        }
        else if (m_token == "(")
        {
            next();
            result = parseOr() && (m_token == ")" || fail());
            if (result) next();
        }
        else
            result = parseOperand();
        m_depth--;
        return result;
    }
    bool parseOperand()
    {
        if (m_token.isEmpty())
            return fail();
        if (m_token[0].isDigit())
        {
            bool ok;
            const uint16_t value = m_token.toUShort(&ok, 8);
            if (!ok)
            {
                m_error = QCoreApplication::translate("Emulator", "Invalid value: %1, octal 0..177777 expected.").arg(m_token);
                return false;
            }
            next();
            return add(OP_NUMBER, value);
        }
        for (const auto& item : CONDITION_NAMES)
        {
            if (m_token != item.name)
                continue;
            if (item.names != 0 && (m_names & item.names) == 0)
            {
                m_error = QCoreApplication::translate("Emulator", "This breakpoint has no value: %1").arg(m_token);
                return false;
            }
            next();
            return add(item.op, item.value);
        }
        return fail();
    }
};

bool BreakCondition::parse(const QString& text, int names, QString* pError)
{
    m_text = text.simplified();
    m_items.clear();
    BreakConditionParser parser(m_text, names, m_items);
    if (parser.parse())
        return true;
    *pError = parser.error();
    m_items.clear();
    return false;
}


//////////////////////////////////////////////////////////////////////

static uint16_t ReadConditionWord(const CMotherboard* pBoard, uint16_t address)
{
    int addrtype;
    const uint16_t word = pBoard->GetWordView(address & ~1, false, &addrtype);
    return (addrtype & ADDRTYPE_MASK) == ADDRTYPE_IO ? pBoard->GetPortView(address & ~1) : word;
}

bool BreakCondition::check(const CMotherboard* pBoard, const CProcessor* pProc, const BreakConditionValues& values) const
{
    if (m_items.isEmpty())
        return true;

    uint16_t stack[CONDITION_MAXITEMS];
    int count = 0;
    for (const Item& item : m_items)
    {
        if (item.op < OP_NOT)
        {
            uint16_t value = item.value;
            switch (item.op)
            {
            case OP_REG:  value = pProc->GetReg(item.value); break;
            case OP_PSW:  value = pProc->GetPSW(); break;
            case OP_FLAG: value = (pProc->GetPSW() & item.value) != 0; break;
            case OP_VAL:  value = values.val; break;
            case OP_OLD:  value = values.old; break;
            case OP_ADDR: value = values.addr; break;
            default: break;
            }
            stack[count++] = value;
            continue;
        }
        if (item.op < OP_OR)
        {
            uint16_t& value = stack[count - 1];
            switch (item.op)
            {
            case OP_NOT:  value = (value == 0); break;
            case OP_NEG:  value = (uint16_t)(0 - value); break;
            case OP_WORD: value = ReadConditionWord(pBoard, value); break;
            case OP_BYTE: value = (ReadConditionWord(pBoard, value) >> ((value & 1) ? 8 : 0)) & 0377; break;
            default: break;
            }
            continue;
        }
        const uint16_t b = stack[--count];
        uint16_t& a = stack[count - 1];
        switch (item.op)
        {
        case OP_OR:     a = (a != 0 || b != 0); break;
        case OP_AND:    a = (a != 0 && b != 0); break;
        case OP_EQ:     a = (a == b); break;
        case OP_NE:     a = (a != b); break;
        case OP_LT:     a = (a < b); break;
        case OP_GT:     a = (a > b); break;
        case OP_LE:     a = (a <= b); break;
        case OP_GE:     a = (a >= b); break;
        case OP_BITAND: a = a & b; break;
        case OP_ADD:    a = (uint16_t)(a + b); break;
        case OP_SUB:    a = (uint16_t)(a - b); break;
        default: break;
        }
    }
    return stack[0] != 0;
}
