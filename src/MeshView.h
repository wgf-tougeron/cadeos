// Meshes of objects, for viewing (GUI-independent but for the OpenCascade presentation):
// a triangulation per face and a polyline per free edge (an edge outside the faces),
// computed on a copy of the object's geometry (its own display tessellation stays),
// kept in memory only. Shown with flat facets (one normal per triangle, no smoothing),
// the triangles' edges on demand.
#pragma once

#include <AIS_InteractiveObject.hxx>
#include <Poly_Triangulation.hxx>
#include <Quantity_Color.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Pnt.hxx>

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <vector>

namespace meshview {

/// What an object is meshed with (saved in its recipe).
struct Settings {
    QString mesher = "OpenCascade";
    double level = 3;  // linear deflection 10^-level of the shape's size, the angle follows
    double cellSize = 0;  // Uniform, Mefisto: the elements' side, model units, the same everywhere (0: from the level)
    // OpenCascade: the largest distance between the triangles and the surface (model units, or a
    // fraction of each edge's length when relative) and between two segments' directions (degrees);
    // 0: not used (from the level).
    double deviation = 0;
    double angle = 0;
    bool relative = false;
    QJsonObject toJson() const;
    static Settings fromJson(const QJsonObject& json);
};

/// The meshers offered (Triangulate: one tab each).
QStringList meshers();

/// The meshing options, described once: Triangulate's panel and the export options are built
/// from this list (same names, labels and kinds), so that both always offer the same ones.
/// Values travel as JSON (Settings::toJson / fromJson): a choice as its text, a number as is,
/// a check as a boolean. The mesher itself is not one of them (Triangulate: the tab).
struct Option {
    enum class Kind { Choice, Stepped, Number, Check };
    QString name;   // the JSON key
    QString label;  // shown
    Kind kind = Kind::Stepped;
    QStringList items;  // a choice's
    double step = 0.5;  // a stepped number's
    QStringList meshers;  // the meshers it is for (empty: every one)
    bool forMesher(const QString& m) const { return meshers.isEmpty() || meshers.contains(m); }
};
std::vector<Option> options();

struct Mesh {
    struct Face {
        Handle(Poly_Triangulation) triangulation;
        TopLoc_Location location;  // of the face in the geometry
        int index = 0;             // in the geometry's face map (from 1)
    };
    std::vector<Face> faces;
    /// The faces not meshed (only sub-shapes were, not the whole shape): drawn with the object's own
    /// display triangulation, not part of the mesh (not counted, not exported).
    std::vector<Face> rest;
    std::vector<std::vector<gp_Pnt>> edges;  // free edges: their nodes, in order
    std::vector<int> edgeIndices;             // theirs in the geometry's edge map (from 1)
    QString geomKey;                          // the geometry it was computed for
    int nodes = 0;
    int triangles = 0;
    int faceCount = 0;        // faces of the geometry
    int failedFaces = 0;      // faces left without triangles
    std::vector<int> failedFaceIndices;              // their indices (from 1) in the geometry's face map
    std::vector<std::vector<gp_Pnt>> failedOutlines;  // their edges, drawn in thick red wireframe
    double maxDeviation = 0;  // largest distance between a face and its triangles (the mesher's)
};

/// The mesh of a geometry (not placed); null with a message when nothing could be made.
std::shared_ptr<const Mesh> compute(const TopoDS_Shape& geometry, const Settings& settings, QString* error);

/// A sub-shape meshed on its own (Triangulate on a face, an edge...): its faces and free edges
/// take this mesh instead of the whole shape's.
struct Local {
    TopoDS_Shape sub;  // a sub-shape of the geometry
    Settings settings;
};
/// The mesh of a geometry with its local meshes (the later ones over the earlier ones); without
/// `global`, only the local ones (the rest left unmeshed, not failed). Problems of local meshes:
/// in `warnings`, the rest still made. `base`: a mesh of this geometry made before, kept (instead
/// of `global`), only `locals` meshed over it.
std::shared_ptr<const Mesh> compute(const TopoDS_Shape& geometry, const Settings* global, const std::vector<Local>& locals,
                                    QString* error, QStringList* warnings = nullptr, const Mesh* base = nullptr);

/// A mesh drawn with flat facets, in one color; its triangles' edges on demand.
/// Never selectable.
class Presentation : public AIS_InteractiveObject {
    DEFINE_STANDARD_RTTI_INLINE(Presentation, AIS_InteractiveObject)
public:
    /// `edgeWidth`: the triangles' edges (pixels, fractions too: thinner, fainter).
    Presentation(std::shared_ptr<const Mesh> mesh, const Quantity_Color& color, bool triangleEdges, double edgeWidth);
    const std::shared_ptr<const Mesh>& mesh() const { return myMesh; }
    const Quantity_Color& color() const { return myColor; }
    bool triangleEdges() const { return myTriangleEdges; }
    double edgeWidth() const { return myEdgeWidth; }
    void setLook(const Quantity_Color& color, bool triangleEdges, double edgeWidth);

private:
    void Compute(const Handle(PrsMgr_PresentationManager)& manager, const Handle(Prs3d_Presentation)& prs,
                 const Standard_Integer mode) override;
    void ComputeSelection(const Handle(SelectMgr_Selection)&, const Standard_Integer) override {}
    bool AcceptDisplayMode(const Standard_Integer mode) const override { return mode == 0; }

    std::shared_ptr<const Mesh> myMesh;
    Quantity_Color myColor;
    bool myTriangleEdges = false;
    double myEdgeWidth = 0.5;
};

}  // namespace meshview
