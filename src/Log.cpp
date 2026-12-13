#include "Log.h"

#include <QDateTime>
#include <QFile>
#include <QTextStream>
#include <cstdio>
#include <memory>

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
    if (ms >= 50) write("speed", QString(myDepth * 2, ' ') + QString("%1: %2 ms").arg(myWhat).arg(ms));
}

}  // namespace dlog
