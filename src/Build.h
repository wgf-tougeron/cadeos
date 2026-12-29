// Building shapes from other shapes: edge, wire, face, shell, solid, compound.
#pragma once

#include <Message_ProgressIndicator.hxx>
#include <Message_ProgressRange.hxx>

#include "Model.h"

#include <TopTools_DataMapOfShapeShape.hxx>

#include <TopoDS_Shape.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pnt.hxx>

#include <array>
#include <gp_Dir.hxx>
#include <gp_Vec.hxx>
#include <QString>
#include <functional>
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
/// tolerance: how far apart ends / edges / faces still join (wires, shells, compsolids).
TopoDS_Shape make(PrimKind kind, const std::vector<TopoDS_Shape>& inputs, QString* error, double tolerance = 1e-6);

/// Polyline through points (in order), closed or not.
TopoDS_Shape polyline(const std::vector<gp_Pnt>& points, bool closed, QString* error);

/// Point on an edge at a fraction t of its length (0: start, 1: end).
bool pointOnEdge(const TopoDS_Shape& edge, double t, gp_Pnt& point);
/// Point on connected edges (in order; wires: their edges) at a fraction t of
/// their total length (0: start of the first, 1: end of the last).
bool pointOnEdges(const std::vector<TopoDS_Shape>& edges, double t, gp_Pnt& point, QString* error);
/// Point on a face at relative positions (u, v) in its UV bounds (0..1).
bool pointOnFace(const TopoDS_Shape& face, double u, double v, gp_Pnt& point);

/// Iso-line of a face: along U (u constant... see below) at a relative position
/// t in [0, 1] of the face's parameter range. alongU: the curve where V is
/// constant (it runs in the U direction); otherwise U is constant.
/// Geometric center of shapes: center of mass of their volume if they have
/// solids, else of their area (faces), else of their length (edges), else the
/// mean of their vertices.
gp_Pnt centerOf(const std::vector<TopoDS_Shape>& shapes);
/// Relative position (0..1 in the face's UV bounds) of the projection of a
/// point on a face (the closest point of the face).
bool faceParameters(const TopoDS_Shape& face, const gp_Pnt& point, double& u, double& v, QString* error);
/// Iso-line of a face at the relative position t (0..1) of its UV bounds.
/// trim: only the parts inside the face (its boundary, holes included): one
/// edge, or a compound of several pieces; otherwise the whole iso-curve.
TopoDS_Shape isoLine(const TopoDS_Shape& face, bool alongU, double t, bool trim, QString* error);

/// Extrusion of a shape along a vector (point -> edge, edge -> face, face -> solid...).
/// bothSides: as far on the other side (the shape stays in the middle).
TopoDS_Shape extrusion(const TopoDS_Shape& shape, const gp_Vec& vector, QString* error,
                       bool bothSides = false);
/// Extrusion whose section is scaled along the way (like Salome's scaled
/// prism): at a distance d from the base, scaled by 1 + rate * d about the
/// base's geometric center, per global axis (rates.X() / Y() / Z(); equal:
/// uniform). Ruled between the two end sections: straight sides. Edges, wires
/// and faces (holes included).
/// turnDeg: the end section also turned by this angle about the axis through the base's center along the
/// vector (both sides: the start by minus it), the sides still straight lines between the two sections.
TopoDS_Shape scaledExtrusion(const TopoDS_Shape& shape, const gp_Vec& vector, const gp_XYZ& rates,
                             QString* error, bool bothSides = false, double turnDeg = 0);
/// Extrusion turning about the axis through the shape's geometric center along the vector, at a constant
/// rate, by angleDeg in all (exact: a sweep along the straight spine guided by a helix), scaled linearly to
/// endScale at the end (1: not scaled). Both sides: from -angle / 2 - endScale on the other side.
TopoDS_Shape twistedExtrusion(const TopoDS_Shape& shape, const gp_Vec& vector, double angleDeg, double endScale,
                              QString* error, bool bothSides = false);
/// Revolution (axis: a straight edge, oriented first -> last vertex) whose section is scaled linearly to
/// endScale at the end and turns about its own center by turnDeg in all, at a constant rate: a sweep along
/// the arc its geometric center describes (the scale exact; the turning guided by a curve wound about that
/// arc, approximated closely). The center must not lie on the axis.
TopoDS_Shape scaledRevolution(const TopoDS_Shape& shape, const TopoDS_Shape& axis, double angleDeg, double endScale,
                              double turnDeg, QString* error, bool bothSides = false);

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
/// Splits only some sub-shapes of a shape: what the tools cut in them (their
/// section with faces, edges...; their part inside solids) splits the whole
/// shape, so that the neighbors stay joined.
/// A fillet contour: tangent edges one after the other (the fillet follows them
/// all), from `start`.
struct FilletContour {
    std::vector<TopoDS_Shape> edges;  // in order along the contour
    gp_Pnt start;                     // where its relative position 0 is
    bool closed = false;
    double length = 0;
};
/// The contours of a shape's edges to fillet (an edge's tangent neighbors join
/// its contour); none if the edges cannot be filleted.
std::vector<FilletContour> filletContours(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges,
                                          QString* error);
/// The point of a contour at a relative position t (0..1).
gp_Pnt pointOnContour(const FilletContour& contour, double t);
/// Fillets on edges of a shape: one radius for all, or for each contour its
/// radius law (relative position 0..1 along the contour, radius), sorted by
/// position; a law with one point is a constant radius.
/// scale: the shape is scaled up by it for OpenCascade (fillets often fail on
/// small shapes, e.g. a model in meters: 100 works best), the result scaled back.
TopoDS_Shape fillet(const TopoDS_Shape& shape, const std::vector<FilletContour>& contours,
                    const std::vector<std::vector<std::pair<double, double>>>& laws, QString* error,
                    double scale = 1);

/// The two faces along a contour (those of its first edge); the first is the
/// reference face of an asymmetric chamfer unless `swapped`.
std::vector<TopoDS_Shape> contourFaces(const TopoDS_Shape& shape, const FilletContour& contour);
/// Chamfers on contours, each with its values (a, b): mode 0 one distance a;
/// 1 two distances (a on the reference face, b on the other); 2 distance a (on the
/// reference face) and angle b in degrees.
TopoDS_Shape chamfer(const TopoDS_Shape& shape, const std::vector<FilletContour>& contours, int mode,
                     const std::vector<std::pair<double, double>>& values, const std::vector<bool>& swapped,
                     QString* error, double scale = 1);

/// The shapes of a compound cut one another (no tools): a compound of the
/// pieces, sharing what they share.
TopoDS_Shape splitBetweenParts(const TopoDS_Shape& compound, QString* error);
/// Shapes cut by one another, as the parts of one compound (issue 222); `pieces`: each one's pieces, in order.
bool splitTogether(const std::vector<TopoDS_Shape>& shapes, std::vector<TopoDS_Shape>& pieces, QString* error);
/// `pieces` (optional): what the sub-shapes became (a compound of their pieces).
/// Between their parts, sub-shapes (issue 222): the sub-shapes `subShapes` of `shape` cut where they meet one another
/// and the `others` (other objects' sub-shapes or objects); the whole shape split there. `pieces`: the sub-shapes'.
TopoDS_Shape splitSubShapesTogether(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& subShapes,
                                    const std::vector<TopoDS_Shape>& others, QString* error, TopoDS_Shape* pieces = nullptr);
TopoDS_Shape splitSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& subShapes,
                            const std::vector<TopoDS_Shape>& tools, QString* error, TopoDS_Shape* pieces = nullptr);

enum class BooleanOp { Fuse, Common, Cut };
/// Fuse / Common: of all the shapes; Cut: the shapes minus the tools.
/// `warning`: what looks wrong in a result made all the same (OpenCascade's warnings; a fusion of
/// solids still giving several solids: tangent or only touching surfaces).
TopoDS_Shape boolean(BooleanOp op, const std::vector<TopoDS_Shape>& shapes,
                     const std::vector<TopoDS_Shape>& tools, QString* error, QString* warning = nullptr);

/// Removes sub-shapes from a shape, with what depends on them (the edges and
/// faces through a removed vertex, the faces bordered by a removed edge); a
/// solid losing a face (edge, vertex) is opened into its remaining faces. The
/// rest is reassembled keeping the original type where possible (faces joined
/// by edges: shells; joined edges: wires); several pieces: a compound.
/// Sub-shapes taken out of an object, assembled like it: faces joined into
/// shells (and solids kept), edges into wires...; the type of the object they
/// come from (`original`) decides, like for removeSubShapes. Deep copies.
TopoDS_Shape detached(const std::vector<TopoDS_Shape>& subShapes, TopAbs_ShapeEnum original,
                      QString* error);

TopoDS_Shape removeSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& removed,
                             QString* error);
/// Adds shapes to a shape, reassembled the same way; touching faces / edges are
/// sewn together (a face with the same contour as a hole closes it).
TopoDS_Shape addSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& added,
                          QString* error);

/// The simplest form of a result: a compound (or compsolid) holding a single
/// shape is that shape, recursively (a fuse of two solids is a solid).
TopoDS_Shape simplest(const TopoDS_Shape& shape);

/// Projection of a shape onto a target: a vertex onto any shape (its closest
/// point), edges / wires onto a face (normal projection).
TopoDS_Shape projection(const TopoDS_Shape& shape, const TopoDS_Shape& target, QString* error);

/// Unit normal of a face (its orientation taken into account), at the center of
/// its parameter range, or at the point of the face closest to `near`.
bool faceNormal(const TopoDS_Shape& face, const gp_Pnt* near, gp_Pnt& origin, gp_Dir& normal,
                QString* error);

/// Unit tangent of an edge (its orientation taken into account), at a position along it (0 start .. 1 end, by
/// length), or at the point of the edge closest to `near` (issue 205).
bool edgeTangent(const TopoDS_Shape& edge, const gp_Pnt* near, double position, gp_Pnt& origin, gp_Dir& tangent,
                 QString* error);

/// The closest points of two shapes (anywhere on them, not only at vertices).
bool closestPoints(const TopoDS_Shape& a, const TopoDS_Shape& b, gp_Pnt& onA, gp_Pnt& onB,
                   double& distance, QString* error);

/// Circle (edge) of a center, a normal and a radius; through three points.
TopoDS_Shape circle(const gp_Pnt& center, const gp_Dir& normal, double radius, QString* error);
TopoDS_Shape circle3(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c, QString* error);
/// Ellipse (edge) of a center, a normal, the direction of its major radius (in the plane: its
/// projection) and its two radii (the larger one along xDirection); an arc of it from a start to an
/// end angle (degrees, counterclockwise about the normal, 0 along xDirection).
/// A curve from its formulas x(t), y(t), z(t) (empty: 0) in the frame origin / X / Y (Y made perpendicular to X,
/// Z = X x Y), t from t0 to t1: a B-spline through that many points (periodic when it ends on its start). The formulas
/// may use the study's parameters (`parameters`).
TopoDS_Shape parametricCurve(const gp_Pnt& origin, const gp_Vec& x, const gp_Vec& y, const QString& fx, const QString& fy,
                             const QString& fz, double t0, double t1, int points,
                             const std::function<bool(const QString&, double&)>& parameters, QString* error = nullptr);

/// A body lofted from its outlines (a fuselage, a float, a nacelle drawn on three views): along X, symmetric about
/// the XZ plane. `plan`: its outline seen from above (its half-width |y| along X: one side, or both); `upper` and
/// `lower`: its top and bottom lines seen from the side (z along X). Sections across X where all three overlap
/// (closer together near the ends), each one a super-ellipse through them: widest at `widest` of its height from the
/// bottom, rounder or squarer above and below (`roundTop`, `roundBottom`: 2 an ellipse, more: squarer). `closed`: a
/// solid (flat ends). Null with `error` if it cannot be made.
TopoDS_Shape loftFromOutlines(const std::vector<TopoDS_Shape>& plan, const std::vector<TopoDS_Shape>& upper,
                              const std::vector<TopoDS_Shape>& lower, int sections, double roundTop, double roundBottom,
                              double widest, bool closed, QString* error = nullptr);

TopoDS_Shape ellipse(const gp_Pnt& center, const gp_Dir& normal, const gp_Dir& xDirection, double majorRadius,
                     double minorRadius, QString* error);
TopoDS_Shape ellipseArc(const gp_Pnt& center, const gp_Dir& normal, const gp_Dir& xDirection, double majorRadius,
                        double minorRadius, double startDeg, double endDeg, QString* error);
/// A profile (edge, wire, face, shell...) swept along a path (an edge or a wire).
/// keepOrientation: the section moves along the path without turning (a fixed trihedron).
/// `guide` (optional): a curve the section follows: turned to keep touching it, and with `scaleToGuide` scaled to
/// touch it all along (a variable section).
TopoDS_Shape sweep(const TopoDS_Shape& profile, const TopoDS_Shape& path, bool keepOrientation, QString* error,
                   const TopoDS_Shape& guide = TopoDS_Shape(), bool scaleToGuide = false);
/// A profile swept along a helix: turning about `axis` while moving along it by `pitch` per turn,
/// `turns` turns (fractions allowed); left-handed: turning the other way. Faces give solids.
TopoDS_Shape helicalSweep(const TopoDS_Shape& profile, const gp_Ax1& axis, double pitch, double turns,
                          bool leftHanded, QString* error);
/// Arc (edge) through three points (start, on the arc, end); or of a center,
/// from a start point to the direction of an end point (counterclockwise).
TopoDS_Shape arc3(const gp_Pnt& start, const gp_Pnt& middle, const gp_Pnt& end, QString* error);
TopoDS_Shape arcCenter(const gp_Pnt& center, const gp_Pnt& start, const gp_Pnt& end, QString* error);
/// The face inside a closed edge or wire (a disk from a circle).
/// The running computation's progress: the long OpenCascade algorithms report to it, and stop when it asks (the
/// status bar's Stop, Esc). Null: none (nothing can stop them).
void setProgress(const Handle(Message_ProgressIndicator)& indicator);
Message_ProgressRange progress();
TopoDS_Shape faceOf(const TopoDS_Shape& closedCurve, QString* error);
/// Merge faces: the shape's neighbouring faces on the same surface (coplanar, the same cylinder...) made one, and with
/// `edges` its edges following one another on the same curve too (OpenCascade's UnifySameDomain).
TopoDS_Shape mergeFaces(const TopoDS_Shape& shape, bool edges, QString* error);
/// The same, only among `faces` (sub-shapes of `shape`): the other faces and the edges they touch are kept.
TopoDS_Shape mergeFaces(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& faces, bool edges, QString* error);
/// Faces of different shapes: copies sewn together (common edges shared), then merged.
TopoDS_Shape mergeLooseFaces(const std::vector<TopoDS_Shape>& faces, bool edges, QString* error);
/// 2D fillets / chamfers at vertices (issue "Fillets 2D"): each given vertex of `shape` (a planar face's corner, a
/// planar wire's junction, open or closed) rounded with its radius, or cut at its two distances along its two edges.
TopoDS_Shape fillet2d(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& vertices, const std::vector<double>& radii,
                      QString* error);
TopoDS_Shape chamfer2d(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& vertices,
                       const std::vector<std::pair<double, double>>& distances, QString* error);
/// A filling through profiles that follows guides (a "surface loft"): its contour is the first and last profiles and
/// the curves joining their ends (a guide joining the same ends takes the place of the loft's side); the other guides
/// and the middle profiles are curves the surface goes through. Each guide must meet the profiles.
/// Two profiles (edges) joined by a surface tangent to `startFace` along the first and / or to `endFace` along the
/// second (null: free there): a four-sided tangent patch between them and the loft's sides.
TopoDS_Shape tangentLoft(const TopoDS_Shape& first, const TopoDS_Shape& second, const TopoDS_Shape& startFace,
                         const TopoDS_Shape& endFace, QString* error, QString* warning);
/// A blend surface between an edge on a face and an edge on another face: tangent to both (G1), and with `curvature`
/// of the same normal curvature across the edges too (G2); its sections are quintic curves, `tension1` / `tension2`
/// how far each side's tangency reaches (1: a third of the gap).
TopoDS_Shape blend(const TopoDS_Shape& edge1, const TopoDS_Shape& face1, const TopoDS_Shape& edge2, const TopoDS_Shape& face2,
                   bool curvature, double tension1, double tension2, QString* error);
/// A face deformed freely: its surface (made a B-spline, `detail` more spans each way) pulled so that each point of
/// `pulls` (on the face) moves by its vector, its control points moving as little as they can (and not those of
/// its border with `keepBorder`); the face keeps its contours (on the new surface). A new face.
TopoDS_Shape deformFace(const TopoDS_Shape& face, const std::vector<std::pair<gp_Pnt, gp_Vec>>& pulls, bool keepBorder,
                        int detail, double radius = 0, QString* error = nullptr);  // radius: of influence (0: none)
/// The outward normal of a face at the point of it nearest to `p` (null vector if none).
gp_Vec faceNormalAt(const TopoDS_Shape& face, const gp_Pnt& p);
/// A face extended beyond one of its sides (the one of `edge`) by `length`, its surface going on tangent (G1) or
/// with its curvature (G2); the whole face to its new bounds.
/// continuity: 2 curvature (G2), 1 tangent (G1), 0 the same surface (its own bounds widened: a cylinder stays one).
TopoDS_Shape extendFace(const TopoDS_Shape& face, const TopoDS_Shape& edge, double length, int continuity, QString* error);
/// A surface fitted to points (a scan, a mesh's nodes): over their mean plane, a `grid` x `grid` field of heights
/// (empty cells from the nearest points), approximated by a B-spline within `tolerance`; `deviation`: the largest
/// distance of the points to it. For sheets seen from one side (heights over a plane).
TopoDS_Shape fitSurface(const std::vector<gp_Pnt>& points, int grid, double tolerance, double* deviation, QString* error);
/// A curve on a face at a constant distance from an edge on it, measured on the surface (each point walked away
/// from the edge across it, in small steps staying on the surface); `flip`: the other side. An edge.
TopoDS_Shape offsetOnFace(const TopoDS_Shape& edge, const TopoDS_Shape& face, double distance, bool flip, QString* error);
TopoDS_Shape guidedFilling(const std::vector<TopoDS_Shape>& profiles, const std::vector<TopoDS_Shape>& guides, QString* error);
/// A Gordon surface through a network of curves: every profile crosses every guide; the surface goes exactly through
/// all of them (the profiles' loft plus the guides' loft minus the surface through their crossings).
TopoDS_Shape gordon(const std::vector<TopoDS_Shape>& profiles, const std::vector<TopoDS_Shape>& guides, QString* error);
/// Rectangle face in a plane (0: XY, 1: YZ, 2: ZX) from a corner (or its center).
/// A square face of side `size` centered on a point, normal to a vector.
/// Restore (untrim / extend): the edge's curve between the relative parameters tMin and
/// tMax of the edge (0 and 1: the edge itself; below 0 or above 1: beyond its ends, the
/// curve extended if it ends there).
TopoDS_Shape restoreEdge(const TopoDS_Shape& edge, double tMin, double tMax, QString* error);
/// The boundary of a shape (issue 167): of solids / a compsolid, the faces held by one solid only, as shells;
/// of faces / a shell, the edges held by one face only, as wires; of edges / a wire, the free ends (vertices).
/// One piece: that piece; several: a compound. Null with `error` when there is none (closed).
TopoDS_Shape boundary(const TopoDS_Shape& shape, QString* error);
/// A face filling a closed contour of any number of edges, tangent along each edge to its support face
/// (`supports`, one per edge in the same order; null: none, the face only goes through the edge).
/// `warning`: where the face could not be made tangent (the contour leaving the tangent plane at a corner...).
TopoDS_Shape tangentFilling(const std::vector<TopoDS_Shape>& edges, const std::vector<TopoDS_Shape>& supports, QString* error,
                            QString* warning = nullptr, const std::vector<double>& strengths = {});  // strengths: 0..1
/// The edge lies on the face (one of its edges, or on its surface at a few points, within `tolerance`).
bool liesOn(const TopoDS_Edge& edge, const TopoDS_Face& face, double tolerance);
/// Edges joined end to end (a chain, in any order and direction) made one B-spline edge (issue 204): the vertices
/// between them are gone; the curves are kept exactly (converted to B-splines and concatenated).
TopoDS_Shape mergeEdges(const std::vector<TopoDS_Shape>& edges, QString* error);
/// Curvature combs of the shape's edges: at `teeth` points along each edge, a line on the convex side (away from
/// the center of curvature) as long as the curvature times `scale`, and the line through their ends. `largest`:
/// the largest curvature met (1 / the smallest radius).
TopoDS_Shape curvatureCombs(const TopoDS_Shape& shape, int teeth, double scale, double* largest);
/// The normals of the shape's faces (their outward side): a grid of `count` x `count` lines of `length` per face.
TopoDS_Shape faceNormals(const TopoDS_Shape& shape, int count, double length);
/// A curvature map of the shape's faces: their mesh (`deflection`) with a value per node. measure: 0 mean, 1
/// Gaussian, 2 the largest |principal curvature|, 3 the smallest radius (1 / the largest |principal|).
struct CurvatureMap {
    std::vector<gp_Pnt> nodes;
    std::vector<std::array<int, 3>> triangles;
    std::vector<double> values;  // per node
    std::vector<gp_Dir> normals;  // per node (outward)
    double low = 0, high = 0;
};
CurvatureMap curvatureMap(const TopoDS_Shape& shape, int measure, double deflection);
/// The draft angle of the shape's faces for a pull direction: its mesh with, per node, 90 - the angle between the
/// outward normal and the direction (degrees: positive, the face can leave the mold along it; negative: undercut).
CurvatureMap draftMap(const TopoDS_Shape& shape, const gp_Dir& direction, double deflection);
/// The silhouette (parting) lines of the shape's faces for a direction: where the surface is parallel to it (its
/// normal perpendicular), found on a grid of each face and followed; edges (polylines fitted).
TopoDS_Shape silhouette(const TopoDS_Shape& shape, const gp_Dir& direction, int grid, QString* error);
/// Continuity across edges shared by two faces (the shape's, or the given edges'): at `samples` points along each,
/// the gap between the two faces (G0), the angle between their normals (G1, degrees) and the jump of their normal
/// curvature across the edge (G2, relative: |k1 - k2| / max(|k1|, |k2|), 0 when both are flat).
struct ContinuitySample {
    gp_Pnt at;
    double gap = 0, angle = 0, curvatureJump = 0;
};
struct EdgeContinuity {
    int edge = 0;  // its index in the shape's edge map (from 1)
    std::vector<ContinuitySample> samples;
    double gap = 0, angle = 0, curvatureJump = 0;  // the largest
};
std::vector<EdgeContinuity> continuity(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, int samples);
/// A ruled surface (a band) along edges lying on a face, `length` wide: leaving the face at `angle` degrees from
/// its tangent plane, across the edge (0: tangent, away from the face; 90: along its normal); `flip`: the other
/// side; `bothSides`: as much on the other side. One face per edge (several: a shell, sewn).
TopoDS_Shape ruledSurface(const std::vector<TopoDS_Shape>& edges, const TopoDS_Shape& face, double angle, double length,
                          bool flip, bool bothSides, QString* error);
/// A 3D path (cubic Bezier pieces, like a sketch's path): its nodes, each with a type, its handles' lengths (factors of
/// a third of the distance to the next / previous node) and what it is tangent to (null: nothing; an edge: along it
/// where it passes nearest; a face: in its tangent plane at the point of contact).
struct PathNode {
    enum class Type { Corner, Smooth, Symmetric };
    gp_Pnt point;
    Type type = Type::Smooth;
    double in = 1, out = 1;
    TopoDS_Shape tangent;
    bool normal = false;  // a face: along its normal there (not in its tangent plane)
    /// Its out handle dragged: from the node to its out handle point (the last node of an open path: its in one).
    bool custom = false;
    gp_Vec handle;
    /// Its in handle dragged: from the node to its in handle point (Smooth: only its length counts, it stays opposite
    /// the out one; Symmetric: the out one is its opposite).
    bool customIn = false;
    gp_Vec inHandle;
};
/// The path's edge (one B-spline edge), and its handles (each node's in / out points) for display.
TopoDS_Shape path3d(const std::vector<PathNode>& nodes, bool closed, std::vector<std::pair<gp_Pnt, gp_Pnt>>* handles,
                    QString* error);
/// The same inside `shape` (its edges): the chain becomes that one edge in its wires and faces (their curves on the
/// faces made again); the vertices between them must be on no other edge.
TopoDS_Shape mergeEdgesIn(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, QString* error);
/// The shape with these edges (their own sense: their curve's) and faces (their normal) reversed. Faces of
/// solids are not (a solid gives its faces' side): they are counted in `kept`. `history` (optional): each
/// sub-shape changed -> what it became.
TopoDS_Shape reverse(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges,
                     const std::vector<TopoDS_Shape>& faces, int* kept,
                     TopTools_DataMapOfShapeShape* history = nullptr);
/// A face on another face's surface (the whole surface, untrimmed), bounded by closed contours of edges / wires
/// (several: the outer one and holes). The edges need not lie exactly on the surface: they are projected onto it,
/// their tolerance grows to how far off they are (ends a little apart are joined). Null with `error` otherwise.
TopoDS_Shape faceOnFace(const TopoDS_Shape& face, const std::vector<TopoDS_Shape>& contour, QString* error);
/// The face's surface over the relative U / V bounds of the face's UV box (0..1: the face
/// without its trimming and holes; beyond: the surface extended if it ends there).
TopoDS_Shape restoreFace(const TopoDS_Shape& face, double uMin, double uMax, double vMin, double vMax,
                         QString* error);
/// Offset of a face or a shell by a distance (along its normals; negative: the other way); `fill`:
/// the solid between the shape and its offset. Null with a message when OpenCascade cannot.
TopoDS_Shape offset(const TopoDS_Shape& shape, double distance, bool fill, QString* error);

/// Sewing: faces (and edges) of the shapes closer than the tolerance merged, shared
/// edges and vertices made one; freeEdges: how many edges are still free after.
TopoDS_Shape sew(const std::vector<TopoDS_Shape>& shapes, double tolerance, bool nonManifold, int* freeEdges,
                 QString* error);
TopoDS_Shape plane(const gp_Pnt& center, const gp_Vec& normal, double size, QString* error);
/// A square face of side size through three points, centered on their middle, its sides
/// parallel and perpendicular to the first two points' line.
TopoDS_Shape planeThroughPoints(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c, double size, QString* error);
TopoDS_Shape rectangle(const gp_Pnt& at, int plane, double width, double height, bool centered,
                       QString* error);

/// Faces joined by their edges into shells, edges joined by their vertices
/// into wires (other shapes as they are): one shape, or a compound of them.
TopoDS_Shape connected(const std::vector<TopoDS_Shape>& shapes);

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

/// Sheet metal: a flange along a straight edge of a plate (a planar face with a parallel one behind it): bent by the
/// angle (degrees) with that inner radius towards the face's side (down: the other side), then going on by the length.
TopoDS_Shape flange(const TopoDS_Shape& shape, const TopoDS_Shape& edge, double length, double angleDeg, double radius,
                    bool down, QString* error = nullptr);
/// Sheet metal: the plate unfolded flat, the face clicked staying in place; each bend (a cylindrical face) is laid flat
/// over (inner radius + k x thickness) x its angle (the neutral fiber, k: the K-factor).
TopoDS_Shape unfold(const TopoDS_Shape& shape, const TopoDS_Shape& baseFace, double kFactor, QString* error = nullptr);

/// Sheet metal: the plate bent along a straight line lying on one of its faces (a sketch's line...): the side the
/// line's left (otherSide: right) turned by the angle with that inner radius towards the face's side (down: the other
/// side); the flat length the bend takes is (radius + k x thickness) x angle (unfolded: the plate as it was).
TopoDS_Shape bendAlong(const TopoDS_Shape& shape, const TopoDS_Shape& line, double angleDeg, double radius,
                       double kFactor, bool down, bool otherSide, QString* error = nullptr);

/// A solid hollowed out with walls of that thickness, the faces given left open (none: a closed hollow), the walls
/// inside the solid (outward: outside it).
TopoDS_Shape hollow(const TopoDS_Shape& solid, const std::vector<TopoDS_Shape>& openFaces, double thickness,
                    bool outward, QString* error = nullptr);

/// A real thread cut into a cylindrical face (a shaft: outside; a hole: inside): a 60-degree V groove along a helix
/// of that pitch, depth 0 = ISO (0.6134 x pitch), over the face's length (or less), right-handed unless told.
TopoDS_Shape thread(const TopoDS_Shape& shape, const TopoDS_Shape& face, double pitch, double depth, double length,
                    bool leftHanded, double angleDeg = 60, double width = 0, QString* error = nullptr);

/// Gear teeth: their numbers (addendum, dedendum, shift in modules; backlash a length).
struct GearParams {
    int teeth = 20;
    double pressureDeg = 20, helixDeg = 0, length = 0;
    double addendum = 1, dedendum = 1.25, shift = 0, backlash = 0;
};
/// What came out (diameters; a rack: tip = addendum, root = dedendum as heights).
struct GearInfo {
    double module = 0, pitchDiameter = 0, tipDiameter = 0, rootDiameter = 0;
};
/// Involute gear teeth on a pitch circle (two gears on tangent pitch circles mesh, with the same module): the circle
/// (an edge: the toothed outline), a disk (a toothed face) or a cylindrical face of `shape` (a shaft: outer teeth, a
/// hole: inner teeth; over the face's length or less, straight or helical). The module comes from the circle and the
/// number of teeth.
TopoDS_Shape gearTeeth(const TopoDS_Shape& shape, const TopoDS_Shape& input, const GearParams& g, QString* error = nullptr,
                       GearInfo* info = nullptr);
/// Rack teeth on a planar face of `shape` (the face is the pitch line): along the edge given (else its longest edge).
TopoDS_Shape rackTeeth(const TopoDS_Shape& shape, const TopoDS_Shape& face, const TopoDS_Shape& along, const GearParams& g,
                       double module, QString* error = nullptr, GearInfo* info = nullptr);

/// Faces tapered (a draft for molds): each turned by the angle about its line on the neutral plane, so that it leans
/// away from the pull direction (OpenCascade's draft angle).
TopoDS_Shape taperFaces(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& faces, const gp_Dir& pull,
                        const TopoDS_Shape& neutralFace, double angleDeg, QString* error = nullptr);

/// A text written with a font file (TrueType...), its letters that high (the font's size), on the pen's plane from its
/// origin along its X direction: faces (filled) or their outlines.
TopoDS_Shape text(const QString& text, const QString& fontPath, double size, const gp_Ax3& pen, bool filled,
                  QString* error = nullptr);

/// Holes drilled into a planar face at the points (projected on it): type 0 simple, 1 counterbore (a wider head of that
/// diameter and depth), 2 countersink (a cone of that diameter and angle); depth 0 = through everything.
TopoDS_Shape holes(const TopoDS_Shape& shape, const TopoDS_Shape& face, const std::vector<gp_Pnt>& points, int type,
                   double diameter, double depth, double headDiameter, double headDepth, double headAngleDeg,
                   QString* error = nullptr);

}  // namespace build
