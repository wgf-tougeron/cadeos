// Data model: parametric primitives and their exact B-Rep geometry.
#pragma once

#include <AIS_Shape.hxx>
#include <Quantity_Color.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Trsf.hxx>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <array>
#include <vector>

/// Object types. Point..Torus are parametric primitives; the others have a
/// fixed geometry (built from other objects, or imported).
enum class PrimKind {
    Point, Vector, Box, Cylinder, Sphere, Cone, Torus,
    Edge, Wire, Face, Shell, Solid, Compound,
    Imported
};
constexpr PrimKind kAllKinds[] = {
    PrimKind::Point, PrimKind::Vector, PrimKind::Box,   PrimKind::Cylinder, PrimKind::Sphere,
    PrimKind::Cone,  PrimKind::Torus,  PrimKind::Edge,  PrimKind::Wire,     PrimKind::Face,
    PrimKind::Shell, PrimKind::Solid,  PrimKind::Compound, PrimKind::Imported};

/// How an object is drawn in the 3D view (as in Salome).
enum class DisplayMode { ShadedWithEdges, Shaded, Wireframe };
constexpr DisplayMode kDisplayModes[] = {DisplayMode::ShadedWithEdges, DisplayMode::Shaded,
                                         DisplayMode::Wireframe};

/// Describes one primitive parameter (used to build the properties UI).
struct ParamDef {
    const char* label;
    double defaultValue;
    double minValue;
};

/// A scene object: either a parametric primitive or a shape imported from a file.
struct Part {
    int id = 0;  // unique in the session (identifies the object across undo / redo)
    QString name;
    PrimKind kind = PrimKind::Box;
    std::array<double, 3> base{0, 0, 0};  // base point, see prim::baseLabel()
    std::array<double, 3> params{0, 0, 0};
    QString sourceFile;                   // file an imported part comes from
    QStringList inputs;                   // built parts: what they were built from (information)
    TopoDS_Shape geometry;                // geometry before placement (saved in study files)
    QString geomKey;                      // identifies `geometry` in study files; renewed
                                          // whenever the geometry changes
    gp_Trsf placement;                    // translation / rotation applied to the geometry
    TopoDS_Shape shape;                   // placed geometry: what is displayed, exported...
    Quantity_Color color;
    bool visible = true;
    bool selectable = true;  // interactive in the 3D view (clicks, sub-shapes)
    DisplayMode display = DisplayMode::ShadedWithEdges;
    Handle(AIS_Shape) ais;    // shaded faces in the 3D view (selectable)
    Handle(AIS_Shape) edges;     // B-Rep edges drawn on top, always black (not selectable)
    // Wireframe, edges outside faces (wires): hollow circles where 2 edges or more
    // meet, diamonds on the free ends (where a wire is open).
    Handle(AIS_Shape) junctions;
    Handle(AIS_Shape) wireEnds;
    Handle(AIS_Shape) vertices;  // all vertices as black points, shown when vertices are
                                 // selectable (not selectable themselves)

    bool isParametric() const;

    /// Builds the exact (B-Rep) geometry from the parameters (primitives), or
    /// returns the current geometry (other objects), before placement.
    /// Returns a null shape if the parameters are invalid.
    TopoDS_Shape buildShape() const;

    /// Geometry shown in the 3D view: the geometry itself plus display-only
    /// decorations (the arrow head of a vector). Never saved nor exported.
    TopoDS_Shape displayShape() const;

    /// Replaces the geometry (and marks it as new for the next save).
    /// All the presentations of the object (display, overlays).
    std::vector<Handle(AIS_Shape)> presentations() const { return {ais, edges, vertices, junctions, wireEnds}; }
    void nullifyPresentations() {
        ais.Nullify();
        edges.Nullify();
        vertices.Nullify();
        junctions.Nullify();
        wireEnds.Nullify();
    }

    void setShape(const TopoDS_Shape& newGeometry) {
        geometry = newGeometry;
        geomKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
        updatePlacedShape();
    }

    /// Moves the object; the geometry itself is unchanged (nothing new to save).
    void setPlacement(const gp_Trsf& newPlacement) {
        placement = newPlacement;
        updatePlacedShape();
    }

    void updatePlacedShape() {
        shape = geometry.IsNull() || placement.Form() == gp_Identity
                    ? geometry
                    : geometry.Moved(TopLoc_Location(placement));
    }
};

namespace prim {
QString kindName(PrimKind k);
/// Stable identifier used in study files ("box", "cylinder"...).
QString kindId(PrimKind k);
/// Inverse of kindId(); returns false if the identifier is unknown.
bool kindFromId(const QString& id, PrimKind& kind);
/// Object type matching a shape type (a vertex is a point).
PrimKind kindOfShape(TopAbs_ShapeEnum type);
QString baseLabel(PrimKind k);
/// Parameters of each primitive type (1 to 3, in Part::params order).
std::vector<ParamDef> params(PrimKind k);
}  // namespace prim

namespace display {
QString name(DisplayMode m);
/// Stable identifier used in study files ("shaded_edges"...).
QString id(DisplayMode m);
bool fromId(const QString& id, DisplayMode& mode);
}  // namespace display
