// Building shapes from other shapes: edge, wire, face, shell, solid, compound.
#pragma once

#include "Model.h"

#include <TopoDS_Shape.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <QString>
#include <vector>

namespace build {

/// True for the kinds that build() can make.
bool isBuildable(PrimKind kind);

/// Short description of what an operation expects, for tooltips.
QString inputHint(PrimKind kind);

/// Builds a shape of the given kind from the input shapes (whole objects or
/// sub-shapes). Returns a null shape and sets error if it cannot be built.
///  - Edge     : two vertices (a segment), or more (a spline through them, in order)
///  - Wire     : edges or wires, in any order, forming one connected wire
///  - Face     : edges or one wire forming one closed planar contour, or three
///               points or more (closed polyline, in order)
///  - Shell    : faces or shells, sewn together into one shell
///  - Solid    : one closed shell, or faces forming one
///  - Compound : anything
TopoDS_Shape make(PrimKind kind, const std::vector<TopoDS_Shape>& inputs, QString* error);

/// Polyline through points (in order), closed or not.
TopoDS_Shape polyline(const std::vector<gp_Pnt>& points, bool closed, QString* error);

/// Point on an edge at a fraction t of its length (0: start, 1: end).
bool pointOnEdge(const TopoDS_Shape& edge, double t, gp_Pnt& point);
/// Point on a face at relative positions (u, v) in its UV bounds (0..1).
bool pointOnFace(const TopoDS_Shape& face, double u, double v, gp_Pnt& point);

/// Iso-line of a face: along U (u constant... see below) at a relative position
/// t in [0, 1] of the face's parameter range. alongU: the curve where V is
/// constant (it runs in the U direction); otherwise U is constant.
TopoDS_Shape isoLine(const TopoDS_Shape& face, bool alongU, double t, QString* error);

/// Extrusion of a shape along a vector (point -> edge, edge -> face, face -> solid...).
/// bothSides: as far on the other side (the shape stays in the middle).
TopoDS_Shape extrusion(const TopoDS_Shape& shape, const gp_Vec& vector, QString* error,
                       bool bothSides = false);

/// Revolution of a shape around a straight edge (oriented first -> last vertex),
/// angle in degrees.
TopoDS_Shape revolution(const TopoDS_Shape& shape, const TopoDS_Shape& axis, double angleDeg,
                        QString* error, bool bothSides = false);

/// Copy of a shape scaled from a center point by a factor along X, Y and Z
/// (equal factors: an exact similarity; otherwise the geometry becomes B-splines).
TopoDS_Shape scale(const TopoDS_Shape& shape, const gp_Pnt& center, double fx, double fy, double fz,
                   QString* error);
/// Copy of a shape scaled along one direction only (from the plane through the
/// center, normal to the direction).
TopoDS_Shape scaleAlong(const TopoDS_Shape& shape, const gp_Pnt& center, const gp_Dir& direction,
                        double factor, QString* error);

/// The shape cut by the tools like with a knife: every piece is kept (nothing
/// is removed), pieces share their common boundaries.
TopoDS_Shape split(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& tools, QString* error);

enum class BooleanOp { Fuse, Common, Cut };
/// Fuse / Common: of all the shapes; Cut: the shapes minus the tools.
TopoDS_Shape boolean(BooleanOp op, const std::vector<TopoDS_Shape>& shapes,
                     const std::vector<TopoDS_Shape>& tools, QString* error);

/// Removes sub-shapes from a shape, with what depends on them (the edges and
/// faces through a removed vertex, the faces bordered by a removed edge); a
/// solid losing a face (edge, vertex) is opened into its remaining faces. The
/// rest is reassembled keeping the original type where possible (faces joined
/// by edges: shells; joined edges: wires); several pieces: a compound.
TopoDS_Shape removeSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& removed,
                             QString* error);
/// Adds shapes to a shape, reassembled the same way; touching faces / edges are
/// sewn together (a face with the same contour as a hole closes it).
TopoDS_Shape addSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& added,
                          QString* error);

/// The simplest form of a result: a compound (or compsolid) holding a single
/// shape is that shape, recursively (a fuse of two solids is a solid).
TopoDS_Shape simplest(const TopoDS_Shape& shape);

/// Independent copy of a shape (geometry included).
TopoDS_Shape copy(const TopoDS_Shape& shape);

/// Block (6 faces, 8 vertices) between two quadrangular faces: facing vertices are
/// matched automatically, the four side faces are ruled, the volume is closed.
TopoDS_Shape block(const TopoDS_Shape& face1, const TopoDS_Shape& face2, QString* error);

/// Surfaces through profiles (edges or wires, in order, all with the same number
/// of edges, all open or all closed). Facing vertices are matched automatically
/// (start vertex and direction). smooth: one surface through all the profiles per
/// edge column; otherwise one ruled surface between each pair of consecutive
/// profiles (breaks at each profile). Result: a face or a shell.
TopoDS_Shape filling(const std::vector<TopoDS_Shape>& profiles, bool smooth, QString* error);

}  // namespace build
