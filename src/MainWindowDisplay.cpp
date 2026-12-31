// MainWindow: how objects are shown: visibility, display modes, colors, looks, drawings.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

/// Sets an item's icon only if it is another one: each change makes the view
/// work, thousands of rows at every update otherwise.
static void setIconIfNew(QTreeWidgetItem* item, int column, const QIcon& icon) {
    const qint64 key = icon.cacheKey();
    if (item->data(column, kRoleShownIcon).toLongLong() == key) return;
    item->setIcon(column, icon);
    item->setData(column, kRoleShownIcon, key);
}

/// Set random colors: the selected objects, then the selected sub-shapes, in
/// tree order (sub-shapes: by type, then index), take the palette's colors one
/// after the other from the first one: the same selection always gets the same
/// colors. A whole object drops its sub-shapes' colors (like Change color).
void MainWindow::setRandomColors() {
    DLOG_SLOW("MainWindow::setRandomColors");
    finishOperation();
    randomColorsFor(selectedObjects(), selectedSubShapes());
}

void MainWindow::randomColorsFor(std::vector<Part*> parts, const std::vector<SubShape>& subShapes) {
    std::vector<Part*> order;  // tree order
    for (QTreeWidgetItem* it : partItems()) order.push_back(partOf(it));
    auto rank = [&](const Part* p) { return std::find(order.begin(), order.end(), p) - order.begin(); };
    std::sort(parts.begin(), parts.end(), [&](const Part* a, const Part* b) { return rank(a) < rank(b); });
    struct Sub { Part* part; Part::SubKey key; };
    std::vector<Sub> subs;
    for (const SubShape& s : subShapes) {
        int index = 0;
        if (Part* owner = subShapeOwner(s.shape, index))
            if (std::find(parts.begin(), parts.end(), owner) == parts.end())
                subs.push_back({owner, {s.shape.ShapeType(), index}});
    }
    std::sort(subs.begin(), subs.end(), [&](const Sub& a, const Sub& b) {
        return std::make_tuple(rank(a.part), a.key) < std::make_tuple(rank(b.part), b.key);
    });
    if (parts.empty() && subs.empty()) return;
    // Matte: the palette's colors less saturated and a little darker.
    auto pastel = [](quint32 c) {
        float h, s, v;
        QColor(QRgb(c)).getHsvF(&h, &s, &v);
        return quint32(QColor::fromHsvF(h, s * 0.6f, v * 0.82f).rgb() & 0xFFFFFF);
    };
    int next = 0;
    std::set<Part*> changed;
    for (Part* p : parts) {
        p->color = fromRgb(pastel(palette::color(next++)));
        p->subColors.clear();
        changed.insert(p);
    }
    for (const Sub& s : subs) {
        s.part->subColors[s.key] = pastel(palette::color(next++));
        changed.insert(s.part);
    }
    for (Part* p : changed) refreshGeometry(p, [] {}, false);
    updateVisibility();
    setModified(true);
}

void MainWindow::resetColors() {
    DLOG_SLOW("MainWindow::resetColors");
    finishOperation();
    resetColorsFor(selectedObjects(), selectedSubShapes());
}

void MainWindow::resetColorsFor(const std::vector<Part*>& parts, const std::vector<SubShape>& subShapes) {
    std::set<Part*> changed;
    for (Part* p : parts) {
        p->color = defaultColor(p->kind);
        p->subColors.clear();
        p->material = {-1, -1, -1};  // reflection, ambient, diffuse: the defaults too
        changed.insert(p);
    }
    for (const SubShape& s : subShapes) {
        int index = 0;
        Part* owner = subShapeOwner(s.shape, index);
        if (owner && !changed.count(owner) && owner->subColors.erase({s.shape.ShapeType(), index})) changed.insert(owner);
    }
    if (changed.empty()) return;
    for (Part* p : changed) refreshGeometry(p, [] {}, false);
    updateVisibility();
    setModified(true);
}

/// Value of a face / solid (key) or of the whole object (key type 0).
static double lookOf(const Part& part, Part::SubKey key, bool precision, int view) {
    const auto& values = precision ? part.subDeflection : part.subTransparency;
    const double whole = precision ? part.deflection : part.lookIn(view).transparency;
    if (key.first == TopAbs_SOLID) {
        const auto it = values.find(key);
        return it != values.end() ? it->second : whole;
    }
    if (key.first == TopAbs_FACE) {
        const auto faces = part.faceValues(values);
        const auto it = faces.find(key.second);
        return it != faces.end() ? it->second : whole;
    }
    return whole;
}

double MainWindow::selectedLook(bool precision) {
    DLOG_SLOW("MainWindow::selectedLook");
    for (const SubShape& s : selectedSubShapes()) {
        const TopAbs_ShapeEnum t = s.shape.ShapeType();
        if (t != TopAbs_FACE && t != TopAbs_SOLID) continue;
        int index = 0;
        if (Part* owner = subShapeOwner(s.shape, index)) return lookOf(*owner, {t, index}, precision, activeViewId());
    }
    const auto parts = lookTargets();
    return parts.empty() ? 0
                         : (precision ? parts.front()->deflection : parts.front()->lookIn(activeViewId()).transparency);
}

/// Alt+Up / Alt+Down: the selected objects, faces and solids 10 % more / less
/// transparent.
void MainWindow::changeTransparency(double delta) {
    DLOG_SLOW("MainWindow::changeTransparency");
    std::set<Part*> changed;
    auto step = [delta](double t) { return std::round(std::clamp(t + delta, 0.0, 1.0) * 10) / 10; };
    const int view = activeViewId();  // the look of the active view
    for (Part* p : selectedObjects()) {
        Part::ViewLook look = p->lookIn(view);
        look.transparency = step(look.transparency);
        p->setLookIn(view, look, viewIds());
        p->subTransparency.clear();
        changed.insert(p);
    }
    const std::set<Part*> wholes = changed;
    for (const SubShape& s : selectedSubShapes()) {
        const TopAbs_ShapeEnum t = s.shape.ShapeType();
        if (t != TopAbs_FACE && t != TopAbs_SOLID) continue;
        int index = 0;
        Part* owner = subShapeOwner(s.shape, index);
        if (!owner || wholes.count(owner)) continue;  // the whole object is done
        owner->subTransparency[{t, index}] = step(lookOf(*owner, {t, index}, false, activeViewId()));
        changed.insert(owner);
    }
    if (changed.empty()) return;
    for (Part* part : changed) refreshGeometry(part, [] {}, false);
    updateVisibility();
    setModified(true);
}

void MainWindow::recolor(Part* part) {
    DLOG_SLOW("MainWindow::recolor");
    refreshGeometry(part, [] {});  // the overlays follow the colors too
    updateVisibility();
    setModified(true);
}

/// H: hides the selected objects, or shows them if they are all hidden.
/// Shown again after being hidden: with all its faces (hidden faces reset).
void MainWindow::setPartVisible(Part* p, bool visible) {
    DLOG_SLOW("MainWindow::setPartVisible");
    // In the active view (each view has its own look).
    Part::ViewLook look = p->lookIn(activeViewId());
    if (visible && p->ghost && p->shape.IsNull()) {  // (a ghost read without its shape: made again to be seen)
        QString why;
        if (!ensureShape(p, why)) showError(p->name + ": " + why);
    }
    if (visible && !look.visible && p->hasHiddenSubShapes())
        refreshGeometry(p, [p] { p->hiddenFaces.clear(); p->hiddenSolids.clear(); });
    look.visible = visible;
    p->setLookIn(activeViewId(), look, viewIds());
}

/// Hides the selected sub-faces (display only); false if none is selected.
bool MainWindow::hideSelectedFaces() {
    DLOG_SLOW("MainWindow::hideSelectedFaces");
    std::map<Part*, std::pair<std::set<int>, std::set<int>>> byPart;  // faces, solids
    for (const SubShape& s : selectedSubShapes()) {
        if (!s.part) continue;
        const TopAbs_ShapeEnum type = s.shape.ShapeType();
        if (type != TopAbs_FACE && type != TopAbs_SOLID) continue;
        if (const int index = subShapeMap(s.part, type).FindIndex(s.shape))
            (type == TopAbs_FACE ? byPart[s.part].first : byPart[s.part].second).insert(index);
    }
    if (byPart.empty()) return false;
    // Like objects: all of them already hidden (kept selected) = shown again.
    bool allHidden = true;
    for (const auto& [part, indices] : byPart) {
        for (int f : indices.first)
            if (!part->hiddenFaces.count(f)) allHidden = false;
        for (int s : indices.second)
            if (!part->hiddenSolids.count(s)) allHidden = false;
    }
    keepSubShapes(selectedSubShapes());  // hidden, they stay selected
    myViewer->context()->ClearSelected(Standard_False);
    for (auto& [part, indices] : byPart) {
        Part* p = part;
        const auto more = indices;
        refreshGeometry(p, [p, more, allHidden] {
            if (allHidden) {
                for (int f : more.first) p->hiddenFaces.erase(f);
                for (int s : more.second) p->hiddenSolids.erase(s);
            } else {
                p->hiddenFaces.insert(more.first.begin(), more.first.end());
                p->hiddenSolids.insert(more.second.begin(), more.second.end());
            }
        });
    }
    updateVisibility();  // the ones still shown are selected in the view again
    setModified(true);
    return true;
}

/// The hidden faces of the selected objects are shown again.
void MainWindow::showAllFaces() {
    DLOG_SLOW("MainWindow::showAllFaces");
    bool any = false;
    for (Part* p : selectedObjects()) {
        if (!p->hasHiddenSubShapes()) continue;
        refreshGeometry(p, [p] { p->hiddenFaces.clear(); p->hiddenSolids.clear(); });
        any = true;
    }
    if (!any) return;
    updateVisibility();
    setModified(true);
}

void MainWindow::toggleSelectionVisibility() {
    DLOG_SLOW("MainWindow::toggleSelectionVisibility");
    if (hideSelectedFaces()) return;  // H on sub-faces: hides them
    const auto parts = selectedObjects();  // a folder: what it holds
    if (parts.empty()) return;
    const bool anyVisible =
        std::any_of(parts.begin(), parts.end(), [this](const Part* p) { return p->lookIn(activeViewId()).visible; });
    for (Part* p : parts) setPartVisible(p, !anyVisible);
    updateVisibility();
    onTreeSelectionChanged();  // shown objects get their selection highlight back
    setModified(true);
}

/// Shift+H: the selected objects (a selected collection: all its objects) are
/// shown, every other object is hidden; collections are shown if they hold a
/// shown object.
void MainWindow::showOnlySelection() {
    DLOG_SLOW("MainWindow::showOnlySelection");
    const auto shown = selectedObjects();
    if (shown.empty()) return;
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        setPartVisible(p, std::find(shown.begin(), shown.end(), p) != shown.end());
    }
    updateVisibility();
    onTreeSelectionChanged();  // shown objects get their selection highlight
    setModified(true);
}

/// Highlight (issue 194): the selected tree items (objects, folders, not their content) framed, or no longer.
void MainWindow::setSelectionHighlighted(bool on) {
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        const QString color = on ? gTheme.channels[myActiveChannel].name() : QString();  // (issue 218)
        if (Part* p = partOf(it)) p->highlight = color;
        else if (isCollection(it) && !isLabel(it)) it->setData(kColName, kRoleHighlighted, on ? QVariant(color) : QVariant());
    }
    updateRemakeStyles();
    myTree->viewport()->update();
    setModified(true);
}

void MainWindow::hideAll() {
    DLOG_SLOW("MainWindow::hideAll");
    for (QTreeWidgetItem* it : partItems())
        if (Part* p = partOf(it)) setPartVisible(p, false);
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Context menu Show / Hide / Activate / Deactivate: on the selected objects and
/// collections (setVisible: visibility; setSelectable: the check mark).
void MainWindow::setSelectionFlags(bool setVisible, bool visible, bool setSelectable, bool selectable) {
    DLOG_SLOW("MainWindow::setSelectionFlags");
    for (Part* p : selectedObjects()) {  // a folder: what it holds
        if (setVisible) setPartVisible(p, visible);
        if (setSelectable) p->selectable = selectable;
    }
    updateVisibility();
    resyncSelection();
    onTreeSelectionChanged();
    setModified(true);
}

/// Look at face (view bar): the view turns about its rotation center to face the selected face (the normal at
/// its parametric center, its orientation counted), from the side of it the view is on; no pan, no zoom.
void MainWindow::lookAtSelectedFace(Viewer* view) {
    DLOG_SLOW("MainWindow::lookAtSelectedFace");
    if (myLookAtView == view) {  // the button down: up again
        setLookAtPicking(view, false);
        return;
    }
    TopoDS_Face face;
    for (const SubShape& s : selectedSubShapes())
        if (s.shape.ShapeType() == TopAbs_FACE) {
            face = TopoDS::Face(s.shape);
            break;
        }
    if (face.IsNull())
        for (Part* p : selectedObjects())
            if (!p->shape.IsNull() && p->shape.ShapeType() == TopAbs_FACE) {
                face = TopoDS::Face(p->shape);
                break;
            }
    if (face.IsNull()) {  // nothing selected: faces clicked in the view, until the button again or Esc
        setLookAtPicking(view, true);
        return;
    }
    if (myLookAtActs.count(view)) myLookAtActs[view]->setChecked(false);
    if (!lookAtFace(view, face)) showError("Look at face: this face has no normal at its center.");
}

/// The view turned to face the face (its normal at its UV center).
bool MainWindow::lookAtFace(Viewer* view, const TopoDS_Face& face) {
    try {
        BRepAdaptor_Surface surface(face);
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        BRepLProp_SLProps props(surface, (u0 + u1) / 2, (v0 + v1) / 2, 1, 1e-9);
        if (!props.IsNormalDefined()) return false;
        gp_Dir normal = props.Normal();
        if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
        view->lookAtNearSide(normal);  // (from the side the view is on)
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

void MainWindow::setLookAtPicking(Viewer* view, bool on) {
    DLOG_SLOW("MainWindow::setLookAtPicking");
    if (myLookAtView && myLookAtActs.count(myLookAtView)) myLookAtActs[myLookAtView]->setChecked(false);
    if (myLookAtView) myLookAtView->unsetCursor();
    myLookAtView = on ? view : nullptr;
    myLookAtPress = QPoint(-1, -1);
    if (!on) {
        statusBar()->clearMessage();
        return;
    }
    if (myLookAtActs.count(view)) myLookAtActs[view]->setChecked(true);
    view->setCursor(Qt::CrossCursor);
    statusBar()->showMessage("Look at face: click a face (the button again or Esc: cancel).");
}

/// The front face under a pixel (physical pixels) among the objects shown in the view (null: none).
TopoDS_Face MainWindow::faceUnder(Viewer* view, const QPoint& pixel) const {
    DLOG_SLOW("MainWindow::faceUnder");
    Standard_Real x, y, z, vx, vy, vz;
    view->view()->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, vx, vy, vz);
    const gp_Vec v(vx, vy, vz);
    if (v.Magnitude() < 1e-12) return {};
    const gp_Lin ray(gp_Pnt(x, y, z), gp_Dir(v));
    const auto& ctx = view->context();
    TopoDS_Face best;
    double nearest = Precision::Infinite();
    for (const auto& up : myParts) {
        const Part* p = up.get();
        if (p->ais.IsNull() || !ctx->IsDisplayed(p->ais) || !p->lookIn(view->id()).visible) continue;
        if (!TopExp_Explorer(p->shape, TopAbs_FACE).More()) continue;
        try {
            IntCurvesFace_ShapeIntersector hits;
            hits.Load(p->displayShape(), Precision::Confusion());
            hits.Perform(ray, -Precision::Infinite(), Precision::Infinite());
            for (int i = 1; hits.IsDone() && i <= hits.NbPnt(); ++i)
                if (hits.WParameter(i) < nearest) {
                    nearest = hits.WParameter(i);
                    best = hits.Face(i);
                }
        } catch (const Standard_Failure&) {
        }
    }
    return best;
}

/// Look at face's own clicks (true: the event is taken): a left click (no drag) on a face turns the view.
bool MainWindow::lookAtPickEvent(QEvent* event) {
    if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        setLookAtPicking(nullptr, false);
        return true;
    }
    if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonRelease) return false;
    auto* m = static_cast<QMouseEvent*>(event);
    if (m->button() != Qt::LeftButton) return false;
    const double r = myLookAtView->devicePixelRatioF();
    const QPoint pixel(int(m->position().x() * r), int(m->position().y() * r));
    if (event->type() == QEvent::MouseButtonPress) {
        myLookAtPress = pixel;
        return true;
    }
    const bool click = myLookAtPress.x() >= 0 && (pixel - myLookAtPress).manhattanLength() <= 6 * r;
    myLookAtPress = QPoint(-1, -1);
    if (!click) return true;
    const TopoDS_Face face = faceUnder(myLookAtView, pixel);
    if (face.IsNull()) {  // missed: still down
        statusBar()->showMessage("Look at face: no face there (the button again or Esc: cancel).");
        return true;
    }
    Viewer* view = myLookAtView;
    setLookAtPicking(view, false);  // one face: the button up again
    if (!lookAtFace(view, face)) showError("Look at face: this face has no normal at its center.");
    return true;
}

/// C: deactivates the selected objects and collections (not selectable in the
/// 3D view), or activates them if they are all inactive.
void MainWindow::toggleSelectionSelectable() {
    DLOG_SLOW("MainWindow::toggleSelectionSelectable");
    const auto parts = selectedObjects();  // a folder: what it holds
    if (parts.empty()) return;
    const bool anyActive = std::any_of(parts.begin(), parts.end(), [](const Part* p) { return p->selectable; });
    for (Part* p : parts) p->selectable = !anyActive;
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Shift+C: the selected objects (a selected collection: all its objects) stay
/// selectable, every other object is deactivated; collections are active if
/// they hold an active object.
void MainWindow::selectableOnlySelection() {
    DLOG_SLOW("MainWindow::selectableOnlySelection");
    const auto active = selectedObjects();
    if (active.empty()) return;
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        p->selectable = std::find(active.begin(), active.end(), p) != active.end();
    }
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Displays each object according to its visibility and display mode, and
/// updates the eyes in the tree.
void MainWindow::updateVisibility() {
    DLOG_SLOW("MainWindow::updateVisibility");
    syncCarrierConnections();  // (a carrier redrawn takes view 1's look: the active view's connections again)
    const auto& ctx = myViewer->context();
    const std::vector<SubShape> selectedSubs = selectedSubShapes();  // before anything is erased
    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* c : collectionItems()) {  // a folder: its icons sum up what it holds (no state of its own)
        setIconIfNew(c, kColName, icons::folder());
        if (isLabel(c)) {
            for (int column : {kColEye, kColSel, kColLock, kColMesh}) setIconIfNew(c, column, QIcon());
            continue;
        }
        const FolderStates f = folderStates(c);
        setIconIfNew(c, kColEye, icons::eye(f.eye));
        setIconIfNew(c, kColSel, icons::check(f.selectable));
        setIconIfNew(c, kColLock, icons::lock(f.locked));
        setIconIfNew(c, kColMesh, QIcon());
    }
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        // Shown if the object itself and its collection are visible (the eye:
        // in the active view; each view has its own look).
        // Shown in a view: itself and every folder above it, in that view.
        auto shownIn = [&](int view) {
            // (a ghost: only while Show ghosts is down, issue 240)
            return p != mySketchEdited && !hiddenForOp(p, view) && !(blindForOp(p, view) && !myBlindPickable) &&
                   p->lookIn(view).visible && ancestorsVisibleIn(it, view) &&
                   (!p->ghost || !treeRowHidden(p));
        };
        const bool parentVisible = ancestorsVisibleIn(it, activeViewId());
        const bool visibleHere = p->lookIn(activeViewId()).visible;
        bool shownSomewhere = false;
        for (Viewer* v : myViews) shownSomewhere = shownSomewhere || shownIn(v->id());
        const bool shown = shownSomewhere;
        setIconIfNew(it, kColEye, icons::eye(!visibleHere     ? icons::EyeState::Hidden
                                        : !parentVisible ? icons::EyeState::HiddenByParent
                                        : !p->hasHiddenSubShapes() ? icons::EyeState::Visible
                                                                 : icons::EyeState::PartlyHidden));
        // Check mark: black = selectable, dark gray = selectable itself but not
        // its collection (or being built), light gray = not selectable itself.
        setIconIfNew(it, kColSel, icons::check(!p->selectable ? icons::EyeState::Hidden
                                          : isSelectableInView(p) ? icons::EyeState::Visible
                                                                  : icons::EyeState::HiddenByParent));
        // The icon: blue = shown here and active, as it is = shown, inactive, grayed
        // = hidden or empty (an empty one has its name grayed too).
        setIconIfNew(it, kColName, treeIcon(*p, !(visibleHere && parentVisible) ? 2 : isSelectableInView(p) ? 1 : 0));
        {
            const MeshState* m = freshMesh(p);
            setIconIfNew(it, kColMesh, icons::meshState(meshStateOf(p), m && m->mesh->failedFaces > 0));
        }
        setIconIfNew(it, kColLock, icons::lock(p->locked ? icons::EyeState::Visible
                                               : isLocked(p) ? icons::EyeState::HiddenByParent : icons::EyeState::Hidden));
        const bool empty = !isViewAid(p->kind) && isEmptyShape(p->shape);
        if (it->data(kColName, kRoleEmpty).toBool() != empty) it->setData(kColName, kRoleEmpty, empty);
        const bool interactive = isSelectableInView(p);
        if (p->kind == PrimKind::CutPlane || p->kind == PrimKind::PartFile) {  // nothing drawn: a cutting plane cuts
            if (ctx->IsDisplayed(p->ais)) ctx->Erase(p->ais, Standard_False);      // the views (updateCutPlanes); a
            continue;                                                             // Part's pieces are drawn
        }
        if (p->kind == PrimKind::Analysis) {  // only its drawings are shown, view by view
            if (ctx->IsDisplayed(p->ais)) ctx->Erase(p->ais, Standard_False);
            for (const auto& m : p->marks) {
                if (m.IsNull()) continue;
                // A legend measures its text in a view: not while the views are paused (shown when they come back).
                if (myViewsPaused > 0 && !Handle(AIS_ColorScale)::DownCast(m).IsNull()) continue;
                if (!shown) {
                    if (ctx->IsDisplayed(m)) ctx->Erase(m, Standard_False);
                    continue;
                }
                if (!ctx->IsDisplayed(m)) ctx->Display(m, 0, -1, Standard_False);
                for (Viewer* v : myViews) ctx->SetViewAffinity(m, v->view(), shownIn(v->id()));
            }
            continue;
        }
        if (p->kind == PrimKind::Measure) {  // only its dimension is shown
            if (ctx->IsDisplayed(p->ais)) ctx->Erase(p->ais, Standard_False);
            if (p->dimension.IsNull()) continue;
            if (!shown) {
                if (ctx->IsDisplayed(p->dimension)) ctx->Erase(p->dimension, Standard_False);
            } else {
                if (!ctx->IsDisplayed(p->dimension)) ctx->Display(p->dimension, 0, interactive ? 0 : -1, Standard_False);
                if (p->dimension->ZLayer() != Graphic3d_ZLayerId_Top) ctx->SetZLayer(p->dimension, Graphic3d_ZLayerId_Top);  // like the carriers
                for (Viewer* v : myViews)  // shown or hidden view by view, like every object
                    ctx->SetViewAffinity(p->dimension, v->view(), shownIn(v->id()));
            }
            continue;
        }
        // The carrier (selection, highlight): drawing nothing, in the views where
        // the object is shown.
        if (!shown) {
            if (ctx->IsDisplayed(p->ais)) {
                // Its selected sub-shapes stay selected, hidden.
                std::vector<SubShape> own;
                for (const SubShape& sub : selectedSubs)
                    if (sub.part == p) own.push_back(sub);
                keepSubShapes(own);
                ctx->Erase(p->ais, Standard_False);
            }
        } else {
            // Inactive: displayed without any selection loaded (selection modes come
            // with applySelectionModes when it is active).
            if (!ctx->IsDisplayed(p->ais))
                ctx->Display(p->ais, PartPresentation::kEmptyMode, interactive ? 0 : -1, Standard_False);
            else if (p->ais->DisplayMode() != PartPresentation::kEmptyMode)
                ctx->SetDisplayMode(p->ais, PartPresentation::kEmptyMode, Standard_False);
            // The carrier (selection, highlight, hover) in the active view only: the
            // other views show the drawings, without selection highlight; a click in
            // another view makes it active first (application event filter).
            for (Viewer* v : myViews)
                ctx->SetViewAffinity(p->ais, v->view(), v == myViewer && shownIn(v->id()));
            // The carrier's layer is its highlight's: "Top" (over the drawings, depth
            // kept: hidden edges stay hidden), or in front with the drawing (Bring to front).
            const Graphic3d_ZLayerId layer =
                p->lookIn(activeViewId()).front ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Top;
            if (p->ais->ZLayer() != layer) ctx->SetZLayer(p->ais, layer);
        }
        for (const Handle(AIS_Shape)& o : p->presentations())  // (all but the carrier) drawn by the views' drawings
            if (!o.IsNull() && o != p->ais && ctx->IsDisplayed(o)) ctx->Erase(o, Standard_False);
        // Its drawings: one per look, in the views showing it with that look.
        if (!myDrawingsDeferred) updateDrawings(p, it);
        applySelectionModes(p);
    }
    reviveKeptSelection();
    updateCutPlanes();
    ctx->UpdateCurrentViewer();
    scheduleStatusCounts();
}

/// A value of an object's recipe (its operation's options: a cutting plane's Fill).
static bool recipeOption(const Part& p, const QString& name, bool fallback) {
    for (const QJsonValue& v : p.remake["values"].toArray())
        if (v.toObject()["name"].toString() == name) return v.toObject()["value"].toBool(fallback);
    return fallback;
}
/// The same for a number (its text: a value or an expression) and a choice (its index).
static double recipeNumber(const Part& p, const QString& name, double fallback) {
    for (const QJsonValue& v : p.remake["values"].toArray())
        if (v.toObject()["name"].toString() == name) {
            double value = fallback;
            return NumberEdit::evaluate(v.toObject()["value"].toString(), value) ? value : fallback;
        }
    return fallback;
}
static int recipeChoice(const Part& p, const QString& name, int fallback) {
    for (const QJsonValue& v : p.remake["values"].toArray())
        if (v.toObject()["name"].toString() == name) return v.toObject()["index"].toInt(fallback);
    return fallback;
}
/// The hatching of the Hatching choice (Lines, Crossed, Plain) for the views.
static int hatchKind(int choice) { return choice == 0 ? 1 : choice == 1 ? 2 : 0; }

void MainWindow::updateCutPlanes() {
    std::map<int, std::vector<Viewer::Cut>> cuts;
    for (QTreeWidgetItem* it : partItems()) {
        const Part* p = partOf(it);
        if (!p || p->kind != PrimKind::CutPlane || p->ghost) continue;
        Viewer::Cut cut;
        if (!cutPlaneOf(p->shape, cut.plane)) continue;
        cut.filled = recipeOption(*p, "fill", true);
        cut.hatch = hatchKind(recipeChoice(*p, "hatch", 0));
        cut.spacing = recipeNumber(*p, "spacing", prim::baseSize() / 20);
        cut.angle = recipeNumber(*p, "hatchAngle", 45);
        for (Viewer* v : myViews)  // (being edited: its preview instead, in the active view)
            if (p->lookIn(v->id()).visible && ancestorsVisibleIn(it, v->id()) && !hiddenForOp(p, v->id()))
                cuts[v->id()].push_back(cut);
    }
    if (myOpPanel && myOp == Op::CutPlane && myOpResult && myOpResult->kind == PrimKind::CutPlane && !unseenOperation()) {
        Viewer::Cut cut;
        cut.filled = myOpPanel->option("fill");
        cut.hatch = hatchKind(myOpPanel->choice("hatch"));
        cut.spacing = myOpPanel->number("spacing");
        cut.angle = myOpPanel->number("hatchAngle");
        if (cutPlaneOf(myOpResult->shape, cut.plane)) cuts[activeViewId()].push_back(cut);
    }
    for (Viewer* v : myViews) v->setCutPlanes(cuts[v->id()]);
}

/// Display flags of a face / solid (its own, its solid's, or its object's in
/// that view: `whole`).
static int subDisplayOf(const Part& p, const Part::SubKey& key, int whole) {
    if (key.first == TopAbs_SOLID) {
        const auto it = p.subDisplay.find(key);
        return it != p.subDisplay.end() ? it->second : whole;
    }
    const auto faces = p.faceModes();
    const auto it = faces.find(key.second);
    return it != faces.end() ? it->second : whole;
}

std::map<Part*, std::vector<Part::SubKey>> MainWindow::selectedDisplaySubs() const {
    DLOG_SLOW("MainWindow::selectedDisplaySubs");
    std::map<Part*, std::vector<Part::SubKey>> subs;
    for (const SubShape& s : selectedSubShapes()) {
        const TopAbs_ShapeEnum type = s.shape.ShapeType();
        if (type != TopAbs_FACE && type != TopAbs_SOLID) continue;
        int index = 0;
        if (Part* owner = subShapeOwner(s.shape, index)) subs[owner].push_back({type, index});
    }
    return subs;
}

/// Display flags of the selected faces / solids (when any) or objects:
/// change(flags) gives the new ones. A whole object's change drops its faces'
/// and solids' own flags.
void MainWindow::changeDisplay(const std::function<int(int)>& change) {
    DLOG_SLOW("MainWindow::changeDisplay");
    const auto subs = selectedDisplaySubs();
    if (!subs.empty()) {
        for (const auto& [part, keys] : subs) {
            Part* p = part;
            std::map<Part::SubKey, int> flags;
            for (const Part::SubKey& key : keys)
                flags[key] = change(subDisplayOf(*p, key, p->lookIn(activeViewId()).display));
            refreshGeometry(p, [p, flags] {
                for (const auto& [key, f] : flags) p->subDisplay[key] = f;
            }, false);
        }
    } else {
        const auto parts = selectedObjects();
        if (parts.empty()) return;
        const int view = activeViewId();  // the look of the active view
        for (Part* p : parts) {
            Part::ViewLook look = p->lookIn(view);
            const int flags = change(look.display);
            if (flags == look.display && p->subDisplay.empty()) continue;
            look.display = flags;
            refreshGeometry(p, [p, look, view, ids = viewIds()] {
                p->setLookIn(view, look, ids);
                p->subDisplay.clear();
            }, false);
        }
    }
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// Presets (W / S / Shift+E): edges and faces set, points kept.
void MainWindow::setDisplayMode(DisplayMode mode) {
    DLOG_SLOW("MainWindow::setDisplayMode");
    changeDisplay([mode](int flags) { return (flags & (kShowPoints | kShowConnections | kShowOrientation)) | edgesAndFaces(mode); });
}

/// Points / Edges / Faces: off if the first of the selection shows it, on otherwise.
void MainWindow::toggleDisplayFlag(int flag) {
    DLOG_SLOW("MainWindow::toggleDisplayFlag");
    const bool on = !(currentDisplay() & flag);
    changeDisplay([flag, on](int flags) { return on ? flags | flag : flags & ~flag; });
}

/// Flags of the first selected face / solid, or object; -1: nothing selected.
int MainWindow::currentDisplay() const {
    DLOG_SLOW("MainWindow::currentDisplay");
    const auto subs = selectedDisplaySubs();
    if (!subs.empty())
        return subDisplayOf(*subs.begin()->first, subs.begin()->second.front(),
                            subs.begin()->first->lookIn(activeViewId()).display);
    const auto parts = selectedObjects();
    return parts.empty() ? -1 : parts.front()->lookIn(activeViewId()).display;
}

/// Reset display: the selected faces / solids display like their object again
/// (their own flags dropped; a solid's faces too).
void MainWindow::resetSubDisplay() {
    DLOG_SLOW("MainWindow::resetSubDisplay");
    const auto subs = selectedDisplaySubs();
    for (const auto& [part, keys] : subs) {
        Part* p = part;
        const auto k = keys;
        refreshGeometry(p, [p, k] {
            TopTools_IndexedMapOfShape faces, solids;
            TopExp::MapShapes(p->shape, TopAbs_FACE, faces);
            TopExp::MapShapes(p->shape, TopAbs_SOLID, solids);
            for (const Part::SubKey& key : k) {
                p->subDisplay.erase(key);
                if (key.first == TopAbs_SOLID && key.second <= solids.Extent())
                    for (TopExp_Explorer ex(solids(key.second), TopAbs_FACE); ex.More(); ex.Next())
                        p->subDisplay.erase({TopAbs_FACE, faces.FindIndex(ex.Current())});
            }
        }, false);
    }
    if (subs.empty()) return;
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// Context menus: the display submenu (toggles, presets, reset).
void MainWindow::addDisplayMenu(QMenu& menu) {
    DLOG_SLOW("MainWindow::addDisplayMenu");
    QMenu* modes = menu.addMenu("Display mode");
    for (QAction* a : myDisplayFlagActs) modes->addAction(a);
    modes->addSeparator();
    for (DisplayMode m : {DisplayMode::Wireframe, DisplayMode::Shaded, DisplayMode::ShadedWithEdges})
        modes->addAction(myDisplayActions[m]);
    if (!selectedDisplaySubs().empty()) {
        modes->addSeparator();
        modes->addAction(myResetDisplayAct);
    }
    if (!selectedObjects().empty()) menu.addAction(myFrontAct);
}

/// Bring to front: on for the selected objects (off if the first one is in
/// front already), in the active view.
void MainWindow::toggleFront() {
    DLOG_SLOW("MainWindow::toggleFront");
    const auto parts = selectedObjects();
    if (parts.empty()) return;
    const int view = activeViewId();
    const bool on = !parts.front()->lookIn(view).front;
    for (Part* p : parts) {
        Part::ViewLook look = p->lookIn(view);
        if (look.front == on) continue;
        look.front = on;
        refreshGeometry(p, [p, look, view, ids = viewIds()] { p->setLookIn(view, look, ids); }, false);
    }
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// Pressed buttons = display modes of the selected objects. Actions working on
/// the selected objects are disabled when nothing is selected.
void MainWindow::updateDisplayActions() {
    DLOG_SLOW("MainWindow::updateDisplayActions");
    const auto parts = selectedObjects();
    // T / R / E also take selected sub-shapes (they go into the Shapes field).
    const bool anything = !parts.empty() || !selectedSubShapes().empty();
    for (QAction* a : mySelectionActions) a->setEnabled(a == myExportAct ? !parts.empty() : anything);

    // Edit: exactly one parametric object (or sketch, or ghost) selected, no sub-shape; Make parametric: an ordinary one.
    if (myEditAct) myEditAct->setEnabled(editTarget() != nullptr);
    if (myMakeParametricAct)
        myMakeParametricAct->setEnabled(std::any_of(parts.begin(), parts.end(), [](const Part* p) { return !p->hasRemake(); }));
    // Update: a stale parametric object selected; Update all: one in the study.
    auto stale = [](const Part* p) { return p->hasRemake() && p->stale; };
    if (myUpdateAct) myUpdateAct->setEnabled(std::any_of(parts.begin(), parts.end(), stale));
    // Dissociate: a parametric object and one of its parents selected.
    if (myDissociateAct) {
        std::set<qint64> uids;
        for (const Part* p : parts) uids.insert(p->uid);
        myDissociateAct->setEnabled(std::any_of(parts.begin(), parts.end(), [&](const Part* p) {
            return p->hasRemake() && std::any_of(p->parents.begin(), p->parents.end(), [&](qint64 u) { return uids.count(u) > 0; });
        }));
    }
    if (myUpdateAllAct)
        myUpdateAllAct->setEnabled(std::any_of(myParts.begin(), myParts.end(), [&](const auto& up) { return stale(up.get()); }));
    if (myEditSketchAct) myEditSketchAct->setEnabled(!mySketching && selectedSketch());
    if (myFitSelectionAct)  // objects or sub-shapes (edges, faces...)
        myFitSelectionAct->setEnabled(!parts.empty() || !selectedSubShapes().empty());
    bool facesOrSolids = false;  // display modes also apply to them
    for (const SubShape& s : selectedSubShapes())
        if (s.shape.ShapeType() == TopAbs_FACE || s.shape.ShapeType() == TopAbs_SOLID) facesOrSolids = true;
    for (auto& [mode, action] : myDisplayActions) action->setEnabled(!parts.empty() || facesOrSolids);
    const int current = currentDisplay();
    const int flags[] = {kShowPoints, kShowEdges, kShowFaces};
    for (int i = 0; i < 3; ++i) {
        if (!myDisplayFlagActs[i]) continue;
        myDisplayFlagActs[i]->setEnabled(current >= 0);
        myDisplayFlagActs[i]->setChecked(current >= 0 && (current & flags[i]));
    }
    if (myResetDisplayAct) myResetDisplayAct->setEnabled(facesOrSolids);
    if (myOrientationAct) {
        myOrientationAct->setEnabled(!parts.empty());
        myOrientationAct->setChecked(!parts.empty() && (parts.front()->lookIn(activeViewId()).display & kShowOrientation));
    }
    if (myConnectionsAct) {
        myConnectionsAct->setEnabled(!parts.empty());
        myConnectionsAct->setChecked(!parts.empty() && (parts.front()->lookIn(activeViewId()).display & kShowConnections));
    }
    if (myFrontAct) {
        myFrontAct->setEnabled(!parts.empty());
        myFrontAct->setChecked(!parts.empty() && parts.front()->lookIn(activeViewId()).front);
    }
}

void MainWindow::toggleOrientation() {
    DLOG_SLOW("MainWindow::toggleOrientation");
    const auto parts = selectedObjects();
    if (parts.empty()) {
        updateDisplayActions();
        return;
    }
    const int view = activeViewId();
    const bool on = !(parts.front()->lookIn(view).display & kShowOrientation);
    for (Part* p : parts) {
        if (isViewAid(p->kind) || p->ais.IsNull()) continue;
        Part::ViewLook look = p->lookIn(view);
        const int flags = on ? look.display | kShowOrientation : look.display & ~kShowOrientation;
        if (flags == look.display) continue;
        look.display = flags;
        refreshGeometry(p, [p, look, view, ids = viewIds()] { p->setLookIn(view, look, ids); }, false);
    }
    updateVisibility();
    updateOrientationSelected();
    setModified(true);
    updateDisplayActions();
}

void MainWindow::toggleConnections() {
    DLOG_SLOW("MainWindow::toggleConnections");
    const auto parts = selectedObjects();
    if (parts.empty()) {
        updateDisplayActions();
        return;
    }
    const int view = activeViewId();
    const bool on = !(parts.front()->lookIn(view).display & kShowConnections);
    for (Part* p : parts) {
        if (isViewAid(p->kind) || p->ais.IsNull()) continue;
        Part::ViewLook look = p->lookIn(view);
        const int flags = on ? look.display | kShowConnections : look.display & ~kShowConnections;
        if (flags == look.display) continue;
        look.display = flags;
        refreshGeometry(p, [p, look, view, ids = viewIds()] { p->setLookIn(view, look, ids); }, false);
    }
    syncCarrierConnections();
    myViewer->context()->UnhilightSelected(Standard_False);
    myViewer->context()->HilightSelected(Standard_True);
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// The selection highlight is drawn by each object's carrier, styled with view 1's look: its shared edges dashed or
/// not as Connections in the active view (issue 201: solid when selected in another view).
void MainWindow::syncCarrierConnections() {
    const int view = activeViewId();
    for (const auto& up : myParts) {
        Part* p = up.get();
        if (p->ais.IsNull() || isViewAid(p->kind)) continue;
        const bool want = p->lookIn(view).display & kShowConnections;
        const Handle(Prs3d_Drawer)& drawer = p->ais->Attributes();
        const Handle(Prs3d_LineAspect) shared = drawer->UnFreeBoundaryAspect();
        if (shared.IsNull()) continue;
        const bool dashed = shared->Aspect()->Type() != Aspect_TOL_SOLID;
        if (dashed == want) continue;
        Handle(Prs3d_LineAspect) aspect =
            new Prs3d_LineAspect(shared->Aspect()->Color(), want ? Aspect_TOL_DASH : Aspect_TOL_SOLID, shared->Aspect()->Width());
        if (want) aspect->Aspect()->SetLinePattern(PartPresentation::kSharedEdgePattern);
        drawer->SetUnFreeBoundaryAspect(aspect);
        p->ais->SetToUpdate(PartPresentation::kHighlightMode);
    }
}

/// Preferences: point size, edge and isoline widths; every object is drawn again.
void MainWindow::setLineStyle(int pointSize, double edgeWidth, double isoWidth) {
    DLOG_SLOW("MainWindow::setLineStyle");
    gPointSize = pointSize;
    gEdgeWidth = edgeWidth;
    gIsoWidth = isoWidth;
    myViewer->setSelectedEdgeWidth(edgeWidth + 1);
    for (const auto& up : myParts)
        if (!up->ais.IsNull()) refreshGeometry(up.get(), [] {}, false);
    updateVisibility();
}

void MainWindow::setDefaultPrecision(double coefficient) {
    DLOG_SLOW("MainWindow::setDefaultPrecision");
    if (std::abs(coefficient - gDefaultDeflection) <= 1e-15) return;
    gDefaultDeflection = coefficient;
    for (const auto& up : myParts) {  // the objects without a precision of their own
        Part* p = up.get();
        if (p->deflection > 0 || p->ais.IsNull()) continue;
        refreshGeometry(p, [p] {
            BRepTools::Clean(p->shape);  // tessellated again with the new precision
            p->meshDeflection = 0;
        }, false);
    }
    updateVisibility();
}

void MainWindow::setIsoLines(int count) {
    DLOG_SLOW("MainWindow::setIsoLines");
    gIsoLines = std::clamp(count, 0, 20);
    reapplyAppearances();
}

/// Every object drawn again with the appearance preferences (isolines, default material).
void MainWindow::reapplyAppearances() {
    DLOG_SLOW("MainWindow::reapplyAppearances");
    const auto& ctx = myViewer->context();
    for (const auto& up : myParts) {
        applyAppearance(*up);
        ctx->Redisplay(up->ais, Standard_False);
        syncShadows(up.get());
    }
    ctx->UpdateCurrentViewer();
}

/// A drawing takes the object's data with a look, and keeps its own presentations.
static void copyForLook(Part& shadow, const Part& part, const Part::ViewLook& look) {
    DLOG_SLOW("copyForLook");
    const Part::Presentations own = shadow.savePresentations();
    shadow = part;
    shadow.restorePresentations(own);
    shadow.dimension.Nullify();
    shadow.visible = look.visible;
    shadow.display = look.display;
    shadow.transparency = look.transparency;
    shadow.front = look.front;
    shadow.viewLooks.clear();
}

/// The drawings of an object follow where it is shown and with which look: the
/// views showing it with the same look share one drawing; a drawing is built the
/// first time it is needed, kept (not displayed) when no view uses it any more.
void MainWindow::updateDrawings(Part* p, QTreeWidgetItem* item) {
    DLOG_SLOW("MainWindow::updateDrawings");
    if (!item)
        for (QTreeWidgetItem* it : partItems())
            if (partOf(it) == p) item = it;
    if (!item || isViewAid(p->kind)) return;
    auto& drawings = myDrawings[p->id];
    for (Drawing& d : drawings) d.views.clear();
    MeshState* mesh = freshMesh(p);
    std::set<int> meshViews;  // its mesh drawn there instead
    std::set<int> shownViews;  // (an imported picture: shown there)
    for (Viewer* v : myViews) {
        const Part::ViewLook look = p->lookIn(v->id());
        if (p == mySketchEdited || hiddenForOp(p, v->id()) || blindForOp(p, v->id()) || !look.visible ||
            !ancestorsVisibleIn(item, v->id()))
            continue;
        shownViews.insert(v->id());
        if (mesh && (mesh->views.count(v->id()) || !p->deadMesh.isEmpty())) {  // (an imported mesh: always)
            meshViews.insert(v->id());
            continue;
        }
        const bool tinted = myTinted.count(p) && v == myViewer;
        auto found = std::find_if(drawings.begin(), drawings.end(),
                                  [&](const Drawing& d) { return d.look == look && d.tinted == tinted; });
        if (found == drawings.end()) {
            meshForDisplay(*p);  // on every core, before the presentations need it
            Drawing d;
            d.look = look;
            d.tinted = tinted;
            d.shadow = std::make_unique<Part>();
            copyForLook(*d.shadow, *p, look);
            updatePresentation(*d.shadow);
            if (tinted) tint(*d.shadow, true);
            drawings.push_back(std::move(d));
            found = std::prev(drawings.end());
        }
        found->views.insert(v->id());
    }
    if (mesh) displayMesh(p, meshViews);
    if (!p->image.isEmpty() || myImageDrawings.count(p->id)) {  // a picture: only where its faces are shown
        std::set<int> faceViews;
        for (int v : shownViews)
            if (p->lookIn(v).display & kShowFaces) faceViews.insert(v);
        showImage(p, faceViews);
    }
    const bool interactive = isSelectableInView(p);
    for (auto it = drawings.begin(); it != drawings.end();) {
        displayDrawing(it->shadow.get(), it->views, interactive);
        if (it->tinted && it->views.empty()) {  // an operation's drawing, no longer used
            for (const Handle(AIS_Shape)& o : it->shadow->presentations())
                if (!o.IsNull()) myViewer->context()->Remove(o, Standard_False);
            it = drawings.erase(it);
        } else {
            ++it;
        }
    }
}

/// An imported picture over its face, in these views (none: not shown).
void MainWindow::showImage(Part* p, const std::set<int>& views) {
    const auto& ctx = myViewer->context();
    ImageDrawing& d = myImageDrawings[p->id];
    QString key;  // (its shape and place: rebuilt when they change)
    {
        std::ostringstream placed;
        for (int r = 1; r <= 3; ++r)
            for (int c = 1; c <= 4; ++c) placed << p->placement.Value(r, c) << ' ';
        key = p->geomKey + QString::fromStdString(placed.str());
    }
    if (p->image.isEmpty() || p->shape.IsNull()) {
        if (!d.prs.IsNull()) ctx->Remove(d.prs, Standard_False);
        myImageDrawings.erase(p->id);
        return;
    }
    if (d.prs.IsNull() || d.key != key) {
        if (!d.prs.IsNull()) ctx->Remove(d.prs, Standard_False);
        const QImage picture = QImage::fromData(p->image).convertToFormat(QImage::Format_RGBA8888);
        Handle(Image_PixMap) pixels = new Image_PixMap();
        pixels->InitTrash(Image_Format_RGBA, size_t(picture.width()), size_t(picture.height()));
        pixels->SetTopDown(true);
        for (int y = 0; y < picture.height(); ++y)
            std::memcpy(pixels->ChangeRow(size_t(y)), picture.constScanLine(y), size_t(picture.width()) * 4);
        Handle(AIS_TexturedShape) textured = new AIS_TexturedShape(p->shape);
        textured->SetTexturePixMap(pixels);
        textured->SetTextureMapOn();
        textured->DisableTextureModulate();  // (its own colors, not the object's)
        textured->SetDisplayMode(3);
        d.prs = textured;
        d.key = key;
    }
    if (views.empty()) {
        if (ctx->IsDisplayed(d.prs)) ctx->Erase(d.prs, Standard_False);
        return;
    }
    if (!ctx->IsDisplayed(d.prs)) ctx->Display(d.prs, 3, -1, Standard_False);  // (not selectable: the object is)
    for (Viewer* v : myViews) ctx->SetViewAffinity(d.prs, v->view(), views.count(v->id()) > 0);
}

/// The object changed (geometry, colors, looks): its drawings follow; those no
/// view uses are dropped (built again if needed).
void MainWindow::syncShadows(Part* part) {
    DLOG_SLOW("MainWindow::syncShadows");
    // Its mesh: dropped if made for another geometry (the object drawn again), else its
    // color / placement followed.
    if (const auto m = myMeshes.find(part->id); m != myMeshes.end() && !m->second.views.empty())
        updateDrawings(part);
    const auto found = myDrawings.find(part->id);
    if (found == myDrawings.end()) return;
    if (std::any_of(found->second.begin(), found->second.end(), [](const Drawing& d) { return !d.views.empty(); }))
        meshForDisplay(*part);  // a new shape or precision: meshed on every core
    const auto& ctx = myViewer->context();
    auto& drawings = found->second;
    for (auto it = drawings.begin(); it != drawings.end();) {
        if (it->views.empty()) {
            for (const Handle(AIS_Shape)& o : it->shadow->presentations())
                if (!o.IsNull()) ctx->Remove(o, Standard_False);
            it = drawings.erase(it);
            continue;
        }
        copyForLook(*it->shadow, *part, it->look);
        updatePresentation(*it->shadow);
        if (it->tinted) tint(*it->shadow, true);
        for (const Handle(AIS_Shape)& o : it->shadow->presentations())
            if (!o.IsNull() && ctx->IsDisplayed(o)) ctx->Redisplay(o, Standard_False);
        ++it;
    }
}

void MainWindow::removeShadows(int partId) {
    DLOG_SLOW("MainWindow::removeShadows");
    dropMesh(partId);
    if (const auto image = myImageDrawings.find(partId); image != myImageDrawings.end()) {
        if (!image->second.prs.IsNull()) myViewer->context()->Remove(image->second.prs, Standard_False);
        myImageDrawings.erase(image);
    }
    const auto found = myDrawings.find(partId);
    if (found == myDrawings.end()) return;
    const auto& ctx = myViewer->context();
    for (Drawing& d : found->second)
        for (const Handle(AIS_Shape)& o : d.shadow->presentations())
            if (!o.IsNull()) ctx->Remove(o, Standard_False);
    myDrawings.erase(found);
}

/// Everything drawn for an object: its carrier and its drawings.
std::vector<Handle(AIS_Shape)> MainWindow::allPresentations(Part* part) {
    std::vector<Handle(AIS_Shape)> all = part->presentations();
    if (const auto found = myDrawings.find(part->id); found != myDrawings.end())
        for (Drawing& d : found->second)
            for (const Handle(AIS_Shape)& o : d.shadow->presentations()) all.push_back(o);
    return all;
}

/// The drawing of an object in one view (the former display logic, on the
/// shadow): faces shaded, edges / wireframe, overlays, in that view only, never
/// selectable.
void MainWindow::displayDrawing(Part* p, const std::set<int>& views, bool interactive) {
    DLOG_SLOW("MainWindow::displayDrawing");
    const auto& ctx = myViewer->context();
    const bool shown = !views.empty();
    // What is drawn only because sub-shapes can be selected (vertices, edges) is
    // drawn in the active view only: selection happens there; a huge shape in
    // another view costs nothing when a selection mode changes.
    const int active = myViewer ? myViewer->id() : 1;
    const std::set<int> activeOnly = views.count(active) ? std::set<int>{active} : std::set<int>{};
    auto show = [&](const Handle(AIS_Shape)& o, int mode, bool on, bool forSelection = false) {
        if (o.IsNull()) return;
        const std::set<int>& in = forSelection ? activeOnly : views;
        if (on && !in.empty()) {
            if (!ctx->IsDisplayed(o)) ctx->Display(o, mode, -1, Standard_False);
            else if (o->DisplayMode() != mode) ctx->SetDisplayMode(o, mode, Standard_False);
            for (Viewer* v : myViews) ctx->SetViewAffinity(o, v->view(), in.count(v->id()) > 0);
        } else if (ctx->IsDisplayed(o)) {
            ctx->Erase(o, Standard_False);
        }
    };
    const bool edgesSelectable = interactive && mySubShapeTypes.count(TopAbs_EDGE) > 0;
    const bool verticesSelectable = interactive && mySubShapeTypes.count(TopAbs_VERTEX) > 0;
    const bool hasFaces = TopExp_Explorer(p->shape, TopAbs_FACE).More();
    const bool onlyPoints = !TopExp_Explorer(p->shape, TopAbs_EDGE).More();
    const bool faces = hasFaces && (p->display & kShowFaces);
    const bool edges = p->display & kShowEdges;
    const int mode = onlyPoints ? (p->display ? AIS_WireFrame : PartPresentation::kEmptyMode)
                     : faces    ? AIS_Shaded
                     : edges || edgesSelectable ? AIS_WireFrame
                                                : PartPresentation::kEmptyMode;
    // A wireframe drawn only for edge selection (no edges shown, no faces): active view only.
    show(p->ais, mode, shown, mode == AIS_WireFrame && !onlyPoints && !faces && !edges);
    const bool overEdges = mode != AIS_WireFrame && TopoDS_Iterator(p->edges->Shape()).More();
    show(p->edges, AIS_WireFrame, shown && overEdges);
    // Vertices: all of them (points shown, or selectable), or those of faces showing points.
    const TopoDS_Shape vertexShape =
        (p->display & kShowPoints) || verticesSelectable ? p->allVertices : p->someVertices;
    if (!vertexShape.IsNull() && !p->vertices->Shape().IsSame(vertexShape)) {
        p->vertices->SetShape(vertexShape);
        p->vertices->SetToUpdate();  // erased, it keeps its old presentation: computed again when shown
        if (ctx->IsDisplayed(p->vertices)) ctx->Redisplay(p->vertices, Standard_False);
    }
    const bool pointsShown = p->display & kShowPoints;
    for (const Handle(AIS_Shape)& marks : {p->junctions, p->wireEnds})
        show(marks, AIS_WireFrame,
             shown && (pointsShown || verticesSelectable) && (p->display & kShowConnections) &&
                 TopoDS_Iterator(marks->Shape()).More(),
             !pointsShown);
    show(p->orientation, AIS_WireFrame,
         shown && (p->display & kShowOrientation) && !p->orientation->Shape().IsNull() &&
             TopoDS_Iterator(p->orientation->Shape()).More());
    show(p->subEdges, AIS_WireFrame,
         shown && mode != AIS_WireFrame && edgesSelectable && TopoDS_Iterator(p->subEdges->Shape()).More(), true);
    show(p->subShaded, AIS_Shaded, shown && !faces && TopoDS_Iterator(p->subShaded->Shape()).More());
    const Graphic3d_ZLayerId layer = p->front ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Default;
    for (const Handle(AIS_Shape)& o : p->presentations())
        if (!o.IsNull() && ctx->IsDisplayed(o) && o->ZLayer() != layer) ctx->SetZLayer(o, layer);
    show(p->vertices, AIS_WireFrame,
         shown && !onlyPoints && (pointsShown || verticesSelectable || TopoDS_Iterator(p->someVertices).More()),
         !pointsShown && verticesSelectable);
}

void MainWindow::showColorMesh(const std::vector<gp_Pnt>& nodes, const std::vector<std::array<int, 3>>& triangles,
                               const std::vector<gp_Dir>& normals, const std::vector<QColor>& colors) {
    if (unseenOperation() || nodes.empty()) return;
    Handle(Poly_Triangulation) t = new Poly_Triangulation(int(nodes.size()), int(triangles.size()), Standard_False);
    Handle(TColStd_HArray1OfInteger) packed = new TColStd_HArray1OfInteger(1, int(nodes.size()));
    if (normals.size() == nodes.size()) t->AddNormals();
    for (int i = 0; i < int(nodes.size()); ++i) {
        t->SetNode(i + 1, nodes[size_t(i)]);
        if (normals.size() == nodes.size()) t->SetNormal(i + 1, normals[size_t(i)]);
        QColor c = i < int(colors.size()) ? colors[size_t(i)] : QColor(Qt::gray);
        if (normals.size() == nodes.size()) c = shadedColor(c, normals[size_t(i)]);
        packed->SetValue(i + 1, (255 << 24) | (c.blue() << 16) | (c.green() << 8) | c.red());
    }
    for (int i = 0; i < int(triangles.size()); ++i)
        t->SetTriangle(i + 1, Poly_Triangle(triangles[size_t(i)][0] + 1, triangles[size_t(i)][1] + 1, triangles[size_t(i)][2] + 1));
    Handle(AIS_Triangulation) prs = new AIS_Triangulation(t);
    prs->SetColors(packed);
    prs->Attributes()->SetShadingAspect(colorMapShading());
    const auto& ctx = myViewer->context();
    ctx->Display(prs, 0, -1, Standard_False);
    ctx->SetZLayer(prs, Graphic3d_ZLayerId_Topmost);  // (over the faces and their selection highlight)
    myViewer->showOnlyHere(prs);
    myOpMarks.push_back(prs);
}

void MainWindow::pauseViews() {
    if (myViewsPaused++ > 0) return;
    const Handle(V3d_Viewer) viewer = myViewer->view()->Viewer();
    for (Viewer* v : myViews) viewer->SetViewOff(v->view());
}

void MainWindow::resumeViews(bool draw) {
    if (myViewsPaused <= 0 || --myViewsPaused > 0) return;
    const Handle(V3d_Viewer) viewer = myViewer->view()->Viewer();
    for (Viewer* v : myViews) viewer->SetViewOn(v->view());
    if (!draw) return;
    updateVisibility();  // (what waited for the views: the legends of analyses)
    myViewer->context()->UpdateCurrentViewer();
}
