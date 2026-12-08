#include "MeshView.h"

#include "MeshExport.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Graphic3d_ArrayOfPoints.hxx>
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

#include <cmath>

namespace meshview {

QJsonObject Settings::toJson() const {
    return QJsonObject{{"mesher", mesher}, {"level", level}};
}

Settings Settings::fromJson(const QJsonObject& json) {
    Settings s;
    s.mesher = json["mesher"].toString(s.mesher);
    s.level = json["level"].toDouble(s.level);
    return s;
}

QStringList meshers() { return {"OpenCascade", "Mefisto"}; }

std::vector<Option> options() {
    return {{"mesher", "Mesher", Option::Kind::Choice, meshers(), 0},
            {"level", "Level of detail", Option::Kind::Stepped, {}, 0.5}};
}

namespace {

/// Mefisto: edges cut into equal segments of about `h` (shared by their faces: a conforming
/// mesh), then each face triangulated by MEFISTO2 in its parametric plane, scaled so that
/// lengths there are about the lengths on the surface; inner nodes put back on the surface.
void mefisto(const TopoDS_Shape& shape, double h, Mesh& mesh) {
    // Edge cuts: parameters along each edge (its own direction) and their points.
    struct Cut {
        std::vector<double> params;
        std::vector<gp_Pnt> points;
    };
    std::map<const TopoDS_TShape*, Cut> cuts;
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge edge = TopoDS::Edge(edges(i).Oriented(TopAbs_FORWARD));
        if (BRep_Tool::Degenerated(edge)) continue;
        BRepAdaptor_Curve curve(edge);
        const double first = curve.FirstParameter(), last = curve.LastParameter();
        const double length = GCPnts_AbscissaPoint::Length(curve, first, last);
        const int n = std::max(1, int(std::ceil(length / h)));
        Cut cut;
        GCPnts_UniformAbscissa uniform(curve, n + 1, first, last);
        if (uniform.IsDone() && uniform.NbPoints() == n + 1)
            for (int k = 1; k <= n + 1; ++k) cut.params.push_back(uniform.Parameter(k));
        else
            for (int k = 0; k <= n; ++k) cut.params.push_back(first + (last - first) * k / n);
        cut.params.front() = first;
        cut.params.back() = last;
        for (double t : cut.params) cut.points.push_back(curve.Value(t));
        // The ends exactly on the vertices (shared with the other edges).
        TopoDS_Vertex v0, v1;
        TopExp::Vertices(edge, v0, v1);
        if (!v0.IsNull()) cut.points.front() = BRep_Tool::Pnt(v0);
        if (!v1.IsNull()) cut.points.back() = BRep_Tool::Pnt(v1);
        cuts[edge.TShape().get()] = std::move(cut);
    }
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    mesh.faceCount = faces.Extent();
    for (int i = 1; i <= faces.Extent(); ++i) {
        const TopoDS_Face face = TopoDS::Face(faces(i));
        const TopoDS_Face fwd = TopoDS::Face(face.Oriented(TopAbs_FORWARD));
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
                        const int n = std::max(1, int(std::ceil(planeLength / h)));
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
                    }
                    if (reversed) {
                        std::reverse(params.begin(), params.end());
                        std::reverse(points.begin(), points.end());
                    }
                    for (size_t k = 0; k + 1 < params.size(); ++k) {  // the last one starts the next edge
                        const gp_Pnt2d p = pcurve->Value(params[k]);
                        R_2 q;
                        q.x = p.X() * su;
                        q.y = p.Y() * sv;
                        if (uv.size() > start && std::hypot(q.x - uv.back().x, q.y - uv.back().y) < 1e-9 * h) continue;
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
            aptrte(0, h, Z(ends.size() - 1), ends.data(), uv.data(), 0, nullptr, nbst, uvst, nbt, nust, ierr);
            if (ierr != 0 || nbt <= 0 || !uvst || !nust) {
                delete[] uvst;
                delete[] nust;
                ++mesh.failedFaces;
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
            mesh.maxDeviation = std::max(mesh.maxDeviation, deviation);
            mesh.faces.push_back({t, TopLoc_Location()});
            mesh.nodes += t->NbNodes();
            mesh.triangles += t->NbTriangles();
        } catch (const Standard_Failure&) {
            ++mesh.failedFaces;
        }
    }
    // Free edges: their cuts.
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    for (int i = 1; i <= edgeFaces.Extent(); ++i) {
        if (!edgeFaces(i).IsEmpty()) continue;
        const auto found = cuts.find(edgeFaces.FindKey(i).TShape().get());
        if (found == cuts.end()) continue;
        mesh.nodes += int(found->second.points.size());
        mesh.edges.push_back(found->second.points);
    }
}

}  // namespace

std::shared_ptr<const Mesh> compute(const TopoDS_Shape& geometry, const Settings& settings, QString* error) {
    if (geometry.IsNull()) {
        if (error) *error = "Nothing to mesh.";
        return nullptr;
    }
    if (settings.mesher == "Mefisto") {
        auto mesh = std::make_shared<Mesh>();
        try {
            Bnd_Box box;
            BRepBndLib::Add(geometry, box);
            const double size = box.IsVoid() ? 1 : std::sqrt(box.SquareExtent());
            // The level of detail: elements of about 10^(1 - level) of the shape's size (level 3: 1 %).
            mefisto(geometry, size * std::pow(10.0, 1 - settings.level), *mesh);
        } catch (const Standard_Failure& e) {
            if (error) *error = QString("Meshing failed: %1").arg(e.GetMessageString());
            return nullptr;
        }
        if (mesh->faces.empty() && mesh->edges.empty()) {
            if (error) *error = "Nothing could be meshed.";
            return nullptr;
        }
        return mesh;
    }
    auto mesh = std::make_shared<Mesh>();
    try {
        double deflection = 0, angleDeg = 0;
        meshexport::levelValues(geometry, settings.level, deflection, angleDeg);
        // A copy: the object's own display tessellation is left as it is.
        const TopoDS_Shape copy = BRepBuilderAPI_Copy(geometry, true, false).Shape();
        BRepTools::Clean(copy);
        BRepMesh_IncrementalMesh(copy, deflection, false, angleDeg * M_PI / 180, true);
        TopTools_IndexedMapOfShape faces;
        TopExp::MapShapes(copy, TopAbs_FACE, faces);
        mesh->faceCount = faces.Extent();
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Face& face = TopoDS::Face(faces(i));
            TopLoc_Location location;
            Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(face, location);
            if (t.IsNull() || t->NbTriangles() == 0) {
                ++mesh->failedFaces;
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
            mesh->faces.push_back({t, location});
            mesh->nodes += t->NbNodes();
            mesh->triangles += t->NbTriangles();
        }
        // Edges outside the faces: their discretization (1D).
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
        TopExp::MapShapesAndAncestors(copy, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
        for (int i = 1; i <= edgeFaces.Extent(); ++i) {
            if (!edgeFaces(i).IsEmpty()) continue;
            const TopoDS_Edge& edge = TopoDS::Edge(edgeFaces.FindKey(i));
            if (BRep_Tool::Degenerated(edge)) continue;
            BRepAdaptor_Curve curve(edge);
            GCPnts_TangentialDeflection points(curve, angleDeg * M_PI / 180, deflection);
            std::vector<gp_Pnt> polyline;
            for (int k = 1; k <= points.NbPoints(); ++k) polyline.push_back(points.Value(k));
            if (polyline.size() < 2) continue;
            mesh->nodes += int(polyline.size());
            mesh->edges.push_back(std::move(polyline));
        }
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("Meshing failed: %1").arg(e.GetMessageString());
        return nullptr;
    }
    if (mesh->faces.empty() && mesh->edges.empty()) {
        if (error) *error = "Nothing to mesh (no face, no edge).";
        return nullptr;
    }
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
        Handle(Graphic3d_Group) nodes = prs->NewGroup();
        nodes->SetGroupPrimitivesAspect(
            new Graphic3d_AspectMarker3d(Aspect_TOM_POINT, Quantity_Color(0.1, 0.1, 0.1, Quantity_TOC_RGB), 3));
        nodes->AddPrimitiveArray(dots);
    }
}

}  // namespace meshview
