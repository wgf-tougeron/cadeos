// Parametric objects (Part::remake): made again from their parents on demand (Update).
#include "Log.h"
#include "MainWindow.h"

#include "OpPanel.h"
#include "Viewer.h"

#include <QScopedValueRollback>
#include <QStatusBar>
#include <TopoDS_Iterator.hxx>

#include <algorithm>
#include <functional>
#include <optional>

/// The panel of the object's remake, opened and filled with its parents as they are now (inputs by uid,
/// sub-shapes by type and index in their object), its tab and values. False with `error` (no panel).
bool MainWindow::openRemakePanel(const Part* part, QString& error) {
    const QJsonObject r = part->remake;
    const QString name = r["op"].toString();
    std::optional<Op> op;
    for (const auto& [o, title] : opTitles())
        if (title == name) op = o;
    if (!op) {
        error = "Unknown operation " + name + ".";
        return false;
    }
    PrimKind prim = myPrimKind;
    if (*op == Op::Primitive && !prim::kindFromId(r["prim"].toString(), prim)) {
        error = "Unknown primitive.";
        return false;
    }
    std::map<QString, std::vector<std::pair<TopoDS_Shape, QString>>> inputs;
    const QJsonObject given = r["inputs"].toObject();
    for (auto it = given.begin(); it != given.end(); ++it)
        for (const QJsonValue& v : it.value().toArray()) {
            const QJsonObject ref = v.toObject();
            const Part* owner = partByUid(ref["uid"].toInteger());
            if (!owner) {
                error = "An input object is gone.";
                return false;
            }
            const int index = ref["index"].toInt(0);
            if (index <= 0) {
                inputs[it.key()].push_back({owner->shape, owner->name});
                continue;
            }
            const auto type = TopAbs_ShapeEnum(ref["type"].toInt());
            const TopTools_IndexedMapOfShape& map = subShapeMap(owner, type);
            if (index > map.Extent()) {
                error = QString("%1 has no longer a sub-shape %2 of this type (numbering changed).").arg(owner->name).arg(index);
                return false;
            }
            inputs[it.key()].push_back({map(index), QString("%1:%2_%3").arg(owner->name, typeName(type)).arg(index)});
        }
    clearSelectionNow();  // the panel takes these inputs only
    const PrimKind keptPrim = myPrimKind;
    myPrimKind = prim;
    myAgentStart = true;
    startOp(*op);
    myAgentStart = false;
    myPrimKind = keptPrim;
    OpPanel* p = myOpPanel;
    if (!p) {
        error = "The operation could not start.";
        return false;
    }
    myMouseModeDone = true;  // no mouse mode: the values are the remake's
    myPointLive = false;
    const int tab = r["tab"].toInt(-1);
    if (tab >= 0) p->setCurrentTab(tab);
    for (const auto& [field, shapes] : inputs)
        if (!p->setFieldShapes(field, shapes, &error)) {
            finishOperation(false);
            return false;
        }
    p->applyValues(r["values"].toArray());
    return true;
}

/// The object's own piece of a result (several objects made by one operation: the remake's piece).
static TopoDS_Shape ownPiece(const QJsonObject& remake, const TopoDS_Shape& result) {
    const int piece = remake["piece"].toInt(-1);
    if (piece < 0) return result;
    int k = 0;
    for (TopoDS_Iterator it(result); it.More(); it.Next(), ++k)
        if (k == piece) return it.Value();
    return {};
}

/// The object's remake played again on its parents as they are now: the shape it would get. False with
/// `error` when it cannot be made.
bool MainWindow::remakeShape(const Part* part, TopoDS_Shape& result, QString& error) {
    const Channel before = captureSelection();
    auto done = [&](bool ok) {
        if (myPanel) finishOperation(false);
        restoreSelection(before);
        return ok;
    };
    const QScopedValueRollback quiet(myQuietRemake, true);  // nothing of the operation drawn
    if (!openRemakePanel(part, error)) return done(false);
    OpPanel* p = myOpPanel;
    myComputeOnOk = p->hasOption("preview") && !p->option("preview");
    updateOp();
    myComputeOnOk = false;
    if (p->statusIsError() || !myOpResult || myOpResult->shape.IsNull()) {
        error = p->statusText().isEmpty() ? "No result." : p->statusText();
        return done(false);
    }
    result = ownPiece(part->remake, myOpResult->shape);
    if (result.IsNull()) {
        error = "Fewer pieces than before.";
        return done(false);
    }
    return done(true);
}

void MainWindow::editParameters(Part* part) {
    DLOG_SLOW("MainWindow::editParameters");
    if (!part || !part->hasRemake()) return;
    QString error;
    if (!openRemakePanel(part, error)) {
        statusBar()->showMessage("Parameters: " + error, 6000);
        return;
    }
    myRemakeEdited = part->uid;  // OK: this object takes the result (no new object)
    updateOp();
    statusBar()->showMessage("Parameters of " + part->name + ": OK changes it (its parametric children become stale).");
}

/// OK on an object's parameters: its new shape and remake (its parents: the inputs now).
void MainWindow::applyRemakeEdit(const OpRecord& record) {
    Part* part = partByUid(myRemakeEdited);
    if (!part || !myOpResult || myOpResult->shape.IsNull()) return;
    const TopoDS_Shape shape = ownPiece(part->remake, myOpResult->shape);
    if (shape.IsNull()) return;
    clearOpResult();
    refreshGeometry(part, [part, shape] {
        part->placement = gp_Trsf();
        part->setShape(shape);
        part->stale = false;
        part->remakeError.clear();
    });
    const int piece = part->remake["piece"].toInt(-1);
    part->remake = record.remake;
    if (piece >= 0) part->remake["piece"] = piece;
    part->parents.clear();
    for (qint64 uid : liveParents(record.inputs))
        if (uid != part->uid) part->parents.push_back(uid);
    QJsonObject e = record.entry;
    e.remove("inPlace");
    e["title"] = "Parameters (" + e["title"].toString() + ")";
    e["changed"] = QJsonArray{journalRef(part)};
    addJournal(e);
    updateRemakeStyles();
}

void MainWindow::updateParametric(Part* target) {
    DLOG_SLOW("MainWindow::updateParametric");
    if (!target || !target->hasRemake()) return;
    remakeInOrder({target});
}

void MainWindow::updateAllParametric() {
    DLOG_SLOW("MainWindow::updateAllParametric");
    std::vector<Part*> stale;
    for (const auto& up : myParts)
        if (up->hasRemake() && up->stale) stale.push_back(up.get());
    if (stale.empty()) {
        statusBar()->showMessage("Update all: nothing out of date.", 3000);
        return;
    }
    remakeInOrder(stale);
}

/// These objects made again, each after its stale parametric ancestors (the oldest first).
void MainWindow::remakeInOrder(const std::vector<Part*>& targets) {
    std::vector<Part*> order;
    std::set<qint64> seen;
    std::function<void(Part*)> visit = [&](Part* p) {
        if (!seen.insert(p->uid).second) return;
        for (qint64 uid : p->parents)
            if (Part* parent = partByUid(uid); parent && parent->hasRemake() && parent->stale) visit(parent);
        order.push_back(p);
    };
    for (Part* t : targets) visit(t);
    finishOperation(false);
    beginUndoGroup();
    setUpdatesEnabled(false);  // the panels opened and closed meanwhile: not drawn
    QJsonArray changed;
    QString failure;
    for (Part* p : order) {
        TopoDS_Shape shape;
        QString error;
        if (!remakeShape(p, shape, error)) {
            p->remakeError = error;
            refreshGeometry(p, [] {});  // in red
            failure = p->name + ": " + error;
            break;  // the chain stops here
        }
        refreshGeometry(p, [p, shape] {  // (up to date before it is drawn: its own colors)
            p->placement = gp_Trsf();
            p->setShape(shape);
            p->stale = false;
            p->remakeError.clear();
        });
        changed.append(journalRef(p));
        // Its parametric children are out of date now (those later in the order are made again below).
        markDescendantsStale({p->uid});
    }
    if (!changed.isEmpty()) addJournal({{"kind", "edit"}, {"title", "Update"}, {"changed", changed}});
    setUpdatesEnabled(true);
    updateRemakeStyles();
    updateVisibility();
    myViewer->context()->UpdateCurrentViewer();
    setModified(true);
    endUndoGroup();
    statusBar()->showMessage(failure.isEmpty() ? QString("Updated: %1 object(s).").arg(changed.size())
                                               : "Update stopped: " + failure,
                             failure.isEmpty() ? 3000 : 8000);
}

QStringList MainWindow::parametricParentsAmong(const std::set<qint64>& doomed) const {
    QStringList found;
    for (const auto& up : myParts) {
        if (!doomed.count(up->uid)) continue;
        QStringList children;
        for (const auto& child : myParts)
            if (child->hasRemake() && !doomed.count(child->uid) &&
                std::find(child->parents.begin(), child->parents.end(), up->uid) != child->parents.end())
                children << child->name;
        if (!children.isEmpty()) found << up->name + " (for " + children.join(", ") + ")";
    }
    return found;
}

void MainWindow::dissociateSelection() {
    DLOG_SLOW("MainWindow::dissociateSelection");
    const auto selected = selectedObjects();
    std::set<qint64> uids;
    for (const Part* p : selected) uids.insert(p->uid);
    std::vector<Part*> targets;  // a parametric object and one of its parents selected: that link
    for (Part* p : selected)
        if (p->hasRemake() && std::any_of(p->parents.begin(), p->parents.end(), [&](qint64 u) { return uids.count(u) > 0; }))
            targets.push_back(p);
    if (targets.empty())  // no pair: the parametric objects selected
        for (Part* p : selected)
            if (p->hasRemake()) targets.push_back(p);
    if (targets.empty()) {
        statusBar()->showMessage("Dissociate: select parametric objects (or one with its parent).", 3000);
        return;
    }
    finishOperation(false);
    beginUndoGroup();
    QJsonArray changed;
    for (Part* p : targets) {
        refreshGeometry(p, [p] {  // its own colors again
            p->remake = QJsonObject();
            p->stale = false;
            p->remakeError.clear();
        });
        changed.append(journalRef(p));
    }
    addJournal({{"kind", "edit"}, {"title", "Dissociate"}, {"changed", changed}});
    updateRemakeStyles();
    updateVisibility();
    myTree->viewport()->update();  // the lineage arrows' colors
    setModified(true);
    endUndoGroup();
    statusBar()->showMessage(QString("Dissociated: %1 object(s), now ordinary.").arg(changed.size()), 3000);
}

void MainWindow::makeSelectionParametric() {
    DLOG_SLOW("MainWindow::makeSelectionParametric");
    finishOperation(false);
    QJsonArray changed;
    QStringList refused;
    beginUndoGroup();
    for (Part* p : selectedObjects()) {
        if (p->hasRemake()) continue;
        // The journal entry that made it (the last one), with its remake.
        QJsonObject remake;
        for (int i = int(myJournal.size()) - 1; i >= 0 && remake.isEmpty(); --i) {
            const QJsonObject e = myJournal[i].toObject();
            const QJsonArray made = e["made"].toArray();
            for (int k = 0; k < made.size(); ++k)
                if (made[k].toObject()["uid"].toInteger() == p->uid) {
                    remake = e["remake"].toObject();
                    if (!remake.isEmpty() && made.size() > 1) remake["piece"] = k;  // its own piece
                    break;
                }
        }
        if (remake.isEmpty()) {
            refused << p->name;
            continue;
        }
        refreshGeometry(p, [p, remake] { p->remake = remake; });
        changed.append(journalRef(p));
    }
    if (!changed.isEmpty()) addJournal({{"kind", "edit"}, {"title", "Make parametric"}, {"changed", changed}});
    updateRemakeStyles();
    updateVisibility();
    myTree->viewport()->update();  // the lineage arrows' colors
    if (!changed.isEmpty()) setModified(true);
    endUndoGroup();
    statusBar()->showMessage(refused.isEmpty() ? QString("Parametric now: %1 object(s).").arg(changed.size())
                                               : "Not made by an operation (or before Cadeos kept it): " + refused.join(", "),
                             refused.isEmpty() ? 3000 : 8000);
}
