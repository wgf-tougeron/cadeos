#include "AgentServer.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUuid>

namespace {

constexpr const char* kLatestProtocol = "2025-06-18";
const QStringList kProtocols = {"2025-06-18", "2025-03-26", "2024-11-05"};

QJsonObject rpcError(const QJsonValue& id, int code, const QString& message) {
    return QJsonObject{{"jsonrpc", "2.0"}, {"id", id}, {"error", QJsonObject{{"code", code}, {"message", message}}}};
}

QJsonObject rpcResult(const QJsonValue& id, const QJsonObject& result) {
    return QJsonObject{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
}

}  // namespace

AgentServer::AgentServer(QObject* parent) : QObject(parent) {}

AgentServer::~AgentServer() {
    stop();
}

void AgentServer::addTool(const Tool& tool) {
    myTools.push_back(tool);
}

bool AgentServer::start(quint16 port, QString* error) {
    stop();
    myServer = new QTcpServer(this);
    if (!myServer->listen(QHostAddress::LocalHost, port)) {  // this machine only
        if (error) *error = myServer->errorString();
        delete myServer;
        myServer = nullptr;
        return false;
    }
    connect(myServer, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket* socket = myServer->nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onReadyRead(socket); });
            connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                myBuffers.erase(socket);
                socket->deleteLater();
            });
        }
    });
    return true;
}

void AgentServer::stop() {
    if (!myServer) return;
    myServer->close();
    delete myServer;
    myServer = nullptr;
    myBuffers.clear();
}

bool AgentServer::running() const {
    return myServer && myServer->isListening();
}

quint16 AgentServer::port() const {
    return myServer ? myServer->serverPort() : 0;
}

QJsonObject AgentServer::text(const QString& text) {
    return QJsonObject{{"type", "text"}, {"text", text}};
}

QJsonObject AgentServer::json(const QJsonValue& value) {
    const QByteArray bytes = value.isObject() ? QJsonDocument(value.toObject()).toJson(QJsonDocument::Indented)
                             : value.isArray() ? QJsonDocument(value.toArray()).toJson(QJsonDocument::Indented)
                                               : value.toVariant().toString().toUtf8();
    return text(QString::fromUtf8(bytes));
}

QJsonObject AgentServer::image(const QByteArray& png) {
    return QJsonObject{{"type", "image"}, {"data", QString::fromLatin1(png.toBase64())}, {"mimeType", "image/png"}};
}

/// HTTP/1.1, keep-alive: requests are read whole (headers, then Content-Length bytes).
void AgentServer::onReadyRead(QTcpSocket* socket) {
    QByteArray& buffer = myBuffers[socket];
    buffer += socket->readAll();
    while (true) {
        const int end = buffer.indexOf("\r\n\r\n");
        if (end < 0) {
            if (buffer.size() > 64 * 1024) socket->disconnectFromHost();  // no headers that long
            return;
        }
        const QList<QByteArray> lines = buffer.left(end).split('\n');
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        const QByteArray method = first.value(0), target = first.value(1);
        qsizetype length = 0;
        QByteArray origin, session;
        for (int i = 1; i < lines.size(); ++i) {
            const int colon = lines[i].indexOf(':');
            if (colon < 0) continue;
            const QByteArray key = lines[i].left(colon).trimmed().toLower(), value = lines[i].mid(colon + 1).trimmed();
            if (key == "content-length") length = value.toLongLong();
            else if (key == "origin") origin = value;
            else if (key == "mcp-session-id") session = value;
        }
        if (length < 0 || length > 64 * 1024 * 1024) {
            socket->disconnectFromHost();
            return;
        }
        if (buffer.size() < end + 4 + length) return;  // the body is not all there yet
        const QByteArray body = buffer.mid(end + 4, length);
        buffer.remove(0, end + 4 + length);

        // A page in a browser must not reach it (DNS rebinding): local origins only.
        if (!origin.isEmpty()) {
            const QString host = QUrl(QString::fromUtf8(origin)).host();
            if (host != "localhost" && host != "127.0.0.1" && host != "[::1]" && host != "::1") {
                reply(socket, 403, R"({"error":"forbidden origin"})");
                continue;
            }
        }
        const QByteArray path = target.split('?').value(0);
        if (path != "/mcp" && path != "/") {
            reply(socket, 404, R"({"error":"not found: use /mcp"})");
            continue;
        }
        if (method == "DELETE") {  // the client ends its session
            mySessions.remove(session);
            reply(socket, 200, QByteArray());
            continue;
        }
        if (method != "POST") {  // no server-sent events stream
            reply(socket, 405, QByteArray());
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            reply(socket, 400, QJsonDocument(rpcError(QJsonValue(), -32700, "Parse error: " + parseError.errorString()))
                                   .toJson(QJsonDocument::Compact));
            continue;
        }
        if (doc.isArray()) {  // a batch
            QJsonArray answers;
            for (const QJsonValue& v : doc.array()) {
                const QJsonValue answer = handle(v.toObject());
                if (!answer.isNull()) answers.append(answer);
            }
            if (answers.isEmpty()) reply(socket, 202, QByteArray());
            else reply(socket, 200, QJsonDocument(answers).toJson(QJsonDocument::Compact));
            continue;
        }
        const QJsonObject request = doc.object();
        const bool initialize = request["method"].toString() == "initialize";
        if (!initialize && !session.isEmpty() && !mySessions.contains(session)) {
            // A session of an earlier run (Cadeos started again): the client must start again.
            reply(socket, 404, QJsonDocument(rpcError(request["id"], -32001, "Session not found: initialize again"))
                                   .toJson(QJsonDocument::Compact));
            continue;
        }
        QByteArray headers;
        if (initialize) {
            const QByteArray id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
            mySessions.insert(id);
            myClients.insert(id, request["params"].toObject()["clientInfo"].toObject()["name"].toString());
            headers = "Mcp-Session-Id: " + id + "\r\n";
        }
        if (myBusy && request["method"].toString() == "tools/call") {  // (a call arriving inside another one)
            reply(socket, 200, QJsonDocument(rpcError(request["id"], -32002, "Cadeos is busy with another call: try again"))
                                   .toJson(QJsonDocument::Compact));
            continue;
        }
        myCurrentSession = session;
        const QJsonValue answer = handle(request);
        if (answer.isNull()) reply(socket, 202, QByteArray());
        else reply(socket, 200, QJsonDocument(answer.toObject()).toJson(QJsonDocument::Compact), "application/json", headers);
    }
}

void AgentServer::reply(QTcpSocket* socket, int status, const QByteArray& body, const QByteArray& contentType,
                        const QByteArray& extraHeaders) {
    static const std::map<int, const char*> reasons = {
        {200, "OK"}, {202, "Accepted"}, {400, "Bad Request"}, {403, "Forbidden"}, {404, "Not Found"},
        {405, "Method Not Allowed"}};
    QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + " " + reasons.at(status) + "\r\n";
    if (!body.isEmpty()) head += "Content-Type: " + contentType + "\r\n";
    if (status == 405) head += "Allow: POST, DELETE\r\n";
    head += extraHeaders;
    head += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n";
    socket->write(head + body);
}

QJsonValue AgentServer::handle(const QJsonObject& request) {
    const QString method = request["method"].toString();
    const bool notification = !request.contains("id");
    const QJsonValue id = request["id"];
    const QJsonObject params = request["params"].toObject();
    if (notification) return QJsonValue();  // notifications/initialized, cancelled...
    if (method == "initialize") {
        const QString asked = params["protocolVersion"].toString();
        QJsonObject result{
            {"protocolVersion", kProtocols.contains(asked) ? asked : QString(kLatestProtocol)},
            {"capabilities", QJsonObject{{"tools", QJsonObject{{"listChanged", false}}}}},
            {"serverInfo", QJsonObject{{"name", "cadeos"}, {"version", QCoreApplication::applicationVersion()}}}};
        if (!myInstructions.isEmpty()) result["instructions"] = myInstructions;
        return rpcResult(id, result);
    }
    if (method == "ping") return rpcResult(id, {});
    if (method == "tools/list") {
        QJsonArray tools;
        for (const Tool& t : myTools)
            tools.append(QJsonObject{{"name", t.name}, {"description", t.description}, {"inputSchema", t.inputSchema}});
        return rpcResult(id, QJsonObject{{"tools", tools}});
    }
    if (method == "tools/call") {
        const QString name = params["name"].toString();
        for (const Tool& t : myTools) {
            if (t.name != name) continue;
            emit toolCalled(name);
            QString error;
            QJsonArray content;
            myBusy = true;
            try {
                content = t.run(params["arguments"].toObject(), error);
            } catch (...) {
                error = "Internal error in " + name + ".";
            }
            myBusy = false;
            emit toolFinished(name);
            if (!error.isEmpty())
                return rpcResult(id, QJsonObject{{"content", QJsonArray{text(error)}}, {"isError", true}});
            return rpcResult(id, QJsonObject{{"content", content}, {"isError", false}});
        }
        return rpcError(id, -32602, "Unknown tool: " + name);
    }
    return rpcError(id, -32601, "Method not found: " + method);
}
