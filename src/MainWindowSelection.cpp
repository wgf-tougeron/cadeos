// MainWindow: the selection: channels, sub-shapes, selection modes, the context menu.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

bool MainWindow::sameChannel(const Channel& a, const Channel& b) {
    DLOG_SLOW("MainWindow::sameChannel");
    if (a.parts != b.parts || a.collections != b.collections || a.subShapes.size() != b.subShapes.size())
        return false;
    for (size_t i = 0; i < a.subShapes.size(); ++i)
        if (a.subShapes[i].partId != b.subShapes[i].partId || !a.subShapes[i].shape.IsSame(b.subShapes[i].shape))
            return false;
    return true;
}

MainWindow::Channel MainWindow::captureSelection() const {
    DLOG_SLOW("MainWindow::captureSelection");
    Channel c;
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        if (const Part* p = partOf(it)) c.parts.push_back(p->id);
        else if (isCollection(it)) c.collections.push_back(itemPath(it));
    }
    for (const SubShape& s : selectedSubShapes())
        if (s.part) c.subShapes.push_back({s.part->id, s.shape, s.name});
    return c;
}

void MainWindow::restoreSelection(const Channel& c) {
    DLOG_SLOW("MainWindow::restoreSelection");
    const auto& ctx = myViewer->context();
    mySyncing = true;
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
        for (QTreeWidgetItem* it : partItems())
            if (std::find(c.parts.begin(), c.parts.end(), partOf(it)->id) != c.parts.end()) it->setSelected(true);
        for (const auto& path : c.collections)
            if (QTreeWidgetItem* it = itemAtPath(path); isCollection(it)) it->setSelected(true);
    }
    ctx->ClearSelected(Standard_False);
    myKeptSubShapes = c.subShapes;  // shown again in the view below, hidden ones kept
    mySyncing = false;
    resyncSelection(false);  // one redraw at the end: no flicker
    reviveKeptSelection();
    ctx->UpdateCurrentViewer();
    refreshProperties();
    updateOwnerHighlight();
}

/// Another channel: the current selection goes into the channel left, the
/// channel chosen becomes the selection, in its color. Visibility and display
/// modes do not change.
void MainWindow::setActiveChannel(int channel) {
    DLOG_SLOW("MainWindow::setActiveChannel");
    if (channel == myActiveChannel || channel < 0 || channel >= kChannels) return;
    const QScopedValueRollback syncing(mySyncingPanel, true);
    switchChannel(channel);
    // During an operation: the active field showing this channel follows it (another channel: it
    // stays frozen, e.g. while objects to hide are selected there).
    if (myOpPanel && !myAgentStart && myOpPanel->activeMirrors() && myOpPanel->activeChannel() == channel) {
        myOpPanel->mirrorActive(selectionInputs());
        tryStartMouseMode();
    }
    if (myPanel) updateInputMarker();
}

void MainWindow::switchChannel(int channel) {
    DLOG_SLOW("MainWindow::switchChannel");
    if (channel == myActiveChannel || channel < 0 || channel >= kChannels) return;
    myChannels[myActiveChannel] = captureSelection();
    // The channel left: unselected first, so that it never shows the new color.
    mySyncing = true;
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
    }
    myKeptSubShapes.clear();
    myViewer->context()->ClearSelected(Standard_False);
    mySyncing = false;
    myActiveChannel = channel;
    applyTheme();  // its highlight color
    restoreSelection(myChannels[channel]);
    myChannels[channel] = Channel();  // it lives in the view and the tree now
    myChannelActs[channel]->setChecked(true);
    noteChange();
}

std::vector<std::pair<TopoDS_Shape, QString>> MainWindow::channelInputs(const Channel& c) const {
    DLOG_SLOW("MainWindow::channelInputs");
    std::vector<std::pair<TopoDS_Shape, QString>> inputs;
    std::set<int> seen;
    auto addPart = [&](const Part* p) {
        if (p && seen.insert(p->id).second) inputs.emplace_back(p->shape, p->name);
    };
    for (QTreeWidgetItem* it : partItems())
        if (std::find(c.parts.begin(), c.parts.end(), partOf(it)->id) != c.parts.end()) addPart(partOf(it));
    for (const auto& path : c.collections)
        if (QTreeWidgetItem* coll = itemAtPath(path); isCollection(coll))
            walk(coll, [&](QTreeWidgetItem* it) { addPart(partOf(it)); });
    for (const KeptSubShape& k : c.subShapes) {
        Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == k.partId) part = up.get();
        if (!part) continue;
        if (subShapeMap(part, k.shape.ShapeType()).Contains(k.shape)) inputs.emplace_back(k.shape, k.name);
    }
    return inputs;
}

std::vector<std::pair<TopoDS_Shape, QString>> MainWindow::selectionInputs() const {
    std::vector<std::pair<TopoDS_Shape, QString>> inputs;
    for (const SubShape& s : selectionInOrder()) inputs.emplace_back(s.shape, s.name);
    return inputs;
}

void MainWindow::selectShapes(const std::vector<std::pair<TopoDS_Shape, QString>>& shapes) {
    DLOG_SLOW("MainWindow::selectShapes");
    Channel c;
    for (const auto& [shape, name] : shapes) {
        if (Part* whole = wholePartOf(shape)) {
            c.parts.push_back(whole->id);
            continue;
        }
        int index = 0;
        if (Part* owner = subShapeOwner(shape, index)) c.subShapes.push_back({owner->id, shape, name});
    }
    restoreSelection(c);
}

void MainWindow::setSelectMode(SelectMode mode) {
    DLOG_SLOW("MainWindow::setSelectMode");
    for (Viewer* v : myViews) v->setSelectionScheme(mode == SelectMode::Add      ? AIS_SelectionScheme_Add
                                 : mode == SelectMode::Remove ? AIS_SelectionScheme_Remove
                                                              : AIS_SelectionScheme_Replace);
    // In the tree too: a click toggles an item instead of replacing the selection.
    myTree->setSelectionMode(mode == SelectMode::Replace ? QAbstractItemView::ExtendedSelection
                                                         : QAbstractItemView::MultiSelection);
}

/// Nothing selected any more (hidden things included).
void MainWindow::emptySelection() {
    DLOG_SLOW("MainWindow::emptySelection");
    myKeptSubShapes.clear();
    clearSelectionNow();
    noteChange();
    refreshProperties();
    updateOwnerHighlight();
}

void MainWindow::keepSubShapes(const std::vector<SubShape>& subs) {
    DLOG_SLOW("MainWindow::keepSubShapes");
    for (const SubShape& s : subs) {
        if (!s.part) continue;
        const bool known = std::any_of(myKeptSubShapes.begin(), myKeptSubShapes.end(), [&](const KeptSubShape& k) {
            return k.partId == s.part->id && k.shape.IsSame(s.shape);
        });
        if (!known) myKeptSubShapes.push_back({s.part->id, s.shape, s.name});
    }
}

void MainWindow::reviveKeptSelection() {
    DLOG_SLOW("MainWindow::reviveKeptSelection");
    if (myKeptSubShapes.empty()) return;
    const auto& ctx = myViewer->context();
    bool changed = false;
    for (auto it = myKeptSubShapes.begin(); it != myKeptSubShapes.end();) {
        Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == it->partId) part = up.get();
        if (!part) {  // deleted
            it = myKeptSubShapes.erase(it);
            continue;
        }
        bool found = false;
        const int mode = AIS_Shape::SelectionMode(it->shape.ShapeType());
        if (ctx->IsDisplayed(part->ais) && part->ais->HasSelection(mode)) {
            for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
                const auto owner = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
                if (owner.IsNull() || !owner->Shape().IsSame(it->shape)) continue;
                if (!owner->IsSelected()) ctx->AddOrRemoveSelected(owner, Standard_False);
                found = changed = true;
                break;
            }
        }
        it = found ? myKeptSubShapes.erase(it) : it + 1;
    }
    if (changed) ctx->UpdateCurrentViewer();
}

/// Right click in the 3D view (what was under the cursor is selected).
void MainWindow::showContextMenu(const QPoint& globalPos) {
    DLOG_SLOW("MainWindow::showContextMenu");
    if (myPanel || myGrabbing) return;  // during an operation, clicks belong to it
    QMenu menu;
    // Shown but inactive objects under the cursor (clicks cannot pick them): they
    // can be selected (in the tree) or activated from here.
    {
        std::vector<Part*> inactive;
        for (const Handle(AIS_InteractiveObject)& obj : myViewer->inactiveAt(myViewer->contextPixel()))
            if (Part* p = partOf(itemOf(obj)); p && inactive.size() < 5) inactive.push_back(p);
        for (Part* p : inactive) {
            menu.addAction(icons::pick(), "Select " + p->name, this, [this, p] {
                if (QTreeWidgetItem* it = itemFor(p)) {
                    myTree->clearSelection();
                    it->setSelected(true);
                    myTree->scrollToItem(it);
                }
            });
            menu.addAction("Activate " + p->name, this, [this, p] {
                p->selectable = true;
                updateVisibility();
                resyncSelection();
                setModified(true);
            });
        }
        if (!inactive.empty()) menu.addSeparator();
    }
    addSelectionActions(menu);
    if (selectedObjects().empty() && selectedSubShapes().empty()) {  // nothing selected: the view's own settings
        Viewer* view = myViewer;
        menu.addAction(icons::eye(icons::EyeState::Hidden), "Hide all", this, &MainWindow::hideAll);  // (issue 191)
        menu.addSeparator();
        menu.addAction("Background color...", this, [this, view] { chooseViewBackground(view); });
        menu.addAction("View size...", this, [this, view] { chooseViewSize(view); });
        menu.addAction("Rename view...", this, [this, view] { renameView(view); });
    }
    menu.exec(globalPos);
}

/// Hide, show only, display mode, color, delete: for the objects and the
/// sub-shapes selected.
void MainWindow::addSelectionActions(QMenu& menu) {
    DLOG_SLOW("MainWindow::addSelectionActions");
    const auto parts = selectedObjects();
    const auto subs = selectedSubShapes();
    if (parts.empty() && subs.empty()) return;
    bool facesOrSolids = false, ownerHasHidden = false;
    for (const SubShape& s : subs) {
        const TopAbs_ShapeEnum t = s.shape.ShapeType();
        if (t == TopAbs_FACE || t == TopAbs_SOLID) facesOrSolids = true;
        if (s.part && s.part->hasHiddenSubShapes()) ownerHasHidden = true;
    }
    for (Part* p : parts)
        if (p->hasHiddenSubShapes()) ownerHasHidden = true;
    using ES = icons::EyeState;
    const bool oneSketch = myEditSketchAct && !mySketching && selectedSketch();
    if (oneSketch) myEditSketchAct->setEnabled(true);  // (the selection just made by this click)
    if ((myEditAct && myEditAct->isEnabled()) || oneSketch) {
        if (myEditAct && myEditAct->isEnabled()) menu.addAction(myEditAct);
        if (oneSketch) menu.addAction(myEditSketchAct);  // (a sketch: its drawing)
        menu.addSeparator();
    }
    if (!parts.empty() || facesOrSolids)
        menu.addAction(icons::eye(ES::Hidden), "Hide", this, &MainWindow::toggleSelectionVisibility)
            ->setShortcut(myHideAct->shortcut());
    if (!parts.empty())  // (selected objects hidden meanwhile, the selection kept: shown again)
        menu.addAction(icons::eye(ES::Visible), "Show", this, [this] { setSelectionFlags(true, true, false, false); });
    if (!parts.empty())
        menu.addAction(icons::eye(ES::Visible), "Show only", this, &MainWindow::showOnlySelection)
            ->setShortcut(myShowOnlyAct->shortcut());
    if (const std::vector<qint64> uids = selectedUids(); !uids.empty())  // (as in the tree's menu)
        menu.addAction(icons::treeFilter(0), "Filter lineage", this, [this, uids] { filterLineage(uids); });
    if (!parts.empty()) {  // their meshes in the active view (issue 126)
        menu.addAction(icons::meshState(3), "Show mesh", this, [this] { setMeshesShown(selectedObjects(), true); });
        menu.addAction(icons::meshState(2), "Hide mesh", this, [this] { setMeshesShown(selectedObjects(), false); });
    }
    // Deactivate: the objects (those of the selected sub-shapes too) can no longer be clicked.
    menu.addAction(icons::check(ES::Hidden), "Deactivate", this, [this] {
        std::set<Part*> owners;
        for (Part* p : selectedObjects()) owners.insert(p);
        for (const SubShape& s : selectedSubShapes())
            if (s.part) owners.insert(s.part);
        clearSelectionNow();
        for (Part* p : owners) p->selectable = false;
        updateVisibility();
        resyncSelection();
        setModified(true);
    });
    if (ownerHasHidden)
        menu.addAction(icons::eye(ES::Visible), "Show all sub-shapes", this, [this] {
            // The objects of the selected sub-shapes too.
            std::set<Part*> owners;
            for (const SubShape& s : selectedSubShapes())
                if (s.part) owners.insert(s.part);
            for (Part* p : owners)
                if (p->hasHiddenSubShapes())
                    refreshGeometry(p, [p] { p->hiddenFaces.clear(); p->hiddenSolids.clear(); });
            showAllFaces();
            updateVisibility();
            setModified(true);
        });
    menu.addSeparator();
    if (!parts.empty() || facesOrSolids) {
        addDisplayMenu(menu);
    }
    menu.addAction(myChangeColorAct);
    menu.addAction(myRandomColorsAct);
    menu.addAction(myResetColorAct);
    menu.addAction(myTransparencyAct);
    menu.addAction(myDeflectionAct);
    if (!parts.empty()) {
        menu.addSeparator();
        menu.addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Delete", this,
                       &MainWindow::deleteSelection)->setShortcut(QKeySequence::Delete);
    }
}

/// The object holding a sub-shape (displayed, in its maps), and its index.
/// The sub-shapes of a type of an object, numbered (from 1), kept until its
/// shape changes: mapping a big shape at each selection change made selecting
/// slower and slower.
const TopTools_IndexedMapOfShape& MainWindow::subShapeMap(const Part* part, TopAbs_ShapeEnum type) const {
    const auto key = std::make_pair(part, int(type));
    auto it = mySubShapeMaps.find(key);
    if (it != mySubShapeMaps.end() && it->second.of.IsSame(part->shape) && it->second.of.IsEqual(part->shape))
        return it->second.map;
    if (it == mySubShapeMaps.end() && mySubShapeMaps.size() > 8 * myParts.size() + 64) mySubShapeMaps.clear();
    SubShapeMap& m = mySubShapeMaps[key];
    m.of = part->shape;
    m.map.Clear();
    TopExp::MapShapes(part->shape, type, m.map);
    return m.map;
}

Part* MainWindow::subShapeOwner(const TopoDS_Shape& sub, int& index) const {
    DLOG_SLOW("MainWindow::subShapeOwner");
    index = 0;
    if (sub.IsNull()) return nullptr;
    // A sub-shape may be in several objects (edges a boolean left untouched: in its result and in the ghost it was made
    // from): the living objects first, then the ghosts a remake is on (its old inputs), then the other ghosts.
    auto in = [&](const Part* p) {
        if (isViewAid(p->kind) || p->shape.IsNull()) return false;
        index = subShapeMap(p, sub.ShapeType()).FindIndex(sub);
        return index != 0;
    };
    for (const auto& up : myParts)
        if (!up->ghost && in(up.get())) return up.get();
    for (const Part* g : myRemakeOwners)
        if (in(g)) return const_cast<Part*>(g);
    for (const auto& up : myParts)
        if (up->ghost && in(up.get())) return up.get();
    index = 0;
    return nullptr;
}

/// A representative point of a sub-shape (vertex, edge middle, face middle
/// of its UV bounds, solid: center of its bounding box), for path lengths.
static gp_Pnt middleOf(const TopoDS_Shape& s) {
    try {
        switch (s.ShapeType()) {
            case TopAbs_VERTEX: return BRep_Tool::Pnt(TopoDS::Vertex(s));
            case TopAbs_EDGE: {
                BRepAdaptor_Curve c(TopoDS::Edge(s));
                return c.Value((c.FirstParameter() + c.LastParameter()) / 2);
            }
            case TopAbs_FACE: {
                double u0, u1, v0, v1;
                BRepTools::UVBounds(TopoDS::Face(s), u0, u1, v0, v1);
                return BRepAdaptor_Surface(TopoDS::Face(s)).Value((u0 + u1) / 2, (v0 + v1) / 2);
            }
            default: break;
        }
    } catch (const Standard_Failure&) {
    }
    Bnd_Box box;
    BRepBndLib::Add(s, box);
    if (box.IsVoid()) return gp::Origin();
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
}

/// Select all in contact: every sub-shape connected to a selected one (same
/// object, same type, through shared sub-shapes), added to the selection.
void MainWindow::selectInContact() {
    DLOG_SLOW("MainWindow::selectInContact");
    const auto& ctx = myViewer->context();
    std::map<Part*, std::map<TopAbs_ShapeEnum, std::vector<TopoDS_Shape>>> seeds;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const auto o = Handle(StdSelect_BRepOwner)::DownCast(ctx->SelectedOwner());
        if (o.IsNull() || !o->HasShape() || !o->ComesFromDecomposition()) continue;
        if (Part* part = partOf(itemOf(Handle(AIS_InteractiveObject)::DownCast(o->Selectable()))))
            seeds[part][o->Shape().ShapeType()].push_back(o->Shape());
    }
    if (seeds.empty()) {
        showError("Select sub-shapes first (vertices, edges, faces or solids).");
        return;
    }
    std::vector<Handle(SelectMgr_EntityOwner)> owners;
    for (const auto& [part, byType] : seeds)
        for (const auto& [type, shapes] : byType) {
            TopTools_IndexedMapOfShape nodes;
            TopExp::MapShapes(part->shape, type, nodes);
            const auto next = subShapeNeighbors(part->shape, type, nodes);
            std::vector<bool> reached(nodes.Extent() + 1, false);
            std::vector<int> todo;
            for (const TopoDS_Shape& s : shapes)
                if (const int k = nodes.FindIndex(s); k && !reached[k]) {
                    reached[k] = true;
                    todo.push_back(k);
                }
            while (!todo.empty()) {
                const int k = todo.back();
                todo.pop_back();
                for (int m : next[k])
                    if (!reached[m]) {
                        reached[m] = true;
                        todo.push_back(m);
                    }
            }
            const int mode = AIS_Shape::SelectionMode(type);
            if (!part->ais->HasSelection(mode)) continue;
            for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
                const auto o = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
                if (o.IsNull() || !o->HasShape()) continue;
                const int k = nodes.FindIndex(o->Shape());
                if (k && reached[k] && std::none_of(owners.begin(), owners.end(), [&](const auto& x) { return x == o; }))
                    owners.push_back(o);
            }
        }
    myViewer->addToSelection(owners);
}

void MainWindow::selectShortestPath(const Handle(SelectMgr_EntityOwner)& clicked) {
    DLOG_SLOW("MainWindow::selectShortestPath");
    const auto brep = Handle(StdSelect_BRepOwner)::DownCast(clicked);
    Part* part = partOf(itemOf(Handle(AIS_InteractiveObject)::DownCast(clicked->Selectable())));
    if (brep.IsNull() || !brep->HasShape() || !clicked->ComesFromDecomposition() || !part) {
        myViewer->addToSelection({clicked});  // a whole object: added
        return;
    }
    const TopoDS_Shape target = brep->Shape();
    const TopAbs_ShapeEnum type = target.ShapeType();
    // The last selected sub-shape of that type on that object (selection order).
    TopoDS_Shape from;
    const auto& ctx = myViewer->context();
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const auto o = Handle(StdSelect_BRepOwner)::DownCast(ctx->SelectedOwner());
        if (!o.IsNull() && o->HasShape() && o->ComesFromDecomposition() && o->Selectable() == clicked->Selectable() &&
            o->Shape().ShapeType() == type && !o->Shape().IsSame(target))
            from = o->Shape();
    }
    TopTools_IndexedMapOfShape nodes;
    TopExp::MapShapes(part->shape, type, nodes);
    const int start = from.IsNull() ? 0 : nodes.FindIndex(from), goal = nodes.FindIndex(target);
    std::vector<int> path;
    if (start == 0 || goal == 0) {
        path = {goal};
    } else {
        const int n = nodes.Extent();
        const std::vector<std::vector<int>> next = subShapeNeighbors(part->shape, type, nodes);
        std::vector<gp_Pnt> at(n + 1);
        for (int k = 1; k <= n; ++k) at[k] = middleOf(nodes(k));
        // Dijkstra.
        std::vector<double> dist(n + 1, std::numeric_limits<double>::infinity());
        std::vector<int> before(n + 1, 0);
        using Item = std::pair<double, int>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
        dist[start] = 0;
        queue.push({0, start});
        while (!queue.empty()) {
            const auto [d, k] = queue.top();
            queue.pop();
            if (d > dist[k]) continue;
            if (k == goal) break;
            for (int m : next[k]) {
                const double nd = d + at[k].Distance(at[m]) + 1e-12;  // ties: fewer steps
                if (nd < dist[m]) {
                    dist[m] = nd;
                    before[m] = k;
                    queue.push({nd, m});
                }
            }
        }
        if (!std::isfinite(dist[goal])) {
            statusBar()->showMessage("No path: they are not connected.", 3000);
            path = {goal};
        } else {
            for (int k = goal; k != 0; k = k == start ? 0 : before[k]) path.push_back(k);
        }
    }
    // Their owners in the object's selection of that type.
    std::set<int> wanted(path.begin(), path.end());
    std::vector<Handle(SelectMgr_EntityOwner)> owners;
    const int mode = AIS_Shape::SelectionMode(type);
    if (part->ais->HasSelection(mode))
        for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
            const auto o = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
            if (o.IsNull() || !o->HasShape()) continue;
            if (wanted.count(nodes.FindIndex(o->Shape())) &&
                std::none_of(owners.begin(), owners.end(), [&](const auto& x) { return x == o; }))
                owners.push_back(o);
        }
    myViewer->addToSelection(owners);
}

/// Natural order: runs of digits compared by their value (2 before 10), the rest by the collator
/// (case ignored). (QCollator's numeric mode depends on ICU, missing in some Qt builds.)
static bool naturalLess(const QString& a, const QString& b, const QCollator& collator) {
    int i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].isDigit() && b[j].isDigit()) {
            int i2 = i, j2 = j;
            while (i2 < a.size() && a[i2].isDigit()) ++i2;
            while (j2 < b.size() && b[j2].isDigit()) ++j2;
            QString x = a.mid(i, i2 - i), y = b.mid(j, j2 - j);
            while (x.size() > 1 && x[0] == '0') x.remove(0, 1);
            while (y.size() > 1 && y[0] == '0') y.remove(0, 1);
            if (x.size() != y.size()) return x.size() < y.size();
            if (x != y) return x < y;
            i = i2;
            j = j2;
            continue;
        }
        int i2 = i, j2 = j;
        while (i2 < a.size() && !a[i2].isDigit()) ++i2;
        while (j2 < b.size() && !b[j2].isDigit()) ++j2;
        const int c = collator.compare(a.mid(i, i2 - i), b.mid(j, j2 - j));
        if (c != 0) return c < 0;
        i = i2;
        j = j2;
    }
    return a.size() - i < b.size() - j;
}

/// The selected tree items sorted by name (numbers in names by value) within each
/// folder, from the place of the first selected one there; the others stay in order.
void MainWindow::sortSelectionByName() {
    DLOG_SLOW("MainWindow::sortSelectionByName");
    finishOperation();
    const auto selected = myTree->selectedItems();
    std::map<QTreeWidgetItem*, std::vector<QTreeWidgetItem*>> byParent;  // null: the root
    for (QTreeWidgetItem* it : selected) byParent[it->parent()].push_back(it);
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    // Expanded folders stay expanded (taking an item out folds it).
    std::vector<QTreeWidgetItem*> expanded;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (it->isExpanded()) expanded.push_back(it);
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (QTreeWidgetItem* it : selected) walk(it);
    bool moved = false;
    {
        QSignalBlocker block(myTree);
        for (auto& [parent, items] : byParent) {
            if (items.size() < 2) continue;
            auto indexOf = [&](QTreeWidgetItem* it) {
                return parent ? parent->indexOfChild(it) : myTree->indexOfTopLevelItem(it);
            };
            int first = std::numeric_limits<int>::max();
            for (QTreeWidgetItem* it : items) first = std::min(first, indexOf(it));
            std::stable_sort(items.begin(), items.end(), [&](QTreeWidgetItem* a, QTreeWidgetItem* b) {
                return naturalLess(a->text(kColName), b->text(kColName), collator);
            });
            for (QTreeWidgetItem* it : items) {  // out, then back in name order
                if (parent) parent->takeChild(parent->indexOfChild(it));
                else myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(it));
            }
            int at = first;
            for (QTreeWidgetItem* it : items) {
                if (parent) parent->insertChild(at++, it);
                else myTree->insertTopLevelItem(at++, it);
            }
            moved = true;
        }
        for (QTreeWidgetItem* it : expanded) it->setExpanded(true);
        for (QTreeWidgetItem* it : selected) it->setSelected(true);
    }
    if (!moved) return;
    myItemIndexValid = false;
    updateCutMarks();
    setModified(true);
}

/// A selection made by the user while an operation is open: an input of the
/// expected kind feeds the panel; anything else ends the operation (it is then
/// one undo step).
void MainWindow::onUserSelectionChanged() {
    DLOG_SLOW("MainWindow::onUserSelectionChanged");
    emit userSelectionChanged();
    if (!myPanel || (myGrabbing && !myGrabPassClick)) return;
    // New point, Coordinates, not live: a point clicked gives its X, Y, Z (issue 164).
    if (myOp == Op::Point && myOpPanel && !myAgentStart && !mySyncingPanel && myOpPanel->currentTab() == 0 && !myPointLive) {
        for (const auto& [shape, name] : selectionInputs())
            if (!shape.IsNull() && shape.ShapeType() == TopAbs_VERTEX) {
                const gp_Pnt at = BRep_Tool::Pnt(TopoDS::Vertex(shape));
                QString ignored;
                myOpPanel->setValues(QJsonObject{{"x", at.X()}, {"y", at.Y()}, {"z", at.Z()}}, &ignored);
                updateOp();
                break;
            }
        return;
    }
    if (myOpPanel && !myAgentStart && !mySyncingPanel) {
        // The active Set / List field: a copy of its channel's selection (another channel active:
        // the field stays as it is).
        if (myOpPanel->activeMirrors()) {
            if (myOpPanel->activeChannel() == myActiveChannel) {
                const QScopedValueRollback syncing(mySyncingPanel, true);
                myOpPanel->mirrorActive(selectionInputs());
                updateInputMarker();
                tryStartMouseMode();
            }
            return;
        }
        // No field active (or none at all: Play assembly, Drag assembly...): the selection is free (nothing goes into
        // the fields, no message).
        if (myOpPanel->activeFieldKey().isEmpty()) return;
        // A Single field: the last thing selected that it takes; then the next empty field, if any.
        if (myOpPanel->activeIsSingle()) {
            auto picks = selectionInputs();
            if (picks.empty()) return;
            std::reverse(picks.begin(), picks.end());
            const QString key = myOpPanel->activeFieldKey();
            if (!myOpPanel->fillActive(picks))
                showError("This cannot go into the active field of the operation.");
            if (myOpPanel->activeFieldKey() == key) syncPanelField(true);  // the selection: the field's shape
            tryStartMouseMode();
            return;
        }
    }
    // Shift (or Ctrl, or the Add / Remove selection modes): the active Set / List
    // field gets more (or less); otherwise only what was clicked.
    const Qt::KeyboardModifiers keys = QGuiApplication::queryKeyboardModifiers();
    myPanel->setReplacing(!(keys & (Qt::ShiftModifier | Qt::ControlModifier)) &&
                          myViewer->selectionScheme() == AIS_SelectionScheme_Replace);
    const OperationPanel::Pick pick = myPanel->takeSelection();
    myPanel->setReplacing(false);
    if (pick != OperationPanel::Pick::None) {
        if (myPanel->consumesSelection())
            clearSelectionQuietly();  // the inputs are drawn in white; every click toggles one
        tryStartMouseMode();  // its shapes (and axis) given: the mouse mode starts
        return;
    }
    // A click never ends the operation (OK / Return, Cancel / Esc do): in the void it
    // does nothing; on something the active field cannot take (another kind of shape,
    // a display decoration such as an arrow head) it says so.
    const bool hitSomething = myViewer->context()->NbSelected() > 0 || !myTree->selectedItems().isEmpty();
    if (!hitSomething) return;
    showError("This cannot go into the active field of the operation.");
    if (myPanel->consumesSelection()) clearSelectionQuietly();
}

// ---------------------------------------------------------------------------
// Sub-shape selection
// ---------------------------------------------------------------------------

/// No selection button pressed: whole objects are selectable in the 3D view.
/// Otherwise only their sub-shapes of the pressed types.
void MainWindow::applySelectionModes(Part* p) {
    DLOG_SLOW("MainWindow::applySelectionModes");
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
    // Inactive: its selections unloaded too. Loaded but deactivated, thousands of
    // objects still made the selector rebuild its search tree at the first hover
    // after each change (seconds). They are computed again when it is active.
    if (wanted.empty()) {
        if (ctx->SelectionManager()->Contains(p->ais)) ctx->SelectionManager()->Remove(p->ais);
        return;
    }
    // Active again after being unloaded: loaded back first (the context still
    // believed its modes active, nothing could pick it until hidden and shown).
    if (!ctx->SelectionManager()->Contains(p->ais)) {
        ctx->Deactivate(p->ais);
        ctx->SelectionManager()->Load(p->ais);
    }
    for (int mode : wanted) ctx->Activate(p->ais, mode);
}

/// Log: the selectable types, and the modes really active on the shown objects.
void MainWindow::logSelectionModes(const QString& why) {
    DLOG_SLOW("MainWindow::logSelectionModes");
    QStringList types, objects;
    for (TopAbs_ShapeEnum t : mySubShapeTypes)
        types << (t == TopAbs_VERTEX ? "vertices" : t == TopAbs_EDGE ? "edges" : t == TopAbs_FACE ? "faces" : "solids");
    const auto& ctx = myViewer->context();
    int n = 0;
    for (const auto& up : myParts) {
        if (up->ais.IsNull() || !ctx->IsDisplayed(up->ais) || up->name.isEmpty()) continue;
        if (++n > 8) {
            objects << "...";
            break;
        }
        TColStd_ListOfInteger modes;
        ctx->ActivatedModes(up->ais, modes);
        QStringList m;
        for (int mode : modes) m << QString::number(mode);
        objects << QString("%1 {%2}").arg(up->name, m.join(" "));
    }
    dlog::write("modes", QString("%1: types [%2] (none = whole objects); modes: %3")
                             .arg(why, types.join(", "), objects.join(", ")));
}

/// Sets the selectable sub-shape types by pressing / releasing the buttons.
void MainWindow::setSubShapeTypes(const std::set<TopAbs_ShapeEnum>& types) {
    DLOG_SLOW("MainWindow::setSubShapeTypes");
    for (auto& [type, action] : mySubShapeActions) action->setChecked(types.count(type) > 0);
}

void MainWindow::setSubShapeSelectable(TopAbs_ShapeEnum type, bool selectable) {
    DLOG_SLOW("MainWindow::setSubShapeSelectable");
    if (selectable)
        mySubShapeTypes.insert(type);
    else
        mySubShapeTypes.erase(type);
    if (myWholeObjectsAct) myWholeObjectsAct->setChecked(mySubShapeTypes.empty());
    // Chosen by the user while a field takes "what the user selects" (Detach's
    // sub-shapes...): that field keeps this mode after each click.
    if (myPanel && !myApplyingPanelMode && myPanel->expectedInput() == OperationPanel::kUserSelectionMode)
        mySubShapeTypesBefore = mySubShapeTypes;
    updateVisibility();  // overlays and selection modes
    logSelectionModes(QString("%1 %2").arg(selectable ? "+" : "-").arg(int(type)));
    resyncSelection();
    refreshProperties();
}

/// Rebuilds the 3D selection: objects selected in the tree, plus the selected
/// sub-shapes whose type is still selectable.
void MainWindow::resyncSelection(bool redraw) {
    DLOG_SLOW("MainWindow::resyncSelection");
    scheduleMateMarker();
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
    // The objects selected themselves (a selected folder does not select its
    // content: highlighting every object of a big folder took ages).
    for (Part* p : selectedParts())
        if (p->kind == PrimKind::PartFile) {  // (a Part: its pieces)
            for (Part* piece : partFilePieces(p, false))
                if (ctx->IsDisplayed(piece->ais) && !ctx->IsSelected(piece->ais)) ctx->AddOrRemoveSelected(piece->ais, Standard_False);
        } else if (ctx->IsDisplayed(p->ais)) {
            ctx->AddOrRemoveSelected(p->ais, Standard_False);
        } else if (!p->dimension.IsNull() && ctx->IsDisplayed(p->dimension)) {
            ctx->AddOrRemoveSelected(p->dimension, Standard_False);
        }
    if (redraw) ctx->UpdateCurrentViewer();
}

/// Sub-shapes selected in the 3D view (display decorations such as arrow heads
/// are ignored: they are not part of the object's geometry).
std::vector<MainWindow::SubShape> MainWindow::selectedSubShapes() const {
    DLOG_SLOW("MainWindow::selectedSubShapes");
    std::vector<SubShape> result;
    const auto& ctx = myViewer->context();
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (!owner->ComesFromDecomposition() || brep.IsNull() || !brep->HasShape()) continue;
        Part* p = partOf(itemOf(ctx->SelectedInteractive()));
        if (!p) continue;
        TopoDS_Shape sub = brep->Shape();
        const TopTools_IndexedMapOfShape& own = subShapeMap(p, sub.ShapeType());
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
            {TopAbs_COMPSOLID, "compsolid"},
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
    // Selected, then hidden: still selected (if still part of their object).
    for (const KeptSubShape& k : myKeptSubShapes) {
        Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == k.partId) part = up.get();
        if (!part) continue;
        if (!subShapeMap(part, k.shape.ShapeType()).Contains(k.shape)) continue;
        if (std::none_of(result.begin(), result.end(), [&](const SubShape& r) { return r.shape.IsSame(k.shape); }))
            result.push_back({part, k.shape, k.name});
    }
    return result;
}

std::vector<MainWindow::SubShape> MainWindow::selectionInOrder() const {
    DLOG_SLOW("MainWindow::selectionInOrder");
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

/// Deferred: Qt restores a tree selection changed from within its own selection
/// signal (and while the mouse button is down), so the selection is emptied once
/// the current event is over, if the same operation is still open.
void MainWindow::clearSelectionQuietly() {
    DLOG_SLOW("MainWindow::clearSelectionQuietly");
    QTimer::singleShot(0, this, [this, panel = QPointer<OperationPanel>(myPanel)] {
        if (!panel || panel != myPanel) return;
        clearSelectionNow();
    });
}

void MainWindow::clearSelectionNow() {
    DLOG_SLOW("MainWindow::clearSelectionNow");
    scheduleMateMarker();
    myKeptSubShapes.clear();
    QTimer::singleShot(0, this, &MainWindow::updateOwnerHighlight);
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
/// What Edit edits: the one object selected (a ghost too, selected alone in the tree), parametric or a sketch.
Part* MainWindow::editTarget() const {
    Part* p = nullptr;
    const auto parts = selectedObjects();
    if (parts.size() == 1 && selectedSubShapes().empty()) {
        p = parts.front();
    } else if (parts.empty()) {
        const auto items = myTree->selectedItems();
        if (items.size() == 1) p = partOf(items.front());
    }
    if (!p) return nullptr;
    return p->hasRemake() || (p->kind == PrimKind::Sketch && !p->sketch.isEmpty()) ? p : nullptr;
}

std::vector<Part*> MainWindow::selectedObjects() const {
    DLOG_SLOW("MainWindow::selectedObjects");
    std::vector<Part*> parts;
    for (QTreeWidgetItem* it : partItems()) {
        const bool selected = it->isSelected() || ancestorSelected(it);
        // (A ghost only when its own row is: a folder shown, hidden, deleted... leaves its ghosts as they are, issue 228.)
        if (partOf(it)->ghost ? it->isSelected() && !it->isHidden() : selected) parts.push_back(partOf(it));
    }
    return parts;
}

std::vector<Part*> MainWindow::selectedParts() const {
    DLOG_SLOW("MainWindow::selectedParts");
    std::vector<Part*> parts;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (Part* p = partOf(it); p && (!p->ghost || !it->isHidden())) parts.push_back(p);
    return parts;
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------

/// In the tree, the objects owning the selected sub-shapes get a light amber
/// background (the selection itself keeps the usual highlight).
void MainWindow::updateOwnerHighlight() {
    DLOG_SLOW("MainWindow::updateOwnerHighlight");
    std::set<const Part*> owners;
    for (const SubShape& s : selectedSubShapes())
        if (s.part) owners.insert(s.part);
    // A light shade of the active channel's color (the selection color).
    const QColor channel = gTheme.channels[myActiveChannel], base = myTree->palette().color(QPalette::Base);
    const QColor ownerColor((channel.red() * 35 + base.red() * 65) / 100,
                            (channel.green() * 35 + base.green() * 65) / 100,
                            (channel.blue() * 35 + base.blue() * 65) / 100);
    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* it : partItems()) {
        const bool owner = owners.count(partOf(it)) > 0;
        // Changed only where it changes (or the color changed): every row repainted
        // at each click with thousands of objects.
        const QString mark = owner ? ownerColor.name() : QString();
        if (it->data(kColName, kRoleOwnerMark).toString() == mark) continue;
        it->setData(kColName, kRoleOwnerMark, mark);
        for (int column = 0; column < myTree->columnCount(); ++column)
            it->setBackground(column, owner ? QBrush(ownerColor) : QBrush());
        if (owner && !it->isSelected()) myTree->scrollToItem(it);
    }
    updateOrientationSelected();  // (the selection's other mark)
}

void MainWindow::updateOrientationSelected() {
    DLOG_SLOW("MainWindow::updateOrientationSelected");
    if (!myViewer) return;
    const auto& ctx = myViewer->context();
    if (!myOrientationSelected.IsNull()) ctx->Remove(myOrientationSelected, Standard_False);
    myOrientationSelected.Nullify();
    const int view = activeViewId();
    auto showsOrientation = [view](const Part* p) {
        const Part::ViewLook look = p->lookIn(view);
        return look.visible && (look.display & kShowOrientation);
    };
    TopoDS_Compound arrows;
    BRep_Builder b;
    b.MakeCompound(arrows);
    bool any = false;
    for (const Part* p : selectedObjects())
        if (showsOrientation(p)) {
            b.Add(arrows, edgeArrows(p->displayShape()));
            any = true;
        }
    for (const SubShape& s : selectedSubShapes())
        if (s.part && showsOrientation(s.part)) {
            b.Add(arrows, edgeArrows(s.shape));
            any = true;
        }
    if (any) {
        myOrientationSelected = new AIS_Shape(arrows);
        myOrientationSelected->SetColor(occColor(gTheme.channels[myActiveChannel]));
        myOrientationSelected->SetWidth(gEdgeWidth);
        ctx->Display(myOrientationSelected, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(myOrientationSelected, Graphic3d_ZLayerId_Topmost);
        myViewer->showOnlyHere(myOrientationSelected);
    }
    ctx->UpdateCurrentViewer();
}

/// Something selected (in the tree or a view; or nothing, a click in the empty space): a parameter selected no longer is
/// (its users' marks go).
void MainWindow::unselectParameters() {
    if (myParametersTable && !myParametersTable->selectedItems().isEmpty()) myParametersTable->clearSelection();
}

void MainWindow::onTreeSelectionChanged() {
    scheduleMateMarker();  // (a mate selected: what it holds, in fluorescent wireframe)
    if (!mySyncing) unselectParameters();
    if (mySketching && mySketchTool == SketchTool::Project && !myLoading && !mySyncing)  // projected at once
        QTimer::singleShot(0, this, [this] {
            if (mySketching && mySketchTool == SketchTool::Project && projectSelectionIntoSketch())
                setSketchTool(SketchTool::None);  // (projected: the tool is left, as after a click in the view)
        });
    DLOG_SLOW("MainWindow::onTreeSelectionChanged");
    if (!mySyncing && !myLoading) noteChange();  // an undo step
    if (!mySyncing) {
        mySyncing = true;
        resyncSelection();
        mySyncing = false;
    }
    refreshProperties();
    updateOwnerHighlight();
    onUserSelectionChanged();
}

void MainWindow::onViewerSelectionChanged() {
    DLOG_SLOW("MainWindow::onViewerSelectionChanged");
    scheduleMateMarker();
    if (mySyncing) return;
    unselectParameters();  // (a click in a view, on an object or in the empty space)
    mySyncing = true;
    const auto& ctx = myViewer->context();
    // Collect first: changing the tree selection triggers code that iterates over
    // the 3D selection too, and the context has a single selection iterator.
    std::vector<QTreeWidgetItem*> items;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        if (ctx->SelectedOwner()->ComesFromDecomposition()) continue;  // sub-shape
        QTreeWidgetItem* it = itemOf(ctx->SelectedInteractive());
        // A piece of a Part: the Part (one object), but for an operation's fields (a joint takes the piece).
        if (Part* owner = !myOpPanel ? partFileOf(partOf(it)) : nullptr) it = itemFor(owner);
        if (it && std::find(items.begin(), items.end(), it) == items.end()) items.push_back(it);
    }
    if (myViewer->lastClickScheme() == AIS_SelectionScheme_Replace) {
        myKeptSubShapes.clear();  // a new selection
    } else {
        // Adding / removing / toggling (Shift) in the view: what it does not
        // show stays selected (hidden sub-shapes, collections, hidden objects).
        for (QTreeWidgetItem* it : myTree->selectedItems()) {
            const Part* p = partOf(it);
            if (!p || !ctx->IsDisplayed(p->ais))
                if (std::find(items.begin(), items.end(), it) == items.end()) items.push_back(it);
        }
    }
    {
        QStringList objects, subs;
        for (QTreeWidgetItem* it : items) objects << it->text(kColName);
        mySyncing = false;
        for (const SubShape& s : selectedSubShapes()) subs << s.name;
        mySyncing = true;
        dlog::write("selection", QString("view: scheme %1, objects [%2], sub-shapes [%3], kept hidden %4")
                                     .arg(int(myViewer->lastClickScheme()))
                                     .arg(objects.join(", "), subs.join(", "))
                                     .arg(myKeptSubShapes.size()));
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
    updateOwnerHighlight();
    onUserSelectionChanged();
    noteChange();  // an undo step (the study is not modified)
}

/// What Info's measures were computed for (issue 192): the selected objects and sub-shapes.
QString MainWindow::infoSelectionKey() {
    QStringList key;
    for (const Part* p : selectedParts()) key << QString("%1:%2").arg(p->id).arg(p->geomKey);
    for (const SubShape& s : selectedSubShapes()) key << s.name;
    return key.join("|");
}
