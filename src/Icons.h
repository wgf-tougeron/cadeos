// Toolbar icons, drawn procedurally with QPainter (no image files, no SVG dependency).
#pragma once

#include "Model.h"

#include <TopAbs_ShapeEnum.hxx>
#include <V3d_TypeOfOrientation.hxx>
#include <QIcon>

namespace icons {
QIcon primitive(PrimKind kind);
/// Isometric cube with the face seen from the given standard view highlighted.
QIcon view(V3d_TypeOfOrientation orientation);
QIcon fitAll();
QIcon fitSelected();
QIcon translation();
QIcon rotation();
/// Sub-shape selection buttons: a cube with its vertices / an edge / a face / the
/// whole solid highlighted.
QIcon subShapeType(TopAbs_ShapeEnum type);
/// Mouse cursor over a highlighted shape (hover pre-selection toggle).
QIcon hover();
/// Display mode buttons: a cube drawn in that mode.
QIcon displayMode(DisplayMode mode);
/// Visibility eye of the scene tree.
enum class EyeState {
    Visible,          // black
    HiddenByParent,   // dark gray: visible itself, but its collection is hidden
    Hidden,           // light gray: hidden itself
};
QIcon eye(EyeState state);
/// "Selectable" check mark of the scene tree (same three shades as the eye).
QIcon check(EyeState state);
/// Shape import / export (cube with an incoming / outgoing arrow).
QIcon importShape();
/// Advanced shapes: a block between two quadrangles, a surface through curves.
QIcon block();
QIcon filling();
QIcon extrusion();
QIcon revolution();
QIcon duplicate();
QIcon scale();
QIcon split();
QIcon removeSubShapes();
QIcon addSubShapes();
QIcon fuse();
QIcon common();
QIcon cut();
QIcon exportShape();
}  // namespace icons
