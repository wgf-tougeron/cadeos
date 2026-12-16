// Parametric objects (Part::remake): made again from their parents on demand (Update).
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include "Expression.h"
#include "Log.h"
#include <QTimer>
#include "MainWindow.h"

#include "OpPanel.h"
#include "Viewer.h"
#include "Sketch.h"

#include <QScopedValueRollback>
#include <QVBoxLayout>
#include <QStatusBar>
#include <TopExp.hxx>
#include <TopoDS_Iterator.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <sstream>

#include <algorithm>
#include <functional>
#include <optional>
#include <cmath>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepTools.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>

/// The panel of the object's remake, opened and filled with its parents as they are now (inputs by uid,
/// sub-shapes by type and index in their object), its tab and values. False with `error` (no panel).
/// What a sub-shape looks like (to find it again when the numbering changes): its center, its size (length,
/// area or volume) and, for a face, its normal at the middle of its parameters.
QJsonObject subShapeSignature(const TopoDS_Shape& s) {
    if (s.IsNull()) return {};
    GProp_GProps props;
    gp_Pnt center;
    double size = 0;
    switch (s.ShapeType()) {
        case TopAbs_VERTEX: center = BRep_Tool::Pnt(TopoDS::Vertex(s)); break;
        case TopAbs_EDGE: case TopAbs_WIRE: BRepGProp::LinearProperties(s, props); break;
        case TopAbs_FACE: case TopAbs_SHELL: BRepGProp::SurfaceProperties(s, props); break;
        default: BRepGProp::VolumeProperties(s, props); break;
    }
    if (s.ShapeType() != TopAbs_VERTEX) {
        center = props.CentreOfMass();
        size = std::abs(props.Mass());
    }
    QJsonObject o{{"c", QJsonArray{center.X(), center.Y(), center.Z()}}, {"s", size}};
    if (s.ShapeType() == TopAbs_FACE) {
        try {
            BRepGProp_Face face(TopoDS::Face(s));
            double u0, u1, v0, v1;
            face.Bounds(u0, u1, v0, v1);
            gp_Pnt p;
            gp_Vec n;
            face.Normal((u0 + u1) / 2, (v0 + v1) / 2, p, n);
            if (n.Magnitude() > 1e-12) {
                n.Normalize();
                o["n"] = QJsonArray{n.X(), n.Y(), n.Z()};
            }
        } catch (const Standard_Failure&) {
        }
    }
    return o;
}

/// How unlike two signatures are (0: the same): center distance over the object's size, size ratio, normals.
static double unlikeness(const QJsonObject& a, const QJsonObject& b, double scale) {
    const QJsonArray ca = a["c"].toArray(), cb = b["c"].toArray();
    if (ca.size() < 3 || cb.size() < 3) return 1e9;
    const gp_Pnt pa(ca[0].toDouble(), ca[1].toDouble(), ca[2].toDouble());
    const gp_Pnt pb(cb[0].toDouble(), cb[1].toDouble(), cb[2].toDouble());
    double d = pa.Distance(pb) / std::max(scale, 1e-12);
    const double sa = a["s"].toDouble(), sb = b["s"].toDouble();
    if (sa > 0 || sb > 0) d += std::abs(std::log(std::max(sa, 1e-300) / std::max(sb, 1e-300)));
    const QJsonArray na = a["n"].toArray(), nb = b["n"].toArray();
    if (na.size() == 3 && nb.size() == 3)
        d += 1 - (na[0].toDouble() * nb[0].toDouble() + na[1].toDouble() * nb[1].toDouble() + na[2].toDouble() * nb[2].toDouble());
    return d;
}

/// A sub-shape found again: the same one at its number when it still looks the same, else the one that looks
/// the same elsewhere (renumbered), else the most alike when clearly so, else its number as before. 0: none.
static int findSubShape(const TopTools_IndexedMapOfShape& map, int index, const QJsonObject& signature,
                        int count, const TopoDS_Shape& owner, QString& why) {
    // As many sub-shapes of its type as when it was taken: its number (the shape may have changed a lot, a
    // resized box: its faces keep their numbers). Looks are compared only when that count changed.
    if (signature.isEmpty() || (count > 0 && count == map.Extent())) return index <= map.Extent() ? index : 0;
    Bnd_Box box;
    BRepBndLib::Add(owner, box);
    const double scale = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
    const double same = 1e-6;
    if (index >= 1 && index <= map.Extent() && unlikeness(subShapeSignature(map(index)), signature, scale) < same) return index;
    int best = 0, second = 0;
    double bestScore = 1e18, secondScore = 1e18;
    for (int i = 1; i <= map.Extent(); ++i) {
        const double score = unlikeness(subShapeSignature(map(i)), signature, scale);
        if (score < bestScore) {
            second = best, secondScore = bestScore;
            best = i, bestScore = score;
        } else if (score < secondScore) {
            second = i, secondScore = score;
        }
    }
    if (best && bestScore < same) return best;  // renumbered
    const bool clear = best && bestScore < 1.0 && (!second || secondScore > bestScore * 1.5 + same);
    if (clear) return best;
    if (index >= 1 && index <= map.Extent()) return index;  // (changed: its number as before)
    why = best ? "several sub-shapes look like it" : "no sub-shape left";
    return 0;
}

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
    std::vector<const Part*> ghostOwners;  // the ghosts it works on (owners first, below)
    const QJsonObject given = r["inputs"].toObject();
    myRemakeResolved = given;
    for (auto it = given.begin(); it != given.end(); ++it) {
        QJsonArray resolved = it.value().toArray();
        int k = -1;
        for (const QJsonValue& v : it.value().toArray()) {
            ++k;
            const QJsonObject ref = v.toObject();
            // An object, or a ghost (deleted, kept unseen; made again first when parametric).
            const qint64 uid = ref["uid"].toInteger();
            const Part* owner = partByUid(uid);
            if (!owner) {
                TopoDS_Shape ignored;
                if (!ghostShape(uid, ignored, error)) {
                    if (error.isEmpty()) error = "An input object is gone.";
                    return false;
                }
                owner = &myGhosts[uid];
                if (std::find(ghostOwners.begin(), ghostOwners.end(), owner) == ghostOwners.end()) ghostOwners.push_back(owner);
            }
            const int index = ref["index"].toInt(0);
            if (index <= 0) {
                inputs[it.key()].push_back({owner->shape, owner->name});
                continue;
            }
            const auto type = TopAbs_ShapeEnum(ref["type"].toInt());
            const TopTools_IndexedMapOfShape& map = subShapeMap(owner, type);
            // Found again by its number, or by what it looks like (its number changed).
            QString why;
            const int found = findSubShape(map, index, ref["sig"].toObject(), ref["n"].toInt(0), owner->shape, why);
            if (!found) {
                error = QString("%1: its %2 %3 cannot be found again (%4).").arg(owner->name, typeName(type)).arg(index).arg(why);
                return false;
            }
            inputs[it.key()].push_back({map(found), QString("%1:%2_%3").arg(owner->name, typeName(type)).arg(found)});
            QJsonObject now = ref;  // (its number and looks as found: the next Update compares with them)
            now["index"] = found;
            now["sig"] = subShapeSignature(map(found));
            now["n"] = map.Extent();
            resolved[k] = now;
        }
        myRemakeResolved[it.key()] = resolved;
    }
    clearSelectionNow();  // the panel takes these inputs only
    const PrimKind keptPrim = myPrimKind;
    myPrimKind = prim;
    myAgentStart = true;
    startOp(*op);
    myAgentStart = false;
    myRemakeOwners = ghostOwners;  // (after startOp: it ends the operation open, which empties them)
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
    QJsonArray values = r["values"].toArray();
    if (r["prim"].toString() == "cone")  // a cone made before New cylinder took it: its values renamed
        for (int i = 0; i < values.size(); ++i) {
            QJsonObject v = values[i].toObject();
            const QString name = v["name"].toString();
            if (name == "p1") v["name"] = "topRadius";
            else if (name == "p2") v["name"] = "p1";
            values[i] = v;
        }
    p->applyValues(values);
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
bool MainWindow::remakeShape(const Part* part, TopoDS_Shape& result, QString& error, Part* primitive) {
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
    // In place: the result is what the operation does to the object's state before (moved, or changed).
    if (part->remake["inPlace"].toBool() && !p->statusIsError()) {
        const qint64 self = part->remake["self"].toInteger();
        for (const auto& [input, shape] : myInPlace)
            if (input->uid == self && !shape.IsNull()) {
                result = shape;
                return done(true);
            }
        for (const auto& [input, start] : myTransformed)
            if (input->uid == self) {
                result = input->geometry.Moved(TopLoc_Location(myTransformDelta * start));
                return done(true);
            }
        // (a ghost is not an object of the scene: a transformation copies it, the copy is the result)
        if (myOpResult && !myOpResult->shape.IsNull() && myOp != Op::Detach) {
            result = myOpResult->shape;
            return done(true);
        }
        error = "In place: nothing done to it.";
        return done(false);
    }
    if (p->statusIsError() || !myOpResult || myOpResult->shape.IsNull()) {
        error = p->statusText().isEmpty() ? "No result." : p->statusText();
        return done(false);
    }
    result = ownPiece(part->remake, myOpResult->shape);
    if (result.IsNull()) {
        error = "Fewer pieces than before.";
        return done(false);
    }
    result = ownGeometry(result, part);  // (never shared with its sources)
    if (primitive && myOp == Op::Primitive) {
        primitive->kind = myOpResult->kind;
        primitive->params = myOpResult->params;
        primitive->base = myOpResult->base;
        primitive->placement = myOpResult->placement;
        primitive->geometry = myOpResult->geometry;
    }
    return done(true);
}

void MainWindow::editOperation(Part* part) {
    DLOG_SLOW("MainWindow::editOperation");
    if (!part || !part->hasRemake()) return;
    QString error;
    if (!openRemakePanel(part, error)) {
        statusBar()->showMessage("Edit: " + error, 6000);
        return;
    }
    myRemakeEdited = part->uid;  // OK: this object takes the result (no new object)
    showParametricMode();
    updateOp();
    statusBar()->showMessage("Edit " + part->name + ": its sources and values; OK changes it (what is made from it becomes out of date).");
}

void MainWindow::editGhost(qint64 uid) {
    DLOG_SLOW("MainWindow::editGhost");
    const auto it = myGhosts.find(uid);
    if (it == myGhosts.end() || !it->second.hasRemake()) return;
    const QString name = it->second.name;
    myGhostsFresh.clear();
    QString error;
    if (!openRemakePanel(&it->second, error)) {
        statusBar()->showMessage("Edit: " + error, 6000);
        return;
    }
    myRemakeEdited = uid;
    showParametricMode();
    updateOp();
    statusBar()->showMessage("Edit " + name + " (deleted): OK makes what depends on it out of date.");
}

/// OK on an object's parameters: its new shape and remake (its parents: the inputs now).
void MainWindow::applyRemakeEdit(const OpRecord& record) {
    if (!partByUid(myRemakeEdited) && myGhosts.count(myRemakeEdited)) {  // a ghost: its values and tab
        Part& g = myGhosts[myRemakeEdited];
        g.remake["values"] = record.remake["values"];
        g.remake["tab"] = record.remake["tab"];
        g.remake["inputs"] = record.remake["inputs"];  // (its sources may have changed)
        g.parents = liveParents(record.inputs);
        if (myOpResult && !myOpResult->shape.IsNull())
            if (const TopoDS_Shape made = ownPiece(g.remake, myOpResult->shape); !made.IsNull()) {
                g.placement = gp_Trsf();
                g.setShape(made);
            }
        clearOpResult();
        QJsonObject e = record.entry;
        e.remove("inPlace");
        e["title"] = "Edit (" + e["title"].toString() + ", deleted " + g.name + ")";
        addJournal(e);
        // What depends on it (directly or through other ghosts) is stale.
        std::set<qint64> sources{myRemakeEdited};
        bool grew = true;
        while (grew) {
            grew = false;
            for (const auto& [id, other] : myGhosts)
                if (!sources.count(id))
                    for (const QJsonValue& f : other.remake["inputs"].toObject())
                        for (const QJsonValue& v : f.toArray())
                            if (sources.count(v.toObject()["uid"].toInteger()) && sources.insert(id).second) grew = true;
        }
        std::set<qint64> users;
        for (const auto& up : myParts)
            if (up->hasRemake())
                for (const QJsonValue& f : up->remake["inputs"].toObject())
                    for (const QJsonValue& v : f.toArray())
                        if (sources.count(v.toObject()["uid"].toInteger())) users.insert(up->uid);
        for (qint64 u : users)
            if (Part* p = partByUid(u); p && !p->stale) {
                p->stale = true;
                refreshGeometry(p, [] {});
            }
        markDescendantsStale(users);
        updateRemakeStyles();
        updateVisibility();
        return;
    }
    Part* part = partByUid(myRemakeEdited);
    // Changed in place: its recipe takes the new sources and values (still in place: made from its state
    // before); its shape is made again by an Update, just after.
    if (part && part->remake["inPlace"].toBool()) {
        QJsonObject r = record.remake;
        r["inPlace"] = true;
        r["self"] = part->remake["self"];
        part->remake = r;
        part->parents.clear();
        for (qint64 uid : liveParents(record.inputs))
            if (uid != part->uid) part->parents.push_back(uid);
        part->stale = true;
        clearOpResult();
        QJsonObject e = record.entry;
        e["title"] = "Edit (" + e["title"].toString() + ")";
        e["changed"] = QJsonArray{journalRef(part)};
        addJournal(e);
        const qint64 uid = part->uid;
        QTimer::singleShot(0, this, [this, uid] { updateParametric(partByUid(uid)); });
        return;
    }
    if (!part || !myOpResult || myOpResult->shape.IsNull()) return;
    const TopoDS_Shape shape = ownPiece(part->remake, myOpResult->shape);
    if (shape.IsNull()) return;
    Part made;  // a primitive: its parameters follow
    const bool isPrimitive = myOp == Op::Primitive;
    if (isPrimitive) {
        made.kind = myOpResult->kind;
        made.params = myOpResult->params;
        made.base = myOpResult->base;
        made.placement = myOpResult->placement;
        made.geometry = myOpResult->geometry;
    }
    clearOpResult();
    refreshGeometry(part, [part, shape, made, isPrimitive] {
        if (isPrimitive) {
            part->kind = made.kind;
            part->params = made.params;
            part->base = made.base;
            part->placement = made.placement;
            part->setShape(made.geometry);
        } else {
            part->placement = gp_Trsf();
            part->setShape(shape);
        }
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
    e["title"] = "Edit (" + e["title"].toString() + ")";
    pruneGhosts();  // (its inputs may no longer be ghosts)
    e["changed"] = QJsonArray{journalRef(part)};
    addJournal(e);
    updateRemakeStyles();
}

void MainWindow::updateParametric(Part* target) {
    DLOG_SLOW("MainWindow::updateParametric");
    if (!target || !target->hasRemake()) return;
    const qint64 uid = target->uid;
    remakeInOrder({target});
    // Hidden in the active view: shown (its update seen).
    if (Part* p = partByUid(uid); p && !p->lookIn(activeViewId()).visible) {
        setPartVisible(p, true);
        updateVisibility();
        setModified(true);
    }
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
    myGhostsFresh.clear();  // the ghosts on the way: made again once
    finishOperation(false);
    beginUndoGroup();
    setUpdatesEnabled(false);  // the panels opened and closed meanwhile: not drawn
    QJsonArray changed;
    QString failure;
    std::set<qint64> failed;  // what could not be made: its descendants wait, the others go on
    for (Part* p : order) {
        if (std::any_of(p->parents.begin(), p->parents.end(), [&](qint64 u) { return failed.count(u) > 0; })) {
            failed.insert(p->uid);  // (stays out of date: made again once its parent is)
            continue;
        }
        TopoDS_Shape shape;
        QString error;
        Part primitive;  // (a primitive: its parameters too)
        primitive.kind = PrimKind::Compound;
        if (p->remake["op"].toString() == "Sketch") {  // a sketch: from its sources, solved
            if (!remakeSketch(p, error)) {
                p->remakeError = error;
                refreshGeometry(p, [] {});
                if (failure.isEmpty()) failure = p->name + ": " + error;
                failed.insert(p->uid);
                continue;
            }
            changed.append(journalRef(p));
            markDescendantsStale({p->uid});
            continue;
        }
        if (!remakeShape(p, shape, error, &primitive)) {
            p->remakeError = error;
            refreshGeometry(p, [] {});  // in red
            if (failure.isEmpty()) failure = p->name + ": " + error;
            failed.insert(p->uid);
            continue;  // its descendants wait; the others are made
        }
        const bool isPrimitive = !primitive.geometry.IsNull();
        p->remake["inputs"] = myRemakeResolved;  // its sources as found this time
        refreshGeometry(p, [p, shape, primitive, isPrimitive] {  // (up to date before it is drawn: its own colors)
            if (isPrimitive) {  // its parameters follow (Info, the journal)
                p->kind = primitive.kind;
                p->params = primitive.params;
                p->base = primitive.base;
                p->placement = primitive.placement;
                p->setShape(primitive.geometry);
            } else {
                p->placement = gp_Trsf();
                p->setShape(shape);
            }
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
                                               : QString("Updated: %1 object(s); not made: %2 (first: %3).").arg(changed.size()).arg(failed.size()).arg(failure),
                             failure.isEmpty() ? 3000 : 8000);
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
    if (targets.empty()) {
        statusBar()->showMessage("Dissociate: select a parametric object and its parent.", 3000);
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
    pruneGhosts();
    updateDisplayActions();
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
        if (p->kind == PrimKind::Sketch && !p->sketch.isEmpty()) {  // a sketch: made again from its sources
            refreshGeometry(p, [p] { p->remake = QJsonObject{{"op", "Sketch"}}; });
            changed.append(journalRef(p));
            continue;
        }
        // The journal entry that made it (the last one), with its remake; not if an operation changed it since
        // (moved, filleted in place...: its remake would undo that).
        QJsonObject remake;
        bool changedSince = false;
        static const QStringList looks = {"Change color", "Transparency", "Display precision", "Triangulate"};
        for (int i = int(myJournal.size()) - 1; i >= 0 && remake.isEmpty() && !changedSince; --i) {
            const QJsonObject e = myJournal[i].toObject();
            if (e["kind"].toString() == "operation" && !looks.contains(e["op"].toString()))
                for (const QJsonValue& c : e["changed"].toArray())
                    if (c.toObject()["uid"].toInteger() == p->uid) changedSince = true;
            if (changedSince) break;
            const QJsonArray made = e["made"].toArray();
            for (int k = 0; k < made.size(); ++k)
                if (made[k].toObject()["uid"].toInteger() == p->uid) {
                    remake = e["remake"].toObject();
                    if (!remake.isEmpty() && made.size() > 1) remake["piece"] = k;  // its own piece
                    break;
                }
        }
        if (remake.isEmpty()) {
            refused << p->name + (changedSince ? " (changed in place since it was made)" : "");
            continue;
        }
        refreshGeometry(p, [p, remake] { p->remake = remake; });
        changed.append(journalRef(p));
    }
    if (!changed.isEmpty()) addJournal({{"kind", "edit"}, {"title", "Make parametric"}, {"changed", changed}});
    updateRemakeStyles();
    updateDisplayActions();
    updateVisibility();
    myTree->viewport()->update();  // the lineage arrows' colors
    if (!changed.isEmpty()) setModified(true);
    endUndoGroup();
    statusBar()->showMessage(refused.isEmpty() ? QString("Parametric now: %1 object(s).").arg(changed.size())
                                               : "Not made parametric (not made by an operation, or before Cadeos kept it): " +
                                                     refused.join(", "),
                             refused.isEmpty() ? 3000 : 8000);
}

bool MainWindow::isRemakeInput(qint64 uid) const {
    auto uses = [uid](const QJsonObject& remake) {
        const QJsonObject inputs = remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (v.toObject()["uid"].toInteger() == uid) return true;
        return false;
    };
    for (const auto& up : myParts)
        if (up->hasRemake() && uses(up->remake)) return true;
    for (const auto& [id, g] : myGhosts)
        if (id != uid && uses(g.remake)) return true;
    return false;
}

bool MainWindow::ghostShape(qint64 uid, TopoDS_Shape& shape, QString& error) {
    const auto it = myGhosts.find(uid);
    if (it == myGhosts.end()) return false;
    if (it->second.hasRemake() && !myGhostsFresh.count(uid)) {  // made again on its own inputs
        myGhostsFresh.insert(uid);
        TopoDS_Shape made;
        QString why;
        if (remakeShape(&it->second, made, why)) {  // else: its last shape
            Part& g = myGhosts[uid];
            g.placement = gp_Trsf();
            g.setShape(made);
        }
    }
    shape = myGhosts[uid].shape;
    error.clear();
    return !shape.IsNull();
}

/// The ghosts nothing depends on any more (no parametric object, no ghost needed by one) are forgotten.
void MainWindow::pruneGhosts() {
    std::set<qint64> needed;
    std::vector<qint64> todo;
    auto inputsOf = [&](const QJsonObject& remake) {
        const QJsonObject inputs = remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray()) {
                const qint64 uid = v.toObject()["uid"].toInteger();
                if (myGhosts.count(uid) && needed.insert(uid).second) todo.push_back(uid);
            }
    };
    for (const auto& up : myParts)
        if (up->hasRemake()) inputsOf(up->remake);
    while (!todo.empty()) {
        const qint64 uid = todo.back();
        todo.pop_back();
        inputsOf(myGhosts[uid].remake);
    }
    for (auto it = myGhosts.begin(); it != myGhosts.end();)
        it = needed.count(it->first) ? std::next(it) : myGhosts.erase(it);
    refreshGhostTree();
}

QJsonArray MainWindow::ghostsJson() const {
    QJsonArray list;
    for (const auto& [uid, g] : myGhosts) {
        std::ostringstream brep;
        BRepTools::Write(g.shape, brep);
        QJsonArray parents;
        for (qint64 p : g.parents) parents.append(p);
        list.append(QJsonObject{{"uid", uid},
                                {"name", g.name},
                                {"parents", parents},
                                {"remake", g.remake},
                                {"brep", QString::fromLatin1(QByteArray::fromStdString(brep.str()).toBase64())}});
    }
    return list;
}

void MainWindow::readGhosts(const QJsonArray& ghosts) {
    myGhosts.clear();
    for (const QJsonValue& v : ghosts) {
        const QJsonObject o = v.toObject();
        Part g;
        g.kind = PrimKind::Imported;  // (a plain shape)
        g.uid = o["uid"].toInteger();
        g.name = o["name"].toString();
        for (const QJsonValue& p : o["parents"].toArray()) g.parents.push_back(p.toInteger());
        g.remake = o["remake"].toObject();
        std::istringstream brep(QByteArray::fromBase64(o["brep"].toString().toLatin1()).toStdString());
        BRep_Builder builder;
        TopoDS_Shape shape;
        BRepTools::Read(shape, brep, builder);
        g.setShape(shape);
        if (g.uid != 0) myGhosts[g.uid] = g;
    }
}

void MainWindow::showParametricMode() {
    const bool on = false;  // (no frame any more: everything is parametric)
    if (myOperationDock) {
        if (QWidget* area = myOperationDock->widget())
            area->setStyleSheet(on ? "QWidget#operationArea { border: 3px solid #e84a4a; }" : QString());
        if (myOperationLayout) myOperationLayout->setContentsMargins(on ? 3 : 0, on ? 3 : 0, on ? 3 : 0, on ? 3 : 0);
    }
}

// (MainWindow.cpp) an edge brought onto a sketch's plane.
bool edgeToSketchElement(const sketch::Sketch& s, const TopoDS_Edge& edge, sketch::Element& e,
                         std::vector<sketch::Ref::Part>& anchored, bool& radius, QString& error);

TopoDS_Shape MainWindow::shapeOfRef(const QJsonObject& ref, QString& error) {
    const qint64 uid = ref["uid"].toInteger();
    const Part* owner = partByUid(uid);
    if (!owner) {
        TopoDS_Shape ignored;
        if (!ghostShape(uid, ignored, error)) {
            if (error.isEmpty()) error = "a source object is gone";
            return {};
        }
        owner = &myGhosts[uid];
    }
    const int index = ref["index"].toInt(0);
    if (index <= 0) return owner->shape;
    const TopTools_IndexedMapOfShape& map = subShapeMap(owner, TopAbs_ShapeEnum(ref["type"].toInt()));
    if (index > map.Extent()) {
        error = QString("%1 has no longer a sub-shape %2 (numbering changed)").arg(owner->name).arg(index);
        return {};
    }
    return map(index);
}

bool MainWindow::remakeSketch(Part* part, QString& error) {
    DLOG_SLOW("MainWindow::remakeSketch");
    sketch::Sketch s;
    if (!sketch::fromJson(part->sketch, s)) {
        error = "the sketch cannot be read";
        return false;
    }
    if (part->placement.Form() != gp_Identity) s.plane.Transform(part->placement);  // (moved since)
    // Its plane, from its face (origin, directions).
    if (s.planeSource.contains("plane")) {
        auto shapeOf = [&](const char* key) {
            return s.planeSource.contains(key) ? shapeOfRef(s.planeSource[key].toObject(), error) : TopoDS_Shape();
        };
        const TopoDS_Shape face = shapeOf("plane"), origin = shapeOf("origin"), xdir = shapeOf("xdir"), ydir = shapeOf("ydir");
        if (!error.isEmpty()) return false;
        gp_Ax3 plane;
        if (!sketchPlaneFrom(face, origin, xdir, ydir, plane, error)) return false;
        s.plane = plane;
    }
    // Projected edges again (the same kind), their anchors and radius following.
    using C = sketch::Constraint::Type;
    for (size_t i = 0; i < s.elements.size(); ++i) {
        sketch::Element& e = s.elements[i];
        if (e.source.isEmpty()) continue;
        const TopoDS_Shape edge = shapeOfRef(e.source, error);
        if (edge.IsNull()) return false;
        if (edge.ShapeType() != TopAbs_EDGE) {
            error = "a projected source is no longer an edge";
            return false;
        }
        sketch::Element again;
        std::vector<sketch::Ref::Part> anchored;
        bool radius = false;
        if (!edgeToSketchElement(s, TopoDS::Edge(edge), again, anchored, radius, error)) {
            error = "a projection: " + error;
            return false;
        }
        if (again.type != e.type) {
            error = "a projected edge changed kind (a line, an arc...): project it again";
            return false;
        }
        again.auxiliary = e.auxiliary;
        again.source = e.source;
        e = again;
        for (sketch::Constraint& c : s.constraints) {
            if (c.first.element != int(i)) continue;
            if (c.type == C::Anchor) c.target = sketch::pointOf(s, c.first);
            if (c.type == C::Radius && radius && c.expression.isEmpty()) c.value = e.r;
        }
    }
    // Anchors snapped onto other objects: their vertex again, or the nearest point of their edge / face.
    for (sketch::Constraint& c : s.constraints) {
        if (c.type != C::Anchor || c.source.isEmpty()) continue;
        const TopoDS_Shape target = shapeOfRef(c.source, error);
        if (target.IsNull()) return false;
        if (target.ShapeType() == TopAbs_VERTEX) {
            c.target = sketch::toPlane(s, BRep_Tool::Pnt(TopoDS::Vertex(target)));
        } else {
            BRepExtrema_DistShapeShape nearest(BRepBuilderAPI_MakeVertex(sketch::toSpace(s, c.target)).Vertex(), target);
            if (nearest.IsDone() && nearest.NbSolution() > 0) c.target = sketch::toPlane(s, nearest.PointOnShape2(1));
        }
    }
    // Dimensions given by parameters: their values now.
    for (sketch::Constraint& c : s.constraints) {
        if (c.expression.isEmpty() || c.measure) continue;
        double v = 0;
        if (expr::evaluate(c.expression, [this](const QString& n, double& out) { return parameterValue(n, out); }, v)) c.value = v;
    }
    if (!sketch::solve(s)) {
        error = "it cannot be solved with its sources as they are now";
        return false;
    }
    QString why;
    std::vector<int> auxiliary;
    const TopoDS_Shape shape = s.elements.empty() ? TopoDS_Shape() : sketch::build(s, &why, &auxiliary);
    if (!s.elements.empty() && shape.IsNull()) {
        error = "it makes no shape: " + why;
        return false;
    }
    refreshGeometry(part, [part, s, shape, auxiliary] {
        part->placement = gp_Trsf();
        part->sketch = sketch::toJson(s);
        if (!shape.IsNull()) part->setShape(shape);
        part->dashedEdges = auxiliary;
        part->stale = false;
        part->remakeError.clear();
    });
    return true;
}
