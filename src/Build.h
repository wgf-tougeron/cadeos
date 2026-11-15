// Building shapes from other shapes: edge, wire, face, shell, solid, compound.
#pragma once

#include "Model.h"

#include <TopoDS_Shape.hxx>
#include <QString>
#include <vector>

namespace build {

/// True for the kinds that build() can make.
bool isBuildable(PrimKind kind);

/// Short description of what an operation expects, for tooltips.
QString inputHint(PrimKind kind);

/// Builds a shape of the given kind from the input shapes (whole objects or
/// sub-shapes). Returns a null shape and sets error if it cannot be built.
///  - Edge     : two vertices
///  - Wire     : edges or wires, in any order, forming one connected wire
///  - Face     : edges or one wire forming one closed planar contour
///  - Shell    : faces or shells, sewn together into one shell
///  - Solid    : one closed shell, or faces forming one
///  - Compound : anything
TopoDS_Shape make(PrimKind kind, const std::vector<TopoDS_Shape>& inputs, QString* error);

}  // namespace build
