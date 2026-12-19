#include "MeshView.h"

#include "MeshExport.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepMesh_DataStructureOfDelaun.hxx>
#include <BRepMesh_Delaun.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepMesh_MeshTool.hxx>
#include <NCollection_IncAllocator.hxx>
#include <QStringList>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Graphic3d_ArrayOfPoints.hxx>
#include <TColStd_HArray1OfByte.hxx>
#include <Graphic3d_ArrayOfPolylines.hxx>
#include <Graphic3d_ArrayOfTriangles.hxx>
#include <Graphic3d_AspectFillArea3d.hxx>
#include <Graphic3d_AspectLine3d.hxx>
#include <Graphic3d_AspectMarker3d.hxx>
#include <Graphic3d_Group.hxx>
#include <Prs3d_Presentation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include <BRepAdaptor_Surface.hxx>
#include <set>
#include <BRepBndLib.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GCPnts_UniformAbscissa.hxx>
#include <Geom2d_Curve.hxx>
#include <TopoDS_Wire.hxx>

#include <QJsonValue>

#include <map>

#include "Rn.h"      // MEFISTO2 (third_party/mefisto2): its types
#include "aptrte.h"  // its planar triangulation

#include <algorithm>
#include <array>
#include <cmath>

namespace meshview {

QJsonObject Settings::toJson() const {
    return QJsonObject{{"mesher", mesher}, {"level", level}, {"cellSize", cellSize}, {"deviation", deviation},
                       {"angle", angle}, {"relative", relative}};
}

Settings Settings::fromJson(const QJsonObject& json) {
    Settings s;
    s.mesher = json["mesher"].toString(s.mesher);
    s.level = json["level"].toDouble(s.level);
    s.cellSize = std::max(0.0, json["cellSize"].toDouble(s.cellSize));
    s.deviation = std::max(0.0, json["deviation"].toDouble(s.deviation));
    s.angle = std::clamp(json["angle"].toDouble(s.angle), 0.0, 180.0);
    s.relative = json["relative"].toBool(s.relative);
    return s;
}

QStringList meshers() { return {"OpenCascade", "Uniform", "Mefisto"}; }

std::vector<Option> options() {
    using K = Option::Kind;
    return {{"level", "Level", K::Stepped, {}, 0.5},
            {"deviation", "Deviation", K::Number, {}, 0, {"OpenCascade"}},
            {"angle", QString::fromUtf8("Angle (°)"), K::Number, {}, 0, {"OpenCascade"}},
            {"relative", "Relative", K::Check, {}, 0, {"OpenCascade"}},
            {"cellSize", "Element size", K::Number, {}, 0, {"Uniform", "Mefisto"}}};
}

namespace {

/// Mefisto: the edges cut into equal segments (shared by their faces: a conforming mesh), then
/// each face triangulated by MEFISTO2 in its parametric plane, scaled so that lengths there are
/// about the lengths on the surface; inner nodes put back on the surface.
/// Chains of edges continuing each other smoothly (a vertex of two edges only, the same faces on
/// both, no corner) are cut as one curve: their inner vertices are no nodes (imported shapes
/// have many tiny edges, which MEFISTO cannot take as they are). A face's elements are at most
/// its width (2 x area / perimeter), a chain's segments at most its faces' element size.
// Tries per face (1: none again). A failed face meshed again finer also refines its neighbors'
// common sides, and MEFISTO gets very slow with sides much finer than the inside: off for now.
constexpr int kPasses = 1;

/// Uniform: a face's plane (its boundary nodes first, in order, as given) filled with
/// equilateral triangles of side h: a lattice of points inside, kept away from the boundary,
/// a constrained Delaunay triangulation (OpenCascade's), then the inner nodes smoothed (even
/// sizes near the boundary). The same output as MEFISTO's aptrte (arrays made with new[]).
void uniformTriangulate(const std::vector<R_2>& uv, const std::vector<Z>& ends, double h, Z& nbst, R_2*& uvst,
                        Z& nbt, Z*& nust, Z& ierr) {
    ierr = 1;
    nbst = nbt = 0;
    uvst = nullptr;
    nust = nullptr;
    const size_t nb = uv.size();
    if (nb < 3 || !(h > 0)) return;
    // The boundary's segments, loop by loop, each loop with its signed area.
    struct Seg {
        size_t a, b;
    };
    std::vector<Seg> segs;
    std::vector<std::pair<size_t, size_t>> loops;  // [first, last) in segs
    std::vector<double> areas;
    for (size_t L = 0; L + 1 < ends.size(); ++L) {
        const size_t first = segs.size();
        double area = 0;
        for (Z k = ends[L]; k < ends[L + 1]; ++k) {
            const size_t a = size_t(k), b = size_t(k + 1 < ends[L + 1] ? k + 1 : ends[L]);
            segs.push_back({a, b});
            area += uv[a].x * uv[b].y - uv[b].x * uv[a].y;
        }
        loops.emplace_back(first, segs.size());
        areas.push_back(area / 2);
    }
    double x0 = uv[0].x, x1 = x0, y0 = uv[0].y, y1 = y0;
    for (const R_2& p : uv) {
        x0 = std::min(x0, p.x);
        x1 = std::max(x1, p.x);
        y0 = std::min(y0, p.y);
        y1 = std::max(y1, p.y);
    }
    // The segments by cells (the distance to the boundary).
    double cell = h;
    while ((x1 - x0) / cell * (y1 - y0) / cell > 4e6) cell *= 2;
    const int nx = int((x1 - x0) / cell) + 1, ny = int((y1 - y0) / cell) + 1;
    std::vector<std::vector<int>> grid(size_t(nx) * size_t(ny));
    auto cellOf = [&](double x, double y, int& i, int& j) {
        i = std::clamp(int((x - x0) / cell), 0, nx - 1);
        j = std::clamp(int((y - y0) / cell), 0, ny - 1);
    };
    for (size_t k = 0; k < segs.size(); ++k) {
        const R_2 &a = uv[segs[k].a], &b = uv[segs[k].b];
        int i0, j0, i1, j1;
        cellOf(std::min(a.x, b.x), std::min(a.y, b.y), i0, j0);
        cellOf(std::max(a.x, b.x), std::max(a.y, b.y), i1, j1);
        for (int i = i0; i <= i1; ++i)
            for (int j = j0; j <= j1; ++j) grid[size_t(j) * size_t(nx) + size_t(i)].push_back(int(k));
    }
    const double keep = 0.6 * h;  // the lattice points nearer to the boundary are dropped
    const int reach = int(std::ceil(keep / cell));
    auto nearBoundary = [&](double x, double y) {
        int ci, cj;
        cellOf(x, y, ci, cj);
        for (int i = std::max(0, ci - reach); i <= std::min(nx - 1, ci + reach); ++i)
            for (int j = std::max(0, cj - reach); j <= std::min(ny - 1, cj + reach); ++j)
                for (int k : grid[size_t(j) * size_t(nx) + size_t(i)]) {
                    const R_2 &a = uv[segs[size_t(k)].a], &b = uv[segs[size_t(k)].b];
                    const double dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
                    double t = len2 > 0 ? ((x - a.x) * dx + (y - a.y) * dy) / len2 : 0;
                    t = std::clamp(t, 0.0, 1.0);
                    if (std::hypot(x - a.x - t * dx, y - a.y - t * dy) < keep) return true;
                }
        return false;
    };
    // The lattice, row by row: inside where the row crosses the boundary an odd number of times.
    std::vector<R_2> inner;
    const double rowStep = h * std::sqrt(3.0) / 2;
    for (int r = 0;; ++r) {
        const double y = y0 + (r + 0.5) * rowStep;
        if (y >= y1) break;
        std::vector<double> crossings;
        for (const Seg& sg : segs) {
            const R_2 &a = uv[sg.a], &b = uv[sg.b];
            if ((a.y > y) == (b.y > y)) continue;
            crossings.push_back(a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y));
        }
        std::sort(crossings.begin(), crossings.end());
        const double offset = (r % 2) * h / 2;
        for (size_t c = 0; c + 1 < crossings.size(); c += 2) {
            const double from = crossings[c], to = crossings[c + 1];
            for (double x = x0 + offset + h * std::ceil((from - x0 - offset) / h); x < to; x += h)
                if (!nearBoundary(x, y)) inner.push_back(R_2{x, y});
        }
    }
    // The constrained Delaunay triangulation: the boundary nodes (frontier links, the domain on
    // their left: the outer loop counterclockwise, the holes clockwise), then the lattice.
    Handle(NCollection_IncAllocator) allocator = new NCollection_IncAllocator;
    Handle(BRepMesh_DataStructureOfDelaun) ds = new BRepMesh_DataStructureOfDelaun(allocator, int(nb + inner.size()));
    IMeshData::VectorOfInteger order(int(nb + inner.size()), allocator);
    for (size_t k = 0; k < nb; ++k)
        order.Append(ds->AddNode(BRepMesh_Vertex(gp_XY(uv[k].x, uv[k].y), int(k) + 1, BRepMesh_Frontier), Standard_True));
    for (size_t k = 0; k < inner.size(); ++k)
        order.Append(ds->AddNode(BRepMesh_Vertex(gp_XY(inner[k].x, inner[k].y), int(nb + k) + 1, BRepMesh_Free), Standard_True));
    for (size_t L = 0; L < loops.size(); ++L) {
        const bool reverse = L == 0 ? areas[L] < 0 : areas[L] > 0;
        for (size_t k = loops[L].first; k < loops[L].second; ++k) {
            const int a = int(segs[k].a) + 1, b = int(segs[k].b) + 1;
            ds->AddLink(reverse ? BRepMesh_Edge(b, a, BRepMesh_Frontier) : BRepMesh_Edge(a, b, BRepMesh_Frontier));
        }
    }
    BRepMesh_Delaun delaunay(ds, order);
    BRepMesh_MeshTool(ds).EraseFreeLinks();
    const int n = int(nb + inner.size());
    std::vector<std::array<int, 3>> triangles;
    for (IMeshData::IteratorOfMapOfInteger it(ds->ElementsOfDomain()); it.More(); it.Next()) {
        int v[3];
        ds->ElementNodes(ds->GetElement(it.Key()), v);
        if (v[0] < 1 || v[1] < 1 || v[2] < 1 || v[0] > n || v[1] > n || v[2] > n) continue;
        triangles.push_back({v[0], v[1], v[2]});
    }
    if (triangles.empty()) return;
    std::vector<R_2> p(static_cast<size_t>(n));
    for (int k = 1; k <= n; ++k) {
        const gp_XY& c = ds->GetNode(k).Coord();
        p[size_t(k - 1)] = R_2{c.X(), c.Y()};
    }
    auto cross = [&p](const std::array<int, 3>& t) {
        const R_2 &a = p[size_t(t[0] - 1)], &b = p[size_t(t[1] - 1)], &c = p[size_t(t[2] - 1)];
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    };
    for (auto& t : triangles)
        if (cross(t) < 0) std::swap(t[1], t[2]);  // all counterclockwise
    // Smoothing: each inner node to its neighbors' center, if no triangle turns over.
    std::vector<std::set<int>> neighbors(size_t(n) + 1);
    std::vector<std::vector<size_t>> around(size_t(n) + 1);
    for (size_t k = 0; k < triangles.size(); ++k)
        for (int e = 0; e < 3; ++e) {
            around[size_t(triangles[k][size_t(e)])].push_back(k);
            neighbors[size_t(triangles[k][size_t(e)])].insert(triangles[k][size_t((e + 1) % 3)]);
            neighbors[size_t(triangles[k][size_t(e)])].insert(triangles[k][size_t((e + 2) % 3)]);
        }
    const double minCross = 1e-6 * h * h;
    for (int pass = 0; pass < 5; ++pass)
        for (int k = int(nb) + 1; k <= n; ++k) {
            if (neighbors[size_t(k)].empty()) continue;
            R_2 center{0, 0};
            for (int m : neighbors[size_t(k)]) {
                center.x += p[size_t(m - 1)].x;
                center.y += p[size_t(m - 1)].y;
            }
            center.x /= double(neighbors[size_t(k)].size());
            center.y /= double(neighbors[size_t(k)].size());
            const R_2 old = p[size_t(k - 1)];
            p[size_t(k - 1)] = center;
            for (size_t t : around[size_t(k)])
                if (cross(triangles[t]) < minCross) {
                    p[size_t(k - 1)] = old;
                    break;
                }
        }
    nbst = Z(n);
    nbt = Z(triangles.size());
    uvst = new R_2[size_t(n)];
    for (size_t k = 0; k < size_t(n); ++k) uvst[k] = p[k];
    nust = new Z[4 * triangles.size()];
    for (size_t k = 0; k < triangles.size(); ++k) {
        for (size_t e = 0; e < 3; ++e) nust[4 * k + e] = Z(triangles[k][e]);
        nust[4 * k + 3] = 0;
    }
    ierr = 0;
}

void mefisto(const TopoDS_Shape& shape, double h, Mesh& mesh, bool uniform) {
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    // Each face's element size: h, halved for a face MEFISTO could not mesh (tried again).
    std::map<const TopoDS_TShape*, double> faceSize;
    for (int i = 1; i <= faces.Extent(); ++i) faceSize[faces(i).TShape().get()] = h;
    TopTools_IndexedDataMapOfShapeListOfShape vertexEdges, edgeFaces;
    TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_VERTEX, TopAbs_EDGE, vertexEdges);
    TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    auto facesOf = [&](const TopoDS_Shape& edge) {
        std::set<const TopoDS_TShape*> set;
        if (edgeFaces.Contains(edge))
            for (const TopoDS_Shape& f : edgeFaces.FindFromKey(edge)) set.insert(f.TShape().get());
        return set;
    };
    // Outgoing direction of an edge at one of its vertices.
    auto outgoing = [](const TopoDS_Edge& edge, const TopoDS_Vertex& v) {
        BRepAdaptor_Curve c(edge);
        TopoDS_Vertex v0, v1;
        TopExp::Vertices(TopoDS::Edge(edge.Oriented(TopAbs_FORWARD)), v0, v1);
        gp_Pnt p;
        gp_Vec d;
        const bool atStart = v.IsSame(v0);
        c.D1(atStart ? c.FirstParameter() : c.LastParameter(), p, d);
        return atStart ? d : d.Reversed();
    };
    // The vertices that are nodes.
    std::set<const TopoDS_TShape*> kept;
    for (int i = 1; i <= vertexEdges.Extent(); ++i) {
        const TopoDS_Vertex v = TopoDS::Vertex(vertexEdges.FindKey(i));
        const TopTools_ListOfShape& list = vertexEdges(i);
        bool keep = list.Extent() != 2;
        if (!keep) {
            const TopoDS_Edge e1 = TopoDS::Edge(list.First()), e2 = TopoDS::Edge(list.Last());
            keep = BRep_Tool::Degenerated(e1) || BRep_Tool::Degenerated(e2) || e1.IsSame(e2) ||
                   facesOf(e1) != facesOf(e2);
            if (!keep) {
                try {
                    const gp_Vec d1 = outgoing(e1, v), d2 = outgoing(e2, v);
                    keep = d1.Magnitude() < 1e-12 || d2.Magnitude() < 1e-12 ||
                           d1.Angle(d2.Reversed()) > 20 * M_PI / 180;  // a corner
                } catch (const Standard_Failure&) {
                    keep = true;
                }
            }
        }
        if (keep) kept.insert(v.TShape().get());
    }
    // Edge cuts: nodes along each edge (its own direction), its end vertices included when kept.
    struct Cut {
        std::vector<double> params;
        std::vector<gp_Pnt> points;
        bool startNode = true, endNode = true;
    };
    std::map<const TopoDS_TShape*, Cut> cuts;
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    auto otherVertex = [](const TopoDS_Edge& e, const TopoDS_Vertex& v) {
        TopoDS_Vertex v0, v1;
        TopExp::Vertices(TopoDS::Edge(e.Oriented(TopAbs_FORWARD)), v0, v1);
        return v.IsSame(v0) ? v1 : v0;
    };
    auto nextEdge = [&](const TopoDS_Edge& e, const TopoDS_Vertex& v) -> TopoDS_Edge {
        for (const TopoDS_Shape& o : vertexEdges.FindFromKey(v))
            if (!o.IsSame(e)) return TopoDS::Edge(o);
        return TopoDS_Edge();
    };
    auto cutEdges = [&] {
    cuts.clear();
    std::set<const TopoDS_TShape*> done;
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge start = TopoDS::Edge(edges(i).Oriented(TopAbs_FORWARD));
        if (BRep_Tool::Degenerated(start) || done.count(start.TShape().get())) continue;
        // Back to the chain's first edge (a closed chain: its first vertex made a node).
        TopoDS_Vertex v0, v1;
        TopExp::Vertices(start, v0, v1);
        TopoDS_Edge first = start;
        TopoDS_Vertex from = v0;
        while (!kept.count(from.TShape().get())) {
            const TopoDS_Edge prev = nextEdge(first, from);
            if (prev.IsNull()) break;
            if (prev.IsSame(start)) {  // closed without a corner
                kept.insert(from.TShape().get());
                break;
            }
            from = otherVertex(prev, from);
            first = prev;
        }
        // Forward along the chain: the edges and their direction in it.
        struct Step {
            TopoDS_Edge edge;
            bool forward;
            double length;
        };
        std::vector<Step> chain;
        TopoDS_Edge e = first;
        TopoDS_Vertex v = from;
        double total = 0;
        double size = h;
        while (true) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(TopoDS::Edge(e.Oriented(TopAbs_FORWARD)), a, b);
            const bool forward = v.IsSame(a);
            BRepAdaptor_Curve c(e);
            const double length = GCPnts_AbscissaPoint::Length(c, c.FirstParameter(), c.LastParameter());
            chain.push_back({TopoDS::Edge(e.Oriented(TopAbs_FORWARD)), forward, length});
            done.insert(e.TShape().get());
            total += length;
            for (const TopoDS_TShape* f : facesOf(e)) size = std::min(size, faceSize[f]);
            v = forward ? b : a;
            if (kept.count(v.TShape().get())) break;
            const TopoDS_Edge next = nextEdge(e, v);
            if (next.IsNull() || done.count(next.TShape().get())) break;
            e = next;
        }
        // Equal segments along the whole chain.
        const int n = std::max(1, int(std::ceil(total / size)));
        double before = 0;  // chain length before the current edge
        int k = 1;          // next target k * total / n
        for (const Step& step : chain) {
            BRepAdaptor_Curve c(step.edge);
            const double f = c.FirstParameter(), l = c.LastParameter();
            Cut cut;
            TopoDS_Vertex a, b;
            TopExp::Vertices(step.edge, a, b);
            cut.startNode = a.IsNull() || kept.count(a.TShape().get()) > 0;
            cut.endNode = b.IsNull() || kept.count(b.TShape().get()) > 0;
            std::vector<double> inner;
            while (k < n && k * total / n < before + step.length - 1e-12 * total) {
                const double along = k * total / n - before;  // from the edge's start in the chain
                const double fromFirst = step.forward ? along : step.length - along;
                GCPnts_AbscissaPoint at(c, fromFirst, f);
                inner.push_back(at.IsDone() ? at.Parameter() : f + (l - f) * fromFirst / step.length);
                ++k;
            }
            std::sort(inner.begin(), inner.end());
            if (cut.startNode) {
                cut.params.push_back(f);
                cut.points.push_back(a.IsNull() ? c.Value(f) : BRep_Tool::Pnt(a));
            }
            for (double t : inner) {
                cut.params.push_back(t);
                cut.points.push_back(c.Value(t));
            }
            if (cut.endNode) {
                cut.params.push_back(l);
                cut.points.push_back(b.IsNull() ? c.Value(l) : BRep_Tool::Pnt(b));
            }
            cuts[step.edge.TShape().get()] = std::move(cut);
            before += step.length;
        }
    }
    };
    // Faces sharing an edge (their common chains change with their sizes).
    std::vector<std::set<int>> neighbors(size_t(faces.Extent()) + 1);
    for (int i = 1; i <= edgeFaces.Extent(); ++i)
        for (const TopoDS_Shape& a : edgeFaces(i))
            for (const TopoDS_Shape& b : edgeFaces(i))
                if (!a.IsSame(b)) neighbors[size_t(faces.FindIndex(a))].insert(faces.FindIndex(b));
    struct Result {
        Handle(Poly_Triangulation) triangulation;
        double deviation = 0;
    };
    std::map<int, Result> results;  // face index -> its mesh
    std::set<int> todo;
    for (int i = 1; i <= faces.Extent(); ++i) todo.insert(i);
    for (int pass = 0; pass < kPasses && !todo.empty(); ++pass) {
    cutEdges();
    std::vector<int> failed;
    for (int i : todo) {
        const TopoDS_Face face = TopoDS::Face(faces(i));
        const TopoDS_Face fwd = TopoDS::Face(face.Oriented(TopAbs_FORWARD));
        const double hf = faceSize[face.TShape().get()];
        try {
            BRepAdaptor_Surface surface(fwd);
            double u0, u1, v0, v1;
            BRepTools::UVBounds(fwd, u0, u1, v0, v1);
            // The plane's scale: mean lengths of the derivatives over the face's bounds.
            double su = 0, sv = 0;
            int samples = 0;
            for (int a = 0; a < 5; ++a)
                for (int b = 0; b < 5; ++b) {
                    gp_Pnt p;
                    gp_Vec du, dv;
                    surface.D1(u0 + (u1 - u0) * (a + 0.5) / 5, v0 + (v1 - v0) * (b + 0.5) / 5, p, du, dv);
                    su += du.Magnitude();
                    sv += dv.Magnitude();
                    ++samples;
                }
            su = std::max(su / samples, 1e-12);
            sv = std::max(sv / samples, 1e-12);
            // Its closed lines (the outer one first), in the scaled plane, and their 3D points.
            std::vector<R_2> uv;
            std::vector<gp_Pnt> xyz;
            std::vector<Z> ends{0};
            const TopoDS_Wire outer = BRepTools::OuterWire(fwd);
            std::vector<TopoDS_Wire> wires;
            if (!outer.IsNull()) wires.push_back(outer);
            for (TopExp_Explorer w(fwd, TopAbs_WIRE); w.More(); w.Next())
                if (!w.Current().IsSame(outer)) wires.push_back(TopoDS::Wire(w.Current()));
            for (const TopoDS_Wire& wire : wires) {
                const size_t start = uv.size();
                for (BRepTools_WireExplorer ex(wire, fwd); ex.More(); ex.Next()) {
                    const TopoDS_Edge& edge = ex.Current();
                    double f, l;
                    const Handle(Geom2d_Curve) pcurve = BRep_Tool::CurveOnSurface(edge, fwd, f, l);
                    if (pcurve.IsNull()) continue;
                    const bool reversed = edge.Orientation() == TopAbs_REVERSED;
                    std::vector<double> params;
                    std::vector<gp_Pnt> points;
                    if (BRep_Tool::Degenerated(edge)) {  // a pole: one point in 3D, a line in the plane
                        const gp_Pnt2d a = pcurve->Value(f), b = pcurve->Value(l);
                        const double planeLength = std::hypot((b.X() - a.X()) * su, (b.Y() - a.Y()) * sv);
                        const int n = std::max(1, int(std::ceil(planeLength / hf)));
                        TopoDS_Vertex v = TopExp::FirstVertex(edge);
                        for (int k = 0; k <= n; ++k) {
                            params.push_back(f + (l - f) * k / n);
                            points.push_back(BRep_Tool::Pnt(v));
                        }
                    } else {
                        const auto found = cuts.find(edge.TShape().get());
                        if (found == cuts.end()) continue;
                        params = found->second.params;
                        points = found->second.points;
                        // Its end (in the wire's direction) is the next edge's start: not twice.
                        const bool endNode = reversed ? found->second.startNode : found->second.endNode;
                        if (reversed) {
                            std::reverse(params.begin(), params.end());
                            std::reverse(points.begin(), points.end());
                        }
                        if (endNode && !params.empty()) {
                            params.pop_back();
                            points.pop_back();
                        }
                        params.push_back(0);  // (dropped below)
                        points.push_back(gp_Pnt());
                    }
                    for (size_t k = 0; k + 1 < params.size(); ++k) {  // the last one starts the next edge
                        const gp_Pnt2d p = pcurve->Value(params[k]);
                        R_2 q;
                        q.x = p.X() * su;
                        q.y = p.Y() * sv;
                        if (uv.size() > start && std::hypot(q.x - uv.back().x, q.y - uv.back().y) < 1e-9 * hf) continue;
                        uv.push_back(q);
                        xyz.push_back(points[k]);
                    }
                }
                if (uv.size() - start < 3) {  // not a line: dropped
                    uv.resize(start);
                    xyz.resize(start);
                    continue;
                }
                ends.push_back(Z(uv.size()));
            }
            if (ends.size() < 2) throw Standard_Failure("no boundary");
            Z nbst = 0, nbt = 0, ierr = 0;
            R_2* uvst = nullptr;
            Z* nust = nullptr;
            if (uniform) uniformTriangulate(uv, ends, hf, nbst, uvst, nbt, nust, ierr);
            else aptrte(0, hf, Z(ends.size() - 1), ends.data(), uv.data(), 0, nullptr, nbst, uvst, nbt, nust, ierr);
            if (ierr != 0 || nbt <= 0 || !uvst || !nust) {
                delete[] uvst;
                delete[] nust;
                failed.push_back(i);
                continue;
            }
            Handle(Poly_Triangulation) t = new Poly_Triangulation(int(nbst), int(nbt), false);
            for (Z k = 0; k < nbst; ++k) {
                const double u = uvst[k].x / su, v = uvst[k].y / sv;
                t->SetNode(int(k) + 1, size_t(k) < xyz.size() ? xyz[size_t(k)] : surface.Value(u, v));
            }
            // Oriented like the surface (counterclockwise in its plane), then like the face.
            double area = 0;
            for (Z k = 0; k < nbt; ++k) {
                const R_2 &a = uvst[nust[4 * k] - 1], &b = uvst[nust[4 * k + 1] - 1], &c = uvst[nust[4 * k + 2] - 1];
                area += (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            }
            const bool flip = (area < 0) != (face.Orientation() == TopAbs_REVERSED);
            double deviation = 0;
            for (Z k = 0; k < nbt; ++k) {
                const int a = int(nust[4 * k]), b = int(nust[4 * k + 1]), c = int(nust[4 * k + 2]);
                t->SetTriangle(int(k) + 1, flip ? Poly_Triangle(a, c, b) : Poly_Triangle(a, b, c));
                // The deviation at the triangle's center: from the plane triangle to the surface.
                const R_2 m{(uvst[a - 1].x + uvst[b - 1].x + uvst[c - 1].x) / 3,
                            (uvst[a - 1].y + uvst[b - 1].y + uvst[c - 1].y) / 3};
                const gp_XYZ center = (t->Node(a).XYZ() + t->Node(b).XYZ() + t->Node(c).XYZ()) / 3;
                deviation = std::max(deviation, surface.Value(m.x / su, m.y / sv).Distance(gp_Pnt(center)));
            }
            delete[] uvst;
            delete[] nust;
            results[i] = {t, deviation};
        } catch (const Standard_Failure&) {
            failed.push_back(i);
        }
    }
    // Failed faces: again with half their size, and their neighbors (their common sides change).
    todo.clear();
    if (pass + 1 == kPasses) break;  // no more tries: the failed faces stay unmeshed
    for (int i : failed) {
        faceSize[faces(i).TShape().get()] *= 0.5;
        todo.insert(i);
        for (int j : neighbors[size_t(i)]) {
            todo.insert(j);
            results.erase(j);
        }
    }
    }
    mesh.faceCount = faces.Extent();
    for (int i = 1; i <= faces.Extent(); ++i) {
        const auto found = results.find(i);
        if (found == results.end()) {
            ++mesh.failedFaces;
            mesh.failedFaceIndices.push_back(i);
            continue;
        }
        mesh.maxDeviation = std::max(mesh.maxDeviation, found->second.deviation);
        mesh.faces.push_back({found->second.triangulation, TopLoc_Location(), i});
        mesh.nodes += found->second.triangulation->NbNodes();
        mesh.triangles += found->second.triangulation->NbTriangles();
    }
    // Free edges: their cuts, each one drawn whole (its vertices too, nodes or not).
    for (int i = 1; i <= edges.Extent(); ++i) {
        if (!facesOf(edges(i)).empty()) continue;
        const auto found = cuts.find(edges(i).TShape().get());
        if (found == cuts.end()) continue;
        std::vector<gp_Pnt> line = found->second.points;
        TopoDS_Vertex a, b;
        TopExp::Vertices(TopoDS::Edge(edges(i).Oriented(TopAbs_FORWARD)), a, b);
        if (!found->second.startNode && !a.IsNull()) line.insert(line.begin(), BRep_Tool::Pnt(a));
        if (!found->second.endNode && !b.IsNull()) line.push_back(BRep_Tool::Pnt(b));
        if (line.size() < 2) continue;
        mesh.nodes += int(found->second.points.size());
        mesh.edges.push_back(std::move(line));
        mesh.edgeIndices.push_back(i);
    }
}

/// The edges of the faces left unmeshed, as polylines (drawn in red over the mesh).
void outlineFailed(const TopoDS_Shape& geometry, Mesh& mesh) {
    if (mesh.failedFaceIndices.empty()) return;
    Bnd_Box box;
    BRepBndLib::Add(geometry, box);
    const double size = box.IsVoid() ? 1 : std::sqrt(box.SquareExtent());
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(geometry, TopAbs_FACE, faces);
    for (int i : mesh.failedFaceIndices) {
        if (i < 1 || i > faces.Extent()) continue;
        for (TopExp_Explorer e(faces(i), TopAbs_EDGE); e.More(); e.Next()) {
            const TopoDS_Edge& edge = TopoDS::Edge(e.Current());
            if (BRep_Tool::Degenerated(edge)) continue;
            try {
                BRepAdaptor_Curve curve(edge);
                GCPnts_TangentialDeflection points(curve, 10 * M_PI / 180, size * 1e-3);
                std::vector<gp_Pnt> line;
                for (int k = 1; k <= points.NbPoints(); ++k) line.push_back(points.Value(k));
                if (line.size() >= 2) mesh.failedOutlines.push_back(std::move(line));
            } catch (const Standard_Failure&) {
            }
        }
    }
}

}  // namespace

std::shared_ptr<const Mesh> compute(const TopoDS_Shape& geometry, const Settings& settings, QString* error) {
    if (geometry.IsNull()) {
        if (error) *error = "Nothing to mesh.";
        return nullptr;
    }
    if (settings.mesher == "Mefisto" || settings.mesher == "Uniform") {
        auto mesh = std::make_shared<Mesh>();
        try {
            Bnd_Box box;
            BRepBndLib::Add(geometry, box);
            const double size = box.IsVoid() ? 1 : std::sqrt(box.SquareExtent());
            // The cell size given (uniform), else the level of detail: elements of about 10^(1 - level) of the
            // shape's size (level 3: 1 %).
            mefisto(geometry, settings.cellSize > 0 ? settings.cellSize : size * std::pow(10.0, 1 - settings.level), *mesh,
                    settings.mesher == "Uniform");
        } catch (const Standard_Failure& e) {
            if (error) *error = QString("Meshing failed: %1").arg(e.GetMessageString());
            return nullptr;
        }
        if (mesh->faces.empty() && mesh->edges.empty()) {
            if (error) *error = "Nothing could be meshed.";
            return nullptr;
        }
        outlineFailed(geometry, *mesh);
        return mesh;
    }
    auto mesh = std::make_shared<Mesh>();
    try {
        // The level gives what is not set: 10^-level of the shape's size (relative: of each edge's
        // length), and its angle.
        double deflection = 0, angleDeg = 0;
        meshexport::levelValues(geometry, settings.level, deflection, angleDeg);
        if (settings.relative) deflection = std::pow(10.0, -settings.level);
        if (settings.deviation > 0) deflection = settings.deviation;
        if (settings.angle > 0) angleDeg = settings.angle;
        // A copy: the object's own display tessellation is left as it is.
        const TopoDS_Shape copy = BRepBuilderAPI_Copy(geometry, true, false).Shape();
        BRepTools::Clean(copy);
        BRepMesh_IncrementalMesh(copy, deflection, settings.relative, angleDeg * M_PI / 180, true);
        TopTools_IndexedMapOfShape faces;
        TopExp::MapShapes(copy, TopAbs_FACE, faces);
        mesh->faceCount = faces.Extent();
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Face& face = TopoDS::Face(faces(i));
            TopLoc_Location location;
            Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(face, location);
            if (t.IsNull() || t->NbTriangles() == 0) {
                ++mesh->failedFaces;
                mesh->failedFaceIndices.push_back(i);
                continue;
            }
            mesh->maxDeviation = std::max(mesh->maxDeviation, t->Deflection());
            if (face.Orientation() == TopAbs_REVERSED) {  // triangles turned to face outward
                t = t->Copy();
                for (int k = 1; k <= t->NbTriangles(); ++k) {
                    int a, b, c;
                    t->Triangle(k).Get(a, b, c);
                    t->SetTriangle(k, Poly_Triangle(a, c, b));
                }
            }
            mesh->faces.push_back({t, location, i});
            mesh->nodes += t->NbNodes();
            mesh->triangles += t->NbTriangles();
        }
        // Edges outside the faces: their discretization (1D).
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
        TopExp::MapShapesAndAncestors(copy, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
        TopTools_IndexedMapOfShape edgeMap;  // (the indices: MapShapesAndAncestors has another order)
        TopExp::MapShapes(copy, TopAbs_EDGE, edgeMap);
        for (int i = 1; i <= edgeFaces.Extent(); ++i) {
            if (!edgeFaces(i).IsEmpty()) continue;
            const TopoDS_Edge& edge = TopoDS::Edge(edgeFaces.FindKey(i));
            if (BRep_Tool::Degenerated(edge)) continue;
            BRepAdaptor_Curve curve(edge);
            const double edgeDeflection = settings.relative ? deflection * GCPnts_AbscissaPoint::Length(curve) : deflection;
            GCPnts_TangentialDeflection points(curve, angleDeg * M_PI / 180, edgeDeflection);
            std::vector<gp_Pnt> polyline;
            for (int k = 1; k <= points.NbPoints(); ++k) polyline.push_back(points.Value(k));
            if (polyline.size() < 2) continue;
            mesh->nodes += int(polyline.size());
            mesh->edges.push_back(std::move(polyline));
            mesh->edgeIndices.push_back(edgeMap.FindIndex(edge));
        }
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("Meshing failed: %1").arg(e.GetMessageString());
        return nullptr;
    }
    if (mesh->faces.empty() && mesh->edges.empty()) {
        if (error) *error = "Nothing to mesh (no face, no edge).";
        return nullptr;
    }
    outlineFailed(geometry, *mesh);
    return mesh;
}

std::shared_ptr<const Mesh> compute(const TopoDS_Shape& geometry, const Settings* global, const std::vector<Local>& locals,
                                    QString* error, QStringList* warnings, const Mesh* base) {
    if (global && !base && locals.empty()) return compute(geometry, *global, error);
    if (geometry.IsNull()) {
        if (error) *error = "Nothing to mesh.";
        return nullptr;
    }
    TopTools_IndexedMapOfShape faces, edges;
    TopExp::MapShapes(geometry, TopAbs_FACE, faces);
    TopExp::MapShapes(geometry, TopAbs_EDGE, edges);
    // What each face and edge is meshed with, by index: the whole shape's, then each local one over it.
    std::map<int, Mesh::Face> faceMeshes;
    std::map<int, std::vector<gp_Pnt>> edgeMeshes;
    std::set<int> failed;
    double deviation = 0;
    if (base) {
        for (const Mesh::Face& f : base->faces) faceMeshes[f.index] = f;
        for (size_t k = 0; k < base->edges.size() && k < base->edgeIndices.size(); ++k)
            edgeMeshes[base->edgeIndices[k]] = base->edges[k];
        failed.insert(base->failedFaceIndices.begin(), base->failedFaceIndices.end());
        deviation = base->maxDeviation;
    } else if (global) {
        QString message;
        if (auto mesh = compute(geometry, *global, &message)) {
            for (const Mesh::Face& f : mesh->faces) faceMeshes[f.index] = f;
            for (size_t k = 0; k < mesh->edges.size(); ++k) edgeMeshes[mesh->edgeIndices[k]] = mesh->edges[k];
            failed.insert(mesh->failedFaceIndices.begin(), mesh->failedFaceIndices.end());
            deviation = mesh->maxDeviation;
        } else {
            for (int i = 1; i <= faces.Extent(); ++i) failed.insert(i);
            if (warnings) *warnings << message;
        }
    }
    for (const Local& local : locals) {
        if (local.sub.IsNull()) continue;
        TopTools_IndexedMapOfShape subFaces, subEdges;
        TopExp::MapShapes(local.sub, TopAbs_FACE, subFaces);
        TopExp::MapShapes(local.sub, TopAbs_EDGE, subEdges);
        // Its faces and edges: no longer the whole shape's mesh (failed ones: failed here).
        for (int j = 1; j <= subFaces.Extent(); ++j)
            if (const int i = faces.FindIndex(subFaces(j))) {
                faceMeshes.erase(i);
                failed.erase(i);
            }
        QString message;
        auto mesh = compute(local.sub, local.settings, &message);
        if (!mesh) {
            for (int j = 1; j <= subFaces.Extent(); ++j)
                if (const int i = faces.FindIndex(subFaces(j))) failed.insert(i);
            if (warnings) *warnings << message;
            continue;
        }
        for (Mesh::Face f : mesh->faces)
            if (f.index >= 1 && f.index <= subFaces.Extent())
                if (const int i = faces.FindIndex(subFaces(f.index))) {
                    f.index = i;
                    faceMeshes[i] = f;
                }
        for (int j : mesh->failedFaceIndices)
            if (j >= 1 && j <= subFaces.Extent())
                if (const int i = faces.FindIndex(subFaces(j))) failed.insert(i);
        for (size_t k = 0; k < mesh->edges.size(); ++k) {
            const int j = mesh->edgeIndices[k];
            if (j >= 1 && j <= subEdges.Extent())
                if (const int i = edges.FindIndex(subEdges(j))) edgeMeshes[i] = mesh->edges[k];
        }
        deviation = std::max(deviation, mesh->maxDeviation);
    }
    // Edges of faces drawn as lines only when free in the whole shape.
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(geometry, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    auto mesh = std::make_shared<Mesh>();
    mesh->faceCount = faces.Extent();
    mesh->maxDeviation = deviation;
    for (const auto& [i, f] : faceMeshes) {
        mesh->faces.push_back(f);
        mesh->nodes += f.triangulation->NbNodes();
        mesh->triangles += f.triangulation->NbTriangles();
    }
    for (const auto& [i, line] : edgeMeshes) {
        if (edgeFaces.Contains(edges(i)) && !edgeFaces.FindFromKey(edges(i)).IsEmpty()) continue;
        mesh->nodes += int(line.size());
        mesh->edges.push_back(line);
        mesh->edgeIndices.push_back(i);
    }
    mesh->failedFaceIndices.assign(failed.begin(), failed.end());
    mesh->failedFaces = int(failed.size());
    // The faces neither meshed nor failed: the object's display triangulation, drawn beside.
    for (int i = 1; i <= faces.Extent(); ++i) {
        if (faceMeshes.count(i) || failed.count(i)) continue;
        TopLoc_Location location;
        Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(TopoDS::Face(faces(i)), location);
        if (t.IsNull() || t->NbTriangles() == 0) continue;
        if (faces(i).Orientation() == TopAbs_REVERSED) {  // triangles turned to face outward
            t = t->Copy();
            for (int k = 1; k <= t->NbTriangles(); ++k) {
                int a, b, c;
                t->Triangle(k).Get(a, b, c);
                t->SetTriangle(k, Poly_Triangle(a, c, b));
            }
        }
        mesh->rest.push_back({t, location, i});
    }
    if (mesh->faces.empty() && mesh->edges.empty() && mesh->failedFaces == 0) {
        if (error) *error = warnings && !warnings->isEmpty() ? warnings->join("\n") : QString("Nothing could be meshed.");
        return nullptr;
    }
    outlineFailed(geometry, *mesh);
    return mesh;
}

Presentation::Presentation(std::shared_ptr<const Mesh> mesh, const Quantity_Color& color, bool triangleEdges,
                           double edgeWidth)
    : myMesh(std::move(mesh)), myColor(color), myTriangleEdges(triangleEdges), myEdgeWidth(edgeWidth) {
    SetInfiniteState(false);
}

void Presentation::setLook(const Quantity_Color& color, bool triangleEdges, double edgeWidth) {
    myColor = color;
    myTriangleEdges = triangleEdges;
    myEdgeWidth = edgeWidth;
    SetToUpdate();
}

void Presentation::Compute(const Handle(PrsMgr_PresentationManager)&, const Handle(Prs3d_Presentation)& prs,
                           const Standard_Integer) {
    if (!myMesh) return;
    // Faces: flat facets (each triangle lit with its own normal), the triangles' edges on demand.
    int nodes = 0, triangles = 0;
    for (const Mesh::Face& f : myMesh->faces) {
        nodes += f.triangulation->NbNodes();
        triangles += f.triangulation->NbTriangles();
    }
    if (triangles > 0) {
        Handle(Graphic3d_ArrayOfTriangles) array = new Graphic3d_ArrayOfTriangles(nodes, triangles * 3);
        int offset = 0;
        for (const Mesh::Face& f : myMesh->faces) {
            const Handle(Poly_Triangulation)& t = f.triangulation;
            const gp_Trsf trsf = f.location.Transformation();
            for (int k = 1; k <= t->NbNodes(); ++k) array->AddVertex(t->Node(k).Transformed(trsf));
            for (int k = 1; k <= t->NbTriangles(); ++k) {
                int a, b, c;
                t->Triangle(k).Get(a, b, c);
                array->AddEdges(offset + a, offset + b, offset + c);
            }
            offset += t->NbNodes();
        }
        Graphic3d_MaterialAspect material(Graphic3d_NameOfMaterial_DEFAULT);
        material.SetColor(myColor);
        material.SetSpecularColor(Quantity_Color(0, 0, 0, Quantity_TOC_RGB));  // matte
        Handle(Graphic3d_AspectFillArea3d) aspect = new Graphic3d_AspectFillArea3d();
        aspect->SetInteriorStyle(Aspect_IS_SOLID);
        aspect->SetInteriorColor(myColor);
        aspect->SetFrontMaterial(material);
        aspect->SetBackMaterial(material);
        aspect->SetDistinguish(false);
        aspect->SetShadingModel(Graphic3d_TypeOfShadingModel_PhongFacet);  // no smoothing
        if (myTriangleEdges) {
            aspect->SetDrawEdges(true);
            aspect->SetEdgeColor(Quantity_Color(0.1, 0.1, 0.1, Quantity_TOC_RGB));
            aspect->SetEdgeWidth(myEdgeWidth);
        }
        Handle(Graphic3d_Group) group = prs->NewGroup();
        group->SetGroupPrimitivesAspect(aspect);
        group->AddPrimitiveArray(array);
    }
    // The faces not meshed (sub-shapes only were): smooth, as the object, without triangle edges.
    if (!myMesh->rest.empty()) {
        int restNodes = 0, restTriangles = 0;
        for (const Mesh::Face& f : myMesh->rest) {
            restNodes += f.triangulation->NbNodes();
            restTriangles += f.triangulation->NbTriangles();
        }
        Handle(Graphic3d_ArrayOfTriangles) array =
            new Graphic3d_ArrayOfTriangles(restNodes, restTriangles * 3, Graphic3d_ArrayFlags_VertexNormal);
        int offset = 0;
        for (const Mesh::Face& f : myMesh->rest) {
            const Handle(Poly_Triangulation)& t = f.triangulation;
            const gp_Trsf trsf = f.location.Transformation();
            // Each node's normal: the mean of its triangles' (outward).
            std::vector<gp_Vec> normals(size_t(t->NbNodes()) + 1, gp_Vec(0, 0, 0));
            std::vector<gp_Pnt> points(size_t(t->NbNodes()) + 1);
            for (int k = 1; k <= t->NbNodes(); ++k) points[size_t(k)] = t->Node(k).Transformed(trsf);
            for (int k = 1; k <= t->NbTriangles(); ++k) {
                int a, b, c;
                t->Triangle(k).Get(a, b, c);
                const gp_Vec n = gp_Vec(points[size_t(a)], points[size_t(b)]).Crossed(gp_Vec(points[size_t(a)], points[size_t(c)]));
                normals[size_t(a)] += n;
                normals[size_t(b)] += n;
                normals[size_t(c)] += n;
            }
            for (int k = 1; k <= t->NbNodes(); ++k) {
                gp_Vec n = normals[size_t(k)];
                if (n.Magnitude() > 1e-300) n.Normalize();
                else n = gp_Vec(0, 0, 1);
                array->AddVertex(points[size_t(k)], gp_Dir(n));
            }
            for (int k = 1; k <= t->NbTriangles(); ++k) {
                int a, b, c;
                t->Triangle(k).Get(a, b, c);
                array->AddEdges(offset + a, offset + b, offset + c);
            }
            offset += t->NbNodes();
        }
        Graphic3d_MaterialAspect material(Graphic3d_NameOfMaterial_DEFAULT);
        material.SetColor(myColor);
        Handle(Graphic3d_AspectFillArea3d) aspect = new Graphic3d_AspectFillArea3d();
        aspect->SetInteriorStyle(Aspect_IS_SOLID);
        aspect->SetInteriorColor(myColor);
        aspect->SetFrontMaterial(material);
        aspect->SetBackMaterial(material);
        aspect->SetDistinguish(false);
        Handle(Graphic3d_Group) group = prs->NewGroup();
        group->SetGroupPrimitivesAspect(aspect);
        group->AddPrimitiveArray(array);
    }
    // Faces left unmeshed: their edges in thick red.
    if (!myMesh->failedOutlines.empty()) {
        int points = 0;
        for (const auto& l : myMesh->failedOutlines) points += int(l.size());
        Handle(Graphic3d_ArrayOfPolylines) lines =
            new Graphic3d_ArrayOfPolylines(points, int(myMesh->failedOutlines.size()));
        for (const auto& l : myMesh->failedOutlines) {
            lines->AddBound(int(l.size()));
            for (const gp_Pnt& p : l) lines->AddVertex(p);
        }
        Handle(Graphic3d_Group) group = prs->NewGroup();
        group->SetGroupPrimitivesAspect(
            new Graphic3d_AspectLine3d(Quantity_Color(0.85, 0.05, 0.05, Quantity_TOC_RGB), Aspect_TOL_SOLID, 3));
        group->AddPrimitiveArray(lines);
    }
    // Free edges (1D): lines and their nodes.
    if (!myMesh->edges.empty()) {
        int points = 0;
        for (const auto& e : myMesh->edges) points += int(e.size());
        Handle(Graphic3d_ArrayOfPolylines) lines = new Graphic3d_ArrayOfPolylines(points, int(myMesh->edges.size()));
        Handle(Graphic3d_ArrayOfPoints) dots = new Graphic3d_ArrayOfPoints(points);
        for (const auto& e : myMesh->edges) {
            lines->AddBound(int(e.size()));
            for (const gp_Pnt& p : e) {
                lines->AddVertex(p);
                dots->AddVertex(p);
            }
        }
        Handle(Graphic3d_Group) group = prs->NewGroup();
        group->SetGroupPrimitivesAspect(new Graphic3d_AspectLine3d(myColor, Aspect_TOL_SOLID, 1.5));
        group->AddPrimitiveArray(lines);
        // The nodes with the triangle edges (issue 159): a bit bigger than the lines, so that they show.
        if (myTriangleEdges) {
            Handle(Graphic3d_Group) nodes = prs->NewGroup();
            // A filled disk a few pixels wide (Aspect_TOM_POINT ignores its size here).
            const int size = int(std::max(5.0, std::round(myEdgeWidth + 4)));
            Handle(TColStd_HArray1OfByte) bits = new TColStd_HArray1OfByte(1, ((size + 7) / 8) * size);
            bits->Init(0);
            const double r = size / 2.0;
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                    if ((x + 0.5 - r) * (x + 0.5 - r) + (y + 0.5 - r) * (y + 0.5 - r) <= r * r) {
                        const int byte = 1 + y * ((size + 7) / 8) + x / 8;
                        bits->SetValue(byte, Standard_Byte(bits->Value(byte) | (0x80 >> (x % 8))));
                    }
            nodes->SetGroupPrimitivesAspect(new Graphic3d_AspectMarker3d(
                Quantity_Color(0.1, 0.1, 0.1, Quantity_TOC_RGB), size, size, bits));
            nodes->AddPrimitiveArray(dots);
        }
    }
}

}  // namespace meshview
