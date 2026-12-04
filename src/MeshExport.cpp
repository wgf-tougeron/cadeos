#include "MeshExport.h"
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
bool meshOf(const TopoDS_Shape& source, const Settings& settings, Mesh& mesh, Report& report, QString* error) {
    double deflection = settings.deflection, angleDeg = settings.angleDeg;
    if (!settings.absolute) levelValues(source, settings.level, deflection, angleDeg);
    if (!(deflection > 0) || !(angleDeg > 0)) {
        if (error) *error = "The deflection and the angle must be positive.";
        return false;
    }
    TopoDS_Shape shape;
    try {
        shape = BRepBuilderAPI_Copy(source, Standard_False).Shape();  // its own mesh, not the display's
        BRepTools::Clean(shape);
        IMeshTools_Parameters params;
        params.Deflection = deflection;
        params.Angle = angleDeg * M_PI / 180;
        params.DeflectionInterior = deflection;
        params.AngleInterior = angleDeg * M_PI / 180;
        params.Relative = Standard_False;
        params.InParallel = Standard_True;
        params.InternalVerticesMode = Standard_True;    // vertices inside the faces too
        params.ControlSurfaceDeflection = Standard_True;  // the deviation checked inside the faces
        params.MinSize = deflection * 0.1;               // no tiny triangles
        params.AllowQualityDecrease = Standard_False;
        BRepMesh_IncrementalMesh mesher(shape, params);
        if (!mesher.IsDone()) {
            if (error) *error = "The mesher failed.";
            return false;
        }
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("OpenCascade error while meshing: %1").arg(e.GetMessageString());
        return false;
    }
    // Node merging: identical coordinates (shared edges are discretized once).
    struct Key {
        double x, y, z;
        bool operator==(const Key& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct Hash {
        size_t operator()(const Key& k) const {
            const std::hash<double> h;
            return h(k.x) ^ (h(k.y) * 31) ^ (h(k.z) * 131);
        }
    };
    std::unordered_map<Key, int, Hash> index;
    auto nodeIndex = [&](const gp_Pnt& p) {
        const Key k{p.X(), p.Y(), p.Z()};
        auto [it, isNew] = index.emplace(k, int(mesh.nodes.size()));
        if (isNew) mesh.nodes.push_back(p);
        return it->second;
    };
    for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) {
        const TopoDS_Face face = TopoDS::Face(e.Current());
        TopLoc_Location location;
        const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, location);
        const int first = int(mesh.tris.size());
        if (tri.IsNull()) {
            mesh.faceTris.push_back({first, 0});
            continue;
        }
        ++report.faces;
        const gp_Trsf trsf = location.Transformation();
        std::vector<int> local(tri->NbNodes() + 1);
        for (int i = 1; i <= tri->NbNodes(); ++i) local[i] = nodeIndex(tri->Node(i).Transformed(trsf));
        const bool reversed = face.Orientation() == TopAbs_REVERSED;
        for (int t = 1; t <= tri->NbTriangles(); ++t) {
            int a, b, c;
            tri->Triangle(t).Get(a, b, c);
            std::array<int, 3> v{local[a], local[b], local[c]};
            if (reversed) std::swap(v[1], v[2]);
            const gp_Vec n = gp_Vec(mesh.nodes[v[0]], mesh.nodes[v[1]]).Crossed(gp_Vec(mesh.nodes[v[0]], mesh.nodes[v[2]]));
            if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2] || n.Magnitude() <= 1e-24) {
                ++report.degenerate;  // zero area: dropped
                continue;
            }
            mesh.tris.push_back(v);
        }
        mesh.faceTris.push_back({first, int(mesh.tris.size()) - first});
    }
    report.triangles = int(mesh.tris.size());
    // Edges outside faces (wires, edges: polylines with the same deflection and
    // angle), vertices outside edges (points): VTK writes them, STL cannot.
    for (TopExp_Explorer e(shape, TopAbs_EDGE, TopAbs_FACE); e.More(); e.Next()) {
        const TopoDS_Edge& edge = TopoDS::Edge(e.Current());
        if (BRep_Tool::Degenerated(edge)) continue;
        try {
            BRepAdaptor_Curve curve(edge);
            GCPnts_TangentialDeflection sampler(curve, angleDeg * M_PI / 180, deflection);
            std::vector<int> line;
            for (int i = 1; i <= sampler.NbPoints(); ++i) {
                const int n = nodeIndex(sampler.Value(i));
                if (line.empty() || line.back() != n) line.push_back(n);
            }
            if (line.size() >= 2) mesh.lines.push_back(line);
        } catch (const Standard_Failure&) {
        }
    }
    for (TopExp_Explorer v(shape, TopAbs_VERTEX, TopAbs_EDGE); v.More(); v.Next())
        mesh.points.push_back(nodeIndex(BRep_Tool::Pnt(TopoDS::Vertex(v.Current()))));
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

bool write(const QString& path, Format format, const TopoDS_Shape& shape, const Settings& settings, bool ascii,
           double scale, Report& report, QString* error) {
    report = Report();
    if (shape.IsNull()) {
        if (error) *error = "Nothing to write.";
        return false;
    }
    Mesh mesh;
    if (!meshOf(shape, settings, mesh, report, error)) return false;
    if (format == Format::Stl && mesh.tris.empty()) {
        if (error) *error = "STL holds triangles only (no faces here).";
        return false;
    }
    const QString name = QFileInfo(path).completeBaseName();
    const QByteArray data = format == Format::Stl ? stl(mesh, name, ascii, scale) : vtk(mesh, name, ascii, scale);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        if (error) *error = "Cannot write " + path + ": " + file.errorString();
        return false;
    }
    return true;
}

}  // namespace meshexport
