// Data model: parametric primitives and their exact B-Rep geometry.
#pragma once

#include <AIS_Shape.hxx>
#include <Quantity_Color.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Trsf.hxx>
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <array>
#include <map>
#include <set>
#include <AIS_InteractiveObject.hxx>
#include <gp_Pnt.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <vector>

/// Object types. Point..Torus are parametric primitives; the others have a
/// fixed geometry (built from other objects, or imported).
enum class PrimKind {
    Point, Vector, Box, Cylinder, Sphere, Cone, Torus,
    Edge, Wire, Face, Shell, Solid, CompSolid, Compound,
    Imported,
    Measure,  // a dimension (distance, dX / dY / dZ, angle, radius) of the measured shapes
    Sketch,   // 2D elements on a plane (Part::sketch), making faces / wires
    CutPlane,  // a cutting plane (issue 173): shown, it cuts the views; its shape is the plane (a square face)
    Mate,      // an assembly mate between two parts (Part::mate); its shape is empty
    Analysis,  // an analysis kept (curvature combs, normals, color map): its shape = what it analyzes, Part::analysis
    PartFile   // a Part: another study's content (Part::link), its pieces and joints under it in the tree (hidden);
               // its shape is theirs (a compound, not drawn: the pieces are)
};
constexpr PrimKind kAllKinds[] = {
    PrimKind::Point, PrimKind::Vector, PrimKind::Box,   PrimKind::Cylinder, PrimKind::Sphere,
    PrimKind::Cone,  PrimKind::Torus,  PrimKind::Edge,  PrimKind::Wire,     PrimKind::Face,
    PrimKind::Shell, PrimKind::Solid,  PrimKind::CompSolid, PrimKind::Compound, PrimKind::Imported,
    PrimKind::Measure, PrimKind::Sketch, PrimKind::CutPlane, PrimKind::Mate, PrimKind::Analysis, PrimKind::PartFile};
/// Measures and cutting planes: seen in the views, not shapes of the scene (no faces to show, pick, export...).
inline bool isViewAid(PrimKind k) { return k == PrimKind::Measure || k == PrimKind::CutPlane || k == PrimKind::Mate ||
                                         k == PrimKind::Analysis; }

/// What an object (or a face / solid) shows: points, edges, faces, cumulative
/// flags (`Part::display`).
// kShowConnections: how the shown edges / vertices look (shared edges dashed, wire
// junctions and free ends marked), only for the objects having it (View > Connections).
// kShowOrientation: an arrow head at the end of every edge, along its direction (View > Orientation).
enum DisplayFlag : int { kShowPoints = 1, kShowEdges = 2, kShowFaces = 4, kShowConnections = 8, kShowOrientation = 16 };
constexpr int kDefaultDisplay = kShowEdges | kShowFaces;
/// Presets (shortcuts W / S / Shift+E): they set the edges and faces flags.
enum class DisplayMode { ShadedWithEdges, Shaded, Wireframe };
constexpr DisplayMode kDisplayModes[] = {DisplayMode::ShadedWithEdges, DisplayMode::Shaded,
                                         DisplayMode::Wireframe};
inline int edgesAndFaces(DisplayMode m) {
    return m == DisplayMode::Wireframe ? kShowEdges : m == DisplayMode::Shaded ? kShowFaces : kShowEdges | kShowFaces;
}

/// Describes one primitive parameter (used to build the properties UI).
struct ParamDef {
    const char* label;
    double defaultValue;
    double minValue;
};

/// A scene object: either a parametric primitive or a shape imported from a file.
struct Part {
    int id = 0;  // unique in the session (identifies the object across undo / redo)
    /// Unique in the study, saved, never reused (the journal refers to it, even once the
    /// object is deleted); 0: not given yet.
    qint64 uid = 0;
    /// Its closest existing parents (uids): what it was made from. When a parent is
    /// deleted, its own parents take its place.
    std::vector<qint64> parents;
    /// Parametric: the operation that makes it again from its parents ({op, prim, tab, inputs: {field:
    /// [{uid} or {uid, type, index}]}, values}); empty: an ordinary object (its parents only recorded).
    QJsonObject remake;
    bool hasRemake() const { return !remake.isEmpty(); }
    /// Parametric: something it is made from changed since it was made (Update makes it again);
    /// `remakeError`: why its last Update failed (it kept its geometry).
    bool stale = false;
    QString remakeError;
    /// Parametric: made again while parts are dragged or played (Drag, Play assembly), from where they are.
    bool live = false;
    /// Its material (Material): reflection (0 matte .. 1 mirror), ambient (the faces turned away from the
    /// light), diffuse (added on the faces facing it); -1: the default.
    std::array<double, 3> material{-1, -1, -1};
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
    bool locked = false;     // can be neither changed nor deleted
    QString highlight;  // its name framed in the tree in this color (issues 194, 218); empty: not
    // A ghost: what other objects are made from, out of the scene (deleted, or an object's state before an
    // in-place change); hidden, in the tree only with Show ghosts; forgotten once nothing is made from it.
    bool ghost = false;
    /// A plane (New plane, the origin's planes): shown as its face, taken as infinite by the operations that use it
    /// (only its point and normal count); it cannot be split, cut, fused... itself. Saved.
    bool infinitePlane = false;
    /// An imported picture (its PNG bytes): its face shows it (a texture over the whole face); saved.
    QByteArray image;
    /// An imported mesh (STL, VTK: meshimport's compact form): a "dead" object, no geometry (its shape empty), always
    /// shown as its triangles; saved.
    QByteArray deadMesh;
    /// An assembly mate (kind Mate): {"kind", "a": ref, "b": ref (none for Fix), "value", "flip"}; a ref is the
    /// journal's (uid, type, index); saved.
    QJsonObject mate;
    /// An analysis kept (kind Analysis): {"op", "tab", its settings}; drawn by `marks` (rebuilt from it). Saved.
    QJsonObject analysis;
    /// A Part (kind PartFile): {"path" (from the study's folder), "abs", "stamp", "size" (of the file when read),
    /// "params" {name: expression}, "anchor" (the piece giving its place)}; one of its pieces: {"src" (its uid in the
    /// Part's study), "srcPlacement" (its placement there)}. Saved.
    QJsonObject link;
    std::vector<Handle(AIS_InteractiveObject)> marks;
    bool isPlane() const {
        return kind == PrimKind::Face && (infinitePlane || inputs == QStringList{"base plane"});
    }
    /// Faces not displayed (indices from 1 in the shape's face map); display
    /// only: operations and export see the whole shape. Cleared with the geometry.
    std::set<int> hiddenFaces;
    std::set<int> hiddenSolids;  // same for solids (their faces not shared with a shown solid)
    bool hasHiddenSubShapes() const { return !hiddenFaces.empty() || !hiddenSolids.empty(); }
    /// Appearance of sub-shapes, key (type, index from 1 in the shape's map of
    /// that type): colors (0xRRGGBB, sRGB; any sub-shape) and display modes
    /// (faces and solids). Display only; cleared with the geometry, and when the
    /// whole object's color / display mode changes.
    using SubKey = std::pair<int, int>;
    std::map<SubKey, quint32> subColors;
    std::map<SubKey, int> subDisplay;  // display flags
    /// Transparency (0-1) and display precision (deviation coefficient) of
    /// faces and solids: a face's own wins over its solid's, which wins over the
    /// object's. Cleared like the colors.
    std::map<SubKey, double> subTransparency;
    std::map<SubKey, double> subDeflection;
    /// Faces with display flags of their own (theirs, or their solid's).
    std::map<int, int> faceModes() const;
    /// Faces with a value of their own in `values` (subTransparency...): theirs,
    /// or their solid's.
    std::map<int, double> faceValues(const std::map<SubKey, double>& values) const;
    /// Color of a face: its own, its solid's, or the object's.
    Quantity_Color faceColor(int faceIndex) const;
    /// Measure: what is measured on its shape (two vertices, two edges, an arc)
    /// and where its label is (when moved by the user).
    enum class MeasureType { Distance, DX, DY, DZ, Angle, Radius };
    MeasureType measureType = MeasureType::Distance;
    bool hasTextPosition = false;
    gp_Pnt textPosition;
    Handle(AIS_InteractiveObject) dimension;  // the measure's presentation (PrsDim)
    int display = kDefaultDisplay;  // DisplayFlag combination
    /// Contents of the vertices overlay: every vertex (points shown, or vertices
    /// selectable), or those of faces showing points (see updatePresentation).
    TopoDS_Shape allVertices, someVertices;
    double transparency = 0;  // 0: opaque, 1: invisible faces
    bool front = false;       // in view 1: drawn over everything else (Bring to front)
    /// Look in the 3D views: `visible`, `display` and `transparency` are the
    /// look in view 1; other views may have their own (view number -> look).
    struct ViewLook {
        bool visible = true;
        int display = kDefaultDisplay;
        double transparency = 0;
        bool front = false;  // drawn over everything else (Bring to front)
        bool operator==(const ViewLook& o) const {
            return visible == o.visible && display == o.display && transparency == o.transparency && front == o.front;
        }
        bool operator!=(const ViewLook& o) const { return !(*this == o); }
    };
    std::map<int, ViewLook> viewLooks;
    ViewLook lookIn(int view) const {
        if (view != 1)
            if (auto it = viewLooks.find(view); it != viewLooks.end()) return it->second;
        return {visible, display, transparency, front};
    }
    /// `views`: every view number: the views without a look of their own follow
    /// view 1's, so they get a copy of it before view 1's changes.
    void setLookIn(int view, const ViewLook& look, const std::vector<int>& views) {
        if (view == 1) {
            const ViewLook before{visible, display, transparency, front};
            for (int other : views)
                if (other != 1 && !viewLooks.count(other)) viewLooks[other] = before;
            visible = look.visible;
            display = look.display;
            transparency = look.transparency;
            front = look.front;
        } else {
            viewLooks[view] = look;
        }
    }
    double deflection = 0;    // display precision (deviation coefficient); 0: the default
    /// Its shape was meshed (again) since the last save: the geometry is written
    /// again with its triangulation, so that it is not meshed on the next load.
    bool meshChanged = false;
    /// A sketch's plane and elements (sketch::toJson), kept to edit it again; saved.
    QJsonObject sketch;
    /// What it is meshed with (meshview::Settings, Mesh menu > Triangulate); saved. The
    /// mesh itself lives in memory only (MainWindow::myMeshes). Empty: never meshed.
    QJsonObject meshSettings;
    /// Its sub-shapes meshed on their own (Triangulate on a face, an edge...), in the order they
    /// were meshed (a later one over an earlier one): {"type": "face", "index": 3 (from 1, in the
    /// shape's map), "settings": meshview::Settings}; saved. Kept when the whole shape is meshed again.
    QJsonArray meshLocal;
    /// Edges drawn "---- - ----" (a sketch's auxiliary elements): indices from 1
    /// in the shape's edge map; saved; cleared by setShape.
    std::vector<int> dashedEdges;
    /// The deflection its shape is meshed with (meshForDisplay; saved; 0: unknown,
    /// the mesher checks it). Saved meshes are not checked again on load.
    double meshDeflection = 0;
    Handle(AIS_Shape) ais;    // shaded faces in the 3D view (selectable)
    Handle(AIS_Shape) edges;     // B-Rep edges drawn on top, always black (not selectable)
    // Wireframe, edges outside faces (wires): hollow circles where 2 edges or more
    // meet, diamonds on the free ends (where a wire is open).
    Handle(AIS_Shape) junctions;
    Handle(AIS_Shape) wireEnds;
    Handle(AIS_Shape) orientation;  // arrow heads at the edges' ends (Orientation)
    Handle(AIS_Shape) vertices;  // all vertices as black points, shown when vertices are
                                 // selectable (not selectable themselves)
    // Sub-shape display modes: edges of the faces wanting them when the object
    // is shaded without edges, and shaded faces when the object is in wireframe.
    Handle(AIS_Shape) subEdges;
    Handle(AIS_Shape) subShaded;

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
    std::vector<Handle(AIS_Shape)> presentations() const {
        return {ais, edges, vertices, junctions, wireEnds, orientation, subEdges, subShaded};
    }
    /// The same, to keep them while the object's data is replaced (copied from another).
    struct Presentations {
        Handle(AIS_Shape) ais, edges, vertices, junctions, wireEnds, orientation, subEdges, subShaded;
    };
    Presentations savePresentations() const {
        return {ais, edges, vertices, junctions, wireEnds, orientation, subEdges, subShaded};
    }
    void restorePresentations(const Presentations& p) {
        ais = p.ais;
        edges = p.edges;
        vertices = p.vertices;
        junctions = p.junctions;
        wireEnds = p.wireEnds;
        orientation = p.orientation;
        subEdges = p.subEdges;
        subShaded = p.subShaded;
    }
    void nullifyPresentations() {
        subEdges.Nullify();
        subShaded.Nullify();
        ais.Nullify();
        edges.Nullify();
        vertices.Nullify();
        junctions.Nullify();
        wireEnds.Nullify();
        orientation.Nullify();
        dimension.Nullify();
        marks.clear();
    }

    void setShape(const TopoDS_Shape& newGeometry) {
        hiddenFaces.clear();  // the face indices belong to the old geometry
        hiddenSolids.clear();
        subColors.clear();  // indices of the old geometry
        subDisplay.clear();
        subTransparency.clear();
        subDeflection.clear();
        dashedEdges.clear();
        meshDeflection = 0;  // a new shape, not meshed yet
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
/// Size of the default primitives and of the origin's vectors and planes: 1 in
/// the model's length unit (1 m when working in meters, 1000 when in mm).
double baseSize();
void setBaseSize(double size);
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
/// Stable identifier of display flags in study files ("points+edges+faces",
/// "none"); older files: "shaded_edges", "shaded", "wireframe".
QString id(int flags);
bool fromId(const QString& id, int& flags);
}  // namespace display
