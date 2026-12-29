// MainWindow: computing the shapes operations (updateOpNow: their preview, their result).
#include <QInputDialog>
#include <QRegularExpression>
#include <optional>
#include <QComboBox>
#include <Prs3d_ShadingAspect.hxx>
#include <TColStd_HArray1OfInteger.hxx>
#include <AIS_Triangulation.hxx>
#include <AIS_ColorScale.hxx>
#include <Aspect_SequenceOfColor.hxx>
#include <QWheelEvent>
#include <QCollator>
#include <QDrag>
#include <QJsonDocument>
#include "CadeosVersion.h"
#include "MainWindow.h"
#include "MainWindowShared.h"
#include "Expression.h"
#include "AgentServer.h"
#include "LineageGutter.h"
#include "Log.h"
#include <limits>
#include <queue>
#include "Build.h"
#include "Icons.h"
#include "KeyboardLayout.h"
#include "ShapeIO.h"
#include "MeshExport.h"
#include "MeshView.h"
#include "MeshImport.h"
#include "ToolTabs.h"
#include "PixelIcons.h"
#include "Assembly.h"
#include "Study.h"
#include "Palette.h"
#include "OpPanel.h"
#include <BRepMesh_IncrementalMesh.hxx>
#include <IMeshTools_Parameters.hxx>
#include <StdPrs_ToolTriangulatedShape.hxx>
#include <Prs3d.hxx>
#include <TopTools_MapOfShape.hxx>
#include <AIS_TextLabel.hxx>
#include <AIS_DataMapOfShapeDrawer.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Prs3d_TextAspect.hxx>
#include <Prs3d_ArrowAspect.hxx>
#include <Prs3d_DimensionAspect.hxx>
#include <PrsDim_RadiusDimension.hxx>
#include <PrsDim_AngleDimension.hxx>
#include <PrsDim_LengthDimension.hxx>
#include <gp_Pln.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <Precision.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepLProp_SLProps.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GC_MakeCircle.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2dConvert.hxx>
#include <GeomAPI.hxx>
#include <Geom_Plane.hxx>
#include <GeomProjLib.hxx>
#include <Geom_Circle.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include "Viewer.h"
#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <ElSLib.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <GProp_PrincipalProps.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepTools.hxx>
#include <Bnd_Box.hxx>
#include <Graphic3d_Camera.hxx>
#include <QCursor>
#include <QDateTime>
#include <QGuiApplication>
#include <QMouseEvent>
#include <BRep_Builder.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_IsoAspect.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Prs3d_PointAspect.hxx>
#include <TColStd_HArray1OfByte.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Iterator.hxx>
#include <Standard_Version.hxx>
#include <Geom2dAPI_ProjectPointOnCurve.hxx>
#include <Geom_Line.hxx>
#include <GeomAPI_ExtremaCurveSurface.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TColStd_ListOfInteger.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QColorDialog>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QRadioButton>
#include <QProgressDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QJsonArray>
#include <QHeaderView>
#include <QTableWidget>
#include <QLabel>
#include <QToolButton>
#include <sstream>
#include <cstring>
#include <Image_PixMap.hxx>
#include <AIS_TexturedShape.hxx>
#include <Message_ProgressScope.hxx>
#include <Message_ProgressIndicator.hxx>
#include <QTabBar>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScreen>
#include <QFrame>
#include <QAbstractSpinBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QMenu>
#include <QMenuBar>
#include <QBuffer>
#include <QThread>
#include <QStandardPaths>
#include <QSysInfo>
#include <QClipboard>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QScrollArea>
#include <QScrollBar>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QActionGroup>
#include "NumberEdit.h"
#include <QKeySequenceEdit>
#include <QPointer>

bool MainWindow::computeOpFace(OpCompute& oc) {  // Face
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        if (tab == 1) {  // Tangent
            const auto edges = p->shapes("contour");
            QStringList names;
            for (const OpPanel::FieldInputs& f : p->visibleInputs())
                if (f.name == "contour") names = f.names;
            QString pickError;
            std::vector<double> strengths;
            const std::vector<TopoDS_Shape> perEdge = tangentSupports(edges, &pickError, &strengths);
            if (edges.size() < 2) need = "Click the edges of a closed contour.";
            else {
                shape = build::tangentFilling(edges, perEdge, &error, &myOpWarning, strengths);
                if (!pickError.isEmpty()) myOpWarning = pickError;  // (the face made without it)
            }
            updateTangentTable(edges, names);
            break;
        }
        if (tab == 3) {  // on a face
            if (p->shape("surfaceFace").IsNull()) need = "Click the face (its surface).";
            else if (p->shapes("boundary").empty()) need = "Click the edges or wires of the contour.";
            else shape = build::faceOnFace(p->shape("surfaceFace"), p->shapes("boundary"), &error);
            break;
        }
        if (tab == 0 && p->shapes("edges").empty())
            need = "Click edges forming a closed planar contour.";
        else if (tab == 2 && p->shapes("points").size() < 3)
            need = "Click three points or more (in order).";
        else
            shape = build::make(kind, p->shapes(tab == 0 ? "edges" : "points"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpShell(OpCompute& oc) {  // Shell, Solid
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = myOp == Op::Shell ? PrimKind::Shell : PrimKind::Solid;
        if (p->shapes("faces").empty()) need = "Click faces.";
        else shape = build::make(kind, p->shapes("faces"), &error, myOp == Op::Shell ? p->number("tolerance") : 1e-6);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCompSolid(OpCompute& oc) {  // CompSolid
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::CompSolid;
        if (p->shapes("solids").empty()) need = "Click solids.";
        else shape = build::make(kind, p->shapes("solids"), &error, p->number("tolerance"));
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCompound(OpCompute& oc) {  // Compound
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        if (p->shapes("shapes").empty()) need = "Click the shapes.";
        else shape = build::make(PrimKind::Compound, p->shapes("shapes"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpBlock(OpCompute& oc) {  // Block
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Solid;
        baseName = "Block";
        if (p->shape("bottom").IsNull()) need = "Click the bottom face (a quadrangle).";
        else if (p->shape("top").IsNull()) need = "Click the top face (a quadrangle).";
        else shape = build::block(p->shape("bottom"), p->shape("top"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFilling(OpCompute& oc) {  // Filling
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Filling";
        const bool broken = p->option("broken");
        extra << (broken ? "(broken at each profile)" : "(smooth)");
        const auto profiles = p->shapes(tab == 0 ? "edges" : "wires");
        const auto guides = p->shapes("guides");
        const TopoDS_Shape startFace = p->shape("startTangent"), endFace = p->shape("endTangent");
        if (profiles.size() < 2) need = "Click two profiles or more, in order.";
        else if (!startFace.IsNull() || !endFace.IsNull()) {  // tangent to faces at its ends
            extra.clear();
            extra << "(tangent at its ends)";
            if (profiles.size() != 2 || tab != 0) error = "Tangent at the ends: two profiles (edges), for now.";
            else shape = build::tangentLoft(profiles[0], profiles[1], startFace, endFace, &error, &myOpWarning);
        } else if (!guides.empty()) {
            // A network (two guides or more, each crossing every profile): a Gordon surface, exactly through all the
            // curves; otherwise (or if it cannot be made) the filling following the guides.
            extra.clear();
            QString why;
            if (profiles.size() >= 2 && guides.size() >= 2) shape = build::gordon(profiles, guides, &why);
            if (!shape.IsNull()) {
                extra << "(Gordon: through every curve)";
            } else {
                extra << "(guided)";
                shape = build::guidedFilling(profiles, guides, &error);
                if (!shape.IsNull() && !why.isEmpty()) myOpWarning = "Not a Gordon surface (" + why + "): a filling, near the guides.";
            }
        } else
            shape = build::filling(profiles, !broken, &error);
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpRevolution(OpCompute& oc) {  // Revolution
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Revolution";
        const double angle = p->number(tab == 0 ? "axisAngle" : "dirAngle");
        extra << QString("(%1°)").arg(angle);
        // The axis: an edge, or the point and the direction (an edge made of them).
        TopoDS_Shape axis = tab == 0 ? p->shape("axis") : TopoDS_Shape();
        if (tab == 1 && !p->shape("point").IsNull()) {
            const gp_Vec d(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
            const gp_Pnt at = pointOf(p->shape("point"));
            if (d.Magnitude() < 1e-12) error = "The direction is null.";
            else axis = BRepBuilderAPI_MakeEdge(at, at.Translated(d.Normalized() * prim::baseSize())).Shape();
        }
        if (p->shapes("shapes").empty()) need = "Click the shapes to revolve.";
        else if (!error.isEmpty()) break;
        else if (axis.IsNull()) need = tab == 0 ? "Click the axis (a straight edge)." : "Click the point of the axis.";
        else if (std::abs(angle) < 1e-9) error = "A revolution of 0° makes no shape.";
        else if ((std::abs(p->number("scale") - 1) > 0 || std::abs(p->number("turn")) > 0) &&
                 std::abs(p->number("pitch")) > 0)
            error = "A pitch with a scale or a turning: not possible yet.";
        else if (std::abs(p->number("scale") - 1) > 0 || std::abs(p->number("turn")) > 0) {
            if (std::abs(p->number("scale") - 1) > 0) extra << QString("(scale %1 at the end)").arg(p->number("scale"));
            if (std::abs(p->number("turn")) > 0) extra << QString("(turning %1°)").arg(p->number("turn"));
            shape = oc.eachSource([&](const TopoDS_Shape& src) {
                return build::scaledRevolution(src, axis, angle, p->number("scale"), p->number("turn"), &error,
                                               p->option("bothSides"));
            });
        } else if (std::abs(p->number("pitch")) > 0) {  // helical: along the axis by the pitch per turn
            const double pitch = p->number("pitch");
            extra << QString("(pitch %1)").arg(pitch);
            TopoDS_Vertex first, last;
            TopExp::Vertices(TopoDS::Edge(axis), first, last, Standard_True);  // oriented, like the revolution
            const gp_Pnt a = BRep_Tool::Pnt(first), b = BRep_Tool::Pnt(last);
            if (a.Distance(b) < 1e-12) error = "The axis has no length.";
            else {
                const gp_Ax1 ax(a, gp_Dir(gp_Vec(a, b)));
                double turns = std::abs(angle) / 360;
                const bool left = angle < 0;
                shape = oc.eachSource([&](const TopoDS_Shape& src) {
                    TopoDS_Shape base = src;
                    double n = turns;
                    if (p->option("bothSides")) {  // from the shape screwed back, twice the turns
                        gp_Trsf turn, move;
                        turn.SetRotation(ax, -angle * M_PI / 180);
                        move.SetTranslation(gp_Vec(ax.Direction()) * (-pitch * turns));
                        base = BRepBuilderAPI_Transform(src, move * turn, Standard_True).Shape();
                        n = 2 * turns;
                    }
                    return build::helicalSweep(base, ax, pitch, n, left, &error);
                });
            }
        } else
            shape = oc.eachSource([&](const TopoDS_Shape& src) {
                return build::revolution(src, axis, angle, &error, p->option("bothSides"));
            });
        if (p->option("bothSides")) extra << "(both sides)";
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpExtrusion(OpCompute& oc) {  // Extrusion
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Extrusion";
        gp_Vec vector(0, 0, 0);
        // Scale S reached at the end: rate (S - 1) / length (build::scaledExtrusion: 1 + rate d);
        // both sides: 2 - S at the other end.
        const double endScale = p->number("scale");
        const bool scaled = std::abs(endScale - 1) > 0;
        if (scaled) extra << QString("(scale %1 at the end)").arg(endScale);
        const double turn = p->number("turn");
        if (std::abs(turn) > 0) extra << QString("(turning %1°)").arg(turn);
        auto extrude = [&](const TopoDS_Shape& src, const gp_Vec& v) {
            const double length = v.Magnitude();
            if (std::abs(turn) > 0 && length >= 1e-12 && p->option("continuousTurn"))  // an exact sweep
                return build::twistedExtrusion(src, v, turn, endScale, &error, p->option("bothSides"));
            if ((!scaled && std::abs(turn) == 0) || length < 1e-12)
                return build::extrusion(src, v, &error, p->option("bothSides"));
            // Linear: ruled between the start and the end section, scaled and turned (issue 145).
            const gp_XYZ rates = gp_XYZ(1, 1, 1) * ((endScale - 1) / length);
            return build::scaledExtrusion(src, v, rates, &error, p->option("bothSides"), turn);
        };
        if (tab == 0) {
            vector.SetCoord(p->number("dx"), p->number("dy"), p->number("dz"));
            if (vector.Magnitude() < 1e-9) error = "An extrusion of length 0 makes no shape.";
        } else if (tab == 1) {
            gp_Pnt start;
            if (p->shape("vector").IsNull()) need = "Click the vector (a straight edge).";
            else if (!edgeVector(p->shape("vector"), start, vector))
                error = "The vector must be a straight edge.";
            else if (p->number("distance") != 0)
                vector = vector.Normalized() * p->number("distance");
        } else if (tab == 2) {
            if (p->shape("from").IsNull()) need = "Click the start point.";
            else if (p->shape("to").IsNull()) need = "Click the end point.";
            else vector = gp_Vec(pointOf(p->shape("from")), pointOf(p->shape("to")));
        }
        if (tab == 4) {  // along a path (the former Sweep)
            const auto edges = p->shapes("path");
            if (p->shapes("shapes").empty()) need = "Click the profiles.";
            else if (edges.empty()) need = "Click the path.";
            if (!need.isEmpty()) break;
            TopoDS_Compound all;
            BRep_Builder builder;
            builder.MakeCompound(all);
            for (const TopoDS_Shape& e : edges) builder.Add(all, e);
            const TopoDS_Shape path = edges.size() == 1 ? edges.front() : TopoDS_Shape(all);
            const bool keep = p->option("keepOrientation");
            if (keep) extra << "(orientation kept)";
            const TopoDS_Shape guide = p->shape("guide");
            const bool scaled = !guide.IsNull() && p->option("scaleToGuide");
            if (!guide.IsNull()) extra << (scaled ? "(guided, scaled)" : "(guided)");
            shape = oc.eachSource([&](const TopoDS_Shape& src) { return build::sweep(src, path, keep, &error, guide, scaled); });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        if (tab == 3) {  // along each face's normal
            const double distance = p->number("normalDistance");
            extra << QString("(normal, %1)").arg(distance);
            if (p->shapes("shapes").empty()) need = "Click the faces to extrude.";
            else if (distance == 0) need = "Set the distance.";
            else shape = oc.eachSource([&](const TopoDS_Shape& src) {
                gp_Pnt origin;
                gp_Dir normal;
                if (src.ShapeType() != TopAbs_FACE) {
                    error = "Along the normal: faces only.";
                    return TopoDS_Shape();
                }
                if (!build::faceNormal(src, nullptr, origin, normal, &error)) return TopoDS_Shape();
                return extrude(src, gp_Vec(normal) * distance);
            });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        if (p->shapes("shapes").empty()) need = "Click the shapes to extrude.";
        if (need.isEmpty() && error.isEmpty()) {
            extra << QString("(vector %1, %2, %3)").arg(vector.X()).arg(vector.Y()).arg(vector.Z());
            shape = oc.eachSource([&](const TopoDS_Shape& src) { return extrude(src, vector); });
            if (p->option("bothSides")) extra << "(both sides)";
        }
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpProjection(OpCompute& oc) {  // Projection
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Projection";
        const TopoDS_Shape target = p->shape(tab == 0 ? "face" : "edge");
        if (p->shapes("shapes").empty()) need = "Click the vertices or edges to project.";
        else if (target.IsNull()) need = tab == 0 ? "Click the face." : "Click the edge.";
        else shape = oc.eachSource([&](const TopoDS_Shape& src) {
            return build::projection(src, target, &error);
        });
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpExtend(OpCompute& oc) {  // Extend
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Extended";
        if (p->shape("face").IsNull()) need = "Click the face to extend.";
        else if (p->shape("edge").IsNull()) need = "Click the edge of the side to extend.";
        else shape = build::extendFace(p->shape("face"), p->shape("edge"), p->number("length"),
                                       p->choice("continuity") == 0 ? 0 : p->choice("continuity") == 1 ? 2 : 1, &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFitSurface(OpCompute& oc) {  // FitSurface
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Fitted";
        std::vector<gp_Pnt> points;
        for (const TopoDS_Shape& s : p->shapes("points")) {
            if (const Part* part = wholePartOf(s); part && !part->deadMesh.isEmpty()) {  // an imported mesh: its nodes
                if (MeshState* m = freshMesh(const_cast<Part*>(part)))
                    for (const meshview::Mesh::Face& f : m->mesh->faces)
                        for (int i = 1; i <= f.triangulation->NbNodes(); ++i)
                            points.push_back(f.triangulation->Node(i).Transformed(part->placement));
                continue;
            }
            TopTools_IndexedMapOfShape vertices;
            TopExp::MapShapes(s, TopAbs_VERTEX, vertices);
            for (int i = 1; i <= vertices.Extent(); ++i) points.push_back(BRep_Tool::Pnt(TopoDS::Vertex(vertices(i))));
        }
        if (points.empty()) {
            need = "Click the points (vertices, a point cloud, an imported mesh).";
            break;
        }
        double deviation = 0;
        shape = build::fitSurface(points, int(std::lround(p->number("grid"))), p->number("tolerance"), &deviation, &error);
        if (!shape.IsNull())
            extra << QString("(%1 points, the farthest at %2)").arg(points.size()).arg(QString::number(deviation, 'g', 3));
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpDeform(OpCompute& oc) {  // Deform
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Deformed";
        const TopoDS_Shape face = p->shape("face");
        const auto points = p->shapes("points");
        QStringList names;
        for (const OpPanel::FieldInputs& f : p->visibleInputs())
            if (f.name == "points") names = f.names;
        if (myPulls.size() != points.size()) {
            const double lift = prim::baseSize() / 10;  // (a new point: pulled along the normal by a tenth)
            while (myPulls.size() < points.size()) myPulls.push_back({lift, 0, 0, 0});
            myPulls.resize(points.size());
        }
        // The table, rebuilt only when its rows change.
        if (myPullTable) {
            QString key = names.join('|');
            for (const Pull& q : myPulls) key += QString("|%1/%2/%3/%4").arg(q.normal).arg(q.dx).arg(q.dy).arg(q.dz);
            if (key != myPullTableKey) {
                myPullTableKey = key;
                QSignalBlocker block(myPullTable);
                myPullTable->setRowCount(int(myPulls.size()));
                for (int r = 0; r < int(myPulls.size()); ++r) {
                    auto* name = new QTableWidgetItem(r < names.size() ? names[r] : QString("Point %1").arg(r + 1));
                    name->setFlags(Qt::ItemIsEnabled);
                    myPullTable->setItem(r, 0, name);
                    const Pull& q = myPulls[size_t(r)];
                    const double values[] = {q.normal, q.dx, q.dy, q.dz};
                    for (int c = 0; c < 4; ++c) myPullTable->setItem(r, c + 1, new QTableWidgetItem(NumberEdit::format(values[c])));
                }
            }
        }
        if (face.IsNull()) {
            need = "Click the face to deform.";
            break;
        }
        if (points.empty()) {
            need = "Click the points to pull (on the face; G: made on the fly).";
            break;
        }
        std::vector<std::pair<gp_Pnt, gp_Vec>> pulls;
        for (size_t i = 0; i < points.size(); ++i) {
            const gp_Pnt at = BRep_Tool::Pnt(TopoDS::Vertex(points[i]));
            const Pull& q = myPulls[i];
            pulls.push_back({at, build::faceNormalAt(face, at) * q.normal + gp_Vec(q.dx, q.dy, q.dz)});
        }
        double radius = p->number("radius");
        if (radius > 0 && p->option("radiusRelative")) {  // of the face's size (its box's diagonal)
            Bnd_Box box;
            BRepBndLib::Add(face, box);
            radius *= box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
        }
        shape = build::deformFace(face, pulls, p->option("keepBorder"), int(std::lround(p->number("detail"))), radius, &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpBlend(OpCompute& oc) {  // Blend
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Blend";
        for (const char* f : {"edge1", "face1", "edge2", "face2"})
            if (p->shape(f).IsNull() && need.isEmpty()) need = QString("Click %1.").arg(QString(f).replace("1", " 1").replace("2", " 2"));
        if (!need.isEmpty()) break;
        const bool g2 = p->choice("continuity") == 0;
        extra << (g2 ? "(G2)" : "(G1)");
        shape = build::blend(p->shape("edge1"), p->shape("face1"), p->shape("edge2"), p->shape("face2"), g2,
                             p->number("tension1"), p->number("tension2"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpRuled(OpCompute& oc) {  // Ruled
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Ruled";
        const auto edges = p->shapes("edges");
        if (edges.empty()) {
            need = "Click the edges (lying on a face).";
            break;
        }
        if (p->shape("face").IsNull()) {
            need = "Click the face they lie on.";
            break;
        }
        const double angle = tab == 0 ? 90 : tab == 1 ? 0 : p->number("angle");
        shape = build::ruledSurface(edges, p->shape("face"), angle, p->number("length"), p->option("flip"),
                                    p->option("bothSides"), &error);
        if (!shape.IsNull()) {
            shape = build::simplest(shape);
            kind = kindFor(shape);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpOffset(OpCompute& oc) {  // Offset
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Offset";
        if (p->shapes("shapes").empty()) {
            need = "Click faces or shells.";
            break;
        }
        shape = oc.eachSource([&](const TopoDS_Shape& src) {
            return build::offset(src, p->number("distance"), p->option("fill"), &error);
        });
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpSweep(OpCompute& oc) {  // Sweep, Helix
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = myOp == Op::Sweep ? "Sweep" : "Helix";
        const auto sources = p->shapes("shapes");
        if (sources.empty()) {
            need = "Click the profiles.";
            break;
        }
        TopoDS_Shape path;
        gp_Ax1 axis(gp::Origin(), gp::DZ());
        if (myOp == Op::Sweep) {
            const auto edges = p->shapes("path");
            if (edges.empty()) {
                need = "Click the path.";
                break;
            }
            TopoDS_Compound all;
            BRep_Builder builder;
            builder.MakeCompound(all);
            for (const TopoDS_Shape& e : edges) builder.Add(all, e);
            path = edges.size() == 1 ? edges.front() : TopoDS_Shape(all);
        } else {
            gp_Pnt origin = p->shape("origin").IsNull() ? gp::Origin() : pointOf(p->shape("origin"));
            gp_Vec direction(0, 0, 1);
            if (!p->shape("axis").IsNull()) {
                gp_Pnt start;
                if (!edgeVector(p->shape("axis"), start, direction)) {
                    error = "The axis must be a straight edge.";
                    break;
                }
                if (p->shape("origin").IsNull()) origin = start;  // on the axis
            }
            axis = gp_Ax1(origin, gp_Dir(direction));
        }
        std::vector<TopoDS_Shape> results;
        for (const TopoDS_Shape& src : sources) {
            const TopoDS_Shape r = myOp == Op::Sweep
                                       ? build::sweep(src, path, false, &error)
                                       : build::helicalSweep(src, axis, p->number("pitch"), p->number("turns"),
                                                             p->option("leftHanded"), &error);
            if (r.IsNull()) break;
            results.push_back(r);
        }
        if (!error.isEmpty()) break;
        shape = oneOrCompound(results);
        kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpBoundary(OpCompute& oc) {  // Boundary
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Boundary";
        const auto sources = p->shapes("shapes");
        if (sources.empty()) {
            need = "Click the wires / shells / compsolids.";
            break;
        }
        std::vector<TopoDS_Shape> results;
        for (const TopoDS_Shape& s : sources) {
            const TopoDS_Shape b = build::boundary(s, &error);
            if (b.IsNull()) break;
            results.push_back(b);
        }
        if (!error.isEmpty()) break;
        shape = oneOrCompound(results);
        kind = kindFor(shape);
        break;
    } while (false);
    return true;
}
