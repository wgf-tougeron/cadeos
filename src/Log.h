// Diagnostic log: one timestamped line per event, on the terminal (stderr) and
// in a file (development mode: cadeos.log next to the dev study, emptied at
// each start). For now: mouse clicks, selection, selection modes, operations
// and the New point "On click" probe.
#pragma once

#include <QElapsedTimer>
#include <QString>

namespace dlog {
/// Starts writing to this file too (emptied); empty: terminal only.
void open(const QString& path);
/// Everything the terminal shows (stdout, stderr: these lines, Qt's and OpenCascade's messages) written on the fly
/// to this file too (emptied), and a crash's signal and backtrace (issue 215). Replaces open().
void capture(const QString& path);
/// The log file renamed (moved), writing on in it (the study saved under a name: its log follows, issue 215).
void moveTo(const QString& path);
QString path();
void write(const QString& category, const QString& message);

/// Times a call: logged ("time") when it lasts 50 ms or more, indented by how
/// deep it is in other timed calls, so that what makes the interface slow shows.
class SlowCall {
public:
    explicit SlowCall(const char* what);
    ~SlowCall();
private:
    const char* myWhat;
    QElapsedTimer myTimer;
    int myDepth;
};
}  // namespace dlog

#define DLOG_SLOW_CAT2(a, b) a##b
#define DLOG_SLOW_CAT(a, b) DLOG_SLOW_CAT2(a, b)
/// In a function: logged if it takes 50 ms or more.
#define DLOG_SLOW(what) dlog::SlowCall DLOG_SLOW_CAT(slowCall, __LINE__)(what)
