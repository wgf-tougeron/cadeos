// Sketches: 2D elements (segments, arcs, circles) drawn on a plane. A sketch is
// an object of its own: its elements are kept (saved with it) so that it can be
// edited again; what it makes is an ordinary shape (faces for its closed
// contours, a hole for a contour inside another, wires for the open ones), which
// operations copy like any other shape (no link: editing the sketch later does
// not change what was made from it).
#pragma once

#include <gp_Ax3.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <TopoDS_Shape.hxx>
#include <QJsonObject>
#include <QString>
#include <vector>

namespace sketch {

struct Element {
    enum class Type { Segment, Arc, Circle };
    Type type = Type::Segment;
    // Segment: a -> b. Arc: from a to b through c. Circle: center c, radius r.
    gp_Pnt2d a, b, c;
    double r = 0;
};

struct Sketch {
    gp_Ax3 plane;  // its origin and axes (u = X direction, v = Y direction)
    std::vector<Element> elements;
};

/// A point of the plane in 3D, and back (the projection of a 3D point).
gp_Pnt toSpace(const Sketch& sketch, const gp_Pnt2d& p);
gp_Pnt2d toPlane(const Sketch& sketch, const gp_Pnt& p);

/// The edge of one element (null if it is degenerate: zero length, three aligned
/// points...).
TopoDS_Shape edgeOf(const Sketch& sketch, const Element& element);

/// The shape a sketch makes: faces for its closed contours (a contour inside
/// another one is a hole), wires for the open ones; a compound if several.
TopoDS_Shape build(const Sketch& sketch, QString* error);

/// The points a cursor can snap to: ends of segments and arcs, centers.
std::vector<gp_Pnt2d> snapPoints(const Sketch& sketch);

QJsonObject toJson(const Sketch& sketch);
bool fromJson(const QJsonObject& json, Sketch& sketch);

}  // namespace sketch
