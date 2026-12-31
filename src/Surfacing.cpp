// Surfacing: curves and surfaces for shaping free forms (see Surfacing.h).
#include "Surfacing.h"

#include <BRepAdaptor_Curve.hxx>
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
        auto frameAt = [&](double s) {
            Frame fr0;
            path.eval(s, fr0.o, fr0.z);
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
            const Frame f = frameAt(pr.s);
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
        fail(error, QString("The contour could not be filled: %1").arg(e.GetMessageString()));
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

}  // namespace surf
