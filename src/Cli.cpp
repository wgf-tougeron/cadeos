#include "Cli.h"

#include "AgentGuide.h"
#include "CadeosVersion.h"
#include "MainWindow.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#include <cstdio>

namespace {

constexpr int kFirstPort = 8765;  // cadeos-1; cadeos-N listens on 8765 + N - 1 (MainWindow::agentServerName)
constexpr int kPorts = 10;

void print(const QString& text) {
    const QByteArray bytes = text.toUtf8();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout);
    if (!text.endsWith('\n')) std::fputc('\n', stdout);
}

void printError(const QString& text) {
    const QByteArray bytes = ("cadeos: " + text + "\n").toUtf8();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stderr);
}

QString helpText() {
    return QString(R"(Cadeos %1 - a B-Rep CAD application (OpenCascade).

Usage: cadeos [options] [study.cdos]

Options:
  -h, --help             This help.
  -v, --version          The version.
  --no-splash            Start without the splash screen.
  --dev-study <file>     Development mode: the session saved to <file> on close, restored on start.
  --agent-port <port>    Let AI agents connect to this Cadeos (local server on 127.0.0.1:<port>), for this run.
  --write-icons <dir>    Write the application icon as PNG files (a hicolor icon theme tree) and quit.

AI agents (Claude Code and others): Cadeos is driven from the command line, without any setup.
  cadeos --agent-guide                 Read this first: how to act on Cadeos (tools, references, examples).
  cadeos --list                        The Cadeos open on this computer: cadeos-1, cadeos-2... and their studies.
  cadeos --read <study.cdos> [--uid <n>] [--journal]
                                       A study file read without opening it: its objects and their parents;
                                       --uid: how that object was made; --journal: every operation.
  cadeos --call <cadeos-N> <tool> ['<json arguments>'] [--out <file.png>]
                                       A tool run in that open Cadeos, live (the user sees it, Ctrl+Z undoes it):
                                       get_selection, get_object, run_operation, get_view_image (--out: the
                                       image's file)... --call <cadeos-N> tools lists them all.
  An open Cadeos takes agents when its Preferences allow it (AI agents tab) or with --agent-port; the name
  (cadeos-1...) is shown in its status bar. Cadeos not in the PATH: give the path of its executable.
)").arg(CADEOS_VERSION);
}

/// A port from a target: "cadeos-2", "2", or a port number.
int portOf(const QString& target) {
    QString t = target.trimmed();
    if (t.startsWith("cadeos-")) t = t.mid(7);
    bool ok = false;
    const int n = t.toInt(&ok);
    if (!ok || n <= 0) return 0;
    return n >= 1024 ? n : kFirstPort + n - 1;
}

/// One JSON-RPC request to an open Cadeos (its local server); null with `error` if none answers.
QJsonObject request(int port, const QJsonObject& message, QString& error, int timeoutMs = 600000) {
    QNetworkAccessManager network;
    QNetworkRequest req(QUrl(QString("http://127.0.0.1:%1/mcp").arg(port)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Accept", "application/json, text/event-stream");
    QNetworkReply* reply = network.post(req, QJsonDocument(message).toJson(QJsonDocument::Compact));
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    if (!reply->isFinished()) {
        reply->abort();
        error = QString("no answer from port %1").arg(port);
        reply->deleteLater();
        return QJsonObject();
    }
    const QByteArray body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError && body.isEmpty()) {
        error = QString("nothing on port %1 (%2)").arg(port).arg(reply->errorString());
        reply->deleteLater();
        return QJsonObject();
    }
    reply->deleteLater();
    const QJsonObject answer = QJsonDocument::fromJson(body).object();
    if (answer.isEmpty()) error = QString("an unexpected answer from port %1").arg(port);
    return answer;
}

QJsonObject callTool(int port, const QString& tool, const QJsonObject& arguments, QString& error, int timeoutMs = 600000) {
    return request(port, QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"},
                                     {"params", QJsonObject{{"name", tool}, {"arguments", arguments}}}},
                   error, timeoutMs);
}

int list() {
    int found = 0;
    for (int port = kFirstPort; port < kFirstPort + kPorts; ++port) {
        QString error;
        const QJsonObject answer = callTool(port, "get_study", QJsonObject(), error, 1500);
        if (answer.isEmpty()) continue;
        ++found;
        QString study;
        const QJsonArray content = answer["result"].toObject()["content"].toArray();
        if (!content.isEmpty()) {
            const QJsonObject info = QJsonDocument::fromJson(content[0].toObject()["text"].toString().toUtf8()).object();
            study = info["path"].toString();
            if (study.isEmpty()) study = info["file"].toString();
            if (study.isEmpty()) study = info["name"].toString();
        }
        print(QString("cadeos-%1  port %2  %3").arg(port - kFirstPort + 1).arg(port).arg(study.isEmpty() ? "(study not saved yet)" : study));
    }
    if (!found)
        print("No Cadeos open that takes agents (Preferences > AI agents, or start it with --agent-port 8765).");
    return 0;
}

int read(const QStringList& args) {
    if (args.isEmpty()) {
        printError("--read <study.cdos> [--uid <n>] [--journal]");
        return 2;
    }
    QJsonObject request{{"path", QFileInfo(args.first().startsWith("~/") ? QDir::homePath() + args.first().mid(1) : args.first()).absoluteFilePath()}};
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "--journal") request["journal"] = true;
        else if (args[i] == "--uid" && i + 1 < args.size()) request["uid"] = args[++i].toLongLong();
    }
    QString error;
    const QJsonObject result = MainWindow::readStudyFile(request, error);
    if (result.isEmpty()) {
        printError(error);
        return 1;
    }
    print(QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Indented)));
    return 0;
}

int call(const QStringList& args) {
    if (args.size() < 2) {
        printError("--call <cadeos-N> <tool> ['<json arguments>'] [--out <file.png>]");
        return 2;
    }
    const int port = portOf(args[0]);
    if (port <= 0) {
        printError(QString("%1: not an open Cadeos (cadeos-1, cadeos-2...: cadeos --list).").arg(args[0]));
        return 2;
    }
    QString out;
    QStringList rest;
    for (int i = 2; i < args.size(); ++i) {
        if (args[i] == "--out" && i + 1 < args.size()) out = args[++i];
        else rest << args[i];
    }
    QString error;
    if (args[1] == "tools") {  // every tool, its description and arguments
        const QJsonObject answer = request(port, QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/list"}}, error);
        if (answer.isEmpty()) {
            printError(error + " (cadeos --list: the open ones)");
            return 1;
        }
        for (const QJsonValue& v : answer["result"].toObject()["tools"].toArray()) {
            const QJsonObject t = v.toObject();
            print(t["name"].toString() + ": " + t["description"].toString());
            print("    arguments: " + QString::fromUtf8(QJsonDocument(t["inputSchema"].toObject()["properties"].toObject()).toJson(QJsonDocument::Compact)));
        }
        return 0;
    }
    QJsonObject arguments;
    if (!rest.isEmpty()) {
        QJsonParseError parse;
        const QJsonDocument doc = QJsonDocument::fromJson(rest.join(' ').toUtf8(), &parse);
        if (!doc.isObject()) {
            printError("the arguments must be one JSON object, e.g. '{\"uid\": 12}' (" + parse.errorString() + ")");
            return 2;
        }
        arguments = doc.object();
    }
    const QJsonObject answer = callTool(port, args[1], arguments, error);
    if (answer.isEmpty()) {
        printError(error + " (cadeos --list: the open ones)");
        return 1;
    }
    if (answer.contains("error")) {
        printError(answer["error"].toObject()["message"].toString());
        return 1;
    }
    const QJsonObject result = answer["result"].toObject();
    int images = 0;
    for (const QJsonValue& v : result["content"].toArray()) {
        const QJsonObject c = v.toObject();
        if (c["type"].toString() == "image") {
            QString file = out.isEmpty() ? QDir::temp().filePath(QString("cadeos-view-%1.png").arg(QCoreApplication::applicationPid())) : out;
            if (images > 0) file = QFileInfo(file).path() + "/" + QFileInfo(file).completeBaseName() + QString("-%1.png").arg(images + 1);
            QFile f(file);
            if (!f.open(QIODevice::WriteOnly)) {
                printError("cannot write " + file);
                return 1;
            }
            f.write(QByteArray::fromBase64(c["data"].toString().toLatin1()));
            print("image: " + QFileInfo(file).absoluteFilePath());
            ++images;
        } else {
            print(c["text"].toString());
        }
    }
    return result["isError"].toBool() ? 1 : 0;
}

}  // namespace

bool runCommandLine(int argc, char** argv, int& exitCode) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    if (args.isEmpty()) return false;
    const QString first = args.first();
    static const QStringList ours{"-h", "--help", "-?", "--agent-guide", "--list", "--read", "--call"};
    if (!ours.contains(first)) return false;
    QCoreApplication app(argc, argv);  // (no window, no screen needed)
    QCoreApplication::setApplicationName("Cadeos");
    if (first == "-h" || first == "--help" || first == "-?") {
        print(helpText());
        exitCode = 0;
    } else if (first == "--agent-guide") {
        print(agentGuideText());
        print("\nFrom the command line, each tool is: cadeos --call <cadeos-N> <tool> '<json arguments>' "
              "(begin_work first, end_work at the end, as above).");
        exitCode = 0;
    } else if (first == "--list") {
        exitCode = list();
    } else if (first == "--read") {
        exitCode = read(args.mid(1));
    } else {
        exitCode = call(args.mid(1));
    }
    return true;
}
