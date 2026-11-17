#include "MainWindow.h"
#include "Build.h"
#include "Icons.h"
#include "KeyboardLayout.h"
#include "ShapeIO.h"
#include "Study.h"
#include "OpPanel.h"
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <Precision.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include "Viewer.h"

#include <BRepBndLib.hxx>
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
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QJsonArray>
#include <QHeaderView>
#include <QLabel>
#include <QAbstractSpinBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QScrollArea>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QPointer>

namespace {
constexpr int kRolePart = Qt::UserRole;        // pointer to the Part (objects)
constexpr int kRoleIsColl = Qt::UserRole + 1;  // true for a collection
constexpr int kRoleCollVisible = Qt::UserRole + 2;  // collection: its own visibility
constexpr int kRoleCollSelectable = Qt::UserRole + 3;  // collection: its own selectability

// Physical keys used for keyboard navigation (X11 / evdev key codes): the keys
// labelled W, A, S, D on a QWERTY keyboard (Z, Q, S, D on AZERTY).
constexpr int kKeyForward = 25;   // W: zoom in
constexpr int kKeyLeft = 38;      // A: pan left
constexpr int kKeyBackward = 39;  // S: zoom out
constexpr int kKeyRight = 40;     // D: pan right
constexpr int kKeySpace = 65;     // held: A / D orbit instead of panning
constexpr int kNavigationKeys[] = {kKeyForward, kKeyLeft, kKeyBackward, kKeyRight, kKeySpace};
constexpr int kKeyClick = 57;  // X11 key code of the key labelled N (QWERTY and AZERTY): left click
constexpr double kNavPanSpeed = 700.0;        // pixels per second
constexpr double kNavZoomSpeed = 2.5;         // zoom factor per second
constexpr double kNavOrbitSpeed = M_PI / 2;   // radians per second
constexpr double kNavFastFactor = 3.0;        // with Shift
constexpr int kColName = 0;  // tree column (indented)
constexpr int kColEye = 1;   // visibility eye, displayed to the left of the names
constexpr int kColSel = 2;   // "selectable" check mark, right of the eye


/// Default colors: pure blue for points and lines (vectors, edges, wires, like OZ),
/// light gray otherwise.
Quantity_Color defaultColor(PrimKind kind) {
    const bool pointOrLine = kind == PrimKind::Point || kind == PrimKind::Vector ||
                             kind == PrimKind::Edge || kind == PrimKind::Wire;
    const char* hex = pointOrLine ? "#0000ff" : "#c0bfbc";
    Quantity_Color color;
    Quantity_Color::ColorFromHex(hex, color);
    return color;
}

TopoDS_Shape emptyCompound() {
    TopoDS_Compound empty;
    BRep_Builder().MakeCompound(empty);
    return empty;
}

/// Compound of all the distinct sub-shapes of the given type.
TopoDS_Shape subShapesOf(const TopoDS_Shape& shape, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, type, map);
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (int i = 1; i <= map.Extent(); ++i) builder.Add(compound, map(i));
    return compound;
}

/// Compound of all the edges of a shape with faces; empty for wireframe or
/// point objects (their lines keep their own color in every display mode).
TopoDS_Shape edgesOf(const TopoDS_Shape& shape) {
    if (!TopExp_Explorer(shape, TopAbs_FACE).More()) {
        TopoDS_Compound empty;
        BRep_Builder().MakeCompound(empty);
        return empty;
    }
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, TopAbs_EDGE, map);
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (int i = 1; i <= map.Extent(); ++i) builder.Add(compound, map(i));
    return compound;
}

/// Points are drawn as filled circles, whatever the display mode.
Handle(Prs3d_PointAspect) pointAspect(const Quantity_Color& color) {
    constexpr int kSize = 11;  // pixels
    constexpr int kRowBytes = (kSize + 7) / 8;
    static Handle(TColStd_HArray1OfByte) bitmap;
    if (bitmap.IsNull()) {
        bitmap = new TColStd_HArray1OfByte(0, kSize * kRowBytes - 1, 0);
        const double c = (kSize - 1) / 2.0;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                if ((x - c) * (x - c) + (y - c) * (y - c) <= (c + 0.5) * (c + 0.5))
                    bitmap->ChangeValue(y * kRowBytes + x / 8) |= Standard_Byte(0x80 >> (x % 8));
    }
    return new Prs3d_PointAspect(color, kSize, kSize, bitmap);
}

/// Diamond marker (free ends of wires), in the same bitmap form as pointAspect().
Handle(Prs3d_PointAspect) diamondAspect(const Quantity_Color& color) {
    constexpr int kSize = 11;
    constexpr int kRowBytes = (kSize + 7) / 8;
    static Handle(TColStd_HArray1OfByte) bitmap;
    if (bitmap.IsNull()) {
        bitmap = new TColStd_HArray1OfByte(0, kSize * kRowBytes - 1, 0);
        const int c = kSize / 2;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                if (std::abs(x - c) + std::abs(y - c) <= c)
                    bitmap->ChangeValue(y * kRowBytes + x / 8) |= Standard_Byte(0x80 >> (x % 8));
    }
    return new Prs3d_PointAspect(color, kSize, kSize, bitmap);
}

int gIsoLines = 1;  // isolines per face direction in wireframe (preference)

/// Color of the edges in wireframe: a dark shade of the object's color, so that
/// they stand out on the light background; edge-only objects with a color of
/// their own (blue vectors...) keep it.
Quantity_Color edgeColor(const Part& part) {
    const bool hasFaces = TopExp_Explorer(part.shape, TopAbs_FACE).More();
    Standard_Real r, g, b;
    part.color.Values(r, g, b, Quantity_TOC_RGB);
    const bool grayish = std::abs(r - g) < 0.05 && std::abs(g - b) < 0.05 && r > 0.5;
    if (!hasFaces && !grayish) return part.color;
    return Quantity_Color(r * 0.3, g * 0.3, b * 0.3, Quantity_TOC_RGB);
}

/// Color, line width, isolines and point marker of a part.
void applyAppearance(Part& part) {
    part.ais->SetColor(part.color);
    part.ais->SetWidth(1.5);  // wireframe mode and edge highlighting
    const Handle(Prs3d_Drawer)& drawer = part.ais->Attributes();
    // Wireframe, Salome-like: free edges (no face) and face boundaries solid,
    // edges shared by several faces dashed (long dashes, short gaps) to check
    // the connectivity.
    const Quantity_Color edges = edgeColor(part);
    drawer->SetWireAspect(new Prs3d_LineAspect(edges, Aspect_TOL_SOLID, 1.5));
    drawer->SetFreeBoundaryAspect(new Prs3d_LineAspect(edges, Aspect_TOL_SOLID, 1.5));
    Handle(Prs3d_LineAspect) shared = new Prs3d_LineAspect(edges, Aspect_TOL_DASH, 1.5);
    shared->Aspect()->SetLinePattern(0xFFF0);  // 12 pixels on, 4 off
    drawer->SetUnFreeBoundaryAspect(shared);
    drawer->SetFreeBoundaryDraw(Standard_True);
    drawer->SetUnFreeBoundaryDraw(Standard_True);
    // Gray isolines on the faces (number: preference); set per object, each
    // object gets its own copy of these aspects.
    drawer->SetUIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, 1.0, gIsoLines));
    drawer->SetVIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, 1.0, gIsoLines));
    drawer->SetIsoOnPlane(gIsoLines > 0);
    drawer->SetPointAspect(pointAspect(part.color));
}

/// Color of what an operation is making (preview, moved objects) and of the
/// inputs selected in the panel's lists.
const Quantity_NameOfColor kPreviewColor = Quantity_NOC_MAGENTA;

void tint(Part& part, bool preview) {
    if (!preview) {
        applyAppearance(part);
        return;
    }
    part.ais->SetColor(kPreviewColor);
    part.ais->Attributes()->SetPointAspect(pointAspect(kPreviewColor));
}

/// Builds the two presentations of a part from its geometry.
/// The edges are a separate, non-selectable object: selection and hover
/// highlighting recolor the faces only, so the edges always stay black
/// (OCCT highlighting would otherwise recolor the edges as well).
void updatePresentation(Part& part) {
    const TopoDS_Shape shown = part.displayShape();
    // Vertices of the geometry itself (not of display decorations); a point
    // object already shows its vertex.
    const TopoDS_Shape vertices =
        part.kind == PrimKind::Point ? TopoDS_Shape() : subShapesOf(part.shape, TopAbs_VERTEX);
    // Vertices of free edges (wires): shared by two edge ends or more
    // (junctions), or by one only (free ends, where a wire is open).
    TopTools_IndexedDataMapOfShapeListOfShape edgesOfVertex;
    TopTools_IndexedMapOfShape inFaces;
    TopExp::MapShapes(part.shape, TopAbs_FACE, inFaces);
    TopTools_IndexedMapOfShape faceEdges;
    for (int i = 1; i <= inFaces.Extent(); ++i) TopExp::MapShapes(inFaces(i), TopAbs_EDGE, faceEdges);
    TopoDS_Compound junctionShape, endShape;
    BRep_Builder jb;
    jb.MakeCompound(junctionShape);
    jb.MakeCompound(endShape);
    TopExp::MapShapesAndUniqueAncestors(part.shape, TopAbs_VERTEX, TopAbs_EDGE, edgesOfVertex);
    for (int i = 1; i <= edgesOfVertex.Extent(); ++i) {
        int ends = 0;  // edge ends at this vertex (a closed edge counts twice)
        for (const TopoDS_Shape& e : edgesOfVertex(i)) {
            if (faceEdges.Contains(e)) continue;
            TopoDS_Vertex v1, v2;
            TopExp::Vertices(TopoDS::Edge(e), v1, v2);
            ends += !v1.IsNull() && v1.IsSame(v2) ? 2 : 1;
        }
        if (ends >= 2) jb.Add(junctionShape, edgesOfVertex.FindKey(i));
        else if (ends == 1) jb.Add(endShape, edgesOfVertex.FindKey(i));
    }
    const Quantity_Color markColor = edgeColor(part);
    if (part.junctions.IsNull()) {
        part.junctions = new AIS_Shape(junctionShape);
        part.wireEnds = new AIS_Shape(endShape);
    } else {
        part.junctions->SetShape(junctionShape);
        part.wireEnds->SetShape(endShape);
    }
    part.junctions->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O, markColor, 2.0));
    part.wireEnds->Attributes()->SetPointAspect(diamondAspect(markColor));
    if (part.ais.IsNull()) {
        part.ais = new PartPresentation(shown);
        part.edges = new AIS_Shape(edgesOf(shown));
        part.vertices = new AIS_Shape(vertices.IsNull() ? emptyCompound() : vertices);
    } else {
        part.ais->SetShape(shown);
        part.edges->SetShape(edgesOf(shown));
        part.vertices->SetShape(vertices.IsNull() ? emptyCompound() : vertices);
    }
    applyAppearance(part);
    part.edges->SetColor(Quantity_NOC_BLACK);
    part.edges->SetWidth(1.5);
    part.vertices->SetColor(Quantity_NOC_BLACK);
    part.vertices->Attributes()->SetPointAspect(pointAspect(Quantity_NOC_BLACK));
}

QColor toQColor(const Quantity_Color& c) {
    Standard_Real r, g, b;
    c.Values(r, g, b, Quantity_TOC_sRGB);
    return QColor::fromRgbF(float(r), float(g), float(b));
}

// Standard views and their numeric keypad shortcuts (Blender-like): 1 front,
// 3 right, 7 top, 0 iso; Ctrl + the same key looks from the opposite side.
// Without NumLock the keypad sends End, PageDown, Home and Insert: also bound.
struct StandardView {
    const char* label;
    V3d_TypeOfOrientation orientation;
    Qt::Key key;        // keypad key, NumLock on
    Qt::Key keyNoLock;  // same keypad key, NumLock off
    bool ctrl;          // opposite view of the key's view
    bool inToolbar;
};
const StandardView kStandardViews[] = {
    {"Iso", V3d_XnegYnegZpos, Qt::Key_0, Qt::Key_Insert, false, true},
    {"Top", V3d_Zpos, Qt::Key_7, Qt::Key_Home, false, true},
    {"Bottom", V3d_Zneg, Qt::Key_7, Qt::Key_Home, true, true},
    {"Front", V3d_Yneg, Qt::Key_1, Qt::Key_End, false, true},
    {"Back", V3d_Ypos, Qt::Key_1, Qt::Key_End, true, true},
    {"Left", V3d_Xneg, Qt::Key_3, Qt::Key_PageDown, true, true},
    {"Right", V3d_Xpos, Qt::Key_3, Qt::Key_PageDown, false, true},
    {"Opposite iso", V3d_XposYposZneg, Qt::Key_0, Qt::Key_Insert, true, false},
};

const PrimKind kPrimitives[] = {PrimKind::Point, PrimKind::Vector,   PrimKind::Box,
                                PrimKind::Cylinder, PrimKind::Sphere, PrimKind::Cone,
                                PrimKind::Torus};

/// User preferences: ~/.config/cadeos/cadeos.ini (INI text file).
std::unique_ptr<QSettings> openSettings() {
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, "cadeos",
                                       "cadeos");
}
/// Increase when toolbars/docks change so much that an old layout must be ignored.
constexpr int kLayoutVersion = 2;  // 2: separate Scene and Parameters docks
}  // namespace

MainWindow::MainWindow(const QString& devStudyPath) : myDevStudyPath(devStudyPath) {


    setWindowTitle("Cadeos[*]");  // the [*] placeholder must exist before setWindowModified()
    resize(1400, 900);

    myViewer = new Viewer(this);
    setCentralWidget(myViewer);
    connect(myViewer, &Viewer::selectionChanged, this, &MainWindow::onViewerSelectionChanged);
    connect(myViewer, &Viewer::message, this, [this](const QString& text) { statusBar()->showMessage(text, 3000); });

    createSidePanel();
    createActions();
    restoreLayout();
    watchLayoutChanges();
    qApp->installEventFilter(this);  // keypad views, keyboard navigation...
    myNavTimer = new QTimer(this);
    myNavTimer->setTimerType(Qt::PreciseTimer);
    myNavTimer->setInterval(10);
    connect(myNavTimer, &QTimer::timeout, this, &MainWindow::navigationTick);
    updateNavigationShortcuts();

    statusBar()->showMessage(
        "Left drag: rotate (in screen plane when started far from center)  |  "
        "Middle drag: pan  |  Wheel: zoom  |  Ctrl+Left/Middle/Right: zoom/pan/rotate");

    // Development mode: restore the session saved on the last close.
    bool restored = false;
    if (!myDevStudyPath.isEmpty() && QFileInfo::exists(myDevStudyPath)) {
        QJsonObject app;
        QString error;
        restored = readStudy(myDevStudyPath, &app, &error);
        if (restored) {
            const QJsonObject dev = app["dev"].toObject();
            myStudyPath = dev["studyPath"].toString();
            myModified = dev["modified"].toBool();
        } else {
            QMessageBox::warning(this, "Development mode",
                                 "Could not restore the session from\n" + myDevStudyPath +
                                     "\n\n" + error);
        }
    }
    if (!restored) {
        createBaseObjects();
        myModified = false;
    }
    updateTitle();
    resetUndo();
}

// ---------------------------------------------------------------------------
// Menus and toolbars
// ---------------------------------------------------------------------------

void MainWindow::createActions() {
    // --- File ---
    QMenu* fileMenu = menuBar()->addMenu("&File");
    QAction* newAct = fileMenu->addAction(style()->standardIcon(QStyle::SP_FileIcon), "&New study",
                                          this, &MainWindow::newStudy);
    newAct->setShortcut(QKeySequence::New);
    newAct->setToolTip("New study (Ctrl+N)");
    QAction* openAct = fileMenu->addAction(style()->standardIcon(QStyle::SP_DialogOpenButton),
                                           "&Open study...", this, &MainWindow::openStudy);
    openAct->setShortcut(QKeySequence::Open);
    openAct->setToolTip("Open a study (Ctrl+O)");
    fileMenu->addSeparator();
    QAction* saveAct = fileMenu->addAction(style()->standardIcon(QStyle::SP_DialogSaveButton),
                                           "&Save", this, &MainWindow::saveStudy);
    saveAct->setShortcut(QKeySequence::Save);
    saveAct->setToolTip("Save the study (Ctrl+S)");
    QAction* saveAsAct = fileMenu->addAction("Save &as...", this, &MainWindow::saveStudyAs);
    saveAsAct->setShortcut(QKeySequence("Ctrl+Shift+S"));
    fileMenu->addSeparator();
    QAction* importAct = fileMenu->addAction(icons::importShape(), "&Import...", this,
                                             &MainWindow::importShapes);
    importAct->setShortcut(QKeySequence("Ctrl+I"));
    importAct->setToolTip("Import STEP, IGES or BREP file(s) (Ctrl+I)");
    QAction* exportAct = fileMenu->addAction(icons::exportShape(), "&Export...", this,
                                             &MainWindow::exportShapes);
    exportAct->setShortcut(QKeySequence("Ctrl+E"));
    exportAct->setToolTip("Export the selected objects to STEP, IGES or BREP (Ctrl+E)");
    fileMenu->addSeparator();
    QAction* quitAct = fileMenu->addAction("&Quit", qApp, &QApplication::closeAllWindows);
    quitAct->setShortcut(QKeySequence::Quit);

    // --- Edit ---
    QMenu* editMenu = menuBar()->addMenu("&Edit");
    myUndoAct = editMenu->addAction("&Undo", this, &MainWindow::undo);
    myUndoAct->setShortcut(QKeySequence::Undo);
    myRedoAct = editMenu->addAction("&Redo", this, &MainWindow::redo);
    myRedoAct->setShortcuts({QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")});
    editMenu->addSeparator();
    editMenu->addAction(style()->standardIcon(QStyle::SP_FileDialogNewFolder), "New &collection",
                        this, &MainWindow::newCollection);
    // The Delete key itself is bound to the tree and the 3D view only (see
    // createSidePanel), so that it keeps working normally in text fields.
    editMenu->addAction("&Delete selection\tDel", this, &MainWindow::deleteSelection);
    // F2 everywhere (not only in the tree): renames the item selected in the tree.
    QAction* renameAct = editMenu->addAction("&Rename", this, [this] {
        QTreeWidgetItem* item = myTree->currentItem();
        if (!item || !item->isSelected()) {
            const auto selected = myTree->selectedItems();
            item = selected.isEmpty() ? nullptr : selected.first();
        }
        if (!item) return;
        myTree->scrollToItem(item);
        myTree->setFocus();
        myTree->editItem(item, kColName);
    });
    renameAct->setShortcut(Qt::Key_F2);


    // --- View ---
    QMenu* viewMenu = menuBar()->addMenu("&View");
    QAction* fitAct = viewMenu->addAction(icons::fitAll(), "&Fit all", myViewer, &Viewer::fitAll);
    fitAct->setShortcut(Qt::Key_F);
    fitAct->setToolTip("Fit all (F)");
    myFitSelectionAct = viewMenu->addAction(icons::fitSelected(), "Fit &selected", this,
                                            &MainWindow::fitSelection);
    myFitSelectionAct->setShortcut(QKeySequence("Shift+F"));
    myFitSelectionAct->setToolTip("Fit the selected objects (Shift+F)");
    viewMenu->addSeparator();
    std::vector<QAction*> viewActs;
    for (const auto& v : kStandardViews) {
        const V3d_TypeOfOrientation o = v.orientation;
        QAction* a = viewMenu->addAction(icons::view(o), QString(v.label) + " view", this,
                                         [this, o] { myViewer->setStandardView(o); });
        // Not a QAction shortcut (see myKeypadViews): the key is only shown.
        const QString keyText =
            QString("%1Num %2").arg(v.ctrl ? "Ctrl+" : "", QKeySequence(v.key).toString());
        a->setText(a->text() + "\t" + keyText);
        a->setToolTip(QString("%1 view (%2)").arg(v.label, keyText));
        myKeypadViews.push_back({v.key, v.keyNoLock, v.ctrl, a});
        if (v.inToolbar) viewActs.push_back(a);
    }
    viewMenu->addSeparator();
    // Toggle button: stays pressed while hover highlighting is active.
    QAction* hoverAct = viewMenu->addAction(icons::hover(), "&Highlight under cursor");
    hoverAct->setCheckable(true);
    hoverAct->setChecked(true);
    hoverAct->setToolTip("Highlight the object under the cursor (pre-selection)");
    connect(hoverAct, &QAction::toggled, myViewer, &Viewer::setHoverEnabled);
    myHoverAct = hoverAct;
    QAction* hideAct = viewMenu->addAction("Show / &hide selection", this,
                                           &MainWindow::toggleSelectionVisibility);
    hideAct->setShortcut(Qt::Key_H);
    QAction* showOnlyAct = viewMenu->addAction("Show &only selection", this,
                                               &MainWindow::showOnlySelection);
    showOnlyAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_H));
    showOnlyAct->setToolTip("Show the selected objects (or collections) and hide everything else");
    viewMenu->addSeparator();
    QAction* activateAct = viewMenu->addAction("&Activate / deactivate selection", this,
                                               &MainWindow::toggleSelectionSelectable);
    activateAct->setShortcut(Qt::Key_C);
    activateAct->setToolTip("Make the selected objects (or collections) selectable in the 3D view "
                            "or not (check marks of the tree)");
    QAction* activateOnlyAct = viewMenu->addAction("Activate o&nly selection", this,
                                                   &MainWindow::selectableOnlySelection);
    activateOnlyAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_C));
    activateOnlyAct->setToolTip("Only the selected objects (or collections) stay selectable in the "
                                "3D view");
    viewMenu->addSeparator();
    // Display mode of the selected objects: the pressed buttons show the modes
    // of the selection; clicking one applies it to all selected objects.
    QMenu* displayMenu = viewMenu->addMenu("&Display mode");
    for (DisplayMode m : kDisplayModes) {
        QAction* a = displayMenu->addAction(icons::displayMode(m), display::name(m), this,
                                            [this, m] { setDisplayMode(m); });
        a->setCheckable(true);
        const QKeySequence key(m == DisplayMode::ShadedWithEdges ? Qt::Key_E
                               : m == DisplayMode::Shaded        ? Qt::Key_S
                                                                 : Qt::Key_W);
        a->setShortcut(key);
        a->setToolTip(QString("%1 of the selected objects (%2)")
                          .arg(display::name(m), key.toString()));
        myDisplayActions[m] = a;
    }
    viewMenu->addSeparator();
    viewMenu->addAction(myDock->toggleViewAction());
    viewMenu->addAction(myParamsDock->toggleViewAction());

    // --- Create ---
    QMenu* createMenu = menuBar()->addMenu("&Primitives");
    std::vector<QAction*> primActs;
    for (PrimKind k : kPrimitives) {
        QAction* a = createMenu->addAction(icons::primitive(k), prim::kindName(k), this,
                                           [this, k] { addPrimitive(k); });
        primActs.push_back(a);
    }

    // --- Build: new shapes from the selection ---
    QMenu* buildMenu = menuBar()->addMenu("&Create");
    std::vector<QAction*> buildActs;
    QAction* newPointAct = buildMenu->addAction(icons::primitive(PrimKind::Point), "New point", this,
                                                [this] { startOp(Op::Point); });
    newPointAct->setToolTip("New point: by coordinates, on an edge or on a face (the selection "
                            "chooses the tab)");
    buildActs.push_back(newPointAct);
    for (PrimKind k : {PrimKind::Edge, PrimKind::Wire, PrimKind::Face, PrimKind::Shell,
                       PrimKind::Solid, PrimKind::Compound}) {
        QAction* a = buildMenu->addAction(icons::primitive(k), "New " + prim::kindName(k).toLower(),
                                          this, [this, k] {
                                              static const std::map<PrimKind, Op> ops = {
                                                  {PrimKind::Edge, Op::Edge},
                                                  {PrimKind::Wire, Op::Wire},
                                                  {PrimKind::Face, Op::Face},
                                                  {PrimKind::Shell, Op::Shell},
                                                  {PrimKind::Solid, Op::Solid},
                                                  {PrimKind::Compound, Op::Compound}};
                                              startOp(ops.at(k));
                                          });
        a->setToolTip(QString("New %1 from the selection: %2")
                          .arg(prim::kindName(k).toLower(), build::inputHint(k)));
        buildActs.push_back(a);
    }
    QAction* duplicateAct = buildMenu->addAction(icons::duplicate(), "Duplicate", this,
                                                 [this] { startOp(Op::Duplicate); });
    duplicateAct->setShortcut(QKeySequence("Ctrl+D"));
    duplicateAct->setToolTip("Copy each selected object or sub-shape into a new object (Ctrl+D)");
    buildActs.push_back(duplicateAct);
    editMenu->insertAction(editMenu->actions().value(3), duplicateAct);  // after Undo / Redo
    QAction* newCollAct = buildMenu->addAction(style()->standardIcon(QStyle::SP_FileDialogNewFolder),
                                               "New collection", this,
                                               &MainWindow::groupIntoCollection);
    newCollAct->setToolTip("New collection holding the selected objects");
    buildActs.push_back(newCollAct);
    buildMenu->addSeparator();
    buildMenu->addAction("Compound → collection", this, &MainWindow::compoundToCollection)
        ->setToolTip("Turn the selected compounds into collections of their elements");
    buildMenu->addAction("Collection → compound", this, &MainWindow::collectionToCompound)
        ->setToolTip("Turn the selected collections into compounds");

    // --- Advanced: more complex shapes ---
    QMenu* advancedMenu = menuBar()->addMenu("&Advanced");
    std::vector<QAction*> advancedActs;
    QAction* blockAct = advancedMenu->addAction(icons::block(), "New block", this,
                                                [this] { startOp(Op::Block); });
    blockAct->setToolTip("New block (6 faces, 8 vertices) between two quadrangular faces: facing "
                         "vertices are matched automatically");
    advancedActs.push_back(blockAct);
    QAction* fillingAct = advancedMenu->addAction(icons::filling(), "New filling", this,
                                                  [this] { startOp(Op::Filling); });
    fillingAct->setToolTip("New filling through profiles (edges, or wires with the same number of "
                           "edges)");
    advancedActs.push_back(fillingAct);

    // --- Generate: shapes swept from other shapes ---
    QMenu* generateMenu = menuBar()->addMenu("&Generate");
    std::vector<QAction*> generateActs;
    QAction* extrusionAct = generateMenu->addAction(icons::extrusion(), "Extrusion", this,
                                                    [this] { startOp(Op::Extrusion); });
    extrusionAct->setToolTip("Extrude shapes along a vector (components, a vector or two points)");
    generateActs.push_back(extrusionAct);
    QAction* revolutionAct = generateMenu->addAction(icons::revolution(), "Revolution", this,
                                                     [this] { startOp(Op::Revolution); });
    revolutionAct->setToolTip("Revolve shapes around an axis (a straight edge)");
    generateActs.push_back(revolutionAct);

    // --- Modify: the objects themselves change (in place) ---
    QMenu* modifyMenu = menuBar()->addMenu("&Modify");
    std::vector<QAction*> modifyActs;
    QAction* splitAct = modifyMenu->addAction(icons::split(), "Split", this,
                                              [this] { startOp(Op::Split); });
    splitAct->setToolTip("Cut objects with tools, like with a knife: nothing is removed, the "
                         "objects are made of the pieces");
    modifyActs.push_back(splitAct);
    QAction* scaleAct = modifyMenu->addAction(icons::scale(), "Scale", this,
                                              [this] { startOp(Op::Scale); });
    scaleAct->setToolTip("Scale objects from a center point: one factor, three factors (X, Y, Z) "
                         "or a factor along an axis");
    modifyActs.push_back(scaleAct);
    modifyMenu->addSeparator();
    QAction* removeSubAct = modifyMenu->addAction(icons::removeSubShapes(), "Remove sub-shapes", this,
                                                  [this] { startOp(Op::RemoveSubShapes); });
    removeSubAct->setToolTip("Remove vertices, edges, faces... from their object, with what depends "
                             "on them (the object is rebuilt in place)");
    modifyActs.push_back(removeSubAct);
    QAction* addSubAct = modifyMenu->addAction(icons::addSubShapes(), "Add sub-shapes", this,
                                               [this] { startOp(Op::AddSubShapes); });
    addSubAct->setToolTip("Add shapes to an object (sewn to it where they touch; in place)");
    modifyActs.push_back(addSubAct);

    // --- Boolean: new objects from others ---
    QMenu* booleanMenu = menuBar()->addMenu("B&oolean");
    std::vector<QAction*> booleanActs;
    const std::tuple<Op, QIcon, const char*, const char*> booleans[] = {
        {Op::Fuse, icons::fuse(), "Fuse", "Union of the shapes (a new object)"},
        {Op::Common, icons::common(), "Common", "Intersection of the shapes (a new object)"},
        {Op::Cut, icons::cut(), "Cut", "The shapes minus the tools (a new object)"}};
    for (const auto& [op, icon, label, tip] : booleans) {
        const Op o = op;
        QAction* a = booleanMenu->addAction(icon, label, this, [this, o] { startOp(o); });
        a->setToolTip(tip);
        booleanActs.push_back(a);
    }

    // --- Transform: translation / rotation of the selected objects ---
    QMenu* transformMenu = menuBar()->addMenu("&Transform");
    QAction* translateAct = transformMenu->addAction(icons::translation(), "&Translation", this,
                                                     [this] { startOp(Op::Translation); });
    translateAct->setToolTip("Move the selected objects");
    QAction* rotateAct = transformMenu->addAction(icons::rotation(), "&Rotation", this,
                                                  [this] { startOp(Op::Rotation); });
    rotateAct->setToolTip("Rotate the selected objects");
    transformMenu->addSeparator();
    QAction* grabAct = transformMenu->addAction("Move with the mouse", this, &MainWindow::startGrab);
    grabAct->setShortcut(Qt::Key_T);
    grabAct->setToolTip("T, then move the mouse; X / Y / Z: axis; Return, Esc or a click: stop");
    QAction* rotateGrabAct =
        transformMenu->addAction("Rotate with the mouse", this, &MainWindow::startRotateGrab);
    rotateGrabAct->setShortcut(Qt::Key_R);
    rotateGrabAct->setToolTip("R, then turn the mouse around the selection; X / Y / Z: axis; "
                              "Return, Esc or a click: stop");
    // Translation / rotation also work without a selection (objects are then
    // clicked in the panel); T / R move what is selected.
    mySelectionActions = {grabAct, rotateGrabAct, exportAct};

    // --- Selectable sub-shapes (Edit menu) ---
    QMenu* selectMenu = editMenu->addMenu("Select &sub-shapes");
    std::vector<QAction*> selectActs;
    const std::pair<TopAbs_ShapeEnum, const char*> subTypes[] = {
        {TopAbs_VERTEX, "Vertices"}, {TopAbs_EDGE, "Edges"}, {TopAbs_FACE, "Faces"},
        {TopAbs_SOLID, "Solids"}};
    for (const auto& [type, label] : subTypes) {
        const TopAbs_ShapeEnum t = type;
        QAction* a = selectMenu->addAction(icons::subShapeType(t), label);
        a->setCheckable(true);
        a->setToolTip(QString("Select the %1 of the visible objects (release all these buttons "
                              "to select whole objects)")
                          .arg(QString(label).toLower()));
        connect(a, &QAction::toggled, this, [this, t](bool on) { setSubShapeSelectable(t, on); });
        selectActs.push_back(a);
        mySubShapeActions[t] = a;
    }

    editMenu->addSeparator();
    editMenu->addAction("&Preferences...", this, &MainWindow::showPreferences);

    // --- Help ---
    QMenu* helpMenu = menuBar()->addMenu("&Help");
    helpMenu->addAction("&Mouse controls", this, &MainWindow::showMouseControls);
    helpMenu->addSeparator();
    helpMenu->addAction("&About Cadeos", this, &MainWindow::showAbout);
    helpMenu->addAction("About &Qt", qApp, &QApplication::aboutQt);

    // --- Toolbars: one per group of icons ---
    const QSize iconSize(myIconSize, myIconSize);  // see setIconSize() (preference)
    QToolBar* fileBar = addToolBar("File");
    fileBar->setObjectName("FileToolbar");
    fileBar->setIconSize(iconSize);
    fileBar->addAction(newAct);
    fileBar->addAction(openAct);
    fileBar->addAction(saveAct);
    fileBar->addSeparator();
    fileBar->addAction(importAct);
    fileBar->addAction(exportAct);

    QToolBar* viewBar = addToolBar("View");
    viewBar->setObjectName("ViewToolbar");
    viewBar->setIconSize(iconSize);
    viewBar->addAction(fitAct);
    viewBar->addAction(myFitSelectionAct);
    viewBar->addSeparator();
    for (QAction* a : viewActs) viewBar->addAction(a);
    viewBar->addSeparator();
    viewBar->addAction(hoverAct);

    QToolBar* displayBar = addToolBar("Display");
    displayBar->setObjectName("DisplayToolbar");
    displayBar->setIconSize(iconSize);
    for (DisplayMode m : kDisplayModes) displayBar->addAction(myDisplayActions[m]);
    updateDisplayActions();

    QToolBar* selectBar = addToolBar("Selection");
    selectBar->setObjectName("SelectionToolbar");
    selectBar->setIconSize(iconSize);
    for (QAction* a : selectActs) selectBar->addAction(a);

    QToolBar* buildBar = addToolBar("Create");
    buildBar->setObjectName("BuildToolbar");
    buildBar->setIconSize(iconSize);
    for (QAction* a : buildActs) buildBar->addAction(a);

    QToolBar* advancedBar = addToolBar("Advanced");
    advancedBar->setObjectName("AdvancedToolbar");
    advancedBar->setIconSize(iconSize);
    for (QAction* a : advancedActs) advancedBar->addAction(a);

    QToolBar* generateBar = addToolBar("Generate");
    generateBar->setObjectName("GenerateToolbar");
    generateBar->setIconSize(iconSize);
    for (QAction* a : generateActs) generateBar->addAction(a);

    QToolBar* transformBar = addToolBar("Transform");
    transformBar->setObjectName("TransformToolbar");
    transformBar->setIconSize(iconSize);
    transformBar->addAction(translateAct);
    transformBar->addAction(rotateAct);

    QToolBar* modifyBar = addToolBar("Modify");
    modifyBar->setObjectName("ModifyToolbar");
    modifyBar->setIconSize(iconSize);
    for (QAction* a : modifyActs) modifyBar->addAction(a);
    QToolBar* booleanBar = addToolBar("Boolean");
    booleanBar->setObjectName("BooleanToolbar");
    booleanBar->setIconSize(iconSize);
    for (QAction* a : booleanActs) booleanBar->addAction(a);

    QToolBar* primBar = addToolBar("Primitives");
    primBar->setObjectName("PrimitivesToolbar");
    primBar->setIconSize(iconSize);
    for (QAction* a : primActs) primBar->addAction(a);

    QMenu* toolbarsMenu = viewMenu->addMenu("Toolbars");
    for (QToolBar* bar : {fileBar, viewBar, displayBar, selectBar, buildBar, advancedBar, generateBar,
                          modifyBar, booleanBar, transformBar, primBar})
        toolbarsMenu->addAction(bar->toggleViewAction());
}

void MainWindow::createSidePanel() {
    // --- Object tree (collections / objects, Blender-like) ---
    myTree = new QTreeWidget;
    myTree->setColumnCount(3);
    myTree->setHeaderHidden(true);
    myTree->header()->setStretchLastSection(false);
    myTree->header()->setSectionResizeMode(kColName, QHeaderView::Stretch);
    myTree->header()->setSectionResizeMode(kColEye, QHeaderView::ResizeToContents);
    myTree->header()->setSectionResizeMode(kColSel, QHeaderView::ResizeToContents);
    // The eye and check columns are shown first (left), the names keep the tree
    // indentation.
    myTree->header()->moveSection(kColEye, 0);
    myTree->header()->moveSection(kColSel, 1);
    myTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    myTree->setDragDropMode(QAbstractItemView::InternalMove);
    // Rename with F2 or the context menu; double-click activates a collection.
    myTree->setEditTriggers(QAbstractItemView::NoEditTriggers);  // F2: the Edit > Rename action
    myTree->setExpandsOnDoubleClick(false);
    myTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(myTree, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem* item, int column) {
                if (isCollection(item))
                    setActiveCollection(item == myActiveCollection ? nullptr : item);
                else if (column == kColName)
                    myTree->editItem(item, kColName);
            });

    connect(myTree, &QTreeWidget::itemSelectionChanged, this, &MainWindow::onTreeSelectionChanged);
    connect(myTree, &QTreeWidget::itemChanged, this, &MainWindow::onItemChanged);
    // Click on the eye: show / hide the object.
    connect(myTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int column) {
        if (column == kColSel) {  // check mark: selectable in the 3D view or not
            if (isCollection(item))
                item->setData(kColName, kRoleCollSelectable, !isCollectionSelectable(item));
            else if (Part* p = partOf(item))
                p->selectable = !p->selectable;
            updateVisibility();
            resyncSelection();
            setModified(true);
            return;
        }
        if (column != kColEye) return;
        if (isCollection(item)) {
            item->setData(kColName, kRoleCollVisible, !isCollectionVisible(item));
            updateVisibility();
            setModified(true);
            return;
        }
        Part* p = partOf(item);
        if (!p) return;
        p->visible = !p->visible;
        updateVisibility();
        onTreeSelectionChanged();  // a shown object may need its selection highlight
        setModified(true);
    });
    // After a drag and drop, visibility depends on the new collection.
    connect(myTree->model(), &QAbstractItemModel::rowsInserted, this, [this] {
        QTimer::singleShot(0, this, &MainWindow::updateVisibility);
        if (!myLoading) setModified(true);
    });
    connect(myTree, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu;
        menu.addAction("New collection", this, &MainWindow::newCollection);
        QTreeWidgetItem* it = myTree->itemAt(pos);
        if (Part* p = partOf(it); p && p->shape.ShapeType() == TopAbs_COMPOUND)
            menu.addAction("Compound → collection", this, &MainWindow::compoundToCollection);
        if (isCollection(it) && it->childCount() > 0)
            menu.addAction("Collection → compound", this, &MainWindow::collectionToCompound);
        if (isCollection(it)) {
            menu.addSeparator();
            if (it == myActiveCollection)
                menu.addAction("Unset target", this, [this] { setActiveCollection(nullptr); });
            else
                menu.addAction("Set as target", this, [this, it] { setActiveCollection(it); });
        }
        if (it) {
            menu.addSeparator();
            menu.addAction("Show only", this, [this, it] {
                if (!it->isSelected()) {  // right-click outside the selection: that item only
                    myTree->clearSelection();
                    it->setSelected(true);
                }
                showOnlySelection();
            })->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_H));
            menu.addAction("Activate only", this, [this, it] {
                if (!it->isSelected()) {
                    myTree->clearSelection();
                    it->setSelected(true);
                }
                selectableOnlySelection();
            })->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_C));
            menu.addAction("Rename", this, [this, it] { myTree->editItem(it, kColName); });
            menu.addAction("Delete", this, &MainWindow::deleteSelection);
        }
        menu.exec(myTree->viewport()->mapToGlobal(pos));
    });

    // Delete key: in the tree and in the 3D view (not in text fields).
    for (QWidget* w : std::initializer_list<QWidget*>{myTree, myViewer}) {
        auto* del = new QAction(w);
        del->setShortcut(QKeySequence::Delete);
        del->setShortcutContext(Qt::WidgetShortcut);
        connect(del, &QAction::triggered, this, &MainWindow::deleteSelection);
        w->addAction(del);
    }

    auto* newColl = new QPushButton(style()->standardIcon(QStyle::SP_FileDialogNewFolder),
                                    "New collection");
    connect(newColl, &QPushButton::clicked, this, &MainWindow::newCollection);

    auto* treeBox = new QWidget;
    auto* treeLayout = new QVBoxLayout(treeBox);
    treeLayout->setContentsMargins(0, 0, 0, 0);
    treeLayout->addWidget(myTree);
    treeLayout->addWidget(newColl);

    // --- Properties of the selected object ---
    myProps = new QWidget;
    myPropsLayout = new QVBoxLayout(myProps);
    myPropsLayout->setAlignment(Qt::AlignTop);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(myProps);
    myPropsScroll = scroll;

    // Two docks, stacked on the left by default (draggable separator); each can
    // be moved anywhere (left, right, top, bottom, side by side) or floated.
    const auto features = QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable |
                          QDockWidget::DockWidgetFloatable;
    myDock = new QDockWidget("Scene", this);
    myDock->setObjectName("SceneDock");
    myDock->setFeatures(features);
    myDock->setWidget(treeBox);
    myDock->setMinimumWidth(280);
    addDockWidget(Qt::LeftDockWidgetArea, myDock);

    auto* params = new QWidget;
    myParamsLayout = new QVBoxLayout(params);
    myParamsLayout->setContentsMargins(0, 0, 0, 0);
    myParamsLayout->addWidget(scroll);
    myParamsDock = new QDockWidget("Parameters", this);
    myParamsDock->setObjectName("ParametersDock");
    myParamsDock->setFeatures(features);
    myParamsDock->setWidget(params);
    myParamsDock->setMinimumWidth(280);
    addDockWidget(Qt::LeftDockWidgetArea, myParamsDock);
    splitDockWidget(myDock, myParamsDock, Qt::Vertical);
    resizeDocks({myDock, myParamsDock}, {450, 350}, Qt::Vertical);

    refreshProperties();
}

// ---------------------------------------------------------------------------
// Collections and objects
// ---------------------------------------------------------------------------

Part* MainWindow::partOf(QTreeWidgetItem* item) {
    return item ? reinterpret_cast<Part*>(item->data(kColName, kRolePart).value<quintptr>()) : nullptr;
}

bool MainWindow::isCollection(QTreeWidgetItem* item) {
    return item && item->data(kColName, kRoleIsColl).toBool();
}

/// Tree items of all objects, at the root or in collections, in tree order.
namespace {
/// Depth-first walk of the tree (tree order).
void walk(QTreeWidgetItem* item, const std::function<void(QTreeWidgetItem*)>& visit) {
    visit(item);
    for (int i = 0; i < item->childCount(); ++i) walk(item->child(i), visit);
}
}  // namespace

std::vector<QTreeWidgetItem*> MainWindow::partItems() const {
    std::vector<QTreeWidgetItem*> items;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i)
        walk(myTree->topLevelItem(i), [&](QTreeWidgetItem* it) {
            if (partOf(it)) items.push_back(it);
        });
    return items;
}

std::vector<QTreeWidgetItem*> MainWindow::collectionItems() const {
    std::vector<QTreeWidgetItem*> items;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i)
        walk(myTree->topLevelItem(i), [&](QTreeWidgetItem* it) {
            if (isCollection(it)) items.push_back(it);
        });
    return items;
}

std::vector<Part*> MainWindow::partsBelow(QTreeWidgetItem* item) const {
    std::vector<Part*> parts;
    walk(item, [&](QTreeWidgetItem* it) {
        if (Part* p = partOf(it)) parts.push_back(p);
    });
    return parts;
}

bool MainWindow::ancestorsVisible(QTreeWidgetItem* item) {
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent())
        if (!isCollectionVisible(c)) return false;
    return true;
}

bool MainWindow::ancestorsSelectable(QTreeWidgetItem* item) {
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent())
        if (!isCollectionSelectable(c)) return false;
    return true;
}

bool MainWindow::ancestorSelected(QTreeWidgetItem* item) {
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent())
        if (c->isSelected()) return true;
    return false;
}

void MainWindow::removeCollectionItem(QTreeWidgetItem* collection) {
    while (collection->childCount() > 0) {
        QTreeWidgetItem* child = collection->child(0);
        if (isCollection(child)) removeCollectionItem(child);
        else removePartItem(child);
    }
    if (collection == myActiveCollection) myActiveCollection = nullptr;
    QSignalBlocker block(myTree);
    delete collection;
}

QTreeWidgetItem* MainWindow::itemOf(const Handle(AIS_InteractiveObject)& obj) const {
    for (QTreeWidgetItem* it : partItems())
        if (partOf(it)->ais == obj) return it;
    return nullptr;
}

bool MainWindow::isCollectionVisible(QTreeWidgetItem* collection) {
    return !collection || collection->data(kColName, kRoleCollVisible).toBool();
}

bool MainWindow::isCollectionSelectable(QTreeWidgetItem* collection) {
    return !collection || collection->data(kColName, kRoleCollSelectable).toBool();
}

bool MainWindow::isSelectableInView(const Part* p) const {
    if (!p || !p->selectable) return false;
    for (QTreeWidgetItem* it : partItems())
        if (partOf(it) == p) return ancestorsSelectable(it);
    return true;
}

QTreeWidgetItem* MainWindow::addCollection(const QString& name, bool visible, bool selectable,
                                           QTreeWidgetItem* parent) {
    ++myCollectionCounter;
    QSignalBlocker block(myTree);
    auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(myTree);
    item->setText(kColName, name);
    item->setIcon(kColName, style()->standardIcon(QStyle::SP_DirIcon));
    item->setData(kColName, kRoleIsColl, true);
    item->setData(kColName, kRoleCollVisible, visible);
    item->setData(kColName, kRoleCollSelectable, selectable);
    item->setIcon(kColEye, icons::eye(visible ? icons::EyeState::Visible : icons::EyeState::Hidden));
    item->setIcon(kColSel, icons::check(selectable ? icons::EyeState::Visible : icons::EyeState::Hidden));
    item->setToolTip(kColEye, "Show / hide the collection");
    item->setToolTip(kColSel, "Selectable in the 3D view or not (the collection's objects)");
    item->setToolTip(kColName, "Double-click to set it as the target: new objects are added to "
                               "the target collection");
    // A collection is a folder: it holds objects and collections (any depth)
    // and can be dropped into another one. Hiding it hides its content. It is
    // not the target when created.
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                   Qt::ItemIsDropEnabled | Qt::ItemIsDragEnabled);
    item->setExpanded(true);
    return item;
}

QTreeWidgetItem* MainWindow::newCollection() {
    QTreeWidgetItem* c = addCollection(QString("Collection %1").arg(myCollectionCounter + 1));
    myTree->setCurrentItem(c);
    return c;
}

/// At most one collection is active (shown in bold): new objects are added to
/// it, or to the root of the tree when none is active.
void MainWindow::setActiveCollection(QTreeWidgetItem* collection) {
    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* c : {myActiveCollection, collection}) {
        if (!c) continue;
        QFont f = c->font(kColName);
        f.setBold(c == collection);
        c->setFont(kColName, f);
    }
    myActiveCollection = collection;
    statusBar()->showMessage(collection ? "Target collection: new objects go to " +
                                              collection->text(kColName)
                                        : QString("New objects go to the root of the tree"),
                             4000);
}

/// Creates the presentation and the tree item of a part (display happens in
/// updateVisibility()).
QTreeWidgetItem* MainWindow::insertPart(std::unique_ptr<Part> part, QTreeWidgetItem* coll) {
    if (part->id == 0) part->id = myNextPartId++;
    myNextPartId = std::max(myNextPartId, part->id + 1);
    updatePresentation(*part);
    QTreeWidgetItem* item = createPartItem(part.get(), coll);
    myParts.push_back(std::move(part));
    return item;
}

/// Tree item of an object, at the root (collection null) or in a collection.
QTreeWidgetItem* MainWindow::createPartItem(Part* part, QTreeWidgetItem* coll) {
    QSignalBlocker block(myTree);
    auto* item = coll ? new QTreeWidgetItem(coll) : new QTreeWidgetItem(myTree);
    item->setText(kColName, part->name);
    item->setIcon(kColName, icons::primitive(part->kind));
    item->setData(kColName, kRolePart, quintptr(part));
    item->setToolTip(kColEye, "Show / hide");
    item->setToolTip(kColSel, "Selectable in the 3D view or not: an unselectable object is shown "
                              "but cannot be clicked, nor its sub-shapes");
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                   Qt::ItemIsDragEnabled);
    if (coll) coll->setExpanded(true);
    return item;
}

/// Adds a new part created by the user to the active collection (or the root)
/// and selects it.
void MainWindow::addPart(std::unique_ptr<Part> part) {
    finishOperation();  // another operation starts
    part->color = defaultColor(part->kind);
    if (part->shape.IsNull()) part->setShape(part->buildShape());
    QTreeWidgetItem* item = insertPart(std::move(part), targetCollection());

    updateVisibility();
    setModified(true);
    myTree->clearSelection();
    myTree->setCurrentItem(item);  // also selects it in the 3D view
    myViewer->context()->UpdateCurrentViewer();
}

void MainWindow::addPrimitive(PrimKind kind) {
    auto part = std::make_unique<Part>();
    part->kind = kind;
    part->name = QString("%1_%2").arg(prim::kindName(kind)).arg(++myCounters[kind]);
    const auto defs = prim::params(kind);
    for (size_t i = 0; i < defs.size(); ++i) part->params[i] = defs[i].defaultValue;
    addPart(std::move(part));
}

void MainWindow::deleteSelection() {
    // Inputs selected in a list of the operation panel: Del removes them from it.
    if (myOpPanel && myOpPanel->removeHighlighted()) return;
    finishOperation();  // the panel may refer to the objects being deleted
    const auto selectedItems = myTree->selectedItems();
    if (selectedItems.isEmpty()) return;
    {
        QStringList names;
        for (QTreeWidgetItem* it : selectedItems) names << it->text(kColName);
        const QString what = names.size() <= 5 ? names.join(", ")
                                               : QString("%1 objects / collections").arg(names.size());
        QMessageBox box(QMessageBox::Question, "Delete", "Delete " + what + "?",
                        QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::Yes);  // Return confirms
        if (box.exec() != QMessageBox::Yes) return;
    }
    const auto& ctx = myViewer->context();
    // Sort the selection before deleting anything: deleted items must not be
    // looked at again.
    std::vector<QTreeWidgetItem*> objects, collections;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        (isCollection(it) ? collections : objects).push_back(it);
    // What is inside a selected collection is deleted with the collection.
    for (auto* list : {&objects, &collections})
        list->erase(std::remove_if(list->begin(), list->end(), ancestorSelected), list->end());

    auto removePart = [this](QTreeWidgetItem* it) { removePartItem(it); };

    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* it : objects) removePart(it);
    for (QTreeWidgetItem* it : collections) removeCollectionItem(it);  // with their content
    block.unblock();
    ctx->UpdateCurrentViewer();
    refreshProperties();
    if (!objects.empty() || !collections.empty()) setModified(true);
}

void MainWindow::removePartItem(QTreeWidgetItem* it) {
    Part* p = partOf(it);
    if (!p) return;
    const auto& ctx = myViewer->context();
    ctx->Remove(p->ais, Standard_False);
    ctx->Remove(p->edges, Standard_False);
    ctx->Remove(p->vertices, Standard_False);
    ctx->Remove(p->junctions, Standard_False);
    ctx->Remove(p->wireEnds, Standard_False);
    {
        QSignalBlocker block(myTree);
        delete it;
    }
    myParts.erase(std::remove_if(myParts.begin(), myParts.end(),
                                 [p](const auto& up) { return up.get() == p; }),
                  myParts.end());
}

/// New collection holding the selected objects (moved into it); an empty one
/// when nothing is selected.
void MainWindow::groupIntoCollection() {
    finishOperation();
    // The selected objects and collections (not those inside a selected one),
    // in tree order; the new collection takes the place of the first one.
    std::vector<QTreeWidgetItem*> objects;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (!ancestorSelected(it)) objects.push_back(it);
    std::sort(objects.begin(), objects.end(), [this](QTreeWidgetItem* a, QTreeWidgetItem* b) {
        return myTree->indexFromItem(a) < myTree->indexFromItem(b);
    });
    QTreeWidgetItem* place = objects.empty() ? nullptr : objects.front()->parent();
    QTreeWidgetItem* coll = addCollection(QString("Collection %1").arg(myCollectionCounter + 1),
                                          true, true, place);
    if (!objects.empty()) {  // at the position of the first selected item
        QTreeWidgetItem* first = objects.front();
        (place ? place->removeChild(coll) : (void)myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(coll)));
        if (place) place->insertChild(place->indexOfChild(first), coll);
        else myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(first), coll);
    }
    for (QTreeWidgetItem* it : objects) {
        if (QTreeWidgetItem* parent = it->parent())
            parent->removeChild(it);
        else
            myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(it));
        coll->addChild(it);
    }
    coll->setExpanded(true);
    myTree->setCurrentItem(coll, 0, QItemSelectionModel::ClearAndSelect);
    updateVisibility();
    setModified(true);
}

/// Each selected compound becomes a collection holding its elements (one
/// object each, same color and display mode); the compound itself is removed.
void MainWindow::compoundToCollection() {
    finishOperation();
    std::vector<QTreeWidgetItem*> compounds;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (Part* p = partOf(it); p && p->shape.ShapeType() == TopAbs_COMPOUND) compounds.push_back(it);
    if (compounds.empty()) {
        statusBar()->showMessage("Select one or more compounds.", 4000);
        return;
    }
    for (QTreeWidgetItem* it : compounds) {
        const Part* compound = partOf(it);
        QTreeWidgetItem* parent = it->parent();
        QTreeWidgetItem* coll = addCollection(compound->name, true, true, parent);
        if (parent) {  // next to the compound
            parent->removeChild(coll);
            parent->insertChild(parent->indexOfChild(it) + 1, coll);
        } else {
            myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(coll));
            myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(it) + 1, coll);
        }
        int index = 0;
        for (TopoDS_Iterator child(compound->shape); child.More(); child.Next()) {
            const TopoDS_Shape& s = child.Value();
            auto part = std::make_unique<Part>();
            part->kind = prim::kindOfShape(s.ShapeType());
            if (part->kind == PrimKind::Point) {  // a point object, from its coordinates
                const gp_Pnt pnt = BRep_Tool::Pnt(TopoDS::Vertex(s));
                part->base = {pnt.X(), pnt.Y(), pnt.Z()};
                part->setShape(part->buildShape());
            } else {
                part->setShape(s);
            }
            part->name = QString("%1_%2").arg(compound->name).arg(++index);
            part->color = compound->color;
            part->display = compound->display;
            insertPart(std::move(part), coll);
        }
        coll->setExpanded(true);
        removePartItem(it);
    }
    updateVisibility();
    refreshProperties();
    setModified(true);
}

/// Each selected collection becomes one compound object of the same name,
/// replacing the collection and its objects.
void MainWindow::collectionToCompound() {
    finishOperation();
    std::vector<QTreeWidgetItem*> collections;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (isCollection(it) && it->childCount() > 0 && !ancestorSelected(it))
            collections.push_back(it);
    if (collections.empty()) {
        statusBar()->showMessage("Select one or more non-empty collections.", 4000);
        return;
    }
    // A sub-collection becomes a sub-compound (any depth).
    std::function<TopoDS_Shape(QTreeWidgetItem*)> compoundOf = [&](QTreeWidgetItem* coll) {
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (int j = 0; j < coll->childCount(); ++j) {
            QTreeWidgetItem* child = coll->child(j);
            if (const Part* p = partOf(child)) builder.Add(compound, p->shape);
            else if (isCollection(child) && child->childCount() > 0) builder.Add(compound, compoundOf(child));
        }
        return TopoDS_Shape(compound);
    };
    for (QTreeWidgetItem* coll : collections) {
        auto part = std::make_unique<Part>();
        for (int j = 0; j < coll->childCount(); ++j) part->inputs << coll->child(j)->text(kColName);
        part->kind = PrimKind::Compound;
        part->name = coll->text(kColName);
        part->color = defaultColor(PrimKind::Compound);
        part->setShape(compoundOf(coll));
        QTreeWidgetItem* parent = coll->parent();
        QTreeWidgetItem* item = insertPart(std::move(part), parent);
        {  // where the collection was
            QSignalBlocker block(myTree);
            if (parent) {
                parent->removeChild(item);
                parent->insertChild(parent->indexOfChild(coll), item);
            } else {
                myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(item));
                myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(coll), item);
            }
        }
        removeCollectionItem(coll);
    }
    updateVisibility();
    refreshProperties();
    setModified(true);
}

/// Removes everything from the scene (before loading or creating a study).
void MainWindow::clearScene() {
    finishOperation();
    const auto& ctx = myViewer->context();
    for (const auto& p : myParts) {
        ctx->Remove(p->ais, Standard_False);
        ctx->Remove(p->edges, Standard_False);
        ctx->Remove(p->vertices, Standard_False);
        ctx->Remove(p->junctions, Standard_False);
        ctx->Remove(p->wireEnds, Standard_False);
    ctx->Remove(p->wireEnds, Standard_False);
    }
    {
        QSignalBlocker block(myTree);
        myTree->clear();
    }
    myParts.clear();
    myActiveCollection = nullptr;
    myCounters.clear();
    myNameCounters.clear();
    myCollectionCounter = 0;
    ctx->UpdateCurrentViewer();
    refreshProperties();
}

/// Rebuilds the geometry of a part after its parameters changed.
void MainWindow::rebuild(Part* part) {
    TopoDS_Shape shape = part->buildShape();
    if (shape.IsNull()) return;  // invalid parameters: keep the previous shape
    refreshGeometry(part, [&] { part->setShape(shape); });
    setModified(true);
}

/// Applies a change of geometry or placement (`change`) and updates the 3D view.
void MainWindow::refreshGeometry(Part* part, const std::function<void()>& change, bool updateView) {
    const auto& ctx = myViewer->context();

    // The selection entries of the old geometry become invalid when it is
    // recomputed (their highlight would stay stuck): deselect them first, and
    // reselect the object afterwards. Its sub-shapes are not reselected (they
    // no longer exist).
    std::vector<Handle(SelectMgr_EntityOwner)> others;
    bool wasSelected = false;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        if (owner->Selectable().get() != part->ais.get())
            others.push_back(owner);
        else if (!owner->ComesFromDecomposition())
            wasSelected = true;
    }
    ctx->ClearSelected(Standard_False);

    change();
    updatePresentation(*part);
    ctx->Redisplay(part->ais, Standard_False);
    ctx->Redisplay(part->edges, Standard_False);
    ctx->Redisplay(part->vertices, Standard_False);
    ctx->Redisplay(part->junctions, Standard_False);
    ctx->Redisplay(part->wireEnds, Standard_False);
    ctx->RecomputeSelectionOnly(part->ais);

    for (const auto& owner : others) ctx->AddOrRemoveSelected(owner, Standard_False);
    if (wasSelected) ctx->AddOrRemoveSelected(part->ais, Standard_False);
    if (updateView) ctx->UpdateCurrentViewer();
}

// ---------------------------------------------------------------------------
// Translation / rotation
// ---------------------------------------------------------------------------

/// Shows an operation panel in place of the properties: the whole session is
/// one undo step (or several, see newOperation), the selection mode follows the
/// expected input, the relevant tab is chosen from what is selected.
void MainWindow::openOperationPanel(OperationPanel* panel, TopAbs_ShapeEnum selectedType) {
    myPanel = panel;
    connect(panel, &OperationPanel::expectedInputChanged, this,
            &MainWindow::applyPanelSelectionMode);
    connect(panel, &OperationPanel::inputsChanged, this, &MainWindow::updateInputMarker);
    myPropsScroll->hide();
    myPanelBox = new QWidget;
    auto* boxLayout = new QVBoxLayout(myPanelBox);
    boxLayout->setContentsMargins(0, 0, 0, 0);
    // Scrolls rather than squeezing its fields when the window is small.
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(panel);
    boxLayout->addWidget(scroll, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("ok");
    buttons->button(QDialogButtonBox::Cancel)->setObjectName("cancel");
    buttons->button(QDialogButtonBox::Ok)->setToolTip("Create / apply (also: a click elsewhere)");
    buttons->button(QDialogButtonBox::Cancel)->setToolTip("Drop the operation (also: Esc)");
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { finishOperation(true); });
    connect(buttons, &QDialogButtonBox::rejected, this, [this] { finishOperation(false); });
    boxLayout->addWidget(buttons);
    myParamsLayout->addWidget(myPanelBox);
    myParamsDock->show();  // the panel must be visible (it may have been closed)
    beginUndoGroup();
    mySubShapeTypesBefore = mySubShapeTypes;
    panel->selectTabFor(selectedType);  // takes the selected input if it changes the tab
    applyPanelSelectionMode();
    // An input may already be selected (several, in order, for a list of inputs).
    const OperationPanel::Pick initial = panel->takeSelection();
    if (initial != OperationPanel::Pick::None) {
        panel->initialSelectionTaken();  // on to the next field (axis, points...)
        if (panel->consumesSelection()) clearSelectionQuietly();
    }
    updateInputMarker();
}

TopAbs_ShapeEnum MainWindow::selectedInputType() const {
    for (const SubShape& s : selectedSubShapes()) return s.shape.ShapeType();
    for (Part* p : selectedParts()) return p->shape.ShapeType();
    return TopAbs_SHAPE;
}

bool MainWindow::transformInProgress() const {
    const gp_Trsf identity;
    for (int row = 1; row <= 3; ++row)
        for (int col = 1; col <= 4; ++col)
            if (std::abs(myTransformDelta.Value(row, col) - identity.Value(row, col)) > 1e-12)
                return true;
    return false;
}

/// Live preview of the operation: the objects' presentations are moved as a
/// whole (display transformation, nothing recomputed) and the view is redrawn
/// once, so that several objects move smoothly together, even large ones.
void MainWindow::setTinted(Part* part, bool tinted) {
    if (tinted == (myTinted.count(part) > 0)) return;
    tint(*part, tinted);
    myViewer->context()->Redisplay(part->ais, Standard_False);
    if (tinted)
        myTinted.insert(part);
    else
        myTinted.erase(part);
}

void MainWindow::previewTransform(const gp_Trsf& delta) {
    myTransformDelta = delta;
    const auto& ctx = myViewer->context();
    const bool identity = !transformInProgress();
    for (auto& [part, start] : myTransformed) setTinted(part, !identity);  // moving: preview color
    for (auto& [part, start] : myTransformed)
        for (const Handle(AIS_Shape)& obj : part->presentations()) {
            if (identity)
                ctx->ResetLocation(obj);
            else
                ctx->SetLocation(obj, TopLoc_Location(delta));
        }
    ctx->UpdateCurrentViewer();
    if (!myTransformed.empty()) setModified(true);
}

/// End of an operation: the previewed transformation becomes the objects'
/// placement (their geometry is placed once), and the preview is cleared.
void MainWindow::bakeTransform() {
    if (!transformInProgress()) return;
    const auto& ctx = myViewer->context();
    for (auto& [part, start] : myTransformed) {
        Part* p = part;
        for (const Handle(AIS_Shape)& obj : p->presentations()) ctx->ResetLocation(obj);
        const gp_Trsf placement = myTransformDelta * start;
        refreshGeometry(p, [p, placement] { p->setPlacement(placement); }, false);
        start = p->placement;
    }
    myTransformDelta = gp_Trsf();
    ctx->UpdateCurrentViewer();
}

/// Closes the transformation panel; what was done is kept (Ctrl+Z undoes it).
void MainWindow::finishOperation(bool accept) {
    if (!myPanel) return;
    if (!accept) previewTransform(gp_Trsf());  // the objects go back to the start
    bakeTransform();
    if (!accept) myInPlaceDeleted.clear();
    if (accept && !myInPlace.empty())
        applyInPlace();
    else if (accept)
        commitOpResult();
    else
        clearOpResult();
    myInPlace.clear();
    if (myGrabbing) {
        myGrabbing = false;
        statusBar()->clearMessage();
    }
    for (Part* part : std::vector<Part*>(myTinted.begin(), myTinted.end())) setTinted(part, false);
    myTransformed.clear();
    myPanelBox->deleteLater();  // the panel with it
    myPanelBox = nullptr;
    myPanel = nullptr;
    myOpPanel = nullptr;
    updateInputMarker();  // removes it
    updateVisibility();
    setSubShapeTypes({});  // back to "no filter": whole objects
    myPropsScroll->show();
    refreshProperties();
    endUndoGroup();
}

bool MainWindow::operationInProgress() const {
    return transformInProgress() || myOpResult != nullptr;
}

/// While the panel is open, its inputs (axis, vector, points) are drawn in
/// white like a selection, at the position they had when picked: the axis
/// stays visible even when the object it belongs to moves.
void MainWindow::updateInputMarker() {
    const auto& ctx = myViewer->context();
    if (!myInputMarker.IsNull()) {
        ctx->Remove(myInputMarker, Standard_False);
        myInputMarker.Nullify();
    }
    if (!myHighlightMarker.IsNull()) {
        ctx->Remove(myHighlightMarker, Standard_False);
        myHighlightMarker.Nullify();
    }
    auto marker = [&](const TopoDS_Shape& shape, Quantity_NameOfColor color) {
        Handle(AIS_Shape) m = new AIS_Shape(shape);
        m->SetColor(color);
        m->SetWidth(3.0);
        m->Attributes()->SetPointAspect(pointAspect(color));
        ctx->Display(m, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(m, Graphic3d_ZLayerId_Top);
        return m;
    };
    const TopoDS_Shape inputs = myPanel ? myPanel->inputsShape() : TopoDS_Shape();
    if (!inputs.IsNull()) myInputMarker = marker(inputs, Quantity_NOC_WHITE);
    // Inputs selected in the panel's lists, on top of the white ones.
    const TopoDS_Shape picked = myPanel ? myPanel->highlightedShape() : TopoDS_Shape();
    if (!picked.IsNull()) myHighlightMarker = marker(picked, kPreviewColor);
    ctx->UpdateCurrentViewer();
}

/// The panel's current tab expects edges (axis, vector), vertices (points) or
/// nothing (typed values): the selection mode follows.
void MainWindow::applyPanelSelectionMode() {
    if (!myPanel) return;
    const TopAbs_ShapeEnum expected = myPanel->expectedInput();
    if (expected == OperationPanel::kUserSelectionMode)
        setSubShapeTypes(mySubShapeTypesBefore);
    else
        setSubShapeTypes(expected == TopAbs_SHAPE ? std::set<TopAbs_ShapeEnum>{}
                                                  : std::set<TopAbs_ShapeEnum>{expected});
}

/// A selection made by the user while an operation is open: an input of the
/// expected kind feeds the panel; anything else ends the operation (it is then
/// one undo step).
void MainWindow::onUserSelectionChanged() {
    if (!myPanel || myGrabbing) return;
    if (myPanel->takeSelection() != OperationPanel::Pick::None) {
        if (myPanel->consumesSelection())
            clearSelectionQuietly();  // the inputs are drawn in white; every click toggles one
        return;
    }
    // Only a click in the void ends the operation (OK). A click on something the
    // active field cannot take (another kind of shape, a display decoration such
    // as an arrow head) leaves the operation open.
    const bool hitSomething = myViewer->context()->NbSelected() > 0 || !myTree->selectedItems().isEmpty();
    if (!hitSomething) {
        finishOperation();
        return;
    }
    statusBar()->showMessage("This cannot go into the active field of the operation (see its ◀).",
                             4000);
    if (myPanel->consumesSelection()) clearSelectionQuietly();
}

// ---------------------------------------------------------------------------
// Interactive translation ("grab")
// ---------------------------------------------------------------------------

void MainWindow::startGrab() {
    if (selectionInOrder().empty()) return;  // T moves what is selected
    startOp(Op::Translation);
    if (!myOpPanel) return;

    // Center of the selection: the movement plane passes through it.
    Bnd_Box box;
    for (const TopoDS_Shape& s : myOpPanel->shapes("shapes")) BRepBndLib::Add(s, box);
    if (box.IsVoid()) return;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    myGrabCenter = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);

    const double r = myViewer->devicePixelRatioF();
    const QPoint local = myViewer->mapFromGlobal(QCursor::pos());
    myGrabStartPixel = QPoint(int(local.x() * r), int(local.y() * r));
    myGrabAxis = -1;
    myGrabRotation = false;
    myGrabbing = true;
    myViewer->context()->ClearDetected(Standard_True);  // no hover highlight while moving
    statusBar()->showMessage(
        "Move the mouse  |  X / Y / Z: constrain to an axis  |  Ctrl: snap  |  "
        "Return or a click: validate  |  Esc: cancel");
}

/// R: like T, but the selection turns around its center, following the cursor
/// turning around the center on screen (axis: the viewing direction, or X / Y / Z).
void MainWindow::startRotateGrab() {
    if (selectionInOrder().empty()) return;
    startOp(Op::Rotation);
    if (!myOpPanel) return;
    Bnd_Box box;
    for (const TopoDS_Shape& s : myOpPanel->shapes("shapes")) BRepBndLib::Add(s, box);
    if (box.IsVoid()) return;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    myGrabCenter = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    myGrabStartPixel = cursorPixel();
    myGrabAxis = -1;
    myGrabRotation = true;
    myGrabAngle = 0;
    myGrabLastAngle = screenAngle(myGrabStartPixel);
    myGrabbing = true;
    myViewer->context()->ClearDetected(Standard_True);
    updateRotateGrab(myGrabStartPixel, false);  // shows the center and the axis in the panel
    statusBar()->showMessage(
        "Turn the mouse around the selection  |  X / Y / Z: axis  |  Ctrl: snap (5°)  |  "
        "Return or a click: validate  |  Esc: cancel");
}

double MainWindow::screenAngle(const QPoint& pixel) const {
    Standard_Integer cx = 0, cy = 0;
    myViewer->view()->Convert(myGrabCenter.X(), myGrabCenter.Y(), myGrabCenter.Z(), cx, cy);
    return std::atan2(double(cy - pixel.y()), double(pixel.x() - cx));  // screen y goes down
}

void MainWindow::updateRotateGrab(const QPoint& pixel, bool snap) {
    // Accumulated, so that several turns add up (no jump at +-180°).
    const double a = screenAngle(pixel);
    double step = a - myGrabLastAngle;
    while (step > M_PI) step -= 2 * M_PI;
    while (step < -M_PI) step += 2 * M_PI;
    myGrabAngle += step;
    myGrabLastAngle = a;

    // Counterclockwise on screen = positive around the axis pointing at the viewer.
    const gp_Dir towardViewer = myViewer->view()->Camera()->Direction().Reversed();
    gp_Dir axis = towardViewer;
    double degrees = myGrabAngle * 180.0 / M_PI;
    if (myGrabAxis >= 0) {
        axis = gp_Dir(myGrabAxis == 0 ? 1 : 0, myGrabAxis == 1 ? 1 : 0, myGrabAxis == 2 ? 1 : 0);
        if (gp_Vec(axis).Dot(gp_Vec(towardViewer)) < 0) degrees = -degrees;  // seen from behind
    }
    QString message = "Turn the mouse around the selection  |  X / Y / Z: axis  |  "
                      "Ctrl: snap (5°)  |  Return or a click: validate  |  Esc: cancel";
    if (snap) {
        degrees = std::round(degrees / 5.0) * 5.0;
        message = "Snapping to multiples of 5°  |  " + message;
    }
    statusBar()->showMessage(message);
    // Shown in the "Point + direction" tab, where it can be edited afterwards.
    myOpPanel->setCurrentTab(1);
    myOpPanel->setFieldShape("point", BRepBuilderAPI_MakeVertex(myGrabCenter).Shape(),
                             "center of the selection");
    myOpPanel->setNumber("dirX", axis.X());
    myOpPanel->setNumber("dirY", axis.Y());
    myOpPanel->setNumber("dirZ", axis.Z());
    myOpPanel->setNumber("dirAngle", degrees);
    updateOp();
}

/// Ends the mouse movement; the result is kept and the panel stays open with
/// the values, which can still be edited (Ctrl+Z undoes the whole operation).
void MainWindow::endGrab() {
    if (!myGrabbing) return;
    myGrabbing = false;
    statusBar()->clearMessage();
}

/// Ray going through a pixel of the view (physical pixels).
bool MainWindow::cursorRay(const QPoint& pixel, gp_Pnt& origin, gp_Dir& direction) const {
    Standard_Real x, y, z, vx, vy, vz;
    myViewer->view()->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, vx, vy, vz);
    const gp_Vec v(vx, vy, vz);
    if (v.Magnitude() < 1e-12) return false;
    origin.SetCoord(x, y, z);
    direction = gp_Dir(v);
    return true;
}

/// Position under the cursor: on the plane facing the camera through the
/// selection's center (free move), or along the constraint axis (closest
/// point between the axis and the cursor ray). Relative to the center.
bool MainWindow::grabPosition(const QPoint& pixel, gp_Vec& position) const {
    gp_Pnt o;
    gp_Dir d;
    if (!cursorRay(pixel, o, d)) return false;
    if (myGrabAxis < 0) {
        const gp_Dir n = myViewer->view()->Camera()->Direction();
        const double denom = gp_Vec(d).Dot(gp_Vec(n));
        if (std::abs(denom) < 1e-12) return false;
        const double t = gp_Vec(o, myGrabCenter).Dot(gp_Vec(n)) / denom;
        position = gp_Vec(myGrabCenter, o.Translated(gp_Vec(d) * t));
        return true;
    }
    const gp_Vec u(myGrabAxis == 0 ? 1 : 0, myGrabAxis == 1 ? 1 : 0, myGrabAxis == 2 ? 1 : 0);
    const gp_Vec v(d);
    const gp_Vec w0(o, myGrabCenter);
    const double b = u.Dot(v), c = v.Dot(v), dd = u.Dot(w0), e = v.Dot(w0);
    const double denom = c - b * b;  // u is a unit vector
    if (std::abs(denom) < 1e-9) return false;  // axis seen end-on
    position = u * ((b * e - c * dd) / denom);
    return true;
}

/// Cursor position in the 3D view, in physical pixels.
QPoint MainWindow::cursorPixel() const {
    const double r = myViewer->devicePixelRatioF();
    const QPoint local = myViewer->mapFromGlobal(QCursor::pos());
    return QPoint(int(local.x() * r), int(local.y() * r));
}

double MainWindow::snapStep() const {
    constexpr int kSnapPixels = 15;
    const double raw = myViewer->view()->Convert(kSnapPixels);  // model units
    if (raw <= 0) return 1.0;
    const double power = std::pow(10.0, std::floor(std::log10(raw)));
    const double m = raw / power;
    return (m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10) * power;
}

void MainWindow::updateGrab(const QPoint& pixel, bool snap) {
    if (myGrabRotation) {
        updateRotateGrab(pixel, snap);
        return;
    }
    gp_Vec start, current;
    if (!grabPosition(myGrabStartPixel, start) || !grabPosition(pixel, current)) return;
    gp_Vec delta = current - start;
    QString message =
        "Move the mouse  |  X / Y / Z: constrain to an axis  |  Ctrl: snap  |  "
        "Return or a click: validate  |  Esc: cancel";
    if (snap) {
        const double step = snapStep();
        auto round = [step](double v) { return std::round(v / step) * step; };
        if (myGrabAxis < 0) {
            delta.SetCoord(round(delta.X()), round(delta.Y()), round(delta.Z()));
        } else {  // along the axis: round the distance
            const double d = delta.Coord(myGrabAxis + 1);
            delta = gp_Vec(0, 0, 0);
            delta.SetCoord(myGrabAxis + 1, round(d));
        }
        message = QString("Snapping to multiples of %1  |  ").arg(step) + message;
    }
    statusBar()->showMessage(message);
    myOpPanel->setCurrentTab(0);  // components
    myOpPanel->setNumber("dx", delta.X());
    myOpPanel->setNumber("dy", delta.Y());
    myOpPanel->setNumber("dz", delta.Z());
    updateOp();
}

bool MainWindow::handleGrabEvent(QObject* watched, QEvent* event) {
    if (!myOpPanel) {
        myGrabbing = false;
        return false;
    }
    if (event->type() == QEvent::KeyRelease &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Control) {
        updateGrab(cursorPixel(), false);  // snapping off, at once
        return true;
    }
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        switch (key->key()) {
            case Qt::Key_X:
            case Qt::Key_Y:
            case Qt::Key_Z: {
                // As in Blender, the constraint applies to the whole movement
                // since the grab started; the same key again removes it.
                const int axis = key->key() - Qt::Key_X;
                myGrabAxis = axis == myGrabAxis ? -1 : axis;
                updateGrab(cursorPixel(), key->modifiers() & Qt::ControlModifier);
                return true;
            }
            case Qt::Key_Control:  // snapping on, at once
                updateGrab(cursorPixel(), true);
                return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                endGrab();
                return true;
            case Qt::Key_Escape:  // cancels the movement: back to the start, no undo step
                endGrab();
                finishOperation(false);
                return true;
            default:
                return false;
        }
    }
    // Mouse: only in the 3D view (the rest of the window keeps working).
    if (watched != myViewer) return false;
    switch (event->type()) {
        case QEvent::MouseMove: {
            auto* m = static_cast<QMouseEvent*>(event);
            const double r = myViewer->devicePixelRatioF();
            updateGrab(QPoint(int(m->position().x() * r), int(m->position().y() * r)),
                       m->modifiers() & Qt::ControlModifier);
            return true;
        }
        case QEvent::MouseButtonPress: {
            auto* m = static_cast<QMouseEvent*>(event);
            if (m->button() == Qt::LeftButton || m->button() == Qt::RightButton) endGrab();
            return true;
        }
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
            return true;
        default:
            return false;
    }
}

/// Applies a new color (the geometry is unchanged).
void MainWindow::recolor(Part* part) {
    applyAppearance(*part);
    myViewer->context()->Redisplay(part->ais, Standard_True);
    setModified(true);
}

/// Origin and base vectors, created in every new study (as Salome GEOM does),
/// in their own "Origin" collection.
void MainWindow::createBaseObjects() {
    // Visible but not selectable: a reference that clicks should not pick by accident.
    QTreeWidgetItem* coll = addCollection("Origin", true, false);
    --myCollectionCounter;  // not counted when naming new collections
    auto make = [&](PrimKind kind, const QString& name, std::array<double, 3> params,
                    const char* hexColor) {
        auto part = std::make_unique<Part>();
        part->kind = kind;
        part->name = name;
        part->params = params;
        Quantity_Color::ColorFromHex(hexColor, part->color);
        part->setShape(part->buildShape());
        insertPart(std::move(part), coll);
    };
    make(PrimKind::Point, "O", {0, 0, 0}, "#77767b");
    make(PrimKind::Vector, "OX", {100, 0, 0}, "#ff0000");
    make(PrimKind::Vector, "OY", {0, 100, 0}, "#00ff00");
    make(PrimKind::Vector, "OZ", {0, 0, 100}, "#0000ff");
    updateVisibility();
}

/// H: hides the selected objects, or shows them if they are all hidden.
void MainWindow::toggleSelectionVisibility() {
    const auto parts = selectedParts();
    std::vector<QTreeWidgetItem*> collections;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (isCollection(it)) collections.push_back(it);
    if (parts.empty() && collections.empty()) return;
    const bool anyVisible =
        std::any_of(parts.begin(), parts.end(), [](const Part* p) { return p->visible; }) ||
        std::any_of(collections.begin(), collections.end(), isCollectionVisible);
    for (Part* p : parts) p->visible = !anyVisible;
    for (QTreeWidgetItem* c : collections) c->setData(kColName, kRoleCollVisible, !anyVisible);
    updateVisibility();
    onTreeSelectionChanged();  // shown objects get their selection highlight back
    setModified(true);
}

/// Shift+H: the selected objects (a selected collection: all its objects) are
/// shown, every other object is hidden; collections are shown if they hold a
/// shown object.
void MainWindow::showOnlySelection() {
    const auto shown = selectedObjects();
    if (shown.empty()) return;
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        p->visible = std::find(shown.begin(), shown.end(), p) != shown.end();
    }
    for (QTreeWidgetItem* c : collectionItems()) {
        const auto below = partsBelow(c);
        c->setData(kColName, kRoleCollVisible,
                   std::any_of(below.begin(), below.end(), [](const Part* p) { return p->visible; }));
    }
    updateVisibility();
    onTreeSelectionChanged();  // shown objects get their selection highlight
    setModified(true);
}

/// C: deactivates the selected objects and collections (not selectable in the
/// 3D view), or activates them if they are all inactive.
void MainWindow::toggleSelectionSelectable() {
    const auto parts = selectedParts();
    std::vector<QTreeWidgetItem*> collections;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (isCollection(it)) collections.push_back(it);
    if (parts.empty() && collections.empty()) return;
    const bool anyActive =
        std::any_of(parts.begin(), parts.end(), [](const Part* p) { return p->selectable; }) ||
        std::any_of(collections.begin(), collections.end(), isCollectionSelectable);
    for (Part* p : parts) p->selectable = !anyActive;
    for (QTreeWidgetItem* c : collections) c->setData(kColName, kRoleCollSelectable, !anyActive);
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Shift+C: the selected objects (a selected collection: all its objects) stay
/// selectable, every other object is deactivated; collections are active if
/// they hold an active object.
void MainWindow::selectableOnlySelection() {
    const auto active = selectedObjects();
    if (active.empty()) return;
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        p->selectable = std::find(active.begin(), active.end(), p) != active.end();
    }
    for (QTreeWidgetItem* c : collectionItems()) {
        const auto below = partsBelow(c);
        c->setData(kColName, kRoleCollSelectable,
                   std::any_of(below.begin(), below.end(), [](const Part* p) { return p->selectable; }));
    }
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Displays each object according to its visibility and display mode, and
/// updates the eyes in the tree.
void MainWindow::updateVisibility() {
    const auto& ctx = myViewer->context();
    QSignalBlocker block(myTree);
    // Eyes and check marks: black (itself and every collection above it),
    // dark gray (itself, but a collection above it is not), light gray (not itself).
    auto state = [](bool own, bool above) {
        return !own ? icons::EyeState::Hidden
                    : above ? icons::EyeState::Visible : icons::EyeState::HiddenByParent;
    };
    for (QTreeWidgetItem* c : collectionItems()) {
        c->setIcon(kColEye, icons::eye(state(isCollectionVisible(c), ancestorsVisible(c))));
        c->setIcon(kColSel, icons::check(state(isCollectionSelectable(c), ancestorsSelectable(c))));
    }
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        // Shown if the object itself and its collection are visible.
        const bool parentVisible = ancestorsVisible(it);
        const bool shown = p->visible && parentVisible;
        it->setIcon(kColEye, icons::eye(!p->visible     ? icons::EyeState::Hidden
                                        : parentVisible ? icons::EyeState::Visible
                                                        : icons::EyeState::HiddenByParent));
        // Check mark: black = selectable, dark gray = selectable itself but not
        // its collection (or being built), light gray = not selectable itself.
        it->setIcon(kColSel, icons::check(!p->selectable ? icons::EyeState::Hidden
                                          : isSelectableInView(p) ? icons::EyeState::Visible
                                                                  : icons::EyeState::HiddenByParent));
        const bool interactive = isSelectableInView(p);
        const int mode = p->display == DisplayMode::Wireframe ? AIS_WireFrame : AIS_Shaded;
        // Black edges: in "shading with edges", and in "shading" while edges are
        // selectable (so that they can be seen and clicked).
        const bool edgesSelectable = interactive && mySubShapeTypes.count(TopAbs_EDGE) > 0;
        const bool showEdges = shown && (p->display == DisplayMode::ShadedWithEdges ||
                                              (p->display == DisplayMode::Shaded && edgesSelectable));
        const bool showVertices = shown && interactive && mySubShapeTypes.count(TopAbs_VERTEX) > 0;

        if (!shown) {
            if (ctx->IsDisplayed(p->ais)) ctx->Erase(p->ais, Standard_False);
        } else if (!ctx->IsDisplayed(p->ais)) {
            ctx->Display(p->ais, mode, 0, Standard_False);
        } else if (p->ais->DisplayMode() != mode) {
            ctx->SetDisplayMode(p->ais, mode, Standard_False);
        }
        // Black edges: a separate, non-selectable object (selection mode -1).
        if (showEdges && !ctx->IsDisplayed(p->edges))
            ctx->Display(p->edges, AIS_WireFrame, -1, Standard_False);
        else if (!showEdges && ctx->IsDisplayed(p->edges))
            ctx->Erase(p->edges, Standard_False);
        // Wire junctions and free ends: in wireframe, the connectivity check mode.
        for (const Handle(AIS_Shape)& marks : {p->junctions, p->wireEnds}) {
            const bool show = shown && p->display == DisplayMode::Wireframe &&
                              TopoDS_Iterator(marks->Shape()).More();
            if (show && !ctx->IsDisplayed(marks))
                ctx->Display(marks, AIS_WireFrame, -1, Standard_False);
            else if (!show && ctx->IsDisplayed(marks))
                ctx->Erase(marks, Standard_False);
        }
        if (showVertices && !ctx->IsDisplayed(p->vertices))
            ctx->Display(p->vertices, AIS_WireFrame, -1, Standard_False);
        else if (!showVertices && ctx->IsDisplayed(p->vertices))
            ctx->Erase(p->vertices, Standard_False);
        applySelectionModes(p);
    }
    ctx->UpdateCurrentViewer();
}

// ---------------------------------------------------------------------------
// Sub-shape selection
// ---------------------------------------------------------------------------

/// No selection button pressed: whole objects are selectable in the 3D view.
/// Otherwise only their sub-shapes of the pressed types.
void MainWindow::applySelectionModes(Part* p) {
    const auto& ctx = myViewer->context();
    if (!ctx->IsDisplayed(p->ais)) return;
    std::vector<int> wanted;  // none: not selectable in the view
    if (isSelectableInView(p)) {
        if (mySubShapeTypes.empty()) wanted.push_back(0);
        for (TopAbs_ShapeEnum type : mySubShapeTypes) wanted.push_back(AIS_Shape::SelectionMode(type));
    }
    TColStd_ListOfInteger active;
    ctx->ActivatedModes(p->ais, active);
    for (int mode : active)
        if (std::find(wanted.begin(), wanted.end(), mode) == wanted.end())
            ctx->Deactivate(p->ais, mode);
    for (int mode : wanted) ctx->Activate(p->ais, mode);
}

/// Sets the selectable sub-shape types by pressing / releasing the buttons.
void MainWindow::setSubShapeTypes(const std::set<TopAbs_ShapeEnum>& types) {
    for (auto& [type, action] : mySubShapeActions) action->setChecked(types.count(type) > 0);
}

void MainWindow::setSubShapeSelectable(TopAbs_ShapeEnum type, bool selectable) {
    if (selectable)
        mySubShapeTypes.insert(type);
    else
        mySubShapeTypes.erase(type);
    updateVisibility();  // overlays and selection modes
    resyncSelection();
    refreshProperties();
}

/// Rebuilds the 3D selection: objects selected in the tree, plus the selected
/// sub-shapes whose type is still selectable.
void MainWindow::resyncSelection() {
    const auto& ctx = myViewer->context();
    std::vector<Handle(SelectMgr_EntityOwner)> kept;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (owner->ComesFromDecomposition() && !brep.IsNull() && brep->HasShape() &&
            mySubShapeTypes.count(brep->Shape().ShapeType()) &&
            isSelectableInView(partOf(itemOf(ctx->SelectedInteractive()))))
            kept.push_back(owner);
    }
    ctx->ClearSelected(Standard_False);
    for (const auto& owner : kept) ctx->AddOrRemoveSelected(owner, Standard_False);
    // A selected collection highlights all its objects.
    for (Part* p : selectedObjects())
        if (ctx->IsDisplayed(p->ais)) ctx->AddOrRemoveSelected(p->ais, Standard_False);
    ctx->UpdateCurrentViewer();
}

/// Sub-shapes selected in the 3D view (display decorations such as arrow heads
/// are ignored: they are not part of the object's geometry).
std::vector<MainWindow::SubShape> MainWindow::selectedSubShapes() const {
    std::vector<SubShape> result;
    const auto& ctx = myViewer->context();
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (!owner->ComesFromDecomposition() || brep.IsNull() || !brep->HasShape()) continue;
        Part* p = partOf(itemOf(ctx->SelectedInteractive()));
        if (!p) continue;
        TopoDS_Shape sub = brep->Shape();
        TopTools_IndexedMapOfShape own;
        TopExp::MapShapes(p->shape, sub.ShapeType(), own);
        int index = own.FindIndex(sub);
        if (index == 0 && sub.ShapeType() == TopAbs_VERTEX) {
            // A vertex of a display decoration (the tip of a vector's arrow head):
            // the geometry's vertex at the same place, if any (the vector's end).
            const gp_Pnt at = BRep_Tool::Pnt(TopoDS::Vertex(sub));
            for (int i = 1; i <= own.Extent() && index == 0; ++i)
                if (BRep_Tool::Pnt(TopoDS::Vertex(own(i))).Distance(at) < Precision::Confusion()) {
                    index = i;
                    sub = own(i);
                }
        }
        if (index == 0) continue;  // not part of the geometry (arrow head of a vector...)
        static const std::map<TopAbs_ShapeEnum, const char*> typeNames = {
            {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"},   {TopAbs_WIRE, "wire"},
            {TopAbs_FACE, "face"},     {TopAbs_SHELL, "shell"}, {TopAbs_SOLID, "solid"},
        };
        const auto type = typeNames.find(sub.ShapeType());
        // An object being moved (preview) is displayed with a transformation:
        // the sub-shape is taken at its displayed position.
        const TopoDS_Shape shown = owner->HasLocation() ? sub.Moved(owner->Location()) : sub;
        result.push_back({p, shown,
                          QString("%1:%2_%3")
                              .arg(p->name, type != typeNames.end() ? type->second : "shape")
                              .arg(index)});
    }
    return result;
}

std::vector<MainWindow::SubShape> MainWindow::selectionInOrder() const {
    std::vector<SubShape> result;
    std::vector<const Part*> wholeParts;
    const auto& ctx = myViewer->context();
    std::vector<std::pair<Handle(SelectMgr_EntityOwner), Part*>> owners;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected())
        owners.emplace_back(ctx->SelectedOwner(), partOf(itemOf(ctx->SelectedInteractive())));
    const auto subs = selectedSubShapes();  // same order as the context's selection
    size_t sub = 0;
    for (const auto& [owner, part] : owners) {
        if (!part) continue;
        if (owner->ComesFromDecomposition()) {
            // Sub-shapes come in the same order; decorations were filtered out.
            if (sub < subs.size() && subs[sub].part == part) {
                SubShape s = subs[sub++];
                if (s.shape.IsSame(part->shape)) s.name = part->name;  // a point object...
                result.push_back(s);
            }
        } else {
            result.push_back({part, part->shape, part->name});
            wholeParts.push_back(part);
        }
    }
    for (; sub < subs.size(); ++sub) result.push_back(subs[sub]);
    for (Part* p : selectedObjects())  // selected in the tree only (collections...)
        if (std::find(wholeParts.begin(), wholeParts.end(), p) == wholeParts.end())
            result.push_back({p, p->shape, p->name});
    return result;
}

Part* MainWindow::wholePartOf(const TopoDS_Shape& shape) const {
    for (const auto& up : myParts)
        if (up->shape.IsSame(shape)) return up.get();
    return nullptr;
}

/// End of a Modify operation: the objects take their new shape (placed as it is:
/// placement reset; a primitive becomes a plain shape of the result's kind).
void MainWindow::applyInPlace() {
    clearOpResult();
    for (const auto& [part, shape] : myInPlace) {
        Part* p = part;
        const TopoDS_Shape result = shape;
        refreshGeometry(p, [p, result] {
            p->placement = gp_Trsf();
            p->kind = kindFor(result);
            p->sourceFile.clear();
            p->setShape(result);
        });
    }
    for (Part* gone : myInPlaceDeleted)
        for (QTreeWidgetItem* it : partItems())
            if (partOf(it) == gone) {
                removePartItem(it);
                break;
            }
    myInPlaceDeleted.clear();
    updateVisibility();
    setModified(true);
}

void MainWindow::clearOpResult() {
    if (!myOpResult) return;
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& obj : myOpResult->presentations())
        if (!obj.IsNull()) ctx->Remove(obj, Standard_False);
    myOpResult.reset();
    ctx->UpdateCurrentViewer();
}

void MainWindow::setOpResult(PrimKind kind, const QString& baseName, const TopoDS_Shape& shape,
                             const QStringList& inputs) {
    auto part = std::make_unique<Part>();
    part->kind = kind;
    part->color = defaultColor(kind);
    part->inputs = inputs;
    if (kind == PrimKind::Point && shape.ShapeType() == TopAbs_VERTEX) {  // a parametric point
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(shape));
        part->base = {p.X(), p.Y(), p.Z()};
        part->setShape(part->buildShape());
    } else {
        part->setShape(shape);
    }
    setOpResult(std::move(part), baseName);
}

/// The preview: displayed, not selectable (an operation never takes its own
/// result as an input), not in the tree.
void MainWindow::setOpResult(std::unique_ptr<Part> part, const QString& baseName) {
    const auto& ctx = myViewer->context();
    if (myOpResult) {  // reuse the presentations: no flicker
        part->ais = myOpResult->ais;
        part->edges = myOpResult->edges;
        part->vertices = myOpResult->vertices;
        part->junctions = myOpResult->junctions;
        part->wireEnds = myOpResult->wireEnds;
        myOpResult.reset();
    }
    myOpResult = std::move(part);
    myOpBaseName = baseName;
    updatePresentation(*myOpResult);
    tint(*myOpResult, true);  // in the preview color until the operation is validated
    if (ctx->IsDisplayed(myOpResult->ais))
        ctx->Redisplay(myOpResult->ais, Standard_False);
    else
        ctx->Display(myOpResult->ais, AIS_Shaded, -1, Standard_False);
    const bool withEdges = subShapesOf(myOpResult->shape, TopAbs_FACE).NbChildren() > 0;
    if (withEdges && ctx->IsDisplayed(myOpResult->edges))
        ctx->Redisplay(myOpResult->edges, Standard_False);
    else if (withEdges)
        ctx->Display(myOpResult->edges, AIS_WireFrame, -1, Standard_False);
    else if (ctx->IsDisplayed(myOpResult->edges))
        ctx->Erase(myOpResult->edges, Standard_False);
    ctx->UpdateCurrentViewer();
}

void MainWindow::commitOpResult() {
    if (!myOpResult) return;
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& obj : myOpResult->presentations())
        if (!obj.IsNull()) ctx->Remove(obj, Standard_False);
    std::unique_ptr<Part> part = std::move(myOpResult);
    part->ais.Nullify();  // new, selectable presentations
    part->edges.Nullify();
    part->vertices.Nullify();
    part->name = myOpBaseName.isEmpty()
                     ? QString("%1_%2").arg(prim::kindName(part->kind)).arg(++myCounters[part->kind])
                     : nextName(myOpBaseName);
    insertPart(std::move(part), targetCollection());
    updateVisibility();
    setModified(true);
}

// ---------------------------------------------------------------------------
// Operations: one OpPanel each (fields, tabs, values), result computed live
// ---------------------------------------------------------------------------

namespace {
gp_Pnt pointOf(const TopoDS_Shape& vertex) {
    return BRep_Tool::Pnt(TopoDS::Vertex(vertex));
}

/// Straight edge as a vector (first -> last vertex, in the edge's orientation).
bool edgeVector(const TopoDS_Shape& edge, gp_Pnt& start, gp_Vec& vector) {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) return false;
    if (BRepAdaptor_Curve(TopoDS::Edge(edge)).GetType() != GeomAbs_Line) return false;
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(TopoDS::Edge(edge), v1, v2, Standard_True);
    start = BRep_Tool::Pnt(v1);
    vector = gp_Vec(start, BRep_Tool::Pnt(v2));
    return vector.Magnitude() > 1e-9;
}

/// One result, or several in a compound.
TopoDS_Shape oneOrCompound(const std::vector<TopoDS_Shape>& shapes) {
    if (shapes.size() == 1) return shapes.front();
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const TopoDS_Shape& s : shapes) builder.Add(compound, s);
    return compound;
}
}  // namespace

void MainWindow::startOp(Op op) {
    finishOperation();  // another operation starts
    const TopAbs_ShapeEnum selectedType = selectedInputType();
    using F = OpPanel::FieldSpec;
    using K = OpPanel::FieldKind;
    const TopAbs_ShapeEnum userMode = OperationPanel::kUserSelectionMode;
    // The shapes an operation processes (common to its tabs, kept by Ctrl+Z).
    auto shapesField = [userMode](const QString& placeholder) {
        return F{"shapes", "Shapes", placeholder, K::Set, {}, userMode, true};
    };
    const F pointsList{"points", "Points", "click points (in order)", K::List, {TopAbs_VERTEX},
                       TopAbs_VERTEX};
    const F edgesList{"edges", "Edges", "click edges", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                      TopAbs_EDGE};
    auto single = [](const QString& name, const QString& label, const QString& placeholder,
                     TopAbs_ShapeEnum type) {
        return F{name, label, placeholder, K::Single, {type}, type};
    };
    // Vector tabs shared by extrusion and translation.
    auto vectorTabs = [&](OpPanel* p) {
        const int components = p->addTab("Components");
        p->addNumber(components, "dx", "DX", 0, -1e6, 1e6, 3, 1);
        p->addNumber(components, "dy", "DY", 0, -1e6, 1e6, 3, 1);
        p->addNumber(components, "dz", "DZ", 0, -1e6, 1e6, 3, 1);
        const int vector = p->addTab("Vector");
        p->addField(vector, single("vector", "Vector", "click a straight edge", TopAbs_EDGE));
        p->addNumber(vector, "distance", "Distance (0: its length)", 0, -1e6, 1e6, 3, 1);
        const int points = p->addTab("Two points");
        p->addField(points, single("from", "From", "click a point", TopAbs_VERTEX));
        p->addField(points, single("to", "To", "click a point", TopAbs_VERTEX));
    };

    static const std::map<Op, QString> titles = {
        {Op::Point, "New point"},       {Op::Edge, "New edge"},       {Op::Wire, "New wire"},
        {Op::Face, "New face"},         {Op::Shell, "New shell"},     {Op::Solid, "New solid"},
        {Op::Compound, "New compound"}, {Op::Block, "New block"},     {Op::Filling, "New filling"},
        {Op::Revolution, "Revolution"}, {Op::Extrusion, "Extrusion"}, {Op::Translation, "Translation"},
        {Op::Rotation, "Rotation"},     {Op::Duplicate, "Duplicate"}, {Op::Scale, "Scale"},
        {Op::Split, "Split"},           {Op::Fuse, "Fuse"},           {Op::Common, "Common"},
        {Op::Cut, "Cut"}, {Op::RemoveSubShapes, "Remove sub-shapes"},
        {Op::AddSubShapes, "Add sub-shapes"}};
    auto* p = new OpPanel(titles.at(op), [this] {
        std::vector<std::pair<TopoDS_Shape, QString>> inputs;
        for (const SubShape& s : selectionInOrder()) inputs.emplace_back(s.shape, s.name);
        return inputs;
    });
    switch (op) {
        case Op::Point: {
            const int coords = p->addTab("Coordinates");
            p->addNumber(coords, "x", "X", 0, -1e6, 1e6, 3, 1);
            p->addNumber(coords, "y", "Y", 0, -1e6, 1e6, 3, 1);
            p->addNumber(coords, "z", "Z", 0, -1e6, 1e6, 3, 1);
            const int onEdge = p->addTab("On edge");
            p->addField(onEdge, single("edge", "Edge", "click an edge", TopAbs_EDGE));
            p->addNumber(onEdge, "position", "Position (0..1)", 0.5, 0, 1, 4, 0.05);
            const int onFace = p->addTab("On face");
            p->addField(onFace, single("face", "Face", "click a face", TopAbs_FACE));
            p->addNumber(onFace, "u", "U (0..1)", 0.5, 0, 1, 4, 0.05);
            p->addNumber(onFace, "v", "V (0..1)", 0.5, 0, 1, 4, 0.05);
            break;
        }
        case Op::Edge: {
            p->addField(p->addTab("Points"), pointsList);
            const int fromFace = p->addTab("From face");
            p->addField(fromFace, single("face", "Face", "click a face", TopAbs_FACE));
            p->addChoice(fromFace, "iso", "Iso-line", {"U constant", "V constant"});
            p->addNumber(fromFace, "position", "Position (0..1)", 0.5, 0, 1, 4, 0.05);
            break;
        }
        case Op::Wire: {
            p->addField(p->addTab("Edges"), edgesList);
            const int points = p->addTab("Points");
            p->addField(points, pointsList);
            p->addOption(points, "closed", "Closed (back to the first point)");
            break;
        }
        case Op::Face:
            p->addField(p->addTab("Edges"), edgesList);
            p->addField(p->addTab("Points"), pointsList);
            break;
        case Op::Shell:
        case Op::Solid:
            p->addField(-1, {"faces", "Faces", "click faces", K::List, {TopAbs_FACE, TopAbs_SHELL},
                             TopAbs_FACE});
            break;
        case Op::Compound:
            p->addField(-1, {"shapes", "Shapes", "click the shapes", K::List, {}, userMode, true});
            break;
        case Op::Block:
            p->addField(-1, single("bottom", "Bottom", "click a quadrangular face", TopAbs_FACE));
            p->addField(-1, single("top", "Top", "click the facing quadrangle", TopAbs_FACE));
            break;
        case Op::Filling:
            p->addField(p->addTab("Edges"), {"edges", "Profiles", "click edges (in order)", K::List,
                                             {TopAbs_EDGE}, TopAbs_EDGE});
            p->addField(p->addTab("Wires"), {"wires", "Profiles", "click wires (in order)", K::List,
                                             {TopAbs_WIRE}, TopAbs_SHAPE});
            p->addOption(-1, "broken",
                         "A surface between each pair of profiles (otherwise one surface "
                         "through all of them)");
            break;
        case Op::Revolution:
            p->addField(-1, shapesField("click the shapes to revolve"));
            p->addField(-1, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
            p->addNumber(-1, "angle", "Angle (°)", 0, -360, 360, 3, 1);  // wheel: 1°, Ctrl: 10°
            p->addOption(-1, "bothSides", "Both sides");
            break;
        case Op::Extrusion:
            p->addField(-1, shapesField("click the shapes to extrude"));
            p->addOption(-1, "bothSides", "Both sides");
            vectorTabs(p);
            break;
        case Op::Split:
            p->addField(-1, {"shapes", "Shapes", "click the objects to split", K::Set, {},
                             TopAbs_SHAPE, true});
            p->addField(-1, {"tools", "Tools", "click the cutting shapes", K::Set, {}, userMode});
            break;
        case Op::RemoveSubShapes: {
            F removed{"subShapes", "Sub-shapes", "click the sub-shapes to remove (keys 1-4)", K::Set,
                      {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_WIRE, TopAbs_FACE, TopAbs_SHELL, TopAbs_SOLID},
                      userMode};
            removed.explode = false;
            p->addField(-1, removed);
            break;
        }
        case Op::AddSubShapes: {
            p->addField(-1, {"object", "Object", "click the object to add to", K::Single, {},
                             TopAbs_SHAPE});  // any whole object
            F added{"added", "Add", "click the shapes to add", K::Set, {}, userMode};
            added.explode = false;
            p->addField(-1, added);
            p->addOption(-1, "removeOriginals",
                         "Remove the added shapes from where they were (a moved object is deleted)",
                         true);
            break;
        }
        case Op::Fuse:
        case Op::Common:
            p->addField(-1, {"shapes", "Shapes", "click two shapes or more", K::Set, {}, userMode, true});
            break;
        case Op::Cut:
            p->addField(-1, shapesField("click the shapes to cut"));
            p->addField(-1, {"tools", "Tools", "click the shapes to remove", K::Set, {}, userMode});
            break;
        case Op::Scale: {
            p->addField(-1, {"shapes", "Shapes", "click the objects to scale", K::Set, {},
                             TopAbs_SHAPE, true});
            p->addField(-1, single("center", "Center", "click the center point", TopAbs_VERTEX));
            const int uniform = p->addTab("Factor");
            p->addNumber(uniform, "factor", "Factor", 1, -1e6, 1e6, 4, 0.1);
            const int xyz = p->addTab("X, Y, Z");
            p->addNumber(xyz, "fx", "Factor X", 1, -1e6, 1e6, 4, 0.1);
            p->addNumber(xyz, "fy", "Factor Y", 1, -1e6, 1e6, 4, 0.1);
            p->addNumber(xyz, "fz", "Factor Z", 1, -1e6, 1e6, 4, 0.1);
            const int along = p->addTab("Along an axis");
            p->addField(along, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
            p->addNumber(along, "axisFactor", "Factor", 1, -1e6, 1e6, 4, 0.1);
            break;
        }
        case Op::Translation:
            p->addField(-1, shapesField("click the shapes to move"));
            vectorTabs(p);
            break;
        case Op::Rotation: {
            p->addField(-1, shapesField("click the shapes to rotate"));
            const int axis = p->addTab("Axis");
            p->addField(axis, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
            p->addNumber(axis, "axisAngle", "Angle (°)", 0, -360, 360, 3, 1);
            const int typed = p->addTab("Point + direction");
            p->addField(typed, single("point", "Point", "click a point", TopAbs_VERTEX));
            p->addNumber(typed, "dirX", "DX", 0, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirY", "DY", 0, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirZ", "DZ", 1, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirAngle", "Angle (°)", 0, -360, 360, 3, 1);
            break;
        }
        case Op::Duplicate:
            p->addField(-1, shapesField("click the shapes to duplicate"));
            break;
    }
    p->finish();
    myOp = op;
    myOpPanel = p;
    myTransformDelta = gp_Trsf();
    myTransformed.clear();
    connect(p, &OpPanel::changed, this, &MainWindow::updateOp);
    openOperationPanel(p, selectedType);
    updateOp();  // status (what to click), preview
}

/// Recomputes the result of the operation from the panel's inputs and values.
void MainWindow::updateOp() {
    OpPanel* p = myOpPanel;
    if (!p) return;
    myInPlace.clear();
    myInPlaceDeleted.clear();
    if (myOp == Op::Translation || myOp == Op::Rotation) {
        updateTransformOp();
        return;
    }
    const int tab = p->currentTab();
    QString need, error, baseName;
    QStringList extra;
    TopoDS_Shape shape;
    PrimKind kind = PrimKind::Compound;
    std::unique_ptr<Part> custom;  // results that are not plain shapes (point, duplicate)
    auto pointsOf = [](const std::vector<TopoDS_Shape>& vertices) {
        std::vector<gp_Pnt> pts;
        for (const TopoDS_Shape& v : vertices) pts.push_back(pointOf(v));
        return pts;
    };
    // The same operation on each source shape: one result, or a compound.
    auto eachSource = [&](const std::function<TopoDS_Shape(const TopoDS_Shape&)>& make) {
        std::vector<TopoDS_Shape> results;
        for (const TopoDS_Shape& src : p->shapes("shapes")) {
            results.push_back(make(src));
            if (results.back().IsNull()) return TopoDS_Shape();
        }
        return oneOrCompound(results);
    };

    switch (myOp) {
        case Op::Point: {
            gp_Pnt point;
            bool ok = false;
            if (tab == 0) {
                point.SetCoord(p->number("x"), p->number("y"), p->number("z"));
                ok = true;
            } else if (tab == 1) {
                if (p->shape("edge").IsNull()) need = "Click an edge.";
                else ok = build::pointOnEdge(p->shape("edge"), p->number("position"), point);
                extra << QString("(at %1)").arg(p->number("position"));
            } else {
                if (p->shape("face").IsNull()) need = "Click a face.";
                else ok = build::pointOnFace(p->shape("face"), p->number("u"), p->number("v"), point);
                extra << QString("(at u=%1 v=%2)").arg(p->number("u")).arg(p->number("v"));
            }
            if (ok) {
                custom = std::make_unique<Part>();
                custom->kind = PrimKind::Point;
                custom->color = defaultColor(PrimKind::Point);
                custom->base = {point.X(), point.Y(), point.Z()};
                custom->setShape(custom->buildShape());
            }
            break;
        }
        case Op::Edge:
            kind = PrimKind::Edge;
            if (tab == 1) {  // iso-line of a face
                const bool uConstant = p->choice("iso") == 0;
                const double t = p->number("position");
                extra << QString("(%1 = %2)").arg(uConstant ? "U" : "V").arg(t);
                if (p->shape("face").IsNull()) need = "Click a face.";
                else shape = build::isoLine(p->shape("face"), !uConstant, t, &error);
            } else if (p->shapes("points").size() < 2) {
                need = "Click two points (a segment) or more (a spline).";
            } else {
                shape = build::make(kind, p->shapes("points"), &error);
            }
            break;
        case Op::Wire:
            kind = PrimKind::Wire;
            if (tab == 0) {
                if (p->shapes("edges").empty()) need = "Click connected edges, in any order.";
                else shape = build::make(kind, p->shapes("edges"), &error);
            } else {
                const bool closed = p->option("closed");
                if (closed) extra << "(closed)";
                if (p->shapes("points").size() < 2) need = "Click two points or more (a polyline).";
                else shape = build::polyline(pointsOf(p->shapes("points")), closed, &error);
            }
            break;
        case Op::Face:
            kind = PrimKind::Face;
            if (tab == 0 && p->shapes("edges").empty())
                need = "Click edges forming a closed planar contour.";
            else if (tab == 1 && p->shapes("points").size() < 3)
                need = "Click three points or more (in order).";
            else
                shape = build::make(kind, p->shapes(tab == 0 ? "edges" : "points"), &error);
            break;
        case Op::Shell:
        case Op::Solid:
            kind = myOp == Op::Shell ? PrimKind::Shell : PrimKind::Solid;
            if (p->shapes("faces").empty()) need = "Click faces.";
            else shape = build::make(kind, p->shapes("faces"), &error);
            break;
        case Op::Compound:
            if (p->shapes("shapes").empty()) need = "Click the shapes.";
            else shape = build::make(PrimKind::Compound, p->shapes("shapes"), &error);
            break;
        case Op::Block:
            kind = PrimKind::Solid;
            baseName = "Block";
            if (p->shape("bottom").IsNull()) need = "Click the bottom face (a quadrangle).";
            else if (p->shape("top").IsNull()) need = "Click the top face (a quadrangle).";
            else shape = build::block(p->shape("bottom"), p->shape("top"), &error);
            break;
        case Op::Filling: {
            baseName = "Filling";
            const bool broken = p->option("broken");
            extra << (broken ? "(broken at each profile)" : "(smooth)");
            const auto profiles = p->shapes(tab == 0 ? "edges" : "wires");
            if (profiles.size() < 2) need = "Click two profiles or more, in order.";
            else shape = build::filling(profiles, !broken, &error);
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Revolution: {
            baseName = "Revolution";
            const double angle = p->number("angle");
            extra << QString("(%1°)").arg(angle);
            if (p->shapes("shapes").empty()) need = "Click the shapes to revolve.";
            else if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
            else if (std::abs(angle) < 1e-9) need = "Set the angle.";
            else
                shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::revolution(src, p->shape("axis"), angle, &error,
                                             p->option("bothSides"));
                });
            if (p->option("bothSides")) extra << "(both sides)";
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Extrusion: {
            baseName = "Extrusion";
            gp_Vec vector(0, 0, 0);
            if (tab == 0) {
                vector.SetCoord(p->number("dx"), p->number("dy"), p->number("dz"));
                if (vector.Magnitude() < 1e-9) need = "Set the components.";
            } else if (tab == 1) {
                gp_Pnt start;
                if (p->shape("vector").IsNull()) need = "Click the vector (a straight edge).";
                else if (!edgeVector(p->shape("vector"), start, vector))
                    error = "The vector must be a straight edge.";
                else if (p->number("distance") != 0)
                    vector = vector.Normalized() * p->number("distance");
            } else {
                if (p->shape("from").IsNull()) need = "Click the start point.";
                else if (p->shape("to").IsNull()) need = "Click the end point.";
                else vector = gp_Vec(pointOf(p->shape("from")), pointOf(p->shape("to")));
            }
            if (p->shapes("shapes").empty()) need = "Click the shapes to extrude.";
            if (need.isEmpty() && error.isEmpty()) {
                extra << QString("(vector %1, %2, %3)").arg(vector.X()).arg(vector.Y()).arg(vector.Z());
                shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::extrusion(src, vector, &error, p->option("bothSides"));
                });
                if (p->option("bothSides")) extra << "(both sides)";
            }
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Scale: {
            baseName = "Scale";
            if (p->shapes("shapes").empty()) need = "Click the objects to scale.";
            else if (p->shape("center").IsNull()) need = "Click the center point.";
            if (!need.isEmpty()) break;
            const gp_Pnt center = pointOf(p->shape("center"));
            if (tab == 0) {
                const double f = p->number("factor");
                extra << QString("(factor %1)").arg(f);
                if (f == 1) need = "Set the factor.";
                else shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::scale(src, center, f, f, f, &error);
                });
            } else if (tab == 1) {
                const double fx = p->number("fx"), fy = p->number("fy"), fz = p->number("fz");
                extra << QString("(factors %1, %2, %3)").arg(fx).arg(fy).arg(fz);
                if (fx == 1 && fy == 1 && fz == 1) need = "Set the factors.";
                else shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::scale(src, center, fx, fy, fz, &error);
                });
            } else {
                const double f = p->number("axisFactor");
                extra << QString("(factor %1 along the axis)").arg(f);
                gp_Pnt start;
                gp_Vec direction;
                if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
                else if (!edgeVector(p->shape("axis"), start, direction))
                    error = "The axis must be a straight edge.";
                else if (f == 1) need = "Set the factor.";
                else shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::scaleAlong(src, center, gp_Dir(direction), f, &error);
                });
            }
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::RemoveSubShapes: {
            // Grouped by object: each object loses its own sub-shapes.
            const auto removed = p->shapes("subShapes");
            if (removed.empty()) {
                need = "Click the sub-shapes to remove (keys 1-4: vertices, edges, faces, solids).";
                break;
            }
            std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byPart;
            for (const TopoDS_Shape& sub : removed) {
                Part* owner = nullptr;
                for (const auto& up : myParts) {
                    TopTools_IndexedMapOfShape subs;
                    TopExp::MapShapes(up->shape, sub.ShapeType(), subs);
                    if (subs.Contains(sub)) owner = up.get();
                }
                if (!owner) continue;
                auto it = std::find_if(byPart.begin(), byPart.end(),
                                       [owner](const auto& e) { return e.first == owner; });
                if (it == byPart.end()) byPart.push_back({owner, {sub}});
                else it->second.push_back(sub);
            }
            std::vector<TopoDS_Shape> results;
            for (const auto& [part, subs] : byPart) {
                const TopoDS_Shape r = build::removeSubShapes(part->shape, subs, &error);
                if (r.IsNull()) {
                    myInPlace.clear();
                    results.clear();
                    break;
                }
                myInPlace.emplace_back(part, build::simplest(r));
                results.push_back(r);
            }
            if (!results.empty()) {
                shape = oneOrCompound(results);  // the preview
                kind = kindFor(shape);
            }
            break;
        }
        case Op::AddSubShapes: {
            Part* part = wholePartOf(p->shape("object"));
            if (!part) need = "Click the object to add to.";
            else if (p->shapes("added").empty()) need = "Click the shapes to add.";
            else shape = build::addSubShapes(part->shape, p->shapes("added"), &error);
            if (!shape.IsNull()) {
                myInPlace.emplace_back(part, build::simplest(shape));
                kind = kindFor(shape);
                // Moved rather than copied: whole objects are deleted, sub-shapes
                // removed from their objects (an object left empty is deleted).
                if (p->option("removeOriginals")) {
                    std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byOwner;
                    for (const TopoDS_Shape& a : p->shapes("added")) {
                        if (Part* whole = wholePartOf(a)) {
                            if (whole != part) myInPlaceDeleted.push_back(whole);
                            continue;
                        }
                        for (const auto& up : myParts) {
                            if (up.get() == part) continue;
                            TopTools_IndexedMapOfShape subs;
                            TopExp::MapShapes(up->shape, a.ShapeType(), subs);
                            if (!subs.Contains(a)) continue;
                            auto it = std::find_if(byOwner.begin(), byOwner.end(),
                                                   [&](const auto& e) { return e.first == up.get(); });
                            if (it == byOwner.end()) byOwner.push_back({up.get(), {a}});
                            else it->second.push_back(a);
                        }
                    }
                    for (const auto& [owner, subs] : byOwner) {
                        QString ignored;
                        const TopoDS_Shape rest = build::removeSubShapes(owner->shape, subs, &ignored);
                        if (rest.IsNull()) myInPlaceDeleted.push_back(owner);
                        else myInPlace.emplace_back(owner, build::simplest(rest));
                    }
                }
            }
            break;
        }
        case Op::Split: {
            if (p->shapes("shapes").empty()) need = "Click the objects to split.";
            else if (p->shapes("tools").empty()) need = "Click the cutting shapes (tools).";
            else shape = eachSource([&](const TopoDS_Shape& src) {
                return build::split(src, p->shapes("tools"), &error);
            });
            break;
        }
        case Op::Fuse:
        case Op::Common:
        case Op::Cut: {
            const auto op = myOp == Op::Fuse   ? build::BooleanOp::Fuse
                            : myOp == Op::Common ? build::BooleanOp::Common
                                                 : build::BooleanOp::Cut;
            baseName = myOp == Op::Fuse ? "Fuse" : myOp == Op::Common ? "Common" : "Cut";
            if (myOp != Op::Cut && p->shapes("shapes").size() < 2) need = "Click two shapes or more.";
            else if (myOp == Op::Cut && p->shapes("shapes").empty()) need = "Click the shapes to cut.";
            else if (myOp == Op::Cut && p->shapes("tools").empty()) need = "Click the tools.";
            else shape = build::boolean(op, p->shapes("shapes"), p->shapes("tools"), &error);
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Duplicate: {
            const auto sources = p->shapes("shapes");
            if (sources.empty()) {
                need = "Click the shapes to duplicate.";
                break;
            }
            // A single whole object keeps everything (kind, parameters, placement,
            // color); otherwise copies of the shapes, in a compound if several.
            Part* whole = nullptr;
            if (sources.size() == 1)
                for (const auto& up : myParts)
                    if (up->shape.IsSame(sources.front())) whole = up.get();
            if (whole) {
                custom = std::make_unique<Part>(*whole);
                custom->nullifyPresentations();
                custom->id = 0;
                custom->setShape(build::copy(whole->geometry));  // independent sub-shapes
            } else {
                std::vector<TopoDS_Shape> copies;
                for (const TopoDS_Shape& s : sources) copies.push_back(build::copy(s));
                shape = oneOrCompound(copies);
                kind = kindFor(shape);
            }
            break;
        }
        case Op::Translation:
        case Op::Rotation:
            break;
    }
    // Modify operations: each object gets its own new shape (on OK).
    if (myOp != Op::RemoveSubShapes && myOp != Op::AddSubShapes) myInPlace.clear();
    if (shape.IsNull()) {
        myInPlace.clear();
        myInPlaceDeleted.clear();
    }
    if ((myOp == Op::Scale || myOp == Op::Split) && !shape.IsNull()) {
        const auto sources = p->shapes("shapes");
        std::vector<TopoDS_Shape> results;
        if (sources.size() == 1) results = {shape};
        else for (TopoDS_Iterator it(shape); it.More(); it.Next()) results.push_back(it.Value());
        for (size_t i = 0; i < sources.size() && i < results.size(); ++i) {
            Part* part = wholePartOf(sources[i]);
            if (!part) {
                shape.Nullify();
                error = "Modify operations work on whole objects (the selection mode is set to "
                        "objects for the Shapes field).";
                break;
            }
            myInPlace.emplace_back(part, build::simplest(results[i]));
        }
        if (shape.IsNull()) myInPlace.clear();
    }
    if (custom) {
        p->setStatus(QString(), false);
        custom->inputs = p->inputNames() + extra;
        setOpResult(std::move(custom), QString());
        return;
    }
    if (shape.IsNull()) {
        p->setStatus(error.isEmpty() ? need : error, !error.isEmpty());
        clearOpResult();
        return;
    }
    p->setStatus(QString(), false);
    if (myOp != Op::Compound) {  // the simplest type (an explicit New compound stays one)
        const TopoDS_Shape simple = build::simplest(shape);
        if (!simple.IsSame(shape)) kind = kindFor(simple);
        shape = simple;
    }
    setOpResult(kind, baseName, shape, p->inputNames() + extra);
}

/// Translation / rotation: whole objects in "Shapes" are moved (live preview of
/// their presentations, placement written at the end); sub-shapes are copied
/// at the new position into a new object (a compound if several).
void MainWindow::updateTransformOp() {
    OpPanel* p = myOpPanel;
    const int tab = p->currentTab();
    QString need, error;
    gp_Trsf trsf;
    if (myOp == Op::Translation) {
        gp_Vec vector(0, 0, 0);
        if (tab == 0) {
            vector.SetCoord(p->number("dx"), p->number("dy"), p->number("dz"));
            if (vector.Magnitude() < 1e-12) need = "Set the components.";
        } else if (tab == 1) {
            gp_Pnt start;
            if (p->shape("vector").IsNull()) need = "Click the vector (a straight edge).";
            else if (!edgeVector(p->shape("vector"), start, vector))
                error = "The vector must be a straight edge.";
            else if (p->number("distance") != 0)
                vector = vector.Normalized() * p->number("distance");
        } else {
            if (p->shape("from").IsNull()) need = "Click the start point.";
            else if (p->shape("to").IsNull()) need = "Click the end point.";
            else vector = gp_Vec(pointOf(p->shape("from")), pointOf(p->shape("to")));
        }
        if (need.isEmpty() && error.isEmpty()) trsf.SetTranslation(vector);
    } else {
        gp_Pnt origin;
        gp_Vec direction;
        double angle = 0;
        if (tab == 0) {
            angle = p->number("axisAngle");
            if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
            else if (!edgeVector(p->shape("axis"), origin, direction))
                error = "The axis must be a straight edge.";
        } else {
            angle = p->number("dirAngle");
            direction.SetCoord(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
            if (p->shape("point").IsNull()) need = "Click the point of the axis.";
            else origin = pointOf(p->shape("point"));
            if (direction.Magnitude() < 1e-12) error = "The direction is null.";
        }
        if (need.isEmpty() && error.isEmpty() && std::abs(angle) < 1e-12) need = "Set the angle.";
        if (need.isEmpty() && error.isEmpty())
            trsf.SetRotation(gp_Ax1(origin, gp_Dir(direction)), angle * M_PI / 180.0);
    }
    if (p->shapes("shapes").empty())
        need = myOp == Op::Translation ? "Click the shapes to move." : "Click the shapes to rotate.";

    // Whole objects of "Shapes" are the moved objects; the others go back.
    std::vector<Part*> parts;
    std::vector<TopoDS_Shape> subShapes;
    for (const TopoDS_Shape& s : p->shapes("shapes")) {
        Part* whole = nullptr;
        for (const auto& up : myParts)
            if (up->shape.IsSame(s)) whole = up.get();
        if (whole) parts.push_back(whole);
        else subShapes.push_back(s);
    }
    const auto& ctx = myViewer->context();
    for (auto it = myTransformed.begin(); it != myTransformed.end();) {
        if (std::find(parts.begin(), parts.end(), it->first) == parts.end()) {
            setTinted(it->first, false);
            for (const Handle(AIS_Shape)& obj : it->first->presentations())
                ctx->ResetLocation(obj);
            it = myTransformed.erase(it);
        } else {
            ++it;
        }
    }
    for (Part* part : parts)
        if (std::none_of(myTransformed.begin(), myTransformed.end(),
                         [part](const auto& t) { return t.first == part; }))
            myTransformed.emplace_back(part, part->placement);
    previewTransform(trsf);  // identity while something is missing

    if (!need.isEmpty() || !error.isEmpty() || subShapes.empty()) {
        clearOpResult();
    } else {
        std::vector<TopoDS_Shape> moved;
        for (const TopoDS_Shape& s : subShapes)
            moved.push_back(BRepBuilderAPI_Transform(s, trsf, Standard_True).Shape());
        const TopoDS_Shape result = oneOrCompound(moved);
        setOpResult(kindFor(result), myOp == Op::Translation ? "Translation" : "Rotation", result,
                    p->inputNames());
    }
    p->setStatus(error.isEmpty() ? need : error, !error.isEmpty());
}

PrimKind MainWindow::kindFor(const TopoDS_Shape& shape) {
    switch (shape.ShapeType()) {
        case TopAbs_VERTEX: return PrimKind::Point;
        case TopAbs_EDGE: return PrimKind::Edge;
        case TopAbs_WIRE: return PrimKind::Wire;
        case TopAbs_FACE: return PrimKind::Face;
        case TopAbs_SHELL: return PrimKind::Shell;
        case TopAbs_SOLID: return PrimKind::Solid;
        default: return PrimKind::Compound;
    }
}

/// Deferred: Qt restores a tree selection changed from within its own selection
/// signal (and while the mouse button is down), so the selection is emptied once
/// the current event is over, if the same operation is still open.
void MainWindow::clearSelectionQuietly() {
    QTimer::singleShot(0, this, [this, panel = QPointer<OperationPanel>(myPanel)] {
        if (!panel || panel != myPanel) return;
        clearSelectionNow();
    });
}

void MainWindow::clearSelectionNow() {
    mySyncing = true;
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
    }
    myViewer->context()->ClearSelected(Standard_True);
    mySyncing = false;
}

/// Selected objects, a selected collection standing for all its objects (each
/// object once, in tree order).
std::vector<Part*> MainWindow::selectedObjects() const {
    std::vector<Part*> parts;
    for (QTreeWidgetItem* it : partItems()) {
        const bool selected = it->isSelected() || ancestorSelected(it);
        if (selected) parts.push_back(partOf(it));
    }
    return parts;
}

std::vector<Part*> MainWindow::selectedParts() const {
    std::vector<Part*> parts;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (Part* p = partOf(it)) parts.push_back(p);
    return parts;
}

void MainWindow::setDisplayMode(DisplayMode mode) {
    const auto parts = selectedObjects();
    for (Part* p : parts) p->display = mode;
    if (!parts.empty()) {
        updateVisibility();
        setModified(true);
    }
    updateDisplayActions();
}

/// Frames the selected objects (a collection: its objects) and sub-shapes.
void MainWindow::fitSelection() {
    Bnd_Box box;
    for (const Part* p : selectedObjects())
        if (p->visible) BRepBndLib::Add(p->shape, box);
    for (const SubShape& s : selectedSubShapes()) BRepBndLib::Add(s.shape, box);
    myViewer->fitBox(box);
}

/// Pressed buttons = display modes of the selected objects. Actions working on
/// the selected objects are disabled when nothing is selected.
void MainWindow::updateDisplayActions() {
    const auto parts = selectedObjects();
    for (QAction* a : mySelectionActions) a->setEnabled(!parts.empty());
    if (myFitSelectionAct)  // objects or sub-shapes (edges, faces...)
        myFitSelectionAct->setEnabled(!parts.empty() || !selectedSubShapes().empty());
    for (auto& [mode, action] : myDisplayActions) {
        const DisplayMode m = mode;
        action->setEnabled(!parts.empty());
        action->setChecked(std::any_of(parts.begin(), parts.end(),
                                       [m](const Part* p) { return p->display == m; }));
    }
}

void MainWindow::onItemChanged(QTreeWidgetItem* item, int column) {
    if (column == kColName) {
        if (Part* p = partOf(item)) {
            p->name = item->text(kColName);
            refreshProperties();
        }
    }
    setModified(true);
}

// ---------------------------------------------------------------------------
// Study files
// ---------------------------------------------------------------------------

void MainWindow::setModified(bool modified) {
    if (myLoading) return;
    myModified = modified;
    setWindowModified(modified);
    if (modified) noteChange();  // a step for undo
}

void MainWindow::updateTitle() {
    const QString name = myStudyPath.isEmpty() ? "Untitled" : QFileInfo(myStudyPath).fileName();
    QString title = name + "[*] - Cadeos";
    if (!myDevStudyPath.isEmpty()) title += "  [development mode]";
    setWindowTitle(title);
    setWindowModified(myModified);
}

bool MainWindow::maybeSave() {
    if (!myModified) return true;
    const auto answer = QMessageBox::warning(
        this, "Cadeos", "The study has unsaved changes. Save them?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) return saveStudy();
    return answer == QMessageBox::Discard;
}

void MainWindow::newStudy() {
    if (!maybeSave()) return;
    clearScene();
    createBaseObjects();
    myStudyPath.clear();
    myModified = false;
    updateTitle();
    resetUndo();
    myViewer->setStandardView(V3d_XnegYnegZpos);
}

void MainWindow::openStudy() {
    if (!maybeSave()) return;
    const QString path = QFileDialog::getOpenFileName(this, "Open study", QString(),
                                                      study::kFileFilter);
    if (path.isEmpty()) return;
    QString error;
    if (!readStudy(path, nullptr, &error)) {
        QMessageBox::warning(this, "Open study", "Could not open\n" + path + "\n\n" + error);
        return;
    }
    myStudyPath = path;
    myModified = false;
    updateTitle();
}

bool MainWindow::saveStudy() {
    return myStudyPath.isEmpty() ? saveStudyAs() : saveStudyTo(myStudyPath);
}

bool MainWindow::saveStudyAs() {
    QString path = QFileDialog::getSaveFileName(
        this, "Save study as", myStudyPath.isEmpty() ? "untitled.cdos" : myStudyPath,
        study::kFileFilter);
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path += QString(".") + study::kSuffix;
    return saveStudyTo(path);
}

bool MainWindow::saveStudyTo(const QString& path) {
    finishOperation();  // save the final positions
    QString error;
    if (!writeStudy(path, QJsonObject(), &error)) {
        QMessageBox::warning(this, "Save study", "Could not save\n" + path + "\n\n" + error);
        return false;
    }
    myStudyPath = path;
    myModified = false;
    updateTitle();
    statusBar()->showMessage("Saved " + path, 5000);
    return true;
}

/// Writes the current scene to a study file. extraAppData is merged into the
/// application data (used by the development mode).
bool MainWindow::writeStudy(const QString& path, const QJsonObject& extraAppData, QString* error) {
    std::function<study::EntryToSave(QTreeWidgetItem*)> entryOf = [&](QTreeWidgetItem* it) {
        study::EntryToSave e;
        if (const Part* p = partOf(it)) {
            e.part = p;
            return e;
        }
        e.collection = it->text(kColName);
        e.collectionVisible = isCollectionVisible(it);
        e.collectionSelectable = isCollectionSelectable(it);
        for (int j = 0; j < it->childCount(); ++j) e.children.push_back(entryOf(it->child(j)));
        return e;
    };
    std::vector<study::EntryToSave> entries;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) entries.push_back(entryOf(myTree->topLevelItem(i)));
    // The target collection: its path of indices from the root.
    QJsonArray activePath;
    for (QTreeWidgetItem* c = myActiveCollection; c; c = c->parent())
        activePath.prepend(c->parent() ? c->parent()->indexOfChild(c) : myTree->indexOfTopLevelItem(c));

    study::Content content;
    content.view = myViewer->cameraState();
    QJsonObject counters;
    for (const auto& [kind, n] : myCounters) counters[prim::kindId(kind)] = n;
    content.app["counters"] = counters;
    QJsonObject names;
    for (const auto& [base, n] : myNameCounters) names[base] = n;
    content.app["nameCounters"] = names;
    content.app["collectionCounter"] = myCollectionCounter;
    content.app["activeCollection"] = activePath;  // indices from the root; empty: none
    for (auto it = extraAppData.begin(); it != extraAppData.end(); ++it)
        content.app[it.key()] = it.value();

    return study::save(path, entries, content, error);
}

/// Replaces the current scene with the content of a study file.
/// On failure the current scene is left untouched.
bool MainWindow::readStudy(const QString& path, QJsonObject* appData, QString* error) {
    std::vector<study::LoadedEntry> entries;
    study::Content content;
    if (!study::load(path, entries, content, error)) return false;

    myLoading = true;
    clearScene();
    std::function<void(study::LoadedEntry&, QTreeWidgetItem*)> add = [&](study::LoadedEntry& entry,
                                                                         QTreeWidgetItem* parent) {
        if (entry.part) {
            insertPart(std::move(entry.part), parent);
            return;
        }
        QTreeWidgetItem* item = addCollection(entry.collection, entry.collectionVisible,
                                              entry.collectionSelectable, parent);
        for (auto& child : entry.children) add(child, item);
    };
    for (auto& entry : entries) add(entry, nullptr);
    // Target collection: a path of indices (older files: a top-level index).
    const QJsonValue active = content.app["activeCollection"];
    QJsonArray activePath = active.isArray() ? active.toArray() : QJsonArray();
    if (!active.isArray() && active.toInt(-1) >= 0) activePath.append(active.toInt());
    QTreeWidgetItem* target = nullptr;
    for (int k = 0; k < activePath.size(); ++k) {
        const int index = activePath[k].toInt();
        target = k == 0 ? myTree->topLevelItem(index) : (target ? target->child(index) : nullptr);
    }
    if (target && isCollection(target)) setActiveCollection(target);
    const QJsonObject counters = content.app["counters"].toObject();
    for (auto it = counters.begin(); it != counters.end(); ++it) {
        PrimKind kind;
        if (prim::kindFromId(it.key(), kind)) myCounters[kind] = it.value().toInt();
    }
    const QJsonObject names = content.app["nameCounters"].toObject();
    for (auto it = names.begin(); it != names.end(); ++it) myNameCounters[it.key()] = it.value().toInt();
    myCollectionCounter =
        std::max(myCollectionCounter, content.app["collectionCounter"].toInt());
    updateVisibility();
    myTree->clearSelection();
    myLoading = false;

    // Restore the camera once the window has its final size.
    const QJsonObject view = content.view;
    if (view.isEmpty())
        QTimer::singleShot(0, myViewer, &Viewer::fitAll);
    else
        QTimer::singleShot(0, myViewer, [this, view] { myViewer->setCameraState(view); });

    if (appData) *appData = content.app;
    resetUndo();
    return true;
}

// ---------------------------------------------------------------------------
// Window layout
// ---------------------------------------------------------------------------

void MainWindow::restoreLayout() {
    const auto s = openSettings();
    restoreGeometry(s->value("window/geometry").toByteArray());
    restoreState(s->value("window/state").toByteArray(), kLayoutVersion);
    myHoverAct->setChecked(s->value("view/hoverHighlight", true).toBool());
    setIconSize(s->value("view/iconSize", myIconSize).toInt());
    myViewer->setRotationZoneRatio(s->value("view/rotationZone", 0.45).toDouble());
    myViewer->setRotationZoneShown(s->value("view/showRotationZone", true).toBool());
    myViewer->setRotationZoneSquare(s->value("view/rotationZoneSquare", false).toBool());
    setIsoLines(s->value("view/isoLines", 1).toInt());
}

void MainWindow::setIsoLines(int count) {
    gIsoLines = std::clamp(count, 0, 20);
    const auto& ctx = myViewer->context();
    for (const auto& up : myParts) {
        applyAppearance(*up);
        ctx->Redisplay(up->ais, Standard_False);
    }
    ctx->UpdateCurrentViewer();
}

void MainWindow::setIconSize(int pixels) {
    myIconSize = std::clamp(pixels, 12, 64);
    for (QToolBar* bar : findChildren<QToolBar*>()) bar->setIconSize(QSize(myIconSize, myIconSize));
    scheduleLayoutSave();
}

/// Edit > Preferences: applied immediately, saved with the window layout.
void MainWindow::showPreferences() {
    QDialog dialog(this);
    dialog.setWindowTitle("Preferences");
    auto* form = new QFormLayout(&dialog);
    auto* iconSize = new QSpinBox;
    iconSize->setRange(12, 64);
    iconSize->setSingleStep(2);
    iconSize->setSuffix(" px");
    iconSize->setValue(myIconSize);
    connect(iconSize, &QSpinBox::valueChanged, this, &MainWindow::setIconSize);
    form->addRow("Toolbar icon size", iconSize);
    auto* zone = new QDoubleSpinBox;
    zone->setRange(0.05, 2.0);
    zone->setSingleStep(0.05);
    zone->setDecimals(2);
    zone->setValue(myViewer->rotationZoneRatio());
    zone->setToolTip("Radius of the circle beyond which rotations turn in the screen plane, as a "
                     "fraction of the half view size (default 0.45)");
    connect(zone, &QDoubleSpinBox::valueChanged, this, [this](double ratio) {
        myViewer->setRotationZoneRatio(ratio);
        scheduleLayoutSave();
    });
    form->addRow("Screen-plane rotation zone", zone);
    auto* shape = new QComboBox;
    shape->addItems({"Circle", "Square"});
    shape->setCurrentIndex(myViewer->rotationZoneSquare() ? 1 : 0);
    connect(shape, &QComboBox::currentIndexChanged, this, [this](int index) {
        myViewer->setRotationZoneSquare(index == 1);
        scheduleLayoutSave();
    });
    form->addRow("Rotation zone shape", shape);
    auto* showZone = new QCheckBox("Show the rotation zone circle during rotations");
    showZone->setChecked(myViewer->rotationZoneShown());
    connect(showZone, &QCheckBox::toggled, this, [this](bool on) {
        myViewer->setRotationZoneShown(on);
        scheduleLayoutSave();
    });
    form->addRow(QString(), showZone);
    auto* isos = new QSpinBox;
    isos->setRange(0, 20);
    isos->setValue(gIsoLines);
    isos->setToolTip("Isolines drawn on faces in wireframe, in each direction (0: none)");
    connect(isos, &QSpinBox::valueChanged, this, [this](int n) {
        setIsoLines(n);
        scheduleLayoutSave();
    });
    form->addRow("Isolines (wireframe)", isos);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
    form->addRow(buttons);
    dialog.exec();
}

void MainWindow::saveLayout() {
    const auto s = openSettings();
    s->setValue("window/geometry", saveGeometry());
    s->setValue("window/state", saveState(kLayoutVersion));  // toolbars and panels
    s->setValue("view/hoverHighlight", myHoverAct->isChecked());
    s->setValue("view/iconSize", myIconSize);
    s->setValue("view/rotationZone", myViewer->rotationZoneRatio());
    s->setValue("view/showRotationZone", myViewer->rotationZoneShown());
    s->setValue("view/rotationZoneSquare", myViewer->rotationZoneSquare());
    s->setValue("view/isoLines", gIsoLines);
    s->sync();
}

/// Saves shortly after the last change (moving a toolbar emits many events).
void MainWindow::scheduleLayoutSave() {
    if (myLayoutTimer) myLayoutTimer->start();
}

void MainWindow::watchLayoutChanges() {
    myLayoutTimer = new QTimer(this);
    myLayoutTimer->setSingleShot(true);
    myLayoutTimer->setInterval(300);
    connect(myLayoutTimer, &QTimer::timeout, this, &MainWindow::saveLayout);

    // Moving a toolbar within its area emits no signal, but moves the widget:
    // watch move/show/hide events of toolbars and panels.
    for (QToolBar* bar : findChildren<QToolBar*>()) {
        bar->installEventFilter(this);
        connect(bar, &QToolBar::topLevelChanged, this, &MainWindow::scheduleLayoutSave);
    }
    for (QDockWidget* dock : {myDock, myParamsDock}) {
        dock->installEventFilter(this);
        connect(dock, &QDockWidget::dockLocationChanged, this, &MainWindow::scheduleLayoutSave);
        connect(dock, &QDockWidget::topLevelChanged, this, &MainWindow::scheduleLayoutSave);
    }
    connect(myHoverAct, &QAction::toggled, this, &MainWindow::scheduleLayoutSave);
}

/// FPS-like navigation with the physical W A S D keys (by key code, so the same
/// keys on any layout). They take precedence over shortcuts on the same letters
/// (accepting ShortcutOverride keeps the shortcut from firing). Ignored while
/// typing in a text field, during a T movement (X / Y / Z), and with Ctrl / Alt.
bool MainWindow::handleNavigationKey(QEvent* event) {
    const QEvent::Type type = event->type();
    if (type != QEvent::ShortcutOverride && type != QEvent::KeyPress && type != QEvent::KeyRelease)
        return false;
    auto* key = static_cast<QKeyEvent*>(event);
    const int code = int(key->nativeScanCode());
    if (std::find(std::begin(kNavigationKeys), std::end(kNavigationKeys), code) ==
        std::end(kNavigationKeys))
        return false;
    if (type == QEvent::KeyRelease) {  // always, so that no key stays "held"
        if (key->isAutoRepeat()) return true;
        if (!myNavHeld.remove(code)) return false;
        if (myNavHeld.isEmpty()) {
            myNavTimer->stop();
            myViewer->setCameraLocked(false);
        }
        if (myNavShowingZone && (!myNavHeld.contains(kKeySpace) || myNavHeld.isEmpty())) {
            myViewer->setRotationZoneVisible(false);
            myNavShowingZone = false;
        }
        return true;
    }
    if (myGrabbing || QApplication::activeWindow() != this) return false;
    if (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    QWidget* focus = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus) ||
        qobject_cast<QTextEdit*>(focus) || qobject_cast<QPlainTextEdit*>(focus))
        return false;
    if (type == QEvent::ShortcutOverride) {
        event->accept();  // the key is ours: no shortcut
        return true;
    }
    if (!key->isAutoRepeat() && !myNavHeld.contains(code)) {
        myNavHeld.insert(code);
        // The mouse must not move the camera at the same time (both would
        // fight over it).
        myViewer->setCameraLocked(true);
        if (!myNavTimer->isActive()) {
            myNavClock.start();
            myNavOrbiting = false;
            myNavZooming = false;  // a new zoom takes the cursor position again
            myNavTimer->start();
        }
    }
    return true;
}

/// Continuous movement while keys are held, proportional to the elapsed time.
void MainWindow::navigationTick() {
    const double dt = std::min(0.1, myNavClock.nsecsElapsed() * 1e-9);
    myNavClock.restart();
    const bool fast = QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier;
    const double speed = fast ? kNavFastFactor : 1.0;
    // +1: the camera goes right (D), -1: left (A).
    const int side = (myNavHeld.contains(kKeyRight) ? 1 : 0) - (myNavHeld.contains(kKeyLeft) ? 1 : 0);
    const int zoom = (myNavHeld.contains(kKeyForward) ? 1 : 0) - (myNavHeld.contains(kKeyBackward) ? 1 : 0);
    const bool orbit = myNavHeld.contains(kKeySpace);
    // The rotation zone circle is shown while turning around the focus.
    const bool turning = orbit && (side != 0 || zoom != 0);
    if (turning != myNavShowingZone) {
        myViewer->setRotationZoneVisible(turning);
        myNavShowingZone = turning;
    }
    if (side == 0 && zoom == 0) return;

    // Without Space: A / D move the camera sideways, W / S zoom. With Space:
    // A / D turn around the focus (yaw), W / S tilt around it (pitch; W: up).
    // With the cursor in the zone where a mouse rotation turns in the screen
    // plane (far from the center), A / D turn in the screen plane (roll).
    double right = 0, yaw = 0, pitch = 0, roll = 0, factor = 1.0;
    if (orbit) {
        if (!myNavOrbiting) {  // same center as the mouse rotation, fixed during the orbit
            myNavOrbitCenter = myViewer->rotationCenter();
            myNavOrbiting = true;
        }
        const QPoint cursor = myViewer->mapFromGlobal(QCursor::pos());
        const bool inPlane =
            myViewer->rect().contains(cursor) && myViewer->inScreenPlaneRotationZone(cursor);
        if (inPlane)
            roll = -side * kNavOrbitSpeed * speed * dt;  // D: the view turns clockwise
        else
            yaw = side * kNavOrbitSpeed * speed * dt;
        pitch = zoom * kNavOrbitSpeed * speed * dt;
    } else {
        myNavOrbiting = false;
        right = side * kNavPanSpeed * speed * dt;
        if (zoom != 0) factor = std::pow(kNavZoomSpeed, zoom * speed * dt);
    }
    // Zoom towards the cursor (like the wheel), following it continuously. If
    // the zoom started with the cursor outside the 3D view, it goes straight on
    // for its whole duration (the cursor entering the view later would make
    // the zoom jump).
    const bool zooming = factor != 1.0;
    const QPoint cursor = myViewer->mapFromGlobal(QCursor::pos());
    if (zooming && !myNavZooming) myNavZoomFollowsCursor = myViewer->rect().contains(cursor);
    myNavZooming = zooming;
    myViewer->moveCamera(right, factor, yaw, pitch, roll, myNavOrbitCenter,
                         zooming && myNavZoomFollowsCursor ? std::optional<QPoint>(cursor)
                                                           : std::nullopt);
}

/// The navigation keys win over shortcuts on the letters they type in the
/// current layout: those shortcuts are removed from the actions (so that the
/// menus do not show unusable keys), and restored if the layout changes.
void MainWindow::updateNavigationShortcuts() {
    std::vector<int> codes(std::begin(kNavigationKeys), std::end(kNavigationKeys));
    codes.push_back(kKeyClick);
    const QSet<int> navLetters = keyboard::lettersOf(codes);  // letters typed by these keys
    for (QAction* action : findChildren<QAction*>()) {
        auto saved = myOriginalShortcuts.find(action);
        const QKeySequence original =
            saved != myOriginalShortcuts.end() ? saved->second : action->shortcut();
        if (original.count() != 1) continue;
        const QKeyCombination combo = original[0];
        if (combo.keyboardModifiers() != Qt::NoModifier) continue;
        if (saved == myOriginalShortcuts.end()) myOriginalShortcuts[action] = original;
        action->setShortcut(navLetters.contains(combo.key()) ? QKeySequence() : original);
    }
}

bool MainWindow::handleClickKey(QEvent* event) {
    const QEvent::Type type = event->type();
    if (type != QEvent::ShortcutOverride && type != QEvent::KeyPress && type != QEvent::KeyRelease)
        return false;
    auto* key = static_cast<QKeyEvent*>(event);
    if (int(key->nativeScanCode()) != kKeyClick) return false;
    const QPoint global = QCursor::pos();
    if (type == QEvent::KeyRelease) {
        if (!myClickTarget) return false;  // not pressed as a click (typed, or target gone)
        if (key->isAutoRepeat()) return true;
        QWidget* target = myClickTarget;
        myClickTarget = nullptr;
        QMouseEvent release(QEvent::MouseButtonRelease, target->mapFromGlobal(QPointF(global)),
                            QPointF(global), Qt::LeftButton, Qt::NoButton,
                            key->modifiers() & Qt::ShiftModifier);
        QApplication::sendEvent(target, &release);
        return true;
    }
    if (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    if (!QApplication::activeWindow()) return false;
    // Text fields where letters are typed: N is a letter there.
    QWidget* focus = QApplication::focusWidget();
    const bool inSpinBox = focus && (qobject_cast<QAbstractSpinBox*>(focus) ||
                                     qobject_cast<QAbstractSpinBox*>(focus->parentWidget()));
    if (!inSpinBox) {
        if (auto* line = qobject_cast<QLineEdit*>(focus); line && !line->isReadOnly()) return false;
        if (auto* text = qobject_cast<QTextEdit*>(focus); text && !text->isReadOnly()) return false;
        if (auto* plain = qobject_cast<QPlainTextEdit*>(focus); plain && !plain->isReadOnly())
            return false;
    }
    if (type == QEvent::ShortcutOverride) {
        event->accept();  // the key is ours: no shortcut, no typing
        return true;
    }
    if (key->isAutoRepeat() || myClickTarget) return true;  // already held
    QWidget* target = QApplication::widgetAt(global);
    if (!target) return true;
    // Two presses close in time and place: a double click (Qt's order: press,
    // release, double click, release).
    const bool doubleClick =
        myLastClickTime.isValid() &&
        myLastClickTime.elapsed() < QApplication::doubleClickInterval() &&
        myLastClickTarget == target && (global - myLastClickPos).manhattanLength() <= 4;
    myLastClickTime.start();
    myLastClickTarget = target;
    myLastClickPos = global;
    if (doubleClick) myLastClickTime.invalidate();  // a third press is a new click
    myClickTarget = target;
    // Qt only moves the focus on real clicks: like one, give it to the first
    // widget (the target or a parent) that takes the focus on a click.
    for (QWidget* w = target; w; w = w->parentWidget()) {
        if (w->isEnabled() && (w->focusPolicy() & Qt::ClickFocus)) {
            w->setFocus(Qt::MouseFocusReason);
            break;
        }
        if (w->isWindow()) break;
    }
    QMouseEvent press(doubleClick ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress,
                      target->mapFromGlobal(QPointF(global)), QPointF(global), Qt::LeftButton,
                      Qt::LeftButton, key->modifiers() & Qt::ShiftModifier);
    QApplication::sendEvent(target, &press);
    return true;
}

/// Numeric keypad: 1 / 3 / 7 / 0 = front / right / top / iso view, Ctrl = opposite
/// view. Ignored while typing in a text field (numbers can be typed on the keypad).
bool MainWindow::handleKeypadView(QKeyEvent* event) {
    if (!(event->modifiers() & Qt::KeypadModifier)) return false;
    if (QApplication::activeWindow() != this) return false;
    QWidget* focus = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus) ||
        qobject_cast<QTextEdit*>(focus) || qobject_cast<QPlainTextEdit*>(focus))
        return false;
    const Qt::KeyboardModifiers others =
        event->modifiers() & ~(Qt::KeypadModifier | Qt::ControlModifier);
    if (others != Qt::NoModifier) return false;
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    for (const KeypadView& v : myKeypadViews) {
        if ((event->key() == v.key || event->key() == v.keyNoLock) && ctrl == v.ctrl) {
            v.action->trigger();
            return true;
        }
    }
    return false;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    // Undo / redo also work while a numeric field has the focus: the field must
    // not take Ctrl+Z for its own text (it is then handled by the Edit actions).
    if (event->type() == QEvent::ShortcutOverride) {
        auto* key = static_cast<QKeyEvent*>(event);
        auto* widget = qobject_cast<QWidget*>(watched);
        const bool inSpinBox = widget && (qobject_cast<QAbstractSpinBox*>(widget) ||
                                          qobject_cast<QAbstractSpinBox*>(widget->parentWidget()));
        const QKeyCombination combo = key->keyCombination();
        const bool undoRedo = combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Z) ||
                              combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Y) ||
                              combo == QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier,
                                                       Qt::Key_Z);
        if (inSpinBox && undoRedo) {
            event->ignore();
            return true;
        }
    }
    if (myGrabbing && handleGrabEvent(watched, event)) return true;  // consumed
    // Return / Esc in a text field of the main window: the edit is done, the
    // focus goes back to the 3D view (so that N clicks again instead of typing).
    if (event->type() == QEvent::KeyPress) {
        const int k = static_cast<QKeyEvent*>(event)->key();
        auto* line = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        if ((k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Escape) && line &&
            !line->isReadOnly() && !qobject_cast<QAbstractSpinBox*>(line->parentWidget()) &&
            line->window() == this)
            QTimer::singleShot(0, this, [this] { myViewer->setFocus(Qt::OtherFocusReason); });
    }
    if (handleClickKey(event)) return true;
    if (handleNavigationKey(event)) return true;
    if (event->type() == QEvent::WindowActivate && watched == this)
        updateNavigationShortcuts();  // the keyboard layout may have changed meanwhile
    if (event->type() == QEvent::WindowDeactivate && watched == this) {
        myNavHeld.clear();  // keys released elsewhere would stay "held"
        myNavTimer->stop();
        myViewer->setCameraLocked(false);
    }
    if (myPanel && event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        finishOperation(false);  // Esc = Cancel
        return true;
    }
    if (event->type() == QEvent::KeyPress && handleKeypadView(static_cast<QKeyEvent*>(event)))
        return true;  // consumed
    // Physical keys 1..5 of the top row (X11 key codes 10..14, whatever the layout):
    // vertices / edges / faces / solids only, 5 = whole objects.
    if (event->type() == QEvent::KeyPress && QApplication::activeWindow() == this) {
        auto* key = static_cast<QKeyEvent*>(event);
        const quint32 code = key->nativeScanCode();
        QWidget* focus = QApplication::focusWidget();
        const bool typing = qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus) ||
                            qobject_cast<QTextEdit*>(focus) || qobject_cast<QPlainTextEdit*>(focus);
        const Qt::KeyboardModifiers mods = key->modifiers() & ~Qt::ShiftModifier;
        if (!typing && mods == Qt::NoModifier && code >= 10 && code <= 14 && !key->isAutoRepeat()) {
            static const TopAbs_ShapeEnum types[] = {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE, TopAbs_SOLID};
            setSubShapeTypes(code == 14 ? std::set<TopAbs_ShapeEnum>{}
                                        : std::set<TopAbs_ShapeEnum>{types[code - 10]});
            return true;
        }
    }
    // Layout changes: only the toolbars and the scene panel are watched (the
    // filter is installed on the application and sees every widget).
    const bool layoutWidget =
        watched == myDock || watched == myParamsDock || (qobject_cast<QToolBar*>(watched) &&
                              static_cast<QWidget*>(watched)->parentWidget() == this);
    if (!layoutWidget) return QMainWindow::eventFilter(watched, event);
    switch (event->type()) {
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Hide:
            scheduleLayoutSave();
            break;
        default:
            break;
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::moveEvent(QMoveEvent* event) {
    QMainWindow::moveEvent(event);
    scheduleLayoutSave();
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    scheduleLayoutSave();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    finishOperation();
    saveLayout();
    if (!myDevStudyPath.isEmpty()) {
        // Development mode: save the whole session, including the current
        // study path and its unsaved state, without asking.
        QJsonObject dev;
        dev["studyPath"] = myStudyPath;
        dev["modified"] = myModified;
        QString error;
        if (!writeStudy(myDevStudyPath, QJsonObject{{"dev", dev}}, &error))
            QMessageBox::warning(this, "Development mode",
                                 "Could not save the session to\n" + myDevStudyPath + "\n\n" +
                                     error);
        event->accept();
        return;
    }
    if (maybeSave())
        event->accept();
    else
        event->ignore();
}

// ---------------------------------------------------------------------------
// File: BREP import / export
// ---------------------------------------------------------------------------

void MainWindow::importShapes() {
    const QStringList files =
        QFileDialog::getOpenFileNames(this, "Import", QString(), shapeio::importFilter());
    if (files.isEmpty()) return;
    finishOperation();

    QStringList failed;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString& file : files) {
        std::vector<shapeio::Item> items;
        bool assembly = false;
        QString error;
        if (!shapeio::readItems(file, items, assembly, &error)) {
            failed << QFileInfo(file).fileName() + ": " + error;
            continue;
        }
        const QString base = QFileInfo(file).completeBaseName();
        auto makePart = [&](const shapeio::Item& item, const QString& fallbackName) {
            auto part = std::make_unique<Part>();
            part->kind = PrimKind::Imported;
            part->name = item.name.isEmpty() ? fallbackName : item.name;
            part->color = item.hasColor ? item.color : defaultColor(PrimKind::Imported);
            part->setShape(item.shape);
            part->sourceFile = file;
            return part;
        };
        if (!assembly) {  // one object, in the active collection
            auto part = makePart(items.front(), base);
            const Quantity_Color color = part->color;
            addPart(std::move(part));
            myParts.back()->color = color;  // keep the file's color (addPart sets the default)
            recolor(myParts.back().get());
            continue;
        }
        // An assembly: a collection named after the file, one object per part,
        // one sub-collection per sub-assembly (any depth).
        QTreeWidgetItem* coll = addCollection(base);
        std::map<QString, QTreeWidgetItem*> subs;  // path of keys -> collection
        int index = 0;
        for (const shapeio::Item& item : items) {
            QTreeWidgetItem* parent = coll;
            QString key;
            for (const auto& [name, id] : item.assemblies) {
                key += "/" + id;
                auto found = subs.find(key);
                if (found == subs.end())
                    found = subs.emplace(key, addCollection(name.isEmpty() ? QString("Assembly") : name,
                                                            true, true, parent)).first;
                parent = found->second;
            }
            insertPart(makePart(item, QString("%1_%2").arg(base).arg(++index)), parent);
        }
        coll->setExpanded(true);
    }
    updateVisibility();
    setModified(true);
    QApplication::restoreOverrideCursor();
    myViewer->fitAll();
    if (!failed.isEmpty())
        QMessageBox::warning(this, "Import", "Could not import:\n" + failed.join("\n"));
}

/// Assembly tree of a tree item: a collection is an assembly of its content
/// (recursively), an object is a part.
shapeio::AssemblyNode MainWindow::assemblyNode(QTreeWidgetItem* item) const {
    shapeio::AssemblyNode node;
    node.name = item->text(kColName);
    if (const Part* p = partOf(item)) {
        node.shape = p->shape;
        node.color = p->color;
        return node;
    }
    for (int i = 0; i < item->childCount(); ++i) node.children.push_back(assemblyNode(item->child(i)));
    return node;
}

void MainWindow::exportShapes() {
    finishOperation();  // export the final positions
    const auto parts = selectedObjects();  // a collection exports its objects
    if (parts.empty()) return;  // the action is disabled without a selection

    // A single object is written as is; several are grouped in a compound.
    TopoDS_Shape shape;
    QString defaultName;
    if (parts.size() == 1) {
        shape = parts.front()->shape;
        defaultName = parts.front()->name;
    } else {
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (Part* p : parts) builder.Add(compound, p->shape);
        shape = compound;
        const auto selected = myTree->selectedItems();
        defaultName = selected.size() == 1 ? selected.first()->text(kColName) : "export";
    }

    // The format comes from the extension, or from the chosen filter when the
    // name has none.
    QString filter;
    QString file = QFileDialog::getSaveFileName(this, "Export", defaultName + ".step",
                                                shapeio::exportFilter(), &filter);
    if (file.isEmpty()) return;
    if (shapeio::formatOf(file) == shapeio::Format::Unknown)
        file += "." + shapeio::defaultSuffix(shapeio::formatOfFilter(filter));

    // STEP with collections in the selection: an assembly (a collection is an
    // assembly, its objects are parts, with names and colors).
    const auto selected = myTree->selectedItems();
    const bool withCollections =
        std::any_of(selected.begin(), selected.end(), [](QTreeWidgetItem* it) { return isCollection(it); });
    QString error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    bool ok = false;
    if (withCollections && shapeio::formatOf(file) == shapeio::Format::Step) {
        shapeio::AssemblyNode root;
        if (selected.size() == 1) {
            root = assemblyNode(selected.first());
        } else {
            root.name = QFileInfo(file).completeBaseName();
            for (QTreeWidgetItem* it : selected)
                if (!ancestorSelected(it))  // not twice
                    root.children.push_back(assemblyNode(it));
        }
        ok = shapeio::writeStepAssembly(file, root, &error);
    } else {
        ok = shapeio::write(file, shape, &error);
    }
    QApplication::restoreOverrideCursor();
    if (ok)
        statusBar()->showMessage(
            QString("Exported %1 object(s) to %2").arg(parts.size()).arg(file), 5000);
    else
        QMessageBox::warning(this, "Export", "Could not export " + file + "\n\n" + error);
}

// ---------------------------------------------------------------------------
// Help
// ---------------------------------------------------------------------------

void MainWindow::showMouseControls() {
    QMessageBox::information(
        this, "Mouse controls",
        "<table cellspacing=6>"
        "<tr><td><b>Left click</b></td><td>Select (Shift: add/remove)</td></tr>"
        "<tr><td><b>Right drag</b></td><td>Box selection: what is entirely inside the box, "
        "hidden or not</td></tr>"
        "<tr><td><b>Shift + Right button held</b></td><td>Polygon selection: move the mouse to "
        "draw a side, left click to start the next one; release the right button or Shift to "
        "close it. Selects what is inside or touches it. Sides cannot cross.</td></tr>"
        "<tr><td><b>Left drag</b></td><td>Rotate. Started near the center: free rotation; "
        "started far from the center: rotation in the screen plane.</td></tr>"
        "<tr><td><b>Middle drag</b></td><td>Pan</td></tr>"
        "<tr><td><b>Wheel</b></td><td>Zoom towards the cursor</td></tr>"
        "<tr><td colspan=2><br><i>Alternative mouse controls</i></td></tr>"
        "<tr><td><b>Ctrl + Left drag</b></td><td>Zoom</td></tr>"
        "<tr><td><b>Ctrl + Middle drag</b></td><td>Pan</td></tr>"
        "<tr><td><b>Ctrl + Right drag</b></td><td>Rotate</td></tr>"
        "<tr><td colspan=2><br></td></tr>"
        "<tr><td><b>F</b></td><td>Fit all</td></tr>"
        "<tr><td><b>Shift+F</b></td><td>Fit the selection</td></tr>"
        "<tr><td><b>W A S D</b> (keys)</td><td>Keyboard navigation (keys placed like W A S D on a "
        "QWERTY keyboard, Z Q S D on AZERTY): W / S zoom in / out, A / D move the camera left / "
        "right; with Space held, A / D turn around the scene (in the screen plane when the "
        "cursor is far from the center) and W / S tilt up / down; Shift: "
        "faster. The mouse does not "
        "move the camera meanwhile. Shortcuts on these keys are disabled.</td></tr>"
        "<tr><td><b>H</b></td><td>Show / hide the selection</td></tr>"
        "<tr><td><b>Shift+H</b></td><td>Show only the selection</td></tr>"
        "<tr><td><b>N</b> (key)</td><td>Left mouse button at the cursor, everywhere (held: "
        "button held, for drags; Shift+N: Shift+click). In text fields where letters are typed, "
        "it types N.</td></tr>"
        "<tr><td><b>C</b></td><td>Activate / deactivate the selection (selectable in the 3D view "
        "or not)</td></tr>"
        "<tr><td><b>Shift+C</b></td><td>Activate only the selection</td></tr>"
        "<tr><td><b>1 / 2 / 3 / 4</b> (top row)</td><td>Select vertices / edges / faces / "
        "solids only</td></tr>"
        "<tr><td><b>5</b> (top row)</td><td>Select whole objects</td></tr>"
        "<tr><td><b>T</b></td><td>Move the selection with the mouse; then X / Y / Z: along an "
        "axis; Return or a click: validate; Esc: cancel the movement</td></tr>"
        "<tr><td><b>R</b></td><td>Rotate the selection with the mouse (turn around it); then "
        "X / Y / Z: around an axis; Return or a click: validate; Esc: cancel</td></tr>"
        "<tr><td><b>Ctrl+Z</b></td><td>Undo (a whole operation at once)</td></tr>"
        "<tr><td><b>Ctrl+Y / Ctrl+Shift+Z</b></td><td>Redo</td></tr>"
        "<tr><td><b>Esc</b></td><td>Close the operation panel (nothing is undone)</td></tr>"
        "<tr><td><b>Ctrl</b> (held)</td><td>During mouse operations: snap to round values "
        "(step adapted to the zoom)</td></tr>"
        "<tr><td><b>E / S / W</b></td><td>Shading with edges / shading / wireframe "
        "(selection)</td></tr>"
        "<tr><td><b>Numpad 1 / 3 / 7 / 0</b></td><td>Front / right / top / iso view</td></tr>"
        "<tr><td><b>Ctrl + numpad 1 / 3 / 7 / 0</b></td><td>Same view from the opposite side "
        "(back / left / bottom / opposite iso)</td></tr>"
        "<tr><td><b>Del</b></td><td>Delete selection</td></tr>"
        "</table>");
}

void MainWindow::showAbout() {
    QMessageBox::about(this, "About Cadeos",
                       "<h3>Cadeos</h3>"
                       "<p>A simple B-Rep CAD application.</p>"
                       "<p>Built with OpenCascade " OCC_VERSION_COMPLETE " and Qt " QT_VERSION_STR
                       ".</p>");
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------

void MainWindow::onTreeSelectionChanged() {
    if (!mySyncing) {
        mySyncing = true;
        resyncSelection();
        mySyncing = false;
    }
    refreshProperties();
    onUserSelectionChanged();
}

void MainWindow::onViewerSelectionChanged() {
    if (mySyncing) return;
    mySyncing = true;
    const auto& ctx = myViewer->context();
    // Collect first: changing the tree selection triggers code that iterates over
    // the 3D selection too, and the context has a single selection iterator.
    std::vector<QTreeWidgetItem*> items;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        if (ctx->SelectedOwner()->ComesFromDecomposition()) continue;  // sub-shape
        if (QTreeWidgetItem* it = itemOf(ctx->SelectedInteractive())) items.push_back(it);
    }
    QTreeWidgetItem* first = items.empty() ? nullptr : items.front();
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
        for (QTreeWidgetItem* it : items) it->setSelected(true);
    }
    if (first) {
        myTree->setCurrentItem(first, kColName, QItemSelectionModel::NoUpdate);
        myTree->scrollToItem(first);
    }
    mySyncing = false;
    refreshProperties();
    onUserSelectionChanged();
}

// ---------------------------------------------------------------------------
// Properties
// ---------------------------------------------------------------------------

void MainWindow::refreshProperties() {
    updateDisplayActions();
    // Clear the panel.
    while (QLayoutItem* li = myPropsLayout->takeAt(0)) {
        if (li->widget()) li->widget()->deleteLater();
        delete li;
    }

    const auto selected = myTree->selectedItems();

    // Sub-shapes selected in the 3D view: summary only.
    const auto subs = selectedSubShapes();
    if (!subs.empty()) {
        std::map<TopAbs_ShapeEnum, int> counts;
        for (const SubShape& s : subs) ++counts[s.shape.ShapeType()];
        struct Label {
            TopAbs_ShapeEnum type;
            const char* one;
            const char* many;
        };
        const Label labels[] = {{TopAbs_VERTEX, "vertex", "vertices"},
                                {TopAbs_EDGE, "edge", "edges"},
                                {TopAbs_FACE, "face", "faces"},
                                {TopAbs_SOLID, "solid", "solids"}};
        QStringList parts;
        for (const Label& l : labels)
            if (counts[l.type])
                parts << QString("%1 %2").arg(counts[l.type]).arg(counts[l.type] > 1 ? l.many : l.one);
        QString text = "<b>Selected sub-shapes</b><br>" + parts.join(", ");
        if (!selected.isEmpty())
            text += QString("<br>+ %1 object(s) selected in the tree").arg(selected.size());
        auto* summary = new QLabel(text);
        summary->setWordWrap(true);
        myPropsLayout->addWidget(summary);
        return;
    }

    Part* part = selected.size() == 1 ? partOf(selected.first()) : nullptr;
    if (!part) {
        auto* hint = new QLabel(selected.size() > 1
                                    ? QString("%1 items selected").arg(selected.size())
                                    : "No object selected");
        hint->setEnabled(false);
        myPropsLayout->addWidget(hint);
        return;
    }

    auto* box = new QWidget;
    auto* form = new QFormLayout(box);
    form->setContentsMargins(0, 0, 0, 0);

    form->addRow(new QLabel("<b>" + prim::kindName(part->kind) + "</b>"));

    auto* name = new QLineEdit(part->name);
    connect(name, &QLineEdit::editingFinished, this, [this, part, name] {
        if (name->text() == part->name) return;
        part->name = name->text();
        setModified(true);
        if (QTreeWidgetItem* it = itemOf(part->ais)) {
            QSignalBlocker block(myTree);
            it->setText(kColName, part->name);
        }
    });
    form->addRow("Name", name);

    auto makeSpin = [&](double value, double min, auto onChange) {
        auto* s = new QDoubleSpinBox;
        s->setRange(min, 1e6);
        s->setDecimals(3);
        s->setSingleStep(1.0);
        s->setValue(value);
        connect(s, &QDoubleSpinBox::valueChanged, this, onChange);
        return s;
    };

    if (part->isParametric()) {
        form->addRow(new QLabel("<i>" + prim::baseLabel(part->kind) + "</i>"));
        // The base point where the object is (its placement applied); an edit
        // goes back through the placement into the object's own parameters.
        const char* axes[] = {"X", "Y", "Z"};
        auto placedBase = [](const Part* p) {
            return gp_Pnt(p->base[0], p->base[1], p->base[2]).Transformed(p->placement);
        };
        const gp_Pnt placed = placedBase(part);
        for (int i = 0; i < 3; ++i) {
            form->addRow(axes[i], makeSpin(placed.Coord(i + 1), -1e6,
                                           [this, part, i, placedBase](double v) {
                             myMergeKey = QString("base:%1:%2").arg(part->id).arg(i);
                             gp_Pnt world = placedBase(part);
                             world.SetCoord(i + 1, v);
                             const gp_Pnt local = world.Transformed(part->placement.Inverted());
                             part->base = {local.X(), local.Y(), local.Z()};
                             rebuild(part);
                         }));
        }

        const auto defs = prim::params(part->kind);
        if (!defs.empty())
            form->addRow(new QLabel(part->kind == PrimKind::Vector ? "<i>Components</i>"
                                                                   : "<i>Dimensions</i>"));
        for (size_t i = 0; i < defs.size(); ++i) {
            form->addRow(defs[i].label, makeSpin(part->params[i], defs[i].minValue,
                                                 [this, part, i](double v) {
                                                     myMergeKey = QString("param:%1:%2")
                                                                      .arg(part->id).arg(i);
                                                     part->params[i] = v;
                                                     rebuild(part);
                                                 }));
        }
    } else {
        if (!part->sourceFile.isEmpty()) {
            auto* src = new QLabel(QFileInfo(part->sourceFile).fileName());
            src->setToolTip(part->sourceFile);
            form->addRow("Source", src);
        }
        if (!part->inputs.isEmpty()) {
            auto* from = new QLabel(part->inputs.join(", "));
            from->setWordWrap(true);
            form->addRow("Built from", from);
        }
    }

    auto* colorBtn = new QPushButton;
    colorBtn->setStyleSheet(QString("background-color: %1").arg(toQColor(part->color).name()));
    connect(colorBtn, &QPushButton::clicked, this, [this, part, colorBtn] {
        QColor c = QColorDialog::getColor(toQColor(part->color), this, "Color");
        if (!c.isValid()) return;
        part->color = Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB);
        colorBtn->setStyleSheet(QString("background-color: %1").arg(c.name()));
        recolor(part);
    });
    form->addRow("Color", colorBtn);

    myPropsLayout->addWidget(box);
}
