#include <Law_Function.hxx>
#include <ElCLib.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <GeomAPI_PointsToBSpline.hxx>
#include <Law_Linear.hxx>
#include <BRepOffset_MakeOffset.hxx>
#include "Build.h"
#include <algorithm>
#include <Geom2dHatch_Hatcher.hxx>
#include <Geom2dHatch_Intersector.hxx>
#include <Geom2dAdaptor_Curve.hxx>
#include <Geom2d_Line.hxx>
#include <HatchGen_Domain.hxx>
#include <BOPAlgo_MakeConnected.hxx>
#include <TopoDS_CompSolid.hxx>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <TopTools_DataMapOfShapeShape.hxx>
#include <TopAbs.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepOffsetAPI_MakeFilling.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <Precision.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <TopoDS_Wire.hxx>
#include <map>
#include <functional>
#include <Approx_ParametrizationType.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GC_MakeCircle.hxx>
#include <gp_Circ.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepOffsetAPI_NormalProjection.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <GeomAPI_PointsToBSplineSurface.hxx>
#include <deque>
#include <ShapeAnalysis_Surface.hxx>
#include <BRepFill.hxx>
#include <array>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <Extrema_ExtPC.hxx>
#include <Geom_BezierCurve.hxx>
#include <GeomLProp_SLProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TColStd_HArray1OfReal.hxx>
#include <GeomAPI_ExtremaCurveCurve.hxx>
#include <optional>
#include <BRepLib_FindSurface.hxx>
#include <ChFi2d_ChamferAPI.hxx>
#include <ChFi2d_FilletAPI.hxx>
#include <BRepFilletAPI_MakeFillet2d.hxx>
#include <Message_ProgressIndicator.hxx>
#include <BRepAlgoAPI_BuilderAlgo.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <Geom_BezierSurface.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <NCollection_String.hxx>
#include <StdPrs_BRepTextBuilder.hxx>
#include <StdPrs_BRepFont.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepPrimAPI_MakeHalfSpace.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <TopTools_ListOfShape.hxx>
#include <BRepBuilderAPI_GTransform.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <gp_GTrsf.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <Geom_Surface.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Geom_RectangularTrimmedSurface.hxx>
#include <Geom_BoundedCurve.hxx>
#include <Geom_BoundedSurface.hxx>
#include <GeomLib.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <Geom_Curve.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <GeomProjLib.hxx>
#include <GeomAdaptor_Surface.hxx>
#include <GeomAdaptor_Curve.hxx>
#include <Adaptor3d_CurveOnSurface.hxx>
#include <GeomFill_SimpleBound.hxx>
#include <GeomFill_BoundWithSurf.hxx>
#include <GeomFill_ConstrainedFilling.hxx>
#include <GeomConvert.hxx>
#include <GeomConvert_CompCurveToBSplineCurve.hxx>
#include <BRepLProp_CLProps.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <TopTools_MapOfShape.hxx>
#include <BRepTools_ReShape.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <BRepLib.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom2d_Line.hxx>
#include <gp_Elips.hxx>
#include <GC_MakeArcOfEllipse.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GProp_GProps.hxx>
#include <BRepGProp.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepTools.hxx>
#include <Geom_Plane.hxx>
#include <ShapeFix_Face.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <ShapeFix_Shape.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <TopoDS_Solid.hxx>
#include <GeomAPI_Interpolate.hxx>
#include "Expression.h"
#include <Geom_BSplineCurve.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <ShapeFix_Solid.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopoDS_Shell.hxx>
#include <initializer_list>

namespace {

constexpr double kTolerance = 1e-6;  // gluing tolerance for wires and sewing

bool allOfTypes(const std::vector<TopoDS_Shape>& shapes,
                std::initializer_list<TopAbs_ShapeEnum> types) {
    for (const TopoDS_Shape& s : shapes) {
        bool ok = false;
        for (TopAbs_ShapeEnum t : types) ok = ok || s.ShapeType() == t;
        if (!ok) return false;
    }
    return true;
}

/// All distinct sub-shapes of the given type.
TopTools_IndexedMapOfShape collect(const std::vector<TopoDS_Shape>& shapes, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    for (const TopoDS_Shape& s : shapes) TopExp::MapShapes(s, type, map);
    return map;
}

/// Connects edges given in any order into wires.
Handle(TopTools_HSequenceOfShape) connectEdges(const TopTools_IndexedMapOfShape& edges, double tolerance = kTolerance) {
    Handle(TopTools_HSequenceOfShape) seq = new TopTools_HSequenceOfShape;
    for (int i = 1; i <= edges.Extent(); ++i) seq->Append(edges(i));
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(seq, tolerance, Standard_False, wires);
    return wires;
}

/// Sews faces into shells; returns the single shell, or a null shell.
TopoDS_Shell sewIntoShell(const TopTools_IndexedMapOfShape& faces, int* pieces) {
    *pieces = 0;
    if (faces.Extent() == 1) {
        TopoDS_Shell shell;
        BRep_Builder builder;
        builder.MakeShell(shell);
        builder.Add(shell, faces(1));
        *pieces = 1;
        return shell;
    }
    BRepBuilderAPI_Sewing sewing(kTolerance);
    for (int i = 1; i <= faces.Extent(); ++i) sewing.Add(faces(i));
    sewing.Perform(build::progress());
    const TopoDS_Shape sewn = sewing.SewedShape();
    TopoDS_Shell shell;
    for (TopExp_Explorer ex(sewn, TopAbs_SHELL); ex.More(); ex.Next()) {
        ++*pieces;
        shell = TopoDS::Shell(ex.Current());
    }
    // Faces left outside any shell also count as separate pieces.
    for (TopExp_Explorer ex(sewn, TopAbs_FACE, TopAbs_SHELL); ex.More(); ex.Next()) ++*pieces;
    return *pieces == 1 ? shell : TopoDS_Shell();
}

/// Faces sewn into shells (a lone face: a shell of one face).
std::vector<TopoDS_Shape> shellsOf(const TopTools_IndexedMapOfShape& faces, double tolerance = kTolerance) {
    TopoDS_Shape sewn = faces.Extent() == 1 ? faces(1) : TopoDS_Shape();
    if (faces.Extent() > 1) {
        BRepBuilderAPI_Sewing sewing(tolerance);
        for (int i = 1; i <= faces.Extent(); ++i) sewing.Add(faces(i));
        sewing.Perform(build::progress());
        sewn = sewing.SewedShape();
    }
    std::vector<TopoDS_Shape> shells;
    TopTools_IndexedMapOfShape inShells;
    for (TopExp_Explorer ex(sewn, TopAbs_SHELL); ex.More(); ex.Next()) {
        shells.push_back(ex.Current());
        TopExp::MapShapes(ex.Current(), TopAbs_FACE, inShells);
    }
    for (TopExp_Explorer ex(sewn, TopAbs_FACE); ex.More(); ex.Next()) {
        if (inShells.Contains(ex.Current())) continue;
        TopoDS_Shell shell;
        BRep_Builder builder;
        builder.MakeShell(shell);
        builder.Add(shell, ex.Current());
        shells.push_back(shell);
    }
    return shells;
}

/// One piece, or several in a compound.
TopoDS_Shape piecesOf(const std::vector<TopoDS_Shape>& pieces) {
    if (pieces.size() == 1) return pieces.front();
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const TopoDS_Shape& p : pieces) builder.Add(compound, p);
    return compound;
}

TopoDS_Shape fail(QString* error, const QString& message) {
    if (error) *error = message;
    return TopoDS_Shape();
}

/// Solids made connected (touching faces become one shared face, split where
/// they only partly coincide: BOPAlgo_MakeConnected), then grouped: solids
/// sharing a face are in the same group. A group of several solids is a
/// compsolid, a lone solid stays a solid.
std::vector<TopoDS_Shape> compSolidsOf(const std::vector<TopoDS_Shape>& solids, QString* error, double tolerance) {
    TopoDS_Shape glued;
    if (solids.size() == 1) {
        glued = solids.front();
    } else {
        BOPAlgo_MakeConnected connect;
        TopTools_ListOfShape arguments;
        for (const TopoDS_Shape& s : solids) arguments.Append(s);
        connect.SetArguments(arguments);
        if (tolerance > kTolerance) connect.SetFuzzyValue(tolerance);  // closer than it: touching
        connect.Perform();
        if (connect.HasErrors()) {
            fail(error, "The solids could not be made connected.");
            return {};
        }
        glued = connect.Shape();
    }
    TopTools_IndexedMapOfShape all;
    TopExp::MapShapes(glued, TopAbs_SOLID, all);
    const int n = all.Extent();
    std::vector<int> group(n + 1);
    std::function<int(int)> root = [&](int i) { return group[i] == i ? i : group[i] = root(group[i]); };
    for (int i = 1; i <= n; ++i) group[i] = i;
    TopTools_IndexedDataMapOfShapeListOfShape solidsOfFace;
    TopExp::MapShapesAndUniqueAncestors(glued, TopAbs_FACE, TopAbs_SOLID, solidsOfFace);
    for (int f = 1; f <= solidsOfFace.Extent(); ++f) {
        int first = 0;
        for (const TopoDS_Shape& s : solidsOfFace(f)) {
            const int i = all.FindIndex(s);
            if (!first) first = i;
            else group[root(i)] = root(first);
        }
    }
    std::map<int, std::vector<TopoDS_Shape>> groups;  // in the order of the solids
    for (int i = 1; i <= n; ++i) groups[root(i)].push_back(all(i));
    std::vector<TopoDS_Shape> pieces;
    BRep_Builder builder;
    for (const auto& [r, members] : groups) {
        if (members.size() == 1) {
            pieces.push_back(members.front());
            continue;
        }
        TopoDS_CompSolid compSolid;
        builder.MakeCompSolid(compSolid);
        for (const TopoDS_Shape& s : members) builder.Add(compSolid, s);
        pieces.push_back(compSolid);
    }
    return pieces;
}

std::vector<gp_Pnt> pointsOf(const std::vector<TopoDS_Shape>& vertices) {
    std::vector<gp_Pnt> points;
    for (const TopoDS_Shape& v : vertices) points.push_back(BRep_Tool::Pnt(TopoDS::Vertex(v)));
    return points;
}

/// Edges of a profile (an edge or a wire) in their order along it, oriented.
struct Profile {
    std::vector<TopoDS_Edge> edges;
    bool closed = false;
};

bool toProfile(const TopoDS_Shape& shape, Profile& profile) {
    TopoDS_Wire wire;
    if (shape.ShapeType() == TopAbs_EDGE) {
        wire = BRepBuilderAPI_MakeWire(TopoDS::Edge(shape)).Wire();
    } else if (shape.ShapeType() == TopAbs_WIRE) {
        wire = TopoDS::Wire(shape);
    } else if (shape.ShapeType() == TopAbs_FACE) {
        wire = BRepTools::OuterWire(TopoDS::Face(shape));
    } else {
        // A compound holding one wire (e.g. a wire object read from a file)
        TopExp_Explorer ex(shape, TopAbs_WIRE);
        if (!ex.More()) return false;
        wire = TopoDS::Wire(ex.Current());
        ex.Next();
        if (ex.More()) return false;
    }
    profile.edges.clear();
    for (BRepTools_WireExplorer ex(wire); ex.More(); ex.Next()) profile.edges.push_back(ex.Current());
    if (profile.edges.empty()) return false;
    TopoDS_Vertex first, last;
    TopExp::Vertices(wire, first, last);
    profile.closed = first.IsNull() || first.IsSame(last) ||
                     BRep_Tool::Pnt(first).Distance(BRep_Tool::Pnt(last)) < kTolerance;
    return true;
}

/// Sample points of oriented edges: the start of each and a point at a third of
/// it (tells the direction even for a single closed edge), then the end.
std::vector<gp_Pnt> samples(const std::vector<TopoDS_Edge>& edges) {
    std::vector<gp_Pnt> pts;
    for (const TopoDS_Edge& e : edges) {
        BRepAdaptor_Curve c(e);
        const double f = c.FirstParameter(), l = c.LastParameter();
        const bool fwd = e.Orientation() != TopAbs_REVERSED;
        pts.push_back(c.Value(fwd ? f : l));
        pts.push_back(c.Value(fwd ? f + (l - f) / 3 : l - (l - f) / 3));
    }
    const TopoDS_Edge& e = edges.back();
    BRepAdaptor_Curve c(e);
    pts.push_back(c.Value(e.Orientation() != TopAbs_REVERSED ? c.LastParameter() : c.FirstParameter()));
    return pts;
}

/// Distance between two sample lists once both are centered (so that matching
/// looks at the shapes facing each other, not at their absolute positions).
double mismatch(const std::vector<gp_Pnt>& a, const std::vector<gp_Pnt>& b) {
    gp_XYZ ca(0, 0, 0), cb(0, 0, 0);
    for (const gp_Pnt& p : a) ca += p.XYZ();
    for (const gp_Pnt& p : b) cb += p.XYZ();
    ca /= double(a.size());
    cb /= double(b.size());
    double d = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) d += ((a[i].XYZ() - ca) - (b[i].XYZ() - cb)).Modulus();
    return d;
}

/// The traversal of `profile` (start vertex, direction) that best faces `reference`.
std::vector<TopoDS_Edge> align(const Profile& profile, const std::vector<TopoDS_Edge>& reference) {
    const int n = int(profile.edges.size());
    const auto ref = samples(reference);
    std::vector<TopoDS_Edge> best;
    double bestCost = 1e300;
    const int shifts = profile.closed ? n : 1;
    for (int s = 0; s < shifts; ++s)
        for (bool forward : {true, false}) {
            std::vector<TopoDS_Edge> edges;
            for (int k = 0; k < n; ++k) {
                if (forward) {
                    edges.push_back(profile.edges[(s + k) % n]);
                } else {
                    // backwards from the vertex at index s (open: from the end)
                    const int i = profile.closed ? ((s - 1 - k) % n + n) % n : n - 1 - k;
                    edges.push_back(TopoDS::Edge(profile.edges[i].Reversed()));
                }
            }
            const double cost = mismatch(ref, samples(edges));
            if (cost < bestCost - 1e-9) {
                bestCost = cost;
                best = edges;
            }
        }
    return best;
}

TopoDS_Wire wireOf(const std::vector<TopoDS_Edge>& edges) {
    BRepBuilderAPI_MakeWire maker;
    for (const TopoDS_Edge& e : edges) maker.Add(e);
    return maker.Wire();
}

/// Aligned wires of the profiles (each aligned with the previous one).
bool alignedWires(const std::vector<TopoDS_Shape>& shapes, std::vector<TopoDS_Wire>& wires,
                  QString* error) {
    std::vector<Profile> profiles(shapes.size());
    for (size_t i = 0; i < shapes.size(); ++i)
        if (!toProfile(shapes[i], profiles[i])) {
            if (error) *error = "Each profile must be an edge or a wire.";
            return false;
        }
    for (const Profile& p : profiles) {
        if (p.edges.size() != profiles[0].edges.size()) {
            if (error)
                *error = QString("The profiles do not have the same number of edges (%1 and %2).")
                             .arg(profiles[0].edges.size())
                             .arg(p.edges.size());
            return false;
        }
        if (p.closed != profiles[0].closed) {
            if (error) *error = "The profiles must be all closed or all open.";
            return false;
        }
    }
    std::vector<TopoDS_Edge> previous = profiles[0].edges;
    wires = {wireOf(previous)};
    for (size_t i = 1; i < profiles.size(); ++i) {
        previous = align(profiles[i], previous);
        wires.push_back(wireOf(previous));
    }
    return true;
}

}  // namespace

namespace build {

bool pointOnEdge(const TopoDS_Shape& edge, double t, gp_Pnt& point) {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) return false;
    try {
        BRepAdaptor_Curve curve(TopoDS::Edge(edge));
        const double length = GCPnts_AbscissaPoint::Length(curve);
        const double param = length > 0
                                 ? GCPnts_AbscissaPoint(curve, t * length, curve.FirstParameter()).Parameter()
                                 : curve.FirstParameter();
        point = curve.Value(param);
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool pointOnEdges(const std::vector<TopoDS_Shape>& inputs, double t, gp_Pnt& point, QString* error) {
    std::vector<TopoDS_Edge> edges;
    for (const TopoDS_Shape& s : inputs) {
        if (s.ShapeType() == TopAbs_EDGE) edges.push_back(TopoDS::Edge(s));
        else if (s.ShapeType() == TopAbs_WIRE)
            for (BRepTools_WireExplorer ex(TopoDS::Wire(s)); ex.More(); ex.Next()) edges.push_back(ex.Current());
    }
    if (edges.empty()) {
        if (error) *error = "Select edges.";
        return false;
    }
    if (edges.size() == 1) return pointOnEdge(edges[0], t, point);
    try {
        // Each edge run from the end of the one before (the first: towards the second).
        struct Run {
            BRepAdaptor_Curve curve;
            bool reversed;
            double length;
        };
        std::vector<Run> runs;
        auto ends = [](const TopoDS_Edge& e) {
            BRepAdaptor_Curve c(e);
            return std::make_pair(c.Value(c.FirstParameter()), c.Value(c.LastParameter()));
        };
        auto near = [](const gp_Pnt& a, const gp_Pnt& b, const TopoDS_Edge& e1, const TopoDS_Edge& e2) {
            const double tol = std::max({kTolerance, BRep_Tool::MaxTolerance(e1, TopAbs_VERTEX),
                                         BRep_Tool::MaxTolerance(e2, TopAbs_VERTEX)});
            return a.Distance(b) <= 2 * tol;
        };
        gp_Pnt at;  // the end reached so far
        for (size_t i = 0; i < edges.size(); ++i) {
            const auto [a, b] = ends(edges[i]);
            bool reversed = false;
            if (i == 0) {
                const auto [c, d] = ends(edges[1]);
                if (near(a, c, edges[0], edges[1]) || near(a, d, edges[0], edges[1])) reversed = true;
                else if (!near(b, c, edges[0], edges[1]) && !near(b, d, edges[0], edges[1])) {
                    if (error) *error = "Edges 1 and 2 are not connected.";
                    return false;
                }
            } else if (near(at, a, edges[i - 1], edges[i])) {
                reversed = false;
            } else if (near(at, b, edges[i - 1], edges[i])) {
                reversed = true;
            } else {
                if (error) *error = QString("Edge %1 is not connected to edge %2.").arg(i + 1).arg(i);
                return false;
            }
            at = reversed ? a : b;
            BRepAdaptor_Curve curve(edges[i]);
            runs.push_back({curve, reversed, GCPnts_AbscissaPoint::Length(curve)});
        }
        double total = 0;
        for (const Run& r : runs) total += r.length;
        double rest = std::clamp(t, 0.0, 1.0) * total;
        for (size_t i = 0; i < runs.size(); ++i) {
            const Run& r = runs[i];
            if (rest > r.length && i + 1 < runs.size()) {
                rest -= r.length;
                continue;
            }
            const double along = std::min(rest, r.length);
            const double param =
                r.length <= 0 ? r.curve.FirstParameter()
                : r.reversed  ? GCPnts_AbscissaPoint(r.curve, -along, r.curve.LastParameter()).Parameter()
                              : GCPnts_AbscissaPoint(r.curve, along, r.curve.FirstParameter()).Parameter();
            point = r.curve.Value(param);
            return true;
        }
        return false;
    } catch (const Standard_Failure&) {
        if (error) *error = "No point there.";
        return false;
    }
}

bool pointOnFace(const TopoDS_Shape& face, double u, double v, gp_Pnt& point) {
    if (face.IsNull() || face.ShapeType() != TopAbs_FACE) return false;
    try {
        const TopoDS_Face& f = TopoDS::Face(face);
        double u0, u1, v0, v1;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        point = BRepAdaptor_Surface(f).Value(u0 + u * (u1 - u0), v0 + v * (v1 - v0));
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

gp_Pnt centerOf(const std::vector<TopoDS_Shape>& shapes) {
    TopoDS_Compound all;
    BRep_Builder builder;
    builder.MakeCompound(all);
    for (const TopoDS_Shape& s : shapes)
        if (!s.IsNull()) builder.Add(all, s);
    try {
        GProp_GProps props;
        if (TopExp_Explorer(all, TopAbs_SOLID).More()) BRepGProp::VolumeProperties(all, props);
        else if (TopExp_Explorer(all, TopAbs_FACE).More()) BRepGProp::SurfaceProperties(all, props);
        else if (TopExp_Explorer(all, TopAbs_EDGE).More()) BRepGProp::LinearProperties(all, props);
        if (props.Mass() > 0) return props.CentreOfMass();
    } catch (const Standard_Failure&) {
    }
    TopTools_IndexedMapOfShape vertices;
    TopExp::MapShapes(all, TopAbs_VERTEX, vertices);
    gp_XYZ sum(0, 0, 0);
    for (int i = 1; i <= vertices.Extent(); ++i) sum += BRep_Tool::Pnt(TopoDS::Vertex(vertices(i))).XYZ();
    return vertices.IsEmpty() ? gp::Origin() : gp_Pnt(sum / vertices.Extent());
}

bool faceParameters(const TopoDS_Shape& face, const gp_Pnt& point, double& u, double& v, QString* error) {
    if (face.IsNull() || face.ShapeType() != TopAbs_FACE) {
        fail(error, "Select a face.");
        return false;
    }
    try {
        const TopoDS_Face& f = TopoDS::Face(face);
        BRepExtrema_DistShapeShape closest(BRepBuilderAPI_MakeVertex(point).Vertex(), f);
        if (!closest.IsDone() || closest.NbSolution() == 0) {
            fail(error, "The point cannot be projected on the face.");
            return false;
        }
        // The closest point of the face, then its parameters on the surface.
        GeomAPI_ProjectPointOnSurf onSurface(closest.PointOnShape2(1), BRep_Tool::Surface(f));
        if (onSurface.NbPoints() == 0) {
            fail(error, "The point cannot be projected on the face.");
            return false;
        }
        double pu, pv, u0, u1, v0, v1;
        onSurface.LowerDistanceParameters(pu, pv);
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        u = u1 > u0 ? (pu - u0) / (u1 - u0) : 0;
        v = v1 > v0 ? (pv - v0) / (v1 - v0) : 0;
        return true;
    } catch (const Standard_Failure& e) {
        fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
        return false;
    }
}

TopoDS_Shape isoLine(const TopoDS_Shape& face, bool alongU, double t, bool trim, QString* error) {
    if (face.IsNull() || face.ShapeType() != TopAbs_FACE) return fail(error, "Select a face.");
    try {
        const TopoDS_Face& f = TopoDS::Face(face);
        double u0, u1, v0, v1;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(f);  // located
        if (surface.IsNull()) return fail(error, "This face has no surface.");
        // Along U: V is constant, the curve runs over [u0, u1].
        const Handle(Geom_Curve) curve =
            alongU ? surface->VIso(v0 + t * (v1 - v0)) : surface->UIso(u0 + t * (u1 - u0));
        // The face's bounds may go a little beyond the surface's own (imported
        // faces: a boundary a hair outside, e.g. V = -6.5e-7 for a surface
        // defined from 0): an edge cannot start outside its curve, so every
        // parameter is kept inside the curve's range.
        const double cFirst = curve->FirstParameter(), cLast = curve->LastParameter();
        auto inRange = [&](double x) { return std::clamp(x, cFirst, cLast); };
        const double first = inRange(alongU ? u0 : v0), last = inRange(alongU ? u1 : v1);
        if (!trim) {
            BRepBuilderAPI_MakeEdge maker(curve, first, last);
            if (!maker.IsDone()) return fail(error, "The iso-line cannot be built.");
            return maker.Shape();
        }
        // Trimmed by the face's boundary: the iso-line as a 2D line in the UV
        // plane, cut by the edges' curves on the surface (2D hatching, like
        // OpenCascade's own isolines of a face).
        const TopoDS_Face forward = TopoDS::Face(f.Oriented(TopAbs_FORWARD));
        Geom2dHatch_Hatcher hatcher(Geom2dHatch_Intersector(1e-10, 1e-10), 1e-8, 1e-7, true, false);
        for (TopExp_Explorer ex(forward, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge& e = TopoDS::Edge(ex.Current());
            double a, b;
            const Handle(Geom2d_Curve) c2d = BRep_Tool::CurveOnSurface(e, forward, a, b);
            if (c2d.IsNull() || std::abs(b - a) < 1e-12) continue;
            hatcher.AddElement(Geom2dAdaptor_Curve(c2d, a, b), e.Orientation());
        }
        // Along U: V constant, the line goes in +U and its parameter is U.
        // On the boundary (t = 0 or 1) the line would run along an edge and the
        // cut would be ambiguous: it is cut a hair inside, the edge itself stays
        // on the boundary (the curve built from `curve`).
        const double tCut = std::clamp(t, 1e-3, 1 - 1e-3);
        const double fixed = alongU ? v0 + tCut * (v1 - v0) : u0 + tCut * (u1 - u0);
        const Handle(Geom2d_Line) line = alongU ? new Geom2d_Line(gp_Pnt2d(0, fixed), gp_Dir2d(1, 0))
                                                : new Geom2d_Line(gp_Pnt2d(fixed, 0), gp_Dir2d(0, 1));
        const int index = hatcher.AddHatching(Geom2dAdaptor_Curve(line));
        hatcher.Trim(index);
        hatcher.ComputeDomains(index);
        if (!hatcher.IsDone(index)) return fail(error, "The iso-line cannot be trimmed by the face.");
        // Domains in order; pieces separated by a tiny gap (a wavy boundary
        // along the line) are one piece.
        std::vector<std::pair<double, double>> spans;
        const double gap = 1e-4 * std::abs(last - first);
        for (int d = 1; d <= hatcher.NbDomains(index); ++d) {
            const HatchGen_Domain& domain = hatcher.Domain(index, d);
            const double a = inRange(domain.HasFirstPoint() ? domain.FirstPoint().Parameter() : first);
            const double b = inRange(domain.HasSecondPoint() ? domain.SecondPoint().Parameter() : last);
            if (b - a < 1e-9) continue;
            spans.emplace_back(a, b);
        }
        std::sort(spans.begin(), spans.end());
        std::vector<std::pair<double, double>> merged;
        for (const auto& s : spans) {
            if (!merged.empty() && s.first - merged.back().second <= gap)
                merged.back().second = std::max(merged.back().second, s.second);
            else
                merged.push_back(s);
        }
        std::vector<TopoDS_Shape> pieces;
        for (const auto& [a, b] : merged) {
            if (b - a <= gap) continue;  // a sliver
            BRepBuilderAPI_MakeEdge maker(curve, a, b);
            if (maker.IsDone()) pieces.push_back(maker.Shape());
        }
        if (pieces.empty()) return fail(error, "The iso-line does not cross the face there.");
        return piecesOf(pieces);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape extrusion(const TopoDS_Shape& shape, const gp_Vec& vector, QString* error,
                       bool bothSides) {
    if (vector.Magnitude() < kTolerance) return fail(error, "The extrusion vector is null.");
    try {
        TopoDS_Shape base = shape;
        gp_Vec along = vector;
        if (bothSides) {  // from the base moved back by the vector, twice as long
            gp_Trsf back;
            back.SetTranslation(vector.Reversed());
            base = BRepBuilderAPI_Transform(shape, back, Standard_True).Shape();
            along = vector * 2;
        }
        BRepPrimAPI_MakePrism prism(base, along, Standard_True);  // copies the base
        prism.Build(progress());
        if (!prism.IsDone()) return fail(error, "This shape cannot be extruded.");
        return prism.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

namespace {
/// A copy of `shape` moved by `move` and scaled about `center` + `move` by the
/// factors (per global axis).
TopoDS_Shape movedScaled(const TopoDS_Shape& shape, const gp_Vec& move, const gp_Pnt& center, const gp_XYZ& f) {
    const gp_Pnt c = center.Translated(move);
    if (std::abs(f.X() - f.Y()) < 1e-12 && std::abs(f.Y() - f.Z()) < 1e-12) {  // uniform: exact
        gp_Trsf t, s;
        t.SetTranslation(move);
        s.SetScale(c, f.X());
        return BRepBuilderAPI_Transform(shape, s * t, Standard_True).Shape();
    }
    gp_GTrsf g;  // x' = c + F (x + move - c)
    gp_Mat m(f.X(), 0, 0, 0, f.Y(), 0, 0, 0, f.Z());
    g.SetVectorialPart(m);
    const gp_XYZ shift = c.XYZ() + m * (move.XYZ() - c.XYZ());
    g.SetTranslationPart(shift);
    return BRepBuilderAPI_GTransform(shape, g, Standard_True).Shape();
}

/// Ruled loft between two wires (open or closed); solid when closed and `solid`.
TopoDS_Shape loft(const TopoDS_Wire& a, const TopoDS_Wire& b, bool solid) {
    BRepOffsetAPI_ThruSections sections(solid, Standard_True);  // ruled
    sections.CheckCompatibility(Standard_False);  // same topology: keep the correspondence
    sections.AddWire(a);
    sections.AddWire(b);
    sections.Build(progress());
    return sections.IsDone() ? sections.Shape() : TopoDS_Shape();
}

TopoDS_Wire wireOf(const TopoDS_Shape& s) {
    if (s.ShapeType() == TopAbs_WIRE) return TopoDS::Wire(s);
    BRepBuilderAPI_MakeWire w;
    for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) w.Add(TopoDS::Edge(ex.Current()));
    return w.IsDone() ? w.Wire() : TopoDS_Wire();
}
}  // namespace

TopoDS_Shape scaledExtrusion(const TopoDS_Shape& shape, const gp_Vec& vector, const gp_XYZ& rates,
                             QString* error, bool bothSides, double turnDeg) {
    const double length = vector.Magnitude();
    if (length < kTolerance) return fail(error, "The extrusion vector is null.");
    // Factors at the start and at the end of the extrusion.
    const gp_XYZ one(1, 1, 1);
    const gp_XYZ end = one + rates * length, start = bothSides ? one - rates * length : one;
    if (end.X() <= 0 || end.Y() <= 0 || end.Z() <= 0 || start.X() <= 0 || start.Y() <= 0 || start.Z() <= 0)
        return fail(error, "The scaling rate makes a section vanish (factor 0 or less): use a smaller rate or length.");
    try {
        const gp_Pnt center = centerOf({shape});
        const gp_Vec back = bothSides ? vector.Reversed() : gp_Vec(0, 0, 0);
        const double turn = turnDeg * M_PI / 180;
        auto turned = [&](const TopoDS_Shape& profile, double angle) {
            if (std::abs(angle) < 1e-15) return profile;
            gp_Trsf r;
            r.SetRotation(gp_Ax1(center, gp_Dir(vector)), angle);
            return BRepBuilderAPI_Transform(profile, r, Standard_True).Shape();
        };
        auto sections = [&](const TopoDS_Shape& profile, TopoDS_Shape& a, TopoDS_Shape& b) {
            a = movedScaled(turned(profile, bothSides ? -turn : 0), back, center, start);
            b = movedScaled(turned(profile, turn), vector, center, end);
        };
        std::vector<TopoDS_Shape> pieces;
        if (shape.ShapeType() == TopAbs_FACE || TopExp_Explorer(shape, TopAbs_FACE).More()) {
            if (TopExp_Explorer(shape, TopAbs_SOLID).More() || TopExp_Explorer(shape, TopAbs_SHELL).More())
                return fail(error, "Scaled extrusion: edges, wires and faces only.");
            for (TopExp_Explorer fx(shape, TopAbs_FACE); fx.More(); fx.Next()) {
                const TopoDS_Face face = TopoDS::Face(fx.Current());
                const TopoDS_Wire outer = BRepTools::OuterWire(face);
                TopoDS_Shape a, b;
                sections(outer, a, b);
                TopoDS_Shape solid = loft(TopoDS::Wire(a), TopoDS::Wire(b), true);
                if (solid.IsNull()) return fail(error, "The scaled extrusion failed.");
                for (TopExp_Explorer wx(face, TopAbs_WIRE); wx.More(); wx.Next()) {  // holes
                    if (wx.Current().IsSame(outer)) continue;
                    sections(wx.Current(), a, b);
                    const TopoDS_Shape hole = loft(TopoDS::Wire(a), TopoDS::Wire(b), true);
                    if (hole.IsNull()) return fail(error, "The scaled extrusion of a hole failed.");
                    solid = BRepAlgoAPI_Cut(solid, hole).Shape();
                }
                pieces.push_back(solid);
            }
        } else {
            const TopoDS_Wire wire = wireOf(shape);
            if (wire.IsNull()) return fail(error, "Scaled extrusion: edges, wires and faces only.");
            TopoDS_Shape a, b;
            sections(wire, a, b);
            const TopoDS_Shape surface = loft(TopoDS::Wire(a), TopoDS::Wire(b), false);
            if (surface.IsNull()) return fail(error, "The scaled extrusion failed.");
            pieces.push_back(surface);
        }
        return piecesOf(pieces);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape mergeEdges(const std::vector<TopoDS_Shape>& shapes, QString* error) {
    try {
        TopTools_IndexedMapOfShape edges;
        for (const TopoDS_Shape& s : shapes)
            for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next())
                if (!BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) edges.Add(e.Current());
        if (edges.Extent() < 2) return fail(error, "Give two edges or more, joined end to end.");
        // In chain order: a wire (the edges connected, ends within their tolerances).
        Handle(TopTools_HSequenceOfShape) in = new TopTools_HSequenceOfShape, wires;
        for (int i = 1; i <= edges.Extent(); ++i) in->Append(edges(i));
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(in, 1e-6, Standard_False, wires);
        if (wires.IsNull() || wires->Length() != 1) return fail(error, "The edges are not one chain joined end to end.");
        const TopoDS_Wire wire = TopoDS::Wire(wires->Value(1));
        GeomConvert_CompCurveToBSplineCurve joined;
        int count = 0;
        for (BRepTools_WireExplorer w(wire); w.More(); w.Next()) {
            const TopoDS_Edge& e = w.Current();
            double f, l;
            const Handle(Geom_Curve) c = BRep_Tool::Curve(e, f, l);
            if (c.IsNull()) return fail(error, "An edge has no 3D curve.");
            Handle(Geom_TrimmedCurve) piece = new Geom_TrimmedCurve(c, f, l);
            if (e.Orientation() == TopAbs_REVERSED) piece->Reverse();
            if (!joined.Add(GeomConvert::CurveToBSplineCurve(piece), 1e-6 + BRep_Tool::Tolerance(w.CurrentVertex()), Standard_True))
                return fail(error, "The edges do not join end to end.");
            ++count;
        }
        if (count != edges.Extent()) return fail(error, "The edges are not one chain (a branch?).");
        BRepBuilderAPI_MakeEdge edge(joined.BSplineCurve());
        if (!edge.IsDone()) return fail(error, "The merged edge cannot be made.");
        return edge.Edge();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

namespace {
/// The direction a shape gives at a point: an edge's tangent where it passes nearest (its sign: nearer `hint`), a
/// face's tangent plane there (`hint` brought into it). Null: none.
std::optional<gp_Dir> tangentAt(const TopoDS_Shape& shape, const gp_Pnt& p, const gp_Vec& hint, bool normal = false) {
    if (shape.IsNull() || hint.Magnitude() < 1e-15) return std::nullopt;
    try {
        if (shape.ShapeType() == TopAbs_EDGE) {
            BRepAdaptor_Curve c(TopoDS::Edge(shape));
            Extrema_ExtPC ext(p, c);
            if (!ext.IsDone() || ext.NbExt() == 0) return std::nullopt;
            int best = 1;
            for (int k = 2; k <= ext.NbExt(); ++k)
                if (ext.SquareDistance(k) < ext.SquareDistance(best)) best = k;
            gp_Pnt at;
            gp_Vec t;
            c.D1(ext.Point(best).Parameter(), at, t);
            if (t.Magnitude() < 1e-15) return std::nullopt;
            if (t.Dot(hint) < 0) t.Reverse();
            return gp_Dir(t);
        }
        if (shape.ShapeType() == TopAbs_FACE) {
            const Handle(Geom_Surface) surface = BRep_Tool::Surface(TopoDS::Face(shape));
            GeomAPI_ProjectPointOnSurf onIt(p, surface);
            if (onIt.NbPoints() == 0) return std::nullopt;
            double u = 0, v = 0;
            onIt.LowerDistanceParameters(u, v);
            GeomLProp_SLProps props(surface, u, v, 1, 1e-9);
            if (!props.IsNormalDefined()) return std::nullopt;
            const gp_Vec n(props.Normal());
            if (normal) return gp_Dir(n.Dot(hint) < 0 ? -n : n);  // (the side the path goes)
            gp_Vec t = hint - n * hint.Dot(n);
            if (t.Magnitude() < 1e-12 * hint.Magnitude()) return std::nullopt;  // (along the normal: no way in the plane)
            return gp_Dir(t);
        }
    } catch (const Standard_Failure&) {
    }
    return std::nullopt;
}
}  // namespace

TopoDS_Shape path3d(const std::vector<PathNode>& nodes, bool closed, std::vector<std::pair<gp_Pnt, gp_Pnt>>* handles,
                    QString* error) {
    const int n = int(nodes.size());
    if (n < 2) return fail(error, "Click two nodes or more.");
    if (closed && n < 3) return fail(error, "A closed path needs three nodes or more.");
    for (int i = 0; i + 1 < n; ++i)
        if (nodes[size_t(i)].point.Distance(nodes[size_t(i + 1)].point) < 1e-12)
            return fail(error, QString("Nodes %1 and %2 are at the same place.").arg(i + 1).arg(i + 2));
    try {
        auto P = [&](int i) { return nodes[size_t((i % n + n) % n)].point; };
        auto exists = [&](int i) { return closed || (i >= 0 && i < n); };
        std::vector<std::pair<gp_Pnt, gp_Pnt>> h(static_cast<size_t>(n));  // in, out points
        for (int i = 0; i < n; ++i) {
            const PathNode& node = nodes[size_t(i)];
            const gp_Pnt p = node.point;
            const bool hasPrev = exists(i - 1), hasNext = exists(i + 1);
            const double toPrev = hasPrev ? p.Distance(P(i - 1)) / 3 : 0, toNext = hasNext ? p.Distance(P(i + 1)) / 3 : 0;
            // Its direction: through the node from its neighbours (an end: towards its neighbour).
            gp_Vec d = hasPrev && hasNext ? gp_Vec(P(i - 1), P(i + 1)) : hasNext ? gp_Vec(p, P(i + 1)) : gp_Vec(P(i - 1), p);
            if ((node.custom && node.handle.Magnitude() > 1e-15) || (node.customIn && node.inHandle.Magnitude() > 1e-15)) {
                // Dragged handles (like a sketch's): the direction from the one dragged last, kept along a tangency.
                gp_Vec out = node.custom ? (hasNext ? node.handle : gp_Vec(0, 0, 0)) : gp_Vec(0, 0, 0);
                gp_Vec in = node.customIn ? node.inHandle : (!hasNext && node.custom ? node.handle : gp_Vec(0, 0, 0));
                gp_Vec dir = out.Magnitude() > 1e-15 ? out.Normalized() : -in.Normalized();
                if (!node.tangent.IsNull()) {
                    if (const auto t = tangentAt(node.tangent, p, dir, node.normal)) {
                        gp_Vec along(*t);
                        if (along.Dot(dir) < 0) along.Reverse();
                        dir = along;
                    }
                }
                const double outLength = out.Magnitude() > 1e-15 ? std::abs(out.Dot(dir)) : toNext * node.out;
                const double inLength = in.Magnitude() > 1e-15 ? std::abs(in.Dot(dir)) : toPrev * node.in;
                out = hasNext ? dir * outLength : gp_Vec(0, 0, 0);
                in = hasPrev ? -dir * inLength : gp_Vec(0, 0, 0);
                if (node.type == PathNode::Type::Symmetric) {  // the one dragged gives both
                    const double l = node.customIn && !node.custom ? inLength : outLength;
                    if (hasNext) out = dir * l;
                    if (hasPrev) in = -dir * l;
                }
                h[size_t(i)] = {p.Translated(in), p.Translated(out)};
                continue;
            }
            if (const auto t = tangentAt(node.tangent, p, d, node.normal)) d = gp_Vec(*t);
            else if (!node.tangent.IsNull())
                return fail(error, QString("Node %1: no tangent direction there (along the face's normal?).").arg(i + 1));
            if (d.Magnitude() < 1e-15) return fail(error, QString("Node %1: no direction.").arg(i + 1));
            d.Normalize();
            gp_Vec in = -d * toPrev * node.in, out = d * toNext * node.out;
            if (node.type == PathNode::Type::Symmetric) {
                const double l = (toPrev * node.in + toNext * node.out) / ((hasPrev ? 1 : 0) + (hasNext ? 1 : 0));
                in = -d * (hasPrev ? l : 0);
                out = d * (hasNext ? l : 0);
            } else if (node.type == PathNode::Type::Corner && node.tangent.IsNull()) {
                // A corner without tangency: each handle towards its own neighbour (straight there).
                if (hasPrev) in = gp_Vec(p, P(i - 1)) / 3 * node.in;
                if (hasNext) out = gp_Vec(p, P(i + 1)) / 3 * node.out;
            }
            h[size_t(i)] = {p.Translated(in), p.Translated(out)};
        }
        GeomConvert_CompCurveToBSplineCurve joined;
        const int pieces = closed ? n : n - 1;
        for (int i = 0; i < pieces; ++i) {
            TColgp_Array1OfPnt poles(1, 4);
            poles(1) = P(i);
            poles(2) = h[size_t(i)].second;
            poles(3) = h[size_t((i + 1) % n)].first;
            poles(4) = P(i + 1);
            Handle(Geom_BSplineCurve) piece = GeomConvert::CurveToBSplineCurve(new Geom_BezierCurve(poles));
            if (!joined.Add(piece, 1e-9)) return fail(error, "The pieces of the path do not join.");
        }
        BRepBuilderAPI_MakeEdge edge(joined.BSplineCurve());
        if (!edge.IsDone()) return fail(error, "The path cannot be made.");
        if (handles) *handles = h;
        return edge.Edge();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

TopoDS_Shape curvatureCombs(const TopoDS_Shape& shape, int teeth, double scale, double* largest) {
    BRep_Builder builder;
    TopoDS_Compound combs;
    builder.MakeCompound(combs);
    double kMax = 0;
    teeth = std::clamp(teeth, 2, 2000);
    struct Tooth {
        gp_Pnt at;
        gp_Vec out;  // unit, away from the center of curvature
        double k;
    };
    std::vector<std::vector<Tooth>> all;
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge& e = TopoDS::Edge(edges(i));
        if (BRep_Tool::Degenerated(e)) continue;
        try {
            BRepAdaptor_Curve c(e);
            std::vector<Tooth> row;
            for (int k = 0; k <= teeth; ++k) {
                const double u = c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / teeth;
                BRepLProp_CLProps props(c, u, 2, 1e-9);
                const double curvature = props.Curvature();
                gp_Dir normal;
                gp_Vec out(0, 0, 0);
                if (curvature > 1e-12) {
                    props.Normal(normal);  // (towards the center)
                    out = -gp_Vec(normal);
                }
                row.push_back({props.Value(), out, curvature});
                kMax = std::max(kMax, curvature);
            }
            all.push_back(row);
        } catch (const Standard_Failure&) {
        }
    }
    if (largest) *largest = kMax;
    if (kMax <= 1e-12) return combs;  // straight everywhere: no comb
    for (const auto& row : all) {
        std::vector<gp_Pnt> tips;
        for (const Tooth& t : row) {
            const gp_Pnt tip = t.at.Translated(t.out * t.k * scale);
            tips.push_back(tip);
            if (t.at.Distance(tip) > 1e-12) builder.Add(combs, BRepBuilderAPI_MakeEdge(t.at, tip).Edge());
        }
        for (size_t k = 1; k < tips.size(); ++k)
            if (tips[k - 1].Distance(tips[k]) > 1e-12) builder.Add(combs, BRepBuilderAPI_MakeEdge(tips[k - 1], tips[k]).Edge());
    }
    return combs;
}

TopoDS_Shape faceNormals(const TopoDS_Shape& shape, int count, double length) {
    BRep_Builder builder;
    TopoDS_Compound normals;
    builder.MakeCompound(normals);
    count = std::clamp(count, 1, 200);
    for (TopExp_Explorer f(shape, TopAbs_FACE); f.More(); f.Next()) {
        const TopoDS_Face& face = TopoDS::Face(f.Current());
        try {
            double u0, u1, v0, v1;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            BRepAdaptor_Surface surface(face);
            BRepTopAdaptor_FClass2d inside(face, 1e-7);
            for (int a = 0; a < count; ++a)
                for (int b = 0; b < count; ++b) {
                    const double u = u0 + (u1 - u0) * (a + 0.5) / count, v = v0 + (v1 - v0) * (b + 0.5) / count;
                    if (inside.Perform(gp_Pnt2d(u, v)) != TopAbs_IN) continue;
                    BRepLProp_SLProps props(surface, u, v, 1, 1e-9);
                    if (!props.IsNormalDefined()) continue;
                    gp_Vec n(props.Normal());
                    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
                    const gp_Pnt p = props.Value();
                    builder.Add(normals, BRepBuilderAPI_MakeEdge(p, p.Translated(n * length)).Edge());
                }
        } catch (const Standard_Failure&) {
        }
    }
    return normals;
}

CurvatureMap curvatureMap(const TopoDS_Shape& shape, int measure, double deflection) {
    CurvatureMap map;
    const TopoDS_Shape copy = BRepBuilderAPI_Copy(shape).Shape();
    BRepMesh_IncrementalMesh(copy, deflection, Standard_False, 0.3, Standard_True);
    bool first = true;
    for (TopExp_Explorer f(copy, TopAbs_FACE); f.More(); f.Next()) {
        const TopoDS_Face& face = TopoDS::Face(f.Current());
        TopLoc_Location location;
        const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(face, location);
        if (t.IsNull() || !t->HasUVNodes()) continue;
        BRepAdaptor_Surface surface(face);
        const int offset = int(map.nodes.size());
        for (int i = 1; i <= t->NbNodes(); ++i) {
            map.nodes.push_back(t->Node(i).Transformed(location.Transformation()));
            const gp_Pnt2d uv = t->UVNode(i);
            double value = 0;
            gp_Dir normal = gp::DZ();
            try {
                BRepLProp_SLProps props(surface, uv.X(), uv.Y(), 2, 1e-9);
                if (props.IsNormalDefined()) normal = face.Orientation() == TopAbs_REVERSED ? props.Normal().Reversed() : props.Normal();
                if (props.IsCurvatureDefined()) {
                    const double k1 = props.MaxCurvature(), k2 = props.MinCurvature();
                    const double kAbs = std::max(std::abs(k1), std::abs(k2));
                    value = measure == 0   ? props.MeanCurvature() * (face.Orientation() == TopAbs_REVERSED ? -1 : 1)
                            : measure == 1 ? props.GaussianCurvature()
                            : measure == 2 ? kAbs
                                           : (kAbs > 1e-12 ? 1 / kAbs : 0);
                }
            } catch (const Standard_Failure&) {
            }
            map.values.push_back(value);
            map.normals.push_back(normal);
            if (first || value < map.low) map.low = value;
            if (first || value > map.high) map.high = value;
            first = false;
        }
        const bool reversed = face.Orientation() == TopAbs_REVERSED;
        for (int i = 1; i <= t->NbTriangles(); ++i) {
            int a, b, c;
            t->Triangle(i).Get(a, b, c);
            if (reversed) std::swap(b, c);
            map.triangles.push_back({offset + a - 1, offset + b - 1, offset + c - 1});
        }
    }
    return map;
}

namespace {
bool face1Reversed(const TopoDS_Face& f) { return f.Orientation() == TopAbs_REVERSED; }
}  // namespace

std::vector<EdgeContinuity> continuity(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& given, int samples) {
    std::vector<EdgeContinuity> result;
    samples = std::clamp(samples, 2, 1000);
    TopTools_IndexedDataMapOfShapeListOfShape facesOf;
    TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_EDGE, TopAbs_FACE, facesOf);
    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(shape, TopAbs_EDGE, edgeMap);
    std::vector<int> wanted;
    if (given.empty()) {
        for (int i = 1; i <= facesOf.Extent(); ++i) wanted.push_back(edgeMap.FindIndex(facesOf.FindKey(i)));
    } else {
        for (const TopoDS_Shape& g : given)
            for (TopExp_Explorer e(g, TopAbs_EDGE); e.More(); e.Next())
                if (const int i = edgeMap.FindIndex(e.Current()); i > 0) wanted.push_back(i);
    }
    // A face's normal and its normal curvature along a direction, at a point of an edge (from its curve on the face).
    auto at = [](const TopoDS_Edge& edge, const TopoDS_Face& face, double t, gp_Pnt& p, gp_Vec& n, BRepLProp_SLProps*& keep,
                 BRepAdaptor_Surface& surface) {
        double f = 0, l = 0;
        const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(edge, face, f, l);
        if (pc.IsNull()) return false;
        const gp_Pnt2d uv = pc->Value(f + (l - f) * t);
        keep = new BRepLProp_SLProps(surface, uv.X(), uv.Y(), 2, 1e-9);
        if (!keep->IsNormalDefined()) return false;
        p = keep->Value();
        n = gp_Vec(keep->Normal());
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        return true;
    };
    auto normalCurvature = [](BRepLProp_SLProps& props, const gp_Dir& d) {
        if (!props.IsCurvatureDefined()) return 0.0;
        if (props.IsUmbilic()) return props.MeanCurvature();
        gp_Dir dmax, dmin;
        props.CurvatureDirections(dmax, dmin);
        const double c = gp_Vec(d).Dot(gp_Vec(dmax)), s2 = gp_Vec(d).Dot(gp_Vec(dmin));
        return props.MaxCurvature() * c * c + props.MinCurvature() * s2 * s2;
    };
    for (int index : wanted) {
        if (index <= 0) continue;
        const TopoDS_Edge& edge = TopoDS::Edge(edgeMap(index));
        if (BRep_Tool::Degenerated(edge)) continue;
        const int k = facesOf.FindIndex(edge);
        if (k == 0 || facesOf(k).Extent() != 2) continue;  // (a free edge: no neighbour)
        const TopoDS_Face f1 = TopoDS::Face(facesOf(k).First()), f2 = TopoDS::Face(facesOf(k).Last());
        if (f1.IsSame(f2)) continue;  // (a seam: the same face on both sides)
        EdgeContinuity ec;
        ec.edge = index;
        try {
            BRepAdaptor_Surface s1(f1), s2(f2);
            BRepAdaptor_Curve curve(edge);
            for (int i = 0; i <= samples; ++i) {
                const double t = double(i) / samples;
                gp_Pnt p1, p2;
                gp_Vec n1, n2;
                BRepLProp_SLProps *a = nullptr, *b = nullptr;
                const bool ok = at(edge, f1, t, p1, n1, a, s1) && at(edge, f2, t, p2, n2, b, s2);
                if (ok) {
                    ContinuitySample sample;
                    sample.at = p1;
                    sample.gap = p1.Distance(p2);
                    // Normals turned the other way (faces not oriented alike): the same tangent plane, the second
                    // face's curvature counted the other way.
                    const bool opposite = n1.Dot(n2) < 0;
                    double angle = n1.Angle(opposite ? -n2 : n2);
                    sample.angle = angle * 180 / M_PI;
                    // Across the edge, in the first face's tangent plane; the second face's curvature in the same sense.
                    gp_Pnt q;
                    gp_Vec tangent;
                    curve.D1(curve.FirstParameter() + (curve.LastParameter() - curve.FirstParameter()) * t, q, tangent);
                    const gp_Vec across = n1.Crossed(tangent);
                    if (across.Magnitude() > 1e-12) {
                        const gp_Dir d(across);
                        double k1 = normalCurvature(*a, d), k2 = normalCurvature(*b, d);
                        if (face1Reversed(f1)) k1 = -k1;
                        if (face1Reversed(f2)) k2 = -k2;
                        if (opposite) k2 = -k2;
                        const double big = std::max(std::abs(k1), std::abs(k2));
                        sample.curvatureJump = big > 1e-9 ? std::abs(k1 - k2) / big : 0;
                    }
                    ec.gap = std::max(ec.gap, sample.gap);
                    ec.angle = std::max(ec.angle, sample.angle);
                    ec.curvatureJump = std::max(ec.curvatureJump, sample.curvatureJump);
                    ec.samples.push_back(sample);
                }
                delete a;
                delete b;
            }
        } catch (const Standard_Failure&) {
        }
        if (!ec.samples.empty()) result.push_back(ec);
    }
    return result;
}

namespace {
/// An outline sampled along X: (x, value) pairs, `value` what the outline gives at x (its |y| or its z).
struct Outline {
    std::vector<std::pair<double, double>> points;
    double x0 = 1e300, x1 = -1e300;
};
Outline sampleOutline(const std::vector<TopoDS_Shape>& shapes, bool width) {
    Outline o;
    for (const TopoDS_Shape& s : shapes)
        for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next()) {
            const BRepAdaptor_Curve c(TopoDS::Edge(e.Current()));
            const int n = 400;
            for (int i = 0; i <= n; ++i) {
                const gp_Pnt p = c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / n);
                o.points.emplace_back(p.X(), width ? std::abs(p.Y()) : p.Z());
                o.x0 = std::min(o.x0, p.X());
                o.x1 = std::max(o.x1, p.X());
            }
        }
    return o;
}
/// The outline's value at x: of its pieces crossing x, the largest (`largest`) or the smallest; false if none does.
bool outlineAt(const Outline& o, double x, bool largest, double& value) {
    bool any = false;
    for (size_t i = 0; i + 1 < o.points.size(); ++i) {
        const auto [xa, va] = o.points[i];
        const auto [xb, vb] = o.points[i + 1];
        if ((x < std::min(xa, xb)) || (x > std::max(xa, xb)) || std::abs(xb - xa) < 1e-15) continue;
        const double v = va + (vb - va) * (x - xa) / (xb - xa);
        if (!any || (largest ? v > value : v < value)) value = v;
        any = true;
    }
    return any;
}
}  // namespace

TopoDS_Shape loftFromOutlines(const std::vector<TopoDS_Shape>& plan, const std::vector<TopoDS_Shape>& upper,
                              const std::vector<TopoDS_Shape>& lower, int sections, double roundTop, double roundBottom,
                              double widest, bool closed, QString* error) {
    auto fail = [error](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    const Outline w = sampleOutline(plan, true), top = sampleOutline(upper, false), bottom = sampleOutline(lower, false);
    if (w.points.empty() || top.points.empty() || bottom.points.empty()) return fail("Give the three outlines (edges).");
    const double x0 = std::max({w.x0, top.x0, bottom.x0}), x1 = std::min({w.x1, top.x1, bottom.x1});
    if (x1 - x0 < 1e-9) return fail("The outlines do not overlap along X.");
    sections = std::clamp(sections, 3, 200);
    roundTop = std::max(roundTop, 0.5);
    roundBottom = std::max(roundBottom, 0.5);
    widest = std::clamp(widest, 0.0, 1.0);
    // (the very ends often come to a point: kept just inside, the section never a point)
    const double margin = (x1 - x0) * 0.002;
    BRepOffsetAPI_ThruSections loft(closed, Standard_False);
    int made = 0;
    for (int i = 0; i < sections; ++i) {
        const double s = (1 - std::cos(M_PI * i / (sections - 1))) / 2;  // closer together near the ends
        const double x = x0 + margin + (x1 - x0 - 2 * margin) * s;
        double halfWidth = 0, zTop = 0, zBottom = 0;
        if (!outlineAt(w, x, true, halfWidth) || !outlineAt(top, x, true, zTop) || !outlineAt(bottom, x, false, zBottom))
            continue;
        if (zTop < zBottom) std::swap(zTop, zBottom);
        halfWidth = std::max(halfWidth, 1e-4 * (x1 - x0));
        if (zTop - zBottom < 1e-4 * (x1 - x0)) zTop = zBottom + 1e-4 * (x1 - x0);
        const double zMid = zBottom + widest * (zTop - zBottom);
        // The section: a super-ellipse, its upper and lower halves meeting tangent at its widest (a closed curve
        // through 72 points, periodic: no seam).
        const int k = 72;
        Handle(TColgp_HArray1OfPnt) points = new TColgp_HArray1OfPnt(1, k);
        for (int j = 0; j < k; ++j) {
            const double a = 2 * M_PI * j / k - M_PI / 2;  // (from the bottom)
            const double c = std::cos(a), sn = std::sin(a);
            const double n = sn >= 0 ? roundTop : roundBottom, h = sn >= 0 ? zTop - zMid : zMid - zBottom;
            const double y = halfWidth * (c < 0 ? -1 : 1) * std::pow(std::abs(c), 2 / n);
            const double z = zMid + h * (sn < 0 ? -1 : 1) * std::pow(std::abs(sn), 2 / n);
            points->SetValue(j + 1, gp_Pnt(x, y, z));
        }
        try {
            GeomAPI_Interpolate interpolate(points, Standard_True, 1e-9);
            interpolate.Perform();
            if (!interpolate.IsDone()) continue;
            const TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(interpolate.Curve()).Edge();
            loft.AddWire(BRepBuilderAPI_MakeWire(edge).Wire());
            ++made;
        } catch (const Standard_Failure&) {
        }
    }
    if (made < 2) return fail("Too few sections where the three outlines overlap.");
    try {
        loft.Build();
        if (!loft.IsDone()) return fail("The loft through the sections failed.");
        return loft.Shape();
    } catch (const Standard_Failure& e) {
        return fail(QString("The loft through the sections failed (%1).").arg(e.GetMessageString()));
    }
}

TopoDS_Shape ruledSurface(const std::vector<TopoDS_Shape>& edgeShapes, const TopoDS_Shape& faceShape, double angle,
                          double length, bool flip, bool bothSides, QString* error) {
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return fail(error, "Click the face the edges lie on.");
    if (std::abs(length) < 1e-12) return fail(error, "A length, please (not 0).");
    const TopoDS_Face& face = TopoDS::Face(faceShape);
    std::vector<TopoDS_Edge> edges;
    for (const TopoDS_Shape& s : edgeShapes)
        for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next())
            if (!BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) edges.push_back(TopoDS::Edge(e.Current()));
    if (edges.empty()) return fail(error, "Click the edges.");
    try {
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(face);
        BRepTopAdaptor_FClass2d inside(face, 1e-7);
        BRepAdaptor_Surface adaptor(face);
        const double a = angle * M_PI / 180;
        BRepBuilderAPI_Sewing sewing(1e-6);
        int made = 0;
        for (const TopoDS_Edge& edge : edges) {
            BRepAdaptor_Curve curve(edge);
            const int n = 40;
            TColgp_Array1OfPnt near(1, n + 1), far(1, n + 1);
            // Per sample: the point, the face's normal there, the direction across the edge in the tangent plane.
            std::vector<gp_Pnt> points(size_t(n + 1));
            std::vector<gp_Vec> normals(size_t(n + 1)), acrosses(size_t(n + 1));
            std::vector<double> us(size_t(n + 1)), vs(size_t(n + 1));
            for (int i = 0; i <= n; ++i) {
                const double u = curve.FirstParameter() + (curve.LastParameter() - curve.FirstParameter()) * i / n;
                gp_Pnt p;
                gp_Vec t;
                curve.D1(u, p, t);
                GeomAPI_ProjectPointOnSurf onFace(p, surface);
                if (onFace.NbPoints() == 0) return fail(error, "An edge is not on the face.");
                double fu = 0, fv = 0;
                onFace.LowerDistanceParameters(fu, fv);
                BRepLProp_SLProps props(adaptor, fu, fv, 1, 1e-9);
                if (!props.IsNormalDefined() || t.Magnitude() < 1e-15) return fail(error, "No normal or tangent at a point.");
                gp_Vec normal(props.Normal());
                if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
                points[size_t(i)] = p;
                normals[size_t(i)] = normal;
                acrosses[size_t(i)] = normal.Crossed(t).Normalized();
                us[size_t(i)] = fu;
                vs[size_t(i)] = fv;
            }
            // Away from the face: decided once, in the middle of the edge (at its ends, on the face's border, the
            // inside test cannot tell: the band went one way at one end, the other way at the other).
            {
                const size_t m = size_t(n / 2);
                gp_Pnt q;
                gp_Vec du, dv;
                adaptor.D1(us[m], vs[m], q, du, dv);
                const double a11 = du.Dot(du), a12 = du.Dot(dv), a22 = dv.Dot(dv);
                const double b1 = acrosses[m].Dot(du), b2 = acrosses[m].Dot(dv), det = a11 * a22 - a12 * a12;
                bool reverse = false;
                if (std::abs(det) > 1e-18) {
                    const double x = (b1 * a22 - b2 * a12) / det, y = (a11 * b2 - a12 * b1) / det;
                    const double len = std::sqrt(x * x + y * y);
                    const double e = 1e-4 * std::max(adaptor.LastUParameter() - adaptor.FirstUParameter(), 1e-9);
                    reverse = len > 1e-18 && inside.Perform(gp_Pnt2d(us[m] + x / len * e, vs[m] + y / len * e)) == TopAbs_IN;
                }
                if (reverse)
                    for (gp_Vec& v : acrosses) v.Reverse();
            }
            for (int i = 0; i <= n; ++i) {
                const gp_Pnt& p = points[size_t(i)];
                gp_Vec d = acrosses[size_t(i)] * std::cos(a) + normals[size_t(i)] * std::sin(a);
                if (flip) d.Reverse();
                near(i + 1) = bothSides ? p.Translated(-d * length) : p;
                far(i + 1) = p.Translated(d * length);
            }
            auto curveThrough = [](const TColgp_Array1OfPnt& points) {
                Handle(TColgp_HArray1OfPnt) h = new TColgp_HArray1OfPnt(points.Lower(), points.Upper());
                for (int i = points.Lower(); i <= points.Upper(); ++i) h->SetValue(i, points(i));
                GeomAPI_Interpolate interpolate(h, Standard_False, 1e-9);
                interpolate.Perform();
                return interpolate.IsDone() ? interpolate.Curve() : Handle(Geom_BSplineCurve)();
            };
            const Handle(Geom_BSplineCurve) outer = curveThrough(far);
            if (outer.IsNull()) return fail(error, "The band's far side cannot be made.");
            // The near side made like the far one, through the same samples (the edge itself, in a face, may run the
            // other way: the band crossed itself half way).
            const Handle(Geom_BSplineCurve) inner = curveThrough(near);
            if (inner.IsNull()) return fail(error, "The band's near side cannot be made.");
            const TopoDS_Edge first = BRepBuilderAPI_MakeEdge(inner).Edge();
            const TopoDS_Face band = BRepFill::Face(first, BRepBuilderAPI_MakeEdge(outer).Edge());
            if (band.IsNull()) return fail(error, "The band cannot be made.");
            sewing.Add(band);
            ++made;
        }
        if (made == 1) {
            sewing.Perform();
            return sewing.SewedShape();
        }
        sewing.Perform();
        return sewing.SewedShape();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

TopoDS_Shape tangentLoft(const TopoDS_Shape& first, const TopoDS_Shape& second, const TopoDS_Shape& startFace,
                         const TopoDS_Shape& endFace, QString* error, QString* warning) {
    try {
        TopExp_Explorer a(first, TopAbs_EDGE), b(second, TopAbs_EDGE);
        if (!a.More() || !b.More()) return fail(error, "Two profiles (edges), please.");
        const TopoDS_Edge e1 = TopoDS::Edge(a.Current()), e2 = TopoDS::Edge(b.Current());
        // The sides: straight between the ends, the nearer ends paired (as the loft would).
        TopoDS_Vertex a0, a1, b0, b1;
        TopExp::Vertices(e1, a0, a1);
        TopExp::Vertices(e2, b0, b1);
        const gp_Pnt p0 = BRep_Tool::Pnt(a0), p1 = BRep_Tool::Pnt(a1);
        gp_Pnt q0 = BRep_Tool::Pnt(b0), q1 = BRep_Tool::Pnt(b1);
        if (p0.Distance(q0) + p1.Distance(q1) > p0.Distance(q1) + p1.Distance(q0)) std::swap(q0, q1);
        if (p0.Distance(q0) < 1e-12 || p1.Distance(q1) < 1e-12) return fail(error, "The profiles touch: no side between them.");
        // The sides: curves leaving each tangent face in its tangent plane, across the profile (straight otherwise),
        // so that a surface tangent along the profile can meet them at the corners.
        auto across = [](const TopoDS_Shape& faceShape, const TopoDS_Edge& profile, const gp_Pnt& at, const gp_Pnt& toward) {
            gp_Vec chord(at, toward);
            if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return chord;
            const TopoDS_Face& face = TopoDS::Face(faceShape);
            GeomAPI_ProjectPointOnSurf onFace(at, BRep_Tool::Surface(face));
            if (onFace.NbPoints() == 0) return chord;
            double u = 0, v = 0;
            onFace.LowerDistanceParameters(u, v);
            BRepAdaptor_Surface adaptor(face);
            BRepLProp_SLProps props(adaptor, u, v, 1, 1e-9);
            if (!props.IsNormalDefined()) return chord;
            const gp_Vec n(props.Normal());
            BRepAdaptor_Curve c(profile);
            Extrema_ExtPC ext(at, c);
            gp_Vec t(1, 0, 0);
            if (ext.IsDone() && ext.NbExt() > 0) {
                int best = 1;
                for (int k = 2; k <= ext.NbExt(); ++k)
                    if (ext.SquareDistance(k) < ext.SquareDistance(best)) best = k;
                gp_Pnt q;
                c.D1(ext.Point(best).Parameter(), q, t);
            }
            gp_Vec d = n.Crossed(t);
            if (d.Magnitude() < 1e-12) return chord;
            d.Normalize();
            if (d.Dot(chord) < 0) d.Reverse();
            return d * chord.Magnitude();
        };
        auto side = [&](const gp_Pnt& from, const gp_Pnt& to) {
            const gp_Vec start = across(startFace, e1, from, to), end = -across(endFace, e2, to, from);
            Handle(TColgp_HArray1OfPnt) points = new TColgp_HArray1OfPnt(1, 2);
            points->SetValue(1, from);
            points->SetValue(2, to);
            GeomAPI_Interpolate interpolate(points, Standard_False, 1e-9);
            interpolate.Load(start, end);
            interpolate.Perform();
            if (!interpolate.IsDone()) return BRepBuilderAPI_MakeEdge(from, to).Edge();
            return BRepBuilderAPI_MakeEdge(interpolate.Curve()).Edge();
        };
        const TopoDS_Edge s0 = side(p0, q0), s1 = side(p1, q1);
        return tangentFilling({e1, s1, e2, s0}, {startFace, TopoDS_Shape(), endFace, TopoDS_Shape()}, error, warning);
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

namespace {
Handle(Geom_BSplineSurface) skin(const std::vector<Handle(Geom_BSplineCurve)>& curves, const std::vector<double>& params);
}  // namespace

TopoDS_Shape blend(const TopoDS_Shape& edge1, const TopoDS_Shape& face1, const TopoDS_Shape& edge2, const TopoDS_Shape& face2,
                   bool curvature, double tension1, double tension2, QString* error) {
    auto edgeOf = [](const TopoDS_Shape& s) {
        TopExp_Explorer e(s, TopAbs_EDGE);
        return e.More() ? TopoDS::Edge(e.Current()) : TopoDS_Edge();
    };
    const TopoDS_Edge e1 = edgeOf(edge1), e2 = edgeOf(edge2);
    if (e1.IsNull() || e2.IsNull()) return fail(error, "Click an edge on each side.");
    if (face1.IsNull() || face2.IsNull() || face1.ShapeType() != TopAbs_FACE || face2.ShapeType() != TopAbs_FACE)
        return fail(error, "Click the face of each edge.");
    try {
        const TopoDS_Face f1 = TopoDS::Face(face1), f2 = TopoDS::Face(face2);
        BRepAdaptor_Curve c1(e1), c2(e2);
        // The edges paired by their relative parameter, the second turned around if its start is nearer the first's end.
        const gp_Pnt a0 = c1.Value(c1.FirstParameter()), a1 = c1.Value(c1.LastParameter());
        const gp_Pnt b0 = c2.Value(c2.FirstParameter()), b1 = c2.Value(c2.LastParameter());
        const bool reverse2 = a0.Distance(b0) + a1.Distance(b1) > a0.Distance(b1) + a1.Distance(b0);
        BRepAdaptor_Surface s1(f1), s2(f2);
        const Handle(Geom_Surface) g1 = BRep_Tool::Surface(f1), g2 = BRep_Tool::Surface(f2);
        // At a point of an edge on its face: the outward normal, the direction leaving the face across the edge
        // (towards `toward`), and the normal curvature along it.
        struct Side {
            gp_Pnt p;
            gp_Vec n, d;
            double k = 0;
        };
        auto sideAt = [&](BRepAdaptor_Curve& c, double u, const TopoDS_Face& f, BRepAdaptor_Surface& s,
                          const Handle(Geom_Surface)& g, const gp_Pnt& toward, Side& out) {
            gp_Pnt p;
            gp_Vec t;
            c.D1(u, p, t);
            GeomAPI_ProjectPointOnSurf onFace(p, g);
            if (onFace.NbPoints() == 0) return false;
            double fu = 0, fv = 0;
            onFace.LowerDistanceParameters(fu, fv);
            BRepLProp_SLProps props(s, fu, fv, 2, 1e-9);
            if (!props.IsNormalDefined() || t.Magnitude() < 1e-15) return false;
            gp_Vec n(props.Normal());
            if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
            gp_Vec d = n.Crossed(t);
            if (d.Magnitude() < 1e-15) return false;
            d.Normalize();
            if (d.Dot(gp_Vec(p, toward)) < 0) d.Reverse();
            double k = 0;
            if (props.IsCurvatureDefined()) {
                if (props.IsUmbilic()) {
                    k = props.MeanCurvature();
                } else {
                    gp_Dir dmax, dmin;
                    props.CurvatureDirections(dmax, dmin);
                    const double cmax = d.Dot(gp_Vec(dmax)), cmin = d.Dot(gp_Vec(dmin));
                    k = props.MaxCurvature() * cmax * cmax + props.MinCurvature() * cmin * cmin;
                }
                if (f.Orientation() == TopAbs_REVERSED) k = -k;  // (with the outward normal)
            }
            out = {p, n, d, k};
            return true;
        };
        const int n = 30;
        std::vector<Handle(Geom_BSplineCurve)> sections;
        std::vector<double> params;
        for (int i = 0; i <= n; ++i) {
            const double s = double(i) / n;
            const double u1 = c1.FirstParameter() + (c1.LastParameter() - c1.FirstParameter()) * s;
            const double s2v = reverse2 ? 1 - s : s;
            const double u2 = c2.FirstParameter() + (c2.LastParameter() - c2.FirstParameter()) * s2v;
            const gp_Pnt p1 = c1.Value(u1), p2 = c2.Value(u2);
            Side A, B;
            if (!sideAt(c1, u1, f1, s1, g1, p2, A) || !sideAt(c2, u2, f2, s2, g2, p1, B))
                return fail(error, "An edge is not on its face (no normal there).");
            const double gap = A.p.Distance(B.p);
            if (gap < 1e-12) return fail(error, "The edges touch: nothing to blend.");
            // A quintic leaving A along its direction and arriving at B along the opposite of B's direction, with the
            // second derivatives matching the faces' normal curvatures (G2), or none (G1).
            const gp_Vec T1 = A.d * (gap * tension1), T2 = -B.d * (gap * tension2);  // (the derivative at the end)
            const gp_Vec D1 = curvature ? A.n * (A.k * T1.SquareMagnitude()) : gp_Vec(0, 0, 0);
            const gp_Vec D2 = curvature ? B.n * (B.k * T2.SquareMagnitude()) : gp_Vec(0, 0, 0);
            TColgp_Array1OfPnt poles(1, 6);
            poles(1) = A.p;
            poles(2) = A.p.Translated(T1 / 5);
            poles(3) = A.p.Translated(T1 * (2.0 / 5) + D1 / 20);
            poles(4) = B.p.Translated(-T2 * (2.0 / 5) + D2 / 20);
            poles(5) = B.p.Translated(-T2 / 5);
            poles(6) = B.p;
            sections.push_back(GeomConvert::CurveToBSplineCurve(new Geom_BezierCurve(poles)));
            params.push_back(s);
        }
        const Handle(Geom_BSplineSurface) surface = skin(sections, params);
        if (surface.IsNull()) return fail(error, "The blend cannot be made.");
        BRepBuilderAPI_MakeFace face(surface, 1e-7);
        if (!face.IsDone()) return fail(error, "The blend cannot be made.");
        return face.Face();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

gp_Vec faceNormalAt(const TopoDS_Shape& faceShape, const gp_Pnt& p) {
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return gp_Vec(0, 0, 0);
    try {
        const TopoDS_Face& face = TopoDS::Face(faceShape);
        GeomAPI_ProjectPointOnSurf onFace(p, BRep_Tool::Surface(face));
        if (onFace.NbPoints() == 0) return gp_Vec(0, 0, 0);
        double u = 0, v = 0;
        onFace.LowerDistanceParameters(u, v);
        BRepAdaptor_Surface adaptor(face);
        BRepLProp_SLProps props(adaptor, u, v, 1, 1e-9);
        if (!props.IsNormalDefined()) return gp_Vec(0, 0, 0);
        gp_Vec n(props.Normal());
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        return n;
    } catch (const Standard_Failure&) {
        return gp_Vec(0, 0, 0);
    }
}

TopoDS_Shape deformFace(const TopoDS_Shape& faceShape, const std::vector<std::pair<gp_Pnt, gp_Vec>>& pulls, bool keepBorder,
                        int detail, double radius, QString* error) {
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return fail(error, "Click the face to deform.");
    if (pulls.empty()) return fail(error, "Give the points to pull (on the face).");
    try {
        const TopoDS_Face face = TopoDS::Face(faceShape);
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        TopLoc_Location location;
        const Handle(Geom_Surface) original = BRep_Tool::Surface(face, location);
        Handle(Geom_BSplineSurface) s = GeomConvert::SurfaceToBSplineSurface(new Geom_RectangularTrimmedSurface(original, u0, u1, v0, v1));
        if (s.IsNull()) return fail(error, "The face's surface cannot be made a B-spline.");
        s = Handle(Geom_BSplineSurface)::DownCast(s->Copy());
        if (!location.IsIdentity()) s->Transform(location.Transformation());
        // Enough control points to bend it: degree 3, `detail` more spans each way.
        s->IncreaseDegree(std::max(3, s->UDegree()), std::max(3, s->VDegree()));
        detail = std::clamp(detail, 0, 40);
        const double su0 = s->UKnot(1), su1 = s->UKnot(s->NbUKnots()), sv0 = s->VKnot(1), sv1 = s->VKnot(s->NbVKnots());
        for (int k = 1; k <= detail; ++k) {
            s->InsertUKnot(su0 + (su1 - su0) * k / (detail + 1), 1, 1e-9);
            s->InsertVKnot(sv0 + (sv1 - sv0) * k / (detail + 1), 1, 1e-9);
        }
        const int nu = s->NbUPoles(), nv = s->NbVPoles();
        // The free control points.
        std::vector<std::pair<int, int>> free;
        for (int i = 1; i <= nu; ++i)
            for (int j = 1; j <= nv; ++j)
                if (!keepBorder || (i > 1 && i < nu && j > 1 && j < nv)) free.push_back({i, j});
        if (free.empty()) return fail(error, "No control point free to move (more Detail, or the border free).");
        // Each pulled point: its parameters, and how much each free control point moves it (the basis' weight there).
        const int k = int(pulls.size()), m = int(free.size());
        std::vector<std::vector<double>> w(size_t(k), std::vector<double>(size_t(m), 0));
        for (int a = 0; a < k; ++a) {
            GeomAPI_ProjectPointOnSurf on(pulls[size_t(a)].first, s);
            if (on.NbPoints() == 0) return fail(error, QString("Point %1 is not on the face.").arg(a + 1));
            double u = 0, v = 0;
            on.LowerDistanceParameters(u, v);
            const gp_Pnt base = s->Value(u, v);
            for (int b = 0; b < m; ++b) {
                const auto [i, j] = free[size_t(b)];
                const gp_Pnt pole = s->Pole(i, j);
                s->SetPole(i, j, pole.Translated(gp_Vec(1, 0, 0)));
                w[size_t(a)][size_t(b)] = s->Value(u, v).X() - base.X();
                s->SetPole(i, j, pole);
            }
        }
        // How each pulled point carries the control points: without a radius, as little as they can (the basis'
        // weights: a local bump); with one, by a smooth falloff of their distance to it ((1 - (d / r)^2)^2, nothing
        // beyond r: a bump as wide as the radius). delta_b = sum_a y_a f_ab, the y_a such that each pulled point
        // moves by its vector: sum_b w_cb sum_a y_a f_ab = D_c.
        std::vector<std::vector<double>> f = w;
        if (radius > 0)
            for (int a2 = 0; a2 < k; ++a2) {
                double reach = 0;
                for (int b = 0; b < m; ++b) {
                    const auto [i, j] = free[size_t(b)];
                    const double x = s->Pole(i, j).Distance(pulls[size_t(a2)].first) / radius;
                    f[size_t(a2)][size_t(b)] = x >= 1 ? 0.0 : (1 - x * x) * (1 - x * x);
                    reach += std::abs(w[size_t(a2)][size_t(b)]) * f[size_t(a2)][size_t(b)];
                }
                if (reach < 1e-9) return fail(error, QString("Point %1: no control point within the radius (a larger radius, or more Detail).").arg(a2 + 1));
            }
        std::vector<std::vector<double>> g(size_t(k), std::vector<double>(size_t(k), 0));
        for (int c2 = 0; c2 < k; ++c2)
            for (int a2 = 0; a2 < k; ++a2)
                for (int b = 0; b < m; ++b) g[size_t(c2)][size_t(a2)] += w[size_t(c2)][size_t(b)] * f[size_t(a2)][size_t(b)];
        for (int a = 0; a < k; ++a) g[size_t(a)][size_t(a)] += 1e-12;
        std::vector<gp_XYZ> y(static_cast<size_t>(k));
        for (int a = 0; a < k; ++a) y[size_t(a)] = pulls[size_t(a)].second.XYZ();
        // Gaussian elimination (k small).
        for (int col = 0; col < k; ++col) {
            int pivot = col;
            for (int r = col + 1; r < k; ++r)
                if (std::abs(g[size_t(r)][size_t(col)]) > std::abs(g[size_t(pivot)][size_t(col)])) pivot = r;
            std::swap(g[size_t(col)], g[size_t(pivot)]);
            std::swap(y[size_t(col)], y[size_t(pivot)]);
            const double d = g[size_t(col)][size_t(col)];
            if (std::abs(d) < 1e-15) return fail(error, "Two pulled points pull the same control points the same way (too close?).");
            for (int r = 0; r < k; ++r) {
                if (r == col) continue;
                const double fr = g[size_t(r)][size_t(col)] / d;
                if (fr == 0) continue;
                for (int c2 = col; c2 < k; ++c2) g[size_t(r)][size_t(c2)] -= fr * g[size_t(col)][size_t(c2)];
                y[size_t(r)] -= y[size_t(col)] * fr;
            }
        }
        for (int a = 0; a < k; ++a) y[size_t(a)] /= g[size_t(a)][size_t(a)];
        for (int b = 0; b < m; ++b) {
            gp_XYZ delta(0, 0, 0);
            for (int a = 0; a < k; ++a) delta += y[size_t(a)] * f[size_t(a)][size_t(b)];
            const auto [i, j] = free[size_t(b)];
            s->SetPole(i, j, gp_Pnt(s->Pole(i, j).XYZ() + delta));
        }
        // The face again on the new surface: its contours from their curves on the old one (the same parameters).
        BRepBuilderAPI_MakeFace make(s, 1e-7);
        bool natural = true;  // (a face whose contour is its surface's bounds: the new surface's bounds)
        {
            for (TopExp_Explorer w2(face, TopAbs_WIRE); w2.More() && natural; w2.Next())
                if (!w2.Current().IsSame(BRepTools::OuterWire(face))) natural = false;
            if (natural) {
                // Every edge on the parameter box's border?
                for (TopExp_Explorer e(face, TopAbs_EDGE); e.More() && natural; e.Next()) {
                    double f = 0, l = 0;
                    const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(TopoDS::Edge(e.Current()), face, f, l);
                    if (pc.IsNull()) {
                        natural = false;
                        break;
                    }
                    const gp_Pnt2d mid = pc->Value((f + l) / 2);
                    const double tol = 1e-7 * std::max(u1 - u0, v1 - v0);
                    natural = std::abs(mid.X() - u0) < tol || std::abs(mid.X() - u1) < tol || std::abs(mid.Y() - v0) < tol ||
                              std::abs(mid.Y() - v1) < tol;
                }
            }
        }
        TopoDS_Shape result;
        if (natural) {
            result = make.Face();
        } else {
            // Contours rebuilt from their curves in the parameters (the same on the new surface: its bounds kept).
            TopoDS_Face out;
            BRep_Builder builder;
            builder.MakeFace(out, s, 1e-7);
            for (TopExp_Explorer w2(face, TopAbs_WIRE); w2.More(); w2.Next()) {
                BRepBuilderAPI_MakeWire wire;
                for (BRepTools_WireExplorer e(TopoDS::Wire(w2.Current()), face); e.More(); e.Next()) {
                    double f = 0, l = 0;
                    const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(e.Current(), face, f, l);
                    if (pc.IsNull()) return fail(error, "A contour has no curve in the face's parameters.");
                    TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(pc, s, f, l).Edge();
                    if (e.Current().Orientation() == TopAbs_REVERSED) edge.Reverse();
                    wire.Add(edge);
                }
                if (!wire.IsDone()) return fail(error, "A contour cannot be made again.");
                TopoDS_Wire made = wire.Wire();
                BRepLib::BuildCurves3d(made);
                builder.Add(out, w2.Current().Orientation() == TopAbs_REVERSED ? made.Reversed() : made);
            }
            ShapeFix_Face fix(out);
            fix.Perform();
            result = fix.Face();
        }
        if (face.Orientation() == TopAbs_REVERSED) result.Reverse();
        return result;
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

TopoDS_Shape offsetOnFace(const TopoDS_Shape& edgeShape, const TopoDS_Shape& faceShape, double distance, bool flip, QString* error) {
    TopExp_Explorer ex(edgeShape, TopAbs_EDGE);
    if (!ex.More()) return fail(error, "Click the edge to offset.");
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return fail(error, "Click the face it lies on.");
    if (std::abs(distance) < 1e-12) return fail(error, "A distance, please (not 0).");
    try {
        const TopoDS_Edge edge = TopoDS::Edge(ex.Current());
        const TopoDS_Face face = TopoDS::Face(faceShape);
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(face);
        BRepAdaptor_Surface adaptor(face);
        BRepTopAdaptor_FClass2d inside(face, 1e-7);
        BRepAdaptor_Curve curve(edge);
        const int n = 50, steps = 40;
        const double h = std::abs(distance) / steps;
        // The way into the face (decided once, at the middle): a small step that way stays in it.
        auto normalAt = [&](const gp_Pnt& p, double& u, double& v) {
            GeomAPI_ProjectPointOnSurf on(p, surface);
            if (on.NbPoints() == 0) return gp_Vec(0, 0, 0);
            on.LowerDistanceParameters(u, v);
            BRepLProp_SLProps props(adaptor, u, v, 1, 1e-9);
            if (!props.IsNormalDefined()) return gp_Vec(0, 0, 0);
            gp_Vec nrm(props.Normal());
            if (face.Orientation() == TopAbs_REVERSED) nrm.Reverse();
            return nrm;
        };
        double sideSign = 1;
        {
            gp_Pnt p;
            gp_Vec t;
            curve.D1((curve.FirstParameter() + curve.LastParameter()) / 2, p, t);
            double u = 0, v = 0;
            const gp_Vec nrm = normalAt(p, u, v);
            const gp_Vec d = nrm.Crossed(t).Normalized();
            const gp_Pnt q = p.Translated(d * h);
            double qu = 0, qv = 0;
            normalAt(q, qu, qv);
            if (inside.Perform(gp_Pnt2d(qu, qv)) != TopAbs_IN) sideSign = -1;
        }
        if (flip) sideSign = -sideSign;
        if (distance < 0) sideSign = -sideSign;
        Handle(TColgp_HArray1OfPnt) points = new TColgp_HArray1OfPnt(1, n + 1);
        for (int i = 0; i <= n; ++i) {
            const double s = curve.FirstParameter() + (curve.LastParameter() - curve.FirstParameter()) * i / n;
            gp_Pnt p;
            gp_Vec t;
            curve.D1(s, p, t);
            if (t.Magnitude() < 1e-15) return fail(error, "The edge has no tangent at a point.");
            double u = 0, v = 0;
            gp_Vec nrm = normalAt(p, u, v);
            if (nrm.Magnitude() < 1e-15) return fail(error, "The edge is not on the face.");
            gp_Vec d = nrm.Crossed(t).Normalized() * sideSign;
            // Walked on the surface: a step along the direction, back onto the surface, the direction kept in its
            // tangent plane (a geodesic-like path, across the edge).
            for (int k = 0; k < steps; ++k) {
                const gp_Pnt next = p.Translated(d * h);
                double nu = 0, nv = 0;
                const gp_Vec nn = normalAt(next, nu, nv);
                if (nn.Magnitude() < 1e-15) return fail(error, "The offset leaves the surface.");
                const gp_Pnt onIt = surface->Value(nu, nv);
                gp_Vec step(p, onIt);
                p = onIt;
                if (step.Magnitude() < 1e-15) break;
                gp_Vec dir = step - nn * step.Dot(nn);  // (in the new tangent plane)
                if (dir.Magnitude() < 1e-15) break;
                d = dir.Normalized();
            }
            points->SetValue(i + 1, p);
        }
        GeomAPI_Interpolate interpolate(points, Standard_False, 1e-9);
        interpolate.Perform();
        if (!interpolate.IsDone()) return fail(error, "The offset curve cannot be made.");
        return BRepBuilderAPI_MakeEdge(interpolate.Curve()).Edge();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

CurvatureMap draftMap(const TopoDS_Shape& shape, const gp_Dir& direction, double deflection) {
    CurvatureMap map = curvatureMap(shape, 0, deflection);  // (its mesh and normals; the values replaced)
    bool first = true;
    for (size_t i = 0; i < map.values.size(); ++i) {
        const double angle = 90 - map.normals[i].Angle(direction) * 180 / M_PI;
        map.values[i] = angle;
        if (first || angle < map.low) map.low = angle;
        if (first || angle > map.high) map.high = angle;
        first = false;
    }
    return map;
}

TopoDS_Shape silhouette(const TopoDS_Shape& shape, const gp_Dir& direction, int grid, QString* error) {
    BRep_Builder builder;
    TopoDS_Compound lines;
    builder.MakeCompound(lines);
    grid = std::clamp(grid, 4, 400);
    int count = 0;
    try {
        for (TopExp_Explorer fx(shape, TopAbs_FACE); fx.More(); fx.Next()) {
            const TopoDS_Face face = TopoDS::Face(fx.Current());
            double u0, u1, v0, v1;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            BRepAdaptor_Surface adaptor(face);
            BRepTopAdaptor_FClass2d inside(face, 1e-7);
            const gp_Vec d(direction);
            // f = n . d on a grid, its zero line by marching squares (segments joined into polylines).
            auto f = [&](double u, double v) {
                BRepLProp_SLProps props(adaptor, u, v, 1, 1e-9);
                if (!props.IsNormalDefined()) return 0.0;
                return gp_Vec(props.Normal()).Dot(d);
            };
            const int n = grid;
            std::vector<double> value(size_t((n + 1) * (n + 1)));
            auto U = [&](int i) { return u0 + (u1 - u0) * i / n; };
            auto V = [&](int j) { return v0 + (v1 - v0) * j / n; };
            for (int i = 0; i <= n; ++i)
                for (int j = 0; j <= n; ++j) value[size_t(i * (n + 1) + j)] = f(U(i), V(j));
            auto at = [&](int i, int j) { return value[size_t(i * (n + 1) + j)]; };
            // The zero crossing on a cell side, as a point in (u, v).
            auto cross = [&](int i1, int j1, int i2, int j2) {
                const double a = at(i1, j1), b = at(i2, j2), t = a / (a - b);
                return gp_Pnt2d(U(i1) + (U(i2) - U(i1)) * t, V(j1) + (V(j2) - V(j1)) * t);
            };
            std::vector<std::pair<gp_Pnt2d, gp_Pnt2d>> segments;
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    std::vector<gp_Pnt2d> pts;
                    const int corners[4][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j + 1}};
                    for (int k = 0; k < 4; ++k) {
                        const auto [ia, ja] = std::pair{corners[k][0], corners[k][1]};
                        const auto [ib, jb] = std::pair{corners[(k + 1) % 4][0], corners[(k + 1) % 4][1]};
                        if ((at(ia, ja) < 0) != (at(ib, jb) < 0)) pts.push_back(cross(ia, ja, ib, jb));
                    }
                    if (pts.size() >= 2) segments.push_back({pts[0], pts[1]});
                    if (pts.size() == 4) segments.push_back({pts[2], pts[3]});
                }
            // Joined end to end (shared crossings), kept inside the face, fitted.
            const double tol = 1e-9 * std::max(u1 - u0, v1 - v0) + 1e-12;
            std::vector<bool> used(segments.size(), false);
            for (size_t s0 = 0; s0 < segments.size(); ++s0) {
                if (used[s0]) continue;
                used[s0] = true;
                std::deque<gp_Pnt2d> chain{segments[s0].first, segments[s0].second};
                for (bool grew = true; grew;) {
                    grew = false;
                    for (size_t k = 0; k < segments.size(); ++k) {
                        if (used[k]) continue;
                        const auto& [a, b] = segments[k];
                        if (a.Distance(chain.back()) < tol) chain.push_back(b);
                        else if (b.Distance(chain.back()) < tol) chain.push_back(a);
                        else if (a.Distance(chain.front()) < tol) chain.push_front(b);
                        else if (b.Distance(chain.front()) < tol) chain.push_front(a);
                        else continue;
                        used[k] = true;
                        grew = true;
                    }
                }
                std::vector<gp_Pnt> points;
                for (const gp_Pnt2d& uv : chain)
                    if (inside.Perform(uv) != TopAbs_OUT) points.push_back(adaptor.Value(uv.X(), uv.Y()));
                if (points.size() < 2) continue;
                Handle(TColgp_HArray1OfPnt) h = new TColgp_HArray1OfPnt(1, int(points.size()));
                for (size_t k = 0; k < points.size(); ++k) h->SetValue(int(k) + 1, points[k]);
                if (points.size() == 2) {
                    if (points[0].Distance(points[1]) > 1e-12) builder.Add(lines, BRepBuilderAPI_MakeEdge(points[0], points[1]).Edge());
                    ++count;
                    continue;
                }
                GeomAPI_PointsToBSpline fit(h->Array1(), 3, 8, GeomAbs_C2, 1e-4 * std::max(1e-9, points.front().Distance(points.back()) + 1e-9));
                if (fit.IsDone()) {
                    builder.Add(lines, BRepBuilderAPI_MakeEdge(fit.Curve()).Edge());
                    ++count;
                }
            }
        }
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
    if (count == 0) return fail(error, "No silhouette for that direction (no face turns parallel to it).");
    return lines;
}

TopoDS_Shape fitSurface(const std::vector<gp_Pnt>& points, int grid, double tolerance, double* deviation, QString* error) {
    if (points.size() < 9) return fail(error, "Nine points at least.");
    try {
        // The mean plane: the centroid and the axes of least / most spread (a 3 x 3 covariance, Jacobi).
        gp_XYZ c(0, 0, 0);
        for (const gp_Pnt& p : points) c += p.XYZ();
        c /= double(points.size());
        double m[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
        for (const gp_Pnt& p : points) {
            const gp_XYZ d = p.XYZ() - c;
            const double v[3] = {d.X(), d.Y(), d.Z()};
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 3; ++b) m[a][b] += v[a] * v[b];
        }
        double e[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int sweep = 0; sweep < 50; ++sweep)
            for (int p = 0; p < 2; ++p)
                for (int q = p + 1; q < 3; ++q) {
                    if (std::abs(m[p][q]) < 1e-18) continue;
                    const double theta = 0.5 * std::atan2(2 * m[p][q], m[q][q] - m[p][p]);
                    const double cs = std::cos(theta), sn = std::sin(theta);
                    for (int k = 0; k < 3; ++k) {
                        const double mkp = m[k][p], mkq = m[k][q];
                        m[k][p] = cs * mkp - sn * mkq;
                        m[k][q] = sn * mkp + cs * mkq;
                    }
                    for (int k = 0; k < 3; ++k) {
                        const double mpk = m[p][k], mqk = m[q][k];
                        m[p][k] = cs * mpk - sn * mqk;
                        m[q][k] = sn * mpk + cs * mqk;
                    }
                    for (int k = 0; k < 3; ++k) {
                        const double ekp = e[k][p], ekq = e[k][q];
                        e[k][p] = cs * ekp - sn * ekq;
                        e[k][q] = sn * ekp + cs * ekq;
                    }
                }
        int smallest = 0;
        for (int k = 1; k < 3; ++k)
            if (m[k][k] < m[smallest][smallest]) smallest = k;
        const int ax1 = (smallest + 1) % 3;
        const gp_Vec normal(e[0][smallest], e[1][smallest], e[2][smallest]), xdir(e[0][ax1], e[1][ax1], e[2][ax1]);
        const gp_Vec ydir = normal.Crossed(xdir);
        // In the plane's coordinates: (x, y) and the height h.
        std::vector<std::array<double, 3>> local;
        double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
        for (const gp_Pnt& p : points) {
            const gp_Vec d(gp_Pnt(c), p);
            const double x = d.Dot(xdir), y = d.Dot(ydir), h = d.Dot(normal);
            local.push_back({x, y, h});
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
        if (x1 - x0 < 1e-12 || y1 - y0 < 1e-12) return fail(error, "The points are on a line.");
        grid = std::clamp(grid, 4, 200);
        const int n = grid;
        // Heights at the grid's nodes: the points' near them weighted by the inverse squared distance (the nearest
        // cells' points: the cells about each node, wider while empty).
        std::vector<std::vector<int>> cells(size_t(n * n));
        auto cellOf = [&](double x, double y) {
            const int i = std::clamp(int((x - x0) / (x1 - x0) * n), 0, n - 1), j = std::clamp(int((y - y0) / (y1 - y0) * n), 0, n - 1);
            return i * n + j;
        };
        for (size_t k = 0; k < local.size(); ++k) cells[size_t(cellOf(local[k][0], local[k][1]))].push_back(int(k));
        TColgp_Array2OfPnt nodes(1, n + 1, 1, n + 1);
        for (int i = 0; i <= n; ++i)
            for (int j = 0; j <= n; ++j) {
                const double x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * j / n;
                // The points near the node (the cells about it, wider until there are enough), a quadratic
                // h = a + b dx + c dy + d dx^2 + e dx dy + f dy^2 fitted to them (weighted least squares): h = a.
                std::vector<int> near;
                for (int ring = 1; ring <= n && near.size() < 12; ++ring) {
                    near.clear();
                    for (int a = std::max(0, i - ring); a < std::min(n, i + ring); ++a)
                        for (int b = std::max(0, j - ring); b < std::min(n, j + ring); ++b)
                            for (int k : cells[size_t(a * n + b)]) near.push_back(k);
                }
                const double cell = std::max((x1 - x0), (y1 - y0)) / n;
                double ata[6][6] = {}, atb[6] = {};
                double sw = 0, sh = 0;
                for (int k : near) {
                    const double dx = local[size_t(k)][0] - x, dy = local[size_t(k)][1] - y, hz = local[size_t(k)][2];
                    const double r2 = (dx * dx + dy * dy) / (cell * cell);
                    const double w = std::exp(-r2 / 2);
                    const double row[6] = {1, dx, dy, dx * dx, dx * dy, dy * dy};
                    for (int a = 0; a < 6; ++a) {
                        atb[a] += w * row[a] * hz;
                        for (int b = 0; b < 6; ++b) ata[a][b] += w * row[a] * row[b];
                    }
                    const double wi = 1 / (dx * dx + dy * dy + 1e-18);
                    sw += wi;
                    sh += wi * hz;
                }
                double h = sw > 0 ? sh / sw : 0;  // (if the quadratic cannot be solved: the inverse distance mean)
                {
                    double A[6][7];
                    for (int a = 0; a < 6; ++a) {
                        for (int b = 0; b < 6; ++b) A[a][b] = ata[a][b] + (a == b ? 1e-12 : 0);
                        A[a][6] = atb[a];
                    }
                    // Points on every side of the node: the quadratic; otherwise (a border, a corner) a plane only (its
                    // extrapolation stays tame).
                    int left = 0, right = 0, below = 0, above = 0;
                    for (int k : near) {
                        const double dx = local[size_t(k)][0] - x, dy = local[size_t(k)][1] - y;
                        left += dx < 0, right += dx > 0, below += dy < 0, above += dy > 0;
                    }
                    const int unknowns = std::min({left, right, below, above}) >= 3 && near.size() >= 12 ? 6 : 3;
                    for (int a = unknowns; a < 6; ++a) {  // (the quadratic terms out: their rows and columns neutral)
                        for (int b = 0; b < 7; ++b) A[a][b] = 0;
                        for (int b = 0; b < 6; ++b) A[b][a] = 0;
                        A[a][a] = 1;
                    }
                    bool ok = near.size() >= size_t(unknowns);
                    for (int col = 0; col < 6 && ok; ++col) {
                        int pivot = col;
                        for (int r = col + 1; r < 6; ++r)
                            if (std::abs(A[r][col]) > std::abs(A[pivot][col])) pivot = r;
                        if (std::abs(A[pivot][col]) < 1e-14) {
                            ok = false;
                            break;
                        }
                        for (int c2 = 0; c2 < 7; ++c2) std::swap(A[col][c2], A[pivot][c2]);
                        for (int r = 0; r < 6; ++r) {
                            if (r == col) continue;
                            const double f = A[r][col] / A[col][col];
                            for (int c2 = col; c2 < 7; ++c2) A[r][c2] -= f * A[col][c2];
                        }
                    }
                    if (ok) h = A[0][6] / A[0][0];
                }
                nodes(i + 1, j + 1) = gp_Pnt(c + xdir.XYZ() * x + ydir.XYZ() * y + normal.XYZ() * h);
            }
        // Through the grid's nodes (already smoothed by their local fits): an interpolation, no wiggle between them;
        // the tolerance: an approximation instead when the nodes are many.
        GeomAPI_PointsToBSplineSurface fit;
        if (n <= 60) fit.Interpolate(nodes);
        else fit.Init(nodes, 3, 8, GeomAbs_C2, std::max(tolerance, 1e-9));
        if (!fit.IsDone()) return fail(error, "No surface could be fitted to these points.");
        const Handle(Geom_BSplineSurface) surface = fit.Surface();
        if (deviation) {
            double worst = 0;
            const size_t step = std::max<size_t>(1, points.size() / 2000);  // (a sample of the points)
            ShapeAnalysis_Surface sas(surface);  // (a robust projection: the nearest point, not a far local one)
            for (size_t k = 0; k < points.size(); k += step) {
                sas.ValueOfUV(points[k], 1e-9);
                worst = std::max(worst, sas.Gap());
            }
            *deviation = worst;
        }
        BRepBuilderAPI_MakeFace face(surface, 1e-7);
        if (!face.IsDone()) return fail(error, "The fitted face cannot be made.");
        return face.Face();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

TopoDS_Shape extendFace(const TopoDS_Shape& faceShape, const TopoDS_Shape& edgeShape, double length, int continuity,
                        QString* error) {
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return fail(error, "Click the face to extend.");
    TopExp_Explorer ex(edgeShape, TopAbs_EDGE);
    if (!ex.More()) return fail(error, "Click the edge of the side to extend.");
    if (length <= 0) return fail(error, "A length, please (more than 0).");
    try {
        const TopoDS_Face face = TopoDS::Face(faceShape);
        const TopoDS_Edge edge = TopoDS::Edge(ex.Current());
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        // Which side: where the edge's curve on the face lies (its middle nearest to u0, u1, v0 or v1).
        double f = 0, l = 0;
        const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(edge, face, f, l);
        if (pc.IsNull()) return fail(error, "The edge is not one of the face's.");
        const gp_Pnt2d mid = pc->Value((f + l) / 2);
        const double du = u1 - u0, dv = v1 - v0;
        const double sides[4] = {std::abs(mid.X() - u0) / du, std::abs(mid.X() - u1) / du, std::abs(mid.Y() - v0) / dv,
                                 std::abs(mid.Y() - v1) / dv};
        const int side = int(std::min_element(sides, sides + 4) - sides);
        TopLoc_Location location;
        const Handle(Geom_Surface) original = BRep_Tool::Surface(face, location);
        if (continuity == 0) {  // the same surface: its parameters widened by the length (its speed at the side's middle)
            const double uMid = side == 0 ? u0 : side == 1 ? u1 : (u0 + u1) / 2, vMid = side == 2 ? v0 : side == 3 ? v1 : (v0 + v1) / 2;
            gp_Pnt p;
            gp_Vec su, sv;
            original->D1(uMid, vMid, p, su, sv);
            const double speed = (side <= 1 ? su : sv).Magnitude();
            if (speed < 1e-15) return fail(error, "The surface does not move there.");
            const double d = length / speed;
            double a0 = u0, a1 = u1, b0 = v0, b1 = v1;
            (side == 0 ? a0 : side == 1 ? a1 : side == 2 ? b0 : b1) += (side == 0 || side == 2 ? -d : d);
            double s0, s1, t0, t1;
            original->Bounds(s0, s1, t0, t1);  // (not beyond what the surface has: a sphere's poles, a bounded surface)
            // A B-spline / Bezier surface already at its bound there (a fitted surface...): extended by its own shape
            // (continuity as high as it goes, C3) instead of not at all.
            Handle(Geom_Surface) basis = original;
            while (auto t = Handle(Geom_RectangularTrimmedSurface)::DownCast(basis)) basis = t->BasisSurface();
            const bool bounded = !Handle(Geom_BSplineSurface)::DownCast(basis).IsNull() || !Handle(Geom_BezierSurface)::DownCast(basis).IsNull();
            const double tol = 1e-9 * (1 + std::abs(d));
            const bool atBound = (side == 0 && !original->IsUPeriodic() && a0 < s0 - tol && u0 <= s0 + tol) ||
                                 (side == 1 && !original->IsUPeriodic() && a1 > s1 + tol && u1 >= s1 - tol) ||
                                 (side == 2 && !original->IsVPeriodic() && b0 < t0 - tol && v0 <= t0 + tol) ||
                                 (side == 3 && !original->IsVPeriodic() && b1 > t1 + tol && v1 >= t1 - tol);
            if (bounded && atBound) continuity = 3;
            else {
            if (!original->IsUPeriodic()) a0 = std::max(a0, s0), a1 = std::min(a1, s1);
            if (!original->IsVPeriodic()) b0 = std::max(b0, t0), b1 = std::min(b1, t1);
            BRepBuilderAPI_MakeFace made(original, a0, a1, b0, b1, 1e-7);
            if (!made.IsDone()) return fail(error, "The extended face cannot be made.");
            TopoDS_Shape result = made.Face().Moved(location);
            if (face.Orientation() == TopAbs_REVERSED) result.Reverse();
            return result;
            }
        }
        Handle(Geom_BSplineSurface) s = GeomConvert::SurfaceToBSplineSurface(new Geom_RectangularTrimmedSurface(original, u0, u1, v0, v1));
        if (s.IsNull()) return fail(error, "The face's surface cannot be made a B-spline.");
        s = Handle(Geom_BSplineSurface)::DownCast(s->Copy());
        if (!location.IsIdentity()) s->Transform(location.Transformation());
        Handle(Geom_BoundedSurface) bounded = s;
        GeomLib::ExtendSurfByLength(bounded, length, std::clamp(continuity, 1, 3), side <= 1, side == 1 || side == 3);
        if (bounded.IsNull()) return fail(error, "The surface cannot be extended.");
        BRepBuilderAPI_MakeFace made(bounded, 1e-7);
        if (!made.IsDone()) return fail(error, "The extended face cannot be made.");
        TopoDS_Shape result = made.Face();
        if (face.Orientation() == TopAbs_REVERSED) result.Reverse();
        return result;
    } catch (const Standard_Failure& f2) {
        return fail(error, QString("OpenCascade error: %1").arg(f2.GetMessageString()));
    }
}

TopoDS_Shape mergeEdgesIn(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& given, QString* error) {
    try {
        TopTools_IndexedMapOfShape all;
        TopExp::MapShapes(shape, TopAbs_EDGE, all);
        std::vector<TopoDS_Edge> edges;
        for (const TopoDS_Shape& g : given)
            for (TopExp_Explorer e(g, TopAbs_EDGE); e.More(); e.Next()) {
                const int i = all.FindIndex(e.Current());
                if (i == 0) return fail(error, "The edges must be the object's own.");
                const TopoDS_Edge edge = TopoDS::Edge(all(i));
                if (std::none_of(edges.begin(), edges.end(), [&](const TopoDS_Edge& x) { return x.IsSame(edge); }))
                    edges.push_back(edge);
            }
        if (edges.size() < 2) return fail(error, "Give two edges or more, joined end to end.");
        // The chain: its two ends, and the vertices between (on these edges only).
        TopTools_IndexedDataMapOfShapeListOfShape edgesOf;
        TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_VERTEX, TopAbs_EDGE, edgesOf);
        std::map<int, int> uses;  // vertex index -> how many of the given edges
        for (const TopoDS_Edge& e : edges) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(e, a, b);
            if (a.IsSame(b)) return fail(error, "A closed edge cannot be merged with others.");
            ++uses[edgesOf.FindIndex(a)];
            ++uses[edgesOf.FindIndex(b)];
        }
        std::vector<TopoDS_Vertex> ends;
        for (const auto& [index, n] : uses) {
            if (n == 1) ends.push_back(TopoDS::Vertex(edgesOf.FindKey(index)));
            else if (n > 2) return fail(error, "The edges are not one chain (a branch).");
            else if (edgesOf(index).Extent() != 2)
                return fail(error, "A vertex between these edges is on another edge too: it cannot go.");
        }
        if (ends.size() != 2) return fail(error, "The edges are not one open chain joined end to end.");
        // The merged curve, between the chain's own end vertices.
        std::vector<TopoDS_Shape> asShapes(edges.begin(), edges.end());
        const TopoDS_Shape joined = mergeEdges(asShapes, error);
        if (joined.IsNull()) return TopoDS_Shape();
        double f = 0, l = 0;
        const Handle(Geom_Curve) curve = BRep_Tool::Curve(TopoDS::Edge(joined), f, l);
        TopoDS_Vertex start = ends[0], end = ends[1];
        if (BRep_Tool::Pnt(start).Distance(curve->Value(f)) > BRep_Tool::Pnt(end).Distance(curve->Value(f))) std::swap(start, end);
        BRepBuilderAPI_MakeEdge make(curve, TopoDS::Vertex(start.Oriented(TopAbs_FORWARD)), TopoDS::Vertex(end.Oriented(TopAbs_FORWARD)), f, l);
        if (!make.IsDone()) return fail(error, "The merged edge cannot be made.");
        const TopoDS_Edge merged = make.Edge();
        // The first edge of the chain (the one at its start) replaced by it, the others removed.
        TopoDS_Edge first;
        for (const TopoDS_Edge& e : edges) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(e, a, b);
            if (a.IsSame(start) || b.IsSame(start)) first = e;
        }
        TopoDS_Vertex a, b;
        TopExp::Vertices(TopoDS::Edge(first.Oriented(TopAbs_FORWARD)), a, b);
        Handle(BRepTools_ReShape) reshape = new BRepTools_ReShape;
        reshape->Replace(first.Oriented(TopAbs_FORWARD), a.IsSame(start) ? merged : TopoDS::Edge(merged.Reversed()));
        for (const TopoDS_Edge& e : edges)
            if (!e.IsSame(first)) reshape->Remove(e);
        TopoDS_Shape result = reshape->Apply(shape);
        ShapeFix_Shape fix(result);  // (the merged edge's curves on the faces, the wires' order)
        fix.Perform();
        result = fix.Shape();
        if (result.IsNull() || !BRepCheck_Analyzer(result).IsValid())
            return fail(error, "The merged edge does not fit its faces (the shape would be broken).");
        return result;
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

bool liesOn(const TopoDS_Edge& edge, const TopoDS_Face& face, double tolerance) {
    for (TopExp_Explorer fe(face, TopAbs_EDGE); fe.More(); fe.Next())
        if (fe.Current().IsSame(edge)) return true;
    try {
        BRepAdaptor_Curve c(edge);
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(face);
        if (surface.IsNull()) return false;
        for (int k = 0; k <= 4; ++k) {
            const gp_Pnt p = c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 4);
            GeomAPI_ProjectPointOnSurf projector(p, surface);
            if (projector.NbPoints() == 0 || projector.LowerDistance() > tolerance) return false;
        }
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

TopoDS_Shape tangentFilling(const std::vector<TopoDS_Shape>& edgeShapes, const std::vector<TopoDS_Shape>& supports, QString* error,
                            QString* warning, const std::vector<double>& strengths) {
    std::vector<TopoDS_Edge> edges;
    std::vector<TopoDS_Shape> support;
    std::vector<double> strength;
    for (size_t i = 0; i < edgeShapes.size(); ++i)
        for (TopExp_Explorer e(edgeShapes[i], TopAbs_EDGE); e.More(); e.Next())
            if (!BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) {
                edges.push_back(TopoDS::Edge(e.Current()));
                support.push_back(i < supports.size() ? supports[i] : TopoDS_Shape());
                strength.push_back(i < strengths.size() ? std::clamp(strengths[i], 0.01, 100.0) : 1.0);
            }
    if (edges.empty()) return fail(error, "Give edges forming a closed contour.");
    try {
        Bnd_Box box;
        for (const TopoDS_Edge& e : edges) BRepBndLib::Add(e, box);
        const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
        const double tol = std::max(1e-7, 1e-6 * size);
        // The contour, in order (each edge oriented along it).
        Handle(TopTools_HSequenceOfShape) in = new TopTools_HSequenceOfShape, wires;
        for (const TopoDS_Edge& e : edges) in->Append(e);
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(in, 1e3 * tol, Standard_False, wires);
        if (wires.IsNull() || wires->Length() != 1 || !BRep_Tool::IsClosed(wires->Value(1)))
            return fail(error, "The edges do not form one closed contour.");
        // Its sides: a curve each (oriented along the contour) and its tangent face (null: none).
        // A side's pieces (its given edges): each with its tangency: a face (the new face leaves it along its tangent
        // plane) or an edge (the new face leaves along it), and the strength (how far the tangency pulls).
        struct Piece {
            Handle(Geom_BSplineCurve) curve;
            TopoDS_Face face;
            TopoDS_Edge along;
            double alongSign = 1;  // (the edge's way, towards its end at the contour and on)
            double strength = 1;
            bool tangent() const { return !face.IsNull() || !along.IsNull(); }
            bool sameAs(const Piece& o) const {
                return face.IsNull() == o.face.IsNull() && along.IsNull() == o.along.IsNull() &&
                       (face.IsNull() || face.IsSame(o.face)) && (along.IsNull() || along.IsSame(o.along)) &&
                       std::abs(strength - o.strength) < 1e-12;
            }
        };
        struct Side {
            Handle(Geom_BSplineCurve) curve;
            std::vector<Piece> pieces;
        };
        std::vector<Side> sides;
        for (BRepTools_WireExplorer w(TopoDS::Wire(wires->Value(1))); w.More(); w.Next()) {
            const TopoDS_Edge& e = w.Current();
            // Which given edge (the contour's are rebuilt copies): by its middle point.
            BRepAdaptor_Curve ce(e);
            const gp_Pnt mid = ce.Value((ce.FirstParameter() + ce.LastParameter()) / 2);
            int index = -1;
            double nearest = 1e300;
            for (size_t i = 0; i < edges.size(); ++i) {
                BRepAdaptor_Curve ci(edges[i]);
                const double d = ci.Value((ci.FirstParameter() + ci.LastParameter()) / 2).Distance(mid);
                if (d < nearest) {
                    nearest = d;
                    index = int(i);
                }
            }
            double f, l;
            Handle(Geom_Curve) curve = BRep_Tool::Curve(e, f, l);
            if (curve.IsNull()) return fail(error, "An edge has no 3D curve.");
            Handle(Geom_BSplineCurve) piece = GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(curve, f, l));
            if (e.Orientation() == TopAbs_REVERSED) piece->Reverse();
            Piece pc{piece};
            if (index >= 0 && nearest < 1e3 * tol && !support[size_t(index)].IsNull()) {
                const TopoDS_Shape& to = support[size_t(index)];
                if (to.ShapeType() == TopAbs_FACE) pc.face = TopoDS::Face(to);
                else if (to.ShapeType() == TopAbs_EDGE) {
                    pc.along = TopoDS::Edge(to);
                    double af, al;
                    Handle(Geom_Curve) ac = BRep_Tool::Curve(pc.along, af, al);
                    if (ac.IsNull()) pc.along.Nullify();
                    else {  // which end is at the contour: the new face goes on the edge's way past it (no fold back)
                        GeomAPI_ProjectPointOnCurve d0(ac->Value(af), piece), d1(ac->Value(al), piece);
                        const double e0 = d0.NbPoints() ? d0.LowerDistance() : 1e300, e1 = d1.NbPoints() ? d1.LowerDistance() : 1e300;
                        pc.alongSign = e0 <= e1 ? -1 : 1;
                    }
                }
                if (pc.tangent()) pc.strength = strength[size_t(index)];
            }
            sides.push_back(Side{piece, {pc}});
        }
        // More than 4: neighbours joined into one side (each piece keeps its own tangency), the same tangency first,
        // then the smoothest junction (no limit on the edges, nor on their tangent faces).
        auto endTangent = [](const Handle(Geom_BSplineCurve)& c, bool atEnd) {
            gp_Pnt p;
            gp_Vec d;
            c->D1(atEnd ? c->LastParameter() : c->FirstParameter(), p, d);
            return d;
        };
        while (sides.size() > 4) {
            size_t best = sides.size();
            double bestScore = 1e300;
            for (size_t k = 0; k < sides.size(); ++k) {
                const size_t next = (k + 1) % sides.size();
                const gp_Vec d1 = endTangent(sides[k].curve, true), d2 = endTangent(sides[next].curve, false);
                double score = d1.Magnitude() > 1e-15 && d2.Magnitude() > 1e-15 ? d1.Angle(d2) : M_PI;
                if (sides[k].pieces.size() == 1 && sides[next].pieces.size() == 1 && sides[k].pieces[0].sameAs(sides[next].pieces[0]))
                    score -= 10;  // (one tangency along both: one side)
                if (score < bestScore) {
                    bestScore = score;
                    best = k;
                }
            }
            const size_t next = (best + 1) % sides.size();
            GeomConvert_CompCurveToBSplineCurve chain(sides[best].curve);
            if (!chain.Add(sides[next].curve, 1e3 * tol)) return fail(error, "The contour's edges do not join.");
            sides[best].curve = chain.BSplineCurve();
            sides[best].pieces.insert(sides[best].pieces.end(), sides[next].pieces.begin(), sides[next].pieces.end());
            sides.erase(sides.begin() + long(next));
        }
        // Fewer than 4: the longest side cut in two, until there are 4 (with 3, OpenCascade loses the tangency).
        while (sides.size() < 4) {
            size_t longest = 0;
            double length = -1;
            for (size_t k = 0; k < sides.size(); ++k) {
                const double d = GCPnts_AbscissaPoint::Length(GeomAdaptor_Curve(sides[k].curve));
                if (d > length) {
                    length = d;
                    longest = k;
                }
            }
            const Handle(Geom_BSplineCurve)& c = sides[longest].curve;
            GCPnts_AbscissaPoint half(GeomAdaptor_Curve(c), length / 2, c->FirstParameter());
            const double t = half.IsDone() ? half.Parameter() : (c->FirstParameter() + c->LastParameter()) / 2;
            Handle(Geom_BSplineCurve) a = Handle(Geom_BSplineCurve)::DownCast(c->Copy());
            Handle(Geom_BSplineCurve) b = Handle(Geom_BSplineCurve)::DownCast(c->Copy());
            a->Segment(c->FirstParameter(), t);
            b->Segment(t, c->LastParameter());
            const std::vector<Piece> pieces = sides[longest].pieces;  // (found by distance: both halves keep them all)
            sides[longest] = Side{a, pieces};
            sides.insert(sides.begin() + long(longest) + 1, Side{b, pieces});
        }
        // A bicubic Hermite Coons patch on the four sides (bottom, right, top, left: the contour's order), its
        // cross derivative along a tangent side imposed: in the side face's tangent plane, square to the edge,
        // going on from the face, as long as the strength times the patch's width (1: a natural shape; more: fuller;
        // less: flatter). Untangent sides: an ordinary Coons patch's. (OpenCascade's GeomFill_ConstrainedFilling
        // projects a flat Coons patch's derivative onto the tangent plane: square to it, as on a cylinder's rim
        // under a dome, nothing was left: no tangency at all, whatever the strength.)
        if (sides.size() != 4) return fail(error, "The contour must give four sides.");
        auto at = [&](int k, double t) {  // side k at t (0..1 along the contour)
            const Handle(Geom_BSplineCurve)& c = sides[size_t(k)].curve;
            return c->Value(c->FirstParameter() + (c->LastParameter() - c->FirstParameter()) * t);
        };
        // The patch's boundary curves: B(u) = bottom, T(u) = top (reversed), L(v) = left (reversed), R(v) = right.
        auto B = [&](double u) { return at(0, u); };
        auto R = [&](double v) { return at(1, v); };
        auto T = [&](double u) { return at(2, 1 - u); };
        auto L = [&](double v) { return at(3, 1 - v); };
        // The way the new face leaves side k at t (a unit vector square to the edge: in the tangent face's plane,
        // away from it; or along the tangent edge), and that piece's strength; false: no tangency there.
        auto away = [&](int k, double t, gp_Vec& w, double& pull) {
            const Side& side = sides[size_t(k)];
            const Handle(Geom_BSplineCurve)& c = side.curve;
            const double u = c->FirstParameter() + (c->LastParameter() - c->FirstParameter()) * t;
            gp_Pnt p;
            gp_Vec tangent;
            c->D1(u, p, tangent);
            if (tangent.Magnitude() < 1e-15) return false;
            const Piece* piece = &side.pieces.front();
            if (side.pieces.size() > 1) {  // the piece there: the nearest
                double nearest = 1e300;
                for (const Piece& pc : side.pieces) {
                    GeomAPI_ProjectPointOnCurve on(p, pc.curve);
                    if (on.NbPoints() && on.LowerDistance() < nearest) {
                        nearest = on.LowerDistance();
                        piece = &pc;
                    }
                }
            }
            if (!piece->tangent()) return false;
            pull = piece->strength;
            const gp_Vec unit = tangent.Normalized();
            if (!piece->along.IsNull()) {
                double af, al;
                Handle(Geom_Curve) ac = BRep_Tool::Curve(piece->along, af, al);
                GeomAPI_ProjectPointOnCurve on(p, ac, af, al);
                if (on.NbPoints() == 0) return false;
                gp_Pnt q;
                gp_Vec d;
                ac->D1(on.LowerDistanceParameter(), q, d);
                w = (d - unit * d.Dot(unit)) * piece->alongSign;
                if (w.Magnitude() < 1e-12) return false;
                w.Normalize();
                return true;
            }
            BRepAdaptor_Surface s(piece->face);
            GeomAPI_ProjectPointOnSurf on(p, BRep_Tool::Surface(piece->face));
            if (on.NbPoints() == 0) return false;
            double fu = 0, fv = 0;
            on.LowerDistanceParameters(fu, fv);
            BRepLProp_SLProps props(s, fu, fv, 1, 1e-9);
            if (!props.IsNormalDefined()) return false;
            w = gp_Vec(props.Normal()).Crossed(tangent);
            if (w.Magnitude() < 1e-15) return false;
            w.Normalize();
            // Away from the face: a small step that way must leave it.
            gp_Pnt q;
            gp_Vec du, dv;
            s.D1(fu, fv, q, du, dv);
            const double a11 = du.Dot(du), a12 = du.Dot(dv), a22 = dv.Dot(dv), det = a11 * a22 - a12 * a12;
            if (std::abs(det) > 1e-18) {
                const double b1 = w.Dot(du), b2 = w.Dot(dv);
                const double x = (b1 * a22 - b2 * a12) / det, y = (a11 * b2 - a12 * b1) / det, len = std::sqrt(x * x + y * y);
                BRepTopAdaptor_FClass2d inside(piece->face, 1e-7);
                const double e = 1e-3 * std::max(s.LastUParameter() - s.FirstUParameter(), 1e-9);
                if (len > 1e-18 && inside.Perform(gp_Pnt2d(fu + x / len * e, fv + y / len * e)) == TopAbs_IN) w.Reverse();
            }
            return true;
        };
        const double width = 0.5 * (B(0.5).Distance(T(0.5)) + L(0.5).Distance(R(0.5)));
        // The curves' derivatives (t: 0..1 along the patch's u / v).
        auto dSide = [&](int k, double t) {
            const Handle(Geom_BSplineCurve)& c = sides[size_t(k)].curve;
            const double span = c->LastParameter() - c->FirstParameter();
            gp_Pnt p;
            gp_Vec d;
            c->D1(c->FirstParameter() + span * t, p, d);
            return d * span;
        };
        auto dB = [&](double u) { return dSide(0, u); };
        auto dR = [&](double v) { return dSide(1, v); };
        auto dT = [&](double u) { return -dSide(2, 1 - u); };
        auto dL = [&](double v) { return -dSide(3, 1 - v); };
        // A cross derivative along a side: at its ends the neighbours' tangents (the corners must agree), in between
        // brought into the side face's tangent plane and pushed by the imposed direction times the strength (a bump
        // 16 t^2 (1 - t)^2: 1 in the middle, 0 with no slope at the ends); no face: the ordinary Coons derivative.
        auto cross = [&](int k, double t, double sideT, const gp_Vec& atStart, const gp_Vec& atEnd, const gp_Vec& plain,
                         bool outward) {
            const gp_Vec ends = atStart * (1 - t) + atEnd * t;
            const double bump = 16 * t * t * (1 - t) * (1 - t);
            gp_Vec w;
            double pull = 1;
            if (!away(k, sideT, w, pull)) return ends + (plain - ends) * bump;
            gp_Vec tangent = dSide(k, sideT);
            if (tangent.Magnitude() > 1e-15) tangent.Normalize();
            const gp_Vec inPlane = tangent * ends.Dot(tangent) + w * ends.Dot(w);  // (the tangency kept everywhere)
            return inPlane + (outward ? -w : w) * (pull * width * bump);
        };
        const gp_Vec dL0 = dL(0), dR0 = dR(0), dL1 = dL(1), dR1 = dR(1), dB0 = dB(0), dT0 = dT(0), dB1 = dB(1), dT1 = dT(1);
        auto Sv0 = [&](double u) { return cross(0, u, u, dL0, dR0, gp_Vec(B(u), T(u)), false); };
        auto Sv1 = [&](double u) { return cross(2, u, 1 - u, dL1, dR1, gp_Vec(B(u), T(u)), true); };
        auto Su0 = [&](double v) { return cross(3, v, 1 - v, dB0, dT0, gp_Vec(L(v), R(v)), false); };
        auto Su1 = [&](double v) { return cross(1, v, v, dB1, dT1, gp_Vec(L(v), R(v)), true); };
        auto h0 = [](double t) { return 2 * t * t * t - 3 * t * t + 1; };
        auto h1 = [](double t) { return -2 * t * t * t + 3 * t * t; };
        auto g0 = [](double t) { return t * t * t - 2 * t * t + t; };
        auto g1 = [](double t) { return t * t * t - t * t; };
        const gp_XYZ P00 = B(0).XYZ(), P10 = B(1).XYZ(), P01 = T(0).XYZ(), P11 = T(1).XYZ();
        // At the corners: dS/du from the bottom / top curves, dS/dv from the left / right ones (no twist).
        const gp_XYZ Su00 = dB(0).XYZ(), Su10 = dB(1).XYZ(), Su01 = dT(0).XYZ(), Su11 = dT(1).XYZ();
        const gp_XYZ Sv00 = dL(0).XYZ(), Sv01 = dL(1).XYZ(), Sv10 = dR(0).XYZ(), Sv11 = dR(1).XYZ();
        // The twists d2S/du dv at the corners, Gregory's way: each side's own cross field slope at the corner, mixed
        // by the distances to the two sides (on a side: exactly its own), so that the patch's cross derivative along
        // each side is the imposed one even where the sides' fields disagree at a corner (one mean twist lost the
        // tangency, more so with a small strength).
        const double h = 1e-4;
        auto slope = [h](const std::function<gp_Vec(double)>& f, double t) {
            return t < 0.5 ? (f(t + h) - f(t)) / h : (f(t) - f(t - h)) / h;
        };
        const std::function<gp_Vec(double)> fSu0 = Su0, fSu1 = Su1, fSv0 = Sv0, fSv1 = Sv1;
        // (E_h: along the side v = corner's v, from Su; E_v: along the side u = corner's u, from Sv.)
        const gp_XYZ Eh00 = slope(fSu0, 0).XYZ(), Ev00 = slope(fSv0, 0).XYZ(), Eh01 = slope(fSu0, 1).XYZ(), Ev01 = slope(fSv1, 0).XYZ(),
                     Eh10 = slope(fSu1, 0).XYZ(), Ev10 = slope(fSv0, 1).XYZ(), Eh11 = slope(fSu1, 1).XYZ(), Ev11 = slope(fSv1, 1).XYZ();
        auto gregory = [](double a, double b, const gp_XYZ& eh, const gp_XYZ& ev) {  // a, b: distances in u, v
            return a + b < 1e-12 ? (eh + ev) / 2 : (eh * a + ev * b) / (a + b);
        };
        const int n = 49;
        // The sides and their cross fields at the grid's parameters, once.
        std::vector<gp_XYZ> cB(n), cT(n), cL(n), cR(n), cSu0(n), cSu1(n), cSv0(n), cSv1(n);
        for (int i = 0; i < n; ++i) {
            const double t = double(i) / (n - 1);
            cB[size_t(i)] = B(t).XYZ();
            cT[size_t(i)] = T(t).XYZ();
            cL[size_t(i)] = L(t).XYZ();
            cR[size_t(i)] = R(t).XYZ();
            cSu0[size_t(i)] = Su0(t).XYZ();
            cSu1[size_t(i)] = Su1(t).XYZ();
            cSv0[size_t(i)] = Sv0(t).XYZ();
            cSv1[size_t(i)] = Sv1(t).XYZ();
        }
        TColgp_Array2OfPnt grid(1, n, 1, n);
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                const double u = double(i) / (n - 1), v = double(j) / (n - 1);
                const double hu[4] = {h0(u), h1(u), g0(u), g1(u)}, hv[4] = {h0(v), h1(v), g0(v), g1(v)};
                const size_t I = size_t(i), J = size_t(j);
                const gp_XYZ Lu = cL[J] * hu[0] + cR[J] * hu[1] + cSu0[J] * hu[2] + cSu1[J] * hu[3];
                const gp_XYZ Lv = cB[I] * hv[0] + cT[I] * hv[1] + cSv0[I] * hv[2] + cSv1[I] * hv[3];
                // The tensor part: corners, their cross derivatives, no twist.
                const gp_XYZ W00 = gregory(u, v, Eh00, Ev00), W01 = gregory(u, 1 - v, Eh01, Ev01),
                             W10 = gregory(1 - u, v, Eh10, Ev10), W11 = gregory(1 - u, 1 - v, Eh11, Ev11);
                const gp_XYZ M[4][4] = {{P00, P01, Sv00, Sv01}, {P10, P11, Sv10, Sv11}, {Su00, Su01, W00, W01},
                                        {Su10, Su11, W10, W11}};
                gp_XYZ Luv;
                for (int a2 = 0; a2 < 4; ++a2)
                    for (int b2 = 0; b2 < 4; ++b2) Luv += M[a2][b2] * (hu[a2] * hv[b2]);
                grid(i + 1, j + 1) = gp_Pnt(Lu + Lv - Luv);
            }
        GeomAPI_PointsToBSplineSurface fit;
        // Through every point, at the patch's own uniform parameters (chord lengths made it wave where the face
        // rises slowly: a small strength).
        fit.Interpolate(grid, Approx_IsoParametric);
        if (!fit.IsDone()) return fail(error, "The face cannot be made.");
        const Handle(Geom_BSplineSurface) surface = fit.Surface();
        if (surface.IsNull()) return fail(error, "The face cannot be made.");
        BRepBuilderAPI_MakeFace face(surface, tol);
        if (!face.IsDone()) return fail(error, "The face cannot be made.");
        // Tangent indeed? The angle between the normals at the middle of each piece tangent to a face.
        double worst = 0;
        for (const Side& side : sides)
          for (const Piece& piece : side.pieces) {
            if (piece.face.IsNull()) continue;
            const gp_Pnt p = piece.curve->Value((piece.curve->FirstParameter() + piece.curve->LastParameter()) / 2);
            GeomAPI_ProjectPointOnSurf onNew(p, surface), onOld(p, BRep_Tool::Surface(piece.face));
            if (onNew.NbPoints() == 0 || onOld.NbPoints() == 0) continue;
            double u = 0, v = 0, a = 0, b = 0;
            onNew.LowerDistanceParameters(u, v);
            onOld.LowerDistanceParameters(a, b);
            GeomLProp_SLProps n1(surface, u, v, 1, 1e-9), n2(BRep_Tool::Surface(piece.face), a, b, 1, 1e-9);
            if (!n1.IsNormalDefined() || !n2.IsNormalDefined()) continue;
            const double angle = n1.Normal().Angle(n2.Normal());
            worst = std::max(worst, std::min(angle, M_PI - angle));
        }
        if (warning && worst > M_PI / 180)
            *warning = QString("Not tangent (%1 degrees off): the contour must leave each tangent face along its tangent "
                               "plane at the corners.").arg(worst * 180 / M_PI, 0, 'f', 1);
        return face.Face();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

TopoDS_Shape boundary(const TopoDS_Shape& shape, QString* error) {
    try {
        TopoDS_Compound pieces;
        BRep_Builder builder;
        builder.MakeCompound(pieces);
        if (TopExp_Explorer(shape, TopAbs_SOLID).More()) {
            TopTools_IndexedDataMapOfShapeListOfShape solidsOf;
            TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_FACE, TopAbs_SOLID, solidsOf);
            std::vector<TopoDS_Shape> faces;
            for (int i = 1; i <= solidsOf.Extent(); ++i)
                if (solidsOf(i).Extent() == 1) faces.push_back(solidsOf.FindKey(i));
            if (faces.empty()) return fail(error, "No boundary: every face is shared by two solids.");
            return simplest(make(PrimKind::Shell, faces, error));
        }
        if (TopExp_Explorer(shape, TopAbs_FACE).More()) {
            TopTools_IndexedDataMapOfShapeListOfShape facesOf;
            TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_EDGE, TopAbs_FACE, facesOf);
            Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape();
            for (int i = 1; i <= facesOf.Extent(); ++i) {
                const TopoDS_Edge& e = TopoDS::Edge(facesOf.FindKey(i));
                if (facesOf(i).Extent() != 1 || BRep_Tool::Degenerated(e)) continue;
                if (BRep_Tool::IsClosed(e, TopoDS::Face(facesOf(i).First()))) continue;  // a seam: inside the face
                edges->Append(e);
            }
            if (edges->IsEmpty()) return fail(error, "No boundary: the faces are closed.");
            Handle(TopTools_HSequenceOfShape) wires;
            ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-7, Standard_False, wires);
            for (int i = 1; i <= wires->Length(); ++i) builder.Add(pieces, wires->Value(i));
            return simplest(pieces);
        }
        // Edges: the vertices where one edge end only meets (a closed edge counts twice).
        std::map<int, int> ends;
        TopTools_IndexedMapOfShape vertices;
        for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(TopoDS::Edge(ex.Current()), a, b);
            for (const TopoDS_Vertex& v : {a, b})
                if (!v.IsNull()) ++ends[vertices.Add(v)];
        }
        bool any = false;
        for (const auto& [i, n] : ends)
            if (n == 1) {
                builder.Add(pieces, vertices(i));
                any = true;
            }
        if (!any) return fail(error, vertices.IsEmpty() ? "No boundary: no edges." : "No boundary: the edges are closed.");
        return simplest(pieces);
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

TopoDS_Shape reverse(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges,
                     const std::vector<TopoDS_Shape>& faces, int* kept, TopTools_DataMapOfShapeShape* history) {
    if (kept) *kept = 0;
    TopTools_IndexedDataMapOfShapeListOfShape facesOf, solidsOf;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, facesOf);
    TopExp::MapShapesAndAncestors(shape, TopAbs_FACE, TopAbs_SOLID, solidsOf);
    TopTools_MapOfShape targets, seen;  // (orientation ignored)
    for (const TopoDS_Shape& e : edges) targets.Add(e);
    for (const TopoDS_Shape& f : faces) {  // a face of a solid: the solid gives its side
        if (!seen.Add(f)) continue;
        const int i = solidsOf.FindIndex(f);
        if (i > 0 && !solidsOf(i).IsEmpty()) {
            if (kept) ++*kept;
            continue;
        }
        targets.Add(f);
    }
    if (targets.IsEmpty()) return shape;
    // An edge's own sense is its curve's: a reversed edge is a new edge on the reversed curve, between
    // the same vertices (shared edges stay shared: one new edge each).
    TopTools_DataMapOfShapeShape newEdges;
    auto reversedEdge = [&](const TopoDS_Edge& e) -> TopoDS_Edge {
        if (newEdges.IsBound(e)) return TopoDS::Edge(newEdges(e));
        const TopoDS_Edge fe = TopoDS::Edge(e.Oriented(TopAbs_FORWARD));
        double first = 0, last = 0;
        Handle(Geom_Curve) curve = BRep_Tool::Curve(fe, first, last);  // (located: a copy if moved)
        TopoDS_Vertex v1, v2;
        TopExp::Vertices(fe, v1, v2);
        Handle(Geom_Curve) back = curve->Reversed();
        BRepBuilderAPI_MakeEdge make(back, TopoDS::Vertex(v2.Oriented(TopAbs_FORWARD)),
                                     TopoDS::Vertex(v1.Oriented(TopAbs_FORWARD)), curve->ReversedParameter(last),
                                     curve->ReversedParameter(first));
        if (!make.IsDone()) return TopoDS::Edge(fe.Reversed());
        const TopoDS_Edge made = make.Edge();
        // Its curves on the faces using it: the old ones reversed (on a seam, the two swapped: the side
        // used forward is now used reversed), then put on the 3D curve's parameters.
        const int i = facesOf.FindIndex(e);
        if (i > 0) {
            BRep_Builder builder;
            const double tolerance = BRep_Tool::Tolerance(fe);
            TopTools_MapOfShape done;
            for (const TopoDS_Shape& face : facesOf(i)) {
                if (!done.Add(face)) continue;
                const TopoDS_Face f = TopoDS::Face(face.Oriented(TopAbs_FORWARD));
                double f1 = 0, l1 = 0, f2 = 0, l2 = 0;
                Handle(Geom2d_Curve) c1 = BRep_Tool::CurveOnSurface(fe, f, f1, l1);
                if (c1.IsNull()) continue;  // (a plane's computed on demand)
                Handle(Geom2d_Curve) r1 = c1->Reversed();
                if (BRep_Tool::IsClosed(fe, f)) {
                    Handle(Geom2d_Curve) c2 =
                        BRep_Tool::CurveOnSurface(TopoDS::Edge(fe.Oriented(TopAbs_REVERSED)), f, f2, l2);
                    builder.UpdateEdge(made, c2->Reversed(), r1, f, tolerance);
                } else {
                    builder.UpdateEdge(made, r1, f, tolerance);
                }
                builder.Range(made, f, c1->ReversedParameter(l1), c1->ReversedParameter(f1));
            }
            builder.SameRange(made, Standard_False);
            builder.SameParameter(made, Standard_False);
            BRepLib::SameParameter(made, tolerance);
        }
        newEdges.Bind(e, made);
        return made;
    };
    // Rebuilt from the top: every container holding a target copied, the target used the other way.
    // In a wire, a reversed edge is used the other way too, so the wire still runs from end to end.
    // Each sub-shape changed: what it became (its first use).
    auto changed = [&](const TopoDS_Shape& s, const TopoDS_Shape& r) {
        if (history && !history->IsBound(s)) history->Bind(s, r);
        return r;
    };
    std::function<TopoDS_Shape(const TopoDS_Shape&, bool)> rebuild = [&](const TopoDS_Shape& s,
                                                                        bool inWire) -> TopoDS_Shape {
        if (targets.Contains(s) && s.ShapeType() == TopAbs_EDGE) {
            const TopoDS_Edge made = reversedEdge(TopoDS::Edge(s));
            const TopAbs_Orientation o = inWire ? TopAbs::Reverse(s.Orientation()) : s.Orientation();
            return changed(s, made.Oriented(o));
        }
        if (s.ShapeType() == TopAbs_VERTEX || s.ShapeType() == TopAbs_EDGE) return s;
        bool any = false;
        for (const TopAbs_ShapeEnum type : {TopAbs_FACE, TopAbs_EDGE})
            for (TopExp_Explorer ex(s, type); ex.More() && !any; ex.Next())
                any = !ex.Current().IsSame(s) && targets.Contains(ex.Current());
        if (!any) return targets.Contains(s) ? changed(s, s.Reversed()) : s;
        // Filled forward and unmoved (Add would compose the children with the copy's orientation and
        // location), then given the original's.
        TopoDS_Shape copy = s.EmptyCopied();
        copy.Orientation(TopAbs_FORWARD);
        copy.Location(TopLoc_Location());
        BRep_Builder builder;
        for (TopoDS_Iterator it(s, Standard_False, Standard_False); it.More(); it.Next())
            builder.Add(copy, rebuild(it.Value(), s.ShapeType() == TopAbs_WIRE));
        copy.Closed(s.Closed());
        copy.Location(s.Location());
        copy.Orientation(s.Orientation());
        return changed(s, targets.Contains(s) ? copy.Reversed() : copy);  // (a face reversed and its edges too)
    };
    return rebuild(shape, false);
}

namespace {
/// One wire swept along a straight spine (from `from`, along `vector`), turning by `angle` (radians)
/// about the spine at a constant rate (auxiliary helix), scaled linearly from 1 to `scale`.
TopoDS_Shape twistedWire(const TopoDS_Wire& wire, const gp_Pnt& from, const gp_Vec& vector, double angle, double scale,
                         bool solid, QString* error) {
    const double height = vector.Magnitude();
    const TopoDS_Edge line = BRepBuilderAPI_MakeEdge(from, from.Translated(vector)).Edge();
    BRepOffsetAPI_MakePipeShell pipe(BRepBuilderAPI_MakeWire(line).Wire());
    if (std::abs(angle) > 1e-12) {
        // The auxiliary helix on a cylinder of radius 1 about the spine: the angle reached at the end.
        const gp_Ax3 frame(from, gp_Dir(vector));
        Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(frame, 1.0);
        Handle(Geom2d_Line) line2d = new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(angle, height));
        TopoDS_Edge helix = BRepBuilderAPI_MakeEdge(line2d, cylinder, 0, std::hypot(angle, height)).Edge();
        BRepLib::BuildCurves3d(helix);
        pipe.SetMode(BRepBuilderAPI_MakeWire(helix).Wire(), Standard_False, BRepFill_NoContact);
    } else {
        pipe.SetMode(gp_Dir(vector).IsParallel(gp::DZ(), 1e-9) ? gp_Dir(1, 0, 0) : gp_Dir(0, 0, 1));  // a fixed binormal
    }
    if (std::abs(scale - 1) > 1e-12) {
        Handle(Law_Linear) law = new Law_Linear();
        law->Set(0, 1.0, height, scale);  // along the spine's parameter (its length)
        pipe.SetLaw(wire, law, Standard_False, Standard_False);
    } else {
        pipe.Add(wire, Standard_False, Standard_False);
    }
    pipe.Build(progress());
    if (!pipe.IsDone()) {
        fail(error, "The turning extrusion failed.");
        return TopoDS_Shape();
    }
    if (solid && !pipe.MakeSolid()) {
        fail(error, "The turning extrusion could not be closed into a solid.");
        return TopoDS_Shape();
    }
    return pipe.Shape();
}
}  // namespace

TopoDS_Shape twistedExtrusion(const TopoDS_Shape& shape, const gp_Vec& vector, double angleDeg, double endScale,
                              QString* error, bool bothSides) {
    const double length = vector.Magnitude();
    if (length < kTolerance) return fail(error, "An extrusion of length 0 makes no shape.");
    const double startScale = bothSides ? 2 - endScale : 1.0;
    if (endScale <= 0 || startScale <= 0) return fail(error, "The scale makes a section vanish (factor 0 or less).");
    try {
        const gp_Pnt center = centerOf({shape});
        double angle = angleDeg * M_PI / 180;
        TopoDS_Shape base = shape;
        gp_Vec along = vector;
        double scale = endScale;
        if (bothSides) {  // from the other side: moved back, turned back, scaled to the start factor
            gp_Trsf back, turn, shrink;
            back.SetTranslation(vector.Reversed());
            turn.SetRotation(gp_Ax1(center, gp_Dir(vector)), -angle);
            shrink.SetScale(center, startScale);
            base = BRepBuilderAPI_Transform(shape, back * turn * shrink, Standard_True).Shape();
            along = vector * 2;
            angle *= 2;
            scale = endScale / startScale;
        }
        const gp_Pnt from = bothSides ? center.Translated(vector.Reversed()) : center;
        std::vector<TopoDS_Shape> pieces;
        if (TopExp_Explorer(base, TopAbs_FACE).More()) {
            if (TopExp_Explorer(base, TopAbs_SOLID).More() || TopExp_Explorer(base, TopAbs_SHELL).More())
                return fail(error, "Turning extrusion: edges, wires and faces only.");
            for (TopExp_Explorer fx(base, TopAbs_FACE); fx.More(); fx.Next()) {
                const TopoDS_Face face = TopoDS::Face(fx.Current());
                const TopoDS_Wire outer = BRepTools::OuterWire(face);
                TopoDS_Shape solid = twistedWire(outer, from, along, angle, scale, true, error);
                if (solid.IsNull()) return TopoDS_Shape();
                for (TopExp_Explorer wx(face, TopAbs_WIRE); wx.More(); wx.Next()) {  // holes cut out
                    if (wx.Current().IsSame(outer)) continue;
                    const TopoDS_Shape hole = twistedWire(TopoDS::Wire(wx.Current()), from, along, angle, scale, true, error);
                    if (hole.IsNull()) return TopoDS_Shape();
                    solid = BRepAlgoAPI_Cut(solid, hole).Shape();
                }
                pieces.push_back(solid);
            }
        } else {
            const TopoDS_Wire wire = wireOf(base);
            if (wire.IsNull()) return fail(error, "Turning extrusion: edges, wires and faces only.");
            const TopoDS_Shape surface = twistedWire(wire, from, along, angle, scale, false, error);
            if (surface.IsNull()) return TopoDS_Shape();
            pieces.push_back(surface);
        }
        return piecesOf(pieces);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

namespace {
/// A wire swept along a spine (a wire), scaled by `law` (null: not), its trihedron guided by `auxiliary`
/// (null: corrected Frenet).
TopoDS_Shape pipeWire(const TopoDS_Wire& wire, const TopoDS_Wire& spine, const TopoDS_Wire& auxiliary,
                      const Handle(Law_Function)& law, bool solid) {
    BRepOffsetAPI_MakePipeShell pipe(spine);
    if (!auxiliary.IsNull()) pipe.SetMode(auxiliary, Standard_False, BRepFill_NoContact);
    if (!law.IsNull()) pipe.SetLaw(wire, law, Standard_False, Standard_False);
    else pipe.Add(wire, Standard_False, Standard_False);
    pipe.Build(progress());
    if (!pipe.IsDone()) return TopoDS_Shape();
    if (solid && !pipe.MakeSolid()) return TopoDS_Shape();
    return pipe.Shape();
}
}  // namespace

TopoDS_Shape scaledRevolution(const TopoDS_Shape& shape, const TopoDS_Shape& axis, double angleDeg, double endScale,
                              double turnDeg, QString* error, bool bothSides) {
    if (axis.IsNull() || axis.ShapeType() != TopAbs_EDGE) return fail(error, "The axis must be an edge.");
    if (std::abs(angleDeg) < 1e-9) return fail(error, "A revolution of 0° makes no shape.");
    const double startScale = bothSides ? 2 - endScale : 1.0;
    if (endScale <= 0 || startScale <= 0) return fail(error, "The scale makes a section vanish (factor 0 or less).");
    try {
        BRepAdaptor_Curve curve(TopoDS::Edge(axis));
        if (curve.GetType() != GeomAbs_Line) return fail(error, "The axis must be a straight edge.");
        TopoDS_Vertex first, last;
        TopExp::Vertices(TopoDS::Edge(axis), first, last, Standard_True);
        const gp_Pnt a = BRep_Tool::Pnt(first), b = BRep_Tool::Pnt(last);
        if (a.Distance(b) < kTolerance) return fail(error, "The axis has no length.");
        gp_Vec direction(a, b);
        if (angleDeg < 0) direction.Reverse();
        const gp_Ax1 ax(a, gp_Dir(direction));
        double angle = std::abs(angleDeg) * M_PI / 180;
        double turn = turnDeg * M_PI / 180;
        double scale = endScale;
        TopoDS_Shape base = shape;
        gp_Pnt center = centerOf({shape});
        if (bothSides) {  // from the shape turned back, twice the angle (and the turning), scaled from the start factor
            gp_Trsf back, shrink;
            back.SetRotation(ax, -angle);
            shrink.SetScale(center, startScale);
            base = BRepBuilderAPI_Transform(shape, back * shrink, Standard_True).Shape();
            center = center.Transformed(back);
            angle *= 2;
            scale = endScale / startScale;
        }
        // The spine: the arc the section's center describes about the axis.
        const gp_Vec d(ax.Direction());
        const gp_Pnt foot = ax.Location().Translated(d * gp_Vec(ax.Location(), center).Dot(d));
        const double radius = foot.Distance(center);
        if (radius < kTolerance) return fail(error, "The shapes' center is on the axis: no scale nor turning there.");
        const gp_Circ circle(gp_Ax2(foot, ax.Direction(), gp_Dir(gp_Vec(foot, center))), radius);
        if (angle > 2 * M_PI - 1e-9 && std::abs(turn) > 1e-12) {
            // A whole turn with a turning (OpenCascade refuses a closed spine then): two halves, the
            // second one starting from the first one's last section, fused.
            const double half = angle / 2, mid = 1 + (scale - 1) / 2;  // the scale halfway (linear)
            const double degrees = half * 180 / M_PI * (angleDeg < 0 ? -1 : 1);
            const TopoDS_Shape first = scaledRevolution(base, axis, degrees, mid, turnDeg / 2, error);
            if (first.IsNull()) return TopoDS_Shape();
            // The first half's last section: the base scaled to mid about its center, turned about the
            // spine's tangent there by half the turning, then carried half a turn about the axis.
            const gp_Vec radial(foot, center);
            const gp_Dir tangent(radial.Crossed(d));  // (the turning goes from the radial direction to the axis')
            gp_Trsf grow, spin, carry;
            grow.SetScale(center, mid);
            spin.SetRotation(gp_Ax1(center, tangent), turn / 2);
            carry.SetRotation(ax, half);
            const TopoDS_Shape next = BRepBuilderAPI_Transform(base, carry * spin * grow, Standard_True).Shape();
            const TopoDS_Shape second = scaledRevolution(next, axis, degrees, scale / mid, turnDeg / 2, error);
            if (second.IsNull()) return TopoDS_Shape();
            BRepAlgoAPI_Fuse fuse(first, second);
            if (!fuse.IsDone()) return fail(error, "The two halves of the turn could not be joined.");
            return fuse.Shape();
        }
        const TopoDS_Wire spine = BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(circle, 0, angle).Edge()).Wire();
        if (angle > 2 * M_PI + 1e-9) return fail(error, "With a scale or a turning: at most one turn (360°).");
        // The turning: a curve wound about the arc (the section's own X direction follows it).
        TopoDS_Wire auxiliary;
        if (std::abs(turn) > 1e-12) {
            const int n = std::max(64, int(std::ceil(std::abs(turn) / (M_PI / 32)) + angle / (M_PI / 64)));
            TColgp_Array1OfPnt points(1, n + 1);
            const double eps = 0.25 * radius;
            for (int k = 0; k <= n; ++k) {
                const double t = angle * k / n, phi = turn * k / n;
                const gp_Pnt p = ElCLib::Value(t, circle);
                const gp_Vec out(foot, p);                                     // radial, in the plane
                const gp_Vec radial = out.Normalized();
                const gp_Vec axial = d;
                points.SetValue(k + 1, p.Translated(radial * (eps * std::cos(phi)) + axial * (eps * std::sin(phi))));
            }
            GeomAPI_PointsToBSpline approx(points, 3, 8, GeomAbs_C2, 1e-7 * radius);
            if (!approx.IsDone()) return fail(error, "The turning could not be made.");
            auxiliary = BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(approx.Curve()).Edge()).Wire();
        }
        Handle(Law_Function) law;
        if (std::abs(scale - 1) > 1e-12) {
            Handle(Law_Linear) linear = new Law_Linear();
            linear->Set(0, 1.0, angle, scale);  // along the arc's parameter (its angle)
            law = linear;
        }
        std::vector<TopoDS_Shape> pieces;
        if (TopExp_Explorer(base, TopAbs_FACE).More()) {
            if (TopExp_Explorer(base, TopAbs_SOLID).More() || TopExp_Explorer(base, TopAbs_SHELL).More())
                return fail(error, "With a scale or a turning: edges, wires and faces only.");
            for (TopExp_Explorer fx(base, TopAbs_FACE); fx.More(); fx.Next()) {
                const TopoDS_Face face = TopoDS::Face(fx.Current());
                const TopoDS_Wire outer = BRepTools::OuterWire(face);
                TopoDS_Shape solid = pipeWire(outer, spine, auxiliary, law, true);
                if (solid.IsNull()) return fail(error, "The scaled / turning revolution failed.");
                for (TopExp_Explorer wx(face, TopAbs_WIRE); wx.More(); wx.Next()) {  // holes cut out
                    if (wx.Current().IsSame(outer)) continue;
                    const TopoDS_Shape hole = pipeWire(TopoDS::Wire(wx.Current()), spine, auxiliary, law, true);
                    if (hole.IsNull()) return fail(error, "The scaled / turning revolution of a hole failed.");
                    solid = BRepAlgoAPI_Cut(solid, hole).Shape();
                }
                pieces.push_back(solid);
            }
        } else {
            const TopoDS_Wire wire = wireOf(base);
            if (wire.IsNull()) return fail(error, "With a scale or a turning: edges, wires and faces only.");
            const TopoDS_Shape surface = pipeWire(wire, spine, auxiliary, law, false);
            if (surface.IsNull()) return fail(error, "The scaled / turning revolution failed.");
            pieces.push_back(surface);
        }
        return piecesOf(pieces);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape revolution(const TopoDS_Shape& shape, const TopoDS_Shape& axis, double angleDeg,
                        QString* error, bool bothSides) {
    if (axis.IsNull() || axis.ShapeType() != TopAbs_EDGE)
        return fail(error, "The axis must be an edge.");
    try {
        BRepAdaptor_Curve curve(TopoDS::Edge(axis));
        if (curve.GetType() != GeomAbs_Line) return fail(error, "The axis must be a straight edge.");
        TopoDS_Vertex first, last;
        TopExp::Vertices(TopoDS::Edge(axis), first, last, Standard_True);  // oriented
        const gp_Pnt a = BRep_Tool::Pnt(first), b = BRep_Tool::Pnt(last);
        if (a.Distance(b) < kTolerance) return fail(error, "The axis has no length.");
        if (std::abs(angleDeg) < 1e-9) return fail(error, "The angle is null.");
        double angle = std::min(std::abs(angleDeg), 360.0) * M_PI / 180.0;
        gp_Vec direction(a, b);
        if (angleDeg < 0) direction.Reverse();
        const gp_Ax1 ax(a, gp_Dir(direction));
        TopoDS_Shape base = shape;
        if (bothSides) {  // from the shape turned back by the angle, twice the angle
            gp_Trsf back;
            back.SetRotation(ax, -angle);
            base = BRepBuilderAPI_Transform(shape, back, Standard_True).Shape();
            angle = std::min(2 * angle, 2 * M_PI);
        }
        BRepPrimAPI_MakeRevol revol(base, ax, angle, Standard_True);
        revol.Build(progress());
        if (!revol.IsDone()) return fail(error, "This shape cannot be revolved around this axis.");
        return revol.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape scale(const TopoDS_Shape& shape, const gp_Pnt& center, double fx, double fy, double fz,
                   QString* error) {
    if (std::abs(fx) < 1e-12 || std::abs(fy) < 1e-12 || std::abs(fz) < 1e-12)
        return fail(error, "A scale factor cannot be 0.");
    try {
        if (std::abs(fx - fy) < 1e-12 && std::abs(fx - fz) < 1e-12) {  // a similarity: exact
            gp_Trsf t;
            t.SetScale(center, fx);
            return BRepBuilderAPI_Transform(shape, t, Standard_True).Shape();
        }
        gp_GTrsf g;
        g.SetVectorialPart(gp_Mat(fx, 0, 0, 0, fy, 0, 0, 0, fz));
        g.SetTranslationPart(gp_XYZ(center.X() * (1 - fx), center.Y() * (1 - fy), center.Z() * (1 - fz)));
        BRepBuilderAPI_GTransform maker(shape, g, Standard_True);
        if (!maker.IsDone()) return fail(error, "This shape cannot be scaled.");
        return maker.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape scaleAlong(const TopoDS_Shape& shape, const gp_Pnt& center, const gp_Dir& direction,
                        double factor, QString* error) {
    if (std::abs(factor) < 1e-12) return fail(error, "The scale factor cannot be 0.");
    try {
        gp_GTrsf g;
        // Affinity from the plane through the center normal to the direction:
        // distances to that plane are multiplied by the factor.
        g.SetAffinity(gp_Ax2(center, direction), factor);
        BRepBuilderAPI_GTransform maker(shape, g, Standard_True);
        if (!maker.IsDone()) return fail(error, "This shape cannot be scaled.");
        return maker.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

namespace {
TopTools_ListOfShape listOf(const std::vector<TopoDS_Shape>& shapes) {
    TopTools_ListOfShape list;
    for (const TopoDS_Shape& s : shapes) list.Append(s);
    return list;
}
}  // namespace

TopoDS_Shape split(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& tools, QString* error) {
    if (tools.empty()) return fail(error, "Select the cutting tools.");
    try {
        BRepAlgoAPI_Splitter splitter;
        splitter.SetArguments(listOf({shape}));
        splitter.SetTools(listOf(tools));
        splitter.Build(progress());
        if (!splitter.IsDone() || splitter.HasErrors()) return fail(error, "The shape cannot be split.");
        return splitter.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

std::vector<FilletContour> filletContours(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges,
                                          QString* error) {
    std::vector<FilletContour> contours;
    try {
        BRepFilletAPI_MakeFillet maker(shape);
        for (const TopoDS_Shape& e : edges)
            if (e.ShapeType() == TopAbs_EDGE && maker.Contour(TopoDS::Edge(e)) == 0) maker.Add(1.0, TopoDS::Edge(e));
        for (int ic = 1; ic <= maker.NbContours(); ++ic) {
            FilletContour c;
            for (int j = 1; j <= maker.NbEdges(ic); ++j) c.edges.push_back(maker.Edge(ic, j));
            const TopoDS_Vertex first = maker.FirstVertex(ic);
            if (!first.IsNull()) c.start = BRep_Tool::Pnt(first);
            c.closed = maker.Closed(ic);
            c.length = maker.Length(ic);
            if (!c.edges.empty()) contours.push_back(c);
        }
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("OpenCascade error: %1").arg(e.GetMessageString());
        return {};
    }
    if (contours.empty() && error) *error = "These edges cannot be filleted (edges between two faces only).";
    return contours;
}

gp_Pnt pointOnContour(const FilletContour& contour, double t) {
    // Each edge run from the end reached so far (the first from the contour's start).
    std::vector<std::pair<BRepAdaptor_Curve, bool>> runs;  // curve, reversed
    std::vector<double> lengths;
    double total = 0;
    gp_Pnt at = contour.start;
    for (const TopoDS_Shape& e : contour.edges) {
        BRepAdaptor_Curve c(TopoDS::Edge(e));
        const gp_Pnt a = c.Value(c.FirstParameter()), b = c.Value(c.LastParameter());
        const bool reversed = at.Distance(b) < at.Distance(a);
        at = reversed ? a : b;
        const double l = GCPnts_AbscissaPoint::Length(c);
        runs.emplace_back(c, reversed);
        lengths.push_back(l);
        total += l;
    }
    double rest = std::clamp(t, 0.0, 1.0) * total;
    for (size_t i = 0; i < runs.size(); ++i) {
        if (rest > lengths[i] && i + 1 < runs.size()) {
            rest -= lengths[i];
            continue;
        }
        const auto& [c, reversed] = runs[i];
        const double along = std::min(rest, lengths[i]);
        if (lengths[i] <= 0) return c.Value(c.FirstParameter());
        const double param = reversed ? GCPnts_AbscissaPoint(c, -along, c.LastParameter()).Parameter()
                                      : GCPnts_AbscissaPoint(c, along, c.FirstParameter()).Parameter();
        return c.Value(param);
    }
    return contour.start;
}

namespace {

/// A shape scaled up for fillets / chamfers (they often fail on small shapes:
/// a model in meters). The last one is kept: the preview of an operation
/// computes again and again on the same shape, scaled once.
struct ScaledShape {
    TopoDS_Shape original;
    double factor = 1;
    std::shared_ptr<BRepBuilderAPI_Transform> transform;
};

const ScaledShape& scaledUp(const TopoDS_Shape& shape, double factor) {
    static ScaledShape cache;
    if (!cache.transform || !cache.original.IsEqual(shape) || cache.factor != factor) {
        gp_Trsf t;
        t.SetScale(gp::Origin(), factor);
        cache.transform = std::make_shared<BRepBuilderAPI_Transform>(shape, t, Standard_True);
        cache.original = shape;
        cache.factor = factor;
    }
    return cache;
}

/// The contours on the scaled shape (same edges, scaled).
std::vector<FilletContour> scaledContours(const ScaledShape& scaled, const std::vector<FilletContour>& contours) {
    std::vector<FilletContour> result = contours;
    for (FilletContour& c : result) {
        for (TopoDS_Shape& e : c.edges) e = scaled.transform->ModifiedShape(e);
        c.start.Scale(gp::Origin(), scaled.factor);
        c.length *= scaled.factor;
    }
    return result;
}

TopoDS_Shape scaledDown(const TopoDS_Shape& shape, double factor) {
    if (shape.IsNull()) return shape;
    gp_Trsf t;
    t.SetScale(gp::Origin(), 1 / factor);
    return BRepBuilderAPI_Transform(shape, t, Standard_True).Shape();
}

}  // namespace

TopoDS_Shape fillet(const TopoDS_Shape& shape, const std::vector<FilletContour>& contours,
                    const std::vector<std::vector<std::pair<double, double>>>& laws, QString* error, double scale) {
    if (scale != 1 && !contours.empty()) {
        try {
            const ScaledShape& scaled = scaledUp(shape, scale);
            auto bigLaws = laws;
            for (auto& law : bigLaws)
                for (auto& point : law) point.second *= scale;
            return scaledDown(fillet(scaled.transform->Shape(), scaledContours(scaled, contours), bigLaws, error, 1), scale);
        } catch (const Standard_Failure& e) {
            return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
        }
    }
    if (contours.empty()) return fail(error, "Select the edges to fillet.");
    try {
        BRepFilletAPI_MakeFillet maker(shape);
        for (size_t i = 0; i < contours.size(); ++i) {
            const auto& law = laws[std::min(i, laws.size() - 1)];
            if (law.empty()) return fail(error, QString("Contour %1: no radius.").arg(i + 1));
            for (const auto& [p, r] : law)
                if (!(r > 0)) return fail(error, QString("Contour %1: a radius is not positive.").arg(i + 1));
            const TopoDS_Edge& edge = TopoDS::Edge(contours[i].edges.front());
            if (law.size() == 1) {
                maker.Add(law.front().second, edge);
                continue;
            }
            // The law over the whole contour: its ends held (the nearest radius), a closed
            // contour ending where it starts.
            std::vector<std::pair<double, double>> points = law;
            if (points.front().first > 0) points.insert(points.begin(), {0.0, points.front().second});
            if (points.back().first < 1) points.push_back({1.0, contours[i].closed ? points.front().second : points.back().second});
            if (contours[i].closed) points.back().second = points.front().second;
            // OpenCascade takes a law's positions along one edge of the contour
            // (despite its documentation): the law over the whole contour is cut into
            // one law per edge, the radius at each edge's ends interpolated (continuous).
            maker.Add(edge);
            const int ic = maker.Contour(edge);
            if (ic == 0) return fail(error, QString("Contour %1 cannot be filleted.").arg(i + 1));
            const TopoDS_Vertex first = maker.FirstVertex(ic);
            if (!contours[i].closed && !first.IsNull() && BRep_Tool::Pnt(first).Distance(contours[i].start) > kTolerance) {
                for (auto& pt : points) pt.first = 1 - pt.first;  // the contour runs the other way here
                std::reverse(points.begin(), points.end());
            }
            auto radiusAt = [&](double x) {
                for (size_t k = 1; k < points.size(); ++k)
                    if (x <= points[k].first) {
                        const double span = points[k].first - points[k - 1].first;
                        const double t = span > 0 ? (x - points[k - 1].first) / span : 0;
                        return points[k - 1].second + t * (points[k].second - points[k - 1].second);
                    }
                return points.back().second;
            };
            const int n = maker.NbEdges(ic);
            std::vector<double> ends{0};  // each edge's end along the contour
            for (int j = 1; j <= n; ++j) ends.push_back(ends.back() + GCPnts_AbscissaPoint::Length(BRepAdaptor_Curve(maker.Edge(ic, j))));
            for (int j = 1; j <= n; ++j) {
                const double a = ends[size_t(j - 1)] / ends.back(), b = ends[size_t(j)] / ends.back();
                std::vector<std::pair<double, double>> local{{0.0, radiusAt(a)}};
                for (const auto& [pos, radius] : points)
                    if (pos > a + 1e-9 && pos < b - 1e-9) local.push_back({(pos - a) / (b - a), radius});
                local.push_back({1.0, radiusAt(b)});
                TColgp_Array1OfPnt2d uAndR(1, int(local.size()));
                for (size_t k = 0; k < local.size(); ++k) uAndR.SetValue(int(k) + 1, gp_Pnt2d(local[k].first, local[k].second));
                maker.SetRadius(uAndR, ic, j);
            }
        }
        maker.Build(progress());
        if (!maker.IsDone()) {
            if (maker.NbFaultyContours() > 0)
                return fail(error, QString("The fillet fails on contour %1 (radius too big?).").arg(maker.FaultyContour(1)));
            return fail(error, "The fillet cannot be made (radius too big?).");
        }
        return maker.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

std::vector<TopoDS_Shape> contourFaces(const TopoDS_Shape& shape, const FilletContour& contour) {
    TopTools_IndexedDataMapOfShapeListOfShape faces;
    TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_EDGE, TopAbs_FACE, faces);
    std::vector<TopoDS_Shape> result;
    if (contour.edges.empty() || !faces.Contains(contour.edges.front())) return result;
    for (const TopoDS_Shape& f : faces.FindFromKey(contour.edges.front())) result.push_back(f);
    return result;
}

TopoDS_Shape chamfer(const TopoDS_Shape& shape, const std::vector<FilletContour>& contours, int mode,
                     const std::vector<std::pair<double, double>>& values, const std::vector<bool>& swapped,
                     QString* error, double scale) {
    if (scale != 1 && !contours.empty()) {
        try {
            const ScaledShape& scaled = scaledUp(shape, scale);
            auto bigValues = values;
            for (auto& [a, b] : bigValues) {
                a *= scale;
                if (mode == 1) b *= scale;  // mode 2: b is an angle
            }
            return scaledDown(chamfer(scaled.transform->Shape(), scaledContours(scaled, contours), mode, bigValues, swapped,
                                      error, 1),
                              scale);
        } catch (const Standard_Failure& e) {
            return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
        }
    }
    if (contours.empty()) return fail(error, "Select the edges to chamfer.");
    if (values.size() < contours.size()) return fail(error, "A contour has no values.");
    try {
        BRepFilletAPI_MakeChamfer maker(shape);
        for (size_t i = 0; i < contours.size(); ++i) {
            const auto [a, b] = values[i];
            if (!(a > 0)) return fail(error, QString("Contour %1: the distance must be positive.").arg(i + 1));
            if (mode == 1 && !(b > 0)) return fail(error, QString("Contour %1: the distances must be positive.").arg(i + 1));
            if (mode == 2 && !(b > 0 && b < 90))
                return fail(error, QString("Contour %1: the angle goes from 0 to 90 degrees (both excluded).").arg(i + 1));
            const TopoDS_Edge& edge = TopoDS::Edge(contours[i].edges.front());
            if (mode == 0) {
                maker.Add(a, edge);
                continue;
            }
            const auto faces = contourFaces(shape, contours[i]);
            if (faces.size() != 2) return fail(error, QString("Contour %1: not between two faces.").arg(i + 1));
            const TopoDS_Face& face = TopoDS::Face(faces[i < swapped.size() && swapped[i] ? 1 : 0]);
            if (mode == 1) maker.Add(a, b, edge, face);
            else maker.AddDA(a, b * M_PI / 180.0, edge, face);
        }
        maker.Build(progress());
        if (!maker.IsDone()) return fail(error, "The chamfer cannot be made (distance too big?).");
        return maker.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape splitBetweenParts(const TopoDS_Shape& compound, QString* error) {
    // Its shapes (a compound holding a single compound: that one's).
    TopoDS_Shape c = compound;
    while (c.ShapeType() == TopAbs_COMPOUND) {
        TopoDS_Iterator it(c);
        if (!it.More()) break;
        const TopoDS_Shape first = it.Value();
        it.Next();
        if (it.More() || first.ShapeType() != TopAbs_COMPOUND) break;
        c = first;
    }
    std::vector<TopoDS_Shape> parts;
    if (c.ShapeType() == TopAbs_COMPOUND)
        for (TopoDS_Iterator it(c); it.More(); it.Next()) parts.push_back(it.Value());
    if (parts.size() < 2) return fail(error, "Between their parts: a compound of two shapes or more.");
    try {
        BRepAlgoAPI_Splitter splitter;
        splitter.SetArguments(listOf(parts));  // the arguments split one another
        splitter.Build(progress());
        if (!splitter.IsDone() || splitter.HasErrors()) return fail(error, "The parts cannot be split.");
        return splitter.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

bool splitTogether(const std::vector<TopoDS_Shape>& shapes, std::vector<TopoDS_Shape>& pieces, QString* error) {
    pieces.clear();
    if (shapes.size() < 2) {
        if (error) *error = "Between their parts: two shapes or more.";
        return false;
    }
    try {
        BRepAlgoAPI_Splitter splitter;
        splitter.SetArguments(listOf(shapes));  // the arguments split one another
        splitter.Build(progress());
        if (!splitter.IsDone() || splitter.HasErrors()) {
            if (error) *error = "The shapes cannot be split.";
            return false;
        }
        // Each shape's images (a compound: its own shapes' images).
        std::function<void(const TopoDS_Shape&, BRep_Builder&, TopoDS_Compound&)> images =
            [&](const TopoDS_Shape& s, BRep_Builder& b, TopoDS_Compound& into) {
                if (s.ShapeType() == TopAbs_COMPOUND) {
                    for (TopoDS_Iterator it(s); it.More(); it.Next()) images(it.Value(), b, into);
                    return;
                }
                if (splitter.IsDeleted(s)) return;
                const TopTools_ListOfShape& modified = splitter.Modified(s);
                if (modified.IsEmpty()) b.Add(into, s);
                for (const TopoDS_Shape& m : modified) b.Add(into, m);
            };
        for (const TopoDS_Shape& s : shapes) {
            BRep_Builder b;
            TopoDS_Compound c;
            b.MakeCompound(c);
            images(s, b, c);
            pieces.push_back(simplest(c));
        }
        return true;
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("OpenCascade error: %1").arg(e.GetMessageString());
        return false;
    }
}

TopoDS_Shape splitSubShapesTogether(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& subShapes,
                                    const std::vector<TopoDS_Shape>& others, QString* error, TopoDS_Shape* pieces) {
    if (subShapes.size() + others.size() < 2) return fail(error, "Between their parts: two shapes or more.");
    try {
        BRep_Builder b;
        TopoDS_Compound cuts;
        b.MakeCompound(cuts);
        bool any = false;
        for (size_t i = 0; i < subShapes.size(); ++i) {
            TopoDS_Compound tools;  // every other shape given
            b.MakeCompound(tools);
            for (size_t j = 0; j < subShapes.size(); ++j)
                if (j != i) b.Add(tools, subShapes[j]);
            for (const TopoDS_Shape& o : others) b.Add(tools, o);
            const TopoDS_Shape& sub = subShapes[i];
            TopoDS_Shape cut;
            if (sub.ShapeType() <= TopAbs_SHELL && TopExp_Explorer(sub, TopAbs_SOLID).More()) {
                BRepAlgoAPI_Common common(tools, sub);  // the others' part inside the solid
                if (common.IsDone()) cut = common.Shape();
            } else {
                BRepAlgoAPI_Section section(sub, tools);  // the curves / points where they meet
                if (section.IsDone()) cut = section.Shape();
            }
            if (cut.IsNull() || !TopExp_Explorer(cut, TopAbs_VERTEX).More()) continue;
            b.Add(cuts, cut);
            any = true;
        }
        if (!any) return fail(error, "These shapes do not meet.");
        BRepAlgoAPI_Splitter splitter;
        splitter.SetArguments(listOf({shape}));
        splitter.SetTools(listOf({cuts}));
        splitter.Build(progress());
        if (!splitter.IsDone() || splitter.HasErrors()) return fail(error, "The shape cannot be split.");
        if (pieces) {
            TopoDS_Compound all;
            b.MakeCompound(all);
            for (const TopoDS_Shape& sub : subShapes) {
                const TopTools_ListOfShape& made = splitter.Modified(sub);
                if (made.IsEmpty()) b.Add(all, sub);
                for (const TopoDS_Shape& m : made) b.Add(all, m);
            }
            *pieces = all;
        }
        return splitter.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape splitSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& subShapes,
                            const std::vector<TopoDS_Shape>& tools, QString* error, TopoDS_Shape* pieces) {
    if (tools.empty()) return fail(error, "Select the cutting tools.");
    try {
        TopoDS_Compound toolShape, cuts;
        BRep_Builder b;
        b.MakeCompound(toolShape);
        b.MakeCompound(cuts);
        for (const TopoDS_Shape& t : tools) b.Add(toolShape, t);
        bool any = false;
        for (const TopoDS_Shape& sub : subShapes) {
            TopoDS_Shape cut;
            if (sub.ShapeType() <= TopAbs_SHELL && TopExp_Explorer(sub, TopAbs_SOLID).More()) {
                BRepAlgoAPI_Common common(toolShape, sub);  // the tools' part inside the solid
                if (common.IsDone()) cut = common.Shape();
            } else {
                BRepAlgoAPI_Section section(sub, toolShape);  // the curves / points where they meet
                if (section.IsDone()) cut = section.Shape();
            }
            if (cut.IsNull() || !TopExp_Explorer(cut, TopAbs_VERTEX).More()) continue;
            b.Add(cuts, cut);
            any = true;
        }
        if (!any) return fail(error, "The tools do not cut these sub-shapes.");
        BRepAlgoAPI_Splitter splitter;
        splitter.SetArguments(listOf({shape}));
        splitter.SetTools(listOf({cuts}));
        splitter.Build(progress());
        if (!splitter.IsDone() || splitter.HasErrors()) return fail(error, "The shape cannot be split.");
        if (pieces) {  // each sub-shape's pieces (itself when not cut)
            TopoDS_Compound all;
            b.MakeCompound(all);
            for (const TopoDS_Shape& sub : subShapes) {
                const TopTools_ListOfShape& made = splitter.Modified(sub);
                if (made.IsEmpty()) b.Add(all, sub);
                for (const TopoDS_Shape& m : made) b.Add(all, m);
            }
            *pieces = all;
        }
        return splitter.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

namespace {
/// A point inside a shape (a vertex, an edge's middle, a point inside a face, a solid's
/// face's): to tell whether the piece lies in another shape.
gp_Pnt innerPoint(const TopoDS_Shape& shape) {
    switch (shape.ShapeType()) {
        case TopAbs_VERTEX:
            return BRep_Tool::Pnt(TopoDS::Vertex(shape));
        case TopAbs_EDGE: {
            BRepAdaptor_Curve c(TopoDS::Edge(shape));
            return c.Value((c.FirstParameter() + c.LastParameter()) / 2);
        }
        case TopAbs_FACE: {
            const TopoDS_Face face = TopoDS::Face(shape);
            double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            BRepAdaptor_Surface s(face);
            for (int n : {1, 3, 5, 9})  // the middle first, then finer grids
                for (int i = 1; i <= n; ++i)
                    for (int j = 1; j <= n; ++j) {
                        const gp_Pnt2d uv(u0 + (u1 - u0) * i / (n + 1), v0 + (v1 - v0) * j / (n + 1));
                        BRepClass_FaceClassifier inside(face, uv, Precision::Confusion());
                        if (inside.State() == TopAbs_IN) return s.Value(uv.X(), uv.Y());
                    }
            return s.Value((u0 + u1) / 2, (v0 + v1) / 2);
        }
        default: {
            GProp_GProps props;
            BRepGProp::VolumeProperties(shape, props);
            return props.CentreOfMass();
        }
    }
}

/// Everything two shapes have in common, of any dimension: OpenCascade's common
/// (what of each lies in the other: the part of a face inside a solid, of an edge on a
/// face...), plus what they share once split by each other but the common leaves out
/// (an edge crossing a face: a point; two faces crossing: an edge; two solids touching:
/// their face).
TopoDS_Shape commonOfTwo(const TopoDS_Shape& a, const TopoDS_Shape& b, QString* error) {
    BRepAlgoAPI_Common common(a, b);
    if (!common.IsDone() || common.HasErrors()) return fail(error, "The common operation failed.");
    const TopoDS_Shape inside = common.Shape();
    BRepAlgoAPI_BuilderAlgo fuse;  // general fuse: each split by the other
    fuse.SetArguments(listOf({a, b}));
    fuse.Build(progress());
    if (!fuse.IsDone() || fuse.HasErrors()) return fail(error, "The common operation failed.");
    // The pieces of each after the split (and all their sub-shapes).
    auto pieces = [&fuse](const TopoDS_Shape& shape) {
        TopTools_IndexedMapOfShape all, result;
        TopExp::MapShapes(shape, all);
        for (int i = 1; i <= all.Extent(); ++i) {
            const TopTools_ListOfShape& split = fuse.Modified(all(i));
            if (split.IsEmpty()) {
                if (!fuse.IsDeleted(all(i))) TopExp::MapShapes(all(i), result);
            } else {
                for (const TopoDS_Shape& piece : split) TopExp::MapShapes(piece, result);
            }
        }
        return result;
    };
    const TopTools_IndexedMapOfShape ofA = pieces(a), ofB = pieces(b);
    // Shared, from the faces down; a piece inside a kept one (or lying in the common) left out.
    BRep_Builder builder;
    TopoDS_Compound result;
    builder.MakeCompound(result);
    bool any = false;
    for (TopoDS_Iterator it(inside); it.More(); it.Next()) {
        builder.Add(result, it.Value());
        any = true;
    }
    TopTools_IndexedMapOfShape covered;
    TopExp::MapShapes(inside, covered);
    // (Shared solids: in the common already.)
    for (TopAbs_ShapeEnum type : {TopAbs_FACE, TopAbs_EDGE, TopAbs_VERTEX})
        for (int i = 1; i <= ofA.Extent(); ++i) {
            const TopoDS_Shape& piece = ofA(i);
            if (piece.ShapeType() != type || !ofB.Contains(piece) || covered.Contains(piece)) continue;
            if (any) {
                BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(innerPoint(piece)).Vertex(), inside);
                if (distance.IsDone() && distance.Value() < 1e-6) continue;  // in the common already
            }
            builder.Add(result, piece);
            TopExp::MapShapes(piece, covered);
        }
    TopoDS_Iterator anything(result);
    if (!anything.More()) return fail(error, "Nothing in common.");
    return result;
}
}  // namespace

TopoDS_Shape boolean(BooleanOp op, const std::vector<TopoDS_Shape>& shapes,
                     const std::vector<TopoDS_Shape>& tools, QString* error, QString* warning) {
    try {
        if (op == BooleanOp::Common) {  // of any dimensions: what all of them share
            if (shapes.size() < 2) return fail(error, "Select two shapes or more.");
            TopoDS_Shape result = shapes.front();
            for (size_t i = 1; i < shapes.size() && !result.IsNull(); ++i)
                result = commonOfTwo(result, shapes[i], error);
            return result;
        }
        std::unique_ptr<BRepAlgoAPI_BooleanOperation> algo;
        std::vector<TopoDS_Shape> arguments = shapes, others = tools;
        if (op == BooleanOp::Cut) {
            if (shapes.empty() || tools.empty())
                return fail(error, "Select the shapes and the tools to cut them with.");
            algo = std::make_unique<BRepAlgoAPI_Cut>();
        } else {
            if (shapes.size() < 2) return fail(error, "Select two shapes or more.");
            arguments = {shapes.front()};
            others.assign(shapes.begin() + 1, shapes.end());
            if (op == BooleanOp::Fuse) algo = std::make_unique<BRepAlgoAPI_Fuse>();
            else algo = std::make_unique<BRepAlgoAPI_Common>();
        }
        algo->SetArguments(listOf(arguments));
        algo->SetTools(listOf(others));
        algo->Build(progress());
        if (!algo->IsDone() || algo->HasErrors()) return fail(error, "The boolean operation failed.");
        if (op == BooleanOp::Fuse) algo->SimplifyResult();  // no seams between fused faces
        const TopoDS_Shape result = algo->Shape();
        if (warning) {
            QStringList what;
            if (algo->HasWarnings()) what << "OpenCascade reported problems (tangent or coincident surfaces?)";
            if (op == BooleanOp::Fuse) {
                int inputs = 0, solids = 0;
                for (const auto* list : {&shapes, &tools})
                    for (const TopoDS_Shape& s : *list)
                        for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) ++inputs;
                for (TopExp_Explorer ex(result, TopAbs_SOLID); ex.More(); ex.Next()) ++solids;
                if (inputs > 1 && solids > 1)
                    what << QString("the result has %1 solids, not one (apart, only touching, or tangent surfaces?)").arg(solids);
            }
            *warning = what.join("; ");
        }
        return result;
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

namespace {

/// The "cells" of a shape: its solids, the faces outside solids, the edges
/// outside faces, the vertices outside edges.
struct Cells {
    std::vector<TopoDS_Shape> solids, faces, edges, vertices;
};

Cells cellsOf(const TopoDS_Shape& shape) {
    Cells cells;
    TopTools_IndexedMapOfShape inSolids, inFaces, inEdges;
    for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next())
        if (!inSolids.Contains(ex.Current())) {
            cells.solids.push_back(ex.Current());
            TopExp::MapShapes(ex.Current(), TopAbs_FACE, inSolids);
        }
    TopTools_IndexedMapOfShape seen;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        TopExp::MapShapes(ex.Current(), TopAbs_EDGE, inFaces);
        if (!inSolids.Contains(ex.Current()) && !seen.Contains(ex.Current())) {
            seen.Add(ex.Current());
            cells.faces.push_back(ex.Current());
        }
    }
    for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) {
        TopExp::MapShapes(ex.Current(), TopAbs_VERTEX, inEdges);
        if (!inFaces.Contains(ex.Current()) && !seen.Contains(ex.Current())) {
            seen.Add(ex.Current());
            cells.edges.push_back(ex.Current());
        }
    }
    for (TopExp_Explorer ex(shape, TopAbs_VERTEX); ex.More(); ex.Next())
        if (!inEdges.Contains(ex.Current()) && !seen.Contains(ex.Current())) {
            seen.Add(ex.Current());
            cells.vertices.push_back(ex.Current());
        }
    return cells;
}

/// a and b: one is the other or contains it.
bool related(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    if (a.IsSame(b)) return true;
    for (const auto& [big, small] : {std::pair(a, b), std::pair(b, a)}) {
        if (big.ShapeType() >= small.ShapeType()) continue;  // only a bigger type contains
        TopTools_IndexedMapOfShape subs;
        TopExp::MapShapes(big, small.ShapeType(), subs);
        if (subs.Contains(small)) return true;
    }
    return false;
}

/// Reassembles cells: the original type where possible (connected faces:
/// shells, connected edges: wires), several pieces: a compound.
/// `added`: cells that were added (an isolated one keeps its own type).
TopoDS_Shape assemble(const Cells& cells, TopAbs_ShapeEnum original, QString* error,
                      const TopTools_IndexedMapOfShape& added = TopTools_IndexedMapOfShape()) {
    std::vector<TopoDS_Shape> pieces = cells.solids;
    const bool shellish = original == TopAbs_SHELL || original == TopAbs_SOLID ||
                          original == TopAbs_COMPSOLID;
    if (!cells.faces.empty()) {
        // Sewing joins faces sharing edges, or edges at the same place.
        TopoDS_Shape sewn;
        if (cells.faces.size() == 1) {
            sewn = cells.faces.front();
        } else {
            BRepBuilderAPI_Sewing sewing(kTolerance);
            for (const TopoDS_Shape& f : cells.faces) sewing.Add(f);
            sewing.Perform(progress());
            sewn = sewing.SewedShape();
        }
        TopTools_IndexedMapOfShape inShells;
        for (TopExp_Explorer ex(sewn, TopAbs_SHELL); ex.More(); ex.Next()) {
            pieces.push_back(ex.Current());
            TopExp::MapShapes(ex.Current(), TopAbs_FACE, inShells);
        }
        for (TopExp_Explorer ex(sewn, TopAbs_FACE); ex.More(); ex.Next()) {
            if (inShells.Contains(ex.Current())) continue;
            if (shellish && !added.Contains(ex.Current())) {  // a lone face of a shell: still a shell
                TopoDS_Shell shell;
                BRep_Builder builder;
                builder.MakeShell(shell);
                builder.Add(shell, ex.Current());
                pieces.push_back(shell);
            } else {
                pieces.push_back(ex.Current());
            }
        }
    }
    if (!cells.edges.empty()) {
        TopTools_IndexedMapOfShape edges;
        for (const TopoDS_Shape& e : cells.edges) edges.Add(e);
        const auto wires = connectEdges(edges);
        for (int i = 1; i <= wires->Length(); ++i) {
            const TopoDS_Shape& w = wires->Value(i);
            int n = 0;
            TopoDS_Shape single;
            for (TopExp_Explorer ex(w, TopAbs_EDGE); ex.More(); ex.Next(), ++n) single = ex.Current();
            // A lone edge stays an edge, unless it was part of a wire (a cut wire
            // gives wires; an edge added apart stays an edge).
            pieces.push_back(n == 1 && (original != TopAbs_WIRE || added.Contains(single)) ? single : w);
        }
    }
    for (const TopoDS_Shape& v : cells.vertices) pieces.push_back(v);
    if (pieces.empty()) {
        // Nothing left: an empty shape (of the original type when it holds
        // others: shell, wire, solid, compound...), never a refusal.
        BRep_Builder builder;
        switch (original) {
            case TopAbs_SHELL: {
                TopoDS_Shell shell;
                builder.MakeShell(shell);
                return shell;
            }
            case TopAbs_WIRE: {
                TopoDS_Wire wire;
                builder.MakeWire(wire);
                return wire;
            }
            case TopAbs_SOLID: {
                TopoDS_Solid solid;
                builder.MakeSolid(solid);
                return solid;
            }
            case TopAbs_COMPSOLID: {
                TopoDS_CompSolid compSolid;
                builder.MakeCompSolid(compSolid);
                return compSolid;
            }
            default: {
                TopoDS_Compound compound;
                builder.MakeCompound(compound);
                return compound;
            }
        }
    }
    if (pieces.size() == 1) return pieces.front();
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const TopoDS_Shape& p : pieces) builder.Add(compound, p);
    return compound;
}

}  // namespace

TopoDS_Shape detached(const std::vector<TopoDS_Shape>& subShapes, TopAbs_ShapeEnum original,
                      QString* error) {
    if (subShapes.empty()) return fail(error, "Select the sub-shapes to detach.");
    try {
        // One compound of copies (the new object shares nothing with the old one).
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (const TopoDS_Shape& s : subShapes) builder.Add(all, s);
        const TopoDS_Shape copied = copy(all);
        Cells cells = cellsOf(copied);
        // A lone face of a shell (or solid) stays a shell, a lone edge of a wire a wire.
        return assemble(cells, original, error);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape removeSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& removed,
                             QString* error) {
    if (removed.empty()) return fail(error, "Select the sub-shapes to remove.");
    try {
        const TopAbs_ShapeEnum original = simplest(shape).ShapeType();
        Cells cells = cellsOf(shape);
        auto hit = [&](const TopoDS_Shape& cell) {
            return std::any_of(removed.begin(), removed.end(),
                               [&](const TopoDS_Shape& r) { return related(cell, r); });
        };
        // A solid touched is opened into its faces (unless removed as a whole).
        std::vector<TopoDS_Shape> solids;
        for (const TopoDS_Shape& s : cells.solids) {
            if (!hit(s)) {
                solids.push_back(s);
                continue;
            }
            const bool whole = std::any_of(removed.begin(), removed.end(), [&](const TopoDS_Shape& r) {
                return r.IsSame(s) || (r.ShapeType() < TopAbs_SOLID && related(r, s) && !related(s, r));
            });
            if (whole) continue;
            for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) cells.faces.push_back(ex.Current());
        }
        cells.solids = solids;
        auto keep = [&](std::vector<TopoDS_Shape>& list) {
            list.erase(std::remove_if(list.begin(), list.end(), hit), list.end());
        };
        keep(cells.faces);
        keep(cells.edges);
        keep(cells.vertices);
        return assemble(cells, original, error);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape addSubShapes(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& added,
                          QString* error) {
    if (added.empty()) return fail(error, "Select the shapes to add.");
    try {
        const TopAbs_ShapeEnum original = simplest(shape).ShapeType();
        Cells cells = cellsOf(shape);
        TopTools_IndexedMapOfShape addedCells;
        for (const TopoDS_Shape& a : added) {
            for (TopAbs_ShapeEnum t : {TopAbs_FACE, TopAbs_EDGE}) TopExp::MapShapes(a, t, addedCells);
            const Cells more = cellsOf(a);
            for (auto [to, from] : {std::pair(&cells.solids, &more.solids), std::pair(&cells.faces, &more.faces),
                                    std::pair(&cells.edges, &more.edges), std::pair(&cells.vertices, &more.vertices)})
                to->insert(to->end(), from->begin(), from->end());
        }
        return assemble(cells, original, error, addedCells);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape simplest(const TopoDS_Shape& shape) {
    TopoDS_Shape s = shape;
    while (!s.IsNull() && (s.ShapeType() == TopAbs_COMPOUND || s.ShapeType() == TopAbs_COMPSOLID)) {
        TopoDS_Iterator it(s);
        if (!it.More()) break;
        const TopoDS_Shape only = it.Value();
        it.Next();
        if (it.More()) break;  // several: stays a compound
        s = only;
    }
    return s;
}

bool closestPoints(const TopoDS_Shape& a, const TopoDS_Shape& b, gp_Pnt& onA, gp_Pnt& onB,
                   double& distance, QString* error) {
    try {
        BRepExtrema_DistShapeShape extrema(a, b);
        if (!extrema.IsDone() || extrema.NbSolution() < 1) {
            if (error) *error = "The closest points cannot be computed.";
            return false;
        }
        onA = extrema.PointOnShape1(1);
        onB = extrema.PointOnShape2(1);
        distance = extrema.Value();
        return true;
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("OpenCascade error: %1").arg(e.GetMessageString());
        return false;
    }
}

TopoDS_Shape projection(const TopoDS_Shape& shape, const TopoDS_Shape& target, QString* error) {
    try {
        if (shape.ShapeType() == TopAbs_VERTEX) {
            gp_Pnt onShape, onTarget;
            double distance = 0;
            if (!closestPoints(shape, target, onShape, onTarget, distance, error)) return TopoDS_Shape();
            return BRepBuilderAPI_MakeVertex(onTarget).Shape();
        }
        if (target.ShapeType() != TopAbs_FACE)
            return fail(error, "Edges and wires are projected onto a face.");
        BRepOffsetAPI_NormalProjection projector(target);
        projector.Add(shape);
        projector.Build(progress());
        if (!projector.IsDone()) return fail(error, "The projection failed.");
        const TopoDS_Shape result = simplest(projector.Shape());
        if (result.IsNull() || !TopExp_Explorer(result, TopAbs_EDGE).More())
            return fail(error, "Nothing of the shape projects onto the face.");
        return result;
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

bool faceNormal(const TopoDS_Shape& face, const gp_Pnt* near, gp_Pnt& origin, gp_Dir& normal,
                QString* error) {
    if (face.IsNull() || face.ShapeType() != TopAbs_FACE) {
        if (error) *error = "Select a face.";
        return false;
    }
    try {
        const TopoDS_Face& f = TopoDS::Face(face);
        double u0, u1, v0, v1;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        double u = (u0 + u1) / 2, v = (v0 + v1) / 2;
        if (near) {  // the point of the face's surface closest to it
            GeomAPI_ProjectPointOnSurf projector(*near, BRep_Tool::Surface(f));
            if (projector.NbPoints() > 0) projector.LowerDistanceParameters(u, v);
        }
        BRepAdaptor_Surface surface(f);
        BRepLProp_SLProps props(surface, u, v, 1, Precision::Confusion());
        if (!props.IsNormalDefined()) {
            if (error) *error = "The normal is not defined there.";
            return false;
        }
        origin = props.Value();
        normal = props.Normal();
        if (f.Orientation() == TopAbs_REVERSED) normal.Reverse();
        return true;
    } catch (const Standard_Failure& e) {
        if (error) *error = QString("OpenCascade error: %1").arg(e.GetMessageString());
        return false;
    }
}

bool edgeTangent(const TopoDS_Shape& edge, const gp_Pnt* near, double position, gp_Pnt& origin, gp_Dir& tangent,
                 QString* error) {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE || BRep_Tool::Degenerated(TopoDS::Edge(edge))) {
        if (error) *error = "Select an edge.";
        return false;
    }
    try {
        const TopoDS_Edge& e = TopoDS::Edge(edge);
        BRepAdaptor_Curve curve(e);
        const double t0 = curve.FirstParameter(), t1 = curve.LastParameter();
        double t = t0;
        if (near) {  // the point of the edge closest to it
            double f, l;
            const Handle(Geom_Curve) c = BRep_Tool::Curve(e, f, l);
            GeomAPI_ProjectPointOnCurve projector(*near, c, f, l);
            if (projector.NbPoints() > 0) t = projector.LowerDistanceParameter();
            else t = near->Distance(curve.Value(t0)) < near->Distance(curve.Value(t1)) ? t0 : t1;
        } else {  // by length, from the edge's start (its orientation)
            const double p = std::clamp(e.Orientation() == TopAbs_REVERSED ? 1 - position : position, 0.0, 1.0);
            const double length = GCPnts_AbscissaPoint::Length(curve);
            GCPnts_AbscissaPoint at(curve, p * length, t0);
            t = at.IsDone() ? at.Parameter() : t0 + p * (t1 - t0);
        }
        BRepLProp_CLProps props(curve, t, 1, Precision::Confusion());
        if (!props.IsTangentDefined()) {
            if (error) *error = "The tangent is not defined there.";
            return false;
        }
        origin = props.Value();
        props.Tangent(tangent);
        if (e.Orientation() == TopAbs_REVERSED) tangent.Reverse();
        return true;
    } catch (const Standard_Failure& f) {
        if (error) *error = QString("OpenCascade error: %1").arg(f.GetMessageString());
        return false;
    }
}

TopoDS_Shape circle(const gp_Pnt& center, const gp_Dir& normal, double radius, QString* error) {
    if (radius <= 0) return fail(error, "The radius must be positive.");
    return BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(center, normal), radius)).Shape();
}

namespace {
/// The ellipse's frame: x along the projection of xDirection on the plane.
bool ellipseFrame(const gp_Pnt& center, const gp_Dir& normal, const gp_Dir& xDirection, gp_Ax2& frame) {
    const gp_Vec n(normal);
    gp_Vec x = gp_Vec(xDirection) - n * gp_Vec(xDirection).Dot(n);
    if (x.Magnitude() < 1e-9) {  // along the normal: any direction in the plane
        x = n.Crossed(std::abs(n.X()) < 0.9 ? gp_Vec(1, 0, 0) : gp_Vec(0, 1, 0));
        if (x.Magnitude() < 1e-12) return false;
    }
    frame = gp_Ax2(center, normal, gp_Dir(x));
    return true;
}
}  // namespace

TopoDS_Shape parametricCurve(const gp_Pnt& origin, const gp_Vec& xGiven, const gp_Vec& yGiven, const QString& fx,
                             const QString& fy, const QString& fz, double t0, double t1, int points,
                             const std::function<bool(const QString&, double&)>& parameters, QString* error) {
    if (xGiven.Magnitude() < kTolerance || yGiven.Magnitude() < kTolerance)
        return fail(error, "The directions must not be of length 0.");
    const gp_Dir X(xGiven);
    const gp_Vec yFlat = yGiven - gp_Vec(X) * yGiven.Dot(gp_Vec(X));  // Y made perpendicular to X
    if (yFlat.Magnitude() < kTolerance) return fail(error, "The Y direction must not be along the X direction.");
    const gp_Dir Y(yFlat);
    if (std::abs(t1 - t0) < 1e-12) return fail(error, "t min and t max must differ.");
    points = std::clamp(points, 4, 100000);
    std::vector<gp_Pnt> pts;
    for (int i = 0; i < points; ++i) {
        const double t = t0 + (t1 - t0) * i / (points - 1);
        const expr::Lookup lookup = [&](const QString& name, double& value) {
            if (name == "t") {
                value = t;
                return true;
            }
            return parameters && parameters(name, value);
        };
        double c[3];
        const QString formulas[3] = {fx.trimmed().isEmpty() ? QString("0") : fx, fy.trimmed().isEmpty() ? QString("0") : fy,
                                     fz.trimmed().isEmpty() ? QString("0") : fz};
        for (int k = 0; k < 3; ++k) {
            QString why;
            if (!expr::evaluate(formulas[k], lookup, c[k], &why) || !std::isfinite(c[k]))
                return fail(error, QString("%1(t): %2 at t = %3.")
                                       .arg(QString("xyz")[k])
                                       .arg(why.isEmpty() ? QString("no value") : why)
                                       .arg(t, 0, 'g', 6));
        }
        const gp_Pnt p = origin.Translated(gp_Vec(X) * c[0] + gp_Vec(Y) * c[1] + gp_Vec(X.Crossed(Y)) * c[2]);
        if (pts.empty() || p.Distance(pts.back()) > 1e-9) pts.push_back(p);  // (a point where it stops: once)
    }
    if (pts.size() < 2) return fail(error, "The curve is a single point.");
    try {
        // Closed (the end on the start): a periodic curve, smooth there too.
        const bool closed = pts.size() > 3 && pts.front().Distance(pts.back()) < 1e-7 * (1 + pts.front().Distance(pts[pts.size() / 2]));
        if (closed) pts.pop_back();
        Handle(TColgp_HArray1OfPnt) array = new TColgp_HArray1OfPnt(1, int(pts.size()));
        for (size_t i = 0; i < pts.size(); ++i) array->SetValue(int(i) + 1, pts[i]);
        GeomAPI_Interpolate interpolate(array, closed, 1e-9);
        interpolate.Perform();
        if (!interpolate.IsDone()) return fail(error, "The curve could not be made through its points.");
        return BRepBuilderAPI_MakeEdge(interpolate.Curve()).Edge();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("The curve failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape ellipse(const gp_Pnt& center, const gp_Dir& normal, const gp_Dir& xDirection, double majorRadius,
                     double minorRadius, QString* error) {
    return ellipseArc(center, normal, xDirection, majorRadius, minorRadius, 0, 360, error);
}

TopoDS_Shape ellipseArc(const gp_Pnt& center, const gp_Dir& normal, const gp_Dir& xDirection, double majorRadius,
                        double minorRadius, double startDeg, double endDeg, QString* error) {
    if (majorRadius <= 0 || minorRadius <= 0) return fail(error, "The radii must be positive.");
    try {
        gp_Ax2 frame;
        if (!ellipseFrame(center, normal, xDirection, frame)) return fail(error, "The directions are not valid.");
        double offset = 0;  // OpenCascade: the major radius along X; otherwise turned by 90 degrees
        if (minorRadius > majorRadius) {
            std::swap(majorRadius, minorRadius);
            frame.Rotate(gp_Ax1(center, normal), M_PI / 2);
            offset = -90;
        }
        const gp_Elips e(frame, majorRadius, minorRadius);
        if (std::abs(endDeg - startDeg) >= 360 - 1e-9) return BRepBuilderAPI_MakeEdge(e).Shape();
        const double a0 = (startDeg + offset) * M_PI / 180, a1 = (endDeg + offset) * M_PI / 180;
        if (std::abs(a1 - a0) < 1e-12) return fail(error, "The start and end angles are the same.");
        GC_MakeArcOfEllipse arc(e, a0, a1, Standard_True);
        if (!arc.IsDone()) return fail(error, "This arc cannot be made.");
        return BRepBuilderAPI_MakeEdge(arc.Value()).Shape();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("OpenCascade error: %1").arg(f.GetMessageString()));
    }
}

namespace {
/// An edge or a wire as a wire (a path, a profile).
TopoDS_Wire asWire(const TopoDS_Shape& shape) {
    if (shape.IsNull()) return TopoDS_Wire();
    if (shape.ShapeType() == TopAbs_WIRE) return TopoDS::Wire(shape);
    if (shape.ShapeType() == TopAbs_EDGE) return BRepBuilderAPI_MakeWire(TopoDS::Edge(shape)).Wire();
    // Several edges / wires (a compound, a sketch): joined into one wire if they connect.
    BRepBuilderAPI_MakeWire maker;
    for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) maker.Add(TopoDS::Edge(ex.Current()));
    return maker.IsDone() ? maker.Wire() : TopoDS_Wire();
}
}  // namespace

TopoDS_Shape sweep(const TopoDS_Shape& profile, const TopoDS_Shape& path, bool keepOrientation, QString* error,
                   const TopoDS_Shape& guide, bool scaleToGuide) {
    try {
        const TopoDS_Wire spine = asWire(path);
        if (spine.IsNull()) return fail(error, "The path must be an edge or connected edges (a wire).");
        const TopoDS_Wire guideWire = guide.IsNull() ? TopoDS_Wire() : asWire(guide);
        if (!guide.IsNull() && guideWire.IsNull()) return fail(error, "The guide must be an edge or connected edges (a wire).");
        if (keepOrientation || !guideWire.IsNull()) {  // a fixed trihedron, or a guide (the section follows it)
            auto one = [&](const TopoDS_Wire& wire, bool solid) -> TopoDS_Shape {
                BRepOffsetAPI_MakePipeShell pipe(spine);
                if (!guideWire.IsNull())
                    pipe.SetMode(guideWire, Standard_True, scaleToGuide ? BRepFill_ContactOnBorder : BRepFill_NoContact);
                else
                    pipe.SetMode(gp_Ax2(gp::Origin(), gp::DZ(), gp::DX()));
                pipe.Add(wire, Standard_False, !guideWire.IsNull());  // (with a guide: the profile turned to meet it)
                pipe.Build(progress());
                if (!pipe.IsDone()) return TopoDS_Shape();
                if (solid && !pipe.MakeSolid()) return TopoDS_Shape();
                return pipe.Shape();
            };
            std::vector<TopoDS_Shape> pieces;
            if (TopExp_Explorer(profile, TopAbs_FACE).More()) {
                for (TopExp_Explorer fx(profile, TopAbs_FACE); fx.More(); fx.Next()) {
                    const TopoDS_Face face = TopoDS::Face(fx.Current());
                    const TopoDS_Wire outer = BRepTools::OuterWire(face);
                    TopoDS_Shape solid = one(outer, true);
                    if (solid.IsNull()) return fail(error, "The sweep failed.");
                    for (TopExp_Explorer wx(face, TopAbs_WIRE); wx.More(); wx.Next()) {  // holes cut out
                        if (wx.Current().IsSame(outer)) continue;
                        const TopoDS_Shape hole = one(TopoDS::Wire(wx.Current()), true);
                        if (hole.IsNull()) return fail(error, "The sweep of a hole failed.");
                        solid = BRepAlgoAPI_Cut(solid, hole).Shape();
                    }
                    pieces.push_back(solid);
                }
            } else {
                const TopoDS_Wire wire = asWire(profile);
                if (wire.IsNull()) return fail(error, "The profile must be edges, a wire or faces.");
                const TopoDS_Shape surface = one(wire, false);
                if (surface.IsNull()) return fail(error, "The sweep failed.");
                pieces.push_back(surface);
            }
            return piecesOf(pieces);
        }
        BRepOffsetAPI_MakePipe pipe(spine, profile);
        pipe.Build(progress());
        if (!pipe.IsDone() || pipe.Shape().IsNull()) return fail(error, "The sweep failed.");
        return pipe.Shape();
    } catch (const Standard_Failure& f) {
        return fail(error, QString("The sweep failed (OpenCascade: %1).").arg(f.GetMessageString()));
    }
}

namespace {
/// One closed or open wire swept helically: along the axis (the spine), turned by an auxiliary
/// helix (exact screw motion, whatever the profile's distance to the axis).
TopoDS_Shape helicalWire(const TopoDS_Wire& wire, const gp_Ax1& axis, double pitch, double turns, bool leftHanded,
                         bool solid, QString* error) {
    const double height = pitch * turns;
    const double angle = 2 * M_PI * turns * (leftHanded ? -1 : 1);
    // Off the axis: the spine is the helix drawn by the profile's center, its frame turned by a helix inside
    // it: the screw motion exactly. The axis spine below turned the wrong way with
    // small pitches.
    {
        const gp_Pnt c = centerOf({wire});
        const gp_Vec d(axis.Direction());
        const gp_Pnt foot = axis.Location().Translated(d * gp_Vec(axis.Location(), c).Dot(d));
        const double radius = foot.Distance(c);
        Bnd_Box box;
        BRepBndLib::Add(wire, box);
        const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
        if (radius > 1e-6 * size) {
            const gp_Ax3 frame(foot, axis.Direction(), gp_Dir(gp_Vec(foot, c)));
            Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(frame, radius);
            Handle(Geom2d_Line) line2d = new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(angle, height));  // u is an angle
            TopoDS_Edge spine = BRepBuilderAPI_MakeEdge(line2d, cylinder, 0, std::hypot(angle, height)).Edge();
            BRepLib::BuildCurves3d(spine);
            // The trihedron's normal points from the spine to a helix of half the radius (the same angle and
            // height: towards the axis, whatever the pitch).
            Handle(Geom_CylindricalSurface) inner = new Geom_CylindricalSurface(frame, radius / 2);
            Handle(Geom2d_Line) inner2d = new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(angle, height));
            TopoDS_Edge guide =
                BRepBuilderAPI_MakeEdge(inner2d, inner, 0, std::hypot(angle, height)).Edge();
            BRepLib::BuildCurves3d(guide);
            BRepOffsetAPI_MakePipeShell pipe(BRepBuilderAPI_MakeWire(spine).Wire());
            pipe.SetMode(BRepBuilderAPI_MakeWire(guide).Wire(), Standard_True, BRepFill_NoContact);
            pipe.Add(wire, Standard_False, Standard_False);
            pipe.Build(progress());
            if (pipe.IsDone() && (!solid || pipe.MakeSolid())) return pipe.Shape();
        }
    }
    const gp_Pnt o = axis.Location();
    const TopoDS_Edge line = BRepBuilderAPI_MakeEdge(o, o.Translated(gp_Vec(axis.Direction()) * height)).Edge();
    // The auxiliary helix: on a cylinder of radius 1 (any radius gives the same turning).
    const gp_Ax3 frame(o, axis.Direction());
    Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(frame, 1.0);
    const gp_Dir2d along(angle, height);
    Handle(Geom2d_Line) line2d = new Geom2d_Line(gp_Pnt2d(0, 0), along);
    const double length = std::hypot(angle, height);
    TopoDS_Edge helix = BRepBuilderAPI_MakeEdge(line2d, cylinder, 0, length).Edge();
    BRepLib::BuildCurves3d(helix);
    BRepOffsetAPI_MakePipeShell pipe(BRepBuilderAPI_MakeWire(line).Wire());
    pipe.SetMode(BRepBuilderAPI_MakeWire(helix).Wire(), Standard_False, BRepFill_NoContact);
    pipe.Add(wire, Standard_False, Standard_False);
    pipe.Build(progress());
    if (!pipe.IsDone()) {
        fail(error, "The helical sweep failed.");
        return TopoDS_Shape();
    }
    if (solid && !pipe.MakeSolid()) {
        fail(error, "The helical sweep could not be closed into a solid.");
        return TopoDS_Shape();
    }
    return pipe.Shape();
}
}  // namespace

TopoDS_Shape helicalSweep(const TopoDS_Shape& profile, const gp_Ax1& givenAxis, double pitch, double turns,
                          bool leftHanded, QString* error) {
    if (std::abs(pitch) < 1e-12) return fail(error, "The pitch must not be 0.");
    if (turns <= 0) return fail(error, "The number of turns must be positive.");
    try {
        // The spine starts where the profile is along the axis (a profile far from the axis edge's start
        // turned the wrong way with one sign of the pitch).
        gp_Ax1 axis = givenAxis;
        {
            const gp_Pnt c = centerOf({profile});
            const gp_Vec d(givenAxis.Direction());
            axis.SetLocation(givenAxis.Location().Translated(d * gp_Vec(givenAxis.Location(), c).Dot(d)));
        }
        // Faces: their outer wire swept into a solid, their holes' solids cut out.
        std::vector<TopoDS_Shape> results;
        bool faces = false;
        for (TopExp_Explorer ex(profile, TopAbs_FACE); ex.More(); ex.Next()) {
            faces = true;
            const TopoDS_Face face = TopoDS::Face(ex.Current());
            const TopoDS_Wire outer = BRepTools::OuterWire(face);
            TopoDS_Shape body = helicalWire(outer, axis, pitch, turns, leftHanded, true, error);
            if (body.IsNull()) return TopoDS_Shape();
            for (TopExp_Explorer w(face, TopAbs_WIRE); w.More(); w.Next()) {
                if (w.Current().IsSame(outer)) continue;
                const TopoDS_Shape hole = helicalWire(TopoDS::Wire(w.Current()), axis, pitch, turns, leftHanded, true, error);
                if (hole.IsNull()) return TopoDS_Shape();
                body = BRepAlgoAPI_Cut(body, hole).Shape();
            }
            results.push_back(body);
        }
        if (!faces) {  // lines: each wire (or the connected edges) swept into a surface
            bool wires = false;
            for (TopExp_Explorer ex(profile, TopAbs_WIRE); ex.More(); ex.Next()) {
                wires = true;
                const TopoDS_Shape s = helicalWire(TopoDS::Wire(ex.Current()), axis, pitch, turns, leftHanded, false, error);
                if (s.IsNull()) return TopoDS_Shape();
                results.push_back(s);
            }
            for (TopExp_Explorer ex(profile, TopAbs_EDGE, TopAbs_WIRE); ex.More() && !wires; ex.Next()) {
                const TopoDS_Shape s = helicalWire(BRepBuilderAPI_MakeWire(TopoDS::Edge(ex.Current())).Wire(), axis,
                                                   pitch, turns, leftHanded, false, error);
                if (s.IsNull()) return TopoDS_Shape();
                results.push_back(s);
            }
        }
        if (results.empty())  // points: each one gives a helix (as a revolution gives a circle)
            for (TopExp_Explorer ex(profile, TopAbs_VERTEX); ex.More(); ex.Next()) {
                const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(ex.Current()));
                const gp_Pnt o = axis.Location();
                const gp_Vec d(axis.Direction());
                const gp_Pnt foot = o.Translated(d * gp_Vec(o, p).Dot(d));
                const double radius = foot.Distance(p);
                const double height = pitch * turns;
                if (radius < 1e-9) {  // on the axis: a straight segment along it
                    results.push_back(BRepBuilderAPI_MakeEdge(p, p.Translated(d * height)).Edge());
                    continue;
                }
                const gp_Ax3 frame(foot, axis.Direction(), gp_Dir(gp_Vec(foot, p)));
                Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(frame, radius);
                const double angle = 2 * M_PI * turns * (leftHanded ? -1 : 1);
                Handle(Geom2d_Line) line2d = new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(angle, height));
                TopoDS_Edge helix = BRepBuilderAPI_MakeEdge(line2d, cylinder, 0, std::hypot(angle, height)).Edge();
                BRepLib::BuildCurves3d(helix);
                results.push_back(helix);
            }
        if (results.empty()) return fail(error, "Nothing to sweep: points, edges, wires or faces.");
        if (results.size() == 1) return results.front();
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (const TopoDS_Shape& s : results) builder.Add(all, s);
        return all;
    } catch (const Standard_Failure& f) {
        return fail(error, QString("The helical sweep failed (OpenCascade: %1).").arg(f.GetMessageString()));
    }
}

TopoDS_Shape circle3(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c, QString* error) {
    try {
        GC_MakeCircle maker(a, b, c);
        if (!maker.IsDone()) return fail(error, "The three points are aligned or coincident.");
        return BRepBuilderAPI_MakeEdge(maker.Value()).Shape();
    } catch (const Standard_Failure&) {
        return fail(error, "The three points are aligned or coincident.");
    }
}

TopoDS_Shape arc3(const gp_Pnt& start, const gp_Pnt& middle, const gp_Pnt& end, QString* error) {
    try {
        GC_MakeArcOfCircle maker(start, middle, end);
        if (!maker.IsDone()) return fail(error, "The three points are aligned or coincident.");
        return BRepBuilderAPI_MakeEdge(maker.Value()).Shape();
    } catch (const Standard_Failure&) {
        return fail(error, "The three points are aligned or coincident.");
    }
}

TopoDS_Shape arcCenter(const gp_Pnt& center, const gp_Pnt& start, const gp_Pnt& end, QString* error) {
    const gp_Vec u(center, start), v(center, end);
    if (u.Magnitude() < kTolerance || v.Magnitude() < kTolerance)
        return fail(error, "The points must differ from the center.");
    const gp_Vec n = u.Crossed(v);
    if (n.Magnitude() < kTolerance * u.Magnitude()) return fail(error, "The three points are aligned.");
    try {
        const gp_Circ c(gp_Ax2(center, gp_Dir(n), gp_Dir(u)), u.Magnitude());
        const double angle = u.Angle(v);  // from the start, towards the end point
        return BRepBuilderAPI_MakeEdge(c, 0.0, angle).Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

/// The face bounded by a closed wire: planar when it is, otherwise a surface
/// stretched over the contour (OpenCascade's n-sided filling, the edges as C0
/// boundary constraints). Null if none can be made.
static TopoDS_Shape faceOnContour(const TopoDS_Wire& wire, QString* error) {
    BRepBuilderAPI_MakeFace planar(wire, Standard_True);
    if (planar.IsDone()) return planar.Shape();
    try {
        BRepOffsetAPI_MakeFilling filling;
        for (TopExp_Explorer e(wire, TopAbs_EDGE); e.More(); e.Next())
            filling.Add(TopoDS::Edge(e.Current()), GeomAbs_C0, Standard_True);
        filling.Build(progress());
        if (filling.IsDone() && !filling.Shape().IsNull()) return filling.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("No surface over this contour (OpenCascade: %1).").arg(e.GetMessageString()));
    }
    return fail(error, "No surface over this contour.");
}

namespace {
Handle(Message_ProgressIndicator) gProgress;  // the running computation's (its Stop), or none
}
void setProgress(const Handle(Message_ProgressIndicator)& indicator) { gProgress = indicator; }
Message_ProgressRange progress() { return gProgress.IsNull() ? Message_ProgressRange() : gProgress->Start(); }

TopoDS_Shape faceOf(const TopoDS_Shape& closedCurve, QString* error) {
    try {
        TopoDS_Wire wire = closedCurve.ShapeType() == TopAbs_WIRE
                               ? TopoDS::Wire(closedCurve)
                               : BRepBuilderAPI_MakeWire(TopoDS::Edge(closedCurve)).Wire();
        if (!BRep_Tool::IsClosed(wire)) return fail(error, "The contour is not closed.");
        return faceOnContour(wire, error);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape plane(const gp_Pnt& center, const gp_Vec& normal, double size, QString* error) {
    if (normal.Magnitude() < 1e-12) return fail(error, "The normal is null.");
    if (!(size > 0)) return fail(error, "The size must be positive.");
    const gp_Pln pln(gp_Ax3(center, gp_Dir(normal)));
    return BRepBuilderAPI_MakeFace(pln, -size / 2, size / 2, -size / 2, size / 2).Shape();
}

namespace {
/// The curve under a trimmed curve (the whole geometry).
Handle(Geom_Curve) basisCurve(Handle(Geom_Curve) c) {
    while (auto t = Handle(Geom_TrimmedCurve)::DownCast(c)) c = t->BasisCurve();
    return c;
}
Handle(Geom_Surface) basisSurface(Handle(Geom_Surface) s) {
    while (auto t = Handle(Geom_RectangularTrimmedSurface)::DownCast(s)) s = t->BasisSurface();
    return s;
}
}  // namespace

TopoDS_Shape restoreEdge(const TopoDS_Shape& shape, double tMin, double tMax, QString* error) {
    if (shape.IsNull() || shape.ShapeType() != TopAbs_EDGE) return fail(error, "Not an edge.");
    if (!(tMin < tMax)) return fail(error, "The minimum must be below the maximum.");
    const TopoDS_Edge edge = TopoDS::Edge(shape);
    double f = 0, l = 0;
    Handle(Geom_Curve) c = BRep_Tool::Curve(edge, f, l);  // placed
    if (c.IsNull()) return fail(error, "The edge has no curve.");
    if (edge.Orientation() == TopAbs_REVERSED) {  // 0 at the edge's first vertex
        const double nf = c->ReversedParameter(l), nl = c->ReversedParameter(f);
        c = c->Reversed();
        f = nf;
        l = nl;
    }
    c = Handle(Geom_Curve)::DownCast(basisCurve(c)->Copy());
    double a = f + (l - f) * tMin, b = f + (l - f) * tMax;
    try {
        if (c->IsPeriodic()) {
            if (b - a > c->Period() + Precision::PConfusion()) return fail(error, "More than one turn.");
        } else if (a < c->FirstParameter() - Precision::PConfusion() || b > c->LastParameter() + Precision::PConfusion()) {
            auto bounded = Handle(Geom_BoundedCurve)::DownCast(c);
            if (bounded.IsNull()) return fail(error, "The curve cannot go that far.");
            // Points beyond the ends (along the end tangents), the curve extended to them,
            // their parameters found again on it.
            auto beyond = [&](double end, double t) {
                gp_Pnt p;
                gp_Vec d;
                c->D1(end, p, d);
                return p.Translated(d * (t - end));
            };
            const gp_Pnt pa = a < c->FirstParameter() ? beyond(c->FirstParameter(), a) : c->Value(a);
            const gp_Pnt pb = b > c->LastParameter() ? beyond(c->LastParameter(), b) : c->Value(b);
            if (b > c->LastParameter()) GeomLib::ExtendCurveToPoint(bounded, pb, 2, Standard_True);
            if (a < c->FirstParameter()) GeomLib::ExtendCurveToPoint(bounded, pa, 2, Standard_False);
            c = bounded;
            GeomAPI_ProjectPointOnCurve onA(pa, c), onB(pb, c);
            if (onA.NbPoints() == 0 || onB.NbPoints() == 0) return fail(error, "The curve could not be extended.");
            a = onA.LowerDistanceParameter();
            b = onB.LowerDistanceParameter();
            if (!(a < b)) return fail(error, "The curve could not be extended.");
        }
        BRepBuilderAPI_MakeEdge make(c, a, b);
        if (!make.IsDone()) return fail(error, "No edge could be made.");
        return make.Edge();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("The edge could not be made: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape faceOnFace(const TopoDS_Shape& faceShape, const std::vector<TopoDS_Shape>& contour, QString* error) {
    TopExp_Explorer faces(faceShape, TopAbs_FACE);
    if (!faces.More()) return fail(error, "Click a face (its surface is used).");
    const TopoDS_Face source = TopoDS::Face(faces.Current());
    if (contour.empty()) return fail(error, "Click the edges or wires of the contour.");
    if (!allOfTypes(contour, {TopAbs_EDGE, TopAbs_WIRE})) return fail(error, "The contour: edges or wires.");
    try {
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(source);  // placed
        if (surface.IsNull()) return fail(error, "The face has no surface.");
        Bnd_Box box;
        for (const TopoDS_Shape& c : contour) BRepBndLib::Add(c, box);
        const double size = box.IsVoid() ? 1 : std::sqrt(box.SquareExtent());
        const double gap = std::max(kTolerance, 1e-5 * size);  // ends this close: joined
        const auto wires = connectEdges(collect(contour, TopAbs_EDGE), gap);
        if (wires.IsNull() || wires->IsEmpty()) return fail(error, "The contour has no edges.");
        for (int i = 1; i <= wires->Length(); ++i) {
            TopoDS_Vertex first, last;
            TopExp::Vertices(TopoDS::Wire(wires->Value(i)), first, last);
            if (!first.IsNull() && !last.IsNull() && !first.IsSame(last) &&
                BRep_Tool::Pnt(first).Distance(BRep_Tool::Pnt(last)) > gap)
                return fail(error, "A contour is not closed.");
        }
        // As Salome does: the wires on the surface, their curves on it (pcurves) made by projection and their
        // tolerances fitted by the shape healing.
        BRepBuilderAPI_MakeFace make(surface, TopoDS::Wire(wires->Value(1)), Standard_True);
        if (!make.IsDone()) return fail(error, "No face could be made on this surface.");
        for (int i = 2; i <= wires->Length(); ++i) make.Add(TopoDS::Wire(wires->Value(i)));
        Handle(ShapeFix_Face) fix = new ShapeFix_Face(make.Face());
        fix->SetPrecision(gap);
        fix->SetMaxTolerance(std::max(gap, 0.1 * size));
        fix->FixOrientationMode() = 1;  // the outer contour outside, the holes inside
        fix->Perform();
        TopoDS_Shape result = fix->Result();
        if (!BRepCheck_Analyzer(result).IsValid()) {
            Handle(ShapeFix_Shape) more = new ShapeFix_Shape(result);
            more->SetPrecision(gap);
            more->SetMaxTolerance(std::max(gap, 0.1 * size));
            more->Perform();
            result = more->Shape();
        }
        if (result.IsNull() || !TopExp_Explorer(result, TopAbs_FACE).More() || !BRepCheck_Analyzer(result).IsValid())
            return fail(error, "The contour does not fit on this face's surface.");
        if (source.Orientation() == TopAbs_REVERSED) result.Reverse();  // (its normal: the source face's)
        return result;
    } catch (const Standard_Failure& e) {
        return fail(error, QString("No face on this surface (OpenCascade: %1).").arg(e.GetMessageString()));
    }
}

TopoDS_Shape restoreFace(const TopoDS_Shape& shape, double uMin, double uMax, double vMin, double vMax,
                         QString* error) {
    if (shape.IsNull() || shape.ShapeType() != TopAbs_FACE) return fail(error, "Not a face.");
    if (!(uMin < uMax) || !(vMin < vMax)) return fail(error, "The minimums must be below the maximums.");
    const TopoDS_Face face = TopoDS::Face(shape);
    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    Handle(Geom_Surface) s = BRep_Tool::Surface(face);  // placed
    if (s.IsNull()) return fail(error, "The face has no surface.");
    s = Handle(Geom_Surface)::DownCast(basisSurface(s)->Copy());
    double a = u0 + (u1 - u0) * uMin, b = u0 + (u1 - u0) * uMax;
    double c = v0 + (v1 - v0) * vMin, d = v0 + (v1 - v0) * vMax;
    try {
        double su0 = 0, su1 = 0, sv0 = 0, sv1 = 0;
        s->Bounds(su0, su1, sv0, sv1);
        const double eps = Precision::PConfusion();
        // Beyond a bounded surface's own bounds: extended there by the length the
        // parameters ask for (measured along the boundary's middle).
        auto bounded = Handle(Geom_BoundedSurface)::DownCast(s);
        auto extend = [&](bool inU, bool after, double target) {
            if (bounded.IsNull()) return false;
            const double edge = inU ? (after ? su1 : su0) : (after ? sv1 : sv0);
            const double mid = inU ? (std::max(c, sv0) + std::min(d, sv1)) / 2 : (std::max(a, su0) + std::min(b, su1)) / 2;
            gp_Pnt p;
            gp_Vec du, dv;
            if (inU) s->D1(edge, mid, p, du, dv);
            else s->D1(mid, edge, p, du, dv);
            const double length = (inU ? du : dv).Magnitude() * std::abs(target - edge);
            if (length < Precision::Confusion()) return true;
            GeomLib::ExtendSurfByLength(bounded, length, 2, inU, after);
            s = bounded;
            s->Bounds(su0, su1, sv0, sv1);
            return true;
        };
        if (!s->IsUPeriodic()) {
            if (b > su1 + eps && !extend(true, true, b)) return fail(error, "The surface cannot go that far in U.");
            if (a < su0 - eps && !extend(true, false, a)) return fail(error, "The surface cannot go that far in U.");
            if (b > su1 + eps) b = su1;
            if (a < su0 - eps) a = su0;
        } else if (b - a > s->UPeriod() + eps) {
            return fail(error, "More than one turn in U.");
        }
        if (!s->IsVPeriodic()) {
            if (d > sv1 + eps && !extend(false, true, d)) return fail(error, "The surface cannot go that far in V.");
            if (c < sv0 - eps && !extend(false, false, c)) return fail(error, "The surface cannot go that far in V.");
            if (d > sv1 + eps) d = sv1;
            if (c < sv0 - eps) c = sv0;
        } else if (d - c > s->VPeriod() + eps) {
            return fail(error, "More than one turn in V.");
        }
        BRepBuilderAPI_MakeFace make(s, a, b, c, d, Precision::Confusion());
        if (!make.IsDone()) return fail(error, "No face could be made.");
        TopoDS_Shape result = make.Face();
        if (face.Orientation() == TopAbs_REVERSED) result.Reverse();
        return result;
    } catch (const Standard_Failure& e) {
        return fail(error, QString("The face could not be made: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape offset(const TopoDS_Shape& shape, double distance, bool fill, QString* error) {
    if (shape.IsNull()) return fail(error, "Nothing to offset.");
    if (std::abs(distance) < kTolerance) return fail(error, "An offset of 0 makes no shape.");
    try {
        BRepOffset_MakeOffset maker;
        maker.Initialize(shape, distance, 1e-6 * std::max(1.0, std::abs(distance)), BRepOffset_Skin, false, false,
                         GeomAbs_Arc, fill);  // fill: thickening, the solid between both
        maker.MakeOffsetShape();
        if (!maker.IsDone() || maker.Shape().IsNull())
            return fail(error, QString("OpenCascade could not make the offset (error %1).").arg(int(maker.Error())));
        return maker.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("Offset failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape sew(const std::vector<TopoDS_Shape>& shapes, double tolerance, bool nonManifold, int* freeEdges,
                 QString* error) {
    if (!(tolerance > 0)) return fail(error, "The tolerance must be positive.");
    if (shapes.empty()) return fail(error, "Nothing to sew.");
    BRepBuilderAPI_Sewing sewing(tolerance, Standard_True, Standard_True, Standard_True, nonManifold);
    for (const TopoDS_Shape& s : shapes) sewing.Add(s);
    sewing.Perform(progress());
    const TopoDS_Shape result = sewing.SewedShape();
    if (result.IsNull()) return fail(error, "The sewing failed.");
    if (freeEdges) *freeEdges = sewing.NbFreeEdges();
    return result;
}

TopoDS_Shape planeThroughPoints(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c, double size, QString* error) {
    if (!(size > 0)) return fail(error, "The size must be positive.");
    const gp_Vec ab(a, b), ac(a, c);
    const double scale = std::max({ab.Magnitude(), ac.Magnitude(), gp_Vec(b, c).Magnitude()});
    if (scale < Precision::Confusion()) return fail(error, "The points are at the same place.");
    const gp_Vec n = ab.Crossed(ac);
    if (n.Magnitude() <= 1e-9 * scale * scale) return fail(error, "The points are on one line.");
    const gp_Pnt center((a.XYZ() + b.XYZ() + c.XYZ()) / 3);
    const gp_Vec x = ab.Magnitude() > Precision::Confusion() ? ab : ac;
    const gp_Pln pln(gp_Ax3(center, gp_Dir(n), gp_Dir(x)));
    return BRepBuilderAPI_MakeFace(pln, -size / 2, size / 2, -size / 2, size / 2).Shape();
}

TopoDS_Shape rectangle(const gp_Pnt& at, int plane, double width, double height, bool centered,
                       QString* error) {
    if (width <= 0 || height <= 0) return fail(error, "The sizes must be positive.");
    const gp_Vec axes[3][2] = {{gp_Vec(1, 0, 0), gp_Vec(0, 1, 0)},
                               {gp_Vec(0, 1, 0), gp_Vec(0, 0, 1)},
                               {gp_Vec(0, 0, 1), gp_Vec(1, 0, 0)}};
    const gp_Vec du = axes[plane][0] * width, dv = axes[plane][1] * height;
    const gp_Pnt p0 = centered ? at.Translated(-(du + dv) / 2) : at;
    BRepBuilderAPI_MakePolygon poly(p0, p0.Translated(du), p0.Translated(du + dv), p0.Translated(dv),
                                    Standard_True);
    return BRepBuilderAPI_MakeFace(poly.Wire(), Standard_True).Shape();
}

TopoDS_Shape connected(const std::vector<TopoDS_Shape>& shapes) {
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    if (shapes.empty()) return compound;
    const TopAbs_ShapeEnum type = shapes.front().ShapeType();
    const bool faces = type == TopAbs_FACE, edges = type == TopAbs_EDGE;
    if (!faces && !edges) {
        if (shapes.size() == 1) return shapes.front();
        for (const TopoDS_Shape& s : shapes) builder.Add(compound, s);
        return compound;
    }
    // Union-find on the shared boundaries (edges of faces, vertices of edges).
    const TopAbs_ShapeEnum link = faces ? TopAbs_EDGE : TopAbs_VERTEX;
    std::vector<size_t> root(shapes.size());
    for (size_t i = 0; i < root.size(); ++i) root[i] = i;
    std::function<size_t(size_t)> find = [&](size_t i) { return root[i] == i ? i : root[i] = find(root[i]); };
    TopTools_IndexedDataMapOfShapeListOfShape unused;
    std::map<int, size_t> firstOwner;  // boundary index -> first shape holding it
    TopTools_IndexedMapOfShape boundaries;
    for (size_t i = 0; i < shapes.size(); ++i)
        for (TopExp_Explorer ex(shapes[i], link); ex.More(); ex.Next()) {
            const int b = boundaries.Add(ex.Current());
            auto [it, fresh] = firstOwner.emplace(b, i);
            if (!fresh) root[find(i)] = find(it->second);
        }
    std::map<size_t, std::vector<size_t>> groups;
    for (size_t i = 0; i < shapes.size(); ++i) groups[find(i)].push_back(i);
    std::vector<TopoDS_Shape> pieces;
    for (const auto& [r, members] : groups) {
        if (faces) {
            TopoDS_Shell shell;
            builder.MakeShell(shell);
            for (size_t i : members) builder.Add(shell, shapes[i]);
            pieces.push_back(shell);
        } else {
            TopoDS_Wire wire;
            builder.MakeWire(wire);
            for (size_t i : members) builder.Add(wire, shapes[i]);
            pieces.push_back(wire);
        }
    }
    if (pieces.size() == 1) return pieces.front();
    for (const TopoDS_Shape& s : pieces) builder.Add(compound, s);
    return compound;
}

TopoDS_Shape copy(const TopoDS_Shape& shape) {
    return BRepBuilderAPI_Copy(shape).Shape();
}

TopoDS_Shape filling(const std::vector<TopoDS_Shape>& profiles, bool smooth, QString* error) {
    if (profiles.size() < 2) return fail(error, "Select at least two profiles (edges or wires).");
    try {
        std::vector<TopoDS_Wire> wires;
        if (!alignedWires(profiles, wires, error)) return TopoDS_Shape();
        BRepOffsetAPI_ThruSections sections(Standard_False, smooth ? Standard_False : Standard_True);
        sections.CheckCompatibility(Standard_False);  // already aligned
        for (const TopoDS_Wire& w : wires) sections.AddWire(w);
        sections.Build(progress());
        if (!sections.IsDone()) return fail(error, "No surface goes through these profiles.");
        return sections.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

namespace {
/// A 2D fillet (radius) or chamfer (two distances) at each given vertex: planar faces through OpenCascade's 2D tool,
/// planar wires junction by junction (the two edges meeting there trimmed, the new edge between them).
TopoDS_Shape corners2d(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& vertices,
                       const std::vector<std::pair<double, double>>& values, bool fillet, QString* error) {
    if (vertices.empty()) return fail(error, "Click the points (vertices) to round.");
    auto valueAt = [&](const TopoDS_Vertex& v, std::pair<double, double>& value) {  // (the same vertex, or at its place)
        const gp_Pnt at = BRep_Tool::Pnt(v);
        for (size_t i = 0; i < vertices.size(); ++i)
            if (vertices[i].IsSame(v) ||
                (vertices[i].ShapeType() == TopAbs_VERTEX && BRep_Tool::Pnt(TopoDS::Vertex(vertices[i])).Distance(at) < 1e-7)) {
                value = i < values.size() ? values[i] : values.back();
                return true;
            }
        return false;
    };
    try {
        Handle(BRepTools_ReShape) reshape = new BRepTools_ReShape;
        int done = 0;
        // Planar faces: their corners.
        for (TopExp_Explorer f(shape, TopAbs_FACE); f.More(); f.Next()) {
            const TopoDS_Face face = TopoDS::Face(f.Current());
            if (BRepAdaptor_Surface(face, Standard_False).GetType() != GeomAbs_Plane) continue;
            BRepFilletAPI_MakeFillet2d maker(face);
            TopTools_IndexedDataMapOfShapeListOfShape edgesAt;
            TopExp::MapShapesAndAncestors(face, TopAbs_VERTEX, TopAbs_EDGE, edgesAt);
            int here = 0;
            for (int i = 1; i <= edgesAt.Extent(); ++i) {
                const TopoDS_Vertex v = TopoDS::Vertex(edgesAt.FindKey(i));
                std::pair<double, double> value;
                if (!valueAt(v, value)) continue;
                if (fillet) {
                    maker.AddFillet(v, value.first);
                } else {
                    if (edgesAt(i).Extent() != 2) continue;
                    maker.AddChamfer(TopoDS::Edge(edgesAt(i).First()), TopoDS::Edge(edgesAt(i).Last()), value.first, value.second);
                }
                if (maker.Status() != ChFi2d_IsDone) return fail(error, fillet ? "This corner cannot be rounded (radius too big?)." : "This corner cannot be cut (distances too big?).");
                ++here;
            }
            if (!here) continue;
            maker.Build(progress());
            if (!maker.IsDone()) return fail(error, "The face's corners cannot be changed.");
            reshape->Replace(face, maker.Shape());
            done += here;
        }
        // Planar wires outside faces: their junctions.
        TopTools_IndexedMapOfShape inFaces;
        for (TopExp_Explorer f(shape, TopAbs_FACE); f.More(); f.Next()) TopExp::MapShapes(f.Current(), TopAbs_WIRE, inFaces);
        for (TopExp_Explorer w(shape, TopAbs_WIRE); w.More(); w.Next()) {
            if (inFaces.Contains(w.Current())) continue;
            const TopoDS_Wire wire = TopoDS::Wire(w.Current());
            BRepLib_FindSurface plane(wire, -1, Standard_True);
            if (!plane.Found()) continue;
            const gp_Pln pln = Handle(Geom_Plane)::DownCast(plane.Surface())->Pln();
            std::vector<TopoDS_Edge> edges;  // in order; joint i: between edges i and i + 1 (the last and the first: closed)
            for (BRepTools_WireExplorer e(wire); e.More(); e.Next()) {
                // (in the wire's sense: the 2D tools read an edge from its own start)
                TopoDS_Edge edge = e.Current();
                if (edge.Orientation() == TopAbs_REVERSED) {
                    double f = 0, l = 0;
                    const Handle(Geom_Curve) c = BRep_Tool::Curve(edge, f, l);
                    if (!c.IsNull()) edge = BRepBuilderAPI_MakeEdge(c->Reversed(), c->ReversedParameter(l), c->ReversedParameter(f)).Edge();
                }
                edges.push_back(edge);
            }
            const size_t n = edges.size();
            const bool closed = BRep_Tool::IsClosed(wire) && n > 1;
            auto jointOf = [&](size_t i) {  // the vertex shared by edges i and (i + 1) % n
                TopoDS_Vertex a1, b1, a2, b2;
                TopExp::Vertices(edges[i], a1, b1, Standard_True);
                TopExp::Vertices(edges[(i + 1) % n], a2, b2, Standard_True);
                return b1;
            };
            std::vector<TopoDS_Vertex> joints;
            for (size_t i = 0; i + 1 < n || (closed && i < n); ++i) joints.push_back(jointOf(i));
            std::vector<TopoDS_Edge> cur = edges, after(n);  // after[i]: the new edge after edge i
            int here = 0;
            for (size_t i = 0; i < joints.size(); ++i) {
                std::pair<double, double> value;
                if (!valueAt(joints[i], value)) continue;
                const size_t a = i, b = (i + 1) % n;
                const gp_Pnt at = BRep_Tool::Pnt(joints[i]);
                TopoDS_Edge e1, e2, made;
                if (fillet) {
                    ChFi2d_FilletAPI api(cur[a], cur[b], pln);
                    if (!api.Perform(value.first)) return fail(error, "This junction cannot be rounded (radius too big?).");
                    made = api.Result(at, e1, e2);
                } else {
                    ChFi2d_ChamferAPI api(cur[a], cur[b]);
                    if (!api.Perform()) return fail(error, "This junction cannot be cut.");
                    made = api.Result(e1, e2, value.first, value.second);
                }
                if (made.IsNull() || e1.IsNull() || e2.IsNull()) return fail(error, "This junction cannot be changed (too big?).");
                cur[a] = e1;
                cur[b] = e2;
                after[a] = made;
                ++here;
            }
            std::vector<TopoDS_Edge> result;
            for (size_t i = 0; i < n; ++i) {
                result.push_back(cur[i]);
                if (!after[i].IsNull()) result.push_back(after[i]);
            }
            if (!here) continue;
            // Joined end to end again (the edges given back by the 2D tools share no vertex).
            TopTools_IndexedMapOfShape pieces;
            for (const TopoDS_Edge& e : result) pieces.Add(e);
            Bnd_Box box;
            BRepBndLib::Add(wire, box);
            const auto wires = connectEdges(pieces, std::max(kTolerance, 1e-6 * std::sqrt(box.SquareExtent())));
            if (wires.IsNull() || wires->Length() != 1) return fail(error, "The wire cannot be made again.");
            reshape->Replace(wire, wires->Value(1));
            done += here;
        }
        if (!done) return fail(error, "None of these points is a corner of a planar face or a junction of a planar wire.");
        return reshape->Apply(shape);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}
}  // namespace

TopoDS_Shape fillet2d(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& vertices, const std::vector<double>& radii,
                      QString* error) {
    std::vector<std::pair<double, double>> values;
    for (double r : radii) values.push_back({r, r});
    if (values.empty()) return fail(error, "A radius is needed.");
    return corners2d(shape, vertices, values, true, error);
}

TopoDS_Shape chamfer2d(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& vertices,
                       const std::vector<std::pair<double, double>>& distances, QString* error) {
    if (distances.empty()) return fail(error, "A distance is needed.");
    return corners2d(shape, vertices, distances, false, error);
}

namespace {
/// A curve (an edge or a wire's edges joined) as one B-spline, its parameter range kept.
Handle(Geom_BSplineCurve) bsplineOf(const TopoDS_Shape& shape) {
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    if (edges.IsEmpty()) return nullptr;
    if (edges.Extent() == 1) {
        double f = 0, l = 0;
        Handle(Geom_Curve) curve = BRep_Tool::Curve(TopoDS::Edge(edges(1)), f, l);
        if (curve.IsNull()) return nullptr;
        Handle(Geom_BSplineCurve) b = GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(curve, f, l));
        if (edges(1).Orientation() == TopAbs_REVERSED) b->Reverse();
        return b;
    }
    GeomConvert_CompCurveToBSplineCurve joined;
    for (BRepTools_WireExplorer w(TopoDS::Wire(shape.ShapeType() == TopAbs_WIRE ? shape : BRepBuilderAPI_MakeWire(TopoDS::Edge(edges(1))).Wire())); w.More(); w.Next()) {
        double f = 0, l = 0;
        Handle(Geom_Curve) c = BRep_Tool::Curve(w.Current(), f, l);
        if (c.IsNull()) return nullptr;
        Handle(Geom_BSplineCurve) piece = GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(c, f, l));
        if (w.Current().Orientation() == TopAbs_REVERSED) piece->Reverse();
        if (!joined.Add(piece, 1e-6)) return nullptr;
    }
    return joined.BSplineCurve();
}

/// The curve interpolated again at samples whose parameters map its crossings to common parameters: `at[j]` (its own
/// parameters, increasing) to `common[j]` (in 0..1); the same samples for every curve of a family give them the same
/// knots.
Handle(Geom_BSplineCurve) reparametrized(const Handle(Geom_BSplineCurve)& c, const std::vector<double>& at,
                                         const std::vector<double>& common, const std::vector<double>& samples) {
    std::vector<std::pair<double, double>> map{{0.0, c->FirstParameter()}};  // (common, own)
    for (size_t j = 0; j < at.size(); ++j)
        if (common[j] > map.back().first + 1e-12) map.push_back({common[j], at[j]});
        else map.back().second = at[j];
    if (map.back().first < 1 - 1e-12) map.push_back({1.0, c->LastParameter()});
    else map.back().second = c->LastParameter();
    Handle(TColgp_HArray1OfPnt) points = new TColgp_HArray1OfPnt(1, int(samples.size()));
    Handle(TColStd_HArray1OfReal) params = new TColStd_HArray1OfReal(1, int(samples.size()));
    for (size_t k = 0; k < samples.size(); ++k) {
        const double s = samples[k];
        size_t m = 1;
        while (m + 1 < map.size() && map[m].first < s) ++m;
        const auto [s0, t0] = map[m - 1];
        const auto [s1, t1] = map[m];
        const double t = s1 > s0 ? t0 + (t1 - t0) * (s - s0) / (s1 - s0) : t0;
        points->SetValue(int(k) + 1, c->Value(t));
        params->SetValue(int(k) + 1, s);
    }
    GeomAPI_Interpolate interpolate(points, params, Standard_False, 1e-9);
    interpolate.Perform();
    return interpolate.IsDone() ? interpolate.Curve() : nullptr;
}

/// The poles of the curves interpolating, at parameters `params`, the poles of the same rank of curves (they have the
/// same knots): a surface's poles, the curves' poles along U, the interpolation along V.
Handle(Geom_BSplineSurface) skin(const std::vector<Handle(Geom_BSplineCurve)>& curves, const std::vector<double>& params) {
    const int nu = curves.front()->NbPoles();
    std::vector<Handle(Geom_BSplineCurve)> across;
    for (int k = 1; k <= nu; ++k) {
        Handle(TColgp_HArray1OfPnt) points = new TColgp_HArray1OfPnt(1, int(curves.size()));
        Handle(TColStd_HArray1OfReal) at = new TColStd_HArray1OfReal(1, int(curves.size()));
        for (size_t i = 0; i < curves.size(); ++i) {
            points->SetValue(int(i) + 1, curves[i]->Pole(k));
            at->SetValue(int(i) + 1, params[i]);
        }
        GeomAPI_Interpolate interpolate(points, at, Standard_False, 1e-12);
        interpolate.Perform();
        if (!interpolate.IsDone()) return nullptr;
        across.push_back(interpolate.Curve());
    }
    const Handle(Geom_BSplineCurve)& u = curves.front();
    const Handle(Geom_BSplineCurve)& v = across.front();
    TColgp_Array2OfPnt poles(1, nu, 1, v->NbPoles());
    for (int k = 1; k <= nu; ++k)
        for (int l = 1; l <= v->NbPoles(); ++l) poles(k, l) = across[size_t(k - 1)]->Pole(l);
    TColStd_Array1OfReal uk(1, u->NbKnots()), vk(1, v->NbKnots());
    TColStd_Array1OfInteger um(1, u->NbKnots()), vm(1, v->NbKnots());
    u->Knots(uk);
    u->Multiplicities(um);
    v->Knots(vk);
    v->Multiplicities(vm);
    return new Geom_BSplineSurface(poles, uk, vk, um, vm, u->Degree(), v->Degree());
}

/// Three surfaces made alike: the same degrees and knots (each gets the others' knots).
bool alike(std::vector<Handle(Geom_BSplineSurface)>& s) {
    int du = 0, dv = 0;
    for (const auto& x : s) {
        du = std::max(du, x->UDegree());
        dv = std::max(dv, x->VDegree());
    }
    for (auto& x : s) x->IncreaseDegree(du, dv);
    for (int pass = 0; pass < 2; ++pass)
        for (size_t a = 0; a < s.size(); ++a)
            for (size_t b = 0; b < s.size(); ++b) {
                if (a == b) continue;
                TColStd_Array1OfReal uk(1, s[b]->NbUKnots()), vk(1, s[b]->NbVKnots());
                TColStd_Array1OfInteger um(1, s[b]->NbUKnots()), vm(1, s[b]->NbVKnots());
                s[b]->UKnots(uk);
                s[b]->UMultiplicities(um);
                s[b]->VKnots(vk);
                s[b]->VMultiplicities(vm);
                s[a]->InsertUKnots(uk, um, 1e-10, Standard_False);
                s[a]->InsertVKnots(vk, vm, 1e-10, Standard_False);
            }
    for (const auto& x : s)
        if (x->NbUPoles() != s.front()->NbUPoles() || x->NbVPoles() != s.front()->NbVPoles()) return false;
    return true;
}
}  // namespace

TopoDS_Shape gordon(const std::vector<TopoDS_Shape>& profileShapes, const std::vector<TopoDS_Shape>& guideShapes, QString* error) {
    if (profileShapes.size() < 2 || guideShapes.size() < 2)
        return fail(error, "A network of curves: two profiles and two guides at least.");
    try {
        std::vector<Handle(Geom_BSplineCurve)> profiles, guides;
        for (const TopoDS_Shape& s : profileShapes) profiles.push_back(bsplineOf(s));
        for (const TopoDS_Shape& s : guideShapes) guides.push_back(bsplineOf(s));
        for (const auto& c : profiles) if (c.IsNull()) return fail(error, "A profile is not a curve.");
        for (const auto& c : guides) if (c.IsNull()) return fail(error, "A guide is not a curve.");
        Bnd_Box box;
        for (const TopoDS_Shape& s : profileShapes) BRepBndLib::Add(s, box);
        const double tol = std::max(1e-7, 1e-4 * std::sqrt(box.SquareExtent()));
        // Their crossings: each profile with each guide (parameters on both).
        const size_t m = profiles.size(), n = guides.size();
        std::vector<std::vector<double>> pu(m, std::vector<double>(n)), gv(n, std::vector<double>(m));
        std::vector<std::vector<gp_Pnt>> cross(m, std::vector<gp_Pnt>(n));
        for (size_t i = 0; i < m; ++i)
            for (size_t j = 0; j < n; ++j) {
                GeomAPI_ExtremaCurveCurve x(profiles[i], guides[j]);
                if (x.NbExtrema() == 0 || x.LowerDistance() > tol)
                    return fail(error, QString("Profile %1 does not meet guide %2.").arg(i + 1).arg(j + 1));
                double a = 0, b = 0;
                x.LowerDistanceParameters(a, b);
                pu[i][j] = a;
                gv[j][i] = b;
                gp_Pnt p1, p2;
                x.NearestPoints(p1, p2);
                cross[i][j] = gp_Pnt((p1.XYZ() + p2.XYZ()) / 2);
            }
        // In order: the guides along the first profile, the profiles along the first guide; each curve the same way.
        std::vector<size_t> gi(n), pi(m);
        for (size_t j = 0; j < n; ++j) gi[j] = j;
        for (size_t i = 0; i < m; ++i) pi[i] = i;
        std::sort(gi.begin(), gi.end(), [&](size_t a, size_t b) { return pu[0][a] < pu[0][b]; });
        std::sort(pi.begin(), pi.end(), [&](size_t a, size_t b) { return gv[gi[0]][a] < gv[gi[0]][b]; });
        auto reorder = [&](auto& v, const std::vector<size_t>& order) {
            auto copy = v;
            for (size_t k = 0; k < order.size(); ++k) v[k] = copy[order[k]];
        };
        reorder(guides, gi);
        reorder(profiles, pi);
        for (auto& row : pu) reorder(row, gi);
        reorder(pu, pi);
        for (auto& row : gv) reorder(row, pi);
        reorder(gv, gi);
        for (auto& row : cross) reorder(row, gi);
        reorder(cross, pi);
        auto norm = [](const Handle(Geom_BSplineCurve)& c, double t) {
            return (t - c->FirstParameter()) / (c->LastParameter() - c->FirstParameter());
        };
        for (size_t i = 0; i < m; ++i)  // (each profile from the first guide to the last)
            if (pu[i].front() > pu[i].back()) {
                const double f = profiles[i]->FirstParameter(), l = profiles[i]->LastParameter();
                profiles[i]->Reverse();
                for (double& t : pu[i]) t = f + l - t;
            }
        for (size_t j = 0; j < n; ++j)
            if (gv[j].front() > gv[j].back()) {
                const double f = guides[j]->FirstParameter(), l = guides[j]->LastParameter();
                guides[j]->Reverse();
                for (double& t : gv[j]) t = f + l - t;
            }
        // The common parameters: the mean of the crossings' (normalized) along each family.
        std::vector<double> u(n, 0), v(m, 0);
        for (size_t j = 0; j < n; ++j) {
            for (size_t i = 0; i < m; ++i) u[j] += norm(profiles[i], pu[i][j]) / double(m);
        }
        for (size_t i = 0; i < m; ++i)
            for (size_t j = 0; j < n; ++j) v[i] += norm(guides[j], gv[j][i]) / double(n);
        for (size_t j = 1; j < n; ++j)
            if (!(u[j] > u[j - 1] + 1e-9)) return fail(error, "The guides cross the profiles in different orders.");
        for (size_t i = 1; i < m; ++i)
            if (!(v[i] > v[i - 1] + 1e-9)) return fail(error, "The profiles cross the guides in different orders.");
        // The same samples for every curve of a family (and every crossing among them): the same knots.
        auto samplesWith = [](const std::vector<double>& crossings) {  // (a crossing kept exactly, the samples near it out)
            std::vector<double> s = crossings;
            for (int k = 0; k <= 40; ++k) {
                const double x = k / 40.0;
                if (std::none_of(crossings.begin(), crossings.end(), [x](double c) { return std::abs(c - x) < 1e-3; })) s.push_back(x);
            }
            std::sort(s.begin(), s.end());
            return s;
        };
        const std::vector<double> su = samplesWith(u), sv = samplesWith(v);
        std::vector<Handle(Geom_BSplineCurve)> P, G;
        for (size_t i = 0; i < m; ++i) P.push_back(reparametrized(profiles[i], pu[i], u, su));
        for (size_t j = 0; j < n; ++j) G.push_back(reparametrized(guides[j], gv[j], v, sv));
        for (const auto& c : P) if (c.IsNull()) return fail(error, "A profile cannot be made over the guides.");
        for (const auto& c : G) if (c.IsNull()) return fail(error, "A guide cannot be made over the profiles.");
        // The profiles' skin (along V at v), the guides' (along U at u), the crossings' (both).
        Handle(Geom_BSplineSurface) sp = skin(P, v);
        Handle(Geom_BSplineSurface) sg = skin(G, u);
        if (sp.IsNull() || sg.IsNull()) return fail(error, "The curves cannot be skinned.");
        sg->ExchangeUV();  // (its curves along V)
        std::vector<Handle(Geom_BSplineCurve)> rows;  // through each profile's crossings, along U
        for (size_t i = 0; i < m; ++i) {
            Handle(TColgp_HArray1OfPnt) points = new TColgp_HArray1OfPnt(1, int(n));
            Handle(TColStd_HArray1OfReal) at = new TColStd_HArray1OfReal(1, int(n));
            for (size_t j = 0; j < n; ++j) {
                points->SetValue(int(j) + 1, cross[i][j]);
                at->SetValue(int(j) + 1, u[j]);
            }
            GeomAPI_Interpolate interpolate(points, at, Standard_False, 1e-12);
            interpolate.Perform();
            if (!interpolate.IsDone()) return fail(error, "The crossings cannot be interpolated.");
            rows.push_back(interpolate.Curve());
        }
        Handle(Geom_BSplineSurface) st = skin(rows, v);
        if (st.IsNull()) return fail(error, "The crossings cannot be interpolated.");
        std::vector<Handle(Geom_BSplineSurface)> three{sp, sg, st};
        if (!alike(three)) return fail(error, "The three surfaces cannot be made alike.");
        TColgp_Array2OfPnt poles(1, three[0]->NbUPoles(), 1, three[0]->NbVPoles());
        for (int a = 1; a <= poles.ColLength(); ++a)
            for (int b = 1; b <= poles.RowLength(); ++b)
                poles(a, b) = gp_Pnt(three[0]->Pole(a, b).XYZ() + three[1]->Pole(a, b).XYZ() - three[2]->Pole(a, b).XYZ());
        TColStd_Array1OfReal uk(1, three[0]->NbUKnots()), vk(1, three[0]->NbVKnots());
        TColStd_Array1OfInteger um(1, three[0]->NbUKnots()), vm(1, three[0]->NbVKnots());
        three[0]->UKnots(uk);
        three[0]->UMultiplicities(um);
        three[0]->VKnots(vk);
        three[0]->VMultiplicities(vm);
        Handle(Geom_BSplineSurface) surface = new Geom_BSplineSurface(poles, uk, vk, um, vm, three[0]->UDegree(), three[0]->VDegree());
        BRepBuilderAPI_MakeFace face(surface, 1e-7);
        if (!face.IsDone()) return fail(error, "No face on the Gordon surface.");
        return face.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("No surface through this network (OpenCascade: %1).").arg(e.GetMessageString()));
    }
}

TopoDS_Shape mergeFaces(const TopoDS_Shape& shape, bool edges, QString* error) {
    if (shape.IsNull()) return fail(error, "Click the objects.");
    try {
        ShapeUpgrade_UnifySameDomain unify(shape, edges ? Standard_True : Standard_False, Standard_True, Standard_False);
        unify.Build();
        const TopoDS_Shape result = unify.Shape();
        if (result.IsNull()) return fail(error, "The faces cannot be merged.");
        return result;
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape mergeFaces(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& faces, bool edges, QString* error) {
    if (shape.IsNull() || faces.empty()) return fail(error, "Click the faces.");
    try {
        TopTools_MapOfShape chosen;
        for (const TopoDS_Shape& f : faces) chosen.Add(f);
        ShapeUpgrade_UnifySameDomain unify(shape, edges ? Standard_True : Standard_False, Standard_True, Standard_False);
        // Kept: the faces not given, and every edge touching one of them.
        TopTools_IndexedDataMapOfShapeListOfShape facesOf;
        TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_EDGE, TopAbs_FACE, facesOf);
        for (TopExp_Explorer f(shape, TopAbs_FACE); f.More(); f.Next())
            if (!chosen.Contains(f.Current())) unify.KeepShape(f.Current());
        for (int i = 1; i <= facesOf.Extent(); ++i)
            for (const TopoDS_Shape& f : facesOf(i))
                if (!chosen.Contains(f)) {
                    unify.KeepShape(facesOf.FindKey(i));
                    break;
                }
        unify.Build();
        const TopoDS_Shape result = unify.Shape();
        if (result.IsNull()) return fail(error, "The faces cannot be merged.");
        return result;
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape mergeLooseFaces(const std::vector<TopoDS_Shape>& faces, bool edges, QString* error) {
    if (faces.empty()) return fail(error, "Click the faces.");
    try {
        Bnd_Box box;
        for (const TopoDS_Shape& f : faces) BRepBndLib::Add(f, box);
        const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
        BRepBuilderAPI_Sewing sewing(1e-6 * size);
        for (const TopoDS_Shape& f : faces) sewing.Add(BRepBuilderAPI_Copy(f).Shape());
        sewing.Perform();
        return mergeFaces(sewing.SewedShape(), edges, error);
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape guidedFilling(const std::vector<TopoDS_Shape>& profiles, const std::vector<TopoDS_Shape>& guides, QString* error) {
    if (profiles.size() < 2) return fail(error, "Select at least two profiles (edges or wires).");
    try {
        std::vector<TopoDS_Wire> wires;
        if (!alignedWires(profiles, wires, error)) return TopoDS_Shape();
        // The loft through the profiles: its free boundary is the contour (the first and last profiles, two sides).
        BRepOffsetAPI_ThruSections loft(Standard_False, Standard_False);
        loft.CheckCompatibility(Standard_False);
        for (const TopoDS_Wire& w : wires) loft.AddWire(w);
        loft.Build(progress());
        if (!loft.IsDone()) return fail(error, "No surface goes through these profiles.");
        TopTools_IndexedMapOfShape ends;  // the loft's first and last profiles
        TopExp::MapShapes(loft.FirstShape(), TopAbs_EDGE, ends);
        TopExp::MapShapes(loft.LastShape(), TopAbs_EDGE, ends);
        TopTools_IndexedDataMapOfShapeListOfShape faces;
        TopExp::MapShapesAndAncestors(loft.Shape(), TopAbs_EDGE, TopAbs_FACE, faces);
        std::vector<TopoDS_Edge> sides;
        for (int i = 1; i <= faces.Extent(); ++i)
            if (faces(i).Extent() == 1 && !ends.Contains(faces.FindKey(i)) && !BRep_Tool::Degenerated(TopoDS::Edge(faces.FindKey(i))))
                sides.push_back(TopoDS::Edge(faces.FindKey(i)));
        std::vector<TopoDS_Edge> guideEdges;
        for (const TopoDS_Shape& g : guides)
            for (TopExp_Explorer e(g, TopAbs_EDGE); e.More(); e.Next()) guideEdges.push_back(TopoDS::Edge(e.Current()));
        if (guideEdges.empty()) return fail(error, "Select the guides (edges or wires).");
        Bnd_Box box;
        for (const TopoDS_Wire& w : wires) BRepBndLib::Add(w, box);
        const double tol = std::max(1e-7, 1e-4 * std::sqrt(box.SquareExtent()));
        auto endsOf = [](const TopoDS_Edge& e) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(e, a, b);
            return std::pair<gp_Pnt, gp_Pnt>(BRep_Tool::Pnt(a), BRep_Tool::Pnt(b));
        };
        // A guide joining a side's ends: the contour follows it.
        std::vector<bool> used(guideEdges.size(), false);
        for (TopoDS_Edge& side : sides) {
            const auto [a, b] = endsOf(side);
            for (size_t k = 0; k < guideEdges.size(); ++k) {
                if (used[k]) continue;
                const auto [ga, gb] = endsOf(guideEdges[k]);
                if ((ga.Distance(a) < tol && gb.Distance(b) < tol) || (ga.Distance(b) < tol && gb.Distance(a) < tol)) {
                    side = guideEdges[k];
                    used[k] = true;
                    break;
                }
            }
        }
        BRepOffsetAPI_MakeFilling filling;
        for (const TopoDS_Shape& end : {loft.FirstShape(), loft.LastShape()})
            for (TopExp_Explorer e(end, TopAbs_EDGE); e.More(); e.Next()) filling.Add(TopoDS::Edge(e.Current()), GeomAbs_C0, Standard_True);
        for (const TopoDS_Edge& side : sides) filling.Add(side, GeomAbs_C0, Standard_True);
        for (size_t k = 0; k < guideEdges.size(); ++k)  // the other guides: inside the surface
            if (!used[k]) filling.Add(guideEdges[k], GeomAbs_C0, Standard_False);
        for (size_t i = 1; i + 1 < wires.size(); ++i)  // the middle profiles too
            for (TopExp_Explorer e(wires[i], TopAbs_EDGE); e.More(); e.Next()) filling.Add(TopoDS::Edge(e.Current()), GeomAbs_C0, Standard_False);
        filling.Build(progress());
        if (!filling.IsDone() || filling.Shape().IsNull())
            return fail(error, "No surface follows these guides (does each guide meet the profiles?).");
        return filling.Shape();
    } catch (const Standard_Failure& e) {
        return fail(error, QString("No surface follows these guides (OpenCascade: %1).").arg(e.GetMessageString()));
    }
}

TopoDS_Shape block(const TopoDS_Shape& face1, const TopoDS_Shape& face2, QString* error) {
    if (face1.IsNull() || face2.IsNull() || face1.ShapeType() != TopAbs_FACE ||
        face2.ShapeType() != TopAbs_FACE)
        return fail(error, "Select two quadrangular faces.");
    if (face1.IsSame(face2)) return fail(error, "Select two different faces.");
    try {
        for (const TopoDS_Shape& f : {face1, face2}) {
            TopTools_IndexedMapOfShape wiresOfFace, edges;
            TopExp::MapShapes(f, TopAbs_WIRE, wiresOfFace);
            TopExp::MapShapes(f, TopAbs_EDGE, edges);
            if (wiresOfFace.Extent() != 1 || edges.Extent() != 4)
                return fail(error, "Both faces must be quadrangles (4 edges, no hole).");
        }
        std::vector<TopoDS_Wire> wires;
        if (!alignedWires({face1, face2}, wires, error)) return TopoDS_Shape();
        // Four ruled side faces, then the two given faces close the volume.
        BRepOffsetAPI_ThruSections sides(Standard_False, Standard_True);
        sides.CheckCompatibility(Standard_False);
        sides.AddWire(wires[0]);
        sides.AddWire(wires[1]);
        sides.Build(progress());
        if (!sides.IsDone()) return fail(error, "The side faces cannot be built.");
        TopTools_IndexedMapOfShape faces;
        faces.Add(face1);
        faces.Add(face2);
        TopExp::MapShapes(sides.Shape(), TopAbs_FACE, faces);
        int pieces = 0;
        const TopoDS_Shell shell = sewIntoShell(faces, &pieces);
        if (shell.IsNull() || !BRep_Tool::IsClosed(shell))
            return fail(error, "The faces do not close a volume.");
        TopoDS_Shape solid = ShapeFix_Solid().SolidFromShell(shell);  // outward orientation
        GProp_GProps props;
        BRepGProp::VolumeProperties(solid, props);
        if (std::abs(props.Mass()) < kTolerance) return fail(error, "The block is flat.");
        return solid;
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

bool isBuildable(PrimKind kind) {
    switch (kind) {
        case PrimKind::Edge:
        case PrimKind::Wire:
        case PrimKind::Face:
        case PrimKind::Shell:
        case PrimKind::Solid:
        case PrimKind::CompSolid:
        case PrimKind::Compound:
            return true;
        default:
            return false;
    }
}

TopoDS_Shape polyline(const std::vector<gp_Pnt>& points, bool closed, QString* error) {
    BRepBuilderAPI_MakePolygon polygon;
    for (const gp_Pnt& p : points) polygon.Add(p);  // coincident consecutive points are skipped
    if (closed) polygon.Close();
    if (!polygon.IsDone()) return fail(error, "At least two distinct points are needed.");
    return polygon.Wire();
}

QString inputHint(PrimKind kind) {
    switch (kind) {
        case PrimKind::Edge: return "two points (segment) or more (spline)";
        case PrimKind::Wire: return "connected edges, or points (polyline)";
        case PrimKind::Face: return "edges forming a closed contour, or three points or more";
        case PrimKind::Shell: return "faces";
        case PrimKind::Solid: return "a closed shell, or faces enclosing a volume";
        case PrimKind::CompSolid: return "solids";
        case PrimKind::Compound: return "any shapes";
        default: return {};
    }
}

/// Planar faces inside others of the same plane: a face inside an odd number of
/// them is a hole in the smallest one, inside an even number a face of its own.
static std::vector<TopoDS_Shape> withHoles(const std::vector<TopoDS_Shape>& faces) {
    struct Planar {
        TopoDS_Face face;
        gp_Pln plane;
        double area;
    };
    std::vector<Planar> planar;
    std::vector<TopoDS_Shape> result;
    for (const TopoDS_Shape& f : faces) {
        const TopoDS_Face face = TopoDS::Face(f);
        Handle(Geom_Plane) plane = Handle(Geom_Plane)::DownCast(BRep_Tool::Surface(face));
        if (plane.IsNull()) {
            result.push_back(f);
            continue;
        }
        GProp_GProps props;
        BRepGProp::SurfaceProperties(face, props);
        planar.push_back({face, plane->Pln(), std::abs(props.Mass())});
    }
    std::sort(planar.begin(), planar.end(), [](const Planar& x, const Planar& y) { return x.area > y.area; });
    auto inside = [](const Planar& inner, const Planar& outer) {
        if (!inner.plane.Axis().IsParallel(outer.plane.Axis(), 1e-6)) return false;
        const TopExp_Explorer v(inner.face, TopAbs_VERTEX);
        if (!v.More()) return false;
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(v.Current()));
        if (outer.plane.Distance(p) > kTolerance) return false;
        BRepClass_FaceClassifier classifier(outer.face, p, kTolerance);
        return classifier.State() == TopAbs_IN;
    };
    std::vector<int> parent(planar.size(), -1), depth(planar.size(), 0);
    for (size_t i = 0; i < planar.size(); ++i)
        for (size_t j = 0; j < i; ++j)  // bigger ones first
            if (inside(planar[i], planar[j])) {
                ++depth[i];
                parent[i] = int(j);  // the last (smallest) container
            }
    for (size_t i = 0; i < planar.size(); ++i) {
        if (depth[i] % 2 == 1) continue;  // a hole
        const TopoDS_Face outer = TopoDS::Face(planar[i].face.Oriented(TopAbs_FORWARD));
        const Handle(Geom_Surface) surface = BRep_Tool::Surface(outer);
        auto signedArea = [&](const TopoDS_Wire& w) {  // the side the wire turns, on this surface
            GProp_GProps props;
            BRepGProp::SurfaceProperties(BRepBuilderAPI_MakeFace(surface, w, Standard_True).Face(), props);
            return props.Mass();
        };
        const double outerArea = signedArea(BRepTools::OuterWire(outer));
        BRepBuilderAPI_MakeFace maker(outer);
        bool holes = false;
        for (size_t k = 0; k < planar.size(); ++k)
            if (parent[k] == int(i) && depth[k] % 2 == 1) {
                TopoDS_Wire w = BRepTools::OuterWire(planar[k].face);
                if (signedArea(w) * outerArea > 0) w.Reverse();  // a hole turns the other way
                maker.Add(w);
                holes = true;
            }
        if (!holes || !maker.IsDone()) {
            result.push_back(planar[i].face);
            continue;
        }
        ShapeFix_Face fix(maker.Face());  // the holes' orientation
        fix.Perform();
        result.push_back(fix.Face());
    }
    return result;
}

TopoDS_Shape make(PrimKind kind, const std::vector<TopoDS_Shape>& inputs, QString* error, double tolerance) {
    if (!(tolerance > 0)) return fail(error, "The tolerance must be positive.");
    if (inputs.empty())
        return fail(error, "Select the input shapes first: " + inputHint(kind) + ".");
    try {
        switch (kind) {
            case PrimKind::Edge: {
                if (inputs.size() < 2 || !allOfTypes(inputs, {TopAbs_VERTEX}))
                    return fail(error, "Select two points (a segment) or more (a spline).");
                const std::vector<gp_Pnt> points = pointsOf(inputs);
                for (size_t i = 1; i < points.size(); ++i)
                    if (points[i].Distance(points[i - 1]) < kTolerance)
                        return fail(error, "Two consecutive points are coincident.");
                if (points.size() == 2) return BRepBuilderAPI_MakeEdge(points[0], points[1]).Shape();
                // A spline through the points, in the order they were selected.
                Handle(TColgp_HArray1OfPnt) array = new TColgp_HArray1OfPnt(1, int(points.size()));
                for (size_t i = 0; i < points.size(); ++i) array->SetValue(int(i) + 1, points[i]);
                GeomAPI_Interpolate interpolation(array, Standard_False, kTolerance);
                interpolation.Perform();
                if (!interpolation.IsDone()) return fail(error, "No spline goes through these points.");
                return BRepBuilderAPI_MakeEdge(interpolation.Curve()).Shape();
            }
            case PrimKind::Wire: {
                if (!allOfTypes(inputs, {TopAbs_EDGE, TopAbs_WIRE}))
                    return fail(error, "Select edges (or wires) only.");
                // Several separate wires: all of them, in a compound (the caller
                // shows them as separate objects).
                const auto wires = connectEdges(collect(inputs, TopAbs_EDGE), tolerance);
                std::vector<TopoDS_Shape> pieces;
                for (int i = 1; i <= wires->Length(); ++i) pieces.push_back(wires->Value(i));
                return piecesOf(pieces);
            }
            case PrimKind::Face: {
                if (allOfTypes(inputs, {TopAbs_VERTEX})) {  // closed polyline through the points
                    if (inputs.size() < 3) return fail(error, "Select at least three points.");
                    const TopoDS_Shape wire = polyline(pointsOf(inputs), true, error);
                    if (wire.IsNull()) return wire;
                    return faceOnContour(TopoDS::Wire(wire), error);  // planar, or stretched over them
                }
                if (!allOfTypes(inputs, {TopAbs_EDGE, TopAbs_WIRE}))
                    return fail(error, "Select edges (or a wire), or three points or more.");
                // One face per closed contour (several: all of them); a planar
                // contour inside others is a hole (see withHoles).
                const auto wires = connectEdges(collect(inputs, TopAbs_EDGE));
                std::vector<TopoDS_Shape> pieces;
                for (int i = 1; i <= wires->Length(); ++i) {
                    const TopoDS_Wire wire = TopoDS::Wire(wires->Value(i));
                    if (!BRep_Tool::IsClosed(wire)) return fail(error, "A contour is not closed.");
                    const TopoDS_Shape face = faceOnContour(wire, error);  // planar, or not
                    if (face.IsNull()) return face;
                    pieces.push_back(face);
                }
                return piecesOf(withHoles(pieces));
            }
            case PrimKind::Shell: {
                if (!allOfTypes(inputs, {TopAbs_FACE, TopAbs_SHELL}))
                    return fail(error, "Select faces (or shells) only.");
                // Faces not all joined: several shells.
                return piecesOf(shellsOf(collect(inputs, TopAbs_FACE), tolerance));
            }
            case PrimKind::Solid: {
                if (!allOfTypes(inputs, {TopAbs_FACE, TopAbs_SHELL}))
                    return fail(error, "Select a closed shell, or faces enclosing a volume.");
                // One solid per closed shell (several: all of them).
                std::vector<TopoDS_Shape> shells;
                if (inputs.size() == 1 && inputs[0].ShapeType() == TopAbs_SHELL) shells = {inputs[0]};
                else shells = shellsOf(collect(inputs, TopAbs_FACE));
                std::vector<TopoDS_Shape> solids;
                for (const TopoDS_Shape& s : shells) {
                    if (!BRep_Tool::IsClosed(TopoDS::Shell(s)))
                        return fail(error, "A shell is not closed: it does not enclose a volume.");
                    solids.push_back(ShapeFix_Solid().SolidFromShell(TopoDS::Shell(s)));
                }
                return piecesOf(solids);
            }
            case PrimKind::CompSolid: {
                if (!allOfTypes(inputs, {TopAbs_SOLID, TopAbs_COMPSOLID}))
                    return fail(error, "Select solids (or compsolids) only.");
                // Like shells: solids not all connected give several compsolids.
                const TopTools_IndexedMapOfShape solids = collect(inputs, TopAbs_SOLID);
                std::vector<TopoDS_Shape> list;
                for (int i = 1; i <= solids.Extent(); ++i) list.push_back(solids(i));
                const auto pieces = compSolidsOf(list, error, tolerance);
                if (pieces.empty()) return TopoDS_Shape();
                return piecesOf(pieces);
            }
            case PrimKind::Compound: {
                TopoDS_Compound compound;
                BRep_Builder builder;
                builder.MakeCompound(compound);
                for (const TopoDS_Shape& s : inputs) builder.Add(compound, s);
                return compound;
            }
            default:
                break;
        }
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
    return fail(error, "This kind of object cannot be built.");
}


// --- Sheet metal ---------------------------------------------------------------------------------------------------

namespace {

/// A planar face's outward normal (its orientation taken into account) and a point of it.
bool planeOf(const TopoDS_Face& f, gp_Pnt& p, gp_Dir& n) {
    BRepAdaptor_Surface s(f);
    if (s.GetType() != GeomAbs_Plane) return false;
    n = s.Plane().Axis().Direction();
    if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
    GProp_GProps props;
    BRepGProp::SurfaceProperties(f, props);
    p = props.CentreOfMass();
    return true;
}

/// The plate's thickness at a planar face: the nearest planar face facing the other way, parallel.
double plateThickness(const TopoDS_Shape& solid, const TopoDS_Face& face) {
    gp_Pnt p;
    gp_Dir n;
    if (!planeOf(face, p, n)) return 0;
    double best = 0;
    for (TopExp_Explorer ex(solid, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face& g = TopoDS::Face(ex.Current());
        gp_Pnt q;
        gp_Dir m;
        if (g.IsSame(face) || !planeOf(g, q, m) || m.Dot(n) > -0.999999) continue;
        const double d = gp_Vec(q, p).Dot(gp_Vec(n));  // (face p above q along n)
        if (d > 1e-9 && (best == 0 || d < best)) best = d;
    }
    return best;
}

}  // namespace

TopoDS_Shape flange(const TopoDS_Shape& shape, const TopoDS_Shape& edgeShape, double length, double angleDeg,
                    double radius, bool down, QString* error) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (edgeShape.IsNull() || edgeShape.ShapeType() != TopAbs_EDGE) return fail("Click a straight edge of the plate.");
    const TopoDS_Edge& edge = TopoDS::Edge(edgeShape);
    BRepAdaptor_Curve curve(edge);
    if (curve.GetType() != GeomAbs_Line) return fail("The edge must be straight.");
    if (radius < 0) return fail("The bend radius cannot be negative.");
    if (std::abs(angleDeg) < 1e-9 || std::abs(angleDeg) >= 180) return fail("The angle must be between 0 and 180 degrees.");
    // The plate's big face along the edge (planar, the plate thicker than nothing) and the side wall (the other face).
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    const int index = edgeFaces.FindIndex(edge);
    if (index == 0) return fail("The edge is not of this object.");
    TopoDS_Face big, side;
    double thickness = 0;
    for (const TopoDS_Shape& f : edgeFaces(index)) {
        const double t = plateThickness(shape, TopoDS::Face(f));
        if (t > 0 && (big.IsNull() || t < thickness)) big = TopoDS::Face(f), thickness = t;
    }
    if (big.IsNull()) return fail("The edge must lie on a plate's face (a planar face with a parallel one behind it).");
    for (const TopoDS_Shape& f : edgeFaces(index))
        if (!f.IsSame(big)) side = TopoDS::Face(f);
    gp_Pnt bigPoint, sidePoint;
    gp_Dir n, s;
    if (side.IsNull() || !planeOf(side, sidePoint, s) || std::abs(s.Dot(gp_Vec(planeOf(big, bigPoint, n) ? n : gp::DZ()))) > 1e-6)
        return fail("The plate's side along the edge must be a planar face square to it.");
    planeOf(big, bigPoint, n);
    // The bend axis: along the edge, on the inner side of the bend (the big face's side, or the other with Down).
    const gp_Pnt a = curve.Value(curve.FirstParameter());
    const gp_Dir along = curve.Line().Direction();
    const gp_Pnt axisPoint = down ? a.Translated(gp_Vec(n) * -(thickness + radius)) : a.Translated(gp_Vec(n) * radius);
    gp_Ax1 axis(axisPoint, along);
    // Turned the way that takes the side wall out of the plate first (its outward normal s turning towards n, or -n).
    const double angle = angleDeg * M_PI / 180;
    gp_Trsf turn;
    turn.SetRotation(axis, angle);
    const gp_Dir turned = s.Transformed(turn);
    if (turned.Dot(down ? n.Reversed() : n) < s.Dot(down ? n.Reversed() : n)) axis.Reverse();
    turn.SetRotation(axis, angle);
    try {
        TopoDS_Shape bend;
        if (radius > 1e-12) {
            BRepPrimAPI_MakeRevol revol(side, axis, angle);
            if (!revol.IsDone()) return fail("The bend could not be made.");
            bend = revol.Shape();
        }
        const TopoDS_Shape end = side.Moved(TopLoc_Location(turn));
        TopoDS_Shape wall;
        if (length > 1e-12) {
            BRepPrimAPI_MakePrism prism(end, gp_Vec(s.Transformed(turn)) * length);
            if (!prism.IsDone()) return fail("The flange could not be made.");
            wall = prism.Shape();
        }
        TopoDS_Shape result = shape;
        for (const TopoDS_Shape& piece : {bend, wall}) {
            if (piece.IsNull()) continue;
            BRepAlgoAPI_Fuse fuse(result, piece);
            if (!fuse.IsDone()) return fail("The flange could not be joined to the plate.");
            result = fuse.Shape();
        }
        ShapeUpgrade_UnifySameDomain unify(result, true, true, true);
        unify.Build();
        return unify.Shape();
    } catch (const Standard_Failure& e) {
        return fail(QString("The flange failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape unfold(const TopoDS_Shape& shape, const TopoDS_Shape& baseShape, double kFactor, QString* error) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (baseShape.IsNull() || baseShape.ShapeType() != TopAbs_FACE) return fail("Click the face that stays in place.");
    const TopoDS_Face base = TopoDS::Face(baseShape);
    gp_Pnt basePoint;
    gp_Dir baseNormal;
    if (!planeOf(base, basePoint, baseNormal)) return fail("The face that stays must be planar.");
    const double t = plateThickness(shape, base);
    if (t <= 0) return fail("No parallel face behind the one clicked: is it a plate?");
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    // Walk the skin the base face is on: planar faces and the bends (cylinders) between them, each brought flat.
    struct Item {
        TopoDS_Face face;
        gp_Trsf toFlat;
    };
    std::vector<Item> queue{{base, gp_Trsf()}};
    TopTools_MapOfShape seen;
    seen.Add(base);
    std::vector<TopoDS_Shape> flat;
    int bends = 0;
    for (size_t k = 0; k < queue.size(); ++k) {
        const Item item = queue[k];
        flat.push_back(item.face.Moved(TopLoc_Location(item.toFlat)));
        gp_Pnt fp;
        gp_Dir fn;
        if (!planeOf(item.face, fp, fn)) continue;
        for (TopExp_Explorer ex(item.face, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge& e = TopoDS::Edge(ex.Current());
            BRepAdaptor_Curve ec(e);
            if (ec.GetType() != GeomAbs_Line) continue;
            const int i = edgeFaces.FindIndex(e);
            if (i == 0) continue;
            for (const TopoDS_Shape& other : edgeFaces(i)) {
                if (seen.Contains(other)) continue;
                const TopoDS_Face bend = TopoDS::Face(other);
                BRepAdaptor_Surface bs(bend);
                if (bs.GetType() != GeomAbs_Cylinder) continue;
                const gp_Cylinder cyl = bs.Cylinder();
                const gp_Dir axisDir = cyl.Axis().Direction();
                if (!axisDir.IsParallel(ec.Line().Direction(), 1e-6)) continue;
                seen.Add(bend);
                ++bends;
                // The bend's angle, its inner radius (the outward normal pointing at the axis: the inner side).
                const double theta = std::abs(bs.LastUParameter() - bs.FirstUParameter());
                const double rs = cyl.Radius();
                const gp_Pnt mid = bs.Value((bs.FirstUParameter() + bs.LastUParameter()) / 2,
                                            (bs.FirstVParameter() + bs.LastVParameter()) / 2);
                gp_Vec du, dv;
                gp_Pnt tmp;
                bs.D1((bs.FirstUParameter() + bs.LastUParameter()) / 2, (bs.FirstVParameter() + bs.LastVParameter()) / 2, tmp, du, dv);
                gp_Vec outward = du.Crossed(dv);
                if (bend.Orientation() == TopAbs_REVERSED) outward.Reverse();
                const gp_Lin axisLine(cyl.Axis());
                const gp_Vec toAxis(mid, ElCLib::Value(ElCLib::Parameter(axisLine, mid), axisLine));
                const bool inner = outward.Dot(toAxis) > 0;
                const double rInner = inner ? rs : rs - t;
                const double allowance = (rInner + kFactor * t) * theta;
                // Away from the flat face, in its plane, square to the edge.
                const gp_Pnt ea = ec.Value(ec.FirstParameter()), eb = ec.Value(ec.LastParameter());
                gp_Vec away = gp_Vec(fn).Crossed(gp_Vec(axisDir));
                const gp_Lin edgeLine(ea, gp_Dir(gp_Vec(ea, eb)));
                if (gp_Vec(ElCLib::Value(ElCLib::Parameter(edgeLine, fp), edgeLine), fp).Dot(away) > 0) away.Reverse();
                away.Normalize();
                // The bend's strip, flat.
                BRepBuilderAPI_MakePolygon strip(ea, eb, eb.Translated(away * allowance), ea.Translated(away * allowance), true);
                BRepBuilderAPI_MakeFace stripFace(strip.Wire(), true);
                if (stripFace.IsDone()) flat.push_back(stripFace.Face().Moved(TopLoc_Location(item.toFlat)));
                // The planar faces after the bend: turned back about the axis, then moved by the allowance.
                for (TopExp_Explorer bx(bend, TopAbs_EDGE); bx.More(); bx.Next()) {
                    const TopoDS_Edge& e2 = TopoDS::Edge(bx.Current());
                    BRepAdaptor_Curve c2(e2);
                    if (c2.GetType() != GeomAbs_Line || e2.IsSame(e)) continue;
                    const int j = edgeFaces.FindIndex(e2);
                    if (j == 0) continue;
                    for (const TopoDS_Shape& next : edgeFaces(j)) {
                        if (seen.Contains(next)) continue;
                        gp_Pnt np;
                        gp_Dir nn;
                        if (!planeOf(TopoDS::Face(next), np, nn)) continue;
                        // The turn that makes it coplanar with the flat face and on the far side of the edge.
                        gp_Trsf best;
                        bool found = false;
                        for (double sign : {1.0, -1.0}) {
                            gp_Trsf r;
                            r.SetRotation(cyl.Axis(), sign * theta);
                            const gp_Dir rn = nn.Transformed(r);
                            const gp_Pnt rp = np.Transformed(r);
                            if (rn.Dot(fn) > 1 - 1e-6 && std::abs(gp_Vec(fp, rp).Dot(gp_Vec(fn))) < 1e-6 * (1 + t) * 1e3 &&
                                gp_Vec(ea, rp).Dot(away) > 0) {
                                best = r;
                                found = true;
                            }
                        }
                        if (!found) continue;
                        gp_Trsf shift;
                        shift.SetTranslation(away * allowance);
                        seen.Add(next);
                        queue.push_back({TopoDS::Face(next), item.toFlat * shift * best});
                    }
                }
            }
        }
    }
    if (bends == 0) return fail("No bend found from that face (a cylindrical face between plates).");
    try {
        // The flat faces joined, then made as thick as the plate (into the material: behind the base face).
        TopoDS_Shape all = flat.front();
        for (size_t i = 1; i < flat.size(); ++i) {
            BRepAlgoAPI_Fuse fuse(all, flat[i]);
            if (!fuse.IsDone()) return fail("The flat pattern could not be joined.");
            all = fuse.Shape();
        }
        ShapeUpgrade_UnifySameDomain unify(all, true, true, true);
        unify.Build();
        BRepPrimAPI_MakePrism prism(unify.Shape(), gp_Vec(baseNormal) * -t);
        if (!prism.IsDone()) return fail("The flat pattern could not be made thick.");
        ShapeUpgrade_UnifySameDomain unify2(prism.Shape(), true, true, true);
        unify2.Build();
        return unify2.Shape();
    } catch (const Standard_Failure& e) {
        return fail(QString("The unfolding failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape bendAlong(const TopoDS_Shape& shape, const TopoDS_Shape& lineShape, double angleDeg, double radius,
                       double kFactor, bool down, bool otherSide, QString* error) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (lineShape.IsNull() || lineShape.ShapeType() != TopAbs_EDGE) return fail("Click a straight line on the plate's face.");
    BRepAdaptor_Curve curve(TopoDS::Edge(lineShape));
    if (curve.GetType() != GeomAbs_Line) return fail("The bend line must be straight.");
    if (radius < 0) return fail("The bend radius cannot be negative.");
    if (std::abs(angleDeg) < 1e-9 || std::abs(angleDeg) >= 180) return fail("The angle must be between 0 and 180 degrees.");
    const gp_Pnt a = curve.Value(curve.FirstParameter()), b = curve.Value(curve.LastParameter());
    const gp_Dir along = curve.Line().Direction();
    // The plate's face the line lies on.
    TopoDS_Face big;
    double thickness = 0;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face& f = TopoDS::Face(ex.Current());
        gp_Pnt fp;
        gp_Dir fn;
        if (!planeOf(f, fp, fn) || std::abs(gp_Vec(fn).Dot(gp_Vec(along))) > 1e-7) continue;
        const double tol = 1e-7 * (1 + a.Distance(b));
        if (std::abs(gp_Vec(fp, a).Dot(gp_Vec(fn))) > tol || std::abs(gp_Vec(fp, b).Dot(gp_Vec(fn))) > tol) continue;
        const double t = plateThickness(shape, f);
        if (t > 0) {
            big = f;
            thickness = t;
            break;
        }
    }
    if (big.IsNull()) return fail("The line must lie on a plate's face (a planar face with a parallel one behind it).");
    gp_Pnt bigPoint;
    gp_Dir n;
    planeOf(big, bigPoint, n);
    gp_Dir away = gp_Dir(gp_Vec(n).Crossed(gp_Vec(along)));
    if (otherSide) away.Reverse();
    const double angle = angleDeg * M_PI / 180;
    const double allowance = (radius + kFactor * thickness) * angle;
    try {
        // The plate cut square to its face: what stays (behind the line), what is bent (beyond the allowance).
        auto half = [&](const gp_Pnt& at, const gp_Dir& keep) {
            const gp_Pln plane(at, keep);
            const TopoDS_Face face = BRepBuilderAPI_MakeFace(plane).Face();
            return BRepPrimAPI_MakeHalfSpace(face, at.Translated(gp_Vec(keep))).Solid();
        };
        const gp_Pnt start = a.Translated(gp_Vec(n) * (gp_Vec(a, bigPoint).Dot(gp_Vec(n))));
        const TopoDS_Shape stays = BRepAlgoAPI_Common(shape, half(start, away.Reversed())).Shape();
        const gp_Pnt end = start.Translated(gp_Vec(away) * allowance);
        TopoDS_Shape moves = BRepAlgoAPI_Common(shape, half(end, away)).Shape();
        if (stays.IsNull() || moves.IsNull()) return fail("The plate could not be cut at the line.");
        // The bend: the cut face of what stays turned about the axis (inner side: the face's, or the other with Down).
        TopoDS_Compound cut;
        BRep_Builder builder;
        builder.MakeCompound(cut);
        int faces = 0;
        for (TopExp_Explorer ex(stays, TopAbs_FACE); ex.More(); ex.Next()) {
            gp_Pnt fp;
            gp_Dir fn;
            if (!planeOf(TopoDS::Face(ex.Current()), fp, fn) || fn.Dot(away) < 1 - 1e-9) continue;
            if (std::abs(gp_Vec(start, fp).Dot(gp_Vec(away))) > 1e-7 * (1 + allowance)) continue;
            builder.Add(cut, ex.Current());
            ++faces;
        }
        if (faces == 0) return fail("The line does not cross the plate.");
        const gp_Pnt axisPoint = down ? start.Translated(gp_Vec(n) * -(thickness + radius)) : start.Translated(gp_Vec(n) * radius);
        gp_Ax1 axis(axisPoint, along);
        gp_Trsf turn;
        turn.SetRotation(axis, angle);
        const gp_Dir up = down ? n.Reversed() : n;
        if (away.Transformed(turn).Dot(up) < 0) axis.Reverse();
        turn.SetRotation(axis, angle);
        TopoDS_Shape result = stays;
        if (radius > 1e-12) {
            BRepPrimAPI_MakeRevol revol(cut, axis, angle);
            if (!revol.IsDone()) return fail("The bend could not be made.");
            result = BRepAlgoAPI_Fuse(result, revol.Shape()).Shape();
        }
        gp_Trsf back;
        back.SetTranslation(gp_Vec(away) * -allowance);
        moves = moves.Moved(TopLoc_Location(turn * back));
        result = BRepAlgoAPI_Fuse(result, moves).Shape();
        ShapeUpgrade_UnifySameDomain unify(result, true, true, true);
        unify.Build();
        return unify.Shape();
    } catch (const Standard_Failure& e) {
        return fail(QString("The bend failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape hollow(const TopoDS_Shape& solid, const std::vector<TopoDS_Shape>& openFaces, double thickness,
                    bool outward, QString* error) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (thickness <= 0) return fail("The thickness must be positive.");
    try {
        if (openFaces.empty()) {  // closed: the solid minus its inner offset (or its outer offset minus it)
            BRepOffsetAPI_MakeOffsetShape offset;
            offset.PerformByJoin(solid, outward ? thickness : -thickness, 1e-6, BRepOffset_Skin, false, false, GeomAbs_Arc);
            if (!offset.IsDone()) return fail("The wall could not be made (thicker than the solid allows?).");
            BRepBuilderAPI_MakeSolid makeSolid;
            for (TopExp_Explorer ex(offset.Shape(), TopAbs_SHELL); ex.More(); ex.Next()) makeSolid.Add(TopoDS::Shell(ex.Current()));
            TopoDS_Shape other = makeSolid.IsDone() ? TopoDS_Shape(makeSolid.Solid()) : offset.Shape();
            BRepLib::OrientClosedSolid(TopoDS::Solid(other));
            const TopoDS_Shape result = outward ? BRepAlgoAPI_Cut(other, solid).Shape() : BRepAlgoAPI_Cut(solid, other).Shape();
            if (result.IsNull()) return fail("The wall could not be made.");
            return result;
        }
        TopTools_ListOfShape faces;
        for (const TopoDS_Shape& f : openFaces) faces.Append(f);
        BRepOffsetAPI_MakeThickSolid thick;
        thick.MakeThickSolidByJoin(solid, faces, outward ? thickness : -thickness, 1e-6, BRepOffset_Skin, false, false,
                                   GeomAbs_Arc);
        if (!thick.IsDone()) return fail("The solid could not be hollowed (a wall thicker than the solid allows?).");
        return thick.Shape();
    } catch (const Standard_Failure& e) {
        return fail(QString("Hollowing failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape thread(const TopoDS_Shape& shape, const TopoDS_Shape& faceShape, double pitch, double depth,
                    double length, bool leftHanded, double angleDeg, double width, QString* error) {
    auto failed = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return failed("Click a cylindrical face.");
    const TopoDS_Face& face = TopoDS::Face(faceShape);
    BRepAdaptor_Surface surface(face);
    if (surface.GetType() != GeomAbs_Cylinder) return failed("The face must be cylindrical (a shaft or a hole).");
    if (pitch <= 0) return failed("The pitch must be positive.");
    if (depth <= 0) depth = 0.6134 * pitch;  // (ISO metric: 0.6134 x pitch)
    if (angleDeg <= 0 || angleDeg >= 180) return failed("The thread's angle must be between 0 and 180 degrees.");
    if (width >= pitch) return failed("The groove must be narrower than the pitch.");
    const gp_Cylinder cylinder = surface.Cylinder();
    const double r = cylinder.Radius();
    gp_Ax1 axis = cylinder.Axis();
    // A shaft (the face's outward normal away from the axis) or a hole (towards it).
    const double um = (surface.FirstUParameter() + surface.LastUParameter()) / 2,
                 vm = (surface.FirstVParameter() + surface.LastVParameter()) / 2;
    gp_Pnt mid;
    gp_Vec du, dv;
    surface.D1(um, vm, mid, du, dv);
    gp_Vec normal = du.Crossed(dv);
    if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
    const gp_Lin axisLine(axis);
    const gp_Vec radial(ElCLib::Value(ElCLib::Parameter(axisLine, mid), axisLine), mid);
    const bool shaft = normal.Dot(radial) > 0;
    // The face's extent along the axis; the thread starts at its lower end (along the axis' direction).
    Bnd_Box box;
    BRepBndLib::AddOptimal(face, box, false, false);
    double z0 = 1e300, z1 = -1e300;
    for (TopExp_Explorer ex(face, TopAbs_VERTEX); ex.More(); ex.Next()) {
        const double z = gp_Vec(axis.Location(), BRep_Tool::Pnt(TopoDS::Vertex(ex.Current()))).Dot(gp_Vec(axis.Direction()));
        z0 = std::min(z0, z), z1 = std::max(z1, z);
    }
    if (z1 - z0 < 1e-12) return failed("The face has no length along its axis.");
    if (length <= 0 || length > z1 - z0) length = z1 - z0;
    // The V profile (60 degrees) in a plane through the axis, a little beyond the surface so that the cut is clean.
    const gp_Dir zDir = axis.Direction();
    const gp_Dir xDir(radial);
    const gp_Pnt base = axis.Location().Translated(gp_Vec(zDir) * (z0 + pitch / 2));
    const double half = std::tan(angleDeg * M_PI / 360);  // flank slope: half the thread's angle from the radial
    const double out = 0.15 * depth;          // beyond the surface
    const double sign = shaft ? -1 : 1;       // the groove goes into the material
    auto at = [&](double radius, double dz) {
        return base.Translated(gp_Vec(xDir) * radius + gp_Vec(zDir) * dz);
    };
    const double rOut = r - sign * out, rTip = r + sign * depth;
    // A V (width 0), or a groove that wide at the surface with a flat bottom.
    const double wTip = width > 0 ? std::max(0.01 * pitch, width / 2 - depth * half) : 0.01 * pitch;
    const double wOut = width > 0 ? width / 2 + out * half : (depth + out) * half;
    if (wOut >= pitch / 2) return failed("The groove is wider than the pitch (a smaller depth or angle).");
    BRepBuilderAPI_MakePolygon polygon(at(rOut, -wOut), at(rTip, -wTip), at(rTip, wTip), at(rOut, wOut), true);
    BRepBuilderAPI_MakeFace profile(polygon.Wire(), true);
    if (!profile.IsDone()) return failed("The thread's profile could not be made.");
    const double turns = (length - pitch) / pitch;
    if (turns <= 0) return failed("The face is shorter than one pitch.");
    QString why;
    const TopoDS_Shape groove = helicalSweep(profile.Face(), gp_Ax1(base, zDir), pitch, turns, leftHanded, &why);
    if (groove.IsNull()) return failed(why.isEmpty() ? QString("The thread's groove could not be made.") : why);
    try {
        BRepAlgoAPI_Cut cut(shape, groove);
        if (!cut.IsDone()) return failed("The groove could not be cut.");
        return cut.Shape();
    } catch (const Standard_Failure& e) {
        return failed(QString("The thread failed: %1").arg(e.GetMessageString()));
    }
}

namespace {

/// A toothed outline in the plane (center, x, y): z involute teeth on the pitch circle r (module m = 2r / z), tips at
/// rTip, roots at rRoot, the tooth `thickness` on the pitch circle (an arc length); a face (the whole disk inside).
TopoDS_Face gearProfile(const gp_Ax3& frame, int z, double r, double alpha, double rTip, double rRoot, double thickness,
                        QString* error) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Face();
    };
    const double rb = r * std::cos(alpha), inv = std::tan(alpha) - alpha;
    const double half = thickness / (2 * r);  // half the tooth's angle on the pitch circle
    if (rRoot <= 0) return fail("Too few teeth for this size (the roots reach the center).");
    auto at = [&](double rho, double theta) {
        return frame.Location().Translated(gp_Vec(frame.XDirection()) * (rho * std::cos(theta)) +
                                           gp_Vec(frame.YDirection()) * (rho * std::sin(theta)));
    };
    auto phi = [&](double t) { return half + inv - (t - std::atan(t)); };  // a flank's angle from the tooth's middle
    const double rho0 = std::max(rb, rRoot);
    const double t0 = std::sqrt(std::max(0.0, (rho0 / rb) * (rho0 / rb) - 1)), t1 = std::sqrt((rTip / rb) * (rTip / rb) - 1);
    if (phi(t1) <= 1e-9) return fail("The teeth come to a point (fewer teeth, a smaller addendum or less shift).");
    const double phiRoot = phi(t0), phiTip = phi(t1);
    if (2 * phiRoot >= 2 * M_PI / z) return fail("The teeth touch at their roots (more teeth, or less shift).");
    try {
        BRepBuilderAPI_MakeWire wire;
        auto flank = [&](double center, double side) {  // root to tip
            const int n = 12;
            Handle(TColgp_HArray1OfPnt) pts = new TColgp_HArray1OfPnt(1, n);
            for (int i = 0; i < n; ++i) {
                const double t = t0 + (t1 - t0) * i / (n - 1);
                pts->SetValue(i + 1, at(rb * std::sqrt(1 + t * t), center + side * phi(t)));
            }
            GeomAPI_Interpolate interp(pts, false, 1e-9);
            interp.Perform();
            return BRepBuilderAPI_MakeEdge(interp.Curve()).Edge();
        };
        auto arc = [&](double rho, double a0, double a1) {
            return BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(at(rho, a0), at(rho, (a0 + a1) / 2), at(rho, a1)).Value()).Edge();
        };
        for (int k = 0; k < z; ++k) {
            const double c = 2 * M_PI * k / z, next = 2 * M_PI * (k + 1) / z;
            if (rRoot < rb) wire.Add(BRepBuilderAPI_MakeEdge(at(rRoot, c - phiRoot), at(rb, c - phiRoot)).Edge());
            wire.Add(flank(c, -1));
            wire.Add(arc(rTip, c - phiTip, c + phiTip));
            wire.Add(TopoDS::Edge(flank(c, +1).Reversed()));
            if (rRoot < rb) wire.Add(BRepBuilderAPI_MakeEdge(at(rb, c + phiRoot), at(rRoot, c + phiRoot)).Edge());
            wire.Add(arc(rRoot, c + phiRoot, next - phiRoot));
        }
        if (!wire.IsDone()) return fail("The gear's outline could not be made.");
        BRepBuilderAPI_MakeFace face(wire.Wire(), true);
        if (!face.IsDone()) return fail("The gear's section could not be made.");
        return face.Face();
    } catch (const Standard_Failure& e) {
        return fail(QString("The gear's outline failed: %1").arg(e.GetMessageString()));
    }
}

/// An annulus (rIn..rOut) in the frame's plane, extruded by `length` along its normal (0: the face itself).
TopoDS_Shape ringOf(const gp_Ax3& frame, double rIn, double rOut, double length) {
    const gp_Ax2 ax(frame.Location(), frame.Direction(), frame.XDirection());
    const TopoDS_Face outer = BRepBuilderAPI_MakeFace(gp_Pln(frame), BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(ax, rOut)).Edge()).Wire()).Face();
    const TopoDS_Face inner = BRepBuilderAPI_MakeFace(gp_Pln(frame), BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(ax, rIn)).Edge()).Wire()).Face();
    TopoDS_Shape ring = BRepAlgoAPI_Cut(outer, inner).Shape();
    if (length > 0) ring = BRepPrimAPI_MakePrism(ring, gp_Vec(frame.Direction()) * length).Shape();
    return ring;
}

}  // namespace

TopoDS_Shape gearTeeth(const TopoDS_Shape& shape, const TopoDS_Shape& input, const GearParams& g, QString* error,
                       GearInfo* info) {
    auto failed = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (input.IsNull()) return failed("Click a circle, a disk or a cylindrical face.");
    if (g.teeth < 6) return failed("A gear needs 6 teeth at least.");
    if (g.pressureDeg <= 0 || g.pressureDeg >= 45) return failed("The pressure angle must be between 0 and 45 degrees.");
    if (std::abs(g.helixDeg) >= 80) return failed("The helix angle must be under 80 degrees.");
    if (g.addendum <= 0 || g.dedendum <= 0) return failed("The addendum and the dedendum must be positive.");
    // The pitch circle: the circle, the disk's rim, the cylinder; a hole (inner teeth) or not.
    gp_Ax3 frame;
    double r = 0, length = 0;
    bool hole = false, flat = true;
    try {
        if (input.ShapeType() == TopAbs_EDGE) {
            BRepAdaptor_Curve c(TopoDS::Edge(input));
            if (c.GetType() != GeomAbs_Circle) return failed("The edge must be a circle.");
            const gp_Circ circle = c.Circle();
            frame = gp_Ax3(circle.Position());
            r = circle.Radius();
        } else if (input.ShapeType() == TopAbs_FACE) {
            const TopoDS_Face& face = TopoDS::Face(input);
            BRepAdaptor_Surface surface(face);
            if (surface.GetType() == GeomAbs_Cylinder) {
                flat = false;
                const gp_Cylinder cylinder = surface.Cylinder();
                r = cylinder.Radius();
                const gp_Ax1 axis = cylinder.Axis();
                // A shaft (the outward normal away from the axis) or a hole (towards it).
                const double um = (surface.FirstUParameter() + surface.LastUParameter()) / 2,
                             vm = (surface.FirstVParameter() + surface.LastVParameter()) / 2;
                gp_Pnt mid;
                gp_Vec du, dv;
                surface.D1(um, vm, mid, du, dv);
                gp_Vec normal = du.Crossed(dv);
                if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
                const gp_Lin axisLine(axis);
                const gp_Vec radial(ElCLib::Value(ElCLib::Parameter(axisLine, mid), axisLine), mid);
                hole = normal.Dot(radial) < 0;
                double z0 = 1e300, z1 = -1e300;
                for (TopExp_Explorer ex(face, TopAbs_VERTEX); ex.More(); ex.Next()) {
                    const double z = gp_Vec(axis.Location(), BRep_Tool::Pnt(TopoDS::Vertex(ex.Current()))).Dot(gp_Vec(axis.Direction()));
                    z0 = std::min(z0, z), z1 = std::max(z1, z);
                }
                if (z1 - z0 < 1e-12) return failed("The face has no length along its axis.");
                length = g.length > 0 && g.length < z1 - z0 ? g.length : z1 - z0;
                frame = gp_Ax3(axis.Location().Translated(gp_Vec(axis.Direction()) * z0), axis.Direction(), gp_Dir(radial));
            } else if (surface.GetType() == GeomAbs_Plane) {  // a disk: its outer circle
                const TopoDS_Wire outer = BRepTools::OuterWire(face);
                TopExp_Explorer ex(outer, TopAbs_EDGE);
                if (!ex.More()) return failed("The face has no outline.");
                BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
                ex.Next();
                if (c.GetType() != GeomAbs_Circle || ex.More()) return failed("The planar face must be a disk (a circle around it).");
                frame = gp_Ax3(c.Circle().Position());
                r = c.Circle().Radius();
            } else {
                return failed("The face must be a cylinder or a disk.");
            }
        } else {
            return failed("Click a circle, a disk or a cylindrical face.");
        }
    } catch (const Standard_Failure& e) {
        return failed(QString("The circle could not be read: %1").arg(e.GetMessageString()));
    }
    // The teeth around the pitch circle: module m = 2r / z; tips at r + (addendum + shift) m, roots at
    // r - (dedendum - shift) m; the tooth thickness on the pitch circle pi m / 2 + 2 shift m tan(alpha) - backlash.
    const int z = g.teeth;
    const double m = 2 * r / z, alpha = g.pressureDeg * M_PI / 180;
    const double x = hole ? -g.shift : g.shift;
    const double rTip = r + (g.addendum + x) * m, rRoot = r - (g.dedendum - x) * m;
    const double thickness = M_PI * m / 2 + 2 * x * m * std::tan(alpha) - g.backlash;
    if (info) {
        info->module = m;
        info->pitchDiameter = 2 * r;
        info->tipDiameter = hole ? 2 * (r - (g.addendum + g.shift) * m) : 2 * rTip;
        info->rootDiameter = hole ? 2 * (r + (g.dedendum - g.shift) * m) : 2 * rRoot;
    }
    QString why;
    try {
        // Inner teeth: the spaces are outer teeth (tips at the inner gear's roots, thickness: its space).
        const double spaceTip = r + (g.dedendum - g.shift) * m, spaceRoot = r - (g.addendum + g.shift) * m;
        const TopoDS_Face profile = hole ? gearProfile(frame, z, r, alpha, spaceTip, spaceRoot - 0.3 * m,
                                                       M_PI * m / 2 - 2 * g.shift * m * std::tan(alpha) + g.backlash, &why)
                                         : gearProfile(frame, z, r, alpha, rTip, rRoot, thickness, &why);
        if (profile.IsNull()) return failed(why);
        if (flat && shape.IsNull()) {  // a circle alone: its toothed outline
            return BRepTools::OuterWire(profile);
        }
        // Straight teeth: a prism; helical: turned by length x tan(helix) / r.
        TopoDS_Shape teeth = profile;
        if (!flat) {
            const double twistDeg = std::tan(g.helixDeg * M_PI / 180) * length / r * 180 / M_PI;
            teeth = std::abs(twistDeg) < 1e-9 ? BRepPrimAPI_MakePrism(profile, gp_Vec(frame.Direction()) * length).Shape()
                                              : twistedExtrusion(profile, gp_Vec(frame.Direction()) * length, twistDeg, 1.0, &why, false);
            if (teeth.IsNull()) return failed(why.isEmpty() ? QString("The teeth could not be made.") : why);
        }
        if (flat && input.ShapeType() == TopAbs_EDGE) return BRepTools::OuterWire(profile);  // (an edge of something)
        // Where the teeth are: a ring around the pitch circle; the shape keeps what is inside / outside it.
        const double inner = hole ? spaceRoot - 0.2 * m : rRoot - 0.2 * m, outer = hole ? spaceTip + 0.2 * m : rTip + 0.2 * m;
        const TopoDS_Shape ring = ringOf(frame, inner, outer, flat ? 0 : length);
        const TopoDS_Shape toothed = hole ? BRepAlgoAPI_Cut(ring, teeth).Shape() : BRepAlgoAPI_Common(teeth, ring).Shape();
        const TopoDS_Shape kept = BRepAlgoAPI_Cut(shape.IsNull() ? input : shape, ring).Shape();
        BRepAlgoAPI_Fuse fuse(kept, toothed);
        if (!fuse.IsDone()) return failed("The teeth could not be joined to the shape.");
        fuse.SimplifyResult();
        return fuse.Shape();
    } catch (const Standard_Failure& e) {
        return failed(QString("The gear failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape rackTeeth(const TopoDS_Shape& shape, const TopoDS_Shape& faceShape, const TopoDS_Shape& along, const GearParams& g,
                       double module, QString* error, GearInfo* info) {
    auto failed = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return failed("Click the planar face to cut the teeth in.");
    if (module <= 0) return failed("The module must be positive.");
    const TopoDS_Face& face = TopoDS::Face(faceShape);
    BRepAdaptor_Surface surface(face);
    if (surface.GetType() != GeomAbs_Plane) return failed("The face must be planar.");
    gp_Dir normal = surface.Plane().Axis().Direction();
    if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
    // The row of teeth: along the edge given, else the face's longest edge.
    gp_Dir row;
    {
        TopoDS_Edge best;
        double longest = -1;
        for (TopExp_Explorer ex(along.IsNull() ? faceShape : along, TopAbs_EDGE); ex.More(); ex.Next()) {
            BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
            if (c.GetType() != GeomAbs_Line) continue;
            const double l = GCPnts_AbscissaPoint::Length(c);
            if (l > longest) longest = l, best = TopoDS::Edge(ex.Current());
        }
        if (best.IsNull()) return failed("No straight edge gives the direction of the teeth.");
        row = BRepAdaptor_Curve(best).Line().Direction();
    }
    if (std::abs(gp_Vec(row).Dot(gp_Vec(normal))) > 1e-6) return failed("The direction must lie in the face.");
    const gp_Dir across = normal.Crossed(row);
    // The face's extent along the row and across it.
    Bnd_Box box;
    BRepBndLib::Add(face, box);
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    gp_Pnt origin = BRep_Tool::Pnt(TopExp::FirstVertex(TopoDS::Edge(TopExp_Explorer(face, TopAbs_EDGE).Current())));
    for (TopExp_Explorer ex(face, TopAbs_VERTEX); ex.More(); ex.Next()) {
        const gp_Vec v(origin, BRep_Tool::Pnt(TopoDS::Vertex(ex.Current())));
        x0 = std::min(x0, v.Dot(gp_Vec(row))), x1 = std::max(x1, v.Dot(gp_Vec(row)));
        y0 = std::min(y0, v.Dot(gp_Vec(across))), y1 = std::max(y1, v.Dot(gp_Vec(across)));
    }
    const double m = module, alpha = g.pressureDeg * M_PI / 180, p = M_PI * m, t = std::tan(alpha);
    const double ha = (g.addendum + g.shift) * m, hf = (g.dedendum - g.shift) * m;
    const double s = p / 2 + 2 * g.shift * m * t - g.backlash;  // the tooth thickness on the pitch line
    if (info) {
        info->module = m;
        info->pitchDiameter = 0;
        info->tipDiameter = ha;
        info->rootDiameter = hf;
    }
    if (s - 2 * ha * t <= 0) return failed("The teeth come to a point (a smaller addendum or less shift).");
    if (p - s - 2 * hf * t <= 0) return failed("The teeth touch at their roots (a smaller dedendum).");
    // The outline across the row: from the face's start, teeth every pitch (in the plane row / normal), then extruded
    // across the face; the face itself is the pitch line.
    auto pt = [&](double u, double h) { return origin.Translated(gp_Vec(row) * u + gp_Vec(normal) * h + gp_Vec(across) * y0); };
    try {
        BRepBuilderAPI_MakePolygon poly;
        const double base = -hf - 0.5 * m;
        poly.Add(pt(x0, base));
        poly.Add(pt(x1, base));
        poly.Add(pt(x1, -hf));
        std::vector<gp_Pnt> top;
        for (double c = x1 - p / 2; c - (s / 2 + hf * t) > x0 - 1e-9; c -= p) {  // teeth centered every pitch, from the end
            if (c + s / 2 + hf * t > x1 + 1e-9) continue;
            top.push_back(pt(c + s / 2 + hf * t, -hf));
            top.push_back(pt(c + s / 2 - ha * t, ha));
            top.push_back(pt(c - s / 2 + ha * t, ha));
            top.push_back(pt(c - s / 2 - hf * t, -hf));
        }
        if (top.empty()) return failed("The face is shorter than one tooth.");
        for (const gp_Pnt& q : top) poly.Add(q);
        poly.Add(pt(x0, -hf));
        poly.Close();
        const TopoDS_Face profile = BRepBuilderAPI_MakeFace(poly.Wire(), true).Face();
        const TopoDS_Shape teeth = BRepPrimAPI_MakePrism(profile, gp_Vec(across) * (y1 - y0)).Shape();
        // The slab of the teeth (from below the roots to above the tips, over the face): taken out, the teeth put in.
        BRepBuilderAPI_MakePolygon slabOutline(pt(x0, -hf - 0.2 * m), pt(x1, -hf - 0.2 * m), pt(x1, ha + 0.2 * m),
                                               pt(x0, ha + 0.2 * m), true);
        const TopoDS_Shape slab = BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(slabOutline.Wire(), true).Face(),
                                                        gp_Vec(across) * (y1 - y0)).Shape();
        const TopoDS_Shape kept = BRepAlgoAPI_Cut(shape, slab).Shape();
        const TopoDS_Shape toothed = BRepAlgoAPI_Common(teeth, slab).Shape();
        BRepAlgoAPI_Fuse fuse(kept, toothed);
        if (!fuse.IsDone()) return failed("The teeth could not be joined to the shape.");
        fuse.SimplifyResult();
        return fuse.Shape();
    } catch (const Standard_Failure& e) {
        return failed(QString("The rack failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape taperFaces(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& faces, const gp_Dir& pull,
                        const TopoDS_Shape& neutralFace, double angleDeg, QString* error) {
    auto failed = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (faces.empty()) return failed("Click the faces to taper.");
    gp_Pln neutral;
    {
        if (neutralFace.IsNull() || neutralFace.ShapeType() != TopAbs_FACE) return failed("Click the neutral plane (a planar face).");
        BRepAdaptor_Surface s(TopoDS::Face(neutralFace));
        if (s.GetType() != GeomAbs_Plane) return failed("The neutral plane must be a planar face.");
        neutral = s.Plane();
    }
    try {
        BRepOffsetAPI_DraftAngle draft(shape);
        const double angle = angleDeg * M_PI / 180;
        for (const TopoDS_Shape& f : faces) {
            if (f.ShapeType() != TopAbs_FACE) continue;
            draft.Add(TopoDS::Face(f), pull, angle, neutral);
            if (!draft.AddDone()) {
                draft.Remove(TopoDS::Face(f));
                return failed("A face cannot be tapered (parallel to the pull direction is needed, and a neighbor that can follow).");
            }
        }
        draft.Build();
        if (!draft.IsDone()) return failed("The faces could not be tapered.");
        return draft.Shape();
    } catch (const Standard_Failure& e) {
        return failed(QString("Tapering failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape text(const QString& text, const QString& fontPath, double size, const gp_Ax3& pen, bool filled,
                  QString* error) {
    auto failed = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (text.trimmed().isEmpty()) return failed("Type the text.");
    if (size <= 0) return failed("The size must be positive.");
    try {
        StdPrs_BRepFont font;
        if (!font.Init(NCollection_String(fontPath.toUtf8().constData()), size, 0)) return failed("The font could not be read.");
        StdPrs_BRepTextBuilder builder;
        const TopoDS_Shape faces = builder.Perform(font, NCollection_String(text.toUtf8().constData()), pen);
        if (faces.IsNull()) return failed("The text could not be made.");
        if (filled) return faces;
        TopoDS_Compound wires;
        BRep_Builder b;
        b.MakeCompound(wires);
        for (TopExp_Explorer ex(faces, TopAbs_WIRE); ex.More(); ex.Next()) b.Add(wires, ex.Current());
        return wires;
    } catch (const Standard_Failure& e) {
        return failed(QString("The text failed: %1").arg(e.GetMessageString()));
    }
}

TopoDS_Shape holes(const TopoDS_Shape& shape, const TopoDS_Shape& faceShape, const std::vector<gp_Pnt>& points,
                   int type, double diameter, double depth, double headDiameter, double headDepth, double headAngleDeg,
                   QString* error) {
    auto failed = [&](const QString& why) {
        if (error) *error = why;
        return TopoDS_Shape();
    };
    if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) return failed("Click the planar face to drill.");
    BRepAdaptor_Surface surface(TopoDS::Face(faceShape));
    if (surface.GetType() != GeomAbs_Plane) return failed("The face must be planar.");
    if (points.empty()) return failed("Click the points where the holes go.");
    if (diameter <= 0) return failed("The diameter must be positive.");
    gp_Dir n = surface.Plane().Axis().Direction();
    if (faceShape.Orientation() == TopAbs_REVERSED) n.Reverse();
    const gp_Pln plane = surface.Plane();
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    const double through = 2 * std::sqrt(box.SquareExtent());
    if (depth <= 0) depth = through;
    if (type == 1 && (headDiameter <= diameter || headDepth <= 0)) return failed("The counterbore must be wider than the hole and deep.");
    if (type == 2 && (headDiameter <= diameter || headAngleDeg <= 0 || headAngleDeg >= 180)) return failed("The countersink must be wider than the hole, its angle between 0 and 180.");
    try {
        TopoDS_Shape result = shape;
        for (const gp_Pnt& given : points) {
            // On the face's plane, going in (against the outward normal); a little above it so that the cut is clean.
            const gp_Pnt at = given.Translated(gp_Vec(n) * -gp_Vec(plane.Location(), given).Dot(gp_Vec(n)));
            const double above = 1e-3 * through;
            const gp_Ax2 axis(at.Translated(gp_Vec(n) * above), n.Reversed());
            TopoDS_Shape tool = BRepPrimAPI_MakeCylinder(axis, diameter / 2, depth + above).Shape();
            if (type == 1) {
                tool = BRepAlgoAPI_Fuse(tool, BRepPrimAPI_MakeCylinder(axis, headDiameter / 2, headDepth + above).Shape()).Shape();
            } else if (type == 2) {
                const double h = (headDiameter - diameter) / 2 / std::tan(headAngleDeg * M_PI / 360);
                const gp_Ax2 top(at.Translated(gp_Vec(n) * above), n.Reversed());
                const double r0 = headDiameter / 2 + above * std::tan(headAngleDeg * M_PI / 360);
                tool = BRepAlgoAPI_Fuse(tool, BRepPrimAPI_MakeCone(top, r0, diameter / 2, h + above).Shape()).Shape();
            }
            BRepAlgoAPI_Cut cut(result, tool);
            if (!cut.IsDone()) return failed("A hole could not be cut.");
            result = cut.Shape();
        }
        return result;
    } catch (const Standard_Failure& e) {
        return failed(QString("The holes failed: %1").arg(e.GetMessageString()));
    }
}

}  // namespace build
