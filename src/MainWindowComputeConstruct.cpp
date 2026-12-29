// MainWindow: computing the construct operations (updateOpNow: their preview, their result).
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

bool MainWindow::computeOpPoint(OpCompute& oc) {  // Point
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        gp_Pnt point;
        bool ok = false;
        // Tabs: Coordinates (live at first: the point under the cursor), On edge, On face.
        if (tab == 0) {
            point.SetCoord(p->number("x"), p->number("y"), p->number("z"));
            ok = true;
            if (myPointLive) extra << "(hover a shape: Shift an edge, Ctrl a vertex; click to fix)";
        } else if (tab == 1) {
            if (p->shapes("edges").empty()) need = "Click an edge (or connected edges, in order).";
            else ok = build::pointOnEdges(p->shapes("edges"), p->number("position"), point, &error);
            extra << QString("(at %1)").arg(p->number("position"));
        } else {
            if (p->shape("face").IsNull()) need = "Click a face.";
            else ok = build::pointOnFace(p->shape("face"), p->number("u"), p->number("v"), point);
            extra << QString("(at u=%1 v=%2)").arg(p->number("u")).arg(p->number("v"));
        }
        for (Viewer* v : myViews) v->setPointProbe(tab == 0 && myPointLive, gSnapPixels);
        if (ok) {
            custom = std::make_unique<Part>();
            custom->kind = PrimKind::Point;
            custom->color = defaultColor(PrimKind::Point);
            custom->base = {point.X(), point.Y(), point.Z()};
            custom->setShape(custom->buildShape());
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpEdge(OpCompute& oc) {  // Edge
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Edge;
        if (tab == 3) {  // the silhouette lines for a direction
            const auto shapes = p->shapes("silhouetteShapes");
            const gp_Vec d(p->number("silX"), p->number("silY"), p->number("silZ"));
            if (shapes.empty()) need = "Click the faces (or objects).";
            else if (d.Magnitude() < 1e-12) error = "The direction is null.";
            else {
                TopoDS_Compound all;
                BRep_Builder builder;
                builder.MakeCompound(all);
                for (const TopoDS_Shape& s : shapes) builder.Add(all, s);
                shape = build::silhouette(all, gp_Dir(d), int(std::lround(p->number("silGrid"))), &error);
                if (!shape.IsNull()) shape = build::simplest(shape);
            }
            break;
        }
        if (tab == 2) {  // at a distance from an edge, on a face
            if (p->shape("offsetEdge").IsNull()) need = "Click the edge to offset.";
            else if (p->shape("offsetFace").IsNull()) need = "Click the face it lies on.";
            else shape = build::offsetOnFace(p->shape("offsetEdge"), p->shape("offsetFace"), p->number("offsetDistance"),
                                             p->option("offsetFlip"), &error);
            break;
        }
        if (tab == 1) {  // iso-line of each face
            const bool uConstant = p->choice("iso") == 0;
            const auto faces = p->shapes("faces");
            if (faces.empty()) need = "Click faces.";
            BRep_Builder builder;
            TopoDS_Compound all;
            builder.MakeCompound(all);
            int count = 0;
            for (size_t i = 0; i < faces.size() && error.isEmpty(); ++i) {
                double t = p->number("position");
                // Through a point: the position of its projection on the face.
                if (!p->shape("through").IsNull()) {
                    double u = 0, v = 0;
                    if (!build::faceParameters(faces[i], pointOf(p->shape("through")), u, v, &error)) break;
                    t = uConstant ? u : v;
                    if (i == 0) p->setNumber("position", t);  // shown (no change signal)
                }
                if (i == 0) extra << QString("(%1 = %2)").arg(uConstant ? "U" : "V").arg(t);
                const TopoDS_Shape line = build::isoLine(faces[i], !uConstant, t, p->option("trim"), &error);
                if (line.IsNull()) break;
                // Several pieces (trimmed): each one an edge of the result.
                if (line.ShapeType() == TopAbs_COMPOUND)
                    for (TopoDS_Iterator it(line); it.More(); it.Next(), ++count) builder.Add(all, it.Value());
                else
                    builder.Add(all, line), ++count;
            }
            if (error.isEmpty() && count > 0)
                shape = count == 1 ? TopoDS_Shape(TopoDS_Iterator(all).Value()) : TopoDS_Shape(all);
        } else if (p->shapes("points").size() < 2) {
            need = "Click two points (a segment) or more (a spline).";
        } else {
            shape = build::make(kind, p->shapes("points"), &error);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpWire(OpCompute& oc) {  // Wire
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Wire;
        if (tab == 0) {
            if (p->shapes("edges").empty()) need = "Click connected edges, in any order.";
            else shape = build::make(kind, p->shapes("edges"), &error, p->number("tolerance"));
        } else {
            const bool closed = p->option("closed");
            if (closed) extra << "(closed)";
            if (p->shapes("points").size() < 2) need = "Click two points or more (a polyline).";
            else shape = build::polyline(pointsOf(p->shapes("points")), closed, &error);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpPath(OpCompute& oc) {  // Path
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        kind = PrimKind::Edge;
        baseName = "Path";
        const auto points = p->shapes("points");
        QStringList nodeNames, tangentNames;
        for (const OpPanel::FieldInputs& f : p->visibleInputs()) {
            if (f.name == "points") nodeNames = f.names;
            if (f.name == "tangents") tangentNames = f.names;
        }
        if (myPathNodes.size() != points.size()) myPathNodes.resize(points.size());
        // A tangency just clicked (Tangent to an edge / a face): into the tangents list, for its node.
        for (const char* field : {"edgePick", "facePick"}) {
            const TopoDS_Shape picked = p->shape(field);
            if (picked.IsNull()) continue;
            QString pickedName;
            for (const OpPanel::FieldInputs& f : p->visibleInputs())
                if (f.name == field && !f.names.isEmpty()) pickedName = f.names.front();
            QSignalBlocker block(p);
            QString ignored;
            if (myPathPickRow >= 0 && myPathPickRow < int(myPathNodes.size())) {
                std::vector<std::pair<TopoDS_Shape, QString>> list;
                const auto tangents = p->shapes("tangents");
                int index = -1;
                for (size_t k = 0; k < tangents.size(); ++k) {
                    list.push_back({tangents[k], k < size_t(tangentNames.size()) ? tangentNames[int(k)] : QString()});
                    if (tangents[k].IsSame(picked)) index = int(k);
                }
                if (index < 0) {
                    index = int(list.size());
                    list.push_back({picked, pickedName});
                    tangentNames << pickedName;
                }
                p->setFieldShapes("tangents", list, &ignored);
                myPathNodes[size_t(myPathPickRow)].tangent = index;
                myPathNodes[size_t(myPathPickRow)].normal = myPathPickNormal && std::string(field) == "facePick";
            }
            p->setFieldShapes(field, {}, &ignored);
            myPathPickRow = -1;
            p->activateField("points");
        }
        const auto tangents = p->shapes("tangents");
        std::vector<build::PathNode> nodes;
        for (size_t i = 0; i < points.size(); ++i) {
            build::PathNode node;
            node.point = BRep_Tool::Pnt(TopoDS::Vertex(points[i]));
            const PathNodeChoice& c = myPathNodes[i];
            node.type = build::PathNode::Type(std::clamp(c.type, 0, 2));
            node.in = c.in;
            node.out = c.out;
            if (c.tangent >= 0 && c.tangent < int(tangents.size())) node.tangent = tangents[size_t(c.tangent)];
            node.normal = c.normal;
            node.custom = c.custom;
            node.handle = c.handle;
            node.customIn = c.customIn;
            node.inHandle = c.inHandle;
            nodes.push_back(node);
        }
        updatePathTable(nodeNames, tangentNames);
        if (points.size() < 2) {
            need = "Click two nodes or more (points, in order; G: made on the fly).";
            break;
        }
        std::vector<std::pair<gp_Pnt, gp_Pnt>> handles;
        shape = build::path3d(nodes, p->option("closed"), &handles, &error);
        if (shape.IsNull()) break;
        myPathHandles = handles;
        // The handles: a line from each node to each of its handle points (as in the sketch).
        TopoDS_Compound marks, dots;
        BRep_Builder b;
        b.MakeCompound(marks);
        b.MakeCompound(dots);
        const bool closed = p->option("closed");
        for (size_t i = 0; i < nodes.size(); ++i) {
            const bool first = i == 0 && !closed, last = i + 1 == nodes.size() && !closed;
            for (const auto& [end, use] : {std::pair{handles[i].first, !first}, std::pair{handles[i].second, !last}}) {
                if (!use || end.Distance(nodes[i].point) < 1e-12) continue;
                b.Add(marks, BRepBuilderAPI_MakeEdge(nodes[i].point, end).Shape());
                b.Add(dots, BRepBuilderAPI_MakeVertex(end).Shape());
            }
        }
        const Quantity_Color handleColor(0.20, 0.22, 0.26, Quantity_TOC_RGB);  // (dark gray: seen on any background)
        addOpMark(marks, handleColor, 1.0);
        Handle(AIS_Shape) points3d = addOpMark(dots, handleColor, 1.0);
        points3d->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O_POINT, handleColor, 2.0));
        myViewer->context()->Redisplay(points3d, Standard_False);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpSketch(OpCompute& oc) {  // Sketch
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        // The sketch's plane (that of the face, on its outer side) and origin (the
        // point brought onto it); its X and Y axes shown.
        mySketchPlaneChoice.reset();
        const TopoDS_Shape face = p->shape("plane");
        const TopoDS_Shape origin = p->shape("origin");
        if (face.IsNull()) need = "Click a planar face.";
        else {
            gp_Ax3 plane;
            if (!sketchPlaneFrom(face, origin, p->shape("xdir"), p->shape("ydir"), plane, error)) break;
            const gp_Pnt onPlane = plane.Location();
            mySketchPlaneChoice = plane;
            if (const Part* edited = partByUid(mySketchPlaneEdited)) {  // Edit: the sketch itself, on the new plane
                sketch::Sketch moved;
                if (sketch::fromJson(edited->sketch, moved) && !moved.elements.empty()) {
                    moved.plane = plane;
                    QString why;
                    shape = sketch::build(moved, &why);
                    if (!shape.IsNull()) {
                        kind = PrimKind::Compound;
                        baseName = "Sketch";
                        break;
                    }
                }
            }
            {
                const double length = prim::baseSize() * 0.4;
                TopoDS_Compound axes;
                BRep_Builder b;
                b.MakeCompound(axes);
                b.Add(axes, BRepBuilderAPI_MakeEdge(onPlane, onPlane.Translated(gp_Vec(plane.XDirection()) * length)).Shape());
                b.Add(axes, BRepBuilderAPI_MakeEdge(onPlane, onPlane.Translated(gp_Vec(plane.YDirection()) * length * 0.6)).Shape());
                shape = axes;
                kind = PrimKind::Compound;
                baseName = "Sketch";
            }
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCutPlane(OpCompute& oc) {  // CutPlane
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        // Through the point (by default the face's center, at the middle of its parameters), shifted along
        // the normal, turned about its lines U = 0.5 and V = 0.5; its normal: the side kept.
        if (p->shape("plane").IsNull()) {
            need = "Click a planar face.";
            break;
        }
        gp_Pnt at;
        gp_Ax3 frame;
        double half = 0;
        if (!cutPlaneStart(p->shape("plane"), p->shape("point"), at, frame, half)) {
            error = "The plane must be a planar face.";
            break;
        }
        const gp_Dir normal = frame.Direction();
        gp_Ax3 cut(at.Translated(gp_Vec(normal) * p->number("shift")), normal, frame.XDirection());
        const double toRad = M_PI / 180;
        cut.Rotate(gp_Ax1(cut.Location(), cut.YDirection()), p->number("angleU") * toRad);  // about U = 0.5 (along V)
        cut.Rotate(gp_Ax1(cut.Location(), cut.XDirection()), p->number("angleV") * toRad);  // about V = 0.5 (along U)
        if (p->option("reversed")) cut.ZReverse();
        const TopoDS_Shape square = BRepBuilderAPI_MakeFace(gp_Pln(cut), -half, half, -half, half).Shape();
        custom = std::make_unique<Part>();
        custom->kind = PrimKind::CutPlane;
        Quantity_Color::ColorFromHex("#e04cb8", custom->color);
        custom->setShape(square);
        baseName = "CuttingPlane";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpText(OpCompute& oc) {  // Text
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        static const char* files[] = {"LiberationSans-Regular", "LiberationSans-Bold", "LiberationSerif-Regular",
                                      "LiberationSerif-Bold", "LiberationMono-Regular", "LiberationMono-Bold",
                                      "DejaVuSans", "DejaVuSans-Bold"};
        const int f = std::clamp(p->choice("font"), 0, 7);
        // The font out of the resources into a file OpenCascade can read (once per run).
        const QString path = QDir::temp().filePath(QString("cadeos-%1-%2.ttf").arg(QCoreApplication::applicationPid()).arg(files[f]));
        if (!QFile::exists(path)) QFile::copy(QString(":/fonts/%1.ttf").arg(files[f]), path);
        gp_Ax3 pen;
        if (const TopoDS_Shape plane = p->shape("plane"); !plane.IsNull()) {
            BRepAdaptor_Surface s(TopoDS::Face(plane));
            if (s.GetType() != GeomAbs_Plane) {
                error = "The plane must be a planar face.";
                break;
            }
            pen = s.Plane().Position();
            if (plane.Orientation() == TopAbs_REVERSED) pen.ZReverse();
            GProp_GProps props;
            BRepGProp::SurfaceProperties(plane, props);
            pen.SetLocation(props.CentreOfMass());
        }
        if (const TopoDS_Shape at = p->shape("at"); !at.IsNull() && at.ShapeType() == TopAbs_VERTEX) {
            const gp_Pnt q = BRep_Tool::Pnt(TopoDS::Vertex(at));
            const gp_Vec d(pen.Location(), q);
            pen.SetLocation(q.Translated(gp_Vec(pen.Direction()) * -d.Dot(gp_Vec(pen.Direction()))));  // (onto the plane)
        }
        shape = build::text(p->text("text"), path, p->number("size"), pen, p->option("filled"), &error);
        kind = PrimKind::Compound;
        baseName = "Text";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpPrimitive(OpCompute& oc) {  // Primitive
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        custom = std::make_unique<Part>();
        custom->kind = myPrimKind == PrimKind::Cone ? PrimKind::Cylinder : myPrimKind;
        const QString tabName = p->currentTabLabel();
        const bool typed = tabName == "Coordinates";
        // Where it stands: typed, or the point clicked (O when left empty).
        gp_Pnt at = typed ? gp_Pnt(p->number("x"), p->number("y"), p->number("z"))
                          : p->shape("at").IsNull() ? gp::Origin() : pointOf(p->shape("at"));
        for (size_t i = 0; i < prim::params(custom->kind).size(); ++i)
            custom->params[i] = p->number(QString("p%1").arg(i));
        gp_Vec d(0, 0, 1);  // its axis (cylinder, cone, torus)
        if (typed) d = gp_Vec(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
        else if (!p->shape("axis").IsNull()) {
            gp_Pnt start;
            if (!edgeVector(p->shape("axis"), start, d)) error = "The axis must be a straight edge.";
        }
        if (custom->kind == PrimKind::Vector && tabName == "Two points") {  // from a point to another
            if (p->shape("to").IsNull()) {
                custom.reset();
                need = "Click the end point.";
                break;
            }
            const gp_Pnt a = p->shape("from").IsNull() ? gp::Origin() : pointOf(p->shape("from"));
            const gp_Pnt c = pointOf(p->shape("to"));
            at = a;
            custom->params[0] = c.X() - a.X();
            custom->params[1] = c.Y() - a.Y();
            custom->params[2] = c.Z() - a.Z();
        }
        if (custom->kind == PrimKind::Box && tabName == "Two points") {  // two opposite corners
            if (p->shape("corner2").IsNull()) {
                custom.reset();
                need = "Click the opposite corner.";
                break;
            }
            const gp_Pnt a = p->shape("corner1").IsNull() ? gp::Origin() : pointOf(p->shape("corner1"));
            const gp_Pnt c = pointOf(p->shape("corner2"));
            at = gp_Pnt(std::min(a.X(), c.X()), std::min(a.Y(), c.Y()), std::min(a.Z(), c.Z()));
            custom->params[0] = std::abs(c.X() - a.X());
            custom->params[1] = std::abs(c.Y() - a.Y());
            custom->params[2] = std::abs(c.Z() - a.Z());
        }
        if (custom->kind == PrimKind::Cylinder) {
            // Two points / an edge: the base, the axis and the height from them.
            if (tabName == "Two points" || tabName == "Edge") {
                gp_Pnt from, to;
                if (tabName == "Two points") {
                    if (p->shape("to").IsNull()) need = "Click the top center.";
                    else {
                        from = p->shape("from").IsNull() ? gp::Origin() : pointOf(p->shape("from"));
                        to = pointOf(p->shape("to"));
                    }
                } else if (p->shape("edge").IsNull()) need = "Click a straight edge (base to top).";
                else if (gp_Vec v; !edgeVector(p->shape("edge"), from, v)) error = "The edge must be straight.";
                else to = from.Translated(v);
                if (!need.isEmpty() || !error.isEmpty()) {
                    custom.reset();
                    break;
                }
                at = from;
                d = gp_Vec(from, to);
                custom->params[1] = d.Magnitude();
            }
            // Another top radius: a cone.
            const double r = custom->params[0], top = p->number("topRadius"), h = custom->params[1];
            if (std::abs(top - r) > 1e-9 * std::max(1.0, r)) {
                custom->kind = PrimKind::Cone;
                custom->params = {r, top, h};
            }
        }
        custom->color = defaultColor(custom->kind);
        custom->base = {at.X(), at.Y(), at.Z()};
        // Cylinder, cone, torus: along their axis, a rotation of their placement about the base point.
        if (custom->kind == PrimKind::Cylinder || custom->kind == PrimKind::Cone || custom->kind == PrimKind::Torus) {
            if (error.isEmpty() && d.Magnitude() < 1e-12) error = "The axis direction is null.";
            if (!error.isEmpty()) {
                custom.reset();
                break;
            }
            const gp_Dir dir(d);
            gp_Trsf turn;
            if (dir.IsOpposite(gp::DZ(), 1e-12)) turn.SetRotation(gp_Ax1(at, gp::DX()), M_PI);
            else if (!dir.IsEqual(gp::DZ(), 1e-12))
                turn.SetRotation(gp_Ax1(at, gp::DZ().Crossed(dir)), gp::DZ().Angle(dir));
            custom->placement = turn;
        }
        try {
            custom->setShape(custom->buildShape());
        } catch (const Standard_Failure&) {
            custom.reset();
        }
        if (!custom || custom->shape.IsNull()) {
            custom.reset();
            error = "These values do not make a valid shape.";
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCircle(OpCompute& oc) {  // Circle, Disk
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = myOp == Op::Circle ? PrimKind::Edge : PrimKind::Face;
        TopoDS_Shape curve;
        if (tab == 0) {
            const gp_Pnt center = p->shape("center").IsNull() ? gp::Origin() : pointOf(p->shape("center"));
            gp_Dir normal = gp::DZ();
            gp_Pnt start;
            gp_Vec along;
            if (!p->shape("axis").IsNull()) {
                if (edgeVector(p->shape("axis"), start, along)) normal = gp_Dir(along);
                else error = "The normal must be a straight edge.";
            }
            if (error.isEmpty()) curve = build::circle(center, normal, p->number("radius"), &error);
        } else if (p->shape("p1").IsNull() || p->shape("p2").IsNull() || p->shape("p3").IsNull()) {
            need = "Click three points.";
        } else {
            curve = build::circle3(pointOf(p->shape("p1")), pointOf(p->shape("p2")),
                                   pointOf(p->shape("p3")), &error);
        }
        const bool filled = myOp == Op::Disk || (p->hasOption("filled") && p->option("filled"));
        if (!curve.IsNull()) shape = filled ? build::faceOf(curve, &error) : curve;
        kind = filled ? PrimKind::Face : PrimKind::Edge;
        baseName = filled ? "Disk" : "Circle";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpArc(OpCompute& oc) {  // Arc
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Edge;
        baseName = "Arc";
        const char* names[2][3] = {{"start", "middle", "end"}, {"center", "from", "to"}};
        std::vector<gp_Pnt> pts;
        for (const char* n : names[tab == 1 ? 1 : 0])
            if (!p->shape(n).IsNull()) pts.push_back(pointOf(p->shape(n)));
        if (pts.size() < 3) need = "Click the three points.";
        else shape = tab == 0 ? build::arc3(pts[0], pts[1], pts[2], &error)
                              : build::arcCenter(pts[0], pts[1], pts[2], &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpLibraryImport(OpCompute& oc) {  // LibraryImport
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        computeLibraryImport(shape, kind, baseName, need, error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCurve(OpCompute& oc) {  // Curve
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Edge;
        baseName = "Curve";
        const gp_Pnt origin = p->shape("origin").IsNull() ? gp::Origin() : pointOf(p->shape("origin"));
        gp_Vec x(1, 0, 0), y(0, 1, 0);
        gp_Pnt start;
        if (!p->shape("xDir").IsNull() && !edgeVector(p->shape("xDir"), start, x))
            error = "The X direction must be a straight edge.";
        if (!p->shape("yDir").IsNull() && !edgeVector(p->shape("yDir"), start, y))
            error = "The Y direction must be a straight edge.";
        if (error.isEmpty())
            shape = build::parametricCurve(origin, x, y, p->text("fx"), p->text("fy"), p->text("fz"), p->number("t0"),
                                           p->number("t1"), int(p->number("points")),
                                           [this](const QString& name, double& value) { return parameterValue(name, value); },
                                           &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpEllipse(OpCompute& oc) {  // Ellipse, EllipseArc
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Edge;
        baseName = myOp == Op::Ellipse ? "Ellipse" : "EllipseArc";
        const gp_Pnt center = p->shape("center").IsNull() ? gp::Origin() : pointOf(p->shape("center"));
        gp_Vec normal(0, 0, 1), x(1, 0, 0);
        gp_Pnt start;
        if (!p->shape("axis").IsNull() && !edgeVector(p->shape("axis"), start, normal))
            error = "The normal must be a straight edge.";
        if (!p->shape("xAxis").IsNull() && !edgeVector(p->shape("xAxis"), start, x))
            error = "The major direction must be a straight edge.";
        if (error.isEmpty())
            shape = myOp == Op::Ellipse
                        ? build::ellipse(center, gp_Dir(normal), gp_Dir(x), p->number("majorRadius"),
                                         p->number("minorRadius"), &error)
                        : build::ellipseArc(center, gp_Dir(normal), gp_Dir(x), p->number("majorRadius"),
                                            p->number("minorRadius"), p->number("startAngle"), p->number("endAngle"),
                                            &error);
        if (!shape.IsNull() && myOp == Op::Ellipse && p->hasOption("filled") && p->option("filled")) {
            shape = build::faceOf(shape, &error);  // filled: a face
            kind = PrimKind::Face;
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpPlane(OpCompute& oc) {  // Plane
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Plane";
        gp_Pnt center;
        gp_Vec normal;
        if (tab == 0) {
            center = p->shape("point").IsNull() ? gp::Origin() : pointOf(p->shape("point"));
            gp_Pnt start;
            if (p->shape("normal").IsNull()) need = "Click the normal (a straight edge).";
            else if (!edgeVector(p->shape("normal"), start, normal)) error = "The normal must be a straight edge.";
        } else if (tab == 2) {
            for (const char* name : {"point1", "point2", "point3"})
                if (need.isEmpty() && p->shape(name).IsNull())
                    need = QString("Click point %1.").arg(QString(name).back());
            if (need.isEmpty())
                shape = build::planeThroughPoints(pointOf(p->shape("point1")), pointOf(p->shape("point2")),
                                                  pointOf(p->shape("point3")), p->number("size"), &error);
            break;
        } else if (p->shapes("faces").empty()) {
            need = "Click faces.";
        } else {  // a plane on each face (its center, its normal)
            std::vector<TopoDS_Shape> planes;
            for (const TopoDS_Shape& face : p->shapes("faces")) {
                gp_Dir n;
                if (!build::faceNormal(face, nullptr, center, n, &error)) break;
                planes.push_back(build::plane(center, gp_Vec(n), p->number("size"), &error));
                if (planes.back().IsNull()) break;
            }
            if (error.isEmpty()) shape = oneOrCompound(planes);
            break;
        }
        if (need.isEmpty() && error.isEmpty()) shape = build::plane(center, normal, p->number("size"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpRectangle(OpCompute& oc) {  // Rectangle
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Rectangle";
        if (tab == 1) {  // two opposite corners: the axis plane where one coordinate is the same
            if (p->shape("corner1").IsNull()) need = "Click the first corner.";
            else if (p->shape("corner2").IsNull()) need = "Click the opposite corner.";
            if (!need.isEmpty()) break;
            const gp_Pnt a = pointOf(p->shape("corner1")), b = pointOf(p->shape("corner2"));
            const gp_XYZ d = b.XYZ() - a.XYZ();
            const double tol = 1e-9 * std::max(1.0, d.Modulus());
            const gp_Pnt low(std::min(a.X(), b.X()), std::min(a.Y(), b.Y()), std::min(a.Z(), b.Z()));
            if (std::abs(d.Z()) <= tol)
                shape = build::rectangle(gp_Pnt(low.X(), low.Y(), a.Z()), 0, std::abs(d.X()), std::abs(d.Y()), false, &error);
            else if (std::abs(d.X()) <= tol)
                shape = build::rectangle(gp_Pnt(a.X(), low.Y(), low.Z()), 1, std::abs(d.Y()), std::abs(d.Z()), false, &error);
            else if (std::abs(d.Y()) <= tol)
                shape = build::rectangle(gp_Pnt(low.X(), a.Y(), low.Z()), 2, std::abs(d.Z()), std::abs(d.X()), false, &error);
            else
                error = "The two corners must share one coordinate (a plane parallel to XY, YZ or ZX).";
        } else {
            const gp_Pnt at = p->shape("at").IsNull() ? gp::Origin() : pointOf(p->shape("at"));
            shape = build::rectangle(at, p->choice("plane"), p->number("width"), p->number("height"),
                                     p->option("centered"), &error);
        }
        if (!shape.IsNull() && !(p->hasOption("filled") && p->option("filled"))) {  // its outline only
            shape = BRepTools::OuterWire(TopoDS::Face(shape));
            kind = PrimKind::Wire;
        }
        break;
    } while (false);
    return true;
}
