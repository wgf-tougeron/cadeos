// Surfacing: curves and surfaces for shaping free forms (see Surfacing.h).
#include "Surfacing.h"

#include <BRepAdaptor_Curve.hxx>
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

}  // namespace surf
