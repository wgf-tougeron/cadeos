// MainWindow: the panels of the analysis operations (startOp: their tabs, fields, options).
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

/// an analysis, drawn while the panel is open: combs, normals, a color map
void MainWindow::setupOpCurvature(OpSetup& os) {  // Curvature
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the edges / faces (or objects)", K::Set, {}, userMode, true, false});
        const int combs = p->addTab("Combs");
        p->addInteger(combs, "teeth", "Nb. teeth", 40);
        p->addNumber(combs, "combScale", "Size", 1, 0, 1e9, 3, 0.1);
        p->addInteger(combs, "isoU", "Nb. U", 0);  // faces: combs on that many isolines too
        p->addInteger(combs, "isoV", "Nb. V", 0);
        const int normals = p->addTab("Normals");
        p->addInteger(normals, "normalCount", "Per face", 8);
        p->addNumber(normals, "normalLength", "Size", 0.05, 0, 1e9, 3, 0.01);
        const int colors = p->addTab("Color map");
        p->addChoice(colors, "measure", "Curvature", {"Mean", "Gaussian", "Largest", "Smallest radius"});
        p->addChoice(colors, "colormap", "Colors", {"Cool to warm", "Rainbow", "Viridis"});
        break;
    } while (false);
}

/// the faces colored by their draft angle for a pull direction (molds)
void MainWindow::setupOpDraft(OpSetup& os) {  // Draft
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the faces (or objects)", K::Set, {}, userMode, true, false});
        F direction = single("direction", "Pull direction", "optional: an edge (default: the values)", TopAbs_EDGE);
        direction.secondary = true;
        p->addField(-1, direction);
        p->addNumber(-1, "dirX", "DX", 0, -1e12, 1e12, 6, 1);
        p->addNumber(-1, "dirY", "DY", 0, -1e12, 1e12, 6, 1);
        p->addNumber(-1, "dirZ", "DZ", 1, -1e12, 1e12, 6, 1);
        p->addNumber(-1, "minDraft", "Draft at least (\u00b0)", 1, 0, 90, 3, 0.5);
        break;
    } while (false);
}

/// mass, center of mass, principal moments of inertia (the axes drawn while open)
void MainWindow::setupOpMassProps(OpSetup& os) {  // MassProps
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the objects (together: one body)", K::Set, {}, userMode, true, false});
        p->addNumber(-1, "density", "Density", 1, -1e12, 1e12, 6, 0.1);
        break;
    } while (false);
}

/// the parts that overlap, two by two: their common volumes, drawn while open
void MainWindow::setupOpInterference(OpSetup& os) {  // Interference
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the parts (a folder: its parts)", K::Set, {}, userMode, true, false});
        break;
    } while (false);
}

/// across the edges shared by two faces: G0, G1, G2 measured, drawn while open
void MainWindow::setupOpContinuity(OpSetup& os) {  // Continuity
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the objects (all their shared edges) or edges", K::Set, {}, userMode, true, false});
        p->addInteger(-1, "samples", "Samples per edge", 20);
        p->addNumber(-1, "gapTolerance", "G0: gap at most", prim::baseSize() * 1e-5, 0, 1e9, 8, prim::baseSize() * 1e-5);
        p->addNumber(-1, "angleTolerance", "G1: angle at most (\u00b0)", 0.5, 0, 180, 3, 0.1);
        p->addNumber(-1, "curvatureTolerance", "G2: curvature jump at most (%)", 10, 0, 1e9, 2, 1);
        p->addChoice(-1, "measure", "Colors by", {"Angle", "Curvature jump", "Gap"});
        p->addChoice(-1, "colormap", "Colors", {"Cool to warm", "Rainbow", "Viridis"});
        break;
    } while (false);
}

/// (issue 205) a unit vector along an edge: at a position along it, or at a point
void MainWindow::setupOpTangent(OpSetup& os) {  // Tangent
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("edge", "Edge", "click an edge", TopAbs_EDGE));
        const int along = p->addTab("At a position");
        p->addNumber(along, "position", "Position (0 start, 1 end)", 0.5, -1e9, 1e9, 4, 0.1);
        const int at = p->addTab("At a point");
        p->addField(at, single("point", "Point", "click a point", TopAbs_VERTEX));
        break;
    } while (false);
}

void MainWindow::setupOpNormal(OpSetup& os) {  // Normal
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click a face", TopAbs_FACE));
        p->addTab("At the center");
        const int at = p->addTab("At a point");
        p->addField(at, single("point", "Point", "click a point",
                               TopAbs_VERTEX));
        break;
    } while (false);
}

void MainWindow::setupOpMeasureDistance(OpSetup& os) {  // MeasureDistance
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("from", "From", "click a point", TopAbs_VERTEX));
        p->addField(-1, single("to", "To", "click a point", TopAbs_VERTEX));
        p->addChoice(-1, "what", "Measure", {"Distance", "DX", "DY", "DZ"});
        break;
    } while (false);
}

void MainWindow::setupOpMeasureAngle(OpSetup& os) {  // MeasureAngle
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("edge1", "Edge 1", "click a straight edge", TopAbs_EDGE));
        p->addField(-1, single("edge2", "Edge 2", "click another straight edge", TopAbs_EDGE));
        break;
    } while (false);
}

void MainWindow::setupOpMeasureRadius(OpSetup& os) {  // MeasureRadius
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("arc", "Arc", "click an arc or a circle", TopAbs_EDGE));
        break;
    } while (false);
}

void MainWindow::setupOpClosestPoints(OpSetup& os) {  // ClosestPoints
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shape1", "Shape 1", "click a shape", K::Single, {}, userMode});
        p->addField(-1, {"shape2", "Shape 2", "click another shape", K::Single, {}, userMode});
        break;
    } while (false);
}
