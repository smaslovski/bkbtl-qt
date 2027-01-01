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

// mcptools.h  Tools of the MCP server
//

#ifndef MCPTOOLS_H
#define MCPTOOLS_H

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

struct McpToolResult
{
    QString text;
    bool error;
    QByteArray png;   // Picture, empty if none
    int waitSeconds;  // > 0: answer with McpTools_GetStopText() when the emulator stops, or when the time is over
};

QString McpTools_GetInstructions();  // For the assistant: how to use the tools
QJsonArray McpTools_GetList();
bool McpTools_Exists(const QString& name);
McpToolResult McpTools_Call(const QString& name, const QJsonObject& arguments);
QString McpTools_GetStopText();      // Why the emulator has stopped, if it has, and its state

#endif // MCPTOOLS_H
