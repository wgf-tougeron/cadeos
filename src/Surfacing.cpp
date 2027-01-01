// Surfacing: curves and surfaces for shaping free forms (see Surfacing.h).
#include "Surfacing.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepExtrema_ExtPF.hxx>
#include <ShapeAnalysis_Surface.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <Geom2dAPI_Interpolate.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <TColgp_HArray1OfPnt2d.hxx>
#include <gp_Pln.hxx>
#include <gp_XY.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <Extrema_ExtElC.hxx>
#include <Extrema_POnCurv.hxx>
#include <GProp_GProps.hxx>
#include <GeomLib.hxx>
#include <TopTools_ListOfShape.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt2d.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepTools_ReShape.hxx>
#include <Geom2d_Curve.hxx>
#include <GeomConvert.hxx>
#include <Geom_RectangularTrimmedSurface.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepLib.hxx>
#include <ShapeFix_Shape.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <functional>
#include <BRepAdaptor_Surface.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepOffsetAPI_MakeFilling.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <GeomLProp_SLProps.hxx>
#include <Geom_BSplineCurve.hxx>
#include <TColStd_HArray1OfBoolean.hxx>
#include <TColStd_HArray1OfReal.hxx>
#include <TColgp_Array1OfVec.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <BRepAdaptor_CompCurve.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepFill_Filling.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Tool.hxx>
#include <GeomAPI_PointsToBSplineSurface.hxx>
#include <Geom_BSplineSurface.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeFix_Solid.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Wire.hxx>
#include <algorithm>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_FindPlane.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <Geom_BezierCurve.hxx>
#include <Geom_Plane.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopoDS_Vertex.hxx>
#include <Standard_Failure.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <array>
#include <cmath>

namespace surf {
namespace {

void fail(QString* error, const QString& why) {
    if (error && error->isEmpty()) *error = why;
}

/// What a curve does at one of its ends: the point, the unit tangent pointing out of the curve, the
/// curvature vector (towards the center of curvature, length 1 / radius).
struct EndGeometry {
    gp_Pnt point;
    gp_Vec out;
    gp_Vec curvature;
};

EndGeometry endOf(const TopoDS_Edge& edge, bool last) {
    BRepAdaptor_Curve c(edge);
    const double u = last ? c.LastParameter() : c.FirstParameter();
    gp_Pnt p;
    gp_Vec d1, d2;
    c.D2(u, p, d1, d2);
    EndGeometry g;
    g.point = p;
    const double speed = d1.Magnitude();
    if (speed < 1e-15) return g;
    g.out = d1 / speed * (last ? 1.0 : -1.0);
    // (d1 x d2) x d1 / |d1|^4: the curvature vector, the same whichever way the curve runs.
    g.curvature = d1.Crossed(d2).Crossed(d1) / std::pow(speed, 4);
    return g;
}

/// The edges of a shape (an edge, a wire, a compound of them...).
std::vector<TopoDS_Edge> edgesOf(const TopoDS_Shape& shape) {
    std::vector<TopoDS_Edge> edges;
    for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) edges.push_back(TopoDS::Edge(ex.Current()));
    return edges;
}

}  // namespace

TopoDS_Shape blendCurve(const BlendEnd& first, const BlendEnd& second, QString* error) {
    const auto e1 = edgesOf(first.edge), e2 = edgesOf(second.edge);
    if (e1.size() != 1 || e2.size() != 1) return fail(error, "Give one edge on each side."), TopoDS_Shape();
    try {
        // The ends nearest to each other, unless the other one is asked.
        double best = 1e300;
        bool last1 = false, last2 = false;
        for (int a = 0; a < 2; ++a)
            for (int b = 0; b < 2; ++b) {
                const double d = endOf(e1[0], a).point.Distance(endOf(e2[0], b).point);
                if (d < best) best = d, last1 = a, last2 = b;
            }
        if (first.otherEnd) last1 = !last1;
        if (second.otherEnd) last2 = !last2;
        const EndGeometry a = endOf(e1[0], last1), b = endOf(e2[0], last2);
        const double chord = a.point.Distance(b.point);
        if (chord < 1e-9) return fail(error, "The two ends are at the same place."), TopoDS_Shape();
        if (a.out.Magnitude() < 0.5 || b.out.Magnitude() < 0.5)
            return fail(error, "An edge has no direction at its end."), TopoDS_Shape();
        // Degree 5: C'(0) = 5 (P1 - P0), C''(0) = 20 (P2 - 2 P1 + P0), and the same at the other end.
        const gp_Vec chordVec(a.point, b.point);
        auto side = [&](const EndGeometry& g, const BlendEnd& end, const gp_Vec& towards) {
            const double alpha = std::max(end.tension, 1e-6) * chord;
            std::array<gp_Pnt, 3> poles;
            poles[0] = g.point;
            if (end.continuity <= 0) {
                poles[1] = g.point.Translated(towards * 0.2);
                poles[2] = g.point.Translated(towards * 0.4);
                return poles;
            }
            poles[1] = g.point.Translated(g.out * (alpha / 5));
            if (end.continuity == 1)
                poles[2] = poles[1].Translated(g.out * (alpha / 5));
            else
                poles[2] = gp_Pnt(2 * poles[1].XYZ() - poles[0].XYZ() + g.curvature.XYZ() * (alpha * alpha / 20));
            return poles;
        };
        const auto pa = side(a, first, chordVec), pb = side(b, second, chordVec.Reversed());
        TColgp_Array1OfPnt poles(1, 6);
        poles(1) = pa[0], poles(2) = pa[1], poles(3) = pa[2];
        poles(4) = pb[2], poles(5) = pb[1], poles(6) = pb[0];
        Handle(Geom_BezierCurve) curve = new Geom_BezierCurve(poles);
        BRepBuilderAPI_MakeEdge make(curve);
        if (!make.IsDone()) return fail(error, "The curve could not be made."), TopoDS_Shape();
        return make.Edge();
    } catch (const Standard_Failure& e) {
        fail(error, QString("The curve could not be made: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

TopoDS_Shape conic(const gp_Pnt& start, const gp_Pnt& apex, const gp_Pnt& end, double rho, QString* error) {
    if (!(rho > 0 && rho < 1)) return fail(error, "Rho must be between 0 and 1 (0.5: a parabola)."), TopoDS_Shape();
    const gp_Vec u(start, apex), v(apex, end);
    if (u.Magnitude() < 1e-12 || v.Magnitude() < 1e-12 || start.Distance(end) < 1e-12)
        return fail(error, "The three points must be apart."), TopoDS_Shape();
    if (u.Crossed(v).Magnitude() < 1e-9 * u.Magnitude() * v.Magnitude())
        return fail(error, "The three points are aligned."), TopoDS_Shape();
    try {
        // A rational quadratic Bezier: its middle weight w = rho / (1 - rho) makes the conic of parameter rho.
        TColgp_Array1OfPnt poles(1, 3);
        poles(1) = start, poles(2) = apex, poles(3) = end;
        TColStd_Array1OfReal weights(1, 3);
        weights(1) = 1, weights(2) = rho / (1 - rho), weights(3) = 1;
        Handle(Geom_BezierCurve) curve = new Geom_BezierCurve(poles, weights);
        BRepBuilderAPI_MakeEdge make(curve);
        if (!make.IsDone()) return fail(error, "The curve could not be made."), TopoDS_Shape();
        return make.Edge();
    } catch (const Standard_Failure& e) {
        fail(error, QString("The curve could not be made: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

TopoDS_Shape combine(const TopoDS_Shape& first, std::optional<gp_Dir> firstDirection, const TopoDS_Shape& second,
                     std::optional<gp_Dir> secondDirection, QString* error) {
    try {
        Bnd_Box box;
        BRepBndLib::Add(first, box);
        BRepBndLib::Add(second, box);
        if (box.IsVoid()) return fail(error, "Give the two curves."), TopoDS_Shape();
        const double size = std::sqrt(box.SquareExtent()) * 4 + 1;
        auto pushed = [&](const TopoDS_Shape& curve, std::optional<gp_Dir> direction, int which) -> TopoDS_Shape {
            if (!direction) {
                BRepBuilderAPI_FindPlane plane(curve, 1e-6 * size);
                if (!plane.Found()) {
                    fail(error, QString("Curve %1 is not flat: give its direction.").arg(which));
                    return TopoDS_Shape();
                }
                direction = plane.Plane()->Axis().Direction();
            }
            gp_Trsf back;
            back.SetTranslation(gp_Vec(*direction) * -size);
            const TopoDS_Shape start = BRepBuilderAPI_Transform(curve, back, true).Shape();
            BRepPrimAPI_MakePrism prism(start, gp_Vec(*direction) * (2 * size));
            if (!prism.IsDone()) {
                fail(error, QString("Curve %1 could not be pushed along its direction.").arg(which));
                return TopoDS_Shape();
            }
            return prism.Shape();
        };
        const TopoDS_Shape a = pushed(first, firstDirection, 1);
        if (a.IsNull()) return TopoDS_Shape();
        const TopoDS_Shape b = pushed(second, secondDirection, 2);
        if (b.IsNull()) return TopoDS_Shape();
        BRepAlgoAPI_Section section(a, b, false);
        section.Approximation(true);
        section.ComputePCurveOn1(false);
        section.Build();
        if (!section.IsDone()) return fail(error, "The two views could not be combined."), TopoDS_Shape();
        Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
        for (TopExp_Explorer ex(section.Shape(), TopAbs_EDGE); ex.More(); ex.Next()) edges->Append(ex.Current());
        if (edges->IsEmpty())
            return fail(error, "The two views have no curve in common (do they overlap along their directions?)."),
                   TopoDS_Shape();
        Handle(TopTools_HSequenceOfShape) wires;
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6 * size, false, wires);
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (int i = 1; i <= wires->Length(); ++i) {
            // A wire of one edge: that edge.
            int count = 0;
            TopoDS_Shape lone;
            for (TopoDS_Iterator it(wires->Value(i)); it.More(); it.Next()) ++count, lone = it.Value();
            builder.Add(all, count == 1 ? lone : wires->Value(i));
        }
        if (wires->Length() == 1) return TopoDS_Iterator(all).Value();
        return all;
    } catch (const Standard_Failure& e) {
        fail(error, QString("The two views could not be combined: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Sweep through sections -------------------------------------------------------------------------------

namespace {

/// Edges (an edge, a wire, a compound...) joined end to end into wires.
std::vector<TopoDS_Wire> wiresOf(const TopoDS_Shape& shape, double tolerance) {
    std::vector<TopoDS_Wire> wires;
    Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
    for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) edges->Append(ex.Current());
    if (edges->IsEmpty()) return wires;
    Handle(TopTools_HSequenceOfShape) joined;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, tolerance, false, joined);
    for (int i = 1; i <= joined->Length(); ++i) wires.push_back(TopoDS::Wire(joined->Value(i)));
    return wires;
}

/// A curve (edges joined into one wire) walked by its relative length s in [0, 1].
class Spine {
public:
    bool init(const TopoDS_Wire& wire) {
        myCurve.Initialize(wire, false);
        const int n = 2000;
        myParams.resize(n + 1);
        myLengths.resize(n + 1);
        const double a = myCurve.FirstParameter(), b = myCurve.LastParameter();
        gp_Pnt previous = myCurve.Value(a);
        for (int i = 0; i <= n; ++i) {
            myParams[i] = a + (b - a) * i / n;
            const gp_Pnt q = myCurve.Value(myParams[i]);
            myLengths[i] = i == 0 ? 0 : myLengths[i - 1] + q.Distance(previous);
            previous = q;
        }
        myTotal = myLengths.back();
        myClosed = myCurve.Value(a).Distance(myCurve.Value(b)) < 1e-7 * std::max(myTotal, 1e-9);
        return myTotal > 1e-12;
    }
    double length() const { return myTotal; }
    bool closed() const { return myClosed; }
    double paramAt(double s) const {
        const double l = std::clamp(s, 0.0, 1.0) * myTotal;
        const auto it = std::lower_bound(myLengths.begin(), myLengths.end(), l);
        const size_t i = std::clamp<size_t>(it - myLengths.begin(), 1, myLengths.size() - 1);
        const double l0 = myLengths[i - 1], l1 = myLengths[i];
        const double f = l1 > l0 ? (l - l0) / (l1 - l0) : 0;
        return myParams[i - 1] + f * (myParams[i] - myParams[i - 1]);
    }
    gp_Pnt point(double s) const { return myCurve.Value(paramAt(s)); }
    void eval(double s, gp_Pnt& p, gp_Vec& tangent) const {
        gp_Vec d1;
        myCurve.D1(paramAt(s), p, d1);
        if (d1.Magnitude() < 1e-15) {  // (a stationary point: the chord around it)
            const double h = 1e-4;
            d1 = gp_Vec(myCurve.Value(paramAt(std::max(0.0, s - h))), myCurve.Value(paramAt(std::min(1.0, s + h))));
        }
        tangent = d1.Magnitude() > 1e-15 ? d1.Normalized() : gp_Vec(0, 0, 1);
    }
    /// The relative length of the point of the curve nearest to q.
    double project(const gp_Pnt& q) const {
        const int n = 400;
        int best = 0;
        double bestD = 1e300;
        for (int i = 0; i <= n; ++i) {
            const double d = point(double(i) / n).SquareDistance(q);
            if (d < bestD) bestD = d, best = i;
        }
        double lo = std::max(0.0, (best - 1.0) / n), hi = std::min(1.0, (best + 1.0) / n);
        for (int k = 0; k < 60; ++k) {  // golden section
            const double m1 = lo + (hi - lo) * 0.382, m2 = lo + (hi - lo) * 0.618;
            if (point(m1).SquareDistance(q) < point(m2).SquareDistance(q)) hi = m2;
            else lo = m1;
        }
        return (lo + hi) / 2;
    }

private:
    BRepAdaptor_CompCurve myCurve;
    std::vector<double> myParams, myLengths;
    double myTotal = 0;
    bool myClosed = false;
};

/// The samples of one profile: wires, each a list of edges, each M points (in the wire's order).
using EdgeSamples = std::vector<gp_XYZ>;
using WireSamples = std::vector<EdgeSamples>;
using ProfileSamples = std::vector<WireSamples>;

WireSamples sampleWire(const TopoDS_Wire& wire, int m) {
    std::vector<TopoDS_Edge> list;
    for (BRepTools_WireExplorer ex(wire); ex.More(); ex.Next())
        if (!BRep_Tool::Degenerated(ex.Current())) list.push_back(ex.Current());
    // A wire of one closed edge (a circle...): two halves, so that the surfaces close on each other.
    const int pieces = list.size() == 1 && BRep_Tool::IsClosed(wire) ? 2 : 1;
    WireSamples edges;
    for (const TopoDS_Edge& e : list) {
        BRepAdaptor_Curve c(e);
        const bool reversed = e.Orientation() == TopAbs_REVERSED;
        for (int piece = 0; piece < pieces; ++piece) {
            EdgeSamples pts(m);
            for (int j = 0; j < m; ++j) {
                const double f = (piece + double(j) / (m - 1)) / pieces;
                const double u = reversed ? c.LastParameter() + (c.FirstParameter() - c.LastParameter()) * f
                                          : c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * f;
                pts[j] = c.Value(u).XYZ();
            }
            edges.push_back(std::move(pts));
        }
    }
    return edges;
}

/// A wire's samples started at another edge (closed wires) and / or run backwards.
WireSamples rearranged(const WireSamples& w, int shift, bool backwards) {
    WireSamples out;
    const int n = int(w.size());
    for (int k = 0; k < n; ++k) {
        const int i = backwards ? ((shift - k) % n + n) % n : (shift + k) % n;
        EdgeSamples e = w[i];
        if (backwards) std::reverse(e.begin(), e.end());
        out.push_back(std::move(e));
    }
    return out;
}

double distance2(const WireSamples& a, const WireSamples& b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; j < a[i].size(); ++j) sum += (a[i][j] - b[i][j]).SquareModulus();
    return sum;
}

/// A frame along the path: origin, the section's axes (x, y) and the path's tangent (z).
struct Frame {
    gp_Pnt o;
    gp_Vec x, y, z;
    double width = 1;  // the distance to the guide across the path (touching it)
};

/// Second derivatives of the natural cubic spline through (t[i], v[i]).
std::vector<double> splineSecond(const std::vector<double>& t, const std::vector<double>& v) {
    const size_t n = t.size();
    std::vector<double> m(n, 0.0);
    if (n < 3) return m;
    std::vector<double> a(n, 0.0), b(n, 0.0), c(n, 0.0), d(n, 0.0);
    for (size_t i = 1; i + 1 < n; ++i) {
        const double h0 = t[i] - t[i - 1], h1 = t[i + 1] - t[i];
        a[i] = h0, b[i] = 2 * (h0 + h1), c[i] = h1;
        d[i] = 6 * ((v[i + 1] - v[i]) / h1 - (v[i] - v[i - 1]) / h0);
    }
    for (size_t i = 2; i + 1 < n; ++i) {  // Thomas algorithm on rows 1..n-2
        const double w = a[i] / b[i - 1];
        b[i] -= w * c[i - 1];
        d[i] -= w * d[i - 1];
    }
    for (size_t i = n - 2; i >= 1; --i) {
        m[i] = (d[i] - c[i] * m[i + 1]) / b[i];
        if (i == 1) break;
    }
    return m;
}

double splineAt(const std::vector<double>& t, const std::vector<double>& v, const std::vector<double>& m, double x) {
    const size_t n = t.size();
    if (n == 1 || x <= t.front()) return v.front();
    if (x >= t.back()) return v.back();
    size_t i = 1;
    while (i < n - 1 && t[i] < x) ++i;
    const double h = t[i] - t[i - 1];
    const double A = (t[i] - x) / h, B = (x - t[i - 1]) / h;
    return A * v[i - 1] + B * v[i] + ((A * A * A - A) * m[i - 1] + (B * B * B - B) * m[i]) * h * h / 6;
}

TopoDS_Face capOf(const std::vector<TopoDS_Wire>& wires) {
    // The outer wire: the biggest one; the others are holes.
    size_t outer = 0;
    double biggest = -1;
    for (size_t i = 0; i < wires.size(); ++i) {
        Bnd_Box box;
        BRepBndLib::Add(wires[i], box);
        const double d = box.IsVoid() ? 0 : box.SquareExtent();
        if (d > biggest) biggest = d, outer = i;
    }
    TopoDS_Face face;
    BRepBuilderAPI_MakeFace planar(wires[outer], true);
    if (planar.IsDone()) {
        for (size_t i = 0; i < wires.size(); ++i)
            if (i != outer) planar.Add(wires[i]);
        face = planar.Face();
    } else {
        BRepFill_Filling filling;
        for (TopExp_Explorer ex(wires[outer], TopAbs_EDGE); ex.More(); ex.Next())
            filling.Add(TopoDS::Edge(ex.Current()), GeomAbs_C0);
        filling.Build();
        if (!filling.IsDone()) return TopoDS_Face();
        face = filling.Face();
    }
    ShapeFix_Face fix(face);
    fix.Perform();
    return fix.Face();
}

}  // namespace

TopoDS_Shape sweep(const SweepSpec& spec, QString* error) {
    try {
        if (spec.profiles.empty()) return fail(error, "Give the profiles."), TopoDS_Shape();
        Bnd_Box box;
        for (const TopoDS_Shape& s : spec.profiles) BRepBndLib::Add(s, box);
        BRepBndLib::Add(spec.path, box);
        if (box.IsVoid()) return fail(error, "Give the profiles and the path."), TopoDS_Shape();
        const double size = std::sqrt(box.SquareExtent());
        const double tolerance = 1e-6 * size;

        const auto pathWires = wiresOf(spec.path, 1e-5 * size);
        if (pathWires.size() != 1) return fail(error, "The path must be connected edges (one wire)."), TopoDS_Shape();
        Spine path;
        if (!path.init(pathWires.front())) return fail(error, "The path has no length."), TopoDS_Shape();
        Spine guide;
        const bool guided = !spec.guide.IsNull();
        if (guided) {
            const auto gw = wiresOf(spec.guide, 1e-5 * size);
            if (gw.size() != 1 || !guide.init(gw.front()))
                return fail(error, "The guide must be connected edges (one wire)."), TopoDS_Shape();
        }

        // Rotation-minimizing frames along the path (double reflection), on a fine grid.
        const int nf = 1000;
        std::vector<gp_Pnt> fp(nf + 1);
        std::vector<gp_Vec> ft(nf + 1), fr(nf + 1);
        for (int i = 0; i <= nf; ++i) path.eval(double(i) / nf, fp[i], ft[i]);
        {
            gp_Vec a = std::abs(ft[0].Z()) < 0.9 ? gp_Vec(0, 0, 1) : gp_Vec(1, 0, 0);
            fr[0] = (a - ft[0] * a.Dot(ft[0])).Normalized();
            for (int i = 0; i < nf; ++i) {
                const gp_Vec v1(fp[i], fp[i + 1]);
                const double c1 = v1.SquareMagnitude();
                gp_Vec rL = fr[i], tL = ft[i];
                if (c1 > 1e-30) {
                    rL = fr[i] - v1 * (2 / c1 * v1.Dot(fr[i]));
                    tL = ft[i] - v1 * (2 / c1 * v1.Dot(ft[i]));
                }
                const gp_Vec v2 = ft[i + 1] - tL;
                const double c2 = v2.SquareMagnitude();
                gp_Vec r = c2 > 1e-30 ? rL - v2 * (2 / c2 * v2.Dot(rL)) : rL;
                r = r - ft[i + 1] * r.Dot(ft[i + 1]);
                fr[i + 1] = r.Magnitude() > 1e-12 ? r.Normalized() : fr[i];
            }
        }
        // The guide's point in the plane normal to the path at s (the nearest crossing to the last one).
        double lastGuide = 0;
        std::vector<gp_Pnt> guideSamples;
        if (guided)
            for (int i = 0; i <= 400; ++i) guideSamples.push_back(guide.point(i / 400.0));
        auto guidePoint = [&](const gp_Pnt& o, const gp_Vec& t, double s) -> gp_Pnt {
            auto f = [&](double g) { return gp_Vec(o, guide.point(g)).Dot(t); };
            int bestI = -1;
            double bestGap = 1e300;
            for (int i = 0; i < 400; ++i) {
                const double f0 = gp_Vec(o, guideSamples[i]).Dot(t), f1 = gp_Vec(o, guideSamples[i + 1]).Dot(t);
                if ((f0 <= 0 && f1 >= 0) || (f0 >= 0 && f1 <= 0)) {
                    const double gap = std::abs((i + 0.5) / 400.0 - lastGuide);
                    if (gap < bestGap) bestGap = gap, bestI = i;
                }
            }
            double g = s;  // (no crossing: the same relative length)
            if (bestI >= 0) {
                double lo = bestI / 400.0, hi = (bestI + 1) / 400.0;
                const bool rising = f(lo) < f(hi);
                for (int k = 0; k < 50; ++k) {
                    const double mid = (lo + hi) / 2;
                    if ((f(mid) < 0) == rising) lo = mid;
                    else hi = mid;
                }
                g = (lo + hi) / 2;
            }
            lastGuide = g;
            return guide.point(g);
        };
        // (at: the guide's point to use there, when known: a profile's own point on the guide)
        auto frameAt = [&](double s, std::optional<gp_Pnt> at = std::nullopt) {
            Frame fr0;
            path.eval(s, fr0.o, fr0.z);
            if (guided && spec.touchGuide) {
                // Two rails: the section's x axis goes from the path straight to the guide (the chord), so that the
                // profile's point on the guide stays on it all along; z the path's tangent made square to it. The rails
                // matched by their relative lengths: their ends together.
                const gp_Vec chord(fr0.o, at ? *at : guide.point(s));
                if (chord.Magnitude() > 1e-9 * size) {
                    fr0.width = chord.Magnitude();
                    fr0.x = chord / fr0.width;
                    gp_Vec z = fr0.z - fr0.x * fr0.z.Dot(fr0.x);
                    fr0.z = z.Magnitude() > 1e-12 ? z.Normalized() : fr0.z;
                    fr0.y = fr0.z.Crossed(fr0.x);
                    return fr0;
                }
            }
            if (spec.keepOrientation && !guided) {
                fr0.x = gp_Vec(1, 0, 0), fr0.y = gp_Vec(0, 1, 0), fr0.z = gp_Vec(0, 0, 1);
                return fr0;
            }
            const double k = std::clamp(s, 0.0, 1.0) * nf;
            const int i = std::min(int(k), nf - 1);
            gp_Vec r = fr[i] * (i + 1 - k) + fr[i + 1] * (k - i);
            if (guided) {
                const gp_Vec toGuide(fr0.o, guidePoint(fr0.o, fr0.z, s));
                const gp_Vec across = toGuide - fr0.z * toGuide.Dot(fr0.z);
                if (across.Magnitude() > 1e-9 * size) r = across, fr0.width = across.Magnitude();
            }
            r = r - fr0.z * r.Dot(fr0.z);
            fr0.x = r.Magnitude() > 1e-12 ? r.Normalized() : gp_Vec(1, 0, 0);
            fr0.y = fr0.z.Crossed(fr0.x);
            return fr0;
        };

        // The profiles: their wires sampled, their place along the path, in the frame there.
        const int m = 24;
        struct Profile {
            double s = 0;
            ProfileSamples local;
            bool closedWires = false;
        };
        std::vector<Profile> profiles;
        bool solid = true;
        for (const TopoDS_Shape& shape : spec.profiles) {
            std::vector<TopoDS_Wire> wires;
            TopExp_Explorer faces(shape, TopAbs_FACE);
            if (faces.More()) {
                const TopoDS_Face face = TopoDS::Face(faces.Current());
                faces.Next();
                if (faces.More()) return fail(error, "A profile has several faces: give one face each."), TopoDS_Shape();
                const TopoDS_Wire outer = BRepTools::OuterWire(face);
                wires.push_back(outer);
                for (TopExp_Explorer wx(face, TopAbs_WIRE); wx.More(); wx.Next())
                    if (!wx.Current().IsSame(outer)) wires.push_back(TopoDS::Wire(wx.Current()));
            } else {
                solid = false;
                wires = wiresOf(shape, 1e-5 * size);
            }
            if (wires.empty()) return fail(error, "A profile has no edge."), TopoDS_Shape();
            BRepExtrema_DistShapeShape nearest(shape, pathWires.front());
            if (!nearest.IsDone() || nearest.NbSolution() < 1)
                return fail(error, "A profile could not be placed on the path."), TopoDS_Shape();
            Profile pr;
            pr.s = path.project(nearest.PointOnShape2(1));
            lastGuide = pr.s;
            // (two rails: the guide's point the profile itself touches)
            std::optional<gp_Pnt> onGuide;
            if (guided && spec.touchGuide) {
                BRepExtrema_DistShapeShape touch(shape, spec.guide);
                if (touch.IsDone() && touch.NbSolution() > 0) onGuide = touch.PointOnShape2(1);
            }
            const Frame f = frameAt(pr.s, onGuide);
            for (const TopoDS_Wire& w : wires) {
                WireSamples ws = sampleWire(w, m);
                for (EdgeSamples& e : ws)
                    for (gp_XYZ& q : e) {
                        const gp_Vec d(f.o, gp_Pnt(q));
                        gp_XYZ l(d.Dot(f.x), d.Dot(f.y), d.Dot(f.z));
                        if (guided && spec.touchGuide) {
                            l.SetX(l.X() / f.width);
                            if (!spec.widthOnly) l.SetY(l.Y() / f.width), l.SetZ(l.Z() / f.width);
                        }
                        q = l;
                    }
                pr.local.push_back(std::move(ws));
            }
            pr.closedWires = BRep_Tool::IsClosed(wires.front());
            profiles.push_back(std::move(pr));
        }
        std::stable_sort(profiles.begin(), profiles.end(), [](const Profile& a, const Profile& b) { return a.s < b.s; });
        for (size_t i = 1; i < profiles.size(); ++i) {
            ProfileSamples& now = profiles[i].local;
            const ProfileSamples& before = profiles[i - 1].local;
            if (now.size() != before.size())
                return fail(error, "The profiles must be alike: as many wires each."), TopoDS_Shape();
            if (profiles[i].s - profiles[i - 1].s < 1e-6)
                return fail(error, "Two profiles are at the same place on the path."), TopoDS_Shape();
            for (size_t w = 0; w < now.size(); ++w) {
                if (now[w].size() != before[w].size())
                    return fail(error, "The profiles must be alike: as many edges in each wire."), TopoDS_Shape();
                // The same start and direction as the profile before (closed wires: any edge may start).
                const int n = int(now[w].size());
                const bool closed = profiles[i].closedWires;
                WireSamples best = now[w];
                double bestD = distance2(now[w], before[w]);
                for (int shift = 0; shift < (closed ? n : 1); ++shift)
                    for (int back = 0; back < 2; ++back) {
                        if (!closed && back && shift) continue;
                        WireSamples c = rearranged(now[w], back ? (closed ? shift : n - 1) : shift, back);
                        const double d = distance2(c, before[w]);
                        if (d < bestD - 1e-12) bestD = d, best = std::move(c);
                    }
                now[w] = std::move(best);
            }
        }

        // The stations: evenly along the path, plus the profiles' own places.
        const int sections = std::clamp(spec.sections, 4, 1000);
        std::vector<double> stations;
        for (int i = 0; i <= sections; ++i) stations.push_back(double(i) / sections);
        for (const Profile& pr : profiles) {
            auto it = std::min_element(stations.begin(), stations.end(),
                                       [&](double a, double b) { return std::abs(a - pr.s) < std::abs(b - pr.s); });
            if (std::abs(*it - pr.s) < 0.5 / sections && it != stations.begin() && it + 1 != stations.end()) *it = pr.s;
            else stations.push_back(pr.s);
        }
        std::sort(stations.begin(), stations.end());
        stations.erase(std::unique(stations.begin(), stations.end(), [](double a, double b) { return b - a < 1e-9; }),
                       stations.end());

        // Each sample's coordinates blended from profile to profile (a cubic spline through them).
        std::vector<double> knots;
        for (const Profile& pr : profiles) knots.push_back(pr.s);
        const ProfileSamples& shapeOf = profiles.front().local;
        struct Series {
            std::vector<double> v[3], m[3];
        };
        std::vector<std::vector<std::vector<Series>>> series(shapeOf.size());
        for (size_t w = 0; w < shapeOf.size(); ++w) {
            series[w].resize(shapeOf[w].size());
            for (size_t e = 0; e < shapeOf[w].size(); ++e) {
                series[w][e].resize(m);
                for (int j = 0; j < m; ++j) {
                    Series& sr = series[w][e][j];
                    for (int c = 0; c < 3; ++c) {
                        for (const Profile& pr : profiles) sr.v[c].push_back(pr.local[w][e][j].Coord(c + 1));
                        sr.m[c] = splineSecond(knots, sr.v[c]);
                    }
                }
            }
        }

        // The sections placed, then skinned: one surface per edge of the profiles.
        const int ns = int(stations.size());
        std::vector<Frame> frames;
        lastGuide = 0;
        for (double s : stations) frames.push_back(frameAt(s));
        BRepBuilderAPI_Sewing sewing(1e-4 * size);
        int faceCount = 0;
        for (size_t w = 0; w < shapeOf.size(); ++w)
            for (size_t e = 0; e < shapeOf[w].size(); ++e) {
                TColgp_Array2OfPnt grid(1, ns, 1, m);
                for (int k = 0; k < ns; ++k) {
                    const double s = stations[k];
                    const Frame& f = frames[k];
                    const double scale = 1 + (spec.endScale - 1) * s;
                    const double turn = spec.turnDeg * M_PI / 180 * s;
                    const double wide = guided && spec.touchGuide ? f.width : 1;
                    const double deep = guided && spec.touchGuide && !spec.widthOnly ? f.width : 1;
                    for (int j = 0; j < m; ++j) {
                        const Series& sr = series[w][e][j];
                        double l[3];
                        for (int c = 0; c < 3; ++c) l[c] = splineAt(knots, sr.v[c], sr.m[c], s);
                        const double x = l[0] * wide * scale, y = l[1] * deep * scale, z = l[2] * deep * scale;
                        const double xc = x * std::cos(turn) - y * std::sin(turn);
                        const double yc = x * std::sin(turn) + y * std::cos(turn);
                        grid(k + 1, j + 1) = f.o.Translated(f.x * xc + f.y * yc + f.z * z);
                    }
                }
                Handle(Geom_BSplineSurface) surface;
                GeomAPI_PointsToBSplineSurface approx(grid, 3, 8, GeomAbs_C2, 1e-5 * size);
                if (approx.IsDone()) surface = approx.Surface();
                else {
                    GeomAPI_PointsToBSplineSurface exact;
                    exact.Interpolate(grid);
                    if (exact.IsDone()) surface = exact.Surface();
                }
                if (surface.IsNull()) return fail(error, "A surface of the sweep could not be made."), TopoDS_Shape();
                BRepBuilderAPI_MakeFace face(surface, tolerance);
                if (!face.IsDone()) return fail(error, "A face of the sweep could not be made."), TopoDS_Shape();
                sewing.Add(face.Face());
                ++faceCount;
            }
        sewing.Perform();
        TopoDS_Shape result = sewing.SewedShape();
        if (faceCount == 1 && !solid) {
            TopExp_Explorer one(result, TopAbs_FACE);
            if (one.More()) return one.Current();
        }
        if (!solid || path.closed()) return result;
        // Faces swept: closed at both ends into a solid.
        ShapeAnalysis_FreeBounds bounds(result, 1e-4 * size, false, false);
        std::vector<TopoDS_Wire> start, end;
        const gp_Pnt first = path.point(0), last = path.point(1);
        for (TopExp_Explorer wx(bounds.GetClosedWires(), TopAbs_WIRE); wx.More(); wx.Next()) {
            const TopoDS_Wire wire = TopoDS::Wire(wx.Current());
            Bnd_Box wb;
            BRepBndLib::Add(wire, wb);
            double x0, y0, z0, x1, y1, z1;
            wb.Get(x0, y0, z0, x1, y1, z1);
            const gp_Pnt c((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
            (c.Distance(first) <= c.Distance(last) ? start : end).push_back(wire);
        }
        if (start.empty() || end.empty()) return result;
        BRepBuilderAPI_Sewing closing(1e-4 * size);
        closing.Add(result);
        for (const auto* group : {&start, &end}) {
            const TopoDS_Face cap = capOf(*group);
            if (cap.IsNull()) return result;
            closing.Add(cap);
        }
        closing.Perform();
        TopoDS_Shell shell;
        for (TopExp_Explorer sx(closing.SewedShape(), TopAbs_SHELL); sx.More(); sx.Next())
            if (shell.IsNull()) shell = TopoDS::Shell(sx.Current());
        if (shell.IsNull()) return closing.SewedShape();
        BRepBuilderAPI_MakeSolid makeSolid(shell);
        if (!makeSolid.IsDone()) return closing.SewedShape();
        ShapeFix_Solid fix(makeSolid.Solid());
        fix.Perform();
        return fix.Solid();
    } catch (const Standard_Failure& e) {
        fail(error, QString("The sweep failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Boundary surface, tangent loft ------------------------------------------------------------------------

TopoDS_Shape boundarySurface(const std::vector<TopoDS_Shape>& edges, const std::vector<TopoDS_Shape>& supports,
                             int continuity, const std::vector<TopoDS_Shape>& through, int detail, QString* report,
                             QString* warning, QString* error) {
    if (edges.empty()) return fail(error, "Give the edges of a closed contour."), TopoDS_Shape();
    try {
        detail = std::clamp(detail, 1, 5);
        // (degree, points on the curves, iterations, max degree, max segments) by detail
        const int points[] = {8, 12, 16, 24, 32}, iterations[] = {1, 2, 2, 3, 4}, segments[] = {5, 7, 9, 12, 16};
        BRepOffsetAPI_MakeFilling filling(3, points[detail - 1], iterations[detail - 1], false, 1e-5, 1e-4, 1e-2, 0.1,
                                          8, segments[detail - 1]);
        const GeomAbs_Shape wanted = continuity >= 2 ? GeomAbs_G2 : continuity == 1 ? GeomAbs_G1 : GeomAbs_C0;
        int joined = 0;
        for (size_t i = 0; i < edges.size(); ++i)
            for (TopExp_Explorer ex(edges[i], TopAbs_EDGE); ex.More(); ex.Next()) {
                const TopoDS_Edge e = TopoDS::Edge(ex.Current());
                if (BRep_Tool::Degenerated(e)) continue;
                const TopoDS_Shape& support = i < supports.size() ? supports[i] : TopoDS_Shape();
                if (!support.IsNull() && support.ShapeType() == TopAbs_FACE && wanted != GeomAbs_C0) {
                    filling.Add(e, TopoDS::Face(support), wanted, true);
                    ++joined;
                } else
                    filling.Add(e, GeomAbs_C0, true);
            }
        for (const TopoDS_Shape& s : through) {
            if (s.ShapeType() == TopAbs_VERTEX) filling.Add(BRep_Tool::Pnt(TopoDS::Vertex(s)));
            else
                for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next())
                    filling.Add(TopoDS::Edge(ex.Current()), GeomAbs_C0, false);
        }
        filling.Build();
        if (!filling.IsDone()) return fail(error, "The contour could not be filled (is it closed?)."), TopoDS_Shape();
        TopoDS_Shape face;
        for (TopExp_Explorer fx(filling.Shape(), TopAbs_FACE); fx.More(); fx.Next())
            if (face.IsNull()) face = fx.Current();
        if (face.IsNull()) return fail(error, "The contour could not be filled."), TopoDS_Shape();
        if (report) {
            QStringList parts;
            parts << QString("gap %1").arg(filling.G0Error(), 0, 'g', 2);
            if (joined && wanted != GeomAbs_C0) parts << QString("angle %1°").arg(filling.G1Error() * 180 / M_PI, 0, 'g', 2);
            if (joined && wanted == GeomAbs_G2) parts << QString("curvature %1").arg(filling.G2Error(), 0, 'g', 2);
            if (!joined && wanted != GeomAbs_C0) parts << "no edge on a face: joined only";
            *report = parts.join(", ");
        }
        if (warning && joined && wanted != GeomAbs_C0) {
            // The faces' curvature along the contour, to compare the curvature error with.
            double curvature = 0;
            if (wanted == GeomAbs_G2)
                for (size_t i = 0; i < supports.size(); ++i)
                    if (!supports[i].IsNull() && supports[i].ShapeType() == TopAbs_FACE) {
                        BRepAdaptor_Surface s(TopoDS::Face(supports[i]));
                        BRepLProp_SLProps props(s, (s.FirstUParameter() + s.LastUParameter()) / 2,
                                                (s.FirstVParameter() + s.LastVParameter()) / 2, 2, 1e-9);
                        if (props.IsCurvatureDefined())
                            curvature = std::max({curvature, std::abs(props.MaxCurvature()), std::abs(props.MinCurvature())});
                    }
            const double angle = filling.G1Error() * 180 / M_PI;
            if (angle > 1)
                *warning = QString("Not tangent everywhere (up to %1°): the contour may be too steep for one surface "
                                   "over it; add a point inside, or split the contour.").arg(angle, 0, 'f', 1);
            else if (wanted == GeomAbs_G2 && curvature > 0 && filling.G2Error() > 0.1 * curvature)
                *warning = QString("Tangent, but the curvature is not matched (off by %1 for %2): G2 is not reached.")
                               .arg(filling.G2Error(), 0, 'g', 2).arg(curvature, 0, 'g', 2);
        }
        return face;
    } catch (const Standard_Failure& e) {
        fail(error, QString("The contour could not be filled (%1)%2.")
                        .arg(e.GetMessageString(), continuity > 0 ? ": try G0, or a point inside" : ""));
    }
    return TopoDS_Shape();
}

TopoDS_Shape tangentLoft(const std::vector<TopoDS_Shape>& profileShapes, const TopoDS_Shape& startFace,
                         const TopoDS_Shape& endFace, QString* error) {
    if (profileShapes.size() < 2) return fail(error, "Give two profiles or more."), TopoDS_Shape();
    try {
        Bnd_Box box;
        for (const TopoDS_Shape& s : profileShapes) BRepBndLib::Add(s, box);
        const double size = std::sqrt(box.SquareExtent());
        const int m = 24;
        std::vector<WireSamples> profiles;
        bool closed = false;
        for (const TopoDS_Shape& s : profileShapes) {
            const auto wires = wiresOf(s, 1e-5 * size);
            if (wires.size() != 1) return fail(error, "Each profile must be connected edges (one wire)."), TopoDS_Shape();
            closed = BRep_Tool::IsClosed(wires.front());
            profiles.push_back(sampleWire(wires.front(), m));
        }
        for (size_t i = 1; i < profiles.size(); ++i) {  // alike, started and run like the one before
            if (profiles[i].size() != profiles[i - 1].size())
                return fail(error, "The profiles must be alike: as many edges each."), TopoDS_Shape();
            const int n = int(profiles[i].size());
            WireSamples best = profiles[i];
            double bestD = distance2(profiles[i], profiles[i - 1]);
            for (int shift = 0; shift < (closed ? n : 1); ++shift)
                for (int back = 0; back < 2; ++back) {
                    WireSamples c = rearranged(profiles[i], back ? (closed ? shift : n - 1) : shift, back);
                    const double d = distance2(c, profiles[i - 1]);
                    if (d < bestD - 1e-12) bestD = d, best = std::move(c);
                }
            profiles[i] = std::move(best);
        }
        // Common parameters: the mean distances from profile to profile.
        const size_t np = profiles.size(), ne = profiles.front().size();
        std::vector<double> t(np, 0.0);
        for (size_t i = 1; i < np; ++i) {
            double sum = 0;
            int count = 0;
            for (size_t e = 0; e < ne; ++e)
                for (int j = 0; j < m; ++j, ++count) sum += (profiles[i][e][j] - profiles[i - 1][e][j]).Modulus();
            t[i] = t[i - 1] + std::max(sum / count, 1e-9 * size);
        }
        for (double& x : t) x /= t.back();
        // The way the surface leaves a profile lying along a face: in its tangent plane, square to the profile,
        // towards the next profile.
        auto tangentAt = [&](const TopoDS_Shape& faceShape, const gp_XYZ& p, const gp_XYZ& along, const gp_XYZ& next,
                             double scale, gp_Vec& out) {
            Handle(Geom_Surface) surface = BRep_Tool::Surface(TopoDS::Face(faceShape));
            GeomAPI_ProjectPointOnSurf on(gp_Pnt(p), surface);
            if (on.NbPoints() == 0) return false;
            double u, v;
            on.LowerDistanceParameters(u, v);
            GeomLProp_SLProps props(surface, u, v, 1, 1e-9);
            if (!props.IsNormalDefined()) return false;
            gp_Vec w = gp_Vec(props.Normal()).Crossed(gp_Vec(along));
            if (w.Magnitude() < 1e-12) return false;
            w.Normalize();
            if (w.Dot(gp_Vec(next - p)) < 0) w.Reverse();
            out = w * scale;
            return true;
        };
        // The stations: dense, the profiles' own places among them.
        std::vector<double> stations;
        const int ns0 = std::max(30, int(10 * np));
        for (int k = 0; k <= ns0; ++k) stations.push_back(double(k) / ns0);
        for (double x : t) stations.push_back(x);
        std::sort(stations.begin(), stations.end());
        stations.erase(std::unique(stations.begin(), stations.end(), [](double a, double b) { return b - a < 1e-7; }),
                       stations.end());
        BRepBuilderAPI_Sewing sewing(1e-4 * size);
        int faces = 0;
        for (size_t e = 0; e < ne; ++e) {
            TColgp_Array2OfPnt grid(1, int(stations.size()), 1, m);
            for (int j = 0; j < m; ++j) {
                Handle(TColgp_HArray1OfPnt) pts = new TColgp_HArray1OfPnt(1, int(np));
                Handle(TColStd_HArray1OfReal) params = new TColStd_HArray1OfReal(1, int(np));
                for (size_t i = 0; i < np; ++i) pts->SetValue(int(i) + 1, gp_Pnt(profiles[i][e][j])), params->SetValue(int(i) + 1, t[i]);
                GeomAPI_Interpolate interpolate(pts, params, false, 1e-9 * size);
                TColgp_Array1OfVec tangents(1, int(np));
                Handle(TColStd_HArray1OfBoolean) flags = new TColStd_HArray1OfBoolean(1, int(np));
                for (int i = 1; i <= int(np); ++i) tangents(i) = gp_Vec(0, 0, 0), flags->SetValue(i, false);
                auto along = [&](size_t i) {
                    const EdgeSamples& es = profiles[i][e];
                    return j == 0 ? es[1] - es[0] : j == m - 1 ? es[m - 1] - es[m - 2] : es[j + 1] - es[j - 1];
                };
                bool any = false;
                gp_Vec w;
                if (!startFace.IsNull() &&
                    tangentAt(startFace, profiles[0][e][j], along(0), profiles[1][e][j],
                              (profiles[1][e][j] - profiles[0][e][j]).Modulus() / (t[1] - t[0]), w))
                    tangents(1) = w, flags->SetValue(1, true), any = true;
                if (!endFace.IsNull() &&
                    tangentAt(endFace, profiles[np - 1][e][j], along(np - 1), profiles[np - 2][e][j],
                              (profiles[np - 1][e][j] - profiles[np - 2][e][j]).Modulus() / (t[np - 1] - t[np - 2]), w))
                    tangents(int(np)) = w.Reversed(), flags->SetValue(int(np), true), any = true;
                if (any) interpolate.Load(tangents, flags, false);
                interpolate.Perform();
                if (!interpolate.IsDone()) return fail(error, "The profiles could not be joined."), TopoDS_Shape();
                const Handle(Geom_BSplineCurve) c = interpolate.Curve();
                for (size_t k = 0; k < stations.size(); ++k) grid(int(k) + 1, j + 1) = c->Value(stations[k]);
            }
            Handle(Geom_BSplineSurface) surface;
            GeomAPI_PointsToBSplineSurface approx(grid, 3, 8, GeomAbs_C2, 1e-5 * size);
            if (approx.IsDone()) surface = approx.Surface();
            if (surface.IsNull()) return fail(error, "A surface of the loft could not be made."), TopoDS_Shape();
            sewing.Add(BRepBuilderAPI_MakeFace(surface, 1e-6 * size).Face());
            ++faces;
        }
        sewing.Perform();
        const TopoDS_Shape result = sewing.SewedShape();
        if (faces == 1) {
            TopExp_Explorer one(result, TopAbs_FACE);
            if (one.More()) return one.Current();
        }
        return result;
    } catch (const Standard_Failure& e) {
        fail(error, QString("The loft failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Rebuilding: least squares B-splines --------------------------------------------------------------------

namespace {

/// A clamped uniform knot vector on [a, b]: n poles, degree p (n + p + 1 knots).
std::vector<double> clampedKnots(int n, int p, double a, double b) {
    std::vector<double> k(static_cast<size_t>(n + p + 1));
    for (int i = 0; i <= p; ++i) k[size_t(i)] = a, k[size_t(n + i)] = b;
    const int inner = n - p - 1;
    for (int i = 1; i <= inner; ++i) k[size_t(p + i)] = a + (b - a) * i / (inner + 1);
    return k;
}

/// The n basis functions at t (Cox - de Boor).
std::vector<double> basisAt(const std::vector<double>& U, int p, int n, double t) {
    std::vector<double> N(size_t(n), 0.0);
    int span = p;
    if (t >= U[size_t(n)]) span = n - 1;
    else
        while (span < n - 1 && U[size_t(span + 1)] <= t) ++span;
    std::vector<double> left(static_cast<size_t>(p + 1)), right(static_cast<size_t>(p + 1)), b(static_cast<size_t>(p + 1));
    b[0] = 1;
    for (int j = 1; j <= p; ++j) {
        left[size_t(j)] = t - U[size_t(span + 1 - j)];
        right[size_t(j)] = U[size_t(span + j)] - t;
        double saved = 0;
        for (int r = 0; r < j; ++r) {
            const double den = right[size_t(r + 1)] + left[size_t(j - r)];
            const double temp = den != 0 ? b[size_t(r)] / den : 0;
            b[size_t(r)] = saved + right[size_t(r + 1)] * temp;
            saved = left[size_t(j - r)] * temp;
        }
        b[size_t(j)] = saved;
    }
    for (int j = 0; j <= p; ++j) N[size_t(span - p + j)] = b[size_t(j)];
    return N;
}

/// A x = b (dense, partial pivoting), three right-hand sides at once.
bool solveDense(std::vector<std::vector<double>> A, std::vector<gp_XYZ>& b) {
    const size_t n = b.size();
    for (size_t c = 0; c < n; ++c) {
        size_t pivot = c;
        for (size_t r = c + 1; r < n; ++r)
            if (std::abs(A[r][c]) > std::abs(A[pivot][c])) pivot = r;
        if (std::abs(A[pivot][c]) < 1e-300) return false;
        std::swap(A[c], A[pivot]);
        std::swap(b[c], b[pivot]);
        for (size_t r = c + 1; r < n; ++r) {
            const double f = A[r][c] / A[c][c];
            if (f == 0) continue;
            for (size_t k = c; k < n; ++k) A[r][k] -= f * A[c][k];
            b[r] -= b[c] * f;
        }
    }
    for (size_t c = n; c-- > 0;) {
        gp_XYZ v = b[c];
        for (size_t k = c + 1; k < n; ++k) v -= b[k] * A[c][k];
        b[c] = v / A[c][c];
    }
    return true;
}

/// Poles of the B-spline (knots U, degree p, n poles) nearest to the points q at t (least squares), smoothed
/// (a penalty on the poles' second differences: 0 none, towards 1 straight), its ends on the first and last
/// points if fixEnds.
std::vector<gp_XYZ> fitPoles(const std::vector<double>& U, int p, int n, const std::vector<double>& t,
                             const std::vector<gp_XYZ>& q, double smoothing, bool fixEnds) {
    std::vector<std::vector<double>> A(size_t(n), std::vector<double>(size_t(n), 0.0));
    std::vector<gp_XYZ> r(size_t(n), gp_XYZ(0, 0, 0));
    for (size_t k = 0; k < t.size(); ++k) {
        const auto N = basisAt(U, p, n, t[k]);
        for (int i = 0; i < n; ++i) {
            if (N[size_t(i)] == 0) continue;
            r[size_t(i)] += q[k] * N[size_t(i)];
            for (int j = 0; j < n; ++j) A[size_t(i)][size_t(j)] += N[size_t(i)] * N[size_t(j)];
        }
    }
    if (smoothing > 0 && n >= 3) {
        double traceA = 0;
        for (int i = 0; i < n; ++i) traceA += A[size_t(i)][size_t(i)];
        const double s = std::min(smoothing, 0.999);
        const double lambda = s / (1 - s) * traceA / (6.0 * (n - 2));  // (the penalty matrix's trace: 6 (n - 2))
        for (int k = 0; k + 2 < n; ++k) {
            const int idx[3] = {k, k + 1, k + 2};
            const double w[3] = {1, -2, 1};
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 3; ++b) A[size_t(idx[a])][size_t(idx[b])] += lambda * w[a] * w[b];
        }
    }
    std::vector<gp_XYZ> c(static_cast<size_t>(n));
    if (fixEnds && n >= 3) {
        c.front() = q.front(), c.back() = q.back();
        std::vector<std::vector<double>> M(size_t(n - 2), std::vector<double>(size_t(n - 2)));
        std::vector<gp_XYZ> rhs(static_cast<size_t>(n - 2));
        for (int i = 1; i < n - 1; ++i) {
            for (int j = 1; j < n - 1; ++j) M[size_t(i - 1)][size_t(j - 1)] = A[size_t(i)][size_t(j)];
            rhs[size_t(i - 1)] = r[size_t(i)] - c.front() * A[size_t(i)][0] - c.back() * A[size_t(i)][size_t(n - 1)];
        }
        if (!solveDense(M, rhs)) return {};
        for (int i = 1; i < n - 1; ++i) c[size_t(i)] = rhs[size_t(i - 1)];
        return c;
    }
    if (!solveDense(A, r)) return {};
    return r;
}

void knotsOf(const std::vector<double>& U, int p, int n, TColStd_Array1OfReal& knots, TColStd_Array1OfInteger& mults) {
    const int count = n - p + 1;
    knots.Resize(1, count, false);
    mults.Resize(1, count, false);
    for (int i = 0; i < count; ++i) {
        knots(i + 1) = U[size_t(p + i)];
        mults(i + 1) = i == 0 || i == count - 1 ? p + 1 : 1;
    }
}

/// A B-spline surface fitted to f on [u0, u1] x [v0, v1] (rows then columns: a tensor least squares on a grid).
Handle(Geom_BSplineSurface) fitGrid(const std::function<gp_Pnt(double, double)>& f, double u0, double u1, double v0,
                                    double v1, int p, int n, double smoothing) {
    const int m = std::max(40, 4 * n);
    const auto U = clampedKnots(n, p, u0, u1), V = clampedKnots(n, p, v0, v1);
    std::vector<double> tu(static_cast<size_t>(m)), tv(static_cast<size_t>(m));
    for (int i = 0; i < m; ++i) tu[size_t(i)] = u0 + (u1 - u0) * i / (m - 1), tv[size_t(i)] = v0 + (v1 - v0) * i / (m - 1);
    // Along u for each sampled v, then along v for each pole column.
    std::vector<std::vector<gp_XYZ>> rows(static_cast<size_t>(m));
    for (int j = 0; j < m; ++j) {
        std::vector<gp_XYZ> q(static_cast<size_t>(m));
        for (int i = 0; i < m; ++i) q[size_t(i)] = f(tu[size_t(i)], tv[size_t(j)]).XYZ();
        rows[size_t(j)] = fitPoles(U, p, n, tu, q, smoothing, true);
        if (rows[size_t(j)].empty()) return nullptr;
    }
    TColgp_Array2OfPnt poles(1, n, 1, n);
    for (int i = 0; i < n; ++i) {
        std::vector<gp_XYZ> q(static_cast<size_t>(m));
        for (int j = 0; j < m; ++j) q[size_t(j)] = rows[size_t(j)][size_t(i)];
        const auto col = fitPoles(V, p, n, tv, q, smoothing, true);
        if (col.empty()) return nullptr;
        for (int k = 0; k < n; ++k) poles(i + 1, k + 1) = gp_Pnt(col[size_t(k)]);
    }
    TColStd_Array1OfReal uk(1, 2), vk(1, 2);
    TColStd_Array1OfInteger um(1, 2), vm(1, 2);
    knotsOf(U, p, n, uk, um);
    knotsOf(V, p, n, vk, vm);
    return new Geom_BSplineSurface(poles, uk, vk, um, vm, p, p);
}

}  // namespace

namespace {

/// A face made again on a new surface with the same parameters (its curves on the surface kept: its trims).
TopoDS_Face faceOnSurface(const TopoDS_Face& old, const Handle(Geom_Surface)& surface) {
    const TopoDS_Face base = TopoDS::Face(old.Located(TopLoc_Location()));  // (the surface's own frame)
    const TopoDS_Wire outer = BRepTools::OuterWire(base);
    std::vector<TopoDS_Wire> wires;
    auto remade = [&](const TopoDS_Wire& w) {
        BRepBuilderAPI_MakeWire make;
        for (BRepTools_WireExplorer ex(w, base); ex.More(); ex.Next()) {
            const TopoDS_Edge& e = ex.Current();
            double f, l;
            const Handle(Geom2d_Curve) c2d = BRep_Tool::CurveOnSurface(e, base, f, l);
            if (c2d.IsNull()) continue;
            TopoDS_Edge ne = BRepBuilderAPI_MakeEdge(c2d, surface, f, l).Edge();
            if (BRep_Tool::Degenerated(e)) BRep_Builder().Degenerated(ne, true);
            else BRepLib::BuildCurves3d(ne);
            if (e.Orientation() == TopAbs_REVERSED) ne.Reverse();
            make.Add(ne);
        }
        return make.IsDone() ? make.Wire() : TopoDS_Wire();
    };
    const TopoDS_Wire newOuter = remade(outer);
    if (newOuter.IsNull()) return TopoDS_Face();
    BRepBuilderAPI_MakeFace make(surface, newOuter, true);
    if (!make.IsDone()) return TopoDS_Face();
    for (TopExp_Explorer wx(base, TopAbs_WIRE); wx.More(); wx.Next())
        if (!wx.Current().IsSame(outer)) {
            const TopoDS_Wire w = remade(TopoDS::Wire(wx.Current()));
            if (!w.IsNull()) make.Add(w);
        }
    ShapeFix_Face fix(make.Face());
    fix.Perform();
    TopoDS_Face face = fix.Face();
    face.Location(old.Location());
    if (old.Orientation() != face.Orientation()) face.Orientation(old.Orientation());
    return face;
}

/// The object with these faces replaced (new surfaces, same parameters), sewn again where they meet others.
TopoDS_Shape withFacesReplaced(const TopoDS_Shape& object,
                               const std::vector<std::pair<TopoDS_Face, Handle(Geom_Surface)>>& changes, QString* error) {
    BRepTools_ReShape reshape;
    for (const auto& [face, surface] : changes) {
        const TopoDS_Face nf = faceOnSurface(face, surface);
        if (nf.IsNull()) return fail(error, "A face could not be made on its new surface."), TopoDS_Shape();
        reshape.Replace(face, nf);
    }
    TopoDS_Shape result = reshape.Apply(object);
    Bnd_Box box;
    BRepBndLib::Add(result, box);
    const double size = box.IsVoid() ? 1 : std::sqrt(box.SquareExtent());
    int faces = 0;
    for (TopExp_Explorer fx(result, TopAbs_FACE); fx.More(); fx.Next()) ++faces;
    const bool solid = object.ShapeType() == TopAbs_SOLID;
    // Sewn again: neighbours share their edges (a face alone: its seams closed).
    BRepBuilderAPI_Sewing sewing(1e-4 * size);
    sewing.Add(result);
    sewing.Perform();
    result = sewing.SewedShape();
    if (solid) {
        for (TopExp_Explorer sx(result, TopAbs_SHELL); sx.More(); sx.Next()) {
            BRepBuilderAPI_MakeSolid make(TopoDS::Shell(sx.Current()));
            if (make.IsDone()) {
                ShapeFix_Solid fix(make.Solid());
                fix.Perform();
                return fix.Solid();
            }
        }
    }
    if (faces == 1)
        for (TopExp_Explorer fx(result, TopAbs_FACE); fx.More(); fx.Next()) return fx.Current();
    return result;
}

}  // namespace

TopoDS_Shape rebuild(const TopoDS_Shape& object, const std::vector<TopoDS_Shape>& subShapes, const RebuildSpec& spec,
                     double* deviation, QString* error) {
    try {
        const int p = std::clamp(spec.degree, 1, 9);
        const int n = std::max(spec.poles, p + 1);
        const double smoothing = std::clamp(spec.smoothing, 0.0, 0.999);
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
        TopExp::MapShapesAndAncestors(object, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
        std::vector<TopoDS_Face> faces;
        std::vector<TopoDS_Edge> edges;  // free ones (on no face)
        auto addFace = [&](const TopoDS_Shape& f) {
            for (const TopoDS_Face& g : faces)
                if (g.IsSame(f)) return;
            faces.push_back(TopoDS::Face(f));
        };
        auto addEdge = [&](const TopoDS_Shape& e) {
            const int k = edgeFaces.FindIndex(e);
            if (k > 0 && !edgeFaces(k).IsEmpty()) return;  // (an edge of a face follows its face)
            for (const TopoDS_Edge& g : edges)
                if (g.IsSame(e)) return;
            edges.push_back(TopoDS::Edge(e));
        };
        const std::vector<TopoDS_Shape> wanted = subShapes.empty() ? std::vector<TopoDS_Shape>{object} : subShapes;
        for (const TopoDS_Shape& s : wanted) {
            for (TopExp_Explorer fx(s, TopAbs_FACE); fx.More(); fx.Next()) addFace(fx.Current());
            for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) addEdge(ex.Current());
        }
        if (faces.empty() && edges.empty()) return fail(error, "Nothing to rebuild: give faces or edges."), TopoDS_Shape();
        std::vector<std::pair<TopoDS_Face, Handle(Geom_Surface)>> changes;
        double worst = 0;
        for (const TopoDS_Face& face : faces) {
            TopLoc_Location loc;
            const Handle(Geom_Surface) old = BRep_Tool::Surface(face, loc);
            if (old.IsNull()) continue;
            double u0, u1, v0, v1;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            const Handle(Geom_BSplineSurface) fitted =
                fitGrid([&](double u, double v) { return old->Value(u, v); }, u0, u1, v0, v1, p, n, smoothing);
            if (fitted.IsNull()) return fail(error, "A face could not be rebuilt."), TopoDS_Shape();
            for (int i = 0; i <= 30; ++i)
                for (int j = 0; j <= 30; ++j) {
                    const double u = u0 + (u1 - u0) * i / 30, v = v0 + (v1 - v0) * j / 30;
                    worst = std::max(worst, old->Value(u, v).Distance(fitted->Value(u, v)));
                }
            changes.emplace_back(face, fitted);
        }
        // Free edges: their curves replaced (the same ends, the same parameters).
        BRepBuilderAPI_Copy copy(object, true, false);
        TopoDS_Shape result = copy.Shape();
        BRep_Builder builder;
        for (const TopoDS_Edge& edge : edges) {
            const TopoDS_Edge ec = TopoDS::Edge(copy.ModifiedShape(edge));
            TopLoc_Location loc;
            double f, l;
            const Handle(Geom_Curve) old = BRep_Tool::Curve(ec, loc, f, l);
            if (old.IsNull()) continue;
            const int m = std::max(60, 6 * n);
            std::vector<double> t(static_cast<size_t>(m));
            std::vector<gp_XYZ> q(static_cast<size_t>(m));
            for (int i = 0; i < m; ++i) t[size_t(i)] = f + (l - f) * i / (m - 1), q[size_t(i)] = old->Value(t[size_t(i)]).XYZ();
            const auto U = clampedKnots(n, p, f, l);
            const auto c = fitPoles(U, p, n, t, q, smoothing, true);
            if (c.empty()) return fail(error, "An edge could not be rebuilt."), TopoDS_Shape();
            TColgp_Array1OfPnt poles(1, n);
            for (int i = 0; i < n; ++i) poles(i + 1) = gp_Pnt(c[size_t(i)]);
            TColStd_Array1OfReal knots(1, 2);
            TColStd_Array1OfInteger mults(1, 2);
            knotsOf(U, p, n, knots, mults);
            Handle(Geom_BSplineCurve) fitted = new Geom_BSplineCurve(poles, knots, mults, p);
            for (int i = 0; i <= 100; ++i) {
                const double u = f + (l - f) * i / 100;
                worst = std::max(worst, old->Value(u).Distance(fitted->Value(u)));
            }
            builder.UpdateEdge(ec, fitted, loc, BRep_Tool::Tolerance(ec));
        }
        if (!changes.empty()) {
            // (the faces of the copy)
            std::vector<std::pair<TopoDS_Face, Handle(Geom_Surface)>> copied;
            for (const auto& [face, surface] : changes) copied.emplace_back(TopoDS::Face(copy.ModifiedShape(face)), surface);
            result = withFacesReplaced(result, copied, error);
            if (result.IsNull()) return TopoDS_Shape();
        }
        ShapeFix_Shape fix(result);
        fix.Perform();
        if (deviation) *deviation = worst;
        return fix.Shape();
    } catch (const Standard_Failure& e) {
        fail(error, QString("The rebuild failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Matching a face's side onto another face ---------------------------------------------------------------

TopoDS_Shape matchSurface(const TopoDS_Shape& object, const TopoDS_Shape& faceShape, const TopoDS_Shape& edgeShape,
                          const TopoDS_Shape& targetEdge, const TopoDS_Shape& targetFace, int continuity, double reach,
                          QString* report, QString* error) {
    try {
        if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return fail(error, "Give the face to change."), TopoDS_Shape();
        if (edgeShape.IsNull() || edgeShape.ShapeType() != TopAbs_EDGE) return fail(error, "Give the side of the face to move."), TopoDS_Shape();
        if (targetEdge.IsNull() || targetEdge.ShapeType() != TopAbs_EDGE) return fail(error, "Give the target edge."), TopoDS_Shape();
        const TopoDS_Face face = TopoDS::Face(faceShape);
        bool onFace = false;
        for (TopExp_Explorer ex(face, TopAbs_EDGE); ex.More() && !onFace; ex.Next()) onFace = ex.Current().IsSame(edgeShape);
        if (!onFace) return fail(error, "The side must be an edge of the face."), TopoDS_Shape();
        if (targetFace.IsNull()) continuity = 0;
        const int rows = continuity + 1;

        TopLoc_Location loc;
        const Handle(Geom_Surface) original = BRep_Tool::Surface(face, loc);
        const gp_Trsf toLocal = loc.Transformation().Inverted();
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        Handle(Geom_BSplineSurface) bs =
            GeomConvert::SurfaceToBSplineSurface(new Geom_RectangularTrimmedSurface(original, u0, u1, v0, v1));
        // The same parameters as the face (its curves on it stay valid).
        {
            double a0, a1, b0, b1;
            bs->Bounds(a0, a1, b0, b1);
            if (std::abs(a0 - u0) > 1e-9 || std::abs(a1 - u1) > 1e-9) {
                TColStd_Array1OfReal k(1, bs->NbUKnots());
                bs->UKnots(k);
                for (int i = k.Lower(); i <= k.Upper(); ++i) k(i) = u0 + (k(i) - a0) / (a1 - a0) * (u1 - u0);
                bs->SetUKnots(k);
            }
            if (std::abs(b0 - v0) > 1e-9 || std::abs(b1 - v1) > 1e-9) {
                TColStd_Array1OfReal k(1, bs->NbVKnots());
                bs->VKnots(k);
                for (int i = k.Lower(); i <= k.Upper(); ++i) k(i) = v0 + (k(i) - b0) / (b1 - b0) * (v1 - v0);
                bs->SetVKnots(k);
            }
        }
        // Which side: the edge's middle on the surface, nearest to which bound.
        BRepAdaptor_Curve ec(TopoDS::Edge(edgeShape));
        const gp_Pnt mid = ec.Value((ec.FirstParameter() + ec.LastParameter()) / 2).Transformed(toLocal);
        GeomAPI_ProjectPointOnSurf onSide(mid, bs);
        if (onSide.NbPoints() == 0) return fail(error, "The side could not be found on the face."), TopoDS_Shape();
        double mu, mv;
        onSide.LowerDistanceParameters(mu, mv);
        const double gaps[4] = {(mu - u0) / (u1 - u0), (u1 - mu) / (u1 - u0), (mv - v0) / (v1 - v0), (v1 - mv) / (v1 - v0)};
        const int side = int(std::min_element(gaps, gaps + 4) - gaps);  // 0 u min, 1 u max, 2 v min, 3 v max
        const bool crossIsU = side < 2, reversed = side == 1 || side == 3;
        // Enough poles: degree 3 at least across, six poles across and eight along.
        if (crossIsU && bs->UDegree() < 3) bs->IncreaseDegree(3, bs->VDegree());
        if (!crossIsU && bs->VDegree() < 3) bs->IncreaseDegree(bs->UDegree(), 3);
        if (crossIsU && bs->VDegree() < 3) bs->IncreaseDegree(bs->UDegree(), 3);
        if (!crossIsU && bs->UDegree() < 3) bs->IncreaseDegree(3, bs->VDegree());
        auto refine = [&](bool alongU, int wanted) {
            for (int guard = 0; guard < 20 && (alongU ? bs->NbUPoles() : bs->NbVPoles()) < wanted; ++guard) {
                const int nk = alongU ? bs->NbUKnots() : bs->NbVKnots();
                double best = -1, at = 0;
                for (int i = 1; i < nk; ++i) {
                    const double a = alongU ? bs->UKnot(i) : bs->VKnot(i), b = alongU ? bs->UKnot(i + 1) : bs->VKnot(i + 1);
                    if (b - a > best) best = b - a, at = (a + b) / 2;
                }
                if (alongU) bs->InsertUKnot(at, 1, 1e-12);
                else bs->InsertVKnot(at, 1, 1e-12);
            }
        };
        refine(crossIsU, 6);
        refine(!crossIsU, 10);
        // The poles as P[i][j]: i across (0 on the side), j along.
        const int nu = bs->NbUPoles(), nv = bs->NbVPoles();
        const int nc = crossIsU ? nu : nv, na = crossIsU ? nv : nu;
        const int pc = crossIsU ? bs->UDegree() : bs->VDegree(), pa = crossIsU ? bs->VDegree() : bs->UDegree();
        auto poleIndex = [&](int i, int j) {
            const int c = reversed ? nc - 1 - i : i;
            return crossIsU ? std::make_pair(c + 1, j + 1) : std::make_pair(j + 1, c + 1);
        };
        std::vector<std::vector<gp_XYZ>> P(static_cast<size_t>(nc), std::vector<gp_XYZ>(static_cast<size_t>(na)));
        for (int i = 0; i < nc; ++i)
            for (int j = 0; j < na; ++j) {
                const auto [a, b] = poleIndex(i, j);
                P[size_t(i)][size_t(j)] = bs->Pole(a, b).XYZ();
            }
        std::vector<double> UC, UA;  // flat knots: across (from the side), along
        {
            TColStd_Array1OfReal fu(1, bs->NbUPoles() + bs->UDegree() + 1), fv(1, bs->NbVPoles() + bs->VDegree() + 1);
            bs->UKnotSequence(fu);
            bs->VKnotSequence(fv);
            std::vector<double> ku(fu.begin(), fu.end()), kv(fv.begin(), fv.end());
            UC = crossIsU ? ku : kv;
            UA = crossIsU ? kv : ku;
            if (reversed) {
                const double last = UC.back();
                std::vector<double> r;
                for (auto it = UC.rbegin(); it != UC.rend(); ++it) r.push_back(last - *it);
                UC = r;
            } else {
                const double first = UC.front();
                for (double& k : UC) k -= first;
            }
        }
        const double a0 = UA[size_t(pa)], a1 = UA[size_t(na)];
        // The side now and the target, sampled the same way (by their relative lengths).
        const int m = 60;
        std::vector<double> t(static_cast<size_t>(m));
        for (int k = 0; k < m; ++k) t[size_t(k)] = a0 + (a1 - a0) * k / (m - 1);
        auto rowCurve = [&](const std::vector<gp_XYZ>& row, double at) {
            const auto N = basisAt(UA, pa, na, at);
            gp_XYZ s(0, 0, 0);
            for (int j = 0; j < na; ++j) s += row[size_t(j)] * N[size_t(j)];
            return s;
        };
        std::vector<double> sideLength(size_t(m), 0.0);
        for (int k = 1; k < m; ++k)
            sideLength[size_t(k)] = sideLength[size_t(k - 1)] + (rowCurve(P[0], t[size_t(k)]) - rowCurve(P[0], t[size_t(k - 1)])).Modulus();
        BRepAdaptor_Curve target(TopoDS::Edge(targetEdge));
        const double tf = target.FirstParameter(), tl = target.LastParameter();
        const int mt = 400;
        std::vector<gp_Pnt> tp(static_cast<size_t>(mt + 1));
        std::vector<double> tlen(size_t(mt + 1), 0.0);
        for (int k = 0; k <= mt; ++k) {
            tp[size_t(k)] = target.Value(tf + (tl - tf) * k / mt);
            if (k) tlen[size_t(k)] = tlen[size_t(k - 1)] + tp[size_t(k)].Distance(tp[size_t(k - 1)]);
        }
        const gp_Pnt sideStart = gp_Pnt(rowCurve(P[0], a0)).Transformed(loc.Transformation());
        const gp_Pnt sideEnd = gp_Pnt(rowCurve(P[0], a1)).Transformed(loc.Transformation());
        const bool flip = sideStart.Distance(tp.front()) + sideEnd.Distance(tp.back()) >
                          sideStart.Distance(tp.back()) + sideEnd.Distance(tp.front());
        auto targetAt = [&](double fraction, gp_Pnt& point, gp_Vec& tangent) {  // (global coordinates)
            double want = (flip ? 1 - fraction : fraction) * tlen.back();
            const auto it = std::lower_bound(tlen.begin(), tlen.end(), want);
            const size_t i = std::clamp<size_t>(it - tlen.begin(), 1, tlen.size() - 1);
            const double f = tlen[i] > tlen[i - 1] ? (want - tlen[i - 1]) / (tlen[i] - tlen[i - 1]) : 0;
            const double param = tf + (tl - tf) * (double(i - 1) + f) / mt;
            target.D1(param, point, tangent);
            if (flip) tangent.Reverse();
        };
        std::vector<gp_XYZ> goal(static_cast<size_t>(m));
        std::vector<gp_Pnt> goalGlobal(static_cast<size_t>(m));
        std::vector<gp_Vec> goalTangent(static_cast<size_t>(m));
        for (int k = 0; k < m; ++k) {
            targetAt(sideLength[size_t(k)] / std::max(sideLength.back(), 1e-300), goalGlobal[size_t(k)], goalTangent[size_t(k)]);
            goal[size_t(k)] = goalGlobal[size_t(k)].Transformed(toLocal).XYZ();
        }
        // Row 0 onto the target; the change carried across, fading out (the rows the continuity sets: all of it).
        const auto row0 = fitPoles(UA, pa, na, t, goal, 0, true);
        if (row0.empty()) return fail(error, "The side could not be fitted to the target."), TopoDS_Shape();
        const int fade = std::max(rows, int(std::lround(std::clamp(reach, 0.0, 1.0) * (nc - 1))));
        for (int j = 0; j < na; ++j) {
            const gp_XYZ delta = row0[size_t(j)] - P[0][size_t(j)];
            for (int i = 0; i < nc; ++i) {
                double w = 0;
                if (i < rows) w = 1;
                else if (i < fade) w = 0.5 * (1 + std::cos(M_PI * (i - rows + 1) / (fade - rows + 1)));
                P[size_t(i)][size_t(j)] += delta * w;
            }
        }
        // The target face's tangent plane and curvature at the goal points.
        Handle(Geom_Surface) ts;
        if (continuity > 0) ts = BRep_Tool::Surface(TopoDS::Face(targetFace));
        auto targetFrame = [&](int k, gp_Vec& normal, double& curvatureAlong, const gp_Vec& across) {
            GeomAPI_ProjectPointOnSurf on(goalGlobal[size_t(k)], ts);
            if (on.NbPoints() == 0) return false;
            double u, v;
            on.LowerDistanceParameters(u, v);
            GeomLProp_SLProps props(ts, u, v, 2, 1e-9);
            if (!props.IsNormalDefined()) return false;
            normal = gp_Vec(props.Normal());
            curvatureAlong = 0;
            if (props.IsCurvatureDefined()) {
                gp_Dir dmax, dmin;
                props.CurvatureDirections(dmax, dmin);
                const double c = across.Normalized().Dot(gp_Vec(dmax));
                curvatureAlong = props.MaxCurvature() * c * c + props.MinCurvature() * (1 - c * c);
            }
            return true;
        };
        const double k1 = pc / UC[size_t(pc + 1)];
        if (continuity >= 1) {
            // The derivative across the side: in the target's tangent plane, square to the side, its length kept.
            std::vector<gp_XYZ> d1(static_cast<size_t>(na));
            for (int j = 0; j < na; ++j) d1[size_t(j)] = (P[1][size_t(j)] - P[0][size_t(j)]) * k1;
            std::vector<gp_XYZ> want(static_cast<size_t>(m));
            for (int k = 0; k < m; ++k) {
                const gp_Vec now(rowCurve(d1, t[size_t(k)]));
                gp_Vec normal;
                double kn = 0;
                const gp_Vec tangent = goalTangent[size_t(k)].Transformed(toLocal);
                if (!targetFrame(k, normal, kn, now)) return fail(error, "The target face's tangent plane could not be found."), TopoDS_Shape();
                normal.Transform(toLocal);
                gp_Vec w = normal.Crossed(tangent);
                if (w.Magnitude() < 1e-15) return fail(error, "The target edge has no direction somewhere."), TopoDS_Shape();
                w.Normalize();
                if (w.Dot(now) < 0) w.Reverse();
                want[size_t(k)] = (w * now.Magnitude()).XYZ();
            }
            const auto d1New = fitPoles(UA, pa, na, t, want, 0, false);
            if (d1New.empty()) return fail(error, "The tangency could not be set."), TopoDS_Shape();
            for (int j = 0; j < na; ++j) P[1][size_t(j)] = P[0][size_t(j)] + d1New[size_t(j)] / k1;
        }
        if (continuity >= 2) {
            // The second derivative across: its normal part from the target's curvature along that way.
            const double A = pc * (pc - 1) / UC[size_t(pc + 1)], u2 = UC[size_t(pc + 2)];
            std::vector<gp_XYZ> d1(static_cast<size_t>(na)), d2(static_cast<size_t>(na));
            for (int j = 0; j < na; ++j) {
                d1[size_t(j)] = (P[1][size_t(j)] - P[0][size_t(j)]) * k1;
                d2[size_t(j)] = ((P[2][size_t(j)] - P[1][size_t(j)]) / u2 - (P[1][size_t(j)] - P[0][size_t(j)]) / UC[size_t(pc + 1)]) * A;
            }
            std::vector<gp_XYZ> want(static_cast<size_t>(m));
            for (int k = 0; k < m; ++k) {
                const gp_Vec c1(rowCurve(d1, t[size_t(k)])), c2(rowCurve(d2, t[size_t(k)]));
                gp_Vec normal;
                double kn = 0;
                if (!targetFrame(k, normal, kn, c1.Transformed(loc.Transformation())))
                    return fail(error, "The target face's curvature could not be found."), TopoDS_Shape();
                normal.Transform(toLocal);
                normal.Normalize();
                const gp_Vec tangential = c2 - normal * c2.Dot(normal);
                want[size_t(k)] = (tangential + normal * (kn * c1.SquareMagnitude())).XYZ();
            }
            const auto d2New = fitPoles(UA, pa, na, t, want, 0, false);
            if (d2New.empty()) return fail(error, "The curvature could not be set."), TopoDS_Shape();
            for (int j = 0; j < na; ++j)
                P[2][size_t(j)] = P[1][size_t(j)] + (d2New[size_t(j)] / A + (P[1][size_t(j)] - P[0][size_t(j)]) / UC[size_t(pc + 1)]) * u2;
        }
        for (int i = 0; i < nc; ++i)
            for (int j = 0; j < na; ++j) {
                const auto [a, b] = poleIndex(i, j);
                bs->SetPole(a, b, gp_Pnt(P[size_t(i)][size_t(j)]));
            }
        // The face on the new surface, in the object.
        const TopoDS_Shape result = withFacesReplaced(object, {{face, bs}}, error);
        if (result.IsNull()) return TopoDS_Shape();
        // What was reached: the gap to the target edge, the angle with the target face.
        if (report) {
            double gap = 0, angle = 0;
            for (int k = 0; k < m; ++k) {
                const gp_Pnt s = gp_Pnt(rowCurve(P[0], t[size_t(k)])).Transformed(loc.Transformation());
                gap = std::max(gap, s.Distance(goalGlobal[size_t(k)]));
                if (continuity >= 1) {
                    const double uu = crossIsU ? (reversed ? u1 : u0) : t[size_t(k)];
                    const double vv = crossIsU ? t[size_t(k)] : (reversed ? v1 : v0);
                    GeomLProp_SLProps mine(bs, uu, vv, 1, 1e-9);
                    gp_Vec n2;
                    double kn;
                    if (mine.IsNormalDefined() && targetFrame(k, n2, kn, gp_Vec(1, 0, 0))) {
                        const gp_Vec n1 = gp_Vec(mine.Normal()).Transformed(loc.Transformation());
                        double a = n1.Angle(n2);
                        angle = std::max(angle, std::min(a, M_PI - a));
                    }
                }
            }
            *report = QString("gap %1").arg(gap, 0, 'g', 2);
            if (continuity >= 1) *report += QString(", angle %1°").arg(angle * 180 / M_PI, 0, 'g', 2);
        }
        ShapeFix_Shape fix(result);
        fix.Perform();
        return fix.Shape();
    } catch (const Standard_Failure& e) {
        fail(error, QString("The match failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Trimming two surfaces by each other, filleting between two surfaces ------------------------------------

namespace {

/// A point inside a face (its middle in its parameters, moved inside if it falls in a hole or out of a trim).
gp_Pnt pointInside(const TopoDS_Face& face, gp_Vec* normal = nullptr) {
    BRepAdaptor_Surface s(face);
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    BRepTopAdaptor_FClass2d inside(face, 1e-7);
    gp_Pnt2d best((u0 + u1) / 2, (v0 + v1) / 2);
    if (inside.Perform(best) != TopAbs_IN)
        for (int k = 1; k < 12; ++k) {
            bool found = false;
            for (int i = 1; i < 2 * k && !found; ++i)
                for (int j = 1; j < 2 * k && !found; ++j) {
                    const gp_Pnt2d q(u0 + (u1 - u0) * i / (2 * k), v0 + (v1 - v0) * j / (2 * k));
                    if (inside.Perform(q) == TopAbs_IN) best = q, found = true;
                }
            if (found) break;
        }
    gp_Pnt p;
    gp_Vec du, dv;
    s.D1(best.X(), best.Y(), p, du, dv);
    if (normal) {
        *normal = du.Crossed(dv);
        if (normal->Magnitude() > 1e-15) normal->Normalize();
        if (face.Orientation() == TopAbs_REVERSED) normal->Reverse();
    }
    return p;
}

/// The (outward) normal of a shape's face nearest to p, at the nearest point; false if none.
bool normalNear(const TopoDS_Shape& shape, const gp_Pnt& p, gp_Pnt& at, gp_Vec& normal) {
    BRepExtrema_DistShapeShape d(shape, BRepBuilderAPI_MakeVertex(p).Vertex());
    if (!d.IsDone() || d.NbSolution() < 1) return false;
    at = d.PointOnShape1(1);
    for (int i = 1; i <= d.NbSolution(); ++i) {
        if (d.SupportTypeShape1(i) != BRepExtrema_IsInFace) continue;
        const TopoDS_Face face = TopoDS::Face(d.SupportOnShape1(i));
        double u, v;
        d.ParOnFaceS1(i, u, v);
        BRepAdaptor_Surface s(face);
        gp_Pnt q;
        gp_Vec du, dv;
        s.D1(u, v, q, du, dv);
        normal = du.Crossed(dv);
        if (normal.Magnitude() < 1e-15) continue;
        normal.Normalize();
        if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
        at = q;
        return true;
    }
    // On an edge or a vertex: the normal of a face through it, at the nearest point.
    for (TopExp_Explorer fx(shape, TopAbs_FACE); fx.More(); fx.Next()) {
        const TopoDS_Face face = TopoDS::Face(fx.Current());
        Handle(Geom_Surface) surface = BRep_Tool::Surface(face);
        GeomAPI_ProjectPointOnSurf on(at, surface);
        if (on.NbPoints() == 0 || on.LowerDistance() > 1e-6) continue;
        double u, v;
        on.LowerDistanceParameters(u, v);
        GeomLProp_SLProps props(surface, u, v, 1, 1e-9);
        if (!props.IsNormalDefined()) continue;
        normal = gp_Vec(props.Normal());
        if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
        return true;
    }
    return false;
}

std::vector<TopoDS_Face> facesOf(const TopoDS_Shape& s) {
    std::vector<TopoDS_Face> faces;
    for (TopExp_Explorer fx(s, TopAbs_FACE); fx.More(); fx.Next()) faces.push_back(TopoDS::Face(fx.Current()));
    return faces;
}

TopoDS_Shape splitBy(const TopoDS_Shape& shape, const TopoDS_Shape& tool) {
    BRepAlgoAPI_Splitter splitter;
    TopTools_ListOfShape args, tools;
    args.Append(shape);
    tools.Append(tool);
    splitter.SetArguments(args);
    splitter.SetTools(tools);
    splitter.Build();
    if (!splitter.IsDone() || splitter.HasErrors()) return TopoDS_Shape();
    return splitter.Shape();
}

TopoDS_Shape sewn(const std::vector<TopoDS_Face>& faces, double tolerance) {
    BRepBuilderAPI_Sewing sewing(tolerance);
    for (const TopoDS_Face& f : faces) sewing.Add(f);
    sewing.Perform();
    TopoDS_Shape result = sewing.SewedShape();
    int count = 0;
    TopoDS_Shape lone;
    for (TopExp_Explorer fx(result, TopAbs_FACE); fx.More(); fx.Next()) ++count, lone = fx.Current();
    if (count == 1) return lone;
    for (TopExp_Explorer sx(result, TopAbs_SHELL); sx.More(); sx.Next()) {
        TopExp_Explorer again(result, TopAbs_SHELL);
        again.Next();
        if (!again.More()) return sx.Current();  // (one shell: that shell)
        break;
    }
    return result;
}

}  // namespace

TopoDS_Shape trim(const TopoDS_Shape& first, const TopoDS_Shape& second, bool flipFirst, bool flipSecond,
                  QString* error) {
    try {
        if (facesOf(first).empty() || facesOf(second).empty())
            return fail(error, "Give two surfaces (faces or shells)."), TopoDS_Shape();
        Bnd_Box box;
        BRepBndLib::Add(first, box);
        BRepBndLib::Add(second, box);
        const double size = std::sqrt(box.SquareExtent());
        std::vector<TopoDS_Face> kept;
        for (int which = 0; which < 2; ++which) {
            const TopoDS_Shape& shape = which == 0 ? first : second;
            const TopoDS_Shape& other = which == 0 ? second : first;
            const bool flip = which == 0 ? flipFirst : flipSecond;
            const TopoDS_Shape pieces = splitBy(shape, other);
            if (pieces.IsNull()) return fail(error, "The surfaces could not be cut by each other."), TopoDS_Shape();
            int count = 0, keptHere = 0;
            for (const TopoDS_Face& piece : facesOf(pieces)) {
                ++count;
                const gp_Pnt p = pointInside(piece);
                gp_Pnt at;
                gp_Vec n;
                if (!normalNear(other, p, at, n)) continue;
                const double side = gp_Vec(at, p).Dot(n);
                if ((side >= 0) != flip) kept.push_back(piece), ++keptHere;
            }
            if (count < 2)
                return fail(error, QString("The %1 surface is not cut by the other one (do they cross?).").arg(which == 0 ? "first" : "second")),
                       TopoDS_Shape();
            if (keptHere == 0)
                return fail(error, QString("Nothing kept of the %1 surface: flip it.").arg(which == 0 ? "first" : "second")), TopoDS_Shape();
        }
        return sewn(kept, 1e-5 * size);
    } catch (const Standard_Failure& e) {
        fail(error, QString("The trim failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

TopoDS_Shape faceFillet(const TopoDS_Shape& first, const TopoDS_Shape& second, const FaceFilletSpec& spec,
                        QString* warning, QString* error) {
    try {
        if (facesOf(first).empty() || facesOf(second).empty())
            return fail(error, "Give two surfaces (faces or shells)."), TopoDS_Shape();
        if (!(spec.radius > 0)) return fail(error, "The radius must be above 0."), TopoDS_Shape();
        Bnd_Box box;
        BRepBndLib::Add(first, box);
        BRepBndLib::Add(second, box);
        const double size = std::sqrt(box.SquareExtent());
        const double r = spec.radius;
        // Each surface's side towards the other (where the ball rolls), unless flipped: the side most of the other
        // surface lies on (points of it, each on one side of the nearest point's tangent plane).
        auto sideOf = [&](const TopoDS_Shape& shape, const TopoDS_Shape& other, bool flip) {
            double votes = 0;
            for (const TopoDS_Face& f : facesOf(other)) {
                BRepAdaptor_Surface os(f);
                double u0, u1, v0, v1;
                BRepTools::UVBounds(f, u0, u1, v0, v1);
                BRepTopAdaptor_FClass2d inside(f, 1e-7);
                for (int i = 1; i < 8; ++i)
                    for (int j = 1; j < 8; ++j) {
                        const gp_Pnt2d uv(u0 + (u1 - u0) * i / 8, v0 + (v1 - v0) * j / 8);
                        if (inside.Perform(uv) != TopAbs_IN) continue;
                        const gp_Pnt p = os.Value(uv.X(), uv.Y());
                        gp_Pnt at;
                        gp_Vec n;
                        if (!normalNear(shape, p, at, n)) continue;
                        const gp_Vec to(at, p);
                        if (to.Magnitude() > 1e-9 * size) votes += to.Dot(n) / to.Magnitude();
                    }
            }
            const double sign = votes >= 0 ? 1 : -1;
            return flip ? -sign : sign;
        };
        const double s1 = sideOf(first, second, spec.flipFirst), s2 = sideOf(second, first, spec.flipSecond);
        auto offset = [&](const TopoDS_Shape& shape, double distance) -> TopoDS_Shape {
            BRepOffsetAPI_MakeOffsetShape make;
            make.PerformByJoin(shape, distance, 1e-6 * size, BRepOffset_Skin, false, false, GeomAbs_Arc);
            return make.IsDone() ? make.Shape() : TopoDS_Shape();
        };
        const TopoDS_Shape o1 = offset(first, s1 * r), o2 = offset(second, s2 * r);
        if (o1.IsNull() || o2.IsNull()) return fail(error, "A surface could not be offset by the radius."), TopoDS_Shape();
        // The ball's centers: where the two offsets meet.
        BRepAlgoAPI_Section section(o1, o2, false);
        section.Approximation(true);
        section.Build();
        if (!section.IsDone()) return fail(error, "The ball's path could not be found."), TopoDS_Shape();
        const auto spines = wiresOf(section.Shape(), 1e-5 * size);
        if (spines.empty())
            return fail(error, "No ball of that radius touches both surfaces (too far apart, or a side to flip?)."), TopoDS_Shape();
        // The longest chain of centers.
        TopoDS_Wire spineWire;
        double longest = -1;
        for (const TopoDS_Wire& w : spines) {
            GProp_GProps g;
            BRepGProp::LinearProperties(w, g);
            if (g.Mass() > longest) longest = g.Mass(), spineWire = w;
        }
        Spine spine;
        if (!spine.init(spineWire)) return fail(error, "The ball's path has no length."), TopoDS_Shape();
        const int ns = std::clamp(int(spine.length() / r * 6) + 12, 16, 120), m = 24;
        TColgp_Array2OfPnt grid(1, ns + 1, 1, m);
        std::vector<gp_Pnt> contact1, contact2;
        std::vector<gp_Vec> corner1, corner2;
        for (int k = 0; k <= ns; ++k) {
            const double s = double(k) / ns;
            gp_Pnt c;
            gp_Vec spineTangent;
            spine.eval(s, c, spineTangent);
            gp_Pnt p1, p2;
            gp_Vec n1, n2;
            if (!normalNear(first, c, p1, n1) || !normalNear(second, c, p2, n2))
                return fail(error, "The fillet could not touch the surfaces somewhere."), TopoDS_Shape();
            contact1.push_back(p1), contact2.push_back(p2);
            // On each surface, the way from its contact towards the corner (the other contact, along it).
            auto towards = [](const gp_Pnt& p, const gp_Vec& n, const gp_Pnt& q) {
                gp_Vec d(p, q);
                d -= n * d.Dot(n);
                return d.Magnitude() > 1e-15 ? d.Normalized() : d;
            };
            corner1.push_back(towards(p1, n1, p2)), corner2.push_back(towards(p2, n2, p1));
            // The section from p1 to p2.
            std::vector<gp_Pnt> pts(static_cast<size_t>(m));
            if (spec.section == 0) {  // the ball's arc, on the surfaces' side
                gp_Vec a(c, p1), b(c, p2);
                const gp_Vec axis = a.Crossed(b);
                const double angle = a.Angle(b);
                for (int j = 0; j < m; ++j) {
                    gp_Vec v = a;
                    if (axis.Magnitude() > 1e-15) v.Rotate(gp_Ax1(gp::Origin(), gp_Dir(axis)), angle * j / (m - 1));
                    pts[size_t(j)] = c.Translated(v);
                }
            } else {
                // Leaving each surface along it, square to the ball's path, towards the other contact.
                auto along = [&](const gp_Pnt& p, const gp_Vec& n, const gp_Pnt& towards) {
                    gp_Vec t = gp_Vec(n).Crossed(spineTangent);
                    if (t.Magnitude() < 1e-15) t = gp_Vec(p, towards);
                    t.Normalize();
                    if (t.Dot(gp_Vec(p, towards)) < 0) t.Reverse();
                    return t;
                };
                const gp_Vec t1 = along(p1, n1, p2), t2 = along(p2, n2, p1);
                if (spec.section == 2) {  // conic: from p1 to p2, its apex where the two tangents meet
                    const gp_Lin l1(p1, gp_Dir(t1)), l2(p2, gp_Dir(t2));
                    Extrema_ExtElC ext(l1, l2, 1e-12);
                    gp_Pnt apex(0.5 * (p1.XYZ() + p2.XYZ()));
                    if (ext.IsDone() && !ext.IsParallel() && ext.NbExt() > 0) {
                        Extrema_POnCurv q1, q2;
                        ext.Points(1, q1, q2);
                        apex = gp_Pnt(0.5 * (q1.Value().XYZ() + q2.Value().XYZ()));
                    }
                    const double rho = std::clamp(spec.rho, 0.01, 0.99), w = rho / (1 - rho);
                    for (int j = 0; j < m; ++j) {
                        const double t = double(j) / (m - 1);
                        const double b0 = (1 - t) * (1 - t), b1 = 2 * t * (1 - t) * w, b2 = t * t;
                        pts[size_t(j)] = gp_Pnt((p1.XYZ() * b0 + apex.XYZ() * b1 + p2.XYZ() * b2) / (b0 + b1 + b2));
                    }
                } else {  // G2 with both surfaces: a Bezier of degree 5, each end's curvature the surface's
                    auto curvatureAlong = [&](const TopoDS_Shape& shape, const gp_Pnt& p, const gp_Vec& dir, const gp_Vec& n) {
                        for (TopExp_Explorer fx(shape, TopAbs_FACE); fx.More(); fx.Next()) {
                            Handle(Geom_Surface) surface = BRep_Tool::Surface(TopoDS::Face(fx.Current()));
                            GeomAPI_ProjectPointOnSurf on(p, surface);
                            if (on.NbPoints() == 0 || on.LowerDistance() > 1e-5 * size) continue;
                            double u, v;
                            on.LowerDistanceParameters(u, v);
                            GeomLProp_SLProps props(surface, u, v, 2, 1e-9);
                            if (!props.IsCurvatureDefined()) return gp_Vec(0, 0, 0);
                            gp_Dir dmax, dmin;
                            props.CurvatureDirections(dmax, dmin);
                            const double cth = dir.Dot(gp_Vec(dmax));
                            double kn = props.MaxCurvature() * cth * cth + props.MinCurvature() * (1 - cth * cth);
                            if (gp_Vec(props.Normal()).Dot(n) < 0) kn = -kn;
                            return n * kn;
                        }
                        return gp_Vec(0, 0, 0);
                    };
                    const double chord = p1.Distance(p2), alpha = std::max(spec.tension, 1e-3) * chord;
                    const gp_Vec k1 = curvatureAlong(first, p1, t1, n1), k2 = curvatureAlong(second, p2, t2, n2);
                    gp_Pnt b[6];
                    b[0] = p1, b[5] = p2;
                    b[1] = p1.Translated(t1 * (alpha / 5));
                    b[2] = gp_Pnt(2 * b[1].XYZ() - b[0].XYZ() + k1.XYZ() * (alpha * alpha / 20));
                    b[4] = p2.Translated(t2 * (alpha / 5));
                    b[3] = gp_Pnt(2 * b[4].XYZ() - b[5].XYZ() + k2.XYZ() * (alpha * alpha / 20));
                    for (int j = 0; j < m; ++j) {
                        const double t = double(j) / (m - 1);
                        const double c5[6] = {std::pow(1 - t, 5), 5 * t * std::pow(1 - t, 4), 10 * t * t * std::pow(1 - t, 3),
                                              10 * std::pow(t, 3) * (1 - t) * (1 - t), 5 * std::pow(t, 4) * (1 - t), std::pow(t, 5)};
                        gp_XYZ q(0, 0, 0);
                        for (int i = 0; i < 6; ++i) q += b[i].XYZ() * c5[i];
                        pts[size_t(j)] = gp_Pnt(q);
                    }
                }
            }
            for (int j = 0; j < m; ++j) grid(k + 1, j + 1) = pts[size_t(j)];
        }
        GeomAPI_PointsToBSplineSurface approx(grid, 3, 8, GeomAbs_C2, 1e-5 * size);
        if (!approx.IsDone()) return fail(error, "The fillet's surface could not be made."), TopoDS_Shape();
        const TopoDS_Face fillet = BRepBuilderAPI_MakeFace(approx.Surface(), 1e-6 * size).Face();
        if (!spec.trimFaces) return fillet;
        // The surfaces cut along the contact curves (extended a little past their ends), the side away from
        // the fillet's corner kept, all sewn.
        auto contactCurve = [&](const std::vector<gp_Pnt>& pts) -> TopoDS_Shape {
            Handle(TColgp_HArray1OfPnt) a = new TColgp_HArray1OfPnt(1, int(pts.size()));
            for (size_t i = 0; i < pts.size(); ++i) a->SetValue(int(i) + 1, pts[i]);
            GeomAPI_Interpolate it(a, false, 1e-9 * size);
            it.Perform();
            if (!it.IsDone()) return TopoDS_Shape();
            Handle(Geom_BSplineCurve) c = it.Curve();
            GeomLib::ExtendCurveToPoint(c, c->EndPoint().Translated(gp_Vec(c->Value(c->LastParameter() - 1e-3 * (c->LastParameter() - c->FirstParameter())), c->EndPoint()).Normalized() * (0.05 * size)), 1, true);
            GeomLib::ExtendCurveToPoint(c, c->StartPoint().Translated(gp_Vec(c->Value(c->FirstParameter() + 1e-3 * (c->LastParameter() - c->FirstParameter())), c->StartPoint()).Normalized() * (0.05 * size)), 1, false);
            return BRepBuilderAPI_MakeEdge(c).Edge();
        };
        std::vector<TopoDS_Face> all{fillet};
        bool cut = true;
        for (int which = 0; which < 2; ++which) {
            const TopoDS_Shape& shape = which == 0 ? first : second;
            const TopoDS_Shape tool = contactCurve(which == 0 ? contact1 : contact2);
            const TopoDS_Shape pieces = tool.IsNull() ? TopoDS_Shape() : splitBy(shape, tool);
            const auto faces = pieces.IsNull() ? std::vector<TopoDS_Face>() : facesOf(pieces);
            if (faces.size() < 2) {
                cut = false;
                for (const TopoDS_Face& f : facesOf(shape)) all.push_back(f);
                continue;
            }
            // Removed: the pieces on the corner side of the contact curve (towards the other surface).
            const std::vector<gp_Pnt>& contacts = which == 0 ? contact1 : contact2;
            const std::vector<gp_Vec>& corners = which == 0 ? corner1 : corner2;
            for (const TopoDS_Face& piece : faces) {
                const gp_Pnt p = pointInside(piece);
                size_t nearest = 0;
                for (size_t k = 1; k < contacts.size(); ++k)
                    if (contacts[k].SquareDistance(p) < contacts[nearest].SquareDistance(p)) nearest = k;
                const bool corner = gp_Vec(contacts[nearest], p).Dot(corners[nearest]) > 0;
                if (!corner) all.push_back(piece);
            }
        }
        if (!cut && warning) *warning = "A surface could not be cut along the fillet: kept whole.";
        return sewn(all, 1e-4 * size);
    } catch (const Standard_Failure& e) {
        fail(error, QString("The fillet failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Variable offset, mid-surface ---------------------------------------------------------------------------

namespace {

/// Each face of a shape on a new surface fitted to f(face, u, v) (in the surface's frame, same parameters).
TopoDS_Shape remapFaces(const TopoDS_Shape& shape,
                        const std::function<gp_Pnt(const TopoDS_Face&, const Handle(Geom_Surface)&, double, double)>& f,
                        QString* error) {
    std::vector<std::pair<TopoDS_Face, Handle(Geom_Surface)>> changes;
    for (const TopoDS_Face& face : facesOf(shape)) {
        TopLoc_Location loc;
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(face, loc);
        if (surface.IsNull()) continue;
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        const Handle(Geom_BSplineSurface) fitted =
            fitGrid([&](double u, double v) { return f(face, surface, u, v); }, u0, u1, v0, v1, 3, 16, 0);
        if (fitted.IsNull()) return fail(error, "A face could not be made."), TopoDS_Shape();
        changes.emplace_back(face, fitted);
    }
    if (changes.empty()) return fail(error, "Give faces or shells."), TopoDS_Shape();
    return withFacesReplaced(shape, changes, error);  // (a new shape: the given one stays as it is)
}

}  // namespace

TopoDS_Shape variableOffset(const TopoDS_Shape& shape, bool alongV, double start, double end, QString* error) {
    try {
        return remapFaces(shape, [&](const TopoDS_Face& face, const Handle(Geom_Surface)& s, double u, double v) {
            double u0, u1, v0, v1;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            const double t = alongV ? (v - v0) / std::max(v1 - v0, 1e-300) : (u - u0) / std::max(u1 - u0, 1e-300);
            gp_Pnt p;
            gp_Vec du, dv;
            s->D1(u, v, p, du, dv);
            gp_Vec n = du.Crossed(dv);
            if (n.Magnitude() < 1e-15) return p;
            n.Normalize();
            if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
            return p.Translated(n * (start + (end - start) * t));
        }, error);
    } catch (const Standard_Failure& e) {
        fail(error, QString("The offset failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

TopoDS_Shape midSurface(const TopoDS_Shape& shape, const TopoDS_Shape& other, QString* error) {
    try {
        const auto others = facesOf(other);
        if (others.empty()) return fail(error, "Give the other surface."), TopoDS_Shape();
        std::vector<Handle(Geom_Surface)> surfaces;
        std::vector<TopLoc_Location> locations;
        for (const TopoDS_Face& f : others) {
            TopLoc_Location l;
            surfaces.push_back(BRep_Tool::Surface(f, l));
            locations.push_back(l);
        }
        bool missed = false;
        const TopoDS_Shape result = remapFaces(shape, [&](const TopoDS_Face& face, const Handle(Geom_Surface)& s, double u, double v) {
            const gp_Trsf toWorld = face.Location().Transformation();
            const gp_Pnt p = s->Value(u, v).Transformed(toWorld);
            double best = 1e300;
            gp_Pnt q = p;
            for (size_t i = 0; i < surfaces.size(); ++i) {
                const gp_Trsf toLocal = locations[i].Transformation().Inverted();
                GeomAPI_ProjectPointOnSurf on(p.Transformed(toLocal), surfaces[i]);
                if (on.NbPoints() == 0) continue;
                if (on.LowerDistance() < best) best = on.LowerDistance(), q = on.NearestPoint().Transformed(locations[i].Transformation());
            }
            if (best > 1e299) missed = true;
            return gp_Pnt(0.5 * (p.XYZ() + q.XYZ())).Transformed(toWorld.Inverted());
        }, error);
        if (missed && error && error->isEmpty() && result.IsNull()) *error = "The other surface could not be reached.";
        return result;
    } catch (const Standard_Failure& e) {
        fail(error, QString("The mid-surface failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

TopoDS_Shape cutAtLimit(const TopoDS_Shape& extended, const TopoDS_Shape& original, const TopoDS_Shape& limit,
                        QString* error) {
    try {
        const TopoDS_Shape pieces = splitBy(extended, limit);
        const auto faces = pieces.IsNull() ? std::vector<TopoDS_Face>() : facesOf(pieces);
        if (faces.size() < 2) return fail(error, "The limit does not cut the extended face (too far, or a longer length?)."), TopoDS_Shape();
        const auto originals = facesOf(original);
        if (originals.empty()) return fail(error, "Give the face."), TopoDS_Shape();
        const TopoDS_Vertex inside = BRepBuilderAPI_MakeVertex(pointInside(originals.front())).Vertex();
        TopoDS_Face best;
        double nearest = 1e300;
        for (const TopoDS_Face& f : faces) {
            BRepExtrema_DistShapeShape d(f, inside);
            if (d.IsDone() && d.Value() < nearest) nearest = d.Value(), best = f;
        }
        return best;
    } catch (const Standard_Failure& e) {
        fail(error, QString("The face could not be cut at the limit: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Wrapping flat shapes onto a face, flattening a face ------------------------------------------------------

TopoDS_Shape wrap(const std::vector<TopoDS_Shape>& shapes, const TopoDS_Shape& faceShape, std::optional<gp_Pnt> reference,
                  std::optional<gp_Pnt> at, double angleDeg, QString* error) {
    try {
        if (shapes.empty()) return fail(error, "Give the flat shapes to wrap."), TopoDS_Shape();
        if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return fail(error, "Give the face to wrap onto."), TopoDS_Shape();
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (const TopoDS_Shape& s : shapes) builder.Add(all, s);
        Bnd_Box box;
        BRepBndLib::Add(all, box);
        const double size = std::sqrt(box.SquareExtent());
        // The shapes' plane: its normal, an X axis (the world's X, or Y, laid on it), its middle.
        BRepBuilderAPI_FindPlane findPlane(all, 1e-6 * std::max(size, 1e-9));
        if (!findPlane.Found()) return fail(error, "The shapes to wrap must lie in one plane."), TopoDS_Shape();
        // Their plane's axes as one reads it: "up" = the world's Z laid on it (a flat plane: Y), x to the right.
        gp_Vec normal(findPlane.Plane()->Axis().Direction());
        gp_Vec up = std::abs(normal.Z()) < 0.9 ? gp_Vec(0, 0, 1) : gp_Vec(0, 1, 0);
        up = (up - normal * up.Dot(normal)).Normalized();
        gp_Vec right = up.Crossed(normal);
        if (right.X() < -1e-9 || (std::abs(right.X()) <= 1e-9 && right.Y() < 0)) right.Reverse();
        const gp_Vec xAxis = right.Normalized(), yAxis = up;
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        const gp_Pnt middle = reference ? *reference : gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
        // The face: its surface (own frame), the point the middle goes to, the lengths per parameter there.
        const TopoDS_Face face = TopoDS::Face(faceShape);
        TopLoc_Location loc;
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(face, loc);
        const gp_Trsf toLocal = loc.Transformation().Inverted();
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        double uc = (u0 + u1) / 2, vc = (v0 + v1) / 2;
        if (at) {
            GeomAPI_ProjectPointOnSurf on(at->Transformed(toLocal), surface);
            if (on.NbPoints()) on.LowerDistanceParameters(uc, vc);
        }
        gp_Pnt pc;
        gp_Vec du, dv;
        surface->D1(uc, vc, pc, du, dv);
        if (du.Magnitude() < 1e-12 || dv.Magnitude() < 1e-12) return fail(error, "The face has no size there (a pole?)."), TopoDS_Shape();
        const double a = angleDeg * M_PI / 180, ca = std::cos(a), sa = std::sin(a);
        auto toUV = [&](const gp_Pnt& p) {
            const gp_Vec d(middle, p);
            const double x = d.Dot(xAxis), y = d.Dot(yAxis);
            const double xr = x * ca - y * sa, yr = x * sa + y * ca;
            return gp_Pnt2d(uc + xr / du.Magnitude(), vc + yr / dv.Magnitude());
        };
        auto edgeOn = [&](const TopoDS_Edge& e) -> TopoDS_Edge {
            BRepAdaptor_Curve c(e);
            const bool straight = c.GetType() == GeomAbs_Line;
            const int n = straight ? 2 : 40;
            Handle(TColgp_HArray1OfPnt2d) pts = new TColgp_HArray1OfPnt2d(1, n);
            for (int i = 0; i < n; ++i) pts->SetValue(i + 1, toUV(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / (n - 1))));
            Handle(Geom2d_Curve) c2d;
            if (straight) c2d = new Geom2d_TrimmedCurve(GCE2d_MakeSegment(pts->Value(1), pts->Value(2)).Value(), 0, pts->Value(1).Distance(pts->Value(2)));
            else {
                Geom2dAPI_Interpolate it(pts, BRep_Tool::IsClosed(e), 1e-12);
                it.Perform();
                if (!it.IsDone()) return TopoDS_Edge();
                c2d = it.Curve();
            }
            TopoDS_Edge out = BRepBuilderAPI_MakeEdge(c2d, surface).Edge();
            BRepLib::BuildCurves3d(out);
            if (e.Orientation() == TopAbs_REVERSED) out.Reverse();
            return out;
        };
        TopoDS_Compound result;
        builder.MakeCompound(result);
        int count = 0;
        TopoDS_Shape lone;
        auto add = [&](const TopoDS_Shape& s) {
            builder.Add(result, s.Moved(loc));
            ++count, lone = s.Moved(loc);
        };
        for (const TopoDS_Shape& s : shapes) {
            if (TopExp_Explorer(s, TopAbs_FACE).More()) {
                for (TopExp_Explorer fx(s, TopAbs_FACE); fx.More(); fx.Next()) {
                    const TopoDS_Face f = TopoDS::Face(fx.Current());
                    const TopoDS_Wire outer = BRepTools::OuterWire(f);
                    auto wireOn = [&](const TopoDS_Wire& w) {
                        BRepBuilderAPI_MakeWire make;
                        for (BRepTools_WireExplorer ex(w, f); ex.More(); ex.Next()) {
                            const TopoDS_Edge e = edgeOn(ex.Current());
                            if (!e.IsNull()) make.Add(e);
                        }
                        return make.IsDone() ? make.Wire() : TopoDS_Wire();
                    };
                    const TopoDS_Wire w = wireOn(outer);
                    if (w.IsNull()) return fail(error, "A face's outline could not be wrapped."), TopoDS_Shape();
                    BRepBuilderAPI_MakeFace make(surface, w, true);
                    if (!make.IsDone()) return fail(error, "A face could not be wrapped."), TopoDS_Shape();
                    for (TopExp_Explorer wx(f, TopAbs_WIRE); wx.More(); wx.Next())
                        if (!wx.Current().IsSame(outer)) {
                            const TopoDS_Wire hole = wireOn(TopoDS::Wire(wx.Current()));
                            if (!hole.IsNull()) make.Add(hole);
                        }
                    ShapeFix_Face fix(make.Face());
                    fix.FixOrientation();
                    fix.Perform();
                    add(fix.Face());
                }
            } else {
                for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) {
                    const TopoDS_Edge e = edgeOn(TopoDS::Edge(ex.Current()));
                    if (e.IsNull()) return fail(error, "An edge could not be wrapped."), TopoDS_Shape();
                    add(e);
                }
            }
        }
        if (count == 0) return fail(error, "Nothing to wrap."), TopoDS_Shape();
        return count == 1 ? lone : TopoDS_Shape(result);
    } catch (const Standard_Failure& e) {
        fail(error, QString("The wrap failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

TopoDS_Shape flatten(const TopoDS_Shape& faceShape, double* distortion, QString* error) {
    try {
        if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return fail(error, "Give a face."), TopoDS_Shape();
        const TopoDS_Face face = TopoDS::Face(faceShape);
        BRepAdaptor_Surface s(face);
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        const int nu = 40, nv = 40;
        std::vector<std::vector<gp_Pnt>> P(nu + 1, std::vector<gp_Pnt>(nv + 1));
        for (int i = 0; i <= nu; ++i)
            for (int j = 0; j <= nv; ++j) P[size_t(i)][size_t(j)] = s.Value(u0 + (u1 - u0) * i / nu, v0 + (v1 - v0) * j / nv);
        // The length on the face from grid node (i, j) to (k, l): the curve between them, not the chord.
        auto along = [&](int i, int j, int k, int l) {
            double sum = 0;
            gp_Pnt previous = P[size_t(i)][size_t(j)];
            for (int q = 1; q <= 8; ++q) {
                const double f = q / 8.0;
                const gp_Pnt next = s.Value(u0 + (u1 - u0) * (i + (k - i) * f) / nu, v0 + (v1 - v0) * (j + (l - j) * f) / nv);
                sum += next.Distance(previous);
                previous = next;
            }
            return sum;
        };
        // The first column laid along X by its lengths; each next column placed from the one before, each
        // point at its true distances from its two neighbours there (the side away from the strip before).
        std::vector<std::vector<gp_XY>> Q(nu + 1, std::vector<gp_XY>(nv + 1));
        Q[0][0] = gp_XY(0, 0);
        for (int j = 1; j <= nv; ++j)
            Q[0][size_t(j)] = Q[0][size_t(j - 1)] + gp_XY(0, along(0, j - 1, 0, j));
        auto place = [](const gp_XY& a, const gp_XY& b, double ra, double rb, const gp_XY& away) {
            const gp_XY ab = b - a;
            const double d = ab.Modulus();
            if (d < 1e-15) return a;
            const double x = (ra * ra - rb * rb + d * d) / (2 * d);
            const double h = std::sqrt(std::max(0.0, ra * ra - x * x));
            const gp_XY e = ab / d, n(-e.Y(), e.X());
            const gp_XY base = a + e * x;
            const gp_XY c1 = base + n * h, c2 = base - n * h;
            return (c1 - away).SquareModulus() > (c2 - away).SquareModulus() ? c1 : c2;
        };
        for (int i = 1; i <= nu; ++i) {
            // its first point: from the two first points of the column before (a triangle)
            // (away from the column before the one before; the first strip goes towards +X)
            const gp_XY away = i >= 2 ? Q[size_t(i - 2)][0] : Q[0][0] - gp_XY(1, 0);
            Q[size_t(i)][0] = place(Q[size_t(i - 1)][0], Q[size_t(i - 1)][1], along(i - 1, 0, i, 0), along(i - 1, 1, i, 0), away);
            for (int j = 1; j <= nv; ++j)
                Q[size_t(i)][size_t(j)] = place(Q[size_t(i)][size_t(j - 1)], Q[size_t(i - 1)][size_t(j)], along(i, j - 1, i, j),
                                                along(i - 1, j, i, j), Q[size_t(i - 1)][size_t(j - 1)]);
        }
        // What is left: the cells' diagonals, flat against true.
        double worst = 0;
        for (int i = 1; i <= nu; ++i)
            for (int j = 1; j <= nv; ++j) {
                const double t = along(i - 1, j - 1, i, j);
                const double f = (Q[size_t(i)][size_t(j)] - Q[size_t(i - 1)][size_t(j - 1)]).Modulus();
                if (t > 1e-12) worst = std::max(worst, std::abs(f - t) / t);
            }
        if (distortion) *distortion = worst;
        if (worst > 0.2)
            return fail(error, QString("The face is far from developable (lengths stretched up to %1 %): it cannot be laid flat.")
                                   .arg(worst * 100, 0, 'f', 0)),
                   TopoDS_Shape();
        // The flat map as a planar B-spline surface (z = 0) on the face's parameters: the face's own trims
        // laid on it, then made planar.
        TColgp_Array2OfPnt grid(1, nu + 1, 1, nv + 1);
        for (int i = 0; i <= nu; ++i)
            for (int j = 0; j <= nv; ++j) grid(i + 1, j + 1) = gp_Pnt(Q[size_t(i)][size_t(j)].X(), Q[size_t(i)][size_t(j)].Y(), 0);
        GeomAPI_PointsToBSplineSurface approx;
        approx.Interpolate(grid);
        if (!approx.IsDone()) return fail(error, "The flat map could not be made."), TopoDS_Shape();
        Handle(Geom_BSplineSurface) flat = approx.Surface();
        // (its parameters to the face's)
        {
            TColStd_Array1OfReal k(1, flat->NbUKnots());
            flat->UKnots(k);
            const double a0 = k(k.Lower()), a1 = k(k.Upper());
            for (int i = k.Lower(); i <= k.Upper(); ++i) k(i) = u0 + (k(i) - a0) / (a1 - a0) * (u1 - u0);
            flat->SetUKnots(k);
            TColStd_Array1OfReal m(1, flat->NbVKnots());
            flat->VKnots(m);
            const double b0 = m(m.Lower()), b1 = m(m.Upper());
            for (int i = m.Lower(); i <= m.Upper(); ++i) m(i) = v0 + (m(i) - b0) / (b1 - b0) * (v1 - v0);
            flat->SetVKnots(m);
        }
        const TopoDS_Face onMap = faceOnSurface(TopoDS::Face(face.Located(TopLoc_Location())), flat);
        if (onMap.IsNull()) return fail(error, "The flat face could not be made."), TopoDS_Shape();
        // Planar: the outline's curves are flat already; a plane face on them.
        TopoDS_Wire outer = BRepTools::OuterWire(onMap);
        BRepBuilderAPI_MakeFace planar(gp_Pln(gp::XOY()), outer, true);
        if (!planar.IsDone()) return onMap;
        for (TopExp_Explorer wx(onMap, TopAbs_WIRE); wx.More(); wx.Next())
            if (!wx.Current().IsSame(outer)) planar.Add(TopoDS::Wire(wx.Current()));
        ShapeFix_Face fix(planar.Face());
        fix.FixOrientation();
        fix.Perform();
        return fix.Face();
    } catch (const Standard_Failure& e) {
        fail(error, QString("The face could not be laid flat: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Flow along a curve -------------------------------------------------------------------------------------

TopoDS_Shape flow(const TopoDS_Shape& shape, const TopoDS_Shape& base, const TopoDS_Shape& curve, bool stretch,
                  QString* error) {
    try {
        if (base.IsNull() || base.ShapeType() != TopAbs_EDGE || BRepAdaptor_Curve(TopoDS::Edge(base)).GetType() != GeomAbs_Line)
            return fail(error, "The base must be a straight edge."), TopoDS_Shape();
        TopoDS_Vertex va, vb;
        TopExp::Vertices(TopoDS::Edge(base), va, vb, true);
        const gp_Pnt b0 = BRep_Tool::Pnt(va);
        const gp_Vec axis(b0, BRep_Tool::Pnt(vb));
        const double baseLength = axis.Magnitude();
        if (baseLength < 1e-12) return fail(error, "The base has no length."), TopoDS_Shape();
        const gp_Vec d = axis / baseLength;
        Bnd_Box box;
        BRepBndLib::Add(shape, box);
        BRepBndLib::Add(curve, box);
        const double size = std::sqrt(box.SquareExtent());
        const auto wires = wiresOf(curve, 1e-5 * size);
        if (wires.size() != 1) return fail(error, "The curve must be connected edges (one wire)."), TopoDS_Shape();
        Spine spine;
        if (!spine.init(wires.front())) return fail(error, "The curve has no length."), TopoDS_Shape();
        // The base's frame (d, e1, e2), and the curve's frames carried from one aligned with it.
        const gp_Vec ref = std::abs(d.Z()) < 0.9 ? gp_Vec(0, 0, 1) : gp_Vec(1, 0, 0);
        const gp_Vec e1 = (ref - d * ref.Dot(d)).Normalized(), e2 = d.Crossed(e1);
        const int nf = 2000;
        std::vector<gp_Pnt> fp(nf + 1);
        std::vector<gp_Vec> ft(nf + 1), fr(nf + 1);
        for (int i = 0; i <= nf; ++i) spine.eval(double(i) / nf, fp[size_t(i)], ft[size_t(i)]);
        {
            // the curve's start frame: the base's turned onto the curve's start tangent (the least turn)
            gp_Vec r = e1;
            const gp_Vec axisTurn = d.Crossed(ft[0]);
            if (axisTurn.Magnitude() > 1e-12) r.Rotate(gp_Ax1(gp::Origin(), gp_Dir(axisTurn)), d.AngleWithRef(ft[0], axisTurn));
            else if (d.Dot(ft[0]) < 0) r.Reverse();
            fr[0] = (r - ft[0] * r.Dot(ft[0])).Normalized();
            for (int i = 0; i < nf; ++i) {
                const gp_Vec v1(fp[size_t(i)], fp[size_t(i + 1)]);
                const double c1 = v1.SquareMagnitude();
                gp_Vec rL = fr[size_t(i)], tL = ft[size_t(i)];
                if (c1 > 1e-30) rL = fr[size_t(i)] - v1 * (2 / c1 * v1.Dot(fr[size_t(i)])), tL = ft[size_t(i)] - v1 * (2 / c1 * v1.Dot(ft[size_t(i)]));
                const gp_Vec v2 = ft[size_t(i + 1)] - tL;
                const double c2 = v2.SquareMagnitude();
                gp_Vec r2 = c2 > 1e-30 ? rL - v2 * (2 / c2 * v2.Dot(rL)) : rL;
                r2 -= ft[size_t(i + 1)] * r2.Dot(ft[size_t(i + 1)]);
                fr[size_t(i + 1)] = r2.Magnitude() > 1e-12 ? r2.Normalized() : fr[size_t(i)];
            }
        }
        const double total = spine.length();
        auto moved = [&](const gp_Pnt& p) {
            const gp_Vec rel(b0, p);
            const double s = rel.Dot(d);
            const gp_Vec offset = rel - d * s;
            const double a = offset.Dot(e1), b = offset.Dot(e2);
            const double length = stretch ? s / baseLength * total : s;  // along the curve
            const double t = length / total;
            gp_Pnt c;
            gp_Vec tangent;
            spine.eval(std::clamp(t, 0.0, 1.0), c, tangent);
            const double k = std::clamp(t, 0.0, 1.0) * nf;
            const int i = std::min(int(k), nf - 1);
            gp_Vec r = fr[size_t(i)] * (i + 1 - k) + fr[size_t(i + 1)] * (k - i);
            r = (r - tangent * r.Dot(tangent)).Normalized();
            const gp_Vec bn = tangent.Crossed(r);
            if (t < 0) c.Translate(tangent * (t * total));  // past the ends: straight on
            if (t > 1) c.Translate(tangent * ((t - 1) * total));
            return c.Translated(r * a + bn * b);
        };
        if (!facesOf(shape).empty())
            return remapFaces(shape, [&](const TopoDS_Face& face, const Handle(Geom_Surface)& surface, double u, double v) {
                const gp_Trsf toWorld = face.Location().Transformation();
                return moved(surface->Value(u, v).Transformed(toWorld)).Transformed(toWorld.Inverted());
            }, error);
        // Edges and points: their vertices moved, their curves fitted again through moved points.
        BRepBuilderAPI_Copy copy(shape, true, false);
        const TopoDS_Shape result = copy.Shape();
        BRep_Builder builder;
        TopTools_IndexedMapOfShape vertices;
        TopExp::MapShapes(result, TopAbs_VERTEX, vertices);
        for (TopExp_Explorer ex(result, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(ex.Current());
            TopLoc_Location loc;
            double f, l;
            const Handle(Geom_Curve) c = BRep_Tool::Curve(e, loc, f, l);
            if (c.IsNull()) continue;
            const gp_Trsf toWorld = loc.Transformation();
            const int m = 80, n = 24;
            std::vector<double> t(static_cast<size_t>(m));
            std::vector<gp_XYZ> q(static_cast<size_t>(m));
            for (int i = 0; i < m; ++i) {
                t[size_t(i)] = f + (l - f) * i / (m - 1);
                q[size_t(i)] = moved(c->Value(t[size_t(i)]).Transformed(toWorld)).Transformed(toWorld.Inverted()).XYZ();
            }
            const auto U = clampedKnots(n, 3, f, l);
            const auto poles = fitPoles(U, 3, n, t, q, 0, true);
            if (poles.empty()) return fail(error, "An edge could not be bent."), TopoDS_Shape();
            TColgp_Array1OfPnt pa(1, n);
            for (int i = 0; i < n; ++i) pa(i + 1) = gp_Pnt(poles[size_t(i)]);
            TColStd_Array1OfReal knots(1, 2);
            TColStd_Array1OfInteger mults(1, 2);
            knotsOf(U, 3, n, knots, mults);
            builder.UpdateEdge(e, new Geom_BSplineCurve(pa, knots, mults, 3), loc, BRep_Tool::Tolerance(e));
        }
        for (int i = 1; i <= vertices.Extent(); ++i) {
            const TopoDS_Vertex v = TopoDS::Vertex(vertices(i));
            builder.UpdateVertex(v, moved(BRep_Tool::Pnt(v)), BRep_Tool::Tolerance(v));
        }
        BRepLib::SameParameter(result, 1e-6 * size, true);
        return result;
    } catch (const Standard_Failure& e) {
        fail(error, QString("The flow failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

// --- Distances from points to a shape (deviation) -----------------------------------------------------------

std::vector<double> distancesTo(const TopoDS_Shape& shape, const std::vector<gp_Pnt>& points) {
    std::vector<double> result(points.size(), 1e300);
    const auto faces = facesOf(shape);
    if (faces.empty()) {
        for (size_t i = 0; i < points.size(); ++i) {
            BRepExtrema_DistShapeShape d(shape, BRepBuilderAPI_MakeVertex(points[i]).Vertex());
            if (d.IsDone()) result[i] = d.Value();
        }
        return result;
    }
    for (const TopoDS_Face& face : faces) {
        TopLoc_Location loc;
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(face, loc);
        if (surface.IsNull()) continue;
        const gp_Trsf toLocal = loc.Transformation().Inverted();
        ShapeAnalysis_Surface sas(surface);
        BRepTopAdaptor_FClass2d inside(face, 1e-7);
        BRepExtrema_ExtPF onFace;
        bool onFaceReady = false;
        for (size_t i = 0; i < points.size(); ++i) {
            const gp_Pnt local = points[i].Transformed(toLocal);
            const gp_Pnt2d uv = sas.ValueOfUV(local, 1e-9);
            if (inside.Perform(uv) == TopAbs_IN) {
                result[i] = std::min(result[i], sas.Gap());
                continue;
            }
            // Out of the trims: the nearest point of the face (its border).
            if (!onFaceReady) {
                onFace.Initialize(face, Extrema_ExtFlag_MIN);
                onFaceReady = true;
            }
            const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(points[i]).Vertex();
            onFace.Perform(v, face);
            if (onFace.IsDone() && onFace.NbExt() > 0) {
                double best = 1e300;
                for (int k = 1; k <= onFace.NbExt(); ++k) best = std::min(best, std::sqrt(onFace.SquareDistance(k)));
                result[i] = std::min(result[i], best);
            } else {
                BRepExtrema_DistShapeShape d(face, v);
                if (d.IsDone()) result[i] = std::min(result[i], d.Value());
            }
        }
    }
    return result;
}

// --- Faces removed and their holes patched -----------------------------------------------------------------

TopoDS_Shape patchFaces(const TopoDS_Shape& object, const std::vector<TopoDS_Shape>& faces, int continuity, int detail,
                        QString* report, QString* warning, QString* error) {
    try {
        if (faces.empty()) return fail(error, "Give the faces to patch."), TopoDS_Shape();
        Bnd_Box box;
        BRepBndLib::Add(object, box);
        const double size = std::sqrt(box.SquareExtent());
        const double tol = 1e-5 * size;
        // What stays, sewn.
        std::vector<TopoDS_Face> kept;
        for (const TopoDS_Face& f : facesOf(object)) {
            bool removed = false;
            for (const TopoDS_Shape& r : faces) removed = removed || f.IsSame(r);
            if (!removed) kept.push_back(f);
        }
        if (kept.empty()) return fail(error, "Nothing would be left around the holes."), TopoDS_Shape();
        BRepBuilderAPI_Sewing sewing(tol);
        for (const TopoDS_Face& f : kept) sewing.Add(f);
        sewing.Perform();
        const TopoDS_Shape rest = sewing.SewedShape();
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
        TopExp::MapShapesAndAncestors(rest, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
        // The holes: free wires lying on the removed faces' borders.
        TopoDS_Compound removedFaces;
        BRep_Builder builder;
        builder.MakeCompound(removedFaces);
        for (const TopoDS_Shape& r : faces) builder.Add(removedFaces, r);
        // (the free edges: on one face only, joined into wires)
        Handle(TopTools_HSequenceOfShape) freeEdges = new TopTools_HSequenceOfShape;
        for (int i = 1; i <= edgeFaces.Extent(); ++i)
            if (edgeFaces(i).Extent() == 1 && !BRep_Tool::Degenerated(TopoDS::Edge(edgeFaces.FindKey(i))))
                freeEdges->Append(edgeFaces.FindKey(i));
        Handle(TopTools_HSequenceOfShape) freeWires;
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(freeEdges, 10 * tol, false, freeWires);
        TopoDS_Compound holes;
        builder.MakeCompound(holes);
        for (int i = 1; i <= freeWires->Length(); ++i) builder.Add(holes, freeWires->Value(i));
        std::vector<TopoDS_Face> patches;
        QStringList reports;
        for (TopExp_Explorer wx(holes, TopAbs_WIRE); wx.More(); wx.Next()) {
            std::vector<TopoDS_Shape> edges, supports;
            bool onRemoved = true;
            for (TopExp_Explorer ex(wx.Current(), TopAbs_EDGE); ex.More(); ex.Next()) {
                const TopoDS_Edge e = TopoDS::Edge(ex.Current());
                BRepAdaptor_Curve c(e);
                const gp_Pnt mid = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
                BRepExtrema_DistShapeShape d(removedFaces, BRepBuilderAPI_MakeVertex(mid).Vertex());
                if (!d.IsDone() || d.Value() > 100 * tol) onRemoved = false;
                edges.push_back(e);
                const int k = edgeFaces.FindIndex(e);
                supports.push_back(k > 0 && edgeFaces(k).Extent() == 1 ? edgeFaces(k).First() : TopoDS_Shape());
            }
            if (!onRemoved) continue;  // (an open border the object had: left as it is)
            QString rep, warn;
            const TopoDS_Shape patch = boundarySurface(edges, supports, continuity, {}, detail, &rep, &warn, error);
            if (patch.IsNull()) return TopoDS_Shape();
            patches.push_back(TopoDS::Face(patch));
            reports << rep;
            if (warning && !warn.isEmpty()) *warning = warn;
        }
        if (patches.empty()) return fail(error, "No hole to fill (were the faces bordered by others?)."), TopoDS_Shape();
        BRepBuilderAPI_Sewing closing(10 * tol);
        closing.Add(rest);
        for (const TopoDS_Face& f : patches) closing.Add(f);
        closing.Perform();
        TopoDS_Shape result = closing.SewedShape();
        if (report) *report = reports.join("; ");
        if (object.ShapeType() == TopAbs_SOLID || object.ShapeType() == TopAbs_COMPSOLID)
            for (TopExp_Explorer sx(result, TopAbs_SHELL); sx.More(); sx.Next()) {
                BRepBuilderAPI_MakeSolid make(TopoDS::Shell(sx.Current()));
                if (make.IsDone()) {
                    ShapeFix_Solid fix(make.Solid());
                    fix.Perform();
                    return fix.Solid();
                }
            }
        return result;
    } catch (const Standard_Failure& e) {
        fail(error, QString("The patch failed: %1").arg(e.GetMessageString()));
    }
    return TopoDS_Shape();
}

}  // namespace surf
