// Surfacing: curves and surfaces for shaping free forms (blend curves, conics, two-view curves,
// sweeps along rails, rebuilding, matching...). GUI-independent, like Build.
#pragma once

#include <QString>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <optional>
#include <vector>

namespace surf {

/// One end of a blend: the edge, which end (the one nearest to the other edge, or the other one), the
/// continuity with it (0: G0, only joined; 1: G1, tangent; 2: G2, same curvature) and the tension (how far
/// its tangency reaches, 1 by default).
struct BlendEnd {
    TopoDS_Shape edge;
    bool otherEnd = false;
    int continuity = 2;
    double tension = 1;
};

/// A curve from an end of an edge to an end of another one (a Bezier of degree 5), joined to each with the
/// continuity asked. The ends taken by default: the two nearest to each other.
TopoDS_Shape blendCurve(const BlendEnd& first, const BlendEnd& second, QString* error);

/// A conic arc from `start` to `end`, tangent there to the lines towards `apex` (where the two tangents
/// meet); rho in (0, 1): below 0.5 an ellipse, 0.5 a parabola, above a hyperbola (closer to the apex).
TopoDS_Shape conic(const gp_Pnt& start, const gp_Pnt& apex, const gp_Pnt& end, double rho, QString* error);

/// A 3D curve from two of its views: each curve pushed along its direction (none: the normal of its
/// plane), the curve where the two extrusions meet.
TopoDS_Shape combine(const TopoDS_Shape& first, std::optional<gp_Dir> firstDirection, const TopoDS_Shape& second,
                     std::optional<gp_Dir> secondDirection, QString* error);

}  // namespace surf
