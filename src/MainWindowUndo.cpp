// Undo / redo of the scene, based on snapshots.
//
// A snapshot copies the tree (collections, order, active collection) and every
// object's data. Geometries are shared between copies (OpenCascade shapes are
// reference counted), so snapshots are cheap even for large models. Restoring
// only rebuilds the presentation of the objects that actually changed.
//
// Steps: every change marks the study modified (setModified), which schedules a
// commit at the end of the current event; several changes made by one user
// action therefore form one step. An operation session (transformation panel,
// T grab) is one step from its start to its end. Consecutive changes of the
// same field (myMergeKey) also make one step.

#include "Log.h"
#include "MainWindow.h"

#include <QScopedValueRollback>
#include <functional>
#include "OpPanel.h"
#include "Viewer.h"

#include <QAction>
#include <QStatusBar>
#include <QTimer>
#include <QTreeWidget>
#include <set>

namespace {

constexpr int kRoleCollVisible = Qt::UserRole + 2;  // (see MainWindow.cpp)
constexpr int kRoleCollLocked = Qt::UserRole + 9;  // (see MainWindow.cpp)
constexpr int kRoleHighlighted = Qt::UserRole + 11;  // (see MainWindow.cpp)
constexpr int kRoleLabel = Qt::UserRole + 10;      // (see MainWindow.cpp)
constexpr int kColName = 0;           // name column of the scene tree (see MainWindow.cpp)
constexpr size_t kMaxUndoSteps = 200;

bool samePlacement(const gp_Trsf& a, const gp_Trsf& b) {
    for (int row = 1; row <= 3; ++row)
        for (int col = 1; col <= 4; ++col)
            if (std::abs(a.Value(row, col) - b.Value(row, col)) > 1e-12) return false;
    return true;
}

/// Same saved data (presentation handles are ignored).
bool samePart(const Part& a, const Part& b) {
    return a.id == b.id && a.uid == b.uid && a.parents == b.parents && a.name == b.name && a.kind == b.kind && a.base == b.base &&
           (a.deadMesh.constData() == b.deadMesh.constData() || a.deadMesh == b.deadMesh) &&
           a.params == b.params && a.geomKey == b.geomKey &&
           samePlacement(a.placement, b.placement) && a.color.IsEqual(b.color) &&
           a.visible == b.visible && a.selectable == b.selectable && a.locked == b.locked && a.ghost == b.ghost && a.highlight == b.highlight &&
           a.hiddenFaces == b.hiddenFaces && a.hiddenSolids == b.hiddenSolids &&
           a.subColors == b.subColors && a.subDisplay == b.subDisplay &&
           a.subTransparency == b.subTransparency && a.subDeflection == b.subDeflection &&
           a.viewLooks == b.viewLooks &&
           a.transparency == b.transparency && a.deflection == b.deflection && a.hasTextPosition == b.hasTextPosition &&
           (!a.hasTextPosition || a.textPosition.IsEqual(b.textPosition, 1e-12)) && a.display == b.display && a.inputs == b.inputs &&
           a.sourceFile == b.sourceFile && a.meshSettings == b.meshSettings && a.meshLocal == b.meshLocal && a.material == b.material &&
           a.remake == b.remake && a.stale == b.stale && a.remakeError == b.remakeError && a.link == b.link &&
           a.mate == b.mate;
}

/// Copy of an object's data without its presentations (they are not needed in
/// a snapshot and would keep deleted objects' presentations in memory).
Part dataOf(const Part& p) {
    Part copy = p;
    copy.nullifyPresentations();
    return copy;
}

}  // namespace

MainWindow::SceneState MainWindow::captureScene() const {
    DLOG_SLOW("MainWindow::captureScene");
    std::function<SceneState::Entry(QTreeWidgetItem*)> entryOf = [&](QTreeWidgetItem* it) {
        SceneState::Entry entry;
        entry.active = it == myActiveCollection;  // the target (any item)
        if (isLabel(it)) {
            entry.uid = itemUid(it);
            entry.isLabel = true;
            entry.name = it->text(kColName);
            entry.labelStyle = it->data(kColName, kRoleLabel).toString();
            return entry;
        }
        if (const Part* p = partOf(it)) {
            entry.parts.push_back(dataOf(*p));
            for (int j = 0; j < it->childCount(); ++j)
                entry.children.push_back(entryOf(it->child(j)));  // groups
            return entry;
        }
        entry.isCollection = true;
        entry.uid = itemUid(it);
        entry.name = it->text(kColName);
        entry.active = it == myActiveCollection;
        entry.visible = it->data(kColName, kRoleCollVisible).toBool();
        entry.views = collectionViews(it);
        entry.selectable = isCollectionSelectable(it);
        entry.locked = it->data(kColName, kRoleCollLocked).toBool();
        entry.highlight = it->data(kColName, kRoleHighlighted).toString();
        entry.expanded = it->isExpanded();
        for (int j = 0; j < it->childCount(); ++j) entry.children.push_back(entryOf(it->child(j)));
        return entry;
    };
    SceneState state;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i)
        state.entries.push_back(entryOf(myTree->topLevelItem(i)));
    for (int i = 0; i < kChannels; ++i) state.channels[i] = myChannels[i];
    state.channels[myActiveChannel] = captureSelection();
    state.activeChannel = myActiveChannel;
    state.journal = myJournal;
    state.parameters = parametersJson();
    return state;
}

void MainWindow::restoreScene(const SceneState& state) {
    DLOG_SLOW("MainWindow::restoreScene");
    const QScopedValueRollback keep(myKeepLooks, true);  // restored objects keep their looks
    myLoading = true;  // no modification tracking while restoring
    const auto& ctx = myViewer->context();
    ctx->ClearSelected(Standard_False);

    std::map<int, Part*> current;
    for (const auto& up : myParts) current[up->id] = up.get();
    // Folders keep their present fold (by path of names): undo never unfolds them;
    // a folder that came back gets the fold it had then.
    std::map<QStringList, bool> folds;
    std::function<void(QTreeWidgetItem*, QStringList)> noteFolds = [&](QTreeWidgetItem* it, QStringList path) {
        if (!isCollection(it) || isLabel(it)) return;
        path << it->text(kColName);
        folds.emplace(path, it->isExpanded());
        for (int j = 0; j < it->childCount(); ++j) noteFolds(it->child(j), path);
    };
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) noteFolds(myTree->topLevelItem(i), {});
    {
        QSignalBlocker block(myTree);
        myTree->clear();
    }
    myActiveCollection = nullptr;
    const int collectionCounter = myCollectionCounter;

    auto markTarget = [this](QTreeWidgetItem* item) {  // the target (bold), any item
        myActiveCollection = item;
        QFont f = item->font(kColName);
        f.setBold(true);
        item->setFont(kColName, f);
    };
    std::set<int> kept;
    std::function<void(const SceneState::Entry&, QTreeWidgetItem*)> restore =
        [&](const SceneState::Entry& entry, QTreeWidgetItem* parent) {
        QTreeWidgetItem* coll = parent;
        if (entry.isLabel) {
            QTreeWidgetItem* label = addLabel(entry.name, entry.labelStyle, parent);
            setItemUid(label, entry.uid);
            if (entry.active) markTarget(label);
            return;
        }
        if (entry.isCollection) {
            coll = addCollection(entry.name, entry.visible, entry.selectable, parent);
            setItemUid(coll, entry.uid);
            coll->setData(kColName, kRoleCollLocked, entry.locked);
            coll->setData(kColName, kRoleHighlighted, entry.highlight.isEmpty() ? QVariant() : QVariant(entry.highlight));
            setCollectionViews(coll, entry.views);
            if (entry.active) {
                myActiveCollection = coll;
                QFont f = coll->font(kColName);
                f.setBold(true);
                coll->setFont(kColName, f);
            }
            for (const auto& child : entry.children) restore(child, coll);
            QStringList path;
            for (QTreeWidgetItem* up = coll; up; up = up->parent()) path.prepend(up->text(kColName));
            const auto fold = folds.find(path);
            coll->setExpanded(fold != folds.end() ? fold->second : entry.expanded);
            return;
        }
        for (const Part& saved : entry.parts) {
            kept.insert(saved.id);
            const auto it = current.find(saved.id);
            if (it == current.end()) {  // deleted since: recreate it
                auto part = std::make_unique<Part>(saved);
                part->updatePlacedShape();
                QTreeWidgetItem* item = insertPart(std::move(part), coll);
                if (entry.active) markTarget(item);
                for (const auto& child : entry.children) restore(child, item);  // groups
                continue;
            }
            Part* p = it->second;
            const bool geometryChanged = p->geomKey != saved.geomKey ||
                                         !samePlacement(p->placement, saved.placement) ||
                                         p->hiddenFaces != saved.hiddenFaces || p->hiddenSolids != saved.hiddenSolids ||  // display shape
                                         p->subColors != saved.subColors || p->subDisplay != saved.subDisplay ||
                                         p->subTransparency != saved.subTransparency || p->subDeflection != saved.subDeflection ||
                                         p->viewLooks != saved.viewLooks || p->display != saved.display ||
                                         p->transparency != saved.transparency || p->deflection != saved.deflection ||
                                         p->hasTextPosition != saved.hasTextPosition ||
                                         !p->textPosition.IsEqual(saved.textPosition, 1e-12);
            const bool colorChanged = !p->color.IsEqual(saved.color) || p->material != saved.material || p->stale != saved.stale ||
                                      p->remakeError != saved.remakeError;  // (out of date: drawn in red)
            auto apply = [p, &saved] {
                const Part::Presentations own = p->savePresentations();
                const Handle(AIS_InteractiveObject) dimension = p->dimension;
                const auto marks = p->marks;  // (an analysis' drawings: its own, kept)
                *p = saved;
                p->restorePresentations(own);
                p->dimension = dimension;
                p->marks = marks;
                p->updatePlacedShape();
            };
            if (geometryChanged) {
                refreshGeometry(p, apply);
            } else {
                apply();
                if (colorChanged) recolor(p);
            }
            QTreeWidgetItem* item = createPartItem(p, coll);
            if (entry.active) markTarget(item);
            for (const auto& child : entry.children) restore(child, item);  // groups
        }
    };
    for (const auto& entry : state.entries) restore(entry, nullptr);
    myCollectionCounter = collectionCounter;

    // Objects created since the snapshot.
    for (auto it = myParts.begin(); it != myParts.end();) {
        if (kept.count((*it)->id)) {
            ++it;
            continue;
        }
        for (const Handle(AIS_Shape)& o : (*it)->presentations())
            if (!o.IsNull()) ctx->Remove(o, Standard_False);
        if (!(*it)->dimension.IsNull()) ctx->Remove((*it)->dimension, Standard_False);
        for (const auto& m : (*it)->marks)
            if (!m.IsNull()) ctx->Remove(m, Standard_False);
        removeShadows((*it)->id);
        it = myParts.erase(it);
    }

    updateVisibility();
    // The selection of that time (every channel).
    for (int i = 0; i < kChannels; ++i) myChannels[i] = state.channels[i];
    myActiveChannel = state.activeChannel;
    if (myChannelActs[myActiveChannel]) myChannelActs[myActiveChannel]->setChecked(true);
    applyTheme();
    restoreSelection(myChannels[myActiveChannel]);
    myChannels[myActiveChannel] = Channel();
    myLoading = false;
    myJournal = state.journal;  // the journal follows undo / redo
    refreshGhostTree();
    if (state.parameters != parametersJson()) readParameters(state.parameters);
    scheduleJournal();
    updateCutMarks();  // items may have been recreated
    refreshProperties();
    ctx->UpdateCurrentViewer();
}

void MainWindow::noteChange() {
    DLOG_SLOW("MainWindow::noteChange");
    if (myLoading || myUndoGroup > 0 || myCommitPending) return;
    myCommitPending = true;
    QTimer::singleShot(0, this, [this] {
        myCommitPending = false;
        commitUndoStep();
    });
}

bool MainWindow::sameSceneContent(const SceneState& a, const SceneState& b) {
    DLOG_SLOW("MainWindow::sameSceneContent");
    std::function<bool(const std::vector<SceneState::Entry>&, const std::vector<SceneState::Entry>&)>
        sameEntries = [&](const auto& x, const auto& y) {
            if (x.size() != y.size()) return false;
            for (size_t i = 0; i < x.size(); ++i) {
                const auto& ea = x[i];
                const auto& eb = y[i];
                if (ea.isCollection != eb.isCollection || ea.isLabel != eb.isLabel || ea.labelStyle != eb.labelStyle ||
                    ea.name != eb.name ||
                    ea.active != eb.active || ea.visible != eb.visible || ea.views != eb.views ||
                    ea.selectable != eb.selectable || ea.locked != eb.locked || ea.highlight != eb.highlight || ea.parts.size() != eb.parts.size())
                    return false;
                for (size_t j = 0; j < ea.parts.size(); ++j)
                    if (!samePart(ea.parts[j], eb.parts[j])) return false;
                if (!sameEntries(ea.children, eb.children)) return false;
            }
            return true;
        };
    if (a.journal.size() != b.journal.size() || a.parameters != b.parameters) return false;
    return sameEntries(a.entries, b.entries);
}

void MainWindow::commitUndoStep() {
    DLOG_SLOW("MainWindow::commitUndoStep");
    SceneState now = captureScene();
    const auto sameScene = [&](const SceneState& a, const SceneState& b) {
        if (!sameSceneContent(a, b) || a.activeChannel != b.activeChannel) return false;
        for (int i = 0; i < kChannels; ++i)
            if (!sameChannel(a.channels[i], b.channels[i])) return false;
        return true;
    };
    if (sameScene(now, myUndoBase)) {
        myMergeKey.clear();
        return;
    }
    const bool merge = !myMergeKey.isEmpty() && myMergeKey == myLastMergeKey && !myUndoSteps.empty();
    now.label = merge ? myUndoBase.label
                      : !myNextUndoLabel.isEmpty() ? myNextUndoLabel : describeChange(myUndoBase, now);
    if (!merge) {
        myUndoSteps.push_back(std::move(myUndoBase));
        if (myUndoSteps.size() > kMaxUndoSteps) myUndoSteps.erase(myUndoSteps.begin());
        // (Ctrl+Z while sketching: in their order; a selection alone is not counted)
        if (mySketching && !sameSceneContent(myUndoSteps.back(), now)) {
            mySketchUndoOrder.push_back('T');
            mySketchRedo.clear();  // (a new change: nothing to redo)
            mySketchRedoOrder.clear();
        }
    }
    myUndoBase = std::move(now);
    myLastMergeKey = myMergeKey;
    myMergeKey.clear();
    myRedoSteps.clear();
    updateUndoActions();
}

/// Starts an operation session: everything until endUndoGroup() is one step.
void MainWindow::beginUndoGroup() {
    DLOG_SLOW("MainWindow::beginUndoGroup");
    if (myUndoGroup++ == 0) {
        commitUndoStep();  // what was done before is a separate step
        myLastMergeKey.clear();
    }
}

void MainWindow::endUndoGroup() {
    DLOG_SLOW("MainWindow::endUndoGroup");
    if (myUndoGroup == 0 || --myUndoGroup > 0) return;
    myMergeKey.clear();
    myLastMergeKey.clear();
    commitUndoStep();
    myLastMergeKey.clear();
}

/// Forgets the history (new or opened study).
void MainWindow::resetUndo() {
    DLOG_SLOW("MainWindow::resetUndo");
    myUndoSteps.clear();
    myRedoSteps.clear();
    myUndoBase = captureScene();
    myMergeKey.clear();
    myLastMergeKey.clear();
    updateUndoActions();
}

void MainWindow::undo() {
    DLOG_SLOW("MainWindow::undo");
    // Inside an operation (transformation panel, T): undo what it did so far,
    // but stay in it (same objects, same inputs). Once nothing is left to undo
    // in it, Ctrl+Z closes it and undoes the previous step.
    if (myPanel) {
        endGrab();
        if (operationInProgress()) {
            clearOpResult();  // the previewed result goes away
            // back to the start of the operation (the shapes it processes are kept)
            if (myOpPanel) myOpPanel->resetOperation();
            statusBar()->showMessage("Operation undone (still in progress).", 3000);
            return;
        }
        finishOperation();
    }
    if (myCommitPending) commitUndoStep();
    if (myUndoSteps.empty()) {
        statusBar()->showMessage("Nothing to undo.", 3000);
        return;
    }
    const bool contentChanges = !sameSceneContent(myUndoBase, myUndoSteps.back());
    myRedoSteps.push_back(std::move(myUndoBase));
    myUndoBase = std::move(myUndoSteps.back());
    myUndoSteps.pop_back();
    restoreScene(myUndoBase);
    myLastMergeKey.clear();
    if (contentChanges) setModified(true);  // a selection alone does not modify the study
    updateUndoActions();
    myLastUndoChangedContent = contentChanges;
}

void MainWindow::redo() {
    DLOG_SLOW("MainWindow::redo");
    finishOperation();
    if (myCommitPending) commitUndoStep();
    if (myRedoSteps.empty()) {
        statusBar()->showMessage("Nothing to redo.", 3000);
        return;
    }
    const bool contentChanges = !sameSceneContent(myUndoBase, myRedoSteps.back());
    myUndoSteps.push_back(std::move(myUndoBase));
    myUndoBase = std::move(myRedoSteps.back());
    myRedoSteps.pop_back();
    restoreScene(myUndoBase);
    myLastMergeKey.clear();
    if (contentChanges) setModified(true);
    updateUndoActions();
    myLastRedoChangedContent = contentChanges;
}

/// The actions stay enabled (a step may be pending); their text shows the counts.
void MainWindow::updateUndoActions() {
    DLOG_SLOW("MainWindow::updateUndoActions");
    // "Undo Translation (12)": what the step undoes, and how many steps there are.
    if (myUndoAct)
        myUndoAct->setText(myUndoSteps.empty() ? QString("&Undo")
                                               : QString("&Undo %1 (%2)").arg(myUndoBase.label).arg(myUndoSteps.size()));
    if (myRedoAct)
        myRedoAct->setText(myRedoSteps.empty() ? QString("&Redo")
                                               : QString("&Redo %1 (%2)").arg(myRedoSteps.back().label).arg(myRedoSteps.size()));
    if (myUndoButton) {
        myUndoButton->setEnabled(!myUndoSteps.empty() || myOpPanel);
        myUndoButton->setToolTip(myUndoSteps.empty() ? QString("Undo") : QString("Undo %1").arg(myUndoBase.label));
    }
    if (myRedoButton) {
        myRedoButton->setEnabled(!myRedoSteps.empty());
        myRedoButton->setToolTip(myRedoSteps.empty() ? QString("Redo") : QString("Redo %1").arg(myRedoSteps.back().label));
    }
}

/// A name for a change without one (not an operation): what differs between
/// the two states.
QString MainWindow::describeChange(const SceneState& before, const SceneState& after) {
    std::map<int, const Part*> a, b;
    int foldersA = 0, foldersB = 0;
    std::function<void(const std::vector<SceneState::Entry>&, std::map<int, const Part*>&, int&)> flatten =
        [&](const std::vector<SceneState::Entry>& entries, std::map<int, const Part*>& parts, int& folders) {
            for (const auto& e : entries) {
                if (e.isCollection) ++folders;
                for (const Part& p : e.parts) parts[p.id] = &p;
                flatten(e.children, parts, folders);
            }
        };
    flatten(before.entries, a, foldersA);
    flatten(after.entries, b, foldersB);
    QStringList added, removed, renamed, changed;
    for (const auto& [id, p] : b)
        if (!a.count(id)) added << p->name;
    for (const auto& [id, p] : a) {
        const auto it = b.find(id);
        if (it == b.end()) {
            removed << p->name;
            continue;
        }
        const Part* q = it->second;
        if (p->name != q->name) renamed << q->name;
        else if (p->geomKey != q->geomKey || !p->placement.TranslationPart().IsEqual(q->placement.TranslationPart(), 0) ||
                 !p->color.IsEqual(q->color) || p->visible != q->visible || p->selectable != q->selectable ||
                 p->display != q->display || p->transparency != q->transparency || p->viewLooks != q->viewLooks)
            changed << q->name;
    }
    auto named = [](const QString& verb, const QStringList& names) {
        return names.size() == 1 ? verb + " " + names.front() : QString("%1 %2 objects").arg(verb).arg(names.size());
    };
    if (!added.isEmpty()) return added.size() == 1 ? "New " + added.front() : QString("%1 new objects").arg(added.size());
    if (!removed.isEmpty()) return named("Delete", removed);
    if (!renamed.isEmpty()) return named("Rename", renamed);
    if (!changed.isEmpty()) return named("Change", changed);
    if (foldersA != foldersB || !sameSceneContent(before, after)) return "Tree";
    return "Selection";
}
