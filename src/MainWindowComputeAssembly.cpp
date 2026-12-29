// MainWindow: computing the assembly operations (updateOpNow: their preview, their result).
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

bool MainWindow::computeOpMate(OpCompute& oc) {  // Mate, MateCoincident, MateParallel, MatePerpendicular, MateConcentric, MateDistance, MateAngle, MateFix, MateGear, MateRack, JointRigid, JointRevolute, JointSlider, JointCylindrical, JointPlanar, JointBall, JointHelical, JointPoint, JointSphereCylinder, JointLine, JointPin
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QString& analysisNote = oc.analysisNote;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        if ((myOp == Op::MateGear || myOp == Op::MateRack) && !p->shape("first").IsNull() &&
            assembly::geomOf(p->shape("first")).type != assembly::Geom::Type::Axis) {
            error = "The gear: its axis (a cylinder, a circle or a straight edge).";
            break;
        }
        if ((myOp == Op::MateGear || myOp == Op::MateRack) && !p->shape("second").IsNull() &&
            assembly::geomOf(p->shape("second")).type != assembly::Geom::Type::Axis) {
            error = myOp == Op::MateGear ? "The other gear: its axis (a cylinder, a circle or a straight edge)."
                                         : "The rack: a straight edge along its motion.";
            break;
        }
        TopoDS_Shape first = p->shape("first"), second = p->shape("second");
        std::vector<TopoDS_Shape> parts = p->shapes("second");  // (none: Fix)
        // Rigid without a reference: the parts held together (to the first one).
        if (myOp == Op::JointRigid && first.IsNull() && parts.size() >= 2) {
            first = parts.front();
            parts.erase(parts.begin());
            second = parts.front();
        }
        const int mk = myOp == Op::Mate ? p->choice("kind") : mateKindOf(myOp);
        baseName = assembly::kindName(assembly::Kind(mk));  // (Fix_1, Concentric_1, Gear_1...)
        const bool fix = mk == 6;
        const bool joint = myOp == Op::JointRigid || myOp == Op::JointRevolute || myOp == Op::JointSlider ||
                           myOp == Op::JointCylindrical || myOp == Op::JointPlanar || myOp == Op::JointBall ||
                           myOp == Op::JointHelical || myOp == Op::JointPoint || myOp == Op::JointSphereCylinder ||
                           myOp == Op::JointLine || myOp == Op::JointPin;
        // What is missing, in the panel's order (the shape placed first).
        const QString needReference = myOp == Op::JointRigid ? "Click the other part."
                                      : myOp == Op::JointRevolute || myOp == Op::JointCylindrical || myOp == Op::JointHelical ||
                                                myOp == Op::JointSphereCylinder ? "Click the axis."
                                      : myOp == Op::JointSlider ? "Click the direction."
                                      : myOp == Op::JointPlanar || myOp == Op::JointPoint || myOp == Op::JointLine ? "Click the plane."
                                      : myOp == Op::JointBall || myOp == Op::JointPin ? "Click the point."
                                      : myOp == Op::MateGear ? "Click the gear's axis."
                                      : myOp == Op::MateRack ? "Click the gear's axis." : "Click the reference.";
        if (!fix && second.IsNull() && !(myOp == Op::MateGear || myOp == Op::MateRack)) {
            need = joint ? "Click the part." : "Click the shape to place.";
            break;
        }
        if (first.IsNull()) {
            need = fix ? "Click the part to fix." : needReference;
            break;
        }
        int i1 = 0, i2 = 0;
        Part* a = wholePartOf(first);
        if (!a) a = subShapeOwner(first, i1);
        a = mateBody(a);  // (a whole Part: its base piece)
        if (!a) {
            error = "The first one is not of a part.";
            break;
        }
        QJsonObject mate{{"kind", assembly::kindId(assembly::Kind(mk))}, {"a", shapeRef(a, first)},
                         {"value", p->number("value")}, {"flip", p->option("flip")}};
        if (!fix) {
            if (second.IsNull()) {
                need = myOp == Op::MateRack ? "Click the rack's edge." : "Click the other gear's axis.";
                break;
            }
            // A joint takes several parts (each one held so); a mate one.
            const std::vector<TopoDS_Shape> seconds = joint ? parts : std::vector<TopoDS_Shape>{second};
            QJsonArray more;
            for (size_t k = 0; k < seconds.size(); ++k) {
            Part* b = wholePartOf(seconds[k]);
            if (!b) b = subShapeOwner(seconds[k], i2);
            b = mateBody(b);  // (a whole Part: its base piece)
            if (!b || b == a) {
                error = "The second one must be of another part.";
                break;
            }
            QJsonObject piece{{"b", shapeRef(b, seconds[k])}};
            // A joint: the part's position relative to the other one from now on, but for the joint's motion.
            if (joint) {
                using GT = assembly::Geom::Type;
                const GT wanted = myOp == Op::JointRigid ? GT::None
                                  : myOp == Op::JointPlanar || myOp == Op::JointPoint || myOp == Op::JointLine ? GT::Plane
                                  : myOp == Op::JointBall || myOp == Op::JointPin ? GT::Point : GT::Axis;
                if (wanted != GT::None && assembly::geomOf(first).type != wanted) {
                    error = wanted == GT::Plane ? "The plane: a planar face."
                            : wanted == GT::Point ? "The point: a vertex or a sphere."
                            : myOp == Op::JointSlider ? "The direction: a straight edge."
                                                      : "The axis: a cylinder, a circle or a straight edge.";
                    break;
                }
                piece["rel"] = jointReference(a, b);
                // What of the part it holds (in the first part's coordinates, as the solver reads them).
                const gp_Trsf toA = a->placement.Inverted();
                const assembly::Geom ref = assembly::geomOf(first);
                auto point = [&](const gp_Pnt& q) { return QJsonArray{q.Transformed(toA).X(), q.Transformed(toA).Y(), q.Transformed(toA).Z()}; };
                auto direction = [&](const gp_Dir& d) {
                    const gp_Dir t = d.Transformed(toA);
                    return QJsonArray{t.X(), t.Y(), t.Z()};
                };
                if (myOp == Op::JointPoint) {  // its point nearest to the plane
                    BRepExtrema_DistShapeShape d(b->shape, first);
                    if (!d.IsDone() || d.NbSolution() == 0) {
                        error = "The part's point nearest to the plane cannot be found.";
                        break;
                    }
                    piece["c"] = point(d.PointOnShape1(1));
                }
                if (myOp == Op::JointSphereCylinder) {  // its center brought onto the axis
                    Bnd_Box bb;
                    BRepBndLib::Add(b->shape, bb);
                    double x0, y0, z0, x1, y1, z1;
                    bb.Get(x0, y0, z0, x1, y1, z1);
                    const gp_Pnt center((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
                    const gp_Vec along(ref.d);
                    piece["c"] = point(ref.p.Translated(along * gp_Vec(ref.p, center).Dot(along)));
                }
                if (myOp == Op::JointLine) {  // its line: a straight edge of the part
                    const TopoDS_Shape line = p->shape("line");
                    int il = 0;
                    if (line.IsNull()) {
                        need = "Click the part's line.";
                        break;
                    }
                    if (subShapeOwner(line, il) != b) {
                        error = "The line: a straight edge of the part (one part only).";
                        break;
                    }
                    const assembly::Geom g = assembly::geomOf(line);
                    if (g.type != GT::Axis) {
                        error = "The line: a straight edge.";
                        break;
                    }
                    piece["c"] = point(g.p);
                    piece["v"] = direction(g.d);
                }
                if (myOp == Op::JointPin) {  // the pin: the turning about it held
                    const TopoDS_Shape pin = p->shape("pin");
                    if (pin.IsNull()) {
                        need = "Click the pin.";
                        break;
                    }
                    const assembly::Geom g = assembly::geomOf(pin);
                    if (g.type != GT::Axis) {
                        error = "The pin: a straight edge, a circle or a cylinder.";
                        break;
                    }
                    piece["v"] = direction(g.d);
                }
            }
            if (k == 0)
                for (auto it = piece.begin(); it != piece.end(); ++it) mate[it.key()] = it.value();
            else
                more.append(piece);
            }
            if (!error.isEmpty() || !need.isEmpty()) break;
            if (!more.isEmpty()) mate["more"] = more;
        } else {  // Fix: several parts
            const auto firsts = p->shapes("first");
            QJsonArray more;
            for (size_t k = 1; k < firsts.size(); ++k) {
                int ik = 0;
                Part* f = wholePartOf(firsts[k]);
                if (!f) f = subShapeOwner(firsts[k], ik);
                f = mateBody(f);  // (a whole Part: its base piece)
                if (f) more.append(QJsonObject{{"a", shapeRef(f, firsts[k])}});
            }
            if (!more.isEmpty()) mate["more"] = more;
        }
        // Tried with the other mates (nothing moved yet): does it hold, what freedom is left.
        QString report;
        const bool holds = solveMates(&report, &mate, false);
        custom = std::make_unique<Part>();
        custom->kind = PrimKind::Mate;
        custom->mate = mate;
        TopoDS_Compound none;
        BRep_Builder().MakeCompound(none);
        custom->setShape(none);
        custom->kind = PrimKind::Mate;
        extra << assembly::kindName(assembly::Kind(mk));
        if (!holds) myOpWarning = report;
        else analysisNote = report;
        break;
    } while (false);
    return true;
}

/// nothing computed here: the parts move with the mouse
bool MainWindow::computeOpAssemblyDrag(OpCompute& oc) {  // AssemblyDrag
    [[maybe_unused]] QString& analysisNote = oc.analysisNote;
    do {  // (break: computed)
        analysisNote = myDragReport.isEmpty() ? QString("Drag a part with the left button (Esc: everything back).") : myDragReport;
        break;
    } while (false);
    return true;
}

/// the piece's place on the path now; the way the wheel carries it
bool MainWindow::computeOpMateBelt(OpCompute& oc) {  // MateBelt
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QString& analysisNote = oc.analysisNote;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        baseName = "Belt";
        const TopoDS_Shape piece = p->shape("second"), wheel = p->shape("first"), along = p->shape("path");
        if (piece.IsNull()) { need = "Click the piece."; break; }
        if (wheel.IsNull()) { need = "Click the wheel's axis."; break; }
        if (along.IsNull()) { need = "Click the path."; break; }
        int i2 = 0, i3 = 0;
        Part* a = wholePartOf(wheel);
        if (!a) a = subShapeOwner(wheel, i2);
        Part* pathPart = wholePartOf(along);
        if (!pathPart) pathPart = subShapeOwner(along, i3);
        if (!a || !pathPart) {
            error = "The wheel and the path: of objects.";
            break;
        }
        const assembly::Geom axis = assembly::geomOf(wheel);
        if (axis.type != assembly::Geom::Type::Axis) {
            error = "The wheel: its axis (a cylinder, a circle or a straight edge).";
            break;
        }
        QJsonObject mate{{"kind", assembly::kindId(assembly::Kind::Belt)}, {"a", shapeRef(a, wheel)},
                         {"path", shapeRef(pathPart, along)}, {"value", p->number("value")}};
        QString why;
        const auto path = beltPath(mate["path"].toObject(), &why);
        if (!path) {
            error = why;
            break;
        }
        // Each piece's point (its box's center, in its own coordinates) and its place relative to the path's frame.
        QJsonArray more;
        for (const TopoDS_Shape& s : p->shapes("second")) {
            int i1 = 0;
            Part* b = wholePartOf(s);
            if (!b) b = subShapeOwner(s, i1);
            if (!b || b == a) {
                error = "The pieces: of objects, not the wheel.";
                break;
            }
            Bnd_Box bb;
            BRepBndLib::Add(b->shape, bb);
            double x0, y0, z0, x1, y1, z1;
            bb.Get(x0, y0, z0, x1, y1, z1);
            const gp_Pnt center((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
            const gp_Pnt own = center.Transformed(b->placement.Inverted());
            const QJsonObject one{{"b", shapeRef(b, b->shape)}, {"c", QJsonArray{own.X(), own.Y(), own.Z()}},
                                  {"rel", placementJson(path->frame(path->project(center)).Inverted() * b->placement)}};
            if (!mate.contains("b"))
                for (auto it = one.begin(); it != one.end(); ++it) mate[it.key()] = it.value();
            else
                more.append(one);
        }
        if (!error.isEmpty()) break;
        if (!more.isEmpty()) mate["more"] = more;
        // The way: the path where it wraps the wheel (nearest to its radius) goes as the wheel's rim turning about
        // its axis; Other way: the other one.
        double best = 1e300;
        int way = 1;
        const gp_Lin line(axis.p, axis.d);
        for (size_t k = 0; k < path->points.size(); ++k) {
            const double d = std::abs(line.Distance(path->points[k]) - p->number("value"));
            if (d >= best) continue;
            best = d;
            const gp_Pnt foot = axis.p.Translated(gp_Vec(axis.d) * gp_Vec(axis.p, path->points[k]).Dot(gp_Vec(axis.d)));
            const gp_Vec rim = gp_Vec(axis.d).Crossed(gp_Vec(foot, path->points[k]));
            way = rim.Dot(gp_Vec(path->tangents[k])) >= 0 ? 1 : -1;
        }
        mate["flip"] = (way < 0) != p->option("flip");
        QString report;
        const bool holds = solveMates(&report, &mate, false);
        custom = std::make_unique<Part>();
        custom->kind = PrimKind::Mate;
        custom->mate = mate;
        TopoDS_Compound none;
        BRep_Builder().MakeCompound(none);
        custom->setShape(none);
        custom->kind = PrimKind::Mate;
        if (!holds) myOpWarning = report;
        else analysisNote = report;
        break;
    } while (false);
    return true;
}

/// where the part touches (shown there; OK: it stays)
bool MainWindow::computeOpTouch(OpCompute& oc) {  // Touch
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& analysisNote = oc.analysisNote;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        QString why;
        const bool ok = updateTouch(p->shape("shape"), p->shape("target"), why);
        if (!ok && why.startsWith("Click")) need = why;
        else if (!ok) error = why;
        else analysisNote = why;
        break;
    } while (false);
    return true;
}

/// the assembly at that time
bool MainWindow::computeOpAssemblyPlay(OpCompute& oc) {  // AssemblyPlay
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& analysisNote = oc.analysisNote;
    do {  // (break: computed)
        QString report;
        solveMatesAt(p->number("time"), &report);
        analysisNote = report;
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpMotorRotation(OpCompute& oc) {  // MotorRotation, MotorTranslation
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QString& analysisNote = oc.analysisNote;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        baseName = myOp == Op::MotorRotation ? "RotationMotor" : "TranslationMotor";
        const TopoDS_Shape first = p->shape("first"), axis = p->shape("axis");
        if (axis.IsNull()) {
            need = myOp == Op::MotorRotation ? "Click a revolute joint, or the axis." : "Click a slider joint, or the direction.";
            break;
        }
        // A joint: it drives its part (Shape) about (along) its axis (direction); if that part is fixed (Fix part, a
        // padlock) and the other one is not, the other one (a joint has no "way": the clicking order does not count).
        if (const Part* joint = wholePartOf(axis); joint && joint->kind == PrimKind::Mate) {
            const QString jk = joint->mate["kind"].toString();
            const bool fits = myOp == Op::MotorRotation ? (jk == "revolute" || jk == "cylindrical" || jk == "helical")
                                                        : (jk == "slider" || jk == "cylindrical" || jk == "helical");
            if (!fits) {
                error = myOp == Op::MotorRotation ? "A rotation motor drives a revolute (or cylindrical) joint."
                                                  : "A translation motor drives a slider (or cylindrical) joint.";
                break;
            }
            Part* shapePart = nullptr;
            Part* referencePart = nullptr;
            mateSubShape(joint->mate["b"].toObject(), &shapePart);
            mateSubShape(joint->mate["a"].toObject(), &referencePart);
            const bool other = isGrounded(shapePart) && referencePart && !isGrounded(referencePart);
            QJsonObject mate{{"kind", myOp == Op::MotorRotation ? "motorRotation" : "motorTranslation"},
                             {"a", other ? joint->mate["a"] : joint->mate["b"]}, {"b", joint->mate["a"]}, {"joint", joint->uid},
                             {"law", p->text("law")}, {"active", p->option("active")}};
            custom = std::make_unique<Part>();
            custom->kind = PrimKind::Mate;
            custom->mate = mate;
            TopoDS_Compound none;
            BRep_Builder().MakeCompound(none);
            custom->setShape(none);
            custom->kind = PrimKind::Mate;
            extra << joint->name;
            analysisNote = p->option("active") ? "Active: it drives " + joint->name + " (Play assembly)." : "Not active.";
            break;
        }
        if (first.IsNull()) {
            need = "Click the part the motor moves (or give a joint as the axis).";
            break;
        }
        int i1 = 0, i2 = 0;
        Part* a = wholePartOf(first);
        if (!a) a = subShapeOwner(first, i1);
        Part* b = wholePartOf(axis);
        if (!b) b = subShapeOwner(axis, i2);
        if (!a || !b) {
            error = "The part and the axis must be of objects.";
            break;
        }
        if (assembly::geomOf(axis).type != assembly::Geom::Type::Axis) {
            error = myOp == Op::MotorRotation ? "The axis must be a straight edge, a circle or a cylinder."
                                              : "The direction must be a straight edge.";
            break;
        }
        double v = 0;
        QString why;
        if (!expr::evaluate(p->text("law"), [this](const QString& n, double& x) {
                if (n == "t") { x = 1; return true; }
                return parameterValue(n, x);
            }, v, &why)) {
            error = "The function of t: " + why;
            break;
        }
        QJsonObject mate{{"kind", myOp == Op::MotorRotation ? "motorRotation" : "motorTranslation"},
                         {"a", shapeRef(a, first)}, {"b", shapeRef(b, axis)}, {"law", p->text("law")},
                         {"active", p->option("active")}};
        custom = std::make_unique<Part>();
        custom->kind = PrimKind::Mate;
        custom->mate = mate;
        TopoDS_Compound none;
        BRep_Builder().MakeCompound(none);
        custom->setShape(none);
        custom->kind = PrimKind::Mate;
        extra << (myOp == Op::MotorRotation ? "Rotation motor" : "Translation motor");
        analysisNote = p->option("active") ? "Active: Assembly > Play assembly moves its part." : "Not active.";
        break;
    } while (false);
    return true;
}
