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

// mcpserver.h  MCP server: lets an AI assistant control the emulator and the debugger
//

#ifndef MCPSERVER_H
#define MCPSERVER_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

const quint16 MCP_DEFAULT_PORT = 11801;

// The protocol is Model Context Protocol over HTTP, https://modelcontextprotocol.io/specification
// Both of its variants: since 2026-07-28 all the requests are independent, before that there was the "initialize" handshake.
// Only the programs of this computer can connect, and no web pages.
class McpServer : public QObject
{
    Q_OBJECT
public:
    explicit McpServer(QObject* parent = nullptr);

    bool start(quint16 port);  // Returns false if the port is not available, see errorString()
    void stop();
    bool isActive() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString errorString() const { return m_server.errorString(); }

private slots:
    void acceptConnections();
    void readRequests();
    void connectionClosed();
    void checkWaiting();

private:
    struct HttpRequest
    {
        QByteArray method, path;
        QHash<QByteArray, QByteArray> headers;  // The names are in lower case
        QByteArray body;
        bool keepAlive;
    };
    struct Connection
    {
        QByteArray buffer;
        bool keepAlive;
        // The answer comes later: when the emulator stops, or the keys are pressed, or after the time limit
        bool waiting, waitKeys;
        QJsonValue id;
        bool modern;
        qint64 deadline;
    };

    QTcpServer m_server;
    QHash<QTcpSocket*, Connection> m_connections;
    QTimer m_waitTimer;
    QElapsedTimer m_time;

    void processBuffer(QTcpSocket* socket);
    void processRequest(QTcpSocket* socket, const HttpRequest& request);
    void processMessage(QTcpSocket* socket, const HttpRequest& request, const QJsonObject& message);
    void callTool(QTcpSocket* socket, const QJsonValue& id, bool modern, const QJsonObject& params);

    void sendHttp(QTcpSocket* socket, int status, const QByteArray& body = QByteArray(), const QByteArray& extraHeaders = QByteArray());
    void sendResult(QTcpSocket* socket, const QJsonValue& id, bool modern, QJsonObject result);
    void sendError(QTcpSocket* socket, int status, const QJsonValue& id, int code, const QString& message, const QJsonObject& data = QJsonObject());
};

#endif // MCPSERVER_H
