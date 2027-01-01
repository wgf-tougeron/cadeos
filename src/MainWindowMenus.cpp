// MainWindow: the menus, the toolbars and their tabs, the shortcuts and key hints.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

std::vector<PrimKind> MainWindow::primitiveKinds() {
    return {std::begin(kPrimitives), std::end(kPrimitives)};
}

// ---------------------------------------------------------------------------
// Menus and toolbars
// ---------------------------------------------------------------------------

void MainWindow::createActions() {
    DLOG_SLOW("MainWindow::createActions");
    // --- File ---
    QMenu* fileMenu = menuBar()->addMenu("&File");
    QAction* newAct = fileMenu->addAction(icons::newStudy(), "&New study",
                                          this, &MainWindow::newStudy);
    newAct->setShortcut(QKeySequence::New);
    QAction* openAct = fileMenu->addAction(icons::openStudy(),
                                           "&Open study...", this, &MainWindow::openStudy);
    openAct->setShortcut(QKeySequence::Open);
    fileMenu->addSeparator();
    QAction* saveAct = fileMenu->addAction(icons::saveStudy(),
                                           "&Save", this, &MainWindow::saveStudy);
    saveAct->setShortcut(QKeySequence::Save);
    mySaveAct = saveAct;  // grayed while nothing changed since the last save (issue 108)
    saveAct->setEnabled(myModified);
    QAction* saveAsAct = fileMenu->addAction("Save &as...", this, &MainWindow::saveStudyAs);
    saveAsAct->setShortcut(QKeySequence("Ctrl+Shift+S"));
    fileMenu->addSeparator();
    QAction* importAct = fileMenu->addAction(icons::importShape(), "&Import...", this,
                                             &MainWindow::importShapes);
    importAct->setShortcut(QKeySequence("Ctrl+I"));
    // Insert part: another study as one object (its Part view's content, its joints), followed (MainWindowPartFile.cpp).
    fileMenu->addAction(icons::primitive(PrimKind::PartFile), "Insert &part...", this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, "Insert part", studyFolder(), "Cadeos studies (*.cdos)");
        if (file.isEmpty()) return;
        if (!myStudyPath.isEmpty() && QFileInfo(file).canonicalFilePath() == QFileInfo(myStudyPath).canonicalFilePath()) {
            showError("Insert: a study cannot hold itself.");
            return;
        }
        startLibraryImport(file);
    });
    QAction* exportAct = fileMenu->addAction(icons::exportShape(), "&Export...", this,
                                             &MainWindow::exportShapes);
    exportAct->setShortcut(QKeySequence("Ctrl+E"));
    QAction* batchExportAct = fileMenu->addAction(icons::batchExport(), "&Batch export...", this, &MainWindow::batchExport);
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
    // Parametric (down until released): the objects made stay linked to what they are made from.
    myParametricAct = editMenu->addAction(icons::parametric(), "Parametric");
    myParametricAct->setCheckable(true);
    myParametricAct->setToolTip("Parametric: the objects made stay linked to their parents (Detach and the "
                                "options deleting inputs off)");
    connect(myParametricAct, &QAction::toggled, this, [this](bool on) {
        updateDisplayActions();
        showParametricMode();
        if (on) statusBar()->showMessage("Parametric: the objects made stay linked to their parents.", 4000);
    });
    // Update: the selected parametric objects made again (their stale ancestors first).
    QAction* updateAct = editMenu->addAction(icons::updateParametric(), "Update", this, [this] {
        std::vector<qint64> uids;
        for (const Part* p : selectedObjects())
            if (p->hasRemake()) uids.push_back(p->uid);
        if (uids.empty()) {
            showError("Update: select parametric objects.");
            return;
        }
        for (qint64 uid : uids) updateParametric(partByUid(uid));
    });
    myUpdateAct = updateAct;
    myUpdateAllAct = editMenu->addAction(icons::updateAllParametric(), "Update all", this, [this] { updateAllParametric(); });
    myDissociateAct = editMenu->addAction(icons::dissociate(), "Dissociate", this, [this] { dissociateSelection(); });
    myMakeParametricAct = editMenu->addAction(icons::makeParametric(), "Make parametric", this, [this] { makeSelectionParametric(); });
    // Everything keeps its recipe now: no Parametric mode, nothing to make parametric or dissociate.
    myParametricAct->setVisible(false);
    myMakeParametricAct->setVisible(false);
    myDissociateAct->setVisible(false);
    // Edit: the selected parametric object's operation again, its inputs and values to change (a sketch: its plane;
    // Edit sketch, next to it: its drawing).
    myEditAct = editMenu->addAction(icons::editParametric(), "Edit", this, [this] {
        if (Part* p = editTarget()) {
            if (p->kind == PrimKind::Sketch && !p->sketch.isEmpty()) editSketchPlane(p);  // its plane (Edit sketch: its drawing)
            else editOperation(p);
            return;
        }
        showError("Edit: select a parametric object or a sketch.");
    });
    editMenu->insertAction(myUpdateAct, myEditAct);  // second, after Parametric (as in its toolbar)
    // Edit sketch: the selected sketch's drawing (enabled while one sketch is selected, updateDisplayActions).
    myEditSketchAct = new QAction(icons::editSketch(), "Edit sketch", this);
    connect(myEditSketchAct, &QAction::triggered, this, [this] { editSelectedSketch(); });
    myEditSketchAct->setEnabled(false);
    editMenu->insertAction(myUpdateAct, myEditSketchAct);
    editMenu->addSeparator();
    editMenu->addAction(icons::newFolder(), "New &folder",
                        this, [this] { newCollection(); });
    // Grab with the mouse (issue 224): the operation's mouse mode (translation, rotation, extrusion, revolution,
    // scale), now or as soon as its shapes are given; never by itself.
    QAction* grabAct = editMenu->addAction("Grab with the mouse", this, [this] {
        if (!myOpPanel || myGrabbing) return;
        // New point, Coordinates: the point under the cursor (Ctrl a vertex, Shift an edge) until a click.
        if (myOp == Op::Point && myOpPanel->currentTab() == 0) {
            myPointLive = !myPointLive;
            myProbeFound = false;
            updateOp();  // (the probe on / off)
            scheduleKeyHints();
            return;
        }
        // A field waiting for points (an edge's or a polyline's points, a point tool...): the points are made on the
        // fly where the cursor is (like New point: Ctrl a vertex, Shift an edge), as ghosts (issues 226, 227).
        const int tab = myOpPanel->currentTab();
        const bool moves = myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::Extrusion ||
                           myOp == Op::Revolution || myOp == Op::Scale || (myOp == Op::Edge && tab == 1) ||
                           (myOp == Op::CutPlane && myOpPanel->activeField() != "point") ||  // (its Point: made on the fly)
                           false;  // (New path: its handles are dragged directly, G makes nodes)
        if (myPointPick || (!moves && myOpPanel->expectedInput() == TopAbs_VERTEX)) {
            setPointPick(!myPointPick);
            return;
        }
        myMouseModeWanted = true;
        myMouseModeDone = false;
        tryStartMouseMode();
        scheduleKeyHints();
    });
    grabAct->setShortcut(Qt::Key_G);
    myGrabAct = grabAct;
    editMenu->addAction(icons::newLabel(), "New &label", this, [this] {
        newLabel(myTree->currentItem() && myTree->currentItem()->isSelected() ? myTree->currentItem() : nullptr);
    });
    editMenu->addAction(style()->standardIcon(QStyle::SP_DialogSaveButton), "&Copy", this,
                        &MainWindow::copySelection)->setShortcut(QKeySequence::Copy);
    editMenu->addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Cu&t", this,
                        &MainWindow::cutSelection)->setShortcut(QKeySequence::Cut);
    editMenu->addAction(style()->standardIcon(QStyle::SP_DialogApplyButton), "&Paste", this,
                        &MainWindow::pasteClipboard)->setShortcut(QKeySequence::Paste);
    // The Delete key itself is bound to the tree and the 3D view only (see
    // createSidePanel), so that it keeps working normally in text fields.
    editMenu->addAction("&Delete selection\tDel", this, &MainWindow::deleteSelection);
    // Lock / Unlock (issue 148): the selected objects (a folder: what it holds).
    editMenu->addAction(icons::lock(icons::EyeState::Visible), "Lock", this, [this] { setSelectionLocked(true); });
    editMenu->addAction(icons::lock(icons::EyeState::Hidden), "Unlock", this, [this] { setSelectionLocked(false); });
    // F2 everywhere (not only in the tree): renames the item selected in the tree.
    // Find in the tree (issue 106): a field above it; what contains the text gets selected.
    QAction* findAct = editMenu->addAction("Find in tree", this, [this] {
        myTreeFind->show();
        myTreeFind->setFocus();
        myTreeFind->selectAll();
    });
    findAct->setShortcut(QKeySequence::Find);
    QAction* renameAct = myRenameAct = editMenu->addAction("&Rename", this, [this] {
        if (myCameraTree && myCameraTree->hasFocus()) {  // a saved camera
            QTreeWidgetItem* camera = myCameraTree->currentItem();
            if (camera) myCameraTree->editItem(camera, 0);
            return;
        }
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
    QAction* fitAct = viewMenu->addAction(icons::fitAll(), "&Fit all", this, [this] { myViewer->fitAll(); });
    fitAct->setShortcut(Qt::Key_F);
    myFitSelectionAct = viewMenu->addAction(icons::fitSelected(), "Fit &selected", this,
                                            &MainWindow::fitSelection);
    myFitSelectionAct->setShortcut(QKeySequence("Shift+F"));
    viewMenu->addSeparator();
    for (const auto& v : kStandardViews) {
        const V3d_TypeOfOrientation o = v.orientation;
        QAction* a = viewMenu->addAction(icons::view(o), QString(v.label) + " view", this,
                                         [this, o] { myViewer->setStandardView(o); });
        // Not a QAction shortcut (see myKeypadViews): the key is only shown.
        const QString keyText =
            QString("%1Num %2").arg(v.ctrl ? "Ctrl+" : "", QKeySequence(v.key).toString());
        a->setText(a->text() + "\t" + keyText);
        myKeypadViews.push_back({v.key, v.keyNoLock, v.ctrl, a});
    }
    viewMenu->addAction(icons::saveView(), "Save image of the view...", this, [this] { saveViewImage(myViewer); });
    viewMenu->addAction("Save video...", this, &MainWindow::showVideoDialog);
    viewMenu->addAction(icons::turnView(false), "Turn 90° counterclockwise", this, [this] { myViewer->turnView(false); });
    viewMenu->addAction(icons::turnView(true), "Turn 90° clockwise", this, [this] { myViewer->turnView(true); });
    viewMenu->addAction(icons::zVertical(), "Z vertical", this, [this] { myViewer->makeZVertical(); });
    viewMenu->addSeparator();
    // Rotation: one of three modes (automatic, around the cursor, around the
    // view's center), always one; a center set by a click overrides it until
    // Reset or until it leaves the view.
    {
        using CM = Viewer::CenterMode;
        const std::tuple<CM, int, const char*> modes[] = {{CM::Auto, 0, "Automatic rotation center"},
                                                          {CM::Cursor, 1, "Rotate around the cursor"},
                                                          {CM::ViewCenter, 2, "Rotate around the view's center"}};
        for (const auto& [mode, icon, label] : modes) {
            const CM m = mode;
            QAction* a = viewMenu->addAction(icons::rotationMode(icon), label, this, [this, m] {
                myViewer->setCenterMode(m);
                openSettings()->setValue("view/centerMode", int(m));  // the default from now on (issue 125)
                setModified(true);                                    // saved in the study, view by view
                updateCenterActions();
            });
            a->setCheckable(true);
            myCenterModeActs.push_back(a);
        }
    }
    QAction* pickCenterAct = viewMenu->addAction(icons::rotationCenter(false), "Set rotation center");
    pickCenterAct->setCheckable(true);  // pressed until the click giving the center
    QAction* resetCenterAct = viewMenu->addAction(icons::rotationCenter(true), "Reset rotation center");
    resetCenterAct->setEnabled(false);
    connect(pickCenterAct, &QAction::triggered, this, [this, pickCenterAct] {
        pickCenterAct->setChecked(true);
        myViewer->startPickingRotationCenter();
    });
    connect(resetCenterAct, &QAction::triggered, this, [this] { myViewer->resetRotationCenter(); });
    myPickCenterAct = pickCenterAct;
    myResetCenterAct = resetCenterAct;
    // Fit, standard views and rotation center stay available in sketch mode.
    for (QAction* a : viewMenu->actions()) mySketchKeptActs.push_back(a);
    QAction* hoverAct = viewMenu->addAction(icons::hover(), "&Highlight under cursor");
    hoverAct->setCheckable(true);
    hoverAct->setChecked(true);
    connect(hoverAct, &QAction::toggled, this, [this](bool on) {
        for (Viewer* v : myViews) v->setHoverEnabled(on);
    });
    myHoverAct = hoverAct;
    viewMenu->addSeparator();
    // --- Display (next to View): everything applied to particular objects (the selection): shown or not, active or
    // not, mesh, points / edges / faces, connections, orientation, front, colors, transparency, precision ---
    QMenu* displayMenu = menuBar()->addMenu("&Display");
    using EyeState = icons::EyeState;
    QAction* hideAct = myHideAct = displayMenu->addAction(icons::eye(EyeState::PartlyHidden), "Show / &hide selection", this,
                                              &MainWindow::toggleSelectionVisibility);
    hideAct->setShortcut(Qt::Key_H);
    // Pure Show and Hide (issue 115), next to the H toggle; keys can be given in the shortcuts.
    displayMenu->addAction(icons::eye(EyeState::Visible), "Show selection", this,
                           [this] { setSelectionFlags(true, true, false, false); });
    displayMenu->addAction(icons::eye(EyeState::Hidden), "Hide selection", this, [this] {
        if (!hideSelectedFaces()) setSelectionFlags(true, false, false, false);
    });
    QAction* showOnlyAct = myShowOnlyAct = displayMenu->addAction(icons::eye(EyeState::Visible), "Show &only selection", this,
                                                  &MainWindow::showOnlySelection);
    showOnlyAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_H));
    displayMenu->addAction(icons::eye(EyeState::Hidden), "Hide all", this, &MainWindow::hideAll);  // (issue 191)
    displayMenu->addAction(icons::eye(EyeState::Visible), "Show all sub-shapes", this, &MainWindow::showAllFaces);
    displayMenu->addAction(icons::meshState(3), "Show mesh", this, [this] { setMeshesShown(selectedObjects(), true); });
    displayMenu->addAction(icons::meshState(2), "Hide mesh", this, [this] { setMeshesShown(selectedObjects(), false); });
    displayMenu->addSeparator();
    QAction* activateAct = displayMenu->addAction(icons::check(EyeState::PartlyHidden), "&Activate / deactivate selection", this,
                                                  &MainWindow::toggleSelectionSelectable);
    activateAct->setShortcut(Qt::Key_C);
    // Pure Activate and Deactivate (issue 150), like Show / Hide.
    displayMenu->addAction(icons::check(EyeState::Visible), "Activate selection", this,
                           [this] { setSelectionFlags(false, false, true, true); });
    displayMenu->addAction(icons::check(EyeState::Hidden), "Deactivate selection", this,
                           [this] { setSelectionFlags(false, false, true, false); });
    QAction* activateOnlyAct = myActivateOnlyAct = displayMenu->addAction(icons::check(EyeState::Visible), "Activate o&nly selection", this,
                                                          &MainWindow::selectableOnlySelection);
    activateOnlyAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_C));
    displayMenu->addSeparator();
    // Display of the selected objects (or faces / solids): points, edges and
    // faces, cumulative toggles (pressed = shown by the first of the selection);
    // then presets setting edges and faces; Reset display: faces / solids
    // display like their object again.
    const std::pair<int, const char*> flagActs[] = {
        {kShowPoints, "Points"}, {kShowEdges, "Edges"}, {kShowFaces, "Faces"}};
    for (int i = 0; i < 3; ++i) {
        const int flag = flagActs[i].first;
        myDisplayFlagActs[i] = displayMenu->addAction(icons::displayFlag(flag), flagActs[i].second, this,
                                                      [this, flag] { toggleDisplayFlag(flag); });
        myDisplayFlagActs[i]->setCheckable(true);
    }
    for (DisplayMode m : {DisplayMode::Wireframe, DisplayMode::Shaded, DisplayMode::ShadedWithEdges}) {
        QAction* a = displayMenu->addAction(icons::displayMode(m), display::name(m), this,
                                            [this, m] { setDisplayMode(m); });
        const QKeySequence key(m == DisplayMode::ShadedWithEdges ? QKeySequence(Qt::SHIFT | Qt::Key_E)
                               : m == DisplayMode::Shaded        ? QKeySequence(Qt::Key_S)
                                                                 : QKeySequence(Qt::Key_W));
        a->setShortcut(key);
        myDisplayActions[m] = a;
    }
    myResetDisplayAct = displayMenu->addAction("Reset display", this, &MainWindow::resetSubDisplay);
    displayMenu->addSeparator();
    // Connections: on / off for the selected objects (off if the first one has them), in the active view.
    myConnectionsAct = displayMenu->addAction(icons::connections(), "Connections", this, &MainWindow::toggleConnections);
    myConnectionsAct->setCheckable(true);
    // Orientation: arrow heads showing the edges' directions, on / off like Connections.
    myOrientationAct = displayMenu->addAction(icons::orientation(), "Orientation", this, &MainWindow::toggleOrientation);
    myOrientationAct->setCheckable(true);
    // Bring to front: the selected objects drawn over everything else, in the active view.
    myFrontAct = displayMenu->addAction(icons::bringToFront(), "Bring to front", this, &MainWindow::toggleFront);
    myFrontAct->setCheckable(true);
    displayMenu->addSeparator();
    myChangeColorAct = displayMenu->addAction(icons::changeColor(), "Change &color", this,
                                              [this] { startOp(Op::ChangeColor); });
    myRandomColorsAct = displayMenu->addAction(icons::randomColors(), "Set random colors", this,
                                               &MainWindow::setRandomColors);
    myResetColorAct = displayMenu->addAction(icons::resetColor(), "Reset color", this, &MainWindow::resetColors);
    displayMenu->addSeparator();
    myTransparencyAct = displayMenu->addAction(icons::transparency(), "Transparency", this,
                                               [this] { startOp(Op::Transparency); });
    QAction* moreTransparent = displayMenu->addAction("More transparent", this, [this] { changeTransparency(0.1); });
    moreTransparent->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
    QAction* lessTransparent = displayMenu->addAction("Less transparent", this, [this] { changeTransparency(-0.1); });
    lessTransparent->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Down));
    myDeflectionAct = displayMenu->addAction(icons::deflection(), "Display precision", this,
                                             [this] { startOp(Op::Deflection); });
    {  // these entries were in View (some in its Display mode submenu): the user's keys and toolbar labels follow them
        auto settings = openSettings();
        for (QAction* a : displayMenu->actions()) {
            const QString text = cleanMenuText(a->text());
            if (a->isSeparator() || text.isEmpty()) continue;
            for (const QString& group : {QString("shortcuts"), QString("toolbarLabels")}) {
                const QString newKey = group + "/menu/Display/" + text;
                for (const QString& from : {QString("View/"), QString("View/Display mode/")}) {
                    const QString oldKey = group + "/menu/" + from + text;
                    if (settings->contains(oldKey) && !settings->contains(newKey)) settings->setValue(newKey, settings->value(oldKey));
                    settings->remove(oldKey);
                }
            }
        }
    }
    viewMenu->addAction("New 3D view", this, [this] { setActiveView(addView()); });
    // Full screen (issue 128): the active 3D view alone; Esc leaves.
    viewMenu->addAction("Full screen", this, [this] { setFullScreenView(true); })->setShortcut(Qt::Key_F11);
    // Ctrl+Tab / Ctrl+Shift+Tab: the next / previous 3D view becomes the active one (issue 118).
    for (int step : {1, -1}) {
        QAction* a = viewMenu->addAction(step > 0 ? "Next 3D view" : "Previous 3D view", this, [this, step] {
            if (myViews.size() < 2) return;
            const auto at = std::find(myViews.begin(), myViews.end(), myViewer);
            const int i = at == myViews.end() ? 0 : int(at - myViews.begin());
            const int n = int(myViews.size());
            Viewer* next = myViews[size_t(((i + step) % n + n) % n)];
            setActiveView(next);
            for (QDockWidget* d : myViewDocks)
                if (d->isAncestorOf(next)) d->raise();  // a tabbed view comes to the front
            next->setFocus();
        });
        a->setShortcut(step > 0 ? QKeySequence(Qt::CTRL | Qt::Key_Tab) : QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab));
        a->setShortcutContext(Qt::ApplicationShortcut);
    }
    viewMenu->addAction(myDock->toggleViewAction());
    viewMenu->addAction(myOperationDock->toggleViewAction());
    viewMenu->addAction(myInfoDock->toggleViewAction());
    viewMenu->addAction(myParametersDock->toggleViewAction());
    viewMenu->addAction(myJournalDock->toggleViewAction());
    viewMenu->addAction(myLibraryDock->toggleViewAction());
    viewMenu->addAction(myCamerasDock->toggleViewAction());

    // --- New: every shape made from others or from scratch, from the lesser dimensions to the greater,
    // each type followed by its aggregation (wire after edge...: a wire is a polyline too), the compound
    // last, then the sketches and cutting planes; then Primitives (a menu and a bar) ---
    {  // the primitives were in New, the sketches in Sketch: the user's keys and toolbar labels follow them
        auto settings = openSettings();
        for (const QString& group : {QString("shortcuts"), QString("toolbarLabels")})
            for (const auto& [from, to] : {std::pair{"New/Box", "Primitives/Box"}, {"New/Cylinder", "Primitives/Cylinder"},
                                           {"New/Sphere", "Primitives/Sphere"}, {"New/Cone", "Primitives/Cone"},
                                           {"New/Torus", "Primitives/Torus"}, {"Sketch/New sketch", "New/New sketch"},
                                           {"Sketch/Edit sketch", "Edit/Edit sketch"}, {"New/Edit sketch", "Edit/Edit sketch"},
                                           {"New/Cutting plane", "New/New cutting plane"}}) {
                const QString oldKey = group + "/menu/" + from, newKey = group + "/menu/" + to;
                if (settings->contains(oldKey) && !settings->contains(newKey)) {
                    settings->setValue(newKey, settings->value(oldKey));
                    settings->remove(oldKey);
                }
            }
    }
    QMenu* newMenu = menuBar()->addMenu("&New");
    QMenu* primitivesMenu = menuBar()->addMenu("&Primitives");
    std::vector<QAction*> newActs, primitiveActs;
    QMenu* into = newMenu;
    std::vector<QAction*>* intoActs = &newActs;
    auto addNew = [&](const QIcon& icon, const QString& label, std::function<void()> f) {
        QAction* a = into->addAction(icon, label, this, std::move(f));
        intoActs->push_back(a);
        return a;
    };
    auto primitive = [this](PrimKind k) {
        return [this, k] {
            myPrimKind = k;  // previewed, created on OK, like every operation
            startOp(Op::Primitive);
        };
    };
    addNew(icons::primitive(PrimKind::Point), "New point", [this] { startOp(Op::Point); });
    addNew(icons::primitive(PrimKind::Vector), "New vector", primitive(PrimKind::Vector));
    addNew(icons::primitive(PrimKind::Edge), "New edge", [this] { startOp(Op::Edge); });
    addNew(icons::bezierPath(), "New path", [this] { startOp(Op::Path); });  // (3D, with handles)
    addNew(icons::primitive(PrimKind::Wire), "New wire", [this] { startOp(Op::Wire); });
    addNew(icons::rectangle(), "Rectangle", [this] { startOp(Op::Rectangle); });
    addNew(icons::arc(), "New arc", [this] { startOp(Op::Arc); });
    addNew(icons::circle(), "New circle", [this] { startOp(Op::Circle); });  // filled: the former Disk
    addNew(icons::ellipseArc(), "New ellipse arc", [this] { startOp(Op::EllipseArc); });
    addNew(icons::ellipse(), "New ellipse", [this] { startOp(Op::Ellipse); });
    addNew(icons::pixel(int(pixelicons::Icon::Curve)), "New curve", [this] { startOp(Op::Curve); });  // x(t), y(t), z(t)
    addNew(icons::plane(), "Plane", [this] { startOp(Op::Plane); });
    addNew(icons::primitive(PrimKind::Face), "New face", [this] { startOp(Op::Face); });
    addNew(icons::primitive(PrimKind::Shell), "New shell", [this] { startOp(Op::Shell); });
    addNew(icons::newSolid(), "New solid", [this] { startOp(Op::Solid); });
    addNew(icons::primitive(PrimKind::CompSolid), "New compsolid", [this] { startOp(Op::CompSolid); });
    addNew(icons::primitive(PrimKind::Compound), "New compound", [this] { startOp(Op::Compound); });
    newActs.push_back(newMenu->addSeparator());  // (sketches and cutting planes apart)
    addNew(icons::sketch(), "New sketch", [this] { startSketch(); });
    addNew(icons::cutPlane(), "New cutting plane", [this] { startOp(Op::CutPlane); });  // (issue 173)
    addNew(icons::pixel(int(pixelicons::Icon::Text)), "New text", [this] { startOp(Op::Text); });
    newMenu->addSeparator();  // (New folder: the tree's button)
    newMenu->addAction("To folder", this, &MainWindow::compoundToCollection);
    newMenu->addAction("To wire", this, [this] { collectionTo(PrimKind::Wire); });
    newMenu->addAction("To shell", this, [this] { collectionTo(PrimKind::Shell); });
    newMenu->addAction("To compsolid", this, [this] { collectionTo(PrimKind::CompSolid); });
    newMenu->addAction("To compound", this, &MainWindow::collectionToCompound);
    into = primitivesMenu;
    intoActs = &primitiveActs;
    for (PrimKind k : kPrimitives)
        if (k != PrimKind::Point && k != PrimKind::Vector) addNew(icons::primitive(k), prim::kindName(k), primitive(k));

    // Duplicate: in the Edit menu, and in Modify next to Detach (below).
    QAction* duplicateAct = new QAction(icons::duplicate(), "Duplicate", this);
    connect(duplicateAct, &QAction::triggered, this, [this] { startOp(Op::Duplicate); });
    duplicateAct->setShortcut(QKeySequence("Ctrl+D"));
    editMenu->insertAction(editMenu->actions().value(3), duplicateAct);  // after Undo / Redo
    // (Projection: Transform; Normal, Closest points: Measure; Restore: Modify.)

    // --- Generate: shapes swept from other shapes ---
    QMenu* generateMenu = menuBar()->addMenu("&Generate");
    std::vector<QAction*> generateActs;
    QAction* extrusionAct = generateMenu->addAction(icons::extrusion(), "Extrusion", this,
                                                    [this] { startOp(Op::Extrusion); });
    generateActs.push_back(extrusionAct);
    QAction* revolutionAct = generateMenu->addAction(icons::revolution(), "Revolution", this,
                                                     [this] { startOp(Op::Revolution); });
    generateActs.push_back(revolutionAct);
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::Sweep)), "Sweep", this, [this] { startOp(Op::Sweep); }));
    generateActs.push_back(generateMenu->addAction(icons::filling(), "Filling", this, [this] { startOp(Op::Filling); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::LoftOutlines)), "Loft from outlines", this, [this] { startOp(Op::LoftOutlines); }));
    generateActs.push_back(generateMenu->addAction(icons::block(), "Block", this, [this] { startOp(Op::Block); }));
    generateActs.push_back(generateMenu->addAction(icons::offset(), "Offset", this, [this] { startOp(Op::Offset); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::Ruled)), "Ruled surface", this, [this] { startOp(Op::Ruled); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::Blend)), "Blend", this, [this] { startOp(Op::Blend); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::Deform)), "Deform face", this, [this] { startOp(Op::Deform); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::FitSurface)), "Fit surface", this, [this] { startOp(Op::FitSurface); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::ExtendFace)), "Extend face", this, [this] { startOp(Op::Extend); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::TrimSurfaces)), "Trim surfaces", this, [this] { startOp(Op::TrimSurfaces); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::FaceFillet)), "Rolling fillet", this, [this] { startOp(Op::FaceFillet); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::Wrap)), "Wrap", this, [this] { startOp(Op::Wrap); }));
    generateActs.push_back(generateMenu->addAction(icons::pixel(int(pixelicons::Icon::Flatten)), "Flatten", this, [this] { startOp(Op::Flatten); }));

    // --- Modify: the objects themselves change (in place) ---
    QMenu* modifyMenu = menuBar()->addMenu("&Modify");
    std::vector<QAction*> modifyActs;
    QAction* splitAct = modifyMenu->addAction(icons::split(), "Split", this,
                                              [this] { startOp(Op::Split); });
    modifyActs.push_back(splitAct);
    modifyActs.push_back(modifyMenu->addAction(icons::fillet(), "Fillet", this, [this] { startOp(Op::Fillet); }));
    modifyActs.push_back(modifyMenu->addAction(icons::chamfer(), "Chamfer", this, [this] { startOp(Op::Chamfer); }));
    modifyMenu->addSeparator();
    modifyActs.push_back(nullptr);  // (a separator on the bar)
    modifyActs.push_back(modifyMenu->addAction(icons::sew(), "Sewing", this, [this] { startOp(Op::Sew); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::Hollow)), "Hollow", this, [this] { startOp(Op::Hollow); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::Thread)), "Thread", this, [this] { startOp(Op::Thread); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::GearTooth)), "Gear teeth", this, [this] { startOp(Op::Gear); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::Taper)), "Taper faces", this, [this] { startOp(Op::Taper); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::Rebuild)), "Rebuild", this, [this] { startOp(Op::Rebuild); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::Match)), "Match surface", this, [this] { startOp(Op::Match); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::Patch)), "Patch", this, [this] { startOp(Op::Patch); }));
    modifyActs.push_back(modifyMenu->addAction(icons::pixel(int(pixelicons::Icon::Holes)), "Holes", this, [this] { startOp(Op::Hole); }));
    modifyActs.push_back(modifyMenu->addAction(icons::restore(), "Restore", this, [this] { startOp(Op::Restore); }));
    modifyActs.push_back(modifyMenu->addAction(icons::reverseEdges(), "Reverse", this,
                                               [this] { startOp(Op::ReverseEdges); }));  // edges and faces
    modifyActs.push_back(modifyMenu->addAction(icons::mergeEdges(), "Merge", this,
                                               [this] { startOp(Op::MergeEdges); }));  // edges (issue 204), faces
    modifyMenu->addSeparator();
    modifyActs.push_back(nullptr);
    QAction* addSubAct = modifyMenu->addAction(icons::addSubShapes(), "Add sub-shapes", this,
                                               [this] { startOp(Op::AddSubShapes); });
    modifyActs.push_back(addSubAct);
    myDetachAct = modifyMenu->addAction(icons::detach(), "Detach", this, [this] { startOp(Op::Detach); });
    modifyActs.push_back(myDetachAct);
    modifyMenu->addAction(duplicateAct);  // (very much like Detach)
    modifyActs.push_back(duplicateAct);
    QAction* removeSubAct = modifyMenu->addAction(icons::removeSubShapes(), "Remove sub-shapes", this,
                                                  [this] { startOp(Op::RemoveSubShapes); });
    modifyActs.push_back(removeSubAct);

    // --- Measure: dimensions (objects of the tree; drag a label to move it) ---
    QMenu* measureMenu = menuBar()->addMenu("Mea&sure");
    std::vector<QAction*> measureActs;
    const std::tuple<Op, const char*, const char*> measures[] = {
        {Op::MeasureDistance, "Distance", "Distance between two points, or along X / Y / Z"},
        {Op::MeasureAngle, "Angle", "Angle between two straight edges"},
        {Op::MeasureRadius, "Radius", "Radius of an arc or a circle"}};
    int measureType = 0;
    for (const auto& [op, label, tip] : measures) {
        const Op o = op;
        QAction* a = measureMenu->addAction(icons::measure(measureType++), label, this,
                                            [this, o] { startOp(o); });
        measureActs.push_back(a);
    }
    measureActs.push_back(measureMenu->addAction(icons::normal(), "Normal", this, [this] { startOp(Op::Normal); }));
    measureActs.push_back(measureMenu->addAction(icons::tangent(), "Tangent", this, [this] { startOp(Op::Tangent); }));
    measureActs.push_back(measureMenu->addAction(icons::curvature(), "Curvature", this, [this] { startOp(Op::Curvature); }));
    measureActs.push_back(measureMenu->addAction(icons::zebra(), "Continuity", this, [this] { startOp(Op::Continuity); }));
    measureActs.push_back(measureMenu->addAction(icons::pixel(int(pixelicons::Icon::MassProps)), "Mass properties", this, [this] { startOp(Op::MassProps); }));
    measureActs.push_back(measureMenu->addAction(icons::pixel(int(pixelicons::Icon::Deviation)), "Deviation", this, [this] { startOp(Op::Deviation); }));
    measureActs.push_back(measureMenu->addAction(icons::pixel(int(pixelicons::Icon::DraftAnalysis)), "Draft analysis", this, [this] { startOp(Op::Draft); }));
    measureActs.push_back(
        measureMenu->addAction(icons::closestPoints(), "Closest points", this, [this] { startOp(Op::ClosestPoints); }));
    measureActs.push_back(measureMenu->addAction(icons::boundary(), "Get boundary shapes", this,
                                                 [this] { startOp(Op::Boundary); }));

    // --- Mesh: meshes of the objects, for viewing (in memory; their settings saved) ---
    QMenu* meshMenu = menuBar()->addMenu("Mes&h");
    QAction* triangulateAct =
        meshMenu->addAction(icons::triangulate(), "Triangulate", this, [this] { startOp(Op::Triangulate); });
    triangulateAct->setProperty("shortLabel", "Mesh");
    QAction* clearMeshAct = meshMenu->addAction(icons::clearMesh(), "Clear mesh", this, [this] { clearMeshes(); });
    clearMeshAct->setProperty("shortLabel", "Clear");
    meshMenu->addAction("Show mesh", this, [this] { setMeshesShown(selectedObjects(), true); });
    meshMenu->addAction("Hide mesh", this, [this] { setMeshesShown(selectedObjects(), false); });
    QAction* meshEdgesAct = meshMenu->addAction(icons::meshEdges(), "Triangle edges");
    meshEdgesAct->setProperty("shortLabel", "Edges");
    meshEdgesAct->setCheckable(true);
    myMeshEdges = openSettings()->value("mesh/triangleEdges", false).toBool();
    meshEdgesAct->setChecked(myMeshEdges);
    connect(meshEdgesAct, &QAction::toggled, this, [this](bool on) {
        myMeshEdges = on;
        openSettings()->setValue("mesh/triangleEdges", on);
        for (auto& [id, m] : myMeshes)
            if (auto prs = Handle(meshview::Presentation)::DownCast(m.prs); !prs.IsNull()) {
                prs->setLook(prs->color(), on, gMeshEdgeWidth);
                if (myViewer->context()->IsDisplayed(prs)) myViewer->context()->Redisplay(prs, Standard_False);
            }
        for (Viewer* v : myViews) v->view()->Redraw();
    });

    // --- Boolean: new objects from others ---
    QMenu* booleanMenu = menuBar()->addMenu("&Boolean");  // Alt+O: OK of the panels
    std::vector<QAction*> booleanActs;
    const std::tuple<Op, QIcon, const char*, const char*> booleans[] = {
        {Op::Fuse, icons::fuse(), "Fuse", "Union of the shapes (a new object)"},
        {Op::Common, icons::common(), "Common", "Intersection of the shapes (a new object)"},
        {Op::Cut, icons::cut(), "Cut", "The shapes minus the tools (a new object)"}};
    for (const auto& [op, icon, label, tip] : booleans) {
        const Op o = op;
        QAction* a = booleanMenu->addAction(icon, label, this, [this, o] { startOp(o); });
        booleanActs.push_back(a);
    }

    // --- Sheet metal: flanges bent along a plate's edges, the plate unfolded ---
    QMenu* sheetMenu = menuBar()->addMenu("S&heet metal");
    std::vector<QAction*> sheetActs;
    sheetActs.push_back(sheetMenu->addAction(icons::pixel(int(pixelicons::Icon::Flange)), "Flange", this, [this] { startOp(Op::Flange); }));
    sheetActs.push_back(sheetMenu->addAction(icons::pixel(int(pixelicons::Icon::Bend)), "Bend", this, [this] { startOp(Op::Bend); }));
    sheetActs.push_back(sheetMenu->addAction(icons::pixel(int(pixelicons::Icon::Unfold)), "Unfold", this, [this] { startOp(Op::Unfold); }));

    // --- Assembly: mates between parts, solved (the parts moved) ---
    QMenu* assemblyMenu = menuBar()->addMenu("Assembl&y");
    std::vector<QAction*> assemblyActs;
    using PI = pixelicons::Icon;
    auto assemblyAct = [&](QMenu* menu, PI icon, const QString& title, Op op) {
        assemblyActs.push_back(menu->addAction(icons::pixel(int(icon)), title, this, [this, op] { startOp(op); }));
    };
    // Joints first (the motion left between two parts), then what drives them, then the geometric mates (placing).
    assemblyAct(assemblyMenu, PI::JointRigid, "Rigid", Op::JointRigid);
    assemblyAct(assemblyMenu, PI::JointRevolute, "Revolute", Op::JointRevolute);
    assemblyAct(assemblyMenu, PI::JointSlider, "Slider", Op::JointSlider);
    assemblyAct(assemblyMenu, PI::JointCylindrical, "Cylindrical", Op::JointCylindrical);
    assemblyAct(assemblyMenu, PI::JointPlanar, "Planar", Op::JointPlanar);
    assemblyAct(assemblyMenu, PI::JointBall, "Ball", Op::JointBall);
    assemblyAct(assemblyMenu, PI::JointHelical, "Helical", Op::JointHelical);
    assemblyAct(assemblyMenu, PI::JointPoint, "Point contact", Op::JointPoint);
    assemblyAct(assemblyMenu, PI::JointSphereCylinder, "Sphere-cylinder", Op::JointSphereCylinder);
    assemblyAct(assemblyMenu, PI::JointLine, "Line contact", Op::JointLine);
    assemblyAct(assemblyMenu, PI::JointPin, "Pin in sphere", Op::JointPin);
    assemblyMenu->addSeparator();
    assemblyAct(assemblyMenu, PI::Gear, "Gear mate", Op::MateGear);
    assemblyAct(assemblyMenu, PI::Rack, "Rack mate", Op::MateRack);
    assemblyAct(assemblyMenu, PI::Belt, "Belt", Op::MateBelt);
    assemblyAct(assemblyMenu, PI::MotorRotation, "Rotation motor", Op::MotorRotation);
    assemblyAct(assemblyMenu, PI::MotorTranslation, "Translation motor", Op::MotorTranslation);
    assemblyMenu->addSeparator();
    {
        QMenu* geometric = assemblyMenu->addMenu("Geometric");
        assemblyAct(geometric, PI::ConstraintCoincident, "Coincident", Op::MateCoincident);
        assemblyAct(geometric, PI::ConstraintParallel, "Parallel", Op::MateParallel);
        assemblyAct(geometric, PI::ConstraintPerpendicular, "Perpendicular", Op::MatePerpendicular);
        assemblyAct(geometric, PI::MateConcentric, "Concentric", Op::MateConcentric);
        assemblyAct(geometric, PI::ConstraintDistance, "Distance", Op::MateDistance);
        assemblyAct(geometric, PI::ConstraintAngle, "Angle", Op::MateAngle);
        assemblyAct(geometric, PI::ConstraintAnchor, "Fix", Op::MateFix);
    }
    assemblyMenu->addSeparator();
    assemblyAct(assemblyMenu, PI::DragAssembly, "Drag assembly", Op::AssemblyDrag);
    assemblyAct(assemblyMenu, PI::TimePlay, "Play assembly", Op::AssemblyPlay);
    assemblyAct(assemblyMenu, PI::Touch, "Touch", Op::Touch);
    assemblyActs.push_back(assemblyMenu->addAction(icons::updateParametric(), "Solve assembly", this, [this] {
        QString report;
        solveMates(&report);
        statusBar()->showMessage(report, 8000);
    }));
    assemblyAct(assemblyMenu, PI::Interferences, "Interferences", Op::Interference);
    assemblyAct(assemblyMenu, PI::Explode, "Exploded view", Op::Explode);

    // --- Transform: translation / rotation of the selected objects ---
    QMenu* transformMenu = menuBar()->addMenu("&Transform");
    QAction* translateAct = transformMenu->addAction(icons::translation(), "&Translation", this,
                                                     [this] { startOp(Op::Translation); });
    QAction* rotateAct = transformMenu->addAction(icons::rotation(), "&Rotation", this,
                                                  [this] { startOp(Op::Rotation); });
    // Scale third (it moved here from Modify); Move to is the Translation's "Position" tab.
    QAction* scaleAct = transformMenu->addAction(icons::scale(), "Scale", this, [this] { startOp(Op::Scale); });
    QAction* mirrorAct = transformMenu->addAction(icons::mirror(), "M&irror", this, [this] { startOp(Op::Mirror); });
    QAction* projectionAct =
        transformMenu->addAction(icons::projection(), "Projection", this, [this] { startOp(Op::Projection); });
    QAction* flowAct = transformMenu->addAction(icons::pixel(int(pixelicons::Icon::Flow)), "Flow along curve", this,
                                                [this] { startOp(Op::Flow); });
    // (No "with the mouse" entries: translation, rotation, extrusion, revolution and scale
    // start their mouse mode by themselves, tryStartMouseMode.)
    mySelectionActions = {exportAct};
    myExportAct = exportAct;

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
        connect(a, &QAction::toggled, this, [this, t](bool on) { setSubShapeSelectable(t, on); });
        selectActs.push_back(a);
        mySubShapeActions[t] = a;
    }
    // Whole objects: no sub-shape mode (key 5); checked while none is active.
    myWholeObjectsAct = selectMenu->addAction(icons::subShapeType(TopAbs_SHAPE), "Whole objects");
    myWholeObjectsAct->setCheckable(true);
    myWholeObjectsAct->setChecked(true);
    connect(myWholeObjectsAct, &QAction::triggered, this, [this] {
        setSubShapeTypes({});
        myWholeObjectsAct->setChecked(true);  // a click on it never unchecks it
    });
    selectActs.push_back(myWholeObjectsAct);
    // Selection channels: four independent selections.
    editMenu->addSeparator();
    selectActs.push_back(nullptr);
    auto* channelGroup = new QActionGroup(this);
    for (int i = 0; i < kChannels; ++i) {
        QAction* a = editMenu->addAction(icons::channel(i + 1, gTheme.channels[i]),
                                         QString("Selection channel %1").arg(i + 1));
        a->setCheckable(true);
        a->setChecked(i == 0);
        channelGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { setActiveChannel(i); });
        myChannelActs[i] = a;
        selectActs.push_back(a);
    }
    // Cumulative selection: clicks add to / remove from it (none pressed: replace).
    editMenu->addSeparator();
    myAddSelectionAct = editMenu->addAction(icons::selectionAdd(), "Add to selection");
    myRemoveSelectionAct = editMenu->addAction(icons::selectionRemove(), "Remove from selection");
    for (QAction* a : {myAddSelectionAct, myRemoveSelectionAct}) {
        a->setCheckable(true);
        connect(a, &QAction::toggled, this, [this, a](bool on) {
            QAction* other = a == myAddSelectionAct ? myRemoveSelectionAct : myAddSelectionAct;
            if (on) {
                QSignalBlocker block(other);
                other->setChecked(false);
            }
            setSelectMode(!on ? SelectMode::Replace
                              : a == myAddSelectionAct ? SelectMode::Add : SelectMode::Remove);
        });
    }
    QAction* emptySelectionAct =
        editMenu->addAction(icons::selectionEmpty(), "Empty selection", this, &MainWindow::emptySelection);
    QAction* inContactAct = editMenu->addAction(icons::selectInContact(), "Select all in contact", this,
                                                &MainWindow::selectInContact);
    // Circle selection (Blender-like brush, see Viewer::setCircleSelection).
    // (Out of the interface, 2026-12-25: too slow or buggy in production. Its action exists, in no menu or bar.)
    QAction* circleAct = new QAction(icons::circleSelection(), "Circle selection", this);
    circleAct->setCheckable(true);
    circleAct->setShortcut(Qt::Key_O);
    connect(circleAct, &QAction::toggled, this, [this](bool on) {
        for (Viewer* v : myViews) v->setCircleSelection(on);
    });
    myCircleAct = circleAct;
    selectActs.push_back(nullptr);  // separator in the toolbar
    selectActs.push_back(myAddSelectionAct);
    selectActs.push_back(myRemoveSelectionAct);
    selectActs.push_back(emptySelectionAct);
    selectActs.push_back(inContactAct);
    selectActs.push_back(nullptr);

    editMenu->addSeparator();
    editMenu->addAction("&Keyboard shortcuts...", this, [this] { showShortcuts(); });
    editMenu->addAction("&Preferences...", this, [this] { showPreferences(); });

    // --- Help ---
    QMenu* helpMenu = menuBar()->addMenu("&Help");
    helpMenu->addAction("&Mouse controls", this, &MainWindow::showMouseControls);
    helpMenu->addAction("&Demos", this, [this] { showDemos(); });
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
    // Undo / Redo buttons (the palette): grayed when there is nothing to undo / redo (the menu's own stay enabled:
    // Ctrl+Z also resets an open operation).
    myUndoButton = new QAction(icons::pixel(int(pixelicons::Icon::Undo)), "Undo", this);
    connect(myUndoButton, &QAction::triggered, this, &MainWindow::undo);
    myRedoButton = new QAction(icons::pixel(int(pixelicons::Icon::Redo)), "Redo", this);
    connect(myRedoButton, &QAction::triggered, this, &MainWindow::redo);
    fileBar->addAction(myUndoButton);
    fileBar->addAction(myRedoButton);
    fileBar->addSeparator();
    fileBar->addAction(importAct);
    fileBar->addAction(exportAct);
    fileBar->addAction(batchExportAct);

    QToolBar* viewBar = addToolBar("View");
    viewBar->setObjectName("ViewToolbar");
    viewBar->setIconSize(iconSize);
    // Fit, standard views and rotation center are on each 3D view's own bar
    // (createViewBar); here, what applies to every view.
    viewBar->addAction(hoverAct);

    QToolBar* displayBar = addToolBar("Display");
    displayBar->setObjectName("DisplayToolbar");
    displayBar->setIconSize(iconSize);
    for (QAction* a : myDisplayFlagActs) displayBar->addAction(a);
    displayBar->addSeparator();
    for (DisplayMode m : {DisplayMode::Wireframe, DisplayMode::Shaded, DisplayMode::ShadedWithEdges})
        displayBar->addAction(myDisplayActions[m]);
    displayBar->addSeparator();
    displayBar->addAction(myFrontAct);  // (connections and orientation: with Measure)
    displayBar->addSeparator();
    displayBar->addAction(myChangeColorAct);
    displayBar->addAction(myRandomColorsAct);
    displayBar->addAction(myTransparencyAct);
    displayBar->addAction(myDeflectionAct);
    updateDisplayActions();

    QToolBar* selectBar = addToolBar("Selection");
    selectBar->setObjectName("SelectionToolbar");
    selectBar->setIconSize(iconSize);
    for (QAction* a : selectActs) {
        if (a) selectBar->addAction(a);
        else selectBar->addSeparator();
    }

    QToolBar* newBar = addToolBar("New");
    newBar->setObjectName("NewToolbar");
    newBar->setIconSize(iconSize);
    for (QAction* a : newActs) newBar->addAction(a);
    QToolBar* primitivesBar = addToolBar("Primitives");
    primitivesBar->setObjectName("PrimitivesToolbar");
    primitivesBar->setIconSize(iconSize);
    for (QAction* a : primitiveActs) primitivesBar->addAction(a);

    QToolBar* generateBar = addToolBar("Generate");
    generateBar->setObjectName("GenerateToolbar");
    generateBar->setIconSize(iconSize);
    for (QAction* a : generateActs) generateBar->addAction(a);

    QToolBar* transformBar = addToolBar("Transform");
    transformBar->setObjectName("TransformToolbar");
    transformBar->setIconSize(iconSize);
    transformBar->addAction(translateAct);
    transformBar->addAction(rotateAct);
    transformBar->addAction(scaleAct);
    transformBar->addAction(mirrorAct);
    transformBar->addAction(projectionAct);
    transformBar->addAction(flowAct);

    QToolBar* modifyBar = addToolBar("Modify");
    modifyBar->setObjectName("ModifyToolbar");
    modifyBar->setIconSize(iconSize);
    for (QAction* a : modifyActs) {
        if (a) modifyBar->addAction(a);
        else modifyBar->addSeparator();
    }
    QToolBar* measureBar = addToolBar("Measure");
    measureBar->setObjectName("MeasureToolbar");
    measureBar->setIconSize(iconSize);
    for (QAction* a : measureActs) measureBar->addAction(a);
    measureBar->addSeparator();
    measureBar->addAction(myConnectionsAct);
    measureBar->addAction(myOrientationAct);
    QToolBar* meshBar = addToolBar("Mesh");
    meshBar->setObjectName("MeshToolbar");
    meshBar->setIconSize(iconSize);
    meshBar->addAction(triangulateAct);
    meshBar->addAction(clearMeshAct);
    meshBar->addAction(meshEdgesAct);
    QToolBar* booleanBar = addToolBar("Boolean");
    booleanBar->setObjectName("BooleanToolbar");
    booleanBar->setIconSize(iconSize);
    for (QAction* a : booleanActs) booleanBar->addAction(a);
    QToolBar* sheetBar = addToolBar("Sheet metal");
    sheetBar->setObjectName("SheetMetalToolbar");
    sheetBar->setIconSize(iconSize);
    for (QAction* a : sheetActs) sheetBar->addAction(a);
    QToolBar* assemblyBar = addToolBar("Assembly");
    assemblyBar->setObjectName("AssemblyToolbar");
    assemblyBar->setIconSize(iconSize);
    for (QAction* a : assemblyActs) assemblyBar->addAction(a);
    QToolBar* parametricBar = addToolBar("Parametric");
    parametricBar->setObjectName("ParametricToolbar");
    parametricBar->setIconSize(iconSize);
    parametricBar->addAction(myEditAct);  // Edit
    parametricBar->addAction(myEditSketchAct);
    parametricBar->addAction(myUpdateAct);
    parametricBar->addAction(myUpdateAllAct);

    // The toolbars into tabs under the menu bar (ToolTabs), no longer QMainWindow's; the pinned row (right of the tabs)
    // starts with selection, pre-selection, display.
    setupToolTabs({fileBar, newBar, primitivesBar, generateBar, transformBar, modifyBar, measureBar, meshBar, booleanBar,
                   sheetBar, assemblyBar, parametricBar, selectBar, viewBar, displayBar});

}

void MainWindow::setupToolTabs(const std::vector<QToolBar*>& bars) {
    myMenuBar = menuBar();
    // The former toolbars are the palette's categories now (kept hidden: their actions, their labels).
    for (QToolBar* bar : bars) {
        removeToolBar(bar);
        bar->hide();
    }
    myCatalogBars = bars;
    myToolTabs = new ToolTabs;
    // The menu widget: the menu bar, the tabs under it.
    auto* top = new QWidget;
    auto* column = new QVBoxLayout(top);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(myMenuBar);
    column->addWidget(myToolTabs);
    setMenuWidget(top);
    connect(myToolTabs, &ToolTabs::changed, this, &MainWindow::saveToolTabs);
    connect(myToolTabs, &ToolTabs::newTabAsked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, "New tab", "Name", QLineEdit::Normal, "Tab", &ok);
        if (ok && !name.trimmed().isEmpty()) myToolTabs->addTab(name.trimmed());
    });
    connect(myToolTabs, &ToolTabs::renameAsked, this, [this](int index) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Rename tab", "Name", QLineEdit::Normal,
                                                   myToolTabs->tabs()[size_t(index)].name, &ok);
        if (ok) myToolTabs->renameTab(index, name);
    });
    connect(myToolTabs, &ToolTabs::labelAsked, this, [this](const QString& id) { editToolbarLabels(this, id); });
    connect(myToolTabs, &ToolTabs::shortcutAsked, this, [this](const QString& id) { showShortcuts(id); });
}

/// The palette and the tabs' buttons (once the shortcut registry gives the buttons their ids).
void MainWindow::loadToolTabs() {
    if (!myToolTabs) return;
    std::vector<ToolTabs::Category> catalog;
    for (QToolBar* bar : myCatalogBars) {
        ToolTabs::Category c{bar->windowTitle(), {}};
        for (QAction* a : bar->actions()) c.actions.push_back(a->isSeparator() ? nullptr : a);
        catalog.push_back(c);
    }
    myToolTabs->setCatalog(catalog, [this](QAction* a) { return toolbarActionId(a); });
    // A former group: its buttons, its separators.
    auto groupItems = [this](const QString& group) {
        QStringList items;
        for (QToolBar* bar : myCatalogBars)
            if (bar->objectName() == group)
                for (QAction* a : bar->actions()) {
                    if (a->isSeparator()) {
                        if (!items.isEmpty() && items.back() != ToolTabs::kSeparator) items << ToolTabs::kSeparator;
                    } else {
                        items << toolbarActionId(a);
                    }
                }
        return items;
    };
    auto fromGroups = [&](const QStringList& groups) {
        QStringList items;
        for (const QString& g : groups) {
            const QStringList more = groupItems(g);
            if (more.isEmpty()) continue;
            if (!items.isEmpty()) items << ToolTabs::kSeparator;
            items << more;
        }
        return items;
    };
    const auto settings = openSettings();
    std::vector<ToolTabs::Tab> tabs;
    for (const QJsonValue& v : QJsonDocument::fromJson(settings->value("toolTabs/tabs").toByteArray()).array()) {
        const QJsonObject o = v.toObject();
        ToolTabs::Tab t;
        t.name = o["name"].toString();
        if (o.contains("items")) {
            for (const QJsonValue& i : o["items"].toArray()) t.items << i.toString();
        } else {  // (saved with groups: their buttons now)
            QStringList groups;
            for (const QJsonValue& g : o["groups"].toArray()) groups << g.toString();
            t.items = fromGroups(groups);
        }
        tabs.push_back(t);
    }
    if (tabs.empty()) {
        const std::vector<std::pair<QString, QStringList>> first = {
            {"Home", {"FileToolbar"}},
            {"Create", {"NewToolbar", "PrimitivesToolbar", "GenerateToolbar"}},
            {"Modify", {"ModifyToolbar", "TransformToolbar", "BooleanToolbar"}},
            {"Analyze", {"MeasureToolbar", "MeshToolbar"}},
            {"Sheet metal", {"SheetMetalToolbar"}},
            {"Assembly", {"AssemblyToolbar"}},
            {"Parametric", {"ParametricToolbar"}}};
        for (const auto& [name, groups] : first) tabs.push_back({name, fromGroups(groups)});
    }
    // The pinned row first: setTabs may save everything (the current tab changing).
    const QJsonDocument pinned = QJsonDocument::fromJson(settings->value("toolTabs/pinned").toByteArray());
    if (pinned.isArray()) myToolTabs->setPinned(QVariant(pinned.array().toVariantList()).toStringList());
    else myToolTabs->setPinned(fromGroups({"SelectionToolbar", "ViewToolbar", "DisplayToolbar"}));
    myToolTabs->setTabs(tabs, settings->value("toolTabs/current", 0).toInt());
}

std::vector<QToolBar*> MainWindow::allToolbars() const {
    std::vector<QToolBar*> bars;
    for (QToolBar* bar : findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly)) bars.push_back(bar);
    if (myToolTabs)
        for (QToolBar* bar : myToolTabs->findChildren<QToolBar*>()) bars.push_back(bar);
    return bars;
}

void MainWindow::saveToolTabs() {
    if (!myToolTabs) return;
    QJsonArray tabs;
    for (const ToolTabs::Tab& t : myToolTabs->tabs())
        tabs.append(QJsonObject{{"name", t.name}, {"items", QJsonArray::fromStringList(t.items)}});
    const auto settings = openSettings();
    settings->setValue("toolTabs/tabs", QJsonDocument(tabs).toJson(QJsonDocument::Compact));
    settings->setValue("toolTabs/current", myToolTabs->currentTab());
    settings->setValue("toolTabs/pinned", QJsonDocument(QJsonArray::fromStringList(myToolTabs->pinned())).toJson(QJsonDocument::Compact));
}

namespace {
QString cleanText(const QString& text) { return cleanMenuText(text); }
}  // namespace

/// Every menu entry (with the menu it is in), plus the keys without a menu
/// entry: the click key and keyboard navigation (no key by default).
void MainWindow::buildShortcutRegistry() {
    DLOG_SLOW("MainWindow::buildShortcutRegistry");
    myShortcuts.clear();
    std::function<void(QMenu*, const QString&)> walk = [&](QMenu* menu, const QString& path) {
        for (QAction* a : menu->actions()) {
            if (a->isSeparator()) continue;
            const QString text = cleanText(a->text());
            if (text.isEmpty()) continue;
            if (a->menu()) {
                walk(a->menu(), path + "/" + text);
                continue;
            }
            // The same action in two menus (Duplicate): one entry.
            if (std::any_of(myShortcuts.begin(), myShortcuts.end(),
                            [a](const ShortcutEntry& e) { return e.action == a; }))
                continue;
            myShortcuts.push_back({"menu/" + path + "/" + text, path, text, a->shortcut(), a, -1});
        }
    };
    for (QAction* top : myMenuBar->actions())
        if (top->menu()) walk(top->menu(), cleanText(top->text()));
    // Default keys (issue 220, the user's): over the menus' own ("" = none).
    static const std::map<QString, QString> defaultKeys = {
        {"menu/Display/Activate / deactivate selection", ""},
        {"menu/Display/Hide selection", "H"},
        {"menu/Display/Shading", ""},
        {"menu/Display/Shading with edges", ""},
        {"menu/Display/Show / hide selection", ""},
        {"menu/Display/Show only selection", "Ctrl+H"},
        {"menu/Display/Show selection", "Shift+H"},
        {"menu/Edit/Add to selection", "+"},
        {"menu/Edit/Circle selection", "C"},
        {"menu/Edit/Redo", "Ctrl+Shift+Z"},
        {"menu/Edit/Remove from selection", "-"},
        {"menu/File/Batch export...", "Ctrl+E"},
        {"menu/File/Export...", ""},
        {"menu/Generate/Extrusion", "E"},
        {"menu/Generate/Revolution", "Shift+R"},
        {"menu/Modify/Detach", "D"},
        {"menu/Modify/Split", "Shift+S"},
        {"menu/New/New face", "F"},
        {"menu/Transform/Rotation", "R"},
        {"menu/Transform/Scale", "S"},
        {"menu/Transform/Translation", "T"},
        {"menu/View/Fit all", ""},
        {"menu/View/Highlight under cursor", "P"},
        {"menu/View/Save image of the view...", "Shift+E"},
    };
    for (ShortcutEntry& e : myShortcuts)
        if (const auto it = defaultKeys.find(e.id); it != defaultKeys.end()) {
            e.defaultKey = QKeySequence(it->second, QKeySequence::PortableText);
            if (e.action) e.action->setShortcut(e.defaultKey);
        }
    const QString keys = "Keys";
    myShortcuts.push_back({"key/click", keys, "Left mouse button", QKeySequence(Qt::Key_M), nullptr, -2});
    const std::pair<int, const char*> nav[] = {{kKeyForward, "Navigation: zoom in"},
                                               {kKeyBackward, "Navigation: zoom out"},
                                               {kKeyLeft, "Navigation: left"},
                                               {kKeyRight, "Navigation: right"},
                                               {kKeySpace, "Navigation: orbit (held)"}};
    for (const auto& [role, label] : nav)
        myShortcuts.push_back({QString("key/nav%1").arg(role), keys, label, QKeySequence(), nullptr, role});
    // Operation panels: keys of their buttons (Cancel is Esc, fixed).
    const QString panel = "Operation panel";
    // (Alt+A: under the fingers, as Salome's Apply and Close; Return / Ctrl+Return as well)
    myShortcuts.push_back({"panel/ok", panel, "OK", QKeySequence(Qt::ALT | Qt::Key_A), nullptr, kRolePanelOk});
    myShortcuts.push_back({"panel/ok2", panel, "OK (another key)", QKeySequence(Qt::Key_Return), nullptr, kRolePanelOk2});
    myShortcuts.push_back({"panel/again", panel, "OK & Continue", QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_A), nullptr,
                           kRolePanelAgain});
    myShortcuts.push_back({"panel/again2", panel, "OK & Continue (another key)", QKeySequence(Qt::CTRL | Qt::Key_Return),
                           nullptr, kRolePanelAgain2});
    myShortcuts.push_back({"panel/cancel", panel, "Cancel", QKeySequence(Qt::Key_Escape), nullptr, kRolePanelCancel});
}

QString MainWindow::toolbarActionId(QAction* action) const {
    for (const ShortcutEntry& e : myShortcuts)
        if (e.action == action) return e.id;
    for (QToolBar* bar : allToolbars())
        if (bar->actions().contains(action)) return "toolbar/" + bar->objectName() + "/" + cleanText(action->text());
    return cleanText(action->text());
}

void MainWindow::applyToolbarLabels() {
    DLOG_SLOW("MainWindow::applyToolbarLabels");
    const auto s = openSettings();
    const int position = s->value("toolbar/labelPosition", 0).toInt();
    const Qt::ToolButtonStyle style = position == 1   ? Qt::ToolButtonTextUnderIcon
                                      : position == 2 ? Qt::ToolButtonTextBesideIcon
                                                      : Qt::ToolButtonIconOnly;
    QFont font = QApplication::font();
    if (const double size = s->value("toolbar/labelFontSize", 0.0).toDouble(); size > 0) font.setPointSizeF(size);
    font.setBold(s->value("toolbar/labelBold", false).toBool());
    font.setItalic(s->value("toolbar/labelItalic", false).toBool());
    // The main window's toolbars (not the 3D views' own bars).
    for (QToolBar* bar : allToolbars()) {
        bar->setToolButtonStyle(style);
        bar->setFont(font);
        for (QAction* a : bar->actions()) {
            if (a->isSeparator() || a->text().isEmpty()) continue;
            // The user's label, else a short one of its own (a->property "shortLabel"), else its name.
            const QString id = toolbarActionId(a);
            QString own = s->value("toolbarLabels/" + id).toString();
            if (own.isEmpty())
                if (const auto found = defaultToolbarLabels().find(id); found != defaultToolbarLabels().end())
                    own = found->second;
            if (own.isEmpty()) own = a->property("shortLabel").toString();
            QString name = cleanText(a->text());
            if (name.endsWith("...")) name.chop(3);
            a->setIconText(own.isEmpty() ? name : own);
        }
    }
    if (myToolTabs) myToolTabs->setButtonLook(style, font, myIconSize);
}

/// Each toolbar button's label (empty: its name).
void MainWindow::editToolbarLabels(QWidget* parent, const QString& focusId) {
    DLOG_SLOW("MainWindow::editToolbarLabels");
    QDialog dialog(parent);
    dialog.setWindowTitle("Toolbar labels");
    auto* layout = new QVBoxLayout(&dialog);
    auto* table = new QTableWidget;
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({"Button", "Label"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    const auto s = openSettings();
    std::vector<QString> ids;
    std::vector<QToolBar*> bars = allToolbars();  // the buttons shown, then every one the palette offers
    bars.insert(bars.end(), myCatalogBars.begin(), myCatalogBars.end());
    for (QToolBar* bar : bars)
        for (QAction* a : bar->actions()) {
            if (a->isSeparator() || a->text().isEmpty()) continue;
            const QString id = toolbarActionId(a);
            if (std::find(ids.begin(), ids.end(), id) != ids.end()) continue;
            ids.push_back(id);
            const int row = table->rowCount();
            table->insertRow(row);
            auto* name = new QTableWidgetItem(a->icon(), cleanText(a->text()));
            name->setFlags(Qt::ItemIsEnabled);
            table->setItem(row, 0, name);
            QString fallback = a->property("shortLabel").toString();
            if (const auto found = defaultToolbarLabels().find(id); found != defaultToolbarLabels().end())
                fallback = found->second;
            auto* label = new QTableWidgetItem(s->value("toolbarLabels/" + id, fallback).toString());
            table->setItem(row, 1, label);
        }
    if (!focusId.isEmpty())  // that button's line, ready to type
        for (size_t row = 0; row < ids.size(); ++row)
            if (ids[row] == focusId) {
                table->setCurrentCell(int(row), 1);
                table->scrollToItem(table->item(int(row), 1));
                QTimer::singleShot(0, table, [table, row] { table->editItem(table->item(int(row), 1)); });
            }
    layout->addWidget(table);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(520, 600);
    if (dialog.exec() != QDialog::Accepted) return;
    for (int row = 0; row < table->rowCount(); ++row) {
        const QString text = table->item(row, 1)->text().trimmed();
        if (text.isEmpty()) s->remove("toolbarLabels/" + ids[size_t(row)]);
        else s->setValue("toolbarLabels/" + ids[size_t(row)], text);
    }
    s->sync();
    applyToolbarLabels();
}

/// The keys saved in the preferences (or the defaults) on the actions.
void MainWindow::applyShortcuts() {
    DLOG_SLOW("MainWindow::applyShortcuts");
    const auto settings = openSettings();
    settings->beginGroup("shortcuts");
    myNavKeys.clear();
    for (const ShortcutEntry& e : myShortcuts) {
        const QKeySequence key = settings->contains(e.id)
                                     ? QKeySequence(settings->value(e.id).toString(), QKeySequence::PortableText)
                                     : e.defaultKey;
        if (e.action) e.action->setShortcut(key);
        else if (e.role == -2) myClickKey = key;
        else if (e.role == kRolePanelOk) myPanelOkKey = key;
        else if (e.role == kRolePanelAgain) myPanelAgainKey = key;
        else if (e.role == kRolePanelOk2) myPanelOkKey2 = key;
        else if (e.role == kRolePanelAgain2) myPanelAgainKey2 = key;
        else if (e.role == kRolePanelCancel) continue;  // Esc, fixed
        else myNavKeys[e.role] = key;
    }
    refreshTooltips();
}

/// Tooltips: the name, and the shortcut if any (nothing more).
void MainWindow::refreshTooltips() {
    DLOG_SLOW("MainWindow::refreshTooltips");
    for (QAction* a : findChildren<QAction*>()) {
        QString tip = cleanText(a->text());
        if (!a->shortcut().isEmpty()) tip += " (" + a->shortcut().toString(QKeySequence::NativeText) + ")";
        a->setToolTip(tip);
    }
}

/// Edit > Keyboard shortcuts: one row per menu entry and key, grouped by menu;
/// conflicts are shown in red and must be solved before OK.
void MainWindow::showShortcuts(const QString& focusId) {
    DLOG_SLOW("MainWindow::showShortcuts");
    QDialog dialog(this);
    dialog.setWindowTitle("Keyboard shortcuts");
    dialog.resize(560, 640);
    auto* layout = new QVBoxLayout(&dialog);
    auto* filter = new QLineEdit;
    filter->setPlaceholderText("Search");
    filter->setClearButtonEnabled(true);
    // Search by key: press a shortcut, only the commands using it stay.
    auto* keyFilter = new QKeySequenceEdit;
    keyFilter->setToolTip("Press a shortcut");
    auto* keyClear = new QToolButton;
    keyClear->setIcon(style()->standardIcon(QStyle::SP_LineEditClearButton));
    connect(keyClear, &QToolButton::clicked, keyFilter, &QKeySequenceEdit::clear);
    auto* searchRow = new QHBoxLayout;
    searchRow->addWidget(filter, 2);
    searchRow->addWidget(new QLabel("Key:"));
    searchRow->addWidget(keyFilter, 1);
    searchRow->addWidget(keyClear);
    layout->addLayout(searchRow);
    auto* tree = new QTreeWidget;
    tree->setColumnCount(2);
    tree->setHeaderLabels({"Command", "Shortcut"});
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    tree->header()->resizeSection(1, 190);
    tree->header()->setStretchLastSection(false);
    layout->addWidget(tree, 1);
    auto* status = new QLabel;
    status->setStyleSheet("color: #c01c28");
    layout->addWidget(status);
    auto* buttons = new QHBoxLayout;
    auto* resetAll = new QPushButton("Reset all");
    buttons->addWidget(resetAll);
    buttons->addStretch();
    auto* cancel = new QPushButton("Cancel");
    auto* ok = new QPushButton("&OK");
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);

    // Current keys.
    std::vector<QKeySequence> keys;
    for (const ShortcutEntry& e : myShortcuts)
        keys.push_back(e.action                       ? e.action->shortcut()
                       : e.role == -2                 ? myClickKey
                       : e.role == kRolePanelOk       ? myPanelOkKey
                       : e.role == kRolePanelAgain    ? myPanelAgainKey
                       : e.role == kRolePanelOk2      ? myPanelOkKey2
                       : e.role == kRolePanelAgain2   ? myPanelAgainKey2
                       : e.role == kRolePanelCancel   ? QKeySequence(Qt::Key_Escape)
                                                      : myNavKeys[e.role]);
    std::vector<QKeySequenceEdit*> edits;
    std::vector<QTreeWidgetItem*> rows;
    std::map<QString, QTreeWidgetItem*> categories;
    // Keys used by Cadeos itself, never available.
    const QList<QKeySequence> reserved = {QKeySequence(Qt::Key_Escape), QKeySequence(Qt::Key_Delete),
                                          QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)};
    auto check = [&] {
        std::map<QString, std::vector<size_t>> byKey;
        for (size_t i = 0; i < edits.size(); ++i) {
            const QKeySequence k = edits[i]->keySequence();
            if (!k.isEmpty()) byKey[k.toString(QKeySequence::PortableText)].push_back(i);
        }
        QStringList problems;
        for (size_t i = 0; i < rows.size(); ++i) rows[i]->setBackground(0, QBrush());
        for (const auto& [key, users] : byKey) {
            // Reserved keys: only the operation panel's own entries may use them.
            const bool isReserved = reserved.contains(QKeySequence(key, QKeySequence::PortableText)) &&
                                    std::any_of(users.begin(), users.end(), [&](size_t i) {
                                        return myShortcuts[i].role != kRolePanelOk &&
                                               myShortcuts[i].role != kRolePanelAgain &&
                                               myShortcuts[i].role != kRolePanelOk2 &&
                                               myShortcuts[i].role != kRolePanelAgain2 &&
                                               myShortcuts[i].role != kRolePanelCancel;
                                    });
            if (users.size() < 2 && !isReserved) continue;
            QStringList names;
            for (size_t i : users) {
                rows[i]->setBackground(0, QColor(255, 200, 200));
                names << myShortcuts[i].label;
            }
            problems << (isReserved ? QString("%1 is reserved (%2)").arg(key, names.join(", "))
                                    : QString("%1: %2").arg(key, names.join(", ")));
        }
        status->setText(problems.isEmpty() ? QString() : "Conflicts: " + problems.join("; "));
        ok->setEnabled(problems.isEmpty());
    };
    for (size_t i = 0; i < myShortcuts.size(); ++i) {
        const ShortcutEntry& e = myShortcuts[i];
        QTreeWidgetItem*& cat = categories[e.category];
        if (!cat) {
            cat = new QTreeWidgetItem(tree, {e.category});
            cat->setFirstColumnSpanned(true);
            QFont bold = cat->font(0);
            bold.setBold(true);
            cat->setFont(0, bold);
            cat->setExpanded(true);
        }
        auto* row = new QTreeWidgetItem(cat, {e.label});
        if (e.action) row->setIcon(0, e.action->icon());
        auto* edit = new QKeySequenceEdit(keys[i]);
        edit->setEnabled(e.role != kRolePanelCancel);  // Esc cancels, always
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
        edit->setClearButtonEnabled(true);
#endif
        connect(edit, &QKeySequenceEdit::keySequenceChanged, &dialog, [edit, &check](const QKeySequence& k) {
            if (k.count() > 1) {  // one key combination only
                QSignalBlocker block(edit);
                edit->setKeySequence(QKeySequence(k[0]));
            }
            check();
        });
        tree->setItemWidget(row, 1, edit);
        edits.push_back(edit);
        rows.push_back(row);
    }
    if (!focusId.isEmpty())  // that command's line, its key field ready
        for (size_t i = 0; i < myShortcuts.size(); ++i)
            if (myShortcuts[i].id == focusId) {
                tree->setCurrentItem(rows[i]);
                tree->scrollToItem(rows[i]);
                QTimer::singleShot(0, edits[i], [edit = edits[i]] { edit->setFocus(); });
            }
    auto applyFilter = [&] {
        const QString text = filter->text();
        // The key pressed: its first chord only (one key combination).
        const QKeySequence pressed = keyFilter->keySequence().isEmpty()
                                         ? QKeySequence()
                                         : QKeySequence(keyFilter->keySequence()[0]);
        for (auto& [name, cat] : categories) {
            bool any = false;
            for (int i = 0; i < cat->childCount(); ++i) {
                QTreeWidgetItem* row = cat->child(i);
                const auto idx = size_t(std::find(rows.begin(), rows.end(), row) - rows.begin());
                const QKeySequence own = edits[idx]->keySequence();
                const bool keyMatch = pressed.isEmpty() || (!own.isEmpty() && QKeySequence(own[0]) == pressed);
                const bool match = keyMatch &&
                                   (text.isEmpty() || row->text(0).contains(text, Qt::CaseInsensitive) ||
                                    name.contains(text, Qt::CaseInsensitive) ||
                                    own.toString().contains(text, Qt::CaseInsensitive));
                row->setHidden(!match);
                any = any || match;
            }
            cat->setHidden(!any);
        }
    };
    connect(filter, &QLineEdit::textChanged, &dialog, applyFilter);
    connect(keyFilter, &QKeySequenceEdit::keySequenceChanged, &dialog, applyFilter);
    connect(resetAll, &QPushButton::clicked, &dialog, [&] {
        for (size_t i = 0; i < edits.size(); ++i) {
            QSignalBlocker block(edits[i]);
            edits[i]->setKeySequence(myShortcuts[i].defaultKey);
        }
        check();
    });
    check();
    if (dialog.exec() != QDialog::Accepted) return;
    // Only what differs from the defaults is saved.
    const auto settings = openSettings();
    settings->beginGroup("shortcuts");
    for (size_t i = 0; i < edits.size(); ++i) {
        const QKeySequence k = edits[i]->keySequence();
        if (k == myShortcuts[i].defaultKey) settings->remove(myShortcuts[i].id);
        else settings->setValue(myShortcuts[i].id, k.toString(QKeySequence::PortableText));
    }
    settings->endGroup();
    settings->sync();
    applyShortcuts();
}

void MainWindow::scheduleKeyHints() {
    if (myKeyHintsQueued) return;
    myKeyHintsQueued = true;
    QTimer::singleShot(0, this, [this] {
        myKeyHintsQueued = false;
        updateKeyHints();
    });
}

/// The keys and modifiers that do something now and that nothing on screen shows:
/// as few words as possible.
void MainWindow::updateKeyHints() {
    if (!myKeyHints) return;
    QStringList h;
    if (myAgentWorking) {  // the keys wait
        myKeyHints->clear();
        return;
    }
    using T = SketchTool;
    const int tab = myOpPanel ? myOpPanel->currentTab() : -1;
    if (myPolygonSelecting) {
        h << (mySketching ? "Right click: vertex" : "Click: vertex") << (mySketching ? "Release: close" : "Release right: close");
    } else if (mySketching) {
        if (mySketchTool >= T::Point && mySketchTool <= T::Bezier) h << "Ctrl: point" << "Shift: curve";
        if (mySketchTool == T::Bezier) h << "Drag: smooth node";
        if (mySketchTool == T::Spline || mySketchTool == T::BSpline || mySketchTool == T::Bezier) h << "Return: end";
        if (mySketchTool == T::None) h << "Shift: add" << "Double click a spline: a point";
        if (mySketchTool == T::None &&
            std::any_of(mySketchSelection.begin(), mySketchSelection.end(), [this](const sketch::Ref& r) {
                return r.element >= 0 && r.part != sketch::Ref::Part::Curve &&
                       sketch::bezierNode(mySketch.elements[size_t(r.element)], sketch::splinePointIndex(mySketch, r)) >= 0;
            }))
            h << "Shift+C: corner" << "Shift+S: smooth" << "Shift+Y: symmetric";
    } else if (myOpPanel) {
        if (myOp == Op::Point && myPointLive && tab == 0) h << "Shift: edge" << "Ctrl: vertex" << "Click: fix";
        if (myPointPick) h << "Click: point" << "Ctrl: vertex" << "Shift: edge";
        // The mouse mode: asked for by its key (issue 224).
        const bool takesPoints = myOpPanel->expectedInput() == TopAbs_VERTEX && !myPointPick;
        if (!myGrabbing && (myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::Extrusion ||
                            myOp == Op::Revolution || myOp == Op::Scale || (myOp == Op::Edge && tab == 1) ||
                            (myOp == Op::Point && tab == 0 && !myPointLive) || takesPoints)) {
            const QString key = myGrabAct ? myGrabAct->shortcut().toString(QKeySequence::NativeText) : QString();
            if (!key.isEmpty()) h << key + ": grab";
        }
        switch (myOp) {
            case Op::Translation:
            case Op::Extrusion:
                if (tab == 0) h << "X / Y / Z: axis" << "N: normal";
                if (tab == 1) h << "X / Y / Z: axis";
                if (myGrabbing) {
                    h << "Ctrl: vertex" << "Shift: edge" << "Ctrl + Shift: face";
                    if (myOp == Op::Extrusion) h << "B: both sides";
                }
                break;
            case Op::Rotation:
            case Op::Revolution:
                if (tab == 0) h << "X / Y / Z: axis";
                if (tab == 1) h << "X / Y / Z / V: direction";
                if (myGrabbing) h << "Ctrl: 5\u00b0";
                break;
            case Op::Scale:
                if (tab == 1) h << "X / Y / Z: one factor";
                if (tab == 2) h << "X / Y / Z: axis";
                if (myGrabbing) h << "Ctrl: 0.1";
                break;
            default:
                break;
        }
        if (myGrabbing) h << "Shift + click: add / remove";
    } else if (myViewer && myViewer->circleSelection()) {
        h << "Wheel: radius" << "Shift: remove" << "O: leave";
    } else {  // selecting
        const bool selected = !myTree->selectedItems().isEmpty() || (myViewer && myViewer->context()->NbSelected() > 0);
        if (selected) h << "Shift + click: more" << "Ctrl + click: path";
        h << "Drag: box" << "Ctrl + right: polygon";
    }
    myKeyHints->setText(h.join("  \u00b7  "));
}
