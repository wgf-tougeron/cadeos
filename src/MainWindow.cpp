#include "MainWindow.h"
#include "Build.h"
#include "Icons.h"
#include "KeyboardLayout.h"
#include "ShapeIO.h"
#include "Study.h"
#include "TransformPanel.h"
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

namespace {
constexpr int kRolePart = Qt::UserRole;        // pointer to the Part (objects)
constexpr int kRoleIsColl = Qt::UserRole + 1;  // true for a collection
constexpr int kRoleCollVisible = Qt::UserRole + 2;  // collection: its own visibility

// Physical keys used for keyboard navigation (X11 / evdev key codes): the keys
// labelled W, A, S, D on a QWERTY keyboard (Z, Q, S, D on AZERTY).
constexpr int kKeyForward = 25;   // W: zoom in
constexpr int kKeyLeft = 38;      // A: pan left
constexpr int kKeyBackward = 39;  // S: zoom out
constexpr int kKeyRight = 40;     // D: pan right
constexpr int kKeySpace = 65;     // held: A / D orbit instead of panning
constexpr int kNavigationKeys[] = {kKeyForward, kKeyLeft, kKeyBackward, kKeyRight, kKeySpace};
constexpr double kNavPanSpeed = 700.0;        // pixels per second
constexpr double kNavZoomSpeed = 2.5;         // zoom factor per second
constexpr double kNavOrbitSpeed = M_PI / 2;   // radians per second
constexpr double kNavFastFactor = 3.0;        // with Shift
constexpr int kColName = 0;  // tree column (indented)
constexpr int kColEye = 1;   // visibility eye, displayed to the left of the names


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

/// Color, line width, isolines and point marker of a part.
void applyAppearance(Part& part) {
    part.ais->SetColor(part.color);
    part.ais->SetWidth(1.5);  // wireframe mode and edge highlighting
    // No isolines (Salome GEOM default): wireframe and highlighting show the edges
    // only. Set per object: each object gets its own copy of these aspects.
    part.ais->Attributes()->SetUIsoAspect(
        new Prs3d_IsoAspect(Quantity_NOC_GRAY70, Aspect_TOL_SOLID, 1.0, 0));
    part.ais->Attributes()->SetVIsoAspect(
        new Prs3d_IsoAspect(Quantity_NOC_GRAY70, Aspect_TOL_SOLID, 1.0, 0));
    part.ais->Attributes()->SetPointAspect(pointAspect(part.color));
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
    if (part.ais.IsNull()) {
        part.ais = new AIS_Shape(shown);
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
constexpr int kLayoutVersion = 1;
}  // namespace

MainWindow::MainWindow(const QString& devStudyPath) : myDevStudyPath(devStudyPath) {
    setWindowTitle("Cadeos[*]");  // the [*] placeholder must exist before setWindowModified()
    resize(1400, 900);

    myViewer = new Viewer(this);
    setCentralWidget(myViewer);
    connect(myViewer, &Viewer::selectionChanged, this, &MainWindow::onViewerSelectionChanged);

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

    // --- Create ---
    QMenu* createMenu = menuBar()->addMenu("&Create");
    std::vector<QAction*> primActs;
    for (PrimKind k : kPrimitives) {
        QAction* a = createMenu->addAction(icons::primitive(k), prim::kindName(k), this,
                                           [this, k] { addPrimitive(k); });
        primActs.push_back(a);
    }

    // --- Build: new shapes from the selection ---
    QMenu* buildMenu = menuBar()->addMenu("&Build");
    std::vector<QAction*> buildActs;
    for (PrimKind k : {PrimKind::Edge, PrimKind::Wire, PrimKind::Face, PrimKind::Shell,
                       PrimKind::Solid, PrimKind::Compound}) {
        QAction* a = buildMenu->addAction(icons::primitive(k), "New " + prim::kindName(k).toLower(),
                                          this, [this, k] { buildFromSelection(k); });
        a->setToolTip(QString("New %1 from the selection: %2")
                          .arg(prim::kindName(k).toLower(), build::inputHint(k)));
        buildActs.push_back(a);
    }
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

    // --- Transform: translation / rotation of the selected objects ---
    QMenu* transformMenu = menuBar()->addMenu("&Transform");
    QAction* translateAct = transformMenu->addAction(icons::translation(), "&Translation", this,
                                                     [this] { startTransform(false); });
    translateAct->setToolTip("Move the selected objects");
    QAction* rotateAct = transformMenu->addAction(icons::rotation(), "&Rotation", this,
                                                  [this] { startTransform(true); });
    rotateAct->setToolTip("Rotate the selected objects");
    transformMenu->addSeparator();
    QAction* grabAct = transformMenu->addAction("Move with the mouse", this, &MainWindow::startGrab);
    grabAct->setShortcut(Qt::Key_T);
    grabAct->setToolTip("T, then move the mouse; X / Y / Z: axis; Return, Esc or a click: stop");
    mySelectionActions = {translateAct, rotateAct, grabAct, exportAct};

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

    QToolBar* buildBar = addToolBar("Build");
    buildBar->setObjectName("BuildToolbar");
    buildBar->setIconSize(iconSize);
    for (QAction* a : buildActs) buildBar->addAction(a);

    QToolBar* transformBar = addToolBar("Transform");
    transformBar->setObjectName("TransformToolbar");
    transformBar->setIconSize(iconSize);
    transformBar->addAction(translateAct);
    transformBar->addAction(rotateAct);

    QToolBar* primBar = addToolBar("Primitives");
    primBar->setObjectName("PrimitivesToolbar");
    primBar->setIconSize(iconSize);
    for (QAction* a : primActs) primBar->addAction(a);

    QMenu* toolbarsMenu = viewMenu->addMenu("Toolbars");
    for (QToolBar* bar : {fileBar, viewBar, displayBar, selectBar, buildBar, transformBar, primBar})
        toolbarsMenu->addAction(bar->toggleViewAction());
}

void MainWindow::createSidePanel() {
    // --- Object tree (collections / objects, Blender-like) ---
    myTree = new QTreeWidget;
    myTree->setColumnCount(2);
    myTree->setHeaderHidden(true);
    myTree->header()->setStretchLastSection(false);
    myTree->header()->setSectionResizeMode(kColName, QHeaderView::Stretch);
    myTree->header()->setSectionResizeMode(kColEye, QHeaderView::ResizeToContents);
    // The eye column is shown first (left), the names keep the tree indentation.
    myTree->header()->moveSection(kColEye, 0);
    myTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    myTree->setDragDropMode(QAbstractItemView::InternalMove);
    // Rename with F2 or the context menu; double-click activates a collection.
    myTree->setEditTriggers(QAbstractItemView::EditKeyPressed);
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
                menu.addAction("Deactivate", this, [this] { setActiveCollection(nullptr); });
            else
                menu.addAction("Activate", this, [this, it] { setActiveCollection(it); });
        }
        if (it) {
            menu.addSeparator();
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

    auto* split = new QSplitter(Qt::Vertical);
    split->setObjectName("SidePanelSplitter");
    split->addWidget(treeBox);
    split->addWidget(scroll);
    split->setSizes({450, 350});
    mySplitter = split;

    myDock = new QDockWidget("Scene", this);
    myDock->setObjectName("SceneDock");
    myDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);
    myDock->setWidget(split);
    myDock->setMinimumWidth(280);
    addDockWidget(Qt::LeftDockWidgetArea, myDock);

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
std::vector<QTreeWidgetItem*> MainWindow::partItems() const {
    std::vector<QTreeWidgetItem*> items;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* top = myTree->topLevelItem(i);
        if (partOf(top)) items.push_back(top);
        for (int j = 0; j < top->childCount(); ++j)
            if (partOf(top->child(j))) items.push_back(top->child(j));
    }
    return items;
}

QTreeWidgetItem* MainWindow::itemOf(const Handle(AIS_InteractiveObject)& obj) const {
    for (QTreeWidgetItem* it : partItems())
        if (partOf(it)->ais == obj) return it;
    return nullptr;
}

bool MainWindow::isCollectionVisible(QTreeWidgetItem* collection) {
    return !collection || collection->data(kColName, kRoleCollVisible).toBool();
}

QTreeWidgetItem* MainWindow::addCollection(const QString& name, bool visible) {
    ++myCollectionCounter;
    QSignalBlocker block(myTree);
    auto* item = new QTreeWidgetItem(myTree);
    item->setText(kColName, name);
    item->setIcon(kColName, style()->standardIcon(QStyle::SP_DirIcon));
    item->setData(kColName, kRoleIsColl, true);
    item->setData(kColName, kRoleCollVisible, visible);
    item->setIcon(kColEye, icons::eye(visible ? icons::EyeState::Visible : icons::EyeState::Hidden));
    item->setToolTip(kColEye, "Show / hide the collection");
    item->setToolTip(kColName, "Double-click to activate: new objects are added to the "
                               "active collection");
    // A collection is a plain folder: it accepts objects but cannot be dropped
    // into another one (for now). Hiding it hides its objects. It is inactive
    // when created.
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                   Qt::ItemIsDropEnabled);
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
    statusBar()->showMessage(collection ? "New objects go to collection " +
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
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                   Qt::ItemIsDragEnabled);
    if (coll) coll->setExpanded(true);
    return item;
}

/// Adds a new part created by the user to the active collection (or the root)
/// and selects it.
void MainWindow::addPart(std::unique_ptr<Part> part) {
    finishTransform();  // another operation starts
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
    finishTransform();  // the panel may refer to the objects being deleted
    const auto& ctx = myViewer->context();
    // Sort the selection before deleting anything: deleted items must not be
    // looked at again.
    std::vector<QTreeWidgetItem*> objects, collections;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        (isCollection(it) ? collections : objects).push_back(it);
    // An object inside a selected collection is deleted with the collection.
    objects.erase(std::remove_if(objects.begin(), objects.end(),
                                 [&](QTreeWidgetItem* it) {
                                     return std::find(collections.begin(), collections.end(),
                                                      it->parent()) != collections.end();
                                 }),
                  objects.end());

    auto removePart = [this](QTreeWidgetItem* it) { removePartItem(it); };

    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* it : objects) removePart(it);
    for (QTreeWidgetItem* it : collections) {  // with their content
        while (it->childCount() > 0) removePart(it->child(0));
        if (it == myActiveCollection) myActiveCollection = nullptr;
        delete it;
    }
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
    finishTransform();
    std::vector<QTreeWidgetItem*> objects;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (partOf(it)) objects.push_back(it);
    QTreeWidgetItem* coll = addCollection(QString("Collection %1").arg(myCollectionCounter + 1));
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
    finishTransform();
    std::vector<QTreeWidgetItem*> compounds;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (Part* p = partOf(it); p && p->shape.ShapeType() == TopAbs_COMPOUND) compounds.push_back(it);
    if (compounds.empty()) {
        statusBar()->showMessage("Select one or more compounds.", 4000);
        return;
    }
    for (QTreeWidgetItem* it : compounds) {
        const Part* compound = partOf(it);
        QTreeWidgetItem* top = it->parent() ? it->parent() : it;
        QTreeWidgetItem* coll = addCollection(compound->name);
        myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(coll));  // next to the compound
        myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(top) + 1, coll);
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
    finishTransform();
    std::vector<QTreeWidgetItem*> collections;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (isCollection(it) && it->childCount() > 0) collections.push_back(it);
    if (collections.empty()) {
        statusBar()->showMessage("Select one or more non-empty collections.", 4000);
        return;
    }
    for (QTreeWidgetItem* coll : collections) {
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        auto part = std::make_unique<Part>();
        for (int j = 0; j < coll->childCount(); ++j)
            if (const Part* p = partOf(coll->child(j))) {
                builder.Add(compound, p->shape);
                part->inputs << p->name;
            }
        part->kind = PrimKind::Compound;
        part->name = coll->text(kColName);
        part->color = defaultColor(PrimKind::Compound);
        part->setShape(compound);
        QTreeWidgetItem* item = insertPart(std::move(part), nullptr);
        myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(item));  // where the collection was
        myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(coll), item);
        while (coll->childCount() > 0) removePartItem(coll->child(0));
        if (coll == myActiveCollection) myActiveCollection = nullptr;
        QSignalBlocker block(myTree);
        delete coll;
    }
    updateVisibility();
    refreshProperties();
    setModified(true);
}

/// Removes everything from the scene (before loading or creating a study).
void MainWindow::clearScene() {
    finishTransform();
    const auto& ctx = myViewer->context();
    for (const auto& p : myParts) {
        ctx->Remove(p->ais, Standard_False);
        ctx->Remove(p->edges, Standard_False);
        ctx->Remove(p->vertices, Standard_False);
    }
    {
        QSignalBlocker block(myTree);
        myTree->clear();
    }
    myParts.clear();
    myActiveCollection = nullptr;
    myCounters.clear();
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
    ctx->RecomputeSelectionOnly(part->ais);

    for (const auto& owner : others) ctx->AddOrRemoveSelected(owner, Standard_False);
    if (wasSelected) ctx->AddOrRemoveSelected(part->ais, Standard_False);
    if (updateView) ctx->UpdateCurrentViewer();
}

// ---------------------------------------------------------------------------
// Translation / rotation
// ---------------------------------------------------------------------------

/// Opens the transformation panel for the selected objects: every change of a
/// parameter moves them immediately. The whole session is one undo step; the
/// panel closes with Esc or when another operation starts.
void MainWindow::startTransform(bool rotation) {
    if (myTransform) finishTransform();
    const auto parts = selectedObjects();  // a collection moves with all its content
    if (parts.empty()) return;  // the actions are disabled without a selection
    myTransformed.clear();
    QStringList names;  // as selected: a collection by its name
    for (QTreeWidgetItem* it : myTree->selectedItems()) names << it->text(kColName);
    for (Part* p : parts) myTransformed.emplace_back(p, p->placement);

    // Inputs taken from the current selection (sub-shapes first, then objects).
    // The moved objects themselves are not inputs (their sub-shapes may be).
    auto isTransformed = [this](const Part* p) {
        return std::any_of(myTransformed.begin(), myTransformed.end(),
                           [p](const auto& t) { return t.first == p; });
    };
    auto pickEdge = [this, isTransformed](TopoDS_Edge& edge, QString& name) {
        for (const SubShape& s : selectedSubShapes())
            if (s.shape.ShapeType() == TopAbs_EDGE) {
                edge = TopoDS::Edge(s.shape);
                name = s.name;
                return true;
            }
        for (Part* p : selectedParts())
            if (p->shape.ShapeType() == TopAbs_EDGE && !isTransformed(p)) {
                edge = TopoDS::Edge(p->shape);
                name = p->name;
                return true;
            }
        return false;
    };
    auto pickPoint = [this, isTransformed](gp_Pnt& point, QString& name) {
        for (const SubShape& s : selectedSubShapes())
            if (s.shape.ShapeType() == TopAbs_VERTEX) {
                point = BRep_Tool::Pnt(TopoDS::Vertex(s.shape));
                name = s.name;
                return true;
            }
        for (Part* p : selectedParts())
            if (p->shape.ShapeType() == TopAbs_VERTEX && !isTransformed(p)) {
                point = BRep_Tool::Pnt(TopoDS::Vertex(p->shape));
                name = p->name;
                return true;
            }
        return false;
    };

    myTransform = new TransformPanel(
        rotation ? TransformPanel::Kind::Rotation : TransformPanel::Kind::Translation,
        names.join(", "), pickEdge, pickPoint);
    myTransformDelta = gp_Trsf();
    connect(myTransform, &TransformPanel::changed, this, &MainWindow::previewTransform);
    // A new input (another axis...) ends the current operation: it becomes an
    // undo step, and a new one starts from the current position.
    connect(myTransform, &TransformPanel::newOperation, this, [this] {
        bakeTransform();
        endUndoGroup();
        beginUndoGroup();
    });
    connect(myTransform, &TransformPanel::expectedInputChanged, this,
            &MainWindow::applyPanelSelectionMode);
    connect(myTransform, &TransformPanel::inputsChanged, this, &MainWindow::updateInputMarker);
    myPropsScroll->hide();
    mySplitter->insertWidget(1, myTransform);
    beginUndoGroup();
    mySubShapeTypesBefore = mySubShapeTypes;
    applyPanelSelectionMode();
    myTransform->takeSelection();  // an axis may already be selected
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
void MainWindow::previewTransform(const gp_Trsf& delta) {
    myTransformDelta = delta;
    const auto& ctx = myViewer->context();
    const bool identity = !transformInProgress();
    for (auto& [part, start] : myTransformed)
        for (const Handle(AIS_Shape)& obj : {part->ais, part->edges, part->vertices}) {
            if (identity)
                ctx->ResetLocation(obj);
            else
                ctx->SetLocation(obj, TopLoc_Location(delta));
        }
    ctx->UpdateCurrentViewer();
    setModified(true);
}

/// End of an operation: the previewed transformation becomes the objects'
/// placement (their geometry is placed once), and the preview is cleared.
void MainWindow::bakeTransform() {
    if (!transformInProgress()) return;
    const auto& ctx = myViewer->context();
    for (auto& [part, start] : myTransformed) {
        Part* p = part;
        for (const Handle(AIS_Shape)& obj : {p->ais, p->edges, p->vertices}) ctx->ResetLocation(obj);
        const gp_Trsf placement = myTransformDelta * start;
        refreshGeometry(p, [p, placement] { p->setPlacement(placement); }, false);
        start = p->placement;
    }
    myTransformDelta = gp_Trsf();
    ctx->UpdateCurrentViewer();
}

/// Closes the transformation panel; what was done is kept (Ctrl+Z undoes it).
void MainWindow::finishTransform() {
    if (!myTransform) return;
    bakeTransform();
    if (myGrabbing) {
        myGrabbing = false;
        statusBar()->clearMessage();
    }
    myTransformed.clear();
    myTransform->deleteLater();
    myTransform = nullptr;
    updateInputMarker();  // removes it
    setSubShapeTypes(mySubShapeTypesBefore);  // back to the selection mode used before
    myPropsScroll->show();
    refreshProperties();
    endUndoGroup();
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
    const TopoDS_Shape inputs = myTransform ? myTransform->inputsShape() : TopoDS_Shape();
    if (!inputs.IsNull()) {
        myInputMarker = new AIS_Shape(inputs);
        myInputMarker->SetColor(Quantity_NOC_WHITE);
        myInputMarker->SetWidth(3.0);
        myInputMarker->Attributes()->SetPointAspect(pointAspect(Quantity_NOC_WHITE));
        ctx->Display(myInputMarker, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(myInputMarker, Graphic3d_ZLayerId_Top);
    }
    ctx->UpdateCurrentViewer();
}

/// The panel's current tab expects edges (axis, vector), vertices (points) or
/// nothing (typed values): the selection mode follows.
void MainWindow::applyPanelSelectionMode() {
    if (!myTransform) return;
    const TopAbs_ShapeEnum expected = myTransform->expectedInput();
    setSubShapeTypes(expected == TopAbs_SHAPE ? std::set<TopAbs_ShapeEnum>{}
                                              : std::set<TopAbs_ShapeEnum>{expected});
}

/// A selection made by the user while an operation is open: an input of the
/// expected kind feeds the panel; anything else ends the operation (it is then
/// one undo step).
void MainWindow::onUserSelectionChanged() {
    if (!myTransform || myGrabbing) return;
    if (myTransform->takeSelection() == TransformPanel::Pick::None) finishTransform();
}

// ---------------------------------------------------------------------------
// Interactive translation ("grab")
// ---------------------------------------------------------------------------

void MainWindow::startGrab() {
    if (selectedObjects().empty()) return;  // T is disabled without a selection
    startTransform(false);
    if (!myTransform) return;

    // Center of the selection: the movement plane passes through it.
    Bnd_Box box;
    for (auto& [part, start] : myTransformed) BRepBndLib::Add(part->shape, box);
    if (box.IsVoid()) return;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    myGrabCenter = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);

    const double r = myViewer->devicePixelRatioF();
    const QPoint local = myViewer->mapFromGlobal(QCursor::pos());
    myGrabStartPixel = QPoint(int(local.x() * r), int(local.y() * r));
    myGrabAxis = -1;
    myGrabbing = true;
    myViewer->context()->ClearDetected(Standard_True);  // no hover highlight while moving
    statusBar()->showMessage(
        "Move the mouse  |  X / Y / Z: constrain to an axis  |  Ctrl: snap  |  "
        "Return or a click: validate  |  Esc: cancel");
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
    myTransform->setComponents(delta);
}

bool MainWindow::handleGrabEvent(QObject* watched, QEvent* event) {
    if (!myTransform) {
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
                myTransform->resetParameters();
                finishTransform();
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
    QTreeWidgetItem* coll = addCollection("Origin");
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

/// Displays each object according to its visibility and display mode, and
/// updates the eyes in the tree.
void MainWindow::updateVisibility() {
    const auto& ctx = myViewer->context();
    QSignalBlocker block(myTree);
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* top = myTree->topLevelItem(i);
        if (isCollection(top))
            top->setIcon(kColEye, icons::eye(isCollectionVisible(top) ? icons::EyeState::Visible
                                                                      : icons::EyeState::Hidden));
    }
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        // Shown if the object itself and its collection are visible.
        const bool parentVisible = isCollectionVisible(it->parent());
        const bool shown = p->visible && parentVisible;
        it->setIcon(kColEye, icons::eye(!p->visible     ? icons::EyeState::Hidden
                                        : parentVisible ? icons::EyeState::Visible
                                                        : icons::EyeState::HiddenByParent));
        const int mode = p->display == DisplayMode::Wireframe ? AIS_WireFrame : AIS_Shaded;
        // Black edges: in "shading with edges", and in "shading" while edges are
        // selectable (so that they can be seen and clicked).
        const bool edgesSelectable = mySubShapeTypes.count(TopAbs_EDGE) > 0;
        const bool showEdges = shown && (p->display == DisplayMode::ShadedWithEdges ||
                                              (p->display == DisplayMode::Shaded && edgesSelectable));
        const bool showVertices = shown && mySubShapeTypes.count(TopAbs_VERTEX) > 0;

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
    std::vector<int> wanted;
    if (mySubShapeTypes.empty()) wanted.push_back(0);
    for (TopAbs_ShapeEnum type : mySubShapeTypes) wanted.push_back(AIS_Shape::SelectionMode(type));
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
            mySubShapeTypes.count(brep->Shape().ShapeType()))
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
        const TopoDS_Shape sub = brep->Shape();
        TopTools_IndexedMapOfShape own;
        TopExp::MapShapes(p->shape, sub.ShapeType(), own);
        const int index = own.FindIndex(sub);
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

/// New edge / wire / face / shell / solid / compound from the selected
/// sub-shapes and the objects selected in the tree.
void MainWindow::buildFromSelection(PrimKind kind) {
    finishTransform();  // another operation starts
    std::vector<TopoDS_Shape> inputs;
    QStringList names;
    for (const SubShape& s : selectedSubShapes()) {
        inputs.push_back(s.shape);
        names << s.name;
    }
    for (Part* p : selectedObjects()) {
        inputs.push_back(p->shape);
        names << p->name;
    }

    QString error;
    const TopoDS_Shape shape = build::make(kind, inputs, &error);
    if (shape.IsNull()) {
        QMessageBox::warning(this, "New " + prim::kindName(kind).toLower(), error);
        return;
    }
    auto part = std::make_unique<Part>();
    part->kind = kind;
    part->name = QString("%1_%2").arg(prim::kindName(kind)).arg(++myCounters[kind]);
    part->inputs = names;
    part->setShape(shape);
    myViewer->context()->ClearSelected(Standard_False);  // inputs are consumed
    addPart(std::move(part));
}

/// Selected objects, a selected collection standing for all its objects (each
/// object once, in tree order).
std::vector<Part*> MainWindow::selectedObjects() const {
    std::vector<Part*> parts;
    for (QTreeWidgetItem* it : partItems()) {
        const bool selected = it->isSelected() || (it->parent() && it->parent()->isSelected());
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
        this, "Save study as", myStudyPath.isEmpty() ? "untitled.cadeos" : myStudyPath,
        study::kFileFilter);
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path += QString(".") + study::kSuffix;
    return saveStudyTo(path);
}

bool MainWindow::saveStudyTo(const QString& path) {
    finishTransform();  // save the final positions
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
    std::vector<study::EntryToSave> entries;
    int activeIndex = -1;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* top = myTree->topLevelItem(i);
        study::EntryToSave e;
        if (const Part* p = partOf(top)) {
            e.part = p;
        } else {
            e.collection = top->text(kColName);
            e.collectionVisible = isCollectionVisible(top);
            for (int j = 0; j < top->childCount(); ++j)
                if (const Part* p = partOf(top->child(j))) e.parts.push_back(p);
            if (top == myActiveCollection) activeIndex = i;
        }
        entries.push_back(std::move(e));
    }

    study::Content content;
    content.view = myViewer->cameraState();
    QJsonObject counters;
    for (const auto& [kind, n] : myCounters) counters[prim::kindId(kind)] = n;
    content.app["counters"] = counters;
    content.app["collectionCounter"] = myCollectionCounter;
    content.app["activeCollection"] = activeIndex;  // index among top-level items, -1 if none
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
    for (auto& entry : entries) {
        if (entry.part) {
            insertPart(std::move(entry.part), nullptr);
            continue;
        }
        QTreeWidgetItem* item = addCollection(entry.collection, entry.collectionVisible);
        for (auto& part : entry.parts) insertPart(std::move(part), item);
    }
    const int activeIndex = content.app["activeCollection"].toInt(-1);
    if (activeIndex >= 0 && activeIndex < myTree->topLevelItemCount() &&
        isCollection(myTree->topLevelItem(activeIndex)))
        setActiveCollection(myTree->topLevelItem(activeIndex));
    const QJsonObject counters = content.app["counters"].toObject();
    for (auto it = counters.begin(); it != counters.end(); ++it) {
        PrimKind kind;
        if (prim::kindFromId(it.key(), kind)) myCounters[kind] = it.value().toInt();
    }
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
    mySplitter->restoreState(s->value("window/sidePanelSplitter").toByteArray());
    myHoverAct->setChecked(s->value("view/hoverHighlight", true).toBool());
    setIconSize(s->value("view/iconSize", myIconSize).toInt());
    myViewer->setRotationZoneRatio(s->value("view/rotationZone", 0.45).toDouble());
    myViewer->setRotationZoneShown(s->value("view/showRotationZone", true).toBool());
    myViewer->setRotationZoneSquare(s->value("view/rotationZoneSquare", false).toBool());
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
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
    form->addRow(buttons);
    dialog.exec();
}

void MainWindow::saveLayout() {
    const auto s = openSettings();
    s->setValue("window/geometry", saveGeometry());
    s->setValue("window/state", saveState(kLayoutVersion));  // toolbars and panels
    s->setValue("window/sidePanelSplitter", mySplitter->saveState());
    s->setValue("view/hoverHighlight", myHoverAct->isChecked());
    s->setValue("view/iconSize", myIconSize);
    s->setValue("view/rotationZone", myViewer->rotationZoneRatio());
    s->setValue("view/showRotationZone", myViewer->rotationZoneShown());
    s->setValue("view/rotationZoneSquare", myViewer->rotationZoneSquare());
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
    myDock->installEventFilter(this);
    connect(myDock, &QDockWidget::dockLocationChanged, this, &MainWindow::scheduleLayoutSave);
    connect(myDock, &QDockWidget::topLevelChanged, this, &MainWindow::scheduleLayoutSave);
    connect(mySplitter, &QSplitter::splitterMoved, this, &MainWindow::scheduleLayoutSave);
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
    const QSet<int> navLetters =  // letters typed by the navigation keys
        keyboard::lettersOf({std::begin(kNavigationKeys), std::end(kNavigationKeys)});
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
    if (handleNavigationKey(event)) return true;
    if (event->type() == QEvent::WindowActivate && watched == this)
        updateNavigationShortcuts();  // the keyboard layout may have changed meanwhile
    if (event->type() == QEvent::WindowDeactivate && watched == this) {
        myNavHeld.clear();  // keys released elsewhere would stay "held"
        myNavTimer->stop();
        myViewer->setCameraLocked(false);
    }
    if (myTransform && event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        finishTransform();  // closes the panel, keeps the result
        return true;
    }
    if (event->type() == QEvent::KeyPress && handleKeypadView(static_cast<QKeyEvent*>(event)))
        return true;  // consumed
    // Layout changes: only the toolbars and the scene panel are watched (the
    // filter is installed on the application and sees every widget).
    const bool layoutWidget =
        watched == myDock || (qobject_cast<QToolBar*>(watched) &&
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
    finishTransform();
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
    finishTransform();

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
        // An assembly: a collection named after the file, one object per part.
        QTreeWidgetItem* coll = addCollection(base);
        int index = 0;
        for (const shapeio::Item& item : items)
            insertPart(makePart(item, QString("%1_%2").arg(base).arg(++index)), coll);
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
    finishTransform();  // export the final positions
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
                if (!it->parent() || !it->parent()->isSelected())  // not twice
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
        "<tr><td><b>T</b></td><td>Move the selection with the mouse; then X / Y / Z: along an "
        "axis; Return or a click: validate; Esc: cancel the movement</td></tr>"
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
        const char* axes[] = {"X", "Y", "Z"};
        for (int i = 0; i < 3; ++i) {
            form->addRow(axes[i], makeSpin(part->base[i], -1e6, [this, part, i](double v) {
                             myMergeKey = QString("base:%1:%2").arg(part->id).arg(i);
                             part->base[i] = v;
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
