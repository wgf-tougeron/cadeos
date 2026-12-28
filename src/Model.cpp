#include <map>
#include <QStringList>
#include "Model.h"
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopExp_Explorer.hxx>
#include <TopExp.hxx>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Circ.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax2.hxx>

// Conventions follow Salome GEOM:
//  - Point    : at the base point
//  - Vector   : from the base point, components DX, DY, DZ
//  - Box      : corner at the base point, dimensions DX, DY, DZ
//  - Cylinder : base center at the base point, Z axis
//  - Sphere   : center at the base point
//  - Cone     : base center at the base point, Z axis, radii R1 (bottom) / R2 (top)
//  - Torus    : center at the base point, Z axis

bool Part::isParametric() const {
    switch (kind) {
        case PrimKind::Point:
        case PrimKind::Vector:
        case PrimKind::Box:
        case PrimKind::Cylinder:
        case PrimKind::Sphere:
        case PrimKind::Cone:
        case PrimKind::Torus:
            return true;
        default:
            return false;
    }
}

TopoDS_Shape Part::buildShape() const {
    const gp_Pnt p(base[0], base[1], base[2]);
    const gp_Ax2 axis(p, gp::DZ());
    const auto& a = params;
    try {
        switch (kind) {
            case PrimKind::Point:
                return BRepBuilderAPI_MakeVertex(p).Shape();
            case PrimKind::Vector: {
                const gp_Vec v(a[0], a[1], a[2]);
                if (v.Magnitude() < 1e-9) return TopoDS_Shape();  // null vector
                return BRepBuilderAPI_MakeEdge(p, p.Translated(v)).Shape();
            }
            case PrimKind::Box:
                return BRepPrimAPI_MakeBox(p, a[0], a[1], a[2]).Shape();
            case PrimKind::Cylinder:
                return BRepPrimAPI_MakeCylinder(axis, a[0], a[1]).Shape();
            case PrimKind::Sphere:
                return BRepPrimAPI_MakeSphere(p, a[0]).Shape();
            case PrimKind::Cone:
                return BRepPrimAPI_MakeCone(axis, a[0], a[1], a[2]).Shape();
            case PrimKind::Torus:
                return BRepPrimAPI_MakeTorus(axis, a[0], a[1]).Shape();
            default:  // fixed geometry: built or imported
                return geometry;
        }
    } catch (const Standard_Failure&) {
        // Invalid parameters (e.g. a cone with R1 = R2 = 0): return a null shape.
    }
    return TopoDS_Shape();
}

std::map<int, int> Part::faceModes() const {
    std::map<int, int> modes;
    if (subDisplay.empty() || shape.IsNull()) return modes;
    TopTools_IndexedMapOfShape faces, solids;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    for (const auto& [key, mode] : subDisplay)  // solids first: a face's own mode wins
        if (key.first == TopAbs_SOLID && key.second >= 1 && key.second <= solids.Extent())
            for (TopExp_Explorer ex(solids(key.second), TopAbs_FACE); ex.More(); ex.Next())
                if (const int f = faces.FindIndex(ex.Current())) modes[f] = mode;
    for (const auto& [key, mode] : subDisplay)
        if (key.first == TopAbs_FACE && key.second >= 1 && key.second <= faces.Extent())
            modes[key.second] = mode;
    return modes;
}

std::map<int, double> Part::faceValues(const std::map<SubKey, double>& values) const {
    std::map<int, double> result;
    if (values.empty() || shape.IsNull()) return result;
    TopTools_IndexedMapOfShape faces, solids;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    for (const auto& [key, value] : values)  // solids first: a face's own value wins
        if (key.first == TopAbs_SOLID && key.second >= 1 && key.second <= solids.Extent())
            for (TopExp_Explorer ex(solids(key.second), TopAbs_FACE); ex.More(); ex.Next())
                if (const int f = faces.FindIndex(ex.Current())) result[f] = value;
    for (const auto& [key, value] : values)
        if (key.first == TopAbs_FACE && key.second >= 1 && key.second <= faces.Extent()) result[key.second] = value;
    return result;
}

Quantity_Color Part::faceColor(int faceIndex) const {
    auto rgb = [](quint32 c) {
        return Quantity_Color(((c >> 16) & 0xFF) / 255.0, ((c >> 8) & 0xFF) / 255.0, (c & 0xFF) / 255.0,
                              Quantity_TOC_sRGB);
    };
    if (auto it = subColors.find({TopAbs_FACE, faceIndex}); it != subColors.end()) return rgb(it->second);
    TopTools_IndexedMapOfShape faces, solids;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    for (const auto& [key, c] : subColors)
        if (key.first == TopAbs_SOLID && key.second >= 1 && key.second <= solids.Extent() &&
            faceIndex >= 1 && faceIndex <= faces.Extent())
            for (TopExp_Explorer ex(solids(key.second), TopAbs_FACE); ex.More(); ex.Next())
                if (ex.Current().IsSame(faces(faceIndex))) return rgb(c);
    return color;
}

TopoDS_Shape Part::displayShape() const {
    if (hasHiddenSubShapes() && !shape.IsNull()) {
        // The shape without its hidden faces: the visible faces, and the edges
        // and vertices outside faces. A face is hidden too when all the solids
        // holding it are hidden.
        TopTools_IndexedMapOfShape faces, faceEdges, edgeVertices, solids;
        TopExp::MapShapes(shape, TopAbs_FACE, faces);
        std::set<int> hiddenFaces = this->hiddenFaces;
        if (!hiddenSolids.empty()) {
            TopExp::MapShapes(shape, TopAbs_SOLID, solids);
            std::map<int, bool> allHidden;  // face index -> held by hidden solids only
            for (int s = 1; s <= solids.Extent(); ++s) {
                const bool hidden = hiddenSolids.count(s) > 0;
                for (TopExp_Explorer ex(solids(s), TopAbs_FACE); ex.More(); ex.Next()) {
                    const int f = faces.FindIndex(ex.Current());
                    auto it = allHidden.find(f);
                    allHidden[f] = (it == allHidden.end() ? true : it->second) && hidden;
                }
            }
            for (const auto& [f, hidden] : allHidden)
                if (hidden && f) hiddenFaces.insert(f);
        }
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (int i = 1; i <= faces.Extent(); ++i) {
            TopExp::MapShapes(faces(i), TopAbs_EDGE, faceEdges);
            if (!hiddenFaces.count(i)) builder.Add(compound, faces(i));
        }
        for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) {
            TopExp::MapShapes(ex.Current(), TopAbs_VERTEX, edgeVertices);
            if (!faceEdges.Contains(ex.Current())) builder.Add(compound, ex.Current());
        }
        for (TopExp_Explorer ex(shape, TopAbs_VERTEX); ex.More(); ex.Next())
            if (!edgeVertices.Contains(ex.Current())) builder.Add(compound, ex.Current());
        return compound;
    }
    if (kind != PrimKind::Vector || geometry.IsNull()) return shape;

    // Wireframe arrow head at the tip: lines from the tip spreading backwards,
    // closed by a circle at the base of the cone.
    const gp_Pnt start(base[0], base[1], base[2]);
    const gp_Vec v(params[0], params[1], params[2]);
    const double length = v.Magnitude();
    if (length < 1e-9) return shape;
    const gp_Dir dir(v);
    const gp_Pnt tip = start.Translated(v);
    const double headLength = 0.1 * length;
    const double headRadius = 0.175 * headLength;
    const gp_Ax2 axis(tip.Translated(-gp_Vec(dir) * headLength), dir);

    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    builder.Add(compound, geometry);
    constexpr int kLines = 8;
    for (int i = 0; i < kLines; ++i) {
        const double angle = 2 * M_PI * i / kLines;
        const gp_Pnt rim = axis.Location()
                               .Translated(gp_Vec(axis.XDirection()) * headRadius * std::cos(angle))
                               .Translated(gp_Vec(axis.YDirection()) * headRadius * std::sin(angle));
        builder.Add(compound, BRepBuilderAPI_MakeEdge(tip, rim).Shape());
    }
    builder.Add(compound, BRepBuilderAPI_MakeEdge(gp_Circ(axis, headRadius)).Shape());
    // Built in the vector's own coordinates, then placed like the vector.
    return placement.Form() == gp_Identity ? TopoDS_Shape(compound)
                                           : compound.Moved(TopLoc_Location(placement));
}

namespace prim {

QString kindName(PrimKind k) {
    switch (k) {
        case PrimKind::Point: return "Point";
        case PrimKind::Vector: return "Vector";
        case PrimKind::Box: return "Box";
        case PrimKind::Cylinder: return "Cylinder";
        case PrimKind::Sphere: return "Sphere";
        case PrimKind::Cone: return "Cone";
        case PrimKind::Torus: return "Torus";
        case PrimKind::Edge: return "Edge";
        case PrimKind::Wire: return "Wire";
        case PrimKind::Face: return "Face";
        case PrimKind::Shell: return "Shell";
        case PrimKind::Solid: return "Solid";
        case PrimKind::CompSolid: return "Compsolid";
        case PrimKind::Compound: return "Compound";
        case PrimKind::Imported: return "Imported shape";
        case PrimKind::Measure: return "Measure";
        case PrimKind::Sketch: return "Sketch";
        case PrimKind::CutPlane: return "Cutting plane";
        case PrimKind::Mate: return "Mate";
        case PrimKind::Analysis: return "Analysis";
        case PrimKind::PartFile: return "Part";
    }
    return {};
}

QString kindId(PrimKind k) {
    switch (k) {
        case PrimKind::Point: return "point";
        case PrimKind::Vector: return "vector";
        case PrimKind::Box: return "box";
        case PrimKind::Cylinder: return "cylinder";
        case PrimKind::Sphere: return "sphere";
        case PrimKind::Cone: return "cone";
        case PrimKind::Torus: return "torus";
        case PrimKind::Edge: return "edge";
        case PrimKind::Wire: return "wire";
        case PrimKind::Face: return "face";
        case PrimKind::Shell: return "shell";
        case PrimKind::Solid: return "solid";
        case PrimKind::CompSolid: return "compsolid";
        case PrimKind::Compound: return "compound";
        case PrimKind::Imported: return "imported";
        case PrimKind::Measure: return "measure";
        case PrimKind::Sketch: return "sketch";
        case PrimKind::CutPlane: return "cutplane";
        case PrimKind::Mate: return "mate";
        case PrimKind::Analysis: return "analysis";
        case PrimKind::PartFile: return "part";
    }
    return {};
}

bool kindFromId(const QString& id, PrimKind& kind) {
    if (id == "group") {  // older studies: groups are kept as plain shapes
        kind = PrimKind::Compound;
        return true;
    }
    for (PrimKind k : kAllKinds) {
        if (kindId(k) == id) {
            kind = k;
            return true;
        }
    }
    return false;
}

PrimKind kindOfShape(TopAbs_ShapeEnum type) {
    switch (type) {
        case TopAbs_VERTEX: return PrimKind::Point;
        case TopAbs_EDGE: return PrimKind::Edge;
        case TopAbs_WIRE: return PrimKind::Wire;
        case TopAbs_FACE: return PrimKind::Face;
        case TopAbs_SHELL: return PrimKind::Shell;
        case TopAbs_SOLID: return PrimKind::Solid;
        case TopAbs_COMPSOLID: return PrimKind::CompSolid;
        default: return PrimKind::Compound;
    }
}

QString baseLabel(PrimKind k) {
    switch (k) {
        case PrimKind::Point: return "Coordinates";
        case PrimKind::Vector: return "Start point";
        case PrimKind::Box: return "Corner";
        case PrimKind::Sphere:
        case PrimKind::Torus: return "Center";
        default: return "Base center";
    }
}

namespace {
double gBaseSize = 1.0;  // 1 in the length unit of the model (1 m, or 1000 mm)
}  // namespace

double baseSize() {
    return gBaseSize;
}

void setBaseSize(double size) {
    gBaseSize = size;
}

std::vector<ParamDef> params(PrimKind k) {
    const double b = gBaseSize;
    switch (k) {
        case PrimKind::Point: return {};
        // Defaults: about the base size across (1 m).
        case PrimKind::Vector: return {{"DX", b, -1e6}, {"DY", 0, -1e6}, {"DZ", 0, -1e6}};
        case PrimKind::Box: return {{"DX", b, 1e-9}, {"DY", b, 1e-9}, {"DZ", b, 1e-9}};
        case PrimKind::Cylinder: return {{"Radius", b / 2, 1e-9}, {"Height", b, 1e-9}};
        case PrimKind::Sphere: return {{"Radius", b / 2, 1e-9}};
        case PrimKind::Cone: return {{"Bottom radius", b / 2, 0}, {"Top radius", b / 5, 0}, {"Height", b, 1e-9}};
        case PrimKind::Torus: return {{"Major radius", b * 0.4, 1e-9}, {"Minor radius", b / 10, 1e-9}};
        default: return {};
    }
}

}  // namespace prim

namespace display {

QString name(DisplayMode m) {
    switch (m) {
        case DisplayMode::ShadedWithEdges: return "Shading with edges";
        case DisplayMode::Shaded: return "Shading";
        case DisplayMode::Wireframe: return "Wireframe";
    }
    return {};
}

QString id(int flags) {
    QStringList parts;
    if (flags & kShowPoints) parts << "points";
    if (flags & kShowEdges) parts << "edges";
    if (flags & kShowFaces) parts << "faces";
    if (flags & kShowConnections) parts << "connections";
    if (flags & kShowOrientation) parts << "orientation";
    return parts.isEmpty() ? QString("none") : parts.join('+');
}

bool fromId(const QString& s, int& flags) {
    if (s == "shaded_edges") flags = kShowEdges | kShowFaces;  // older files
    else if (s == "shaded") flags = kShowFaces;
    else if (s == "wireframe") flags = kShowEdges;
    else if (s == "none") flags = 0;
    else {
        int f = 0;
        for (const QString& part : s.split('+')) {
            if (part == "points") f |= kShowPoints;
            else if (part == "edges") f |= kShowEdges;
            else if (part == "faces") f |= kShowFaces;
            else if (part == "connections") f |= kShowConnections;
            else if (part == "orientation") f |= kShowOrientation;
            else return false;
        }
        flags = f;
    }
    return true;
}

}  // namespace display
