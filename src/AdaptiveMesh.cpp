#include "AdaptiveMesh.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <IMeshTools_Parameters.hxx>
#include <Poly_Triangulation.hxx>
#include <TopLoc_Location.hxx>
#include <cstdio>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <ShapeAnalysis_Curve.hxx>
#include <map>
#include <BRepAdaptor_Surface.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_Curve.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <queue>
#include <thread>
#include <tuple>
#include <unordered_map>

namespace adaptivemesh {

namespace {

// ---------------------------------------------------------------- edges

/// Distance from p to the segment [a, b].
double segmentDistance(const gp_Pnt& p, const gp_Pnt& a, const gp_Pnt& b) {
    const gp_Vec ab(a, b), ap(a, p);
    const double l2 = ab.SquareMagnitude();
    if (l2 <= 0) return ap.Magnitude();
    const double t = std::clamp(ap.Dot(ab) / l2, 0.0, 1.0);
    return gp_Vec(a.Translated(ab * t), p).Magnitude();
}

struct EdgeNodes {
    std::vector<double> params;  // increasing, first and last = the edge's range
    std::vector<int> nodes;      // global node of each parameter
};

/// Cuts [t0, t1] until every chord stays within the tolerance of the curve
/// (checked at 15 points between its ends).
void refineCurve(const BRepAdaptor_Curve& curve, double tol, double t0, const gp_Pnt& p0, double t1, const gp_Pnt& p1,
                 int depth, std::vector<std::pair<double, gp_Pnt>>& out) {
    constexpr int kSamples = 16;
    double worst = 0;
    for (int k = 1; k < kSamples; ++k) {
        const double t = t0 + (t1 - t0) * k / kSamples;
        worst = std::max(worst, segmentDistance(curve.Value(t), p0, p1));
    }
    if (worst > tol && depth < 48 && p0.Distance(p1) > tol * 1e-3) {
        const double tm = 0.5 * (t0 + t1);
        const gp_Pnt pm = curve.Value(tm);
        refineCurve(curve, tol, t0, p0, tm, pm, depth + 1, out);
        out.push_back({tm, pm});
        refineCurve(curve, tol, tm, pm, t1, p1, depth + 1, out);
    }
}

/// The parameters of an edge's polyline (its ends at its vertices).
std::vector<std::pair<double, gp_Pnt>> discretizeEdge(const TopoDS_Edge& edge, double tol) {
    std::vector<std::pair<double, gp_Pnt>> out;
    double first, last;
    BRep_Tool::Range(edge, first, last);
    TopoDS_Vertex v0, v1;
    TopExp::Vertices(edge, v0, v1);  // forward edge: v0 at first, v1 at last
    const gp_Pnt p0 = v0.IsNull() ? gp_Pnt() : BRep_Tool::Pnt(v0);
    const gp_Pnt p1 = v1.IsNull() ? gp_Pnt() : BRep_Tool::Pnt(v1);
    out.push_back({first, p0});
    if (BRep_Tool::Degenerated(edge) || v0.IsNull() || v1.IsNull()) {
        out.push_back({last, p1});
        return out;
    }
    BRepAdaptor_Curve curve(edge);
    // Closed or nearly closed edges start in four pieces (a chord of length 0
    // says nothing about the curve).
    const int pieces = p0.Distance(p1) < 1e-9 + 10 * tol ? 4 : 1;
    double t0 = first;
    gp_Pnt q0 = p0;
    for (int k = 1; k <= pieces; ++k) {
        const double t1 = k == pieces ? last : first + (last - first) * k / pieces;
        const gp_Pnt q1 = k == pieces ? p1 : curve.Value(t1);
        refineCurve(curve, tol, t0, q0, t1, q1, 0, out);
        out.push_back({t1, q1});
        t0 = t1;
        q0 = q1;
    }
    return out;
}

// ---------------------------------------------------------------- faces

/// A face meshed by OpenCascade (when the adaptive mesher cannot): its own
/// nodes (as -1 - index), triangles along the surface's natural normal.
bool fallbackFace(const TopoDS_Face& face, double tol, std::vector<gp_Pnt>& nodes, std::vector<std::array<int, 3>>& tris) {
    try {
        const TopoDS_Face copy = TopoDS::Face(BRepBuilderAPI_Copy(face, Standard_False).Shape());
        BRepTools::Clean(copy);
        IMeshTools_Parameters params;
        params.Deflection = tol;
        params.Angle = 0.5;
        params.Relative = Standard_False;
        params.InParallel = Standard_False;
        params.MinSize = tol * 0.1;
        BRepMesh_IncrementalMesh mesher(copy, params);
        TopLoc_Location location;
        const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(copy, location);
        if (t.IsNull()) return false;
        const gp_Trsf trsf = location.Transformation();
        // Nodes at the same place (both sides of a seam) are one.
        std::map<std::array<double, 3>, int> index;
        std::vector<int> id(t->NbNodes() + 1);
        for (int i = 1; i <= t->NbNodes(); ++i) {
            const gp_Pnt p = t->Node(i).Transformed(trsf);
            const auto [it, isNew] = index.emplace(std::array<double, 3>{p.X(), p.Y(), p.Z()}, int(nodes.size()));
            if (isNew) nodes.push_back(p);
            id[i] = -1 - it->second;
        }
        for (int i = 1; i <= t->NbTriangles(); ++i) {
            int a, b, c;
            t->Triangle(i).Get(a, b, c);
            if (id[a] == id[b] || id[b] == id[c] || id[a] == id[c]) continue;
            tris.push_back({id[a], id[b], id[c]});
        }
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

constexpr double kFolded = 1e12;  // added to the error of a folded triangle

class FaceMesher {
public:
    FaceMesher(const TopoDS_Face& face, double tol, const std::vector<gp_Pnt>& nodes, const TopTools_IndexedMapOfShape& edges,
               const std::vector<EdgeNodes>& edgeNodes, std::atomic<std::size_t>& triangleCount, std::size_t maxTriangles,
               const std::atomic<bool>& cancel)
        : myFace(face), mySurface(face), myTol(0.97 * tol) /* the error is sampled: a small margin */, myNodes(nodes), myEdges(edges), myEdgeNodes(edgeNodes),
          myCount(triangleCount), myMaxTriangles(maxTriangles), myCancel(cancel) {}

    /// Meshes the face; the triangles reference global nodes (>= 0) or the
    /// face's new nodes (-1 - index in newNodes()).
    /// False if the face could not be triangulated at all (error); otherwise its
    /// triangles are valid, and `warning` says where they miss the tolerance
    /// (refinement stopped).
    bool run(std::string& error, std::string& warning) {
        if (!boundary(error)) return false;
        if (!triangulate(error)) return false;
        refine();
        if (myCancel.load()) return true;
        if (myOverflow)
            warning = "triangle limit (" + std::to_string(myMaxTriangles) + ") reached, refinement stopped";
        // What is left over the tolerance (refinement stopped, triangles too small to cut).
        double worst = 0;
        int folded = 0;
        for (const Tri& t : myTris) {
            if (!t.alive) continue;
            if (t.err >= kFolded) {
                ++folded;
                worst = std::max(worst, t.err - kFolded);
            } else {
                worst = std::max(worst, t.err);
            }
        }
        myBad = myGaveUp || folded > 0 || worst > 2 * myTol / 0.97;
        if (worst > myTol / 0.97 * 1.5 || folded > 0) {
            if (!warning.empty()) warning += "; ";
            char text[160];
            std::snprintf(text, sizeof text, "deviation up to %.3g", worst);
            warning += text;
            if (folded > 0) warning += ", " + std::to_string(folded) + " folded triangles";
        }
        return true;
    }

    std::vector<std::array<int, 3>> triangles() const {
        std::vector<std::array<int, 3>> out;
        for (const Tri& t : myTris)
            if (t.alive) out.push_back({myVerts[t.v[0]].node, myVerts[t.v[1]].node, myVerts[t.v[2]].node});
        return out;
    }
    const std::vector<gp_Pnt>& newNodes() const { return myNewNodes; }

private:
    struct Vert {
        gp_Pnt2d uv;
        gp_Pnt p;
        int node;
    };
    struct Tri {
        int v[3];
        int nb[3];  // the triangle across edge i (v[i] -> v[i + 1]), -1 on the boundary
        double err = 0;
        gp_Pnt2d worst;  // where the error is reached
        uint32_t stamp = 0;
        bool alive = true;
        bool stuck = false;
    };

    TopoDS_Face myFace;
    BRepAdaptor_Surface mySurface;
    double myTol;
    const std::vector<gp_Pnt>& myNodes;
    const TopTools_IndexedMapOfShape& myEdges;
    const std::vector<EdgeNodes>& myEdgeNodes;
    std::atomic<std::size_t>& myCount;
    std::size_t myMaxTriangles;
    const std::atomic<bool>& myCancel;
    bool myOverflow = false;
    long myFoldedWork = 0;
    bool myBad = false;  // folded triangles or the tolerance clearly missed
    bool myGaveUp = false;  // refinement stopped: folded triangles keep coming back

public:
    bool bad() const { return myBad; }

private:

    std::vector<Vert> myVerts;
    std::vector<gp_Pnt> myNewNodes;
    std::vector<std::vector<int>> myLoops;  // boundary loops, vertex indices
    std::vector<Tri> myTris;
    double myUvEps = 0;  // orientation threshold in (u, v)
    double myMinDistance = 0;  // between nodes
    std::map<int, int> myPoleDir;  // pole nodes: 1 = u free, 2 = v free
    double myUSpan = 0, myVSpan = 0;  // the widest triangle along a closed direction (0: any)

    using Entry = std::pair<double, std::pair<int, uint32_t>>;
    std::priority_queue<Entry> myQueue;

    // ------------------------------------------------ boundary

    /// The (u, v) of a triangle's (or an edge's, c = -1) vertices for evaluating
    /// the surface: at a pole (any u is the same point), the free parameter is
    /// taken from the other vertices, otherwise the triangle would be evaluated
    /// along another meridian.
    void effectiveUV(int a, int b, int c, gp_XY& ua, gp_XY& ub, gp_XY& uc) const {
        const int ids[3] = {a, b, c};
        gp_XY uv[3];
        int dir[3] = {0, 0, 0};
        double sum[3] = {0, 0, 0};  // free coordinate sums of the others: [1] u, [2] v
        int count[3] = {0, 0, 0};
        for (int k = 0; k < 3; ++k) {
            if (ids[k] < 0) continue;
            uv[k] = myVerts[ids[k]].uv.XY();
            if (!myPoleDir.empty()) {
                const auto found = myPoleDir.find(myVerts[ids[k]].node);
                if (found != myPoleDir.end()) dir[k] = found->second;
            }
        }
        for (int k = 0; k < 3; ++k) {
            if (ids[k] < 0 || dir[k] != 0) continue;
            sum[1] += uv[k].X();
            sum[2] += uv[k].Y();
            ++count[1];
            ++count[2];
        }
        for (int k = 0; k < 3; ++k) {
            if (ids[k] < 0 || dir[k] == 0 || count[dir[k]] == 0) continue;
            if (dir[k] == 1) uv[k].SetX(sum[1] / count[1]);
            else uv[k].SetY(sum[2] / count[2]);
        }
        ua = uv[0];
        ub = uv[1];
        uc = uv[2];
    }

    int addVertex(const gp_Pnt2d& uv, const gp_Pnt& p, int node) {
        myVerts.push_back({uv, p, node});
        return int(myVerts.size()) - 1;
    }

    gp_Pnt surfacePoint(const gp_Pnt2d& uv) const { return mySurface.Value(uv.X(), uv.Y()); }

    int newVertex(const gp_Pnt2d& uv) {
        const gp_Pnt p = surfacePoint(uv);
        myNewNodes.push_back(p);
        return addVertex(uv, p, -int(myNewNodes.size()));
    }

    bool boundary(std::string& error) {
        const TopoDS_Face fwd = TopoDS::Face(myFace.Oriented(TopAbs_FORWARD));
        double u0, u1, v0, v1;
        BRepTools::UVBounds(fwd, u0, u1, v0, v1);
        myUvEps = 1e-14 * std::max(1e-300, (u1 - u0) * (v1 - v0));
        {
            Bnd_Box box;
            BRepBndLib::Add(myFace, box);
            const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
            myMinDistance = std::max(myTol * 1e-2, size * 1e-6);
        }
        if (mySurface.IsUClosed()) myUSpan = (mySurface.IsUPeriodic() ? mySurface.UPeriod() : u1 - u0) / 8;
        if (mySurface.IsVClosed()) myVSpan = (mySurface.IsVPeriodic() ? mySurface.VPeriod() : v1 - v0) / 8;
        for (TopExp_Explorer w(fwd, TopAbs_WIRE); w.More(); w.Next()) {
            std::vector<int> loop;
            for (BRepTools_WireExplorer we(TopoDS::Wire(w.Current()), fwd); we.More(); we.Next()) {
                const TopoDS_Edge& edge = we.Current();
                const int index = myEdges.FindIndex(edge);
                if (index == 0) continue;
                const EdgeNodes& en = myEdgeNodes[index - 1];
                double f, l;
                const Handle(Geom2d_Curve) pcurve = BRep_Tool::CurveOnSurface(edge, fwd, f, l);
                if (pcurve.IsNull()) {
                    error = "An edge has no curve on its face.";
                    return false;
                }
                const int n = int(en.params.size());
                if (BRep_Tool::Degenerated(edge)) {
                    // A pole: the parameter along it is free.
                    const gp_XY d = pcurve->Value(l).XY() - pcurve->Value(f).XY();
                    myPoleDir[en.nodes.front()] = std::abs(d.X()) >= std::abs(d.Y()) ? 1 : 2;
                }
                const bool reversed = edge.Orientation() == TopAbs_REVERSED;
                for (int k = 0; k < n; ++k) {
                    const int i = reversed ? n - 1 - k : k;
                    const gp_Pnt2d uv = pcurve->Value(en.params[i]);
                    const int node = en.nodes[i];
                    if (!loop.empty()) {
                        const Vert& last = myVerts[loop.back()];
                        if (last.node == node && last.uv.SquareDistance(uv) <= 1e-24 * (1 + uv.XY().SquareModulus()))
                            continue;  // the end of the previous edge
                        if (k == 0 && last.node == node) continue;  // same vertex, its pcurves a hair apart
                    }
                    loop.push_back(addVertex(uv, myNodes[node], node));
                }
            }
            while (loop.size() > 1 && myVerts[loop.front()].node == myVerts[loop.back()].node &&
                   myVerts[loop.front()].uv.Distance(myVerts[loop.back()].uv) <= 1e-9 * (1 + std::abs(u1 - u0) + std::abs(v1 - v0)))
                loop.pop_back();
            if (loop.size() >= 3) myLoops.push_back(loop);
        }
        if (myLoops.empty()) {
            error = "A face has no boundary.";
            return false;
        }
        return true;
    }

    // ------------------------------------------------ geometry in (u, v)

    double orient(int a, int b, int c) const {
        const gp_XY& pa = myVerts[a].uv.XY();
        const gp_XY& pb = myVerts[b].uv.XY();
        const gp_XY& pc = myVerts[c].uv.XY();
        return (pb - pa) ^ (pc - pa);
    }
    /// Counterclockwise and not flat in (u, v) (a nearly flat triangle would
    /// give a flat one when cut).
    bool wellShaped(int a, int b, int c) const {
        const gp_XY &pa = myVerts[a].uv.XY(), &pb = myVerts[b].uv.XY(), &pc = myVerts[c].uv.XY();
        const double l2 = std::max({(pb - pa).SquareModulus(), (pc - pb).SquareModulus(), (pa - pc).SquareModulus()});
        return orientUV(pa, pb, pc) > std::max(myUvEps, 1e-4 * l2);
    }
    double orientUV(const gp_XY& pa, const gp_XY& pb, const gp_XY& pc) const { return (pb - pa) ^ (pc - pa); }

    double loopArea(const std::vector<int>& loop) const {
        double a = 0;
        for (size_t i = 0; i < loop.size(); ++i) {
            const gp_XY& p = myVerts[loop[i]].uv.XY();
            const gp_XY& q = myVerts[loop[(i + 1) % loop.size()]].uv.XY();
            a += p ^ q;
        }
        return 0.5 * a;
    }

    // ------------------------------------------------ first triangulation (ear clipping)

    /// Joins the holes to the outer loop (bridges, as in earcut) and clips ears.
    bool triangulate(std::string& error) {
        // Outer loop: the largest; counterclockwise, holes clockwise.
        size_t outer = 0;
        for (size_t i = 1; i < myLoops.size(); ++i)
            if (std::abs(loopArea(myLoops[i])) > std::abs(loopArea(myLoops[outer]))) outer = i;
        std::swap(myLoops[0], myLoops[outer]);
        for (size_t i = 0; i < myLoops.size(); ++i) {
            const double a = loopArea(myLoops[i]);
            if ((i == 0 && a < 0) || (i > 0 && a > 0)) std::reverse(myLoops[i].begin(), myLoops[i].end());
        }
        std::vector<int> polygon = myLoops[0];
        // Holes from the rightmost: each bridged from its rightmost vertex to the
        // nearest visible vertex of the polygon on its right.
        std::vector<size_t> holes;
        for (size_t i = 1; i < myLoops.size(); ++i) holes.push_back(i);
        auto maxU = [&](size_t h) {
            double m = -std::numeric_limits<double>::infinity();
            for (int v : myLoops[h]) m = std::max(m, myVerts[v].uv.X());
            return m;
        };
        std::sort(holes.begin(), holes.end(), [&](size_t a, size_t b) { return maxU(a) > maxU(b); });
        for (size_t h : holes) {
            if (!bridge(polygon, myLoops[h])) {
                error = "A face's holes could not be joined to its boundary.";
                return false;
            }
        }
        // Ear clipping on a circular list.
        const int n = int(polygon.size());
        std::vector<int> prev(n), next(n);
        for (int i = 0; i < n; ++i) {
            prev[i] = (i + n - 1) % n;
            next[i] = (i + 1) % n;
        }
        int remaining = n;
        auto vtx = [&](int i) { return polygon[i]; };
        auto isReflex = [&](int i) { return orient(vtx(prev[i]), vtx(i), vtx(next[i])) <= myUvEps; };  // or flat: a flat vertex on the new diagonal blocks it too
        auto inside = [&](int p, int a, int b, int c) {
            const gp_XY& pp = myVerts[p].uv.XY();
            const gp_XY &pa = myVerts[a].uv.XY(), &pb = myVerts[b].uv.XY(), &pc = myVerts[c].uv.XY();
            return orientUV(pa, pb, pp) >= -myUvEps && orientUV(pb, pc, pp) >= -myUvEps && orientUV(pc, pa, pp) >= -myUvEps;
        };
        std::vector<std::array<int, 3>> tris;
        int i = 0, sinceLast = 0;
        bool relaxed = false;
        while (remaining > 3) {
            if (myCancel.load()) return false;
            const int a = vtx(prev[i]), b = vtx(i), c = vtx(next[i]);
            bool ear = orient(a, b, c) > myUvEps;
            if (ear && !relaxed) {
                // No reflex vertex of the polygon inside (the same (u, v) as a corner: a bridge, allowed).
                for (int j = next[next[i]]; j != prev[i]; j = next[j]) {
                    const int p = vtx(j);
                    if (p == a || p == b || p == c) continue;
                    if (!isReflex(j)) continue;
                    if (inside(p, a, b, c)) {
                        ear = false;
                        break;
                    }
                }
            }
            if (ear) {
                tris.push_back({a, b, c});
                next[prev[i]] = next[i];
                prev[next[i]] = prev[i];
                --remaining;
                i = next[i];
                sinceLast = 0;
                relaxed = false;
                continue;
            }
            i = next[i];
            if (++sinceLast > remaining) {
                if (relaxed) {
                    error = "A face's boundary could not be triangulated.";
                    return false;
                }
                relaxed = true;  // numerical trouble: take the next convex corner
                sinceLast = 0;
            }
        }
        {
            const int a = vtx(prev[i]), b = vtx(i), c = vtx(next[i]);
            if (orient(a, b, c) > myUvEps) tris.push_back({a, b, c});
        }
        // Triangles and their neighbors.
        myTris.reserve(tris.size() * 4);
        std::unordered_map<uint64_t, std::pair<int, int>> edgeOf;  // (from, to) -> (triangle, edge)
        auto key = [](int a, int b) { return (uint64_t(uint32_t(a)) << 32) | uint32_t(b); };
        for (const auto& t : tris) {
            Tri tri;
            for (int k = 0; k < 3; ++k) {
                tri.v[k] = t[k];
                tri.nb[k] = -1;
            }
            myTris.push_back(tri);
            const int id = int(myTris.size()) - 1;
            for (int k = 0; k < 3; ++k) {
                const int a = t[k], b = t[(k + 1) % 3];
                const auto found = edgeOf.find(key(b, a));
                if (found != edgeOf.end() && myTris[found->second.first].nb[found->second.second] < 0) {
                    myTris[id].nb[k] = found->second.first;
                    myTris[found->second.first].nb[found->second.second] = id;
                } else {
                    edgeOf[key(a, b)] = {id, k};
                }
            }
        }
        myCount += myTris.size();
        delaunay();
        return true;
    }

    /// Flips the first triangles to Delaunay ones in (u, v) scaled by the
    /// surface's mean speeds along u and v (close to lengths on the surface):
    /// ear clipping joins far nodes, which the refinement would then have to
    /// undo.
    void delaunay() {
        double u0, u1, v0, v1;
        BRepTools::UVBounds(myFace, u0, u1, v0, v1);
        double su = 0, sv = 0;
        constexpr int kN = 6;
        for (int i = 0; i <= kN; ++i)
            for (int j = 0; j <= kN; ++j) {
                gp_Pnt p;
                gp_Vec du, dv;
                mySurface.D1(u0 + (u1 - u0) * i / kN, v0 + (v1 - v0) * j / kN, p, du, dv);
                su += du.Magnitude();
                sv += dv.Magnitude();
            }
        if (!(su > 0) || !(sv > 0)) su = sv = 1;
        auto scaled = [&](int v) { return gp_XY(myVerts[v].uv.X() * su, myVerts[v].uv.Y() * sv); };
        // In circle: d inside the circle through a, b, c (counterclockwise).
        auto inCircle = [&](int a, int b, int c, int d) {
            const gp_XY pa = scaled(a) - scaled(d), pb = scaled(b) - scaled(d), pc = scaled(c) - scaled(d);
            const double det = pa.SquareModulus() * (pb ^ pc) - pb.SquareModulus() * (pa ^ pc) + pc.SquareModulus() * (pa ^ pb);
            return det > 1e-12 * pa.SquareModulus() * pb.SquareModulus();
        };
        std::vector<std::pair<int, int>> stack;
        for (int t = 0; t < int(myTris.size()); ++t)
            for (int k = 0; k < 3; ++k) stack.push_back({t, k});
        long budget = 50L * long(myTris.size()) + 1000;
        while (!stack.empty() && budget-- > 0) {
            const auto [t, k] = stack.back();
            stack.pop_back();
            const Tri T = myTris[t];
            const int u = T.nb[k];
            if (u < 0) continue;
            const Tri U = myTris[u];
            const int a = T.v[k], b = T.v[(k + 1) % 3], c = T.v[(k + 2) % 3];
            const int j = edgeIndex(U, b, a);
            if (j < 0) continue;
            const int d = U.v[(j + 2) % 3];
            if (c == d || !inCircle(a, b, c, d)) continue;
            if (!wellShaped(a, d, c) || !wellShaped(b, c, d)) continue;
            const int X = T.nb[(k + 1) % 3], Y = T.nb[(k + 2) % 3];
            const int Z = U.nb[(j + 1) % 3], W = U.nb[(j + 2) % 3];
            set(t, a, d, c, Z, u, Y);
            set(u, b, c, d, X, t, W);
            relink(Z, d, a, t);
            relink(X, c, b, u);
            stack.push_back({t, 0});
            stack.push_back({t, 2});
            stack.push_back({u, 0});
            stack.push_back({u, 2});
        }
    }

    /// Joins a hole (clockwise) to the polygon (counterclockwise) by two
    /// coincident edges.
    bool bridge(std::vector<int>& polygon, const std::vector<int>& hole) {
        // The hole's rightmost vertex.
        size_t hi = 0;
        for (size_t k = 1; k < hole.size(); ++k) {
            const gp_XY& a = myVerts[hole[k]].uv.XY();
            const gp_XY& b = myVerts[hole[hi]].uv.XY();
            if (a.X() > b.X() || (a.X() == b.X() && a.Y() < b.Y())) hi = k;
        }
        const gp_XY h = myVerts[hole[hi]].uv.XY();
        // The nearest polygon edge crossed by a ray from h towards +u.
        const int n = int(polygon.size());
        double bestX = std::numeric_limits<double>::infinity();
        int m = -1;
        for (int k = 0; k < n; ++k) {
            const gp_XY& p = myVerts[polygon[k]].uv.XY();
            const gp_XY& q = myVerts[polygon[(k + 1) % n]].uv.XY();
            if ((p.Y() - h.Y()) * (q.Y() - h.Y()) > 0) continue;
            if (p.Y() == q.Y()) {
                if (p.Y() != h.Y()) continue;
                const double x = std::min(p.X(), q.X());
                if (x >= h.X() && x < bestX) {
                    bestX = x;
                    m = p.X() < q.X() ? k : (k + 1) % n;
                }
                continue;
            }
            const double x = p.X() + (h.Y() - p.Y()) * (q.X() - p.X()) / (q.Y() - p.Y());
            if (x >= h.X() && x < bestX) {
                bestX = x;
                m = p.X() > q.X() ? k : (k + 1) % n;
                if (x == p.X() && p.Y() == h.Y()) m = k;
                if (x == q.X() && q.Y() == h.Y()) m = (k + 1) % n;
            }
        }
        if (m < 0) return false;
        // A reflex polygon vertex inside the triangle (h, crossing, m) would hide
        // m: take the one with the smallest angle to the ray instead.
        const gp_XY mp = myVerts[polygon[m]].uv.XY();
        const gp_XY cross(bestX, h.Y());
        double bestTan = std::numeric_limits<double>::infinity();
        for (int k = 0; k < n; ++k) {
            if (k == m) continue;
            const gp_XY& p = myVerts[polygon[k]].uv.XY();
            if (p.X() < h.X() || p.X() > std::max(mp.X(), cross.X())) continue;
            const double s1 = orientUV(h, cross, p), s2 = orientUV(cross, mp, p), s3 = orientUV(mp, h, p);
            const bool in = (s1 >= 0 && s2 >= 0 && s3 >= 0) || (s1 <= 0 && s2 <= 0 && s3 <= 0);
            if (!in) continue;
            const int a = polygon[(k + n - 1) % n], c = polygon[(k + 1) % n];
            if (orient(a, polygon[k], c) >= 0) continue;  // not reflex
            const double tan = std::abs(p.Y() - h.Y()) / std::max(1e-300, p.X() - h.X());
            if (tan < bestTan) {
                bestTan = tan;
                m = k;
            }
        }
        // polygon[..m] + hole[hi..] + hole[..hi] + h + m + polygon[m+1..]
        std::vector<int> out(polygon.begin(), polygon.begin() + m + 1);
        for (size_t k = 0; k <= hole.size(); ++k) out.push_back(hole[(hi + k) % hole.size()]);
        out.push_back(polygon[m]);
        out.insert(out.end(), polygon.begin() + m + 1, polygon.end());
        polygon.swap(out);
        return true;
    }

    // ------------------------------------------------ error

    /// The largest distance between the triangle and the surface, at the
    /// points (i, j, k) / order of its (u, v) triangle; a triangle turned
    /// against the surface's normal is infinitely bad.
    double error(int a, int b, int c, gp_Pnt2d& worst, int order = 4) const {
        const Vert &A = myVerts[a], &B = myVerts[b], &C = myVerts[c];
        gp_XY ua, ub, uc;
        effectiveUV(a, b, c, ua, ub, uc);
        gp_Vec n = gp_Vec(A.p, B.p).Crossed(gp_Vec(A.p, C.p));
        const double size2 = std::max({A.p.SquareDistance(B.p), B.p.SquareDistance(C.p), C.p.SquareDistance(A.p)});
        // On a closed surface (cylinder, sphere, torus...), a triangle across more
        // than an eighth of the period has no meaning in space: cut first.
        if (myUSpan > 0 || myVSpan > 0) {
            const double du = std::max({ua.X(), ub.X(), uc.X()}) - std::min({ua.X(), ub.X(), uc.X()});
            const double dv = std::max({ua.Y(), ub.Y(), uc.Y()}) - std::min({ua.Y(), ub.Y(), uc.Y()});
            if ((myUSpan > 0 && du > myUSpan) || (myVSpan > 0 && dv > myVSpan)) {
                worst = gp_Pnt2d((ua + ub + uc) / 3);
                return kFolded + std::sqrt(size2) + du + dv;
            }
        }
        const double nm = n.Magnitude();
        const bool flat = nm > 1e-12 * size2 && nm > 0;
        if (flat) n /= nm;
        double err = 0;
        bool folded = false;
        worst = gp_Pnt2d((ua + ub + uc) / 3);
        // Folded: turned against the surface. Not asked of slivers (three nearly
        // aligned points along a curved line), whose normal says nothing.
        if (flat && nm > 1e-4 * size2) {
            gp_Pnt p;
            gp_Vec du, dv;
            mySurface.D1(worst.X(), worst.Y(), p, du, dv);
            const gp_Vec normal = du.Crossed(dv);
            // (clearly: a sliver standing across the surface is not folded)
            const double nn = normal.Magnitude();
            if (nn > 1e-12 * du.Magnitude() * dv.Magnitude() && normal.Dot(n) < -0.3 * nn) folded = true;
        }
        for (int i = 0; i <= order; ++i)
            for (int j = 0; i + j <= order; ++j) {
                const int k = order - i - j;
                if (i == order || j == order || k == order) continue;
                const double l1 = double(i) / order, l2 = double(j) / order, l3 = double(k) / order;
                const gp_XY uv = ua * l1 + ub * l2 + uc * l3;
                gp_Pnt s;
                gp_Vec du, dv;
                mySurface.D1(uv.X(), uv.Y(), s, du, dv);
                gp_Vec normal = du.Crossed(dv);
                const double nn = normal.Magnitude();
                const bool hasNormal = nn > 1e-12 * du.Magnitude() * dv.Magnitude() && nn > 0;
                if (hasNormal) normal /= nn;
                const gp_XYZ t = A.p.XYZ() * l1 + B.p.XYZ() * l2 + C.p.XYZ() * l3;
                const gp_Vec d(s.XYZ() - t);
                // The distance along the triangle's normal and along the surface's:
                // the first alone misses triangles standing across the surface.
                double e = flat ? std::abs(d.Dot(n)) : d.Magnitude();
                if (hasNormal) e = std::max(e, std::abs(d.Dot(normal)));
                if (e > err) {
                    err = e;
                    worst = gp_Pnt2d(uv);
                }
            }
        // Folded: worse than anything else, the farther the worse, so that flips
        // can still compare.
        return folded ? kFolded + err : err;
    }

    void evaluate(int t) {
        Tri& tri = myTris[t];
        tri.err = error(tri.v[0], tri.v[1], tri.v[2], tri.worst);
        tri.stuck = false;
        ++tri.stamp;
        if (tri.err > myTol) myQueue.push({tri.err, {t, tri.stamp}});
    }

    // ------------------------------------------------ changes

    int edgeIndex(const Tri& t, int from, int to) const {
        for (int k = 0; k < 3; ++k)
            if (t.v[k] == from && t.v[(k + 1) % 3] == to) return k;
        return -1;
    }
    void relink(int t, int from, int to, int newNeighbor) {
        if (t < 0) return;
        const int k = edgeIndex(myTris[t], from, to);
        if (k >= 0) myTris[t].nb[k] = newNeighbor;
    }
    void set(int t, int a, int b, int c, int na, int nbb, int nc) {
        Tri& tri = myTris[t];
        tri.v[0] = a;
        tri.v[1] = b;
        tri.v[2] = c;
        tri.nb[0] = na;
        tri.nb[1] = nbb;
        tri.nb[2] = nc;
        tri.alive = true;
    }
    int newTri() {
        myTris.push_back(Tri());
        if (++myCount > myMaxTriangles) myOverflow = true;
        return int(myTris.size()) - 1;
    }

    /// Splits the edge k of t (and its neighbor) at its (u, v) middle.
    /// Whether cutting edge k of t keeps every triangle well shaped.
    /// A boundary edge whose ends are one node: a degenerated edge (a pole), a
    /// segment in (u, v) but a point on the surface; it can be cut in (u, v).
    bool isPoleEdge(int t, int k) const {
        const Tri& T = myTris[t];
        return T.nb[k] < 0 && myVerts[T.v[k]].node == myVerts[T.v[(k + 1) % 3]].node;
    }

    bool canSplitEdge(int t, int k) const {
        const Tri& T = myTris[t];
        const int u = T.nb[k];
        if (u < 0) {
            if (!isPoleEdge(t, k)) return false;
            const gp_XY &pa = myVerts[T.v[k]].uv.XY(), &pb = myVerts[T.v[(k + 1) % 3]].uv.XY();
            const gp_XY &pc = myVerts[T.v[(k + 2) % 3]].uv.XY();
            const gp_XY m = (pa + pb) / 2;
            return orientUV(pa, m, pc) > std::max(myUvEps, 1e-4 * (pc - pa).SquareModulus()) &&
                   orientUV(m, pb, pc) > std::max(myUvEps, 1e-4 * (pc - pb).SquareModulus()) &&
                   (pb - pa).Modulus() > 1e-9 * (std::abs(pa.X()) + std::abs(pa.Y()) + 1);
        }
        const int a = T.v[k], b = T.v[(k + 1) % 3], c = T.v[(k + 2) % 3];
        const int j = edgeIndex(myTris[u], b, a);
        if (j < 0) return false;
        const int d = myTris[u].v[(j + 2) % 3];
        const gp_XY m = (myVerts[a].uv.XY() + myVerts[b].uv.XY()) / 2;
        auto ok = [&](const gp_XY& p, const gp_XY& q, const gp_XY& r) {
            const double l2 = std::max({(q - p).SquareModulus(), (r - q).SquareModulus(), (p - r).SquareModulus()});
            return orientUV(p, q, r) > std::max(myUvEps, 1e-4 * l2);
        };
        const gp_XY &pa = myVerts[a].uv.XY(), &pb = myVerts[b].uv.XY(), &pc = myVerts[c].uv.XY(), &pd = myVerts[d].uv.XY();
        if (!(ok(pa, m, pc) && ok(m, pb, pc) && ok(pb, m, pd) && ok(m, pa, pd))) return false;
        return farEnough(surfacePoint(gp_Pnt2d(m)), {a, b, c, d});
    }

    /// A new node must not be (nearly) on an existing one: they would be one
    /// in a file's single precision, its triangles flat.
    bool farEnough(const gp_Pnt& p, std::initializer_list<int> around) const {
        for (int v : around)
            if (p.Distance(myVerts[v].p) < myMinDistance) return false;
        return true;
    }

    void splitEdge(int t, int k) {
        if (myTris[t].nb[k] < 0) {
            splitPoleEdge(t, k);
            return;
        }
        const Tri T = myTris[t];
        const int a = T.v[k], b = T.v[(k + 1) % 3], c = T.v[(k + 2) % 3];
        const int u = T.nb[k];
        const Tri U = myTris[u];
        const int j = edgeIndex(U, b, a);
        const int d = U.v[(j + 2) % 3];
        const int X = T.nb[(k + 1) % 3], Y = T.nb[(k + 2) % 3];
        const int Z = U.nb[(j + 1) % 3], W = U.nb[(j + 2) % 3];
        const int m = newVertex(gp_Pnt2d((myVerts[a].uv.XY() + myVerts[b].uv.XY()) / 2));
        const int t2 = newTri(), u2 = newTri();
        set(t, a, m, c, u2, t2, Y);
        set(t2, m, b, c, u, X, t);
        set(u, b, m, d, t2, u2, W);
        set(u2, m, a, d, t, Z, u);
        relink(X, c, b, t2);
        relink(Z, d, a, u2);
        for (int q : {t, t2, u, u2}) evaluate(q);
        legalize({{t, 2}, {t2, 1}, {u, 2}, {u2, 1}});
    }

    /// Cuts a pole edge of t in (u, v): the new vertex is the pole's node.
    void splitPoleEdge(int t, int k) {
        const Tri T = myTris[t];
        const int a = T.v[k], b = T.v[(k + 1) % 3], c = T.v[(k + 2) % 3];
        const int X = T.nb[(k + 1) % 3], Y = T.nb[(k + 2) % 3];
        const int m = addVertex(gp_Pnt2d((myVerts[a].uv.XY() + myVerts[b].uv.XY()) / 2), myVerts[a].p, myVerts[a].node);
        const int t2 = newTri();
        set(t, a, m, c, -1, t2, Y);
        set(t2, m, b, c, -1, X, t);
        relink(X, c, b, t2);
        for (int q : {t, t2}) evaluate(q);
        legalize({{t, 2}, {t2, 1}});
    }

    /// Splits t at an inner (u, v) point.
    bool splitTriangle(int t, const gp_Pnt2d& uv) {
        const Tri T = myTris[t];
        const int a = T.v[0], b = T.v[1], c = T.v[2];
        const gp_XY& p = uv.XY();
        const gp_XY &pa = myVerts[a].uv.XY(), &pb = myVerts[b].uv.XY(), &pc = myVerts[c].uv.XY();
        auto ok = [&](const gp_XY& q, const gp_XY& r, const gp_XY& w) {
            const double l2 = std::max({(r - q).SquareModulus(), (w - r).SquareModulus(), (q - w).SquareModulus()});
            return orientUV(q, r, w) > std::max(myUvEps, 1e-4 * l2);
        };
        if (!ok(pa, pb, p) || !ok(pb, pc, p) || !ok(pc, pa, p)) return false;
        if (!farEnough(surfacePoint(uv), {a, b, c})) return false;
        const int m = newVertex(uv);
        const int t1 = newTri(), t2 = newTri();
        set(t, a, b, m, T.nb[0], t1, t2);
        set(t1, b, c, m, T.nb[1], t2, t);
        set(t2, c, a, m, T.nb[2], t, t1);
        relink(T.nb[1], c, b, t1);
        relink(T.nb[2], a, c, t2);
        for (int q : {t, t1, t2}) evaluate(q);
        legalize({{t, 0}, {t1, 0}, {t2, 0}});
        return true;
    }

    /// Flips edges while that lowers the larger error of the two triangles.
    void legalize(std::vector<std::pair<int, int>> stack) {
        int budget = 256;
        while (!stack.empty() && budget-- > 0) {
            const auto [t, k] = stack.back();
            stack.pop_back();
            const Tri T = myTris[t];
            const int u = T.nb[k];
            if (u < 0) continue;
            const Tri U = myTris[u];
            const int a = T.v[k], b = T.v[(k + 1) % 3], c = T.v[(k + 2) % 3];
            const int j = edgeIndex(U, b, a);
            if (j < 0) continue;
            const int d = U.v[(j + 2) % 3];
            if (c == d) continue;
            // The new triangles (a, d, c) and (b, c, d) must keep their orientation.
            if (!wellShaped(a, d, c) || !wellShaped(b, c, d)) continue;
            const double before = std::max(T.err, U.err);
            if (before <= 0) continue;
            gp_Pnt2d w1, w2;
            const double e1 = error(a, d, c, w1);
            if (e1 >= before) continue;
            const double e2 = error(b, c, d, w2);
            if (std::max(e1, e2) >= before * (1 - 1e-9)) continue;
            const int X = T.nb[(k + 1) % 3], Y = T.nb[(k + 2) % 3];
            const int Z = U.nb[(j + 1) % 3], W = U.nb[(j + 2) % 3];
            set(t, a, d, c, Z, u, Y);
            set(u, b, c, d, X, t, W);
            relink(Z, d, a, t);
            relink(X, c, b, u);
            for (auto [q, e, w] : {std::tuple{t, e1, w1}, std::tuple{u, e2, w2}}) {
                Tri& tri = myTris[q];
                tri.err = e;
                tri.worst = w;
                tri.stuck = false;
                ++tri.stamp;
                if (e > myTol) myQueue.push({e, {q, tri.stamp}});
            }
            stack.push_back({t, 0});
            stack.push_back({t, 2});
            stack.push_back({u, 0});
            stack.push_back({u, 2});
        }
    }

    // ------------------------------------------------ refinement

    /// How far the surface is from an edge's chord at its (u, v) middle.
    double edgeDeviation(int a, int b) const {
        gp_XY ua, ub, unused;
        effectiveUV(a, b, -1, ua, ub, unused);
        const gp_XY mid = (ua + ub) / 2;
        const gp_Pnt s = mySurface.Value(mid.X(), mid.Y());
        return s.Distance(gp_Pnt((myVerts[a].p.XYZ() + myVerts[b].p.XYZ()) / 2));
    }

    /// Cuts a triangle leaving the surface: at its worst point (inside: into
    /// three; on an edge: that edge, with its neighbor); a folded one at its
    /// longest edge (the shapes stay bounded while the triangles shrink until
    /// they follow the surface).
    void refineOne(int t) {
        const Tri T = myTris[t];
        // The size of an edge: its length, or how far the surface goes from it
        // (an edge across a periodic surface's whole period has both ends at one
        // place: length 0, but its middle is on the other side).
        double longest = 0;
        int longestEdge = -1;
        double longestSize = -1;
        for (int k = 0; k < 3; ++k) {
            const int a = T.v[k], b = T.v[(k + 1) % 3];
            const double d = myVerts[a].p.Distance(myVerts[b].p);
            longest = std::max(longest, d);
            if (T.err < kFolded || !canSplitEdge(t, k)) continue;
            const double size = std::max(d, edgeDeviation(a, b));
            if (size > longestSize) {
                longestSize = size;
                longestEdge = k;
            }
        }
        if (T.err >= kFolded) longest = std::max(longest, longestSize);
        if (longest < myMinDistance) {
            myTris[t].stuck = true;  // too small to be cut again
            return;
        }
        if (longestEdge >= 0) {
            splitEdge(t, longestEdge);
            return;
        }
        if (splitTriangle(t, T.worst)) return;
        // The edge nearest to the worst point, else the one the surface leaves most.
        int nearest = -1;
        double nearestDistance = std::numeric_limits<double>::infinity();
        for (int k = 0; k < 3; ++k) {
            const gp_XY &pa = myVerts[T.v[k]].uv.XY(), &pb = myVerts[T.v[(k + 1) % 3]].uv.XY();
            const double l = (pb - pa).Modulus();
            const double d = l > 0 ? std::abs(orientUV(pa, pb, T.worst.XY())) / l : std::numeric_limits<double>::infinity();
            if (d < nearestDistance) {
                nearestDistance = d;
                nearest = k;
            }
        }
        if (nearest >= 0 && canSplitEdge(t, nearest)) {
            splitEdge(t, nearest);
            return;
        }
        int bestEdge = -1;
        double bestDev = -1;
        for (int k = 0; k < 3; ++k) {
            if (!canSplitEdge(t, k)) continue;
            const double dev = edgeDeviation(T.v[k], T.v[(k + 1) % 3]);
            if (dev > bestDev) {
                bestDev = dev;
                bestEdge = k;
            }
        }
        if (bestEdge >= 0) {
            splitEdge(t, bestEdge);
            return;
        }
        // Only boundary edges, the worst point on one of them: the triangle's middle.
        const gp_Pnt2d centroid((myVerts[T.v[0]].uv.XY() + myVerts[T.v[1]].uv.XY() + myVerts[T.v[2]].uv.XY()) / 3);
        if (!splitTriangle(t, centroid)) myTris[t].stuck = true;
    }

    void refine() {
        for (int t = 0; t < int(myTris.size()); ++t) evaluate(t);
        for (int pass = 0; pass < 4; ++pass) {
            int steps = 0;
            while (!myQueue.empty()) {
                if (myOverflow || ((++steps & 1023) == 0 && myCancel.load())) return;
                const auto [err, ref] = myQueue.top();
                myQueue.pop();
                const auto [t, stamp] = ref;
                const Tri& tri = myTris[t];
                if (!tri.alive || tri.stamp != stamp || tri.stuck || tri.err <= myTol) continue;
                // Folded triangles that keep coming back (a surface the method does
                // not handle well): the work on them is bounded, they are kept.
                if (tri.err >= kFolded && ++myFoldedWork > 50000 + long(myTris.size()) / 2) {
                    myGaveUp = true;  // the fallback mesher will do this face
                    return;
                }
                refineOne(t);
            }
            // Checked again with more points (a bump between the first ones).
            bool again = false;
            for (int t = 0; t < int(myTris.size()); ++t) {
                Tri& tri = myTris[t];
                if (!tri.alive || tri.stuck) continue;
                gp_Pnt2d w;
                const double e = error(tri.v[0], tri.v[1], tri.v[2], w, 8);
                if (e > myTol) {
                    tri.err = e;
                    tri.worst = w;
                    ++tri.stamp;
                    myQueue.push({e, {t, tri.stamp}});
                    again = true;
                }
            }
            if (!again) break;
        }
    }
};

}  // namespace

bool mesh(const TopoDS_Shape& shape, const Options& options, Result& result, std::string* error) {
    result = Result();
    const double tol = options.tolerance;
    if (!(tol > 0)) {
        if (error) *error = "The tolerance must be positive.";
        return false;
    }
    try {
        // Vertices, then edges: their nodes are shared by every face using them.
        TopTools_IndexedMapOfShape vertices, edges;
        TopExp::MapShapes(shape, TopAbs_VERTEX, vertices);
        TopExp::MapShapes(shape, TopAbs_EDGE, edges);
        Bnd_Box box;
        BRepBndLib::Add(shape, box);
        const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
        // Vertices at the same place (shapes whose faces do not share their
        // edges, imported ones...) are one node.
        std::vector<int> vertexNode(vertices.Extent());
        {
            struct V {
                gp_Pnt p;
                double tol;
                int index;
            };
            std::vector<V> list;
            for (int i = 1; i <= vertices.Extent(); ++i) {
                const TopoDS_Vertex& v = TopoDS::Vertex(vertices(i));
                list.push_back({BRep_Tool::Pnt(v), BRep_Tool::Tolerance(v), i - 1});
            }
            std::sort(list.begin(), list.end(), [](const V& a, const V& b) { return a.p.X() < b.p.X(); });
            std::vector<int> rep(vertices.Extent(), -1);
            double maxTol = 0;
            for (const V& v : list) maxTol = std::max(maxTol, v.tol);
            for (size_t a = 0; a < list.size(); ++a) {
                if (rep[list[a].index] >= 0) continue;
                rep[list[a].index] = int(result.nodes.size());
                result.nodes.push_back(list[a].p);
                for (size_t b = a + 1; b < list.size() && list[b].p.X() - list[a].p.X() <= 2 * maxTol + 1e-9 * size; ++b)
                    if (rep[list[b].index] < 0 && list[a].p.Distance(list[b].p) <= list[a].tol + list[b].tol + 1e-9 * size)
                        rep[list[b].index] = rep[list[a].index];
            }
            vertexNode = rep;
        }
        auto nodeOf = [&](const TopoDS_Vertex& v) { return vertexNode[vertices.FindIndex(v) - 1]; };
        // Edges: one lying on another one already done (same end nodes, same
        // curve) takes its nodes, so that the faces on both meet exactly.
        std::vector<EdgeNodes> edgeNodes(edges.Extent());
        std::map<std::pair<int, int>, std::vector<int>> byEnds;  // end nodes -> edges done
        ShapeAnalysis_Curve analysis;
        for (int i = 1; i <= edges.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edges(i).Oriented(TopAbs_FORWARD));
            TopoDS_Vertex v0, v1;
            TopExp::Vertices(edge, v0, v1);
            EdgeNodes& en = edgeNodes[i - 1];
            const bool degenerated = BRep_Tool::Degenerated(edge) || v0.IsNull() || v1.IsNull();
            if (!degenerated) {
                const int n0 = nodeOf(v0), n1 = nodeOf(v1);
                const auto key = std::minmax(n0, n1);
                auto& done = byEnds[{key.first, key.second}];
                bool aliased = false;
                BRepAdaptor_Curve curve(edge);
                const double first = curve.FirstParameter(), last = curve.LastParameter();
                const double tolerance = BRep_Tool::Tolerance(edge) + 1e-7 * size;
                for (int other : done) {
                    const TopoDS_Edge master = TopoDS::Edge(edges(other).Oriented(TopAbs_FORWARD));
                    BRepAdaptor_Curve masterCurve(master);
                    const double matchTol = tolerance + BRep_Tool::Tolerance(master);
                    bool same = true;
                    double t25 = 0, t75 = 0;
                    for (int k = 1; k <= 7 && same; ++k) {
                        const gp_Pnt p = curve.Value(first + (last - first) * k / 8);
                        gp_Pnt proj;
                        double param;
                        same = analysis.Project(masterCurve, p, matchTol, proj, param) <= matchTol;
                        if (k == 2) t25 = param;
                        if (k == 6) t75 = param;
                    }
                    if (!same) continue;
                    const EdgeNodes& m = edgeNodes[other - 1];
                    // The direction: by the ends, or (closed) by the order of two points.
                    const int m0 = m.nodes.front(), m1 = m.nodes.back();
                    bool reversed = n0 != n1 ? n0 == m1 && n1 == m0 : t75 < t25;
                    if (n0 != n1 && !(n0 == m0 && n1 == m1) && !reversed) continue;
                    std::vector<int> nodes = m.nodes;
                    if (reversed) std::reverse(nodes.begin(), nodes.end());
                    // Its own parameters at those nodes.
                    std::vector<double> params{first};
                    for (size_t k = 1; k + 1 < nodes.size(); ++k) {
                        gp_Pnt proj;
                        double param;
                        analysis.NextProject(params.back(), curve, result.nodes[nodes[k]], matchTol, proj, param);
                        params.push_back(std::clamp(param, params.back(), last));
                    }
                    params.push_back(last);
                    en.params = params;
                    en.nodes = nodes;
                    aliased = true;
                    break;
                }
                if (aliased) continue;
                done.push_back(i);
            }
            const auto points = discretizeEdge(edge, tol);
            for (size_t k = 0; k < points.size(); ++k) {
                en.params.push_back(points[k].first);
                int node;
                if (k == 0 && !v0.IsNull()) {
                    node = nodeOf(v0);
                } else if (k + 1 == points.size() && !v1.IsNull()) {
                    node = nodeOf(v1);
                } else {
                    result.nodes.push_back(points[k].second);
                    node = int(result.nodes.size()) - 1;
                }
                en.nodes.push_back(node);
            }
        }
        // Faces, in parallel.
        std::vector<TopoDS_Face> faces;
        for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) faces.push_back(TopoDS::Face(e.Current()));
        result.faces.resize(faces.size());
        std::vector<std::vector<gp_Pnt>> newNodes(faces.size());
        std::vector<std::string> warnings(faces.size());
        std::atomic<int> nextFace{0}, done{0};
        std::atomic<std::size_t> triangles{0};
        std::atomic<bool> cancel{false};
        auto work = [&] {
            for (;;) {
                const int f = nextFace++;
                if (f >= int(faces.size()) || cancel.load()) return;
                std::string error, warning;
                bool ok = false;
                try {
                    FaceMesher mesher(faces[f], tol, result.nodes, edges, edgeNodes, triangles, options.maxTriangles, cancel);
                    ok = mesher.run(error, warning);
                    if (ok && mesher.bad() && !cancel.load()) {
                        ok = false;  // the fallback mesher does better
                        error = "Adaptive mesh not good enough (" + warning + ").";
                        warning.clear();
                    }
                    if (ok) {
                        result.faces[f].triangles = mesher.triangles();
                        newNodes[f] = mesher.newNodes();
                    }
                } catch (const Standard_Failure& e) {
                    error = std::string("OpenCascade error: ") + e.GetMessageString();
                } catch (const std::exception& e) {
                    error = e.what();
                }
                if (!ok && !cancel.load()) {
                    // The face is meshed anyway, by OpenCascade's mesher (its edge
                    // nodes are its own: small gaps along its edges are possible).
                    result.faces[f].triangles.clear();
                    newNodes[f].clear();
                    if (fallbackFace(faces[f], tol, newNodes[f], result.faces[f].triangles))
                        warning = error + " Meshed by the fallback mesher (small gaps along its edges are possible).";
                    else
                        warning = error + " Not meshed (left out).";
                }
                if (!warning.empty()) warnings[f] = warning;
                ++done;
            }
        };
        const int threads = std::max(1, std::min(int(std::thread::hardware_concurrency()), int(faces.size())));
        std::vector<std::thread> pool;
        for (int k = 0; k < threads; ++k) pool.emplace_back(work);
        // The calling thread reports the progress until the faces are done.
        while (done.load() < int(faces.size()) && !cancel.load()) {
            if (options.progress && !options.progress(done.load(), int(faces.size()), triangles.load())) cancel = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (nextFace.load() >= int(faces.size()) && done.load() >= int(faces.size())) break;
        }
        for (auto& t : pool) t.join();
        if (options.progress) options.progress(done.load(), int(faces.size()), triangles.load());
        if (cancel.load()) {
            result.cancelled = true;
            if (error) error->clear();
            return false;
        }
        for (size_t f = 0; f < faces.size(); ++f)
            if (!warnings[f].empty()) result.warnings.push_back("Face " + std::to_string(f + 1) + ": " + warnings[f]);
        // The faces' own nodes after the shared ones.
        for (size_t f = 0; f < faces.size(); ++f) {
            const int base = int(result.nodes.size());
            result.nodes.insert(result.nodes.end(), newNodes[f].begin(), newNodes[f].end());
            for (auto& t : result.faces[f].triangles)
                for (int& v : t)
                    if (v < 0) v = base + (-v - 1);
        }
        // Edges outside faces and vertices outside edges.
        for (TopExp_Explorer e(shape, TopAbs_EDGE, TopAbs_FACE); e.More(); e.Next()) {
            const int index = edges.FindIndex(e.Current());
            if (index == 0 || BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) continue;
            std::vector<int> line = edgeNodes[index - 1].nodes;
            if (e.Current().Orientation() == TopAbs_REVERSED) std::reverse(line.begin(), line.end());
            if (line.size() >= 2) result.lines.push_back(line);
        }
        for (TopExp_Explorer v(shape, TopAbs_VERTEX, TopAbs_EDGE); v.More(); v.Next())
            result.points.push_back(vertexNode[vertices.FindIndex(v.Current()) - 1]);
    } catch (const Standard_Failure& e) {
        if (error) *error = std::string("OpenCascade error while meshing: ") + e.GetMessageString();
        return false;
    }
    return true;
}

}  // namespace adaptivemesh
