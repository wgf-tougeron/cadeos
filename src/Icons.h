// Toolbar icons, drawn procedurally with QPainter (no image files, no SVG dependency).
#pragma once

#include "Model.h"

#include <V3d_TypeOfOrientation.hxx>
#include <QIcon>

namespace icons {
QIcon primitive(PrimKind kind);
/// Isometric cube with the face seen from the given standard view highlighted.
QIcon view(V3d_TypeOfOrientation orientation);
QIcon fitAll();
/// Mouse cursor over a highlighted shape (hover pre-selection toggle).
QIcon hover();
/// Shape import / export (cube with an incoming / outgoing arrow).
QIcon importShape();
QIcon exportShape();
}  // namespace icons
