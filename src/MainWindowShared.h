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
#include "Model.h"
#include <TopTools_IndexedMapOfShape.hxx>
#include <Qt>
#include <QIcon>
#include <QJsonObject>
#include <QKeySequence>
#include <QString>
#include <V3d_TypeOfOrientation.hxx>
#include <Prs3d_PointAspect.hxx>
#include <cmath>
#include <functional>
#include <map>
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

// Sketch tree item data.
constexpr int kSkKind = Qt::UserRole;            // 0: a point or a curve, 1: a constraint, 2: a heading
constexpr int kSkElement = Qt::UserRole + 1;
constexpr int kSkPart = Qt::UserRole + 2;
constexpr int kSkIndex = Qt::UserRole + 3;       // a pole's index
constexpr int kSkConstraint = Qt::UserRole + 4;

// Physical keys used for keyboard navigation (X11 / evdev key codes): the keys
// labelled W, A, S, D on a QWERTY keyboard (Z, Q, S, D on AZERTY).
// Keyboard navigation roles (keys: Edit > Keyboard shortcuts, none by default).
constexpr int kKeyForward = 0;   // zoom in
constexpr int kKeyLeft = 1;      // pan left
constexpr int kKeyBackward = 2;  // zoom out
constexpr int kKeyRight = 3;     // pan right
constexpr int kKeySpace = 4;     // held: left / right orbit instead of panning
// Shortcut registry roles of the operation panel's buttons.
constexpr int kRolePanelOk = -3;
constexpr int kRolePanelAgain = -4;
constexpr int kRolePanelOk2 = -6, kRolePanelAgain2 = -7;  // (their second keys)
constexpr int kRolePanelCancel = -5;
// M ("mouse"): the left click, by the letter it types (its place differs between
// QWERTY and AZERTY). N is the normal constraint of the E extrusion.
constexpr double kNavPanSpeed = 700.0;        // pixels per second
constexpr double kNavZoomSpeed = 2.5;         // zoom factor per second
constexpr double kNavOrbitSpeed = M_PI / 2;   // radians per second
constexpr double kNavFastFactor = 3.0;        // with Shift

/// Default colors: pure blue for points and lines (vectors, edges, wires, like OZ),
/// light gray otherwise.
/// The color theme (Edit > Preferences > Colors), saved in the preferences.
struct Theme {
    QColor object{"#88878b"};       // new objects (faces, solids...)
    QColor lines{"#0000ff"};        // new points, vectors, edges, wires
    QColor edges{"#000000"};        // edges drawn over shaded objects
    QColor hover{"#00ffff"};        // pre-selection
    // Selection channels 1 to 4 (objects and sub-shapes).
    QColor channels[4] = {QColor("#dd6625"), QColor("#1f9e3a"), QColor("#2f6fe0"), QColor("#c9a400")};
    QColor preview{"#ff00ff"};      // what an operation is making; inputs picked in lists
    QColor backgroundTop{"#cddbff"};     // the 3D views' background, top to bottom
    QColor backgroundBottom{"#698fff"};
};

extern Theme gTheme;
QColor treeHoverColor();

// Standard views and their numeric keypad shortcuts (Blender-like): 1 front,
// 3 right, 7 top, 0 iso; Ctrl + the same key looks from the opposite side.
// Without NumLock the keypad sends End, PageDown, Home and Insert: also bound.
struct StandardView {
    const char* label;
    V3d_TypeOfOrientation orientation;
    Qt::Key key;        // keypad key, NumLock on
    Qt::Key keyNoLock;  // same keypad key, NumLock off
    bool ctrl;          // opposite view of the key's view
    bool inToolbar;
};
inline const StandardView kStandardViews[] = {
    {"Iso", V3d_XnegYnegZpos, Qt::Key_0, Qt::Key_Insert, false, true},
    {"Top", V3d_Zpos, Qt::Key_7, Qt::Key_Home, false, true},
    {"Bottom", V3d_Zneg, Qt::Key_7, Qt::Key_Home, true, true},
    // Named like a vehicle's views (issue 208): Z up, the front view showing Y to the left (looking along +X).
    {"Side", V3d_Yneg, Qt::Key_1, Qt::Key_End, false, true},
    {"Other side", V3d_Ypos, Qt::Key_1, Qt::Key_End, true, true},
    {"Front", V3d_Xneg, Qt::Key_3, Qt::Key_PageDown, false, true},
    {"Back", V3d_Xpos, Qt::Key_3, Qt::Key_PageDown, true, true},
    {"Opposite iso", V3d_XposYposZneg, Qt::Key_0, Qt::Key_Insert, true, false},
};

// (A cone: New cylinder with another top radius.)
inline const PrimKind kPrimitives[] = {PrimKind::Point, PrimKind::Vector, PrimKind::Box, PrimKind::Cylinder,
                                PrimKind::Sphere, PrimKind::Torus};

/// Increase when toolbars/docks change so much that an old layout must be ignored.
constexpr int kLayoutVersion = 3;  // 2: separate Scene and Parameters docks; 3: menus regrouped

// The tree's labels, the toolbars (MainWindow.cpp).
class QFont;
class QTreeWidgetItem;
class QWidget;
class QPushButton;
QString cleanMenuText(const QString& text);  // a menu entry's text as the shortcut registry names it
extern QJsonObject gLabelStyle;               // the default look of the tree's labels (preference "Labels")
void labelLook(const QString& own, QFont& font, QColor& color);  // a label's font and color
bool isAggregate(const TopoDS_Shape& shape);
QIcon grayedIcon(const QIcon& icon);
QIcon treeIcon(const Part& part, int state = 0);
extern double gEdgeWidth;
extern double gMeshEdgeWidth;
std::function<void()> iconsWhenNarrow(QWidget* row, const std::vector<QPushButton*>& buttons);
Handle(Prs3d_PointAspect) pointAspect(const Quantity_Color& color, int size = -1);
void updatePresentation(Part& part);
const std::map<QString, QString>& defaultToolbarLabels();
void walk(QTreeWidgetItem* item, const std::function<void(QTreeWidgetItem*)>& visit);
void applyRemakeStyle(QTreeWidgetItem* it, const Part* p);

// Preferences > Operations: how the options of the operation panels start.
struct OperationOptions {
    bool copy = false;
    bool deleteSources = false;
    bool hideParents = false;  // (always for the operations whose result lies over its sources)
    bool showOriginal = true;
    bool preview = true;
    int onTop = 0;  // preview on top: 0 when it has no face, 1 always, 2 never
    int previewDisplay = kShowEdges | kShowFaces;
    double previewLevel = 3;
};
extern OperationOptions gOptions;
extern int gPointSize;
extern double gArrowPixels;          // the measures' and sketch dimensions' arrows (pixels, preference)
extern double gMeasureArrowLength;   // the measures' arrows in model units for the active view (0: not known yet)
extern double gPreviewLimit;         // inputs with more vertices get no automatic preview (preference)
class QTreeWidget;
class gp_Pln;
TopoDS_Shape subShapesOf(const TopoDS_Shape& shape, TopAbs_ShapeEnum type);
void meshForDisplay(Part& part);
void tint(Part& part, bool preview);
void updateDimension(Part& part, const Quantity_Color& color);
std::vector<QTreeWidgetItem*> topSelected(QTreeWidget* tree);
bool cutPlaneOf(const TopoDS_Shape& shape, gp_Pln& plane);
std::vector<std::vector<int>> subShapeNeighbors(const TopoDS_Shape& shape, TopAbs_ShapeEnum type,
                                                const TopTools_IndexedMapOfShape& nodes);
extern int gIsoLines;      // isolines per face direction in wireframe (preference)
extern double gIsoWidth;
bool isEmptyShape(const TopoDS_Shape& shape);
void applyAppearance(Part& part);
