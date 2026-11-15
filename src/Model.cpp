#include "Model.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax2.hxx>

// Conventions follow Salome GEOM:
//  - Box      : corner at the base point, dimensions DX, DY, DZ
//  - Cylinder : base center at the base point, Z axis
//  - Sphere   : center at the base point
//  - Cone     : base center at the base point, Z axis, radii R1 (bottom) / R2 (top)
//  - Torus    : center at the base point, Z axis

TopoDS_Shape Part::buildShape() const {
    const gp_Pnt p(base[0], base[1], base[2]);
    const gp_Ax2 axis(p, gp::DZ());
    const auto& a = params;
    try {
        switch (kind) {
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
            case PrimKind::Imported:
                return shape;
        }
    } catch (const Standard_Failure&) {
        // Invalid parameters (e.g. a cone with R1 = R2 = 0): return a null shape.
    }
    return TopoDS_Shape();
}

namespace prim {

QString kindName(PrimKind k) {
    switch (k) {
        case PrimKind::Box: return "Box";
        case PrimKind::Cylinder: return "Cylinder";
        case PrimKind::Sphere: return "Sphere";
        case PrimKind::Cone: return "Cone";
        case PrimKind::Torus: return "Torus";
        case PrimKind::Imported: return "Imported shape";
    }
    return {};
}

QString kindId(PrimKind k) {
    switch (k) {
        case PrimKind::Box: return "box";
        case PrimKind::Cylinder: return "cylinder";
        case PrimKind::Sphere: return "sphere";
        case PrimKind::Cone: return "cone";
        case PrimKind::Torus: return "torus";
        case PrimKind::Imported: return "imported";
    }
    return {};
}

bool kindFromId(const QString& id, PrimKind& kind) {
    for (PrimKind k : {PrimKind::Box, PrimKind::Cylinder, PrimKind::Sphere, PrimKind::Cone,
                       PrimKind::Torus, PrimKind::Imported}) {
        if (kindId(k) == id) {
            kind = k;
            return true;
        }
    }
    return false;
}

QString baseLabel(PrimKind k) {
    switch (k) {
        case PrimKind::Box: return "Corner";
        case PrimKind::Sphere:
        case PrimKind::Torus: return "Center";
        default: return "Base center";
    }
}

std::vector<ParamDef> params(PrimKind k) {
    switch (k) {
        case PrimKind::Box: return {{"DX", 100, 1e-6}, {"DY", 100, 1e-6}, {"DZ", 100, 1e-6}};
        case PrimKind::Cylinder: return {{"Radius", 50, 1e-6}, {"Height", 150, 1e-6}};
        case PrimKind::Sphere: return {{"Radius", 75, 1e-6}};
        case PrimKind::Cone: return {{"Bottom radius", 60, 0}, {"Top radius", 20, 0}, {"Height", 120, 1e-6}};
        case PrimKind::Torus: return {{"Major radius", 80, 1e-6}, {"Minor radius", 20, 1e-6}};
        case PrimKind::Imported: return {};
    }
    return {};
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
