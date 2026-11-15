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
QIcon translation();
QIcon rotation();
/// Sub-shape selection buttons: a cube with its vertices / an edge / a face / the
/// whole solid highlighted.
QIcon subShapeType(TopAbs_ShapeEnum type);
/// Mouse cursor over a highlighted shape (hover pre-selection toggle).
QIcon hover();
/// Display mode buttons: a cube drawn in that mode.
QIcon displayMode(DisplayMode mode);
/// Visibility eye shown in the scene tree: normal (visible) or grayed (hidden).
QIcon eye(bool visible);
/// Shape import / export (cube with an incoming / outgoing arrow).
QIcon importShape();
QIcon exportShape();
}  // namespace icons
