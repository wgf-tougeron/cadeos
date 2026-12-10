#include "Archive.h"

#include <QByteArray>
#include <QDateTime>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <array>
#include <cstdint>

namespace archive {

namespace {

uint32_t crc32(const QByteArray& data) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (const char b : data) c = table[(c ^ uint8_t(b)) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

/// Raw deflate data (qCompress: 4 bytes of size, a 2-byte zlib header, the
/// deflate stream, a 4-byte Adler-32).
QByteArray deflate(const QByteArray& data) {
    const QByteArray z = qCompress(data, 9);
    return z.mid(6, z.size() - 6 - 4);
}

QString entryName(const QString& path, const QString& base) {
    return base.isEmpty() ? QFileInfo(path).fileName() : QDir(base).relativeFilePath(path);
}
void put16(QByteArray& out, uint16_t v) {
    out.append(char(v & 0xff));
    out.append(char(v >> 8));
}
void put32(QByteArray& out, uint32_t v) {
    for (int k = 0; k < 4; ++k) out.append(char((v >> (8 * k)) & 0xff));
}

bool zip(QFile& file, const QStringList& files, QString* error, const QString& base) {
    QByteArray central;
    uint32_t offset = 0;
    const QDateTime now = QDateTime::currentDateTime();
    const uint16_t dosTime = uint16_t((now.time().hour() << 11) | (now.time().minute() << 5) | (now.time().second() / 2));
    const uint16_t dosDate = uint16_t(((now.date().year() - 1980) << 9) | (now.date().month() << 5) | now.date().day());
    for (const QString& path : files) {
        QFile in(path);
        if (!in.open(QIODevice::ReadOnly)) {
            if (error) *error = "Cannot read " + path;
            return false;
        }
        const QByteArray data = in.readAll();
        const QByteArray name = entryName(path, base).toUtf8();
        const QByteArray packed = deflate(data);
        const uint32_t crc = crc32(data);
        QByteArray local;
        put32(local, 0x04034b50);
        put16(local, 20);       // version needed
        put16(local, 0x0800);   // UTF-8 names
        put16(local, 8);        // deflate
        put16(local, dosTime);
        put16(local, dosDate);
        put32(local, crc);
        put32(local, uint32_t(packed.size()));
        put32(local, uint32_t(data.size()));
        put16(local, uint16_t(name.size()));
        put16(local, 0);
        local += name;
        if (file.write(local) != local.size() || file.write(packed) != packed.size()) {
            if (error) *error = file.errorString();
            return false;
        }
        put32(central, 0x02014b50);
        put16(central, 20);     // version made by
        put16(central, 20);
        put16(central, 0x0800);
        put16(central, 8);
        put16(central, dosTime);
        put16(central, dosDate);
        put32(central, crc);
        put32(central, uint32_t(packed.size()));
        put32(central, uint32_t(data.size()));
        put16(central, uint16_t(name.size()));
        put16(central, 0);      // extra
        put16(central, 0);      // comment
        put16(central, 0);      // disk
        put16(central, 0);      // internal attributes
        put32(central, 0644u << 16);  // external attributes (Unix rights)
        put32(central, offset);
        central += name;
        offset += uint32_t(local.size() + packed.size());
    }
    QByteArray end;
    put32(end, 0x06054b50);
    put16(end, 0);
    put16(end, 0);
    put16(end, uint16_t(files.size()));
    put16(end, uint16_t(files.size()));
    put32(end, uint32_t(central.size()));
    put32(end, offset);
    put16(end, 0);
    if (file.write(central) != central.size() || file.write(end) != end.size()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

/// A tar header field: octal, NUL-terminated, in `size` bytes.
void octal(QByteArray& header, int at, int size, qint64 value) {
    const QByteArray digits = QByteArray::number(value, 8).rightJustified(size - 1, '0');
    header.replace(at, size - 1, digits);
    header[at + size - 1] = '\0';
}

bool writeGzip(QFile& file, const QByteArray& data, QString* error);

bool tarGz(QFile& file, const QStringList& files, QString* error, const QString& base) {
    QByteArray tar;
    for (const QString& path : files) {
        QFile in(path);
        if (!in.open(QIODevice::ReadOnly)) {
            if (error) *error = "Cannot read " + path;
            return false;
        }
        const QByteArray data = in.readAll();
        QByteArray header(512, '\0');
        const QByteArray name = entryName(path, base).toUtf8().left(99);
        header.replace(0, name.size(), name);
        octal(header, 100, 8, 0644);   // mode
        octal(header, 108, 8, 0);      // uid
        octal(header, 116, 8, 0);      // gid
        octal(header, 124, 12, data.size());
        octal(header, 136, 12, QDateTime::currentSecsSinceEpoch());
        header[156] = '0';             // a regular file
        header.replace(257, 6, QByteArray("ustar\0", 6));
        header.replace(263, 2, "00");
        header.replace(148, 8, QByteArray(8, ' '));  // checksum: computed with spaces
        unsigned sum = 0;
        for (const char b : header) sum += uint8_t(b);
        octal(header, 148, 7, sum);
        header[155] = ' ';
        tar += header;
        tar += data;
        tar += QByteArray((512 - data.size() % 512) % 512, '\0');
    }
    tar += QByteArray(1024, '\0');  // end of the archive
    return writeGzip(file, tar, error);
}

/// gzip: header, raw deflate data, CRC-32, size.
bool writeGzip(QFile& file, const QByteArray& tar, QString* error) {
    QByteArray gz;
    gz.append(char(0x1f));
    gz.append(char(0x8b));
    gz.append(char(8));  // deflate
    gz.append(char(0));  // flags
    put32(gz, uint32_t(QDateTime::currentSecsSinceEpoch()));
    gz.append(char(2));  // best compression
    gz.append(char(3));  // Unix
    gz += deflate(tar);
    put32(gz, crc32(tar));
    put32(gz, uint32_t(tar.size()));
    if (file.write(gz) != gz.size()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

}  // namespace

QString suffix(Kind kind) {
    return kind == Kind::Zip ? ".zip" : kind == Kind::TarGz ? ".tar.gz" : kind == Kind::Gz ? ".gz" : QString();
}

bool write(const QString& archivePath, Kind kind, const QStringList& files, QString* error, const QString& base) {
    QFile file(archivePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = "Cannot write " + archivePath + ": " + file.errorString();
        return false;
    }
    bool ok = false;
    if (kind == Kind::Gz) {  // one file, compressed as it is
        QFile in(files.value(0));
        if (files.size() != 1 || !in.open(QIODevice::ReadOnly)) {
            if (error) *error = files.size() != 1 ? QString(".gz holds one file only.") : "Cannot read " + files.value(0);
        } else {
            ok = writeGzip(file, in.readAll(), error);
        }
    } else {
        ok = kind == Kind::Zip ? zip(file, files, error, base) : tarGz(file, files, error, base);
    }
    file.close();
    if (!ok) file.remove();
    return ok;
}

}  // namespace archive
