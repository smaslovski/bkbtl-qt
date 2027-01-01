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

// mcpserver.cpp  MCP server: HTTP and the protocol
//

#include "stdafx.h"
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include "Emulator.h"
#include "mcpserver.h"
#include "mcptools.h"

const int HTTP_MAX_HEADER = 64 * 1024;
const int HTTP_MAX_BODY = 1024 * 1024;
const int MCP_MAX_CONNECTIONS = 32;
const int MCP_WAIT_INTERVAL = 50;  // Milliseconds

static const char* const MCP_MODERN_VERSION = "2026-07-28";
static const char* const MCP_LEGACY_VERSIONS[] = { "2025-11-25", "2025-06-18", "2025-03-26" };  // The newest is the first

static const char* const META_VERSION = "io.modelcontextprotocol/protocolVersion";
static const char* const META_CAPABILITIES = "io.modelcontextprotocol/clientCapabilities";
static const char* const META_SERVERINFO = "io.modelcontextprotocol/serverInfo";

enum
{
    RPC_PARSE_ERROR = -32700,
    RPC_INVALID_REQUEST = -32600,
    RPC_METHOD_NOT_FOUND = -32601,
    RPC_INVALID_PARAMS = -32602,
    MCP_HEADER_MISMATCH = -32020,
    MCP_UNSUPPORTED_VERSION = -32022,
};

static bool IsLegacyVersion(const QString& version)
{
    for (const char* item : MCP_LEGACY_VERSIONS)
    {
        if (version == item)
            return true;
    }
    return false;
}
static QJsonObject GetServerInfo()
{
    return QJsonObject { { "name", "bkbtl" }, { "title", "BKBTL: BK-0010/0011M emulator" }, { "version", "1.0" } };
}
static QJsonObject GetCapabilities()
{
    return QJsonObject { { "tools", QJsonObject() } };
}


//////////////////////////////////////////////////////////////////////

McpServer::McpServer(QObject* parent)
    : QObject(parent)
{
    m_time.start();
    m_waitTimer.setInterval(MCP_WAIT_INTERVAL);
    QObject::connect(&m_server, SIGNAL(newConnection()), this, SLOT(acceptConnections()));
    QObject::connect(&m_waitTimer, SIGNAL(timeout()), this, SLOT(checkWaiting()));
}

bool McpServer::start(quint16 port)
{
    stop();
    return m_server.listen(QHostAddress::LocalHost, port);  // 127.0.0.1: not visible from the network
}

void McpServer::stop()
{
    m_server.close();
    m_waitTimer.stop();
    for (QTcpSocket* socket : m_connections.keys())
        socket->abort();  // connectionClosed() removes it
}

void McpServer::acceptConnections()
{
    while (QTcpSocket* socket = m_server.nextPendingConnection())
    {
        if (m_connections.size() >= MCP_MAX_CONNECTIONS)
        {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        Connection connection = { QByteArray(), true, false, false, QJsonValue(), false, 0 };
        m_connections.insert(socket, connection);
        QObject::connect(socket, SIGNAL(readyRead()), this, SLOT(readRequests()));
        QObject::connect(socket, SIGNAL(disconnected()), this, SLOT(connectionClosed()));
    }
}

void McpServer::connectionClosed()
{
    QTcpSocket* socket = static_cast<QTcpSocket*>(sender());
    const Connection connection = m_connections.take(socket);  // Also cancels the waiting
    if (connection.waiting && connection.waitKeys)
        McpTools_CancelKeys();
    socket->deleteLater();
}

void McpServer::readRequests()
{
    QTcpSocket* socket = static_cast<QTcpSocket*>(sender());
    if (!m_connections.contains(socket))
        return;
    m_connections[socket].buffer += socket->readAll();
    processBuffer(socket);
}

// Process the complete requests in the buffer
void McpServer::processBuffer(QTcpSocket* socket)
{
    // A tool can take a long time, and the connection can close meanwhile
    while (m_connections.contains(socket) && !m_connections[socket].waiting && socket->state() == QAbstractSocket::ConnectedState)
    {
        QByteArray& buffer = m_connections[socket].buffer;
        while (buffer.startsWith("\r\n"))
            buffer.remove(0, 2);
        const int headerLength = buffer.indexOf("\r\n\r\n");
        if (headerLength < 0 ? buffer.size() > HTTP_MAX_HEADER : headerLength > HTTP_MAX_HEADER)
        {
            m_connections[socket].keepAlive = false;
            sendHttp(socket, 431);
            return;
        }
        if (headerLength < 0)
            return;  // Not all of it yet

        HttpRequest request;
        const QList<QByteArray> lines = buffer.left(headerLength).split('\n');
        const QList<QByteArray> start = lines.at(0).trimmed().split(' ');
        bool okValid = start.size() == 3 && start.at(2).startsWith("HTTP/1.");
        if (okValid)
        {
            request.method = start.at(0);
            request.path = start.at(1);
        }
        for (int i = 1; i < lines.size(); i++)
        {
            const int colon = lines.at(i).indexOf(':');
            const QByteArray name = lines.at(i).left(colon).toLower();
            // Two different lengths or hosts mean that somebody is trying to deceive us
            if (colon <= 0 || name != name.trimmed() || request.headers.contains(name))
                okValid = okValid && colon > 0 && name == name.trimmed() &&
                        name != "content-length" && name != "host" && name != "origin";
            if (colon > 0)
                request.headers.insert(name, lines.at(i).mid(colon + 1).trimmed());
        }
        bool okLength = true;
        const int bodyLength = request.headers.contains("content-length") ? request.headers["content-length"].toInt(&okLength) : 0;
        int status = 0;
        if (!okValid || !okLength || bodyLength < 0)
            status = 400;
        else if (request.headers.contains("transfer-encoding"))
            status = 411;  // We need the length
        else if (bodyLength > HTTP_MAX_BODY)
            status = 413;
        if (status != 0)
        {
            m_connections[socket].keepAlive = false;
            sendHttp(socket, status);
            return;
        }
        if (buffer.size() < headerLength + 4 + bodyLength)
        {
            if (request.headers.value("expect").toLower() == "100-continue" && buffer.size() == headerLength + 4)
                socket->write("HTTP/1.1 100 Continue\r\n\r\n");
            return;
        }
        request.body = buffer.mid(headerLength + 4, bodyLength);
        buffer.remove(0, headerLength + 4 + bodyLength);
        const QByteArray connectionHeader = request.headers.value("connection").toLower();
        request.keepAlive = start.at(2) == "HTTP/1.0" ? connectionHeader == "keep-alive" : connectionHeader != "close";
        m_connections[socket].keepAlive = request.keepAlive;
        processRequest(socket, request);
    }
}

void McpServer::processRequest(QTcpSocket* socket, const HttpRequest& request)
{
    // A web page can send requests to this computer too. The browsers say where the page is from, in Origin; a page
    // can also give its own host name to the address 127.0.0.1, then the name is in Host
    QByteArray host = request.headers.value("host").toLower();
    host = host.left(host.contains(':') ? host.lastIndexOf(':') : host.size());
    if (request.headers.contains("origin") || (host != "127.0.0.1" && host != "localhost"))
    {
        sendHttp(socket, 403);
        return;
    }
    const QByteArray path = request.path.left(request.path.contains('?') ? request.path.indexOf('?') : request.path.size());
    if (path != "/mcp")
    {
        sendHttp(socket, 404);
        return;
    }
    if (request.method != "POST")
    {
        sendHttp(socket, 405, QByteArray(), "Allow: POST\r\n");
        return;
    }
    // A form on a web page can't have this type
    if (!request.headers.value("content-type").toLower().startsWith("application/json"))
    {
        sendHttp(socket, 415);
        return;
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(request.body, &error);
    if (error.error != QJsonParseError::NoError)
        sendError(socket, 400, QJsonValue(), RPC_PARSE_ERROR, "Parse error: " + error.errorString());
    else if (!document.isObject())
        sendError(socket, 400, QJsonValue(), RPC_INVALID_REQUEST, "One JSON-RPC message is expected");
    else
        processMessage(socket, request, document.object());
}

// The name can be encoded, if it has other characters than ASCII
static QString DecodeMcpHeader(const QByteArray& value)
{
    if (value.startsWith("=?base64?") && value.endsWith("?=") && value.size() >= 11)
        return QString::fromUtf8(QByteArray::fromBase64(value.mid(9, value.size() - 11)));
    return QString::fromLatin1(value);
}

void McpServer::processMessage(QTcpSocket* socket, const HttpRequest& request, const QJsonObject& message)
{
    const QJsonValue id = message.value("id");
    const QString method = message.value("method").toString();
    const QJsonObject params = message.value("params").toObject();
    if (message.value("jsonrpc").toString() != "2.0" || (method.isEmpty() && !message.contains("result") && !message.contains("error")) ||
        (message.contains("id") && !id.isString() && !id.isDouble()))
    {
        sendError(socket, 400, QJsonValue(), RPC_INVALID_REQUEST, "Invalid JSON-RPC request");
        return;
    }
    if (!message.contains("id") || method.isEmpty())  // A notification, or an answer: we need none of them
    {
        sendHttp(socket, 202);
        return;
    }

    const QString headerVersion = QString::fromLatin1(request.headers.value("mcp-protocol-version"));
    const QJsonObject meta = params.value("_meta").toObject();
    const bool modern = meta.contains(META_VERSION) ||
            (!headerVersion.isEmpty() && !IsLegacyVersion(headerVersion) && method != "initialize");
    if (modern)
    {
        const QString version = meta.contains(META_VERSION) ? meta.value(META_VERSION).toString() : headerVersion;
        QString mismatch;
        if (version != headerVersion)
            mismatch = "MCP-Protocol-Version";
        else if (QString::fromLatin1(request.headers.value("mcp-method")) != method)
            mismatch = "Mcp-Method";
        else if (method == "tools/call" && DecodeMcpHeader(request.headers.value("mcp-name")) != params.value("name").toString())
            mismatch = "Mcp-Name";

        if (version != MCP_MODERN_VERSION)
        {
            QJsonArray supported { MCP_MODERN_VERSION };
            for (const char* item : MCP_LEGACY_VERSIONS)
                supported.append(item);
            sendError(socket, 400, id, MCP_UNSUPPORTED_VERSION, "Unsupported protocol version",
                    QJsonObject { { "supported", supported }, { "requested", version } });
            return;
        }
        if (!mismatch.isEmpty())
        {
            sendError(socket, 400, id, MCP_HEADER_MISMATCH, QString("The header %1 is missing or doesn't match the body").arg(mismatch));
            return;
        }
        if (!meta.contains(META_VERSION) || !meta.value(META_CAPABILITIES).isObject())
        {
            sendError(socket, 400, id, RPC_INVALID_PARAMS, QString("A required _meta field is missing: %1")
                    .arg(meta.contains(META_VERSION) ? META_CAPABILITIES : META_VERSION));
            return;
        }
    }

    if (method == "tools/list")
    {
        QJsonObject result { { "tools", McpTools_GetList() } };
        if (modern)
        {
            result.insert("ttlMs", 3600000);
            result.insert("cacheScope", "public");
        }
        sendResult(socket, id, modern, result);
    }
    else if (method == "tools/call")
        callTool(socket, id, modern, params);
    else if (modern && method == "server/discover")
    {
        QJsonObject result
        {
            { "supportedVersions", QJsonArray { MCP_MODERN_VERSION } },
            { "capabilities", GetCapabilities() },
            { "instructions", McpTools_GetInstructions() },
            { "ttlMs", 3600000 },
            { "cacheScope", "public" },
        };
        sendResult(socket, id, modern, result);
    }
    else if (!modern && method == "initialize")
    {
        const QString requested = params.value("protocolVersion").toString();
        QJsonObject result
        {
            { "protocolVersion", IsLegacyVersion(requested) ? requested : QString(MCP_LEGACY_VERSIONS[0]) },
            { "capabilities", GetCapabilities() },
            { "serverInfo", GetServerInfo() },
            { "instructions", McpTools_GetInstructions() },
        };
        sendResult(socket, id, modern, result);
    }
    else if (!modern && method == "ping")
        sendResult(socket, id, modern, QJsonObject());
    else
        sendError(socket, modern ? 404 : 200, id, RPC_METHOD_NOT_FOUND, "Method not found: " + method);
}

static QJsonObject MakeToolResult(const McpToolResult& result)
{
    QJsonArray content;
    if (!result.png.isEmpty())
        content.append(QJsonObject { { "type", "image" }, { "data", QString::fromLatin1(result.png.toBase64()) }, { "mimeType", "image/png" } });
    if (!result.text.isEmpty() || content.isEmpty())
        content.append(QJsonObject { { "type", "text" }, { "text", result.text } });
    return QJsonObject { { "content", content }, { "isError", result.error } };
}

void McpServer::callTool(QTcpSocket* socket, const QJsonValue& id, bool modern, const QJsonObject& params)
{
    const QString name = params.value("name").toString();
    if (!McpTools_Exists(name))
    {
        sendError(socket, modern ? 400 : 200, id, RPC_INVALID_PARAMS, "Unknown tool: " + name);
        return;
    }
    const McpToolResult result = McpTools_Call(name, params.value("arguments").toObject());
    if (!m_connections.contains(socket))
        return;
    if (result.waitSeconds > 0)
    {
        Connection& connection = m_connections[socket];
        connection.waiting = true;
        connection.waitKeys = result.waitKeys;
        connection.id = id;
        connection.modern = modern;
        connection.deadline = m_time.elapsed() + result.waitSeconds * 1000;
        m_waitTimer.start();
        return;
    }
    sendResult(socket, id, modern, MakeToolResult(result));
}

void McpServer::checkWaiting()
{
    bool okWaiting = false;
    for (QTcpSocket* socket : m_connections.keys())
    {
        if (!m_connections.contains(socket) || !m_connections[socket].waiting)
            continue;
        Connection& connection = m_connections[socket];
        const bool okKeys = connection.waitKeys;
        if (!(okKeys ? McpTools_IsKeysOver() : !g_okEmulatorRunning) && m_time.elapsed() < connection.deadline)
        {
            okWaiting = true;
            continue;
        }
        connection.waiting = false;
        sendResult(socket, connection.id, connection.modern, MakeToolResult(okKeys ? McpTools_GetKeysResult()
                : McpToolResult { McpTools_GetStopText(), false, QByteArray(), 0, false }));
        processBuffer(socket);  // The next requests could come meanwhile
        okWaiting = okWaiting || (m_connections.contains(socket) && m_connections[socket].waiting);
    }
    if (!okWaiting)
        m_waitTimer.stop();
}


//////////////////////////////////////////////////////////////////////

void McpServer::sendHttp(QTcpSocket* socket, int status, const QByteArray& body, const QByteArray& extraHeaders)
{
    static const struct { int status; const char* text; } TEXTS[] =
    {
        { 200, "OK" }, { 202, "Accepted" }, { 400, "Bad Request" }, { 403, "Forbidden" }, { 404, "Not Found" },
        { 405, "Method Not Allowed" }, { 411, "Length Required" }, { 413, "Payload Too Large" },
        { 415, "Unsupported Media Type" }, { 431, "Request Header Fields Too Large" },
    };
    if (!m_connections.contains(socket))
        return;
    QByteArray text = "Error";
    for (const auto& item : TEXTS)
    {
        if (item.status == status)
            text = item.text;
    }
    const bool keepAlive = m_connections[socket].keepAlive;
    QByteArray answer = "HTTP/1.1 " + QByteArray::number(status) + " " + text + "\r\n";
    if (!body.isEmpty())
        answer += "Content-Type: application/json\r\n";
    answer += "Content-Length: " + QByteArray::number(body.size()) + "\r\n" + extraHeaders;
    answer += QByteArray("Connection: ") + (keepAlive ? "keep-alive" : "close") + "\r\n\r\n";
    socket->write(answer + body);
    if (!keepAlive)
        socket->disconnectFromHost();  // After everything is written
}

void McpServer::sendResult(QTcpSocket* socket, const QJsonValue& id, bool modern, QJsonObject result)
{
    if (modern)
    {
        result.insert("resultType", "complete");
        result.insert("_meta", QJsonObject { { META_SERVERINFO, GetServerInfo() } });
    }
    const QJsonObject message { { "jsonrpc", "2.0" }, { "id", id }, { "result", result } };
    sendHttp(socket, 200, QJsonDocument(message).toJson(QJsonDocument::Compact));
}

void McpServer::sendError(QTcpSocket* socket, int status, const QJsonValue& id, int code, const QString& message, const QJsonObject& data)
{
    QJsonObject error { { "code", code }, { "message", message } };
    if (!data.isEmpty())
        error.insert("data", data);
    QJsonObject answer { { "jsonrpc", "2.0" }, { "error", error } };
    if (!id.isNull() && !id.isUndefined())
        answer.insert("id", id);
    sendHttp(socket, status, QJsonDocument(answer).toJson(QJsonDocument::Compact));
}
