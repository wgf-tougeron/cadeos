#include <cstdio>
#include "MeshExport.h"
#include "AdaptiveMesh.h"
#include <BRepAdaptor_Curve.hxx>
#include <GCPnts_TangentialDeflection.hxx>

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <IMeshTools_Parameters.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <QFile>
#include <QFileInfo>
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <unordered_map>
#include <vector>

namespace meshexport {

namespace {

struct Mesh {
    std::vector<gp_Pnt> nodes;              // merged
    std::vector<std::array<int, 3>> tris;   // oriented like the faces
    std::vector<std::pair<int, int>> faceTris;  // per face: first triangle, count
    std::vector<std::vector<int>> lines;   // edges outside faces, as polylines (VTK)
    std::vector<int> points;               // vertices outside edges (VTK)
};

/// The size of a shape: its bounding box diagonal.
double sizeOf(const TopoDS_Shape& shape) {
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    if (box.IsVoid()) return 1;
    return std::sqrt(box.SquareExtent());
}

/// Meshes a copy of the shape and gathers its triangles; nodes on shared edges
/// (identical coordinates in the faces' triangulations) are merged.
bool meshOf(const TopoDS_Shape& source, const Settings& settings, Mesh& mesh, Report& report, QString* error,
            const Progress& progress) {
    double deflection = settings.deflection, angleDeg = settings.angleDeg;
    if (!settings.absolute) levelValues(source, settings.level, deflection, angleDeg);
    if (!(deflection > 0)) {
        if (error) *error = "The deflection must be positive.";
        return false;
    }
    const TopoDS_Shape& shape = source;
    adaptivemesh::Options options;
    options.tolerance = deflection;
    options.progress = progress;
    adaptivemesh::Result result;
    std::string message;
    if (!adaptivemesh::mesh(shape, options, result, &message)) {
        report.cancelled = result.cancelled;
        if (error) *error = result.cancelled ? QString("Cancelled.") : QString::fromStdString(message);
        return false;
    }
    for (const std::string& w : result.warnings) report.warnings << QString::fromStdString(w);
    mesh.nodes = std::move(result.nodes);
    int faceIndex = 0;
    for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next(), ++faceIndex) {
        const int first = int(mesh.tris.size());
        const auto& tris = result.faces[faceIndex].triangles;
        if (!tris.empty()) ++report.faces;
        const bool reversed = e.Current().Orientation() == TopAbs_REVERSED;
        for (std::array<int, 3> v : tris) {
            if (reversed) std::swap(v[1], v[2]);
            const gp_Vec n = gp_Vec(mesh.nodes[v[0]], mesh.nodes[v[1]]).Crossed(gp_Vec(mesh.nodes[v[0]], mesh.nodes[v[2]]));
            if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2] || n.Magnitude() <= 1e-24) {
                ++report.degenerate;  // zero area (at a pole): dropped
                continue;
            }
            mesh.tris.push_back(v);
        }
        mesh.faceTris.push_back({first, int(mesh.tris.size()) - first});
    }
    report.triangles = int(mesh.tris.size());
    mesh.lines = std::move(result.lines);
    mesh.points = std::move(result.points);
    if (mesh.tris.empty() && mesh.lines.empty() && mesh.points.empty()) {
        if (error) *error = "Nothing to mesh.";
        return false;
    }
    // Watertightness of the closed shells (solids are made of them): every
    // triangle edge must have two triangles.
    std::map<const TopoDS_TShape*, int> faceNumber;
    {
        int k = 0;
        for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) faceNumber.emplace(e.Current().TShape().get(), k++);
    }
    for (TopExp_Explorer s(shape, TopAbs_SHELL); s.More(); s.Next()) {
        if (!BRep_Tool::IsClosed(s.Current())) continue;
        std::map<std::pair<int, int>, int> uses;
        for (TopExp_Explorer f(s.Current(), TopAbs_FACE); f.More(); f.Next()) {
            const auto found = faceNumber.find(f.Current().TShape().get());
            if (found == faceNumber.end()) continue;
            const auto [first, count] = mesh.faceTris[found->second];
            for (int t = first; t < first + count; ++t)
                for (int k = 0; k < 3; ++k) {
                    const int a = mesh.tris[t][k], b = mesh.tris[t][(k + 1) % 3];
                    ++uses[{std::min(a, b), std::max(a, b)}];
                }
        }
        for (const auto& [edge, count] : uses)
            if (count == 1) ++report.openEdges;
    }
    return true;
}

void putFloatLE(QByteArray& out, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    for (int k = 0; k < 4; ++k) out.append(char((bits >> (8 * k)) & 0xff));
}
void putUInt32LE(QByteArray& out, uint32_t v) {
    for (int k = 0; k < 4; ++k) out.append(char((v >> (8 * k)) & 0xff));
}
void putFloatBE(QByteArray& out, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    for (int k = 3; k >= 0; --k) out.append(char((bits >> (8 * k)) & 0xff));
}
void putInt32BE(QByteArray& out, int32_t v) {
    const uint32_t u = uint32_t(v);
    for (int k = 3; k >= 0; --k) out.append(char((u >> (8 * k)) & 0xff));
}

QByteArray stl(const Mesh& mesh, const QString& name, bool ascii, double scale) {
    QByteArray out;
    auto normal = [&](const std::array<int, 3>& t) {
        gp_Vec n = gp_Vec(mesh.nodes[t[0]], mesh.nodes[t[1]]).Crossed(gp_Vec(mesh.nodes[t[0]], mesh.nodes[t[2]]));
        return n.Divided(n.Magnitude());
    };
    if (ascii) {
        const QByteArray solid = name.toUtf8().replace(' ', '_');
        out += "solid " + solid + "\n";
        for (const auto& t : mesh.tris) {
            const gp_Vec n = normal(t);
            out += QString("  facet normal %1 %2 %3\n    outer loop\n").arg(n.X(), 0, 'e', 9).arg(n.Y(), 0, 'e', 9).arg(n.Z(), 0, 'e', 9).toUtf8();
            for (int k = 0; k < 3; ++k) {
                const gp_Pnt& p = mesh.nodes[t[k]];
                out += QString("      vertex %1 %2 %3\n").arg(p.X() * scale, 0, 'e', 9).arg(p.Y() * scale, 0, 'e', 9).arg(p.Z() * scale, 0, 'e', 9).toUtf8();
            }
            out += "    endloop\n  endfacet\n";
        }
        out += "endsolid " + solid + "\n";
        return out;
    }
    QByteArray header = QString("Cadeos STL: %1").arg(name).toUtf8().left(80);
    header.append(QByteArray(80 - header.size(), ' '));
    out += header;
    putUInt32LE(out, uint32_t(mesh.tris.size()));
    for (const auto& t : mesh.tris) {
        const gp_Vec n = normal(t);
        putFloatLE(out, float(n.X()));
        putFloatLE(out, float(n.Y()));
        putFloatLE(out, float(n.Z()));
        for (int k = 0; k < 3; ++k) {
            const gp_Pnt& p = mesh.nodes[t[k]];
            putFloatLE(out, float(p.X() * scale));
            putFloatLE(out, float(p.Y() * scale));
            putFloatLE(out, float(p.Z() * scale));
        }
        out.append(2, '\0');  // attribute byte count
    }
    return out;
}

/// Wavefront OBJ (text, issue 197): vertices, triangles, polylines (l), lone points (p); indices from 1.
QByteArray obj(const Mesh& mesh, const QString& name, double scale) {
    QByteArray out;
    out += "# Cadeos\n";
    out += "o " + name.toUtf8().replace('\n', ' ') + "\n";
    char line[128];
    for (const gp_Pnt& p : mesh.nodes) {
        std::snprintf(line, sizeof line, "v %.10g %.10g %.10g\n", p.X() * scale, p.Y() * scale, p.Z() * scale);
        out += line;
    }
    for (const auto& t : mesh.tris) {
        std::snprintf(line, sizeof line, "f %d %d %d\n", t[0] + 1, t[1] + 1, t[2] + 1);
        out += line;
    }
    for (const auto& polyline : mesh.lines) {
        if (polyline.size() < 2) continue;
        out += "l";
        for (int i : polyline) out += " " + QByteArray::number(i + 1);
        out += "\n";
    }
    if (!mesh.points.empty()) {
        out += "p";
        for (int i : mesh.points) out += " " + QByteArray::number(i + 1);
        out += "\n";
    }
    return out;
}

QByteArray vtk(const Mesh& mesh, const QString& name, bool ascii, double scale) {
    QByteArray out;
    out += "# vtk DataFile Version 3.0\n";
    out += name.toUtf8().left(255).replace('\n', ' ') + "\n";
    out += ascii ? "ASCII\n" : "BINARY\n";
    out += "DATASET POLYDATA\n";
    out += QString("POINTS %1 %2\n").arg(mesh.nodes.size()).arg(ascii ? "double" : "float").toUtf8();
    for (const gp_Pnt& p : mesh.nodes) {
        if (ascii) {
            out += QString("%1 %2 %3\n").arg(p.X() * scale, 0, 'g', 17).arg(p.Y() * scale, 0, 'g', 17).arg(p.Z() * scale, 0, 'g', 17).toUtf8();
        } else {
            putFloatBE(out, float(p.X() * scale));
            putFloatBE(out, float(p.Y() * scale));
            putFloatBE(out, float(p.Z() * scale));
        }
    }
    if (!ascii) out += "\n";
    auto cells = [&](const char* keyword, const std::vector<std::vector<int>>& list) {
        size_t size = 0;
        for (const auto& c : list) size += c.size() + 1;
        out += QString("%1 %2 %3\n").arg(keyword).arg(list.size()).arg(size).toUtf8();
        for (const auto& c : list) {
            if (ascii) {
                QStringList numbers{QString::number(c.size())};
                for (int i : c) numbers << QString::number(i);
                out += numbers.join(' ').toUtf8() + "\n";
            } else {
                putInt32BE(out, int(c.size()));
                for (int i : c) putInt32BE(out, i);
            }
        }
        if (!ascii) out += "\n";
    };
    if (!mesh.points.empty()) {
        std::vector<std::vector<int>> vertices;
        for (int i : mesh.points) vertices.push_back({i});
        cells("VERTICES", vertices);
    }
    if (!mesh.lines.empty()) cells("LINES", mesh.lines);
    if (mesh.tris.empty()) return out;
    out += QString("POLYGONS %1 %2\n").arg(mesh.tris.size()).arg(mesh.tris.size() * 4).toUtf8();
    for (const auto& t : mesh.tris) {
        if (ascii) {
            out += QString("3 %1 %2 %3\n").arg(t[0]).arg(t[1]).arg(t[2]).toUtf8();
        } else {
            putInt32BE(out, 3);
            for (int k = 0; k < 3; ++k) putInt32BE(out, t[k]);
        }
    }
    if (!ascii) out += "\n";
    return out;
}

}  // namespace

void levelValues(const TopoDS_Shape& shape, double level, double& deflection, double& angleDeg) {
    const double coef = std::pow(10.0, -level);
    deflection = coef * sizeOf(shape);
    // Like the display precision: 20 degrees at the coefficient 0.001, finer
    // with finer levels (1 to 60 degrees).
    angleDeg = std::clamp(20.0 * std::sqrt(coef / 0.001), 1.0, 60.0);
}

namespace {
/// The edges as separate straight segments, each with its own two points (lone points kept).
Mesh segmentsOf(const Mesh& mesh) {
    Mesh out;
    for (const auto& polyline : mesh.lines)
        for (size_t k = 1; k < polyline.size(); ++k) {
            const int a = int(out.nodes.size());
            out.nodes.push_back(mesh.nodes[size_t(polyline[k - 1])]);
            out.nodes.push_back(mesh.nodes[size_t(polyline[k])]);
            out.lines.push_back({a, a + 1});
        }
    for (int i : mesh.points) {
        out.points.push_back(int(out.nodes.size()));
        out.nodes.push_back(mesh.nodes[size_t(i)]);
    }
    return out;
}

bool writeFile(const QString& path, Format format, const Mesh& mesh, bool ascii, double scale, QString* error) {
    const QString name = QFileInfo(path).completeBaseName();
    const QByteArray data = format == Format::Stl           ? stl(mesh, name, ascii, scale)
                            : format == Format::Obj         ? obj(mesh, name, scale)
                            : format == Format::VtkSegments ? vtk(segmentsOf(mesh), name, ascii, scale)
                                                            : vtk(mesh, name, ascii, scale);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        if (error) *error = "Cannot write " + path + ": " + file.errorString();
        return false;
    }
    return true;
}
}  // namespace

bool write(const QString& path, Format format, const TopoDS_Shape& shape, const Settings& settings, bool ascii,
           double scale, Report& report, QString* error, const Progress& progress) {
    report = Report();
    if (shape.IsNull()) {
        if (error) *error = "Nothing to write.";
        return false;
    }
    Mesh mesh;
    if (!meshOf(shape, settings, mesh, report, error, progress)) return false;
    if (format == Format::Stl && mesh.tris.empty()) {
        if (error) *error = "STL holds triangles only (no faces here).";
        return false;
    }
    return writeFile(path, format, mesh, ascii, scale, error);
}

bool writeTriangles(const QString& path, Format format, const Triangles& source, bool ascii, double scale,
                    Report& report, QString* error) {
    report = Report();
    Mesh mesh;
    std::map<std::array<double, 3>, int> merged;  // identical coordinates: one node
    std::vector<int> index(source.nodes.size());
    for (size_t i = 0; i < source.nodes.size(); ++i) {
        const gp_Pnt& p = source.nodes[i];
        const auto [it, added] = merged.emplace(std::array<double, 3>{p.X(), p.Y(), p.Z()}, int(mesh.nodes.size()));
        if (added) mesh.nodes.push_back(p);
        index[i] = it->second;
    }
    std::map<std::pair<int, int>, int> uses;
    for (std::array<int, 3> v : source.triangles) {
        for (int& k : v) k = index[size_t(k)];
        const gp_Vec n = gp_Vec(mesh.nodes[v[0]], mesh.nodes[v[1]]).Crossed(gp_Vec(mesh.nodes[v[0]], mesh.nodes[v[2]]));
        if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2] || n.Magnitude() <= 1e-24) {
            ++report.degenerate;
            continue;
        }
        {  // needle-like: the longest side over the height on it
            double longest = 0;
            for (int k = 0; k < 3; ++k) longest = std::max(longest, mesh.nodes[v[k]].Distance(mesh.nodes[v[(k + 1) % 3]]));
            const double height = n.Magnitude() / std::max(longest, 1e-300);
            if (longest / std::max(height, 1e-300) > 1e6) ++report.needles;
        }
        mesh.tris.push_back(v);
        for (int k = 0; k < 3; ++k) ++uses[{std::min(v[k], v[(k + 1) % 3]), std::max(v[k], v[(k + 1) % 3])}];
    }
    for (const auto& [edge, count] : uses)
        if (count == 1) ++report.openEdges;
    for (const auto& line : source.lines) {
        std::vector<int> l;
        for (int k : line) l.push_back(index[size_t(k)]);
        mesh.lines.push_back(std::move(l));
    }
    report.triangles = int(mesh.tris.size());
    if (format == Format::Stl && mesh.tris.empty()) {
        if (error) *error = "STL holds triangles only (no faces here).";
        return false;
    }
    return writeFile(path, format, mesh, ascii, scale, error);
}

}  // namespace meshexport
