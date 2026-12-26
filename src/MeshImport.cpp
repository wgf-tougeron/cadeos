#include "MeshImport.h"

#include "MeshView.h"

#include <Poly_Triangulation.hxx>

#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QRegularExpression>
#include <QStringList>
#include <QTextStream>

#include <array>
#include <cstring>
#include <map>
#include <vector>

namespace meshimport {

namespace {

struct Data {
    std::vector<std::array<double, 3>> nodes;
    std::vector<std::array<int, 3>> triangles;       // node indices from 0
    std::vector<std::vector<int>> lines;              // polylines: node indices
};

bool fail(QString* error, const QString& why) {
    if (error) *error = why;
    return false;
}

/// Nodes at the same place made one (STL repeats them for each triangle).
void mergeNodes(Data& d) {
    std::map<std::array<double, 3>, int> seen;
    std::vector<int> map(d.nodes.size());
    std::vector<std::array<double, 3>> kept;
    for (size_t i = 0; i < d.nodes.size(); ++i) {
        const auto [it, added] = seen.emplace(d.nodes[i], int(kept.size()));
        if (added) kept.push_back(d.nodes[i]);
        map[i] = it->second;
    }
    for (auto& t : d.triangles)
        for (int& k : t) k = map[size_t(k)];
    for (auto& l : d.lines)
        for (int& k : l) k = map[size_t(k)];
    d.nodes = std::move(kept);
}

bool readStl(const QByteArray& bytes, Data& d, QString* error) {
    // Binary: 80 bytes of header, a count, 50 bytes per triangle (normal, 3 vertices, attribute).
    if (bytes.size() >= 84) {
        quint32 count = 0;
        std::memcpy(&count, bytes.constData() + 80, 4);
        if (qint64(84) + qint64(count) * 50 == bytes.size()) {
            for (quint32 i = 0; i < count; ++i) {
                const char* t = bytes.constData() + 84 + qint64(i) * 50 + 12;
                std::array<int, 3> tri{};
                for (int k = 0; k < 3; ++k) {
                    float xyz[3];
                    std::memcpy(xyz, t + 12 * k, 12);
                    tri[size_t(k)] = int(d.nodes.size());
                    d.nodes.push_back({xyz[0], xyz[1], xyz[2]});
                }
                d.triangles.push_back(tri);
            }
            mergeNodes(d);
            return true;
        }
    }
    // ASCII: "vertex x y z", three per facet.
    QTextStream in(bytes);
    std::vector<int> facet;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith("vertex", Qt::CaseInsensitive)) {
            const QStringList w = line.split(' ', Qt::SkipEmptyParts);
            if (w.size() < 4) return fail(error, "a vertex line without three coordinates");
            facet.push_back(int(d.nodes.size()));
            d.nodes.push_back({w[1].toDouble(), w[2].toDouble(), w[3].toDouble()});
        } else if (line.startsWith("endfacet", Qt::CaseInsensitive)) {
            for (size_t k = 1; k + 1 < facet.size(); ++k) d.triangles.push_back({facet[0], facet[k], facet[k + 1]});
            facet.clear();
        }
    }
    if (d.triangles.empty()) return fail(error, "no triangle (not an STL file?)");
    mergeNodes(d);
    return true;
}

/// VTK legacy: the header, then sections; the numbers as text (ASCII) or big-endian binary.
bool readVtk(const QByteArray& bytes, Data& d, QString* error) {
    qint64 pos = 0;
    auto line = [&]() -> QByteArray {
        const qint64 end = bytes.indexOf('\n', pos);
        const QByteArray l = bytes.mid(pos, (end < 0 ? bytes.size() : end) - pos).trimmed();
        pos = end < 0 ? bytes.size() : end + 1;
        return l;
    };
    if (!line().startsWith("# vtk")) return fail(error, "not a VTK file (no \"# vtk\" header)");
    line();  // title
    const bool binary = line().toUpper().startsWith("BINARY");
    // Numbers: the next n of the given type.
    QByteArray tokens;  // (ASCII: a buffer of words)
    QStringList words;
    int word = 0;
    auto nextWord = [&]() -> QString {
        while (word >= words.size()) {
            if (pos >= bytes.size()) return QString();
            words = QString::fromLatin1(line()).split(' ', Qt::SkipEmptyParts);
            word = 0;
        }
        return words[word++];
    };
    auto numbers = [&](qint64 n, const QByteArray& type, std::vector<double>& out) -> bool {
        out.clear();
        out.reserve(size_t(n));
        if (!binary) {
            for (qint64 i = 0; i < n; ++i) {
                const QString w = nextWord();
                if (w.isEmpty()) return false;
                out.push_back(w.toDouble());
            }
            return true;
        }
        const int size = type.startsWith("double") || type.startsWith("long") ? 8 : type.startsWith("short") ? 2 : 4;
        if (pos + n * size > bytes.size()) return false;
        for (qint64 i = 0; i < n; ++i) {
            unsigned char b[8];
            for (int k = 0; k < size; ++k) b[k] = uchar(bytes[pos + i * size + size - 1 - k]);  // big-endian
            double v = 0;
            if (type.startsWith("float")) {
                float f;
                std::memcpy(&f, b, 4);
                v = f;
            } else if (type.startsWith("double")) {
                std::memcpy(&v, b, 8);
            } else if (size == 8) {
                qint64 x;
                std::memcpy(&x, b, 8);
                v = double(x);
            } else if (size == 2) {
                qint16 x;
                std::memcpy(&x, b, 2);
                v = x;
            } else {
                qint32 x;
                std::memcpy(&x, b, 4);
                v = x;
            }
            out.push_back(v);
        }
        pos += n * size;
        if (pos < bytes.size() && bytes[pos] == '\n') ++pos;
        return true;
    };
    std::vector<double> values, types;
    std::vector<std::vector<int>> cells;
    bool grid = false;
    while (pos < bytes.size()) {
        words.clear();
        word = 0;
        const QList<QByteArray> head = line().simplified().split(' ');
        if (head.isEmpty() || head[0].isEmpty()) continue;
        const QByteArray key = head[0].toUpper();
        if (key == "DATASET") {
            grid = head.size() > 1 && head[1].toUpper() == "UNSTRUCTURED_GRID";
        } else if (key == "POINTS" && head.size() >= 3) {
            const qint64 n = head[1].toLongLong();
            if (!numbers(3 * n, head[2].toLower(), values)) return fail(error, "its points cannot be read");
            for (qint64 i = 0; i < n; ++i) d.nodes.push_back({values[size_t(3 * i)], values[size_t(3 * i + 1)], values[size_t(3 * i + 2)]});
        } else if ((key == "POLYGONS" || key == "TRIANGLE_STRIPS" || key == "LINES" || key == "CELLS") && head.size() >= 3) {
            const qint64 count = head[1].toLongLong(), size = head[2].toLongLong();
            if (!numbers(size, "int", values)) return fail(error, "its " + QString::fromLatin1(key).toLower() + " cannot be read");
            size_t k = 0;
            for (qint64 c = 0; c < count && k < values.size(); ++c) {
                const int m = int(values[k++]);
                std::vector<int> ids;
                for (int j = 0; j < m && k < values.size(); ++j) ids.push_back(int(values[k++]));
                if (key == "POLYGONS")
                    for (size_t j = 1; j + 1 < ids.size(); ++j) d.triangles.push_back({ids[0], ids[j], ids[j + 1]});
                else if (key == "TRIANGLE_STRIPS")
                    for (size_t j = 0; j + 2 < ids.size(); ++j)
                        d.triangles.push_back(j % 2 ? std::array<int, 3>{ids[j + 1], ids[j], ids[j + 2]} : std::array<int, 3>{ids[j], ids[j + 1], ids[j + 2]});
                else if (key == "LINES")
                    d.lines.push_back(ids);
                else
                    cells.push_back(ids);
            }
        } else if (key == "CELL_TYPES" && head.size() >= 2) {
            if (!numbers(head[1].toLongLong(), "int", types)) return fail(error, "its cell types cannot be read");
        } else if (key == "VERTICES") {
            const qint64 size = head.size() >= 3 ? head[2].toLongLong() : 0;
            if (!numbers(size, "int", values)) return fail(error, "its vertices cannot be read");
        } else if (key == "POINT_DATA" || key == "CELL_DATA") {
            break;  // (fields: not read)
        }
    }
    // An unstructured grid: its triangles (5), polygons (7), quads (9), lines / polylines (3, 4).
    if (grid)
        for (size_t c = 0; c < cells.size() && c < types.size(); ++c) {
            const int t = int(types[c]);
            const auto& ids = cells[c];
            if ((t == 5 || t == 7 || t == 9) && ids.size() >= 3)
                for (size_t j = 1; j + 1 < ids.size(); ++j) d.triangles.push_back({ids[0], ids[j], ids[j + 1]});
            else if ((t == 3 || t == 4) && ids.size() >= 2)
                d.lines.push_back(ids);
        }
    for (const auto& t : d.triangles)
        for (int k : t)
            if (k < 0 || k >= int(d.nodes.size())) return fail(error, "a cell refers to a point it does not have");
    for (const auto& l : d.lines)
        for (int k : l)
            if (k < 0 || k >= int(d.nodes.size())) return fail(error, "a line refers to a point it does not have");
    if (d.triangles.empty() && d.lines.empty()) return fail(error, "no triangle, polygon or line in it");
    return true;
}

/// Wavefront OBJ: "v x y z" nodes, "f a b c ..." faces (fanned; "a/t/n" forms; negative = from the end),
/// "l a b ..." polylines.
bool readObj(const QByteArray& bytes, Data& d, QString* error) {
    QTextStream in(bytes);
    auto index = [&](const QString& word, int* out) {
        bool ok = false;
        int k = word.section('/', 0, 0).toInt(&ok);
        if (!ok || k == 0) return false;
        k = k > 0 ? k - 1 : int(d.nodes.size()) + k;
        *out = k;
        return true;
    };
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        const QStringList w = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (w.isEmpty()) continue;
        if (w[0] == "v") {
            if (w.size() < 4) return fail(error, "a vertex line without three coordinates");
            d.nodes.push_back({w[1].toDouble(), w[2].toDouble(), w[3].toDouble()});
        } else if (w[0] == "f" || w[0] == "l") {
            std::vector<int> ids;
            for (int i = 1; i < w.size(); ++i) {
                int k = 0;
                if (!index(w[i], &k)) return fail(error, "a face or line with a wrong vertex number");
                ids.push_back(k);
            }
            if (w[0] == "f" && ids.size() >= 3)
                for (size_t j = 1; j + 1 < ids.size(); ++j) d.triangles.push_back({ids[0], ids[j], ids[j + 1]});
            else if (w[0] == "l" && ids.size() >= 2)
                d.lines.push_back(ids);
        }
    }
    for (const auto& t : d.triangles)
        for (int k : t)
            if (k < 0 || k >= int(d.nodes.size())) return fail(error, "a face refers to a vertex it does not have");
    for (const auto& l : d.lines)
        for (int k : l)
            if (k < 0 || k >= int(d.nodes.size())) return fail(error, "a line refers to a vertex it does not have");
    if (d.triangles.empty() && d.lines.empty()) return fail(error, "no face or line in it");
    return true;
}

}  // namespace

QByteArray read(const QString& path, QString* error, int* triangles) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        fail(error, "cannot be read");
        return QByteArray();
    }
    const QByteArray bytes = f.readAll();
    Data d;
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool ok = suffix == "vtk"   ? readVtk(bytes, d, error)
                    : suffix == "obj" ? readObj(bytes, d, error)
                                      : readStl(bytes, d, error);
    if (!ok) return QByteArray();
    if (triangles) *triangles = int(d.triangles.size());
    // Cadeos's form: "CDM1", counts, nodes (doubles), triangles (int32), polylines (count, indices), compressed.
    QByteArray raw;
    QDataStream out(&raw, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("CDM1", 4);
    out << qint32(d.nodes.size()) << qint32(d.triangles.size()) << qint32(d.lines.size());
    for (const auto& n : d.nodes) out << n[0] << n[1] << n[2];
    for (const auto& t : d.triangles) out << qint32(t[0]) << qint32(t[1]) << qint32(t[2]);
    for (const auto& l : d.lines) {
        out << qint32(l.size());
        for (int k : l) out << qint32(k);
    }
    return qCompress(raw, 6);
}

std::shared_ptr<meshview::Mesh> toMesh(const QByteArray& data) {
    const QByteArray raw = qUncompress(data);
    if (raw.size() < 16 || !raw.startsWith("CDM1")) return nullptr;
    QDataStream in(raw);
    in.setByteOrder(QDataStream::LittleEndian);
    in.skipRawData(4);
    qint32 nodes = 0, triangles = 0, lines = 0;
    in >> nodes >> triangles >> lines;
    if (nodes < 0 || triangles < 0 || lines < 0) return nullptr;
    std::vector<gp_Pnt> points(static_cast<size_t>(nodes));
    for (auto& p : points) {
        double x, y, z;
        in >> x >> y >> z;
        p.SetCoord(x, y, z);
    }
    auto mesh = std::make_shared<meshview::Mesh>();
    if (triangles > 0) {
        Handle(Poly_Triangulation) t = new Poly_Triangulation(nodes, triangles, Standard_False);
        for (int i = 0; i < nodes; ++i) t->SetNode(i + 1, points[size_t(i)]);
        for (int i = 0; i < triangles; ++i) {
            qint32 a, b, c;
            in >> a >> b >> c;
            t->SetTriangle(i + 1, Poly_Triangle(a + 1, b + 1, c + 1));
        }
        meshview::Mesh::Face face;
        face.triangulation = t;
        face.index = 1;
        mesh->faces.push_back(face);
    }
    for (int i = 0; i < lines; ++i) {
        qint32 n = 0;
        in >> n;
        std::vector<gp_Pnt> polyline;
        for (int k = 0; k < n; ++k) {
            qint32 index = 0;
            in >> index;
            if (index >= 0 && index < nodes) polyline.push_back(points[size_t(index)]);
        }
        mesh->edges.push_back(polyline);
        mesh->edgeIndices.push_back(0);
    }
    if (in.status() != QDataStream::Ok) return nullptr;
    mesh->nodes = nodes;
    mesh->triangles = triangles;
    mesh->faceCount = triangles > 0 ? 1 : 0;
    return mesh;
}

}  // namespace meshimport
