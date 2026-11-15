#include "MainWindow.h"
#include "Icons.h"
#include "Viewer.h"

#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Standard_Version.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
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
constexpr int kColName = 0;
constexpr int kColVisible = 1;

const char* kBrepFilter = "BREP files (*.brep *.brp);;All files (*)";

Quantity_Color paletteColor(int i) {
    static const double c[][3] = {{0.85, 0.72, 0.30}, {0.40, 0.60, 0.82}, {0.55, 0.75, 0.45},
                                  {0.80, 0.50, 0.40}, {0.65, 0.55, 0.80}, {0.45, 0.75, 0.75}};
    const auto& v = c[i % 6];
    return Quantity_Color(v[0], v[1], v[2], Quantity_TOC_sRGB);
}

/// Compound of all the edges of a shape.
TopoDS_Shape edgesOf(const TopoDS_Shape& shape) {
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, TopAbs_EDGE, map);
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (int i = 1; i <= map.Extent(); ++i) builder.Add(compound, map(i));
    return compound;
}

/// Builds the two presentations of a part from its geometry.
/// The edges are a separate, non-selectable object: selection and hover
/// highlighting recolor the faces only, so the edges always stay black
/// (OCCT highlighting would otherwise recolor the edges as well).
void updatePresentation(Part& part, const TopoDS_Shape& shape) {
    if (part.ais.IsNull()) {
        part.ais = new AIS_Shape(shape);
        part.edges = new AIS_Shape(edgesOf(shape));
    } else {
        part.ais->SetShape(shape);
        part.edges->SetShape(edgesOf(shape));
    }
    part.ais->SetColor(part.color);
    part.edges->SetColor(Quantity_NOC_BLACK);
    part.edges->SetWidth(1.5);
}

QColor toQColor(const Quantity_Color& c) {
    Standard_Real r, g, b;
    c.Values(r, g, b, Quantity_TOC_sRGB);
    return QColor::fromRgbF(float(r), float(g), float(b));
}

struct StandardView {
    const char* label;
    V3d_TypeOfOrientation orientation;
};
const StandardView kStandardViews[] = {
    {"Iso", V3d_XposYnegZpos}, {"Top", V3d_Zpos},  {"Bottom", V3d_Zneg}, {"Front", V3d_Yneg},
    {"Back", V3d_Ypos},        {"Left", V3d_Xneg}, {"Right", V3d_Xpos},
};

const PrimKind kPrimitives[] = {PrimKind::Box, PrimKind::Cylinder, PrimKind::Sphere,
                                PrimKind::Cone, PrimKind::Torus};
}  // namespace

MainWindow::MainWindow() {
    setWindowTitle("Mini CAD");
    resize(1400, 900);

    myViewer = new Viewer(this);
    setCentralWidget(myViewer);
    connect(myViewer, &Viewer::selectionChanged, this, &MainWindow::onViewerSelectionChanged);

    createSidePanel();
    createActions();

    addCollection("Collection");

    statusBar()->showMessage(
        "Left drag: rotate (in screen plane when started far from center)  |  "
        "Middle drag: pan  |  Wheel: zoom  |  Ctrl+Left/Middle/Right: zoom/pan/rotate (Salome)");
}

// ---------------------------------------------------------------------------
// Menus and toolbars
// ---------------------------------------------------------------------------

void MainWindow::createActions() {
    // --- File ---
    QMenu* fileMenu = menuBar()->addMenu("&File");
    QAction* importAct = fileMenu->addAction(style()->standardIcon(QStyle::SP_DialogOpenButton),
                                             "&Import BREP...", this, &MainWindow::importBrep);
    importAct->setShortcut(QKeySequence("Ctrl+I"));
    importAct->setToolTip("Import BREP file(s) (Ctrl+I)");
    QAction* exportAct = fileMenu->addAction(style()->standardIcon(QStyle::SP_DialogSaveButton),
                                             "&Export BREP...", this, &MainWindow::exportBrep);
    exportAct->setShortcut(QKeySequence("Ctrl+E"));
    exportAct->setToolTip("Export the selected objects to a BREP file (Ctrl+E)");
    fileMenu->addSeparator();
    QAction* quitAct = fileMenu->addAction("&Quit", qApp, &QApplication::closeAllWindows);
    quitAct->setShortcut(QKeySequence::Quit);

    // --- Edit ---
    QMenu* editMenu = menuBar()->addMenu("&Edit");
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
    viewMenu->addSeparator();
    std::vector<QAction*> viewActs;
    for (const auto& v : kStandardViews) {
        const V3d_TypeOfOrientation o = v.orientation;
        QAction* a = viewMenu->addAction(icons::view(o), QString(v.label) + " view", this,
                                         [this, o] { myViewer->setStandardView(o); });
        viewActs.push_back(a);
    }
    viewMenu->addSeparator();
    // Toggle button: stays pressed while hover highlighting is active.
    QAction* hoverAct = viewMenu->addAction(icons::hover(), "&Highlight under cursor");
    hoverAct->setCheckable(true);
    hoverAct->setChecked(true);
    hoverAct->setToolTip("Highlight the object under the cursor (pre-selection)");
    connect(hoverAct, &QAction::toggled, myViewer, &Viewer::setHoverEnabled);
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

    // --- Help ---
    QMenu* helpMenu = menuBar()->addMenu("&Help");
    helpMenu->addAction("&Mouse controls", this, &MainWindow::showMouseControls);
    helpMenu->addSeparator();
    helpMenu->addAction("&About Mini CAD", this, &MainWindow::showAbout);
    helpMenu->addAction("About &Qt", qApp, &QApplication::aboutQt);

    // --- Toolbars: one per group of icons ---
    const QSize iconSize(28, 28);
    QToolBar* fileBar = addToolBar("File");
    fileBar->setObjectName("FileToolbar");
    fileBar->setIconSize(iconSize);
    fileBar->addAction(importAct);
    fileBar->addAction(exportAct);

    QToolBar* viewBar = addToolBar("View");
    viewBar->setObjectName("ViewToolbar");
    viewBar->setIconSize(iconSize);
    viewBar->addAction(fitAct);
    viewBar->addSeparator();
    for (QAction* a : viewActs) viewBar->addAction(a);
    viewBar->addSeparator();
    viewBar->addAction(hoverAct);

    QToolBar* primBar = addToolBar("Primitives");
    primBar->setObjectName("PrimitivesToolbar");
    primBar->setIconSize(iconSize);
    for (QAction* a : primActs) primBar->addAction(a);

    QMenu* toolbarsMenu = viewMenu->addMenu("Toolbars");
    for (QToolBar* bar : {fileBar, viewBar, primBar}) toolbarsMenu->addAction(bar->toggleViewAction());
}

void MainWindow::createSidePanel() {
    // --- Object tree (collections / objects, Blender-like) ---
    myTree = new QTreeWidget;
    myTree->setColumnCount(2);
    myTree->setHeaderHidden(true);
    myTree->header()->setStretchLastSection(false);
    myTree->header()->setSectionResizeMode(kColName, QHeaderView::Stretch);
    myTree->header()->setSectionResizeMode(kColVisible, QHeaderView::ResizeToContents);
    myTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    myTree->setDragDropMode(QAbstractItemView::InternalMove);
    myTree->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    // Objects can only be dropped into a collection, not at the root.
    myTree->invisibleRootItem()->setFlags(myTree->invisibleRootItem()->flags() &
                                          ~Qt::ItemIsDropEnabled);
    myTree->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(myTree, &QTreeWidget::itemSelectionChanged, this, &MainWindow::onTreeSelectionChanged);
    connect(myTree, &QTreeWidget::itemChanged, this, &MainWindow::onItemChanged);
    // After a drag and drop, visibility depends on the new collection.
    connect(myTree->model(), &QAbstractItemModel::rowsInserted, this,
            [this] { QTimer::singleShot(0, this, &MainWindow::updateVisibility); });
    connect(myTree, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu;
        menu.addAction("New collection", this, &MainWindow::newCollection);
        if (QTreeWidgetItem* it = myTree->itemAt(pos)) {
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

    auto* split = new QSplitter(Qt::Vertical);
    split->addWidget(treeBox);
    split->addWidget(scroll);
    split->setSizes({450, 350});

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

QTreeWidgetItem* MainWindow::itemOf(const Handle(AIS_InteractiveObject)& obj) const {
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* coll = myTree->topLevelItem(i);
        for (int j = 0; j < coll->childCount(); ++j) {
            Part* p = partOf(coll->child(j));
            if (p && p->ais == obj) return coll->child(j);
        }
    }
    return nullptr;
}

QTreeWidgetItem* MainWindow::addCollection(const QString& name) {
    ++myCollectionCounter;
    QSignalBlocker block(myTree);
    auto* item = new QTreeWidgetItem(myTree);
    item->setText(kColName, name);
    item->setIcon(kColName, style()->standardIcon(QStyle::SP_DirIcon));
    item->setData(kColName, kRoleIsColl, true);
    item->setCheckState(kColVisible, Qt::Checked);
    item->setToolTip(kColVisible, "Visible");
    QFont f = item->font(kColName);
    f.setBold(true);
    item->setFont(kColName, f);
    // A collection accepts objects but cannot be dropped into another one (for now).
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                   Qt::ItemIsDropEnabled | Qt::ItemIsUserCheckable);
    item->setExpanded(true);
    return item;
}

QTreeWidgetItem* MainWindow::newCollection() {
    QTreeWidgetItem* c = addCollection(QString("Collection %1").arg(myCollectionCounter + 1));
    myTree->setCurrentItem(c);
    return c;
}

/// Collection receiving new objects: the current item's collection, otherwise
/// the last one; creates one if there is none.
QTreeWidgetItem* MainWindow::targetCollection() {
    QTreeWidgetItem* cur = myTree->currentItem();
    if (cur && isCollection(cur)) return cur;
    if (cur && cur->parent()) return cur->parent();
    if (myTree->topLevelItemCount() > 0) return myTree->topLevelItem(myTree->topLevelItemCount() - 1);
    return addCollection("Collection");
}

/// Displays a new part, adds it to the target collection and selects it.
void MainWindow::addPart(std::unique_ptr<Part> part) {
    part->color = paletteColor(int(myParts.size()));
    updatePresentation(*part, part->buildShape());
    // Display happens in updateVisibility().

    QTreeWidgetItem* coll = targetCollection();
    QTreeWidgetItem* item;
    {
        QSignalBlocker block(myTree);
        item = new QTreeWidgetItem(coll);
        item->setText(kColName, part->name);
        item->setIcon(kColName, icons::primitive(part->kind));
        item->setData(kColName, kRolePart, quintptr(part.get()));
        item->setCheckState(kColVisible, Qt::Checked);
        item->setToolTip(kColVisible, "Visible");
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                       Qt::ItemIsDragEnabled | Qt::ItemIsUserCheckable);
        coll->setExpanded(true);
    }
    myParts.push_back(std::move(part));

    updateVisibility();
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
    const auto& ctx = myViewer->context();
    const auto selected = myTree->selectedItems();
    std::vector<QTreeWidgetItem*> toDelete(selected.begin(), selected.end());

    auto removePart = [&](QTreeWidgetItem* it) {
        Part* p = partOf(it);
        if (!p) return;
        ctx->Remove(p->ais, Standard_False);
        ctx->Remove(p->edges, Standard_False);
        delete it;
        myParts.erase(std::remove_if(myParts.begin(), myParts.end(),
                                     [p](const auto& up) { return up.get() == p; }),
                      myParts.end());
    };

    QSignalBlocker block(myTree);
    // Objects first, then collections (with their content).
    for (QTreeWidgetItem* it : toDelete)
        if (!isCollection(it)) removePart(it);
    for (QTreeWidgetItem* it : toDelete) {
        if (!isCollection(it)) continue;
        while (it->childCount() > 0) removePart(it->child(0));
        delete it;
    }
    block.unblock();
    ctx->UpdateCurrentViewer();
    refreshProperties();
}

/// Rebuilds the geometry of a part after its parameters changed.
void MainWindow::rebuild(Part* part) {
    TopoDS_Shape shape = part->buildShape();
    if (shape.IsNull()) return;  // invalid parameters: keep the previous shape
    const auto& ctx = myViewer->context();
    updatePresentation(*part, shape);
    ctx->Redisplay(part->ais, Standard_False);
    ctx->Redisplay(part->edges, Standard_False);
    ctx->RecomputeSelectionOnly(part->ais);
    ctx->UpdateCurrentViewer();
}

/// An object is displayed if both itself AND its collection are checked visible.
void MainWindow::updateVisibility() {
    const auto& ctx = myViewer->context();
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* coll = myTree->topLevelItem(i);
        const bool collVisible = coll->checkState(kColVisible) == Qt::Checked;
        for (int j = 0; j < coll->childCount(); ++j) {
            QTreeWidgetItem* it = coll->child(j);
            Part* p = partOf(it);
            if (!p) continue;
            p->visible = it->checkState(kColVisible) == Qt::Checked;
            const bool show = collVisible && p->visible;
            if (show && !ctx->IsDisplayed(p->ais)) {
                ctx->Display(p->ais, AIS_Shaded, 0, Standard_False);
                ctx->Display(p->edges, AIS_WireFrame, -1, Standard_False);  // -1: not selectable
            } else if (!show && ctx->IsDisplayed(p->ais)) {
                ctx->Erase(p->ais, Standard_False);
                ctx->Erase(p->edges, Standard_False);
            }
            // Object hidden by its collection: grayed out in the tree.
            it->setForeground(kColName, collVisible ? QBrush() : QBrush(Qt::gray));
        }
    }
    ctx->UpdateCurrentViewer();
}

void MainWindow::onItemChanged(QTreeWidgetItem* item, int column) {
    if (column == kColVisible) {
        updateVisibility();
    } else if (column == kColName) {
        if (Part* p = partOf(item)) {
            p->name = item->text(kColName);
            refreshProperties();
        }
    }
}

// ---------------------------------------------------------------------------
// File: BREP import / export
// ---------------------------------------------------------------------------

void MainWindow::importBrep() {
    const QStringList files =
        QFileDialog::getOpenFileNames(this, "Import BREP", QString(), kBrepFilter);
    if (files.isEmpty()) return;

    QStringList failed;
    for (const QString& file : files) {
        TopoDS_Shape shape;
        BRep_Builder builder;
        if (!BRepTools::Read(shape, QFile::encodeName(file).constData(), builder) || shape.IsNull()) {
            failed << file;
            continue;
        }
        auto part = std::make_unique<Part>();
        part->kind = PrimKind::Imported;
        part->name = QFileInfo(file).completeBaseName();
        part->imported = shape;
        part->sourceFile = file;
        addPart(std::move(part));
    }
    myViewer->fitAll();
    if (!failed.isEmpty())
        QMessageBox::warning(this, "Import BREP", "Could not read:\n" + failed.join("\n"));
}

void MainWindow::exportBrep() {
    // Selected objects, plus the content of selected collections.
    std::vector<Part*> parts;
    auto addUnique = [&](Part* p) {
        if (p && std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
    };
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        if (isCollection(it))
            for (int j = 0; j < it->childCount(); ++j) addUnique(partOf(it->child(j)));
        else
            addUnique(partOf(it));
    }
    if (parts.empty()) {
        QMessageBox::information(this, "Export BREP",
                                 "Select one or more objects (or a collection) to export.");
        return;
    }

    // A single object is written as is; several are grouped in a compound.
    TopoDS_Shape shape;
    QString defaultName;
    if (parts.size() == 1) {
        shape = parts.front()->ais->Shape();
        defaultName = parts.front()->name;
    } else {
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (Part* p : parts) builder.Add(compound, p->ais->Shape());
        shape = compound;
        defaultName = "export";
    }

    QString file = QFileDialog::getSaveFileName(this, "Export BREP", defaultName + ".brep",
                                                kBrepFilter);
    if (file.isEmpty()) return;
    if (QFileInfo(file).suffix().isEmpty()) file += ".brep";

    if (BRepTools::Write(shape, QFile::encodeName(file).constData()))
        statusBar()->showMessage(
            QString("Exported %1 object(s) to %2").arg(parts.size()).arg(file), 5000);
    else
        QMessageBox::warning(this, "Export BREP", "Could not write:\n" + file);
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
        "<tr><td colspan=2><br><i>Salome-style shortcuts</i></td></tr>"
        "<tr><td><b>Ctrl + Left drag</b></td><td>Zoom</td></tr>"
        "<tr><td><b>Ctrl + Middle drag</b></td><td>Pan</td></tr>"
        "<tr><td><b>Ctrl + Right drag</b></td><td>Rotate</td></tr>"
        "<tr><td colspan=2><br></td></tr>"
        "<tr><td><b>F</b></td><td>Fit all</td></tr>"
        "<tr><td><b>Del</b></td><td>Delete selection</td></tr>"
        "</table>");
}

void MainWindow::showAbout() {
    QMessageBox::about(this, "About Mini CAD",
                       "<h3>Mini CAD</h3>"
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
        const auto& ctx = myViewer->context();
        ctx->ClearSelected(Standard_False);
        for (QTreeWidgetItem* it : myTree->selectedItems()) {
            Part* p = partOf(it);
            if (p && ctx->IsDisplayed(p->ais)) ctx->AddOrRemoveSelected(p->ais, Standard_False);
        }
        ctx->UpdateCurrentViewer();
        mySyncing = false;
    }
    refreshProperties();
}

void MainWindow::onViewerSelectionChanged() {
    if (mySyncing) return;
    mySyncing = true;
    const auto& ctx = myViewer->context();
    myTree->clearSelection();
    QTreeWidgetItem* first = nullptr;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        if (QTreeWidgetItem* it = itemOf(ctx->SelectedInteractive())) {
            it->setSelected(true);
            if (!first) first = it;
        }
    }
    if (first) {
        myTree->setCurrentItem(first, kColName, QItemSelectionModel::NoUpdate);
        myTree->scrollToItem(first);
    }
    mySyncing = false;
    refreshProperties();
}

// ---------------------------------------------------------------------------
// Properties
// ---------------------------------------------------------------------------

void MainWindow::refreshProperties() {
    // Clear the panel.
    while (QLayoutItem* li = myPropsLayout->takeAt(0)) {
        if (li->widget()) li->widget()->deleteLater();
        delete li;
    }

    const auto selected = myTree->selectedItems();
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
        part->name = name->text();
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
                             part->base[i] = v;
                             rebuild(part);
                         }));
        }

        form->addRow(new QLabel("<i>Dimensions</i>"));
        const auto defs = prim::params(part->kind);
        for (size_t i = 0; i < defs.size(); ++i) {
            form->addRow(defs[i].label, makeSpin(part->params[i], defs[i].minValue,
                                                 [this, part, i](double v) {
                                                     part->params[i] = v;
                                                     rebuild(part);
                                                 }));
        }
    } else {
        auto* src = new QLabel(QFileInfo(part->sourceFile).fileName());
        src->setToolTip(part->sourceFile);
        form->addRow("Source", src);
    }

    auto* colorBtn = new QPushButton;
    colorBtn->setStyleSheet(QString("background-color: %1").arg(toQColor(part->color).name()));
    connect(colorBtn, &QPushButton::clicked, this, [this, part, colorBtn] {
        QColor c = QColorDialog::getColor(toQColor(part->color), this, "Color");
        if (!c.isValid()) return;
        part->color = Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB);
        colorBtn->setStyleSheet(QString("background-color: %1").arg(c.name()));
        rebuild(part);
    });
    form->addRow("Color", colorBtn);

    myPropsLayout->addWidget(box);
}
