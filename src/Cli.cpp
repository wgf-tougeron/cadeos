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
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>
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
  cadeos --call <study.cdos> <tool> ['<json arguments>']
                                       The same on a study file, without opening a window (a Cadeos of its own on
                                       a virtual screen; Xvfb needed): saved after (a new file: a new study).
  cadeos --batch <cadeos-N | study.cdos> <calls.json>
                                       Several calls, one after the other: [{"tool": ..., "arguments": {...}}];
                                       the first that fails stops them (a study file then stays unchanged).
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

/// A tool's answer printed (its text; its images written to files). The exit code: 0, or 1 for an error.
int printAnswer(const QJsonObject& answer, const QString& out, int& images) {
    if (answer.contains("error")) {
        printError(answer["error"].toObject()["message"].toString());
        return 1;
    }
    const QJsonObject result = answer["result"].toObject();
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
        } else if (result["isError"].toBool()) {
            printError(c["text"].toString());
        } else {
            print(c["text"].toString());
        }
    }
    return result["isError"].toBool() ? 1 : 0;
}

/// A study file (target "x.cdos"): a Cadeos of its own, without a visible window (a virtual screen, Xvfb), runs
/// the calls on it, saves it (unless one fails: the file stays as it was), and quits. A file not there yet: a new
/// study saved there.
int runOnFile(const QString& file, const std::vector<std::pair<QString, QJsonObject>>& calls, const QString& out) {
    const QString path = QFileInfo(file.startsWith("~/") ? QDir::homePath() + file.mid(1) : file).absoluteFilePath();
    const bool exists = QFileInfo::exists(path);
    const QString xvfb = QStandardPaths::findExecutable("Xvfb");
    if (xvfb.isEmpty()) {
        printError("working on a study file needs Xvfb (a virtual screen: sudo apt install xvfb), or open the study "
                   "in Cadeos and use --call cadeos-N.");
        return 1;
    }
    // A free virtual screen and a free port of their own (not among those of the open Cadeos).
    int display = 90;
    while (display < 200 && (QFileInfo::exists(QString("/tmp/.X11-unix/X%1").arg(display)) ||
                             QFileInfo::exists(QString("/tmp/.X%1-lock").arg(display))))
        ++display;
    int port = 0;
    for (int p = 8790; p < 8890 && !port; ++p) {
        QTcpServer probe;
        if (probe.listen(QHostAddress::LocalHost, quint16(p))) port = p;
    }
    if (display >= 200 || !port) {
        printError("no free virtual screen or port.");
        return 1;
    }
    QProcess screen;
    screen.start(xvfb, {QString(":%1").arg(display), "-screen", "0", "1600x1000x24", "-nolisten", "tcp"});
    for (int i = 0; i < 100 && !QFileInfo::exists(QString("/tmp/.X11-unix/X%1").arg(display)); ++i) QThread::msleep(50);
    // The user's preferences (length unit, defaults...), in a copy: this Cadeos never changes them.
    QTemporaryDir config;
    const QString home = qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + "/.config");
    QDir().mkpath(config.filePath("cadeos"));
    QFile::copy(home + "/cadeos/cadeos.ini", config.filePath("cadeos/cadeos.ini"));
    {  // (its own server only, on its own port: the preference's would take another one)
        QSettings settings(config.filePath("cadeos/cadeos.ini"), QSettings::IniFormat);
        settings.setValue("agent/enabled", false);
        settings.remove("window/geometry");  // (made for the user's screen, not the virtual one: the views' framing)
        settings.sync();
    }
    QProcess cadeos;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("DISPLAY", QString(":%1").arg(display));
    env.insert("XDG_CONFIG_HOME", config.path());
    cadeos.setProcessEnvironment(env);
    cadeos.setWorkingDirectory(config.path());  // (its log there, not where the agent is)
    QStringList arguments{"--no-splash", "--agent-port", QString::number(port)};
    if (exists) arguments << path;
    cadeos.start(QCoreApplication::applicationFilePath(), arguments);
    auto stop = [&] {
        cadeos.terminate();
        if (!cadeos.waitForFinished(5000)) cadeos.kill();
        screen.terminate();
        screen.waitForFinished(3000);
    };
    // Ready: its server answers, the study opened.
    bool ready = false;
    for (int i = 0; i < 600 && !ready && cadeos.state() != QProcess::NotRunning; ++i) {
        QString error;
        const QJsonObject answer = callTool(port, "get_study", QJsonObject(), error, 2000);
        if (!answer.isEmpty()) {
            const QJsonArray content = answer["result"].toObject()["content"].toArray();
            const QJsonObject info = content.isEmpty() ? QJsonObject()
                                                       : QJsonDocument::fromJson(content[0].toObject()["text"].toString().toUtf8()).object();
            ready = !exists || info["file"].toString() == QFileInfo(path).fileName();
        }
        if (!ready) QThread::msleep(200);
    }
    if (!ready) {
        printError("Cadeos did not start on " + path + ".");
        stop();
        return 1;
    }
    int code = 0, images = 0;
    for (const auto& [tool, arguments] : calls) {
        QString error;
        const QJsonObject answer = callTool(port, tool, arguments, error);
        if (answer.isEmpty()) {
            printError(error);
            code = 1;
            break;
        }
        if ((code = printAnswer(answer, out, images)) != 0) break;
    }
    if (code == 0) {  // saved (a failed call: the file stays as it was)
        QString error;
        const QJsonObject answer = callTool(port, "save_study", QJsonObject{{"path", path}}, error);
        if (answer.isEmpty() || answer["result"].toObject()["isError"].toBool() || answer.contains("error")) {
            printError("not saved: " + (error.isEmpty() ? QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)) : error));
            code = 1;
        }
    } else {
        printError("stopped there: " + path + " not saved (unchanged).");
    }
    stop();
    return code;
}

bool isStudyFile(const QString& target) {
    return target.endsWith(".cdos") || target.endsWith(".cadeos") || target.contains('/');
}

int call(const QStringList& args) {
    if (args.size() < 2) {
        printError("--call <cadeos-N> <tool> ['<json arguments>'] [--out <file.png>]");
        return 2;
    }
    const bool file = isStudyFile(args[0]);
    const int port = file ? 0 : portOf(args[0]);
    if (!file && port <= 0) {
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
    if (args[1] == "tools" && file) {
        printError("--call <cadeos-N> tools: the tools of an open Cadeos (the same on study files).");
        return 2;
    }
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
    if (file) return runOnFile(args[0], {{args[1], arguments}}, out);
    const QJsonObject answer = callTool(port, args[1], arguments, error);
    if (answer.isEmpty()) {
        printError(error + " (cadeos --list: the open ones)");
        return 1;
    }
    int images = 0;
    return printAnswer(answer, out, images);
}

/// --batch <cadeos-N | study.cdos> <calls.json>: the calls one after the other ([{"tool": ..., "arguments": {...}}]);
/// the first that fails stops them.
int batch(const QStringList& args) {
    if (args.size() < 2) {
        printError("--batch <cadeos-N | study.cdos> <calls.json> [--out <file.png>]");
        return 2;
    }
    QFile f(args[1]);
    if (!f.open(QIODevice::ReadOnly)) {
        printError("cannot read " + args[1]);
        return 2;
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parse);
    if (!doc.isArray()) {
        printError(args[1] + ": a JSON array of {\"tool\": ..., \"arguments\": {...}} (" + parse.errorString() + ")");
        return 2;
    }
    std::vector<std::pair<QString, QJsonObject>> calls;
    for (const QJsonValue& v : doc.array()) calls.push_back({v.toObject()["tool"].toString(), v.toObject()["arguments"].toObject()});
    const QString out = args.indexOf("--out") >= 0 && args.indexOf("--out") + 1 < args.size() ? args[args.indexOf("--out") + 1] : QString();
    if (isStudyFile(args[0])) return runOnFile(args[0], calls, out);
    const int port = portOf(args[0]);
    if (port <= 0) {
        printError(QString("%1: not an open Cadeos nor a study file.").arg(args[0]));
        return 2;
    }
    int images = 0;
    for (const auto& [tool, arguments] : calls) {
        QString error;
        const QJsonObject answer = callTool(port, tool, arguments, error);
        if (answer.isEmpty()) {
            printError(error);
            return 1;
        }
        if (const int code = printAnswer(answer, out, images); code != 0) return code;
    }
    return 0;
}

}  // namespace

bool runCommandLine(int argc, char** argv, int& exitCode) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    if (args.isEmpty()) return false;
    const QString first = args.first();
    static const QStringList ours{"-h", "--help", "-?", "--agent-guide", "--list", "--read", "--call", "--batch"};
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
    } else if (first == "--batch") {
        exitCode = batch(args.mid(1));
    } else {
        exitCode = call(args.mid(1));
    }
    return true;
}
