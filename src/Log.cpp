#include "Log.h"

#include <QDateTime>
#include <QFile>
#include <QTextStream>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <execinfo.h>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <thread>
#include <unistd.h>

namespace dlog {
namespace {
std::unique_ptr<QFile> gFile;
}

void open(const QString& path) {
    gFile.reset();
    if (path.isEmpty()) return;
    gFile = std::make_unique<QFile>(path);
    if (!gFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) gFile.reset();
}

namespace {
// capture(): the terminal's output goes through a pipe; a thread copies it to the terminal and to the log file.
std::atomic<int> gLogFd{-1};  // the log file (raw: written by the crash handler too)
int gTerminalFd = -1;         // the terminal (the original stderr)
std::mutex gLogMutex;         // the log file renamed meanwhile
QString gLogPath;

void copyLoop(int pipeFd) {
    char buffer[4096];
    for (;;) {
        const ssize_t n = ::read(pipeFd, buffer, sizeof buffer);
        if (n <= 0) break;
        if (gTerminalFd >= 0) (void)!::write(gTerminalFd, buffer, size_t(n));
        std::lock_guard<std::mutex> lock(gLogMutex);
        if (gLogFd >= 0) (void)!::write(gLogFd, buffer, size_t(n));
    }
}

void onCrash(int sig) {
    // Async-signal-safe only: write(), backtrace_symbols_fd().
    static const char header[] = "\n*** Cadeos crashed (signal ";
    char number[8];
    int len = 0;
    for (int v = sig; len < 6; v /= 10) {
        number[len++] = char('0' + v % 10);
        if (v < 10) break;
    }
    char text[64];
    int t = 0;
    for (const char* c = header; *c; ++c) text[t++] = *c;
    while (len > 0) text[t++] = number[--len];
    for (const char* c = "), backtrace:\n"; *c; ++c) text[t++] = *c;
    void* frames[64];
    const int count = backtrace(frames, 64);
    for (int fd : {int(gLogFd), gTerminalFd}) {
        if (fd < 0) continue;
        (void)!::write(fd, text, size_t(t));
        backtrace_symbols_fd(frames, count, fd);
    }
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}
}  // namespace

void capture(const QString& path) {
    if (gLogFd >= 0 || path.isEmpty()) return;
    const int fd = ::open(path.toLocal8Bit().constData(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) return;
    int pipeFds[2];
    if (::pipe(pipeFds) != 0) {
        ::close(fd);
        return;
    }
    gTerminalFd = ::dup(STDERR_FILENO);
    gLogFd = fd;
    gLogPath = path;
    std::fflush(stdout);
    std::fflush(stderr);
    ::dup2(pipeFds[1], STDOUT_FILENO);
    ::dup2(pipeFds[1], STDERR_FILENO);
    ::close(pipeFds[1]);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // (line by line: nothing waits in a buffer when it crashes)
    std::thread(copyLoop, pipeFds[0]).detach();
    for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) std::signal(sig, onCrash);
    gFile.reset();  // (open()'s file: the capture writes everything)
}

void moveTo(const QString& path) {
    if (gLogFd < 0 || path.isEmpty() || path == gLogPath) return;
    std::lock_guard<std::mutex> lock(gLogMutex);
    if (std::rename(gLogPath.toLocal8Bit().constData(), path.toLocal8Bit().constData()) == 0) gLogPath = path;
}

QString path() { return gLogPath; }

void write(const QString& category, const QString& message) {
    const QString line = QString("%1 [%2] %3\n")
                             .arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), category, message);
    const QByteArray bytes = line.toUtf8();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stderr);
    std::fflush(stderr);
    if (gFile) {
        gFile->write(bytes);
        gFile->flush();
    }
}

namespace {
int gSlowDepth = 0;
}

SlowCall::SlowCall(const char* what) : myWhat(what), myDepth(gSlowDepth++) {
    myTimer.start();
}

SlowCall::~SlowCall() {
    --gSlowDepth;
    const qint64 ms = myTimer.elapsed();
    if (ms >= 50) write("time", QString(myDepth * 2, ' ') + QString("%1: %2 ms").arg(myWhat).arg(ms));
}

}  // namespace dlog
