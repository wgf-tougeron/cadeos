// Data model: parametric primitives and their exact B-Rep geometry.
#pragma once

#include <AIS_Shape.hxx>
#include <Quantity_Color.hxx>
#include <TopoDS_Shape.hxx>
#include <QString>
#include <array>
#include <vector>

enum class PrimKind { Box, Cylinder, Sphere, Cone, Torus, Imported };

/// Describes one primitive parameter (used to build the properties UI).
struct ParamDef {
    const char* label;
    double defaultValue;
    double minValue;
};

/// A scene object: either a parametric primitive or a shape imported from a file.
struct Part {
    QString name;
    PrimKind kind = PrimKind::Box;
    std::array<double, 3> base{0, 0, 0};  // base point, see prim::baseLabel()
    std::array<double, 3> params{0, 0, 0};
    TopoDS_Shape imported;                // geometry of an imported part
    QString sourceFile;                   // file an imported part comes from
    Quantity_Color color;
    bool visible = true;
    Handle(AIS_Shape) ais;    // shaded faces in the 3D view (selectable)
    Handle(AIS_Shape) edges;  // B-Rep edges drawn on top, always black (not selectable)

    bool isParametric() const { return kind != PrimKind::Imported; }

    /// Builds the exact (B-Rep) geometry from the parameters.
    /// Returns a null shape if the parameters are invalid.
    TopoDS_Shape buildShape() const;
};

namespace prim {
QString kindName(PrimKind k);
QString baseLabel(PrimKind k);
/// Parameters of each primitive type (1 to 3, in Part::params order).
std::vector<ParamDef> params(PrimKind k);
}  // namespace prim
