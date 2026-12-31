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


// Asm.cpp
// One-line assembler for 1801VM1 processor, accepts the output of the disassembler
// See defines in header file Emubase.h

#include "stdafx.h"
#include "Defines.h"
#include "Emubase.h"


enum AsmOperands
{
    ASM_NONE,     // No operands
    ASM_REG,      // Register: RTS, FIS
    ASM_NUM6,     // Number 0..77: MARK
    ASM_NUM8,     // Number 0..377: EMT, TRAP
    ASM_DST,      // One operand
    ASM_SRC_DST,  // Two operands
    ASM_REG_DST,  // Register, operand: JSR, XOR
    ASM_SRC_REG,  // Operand, register: MUL, DIV, ASH, ASHC
    ASM_BRANCH,   // Target address
    ASM_SOB,      // Register, target address
    ASM_WORD,     // Any number as is
};

struct AsmInstruction
{
    LPCTSTR name;
    uint16_t code;
    AsmOperands operands;
};

#define ASM_WORD_AND_BYTE(name, code, operands) \
    { _T(name), code, operands }, { _T(name "B"), 0100000 | code, operands }

static const AsmInstruction AsmInstructions[] =
{
    { _T(".WORD"), 0, ASM_WORD },

    { _T("HALT"),   PI_HALT,   ASM_NONE },
    { _T("WAIT"),   PI_WAIT,   ASM_NONE },
    { _T("RTI"),    PI_RTI,    ASM_NONE },
    { _T("BPT"),    PI_BPT,    ASM_NONE },
    { _T("IOT"),    PI_IOT,    ASM_NONE },
    { _T("RESET"),  PI_RESET,  ASM_NONE },
    { _T("RTT"),    PI_RTT,    ASM_NONE },
    { _T("NOP"),    PI_NOP,    ASM_NONE },
    { _T("CLC"),    PI_CLC,    ASM_NONE },
    { _T("CLV"),    PI_CLV,    ASM_NONE },
    { _T("CLVC"),   PI_CLVC,   ASM_NONE },
    { _T("CLZ"),    PI_CLZ,    ASM_NONE },
    { _T("CLZC"),   PI_CLZC,   ASM_NONE },
    { _T("CLZV"),   PI_CLZV,   ASM_NONE },
    { _T("CLZVC"),  PI_CLZVC,  ASM_NONE },
    { _T("CLN"),    PI_CLN,    ASM_NONE },
    { _T("CLNC"),   PI_CLNC,   ASM_NONE },
    { _T("CLNV"),   PI_CLNV,   ASM_NONE },
    { _T("CLNVC"),  PI_CLNVC,  ASM_NONE },
    { _T("CLNZ"),   PI_CLNZ,   ASM_NONE },
    { _T("CLNZC"),  PI_CLNZC,  ASM_NONE },
    { _T("CLNZV"),  PI_CLNZV,  ASM_NONE },
    { _T("CCC"),    PI_CCC,    ASM_NONE },
    { _T("NOP260"), PI_NOP260, ASM_NONE },
    { _T("SEC"),    PI_SEC,    ASM_NONE },
    { _T("SEV"),    PI_SEV,    ASM_NONE },
    { _T("SEVC"),   PI_SEVC,   ASM_NONE },
    { _T("SEZ"),    PI_SEZ,    ASM_NONE },
    { _T("SEZC"),   PI_SEZC,   ASM_NONE },
    { _T("SEZV"),   PI_SEZV,   ASM_NONE },
    { _T("SEZVC"),  PI_SEZVC,  ASM_NONE },
    { _T("SEN"),    PI_SEN,    ASM_NONE },
    { _T("SENC"),   PI_SENC,   ASM_NONE },
    { _T("SENV"),   PI_SENV,   ASM_NONE },
    { _T("SENVC"),  PI_SENVC,  ASM_NONE },
    { _T("SENZ"),   PI_SENZ,   ASM_NONE },
    { _T("SENZC"),  PI_SENZC,  ASM_NONE },
    { _T("SENZV"),  PI_SENZV,  ASM_NONE },
    { _T("SCC"),    PI_SCC,    ASM_NONE },

    { _T("RETURN"), PI_RTS | 7, ASM_NONE },
    { _T("RTS"),    PI_RTS,    ASM_REG },
    { _T("FADD"),   PI_FADD,   ASM_REG },
    { _T("FSUB"),   PI_FSUB,   ASM_REG },
    { _T("FMUL"),   PI_FMUL,   ASM_REG },
    { _T("FDIV"),   PI_FDIV,   ASM_REG },
    { _T("MARK"),   PI_MARK,   ASM_NUM6 },
    { _T("EMT"),    PI_EMT,    ASM_NUM8 },
    { _T("TRAP"),   PI_TRAP,   ASM_NUM8 },

    { _T("JMP"),    PI_JMP,    ASM_DST },
    { _T("CALL"),   PI_JSR | (7 << 6), ASM_DST },
    { _T("SWAB"),   PI_SWAB,   ASM_DST },
    { _T("SXT"),    PI_SXT,    ASM_DST },
    { _T("MTPS"),   PI_MTPS,   ASM_DST },
    { _T("MFPS"),   PI_MFPS,   ASM_DST },
    ASM_WORD_AND_BYTE("CLR", PI_CLR, ASM_DST),
    ASM_WORD_AND_BYTE("COM", PI_COM, ASM_DST),
    ASM_WORD_AND_BYTE("INC", PI_INC, ASM_DST),
    ASM_WORD_AND_BYTE("DEC", PI_DEC, ASM_DST),
    ASM_WORD_AND_BYTE("NEG", PI_NEG, ASM_DST),
    ASM_WORD_AND_BYTE("ADC", PI_ADC, ASM_DST),
    ASM_WORD_AND_BYTE("SBC", PI_SBC, ASM_DST),
    ASM_WORD_AND_BYTE("TST", PI_TST, ASM_DST),
    ASM_WORD_AND_BYTE("ROR", PI_ROR, ASM_DST),
    ASM_WORD_AND_BYTE("ROL", PI_ROL, ASM_DST),
    ASM_WORD_AND_BYTE("ASR", PI_ASR, ASM_DST),
    ASM_WORD_AND_BYTE("ASL", PI_ASL, ASM_DST),

    { _T("BR"),     PI_BR,     ASM_BRANCH },
    { _T("BNE"),    PI_BNE,    ASM_BRANCH },
    { _T("BEQ"),    PI_BEQ,    ASM_BRANCH },
    { _T("BGE"),    PI_BGE,    ASM_BRANCH },
    { _T("BLT"),    PI_BLT,    ASM_BRANCH },
    { _T("BGT"),    PI_BGT,    ASM_BRANCH },
    { _T("BLE"),    PI_BLE,    ASM_BRANCH },
    { _T("BPL"),    PI_BPL,    ASM_BRANCH },
    { _T("BMI"),    PI_BMI,    ASM_BRANCH },
    { _T("BHI"),    PI_BHI,    ASM_BRANCH },
    { _T("BLOS"),   PI_BLOS,   ASM_BRANCH },
    { _T("BVC"),    PI_BVC,    ASM_BRANCH },
    { _T("BVS"),    PI_BVS,    ASM_BRANCH },
    { _T("BHIS"),   PI_BHIS,   ASM_BRANCH },
    { _T("BCC"),    PI_BHIS,   ASM_BRANCH },
    { _T("BLO"),    PI_BLO,    ASM_BRANCH },
    { _T("BCS"),    PI_BLO,    ASM_BRANCH },
    { _T("SOB"),    PI_SOB,    ASM_SOB },

    { _T("JSR"),    PI_JSR,    ASM_REG_DST },
    { _T("XOR"),    PI_XOR,    ASM_REG_DST },
    { _T("MUL"),    PI_MUL,    ASM_SRC_REG },
    { _T("DIV"),    PI_DIV,    ASM_SRC_REG },
    { _T("ASH"),    PI_ASH,    ASM_SRC_REG },
    { _T("ASHC"),   PI_ASHC,   ASM_SRC_REG },

    ASM_WORD_AND_BYTE("MOV", PI_MOV, ASM_SRC_DST),
    ASM_WORD_AND_BYTE("CMP", PI_CMP, ASM_SRC_DST),
    ASM_WORD_AND_BYTE("BIT", PI_BIT, ASM_SRC_DST),
    ASM_WORD_AND_BYTE("BIC", PI_BIC, ASM_SRC_DST),
    ASM_WORD_AND_BYTE("BIS", PI_BIS, ASM_SRC_DST),
    { _T("ADD"),    PI_ADD,    ASM_SRC_DST },
    { _T("SUB"),    PI_SUB,    ASM_SRC_DST },
};
const size_t AsmInstructionsCount = sizeof(AsmInstructions) / sizeof(AsmInstructions[0]);

// The rest of the line being parsed. The parse functions skip the spaces before the item;
// if they return false, the position is of no use anymore, except for Asm_Accept() and Asm_ParseRegister().
struct AsmParser
{
    const TCHAR* p;      // Current position; the line is in upper case
    uint16_t address;    // Address of the instruction
    uint16_t* pWords;    // Words of the instruction
    int count;           // Number of the words ready
};

static bool Asm_IsNameChar(TCHAR ch)
{
    return (ch >= _T('A') && ch <= _T('Z')) || (ch >= _T('0') && ch <= _T('9')) || ch == _T('.') || ch == _T('_') || ch == _T('$');
}

static void Asm_SkipSpaces(AsmParser& parser)
{
    while (*parser.p == _T(' ') || *parser.p == _T('\t'))
        parser.p++;
}

static bool Asm_Accept(AsmParser& parser, TCHAR ch)
{
    Asm_SkipSpaces(parser);
    if (*parser.p != ch)
        return false;
    parser.p++;
    return true;
}

// End of the line or a comment
static bool Asm_IsEnd(AsmParser& parser)
{
    Asm_SkipSpaces(parser);
    return *parser.p == 0 || *parser.p == _T(';');
}

// R0..R7, SP, PC
static bool Asm_ParseRegister(AsmParser& parser, uint16_t* pReg)
{
    Asm_SkipSpaces(parser);
    const TCHAR* p = parser.p;
    if (p[0] == _T('R') && p[1] >= _T('0') && p[1] <= _T('7'))
        *pReg = static_cast<uint16_t>(p[1] - _T('0'));
    else if (p[0] == _T('S') && p[1] == _T('P'))
        *pReg = 6;
    else if (p[0] == _T('P') && p[1] == _T('C'))
        *pReg = 7;
    else
        return false;
    if (Asm_IsNameChar(p[2]))
        return false;
    parser.p += 2;
    return true;
}

// Octal number, or decimal with a point at the end; may have a sign
static AsmResult Asm_ParseNumber(AsmParser& parser, uint16_t* pValue)
{
    bool okMinus = Asm_Accept(parser, _T('-'));
    if (!okMinus)
        Asm_Accept(parser, _T('+'));
    Asm_SkipSpaces(parser);

    const TCHAR* p = parser.p;
    uint32_t octal = 0, decimal = 0;
    bool okOctal = true;
    const uint32_t limit = 0200000;  // Saturation, to have no overflow on long numbers
    for (; *p >= _T('0') && *p <= _T('9'); p++)
    {
        uint32_t digit = static_cast<uint32_t>(*p - _T('0'));
        if (digit > 7) okOctal = false;
        octal = octal * 8 + digit;
        if (octal > limit) octal = limit;
        decimal = decimal * 10 + digit;
        if (decimal > limit) decimal = limit;
    }
    if (p == parser.p)
        return ASM_WRONG_OPERANDS;
    uint32_t value = octal;
    if (*p == _T('.'))
    {
        value = decimal;
        p++;
    }
    else if (!okOctal)
        return ASM_WRONG_NUMBER;
    if (Asm_IsNameChar(*p) || value > (okMinus ? 0100000u : 0177777u))
        return ASM_WRONG_NUMBER;

    parser.p = p;
    *pValue = static_cast<uint16_t>(okMinus ? 0 - value : value);
    return ASM_OK;
}

// (Rn)
static bool Asm_ParseRegisterInBrackets(AsmParser& parser, uint16_t* pReg)
{
    return Asm_Accept(parser, _T('(')) && Asm_ParseRegister(parser, pReg) && Asm_Accept(parser, _T(')'));
}

// Operand with any addressing mode; adds the extra word if the mode has one
//   pField - mode and register, 6 bits
static AsmResult Asm_ParseOperand(AsmParser& parser, uint16_t* pField)
{
    uint16_t reg, value;

    bool okDeferred = Asm_Accept(parser, _T('@'));
    uint16_t deferred = okDeferred ? 010 : 0;

    if (Asm_Accept(parser, _T('#')))  // #n, @#n
    {
        AsmResult result = Asm_ParseNumber(parser, &value);
        if (result != ASM_OK)
            return result;
        *pField = 027 | deferred;
        parser.pWords[parser.count++] = value;
        return ASM_OK;
    }

    if (Asm_ParseRegister(parser, &reg))  // Rn, @Rn
    {
        *pField = deferred | reg;
        return ASM_OK;
    }

    Asm_SkipSpaces(parser);
    if (*parser.p == _T('('))  // (Rn), (Rn)+, @(Rn)+, @(Rn)
    {
        if (!Asm_ParseRegisterInBrackets(parser, &reg))
            return ASM_WRONG_OPERANDS;
        if (Asm_Accept(parser, _T('+')))
            *pField = 020 | deferred | reg;
        else if (!okDeferred)
            *pField = 010 | reg;
        else  // @(Rn) is the same as @0(Rn)
        {
            *pField = 070 | reg;
            parser.pWords[parser.count++] = 0;
        }
        return ASM_OK;
    }

    AsmParser saved = parser;
    if (Asm_Accept(parser, _T('-')) && Asm_ParseRegisterInBrackets(parser, &reg))  // -(Rn), @-(Rn)
    {
        *pField = 040 | deferred | reg;
        return ASM_OK;
    }
    parser = saved;

    AsmResult result = Asm_ParseNumber(parser, &value);
    if (result != ASM_OK)
        return result;
    Asm_SkipSpaces(parser);
    if (*parser.p == _T('('))  // n(Rn), @n(Rn)
    {
        if (!Asm_ParseRegisterInBrackets(parser, &reg))
            return ASM_WRONG_OPERANDS;
        *pField = 060 | deferred | reg;
    }
    else  // addr, @addr: relative to the address after the extra word
    {
        *pField = 067 | deferred;
        value = static_cast<uint16_t>(value - (parser.address + parser.count * 2 + 2));
    }
    parser.pWords[parser.count++] = value;
    return ASM_OK;
}

// Target address of BR and SOB
//   pDelta - distance in words from the next instruction to the target
static AsmResult Asm_ParseTarget(AsmParser& parser, int* pDelta)
{
    uint16_t target;
    AsmResult result = Asm_ParseNumber(parser, &target);
    if (result != ASM_OK)
        return result;
    if (((target ^ parser.address) & 1) != 0)
        return ASM_ODD_TARGET;
    *pDelta = static_cast<int16_t>(static_cast<uint16_t>(target - parser.address - 2)) / 2;
    return ASM_OK;
}

static AsmResult Asm_ParseOperands(AsmParser& parser, AsmOperands operands)
{
    uint16_t& code = parser.pWords[0];
    uint16_t reg = 0, src = 0, dst = 0, value = 0;
    int delta = 0;
    AsmResult result = ASM_OK;

    switch (operands)
    {
    case ASM_NONE:
        break;
    case ASM_REG:
        if (!Asm_ParseRegister(parser, &reg))
            return ASM_WRONG_OPERANDS;
        code |= reg;
        break;
    case ASM_NUM6:
    case ASM_NUM8:
        result = Asm_ParseNumber(parser, &value);
        if (result == ASM_OK && value > (operands == ASM_NUM6 ? 077 : 0377))
            result = ASM_WRONG_NUMBER;
        code |= value;
        break;
    case ASM_WORD:
        result = Asm_ParseNumber(parser, &code);
        break;
    case ASM_DST:
        result = Asm_ParseOperand(parser, &dst);
        code |= dst;
        break;
    case ASM_SRC_DST:
        result = Asm_ParseOperand(parser, &src);
        if (result != ASM_OK)
            break;
        if (!Asm_Accept(parser, _T(',')))
            return ASM_WRONG_OPERANDS;
        result = Asm_ParseOperand(parser, &dst);
        code |= (src << 6) | dst;
        break;
    case ASM_REG_DST:
        if (!Asm_ParseRegister(parser, &reg) || !Asm_Accept(parser, _T(',')))
            return ASM_WRONG_OPERANDS;
        result = Asm_ParseOperand(parser, &dst);
        code |= (reg << 6) | dst;
        break;
    case ASM_SRC_REG:
        result = Asm_ParseOperand(parser, &src);
        if (result != ASM_OK)
            break;
        if (!Asm_Accept(parser, _T(',')) || !Asm_ParseRegister(parser, &reg))
            return ASM_WRONG_OPERANDS;
        code |= (reg << 6) | src;
        break;
    case ASM_BRANCH:
        result = Asm_ParseTarget(parser, &delta);
        if (result == ASM_OK && (delta < -128 || delta > 127))
            result = ASM_TARGET_TOO_FAR;
        code |= delta & 0377;
        break;
    case ASM_SOB:  // Only back
        if (!Asm_ParseRegister(parser, &reg) || !Asm_Accept(parser, _T(',')))
            return ASM_WRONG_OPERANDS;
        result = Asm_ParseTarget(parser, &delta);
        if (result == ASM_OK && (delta < -63 || delta > 0))
            result = ASM_TARGET_TOO_FAR;
        code |= (reg << 6) | (-delta & 077);
        break;
    }

    return result;
}

AsmResult AssembleInstruction(LPCTSTR strLine, uint16_t addr, uint16_t* pMemory, int* pLength)
{
    *pLength = 0;

    TCHAR line[80];
    size_t length = 0;
    for (; strLine[length] != 0 && strLine[length] != _T(';'); length++)
    {
        if (length >= sizeof(line) / sizeof(line[0]) - 1)
            return ASM_WRONG_OPERANDS;
        TCHAR ch = strLine[length];
        line[length] = (ch >= _T('a') && ch <= _T('z')) ? static_cast<TCHAR>(ch - _T('a') + _T('A')) : ch;
    }
    line[length] = 0;

    AsmParser parser = { line, addr, pMemory, 1 };
    Asm_SkipSpaces(parser);

    // A number alone is the code of the instruction
    AsmOperands operands = ASM_WORD;
    pMemory[0] = 0;
    if (!((*parser.p >= _T('0') && *parser.p <= _T('9')) || *parser.p == _T('-') || *parser.p == _T('+')))
    {
        const TCHAR* name = parser.p;
        while (Asm_IsNameChar(*parser.p))
            parser.p++;
        size_t nameLength = parser.p - name;

        size_t index = 0;
        for (; index < AsmInstructionsCount; index++)
        {
            LPCTSTR pattern = AsmInstructions[index].name;
            if (_tcslen(pattern) == nameLength && memcmp(pattern, name, nameLength * sizeof(TCHAR)) == 0)
                break;
        }
        if (index == AsmInstructionsCount)
            return ASM_UNKNOWN_INSTRUCTION;
        pMemory[0] = AsmInstructions[index].code;
        operands = AsmInstructions[index].operands;
    }

    AsmResult result = Asm_ParseOperands(parser, operands);
    if (result != ASM_OK)
        return result;
    if (!Asm_IsEnd(parser))
        return ASM_WRONG_OPERANDS;

    *pLength = parser.count;
    return ASM_OK;
}
