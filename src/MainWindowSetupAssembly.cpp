// MainWindow: the panels of the assembly operations (startOp: their tabs, fields, options).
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
#include "MainWindowSetup.h"

using namespace setup;

/// a mate between two parts (sub-shapes of each); Fix: one part
void MainWindow::setupOpMate(OpSetup& os) {  // Mate
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // Any sub-shape (a face, an edge, a vertex: the selection modes), or a whole part (Fix).
        p->addField(-1, F{"first", "First", "click a face, an edge or a vertex of a part (it stays)", K::Single, {}, TopAbs_FACE});
        p->addField(-1, F{"second", "Second", "click one of another part (it moves)", K::Single, {}, TopAbs_FACE});
        p->addChoice(-1, "kind", "Mate", {"Coincident", "Parallel", "Perpendicular", "Concentric", "Distance", "Angle", "Fix"});
        if (myMateKind >= 0) {  // (a mate kind's own button)
            QString ignored;
            p->setValues(QJsonObject{{"kind", myMateKind}}, &ignored);
            myMateKind = -1;
        }
        p->addNumber(-1, "value", "Value", 0, -1e12, 1e12, 6, prim::baseSize() / 10);
        p->addOption(-1, "flip", "Flip (aligned / the other side)");
        break;
    } while (false);
}

void MainWindow::setupOpMateCoincident(OpSetup& os) {  // MateCoincident, MateParallel, MatePerpendicular, MateConcentric, MateDistance, MateAngle
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        // (first the shape placed, then what places it; saved as before: "first" = the reference)
        p->addField(-1, F{"second", "Shape", "face, edge or vertex", K::Single, {}, TopAbs_FACE});
        p->addField(-1, F{"first", "Reference", "face, edge or vertex of another part", K::Single, {}, TopAbs_FACE});
        if (op == Op::MateDistance) p->addNumber(-1, "value", "Distance", prim::baseSize() / 10, -1e12, 1e12, 6, prim::baseSize() / 10);
        if (op == Op::MateAngle) p->addNumber(-1, "value", "Angle (\u00b0)", 90, -1e12, 1e12, 6, 5);
        if (op != Op::MatePerpendicular) p->addOption(-1, "flip", op == Op::MateDistance ? "Other side" : "Flip");
        p->setPrimary({"value"});
        break;
    } while (false);
}

void MainWindow::setupOpMateFix(OpSetup& os) {  // MateFix
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("first", "Part"));
        break;
    } while (false);
}

void MainWindow::setupOpJointRigid(OpSetup& os) {  // JointRigid
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, F{"first", "Reference", "optional: the first one", K::Single, {}, TopAbs_SHAPE});
        break;
    } while (false);
}

void MainWindow::setupOpJointRevolute(OpSetup& os) {  // JointRevolute, JointCylindrical
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, F{"first", "Axis", "cylinder, circle or straight edge", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE});
        break;
    } while (false);
}

void MainWindow::setupOpJointSlider(OpSetup& os) {  // JointSlider
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, single("first", "Direction", "straight edge", TopAbs_EDGE));
        break;
    } while (false);
}

void MainWindow::setupOpJointPlanar(OpSetup& os) {  // JointPlanar
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, single("first", "Plane", "planar face", TopAbs_FACE));
        break;
    } while (false);
}

void MainWindow::setupOpJointBall(OpSetup& os) {  // JointBall, JointPin
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, F{"first", "Point", "vertex or sphere", K::Single, {TopAbs_VERTEX, TopAbs_FACE}, TopAbs_VERTEX});
        if (op == Op::JointPin)
            p->addField(-1, F{"pin", "Pin", "straight edge, circle or cylinder", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_EDGE});
        break;
    } while (false);
}

void MainWindow::setupOpJointHelical(OpSetup& os) {  // JointHelical
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, F{"first", "Axis", "cylinder, circle or straight edge", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE});
        p->addNumber(-1, "value", "Pitch", prim::baseSize() / 10, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->setPrimary({"value"});
        break;
    } while (false);
}

void MainWindow::setupOpJointPoint(OpSetup& os) {  // JointPoint, JointLine
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, single("first", "Plane", "planar face", TopAbs_FACE));
        if (op == Op::JointLine) p->addField(-1, single("line", "Line", "straight edge of the part", TopAbs_EDGE));
        break;
    } while (false);
}

void MainWindow::setupOpJointSphereCylinder(OpSetup& os) {  // JointSphereCylinder
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, F{"first", "Axis", "cylinder, circle or straight edge", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE});
        break;
    } while (false);
}

/// two gears: the second turns by -ratio x the first's turn
void MainWindow::setupOpMateGear(OpSetup& os) {  // MateGear
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"first", "Gear", "click its axis: a cylinder, a circle or a straight edge", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE});
        p->addField(-1, F{"second", "Other gear", "click its axis: a cylinder, a circle or a straight edge", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE});
        p->addNumber(-1, "value", "Ratio", 1, -1e12, 1e12, 6, 0.1);
        p->addOption(-1, "flip", "Same way");
        p->setPrimary({"value"});
        break;
    } while (false);
}

/// a gear and a rack: the rack slides by radius x the gear's turn
void MainWindow::setupOpMateRack(OpSetup& os) {  // MateRack
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"first", "Gear", "click its axis: a cylinder, a circle or a straight edge", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE});
        p->addField(-1, single("second", "Rack", "click a straight edge of the rack along its motion", TopAbs_EDGE));
        p->addNumber(-1, "value", "Radius", prim::baseSize() / 2, -1e12, 1e12, 6, prim::baseSize() / 20);
        p->addOption(-1, "flip", "Other way");
        p->setPrimary({"value"});
        break;
    } while (false);
}

/// a part along its only freedom until its shape touches another's
void MainWindow::setupOpTouch(OpSetup& os) {  // Touch
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        myDragNow.clear();
        myDragStart.clear();
        p->addField(-1, F{"shape", "Shape", "face, edge or vertex of the part to move", K::Single, {}, TopAbs_FACE});
        p->addField(-1, F{"target", "Target", "face, edge or vertex of another part", K::Single, {}, TopAbs_FACE});
        break;
    } while (false);
}

/// a piece carried along a path by a wheel (a belt, a chain)
void MainWindow::setupOpMateBelt(OpSetup& os) {  // MateBelt
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, partsField("second", "Shape"));
        p->addField(-1, F{"first", "Wheel", "its axis: cylinder, circle or straight edge", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE});
        p->addField(-1, F{"path", "Path", "wire or edge", K::Single, {TopAbs_WIRE, TopAbs_EDGE}, TopAbs_SHAPE});
        p->addNumber(-1, "value", "Radius", prim::baseSize() / 10, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addOption(-1, "flip", "Other way");
        p->setPrimary({"value"});
        break;
    } while (false);
}

/// parts dragged with the mouse, the assembly following (nothing to fill)
void MainWindow::setupOpAssemblyDrag(OpSetup& os) {  // AssemblyDrag
    do {  // (break: set up)
        myDragStart.clear();
        myDragNow.clear();
        myDragPart = 0;
        break;
    } while (false);
}

/// a motion imposed on a part, a function of the time t (seconds)
void MainWindow::setupOpMotorRotation(OpSetup& os) {  // MotorRotation, MotorTranslation
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        p->addField(-1, F{"first", "Part", "optional with a joint: the part it moves", K::Single, {}, TopAbs_FACE});
        if (op == Op::MotorRotation) {
            p->addField(-1, F{"axis", "Axis", "click a revolute joint (tree), or a straight edge, a circle, a cylinder", K::Single,
                              {TopAbs_EDGE, TopAbs_FACE, TopAbs_COMPOUND}, TopAbs_EDGE});
            p->addText(-1, "law", "Angle(t) (\u00b0)", "36*t");
        } else {
            p->addField(-1, F{"axis", "Direction", "click a slider joint (tree), or a straight edge", K::Single,
                              {TopAbs_EDGE, TopAbs_COMPOUND}, TopAbs_EDGE});
            p->addText(-1, "law", "Distance(t)", QString::number(prim::baseSize() / 10) + "*t");
        }
        p->addOption(-1, "active", "Active", true);
        break;
    } while (false);
}

/// the motors along time: Time, Speed, Reset / Backward / Pause / Play
void MainWindow::setupOpAssemblyPlay(OpSetup& os) {  // AssemblyPlay
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        myDragNow.clear();
        myDragStart.clear();
        myPlayDirection = 0;
        p->addNumber(-1, "time", "Time (s)", 0, -1e12, 1e12, 6, 0.1);
        p->addNumber(-1, "speed", "Speed", 1, -1e12, 1e12, 6, 0.1);
        p->setPrimary({"time"});
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        auto button = [&](pixelicons::Icon icon, const QString& tip, int direction, bool reset) {
            auto* b = new QToolButton;
            b->setIcon(icons::pixel(int(icon)));
            b->setToolTip(tip);
            b->setIconSize(QSize(22, 22));
            connect(b, &QToolButton::clicked, this, [this, direction, reset] {
                if (!myOpPanel) return;
                if (reset) {
                    myPlayDirection = 0;
                    QString ignored;
                    myOpPanel->setValues(QJsonObject{{"time", 0}}, &ignored);
                    updateOp();
                    return;
                }
                myPlayDirection = direction;
                myPlayClock.restart();
                if (!myPlayTimer) {
                    myPlayTimer = new QTimer(this);
                    myPlayTimer->setInterval(30);
                    connect(myPlayTimer, &QTimer::timeout, this, [this] {
                        if (myOp != Op::AssemblyPlay || !myOpPanel || myPlayDirection == 0) {
                            myPlayTimer->stop();
                            return;
                        }
                        const double dt = myPlayClock.restart() / 1000.0;
                        const double t = myOpPanel->number("time") + myPlayDirection * myOpPanel->number("speed") * dt;
                        QString ignored;
                        myOpPanel->setValues(QJsonObject{{"time", QString::number(t, 'f', 3)}}, &ignored);
                        updateOpNow();
                    });
                }
                if (direction != 0) myPlayTimer->start();
                else myPlayTimer->stop();
            });
            h->addWidget(b);
        };
        button(pixelicons::Icon::TimeReset, "Reset (time 0)", 0, true);
        button(pixelicons::Icon::TimeBackward, "Backward", -1, false);
        button(pixelicons::Icon::TimePause, "Pause", 0, false);
        button(pixelicons::Icon::TimePlay, "Play", 1, false);
        h->addStretch();
        p->addWidget(-1, row);
        break;
    } while (false);
}
