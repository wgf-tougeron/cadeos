// MainWindow: the objects: deleting, copying, pasting, locking, their geometry, what is made from them.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

bool MainWindow::measureOf(const Part& part, double& value) {
    return measureValue(part, value);
}

/// Del with sub-shapes selected: they leave their objects at once, like Remove
/// sub-shapes without its panel (one undo step). False when none is selected.
bool MainWindow::removeSelectedSubShapes() {
    DLOG_SLOW("MainWindow::removeSelectedSubShapes");
    const std::vector<SubShape> selected = selectedSubShapes();
    if (selected.empty()) return false;
    std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byPart;
    QStringList locked;
    for (const SubShape& sub : selected) {
        if (!sub.part) continue;
        if (isLocked(sub.part)) {
            if (!locked.contains(sub.part->name)) locked << sub.part->name;
            continue;
        }
        auto it = std::find_if(byPart.begin(), byPart.end(), [&](const auto& e) { return e.first == sub.part; });
        if (it == byPart.end()) byPart.push_back({sub.part, {sub.shape}});
        else it->second.push_back(sub.shape);
    }
    if (!locked.isEmpty()) showError("Locked, left as it is: " + locked.join(", "));
    if (byPart.empty()) return true;
    std::vector<std::pair<Part*, TopoDS_Shape>> results;
    for (const auto& [part, subs] : byPart) {
        QString error;
        const TopoDS_Shape r = build::removeSubShapes(part->shape, subs, &error);
        if (r.IsNull()) {
            showError("Remove sub-shapes: " + (error.isEmpty() ? QString("failed.") : error));
            return true;
        }
        results.emplace_back(part, build::simplest(r));
    }
    dlog::write("op", QString("Del: %1 sub-shape(s) removed from %2 object(s)").arg(selected.size()).arg(results.size()));
    QJsonArray items, changed;
    for (const SubShape& sub : selected)
        if (sub.part) items.append(QJsonObject{{"uid", sub.part->uid}, {"name", sub.name}});
    for (const auto& [part, shape] : results) changed.append(journalRef(part));
    clearSelectionNow();  // the selected sub-shapes are about to disappear
    myInPlace = results;
    myInPlaceDeleted.clear();
    applyInPlace();
    myInPlace.clear();
    addJournal({{"kind", "edit"},
                {"title", "Remove sub-shapes"},
                {"inputs", QJsonArray{QJsonObject{{"label", "Shapes"}, {"items", items}}}},
                {"changed", changed}});
    return true;
}

void MainWindow::deleteSelection() {
    DLOG_SLOW("MainWindow::deleteSelection");
    // Inputs selected in a list of the operation panel: Del removes them from it.
    // During an operation Del deletes nothing else (the selection is the operation's inputs).
    if (myPanel) {
        if (myOp == Op::Face && myOpPanel && myTangentPickRow >= 0) {  // a row's Tangent to field: emptied
            if (myTangentPickRow < int(myTangentRowKeys.size()))
                if (auto it = myTangentChoices.find(myTangentRowKeys[size_t(myTangentPickRow)]); it != myTangentChoices.end())
                    it->second.chosen = -1;
            myTangentPickRow = -1;
            myTangentGlow.Nullify();
            myTangentPickError.clear();
            updateInputMarker();
            updateOp();
            return;
        }
        if (myOpPanel && myOpPanel->removeHighlighted()) {
            if (myOpPanel->activeMirrors()) syncPanelField(true);
        } else if (myOpPanel && myOpPanel->clearActiveSingle()) {  // a field of one shape: emptied
            syncPanelField(true);
            updateInputMarker();
            updateOp();
        }
        return;
    }
    finishOperation();  // the panel may refer to the objects being deleted
    // Sub-shapes selected: removed from their objects at once (no confirmation:
    // Ctrl+Z gives them back).
    if (removeSelectedSubShapes()) return;
    // The sketch being edited (and a folder holding it) is not deleted.
    if (mySketching && mySketchEdited)
        for (QTreeWidgetItem* it : myTree->selectedItems()) {
            bool holds = partOf(it) == mySketchEdited;
            walk(it, [&](QTreeWidgetItem* inside) { holds = holds || partOf(inside) == mySketchEdited; });
            if (holds) {
                it->setSelected(false);
                showError(mySketchEdited->name + " is being edited: not deleted.");
            }
        }
    // Locked objects (and the folders holding one) are not deleted.
    QStringList locked;
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        bool holdsLocked = isCollection(it) && it->data(kColName, kRoleCollLocked).toBool();
        walk(it, [&](QTreeWidgetItem* inside) {
            if (const Part* p = partOf(inside); p && isLocked(p)) holdsLocked = true;
        });
        if (const Part* p = partOf(it); p && isLocked(p)) holdsLocked = true;
        if (holdsLocked) {
            locked << it->text(kColName);
            it->setSelected(false);
        }
    }
    if (!locked.isEmpty()) showError("Locked, not deleted: " + locked.join(", "));
    const auto selectedItems = myTree->selectedItems();
    if (selectedItems.isEmpty()) return;
    // No confirmation (issue 168): Ctrl+Z gives them back.
    const auto& ctx = myViewer->context();
    // Sort the selection before deleting anything: deleted items must not be
    // looked at again.
    std::vector<QTreeWidgetItem*> objects, collections, labels;
    bool ghosts = false;
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        if (it->isHidden()) continue;  // (a ghost's hidden row, taken by a Shift range: not deleted, issue 216)
        // Never a ghost: deleting makes a ghost; a ghost goes by itself once nothing is made from it.
        if (const Part* p = partOf(it); p && p->ghost) {
            ghosts = true;
            continue;
        }
        (isCollection(it) ? collections : isLabel(it) ? labels : objects).push_back(it);
    }
    // What is inside a selected collection is deleted with the collection.
    for (auto* list : {&objects, &collections, &labels})
        list->erase(std::remove_if(list->begin(), list->end(), ancestorSelected), list->end());

    if (ghosts && objects.empty() && collections.empty() && labels.empty()) {
        showError("Ghosts are not deleted: each one goes by itself once nothing is made from it.");
        return;
    }
    auto removePart = [this](QTreeWidgetItem* it) { removePartItem(it); };
    std::vector<QTreeWidgetItem*> doomed = objects;
    doomed.insert(doomed.end(), collections.begin(), collections.end());
    const QJsonArray deletedRefs = refsOf(doomed);

    QSignalBlocker block(myTree);
    {
        // The ghosts no longer needed are forgotten once, at the end: forgetting them during the loop deleted items
        // still listed (a crash, issue 216). The objects are found again by their uid (never a deleted item).
        const QScopedValueRollback deferred(myPruneDeferred, true);
        std::vector<qint64> uids;
        for (QTreeWidgetItem* it : objects)
            if (const Part* p = partOf(it)) uids.push_back(p->uid);
        for (qint64 uid : uids)
            if (Part* p = partByUid(uid))
                if (QTreeWidgetItem* it = itemFor(p)) removePart(it);
        for (QTreeWidgetItem* it : collections) removeCollectionItem(it);  // with their content
    }
    pruneGhosts();
    for (QTreeWidgetItem* it : labels) {
        if (it == myActiveCollection) myActiveCollection = nullptr;  // the target (a label) goes
        delete it;
    }
    block.unblock();
    updateVisibility();  // (the objects made ghosts: no longer drawn)
    ctx->UpdateCurrentViewer();
    refreshProperties();
    if (!deletedRefs.isEmpty()) addJournal({{"kind", "delete"}, {"title", "Delete"}, {"deleted", deletedRefs}});
    if (!objects.empty() || !collections.empty() || !labels.empty()) setModified(true);
}

void MainWindow::copySelection() {
    DLOG_SLOW("MainWindow::copySelection");
    finishOperation();
    const auto items = topSelected(myTree);
    if (items.empty()) return;
    std::function<ClipNode(QTreeWidgetItem*)> snapshot = [&](QTreeWidgetItem* it) {
        ClipNode node;
        if (isLabel(it)) {
            node.label = true;
            node.name = it->text(kColName);
            node.style = it->data(kColName, kRoleLabel).toString();
            return node;
        }
        if (Part* p = partOf(it)) {
            node.part = std::make_unique<Part>(*p);
            node.part->nullifyPresentations();
            node.part->id = 0;
            return node;
        }
        node.name = it->text(kColName);
        node.visible = it->data(kColName, kRoleCollVisible).toBool();
        node.views = collectionViews(it);
        node.selectable = it->data(kColName, kRoleCollSelectable).toBool();
        for (int i = 0; i < it->childCount(); ++i)
            if (isCollection(it->child(i)) || partOf(it->child(i)) || isLabel(it->child(i)))
                node.children.push_back(snapshot(it->child(i)));
        return node;
    };
    myClipboard.clear();
    myCutParts.clear();
    myCutFolders.clear();
    for (QTreeWidgetItem* it : items) myClipboard.push_back(snapshot(it));
    updateCutMarks();
    statusBar()->showMessage(QString("Copied: %1").arg(items.size()), 3000);
}

void MainWindow::cutSelection() {
    DLOG_SLOW("MainWindow::cutSelection");
    finishOperation();
    const auto items = topSelected(myTree);
    if (items.empty()) return;
    myClipboard.clear();
    myCutParts.clear();
    myCutFolders.clear();
    for (QTreeWidgetItem* it : items) {
        if (Part* p = partOf(it)) myCutParts.push_back(p->id);
        else if (isCollection(it) || isLabel(it)) myCutFolders.push_back(itemPath(it));  // (labels too)
    }
    updateCutMarks();
    statusBar()->showMessage(QString("Cut: %1").arg(items.size()), 3000);
}

/// The names of the objects and folders waiting to be moved by Ctrl+V (and of
/// what is inside such folders) are gray.
void MainWindow::updateCutMarks() {
    DLOG_SLOW("MainWindow::updateCutMarks");
    std::set<QTreeWidgetItem*> cutFolders;
    for (const auto& path : myCutFolders)
        if (QTreeWidgetItem* it = itemAtPath(path); isCollection(it) || isLabel(it)) cutFolders.insert(it);
    std::function<void(QTreeWidgetItem*, bool)> walk = [&](QTreeWidgetItem* it, bool inCut) {
        const Part* p = partOf(it);
        const bool cut = inCut || cutFolders.count(it) ||
                         (p && std::find(myCutParts.begin(), myCutParts.end(), p->id) != myCutParts.end());
        it->setData(kColName, kRoleCut, cut ? QVariant(true) : QVariant());
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i), cut);
    };
    QSignalBlocker block(myTree);
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) walk(myTree->topLevelItem(i), false);
}

/// Pasted below the item selected in the tree (same folder), or at the end
/// of the selected folder; nothing selected: at the end of the tree.
void MainWindow::pasteClipboard() {
    DLOG_SLOW("MainWindow::pasteClipboard");
    finishOperation();
    if (myClipboard.empty() && myCutParts.empty() && myCutFolders.empty()) return;
    QTreeWidgetItem* at = myTree->currentItem();
    if (!at || !at->isSelected()) {
        const auto selected = myTree->selectedItems();
        at = selected.isEmpty() ? nullptr : selected.last();
    }
    QTreeWidgetItem* parent = nullptr;
    int index = myTree->topLevelItemCount();
    if (at && isCollection(at)) {
        parent = at;
        index = at->childCount();
    } else if (at) {
        parent = at->parent();
        index = (parent ? parent->indexOfChild(at) : myTree->indexOfTopLevelItem(at)) + 1;
    }
    auto place = [&](QTreeWidgetItem* item) {  // at (parent, index), then index + 1
        std::vector<std::pair<QTreeWidgetItem*, bool>> expanded;  // lost when taken out
        std::function<void(QTreeWidgetItem*)> note = [&](QTreeWidgetItem* it) {
            expanded.emplace_back(it, it->isExpanded());
            for (int i = 0; i < it->childCount(); ++i) note(it->child(i));
        };
        note(item);
        if (QTreeWidgetItem* old = item->parent()) {
            if (old == parent && old->indexOfChild(item) < index) --index;
            old->takeChild(old->indexOfChild(item));
        } else if (const int i = myTree->indexOfTopLevelItem(item); i >= 0) {
            if (!parent && i < index) --index;
            myTree->takeTopLevelItem(i);
        }
        if (parent) parent->insertChild(index++, item);
        else myTree->insertTopLevelItem(index++, item);
        for (const auto& [it, open] : expanded) it->setExpanded(open);
    };
    std::vector<QTreeWidgetItem*> pasted;
    const std::set<int> before = partIds();
    {
        QSignalBlocker block(myTree);
        if (!myClipboard.empty()) {
            std::function<QTreeWidgetItem*(const ClipNode&, QTreeWidgetItem*)> make =
                [&](const ClipNode& node, QTreeWidgetItem* into) -> QTreeWidgetItem* {
                if (node.label) return addLabel(node.name, node.style, into);
                if (node.part) {
                    auto part = std::make_unique<Part>(*node.part);
                    part->parents = liveParents({node.part->uid});  // a copy: made from the original
                    // Its recipe: Duplicate of the original (the original changed: stale; Update: like it again).
                    part->remake = QJsonObject();
                    if (partByUid(node.part->uid))
                        part->remake = QJsonObject{{"op", "Duplicate"}, {"tab", -1}, {"tabLabel", QString()},
                                                   {"inputs", QJsonObject{{"shapes", QJsonArray{QJsonObject{{"uid", node.part->uid}}}}}},
                                                   {"values", QJsonArray()}};
                    part->stale = false;
                    part->remakeError.clear();
                    part->uid = 0;
                    const auto subColors = part->subColors;
                    const auto subDisplay = part->subDisplay;
                    const auto hiddenFaces = part->hiddenFaces;
                    const auto hiddenSolids = part->hiddenSolids;
                    part->setShape(build::copy(part->geometry));  // independent sub-shapes
                    part->subColors = subColors;  // same numbering in the copy
                    part->subDisplay = subDisplay;
                    part->hiddenFaces = hiddenFaces;
                    part->hiddenSolids = hiddenSolids;
                    return insertPart(std::move(part), into);
                }
                QTreeWidgetItem* folder = addCollection(node.name, node.visible, node.selectable, into);
                setCollectionViews(folder, node.views);
                for (const ClipNode& child : node.children) make(child, folder);
                return folder;
            };
            for (const ClipNode& node : myClipboard) {
                QTreeWidgetItem* item = make(node, parent);
                place(item);
                pasted.push_back(item);
            }
            flattenFolderFlags();
        } else {
            std::vector<QTreeWidgetItem*> moving;
            for (const auto& path : myCutFolders)
                if (QTreeWidgetItem* it = itemAtPath(path); isCollection(it) || isLabel(it)) moving.push_back(it);
            for (QTreeWidgetItem* it : partItems())
                if (std::find(myCutParts.begin(), myCutParts.end(), partOf(it)->id) != myCutParts.end())
                    moving.push_back(it);
            for (QTreeWidgetItem* it : moving) {
                bool inside = false;  // a folder never goes into itself
                for (QTreeWidgetItem* p = parent; p; p = p->parent())
                    if (p == it) inside = true;
                if (inside) continue;
                place(it);
                pasted.push_back(it);
            }
            myCutParts.clear();  // moved once
            myCutFolders.clear();
            updateCutMarks();
        }
        myTree->clearSelection();
        for (QTreeWidgetItem* it : pasted) it->setSelected(true);
        if (!pasted.empty()) myTree->setCurrentItem(pasted.back(), kColName, QItemSelectionModel::NoUpdate);
    }
    if (pasted.empty()) return;
    QJsonArray sources;  // the copied objects
    std::function<void(const ClipNode&)> walk = [&](const ClipNode& node) {
        if (node.part) sources.append(journalRef(node.part.get()));
        for (const ClipNode& child : node.children) walk(child);
    };
    for (const ClipNode& node : myClipboard) walk(node);
    QJsonObject paste{{"kind", "paste"}, {"title", "Paste"}};
    if (!sources.isEmpty())
        paste["inputs"] = QJsonArray{QJsonObject{{"label", "Copy of"}, {"items", sources}}};
    journalAction(paste, before);
    updateVisibility();
    onTreeSelectionChanged();
    setModified(true);
}

/// Each selected compound becomes a collection holding its elements (one
/// object each, same color and display mode); the compound itself is removed.
/// Sources taken away (on OK): whole objects deleted, sub-shapes removed from
/// their objects (an object left empty deleted); `keep`: an object left alone.
void MainWindow::removeSources(const std::vector<TopoDS_Shape>& sources, Part* keep) {
    std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byOwner;
    for (const TopoDS_Shape& a : sources) {
        if (Part* whole = wholePartOf(a)) {
            if (whole != keep && !whole->ghost) myInPlaceDeleted.push_back(whole);  // (a ghost: already gone)
            continue;
        }
        int index = 0;
        Part* owner = subShapeOwner(a, index);
        if (!owner || owner == keep || owner->ghost) continue;
        auto it = std::find_if(byOwner.begin(), byOwner.end(), [&](const auto& e) { return e.first == owner; });
        if (it == byOwner.end()) byOwner.push_back({owner, {a}});
        else it->second.push_back(a);
    }
    for (const auto& [owner, subs] : byOwner) {
        QString ignored;
        const TopoDS_Shape rest = build::removeSubShapes(owner->shape, subs, &ignored);
        if (rest.IsNull()) myInPlaceDeleted.push_back(owner);
        else myInPlace.emplace_back(owner, build::simplest(rest));
    }
}

/// OK on an operation changing locked objects: refused, the operation cancelled
/// (false: the caller stops).
bool MainWindow::refuseLocked() {
    if (!myOpPanel || (myOpPanel->hasOption("copy") && myOpPanel->option("copy"))) return true;
    const QStringList locked = lockedTouched();
    std::vector<Part*> changed;
    for (const auto& [part, shape] : myInPlace) changed.push_back(part);
    for (Part* part : myInPlaceDeleted) changed.push_back(part);
    for (const auto& [part, saved] : myColorOriginals) changed.push_back(part);
    std::vector<Part*> moved;
    for (const auto& [part, start] : myTransformed) moved.push_back(part);
    // (an Edit changes the edited object only, a ghost too: what its panel would change in place is not done)
    QString sealed = myRemakeEdited ? QString() : sealedRefusal(changed);
    if (sealed.isEmpty() && !myRemakeEdited) sealed = sealedRefusal(moved, true);
    if (locked.isEmpty() && sealed.isEmpty()) return true;
    finishOperation(false);
    showError(!locked.isEmpty() ? "Locked, nothing done: " + locked.join(", ") : sealed);
    return false;
}

QString MainWindow::sealedRefusal(const std::vector<Part*>& parts, bool moving) const {
    QStringList owners, ghosts;
    for (const Part* p : parts) {
        if (!p) continue;
        if (p->ghost && !ghosts.contains(p->name)) ghosts << p->name;
        const Part* owner = p->kind == PrimKind::PartFile ? p : partFileOf(p);
        if (!moving && owner && !owners.contains(owner->name)) owners << owner->name;
    }
    if (!ghosts.isEmpty()) return "A ghost is never changed in place (what is made from it would change unseen): Edit it, Restore it, or make a copy: " + ghosts.join(", ") + ".";
    if (!owners.isEmpty()) return "A Part is changed in its own study (Edit), never here: " + owners.join(", ") + ".";
    return {};
}

/// The locked objects an operation would change (in place, moved, deleted, recolored).
QStringList MainWindow::lockedTouched() const {
    std::vector<Part*> parts;
    for (const auto& [part, shape] : myInPlace) parts.push_back(part);
    for (Part* part : myInPlaceDeleted) parts.push_back(part);
    for (const auto& [part, start] : myTransformed) parts.push_back(part);
    for (const auto& [part, saved] : myColorOriginals) parts.push_back(part);
    return lockedAmong(parts);
}

/// Locked: itself, or a folder above it.
bool MainWindow::isLocked(const Part* part) const {
    if (!part) return false;
    if (part->locked) return true;
    QTreeWidgetItem* it = itemFor(part);
    for (QTreeWidgetItem* up = it ? it->parent() : nullptr; up; up = up->parent()) {
        if (up->data(kColName, kRoleCollLocked).toBool()) return true;
        if (const Part* owner = partOf(up); owner && owner->kind == PrimKind::PartFile && owner->locked) return true;
    }
    return false;
}

/// The names of the locked ones.
QStringList MainWindow::lockedAmong(const std::vector<Part*>& parts) const {
    QStringList names;
    for (const Part* p : parts)
        if (isLocked(p) && !names.contains(p->name)) names << p->name;
    return names;
}

/// Removes everything from the scene (before loading or creating a study).
void MainWindow::clearScene() {
    DLOG_SLOW("MainWindow::clearScene");
    finishOperation();
    myParameters.clear();
    refreshParametersTable();
    mySubShapeMaps.clear();
    const auto& ctx = myViewer->context();
    for (const auto& p : myParts) {
        for (const Handle(AIS_Shape)& o : p->presentations())
            if (!o.IsNull()) ctx->Remove(o, Standard_False);
        if (!p->dimension.IsNull()) ctx->Remove(p->dimension, Standard_False);
        for (const auto& m : p->marks)
            if (!m.IsNull()) ctx->Remove(m, Standard_False);
        removeShadows(p->id);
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
    myNextUid = 1;
    myJournal = QJsonArray();
    myJournalFolded.clear();
    myRemovedParents.clear();
    scheduleJournal();
    ctx->UpdateCurrentViewer();
    refreshProperties();
}

/// Rebuilds the geometry of a part after its parameters changed.
void MainWindow::rebuild(Part* part) {
    DLOG_SLOW("MainWindow::rebuild");
    TopoDS_Shape shape = part->buildShape();
    if (shape.IsNull()) return;  // invalid parameters: keep the previous shape
    refreshGeometry(part, [&] { part->setShape(shape); });
    setModified(true);
}

/// Applies a change of geometry or placement (`change`) and updates the 3D view.
void MainWindow::refreshGeometry(Part* part, const std::function<void()>& change, bool updateView) {
    DLOG_SLOW("MainWindow::refreshGeometry");
    const auto& ctx = myViewer->context();

    // The selection entries of the old geometry become invalid when it is
    // recomputed (their highlight would stay stuck): deselect them first, and
    // reselect the object afterwards. Its sub-shapes are reselected if they
    // still exist (appearance changes: same geometry).
    std::vector<Handle(SelectMgr_EntityOwner)> others;
    std::vector<TopoDS_Shape> subs;
    bool wasSelected = false;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        if (owner->Selectable().get() != part->ais.get())
            others.push_back(owner);
        else if (!owner->ComesFromDecomposition())
            wasSelected = true;
        else if (const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner); !brep.IsNull() && brep->HasShape())
            subs.push_back(brep->Shape());
    }
    ctx->ClearSelected(Standard_False);

    change();
    if (part->kind == PrimKind::Analysis) {  // its drawings made again (updateVisibility shows them)
        for (const auto& m : part->marks)
            if (!m.IsNull()) ctx->Remove(m, Standard_False);
        part->marks.clear();
    }
    updatePresentation(*part);
    ctx->Redisplay(part->ais, Standard_False);
    ctx->Redisplay(part->edges, Standard_False);
    ctx->Redisplay(part->vertices, Standard_False);
    ctx->Redisplay(part->junctions, Standard_False);
    ctx->Redisplay(part->wireEnds, Standard_False);
    ctx->Redisplay(part->subEdges, Standard_False);
    ctx->Redisplay(part->subShaded, Standard_False);
    if (!part->dimension.IsNull() && ctx->IsDisplayed(part->dimension))
        ctx->Redisplay(part->dimension, Standard_False);
    ctx->RecomputeSelectionOnly(part->ais);
    syncShadows(part);  // its drawings in the views

    for (const auto& owner : others) ctx->AddOrRemoveSelected(owner, Standard_False);
    if (wasSelected) ctx->AddOrRemoveSelected(part->ais, Standard_False);
    for (const TopoDS_Shape& sub : subs) {
        const int mode = AIS_Shape::SelectionMode(sub.ShapeType());
        if (!part->ais->HasSelection(mode)) continue;
        for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
            const auto owner = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
            if (owner.IsNull() || !owner->Shape().IsSame(sub)) continue;
            if (!owner->IsSelected()) ctx->AddOrRemoveSelected(owner, Standard_False);
            break;
        }
    }
    if (Part* owner = partFileOf(part)) syncPartFileShape(owner);  // (a Part's shape: its pieces')
    if (updateView) ctx->UpdateCurrentViewer();
}

/// Origin and base vectors, created in every new study (as Salome GEOM does),
/// in their own "Origin" collection.
void MainWindow::createBaseObjects() {
    DLOG_SLOW("MainWindow::createBaseObjects");
    // Visible but not selectable: a reference that clicks should not pick by accident.
    QTreeWidgetItem* coll = addCollection("Origin", true, true);
    --myCollectionCounter;  // not counted when naming new collections
    auto make = [&](PrimKind kind, const QString& name, std::array<double, 3> params,
                    const char* hexColor) {
        auto part = std::make_unique<Part>();
        part->kind = kind;
        part->name = name;
        part->params = params;
        Quantity_Color::ColorFromHex(hexColor, part->color);
        part->selectable = false;
        part->locked = true;  // a reference: not changed by accident (issue 158)
        part->setShape(part->buildShape());
        insertPart(std::move(part), coll);
    };
    make(PrimKind::Point, "O", {0, 0, 0}, "#77767b");
    const double b = prim::baseSize();
    make(PrimKind::Vector, "OX", {b, 0, 0}, "#ff0000");
    make(PrimKind::Vector, "OY", {0, b, 0}, "#00ff00");
    make(PrimKind::Vector, "OZ", {0, 0, b}, "#0000ff");
    // The three base planes, 1 x 1 centered on O, hidden (shown with H), in wireframe.
    const std::tuple<const char*, gp_Dir> planes[] = {
        {"OXY", gp::DZ()}, {"OYZ", gp::DX()}, {"OZX", gp::DY()}};
    for (const auto& [name, normal] : planes) {
        auto part = std::make_unique<Part>();
        part->kind = PrimKind::Face;
        part->name = name;
        part->color = defaultColor(PrimKind::Face);
        part->display = kShowEdges;
        part->visible = false;
        part->selectable = false;
        part->locked = true;
        part->inputs = QStringList{"base plane"};
        part->setShape(BRepBuilderAPI_MakeFace(gp_Pln(gp::Origin(), normal), -b / 2, b / 2, -b / 2, b / 2).Shape());
        insertPart(std::move(part), coll);
    }
    updateVisibility();
}

/// The origin's own objects (O, OX, OY, OZ, OXY, OYZ, OZX in the top-level Origin folder): locked for good.
bool MainWindow::isOriginPart(const Part* part) const {
    static const QStringList names{"O", "OX", "OY", "OZ", "OXY", "OYZ", "OZX"};
    if (!part || !names.contains(part->name)) return false;
    QTreeWidgetItem* it = itemFor(part);
    return it && it->parent() && !it->parent()->parent() && it->parent()->text(kColName) == "Origin";
}

/// Lock / Unlock (issue 148): the selected objects, a folder's content too.
void MainWindow::setSelectionLocked(bool locked) {
    DLOG_SLOW("MainWindow::setSelectionLocked");
    bool origin = false;
    for (Part* p : selectedObjects()) {
        if (!locked && isOriginPart(p)) {
            origin = true;
            continue;
        }
        p->locked = locked;
    }
    if (origin) showError("The origin's objects (O, its axes and planes) stay locked.");
    updateVisibility();
    setModified(true);
}

Part* MainWindow::wholePartOf(const TopoDS_Shape& shape) const {
    DLOG_SLOW("MainWindow::wholePartOf");
    // (as subShapeOwner: the living objects first, then a remake's ghosts, then the other ghosts)
    for (const auto& up : myParts)
        if (!up->ghost && up->shape.IsSame(shape)) return up.get();
    for (const Part* g : myRemakeOwners)
        if (g->shape.IsSame(shape)) return const_cast<Part*>(g);
    for (const auto& up : myParts)
        if (up->ghost && up->shape.IsSame(shape)) return up.get();
    return nullptr;
}

/// End of a Modify operation: the objects take their new shape (placed as it is:
/// placement reset; a primitive becomes a plain shape of the result's kind).
void MainWindow::applyInPlace() {
    DLOG_SLOW("MainWindow::applyInPlace");
    clearOpResult();
    const QJsonArray lines = myOpResultLines;  // (its output values: kept with the object, Info shows them)
    for (const auto& [part, shape] : myInPlace) {
        Part* p = part;
        const TopoDS_Shape result = ownGeometry(shape, p);  // (not shared with its tools)
        refreshGeometry(p, [p, result, lines] {
            p->placement = gp_Trsf();
            p->kind = kindFor(result);
            p->sourceFile.clear();
            p->setShape(result);
            if (!lines.isEmpty() && p->kind != PrimKind::Analysis) p->analysis = QJsonObject{{"lines", lines}};
        });
    }
    removeParts(myInPlaceDeleted);  // (by uid: one may go with another, issue 216)
    myInPlaceDeleted.clear();
    updateVisibility();
    setModified(true);
}

TopoDS_Shape MainWindow::ownGeometry(const TopoDS_Shape& shape, const Part* except) {
    if (shape.IsNull()) return shape;
    TopTools_IndexedMapOfShape vertices;
    TopExp::MapShapes(shape, TopAbs_VERTEX, vertices);
    if (vertices.IsEmpty()) return shape;
    auto shares = [&](const Part* p) {
        if (p == except || p->shape.IsNull()) return false;
        const TopTools_IndexedMapOfShape& own = subShapeMap(p, TopAbs_VERTEX);
        const TopTools_IndexedMapOfShape& small = own.Extent() < vertices.Extent() ? own : vertices;
        const TopTools_IndexedMapOfShape& big = own.Extent() < vertices.Extent() ? vertices : own;
        for (int i = 1; i <= small.Extent(); ++i)
            if (big.Contains(small(i))) return true;
        return false;
    };
    bool shared = false;
    for (const auto& up : myParts)
        if (shares(up.get())) {
            shared = true;
            break;
        }
    if (!shared) return shape;
    try {
        BRepBuilderAPI_Copy copy(shape);
        if (copy.IsDone()) return copy.Shape();
    } catch (const Standard_Failure&) {
    }
    return shape;
}

PrimKind MainWindow::kindFor(const TopoDS_Shape& shape) { return prim::kindOfShape(shape.ShapeType()); }

std::set<qint64> MainWindow::descendantsOf(qint64 uid) const {
    auto madeFrom = [](const Part& child, qint64 from) {
        if (std::find(child.parents.begin(), child.parents.end(), from) != child.parents.end()) return true;
        const QJsonObject inputs = child.remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (v.toObject()["uid"].toInteger() == from) return true;
        return false;
    };
    std::set<qint64> found;
    std::vector<qint64> todo{uid};
    while (!todo.empty()) {
        const qint64 u = todo.back();
        todo.pop_back();
        for (const auto& up : myParts)
            if (up->uid != uid && !found.count(up->uid) && madeFrom(*up, u)) {
                found.insert(up->uid);
                todo.push_back(up->uid);
            }
    }
    return found;
}

void MainWindow::markDescendantsStale(const std::set<qint64>& changedUids) {
    DLOG_SLOW("MainWindow::markDescendantsStale");
    pauseViews();  // (each child redrawn in red one by one: drawn once at the end)
    const auto resume = qScopeGuard([this] { resumeViews(); });
    std::set<qint64> reached = changedUids;
    std::vector<qint64> todo(changedUids.begin(), changedUids.end());
    bool any = false;
    // Made from it: a parent, or an input of its recipe (an object changed in place is made from its ghost).
    auto madeFrom = [](const Part* child, qint64 uid) {
        if (std::find(child->parents.begin(), child->parents.end(), uid) != child->parents.end()) return true;
        const QJsonObject inputs = child->remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (v.toObject()["uid"].toInteger() == uid) return true;
        return false;
    };
    while (!todo.empty()) {
        const qint64 uid = todo.back();
        todo.pop_back();
        for (const auto& up : myParts) {
            Part* child = up.get();
            if (!child->hasRemake() || reached.count(child->uid)) continue;
            if (!madeFrom(child, uid)) continue;
            reached.insert(child->uid);
            todo.push_back(child->uid);
            if (!child->stale) {
                child->stale = true;
                refreshGeometry(child, [] {});  // in red (applyAppearance)
                any = true;
            }
        }
    }
    if (any) {
        updateRemakeStyles();
        updateVisibility();  // the tree icons in red
    }
}

void MainWindow::showError(const QString& text) {
    dlog::write("error", text);
    if (myHeadless) {  // (--library-build: no window)
        std::fprintf(stderr, "library: %s\n", qPrintable(text));
        return;
    }
    if (unseenOperation()) {
        statusBar()->showMessage(text, 8000);
        return;
    }
    if (!myErrorBox) {
        myErrorBox = new QMessageBox(QMessageBox::Warning, "Cadeos", text, QMessageBox::Ok, this);
        myErrorBox->setWindowModality(Qt::NonModal);
    }
    myErrorBox->setText(text);
    QTimer::singleShot(0, myErrorBox, [box = myErrorBox] {
        box->show();
        box->raise();
        box->activateWindow();
    });
}
