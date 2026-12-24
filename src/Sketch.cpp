#include <set>
#include "Sketch.h"

#include <Precision.hxx>
#include <functional>

#include <Geom2dAPI_ProjectPointOnCurve.hxx>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <Geom_Curve.hxx>
#include <TColgp_HArray1OfPnt2d.hxx>
#include <Geom2d_Circle.hxx>
#include <Geom2d_Ellipse.hxx>
#include <Geom2dAPI_Interpolate.hxx>
#include <TColStd_HArray1OfBoolean.hxx>
#include <TColgp_Array1OfVec2d.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <GeomAPI.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <QJsonArray>
#include <QStringList>
#include <cmath>

namespace sketch {

gp_Pnt toSpace(const Sketch& s, const gp_Pnt2d& p) {
    const gp_Ax3& a = s.plane;
    return a.Location().Translated(gp_Vec(a.XDirection()) * p.X() + gp_Vec(a.YDirection()) * p.Y());
}

gp_Pnt2d toPlane(const Sketch& s, const gp_Pnt& p) {
    const gp_Vec d(s.plane.Location(), p);
    return gp_Pnt2d(d.Dot(gp_Vec(s.plane.XDirection())), d.Dot(gp_Vec(s.plane.YDirection())));
}

TopoDS_Shape edgeOf(const Sketch& s, const Element& e) {
    const double tiny = 1e-9;
    try {
        switch (e.type) {
            case Element::Type::Segment:
                if (e.a.Distance(e.b) < tiny) return TopoDS_Shape();
                return BRepBuilderAPI_MakeEdge(toSpace(s, e.a), toSpace(s, e.b)).Shape();
            case Element::Type::Arc: {
                const double r = e.a.Distance(e.c);
                if (r < tiny || e.a.Distance(e.b) < tiny) return TopoDS_Shape();
                const gp_Ax2 axis(toSpace(s, e.c), s.plane.Direction(), s.plane.XDirection());
                const double from = std::atan2(e.a.Y() - e.c.Y(), e.a.X() - e.c.X());
                double to = std::atan2(e.b.Y() - e.c.Y(), e.b.X() - e.c.X());
                while (to <= from) to += 2 * M_PI;  // counterclockwise from a to b
                return BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(gp_Circ(axis, r), from, to, Standard_True).Value()).Shape();
            }
            case Element::Type::Circle: {
                if (e.r < tiny) return TopoDS_Shape();
                const gp_Ax2 axis(toSpace(s, e.c), s.plane.Direction(), s.plane.XDirection());
                return BRepBuilderAPI_MakeEdge(gp_Circ(axis, e.r)).Shape();
            }
            case Element::Type::Curve:
            case Element::Type::Ellipse:
            case Element::Type::Spline: {
                const Handle(Geom2d_Curve) c = curve2dOf(e);
                if (c.IsNull()) return TopoDS_Shape();
                return BRepBuilderAPI_MakeEdge(GeomAPI::To3d(c, gp_Pln(s.plane))).Shape();
            }
            case Element::Type::Point:
                return TopoDS_Shape();  // a point has no edge (a vertex of the shape)
        }
    } catch (const Standard_Failure&) {
    }
    return TopoDS_Shape();
}

Handle(Geom2d_Curve) curve2dOf(const Element& e) {
    const double tiny = 1e-9;
    try {
        switch (e.type) {
            case Element::Type::Curve:
                return Handle(Geom2d_Curve)(e.curve);
            case Element::Type::Ellipse: {
                const double major = e.a.Distance(e.c), minor = e.r;
                if (major < tiny || minor < tiny) return nullptr;
                const gp_Dir2d along(gp_Vec2d(e.c, e.a));
                if (std::abs(major - minor) < tiny) return new Geom2d_Circle(gp_Ax2d(e.c, along), major);
                if (major >= minor) return new Geom2d_Ellipse(gp_Ax2d(e.c, along), major, minor);
                // The other axis is the longer one.
                return new Geom2d_Ellipse(gp_Ax2d(e.c, gp_Dir2d(-along.Y(), along.X())), minor, major);
            }
            case Element::Type::Spline: {
                const int n = int(e.points.size());
                if (n < 2) return nullptr;
                if (e.bezier) {  // cubic pieces end to end: a degree 3 B-spline, its nodes as triple knots
                    if (n < 4 || (n - 1) % 3 != 0) return nullptr;
                    const int pieces = (n - 1) / 3;
                    for (int k = 0; k < pieces; ++k) {
                        double extent = 0;
                        for (int j = 1; j <= 3; ++j) extent = std::max(extent, e.points[3 * k].Distance(e.points[3 * k + j]));
                        if (extent < tiny) return nullptr;  // a piece of no length
                    }
                    TColgp_Array1OfPnt2d poles(1, n);
                    for (int i = 0; i < n; ++i) poles(i + 1) = e.points[i];
                    TColStd_Array1OfReal knots(1, pieces + 1);
                    TColStd_Array1OfInteger mults(1, pieces + 1);
                    for (int k = 0; k <= pieces; ++k) {
                        knots(k + 1) = k;
                        mults(k + 1) = k == 0 || k == pieces ? 4 : 3;
                    }
                    return new Geom2d_BSplineCurve(poles, knots, mults, 3);
                }
                for (int i = 1; i < n; ++i)
                    if (e.points[i].Distance(e.points[i - 1]) < tiny) return nullptr;
                Handle(TColgp_HArray1OfPnt2d) pts = new TColgp_HArray1OfPnt2d(1, n);
                for (int i = 0; i < n; ++i) pts->SetValue(i + 1, e.points[i]);
                if (e.interpolate) {
                    Geom2dAPI_Interpolate interpolation(pts, Standard_False, 1e-9);
                    if (e.hasStartTangent || e.hasEndTangent) {  // tangents imposed at its ends
                        TColgp_Array1OfVec2d tangents(1, n);
                        Handle(TColStd_HArray1OfBoolean) flags = new TColStd_HArray1OfBoolean(1, n, Standard_False);
                        for (int i = 1; i <= n; ++i) tangents(i) = gp_Vec2d(0, 0);
                        if (e.hasStartTangent && e.startTangent.Magnitude() > tiny) {
                            tangents(1) = e.startTangent;
                            flags->SetValue(1, Standard_True);
                        }
                        if (e.hasEndTangent && e.endTangent.Magnitude() > tiny) {
                            tangents(n) = e.endTangent;
                            flags->SetValue(n, Standard_True);
                        }
                        interpolation.Load(tangents, flags, Standard_True);
                    }
                    interpolation.Perform();
                    if (!interpolation.IsDone()) return nullptr;
                    return Handle(Geom2d_Curve)(interpolation.Curve());
                }
                // The points are the poles: a clamped, uniform B-spline (degree 3 at most).
                const int degree = std::min(3, n - 1);
                const int nbKnots = n - degree + 1;
                TColStd_Array1OfReal knots(1, nbKnots);
                TColStd_Array1OfInteger mults(1, nbKnots);
                for (int k = 1; k <= nbKnots; ++k) {
                    knots(k) = double(k - 1) / (nbKnots - 1);
                    mults(k) = k == 1 || k == nbKnots ? degree + 1 : 1;
                }
                return new Geom2d_BSplineCurve(pts->Array1(), knots, mults, degree);
            }
            default:
                return nullptr;
        }
    } catch (const Standard_Failure&) {
        return nullptr;
    }
}

Element curveElement(const Handle(Geom2d_BSplineCurve)& curve) {
    Element e;
    e.type = Element::Type::Curve;
    e.curve = curve;
    e.a = curve->StartPoint();
    e.b = curve->EndPoint();
    return e;
}

TopoDS_Shape build(const Sketch& s, QString* error, std::vector<int>* auxiliary) {
    if (auxiliary) auxiliary->clear();
    try {
        // One vertex per distinct point (coincident ends share it).
        double scale = 1;
        for (const Element& e : s.elements) {
            for (const gp_Pnt2d& p : {e.a, e.b, e.c}) scale = std::max({scale, std::abs(p.X()), std::abs(p.Y())});
            for (const gp_Pnt2d& p : e.points) scale = std::max({scale, std::abs(p.X()), std::abs(p.Y())});
        }
        const double tolerance = 1e-9 * scale;
        std::vector<std::pair<gp_Pnt2d, TopoDS_Vertex>> vertices;
        auto vertexAt = [&](const gp_Pnt2d& p) {
            for (const auto& [q, v] : vertices)
                if (q.Distance(p) <= tolerance) return v;
            const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(toSpace(s, p)).Vertex();
            vertices.push_back({p, v});
            return v;
        };
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        std::vector<TopoDS_Shape> edges;
        for (const Element& e : s.elements) {
            if (e.type == Element::Type::Point || edgeOf(s, e).IsNull()) continue;  // a point, or degenerate
            TopoDS_Shape edge;
            switch (e.type) {
                case Element::Type::Segment:
                    edge = BRepBuilderAPI_MakeEdge(vertexAt(e.a), vertexAt(e.b)).Shape();
                    break;
                case Element::Type::Arc: {
                    const TopoDS_Edge free = TopoDS::Edge(edgeOf(s, e));
                    double first = 0, last = 0;
                    const Handle(Geom_Curve) curve = BRep_Tool::Curve(free, first, last);
                    edge = BRepBuilderAPI_MakeEdge(curve, vertexAt(e.a), vertexAt(e.b), first, last).Shape();
                    break;
                }
                case Element::Type::Circle:
                    edge = edgeOf(s, e);
                    break;
                case Element::Type::Point:
                case Element::Type::Ellipse:
                    edge = edgeOf(s, e);  // a point: none (below); an ellipse: closed
                    break;
                case Element::Type::Spline:
                case Element::Type::Curve: {
                    const TopoDS_Edge free = TopoDS::Edge(edgeOf(s, e));
                    double first = 0, last = 0;
                    const Handle(Geom_Curve) curve = BRep_Tool::Curve(free, first, last);
                    const bool spline = e.type == Element::Type::Spline;
                    edge = BRepBuilderAPI_MakeEdge(curve, vertexAt(spline ? e.points.front() : e.a),
                                                   vertexAt(spline ? e.points.back() : e.b), first, last)
                               .Shape();
                    break;
                }
            }
            if (edge.IsNull()) continue;
            edges.push_back(edge);
            builder.Add(compound, edge);
            if (auxiliary && e.auxiliary) auxiliary->push_back(int(edges.size()));
        }
        // The centers of arcs, circles and ellipses, and the points: points of the
        // sketch too (vertices).
        int centers = 0;
        for (const Element& e : s.elements)
            if (e.type == Element::Type::Arc || e.type == Element::Type::Circle || e.type == Element::Type::Ellipse ||
                e.type == Element::Type::Point) {
                const int before = int(vertices.size());
                const TopoDS_Vertex v = vertexAt(e.type == Element::Type::Point ? e.a : e.c);
                if (int(vertices.size()) > before) {  // not already an end of something
                    builder.Add(compound, v);
                    ++centers;
                }
            }
        if (edges.empty() && centers == 0) {
            if (error) *error = "The sketch is empty.";
            return TopoDS_Shape();
        }
        if (edges.size() == 1 && centers == 0) return edges.front();
        return compound;
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("OpenCascade error: %1").arg(e.GetMessageString());
        return TopoDS_Shape();
    }
}

std::vector<std::pair<Ref, gp_Pnt2d>> snapPoints(const Sketch& s) {
    using P = Ref::Part;
    using T = Element::Type;
    std::vector<std::pair<Ref, gp_Pnt2d>> points{{Ref{-1, P::Start}, gp_Pnt2d(0, 0)}};  // the plane's origin
    for (int i = 0; i < int(s.elements.size()); ++i) {
        const Element& e = s.elements[i];
        switch (e.type) {
            case T::Segment:
            case T::Curve:
                points.push_back({Ref{i, P::Start}, e.a});
                points.push_back({Ref{i, P::End}, e.b});
                break;
            case T::Arc:
                points.push_back({Ref{i, P::Start}, e.a});
                points.push_back({Ref{i, P::End}, e.b});
                points.push_back({Ref{i, P::Center}, e.c});
                break;
            case T::Circle:
                points.push_back({Ref{i, P::Center}, e.c});
                break;
            case T::Point:
                points.push_back({Ref{i, P::Start}, e.a});
                break;
            case T::Ellipse:
                points.push_back({Ref{i, P::Center}, e.c});
                points.push_back({Ref{i, P::Start}, e.a});
                break;
            case T::Spline:
                for (int k = 0; k < int(e.points.size()); ++k) {
                    const bool first = k == 0, last = k + 1 == int(e.points.size());
                    points.push_back({first ? Ref{i, P::Start} : last ? Ref{i, P::End} : Ref{i, P::Pole, k}, e.points[k]});
                }
                break;
        }
    }
    return points;
}

bool arcThrough(const gp_Pnt2d& start, const gp_Pnt2d& end, const gp_Pnt2d& through, Element& arc) {
    // The center: equidistant from the three points.
    const double ax = start.X(), ay = start.Y(), bx = end.X(), by = end.Y(), cx = through.X(), cy = through.Y();
    const double d = 2 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by));
    const double size = std::max({start.Distance(end), start.Distance(through), end.Distance(through)});
    if (size < 1e-12 || std::abs(d) < 1e-12 * size * size) return false;
    const double a2 = ax * ax + ay * ay, b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
    const gp_Pnt2d center((a2 * (by - cy) + b2 * (cy - ay) + c2 * (ay - by)) / d,
                          (a2 * (cx - bx) + b2 * (ax - cx) + c2 * (bx - ax)) / d);
    // Counterclockwise from start to end when the third point is on that side.
    auto angle = [&](const gp_Pnt2d& p) {
        double t = std::atan2(p.Y() - center.Y(), p.X() - center.X()) - std::atan2(ay - center.Y(), ax - center.X());
        while (t < 0) t += 2 * M_PI;
        return t;
    };
    const bool ccw = angle(through) < angle(end);
    arc.type = Element::Type::Arc;
    arc.c = center;
    arc.a = ccw ? start : end;
    arc.b = ccw ? end : start;
    return true;
}

double radiusOf(const Element& e) {
    return e.type == Element::Type::Circle ? e.r : e.type == Element::Type::Arc ? e.a.Distance(e.c) : 0;  // a curve: 0
}

gp_Pnt2d pointOf(const Sketch& s, const Ref& r) {
    if (r.element < 0 || r.element >= int(s.elements.size())) return gp_Pnt2d(0, 0);
    const Element& e = s.elements[r.element];
    if (e.type == Element::Type::Spline && !e.points.empty()) {
        if (r.part == Ref::Part::Start) return e.points.front();
        if (r.part == Ref::Part::End) return e.points.back();
        if (r.part == Ref::Part::Pole && r.index >= 0 && r.index < int(e.points.size())) return e.points[r.index];
    }
    return r.part == Ref::Part::Start ? e.a : r.part == Ref::Part::End ? e.b : e.c;
}

gp_Pnt2d pointOn(const Element& e, double t) {
    switch (e.type) {
        case Element::Type::Segment:
            return gp_Pnt2d(e.a.XY() + (e.b.XY() - e.a.XY()) * t);
        case Element::Type::Arc: {
            const double from = std::atan2(e.a.Y() - e.c.Y(), e.a.X() - e.c.X());
            double to = std::atan2(e.b.Y() - e.c.Y(), e.b.X() - e.c.X());
            while (to <= from) to += 2 * M_PI;
            const double u = from + (to - from) * t, r = radiusOf(e);
            return gp_Pnt2d(e.c.X() + r * std::cos(u), e.c.Y() + r * std::sin(u));
        }
        case Element::Type::Circle: {
            const double u = 2 * M_PI * t;
            return gp_Pnt2d(e.c.X() + e.r * std::cos(u), e.c.Y() + e.r * std::sin(u));
        }
        case Element::Type::Point:
            return e.a;
        case Element::Type::Curve:
        case Element::Type::Ellipse:
        case Element::Type::Spline: {
            const Handle(Geom2d_Curve) c = curve2dOf(e);
            if (c.IsNull()) return e.type == Element::Type::Spline && !e.points.empty() ? e.points.front() : e.a;
            return c->Value(c->FirstParameter() + (c->LastParameter() - c->FirstParameter()) * t);
        }
    }
    return e.a;
}

// ---------------------------------------------------------------------------
// Constraints and solver
// ---------------------------------------------------------------------------

namespace {

using T = Element::Type;
using P = Ref::Part;

bool isRound(const Sketch& s, const Ref& r) {
    return r.part == P::Curve && r.element >= 0 && (s.elements[r.element].type == T::Arc || s.elements[r.element].type == T::Circle);
}
bool isHandleLine(const Sketch& s, const Ref& r) {
    if (r.part != P::Handle || r.element < 0 || r.element >= int(s.elements.size())) return false;
    const Element& e = s.elements[size_t(r.element)];
    return e.type == T::Spline && e.bezier && r.index > 0 && r.index < int(e.points.size()) - 1 && r.index % 3 != 0;
}
/// A handle's node (point number): the node next to it.
int handleNode(int index) { return index % 3 == 1 ? index - 1 : index + 1; }
bool isSegment(const Sketch& s, const Ref& r) {
    if (isHandleLine(s, r)) return true;  // (a path's handle: a line too)
    return r.part == P::Curve && r.element >= 0 && s.elements[r.element].type == T::Segment;
}
/// A free-form curve: a fixed curve (a projected edge neither a line nor a circle in the plane), a spline or an
/// ellipse (tangent / perpendicular at a foot point).
bool isFreeCurve(const Sketch& s, const Ref& r) {
    if (r.part != P::Curve || r.element < 0) return false;
    const T t = s.elements[r.element].type;
    return t == T::Curve || t == T::Spline || t == T::Ellipse;
}
bool isFreeForm(T t) { return t == T::Curve || t == T::Spline || t == T::Ellipse; }
/// The junctions (sign codes >= 2) already made tangent between these two elements (a closed pair: the second
/// Tangent goes to the other junction).
std::set<long> usedJunctions(const Sketch& s, const Constraint& c) {
    std::set<long> used;
    for (const Constraint& o : s.constraints)
        if (&o != &c && o.type == Constraint::Type::Tangent && o.sign >= 2 &&
            ((o.first.element == c.first.element && o.second.element == c.second.element) ||
             (o.first.element == c.second.element && o.second.element == c.first.element)))
            used.insert(std::lround(o.sign));
    return used;
}
/// The point of a fixed curve nearest to `p`: its parameter (the nearest end if no perpendicular foot).
double footOn(const Handle(Geom2d_Curve)& curve, const gp_XY& p) {
    const gp_Pnt2d at(p);
    try {
        Geom2dAPI_ProjectPointOnCurve projector(at, curve);
        if (projector.NbPoints() > 0) return projector.LowerDistanceParameter();
    } catch (const Standard_Failure&) {
    }
    return at.Distance(curve->Value(curve->FirstParameter())) <= at.Distance(curve->Value(curve->LastParameter()))
               ? curve->FirstParameter()
               : curve->LastParameter();
}
/// Where a point of an element is among the element's unknowns (x then y);
/// -1: the element has no such point; -2: a point of a fixed curve (no unknown).
int slotOf(const Element& e, P part, int index) {
    switch (e.type) {
        case T::Segment: return part == P::Start ? 0 : part == P::End ? 2 : -1;
        case T::Arc: return part == P::Center ? 0 : part == P::Start ? 2 : part == P::End ? 4 : -1;
        case T::Circle: return part == P::Center ? 0 : -1;
        case T::Point: return part == P::Start ? 0 : -1;
        case T::Ellipse: return part == P::Center ? 0 : part == P::Start ? 2 : -1;
        case T::Curve: return part == P::Start || part == P::End ? -2 : -1;
        case T::Spline: {
            const int n = int(e.points.size());
            if (part == P::Start) return 0;
            if (part == P::End) return 2 * (n - 1);
            if (part == P::Pole && index >= 0 && index < n) return 2 * index;
            return -1;
        }
    }
    return -1;
}

/// The number of unknowns of an element: segment a, b; arc c, a, b; circle c,
/// r; point a; ellipse c, a, r; spline its points; a fixed curve none.
int sizeOf(const Element& e) {
    switch (e.type) {
        case T::Segment: return 4;
        case T::Arc: return 6;
        case T::Circle: return 3;
        case T::Point: return 2;
        case T::Ellipse: return 5;
        case T::Spline: return 2 * int(e.points.size());
        case T::Curve: return 0;
    }
    return 0;
}

bool isValidPoint(const Sketch& s, const Ref& r) {
    if (r.element < 0) return r.part == P::Start;  // the origin
    if (r.element >= int(s.elements.size()) || r.part == P::Curve) return false;
    return slotOf(s.elements[r.element], r.part, r.index) != -1;
}

struct Layout {
    std::vector<int> offset;
    int size = 0;
    explicit Layout(const Sketch& s) {
        for (const Element& e : s.elements) {
            offset.push_back(size);
            size += sizeOf(e);
        }
    }
};

std::vector<double> pack(const Sketch& s, const Layout& l) {
    std::vector<double> x(l.size);
    for (size_t i = 0; i < s.elements.size(); ++i) {
        const Element& e = s.elements[i];
        double* p = x.data() + l.offset[i];
        switch (e.type) {
            case T::Segment: p[0] = e.a.X(), p[1] = e.a.Y(), p[2] = e.b.X(), p[3] = e.b.Y(); break;
            case T::Arc:
                p[0] = e.c.X(), p[1] = e.c.Y(), p[2] = e.a.X(), p[3] = e.a.Y(), p[4] = e.b.X(), p[5] = e.b.Y();
                break;
            case T::Circle: p[0] = e.c.X(), p[1] = e.c.Y(), p[2] = e.r; break;
            case T::Point: p[0] = e.a.X(), p[1] = e.a.Y(); break;
            case T::Ellipse: p[0] = e.c.X(), p[1] = e.c.Y(), p[2] = e.a.X(), p[3] = e.a.Y(), p[4] = e.r; break;
            case T::Spline:
                for (size_t k = 0; k < e.points.size(); ++k) p[2 * k] = e.points[k].X(), p[2 * k + 1] = e.points[k].Y();
                break;
            case T::Curve: break;
        }
    }
    return x;
}

void unpack(Sketch& s, const Layout& l, const std::vector<double>& x) {
    for (size_t i = 0; i < s.elements.size(); ++i) {
        Element& e = s.elements[i];
        const double* p = x.data() + l.offset[i];
        switch (e.type) {
            case T::Segment: e.a.SetCoord(p[0], p[1]), e.b.SetCoord(p[2], p[3]); break;
            case T::Arc: e.c.SetCoord(p[0], p[1]), e.a.SetCoord(p[2], p[3]), e.b.SetCoord(p[4], p[5]); break;
            case T::Circle: e.c.SetCoord(p[0], p[1]), e.r = std::abs(p[2]); break;
            case T::Point: e.a.SetCoord(p[0], p[1]); break;
            case T::Ellipse: e.c.SetCoord(p[0], p[1]), e.a.SetCoord(p[2], p[3]), e.r = std::abs(p[4]); break;
            case T::Spline:
                for (size_t k = 0; k < e.points.size(); ++k) e.points[k].SetCoord(p[2 * k], p[2 * k + 1]);
                break;
            case T::Curve: break;
        }
    }
}

/// The unknowns of a reference: a point's two, a curve's all.
std::vector<int> unknownsOf(const Sketch& s, const Layout& l, const Ref& r) {
    if (r.element < 0) return {};
    const Element& e = s.elements[r.element];
    const int o = l.offset[r.element];
    if (r.part == P::Curve) {
        std::vector<int> all;
        for (int k = 0; k < sizeOf(e); ++k) all.push_back(o + k);
        return all;
    }
    if (r.part == P::Handle) {  // its node and its point
        const int a = slotOf(e, P::Pole, handleNode(r.index)), b = slotOf(e, P::Pole, r.index);
        if (a < 0 || b < 0) return {};
        return {o + a, o + a + 1, o + b, o + b + 1};
    }
    const int slot = slotOf(e, r.part, r.index);
    if (slot < 0) return {};
    return {o + slot, o + slot + 1};
}

struct Eval {
    const Sketch& s;
    const Layout& l;
    const std::vector<double>& x;
    gp_XY point(const Ref& r) const {
        if (r.element < 0) return gp_XY(0, 0);
        const Element& e = s.elements[r.element];
        const int slot = slotOf(e, r.part, r.index);
        if (slot < 0) return pointOf(s, r).XY();  // a fixed curve's end (constant)
        const int o = l.offset[r.element];
        return gp_XY(x[o + slot], x[o + slot + 1]);
    }
    gp_XY a(int i) const { return point(Ref{i, P::Start}); }
    /// The ends of a line: a segment's, or a path's handle line (its node, then its point).
    gp_XY lineA(const Ref& r) const {
        if (r.part != P::Handle) return a(r.element);
        Ref node{r.element, P::Pole};
        node.index = handleNode(r.index);
        if (node.index == 0) node.part = P::Start;
        else if (node.index == int(s.elements[size_t(r.element)].points.size()) - 1) node.part = P::End;
        return point(node);
    }
    gp_XY lineB(const Ref& r) const {
        if (r.part != P::Handle) return b(r.element);
        Ref h{r.element, P::Pole};
        h.index = r.index;
        return point(h);
    }
    gp_XY b(int i) const { return point(Ref{i, P::End}); }
    gp_XY c(int i) const { return point(Ref{i, P::Center}); }
    double radius(int i) const {
        const int o = l.offset[i];
        return s.elements[i].type == T::Circle ? x[o + 2] : (a(i) - c(i)).Modulus();
    }
};

double safe(double v) {
    return std::max(v, 1e-12);
}

/// A free-form element's curve with the unknowns' current values (a spline's points, an ellipse's center, vertex
/// and radius; a fixed curve as it is).
Handle(Geom2d_Curve) liveCurve(const Sketch& s, const Layout& l, const std::vector<double>& x, int i) {
    Element e = s.elements[i];
    const double* p = x.data() + l.offset[i];
    if (e.type == T::Spline)
        for (size_t k = 0; k < e.points.size(); ++k) e.points[k].SetCoord(p[2 * k], p[2 * k + 1]);
    else if (e.type == T::Ellipse)
        e.c.SetCoord(p[0], p[1]), e.a.SetCoord(p[2], p[3]), e.r = std::abs(p[4]);
    return curve2dOf(e);
}

void residuals(const Sketch& s, const Layout& l, const std::vector<double>& x, std::vector<double>& f) {
    f.clear();
    const Eval e{s, l, x};
    for (int i = 0; i < int(s.elements.size()); ++i)  // an arc's end stays on its circle
        if (s.elements[i].type == T::Arc) f.push_back((e.b(i) - e.c(i)).Modulus() - (e.a(i) - e.c(i)).Modulus());
    for (int i = 0; i < int(s.elements.size()); ++i) {  // a path's smooth nodes: their handles aligned (and as long)
        const Element& el = s.elements[i];
        if (el.type != T::Spline || !el.bezier) continue;
        const double* p = x.data() + l.offset[i];
        auto at = [p](int k) { return gp_XY(p[2 * k], p[2 * k + 1]); };
        const int nodes = (int(el.points.size()) - 1) / 3;
        const int last = int(el.points.size()) - 1;
        // Closed (its start coincident with its end): the junction a node too, its handles the last and the first.
        bool closed = false;
        for (const Constraint& c : s.constraints)
            if (c.type == Constraint::Type::Coincident && c.first.element == i && c.second.element == i &&
                ((c.first.part == P::Start && c.second.part == P::End) || (c.first.part == P::End && c.second.part == P::Start)))
                closed = true;
        for (int j = closed ? 0 : 1; j < nodes && j < int(el.nodes.size()); ++j) {
            if (el.nodes[j] == Element::Node::Corner) continue;
            const int before = j == 0 ? last - 1 : 3 * j - 1;  // (the junction: the last handle before it)
            const gp_XY in = at(before), node = at(3 * j), out = at(3 * j + 1);
            const gp_XY u = node - in, v = out - node;
            if (el.nodes[j] == Element::Node::Symmetric) {
                f.push_back(v.X() - u.X());
                f.push_back(v.Y() - u.Y());
            } else {
                // Aligned, the same way: their angle (not its sine, which a cusp satisfies too), times their lengths
                // as they were (shortening a handle to nothing does not satisfy it: they turn).
                const double scale = (el.points[size_t(3 * j)].Distance(el.points[size_t(before)]) +
                                      el.points[size_t(3 * j)].Distance(el.points[size_t(3 * j + 1)])) / 2;
                f.push_back(std::atan2(u.Crossed(v), u.Dot(v)) * safe(scale));
            }
        }
    }
    for (const Constraint& c : s.constraints) {
        const int i = c.first.element, j = c.second.element;
        switch (c.type) {
            case Constraint::Type::Coincident:
                if (c.second.isPoint()) {
                    const gp_XY d = e.point(c.first) - e.point(c.second);
                    f.push_back(d.X());
                    f.push_back(d.Y());
                } else if (isFreeForm(s.elements[j].type)) {  // on the curve: its signed distance at its foot
                    const Handle(Geom2d_Curve) curve = liveCurve(s, l, x, j);
                    if (curve.IsNull()) {
                        f.push_back(0);
                        break;
                    }
                    const gp_XY p = e.point(c.first);
                    gp_Pnt2d foot;
                    gp_Vec2d tangent;
                    curve->D1(footOn(curve, p), foot, tangent);
                    const double n = tangent.Magnitude();
                    f.push_back(n > 1e-12 ? tangent.XY().Crossed(p - foot.XY()) / n : (p - foot.XY()).Modulus());
                } else if (s.elements[j].type == T::Segment) {  // the point on the line
                    const gp_XY d = e.lineB(c.second) - e.lineA(c.second);
                    f.push_back(d.Crossed(e.point(c.first) - e.lineA(c.second)) / safe(d.Modulus()));
                } else {  // on the circle
                    f.push_back((e.point(c.first) - e.c(j)).Modulus() - e.radius(j));
                }
                break;
            case Constraint::Type::Horizontal: f.push_back(e.lineA(c.first).Y() - e.lineB(c.first).Y()); break;
            case Constraint::Type::Vertical: f.push_back(e.lineA(c.first).X() - e.lineB(c.first).X()); break;
            case Constraint::Type::Perpendicular:
                if (isFreeForm(s.elements[j].type)) {
                    // A free-form curve: the segment perpendicular to it at the foot of its nearer end.
                    const Handle(Geom2d_Curve) curve = liveCurve(s, l, x, j);
                    if (curve.IsNull()) {
                        f.push_back(0);
                        break;
                    }
                    const gp_XY end = c.reversed ? e.lineB(c.first) : e.lineA(c.first), d1 = e.lineB(c.first) - e.lineA(c.first);
                    gp_Pnt2d foot;
                    gp_Vec2d tangent;
                    curve->D1(footOn(curve, end), foot, tangent);
                    f.push_back(d1.Dot(tangent.XY()) / safe(d1.Modulus() * tangent.Magnitude()));
                    break;
                }
                [[fallthrough]];
            case Constraint::Type::Parallel: {
                const gp_XY d1 = e.lineB(c.first) - e.lineA(c.first), d2 = e.lineB(c.second) - e.lineA(c.second);
                const double n = safe(d1.Modulus() * d2.Modulus());
                f.push_back((c.type == Constraint::Type::Parallel ? d1.Crossed(d2) : d1.Dot(d2)) / n);
                break;
            }
            case Constraint::Type::Equal:
                if (s.elements[i].type == T::Segment)
                    f.push_back((e.lineB(c.first) - e.lineA(c.first)).Modulus() - (e.lineB(c.second) - e.lineA(c.second)).Modulus());
                else
                    f.push_back(e.radius(i) - e.radius(j));
                break;
            case Constraint::Type::Tangent:
                if (c.first.part == P::Curve && isFreeForm(s.elements[i].type) && isFreeForm(s.elements[j].type)) {
                    // Two free-form curves: at the ends where they meet (chosen once: sign / reversed = the end),
                    // their tangents along one line.
                    const Handle(Geom2d_Curve) a = liveCurve(s, l, x, i), b = liveCurve(s, l, x, j);
                    if (a.IsNull() || b.IsNull()) {
                        f.push_back(0);
                        break;
                    }
                    gp_Pnt2d pa, pb;
                    gp_Vec2d ta, tb;
                    a->D1(c.sign < 0 ? a->LastParameter() : a->FirstParameter(), pa, ta);
                    b->D1(c.reversed ? b->LastParameter() : b->FirstParameter(), pb, tb);
                    // Smooth through the junction: into it along the first, out of it along the second (an angle,
                    // so that a cusp, turned back, does not count).
                    const gp_XY in = c.sign < 0 ? ta.XY() : -ta.XY(), out = c.reversed ? -tb.XY() : tb.XY();
                    f.push_back(std::atan2(in.Crossed(out), in.Dot(out)));
                    break;
                }
                if (isFreeForm(s.elements[j].type)) {  // a free-form curve (projected, spline, ellipse)
                    const Handle(Geom2d_Curve) curve = liveCurve(s, l, x, j);
                    if (curve.IsNull()) {
                        f.push_back(0);
                        if (isSegment(s, c.first)) f.push_back(0);
                        break;
                    }
                    if (isSegment(s, c.first) && c.sign >= 2) {  // a junction: smooth there
                        const int code = int(std::lround(c.sign)) - 2;
                        const bool lineEnd = code / 2 == 1, curveEnd = code % 2 == 1;
                        const gp_XY A = e.lineA(c.first), B = e.lineB(c.first);
                        const gp_XY out = lineEnd ? A - B : B - A;
                        gp_Pnt2d p;
                        gp_Vec2d t;
                        curve->D1(curveEnd ? curve->LastParameter() : curve->FirstParameter(), p, t);
                        const gp_XY in = curveEnd ? t.XY() : -t.XY();
                        f.push_back(std::atan2(in.Crossed(out), in.Dot(out)));
                        break;
                    }
                    if (isSegment(s, c.first)) {
                        // The segment's nearer end on the curve, the segment along the curve's tangent there.
                        const gp_XY end = c.reversed ? e.lineB(c.first) : e.lineA(c.first), d = e.lineB(c.first) - e.lineA(c.first);
                        gp_Pnt2d foot;
                        gp_Vec2d tangent;
                        curve->D1(footOn(curve, end), foot, tangent);
                        f.push_back(d.Crossed(tangent.XY()) / safe(d.Modulus() * tangent.Magnitude()));
                        f.push_back(d.Crossed(foot.XY() - e.lineA(c.first)) / safe(d.Modulus()));
                    } else if (c.sign >= 2) {  // an arc's end on the curve's end: smooth there
                        const int code = int(std::lround(c.sign)) - 2;
                        const bool arcEnd = code / 2 == 1, curveEnd = code % 2 == 1;
                        const gp_XY r = (arcEnd ? e.b(i) : e.a(i)) - e.c(i);
                        const gp_XY ccw(-r.Y(), r.X());
                        const gp_XY in = arcEnd ? ccw : -ccw;  // the arc going into the junction
                        gp_Pnt2d p;
                        gp_Vec2d t;
                        curve->D1(curveEnd ? curve->LastParameter() : curve->FirstParameter(), p, t);
                        const gp_XY out = curveEnd ? -t.XY() : t.XY();  // the curve leaving it
                        f.push_back(std::atan2(in.Crossed(out), in.Dot(out)));
                    } else {  // an arc / circle: its center at its radius from the curve
                        const gp_XY center = e.c(i);
                        f.push_back((curve->Value(footOn(curve, center)).XY() - center).Modulus() - e.radius(i));
                    }
                    break;
                }
                if (c.sign >= 2) {  // a junction (the line's end on the arc's end): smooth there
                    const int code = int(std::lround(c.sign)) - 2;
                    const bool lineEnd = code / 2 == 1, arcEnd = code % 2 == 1;
                    const gp_XY A = e.lineA(c.first), B = e.lineB(c.first);
                    const gp_XY out = lineEnd ? A - B : B - A;  // the line leaving the junction
                    const gp_XY r = (arcEnd ? e.b(j) : e.a(j)) - e.c(j);
                    const gp_XY ccw(-r.Y(), r.X());              // the arc's counterclockwise tangent there
                    const gp_XY in = arcEnd ? ccw : -ccw;         // the arc going into the junction
                    f.push_back(std::atan2(in.Crossed(out), in.Dot(out)));
                    break;
                }
                if (isSegment(s, c.first)) {  // the line (a segment, a handle line) at the radius from the center
                    const gp_XY d = e.lineB(c.first) - e.lineA(c.first);
                    f.push_back(c.sign * d.Crossed(e.c(j) - e.lineA(c.first)) / safe(d.Modulus()) - e.radius(j));
                } else {
                    const double d = (e.c(i) - e.c(j)).Modulus();
                    f.push_back(c.sign > 0 ? d - (e.radius(i) + e.radius(j)) : d - std::abs(e.radius(i) - e.radius(j)));
                }
                break;
            case Constraint::Type::Distance:
                if (c.measure) break;
                if (c.second.isPoint()) {
                    f.push_back((e.point(c.first) - e.point(c.second)).Modulus() - c.value);
                } else {  // from the point to the segment's line, on its side
                    const gp_XY d = e.lineB(c.second) - e.lineA(c.second);
                    f.push_back(c.sign * d.Crossed(e.point(c.first) - e.lineA(c.second)) / safe(d.Modulus()) - c.value);
                }
                break;
            case Constraint::Type::HorizontalDistance:
                if (!c.measure) f.push_back(c.sign * (e.point(c.second).X() - e.point(c.first).X()) - c.value);
                break;
            case Constraint::Type::VerticalDistance:
                if (!c.measure) f.push_back(c.sign * (e.point(c.second).Y() - e.point(c.first).Y()) - c.value);
                break;
            case Constraint::Type::Radius:
                if (!c.measure) f.push_back(e.radius(i) - c.value);
                break;
            case Constraint::Type::Angle: {
                if (c.measure) break;
                const gp_XY d1 = e.lineB(c.first) - e.lineA(c.first), d2 = (e.lineB(c.second) - e.lineA(c.second)) * (c.reversed ? -1 : 1);
                double r = std::atan2(d1.Crossed(d2), d1.Dot(d2)) - c.sign * c.value * M_PI / 180;
                while (r > M_PI) r -= 2 * M_PI;
                while (r < -M_PI) r += 2 * M_PI;
                f.push_back(r);
                break;
            }
            case Constraint::Type::Anchor: {
                const gp_XY p = e.point(c.first);
                f.push_back(p.X() - c.target.X());
                f.push_back(p.Y() - c.target.Y());
                break;
            }
        }
    }
}

double largest(const std::vector<double>& f) {
    double m = 0;
    for (double v : f) m = std::max(m, std::abs(v));
    return m;
}

/// The Jacobian (numerical, central differences), m x n, row major.
std::vector<double> jacobian(const Sketch& s, const Layout& l, std::vector<double> x, size_t m) {
    const size_t n = x.size();
    std::vector<double> J(m * n), plus, minus;
    for (size_t k = 0; k < n; ++k) {
        const double keep = x[k], h = 1e-7 * std::max(1.0, std::abs(keep));
        x[k] = keep + h;
        residuals(s, l, x, plus);
        x[k] = keep - h;
        residuals(s, l, x, minus);
        x[k] = keep;
        for (size_t r = 0; r < m; ++r) J[r * n + k] = (plus[r] - minus[r]) / (2 * h);
    }
    return J;
}

/// Solves A y = b (A symmetric positive definite, m x m) by Cholesky.
bool cholesky(std::vector<double> A, std::vector<double>& y, size_t m) {
    for (size_t j = 0; j < m; ++j) {
        double d = A[j * m + j];
        for (size_t k = 0; k < j; ++k) d -= A[j * m + k] * A[j * m + k];
        if (d <= 0) return false;
        d = std::sqrt(d);
        A[j * m + j] = d;
        for (size_t i = j + 1; i < m; ++i) {
            double v = A[i * m + j];
            for (size_t k = 0; k < j; ++k) v -= A[i * m + k] * A[j * m + k];
            A[i * m + j] = v / d;
        }
    }
    for (size_t i = 0; i < m; ++i) {  // L z = b
        for (size_t k = 0; k < i; ++k) y[i] -= A[i * m + k] * y[k];
        y[i] /= A[i * m + i];
    }
    for (size_t i = m; i-- > 0;) {  // L^T y = z
        for (size_t k = i + 1; k < m; ++k) y[i] -= A[k * m + i] * y[k];
        y[i] /= A[i * m + i];
    }
    return true;
}

}  // namespace

bool fits(const Sketch& s, Constraint& c) {
    using C = Constraint::Type;
    const bool p1 = isValidPoint(s, c.first), p2 = isValidPoint(s, c.second);
    switch (c.type) {
        case C::Coincident:
            if (p1 && p2) return c.first != c.second;
            if (!p1 && p2) std::swap(c.first, c.second);  // the point first
            // A point on a segment's line, a circle, or a free-form curve (projected edge, spline, ellipse).
            return isValidPoint(s, c.first) && (isSegment(s, c.second) || isRound(s, c.second) || isFreeCurve(s, c.second)) &&
                   c.first.element != c.second.element;
        case C::Horizontal:
        case C::Vertical: return isSegment(s, c.first);
        case C::Perpendicular:
            // A segment and a projected curve (any order): perpendicular at the foot of the segment's nearer end.
            if (isFreeCurve(s, c.first) && isSegment(s, c.second)) std::swap(c.first, c.second);
            if (isSegment(s, c.first) && isFreeCurve(s, c.second)) {
                const Element& seg = s.elements[c.first.element];
                const Handle(Geom2d_Curve) curve = curve2dOf(s.elements[c.second.element]);
                if (curve.IsNull()) return false;
                const double da = seg.a.Distance(curve->Value(footOn(curve, seg.a.XY())));
                const double db = seg.b.Distance(curve->Value(footOn(curve, seg.b.XY())));
                c.reversed = db < da;  // (the end b nearer)
                return true;
            }
            [[fallthrough]];
        case C::Parallel: return isSegment(s, c.first) && isSegment(s, c.second) && c.first != c.second;
        case C::Equal:
            return c.first != c.second && ((isSegment(s, c.first) && isSegment(s, c.second)) ||
                                           (isRound(s, c.first) && isRound(s, c.second)));
        case C::Distance:
            if (isSegment(s, c.first) && p2) std::swap(c.first, c.second);  // the point first
            if (isValidPoint(s, c.first) && isValidPoint(s, c.second)) return c.first != c.second;
            if (isValidPoint(s, c.first) && isSegment(s, c.second) && c.first.element != c.second.element) {
                const Element& l = s.elements[c.second.element];
                const gp_XY d = l.b.XY() - l.a.XY();
                c.sign = d.Crossed(pointOf(s, c.first).XY() - l.a.XY()) >= 0 ? 1 : -1;
                return true;
            }
            return false;
        case C::HorizontalDistance:
        case C::VerticalDistance: {
            if (!p1 || !p2 || c.first == c.second) return false;
            const gp_Pnt2d a = pointOf(s, c.first), b = pointOf(s, c.second);
            const double d = c.type == C::HorizontalDistance ? b.X() - a.X() : b.Y() - a.Y();
            c.sign = d >= 0 ? 1 : -1;
            return true;
        }
        case C::Radius: return isRound(s, c.first);
        case C::Angle: {
            if (!isSegment(s, c.first) || !isSegment(s, c.second) || c.first == c.second) return false;
            const Element& e1 = s.elements[c.first.element];
            const Element& e2 = s.elements[c.second.element];
            gp_XY d1 = e1.b.XY() - e1.a.XY(), d2 = e2.b.XY() - e2.a.XY();
            // The angle between the far ends, seen from where the lines cross.
            c.reversed = false;
            const double den = d1.Crossed(d2);
            if (std::abs(den) > 1e-12 * d1.Modulus() * d2.Modulus()) {
                const double t1 = (e2.a.XY() - e1.a.XY()).Crossed(d2) / den;
                const double t2 = (e2.a.XY() - e1.a.XY()).Crossed(d1) / den;
                c.reversed = (t1 > 0.5) != (t2 > 0.5);  // the far end of one is its start, not of the other
            }
            if (c.reversed) d2 = -d2;
            c.sign = d1.Crossed(d2) >= 0 ? 1 : -1;
            return true;
        }
        case C::Anchor: return p1 && c.first.element >= 0;
        case C::Tangent: {
            // Two free-form curves (splines, ellipses, projected curves): tangent where their ends meet.
            if (isFreeCurve(s, c.first) && isFreeCurve(s, c.second) && c.first.element != c.second.element) {
                const Handle(Geom2d_Curve) a = curve2dOf(s.elements[c.first.element]);
                const Handle(Geom2d_Curve) b = curve2dOf(s.elements[c.second.element]);
                if (a.IsNull() || b.IsNull()) return false;
                double best = Precision::Infinite();
                for (int ea = 0; ea < 2; ++ea)
                    for (int eb = 0; eb < 2; ++eb) {
                        const double d = a->Value(ea ? a->LastParameter() : a->FirstParameter())
                                             .Distance(b->Value(eb ? b->LastParameter() : b->FirstParameter()));
                        if (d < best) {
                            best = d;
                            c.sign = ea ? -1 : 1;
                            c.reversed = eb == 1;
                        }
                    }
                return true;
            }
            // A segment or an arc / circle and a projected curve (any order): the curve second.
            if (isFreeCurve(s, c.first) && (isSegment(s, c.second) || isRound(s, c.second))) std::swap(c.first, c.second);
            if ((isSegment(s, c.first) || isRound(s, c.first)) && isFreeCurve(s, c.second)) {
                const Element& one = s.elements[c.first.element];
                const Handle(Geom2d_Curve) curve = curve2dOf(s.elements[c.second.element]);
                if (curve.IsNull()) return false;
                if (isSegment(s, c.first)) {
                    // Its end on one of the curve's ends (a junction): smooth there. Both curve ends there (closed):
                    // the one whose tangent is nearer the line's. sign = 2 + 2 x (line end) + (curve end).
                    gp_XY a = one.a.XY(), b = one.b.XY();
                    if (isHandleLine(s, c.first)) {
                        a = one.points[size_t(handleNode(c.first.index))].XY();
                        b = one.points[size_t(c.first.index)].XY();
                    }
                    const double near = 1e-6 * std::max(1.0, (b - a).Modulus());
                    double best = 1e300;
                    const std::set<long> used = usedJunctions(s, c);
                    for (int le = 0; le < (isHandleLine(s, c.first) ? 1 : 2); ++le)
                        for (int ce = 0; ce < 2; ++ce) {
                            if (used.count(2 + 2 * le + ce)) continue;
                            gp_Pnt2d p;
                            gp_Vec2d t;
                            curve->D1(ce ? curve->LastParameter() : curve->FirstParameter(), p, t);
                            if (((le ? b : a) - p.XY()).Modulus() > near) continue;
                            const gp_XY out = le ? a - b : b - a, in = ce ? t.XY() : -t.XY();
                            const double angle = std::abs(std::atan2(in.Crossed(out), in.Dot(out)));
                            if (angle < best) {
                                best = angle;
                                c.sign = 2 + 2 * le + ce;
                            }
                        }
                    if (best < 1e299) return true;
                }
                if (one.type == T::Arc) {  // an arc's end on one of the curve's ends: smooth there (sign as above)
                    const double near = 1e-6 * std::max(1.0, radiusOf(one));
                    const std::set<long> used = usedJunctions(s, c);
                    for (int ae = 0; ae < 2; ++ae)
                        for (int ce = 0; ce < 2; ++ce) {
                            if (used.count(2 + 2 * ae + ce)) continue;
                            const gp_Pnt2d p = curve->Value(ce ? curve->LastParameter() : curve->FirstParameter());
                            if (((ae ? one.b.XY() : one.a.XY()) - p.XY()).Modulus() <= near) {
                                c.sign = 2 + 2 * ae + ce;
                                return true;
                            }
                        }
                }
                if (one.type == T::Segment) {
                    const double da = one.a.Distance(curve->Value(footOn(curve, one.a.XY())));
                    const double db = one.b.Distance(curve->Value(footOn(curve, one.b.XY())));
                    c.reversed = db < da;
                }
                return true;
            }
            if (isRound(s, c.first) && isSegment(s, c.second)) std::swap(c.first, c.second);  // the segment first
            if (c.first == c.second || !isRound(s, c.second) || !(isSegment(s, c.first) || isRound(s, c.first)))
                return false;
            const Element& e1 = s.elements[c.first.element];
            const Element& e2 = s.elements[c.second.element];
            if (isSegment(s, c.first)) {  // a segment or a path's handle line (from its node to its handle)
                gp_XY a = e1.a.XY(), b = e1.b.XY();
                if (isHandleLine(s, c.first)) {
                    a = e1.points[size_t(handleNode(c.first.index))].XY();
                    b = e1.points[size_t(c.first.index)].XY();
                }
                // Its end on an arc's end (a junction): smooth there, the line going on from the arc (not back over
                // it). sign = 2 + 2 x (the line's end: 0 its start / node, 1 its end) + (the arc's: 0 start, 1 end).
                if (e2.type == T::Arc) {
                    const double near = 1e-6 * std::max(1.0, radiusOf(e2));
                    const std::set<long> used = usedJunctions(s, c);
                    for (int le = 0; le < (isHandleLine(s, c.first) ? 1 : 2); ++le)
                        for (int ae = 0; ae < 2; ++ae)
                            if (!used.count(2 + 2 * le + ae) && ((le ? b : a) - (ae ? e2.b.XY() : e2.a.XY())).Modulus() <= near) {
                                c.sign = 2 + 2 * le + ae;
                                return true;
                            }
                }
                const gp_XY d = b - a;
                c.sign = d.Crossed(e2.c.XY() - a) >= 0 ? 1 : -1;
            } else {
                const double d = e1.c.Distance(e2.c), r1 = radiusOf(e1), r2 = radiusOf(e2);
                c.sign = std::abs(d - (r1 + r2)) <= std::abs(d - std::abs(r1 - r2)) ? 1 : -1;
            }
            return true;
        }
    }
    return false;
}

bool solve(Sketch& s, const std::vector<Ref>& held) {
    const Layout l(s);
    std::vector<double> x = pack(s, l), f, trial;
    residuals(s, l, x, f);
    const size_t m = f.size(), n = x.size();
    if (m == 0) return true;
    double scale = 1;
    for (double v : x) scale = std::max(scale, std::abs(v));
    const double tolerance = 1e-10 * scale;
    // The weights: dragged points move much less than the others.
    std::vector<double> w(n, 1.0);
    for (const Ref& r : held)
        for (int k : unknownsOf(s, l, r)) w[k] = 1e-3;
    // A constrained handle line turns about its node (the node held: otherwise its other handle shrinks to nothing).
    for (const Constraint& c : s.constraints)
        for (const Ref& r : {c.first, c.second})
            if (r.part == P::Handle && r.element >= 0 && r.element < int(s.elements.size())) {
                Ref node{r.element, P::Pole};
                node.index = handleNode(r.index);
                for (int k : unknownsOf(s, l, node)) w[k] = 1e-3;
            }
    double error = largest(f);
    for (int iteration = 0; iteration < 80 && error > tolerance; ++iteration) {
        // The smallest (weighted) step making the linearized residuals zero:
        // dx = -W J^T (J W J^T)^-1 f, slightly damped for redundant constraints.
        const std::vector<double> J = jacobian(s, l, x, m);
        std::vector<double> A(m * m, 0.0);
        double diagonal = 0;
        for (size_t i = 0; i < m; ++i)
            for (size_t j = 0; j <= i; ++j) {
                double v = 0;
                for (size_t k = 0; k < n; ++k) v += J[i * n + k] * w[k] * J[j * n + k];
                A[i * m + j] = A[j * m + i] = v;
            }
        for (size_t i = 0; i < m; ++i) diagonal = std::max(diagonal, A[i * m + i]);
        const double damping = 1e-10 * (1 + diagonal);
        for (size_t i = 0; i < m; ++i) A[i * m + i] += damping;
        std::vector<double> y = f;
        if (!cholesky(A, y, m)) break;
        std::vector<double> dx(n, 0.0);
        for (size_t k = 0; k < n; ++k) {
            double v = 0;
            for (size_t i = 0; i < m; ++i) v += J[i * n + k] * y[i];
            dx[k] = -w[k] * v;
        }
        // A shorter step while the residuals grow.
        double t = 1;
        for (int k = 0; k < 12; ++k, t /= 2) {
            trial = x;
            for (size_t i = 0; i < n; ++i) trial[i] += t * dx[i];
            residuals(s, l, trial, f);
            if (largest(f) < error) break;
        }
        x = trial;
        error = largest(f);
    }
    if (error > tolerance) return false;
    // A solution shrinking an element to nothing is no solution (a segment both
    // horizontal and vertical would become a point).
    Sketch solved = s;
    unpack(solved, l, x);
    const double tiny = 1e-7 * scale;
    for (const Element& e : solved.elements) {
        if (e.type == T::Segment && e.a.Distance(e.b) < tiny) return false;
        if ((e.type == T::Arc || e.type == T::Circle) && radiusOf(e) < tiny) return false;
        if (e.type == T::Ellipse && (e.a.Distance(e.c) < tiny || e.r < tiny)) return false;
        if (e.type == T::Spline && curve2dOf(e).IsNull()) return false;
        if (e.type == T::Arc && e.a.Distance(e.b) < tiny) return false;
    }
    s.elements = solved.elements;
    return true;
}

namespace {
/// The motions the constraints still allow (to first order): a basis of the
/// null space of the Jacobian, by reduced row echelon form; each vector has n
/// components (one per unknown).
std::vector<std::vector<double>> freeMotions(const Sketch& s, const Layout& l) {
    const std::vector<double> x = pack(s, l);
    std::vector<double> f;
    residuals(s, l, x, f);
    const size_t m = f.size(), n = x.size();
    std::vector<std::vector<double>> motions;
    if (m == 0) {  // nothing constrained: every unknown is free
        for (size_t k = 0; k < n; ++k) {
            motions.emplace_back(n, 0.0);
            motions.back()[k] = 1;
        }
        return motions;
    }
    std::vector<double> J = jacobian(s, l, x, m);
    double biggest = 0;
    for (double v : J) biggest = std::max(biggest, std::abs(v));
    const double tiny = 1e-8 * std::max(1.0, biggest);
    std::vector<int> pivotColumn;  // of each pivot row
    std::vector<bool> isPivot(n, false);
    size_t rank = 0;
    for (size_t col = 0; col < n && rank < m; ++col) {
        size_t pivot = rank;
        for (size_t r = rank + 1; r < m; ++r)
            if (std::abs(J[r * n + col]) > std::abs(J[pivot * n + col])) pivot = r;
        if (std::abs(J[pivot * n + col]) < tiny) continue;
        for (size_t k = 0; k < n; ++k) std::swap(J[pivot * n + k], J[rank * n + k]);
        const double p = J[rank * n + col];
        for (size_t k = 0; k < n; ++k) J[rank * n + k] /= p;
        for (size_t r = 0; r < m; ++r) {  // zeros above and below (reduced form)
            if (r == rank) continue;
            const double q = J[r * n + col];
            if (q == 0) continue;
            for (size_t k = 0; k < n; ++k) J[r * n + k] -= q * J[rank * n + k];
        }
        pivotColumn.push_back(int(col));
        isPivot[col] = true;
        ++rank;
    }
    // One motion per free unknown: it moves by 1, the pivots follow.
    for (size_t freeCol = 0; freeCol < n; ++freeCol) {
        if (isPivot[freeCol]) continue;
        std::vector<double> v(n, 0.0);
        v[freeCol] = 1;
        for (size_t r = 0; r < rank; ++r) v[pivotColumn[r]] = -J[r * n + freeCol];
        double norm = 0;
        for (double c : v) norm += c * c;
        norm = std::sqrt(norm);
        for (double& c : v) c /= norm;
        motions.push_back(v);
    }
    return motions;
}
}  // namespace

int freedom(const Sketch& s) {
    const Layout l(s);
    return int(freeMotions(s, l).size());
}

bool Fixedness::point(const Ref& r) const {
    if (r.element < 0) return true;  // the origin
    if (r.element >= int(points.size())) return false;
    if (r.part == Ref::Part::Curve) return elements[r.element];
    if (r.part == Ref::Part::Pole)
        return r.element < int(poles.size()) && r.index >= 0 && r.index < int(poles[r.element].size()) &&
               poles[r.element][r.index];
    return points[r.element][r.part == Ref::Part::Start ? 0 : r.part == Ref::Part::End ? 1 : 2];
}

Fixedness fixedness(const Sketch& s) {
    const Layout l(s);
    const std::vector<std::vector<double>> motions = freeMotions(s, l);
    std::vector<bool> fixed(l.size, true);  // per unknown
    for (const auto& v : motions)
        for (int k = 0; k < l.size; ++k)
            if (std::abs(v[k]) > 1e-6) fixed[k] = false;
    auto all = [&](const std::vector<int>& unknowns) {
        for (int k : unknowns)
            if (!fixed[k]) return false;
        return true;
    };
    Fixedness result;
    for (int i = 0; i < int(s.elements.size()); ++i) {
        using P = Ref::Part;
        const T t = s.elements[i].type;
        const Element& e = s.elements[i];
        result.elements.push_back(all(unknownsOf(s, l, Ref{i, P::Curve})));
        result.points.push_back({slotOf(e, P::Start, 0) != -1 && all(unknownsOf(s, l, Ref{i, P::Start})),
                                 slotOf(e, P::End, 0) != -1 && all(unknownsOf(s, l, Ref{i, P::End})),
                                 slotOf(e, P::Center, 0) != -1 && all(unknownsOf(s, l, Ref{i, P::Center}))});
        std::vector<bool> poles;
        if (t == T::Spline)
            for (int k = 0; k < int(e.points.size()); ++k) poles.push_back(all(unknownsOf(s, l, Ref{i, P::Pole, k})));
        result.poles.push_back(poles);
    }
    return result;
}

int arity(Constraint::Type type) {
    using C = Constraint::Type;
    return type == C::Horizontal || type == C::Vertical || type == C::Radius || type == C::Anchor ? 1 : 2;
}

bool isDimension(Constraint::Type type) {
    using C = Constraint::Type;
    return type == C::Distance || type == C::HorizontalDistance || type == C::VerticalDistance ||
           type == C::Radius || type == C::Angle;
}

double measured(const Sketch& s, const Constraint& c) {
    using C = Constraint::Type;
    auto element = [&](const Ref& r) -> const Element& { return s.elements[r.element]; };
    switch (c.type) {
        case C::Distance:
            if (c.second.isPoint()) return pointOf(s, c.first).Distance(pointOf(s, c.second));
            {
                gp_Pnt2d la, lb;
                lineEnds(s, c.second, la, lb);
                const gp_XY d = lb.XY() - la.XY();
                return std::abs(d.Crossed(pointOf(s, c.first).XY() - la.XY())) / safe(d.Modulus());
            }
        case C::HorizontalDistance: return std::abs(pointOf(s, c.second).X() - pointOf(s, c.first).X());
        case C::VerticalDistance: return std::abs(pointOf(s, c.second).Y() - pointOf(s, c.first).Y());
        case C::Radius: return radiusOf(element(c.first));
        case C::Angle: {
            gp_Pnt2d a1, b1, a2, b2;
            lineEnds(s, c.first, a1, b1);
            lineEnds(s, c.second, a2, b2);
            const gp_XY d1 = b1.XY() - a1.XY(), d2 = (b2.XY() - a2.XY()) * (c.reversed ? -1 : 1);
            return std::abs(std::atan2(d1.Crossed(d2), d1.Dot(d2))) * 180 / M_PI;
        }
        default: return 0;
    }
}

bool lineEnds(const Sketch& s, const Ref& r, gp_Pnt2d& a, gp_Pnt2d& b) {
    if (r.element < 0 || r.element >= int(s.elements.size())) return false;
    const Element& e = s.elements[size_t(r.element)];
    if (r.part == P::Handle) {
        if (!isHandleLine(s, r)) return false;
        a = e.points[size_t(handleNode(r.index))];
        b = e.points[size_t(r.index)];
        return true;
    }
    if (r.part != P::Curve || e.type != T::Segment) return false;
    a = e.a;
    b = e.b;
    return true;
}

int splinePointIndex(const Sketch& s, const Ref& r) {
    if (r.element < 0 || r.element >= int(s.elements.size())) return -1;
    const Element& e = s.elements[r.element];
    if (e.type != T::Spline) return -1;
    const int n = int(e.points.size());
    if (r.part == P::Start) return 0;
    if (r.part == P::End) return n - 1;
    if (r.part == P::Pole && r.index >= 0 && r.index < n) return r.index;
    return -1;
}

namespace {
/// A spline point's reference by its number (n points): its start, its end or a pole.
Ref splineRef(int element, int index, int n) {
    if (index == 0) return Ref{element, P::Start};
    if (index == n - 1) return Ref{element, P::End};
    Ref r{element, P::Pole};
    r.index = index;
    return r;
}
}  // namespace

bool insertSplinePoint(Sketch& s, int element, int index, const gp_Pnt2d& point) {
    if (element < 0 || element >= int(s.elements.size()) || s.elements[element].type != T::Spline) return false;
    Element& e = s.elements[element];
    const int n = int(e.points.size());
    index = std::clamp(index, 0, n);
    auto renumber = [&](Ref& r) {
        if (r.element != element || r.part == P::Curve) return;
        const int at = splinePointIndex(s, r);
        if (at < 0) return;
        r = splineRef(element, at >= index ? at + 1 : at, n + 1);
    };
    for (Constraint& c : s.constraints) {
        renumber(c.first);
        renumber(c.second);
    }
    e.points.insert(e.points.begin() + index, point);
    return true;
}

bool removeSplinePoint(Sketch& s, int element, int index) {
    if (element < 0 || element >= int(s.elements.size()) || s.elements[element].type != T::Spline) return false;
    Element& e = s.elements[element];
    const int n = int(e.points.size());
    if (n <= 2 || index < 0 || index >= n) return false;
    // Its constraints go; the others' references follow.
    auto on = [&](const Ref& r) { return r.element == element && r.part != P::Curve && splinePointIndex(s, r) == index; };
    s.constraints.erase(std::remove_if(s.constraints.begin(), s.constraints.end(),
                                       [&](const Constraint& c) { return on(c.first) || on(c.second); }),
                        s.constraints.end());
    auto renumber = [&](Ref& r) {
        if (r.element != element || r.part == P::Curve) return;
        const int at = splinePointIndex(s, r);
        if (at < 0) return;
        r = splineRef(element, at > index ? at - 1 : at, n - 1);
    };
    for (Constraint& c : s.constraints) {
        renumber(c.first);
        renumber(c.second);
    }
    e.points.erase(e.points.begin() + index);
    return true;
}

int bezierNode(const Element& e, int index) {
    if (e.type != T::Spline || !e.bezier || index < 0 || index >= int(e.points.size()) || index % 3 != 0) return -1;
    return index / 3;
}

namespace {
/// A spline's point numbers changed: `map(old number)` -> its new number (-1: gone, with its constraints).
void renumberSpline(Sketch& s, int element, int oldCount, int newCount, const std::function<int(int)>& map) {
    auto gone = [&](const Ref& r) {
        if (r.element == element && r.part == P::Handle) return map(r.index) < 0 || map(handleNode(r.index)) < 0;
        return r.element == element && r.part != P::Curve && splinePointIndex(s, r) >= 0 && map(splinePointIndex(s, r)) < 0;
    };
    s.constraints.erase(std::remove_if(s.constraints.begin(), s.constraints.end(),
                                       [&](const Constraint& c) { return gone(c.first) || (arity(c.type) == 2 && gone(c.second)); }),
                        s.constraints.end());
    auto renumber = [&](Ref& r) {
        if (r.element != element || r.part == P::Curve) return;
        if (r.part == P::Handle) {  // (a handle line: its point's new number)
            r.index = map(r.index);
            return;
        }
        const int at = splinePointIndex(s, r);
        if (at >= 0) r = splineRef(element, map(at), newCount);
    };
    (void)oldCount;
    for (Constraint& c : s.constraints) {
        renumber(c.first);
        renumber(c.second);
    }
}
}  // namespace

int insertBezierNode(Sketch& s, int element, const gp_Pnt2d& point, int atEnd) {
    if (element < 0 || element >= int(s.elements.size())) return -1;
    Element& e = s.elements[element];
    if (e.type != T::Spline || !e.bezier || e.points.size() < 4) return -1;
    const int n = int(e.points.size());
    e.nodes.resize(size_t((n - 1) / 3 + 1), Element::Node::Corner);
    if (atEnd == 0 || atEnd == 1) {  // a straight piece out of an end, its handles at its thirds
        const gp_Pnt2d end = atEnd == 0 ? e.points.front() : e.points.back();
        const gp_Vec2d d(end, point);
        const std::vector<gp_Pnt2d> added = {end.Translated(d / 3), end.Translated(d * 2 / 3), point};
        if (atEnd == 1) {
            renumberSpline(s, element, n, n + 3, [](int k) { return k; });
            e.points.insert(e.points.end(), added.begin(), added.end());
            e.nodes.push_back(Element::Node::Corner);
            return n + 2;
        }
        renumberSpline(s, element, n, n + 3, [](int k) { return k + 3; });
        e.points.insert(e.points.begin(), added.rbegin(), added.rend());
        e.nodes.insert(e.nodes.begin(), Element::Node::Corner);
        return 0;
    }
    // The piece and its parameter nearest to the point (sampled, then refined), split there (de Casteljau).
    auto bez = [&](int k, double t) {
        const gp_XY p0 = e.points[3 * k].XY(), p1 = e.points[3 * k + 1].XY(), p2 = e.points[3 * k + 2].XY(),
                    p3 = e.points[3 * k + 3].XY();
        const double u = 1 - t;
        return gp_XY(p0 * (u * u * u) + p1 * (3 * u * u * t) + p2 * (3 * u * t * t) + p3 * (t * t * t));
    };
    int piece = 0;
    double best = 1e300, bestT = 0.5;
    for (int k = 0; 3 * k + 3 < n; ++k)
        for (int i = 1; i < 64; ++i) {
            const double t = i / 64.0, d = (bez(k, t) - point.XY()).SquareModulus();
            if (d < best) best = d, piece = k, bestT = t;
        }
    for (double step = 1 / 128.0; step > 1e-9; step /= 2)
        for (double t : {bestT - step, bestT + step})
            if (t > 0 && t < 1)
                if (const double d = (bez(piece, t) - point.XY()).SquareModulus(); d < best) best = d, bestT = t;
    const double t = bestT;
    const gp_XY p0 = e.points[3 * piece].XY(), p1 = e.points[3 * piece + 1].XY(), p2 = e.points[3 * piece + 2].XY(),
                p3 = e.points[3 * piece + 3].XY();
    const gp_XY a = p0 + (p1 - p0) * t, b = p1 + (p2 - p1) * t, c = p2 + (p3 - p2) * t;
    const gp_XY ab = a + (b - a) * t, bc = b + (c - b) * t, m = ab + (bc - ab) * t;
    const int first = 3 * piece + 1;  // its two handles (first, first + 1) become five points
    renumberSpline(s, element, n, n + 3, [first](int k) { return k < first ? k : k == first ? k : k == first + 1 ? first + 4 : k + 3; });
    e.points[size_t(first)] = gp_Pnt2d(a);
    e.points[size_t(first + 1)] = gp_Pnt2d(c);
    e.points.insert(e.points.begin() + first + 1, {gp_Pnt2d(ab), gp_Pnt2d(m), gp_Pnt2d(bc)});
    e.nodes.insert(e.nodes.begin() + piece + 1, Element::Node::Smooth);
    return first + 2;
}

bool removeBezierNode(Sketch& s, int element, int index) {
    if (element < 0 || element >= int(s.elements.size())) return false;
    Element& e = s.elements[element];
    const int node = bezierNode(e, index), n = int(e.points.size());
    if (node < 0 || n < 7) return false;  // two nodes at least are left
    e.nodes.resize(size_t((n - 1) / 3 + 1), Element::Node::Corner);
    // The node and its handles: an end, its handle and the next node's handle on its side.
    const int from = index == 0 ? 0 : index == n - 1 ? n - 3 : index - 1;
    renumberSpline(s, element, n, n - 3, [from](int k) { return k < from ? k : k < from + 3 ? -1 : k - 3; });
    e.points.erase(e.points.begin() + from, e.points.begin() + from + 3);
    e.nodes.erase(e.nodes.begin() + node);
    return true;
}

int splineInsertIndex(const Sketch& s, int element, const gp_Pnt2d& point) {
    const Element& e = s.elements[element];
    const int n = int(e.points.size());
    if (e.interpolate) {  // by the place along the curve of the point and of the spline's points
        const Handle(Geom2d_Curve) c = curve2dOf(e);
        if (c.IsNull()) return n;
        const double t = footOn(c, point.XY());
        for (int k = 1; k < n; ++k)
            if (footOn(c, e.points[k].XY()) > t) return k;
        return n - 1;
    }
    // Poles: the nearest side of the control polygon.
    int best = 1;
    double nearest = 1e300;
    for (int k = 0; k + 1 < n; ++k) {
        const gp_Vec2d d(e.points[k], e.points[k + 1]);
        const double len2 = d.SquareMagnitude();
        const double t = len2 > 0 ? std::clamp(gp_Vec2d(e.points[k], point).Dot(d) / len2, 0.0, 1.0) : 0.0;
        const double dist = e.points[k].Translated(d * t).Distance(point);
        if (dist < nearest) {
            nearest = dist;
            best = k + 1;
        }
    }
    return best;
}

namespace {
/// A spline run the other way: its points reversed, the constraints on them following.
void reverseSpline(Sketch& s, int element) {
    Element& e = s.elements[size_t(element)];
    const int n = int(e.points.size());
    renumberSpline(s, element, n, n, [n](int k) { return n - 1 - k; });
    std::reverse(e.points.begin(), e.points.end());
    std::reverse(e.nodes.begin(), e.nodes.end());
    std::swap(e.hasStartTangent, e.hasEndTangent);
    std::swap(e.startTangent, e.endTangent);
    e.startTangent.Reverse();
    e.endTangent.Reverse();
}
}  // namespace

bool mergeSplines(Sketch& s, int a, int b, QString* error) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return false;
    };
    if (a == b || a < 0 || b < 0 || a >= int(s.elements.size()) || b >= int(s.elements.size()))
        return fail("Select two splines.");
    Element& ea = s.elements[size_t(a)];
    Element& eb = s.elements[size_t(b)];
    if (ea.type != T::Spline || eb.type != T::Spline) return fail("Only splines can be merged.");
    if (ea.interpolate != eb.interpolate || ea.bezier != eb.bezier)
        return fail("Two splines of the same kind (through points, B-spline or path).");
    // Their ends that meet: the first's end on the second's start (each turned around if needed).
    const double near = 1e-7 * std::max(1.0, ea.points.front().Distance(ea.points.back()) + eb.points.front().Distance(eb.points.back()));
    bool found = false;
    for (int turnA = 0; turnA < 2 && !found; ++turnA)
        for (int turnB = 0; turnB < 2 && !found; ++turnB) {
            const gp_Pnt2d endA = turnA ? ea.points.front() : ea.points.back();
            const gp_Pnt2d startB = turnB ? eb.points.back() : eb.points.front();
            if (endA.Distance(startB) > near) continue;
            if (turnA) reverseSpline(s, a);
            if (turnB) reverseSpline(s, b);
            found = true;
        }
    if (!found) return fail("The two splines do not meet at an end (make their ends coincident first).");
    Element& A = s.elements[size_t(a)];
    Element& B = s.elements[size_t(b)];
    const int nA = int(A.points.size()), nB = int(B.points.size()), count = nA + nB - 1;
    // The constraints: the first's points keep their numbers (its end becomes an inner point), the second's go after.
    renumberSpline(s, a, nA, count, [](int k) { return k; });
    for (Constraint& c : s.constraints)
        for (Ref* r : {&c.first, &c.second}) {
            if (r->element != b) continue;
            if (r->part == P::Curve) {
                r->element = a;
            } else if (r->part == P::Handle) {
                r->element = a;
                r->index += nA - 1;
            } else if (const int at = splinePointIndex(s, *r); at >= 0) {
                *r = splineRef(a, nA - 1 + at, count);
            }
        }
    // Between the two ends joined (now one point), or between the two curves: gone.
    s.constraints.erase(std::remove_if(s.constraints.begin(), s.constraints.end(), [&](const Constraint& c) {
                            return arity(c.type) == 2 && c.first.element == a && c.second.element == a &&
                                   (c.first == c.second || (c.first.part == P::Curve && c.second.part == P::Curve));
                        }),
                        s.constraints.end());
    A.points.insert(A.points.end(), B.points.begin() + 1, B.points.end());
    if (A.bezier) {
        A.nodes.resize(size_t((nA - 1) / 3 + 1), Element::Node::Corner);
        std::vector<Element::Node> nodesB = B.nodes;
        nodesB.resize(size_t((nB - 1) / 3 + 1), Element::Node::Corner);
        A.nodes.insert(A.nodes.end(), nodesB.begin() + 1, nodesB.end());
    }
    A.hasEndTangent = B.hasEndTangent;
    A.endTangent = B.endTangent;
    removeElement(s, b);
    return true;
}

void removeElement(Sketch& s, int index) {
    if (index < 0 || index >= int(s.elements.size())) return;
    using C = Constraint::Type;
    std::vector<Constraint> kept;
    for (Constraint c : s.constraints) {
        const bool single = arity(c.type) == 1;
        if (c.first.element == index || (!single && c.second.element == index)) continue;
        if (c.first.element > index) --c.first.element;
        if (!single && c.second.element > index) --c.second.element;
        kept.push_back(c);
    }
    s.constraints = kept;
    s.elements.erase(s.elements.begin() + index);
}

namespace {
QJsonArray xyz(const gp_XYZ& v) {
    return QJsonArray{v.X(), v.Y(), v.Z()};
}
gp_XYZ xyzOf(const QJsonValue& v) {
    const QJsonArray a = v.toArray();
    return gp_XYZ(a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble());
}
QJsonArray uv(const gp_Pnt2d& p) {
    return QJsonArray{p.X(), p.Y()};
}
gp_Pnt2d uvOf(const QJsonValue& v) {
    const QJsonArray a = v.toArray();
    return gp_Pnt2d(a.at(0).toDouble(), a.at(1).toDouble());
}
const QStringList constraintIds{"coincident", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal",
                                "distance", "horizontalDistance", "verticalDistance", "radius", "angle", "anchor"};
const QStringList partIds{"start", "end", "center", "curve", "point", "handle"};
QJsonArray ref(const Ref& r) {
    QJsonArray a{r.element, partIds[int(r.part)]};
    if (r.part == Ref::Part::Pole || r.part == Ref::Part::Handle) a.append(r.index);
    return a;
}
Ref refOf(const QJsonValue& v) {
    const QJsonArray a = v.toArray();
    return Ref{a.at(0).toInt(-1), Ref::Part(std::max(0, int(partIds.indexOf(a.at(1).toString())))), a.at(2).toInt(0)};
}
}  // namespace

QJsonObject toJson(const Sketch& s) {
    QJsonObject json;
    json["origin"] = xyz(s.plane.Location().XYZ());
    json["normal"] = xyz(s.plane.Direction().XYZ());
    json["xDirection"] = xyz(s.plane.XDirection().XYZ());
    if (!s.planeSource.isEmpty()) json["planeSource"] = s.planeSource;
    QJsonArray elements;
    for (const Element& e : s.elements) {
        QJsonObject o;
        switch (e.type) {
            case Element::Type::Segment:
                o["type"] = "segment";
                o["a"] = uv(e.a);
                o["b"] = uv(e.b);
                break;
            case Element::Type::Arc:  // counterclockwise from start to end
                o["type"] = "arc";
                o["center"] = uv(e.c);
                o["start"] = uv(e.a);
                o["end"] = uv(e.b);
                break;
            case Element::Type::Circle:
                o["type"] = "circle";
                o["center"] = uv(e.c);
                o["radius"] = e.r;
                break;
            default: break;  // below
        }
        if (e.type == Element::Type::Point) {
            o["type"] = "point";
            o["at"] = uv(e.a);
        } else if (e.type == Element::Type::Ellipse) {
            o["type"] = "ellipse";
            o["center"] = uv(e.c);
            o["vertex"] = uv(e.a);
            o["otherRadius"] = e.r;
        } else if (e.type == Element::Type::Spline) {
            o["type"] = "spline";
            o["interpolate"] = e.interpolate;
            if (e.bezier) {
                o["bezier"] = true;
                QJsonArray nodes;
                for (Element::Node k : e.nodes)
                    nodes.append(k == Element::Node::Smooth ? "smooth" : k == Element::Node::Symmetric ? "symmetric" : "corner");
                o["nodes"] = nodes;
            }
            if (e.hasStartTangent) o["startTangent"] = QJsonArray{e.startTangent.X(), e.startTangent.Y()};
            if (e.hasEndTangent) o["endTangent"] = QJsonArray{e.endTangent.X(), e.endTangent.Y()};
            QJsonArray points;
            for (const gp_Pnt2d& q : e.points) points.append(uv(q));
            o["points"] = points;
        }
        if (e.type == Element::Type::Curve && !e.curve.IsNull()) {
            o["type"] = "curve";
            const Handle(Geom2d_BSplineCurve)& c = e.curve;
            QJsonArray poles, weights, knots, mults;
            for (int i = 1; i <= c->NbPoles(); ++i) {
                poles.append(uv(c->Pole(i)));
                weights.append(c->Weight(i));
            }
            for (int i = 1; i <= c->NbKnots(); ++i) {
                knots.append(c->Knot(i));
                mults.append(c->Multiplicity(i));
            }
            o["degree"] = c->Degree();
            o["periodic"] = bool(c->IsPeriodic());
            o["poles"] = poles;
            if (c->IsRational()) o["weights"] = weights;
            o["knots"] = knots;
            o["multiplicities"] = mults;
        }
        if (e.auxiliary) o["auxiliary"] = true;
        if (!e.source.isEmpty()) o["source"] = e.source;
        elements.append(o);
    }
    json["elements"] = elements;
    QJsonArray constraints;
    for (const Constraint& c : s.constraints) {
        QJsonObject o;
        o["type"] = constraintIds[int(c.type)];
        o["first"] = ref(c.first);
        if (arity(c.type) == 2) o["second"] = ref(c.second);
        if (c.sign != 1) o["sign"] = c.sign;
        if (isDimension(c.type)) o["value"] = c.value;
        if (c.measure) o["measure"] = true;
        if (!c.expression.isEmpty()) o["expression"] = c.expression;
        if (!c.source.isEmpty()) o["source"] = c.source;
        if (c.reversed) o["reversed"] = true;
        if (c.type == Constraint::Type::Anchor) o["target"] = uv(c.target);
        if (c.hasText) o["text"] = uv(c.textAt);
        constraints.append(o);
    }
    if (!constraints.isEmpty()) json["constraints"] = constraints;
    return json;
}

bool fromJson(const QJsonObject& json, Sketch& s) {
    if (!json.contains("normal")) return false;
    try {
        s.plane = gp_Ax3(gp_Pnt(xyzOf(json["origin"])), gp_Dir(xyzOf(json["normal"])), gp_Dir(xyzOf(json["xDirection"])));
    } catch (const Standard_Failure&) {
        return false;
    }
    s.planeSource = json["planeSource"].toObject();
    s.elements.clear();
    for (const QJsonValue& v : json["elements"].toArray()) {
        const QJsonObject o = v.toObject();
        Element e;
        const QString type = o["type"].toString();
        if (type == "segment") {
            e.type = Element::Type::Segment;
            e.a = uvOf(o["a"]);
            e.b = uvOf(o["b"]);
        } else if (type == "arc") {
            if (o.contains("through")) {  // first sketches: start, end, a point on it
                if (!arcThrough(uvOf(o["a"]), uvOf(o["b"]), uvOf(o["through"]), e)) continue;
            } else {
                e.type = Element::Type::Arc;
                e.c = uvOf(o["center"]);
                e.a = uvOf(o["start"]);
                e.b = uvOf(o["end"]);
            }
        } else if (type == "point") {
            e.type = Element::Type::Point;
            e.a = uvOf(o["at"]);
        } else if (type == "ellipse") {
            e.type = Element::Type::Ellipse;
            e.c = uvOf(o["center"]);
            e.a = uvOf(o["vertex"]);
            e.r = o["otherRadius"].toDouble();
        } else if (type == "spline") {
            e.type = Element::Type::Spline;
            e.interpolate = o["interpolate"].toBool(true);
            for (const auto& [key, has, tangent] : {std::tuple{"startTangent", &e.hasStartTangent, &e.startTangent},
                                                    std::tuple{"endTangent", &e.hasEndTangent, &e.endTangent}})
                if (o.contains(key)) {
                    const QJsonArray t = o[key].toArray();
                    *has = t.size() == 2;
                    *tangent = gp_Vec2d(t.at(0).toDouble(), t.at(1).toDouble());
                }
            for (const QJsonValue& q : o["points"].toArray()) e.points.push_back(uvOf(q));
            if (e.points.size() < 2) continue;
            e.bezier = o["bezier"].toBool(false);
            if (e.bezier) {
                e.interpolate = false;
                if (e.points.size() < 4 || (e.points.size() - 1) % 3 != 0) continue;
                for (const QJsonValue& k : o["nodes"].toArray())
                    e.nodes.push_back(k.toString() == "smooth" ? Element::Node::Smooth
                                      : k.toString() == "symmetric" ? Element::Node::Symmetric : Element::Node::Corner);
                e.nodes.resize((e.points.size() - 1) / 3 + 1, Element::Node::Corner);
            }
        } else if (type == "curve") {
            const QJsonArray poles = o["poles"].toArray(), weights = o["weights"].toArray(), knots = o["knots"].toArray(),
                             mults = o["multiplicities"].toArray();
            if (poles.size() < 2 || knots.size() < 2 || knots.size() != mults.size()) continue;
            TColgp_Array1OfPnt2d p(1, poles.size());
            TColStd_Array1OfReal w(1, poles.size()), k(1, knots.size());
            TColStd_Array1OfInteger m(1, knots.size());
            for (int i = 0; i < poles.size(); ++i) {
                p(i + 1) = uvOf(poles[i]);
                w(i + 1) = weights.isEmpty() ? 1.0 : weights[i].toDouble(1);
            }
            for (int i = 0; i < knots.size(); ++i) {
                k(i + 1) = knots[i].toDouble();
                m(i + 1) = mults[i].toInt();
            }
            try {
                e = curveElement(new Geom2d_BSplineCurve(p, w, k, m, o["degree"].toInt(), o["periodic"].toBool()));
            } catch (const Standard_Failure&) {
                continue;
            }
        } else if (type == "circle") {
            e.type = Element::Type::Circle;
            e.c = uvOf(o["center"]);
            e.r = o["radius"].toDouble();
        } else {
            continue;
        }
        e.auxiliary = o["auxiliary"].toBool(false);
        e.source = o["source"].toObject();
        s.elements.push_back(e);
    }
    s.constraints.clear();
    for (const QJsonValue& v : json["constraints"].toArray()) {
        const QJsonObject o = v.toObject();
        Constraint c;
        const int type = constraintIds.indexOf(o["type"].toString());
        if (type < 0) continue;
        c.type = Constraint::Type(type);
        c.first = refOf(o["first"]);
        if (o.contains("second")) c.second = refOf(o["second"]);
        c.sign = o["sign"].toDouble(1);
        c.value = o["value"].toDouble(0);
        c.measure = o["measure"].toBool(false);
        c.expression = o["expression"].toString();
        c.source = o["source"].toObject();
        c.reversed = o["reversed"].toBool(false);
        if (o.contains("target")) c.target = uvOf(o["target"]);
        c.hasText = o.contains("text");
        if (c.hasText) c.textAt = uvOf(o["text"]);
        s.constraints.push_back(c);
    }
    return true;
}

}  // namespace sketch

namespace sketch {

gp_Ax3 uprightPlane(const gp_Pnt& origin, const gp_Dir& normal) {
    auto onPlane = [&](const gp_Dir& d) { return gp_Vec(d) - gp_Vec(normal) * gp_Vec(d).Dot(gp_Vec(normal)); };
    gp_Vec up = onPlane(gp::DZ());
    if (up.Magnitude() < 0.2) up = onPlane(gp::DY());  // about horizontal: Y up
    const gp_Dir y(up);
    gp_Dir n = normal;
    gp_Dir x = y.Crossed(n);  // right-handed: X = Y x N
    // X towards the positive side of its main axis: else the plane seen from the other side.
    const double c[3] = {x.X(), x.Y(), x.Z()};
    int main = 0;
    for (int i = 1; i < 3; ++i)
        if (std::abs(c[i]) > std::abs(c[main])) main = i;
    if (c[main] < 0) {
        n.Reverse();
        x.Reverse();
    }
    return gp_Ax3(origin, n, x);
}

}  // namespace sketch
