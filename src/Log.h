// Diagnostic log: one timestamped line per event, on the terminal (stderr) and
// in a file (development mode: cadeos.log next to the dev study, emptied at
// each start). For now: mouse clicks, selection, selection modes, operations
// and the New point "On click" probe.
#pragma once

#include <QString>

namespace dlog {
/// Starts writing to this file too (emptied); empty: terminal only.
void open(const QString& path);
void write(const QString& category, const QString& message);
}  // namespace dlog
