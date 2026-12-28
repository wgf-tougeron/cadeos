#pragma once

#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <QString>

#include <vector>

/// Assemblies: mates between parts (coincident, parallel, concentric, distance...) and a solver moving the parts
/// (their placements only, never their geometry). GUI-independent.
namespace assembly {

/// What a mate sees of a sub-shape: a point (a vertex, a sphere's center), an axis (a straight edge, a circle, a
/// cylinder, a cone) or a plane (a planar face), in the part's own coordinates (before its placement).
struct Geom {
    enum class Type { None, Point, Axis, Plane };
    Type type = Type::None;
    gp_Pnt p;
    gp_Dir d;  // an axis' direction, a plane's (outward) normal
};
Geom geomOf(const TopoDS_Shape& sub);

/// Gear: the second part turns about its axis by -value x what the first turns about its own (flip: the same way);
/// Rack: the second part slides along its direction by value (a radius) x what the first turns. Both link motions,
/// not positions: from the placements before (see solve's `previous`).
/// Joints (the motions they leave): Rigid (none), Revolute (turning about the axis), Slider (sliding along the
/// direction), Cylindrical (both), Planar (in the plane), Ball (turning about the point); Rigid, Revolute and
/// Slider keep the parts' relative position from when the joint was made (`rel`, `value`).
/// Helical (turning about the axis, sliding by value = the pitch per turn), PointContact (a point of the second part
/// on the plane: `c`), SphereCylinder (a point of the second part on the axis: `c`), LineContact (a line of the
/// second part in the plane: `c`, `v`), PinSphere (the ball joint, the turning about `v` held).
enum class Kind { Coincident, Parallel, Perpendicular, Concentric, Distance, Angle, Fix, Gear, Rack,
                  Rigid, Revolute, Slider, Cylindrical, Planar, Ball, Helical, PointContact, SphereCylinder, LineContact,
                  PinSphere };
struct Mate {
    Kind kind = Kind::Coincident;
    int a = -1, b = -1;  // parts (indices); Fix: a only
    Geom ga, gb;
    double value = 0;    // a distance, an angle (degrees); Revolute: the offset along the axis when made
    bool flip = false;   // planes: aligned instead of facing each other; distances: the other side
    gp_Trsf rel;         // joints: the second part's placement relative to the first's when made
    bool hasRel = false; // (joints made before 2026-12-28 but Rigid / Slider: none, two sub-shapes instead)
    gp_Pnt c;            // a point of the second part when made (in the first part's coordinates)
    gp_Dir v;            // a direction of the second part when made (same)
};

struct Result {
    bool ok = false;
    std::vector<gp_Trsf> moves;  // per part: applied before its placement (new placement = move * placement)
    double residual = 0;
    int freedom = 0;             // degrees of freedom left (of the parts that can move)
    QString message;
};

/// The parts moved so that every mate holds, each as little as it can; `weights`: how easily each part moves (a
/// small weight: it stays); fixed parts do not move. `size`: the assembly's size (scales the rotations).
/// A point of a part pulled towards a place (a drag): reached as near as the mates let it, after them.
struct Target {
    int part = -1;
    gp_Pnt local;  // the point, in the part's coordinates before its placement
    gp_Pnt place;  // where it is pulled to
};

/// `previous`: where the parts were just before (gears and racks link the motions from there; empty: `placements`).
/// `target`: a point pulled (the mates hold first; then the smallest motion bringing it nearest: a part that can
/// slide slides, one that can only turn turns).
Result solve(const std::vector<gp_Trsf>& placements, std::vector<bool> fixed, const std::vector<double>& weights,
             const std::vector<Mate>& mates, double size, const std::vector<gp_Trsf>& previous = {},
             const Target* target = nullptr);

/// A short name of a mate kind (and its id in files).
QString kindName(Kind k);
QString kindId(Kind k);
bool kindFromId(const QString& id, Kind& k);

}  // namespace assembly
