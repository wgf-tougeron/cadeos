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

/// A sweep through profiles along a path, built as sections placed along it then skinned (B-spline
/// surfaces): the profiles (edges, wires or faces, all alike: as many wires and edges) are blended from one
/// to the next; each one is placed where it is nearest to the path. The sections turn with the path
/// (rotation-minimizing frames), keep their orientation, or face a guide; touching the guide, they are scaled
/// to reach it all along (a second rail). Along the way: the scale reaching endScale at the end, a turning of
/// turnDeg in all (both linear). Faces make a solid (closed at its ends).
struct SweepSpec {
    std::vector<TopoDS_Shape> profiles;
    TopoDS_Shape path;
    TopoDS_Shape guide;        // optional
    bool touchGuide = false;   // scaled to keep touching the guide (a second rail)
    bool widthOnly = false;    // touching the guide: scaled towards it only (not across)
    bool keepOrientation = false;
    double endScale = 1;
    double turnDeg = 0;
    int sections = 40;         // along the path (the profiles' own places added)
};
TopoDS_Shape sweep(const SweepSpec& spec, QString* error);

/// A face on a closed contour of edges, joined to the faces along it with the continuity asked (0: G0,
/// 1: G1, 2: G2) where an edge has one (supports[i], null: none, joined only), passing through the inner
/// curves and points given. detail: 1 (fast, rough) to 5 (fine). The errors reached are said in `report`;
/// `warning`: what was clearly not reached (an angle above 1 degree, a curvature off by more than 10 %).
TopoDS_Shape boundarySurface(const std::vector<TopoDS_Shape>& edges, const std::vector<TopoDS_Shape>& supports,
                             int continuity, const std::vector<TopoDS_Shape>& through, int detail, QString* report,
                             QString* warning, QString* error);

/// A surface through profiles (edges or wires, alike), smooth through all of them, leaving the first one
/// tangent to startFace and reaching the last one tangent to endFace (either may be null: free there).
TopoDS_Shape tangentLoft(const std::vector<TopoDS_Shape>& profiles, const TopoDS_Shape& startFace,
                         const TopoDS_Shape& endFace, QString* error);

/// Rebuilding: faces' surfaces and free edges' curves fitted again (B-splines of the degree and number of
/// poles asked, on the same parameters: trims kept), smoothed (0: none, towards 1: straighter), ends and
/// corners kept. The object (a copy) with them; subShapes: its faces / edges to rebuild (empty: all).
/// deviation: the largest distance to the old geometry.
struct RebuildSpec {
    int degree = 3;
    int poles = 8;
    double smoothing = 0;
};
TopoDS_Shape rebuild(const TopoDS_Shape& object, const std::vector<TopoDS_Shape>& subShapes, const RebuildSpec& spec,
                     double* deviation, QString* error);

/// A face's side (its edge `edge`) moved onto a target edge, the face joined to the target's face with the
/// continuity asked (0: G0, 1: G1, 2: G2; null targetFace: G0); its poles changed near that side only, the
/// change fading out over `reach` (0..1: the part of the face across it). The object (a copy) with it.
TopoDS_Shape matchSurface(const TopoDS_Shape& object, const TopoDS_Shape& face, const TopoDS_Shape& edge,
                          const TopoDS_Shape& targetEdge, const TopoDS_Shape& targetFace, int continuity, double reach,
                          QString* report, QString* error);

/// Two surfaces (faces or shells) cut by each other, a side of each kept (by default the side the other
/// one's normal points to; flip: the other side), the pieces kept sewn into one shell.
TopoDS_Shape trim(const TopoDS_Shape& first, const TopoDS_Shape& second, bool flipFirst, bool flipSecond,
                  QString* error);

/// A fillet between two surfaces that need not touch: a ball of the radius rolling on both, on the side
/// of each towards the other (flip: the other side). Its section: 0 circular, 1 curvature-continuous (G2,
/// tension), 2 conic (rho). trimFaces: the two surfaces cut along the fillet and sewn with it (one shell);
/// otherwise the fillet alone.
struct FaceFilletSpec {
    double radius = 1;
    bool flipFirst = false, flipSecond = false;
    int section = 0;
    double rho = 0.5, tension = 1;
    bool trimFaces = true;
};
TopoDS_Shape faceFillet(const TopoDS_Shape& first, const TopoDS_Shape& second, const FaceFilletSpec& spec,
                        QString* warning, QString* error);

/// Each face of a shape offset by a distance going linearly from `start` to `end` along its U (or V)
/// parameter (a tapering skin); the faces keep their trims, a shell is sewn again.
TopoDS_Shape variableOffset(const TopoDS_Shape& shape, bool alongV, double start, double end, QString* error);

/// The surface half way between each face of a shape and another shape (the middle of each point and its
/// nearest point on the other one); the faces keep their trims, a shell is sewn again.
TopoDS_Shape midSurface(const TopoDS_Shape& shape, const TopoDS_Shape& other, QString* error);

/// A face extended past a limit cut back on it: the piece of `extended` holding `original`'s middle, cut by
/// `limit` (a surface); null and why if the limit does not cut it.
TopoDS_Shape cutAtLimit(const TopoDS_Shape& extended, const TopoDS_Shape& original, const TopoDS_Shape& limit,
                        QString* error);

/// Flat shapes (edges, wires, faces lying in a plane) wrapped onto a face: their plane's coordinates around
/// `reference` (null: their middle) become lengths on the face around `at` (null: the face's middle), along its
/// U and V directions (turned by angleDeg). Exact on cylinders and cones' sides, close elsewhere.
TopoDS_Shape wrap(const std::vector<TopoDS_Shape>& shapes, const TopoDS_Shape& face, std::optional<gp_Pnt> reference,
                  std::optional<gp_Pnt> at, double angleDeg, QString* error);

/// A face laid flat (in the XY plane, at the origin): unrolled strip by strip, lengths kept along its grid
/// (exact for cylinders, cones and other developable faces). distortion: the largest relative stretch left.
TopoDS_Shape flatten(const TopoDS_Shape& face, double* distortion, QString* error);

/// A shape bent to follow a curve: its coordinates along a straight edge (the base) become lengths along
/// the curve, its offsets from the base turn with the curve (rotation-minimizing frames). stretch: the base's
/// length laid on the whole curve (otherwise lengths kept). Faces are fitted again (B-splines).
TopoDS_Shape flow(const TopoDS_Shape& shape, const TopoDS_Shape& base, const TopoDS_Shape& curve, bool stretch,
                  QString* error);

/// Each point's distance to a shape (its faces; without faces, its edges and vertices).
std::vector<double> distancesTo(const TopoDS_Shape& shape, const std::vector<gp_Pnt>& points);

/// Faces of an object removed and each hole they leave filled again (New face > Continuity's surface),
/// joined to the faces around with the continuity asked; the object sewn again (a solid stays a solid).
TopoDS_Shape patchFaces(const TopoDS_Shape& object, const std::vector<TopoDS_Shape>& faces, int continuity, int detail,
                        QString* report, QString* warning, QString* error);

}  // namespace surf
