// Archives of exported files: .zip (deflate) and .tar.gz, written by Cadeos
// itself (zlib through Qt), no external program needed.
#pragma once

#include <QString>
#include <QStringList>

namespace archive {

enum class Kind { None, Zip, TarGz, Gz };  // Gz: one file only (name.stl.gz)

/// The extension of an archive kind (".zip", ".tar.gz", ".gz"; empty for None).
QString suffix(Kind kind);

/// Writes the files (paths) into an archive, each under its file name; false
/// with a message if it cannot.
/// `base`: entries named by their path relative to it (sub-folders kept); empty: by their file name.
bool write(const QString& archivePath, Kind kind, const QStringList& files, QString* error, const QString& base = {});

}  // namespace archive
