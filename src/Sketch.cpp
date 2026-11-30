#include "Sketch.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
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
                if (e.a.Distance(e.b) < tiny || e.a.Distance(e.c) < tiny || e.b.Distance(e.c) < tiny) return TopoDS_Shape();
                GC_MakeArcOfCircle arc(toSpace(s, e.a), toSpace(s, e.c), toSpace(s, e.b));  // start, through, end
                if (!arc.IsDone()) return TopoDS_Shape();
                return BRepBuilderAPI_MakeEdge(arc.Value()).Shape();
            }
            case Element::Type::Circle: {
                if (e.r < tiny) return TopoDS_Shape();
                const gp_Ax2 axis(toSpace(s, e.c), s.plane.Direction(), s.plane.XDirection());
                return BRepBuilderAPI_MakeEdge(gp_Circ(axis, e.r)).Shape();
            }
        }
    } catch (const Standard_Failure&) {
    }
    return TopoDS_Shape();
}

TopoDS_Shape build(const Sketch& s, QString* error) {
    Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
    for (const Element& e : s.elements) {
        const TopoDS_Shape edge = edgeOf(s, e);
        if (!edge.IsNull()) edges->Append(edge);
    }
    if (edges->IsEmpty()) {
        if (error) *error = "The sketch is empty.";
        return TopoDS_Shape();
    }
    try {
        // The elements joined into contours (ends closer than a tolerance).
        Handle(TopTools_HSequenceOfShape) wires;
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, Standard_False, wires);
        std::vector<TopoDS_Shape> open;
        std::vector<std::pair<TopoDS_Face, double>> faces;  // the closed contours' faces, with their areas
        for (int i = 1; i <= wires->Length(); ++i) {
            const TopoDS_Wire wire = TopoDS::Wire(wires->Value(i));
            BRepBuilderAPI_MakeFace maker(gp_Pln(s.plane), wire, Standard_True);
            if (BRep_Tool::IsClosed(wire) && maker.IsDone()) {
                TopoDS_Face face = maker.Face();
                GProp_GProps props;
                BRepGProp::SurfaceProperties(face, props);
                if (props.Mass() < 0) {  // the contour ran the other way: built again reversed
                    face = BRepBuilderAPI_MakeFace(gp_Pln(s.plane), TopoDS::Wire(wire.Reversed()), Standard_True).Face();
                    BRepGProp::SurfaceProperties(face, props);
                }
                faces.push_back({face, std::abs(props.Mass())});
            } else {
                open.push_back(wire);
            }
        }
        // Nesting: a contour inside an odd number of others is a hole in the
        // smallest of them; inside an even number, a face of its own.
        std::sort(faces.begin(), faces.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
        auto inside = [&](const TopoDS_Face& inner, const TopoDS_Face& outer) {
            const TopExp_Explorer v(inner, TopAbs_VERTEX);
            if (!v.More()) return false;
            const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(v.Current()));
            BRepClass_FaceClassifier classifier(outer, p, 1e-6);
            return classifier.State() == TopAbs_IN;
        };
        std::vector<int> parent(faces.size(), -1), depth(faces.size(), 0);
        for (size_t i = 0; i < faces.size(); ++i)
            for (size_t j = 0; j < i; ++j)  // bigger ones first
                if (inside(faces[i].first, faces[j].first)) {
                    ++depth[i];
                    parent[i] = int(j);  // the last (smallest) container
                }
        std::vector<TopoDS_Shape> result;
        for (size_t i = 0; i < faces.size(); ++i) {
            if (depth[i] % 2 == 1) continue;  // a hole
            TopoDS_Shape face = faces[i].first;
            for (size_t k = 0; k < faces.size(); ++k)
                if (parent[k] == int(i) && depth[k] % 2 == 1) face = BRepAlgoAPI_Cut(face, faces[k].first).Shape();
            result.push_back(face);
        }
        for (const TopoDS_Shape& w : open) result.push_back(w);
        // A compound holding one shape is that shape (a cut face comes in one).
        auto simplest = [](TopoDS_Shape shape) {
            while (shape.ShapeType() == TopAbs_COMPOUND) {
                TopoDS_Iterator it(shape);
                if (!it.More()) break;
                const TopoDS_Shape only = it.Value();
                it.Next();
                if (it.More()) break;
                shape = only;
            }
            return shape;
        };
        for (TopoDS_Shape& r : result) r = simplest(r);
        if (result.size() == 1) return result.front();
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (const TopoDS_Shape& r : result) builder.Add(compound, r);
        return compound;
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("OpenCascade error: %1").arg(e.GetMessageString());
        return TopoDS_Shape();
    }
}

std::vector<gp_Pnt2d> snapPoints(const Sketch& s) {
    std::vector<gp_Pnt2d> points{gp_Pnt2d(0, 0)};  // the plane's origin
    for (const Element& e : s.elements) {
        switch (e.type) {
            case Element::Type::Segment:
                points.push_back(e.a);
                points.push_back(e.b);
                break;
            case Element::Type::Arc:
                points.push_back(e.a);
                points.push_back(e.b);
                break;
            case Element::Type::Circle:
                points.push_back(e.c);
                break;
        }
    }
    return points;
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
}  // namespace

QJsonObject toJson(const Sketch& s) {
    QJsonObject json;
    json["origin"] = xyz(s.plane.Location().XYZ());
    json["normal"] = xyz(s.plane.Direction().XYZ());
    json["xDirection"] = xyz(s.plane.XDirection().XYZ());
    QJsonArray elements;
    for (const Element& e : s.elements) {
        QJsonObject o;
        switch (e.type) {
            case Element::Type::Segment:
                o["type"] = "segment";
                o["a"] = uv(e.a);
                o["b"] = uv(e.b);
                break;
            case Element::Type::Arc:
                o["type"] = "arc";
                o["a"] = uv(e.a);
                o["b"] = uv(e.b);
                o["through"] = uv(e.c);
                break;
            case Element::Type::Circle:
                o["type"] = "circle";
                o["center"] = uv(e.c);
                o["radius"] = e.r;
                break;
        }
        elements.append(o);
    }
    json["elements"] = elements;
    return json;
}

bool fromJson(const QJsonObject& json, Sketch& s) {
    if (!json.contains("normal")) return false;
    try {
        s.plane = gp_Ax3(gp_Pnt(xyzOf(json["origin"])), gp_Dir(xyzOf(json["normal"])), gp_Dir(xyzOf(json["xDirection"])));
    } catch (const Standard_Failure&) {
        return false;
    }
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
            e.type = Element::Type::Arc;
            e.a = uvOf(o["a"]);
            e.b = uvOf(o["b"]);
            e.c = uvOf(o["through"]);
        } else if (type == "circle") {
            e.type = Element::Type::Circle;
            e.c = uvOf(o["center"]);
            e.r = o["radius"].toDouble();
        } else {
            continue;
        }
        s.elements.push_back(e);
    }
    return true;
}

}  // namespace sketch
