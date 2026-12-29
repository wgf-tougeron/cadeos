// What MainWindow's source files share (not part of its interface): the study tree's columns and item roles, small
// shape helpers.
#pragma once

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <Quantity_Color.hxx>
#include <gp_Ax3.hxx>

#include <QColor>
#include <Qt>
#include <vector>

// The study tree's columns.
constexpr int kColName = 0;  // tree column (indented)
constexpr int kColEye = 1;   // visibility eye, displayed to the left of the names
constexpr int kColSel = 2;   // "selectable" check mark, right of the eye
constexpr int kColLock = 3;  // padlock: locked (neither changed nor deleted), right of the check mark
constexpr int kColMesh = 4;  // mesh: shown or not in the active view, at the far right

// The study tree's item roles.
constexpr int kRolePart = Qt::UserRole;        // pointer to the Part (objects)
constexpr int kRoleIsColl = Qt::UserRole + 1;  // true for a collection
constexpr int kRoleCollVisible = Qt::UserRole + 2;  // collection: its own visibility
constexpr int kRoleCollSelectable = Qt::UserRole + 3;  // collection: its own selectability
constexpr int kRoleCut = Qt::UserRole + 4;  // waiting to be moved by Ctrl+V (name grayed)
constexpr int kRoleCollViews = Qt::UserRole + 5;  // collection: its visibility in views other than 1 (QVariantMap)
constexpr int kRoleShownIcon = Qt::UserRole + 6;  // the icon set in that column (its cache key): set again only if it changes
constexpr int kRoleOwnerMark = Qt::UserRole + 7;  // its background marks an owner of selected sub-shapes
constexpr int kRoleEmpty = Qt::UserRole + 8;  // an empty object (no vertex): its name grayed
constexpr int kRoleCollLocked = Qt::UserRole + 9;  // collection: locked (its content too)
constexpr int kRoleLabel = Qt::UserRole + 10;  // a text label: its own style (JSON; empty: the default)
constexpr int kRoleHighlighted = Qt::UserRole + 11;  // its name framed (issue 194; an object: Part::highlighted)
constexpr int kRoleItemUid = Qt::UserRole + 12;  // a folder's or a label's unique id (objects: Part::uid)

/// A vertex's point.
inline gp_Pnt pointOf(const TopoDS_Shape& vertex) { return BRep_Tool::Pnt(TopoDS::Vertex(vertex)); }

/// Straight edge as a vector (first -> last vertex, in the edge's orientation).
inline bool edgeVector(const TopoDS_Shape& edge, gp_Pnt& start, gp_Vec& vector) {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) return false;
    if (BRepAdaptor_Curve(TopoDS::Edge(edge)).GetType() != GeomAbs_Line) return false;
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(TopoDS::Edge(edge), v1, v2, Standard_True);
    start = BRep_Tool::Pnt(v1);
    vector = gp_Vec(start, BRep_Tool::Pnt(v2));
    return vector.Magnitude() > 1e-9;
}

/// The vertices' points.
inline std::vector<gp_Pnt> pointsOf(const std::vector<TopoDS_Shape>& vertices) {
    std::vector<gp_Pnt> pts;
    for (const TopoDS_Shape& v : vertices) pts.push_back(pointOf(v));
    return pts;
}

/// One result, or several in a compound.
inline TopoDS_Shape oneOrCompound(const std::vector<TopoDS_Shape>& shapes) {
    if (shapes.size() == 1) return shapes.front();
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const TopoDS_Shape& s : shapes) builder.Add(compound, s);
    return compound;
}

// Defined in MainWindow.cpp.
enum class PrimKind;
Quantity_Color occColor(const QColor& c);
Quantity_Color defaultColor(PrimKind kind);  // a new object's color
Quantity_Color previewColor();               // an operation's preview
TopoDS_Shape edgeArrows(const TopoDS_Shape& shape);  // the edges' directions, as small arrows
QColor filletColor(int i);                   // the fillet contours' colors (tables and marks)
/// Where a cutting plane starts (before its shift and rotations): the point (by default the face's center), the face's
/// frame (its normal: its outer side), half the face's size.
bool cutPlaneStart(const TopoDS_Shape& planeShape, const TopoDS_Shape& point, gp_Pnt& at, gp_Ax3& frame, double& half);
class Part;
bool measureValue(const Part& part, double& value);  // a measure's value (length, angle in degrees, radius)
extern double gSnapPixels;
extern double gDefaultDeflection;   // the meshes' default precision (preferences)
extern double gDefaultMaterial[3];  // reflection, ambient, diffuse (preferences)
double materialValue(const Part& part, int i);  // its own, or the default
Quantity_Color fromRgb(quint32 c);
QColor toQColor(const Quantity_Color& c);  // how near the cursor snaps (pixels)
