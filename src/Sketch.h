// Sketches: 2D elements (segments, arcs, circles) drawn on a plane, with
// geometric constraints kept satisfied by a solver. A sketch is an object of its
// own: its elements and constraints are kept (saved with it) so that it can be
// edited again; what it makes is an ordinary shape (faces for its closed
// contours, a hole for a contour inside another, wires for the open ones), which
// operations copy like any other shape (no link: editing the sketch later does
// not change what was made from it).
#pragma once

#include <gp_Ax3.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Curve.hxx>
#include <TopoDS_Shape.hxx>
#include <QJsonObject>
#include <QString>
#include <array>
#include <vector>

namespace sketch {

struct Element {
    // Curve: a fixed curve (the projection of any edge), from a to b.
    enum class Type { Segment, Arc, Circle, Curve, Point, Ellipse, Spline };
    Type type = Type::Segment;
    // Segment: a -> b. Arc: center c, counterclockwise from a to b (|a - c| is
    // the radius; the solver keeps |b - c| equal). Circle: center c, radius r.
    // Point: a. Ellipse: center c, a vertex of one axis a, the other half axis r.
    // Spline: through `points` (interpolate) or with them as poles.
    gp_Pnt2d a, b, c;
    double r = 0;
    std::vector<gp_Pnt2d> points;
    bool interpolate = true;
    // A path (Bezier, as in Inkscape): `points` are node, handle, handle, node... (3k + 1 of them: k cubic
    // pieces, a node's handles on each side of it); each node Corner (its handles free), Smooth (aligned) or
    // Symmetric (aligned and as long). `interpolate` is false.
    enum class Node { Corner, Smooth, Symmetric };
    bool bezier = false;
    std::vector<Node> nodes;  // one per node
    // An interpolated spline's tangent imposed at its start / end (a direction; its length does not matter).
    bool hasStartTangent = false, hasEndTangent = false;
    gp_Vec2d startTangent, endTangent;
    Handle(Geom2d_BSplineCurve) curve;  // Curve: in plane coordinates (never changed)
    bool auxiliary = false;  // a reference: drawn "---- - ----"
    QJsonObject source;      // projected: the edge it comes from ({uid, type, index}), made again on Update
};

/// A point or a curve of the sketch: an element's start (a), end (b) or center
/// (c), or the element itself. Element -1 is the plane's origin (a fixed point).
struct Ref {
    // Pole: a spline's point `index` (its first is also Start, its last End). Handle: a path's handle seen as a line,
    // from its node to its point `index` (constrained like a segment: horizontal, parallel, an angle...).
    enum class Part { Start, End, Center, Curve, Pole, Handle };
    int element = -1;
    Part part = Part::Start;
    int index = 0;
    bool isPoint() const { return part != Part::Curve && part != Part::Handle; }
    bool operator==(const Ref& o) const {
        return element == o.element && part == o.part && ((part != Part::Pole && part != Part::Handle) || index == o.index);
    }
    bool operator!=(const Ref& o) const { return !(*this == o); }
};

/// A plane's axes as a person drawing on it expects them: its Y up (the global Z brought onto the plane, the
/// global Y when the plane is about horizontal) and its X to the right, towards the positive side of its main
/// axis (the side the plane is seen from follows: OXY: X right, Y up; OYZ: Y right, Z up; OZX: X right,
/// Z up; a slightly turned plane alike).
gp_Ax3 uprightPlane(const gp_Pnt& origin, const gp_Dir& normal);

struct Constraint {
    enum class Type {
        Coincident, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal,
        // Dimensions (a value; "measure": shown, not imposed) and the anchor.
        Distance,            // two points, or a point and a segment (its line)
        HorizontalDistance,  // two points, along the plane's X direction
        VerticalDistance,    // ... along its Y direction
        Radius,              // an arc or a circle
        Angle,               // two segments, in degrees
        Anchor               // a point fixed at `target`
    };
    Type type = Type::Coincident;
    Ref first, second;  // one-reference types (arity 1): first only
    // The side: Tangent (segment: of the line; circles: +1 outside, -1 inside),
    // Distance to a line, horizontal / vertical distances, Angle (its turn).
    double sign = 1;
    double value = 0;      // dimensions (length, degrees)
    QString expression;    // a dimension given by the study's parameters ("h", "l / 2"); empty: its value
    QJsonObject source;    // an anchor snapped onto another object: that vertex / edge ({uid, type, index})
    bool measure = false;  // a dimension that measures only
    // Angle: the second segment taken backwards, so that the angle is the one
    // between the two far ends as seen from where the lines cross.
    bool reversed = false;
    gp_Pnt2d target;       // Anchor: where the point is
    bool hasText = false;  // a dimension's value placed by the user...
    gp_Pnt2d textAt;       // ...there
};

struct Sketch {
    gp_Ax3 plane;  // its origin and axes (u = X direction, v = Y direction)
    // Where the plane comes from (New sketch: {plane, origin, xdir, ydir} references), made again on Update.
    QJsonObject planeSource;
    std::vector<Element> elements;
    std::vector<Constraint> constraints;
};

/// How many references a constraint takes (1 or 2).
int arity(Constraint::Type type);
bool isDimension(Constraint::Type type);
/// A dimension's current value (from the geometry; degrees for an angle).
double measured(const Sketch& sketch, const Constraint& constraint);

/// A point of the plane in 3D, and back (the projection of a 3D point).
gp_Pnt toSpace(const Sketch& sketch, const gp_Pnt2d& p);
gp_Pnt2d toPlane(const Sketch& sketch, const gp_Pnt& p);

/// A fixed curve element from a curve of the plane (plane coordinates).
Element curveElement(const Handle(Geom2d_BSplineCurve)& curve);

/// An arc from three points (start, end, a point on it): center form. False
/// if they are aligned or two of them are the same.
bool arcThrough(const gp_Pnt2d& start, const gp_Pnt2d& end, const gp_Pnt2d& through, Element& arc);
double radiusOf(const Element& element);
/// The position of a point reference (the origin for element -1).
gp_Pnt2d pointOf(const Sketch& sketch, const Ref& ref);
/// A point of an element's curve, at a fraction t (0..1) of it.
gp_Pnt2d pointOn(const Element& element, double t);
/// The plane curve of an ellipse, a spline or a fixed curve (null otherwise or
/// if it cannot be made).
Handle(Geom2d_Curve) curve2dOf(const Element& element);

/// The edge of one element (null if it is degenerate: zero length, three aligned
/// points...).
TopoDS_Shape edgeOf(const Sketch& sketch, const Element& element);

/// The shape a sketch makes: its lines as they are (no face), the edges of
/// coincident ends sharing their vertex, plus the centers of its arcs and
/// circles (free vertices); a compound (one edge alone: that edge). `auxiliary`: the indices (from 1, in the shape's edge map) of
/// the auxiliary elements' edges.
TopoDS_Shape build(const Sketch& sketch, QString* error, std::vector<int>* auxiliary = nullptr);

/// The points a cursor can snap to (ends and centers of the elements, the
/// origin), with their references.
std::vector<std::pair<Ref, gp_Pnt2d>> snapPoints(const Sketch& sketch);

/// Whether a constraint can be made of these references (their kinds), and its
/// side for a tangency (from the current positions).
bool fits(const Sketch& sketch, Constraint& constraint);

/// Moves the elements so that every constraint holds, as little as possible
/// (the points of `held` move even less: the ones being dragged). False if the
/// constraints cannot all hold (the sketch is then left as it was).
bool solve(Sketch& sketch, const std::vector<Ref>& held = {});
/// The degrees of freedom left (0: fully constrained).
int freedom(const Sketch& sketch);
/// What the constraints fix completely: no motion they still allow moves it
/// (from the first-order motions, the null space of the constraints' Jacobian).
struct Fixedness {
    std::vector<bool> elements;  // every point of the element (and its radius)
    std::vector<std::array<bool, 3>> points;  // start, end, center of each element
    std::vector<std::vector<bool>> poles;     // a spline's points
    bool point(const Ref& ref) const;  // the origin: fixed
};
Fixedness fixedness(const Sketch& sketch);

/// Removes an element and the constraints using it.
void removeElement(Sketch& sketch, int element);
/// Two splines of the same kind (through points, B-spline poles or path) joined end to end made one (the first one
/// kept, the second removed); the constraints keep their points (renumbered), those between the two ends joined go.
/// False with `error` when they cannot be.
bool mergeSplines(Sketch& sketch, int first, int second, QString* error);
/// A spline's point number (0 = start, its last = end); -1: not one of its points.
int splinePointIndex(const Sketch& sketch, const Ref& ref);
/// A point added to a spline at `index` (0: before its start, its point count: after its end); the constraints
/// keep their points (references renumbered). False: not a spline.
bool insertSplinePoint(Sketch& sketch, int element, int index, const gp_Pnt2d& point);
/// A spline's point removed (two at least are left), with the constraints on it; false if it cannot.
bool removeSplinePoint(Sketch& sketch, int element, int index);
/// Where a point clicked on a spline goes among its points (through points: by its place along the curve; poles:
/// in the nearest side of the control polygon).
int splineInsertIndex(const Sketch& sketch, int element, const gp_Pnt2d& point);

/// A line of the sketch (a segment, or a path's handle line): its two ends; false if the reference is neither.
bool lineEnds(const Sketch& sketch, const Ref& ref, gp_Pnt2d& a, gp_Pnt2d& b);
/// A path's node at a point number (every third: 0, 3, 6...); -1 for a handle (or not a path).
int bezierNode(const Element& element, int index);
/// A node added to a path where it is nearest to `point` (the piece split there, its shape kept: a smooth node), or,
/// `atEnd` 0 / 1, a straight piece added before its start / after its end, to `point`. The constraints keep their
/// points. Returns the new node's point number (-1: not a path).
int insertBezierNode(Sketch& sketch, int element, const gp_Pnt2d& point, int atEnd = -1);
/// A path's node removed with its two handles (two nodes at least are left), and the constraints on them.
bool removeBezierNode(Sketch& sketch, int element, int index);

QJsonObject toJson(const Sketch& sketch);
bool fromJson(const QJsonObject& json, Sketch& sketch);

}  // namespace sketch
