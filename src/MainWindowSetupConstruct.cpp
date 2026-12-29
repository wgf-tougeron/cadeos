// MainWindow: the panels of the construct operations (startOp: their tabs, fields, options).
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

void MainWindow::setupOpPoint(OpSetup& os) {  // Point
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        const int coords = p->addTab("Coordinates");
        p->addNumber(coords, "x", "X", 0, -1e6, 1e6, 3, 1);
        p->addNumber(coords, "y", "Y", 0, -1e6, 1e6, 3, 1);
        p->addNumber(coords, "z", "Z", 0, -1e6, 1e6, 3, 1);
        // Live (G only, issue 224: never by itself): the point under the cursor fills X, Y, Z until a click
        // fixes it (or a value is typed).
        myPointLive = false;
        for (const char* name : {"x", "y", "z"})
            if (auto* edit = p->findChild<NumberEdit*>(name))
                connect(edit, &NumberEdit::edited, this, [this] {
                    if (!myPointLive || myProbeFilling) return;  // typed by the user: no longer live
                    myPointLive = false;
                    mySnapRefs = QJsonArray();
                    for (Viewer* v : myViews) v->setPointProbe(false);
                });
        const int onEdge = p->addTab("On edge");
        p->addField(onEdge, {"edges", "Edges", "click connected edges (in order)", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                             TopAbs_EDGE});
        p->addNumber(onEdge, "position", "Position (0..1)", 0.5, 0, 1, 4, 0.05);
        const int onFace = p->addTab("On face");
        p->addField(onFace, single("face", "Face", "click a face", TopAbs_FACE));
        p->addNumber(onFace, "u", "U (0..1)", 0.5, 0, 1, 4, 0.05);
        p->addNumber(onFace, "v", "V (0..1)", 0.5, 0, 1, 4, 0.05);
        myProbeFound = false;
        myProbePoint = gp::Origin();
        // A point selected before: its coordinates in X, Y, Z, not live (issue 120).
        {
            std::optional<gp_Pnt> start;
            for (const SubShape& sub : selectedSubShapes())
                if (!start && sub.shape.ShapeType() == TopAbs_VERTEX) start = BRep_Tool::Pnt(TopoDS::Vertex(sub.shape));
            for (Part* q : selectedObjects())
                if (!start && !q->shape.IsNull() && q->shape.ShapeType() == TopAbs_VERTEX)
                    start = BRep_Tool::Pnt(TopoDS::Vertex(q->shape));
            if (start) {
                QString ignored;
                p->setValues(QJsonObject{{"x", start->X()}, {"y", start->Y()}, {"z", start->Z()}}, &ignored);
                myPointLive = false;
            }
        }
        break;
    } while (false);
}

void MainWindow::setupOpEdge(OpSetup& os) {  // Edge
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(p->addTab("Points"), pointsList);
        const int fromFace = p->addTab("From face");
        p->addField(fromFace, {"faces", "Faces", "click faces", K::Set, {TopAbs_FACE}, TopAbs_FACE});
        p->addField(fromFace, single("through", "Through point", "optional", TopAbs_VERTEX));
        p->addChoice(fromFace, "iso", "Iso-line", {"U constant", "V constant"});
        p->addNumber(fromFace, "position", "Position (0..1)", 0.5, 0, 1, 4, 0.05);
        p->addOption(fromFace, "trim", "Trim to the face", true);
        // Offset on a face: a curve at a constant distance from an edge, measured on the surface.
        const int offset = p->addTab("Offset on face");
        p->addField(offset, single("offsetEdge", "Edge", "click the edge to offset", TopAbs_EDGE));
        p->addField(offset, single("offsetFace", "Face", "click the face it lies on", TopAbs_FACE));
        p->addNumber(offset, "offsetDistance", "Distance (on the surface)", prim::baseSize() / 10, -1e12, 1e12, 6,
                     prim::baseSize() / 50);
        p->addOption(offset, "offsetFlip", "The other side");
        // Silhouette: the parting lines of faces for a direction (where the surface is parallel to it).
        const int outline = p->addTab("Silhouette");
        p->addField(outline, {"silhouetteShapes", "Shapes", "click the faces (or objects)", K::Set, {}, userMode, true, false});
        p->addNumber(outline, "silX", "DX", 0, -1e12, 1e12, 6, 1);
        p->addNumber(outline, "silY", "DY", 0, -1e12, 1e12, 6, 1);
        p->addNumber(outline, "silZ", "DZ", 1, -1e12, 1e12, 6, 1);
        p->addInteger(outline, "silGrid", "Grid (per face, each way)", 60);
        break;
    } while (false);
}

void MainWindow::setupOpWire(OpSetup& os) {  // Wire
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        const int edges = p->addTab("Edges");
        p->addField(edges, edgesList);
        p->addNumber(edges, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
        p->addNote(-1, "pieces");
        const int points = p->addTab("Points");
        p->addField(points, pointsList);
        p->addOption(points, "closed", "Closed (back to the first point)");
        break;
    } while (false);
}

/// a 3D path: nodes (points), their handles dragged in the view, symmetric or not, tangencies
void MainWindow::setupOpPath(OpSetup& os) {  // Path
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"points", "Nodes", "click the nodes (points, in order; G: made on the fly)", K::List, {TopAbs_VERTEX}, TopAbs_VERTEX});
        for (F f : {F{"tangents", "Tangent to", "", K::List, {TopAbs_EDGE, TopAbs_FACE}, TopAbs_EDGE},
                    single("edgePick", "Edge", "", TopAbs_EDGE), single("facePick", "Face", "", TopAbs_FACE)}) {
            f.secondary = true;
            f.hidden = true;  // (the table's: journal, Update)
            p->addField(-1, f);
        }
        p->addOption(-1, "closed", "Closed (back to the first node)");
        myPathNodes.clear();
        myPathPickRow = -1;
        myPathTableKey.clear();
        myPathDragRow = -1;
        myPathEdgeButton = myPathFaceButton = myPathNormalButton = myPathFreeButton = nullptr;
        myPathTable = new QTableWidget(0, 3);
        myPathTable->setObjectName("pathNodes");
        myPathTable->setHorizontalHeaderLabels({"Node", "Symmetric", "Tangent to"});
        myPathTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        myPathTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        myPathTable->verticalHeader()->hide();
        myPathTable->setSelectionMode(QAbstractItemView::NoSelection);
        myPathTable->setMinimumHeight(myPathTable->verticalHeader()->defaultSectionSize() * 6);
        p->addRow(-1, QString(), myPathTable, "pathTable");
        break;
    } while (false);
}

/// a text's letters (faces or outlines) on a plane
void MainWindow::setupOpText(OpSetup& os) {  // Text
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addText(-1, "text", "Text", "Cadeos");
        p->addChoice(-1, "font", "Font", {"Liberation Sans", "Liberation Sans Bold", "Liberation Serif", "Liberation Serif Bold",
                                          "Liberation Mono", "Liberation Mono Bold", "DejaVu Sans", "DejaVu Sans Bold"});
        p->addNumber(-1, "size", "Size", prim::baseSize() / 4, -1e12, 1e12, 6, prim::baseSize() / 20);
        p->addField(-1, single("at", "Position", "origin", TopAbs_VERTEX));
        p->addField(-1, single("plane", "Plane", "XY", TopAbs_FACE));
        p->addOption(-1, "filled", "Filled", true);
        p->setPrimary({"text"});
        break;
    } while (false);
}

void MainWindow::setupOpSketch(OpSetup& os) {  // Sketch
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("plane", "Plane", "click a planar face", TopAbs_FACE));
        // Optional: the origin (by default the face's center, at the middle of its parameters), the directions.
        for (F f : {single("origin", "Origin", "optional: the face's center", TopAbs_VERTEX),
                    single("xdir", "X direction", "optional", TopAbs_EDGE),
                    single("ydir", "Y direction", "optional", TopAbs_EDGE)}) {
            f.secondary = true;
            p->addField(-1, f);
        }
        break;
    } while (false);
}

/// (issue 173) a plane cutting the views where it is shown
void MainWindow::setupOpCutPlane(OpSetup& os) {  // CutPlane
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("plane", "Plane", "click a planar face", TopAbs_FACE));
        {
            F point = single("point", "Point", "optional: the face's center", TopAbs_VERTEX);
            point.secondary = true;
            p->addField(-1, point);
        }
        p->addNumber(-1, "shift", "Shift", 0, -1e12, 1e12, 6, prim::baseSize() / 20);
        p->addNumber(-1, "angleU", "Rotation U (°)", 0, -1e6, 1e6, 4, 5);
        p->addNumber(-1, "angleV", "Rotation V (°)", 0, -1e6, 1e6, 4, 5);
        p->addOption(-1, "reversed", "Reversed", false);
        p->addOption(-1, "fill", "Fill", true);
        // The caps: hatched (lines in model units: they follow the zoom), or plain.
        p->addChoice(-1, "hatch", "Hatching", {"Lines", "Crossed", "Plain"});
        p->addNumber(-1, "spacing", "Hatch spacing", prim::baseSize() / 20, 1e-12, 1e12, 6, prim::baseSize() / 100);
        p->addNumber(-1, "hatchAngle", "Hatch angle (\u00b0)", 45, -1e6, 1e6, 4, 15);
        {  // the hatching last used (a new cutting plane starts with it; Edit gives the plane's own)
            auto settings = openSettings();
            QString ignored;
            if (settings->contains("cutPlane/hatch"))
                p->setValues(QJsonObject{{"hatch", settings->value("cutPlane/hatch").toString()}}, &ignored);
            if (settings->contains("cutPlane/spacing")) p->setNumber("spacing", settings->value("cutPlane/spacing").toDouble());
            if (settings->contains("cutPlane/hatchAngle")) p->setNumber("hatchAngle", settings->value("cutPlane/hatchAngle").toDouble());
        }
        auto* show = new QToolButton;
        show->setObjectName("showCutPlane");
        show->setIcon(icons::cutPlane());
        show->setText("Show the plane");
        show->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        show->setCheckable(true);
        show->setChecked(myCutPlaneShown);
        connect(show, &QToolButton::toggled, this, [this](bool on) {
            myCutPlaneShown = on;
            updateOp();
        });
        p->addRow(-1, QString(), show, "showCutPlane");
        break;
    } while (false);
}

void MainWindow::setupOpPrimitive(OpSetup& os) {  // Primitive
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // Tabs: one way each of placing it (typed coordinates, clicked points or an edge), its sizes
        // below them (common to the tabs); the clicked points secondary (O / OZ by default).
        const double b = prim::baseSize();
        const auto defs = prim::params(myPrimKind == PrimKind::Cone ? PrimKind::Cylinder : myPrimKind);
        auto point = [&](int tab, const QString& name, const QString& label, bool secondary) {
            OpPanel::FieldSpec f{name, label, "click a point", K::Single, {TopAbs_VERTEX}, TopAbs_VERTEX};
            f.secondary = secondary;
            p->addField(tab, f);
        };
        auto axisField = [&](int tab) {
            OpPanel::FieldSpec f{"axis", "Axis", "click a straight edge", K::Single, {TopAbs_EDGE}, TopAbs_EDGE};
            f.secondary = true;
            p->addField(tab, f);
        };
        auto coordinates = [&](int tab, const QString& what) {
            p->addNumber(tab, "x", what + " X", 0, -1e9, 1e9, 4, b / 10);
            p->addNumber(tab, "y", what + " Y", 0, -1e9, 1e9, 4, b / 10);
            p->addNumber(tab, "z", what + " Z", 0, -1e9, 1e9, 4, b / 10);
        };
        auto direction = [&](int tab) {
            p->addNumber(tab, "dirX", "Axis DX", 0, -1e9, 1e9, 4, 1);
            p->addNumber(tab, "dirY", "Axis DY", 0, -1e9, 1e9, 4, 1);
            p->addNumber(tab, "dirZ", "Axis DZ", 1, -1e9, 1e9, 4, 1);
        };
        auto param = [&](int tab, size_t i) {
            p->addNumber(tab, QString("p%1").arg(i), defs[i].label, defs[i].defaultValue, defs[i].minValue, 1e9, 4, b / 10);
        };
        if (myPrimKind == PrimKind::Vector) {  // its start and components, or two points
            const int typed = p->addTab("Coordinates");
            coordinates(typed, "Start");
            for (size_t i = 0; i < 3; ++i) param(typed, i);
            const int two = p->addTab("Two points");
            point(two, "from", "Start", true);
            point(two, "to", "End", false);
            p->setPrimary({"p0", "p1", "p2"});
            break;
        }
        if (myPrimKind == PrimKind::Box) {
            const int typed = p->addTab("Coordinates");
            coordinates(typed, "Corner");
            for (size_t i = 0; i < 3; ++i) param(typed, i);
            const int at = p->addTab("Point");
            point(at, "at", "Corner", true);
            for (size_t i = 0; i < 3; ++i) param(at, i);
            const int corners = p->addTab("Two points");
            point(corners, "corner1", "Corner", true);
            point(corners, "corner2", "Opposite corner", false);
            break;
        }
        if (myPrimKind == PrimKind::Sphere) {
            coordinates(p->addTab("Coordinates"), "Center");
            point(p->addTab("Point"), "at", "Center", true);
            param(-1, 0);
            p->setPrimary({"p0"});
            break;
        }
        if (myPrimKind == PrimKind::Torus) {
            const int typed = p->addTab("Coordinates");
            coordinates(typed, "Center");
            direction(typed);
            const int at = p->addTab("Point + axis");
            point(at, "at", "Center", true);
            axisField(at);
            param(-1, 0);
            param(-1, 1);
            p->setPrimary({"p0", "p1"});
            break;
        }
        // Cylinder (and cone: another top radius): the height in the tabs that do not give it.
        const int typed = p->addTab("Coordinates");
        coordinates(typed, "Base");
        direction(typed);
        param(typed, 1);
        const int at = p->addTab("Point + axis");
        point(at, "at", "Base center", true);
        axisField(at);
        param(at, 1);
        const int two = p->addTab("Two points");
        point(two, "from", "Base center", true);
        point(two, "to", "Top center", false);
        const int edge = p->addTab("Edge");
        p->addField(edge, {"edge", "Edge", "click a straight edge (base to top)", K::Single, {TopAbs_EDGE}, TopAbs_EDGE});
        param(-1, 0);
        // The top radius: the radius's until typed (a cylinder), another one makes a cone.
        p->addNumber(-1, "topRadius", "Top radius", defs[0].defaultValue, 0, 1e9, 4, b / 10);
        p->setPrimary({"p0", "p1"});
        {
            auto* radius = p->findChild<NumberEdit*>("p0");
            auto* top = p->findChild<NumberEdit*>("topRadius");
            auto typedTop = std::make_shared<bool>(false);
            if (radius && top) {
                connect(top, &NumberEdit::edited, this, [typedTop] { *typedTop = true; });
                connect(radius, &NumberEdit::textChanged, this, [this, radius, top, typedTop] {
                    if (*typedTop) return;
                    bool ok = false;
                    const double r = radius->value(&ok);
                    if (!ok) return;
                    {
                        QSignalBlocker block(top);  // (not taken for a typed top radius)
                        top->setValue(r);
                    }
                    if (myOpPanel) updateOp();  // computed again with it (the radius's own update read the previous one)
                });
            }
        }
        break;
    } while (false);
}

void MainWindow::setupOpCircle(OpSetup& os) {  // Circle, Disk
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        const int c = p->addTab("Center + radius");
        p->addField(c, single("center", "Center", "origin", TopAbs_VERTEX));
        p->addField(c, single("axis", "Normal", "Z", TopAbs_EDGE));
        p->addNumber(c, "radius", "Radius", prim::baseSize() / 2, 1e-9, 1e9, 4, prim::baseSize() / 10);
        const int t = p->addTab("Three points");
        p->addField(t, single("p1", "Point 1", "click a point", TopAbs_VERTEX));
        p->addField(t, single("p2", "Point 2", "click a point", TopAbs_VERTEX));
        p->addField(t, single("p3", "Point 3", "click a point", TopAbs_VERTEX));
        if (op == Op::Circle) p->addOption(-1, "filled", "Filled");  // a face (the former Disk)
        break;
    } while (false);
}

void MainWindow::setupOpArc(OpSetup& os) {  // Arc
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        const int t = p->addTab("Three points");
        p->addField(t, single("start", "Start", "click a point", TopAbs_VERTEX));
        p->addField(t, single("middle", "Through", "click a point on the arc", TopAbs_VERTEX));
        p->addField(t, single("end", "End", "click a point", TopAbs_VERTEX));
        const int c = p->addTab("Center + two points");
        p->addField(c, single("center", "Center", "click the center", TopAbs_VERTEX));
        p->addField(c, single("from", "Start", "click the start point", TopAbs_VERTEX));
        p->addField(c, single("to", "Towards", "click a point giving the end direction", TopAbs_VERTEX));
        break;
    } while (false);
}

/// an entry of the library: where it goes, its public parameters
void MainWindow::setupOpLibraryImport(OpSetup& os) {  // LibraryImport
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("origin", "Origin", "O", TopAbs_VERTEX));
        p->addField(-1, single("xDir", "X direction", "X", TopAbs_EDGE));
        p->addField(-1, single("yDir", "Y direction", "Y", TopAbs_EDGE));
        p->addText(-1, "entry", "Entry", QString());
        p->hideValue("entry");
        p->addText(-1, "params", "Parameters", QString());  // (the values changed, for the journal)
        p->hideValue("params");
        p->addText(-1, "part", "Part", QString());  // (a Part's parameters changed: its uid; it stays where it is)
        p->hideValue("part");
        myLibraryParamsEntry.clear();
        myLibraryParams = new QTableWidget(0, 3);
        myLibraryParams->setHorizontalHeaderLabels({"Parameter", "Expression", "Value"});
        myLibraryParams->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        myLibraryParams->verticalHeader()->hide();
        myLibraryParams->setToolTip("An expression may use this study's parameters");
        myLibraryParams->hide();
        connect(myLibraryParams, &QTableWidget::cellChanged, this, [this] {
            if (!myLibraryFilling) updateOp();
        });
        p->addWidget(-1, myLibraryParams);
        break;
    } while (false);
}

/// a curve from its formulas, in a frame of its own
void MainWindow::setupOpCurve(OpSetup& os) {  // Curve
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("origin", "Origin", "O", TopAbs_VERTEX));
        p->addField(-1, single("xDir", "X direction", "X", TopAbs_EDGE));
        p->addField(-1, single("yDir", "Y direction", "Y", TopAbs_EDGE));
        p->addText(-1, "fx", "x(t)", "t");
        p->addText(-1, "fy", "y(t)", "0");
        p->addText(-1, "fz", "z(t)", "0");
        p->addNumber(-1, "t0", "t min", 0, -1e12, 1e12, 6, 0.1);
        p->addNumber(-1, "t1", "t max", 1, -1e12, 1e12, 6, 0.1);
        p->addInteger(-1, "points", "Points", 200);
        break;
    } while (false);
}

void MainWindow::setupOpEllipse(OpSetup& os) {  // Ellipse, EllipseArc
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        p->addField(-1, single("center", "Center", "origin", TopAbs_VERTEX));
        p->addField(-1, single("axis", "Normal", "Z", TopAbs_EDGE));
        p->addField(-1, single("xAxis", "Major direction", "X", TopAbs_EDGE));
        p->addNumber(-1, "majorRadius", "Major radius", prim::baseSize() / 2, 0, 1e9, 4, prim::baseSize() / 10);
        p->addNumber(-1, "minorRadius", "Minor radius", prim::baseSize() / 4, 0, 1e9, 4, prim::baseSize() / 10);
        if (op == Op::EllipseArc) {
            p->addNumber(-1, "startAngle", "Start angle (°)", 0, -360, 360, 3, 1);
            p->addNumber(-1, "endAngle", "End angle (°)", 180, -360, 360, 3, 1);
        } else {
            p->addOption(-1, "filled", "Filled");  // a face
        }
        break;
    } while (false);
}

void MainWindow::setupOpPlane(OpSetup& os) {  // Plane
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // A square face: centered on a point, normal to a vector; or on a face
        // (its center, its normal).
        const int byNormal = p->addTab("Point + normal");
        F planePoint = single("point", "Point", "origin", TopAbs_VERTEX);
        planePoint.primary = true;  // (issue 181)
        p->addField(byNormal, planePoint);
        p->addField(byNormal, single("normal", "Normal", "click a straight edge", TopAbs_EDGE));
        const int onFace = p->addTab("On a face");
        p->addField(onFace, {"faces", "Faces", "click faces", K::Set, {TopAbs_FACE}, TopAbs_FACE});
        const int three = p->addTab("Three points");
        p->addField(three, single("point1", "Point 1", "click a point", TopAbs_VERTEX));
        p->addField(three, single("point2", "Point 2", "click a point", TopAbs_VERTEX));
        p->addField(three, single("point3", "Point 3", "click a point", TopAbs_VERTEX));
        p->addNumber(-1, "size", "Size", prim::baseSize(), 1e-9, 1e9, 4, prim::baseSize() / 10);
        break;
    } while (false);
}

void MainWindow::setupOpRectangle(OpSetup& os) {  // Rectangle
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        const int dims = p->addTab("Dimensions");
        p->addField(dims, single("at", "Corner", "origin", TopAbs_VERTEX));
        p->addChoice(dims, "plane", "Plane", {"XY", "YZ", "ZX"});
        p->addNumber(dims, "width", "Width", prim::baseSize(), 1e-9, 1e9, 4, prim::baseSize() / 10);
        p->addNumber(dims, "height", "Height", prim::baseSize(), 1e-9, 1e9, 4, prim::baseSize() / 10);
        p->addOption(dims, "centered", "Centered on the point");
        // Two opposite corners (like the box): the rectangle in the axis plane they share (same Z: XY...).
        const int corners = p->addTab("Two points");
        p->addField(corners, single("corner1", "Corner 1", "click a point", TopAbs_VERTEX));
        p->addField(corners, single("corner2", "Corner 2", "click a point", TopAbs_VERTEX));
        p->addOption(-1, "filled", "Filled");  // a face; otherwise its outline (a wire)
        break;
    } while (false);
}
