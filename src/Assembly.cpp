#include "Assembly.h"

#include <BRepAdaptor_CompCurve.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GCPnts_UniformAbscissa.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include <gp_Quaternion.hxx>

#include <QStringList>

#include <algorithm>
#include <cmath>

namespace assembly {

Geom geomOf(const TopoDS_Shape& sub) {
    Geom g;
    if (sub.IsNull()) return g;
    try {
        switch (sub.ShapeType()) {
            case TopAbs_VERTEX:
                g.type = Geom::Type::Point;
                g.p = BRep_Tool::Pnt(TopoDS::Vertex(sub));
                break;
            case TopAbs_EDGE: {
                BRepAdaptor_Curve c(TopoDS::Edge(sub));
                if (c.GetType() == GeomAbs_Line) {
                    g.type = Geom::Type::Axis;
                    g.p = c.Line().Location();
                    g.d = c.Line().Direction();
                } else if (c.GetType() == GeomAbs_Circle) {
                    g.type = Geom::Type::Axis;
                    g.p = c.Circle().Location();
                    g.d = c.Circle().Axis().Direction();
                } else {
                    g.type = Geom::Type::Point;  // (another curve: its middle)
                    g.p = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
                }
                break;
            }
            case TopAbs_FACE: {
                const TopoDS_Face& f = TopoDS::Face(sub);
                BRepAdaptor_Surface s(f);
                switch (s.GetType()) {
                    case GeomAbs_Plane: {
                        g.type = Geom::Type::Plane;
                        g.p = s.Plane().Location();
                        gp_Dir n = s.Plane().Axis().Direction();
                        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
                        g.d = n;
                        break;
                    }
                    case GeomAbs_Cylinder:
                        g.type = Geom::Type::Axis;
                        g.p = s.Cylinder().Location();
                        g.d = s.Cylinder().Axis().Direction();
                        break;
                    case GeomAbs_Cone:
                        g.type = Geom::Type::Axis;
                        g.p = s.Cone().Location();
                        g.d = s.Cone().Axis().Direction();
                        break;
                    case GeomAbs_Sphere:
                        g.type = Geom::Type::Point;
                        g.p = s.Sphere().Location();
                        break;
                    case GeomAbs_Torus:
                        g.type = Geom::Type::Axis;
                        g.p = s.Torus().Location();
                        g.d = s.Torus().Axis().Direction();
                        break;
                    default:
                        break;
                }
                break;
            }
            default:
                break;
        }
    } catch (const Standard_Failure&) {
        g.type = Geom::Type::None;
    }
    return g;
}

namespace {

/// A part's move from its 6 unknowns: a rotation vector (scaled by the size) and a translation.
gp_Trsf moveOf(const double* x, double size) {
    const gp_Vec w(x[0] / size, x[1] / size, x[2] / size);
    gp_Trsf r;
    const double angle = w.Magnitude();
    if (angle > 1e-15) r.SetRotation(gp_Ax1(gp::Origin(), gp_Dir(w)), angle);
    gp_Trsf t;
    t.SetTranslation(gp_Vec(x[3], x[4], x[5]));
    return t * r;
}

}  // namespace

gp_Trsf rigid(const gp_Trsf& t) {
    gp_Quaternion q = t.GetRotation();
    q.Normalize();
    gp_Trsf out;
    out.SetRotation(q);
    out.SetTranslationPart(gp_Vec(t.TranslationPart()));
    return out;
}

double Path::wrap(double s) const {
    if (!closed || length <= 0) return std::clamp(s, 0.0, length);
    s = std::fmod(s, length);
    return s < 0 ? s + length : s;
}

gp_Trsf Path::frame(double s) const {
    gp_Trsf t;
    if (points.size() < 2) return t;
    s = wrap(s);
    const auto it = std::upper_bound(lengths.begin(), lengths.end(), s);
    const size_t i = std::min<size_t>(size_t(std::max<std::ptrdiff_t>(it - lengths.begin(), 1)) - 1, points.size() - 2);
    const double span = lengths[i + 1] - lengths[i];
    const double u = span > 0 ? std::clamp((s - lengths[i]) / span, 0.0, 1.0) : 0;
    const gp_Pnt p(points[i].XYZ() * (1 - u) + points[i + 1].XYZ() * u);
    gp_Vec x = gp_Vec(tangents[i]) * (1 - u) + gp_Vec(tangents[i + 1]) * u;
    x -= gp_Vec(normal) * x.Dot(gp_Vec(normal));  // (in the plane)
    if (x.Magnitude() < 1e-12) x = gp_Vec(tangents[i]);
    t.SetTransformation(gp_Ax3(p, normal, gp_Dir(x)), gp_Ax3());
    return t;
}

double Path::project(const gp_Pnt& p) const {
    double best = 1e300, at = 0;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const gp_Vec seg(points[i], points[i + 1]);
        const double l2 = seg.SquareMagnitude();
        const double u = l2 > 0 ? std::clamp(gp_Vec(points[i], p).Dot(seg) / l2, 0.0, 1.0) : 0;
        const gp_Pnt q(points[i].XYZ() + seg.XYZ() * u);
        const double d = q.SquareDistance(p);
        if (d < best) {
            best = d;
            at = lengths[i] + (lengths[i + 1] - lengths[i]) * u;
        }
    }
    return at;
}

std::shared_ptr<const Path> pathOf(const TopoDS_Shape& shape, QString* why) {
    auto fail = [&](const QString& w) {
        if (why) *why = w;
        return std::shared_ptr<const Path>();
    };
    TopoDS_Wire wire;
    TopExp_Explorer wires(shape, TopAbs_WIRE);
    if (wires.More()) {
        wire = TopoDS::Wire(wires.Current());
    } else {
        BRepBuilderAPI_MakeWire mw;
        for (TopExp_Explorer e(shape, TopAbs_EDGE); e.More(); e.Next()) mw.Add(TopoDS::Edge(e.Current()));
        if (!mw.IsDone()) return fail("The path: a wire or an edge.");
        wire = mw.Wire();
    }
    auto path = std::make_shared<Path>();
    try {
        BRepAdaptor_CompCurve curve(wire);
        const double length = GCPnts_AbscissaPoint::Length(curve);
        if (length <= 0) return fail("The path has no length.");
        GCPnts_UniformAbscissa sampler(curve, 2001);
        if (!sampler.IsDone() || sampler.NbPoints() < 3) return fail("The path cannot be followed.");
        for (int i = 1; i <= sampler.NbPoints(); ++i) path->points.push_back(curve.Value(sampler.Parameter(i)));
        path->closed = path->points.front().Distance(path->points.back()) < length * 1e-6;
        if (path->closed) path->points.back() = path->points.front();
    } catch (const Standard_Failure&) {
        return fail("The path cannot be followed.");
    }
    const size_t n = path->points.size();
    path->lengths.assign(n, 0);
    for (size_t i = 1; i < n; ++i) path->lengths[i] = path->lengths[i - 1] + path->points[i - 1].Distance(path->points[i]);
    path->length = path->lengths.back();
    // Its plane: Newell's normal; every point in it.
    gp_XYZ normal(0, 0, 0), mean(0, 0, 0);
    for (size_t i = 0; i < n; ++i) {
        const gp_XYZ a = path->points[i].XYZ(), b = path->points[(i + 1) % n].XYZ();
        normal += gp_XYZ((a.Y() - b.Y()) * (a.Z() + b.Z()), (a.Z() - b.Z()) * (a.X() + b.X()), (a.X() - b.X()) * (a.Y() + b.Y()));
        mean += a;
    }
    mean /= double(n);
    if (normal.Modulus() < 1e-12 * path->length * path->length) {  // (a straight path: any plane through it)
        const gp_Vec along(path->points.front(), path->points.back());
        const gp_Vec other = std::abs(along.Normalized().Z()) < 0.9 ? gp_Vec(0, 0, 1) : gp_Vec(1, 0, 0);
        normal = along.Crossed(other).XYZ();
    }
    path->normal = gp_Dir(normal);
    for (const gp_Pnt& p : path->points)
        if (std::abs(gp_Vec(gp_Pnt(mean), p).Dot(gp_Vec(path->normal))) > path->length * 1e-6)
            return fail("The path must be planar.");
    path->tangents.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t a = i == 0 ? (path->closed ? n - 2 : 0) : i - 1;
        const size_t b = i == n - 1 ? (path->closed ? 1 : n - 1) : i + 1;
        const gp_Vec t(path->points[a], path->points[b]);
        path->tangents[i] = t.Magnitude() > 1e-15 ? gp_Dir(t) : (i > 0 ? path->tangents[i - 1] : gp_Dir(1, 0, 0));
    }
    return path;
}

namespace {

Geom placed(const Geom& g, const gp_Trsf& t) {
    Geom out = g;
    out.p = g.p.Transformed(t);
    out.d = g.d.Transformed(t);
    return out;
}

/// A part's whole move: its own (its unknowns), after the move of the part it turns on (its parent: a lever turns with
/// its handlebar unless it turns on it), so that the smallest moves keep each part where its parent takes it.
gp_Trsf motionOf(int part, const std::vector<int>& slot, const std::vector<int>& parent, const std::vector<double>& x,
                 double size) {
    gp_Trsf t;
    for (int p = part, depth = 0; p >= 0 && depth < 1000; p = parent[size_t(p)], ++depth)
        if (slot[size_t(p)] >= 0) t = moveOf(&x[size_t(slot[size_t(p)])], size) * t;
    return t;
}

/// A joint's values for its motion D since it was made (in its first part's coordinates).
JointValues valuesOf(const Mate& m, const gp_Trsf& D) {
    const gp_Quaternion q = D.GetRotation();
    const gp_Vec u(m.ga.d);
    JointValues j;
    j.angle = std::remainder(2 * std::atan2(q.X() * u.X() + q.Y() * u.Y() + q.Z() * u.Z(), q.W()), 2 * M_PI);
    const gp_Vec moved(m.ga.p, m.ga.p.Transformed(D));
    const gp_Ax3 frame(m.ga.p, m.ga.d);  // (the plane's own U, V)
    j.slide = moved.Dot(u);
    j.u = moved.Dot(gp_Vec(frame.XDirection()));
    j.v = moved.Dot(gp_Vec(frame.YDirection()));
    return j;
}

void residuals(const std::vector<Mate>& mates, const std::vector<gp_Trsf>& placements, const std::vector<int>& slot,
               const std::vector<int>& parent, const std::vector<double>& x, double size, std::vector<double>& f,
               const std::vector<gp_Trsf>& previous) {
    f.clear();
    auto placementOf = [&](int part) { return motionOf(part, slot, parent, x, size) * placements[size_t(part)]; };
    auto where = [&](int part, const Geom& g) { return placed(g, placementOf(part)); };
    // A part's motion since before: its turn about an axis (radians), its slide along a direction.
    // A part's motion since before, relative to the part it turns on (ref, if any: a lever on a handlebar turning with
    // it has not turned on it), expressed in the world.
    auto beforeOf = [&](int part) { return part < int(previous.size()) ? previous[size_t(part)] : placements[size_t(part)]; };
    auto motion = [&](int part, int ref = -1) {
        if (ref < 0) return placementOf(part) * beforeOf(part).Inverted();
        const gp_Trsf r = placementOf(ref);
        const gp_Trsf now = r.Inverted() * placementOf(part), before = beforeOf(ref).Inverted() * beforeOf(part);
        return r * now * before.Inverted() * r.Inverted();
    };
    auto turn = [&](int part, const gp_Dir& axis, int ref = -1) {
        const gp_Quaternion q = motion(part, ref).GetRotation();
        return 2 * std::atan2(q.X() * axis.X() + q.Y() * axis.Y() + q.Z() * axis.Z(), q.W());
    };
    for (const Mate& m : mates) {
        if (m.kind == Kind::Fix || m.b < 0) continue;
        const Geom A = where(m.a, m.ga), B = where(m.b, m.gb);
        const gp_Vec na(A.d), nb(B.d), ab(A.p, B.p);
        auto push3 = [&](const gp_Vec& v) {
            f.push_back(v.X());
            f.push_back(v.Y());
            f.push_back(v.Z());
        };
        using T = Geom::Type;
        const bool planes = A.type == T::Plane && B.type == T::Plane, axes = A.type == T::Axis && B.type == T::Axis;
        if (m.kind == Kind::Belt) {  // the piece where the path's frame puts it, carried by the wheel's turn
            if (!m.path) continue;
            const double s = m.sPrev + (m.flip ? -1 : 1) * m.value * turn(m.a, A.d, m.refA);
            const gp_Trsf D = (m.path->frame(s) * m.rel).Inverted() * placementOf(m.b);
            const gp_Quaternion q = D.GetRotation();
            const double sc = q.W() < 0 ? -2 * size : 2 * size;
            push3(gp_Vec(q.X() * sc, q.Y() * sc, q.Z() * sc));
            push3(gp_Vec(D.TranslationPart()));
            continue;
        }
        // A joint: the second part's motion relative to the first (in its coordinates) is only the joint's.
        if (m.hasRel || m.kind == Kind::Rigid || m.kind == Kind::Slider) {
            if (m.kind == Kind::Rigid || m.kind == Kind::Slider || m.kind == Kind::Revolute || m.kind == Kind::Cylindrical ||
                m.kind == Kind::Planar || m.kind == Kind::Ball || m.kind == Kind::Helical || m.kind == Kind::PointContact ||
                m.kind == Kind::SphereCylinder || m.kind == Kind::LineContact || m.kind == Kind::PinSphere) {
                const gp_Trsf now = placementOf(m.a).Inverted() * placementOf(m.b);
                const gp_Trsf D = now * m.rel.Inverted();
                const gp_Quaternion q = D.GetRotation();
                const double s = q.W() < 0 ? -2 * size : 2 * size;
                const gp_Vec turn(q.X() * s, q.Y() * s, q.Z() * s);  // (its axis times about the angle, scaled)
                const gp_Vec t(D.TranslationPart());
                const gp_Vec u(m.ga.d);
                const gp_Vec moved(m.ga.p, m.ga.p.Transformed(D));  // where the joint's point went
                switch (m.kind) {
                    case Kind::Rigid: push3(turn); push3(t); break;
                    case Kind::Slider: push3(turn); push3(t.Crossed(u)); break;
                    case Kind::Revolute: push3(turn.Crossed(u)); push3(moved); break;
                    case Kind::Cylindrical: push3(turn.Crossed(u)); push3(moved.Crossed(u)); break;
                    case Kind::Planar: push3(turn.Crossed(u)); f.push_back(moved.Dot(u)); break;
                    case Kind::Helical: {  // a screw: the slide along the axis is the pitch times the turns
                        push3(turn.Crossed(u));
                        push3(moved.Crossed(u));
                        const double angle = 2 * std::atan2(q.X() * u.X() + q.Y() * u.Y() + q.Z() * u.Z(), q.W());
                        f.push_back(moved.Dot(u) - m.value * angle / (2 * M_PI));
                        break;
                    }
                    case Kind::PointContact:  // its point on the plane
                        f.push_back(gp_Vec(m.ga.p, m.c.Transformed(D)).Dot(u));
                        break;
                    case Kind::SphereCylinder:  // its point on the axis
                        push3(gp_Vec(m.ga.p, m.c.Transformed(D)).Crossed(u));
                        break;
                    case Kind::LineContact: {  // its line in the plane: two of its points
                        f.push_back(gp_Vec(m.ga.p, m.c.Transformed(D)).Dot(u));
                        const gp_Pnt far = m.c.Translated(gp_Vec(m.v) * size);
                        f.push_back(gp_Vec(m.ga.p, far.Transformed(D)).Dot(u));
                        break;
                    }
                    case Kind::PinSphere:  // the ball joint, the turning about the pin held
                        push3(moved);
                        f.push_back(turn.Dot(gp_Vec(m.v)));
                        break;
                    default: push3(moved); break;  // Ball
                }
                // Its values typed (driven): held there.
                if (m.driveAngle || m.driveSlide || m.driveU || m.driveV) {
                    const JointValues j = valuesOf(m, D);
                    if (m.driveAngle) f.push_back(size * std::remainder(j.angle - *m.driveAngle, 2 * M_PI));
                    if (m.driveSlide) f.push_back(j.slide - *m.driveSlide);
                    if (m.driveU) f.push_back(j.u - *m.driveU);
                    if (m.driveV) f.push_back(j.v - *m.driveV);
                }
                continue;
            }
        }
        switch (m.kind) {
            case Kind::Coincident:
                if (planes) {  // facing each other (or aligned), in one plane
                    push3(m.flip ? na - nb : na + nb);
                    f.push_back(ab.Dot(na));
                } else if (axes) {
                    push3(na.Crossed(nb));
                    push3(ab.Crossed(na));
                } else if (A.type == T::Point && B.type == T::Point) {
                    push3(ab);
                } else if (A.type == T::Plane || B.type == T::Plane) {
                    const Geom& plane = A.type == T::Plane ? A : B;
                    const Geom& other = A.type == T::Plane ? B : A;
                    f.push_back(gp_Vec(plane.p, other.p).Dot(gp_Vec(plane.d)));
                    if (other.type == T::Axis) f.push_back(gp_Vec(other.d).Dot(gp_Vec(plane.d)));
                } else {  // a point on an axis
                    const Geom& axis = A.type == T::Axis ? A : B;
                    const Geom& point = A.type == T::Axis ? B : A;
                    push3(gp_Vec(axis.p, point.p).Crossed(gp_Vec(axis.d)));
                }
                break;
            case Kind::Concentric:
                push3(na.Crossed(nb));
                push3(ab.Crossed(na));
                break;
            case Kind::Parallel:
                if (A.type == T::Plane && B.type == T::Axis) f.push_back(na.Dot(nb));
                else if (A.type == T::Axis && B.type == T::Plane) f.push_back(na.Dot(nb));
                else push3(na.Crossed(nb));
                break;
            case Kind::Perpendicular:
                if ((A.type == T::Plane) != (B.type == T::Plane)) push3(na.Crossed(nb));
                else f.push_back(na.Dot(nb));
                break;
            case Kind::Distance: {
                const double d = m.value * (m.flip ? -1 : 1);
                if (planes) {
                    push3(na + nb);
                    f.push_back(ab.Dot(na) - d);
                } else if (A.type == T::Point && B.type == T::Point) {
                    f.push_back(ab.Magnitude() - std::abs(m.value));
                } else if (A.type == T::Plane || B.type == T::Plane) {
                    const Geom& plane = A.type == T::Plane ? A : B;
                    const Geom& other = A.type == T::Plane ? B : A;
                    f.push_back(gp_Vec(plane.p, other.p).Dot(gp_Vec(plane.d)) - d);
                } else if (axes) {  // parallel axes at that distance
                    push3(na.Crossed(nb));
                    f.push_back(ab.Crossed(na).Magnitude() - std::abs(m.value));
                } else {
                    const Geom& axis = A.type == T::Axis ? A : B;
                    const Geom& point = A.type == T::Axis ? B : A;
                    f.push_back(gp_Vec(axis.p, point.p).Crossed(gp_Vec(axis.d)).Magnitude() - std::abs(m.value));
                }
                break;
            }
            case Kind::Angle: {
                const double target = m.value * M_PI / 180;
                f.push_back(std::atan2(na.Crossed(nb).Magnitude(), na.Dot(nb)) - target);
                break;
            }
            case Kind::Fix:
                break;
            // (joints made before 2026-12-28: two sub-shapes, not the part's relative position)
            case Kind::Rigid:
            case Kind::Slider:
                break;
            case Kind::Revolute:  // one axis, the offset along it kept
                push3(na.Crossed(nb));
                push3(ab.Crossed(na));
                f.push_back(ab.Dot(na) - m.value);
                break;
            case Kind::Cylindrical:  // one axis
                push3(na.Crossed(nb));
                push3(ab.Crossed(na));
                break;
            case Kind::Planar:  // one plane, facing each other
                push3(na + nb);
                f.push_back(ab.Dot(na));
                break;
            case Kind::Ball:  // one point
                push3(ab);
                break;
            case Kind::Gear:  // turns linked (external gears: the other way round; flip: the same way)
                f.push_back((turn(m.b, B.d, m.refB) + (m.flip ? -1 : 1) * m.value * turn(m.a, A.d, m.refA)) * size);
                break;
            case Kind::Rack: {  // the rack's slide linked to the gear's turn
                const gp_Trsf rackMotion = motion(m.b, m.refB);
                const double slide = rackMotion.TranslationPart().Dot(gp_XYZ(B.d.X(), B.d.Y(), B.d.Z()));
                f.push_back(slide - (m.flip ? -1 : 1) * m.value * turn(m.a, A.d, m.refA));
                break;
            }
            default:  // (the joints with their relative placement: above)
                break;
        }
    }
    (void)size;
}

double largest(const std::vector<double>& f) {
    double m = 0;
    for (double v : f) m = std::max(m, std::abs(v));
    return m;
}

bool cholesky(std::vector<double>& a, std::vector<double>& b, size_t n) {
    for (size_t j = 0; j < n; ++j) {
        double s = a[j * n + j];
        for (size_t k = 0; k < j; ++k) s -= a[j * n + k] * a[j * n + k];
        if (s <= 0) return false;
        a[j * n + j] = std::sqrt(s);
        for (size_t i = j + 1; i < n; ++i) {
            double t = a[i * n + j];
            for (size_t k = 0; k < j; ++k) t -= a[i * n + k] * a[j * n + k];
            a[i * n + j] = t / a[j * n + j];
        }
    }
    for (size_t i = 0; i < n; ++i) {
        double t = b[i];
        for (size_t k = 0; k < i; ++k) t -= a[i * n + k] * b[k];
        b[i] = t / a[i * n + i];
    }
    for (size_t i = n; i-- > 0;) {
        double t = b[i];
        for (size_t k = i + 1; k < n; ++k) t -= a[k * n + i] * b[k];
        b[i] = t / a[i * n + i];
    }
    return true;
}

}  // namespace

JointValues jointValues(const Mate& m, const gp_Trsf& A, const gp_Trsf& B) {
    return valuesOf(m, A.Inverted() * B * m.rel.Inverted());
}

/// J W J^T (m x m, J: m x n, W: the weights' diagonal), slightly damped (the step's system, solved by Cholesky).
static std::vector<double> weightedNormal(const std::vector<double>& J, const std::vector<double>& w, size_t m, int n) {
    std::vector<double> A(m * m, 0.0);
    double diagonal = 0;
    for (size_t i = 0; i < m; ++i)
        for (size_t j = 0; j <= i; ++j) {
            double v = 0;
            for (int k = 0; k < n; ++k) v += J[i * size_t(n) + size_t(k)] * w[size_t(k)] * J[j * size_t(n) + size_t(k)];
            A[i * m + j] = A[j * m + i] = v;
        }
    for (size_t i = 0; i < m; ++i) diagonal = std::max(diagonal, A[i * m + i]);
    for (size_t i = 0; i < m; ++i) A[i * m + i] += 1e-9 * (1 + diagonal);
    return A;
}

namespace {
Result solveMates(const std::vector<gp_Trsf>& placements, std::vector<bool> fixed, const std::vector<double>& weights,
                  const std::vector<Mate>& mates, double size, const std::vector<gp_Trsf>& previous, const Target* target);
}  // namespace

Result solve(const std::vector<gp_Trsf>& placements, std::vector<bool> fixed, const std::vector<double>& weights,
             const std::vector<Mate>& given, double size, const std::vector<gp_Trsf>& previous, const Target* target) {
    // A belt's piece: where it was along its path just before (it goes on from there).
    std::vector<Mate> mates = given;
    for (Mate& m : mates)
        if (m.kind == Kind::Belt && m.path && m.b >= 0) {
            const gp_Trsf before = size_t(m.b) < previous.size() ? previous[size_t(m.b)] : placements[size_t(m.b)];
            m.sPrev = m.path->project(gp_Pnt((before * m.rel.Inverted()).TranslationPart()));
        }
    // A belt's piece in no other mate (not pulled, not fixed) follows its wheel: placed once the others are solved
    // (exactly where its path puts it), not an unknown (a chain of a hundred links stays fast).
    std::vector<int> uses(placements.size(), 0);
    for (const Mate& m : mates) {
        if (m.a >= 0) ++uses[size_t(m.a)];
        if (m.b >= 0) ++uses[size_t(m.b)];
    }
    std::vector<Mate> rest, followers;
    for (const Mate& m : mates) {
        const bool follower = m.kind == Kind::Belt && m.path && m.a >= 0 && m.b >= 0 && uses[size_t(m.b)] == 1 &&
                              !fixed[size_t(m.b)] && !(target && target->part == m.b);
        (follower ? followers : rest).push_back(m);
    }
    Result result = solveMates(placements, fixed, weights, rest, size, previous, target);
    if (!result.ok) return result;
    auto after = [&](int part) { return result.moves[size_t(part)] * placements[size_t(part)]; };
    auto before = [&](int part) { return size_t(part) < previous.size() ? previous[size_t(part)] : placements[size_t(part)]; };
    for (const Mate& m : followers) {
        const gp_Trsf now = after(m.a);
        const gp_Dir axis = placed(m.ga, now).d;
        gp_Trsf motion = now * before(m.a).Inverted();
        if (m.refA >= 0) {  // (relative to the part it turns on)
            const gp_Trsf r = after(m.refA);
            motion = r * (r.Inverted() * now) * (before(m.refA).Inverted() * before(m.a)).Inverted() * r.Inverted();
        }
        const gp_Quaternion q = motion.GetRotation();
        const double turn = 2 * std::atan2(q.X() * axis.X() + q.Y() * axis.Y() + q.Z() * axis.Z(), q.W());
        const double s = m.sPrev + (m.flip ? -1 : 1) * m.value * turn;
        result.moves[size_t(m.b)] = m.path->frame(s) * m.rel * placements[size_t(m.b)].Inverted();
    }
    return result;
}

namespace {
Result solveMates(const std::vector<gp_Trsf>& placements, std::vector<bool> fixed, const std::vector<double>& weights,
                  const std::vector<Mate>& mates, double size, const std::vector<gp_Trsf>& previous, const Target* target) {
    Result result;
    const size_t parts = placements.size();
    result.moves.assign(parts, gp_Trsf());
    size = std::max(size, 1e-9);
    for (const Mate& m : mates) {
        if (m.kind == Kind::Fix && m.a >= 0) fixed[size_t(m.a)] = true;
        const bool needsA = m.kind != Kind::Fix && m.kind != Kind::Rigid;  // (a joint: what it moves about only)
        const bool needsB = needsA && m.kind != Kind::Slider && !m.hasRel && m.kind != Kind::Belt;
        if ((needsA && m.ga.type == Geom::Type::None) || (needsB && m.gb.type == Geom::Type::None)) {
            result.message = "A mate refers to something it cannot use (a plane, an axis or a point is needed).";
            return result;
        }
    }
    // The unknowns: 6 per part that is in a mate and not fixed.
    std::vector<bool> used(parts, false);
    for (const Mate& m : mates)
        if (m.kind != Kind::Fix) {
            if (m.a >= 0) used[size_t(m.a)] = true;
            if (m.b >= 0) used[size_t(m.b)] = true;
        }
    if (target && target->part >= 0 && target->part < int(parts)) used[size_t(target->part)] = true;
    std::vector<int> slot(parts, -1);
    std::vector<double> w;
    int n = 0;
    for (size_t i = 0; i < parts; ++i)
        if (used[i] && !fixed[i]) {
            slot[i] = n;
            for (int k = 0; k < 6; ++k) w.push_back(i < weights.size() ? weights[i] : 1.0);
            n += 6;
        }
    // Each part's parent: the part it turns (slides...) on through a joint, if that makes no loop.
    std::vector<int> parent(parts, -1);
    auto above = [&](int p, int q) {  // q is p or one of its parents
        for (int depth = 0; p >= 0 && depth < 1000; p = parent[size_t(p)], ++depth)
            if (p == q) return true;
        return false;
    };
    for (const Mate& j : mates) {
        const bool joint = j.kind == Kind::Rigid || j.kind == Kind::Revolute || j.kind == Kind::Slider ||
                           j.kind == Kind::Cylindrical || j.kind == Kind::Planar || j.kind == Kind::Ball ||
                           j.kind == Kind::Helical || j.kind == Kind::PointContact || j.kind == Kind::SphereCylinder ||
                           j.kind == Kind::LineContact || j.kind == Kind::PinSphere;
        if (!joint || j.a < 0 || j.b < 0 || j.a == j.b || slot[size_t(j.b)] < 0 || parent[size_t(j.b)] >= 0) continue;
        if (!above(j.a, j.b)) parent[size_t(j.b)] = j.a;
    }
    // A part pulled moves first: what it hangs on (its parents) only if it must (a brake lever pulled, the handlebar
    // held).
    if (target && target->part >= 0)
        for (int p = parent[size_t(target->part)], depth = 0; p >= 0 && depth < 1000; p = parent[size_t(p)], ++depth)
            if (slot[size_t(p)] >= 0)
                for (int k = 0; k < 6; ++k) w[size_t(slot[size_t(p)] + k)] *= 1e-9;
    std::vector<double> x(size_t(n), 0.0), f, trial;
    residuals(mates, placements, slot, parent, x, size, f, previous);
    const size_t m = f.size();
    if (n == 0 || m == 0) {
        result.ok = largest(f) < 1e-7 * size;
        result.residual = largest(f);
        result.message = n == 0 && m > 0 && !result.ok ? "Every part in these mates is fixed: nothing can move." : QString();
        return result;
    }
    const double tolerance = 1e-10 * size;
    double error = largest(f);
    std::vector<double> J(m * size_t(n));
    auto jacobian = [&]() {
        std::vector<double> f0, f1;
        residuals(mates, placements, slot, parent, x, size, f0, previous);
        for (int k = 0; k < n; ++k) {
            const double h = 1e-7 * size;
            std::vector<double> xh = x;
            xh[size_t(k)] += h;
            residuals(mates, placements, slot, parent, xh, size, f1, previous);
            for (size_t i = 0; i < m; ++i) J[i * size_t(n) + size_t(k)] = (f1[i] - f0[i]) / h;
        }
    };
    for (int iteration = 0; iteration < 100 && error > tolerance; ++iteration) {
        jacobian();
        // The smallest weighted step: dx = -W J^T (J W J^T + damping)^-1 f.
        std::vector<double> A = weightedNormal(J, w, m, n);
        std::vector<double> y = f;
        if (!cholesky(A, y, m)) break;
        std::vector<double> dx(size_t(n), 0.0);
        for (int k = 0; k < n; ++k) {
            double v = 0;
            for (size_t i = 0; i < m; ++i) v += J[i * size_t(n) + size_t(k)] * y[i];
            dx[size_t(k)] = -w[size_t(k)] * v;
        }
        double t = 1;
        for (int k = 0; k < 20; ++k, t /= 2) {
            trial = x;
            for (int i = 0; i < n; ++i) trial[size_t(i)] += t * dx[size_t(i)];
            residuals(mates, placements, slot, parent, trial, size, f, previous);
            if (largest(f) < error) break;
        }
        x = trial;
        error = largest(f);
    }
    // The pulled point: the smallest motions keeping the mates (their Jacobian's null space) bringing it nearest.
    if (target && target->part >= 0 && slot[size_t(target->part)] >= 0 && error <= 1e-7 * size) {
        auto pointAt = [&](const std::vector<double>& xs) {
            const gp_Trsf t = motionOf(target->part, slot, parent, xs, size) * placements[size_t(target->part)];
            return target->local.Transformed(t);
        };
        // How far it is from where it is pulled (a line of sight: across it only, as seen on the screen).
        const gp_Vec sight = target->sight.Magnitude() > 1e-30 ? target->sight.Normalized() : gp_Vec();
        auto offset = [&](const gp_Pnt& p) {
            gp_Vec r(target->place, p);
            return r - sight * r.Dot(sight);
        };
        auto pull = [&](const std::vector<double>& xs) { return offset(pointAt(xs)).Magnitude(); };
        for (int iteration = 0; iteration < 40; ++iteration) {
            jacobian();
            residuals(mates, placements, slot, parent, x, size, f, previous);
            const gp_Vec off = offset(pointAt(x));
            const double r[3] = {off.X(), off.Y(), off.Z()};
            if (std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]) < 1e-9 * size) break;
            // The point's Jacobian (3 x n).
            std::vector<double> Jt(3 * size_t(n), 0.0);
            for (int k = 0; k < n; ++k) {
                std::vector<double> xh = x;
                const double h = 1e-7 * size;
                xh[size_t(k)] += h;
                const gp_Vec q = offset(pointAt(xh));
                Jt[0 * size_t(n) + size_t(k)] = (q.X() - off.X()) / h;
                Jt[1 * size_t(n) + size_t(k)] = (q.Y() - off.Y()) / h;
                Jt[2 * size_t(n) + size_t(k)] = (q.Z() - off.Z()) / h;
            }
            // The mates' null space projector: N = I - W Jm^T (Jm W Jm^T)^-1 Jm (weighted).
            std::vector<double> A = weightedNormal(J, w, m, n);
            auto project = [&](std::vector<double> v) {  // N v
                std::vector<double> jv(m, 0.0);
                for (size_t i = 0; i < m; ++i)
                    for (int k = 0; k < n; ++k) jv[i] += J[i * size_t(n) + size_t(k)] * v[size_t(k)];
                std::vector<double> a = A;
                if (!cholesky(a, jv, m)) return v;
                for (int k = 0; k < n; ++k) {
                    double s2 = 0;
                    for (size_t i = 0; i < m; ++i) s2 += J[i * size_t(n) + size_t(k)] * jv[i];
                    v[size_t(k)] -= w[size_t(k)] * s2;
                }
                return v;
            };
            // Columns of Jt N (rows of N Jt^T, N being W-self-adjoint): B = Jt N W (3 x n), then the step
            // dz = -W N^T Jt^T (Jt N W N^T Jt^T + damping)^-1 r, projected: the smallest motion along the free ones.
            std::vector<std::vector<double>> rows(3);
            for (int i = 0; i < 3; ++i) {
                std::vector<double> col(static_cast<size_t>(n), 0.0);
                for (int k = 0; k < n; ++k) col[size_t(k)] = w[size_t(k)] * Jt[size_t(i) * size_t(n) + size_t(k)];
                rows[size_t(i)] = project(col);  // N W Jt^T column i
            }
            double G[9];
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) {
                    double v = 0;
                    for (int k = 0; k < n; ++k) v += Jt[size_t(i) * size_t(n) + size_t(k)] * rows[size_t(j)][size_t(k)];
                    G[i * 3 + j] = v;
                }
            const double g = std::max({G[0], G[4], G[8], 1e-30});
            std::vector<double> Gm(G, G + 9), y(r, r + 3);
            for (int i = 0; i < 3; ++i) Gm[size_t(i) * 3 + size_t(i)] += 1e-6 * g;
            if (!cholesky(Gm, y, 3)) break;
            std::vector<double> dx(size_t(n), 0.0);
            for (int k = 0; k < n; ++k)
                for (int i = 0; i < 3; ++i) dx[size_t(k)] -= rows[size_t(i)][size_t(k)] * y[size_t(i)];
            // A step that brings it nearer, the mates made to hold again after it.
            const double before = pull(x);
            bool better = false;
            for (double t = 1; t > 1e-3 && !better; t /= 2) {
                trial = x;
                for (int k = 0; k < n; ++k) trial[size_t(k)] += t * dx[size_t(k)];
                for (int fix = 0; fix < 10; ++fix) {  // back onto the mates (small corrections)
                    std::vector<double> ft;
                    residuals(mates, placements, slot, parent, trial, size, ft, previous);
                    if (largest(ft) <= 1e-9 * size) break;
                    // (the Jacobian at x: these corrections are small, it is close enough and costs nothing)
                    std::vector<double> a = A, yy = ft;  // (A: J W J^T, damped, as above)
                    if (!cholesky(a, yy, m)) break;
                    for (int k = 0; k < n; ++k) {
                        double v = 0;
                        for (size_t i = 0; i < m; ++i) v += J[i * size_t(n) + size_t(k)] * yy[i];
                        trial[size_t(k)] -= w[size_t(k)] * v;
                    }
                }
                std::vector<double> ft;
                residuals(mates, placements, slot, parent, trial, size, ft, previous);
                if (largest(ft) <= 1e-7 * size && pull(trial) < before - 1e-12 * size) better = true;
            }
            if (!better) break;
            x = trial;
        }
        residuals(mates, placements, slot, parent, x, size, f, previous);
        error = largest(f);
    }
    result.residual = error;
    result.ok = error <= 1e-7 * size;
    for (size_t i = 0; i < parts; ++i)
        result.moves[i] = motionOf(int(i), slot, parent, x, size);
    // Degrees of freedom left: unknowns minus the rank of the mates' Jacobian there.
    jacobian();
    {
        std::vector<double> M = J;
        int rank = 0;
        std::vector<bool> usedRow(m, false);
        for (int col = 0; col < n; ++col) {
            size_t best = m;
            double big = 1e-9;
            for (size_t r = 0; r < m; ++r)
                if (!usedRow[r] && std::abs(M[r * size_t(n) + size_t(col)]) > big) big = std::abs(M[r * size_t(n) + size_t(col)]), best = r;
            if (best == m) continue;
            usedRow[best] = true;
            ++rank;
            for (size_t r = 0; r < m; ++r) {
                if (r == best) continue;
                const double fct = M[r * size_t(n) + size_t(col)] / M[best * size_t(n) + size_t(col)];
                if (fct == 0) continue;
                for (int c = col; c < n; ++c) M[r * size_t(n) + size_t(c)] -= fct * M[best * size_t(n) + size_t(c)];
            }
        }
        result.freedom = n - rank;
    }
    if (!result.ok) result.message = "The mates cannot all hold together (conflicting, or a value out of reach).";
    return result;
}
}  // namespace

QString kindName(Kind k) {
    switch (k) {
        case Kind::Coincident: return "Coincident";
        case Kind::Parallel: return "Parallel";
        case Kind::Perpendicular: return "Perpendicular";
        case Kind::Concentric: return "Concentric";
        case Kind::Distance: return "Distance";
        case Kind::Angle: return "Angle";
        case Kind::Fix: return "Fix";
        case Kind::Gear: return "Gear";
        case Kind::Rack: return "Rack";
        case Kind::Rigid: return "Rigid";
        case Kind::Revolute: return "Revolute";
        case Kind::Slider: return "Slider";
        case Kind::Cylindrical: return "Cylindrical";
        case Kind::Planar: return "Planar";
        case Kind::Ball: return "Ball";
        case Kind::Helical: return "Helical";
        case Kind::PointContact: return "PointContact";
        case Kind::SphereCylinder: return "SphereCylinder";
        case Kind::LineContact: return "LineContact";
        case Kind::PinSphere: return "PinSphere";
        case Kind::Belt: return "Belt";
    }
    return {};
}

QString kindId(Kind k) {
    return kindName(k).toLower();
}

bool kindFromId(const QString& id, Kind& k) {
    for (Kind c : {Kind::Coincident, Kind::Parallel, Kind::Perpendicular, Kind::Concentric, Kind::Distance, Kind::Angle,
                   Kind::Fix, Kind::Gear, Kind::Rack, Kind::Rigid, Kind::Revolute, Kind::Slider, Kind::Cylindrical,
                   Kind::Planar, Kind::Ball, Kind::Helical, Kind::PointContact, Kind::SphereCylinder, Kind::LineContact,
                   Kind::PinSphere, Kind::Belt})
        if (kindId(c) == id) {
            k = c;
            return true;
        }
    return false;
}

}  // namespace assembly
