// Toolbar icons, drawn procedurally with QPainter (no image files, no SVG dependency).
#pragma once

#include "Model.h"

#include <TopAbs_ShapeEnum.hxx>
#include <V3d_TypeOfOrientation.hxx>
#include <QIcon>
class QPainter;
class QPointF;

namespace icons {
/// Toolbar / menu icon of a primitive or shape kind (pixel art, 24 x 24).
QIcon primitive(PrimKind kind);
/// Scene tree icon of a shape kind (pixel art, 16 x 16).
QIcon shapeType(PrimKind kind);  // tree icons: anti-aliased vector drawings
QIcon treeIcon(PrimKind kind);
QIcon treeImageIcon();  // an image object: a polaroid (a picture in a square, a wider margin below)
QIcon treePlaneIcon();  // a plane object: a face and its normal arrow
QIcon pixelShapeType(PrimKind kind);  // the former pixel-art ones
QIcon pixel(int which);  // a toolbar pixel-art icon (pixelicons::Icon)
/// Measure icons: 0 distance, 1 angle, 2 radius.
QIcon measure(int type);
QIcon newFolder();
/// The Tree's filter: 0 Filter, 1 Edit filter, 2 Refresh filter, 3 Reset filter.
QIcon treeFilter(int which);
QIcon newLabel();  // a text label in the tree
QIcon selectContent();
QIcon mirror();
QIcon sew();
QIcon restore();  // Transform > Mirror  // a folder's content selected
QIcon synchronize();  // 3D views moved together
QIcon mergeEdges();  // Modify: two edges made one (the vertex between them gone)
QIcon tangent();  // Measure: a curve and its tangent arrow at a point
QIcon cameraStep(bool forward);  // 3D view bar: previous / next camera (a bold arrow)
QIcon newView();
/// The copy button of values (Info, measures in the operation panel): a small image for rich text.
QString copyImageHtml();
QIcon zVertical();  // 3D view bar: a Z arrow straight up, a turning arrow around it                 // 3D view bar: a new 3D view (a view frame and a plus)
QIcon batchExport();  // one file per object
QIcon sketch();
/// A sketch constraint (sketch::Constraint::Type order).
/// measure: the dimension in the measures' gray-blue instead of green.
QIcon sketchConstraint(int type, bool measure = false);
QIcon sketchMeasure();
QIcon sketchFace();
QIcon saveView();
QIcon plane();
QIcon bringToFront();
QIcon selectInContact();  // New plane  // the view saved as an image  // the view facing the sketch's plane
QIcon sketchProject();
QIcon editSketch();
/// Sketch drawing tools: 0 rectangle, 1 ellipse, 2 spline (through points), 3 B-spline (poles).
QIcon sketchTool(int which);  // the sketch icon, a pencil over it  // an edge projected into a sketch
QIcon sketchAuxiliary();  // a sketch's reference elements  // dimensions that only measure
QIcon accept();  // a check mark (finish)
QIcon reject();  // a cross (cancel)
/// A folder of the scene tree (16 x 16).
QIcon folder();
QIcon newStudy();
QIcon openStudy();
QIcon saveStudy();
/// Crisp icons without anti-aliasing (default), or smooth ones; before any icon is made.
void setPixelated(bool pixelated);
QIcon pick();
QIcon transparency();
QIcon deflection();
QIcon randomColors();
QIcon circleSelection();
QIcon connections();
QIcon orientation();  // edges' directions shown
QIcon reverseEdges();
QIcon boundary();
QIcon lookAt();
QIcon parametric();
QIcon updateParametric();
QIcon updateAllParametric();
QIcon parameters();
QIcon editParametric();
QIcon dissociate();
QIcon makeParametric();
QIcon collapseAll();  // the tree's Collapse all: a folded branch's arrow  // view bar: look at the selected face
/// The application's icon: an iso cube cut through (two slabs and an empty
/// third), the blue gradients of the faces; transparent background.
QIcon application();
/// Draws that cube, centered on `center`, edge length `size` (pixels).
void paintApplicationCube(QPainter& p, const QPointF& center, double size);
QIcon detach();
QIcon channel(int number, const QColor& color);  // selection channel button
QIcon rotationCenter(bool reset);
QIcon turnView(bool clockwise);
QIcon rotationMode(int mode);
QIcon selectionAdd();
QIcon selectionRemove();
QIcon selectionEmpty();
QIcon changeColor();
QIcon resetColor();  // two arrows turning in a circle ("update")
QIcon circle();
QIcon disk();
QIcon arc();
QIcon ellipse();
QIcon ellipseArc();
QIcon rectangle();
QIcon restingShapes();  // mouse pointer: a field receiving the next click  // the type inside a broken frame
/// Isometric cube with the face seen from the given standard view highlighted.
QIcon view(V3d_TypeOfOrientation orientation);
QIcon fitAll();
QIcon fitSelected();
QIcon translation();
QIcon moveTo();
QIcon rotation();
/// Sub-shape selection buttons: a cube with its vertices / an edge / a face / the
/// whole solid highlighted.
QIcon subShapeType(TopAbs_ShapeEnum type);
/// Mouse cursor over a highlighted shape (hover pre-selection toggle).
QIcon hover();
/// Display mode buttons: a cube drawn in that mode.
QIcon displayMode(DisplayMode mode);
/// Display toggles: kShowPoints, kShowEdges or kShowFaces (one square, its
/// corners / outline / fill).
QIcon displayFlag(int flag);
/// Visibility eye of the scene tree.
enum class EyeState {
    Visible,          // black
    HiddenByParent,   // dark gray: visible itself, but its collection is hidden
    Hidden,           // light gray: hidden itself
    PartlyHidden,     // half black, half light gray: some of its faces are hidden
};
QIcon eye(EyeState state);
/// "Selectable" check mark of the scene tree (same three shades as the eye).
QIcon check(EyeState state);
/// Locked (Visible), locked by a folder (HiddenByParent), free (Hidden).
QIcon lock(EyeState state);
/// Tree column "mesh": 0 never meshed, 1 settings but no mesh now, 2 meshed (not shown
/// here), 3 its mesh shown in the active view.
QIcon meshState(int state, bool trouble = false);  // trouble: a red "!" (faces not meshed)
QIcon bezierPath();  // sketch: a curve, its nodes and handles
QIcon newNode();
QIcon mergeFaces();  // Modify: a face, its seam fading  // sketch: a curve, a node added on it (a green plus)
QIcon cutPlane();  // a cube cut by a slanted plane (magenta)
QIcon zebra();
QIcon curvature();  // Measure: a curve and its curvature comb  // 3D view bar: a ball striped black and white (reflection lines)
QIcon antialiasing();  // 3D view bar: a slanted line, stair-stepped on one half, smooth on the other
QIcon newSolid();
QIcon offset();  // Generate: a face and its offset copy, an arrow between  // New solid: a truncated pyramid (not the box)
QIcon triangulate();  // Mesh menu: a triangle cut into triangles
QIcon meshEdges();    // Mesh menu: the triangles' edges shown
QIcon clearMesh();    // Mesh menu: Triangulate's triangle crossed out
/// Shape import / export (cube with an incoming / outgoing arrow).
QIcon importShape();
/// Advanced shapes: a block between two quadrangles, a surface through curves.
QIcon block();
QIcon filling();
QIcon extrusion();
QIcon revolution();
QIcon duplicate();
QIcon scale();
QIcon projection();
QIcon normal();
QIcon closestPoints();
QIcon split();
QIcon fillet();
QIcon chamfer();
QIcon removeSubShapes();
QIcon addSubShapes();
QIcon fuse();
QIcon common();
QIcon cut();
QIcon exportShape();
}  // namespace icons
