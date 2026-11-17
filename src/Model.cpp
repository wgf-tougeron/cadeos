#include "Model.h"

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

TopoDS_Shape Part::displayShape() const {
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
        case PrimKind::Compound: return "Compound";
        case PrimKind::Imported: return "Imported shape";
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
        case PrimKind::Compound: return "compound";
        case PrimKind::Imported: return "imported";
    }
    return {};
}

bool kindFromId(const QString& id, PrimKind& kind) {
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

std::vector<ParamDef> params(PrimKind k) {
    switch (k) {
        case PrimKind::Point: return {};
        case PrimKind::Vector: return {{"DX", 100, -1e6}, {"DY", 0, -1e6}, {"DZ", 0, -1e6}};
        case PrimKind::Box: return {{"DX", 100, 1e-6}, {"DY", 100, 1e-6}, {"DZ", 100, 1e-6}};
        case PrimKind::Cylinder: return {{"Radius", 50, 1e-6}, {"Height", 150, 1e-6}};
        case PrimKind::Sphere: return {{"Radius", 75, 1e-6}};
        case PrimKind::Cone: return {{"Bottom radius", 60, 0}, {"Top radius", 20, 0}, {"Height", 120, 1e-6}};
        case PrimKind::Torus: return {{"Major radius", 80, 1e-6}, {"Minor radius", 20, 1e-6}};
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

QString id(DisplayMode m) {
    switch (m) {
        case DisplayMode::ShadedWithEdges: return "shaded_edges";
        case DisplayMode::Shaded: return "shaded";
        case DisplayMode::Wireframe: return "wireframe";
    }
    return {};
}

bool fromId(const QString& s, DisplayMode& mode) {
    for (DisplayMode m : kDisplayModes) {
        if (id(m) == s) {
            mode = m;
            return true;
        }
    }
    return false;
}

}  // namespace display
