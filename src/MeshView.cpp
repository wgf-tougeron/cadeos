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

#include <QJsonValue>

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

QStringList meshers() { return {"OpenCascade"}; }

std::vector<Option> options() {
    return {{"mesher", "Mesher", Option::Kind::Choice, meshers(), 0},
            {"level", "Level of detail", Option::Kind::Stepped, {}, 0.5}};
}

std::shared_ptr<const Mesh> compute(const TopoDS_Shape& geometry, const Settings& settings, QString* error) {
    if (geometry.IsNull()) {
        if (error) *error = "Nothing to mesh.";
        return nullptr;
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
