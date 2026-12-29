// MainWindow: computing the analysis operations (updateOpNow: their preview, their result).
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

bool MainWindow::computeOpDraft(OpCompute& oc) {  // Draft
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& analysis = oc.analysis;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        const auto shapes = p->shapes("shapes");
        if (shapes.empty()) {
            need = "Click the faces (or objects) to analyze.";
            break;
        }
        gp_Vec d(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
        if (const TopoDS_Shape e = p->shape("direction"); !e.IsNull()) {
            BRepAdaptor_Curve c(TopoDS::Edge(e));
            d = gp_Vec(c.Value(c.FirstParameter()), c.Value(c.LastParameter()));
        }
        if (d.Magnitude() < 1e-12) {
            error = "The pull direction is null.";
            break;
        }
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (const TopoDS_Shape& s : shapes) builder.Add(all, s);
        Bnd_Box box;
        BRepBndLib::Add(all, box);
        const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
        const build::CurvatureMap map = build::draftMap(all, gp_Dir(d), 0.002 * size);
        if (map.triangles.empty()) {
            need = "No face to analyze.";
            break;
        }
        const double minDraft = p->number("minDraft");
        std::vector<QColor> colors;
        int good = 0, under = 0, flat = 0;
        for (double a : map.values) {
            if (a >= minDraft) ++good, colors.push_back(QColor(60, 180, 75));
            else if (a <= -minDraft) ++under, colors.push_back(QColor(220, 50, 40));
            else ++flat, colors.push_back(QColor(240, 200, 30));
        }
        showColorMesh(map.nodes, map.triangles, map.normals, colors);
        // Each face's worst draft (sampled), for OK: the faces of the objects colored (red undercut, yellow too
        // little, green fine), so that they are found again in Taper faces.
        myDraftFaceColors.clear();
        for (const TopoDS_Shape& sh : shapes) {
            int index = 0;
            Part* owner = wholePartOf(sh);
            if (!owner) owner = subShapeOwner(sh, index);
            if (!owner) continue;
            const TopTools_IndexedMapOfShape& faces = subShapeMap(owner, TopAbs_FACE);
            for (TopExp_Explorer ex(sh, TopAbs_FACE); ex.More(); ex.Next()) {
                const TopoDS_Face& face = TopoDS::Face(ex.Current());
                BRepAdaptor_Surface surface(face);
                double u0, u1, v0, v1;
                BRepTools::UVBounds(face, u0, u1, v0, v1);
                BRepTopAdaptor_FClass2d inside(face, 1e-7);
                double worst = 90;
                for (int i = 0; i <= 6; ++i)
                    for (int j = 0; j <= 6; ++j) {
                        const double u = u0 + (u1 - u0) * (0.02 + 0.96 * i / 6), v = v0 + (v1 - v0) * (0.02 + 0.96 * j / 6);
                        if (inside.Perform(gp_Pnt2d(u, v)) == TopAbs_OUT) continue;
                        BRepLProp_SLProps props(surface, u, v, 1, 1e-9);
                        if (!props.IsNormalDefined()) continue;
                        gp_Dir n = props.Normal();
                        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
                        worst = std::min(worst, std::asin(std::clamp(n.Dot(gp_Dir(d)), -1.0, 1.0)) * 180 / M_PI);
                    }
                const int k = faces.FindIndex(face);
                if (k == 0) continue;
                const quint32 rgb = worst >= minDraft ? 0x3cb44b : worst <= -minDraft ? 0xdc3228 : 0xf0c81e;
                myDraftFaceColors[owner][k] = rgb;
            }
        }
        const double total = std::max<size_t>(1, map.values.size());
        analysis = QString("Green: draft of %1\u00b0 or more (%2%); yellow: less (%3%); red: undercut (%4%). Draft from "
                           "%5\u00b0 to %6\u00b0.").arg(NumberEdit::format(minDraft))
                       .arg(int(std::lround(100.0 * good / total))).arg(int(std::lround(100.0 * flat / total)))
                       .arg(int(std::lround(100.0 * under / total)))
                       .arg(QString::number(map.low, 'f', 1), QString::number(map.high, 'f', 1));
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpMassProps(OpCompute& oc) {  // MassProps
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QString& analysis = oc.analysis;
    [[maybe_unused]] auto& analysisLines = oc.analysisLines;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        const auto shapes = p->shapes("shapes");
        if (shapes.empty()) {
            need = "Click the objects.";
            break;
        }
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (const TopoDS_Shape& sh : shapes) builder.Add(all, sh);
        custom = std::make_unique<Part>();  // (kept as an object on OK, like Curvature)
        custom->kind = PrimKind::Analysis;
        custom->color = defaultColor(PrimKind::Analysis);
        custom->analysis = QJsonObject{{"op", "Mass properties"}, {"density", p->number("density")}};
        custom->setShape(all);
        custom->kind = PrimKind::Analysis;
        analysisMarks(*custom, previewColor(), &analysisLines);
        baseName = "Mass";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpInterference(OpCompute& oc) {  // Interference
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& analysis = oc.analysis;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        std::vector<Part*> parts;
        for (const TopoDS_Shape& s : p->shapes("shapes")) {
            int index = 0;
            Part* part = wholePartOf(s);
            if (!part) part = subShapeOwner(s, index);
            if (part && std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
        }
        if (parts.size() < 2) {
            need = "Click two parts or more.";
            break;
        }
        QStringList found;
        Bnd_Box all;
        for (Part* part : parts) BRepBndLib::Add(part->shape, all);
        const double size = all.IsVoid() ? 1 : std::sqrt(all.SquareExtent());
        for (size_t i = 0; i < parts.size(); ++i)
            for (size_t j = i + 1; j < parts.size(); ++j) {
                Bnd_Box a, b;
                BRepBndLib::Add(parts[i]->shape, a);
                BRepBndLib::Add(parts[j]->shape, b);
                if (a.IsOut(b)) continue;
                try {
                    BRepAlgoAPI_Common common(parts[i]->shape, parts[j]->shape);
                    if (!common.IsDone()) continue;
                    GProp_GProps props;
                    BRepGProp::VolumeProperties(common.Shape(), props);
                    if (props.Mass() <= 1e-9 * size * size * size) continue;
                    found << QString("%1 / %2: %3").arg(parts[i]->name, parts[j]->name).arg(props.Mass(), 0, 'g', 6);
                    addOpMark(common.Shape(), Quantity_Color(0.9, 0.1, 0.1, Quantity_TOC_RGB), 2.0, AIS_Shaded);
                } catch (const Standard_Failure&) {
                }
            }
        analysis = found.isEmpty() ? QString("No interference between the %1 parts.").arg(parts.size())
                                   : QString("%1 interference%2 (volume in common): %3.")
                                         .arg(found.size()).arg(found.size() > 1 ? "s" : "").arg(found.join("; "));
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpContinuity(OpCompute& oc) {  // Continuity
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QString& analysis = oc.analysis;
    [[maybe_unused]] auto& analysisLines = oc.analysisLines;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        const auto shapes = p->shapes("shapes");
        if (shapes.empty()) {
            need = "Click the objects (their shared edges) or the edges to check.";
            break;
        }
        // Edges given: each in its object; objects: all their edges shared by two faces. Kept as an object on
        // OK (like Curvature): the objects analyzed, their edges' indices, the settings.
        std::vector<std::pair<Part*, QJsonArray>> owners;
        for (const TopoDS_Shape& sh : shapes) {
            int index = 0;
            Part* whole = wholePartOf(sh);
            Part* owner = whole ? whole : subShapeOwner(sh, index);
            if (!owner) continue;
            auto it = std::find_if(owners.begin(), owners.end(), [&](const auto& o) { return o.first == owner; });
            if (it == owners.end()) it = owners.insert(owners.end(), {owner, QJsonArray()});
            if (!whole) it->second.append(subShapeMap(owner, TopAbs_EDGE).FindIndex(sh));
        }
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        QJsonArray edgeLists, names;
        for (const auto& [owner, list] : owners) {
            builder.Add(all, owner->shape);
            edgeLists.append(list);
            names.append(owner->name);
        }
        custom = std::make_unique<Part>();
        custom->kind = PrimKind::Analysis;
        custom->color = defaultColor(PrimKind::Analysis);
        custom->analysis = QJsonObject{{"op", "Continuity"}, {"edges", edgeLists}, {"names", names},
                                       {"samples", p->number("samples")}, {"gapTolerance", p->number("gapTolerance")},
                                       {"angleTolerance", p->number("angleTolerance")},
                                       {"curvatureTolerance", p->number("curvatureTolerance")},
                                       {"measure", p->choice("measure")}, {"colormap", p->choice("colormap")}};
        custom->setShape(all);
        custom->kind = PrimKind::Analysis;
        QString why;
        analysisMarks(*custom, previewColor(), &analysisLines, &why);
        if (!why.isEmpty()) {
            need = why;
            custom.reset();
            break;
        }
        baseName = "Continuity";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCurvature(OpCompute& oc) {  // Curvature
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QString& analysis = oc.analysis;
    [[maybe_unused]] auto& analysisLines = oc.analysisLines;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        const auto shapes = p->shapes("shapes");
        if (shapes.empty()) {
            need = "Click the edges (combs) or faces (normals, colors) to analyze.";
            break;
        }
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (const TopoDS_Shape& s : shapes) builder.Add(all, s);
        // Kept as an object on OK (like a measure): what it analyzes and its settings; drawn from them.
        custom = std::make_unique<Part>();
        custom->kind = PrimKind::Analysis;
        custom->color = defaultColor(PrimKind::Analysis);
        custom->analysis = QJsonObject{{"op", "Curvature"}, {"tab", tab},
                                       {"teeth", p->number("teeth")}, {"combScale", p->number("combScale")},
                                       {"isoU", p->number("isoU")}, {"isoV", p->number("isoV")},
                                       {"normalCount", p->number("normalCount")}, {"normalLength", p->number("normalLength")},
                                       {"measure", p->choice("measure")}, {"colormap", p->choice("colormap")}};
        custom->setShape(all);
        custom->kind = PrimKind::Analysis;
        QString why;
        analysisMarks(*custom, previewColor(), &analysisLines, &why);
        if (!why.isEmpty()) {
            need = why;
            custom.reset();
            break;
        }
        baseName = "Curvature";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpTangent(OpCompute& oc) {  // Tangent
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        gp_Pnt origin, at;
        gp_Dir tangent;
        const bool atPoint = tab == 1;
        if (p->shape("edge").IsNull()) need = "Click an edge.";
        else if (atPoint && p->shape("point").IsNull()) need = "Click the point.";
        else {
            if (atPoint) at = pointOf(p->shape("point"));
            if (build::edgeTangent(p->shape("edge"), atPoint ? &at : nullptr, p->number("position"), origin, tangent,
                                   &error)) {
                custom = std::make_unique<Part>();  // a unit vector object
                custom->kind = PrimKind::Vector;
                custom->color = defaultColor(PrimKind::Vector);
                custom->base = {origin.X(), origin.Y(), origin.Z()};
                custom->params = {tangent.X(), tangent.Y(), tangent.Z()};
                custom->setShape(custom->buildShape());
                baseName = "Tangent";
            }
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpNormal(OpCompute& oc) {  // Normal
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        gp_Pnt origin, at;
        gp_Dir normal;
        const bool atPoint = tab == 1;
        if (p->shape("face").IsNull()) need = "Click a face.";
        else if (atPoint && p->shape("point").IsNull()) need = "Click the point.";
        else {
            if (atPoint) at = pointOf(p->shape("point"));
            if (build::faceNormal(p->shape("face"), atPoint ? &at : nullptr, origin, normal, &error)) {
                custom = std::make_unique<Part>();  // a unit vector object
                custom->kind = PrimKind::Vector;
                custom->color = defaultColor(PrimKind::Vector);
                custom->base = {origin.X(), origin.Y(), origin.Z()};
                custom->params = {normal.X(), normal.Y(), normal.Z()};
                custom->setShape(custom->buildShape());
                baseName = "Normal";
            }
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpMeasureDistance(OpCompute& oc) {  // MeasureDistance, MeasureAngle, MeasureRadius
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QString& resultCopy = oc.resultCopy;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        using T = Part::MeasureType;
        std::vector<TopoDS_Shape> measured;
        T type = T::Radius;
        if (myOp == Op::MeasureDistance) {
            type = T(p->choice("what"));  // Distance, DX, DY, DZ
            if (p->shape("from").IsNull()) need = "Click the first point.";
            else if (p->shape("to").IsNull()) need = "Click the second point.";
            else measured = {p->shape("from"), p->shape("to")};
        } else if (myOp == Op::MeasureAngle) {
            type = T::Angle;
            if (p->shape("edge1").IsNull()) need = "Click the first edge.";
            else if (p->shape("edge2").IsNull()) need = "Click the second edge.";
            else measured = {p->shape("edge1"), p->shape("edge2")};
        } else if (p->shape("arc").IsNull()) {
            need = "Click an arc or a circle.";
        } else {
            measured = {p->shape("arc")};
        }
        if (measured.empty()) break;
        custom = std::make_unique<Part>();
        custom->kind = PrimKind::Measure;
        Quantity_Color::ColorFromHex("#1a3a8f", custom->color);
        custom->measureType = type;
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (const TopoDS_Shape& m : measured) builder.Add(compound, m);
        custom->setShape(compound);
        double value = 0;
        if (!measureValue(*custom, value)) {
            error = type == T::Angle ? "Two straight, non-parallel edges are needed."
                                     : "An arc or a circle is needed.";
            custom.reset();
            break;
        }
        static const char* names[] = {"Distance", "DX", "DY", "DZ", "Angle", "Radius"};
        baseName = names[int(type)];
        need = QString("%1: %2%3").arg(baseName).arg(value, 0, 'g', 8).arg(type == T::Angle ? "°" : "");
        resultCopy = QString::number(value, 'g', 15);  // (the copy button's: every digit)
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpClosestPoints(OpCompute& oc) {  // ClosestPoints
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& resultCopy = oc.resultCopy;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        gp_Pnt a, b;
        double distance = 0;
        if (p->shape("shape1").IsNull()) need = "Click the first shape.";
        else if (p->shape("shape2").IsNull()) need = "Click the second shape.";
        else if (build::closestPoints(p->shape("shape1"), p->shape("shape2"), a, b, distance, &error)) {
            // Two points (split into two objects on OK).
            shape = oneOrCompound({BRepBuilderAPI_MakeVertex(a).Shape(),
                                   BRepBuilderAPI_MakeVertex(b).Shape()});
            kind = PrimKind::Compound;
            need = QString("Distance: %1").arg(distance);
            resultCopy = QString::number(distance, 'g', 15);
        }
        break;
    } while (false);
    return true;
}
