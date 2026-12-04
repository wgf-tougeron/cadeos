// A Model Context Protocol (MCP) server for AI agents (Claude Code, Mistral Vibe...)
// running on the same machine: JSON-RPC 2.0 over HTTP ("streamable HTTP" transport,
// plain JSON answers), on 127.0.0.1 only.
//
//   claude mcp add --transport http cadeos http://127.0.0.1:<port>/mcp
//
// The server knows the protocol only: the tools (their names, descriptions, input
// schemas) and what they do are given by the application, and run in its thread
// (the event loop), one request at a time.
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <functional>
#include <map>

class QTcpServer;
class QTcpSocket;

class AgentServer : public QObject {
    Q_OBJECT
public:
    struct Tool {
        QString name, description;
        QJsonObject inputSchema;  // JSON schema of the arguments
        /// The arguments; returns the MCP content ([{type: "text", text}...]); error: an
        /// error message instead (the agent sees it).
        std::function<QJsonArray(const QJsonObject& arguments, QString& error)> run;
    };

    explicit AgentServer(QObject* parent = nullptr);
    ~AgentServer() override;
    void setInstructions(const QString& text) { myInstructions = text; }
    void addTool(const Tool& tool);
    /// Listens on 127.0.0.1:port; false (and why) if it cannot.
    bool start(quint16 port, QString* error = nullptr);
    void stop();
    bool running() const;
    quint16 port() const;

    /// Content helpers.
    static QJsonObject text(const QString& text);
    static QJsonObject json(const QJsonValue& value);  // as indented text
    static QJsonObject image(const QByteArray& png);

signals:
    /// A tool was called (its name), for the log / status.
    void toolCalled(const QString& name);
    void toolFinished(const QString& name);

private:
    void onReadyRead(QTcpSocket* socket);
    void reply(QTcpSocket* socket, int status, const QByteArray& body, const QByteArray& contentType = "application/json",
               const QByteArray& extraHeaders = QByteArray());
    QJsonValue handle(const QJsonObject& request);  // null: a notification (no answer)

    QTcpServer* myServer = nullptr;
    QString myInstructions;
    std::vector<Tool> myTools;
    std::map<QTcpSocket*, QByteArray> myBuffers;
    /// Sessions given by initialize (Mcp-Session-Id): a Cadeos started again knows none, so a
    /// client still using an old one is told so (404) and starts again, reading the tools anew.
    QSet<QByteArray> mySessions;
};
