// Parametric objects (Part::remake): made again from their parents on demand (Update).
#include "Log.h"
#include "MainWindow.h"

#include "OpPanel.h"
#include "Viewer.h"

#include <QStatusBar>
#include <TopoDS_Iterator.hxx>

#include <algorithm>
#include <functional>
#include <optional>

/// The object's remake played again on its parents as they are now: the shape it would get (its own
/// piece when the operation made several objects). False with `error` when it cannot be made.
bool MainWindow::remakeShape(const Part* part, TopoDS_Shape& result, QString& error) {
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
    // The inputs, by uid (sub-shapes by type and index in their object as it is now).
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
            inputs[it.key()].push_back({map(index), QString("%1:%2").arg(owner->name).arg(index)});
        }
    // The panel, filled as an agent fills it, computed, then closed without OK.
    const Channel before = captureSelection();
    clearSelectionNow();
    const PrimKind keptPrim = myPrimKind;
    myPrimKind = prim;
    myAgentStart = true;
    startOp(*op);
    myAgentStart = false;
    myPrimKind = keptPrim;
    OpPanel* p = myOpPanel;
    auto done = [&](bool ok) {
        if (myPanel) finishOperation(false);
        restoreSelection(before);
        return ok;
    };
    if (!p) {
        error = "The operation could not start.";
        return done(false);
    }
    myMouseModeDone = true;
    myPointLive = false;
    const int tab = r["tab"].toInt(-1);
    if (tab >= 0) p->setCurrentTab(tab);
    for (const auto& [field, shapes] : inputs)
        if (!p->setFieldShapes(field, shapes, &error)) return done(false);
    p->applyValues(r["values"].toArray());
    myMouseModeDone = true;
    myComputeOnOk = p->hasOption("preview") && !p->option("preview");
    updateOp();
    myComputeOnOk = false;
    if (p->statusIsError() || !myOpResult || myOpResult->shape.IsNull()) {
        error = p->statusText().isEmpty() ? "No result." : p->statusText();
        return done(false);
    }
    result = myOpResult->shape;
    const int piece = r["piece"].toInt(-1);  // one of several objects made: its own
    if (piece >= 0) {
        int k = 0;
        TopoDS_Shape found;
        for (TopoDS_Iterator it(result); it.More(); it.Next(), ++k)
            if (k == piece) found = it.Value();
        if (found.IsNull()) {
            error = "Fewer pieces than before.";
            return done(false);
        }
        result = found;
    }
    return done(true);
}

void MainWindow::updateParametric(Part* target) {
    DLOG_SLOW("MainWindow::updateParametric");
    if (!target || !target->hasRemake()) return;
    // Its stale ancestors (through parametric links), the oldest first, then itself.
    std::vector<Part*> order;
    std::set<qint64> seen;
    std::function<void(Part*)> visit = [&](Part* p) {
        if (!seen.insert(p->uid).second) return;
        for (qint64 uid : p->parents)
            if (Part* parent = partByUid(uid); parent && parent->hasRemake() && parent->stale) visit(parent);
        order.push_back(p);
    };
    visit(target);
    finishOperation(false);
    beginUndoGroup();
    QJsonArray changed;
    QString failure;
    for (Part* p : order) {
        TopoDS_Shape shape;
        QString error;
        if (!remakeShape(p, shape, error)) {
            p->remakeError = error;
            failure = p->name + ": " + error;
            break;  // the chain stops here
        }
        refreshGeometry(p, [p, shape] {
            p->placement = gp_Trsf();
            p->setShape(shape);
        });
        p->stale = false;
        p->remakeError.clear();
        changed.append(journalRef(p));
        // Its own parametric children (not updated) are out of date now.
        markDescendantsStale({p->uid});
    }
    if (!changed.isEmpty()) addJournal({{"kind", "edit"}, {"title", "Update"}, {"changed", changed}});
    updateRemakeStyles();
    updateVisibility();
    setModified(true);
    endUndoGroup();
    statusBar()->showMessage(failure.isEmpty() ? QString("Updated: %1 object(s).").arg(changed.size())
                                               : "Update stopped: " + failure,
                             failure.isEmpty() ? 3000 : 8000);
}
