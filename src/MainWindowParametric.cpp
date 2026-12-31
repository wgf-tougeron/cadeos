// Parametric objects (Part::remake): made again from their parents on demand (Update).
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include "Expression.h"
#include "Log.h"
#include <QScrollArea>
#include <QTimer>
#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include "MainWindow.h"

#include <Geom_Curve.hxx>

#include <BRepAdaptor_Curve.hxx>

#include <GeomAPI_ProjectPointOnCurve.hxx>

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

/// A point snapped to a vertex, an edge or a face: what it is on and where (an edge: its relative parameter; a face:
/// its relative U, V), so that Update puts it there again when that shape changes. Empty: not snapped to a
/// sub-shape of an object.
QJsonObject MainWindow::snapRecipe(const QJsonObject& ref, const gp_Pnt& point) const {
    const Part* owner = partByUid(ref["uid"].toInteger());
    const int index = ref["index"].toInt(0);
    if (!owner || index <= 0) return {};
    const auto type = TopAbs_ShapeEnum(ref["type"].toInt());
    const TopTools_IndexedMapOfShape& map = subShapeMap(owner, type);
    if (index > map.Extent()) return {};
    const TopoDS_Shape& sub = map(index);
    QJsonObject snap{{"uid", owner->uid}, {"type", int(type)}, {"index", index}, {"sig", subShapeSignature(sub)},
                     {"n", map.Extent()}};
    try {
        if (type == TopAbs_EDGE) {
            BRepAdaptor_Curve c(TopoDS::Edge(sub));
            double f = c.FirstParameter(), l = c.LastParameter();
            double cf, cl;
            const Handle(Geom_Curve) curve = BRep_Tool::Curve(TopoDS::Edge(sub), cf, cl);
            if (curve.IsNull()) return {};
            GeomAPI_ProjectPointOnCurve projector(point, curve, cf, cl);
            if (projector.NbPoints() == 0) return {};
            f = cf, l = cl;
            snap["t"] = std::abs(l - f) > 1e-15 ? (projector.LowerDistanceParameter() - f) / (l - f) : 0.0;
        } else if (type == TopAbs_FACE) {
            double u = 0, v = 0;
            if (!build::faceParameters(sub, point, u, v, nullptr)) return {};
            snap["u"] = u;
            snap["v"] = v;
        } else if (type != TopAbs_VERTEX) {
            return {};
        }
    } catch (const Standard_Failure&) {
        return {};
    }
    return snap;
}

/// Where a snapped point is now (its snapRecipe on the shape as it is); false with why when its shape is gone.
bool MainWindow::snappedPoint(const QJsonObject& snap, gp_Pnt& point, QString& error) {
    Part* owner = partByUid(snap["uid"].toInteger());
    if (!owner || !ensureShape(owner, error)) {
        if (error.isEmpty()) error = "what it is snapped to is gone";
        return false;
    }
    const auto type = TopAbs_ShapeEnum(snap["type"].toInt());
    const TopTools_IndexedMapOfShape& map = subShapeMap(owner, type);
    QString why;
    const int found = findSubShape(map, snap["index"].toInt(), snap["sig"].toObject(), snap["n"].toInt(0), owner->shape, why);
    if (!found) {
        error = QString("%1: what it is snapped to cannot be found again (%2).").arg(owner->name, why);
        return false;
    }
    const TopoDS_Shape& sub = map(found);
    try {
        if (type == TopAbs_VERTEX) {
            point = BRep_Tool::Pnt(TopoDS::Vertex(sub));
        } else if (type == TopAbs_EDGE) {
            double f, l;
            const Handle(Geom_Curve) curve = BRep_Tool::Curve(TopoDS::Edge(sub), f, l);
            if (curve.IsNull()) return false;
            point = curve->Value(f + snap["t"].toDouble() * (l - f));
        } else {
            if (!build::pointOnFace(sub, snap["u"].toDouble(), snap["v"].toDouble(), point)) return false;
        }
    } catch (const Standard_Failure&) {
        error = "the point cannot be found on what it is snapped to";
        return false;
    }
    return true;
}

bool MainWindow::openRemakePanel(const Part* part, QString& error) {
    QJsonObject r = part->remake;
    if (r["op"].toString() == "Tangent filling") {  // (before it was New face's Tangent tab)
        QJsonObject inputs = r["inputs"].toObject();
        inputs["contour"] = inputs.take("edges");
        r["inputs"] = inputs;
        r["op"] = "New face";
        r["tab"] = 2;
    }
    const QString name = r["op"].toString();
    const std::optional<Op> op = opOfTitle(name);  // (or its former title)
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
            const Part* owner = partByUid(uid);  // (a ghost too: an object of the scene, hidden)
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
    int tab = r.contains("tabLabel") ? p->tabIndexOf(r["tabLabel"].toString()) : -1;  // (by its label: tabs may move)
    if (tab < 0) {
        tab = r["tab"].toInt(-1);
        if (name == "New face" && tab >= 1 && tab <= 2) tab = 3 - tab;  // (older: Edges, Points, Tangent, On a face)
    }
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
    if (r.contains("contours")) {  // fillet, chamfer: each contour's table (given once the contours are found)
        myContourRestore = r["contours"].toArray();
        myFilletKeys.clear();
    }
    if (r.contains("pulls")) {  // Deform face: each pulled point's displacement
        myPulls.clear();
        for (const QJsonValue& v : r["pulls"].toArray()) {
            const QJsonArray a = v.toArray();
            myPulls.push_back({a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble(), a.at(3).toDouble()});
        }
        myPullTableKey.clear();
    }
    if (r.contains("pathNodes")) {  // New path: each node's settings
        myPathNodes.clear();
        for (const QJsonValue& v : r["pathNodes"].toArray()) {
            const QJsonObject o = v.toObject();
            PathNodeChoice c{o["type"].toInt(1), o["in"].toDouble(1), o["out"].toDouble(1), o["tangent"].toInt(-1),
                             o["normal"].toBool(false)};
            if (const QJsonArray h = o["handle"].toArray(); h.size() == 3) {
                c.custom = true;
                c.handle = gp_Vec(h[0].toDouble(), h[1].toDouble(), h[2].toDouble());
            }
            if (const QJsonArray h = o["inHandle"].toArray(); h.size() == 3) {
                c.customIn = true;
                c.inHandle = gp_Vec(h[0].toDouble(), h[1].toDouble(), h[2].toDouble());
            }
            if (c.type == 0) c.type = 1;  // (no corner any more: smooth)
            myPathNodes.push_back(c);
        }
    }
    // A snapped point: where its shape puts it now.
    if (const QJsonObject snap = r["snap"].toObject(); !snap.isEmpty()) {
        gp_Pnt at;
        if (!snappedPoint(snap, at, error)) {
            finishOperation(false);
            return false;
        }
        QString ignored;
        p->setValues(QJsonObject{{"x", at.X()}, {"y", at.Y()}, {"z", at.Z()}}, &ignored);
    }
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
bool MainWindow::ensureShape(Part* p, QString& error) {
    if (!p || !p->shape.IsNull()) return true;
    if (!p->hasRemake()) {
        error = p->name + " has no shape and no recipe";
        return false;
    }
    static int depth = 0;
    if (depth > 500) {
        error = "too long a chain of ghosts";
        return false;
    }
    ++depth;
    TopoDS_Shape made;
    Part primitive;
    primitive.kind = PrimKind::Compound;
    const bool ok = remakeShape(p, made, error, &primitive);  // (its inputs made first, inside)
    --depth;
    if (!ok) return false;
    const bool isPrimitive = !primitive.geometry.IsNull();
    refreshGeometry(p, [p, made, primitive, isPrimitive] {
        if (!primitive.mate.isEmpty()) p->mate = primitive.mate;
        if (isPrimitive) {
            p->kind = primitive.kind;
            p->params = primitive.params;
            p->base = primitive.base;
            p->placement = primitive.placement;
            p->setShape(primitive.geometry);
        } else {
            p->placement = gp_Trsf();
            p->setShape(made);
        }
    });
    return true;
}

bool MainWindow::remakeShape(const Part* part, TopoDS_Shape& result, QString& error, Part* primitive) {
    // Its inputs read without their shape (ghosts not saved): made again first.
    {
        const QJsonObject inputs = part->remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (Part* q = partByUid(v.toObject()["uid"].toInteger()); q && q != part && q->shape.IsNull())
                    if (!ensureShape(q, error)) return false;
    }
    const Channel before = captureSelection();
    auto done = [&](bool ok) {
        if (myPanel) finishOperation(false);
        restoreSelection(before);
        return ok;
    };
    const QScopedValueRollback quiet(myQuietRemake, true);  // nothing of the operation drawn
    const QScopedValueRollback remaking(myRemaking, part->uid);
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
                result = ownGeometry(shape, part);  // (never shared with the ghost it was made from: as on OK)
                return done(true);
            }
        for (const auto& [input, start] : myTransformed)
            if (input->uid == self) {
                result = input->geometry.Moved(TopLoc_Location(myTransformDelta * start));
                return done(true);
            }
        // (a ghost is not an object of the scene: a transformation copies it, the copy is the result)
        if (myOpResult && !myOpResult->shape.IsNull() && myOp != Op::Detach) {
            result = ownGeometry(myOpResult->shape, part);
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
    if (primitive && myOpResult->kind == PrimKind::Mate) primitive->mate = myOpResult->mate;  // (its parts, as found now)
    if (primitive && myOp == Op::Primitive) {
        primitive->kind = myOpResult->kind;
        primitive->params = myOpResult->params;
        primitive->base = myOpResult->base;
        primitive->placement = myOpResult->placement;
        primitive->geometry = myOpResult->geometry;
    }
    return done(true);
}

void MainWindow::applyRemade(Part* p, const TopoDS_Shape& shape, const Part& primitive) {
    const bool isPrimitive = !primitive.geometry.IsNull();
    refreshGeometry(p, [p, shape, primitive, isPrimitive] {  // (up to date before it is drawn: its own colors)
        if (!primitive.mate.isEmpty()) p->mate = primitive.mate;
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
}

bool MainWindow::remakeAside(const Part* part, TopoDS_Shape& result, QString& error, Part* primitive) {
    if (!myPanel) return remakeShape(part, result, error, primitive);
    // The open operation's own state, kept; its panel hidden while the remake's opens and closes.
    const Op op = myOp;
    OperationPanel* panel = myPanel;
    OpPanel* opPanel = myOpPanel;
    QWidget* box = myPanelBox;
    const QString title = myOpTitle;
    const auto channelsAtStart = myChannelsAtStart;
    const int activeAtStart = myActiveChannelAtStart;
    const auto opChannels = myOpChannels;
    const auto typesBefore = mySubShapeTypesBefore;
    const auto types = mySubShapeTypes;
    const QString fieldKey = myPanelFieldKey;
    box->hide();
    myPanel = nullptr;
    myOpPanel = nullptr;
    myPanelBox = nullptr;
    const bool ok = remakeShape(part, result, error, primitive);
    myOp = op;
    myPanel = panel;
    myOpPanel = opPanel;
    myPanelBox = box;
    myOpTitle = title;
    myChannelsAtStart = channelsAtStart;
    myActiveChannelAtStart = activeAtStart;
    myOpChannels = opChannels;
    mySubShapeTypesBefore = typesBefore;
    myPanelFieldKey = fieldKey;
    myPropsScroll->hide();
    box->show();
    setSubShapeTypes(types);
    applyPanelSelectionMode();
    return ok;
}

void MainWindow::setSelectionLive(bool live) {
    int n = 0;
    for (Part* p : selectedObjects())
        if (p->hasRemake() && !p->ghost && p->live != live) {
            p->live = live;
            ++n;
        }
    if (n == 0) return;
    setModified(true);
    statusBar()->showMessage(QString("%1 object(s) %2.").arg(n).arg(live ? "made again while dragging or playing" : "no longer live"), 4000);
}

void MainWindow::editOperation(Part* part) {
    DLOG_SLOW("MainWindow::editOperation");
    if (!part || !part->hasRemake()) return;
    if (part->kind == PrimKind::PartFile) {  // a Part: its study, in another window
        editPartFile(part);
        return;
    }
    QString error;
    // Its sources read without their shape (ghosts): made again first.
    {
        const QJsonObject inputs = part->remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (Part* q = partByUid(v.toObject()["uid"].toInteger()); q && q != part && !ensureShape(q, error)) {
                    showError("Edit: " + error);
                    return;
                }
    }
    if (!openRemakePanel(part, error)) {
        showError("Edit: " + error);
        return;
    }
    myRemakeEdited = part->uid;  // OK: this object takes the result (no new object)
    if (myOpPanel) myOpPanel->setResultName(part->name);  // (changed: the object renamed on OK)
    showParametricMode();
    updateOp();
    statusBar()->showMessage("Edit " + part->name + ": its sources and values; OK changes it (what is made from it becomes out of date).");
}

bool MainWindow::restoreGhost(Part* p, QString& why) {
    if (!p || !p->ghost) return false;
    if (!ensureShape(p, why)) return false;
    p->ghost = false;
    setPartVisible(p, true);
    refreshGhostTree();  // (its row shown again, its look an object's: also while Show ghosts is up)
    return true;
}

void MainWindow::editGhost(qint64 uid) {  // (a ghost is an object: Edit as any)
    editOperation(partByUid(uid));
}

/// OK on an object's parameters: its new shape and remake (its parents: the inputs now).
std::vector<Part*> MainWindow::applyRemakeEdit(const OpRecord& record) {
    Part* part = partByUid(myRemakeEdited);
    // Its name changed in the panel: renamed (as in the tree: checked and journaled there).
    if (part && myOpPanel) {
        const QString name = myOpPanel->resultName().trimmed();
        if (!name.isEmpty() && name != part->name)
            if (QTreeWidgetItem* it = itemFor(part)) it->setText(0, name);
    }
    if (!part) return {};
    // Everything the operation made (its recipe's group), in the order of its pieces: all of it changes.
    const QString group = part->remake["group"].toString();
    std::vector<Part*> family;
    if (!group.isEmpty()) {
        for (const auto& up : myParts)
            if (up->remake["group"].toString() == group) family.push_back(up.get());
        std::stable_sort(family.begin(), family.end(), [](const Part* x, const Part* y) {
            return x->remake["piece"].toInt(-1) < y->remake["piece"].toInt(-1);
        });
    }
    if (family.empty()) family = {part};
    QJsonObject r = record.remake;
    if (!group.isEmpty()) r["group"] = group;
    QJsonObject e = record.entry;
    e.remove("inPlace");
    e["title"] = "Edit (" + e["title"].toString() + ")";
    // Changed in place: each one's recipe takes the new sources and values (still in place: made from its state
    // before); their shapes are made again by an Update, just after.
    if (part->remake["inPlace"].toBool()) {
        QJsonArray changedRefs;
        std::vector<qint64> uids;
        for (Part* s : family) {
            if (!s->remake["inPlace"].toBool()) continue;
            QJsonObject own = r;
            own["inPlace"] = true;
            own["self"] = s->remake["self"];
            s->remake = own;
            s->parents.clear();
            for (qint64 uid : liveParents(record.inputs))
                if (uid != s->uid) s->parents.push_back(uid);
            s->stale = true;
            changedRefs.append(journalRef(s));
            uids.push_back(s->uid);
        }
        clearOpResult();
        e["changed"] = changedRefs;
        addJournal(e);
        QTimer::singleShot(0, this, [this, uids] {
            std::vector<Part*> targets;
            for (qint64 uid : uids)
                if (Part* p = partByUid(uid)) targets.push_back(p);
            remakeInOrder(targets);
        });
        return family;
    }
    if (!myOpResult || myOpResult->shape.IsNull()) return {};
    // The pieces made now: one object each (more than before: new ones next to them; fewer: the rest deleted).
    std::vector<TopoDS_Shape> pieces;
    if (myOpSeveral)
        for (TopoDS_Iterator it(myOpResult->shape); it.More(); it.Next()) pieces.push_back(it.Value());
    else
        pieces = {ownPiece(part->remake, myOpResult->shape)};
    if (pieces.empty() || pieces.front().IsNull()) return {};
    if (!myOpSeveral) family = {part};
    Part made;  // a primitive: its parameters follow; a mate: its parts and values
    const bool isPrimitive = myOp == Op::Primitive && !myOpSeveral;
    if (myOpResult->kind == PrimKind::Mate) made.mate = myOpResult->mate;
    if (isPrimitive) {
        made.kind = myOpResult->kind;
        made.params = myOpResult->params;
        made.base = myOpResult->base;
        made.placement = myOpResult->placement;
        made.geometry = myOpResult->geometry;
    }
    const QString base = myOpBaseName.isEmpty() ? prim::kindName(kindFor(pieces.front())) : myOpBaseName;
    clearOpResult();
    // Sources it no longer takes, deleted when it was made ("Delete the sources" / "Delete tools"): no longer
    // consumed, they are objects again (else forgotten as ghosts nothing is made from).
    std::vector<qint64> released;
    {
        auto inputUids = [](const QJsonObject& remake) {
            std::set<qint64> uids;
            const QJsonObject inputs = remake["inputs"].toObject();
            for (auto it = inputs.begin(); it != inputs.end(); ++it)
                for (const QJsonValue& v : it.value().toArray()) uids.insert(v.toObject()["uid"].toInteger());
            return uids;
        };
        bool consumed = false;
        for (const QJsonValue& v : part->remake["values"].toArray()) {
            const QString name = v.toObject()["name"].toString();
            if ((name == "deleteSources" || name == "deleteTools") && v.toObject()["value"].toBool()) consumed = true;
        }
        if (consumed) {
            const std::set<qint64> now = inputUids(record.remake);
            for (qint64 uid : inputUids(part->remake))
                if (const Part* p = partByUid(uid); p && p->ghost && !now.count(uid)) released.push_back(uid);
        }
    }
    QStringList failed;
    for (qint64 uid : released) {
        QString why;
        if (!restoreGhost(partByUid(uid), why) && !why.isEmpty()) failed << why;
    }
    if (!failed.isEmpty()) showError("Not restored: " + failed.join("; "));
    if (!released.empty()) {
        refreshGhostTree();
        updateVisibility();
    }
    std::vector<qint64> parents = liveParents(record.inputs);
    QJsonArray changedRefs, madeRefs;
    std::vector<Part*> touched;
    QTreeWidgetItem* folder = itemFor(family.back()) ? itemFor(family.back())->parent() : nullptr;
    for (size_t k = 0; k < pieces.size(); ++k) {
        Part* target = k < family.size() ? family[k] : nullptr;
        const TopoDS_Shape shape = ownGeometry(pieces[k], target);
        if (!target) {  // a piece more: a new object like the others
            auto fresh = std::make_unique<Part>(*family.back());
            fresh->nullifyPresentations();
            fresh->id = 0;
            fresh->uid = 0;
            fresh->name = nextName(base);
            fresh->placement = gp_Trsf();
            fresh->setShape(shape);
            target = partOf(insertPart(std::move(fresh), folder));
            if (!target) continue;
            madeRefs.append(journalRef(target));
        } else {
            refreshGeometry(target, [target, shape, made, isPrimitive] {
                if (!made.mate.isEmpty()) target->mate = made.mate;
                if (isPrimitive) {
                    target->kind = made.kind;
                    target->params = made.params;
                    target->base = made.base;
                    target->placement = made.placement;
                    target->setShape(made.geometry);
                } else {
                    target->placement = gp_Trsf();
                    target->setShape(shape);
                }
            });
            changedRefs.append(journalRef(target));
        }
        target->stale = false;
        target->remakeError.clear();
        target->remake = r;
        if (myOpSeveral) target->remake["piece"] = int(k);
        target->parents.clear();
        for (qint64 uid : parents)
            if (uid != target->uid) target->parents.push_back(uid);
        touched.push_back(target);
    }
    if (family.size() > pieces.size()) {  // fewer pieces: the others go
        std::vector<Part*> extra(family.begin() + std::ptrdiff_t(pieces.size()), family.end());
        QJsonArray deletedRefs;
        for (const Part* d : extra) deletedRefs.append(journalRef(d));
        e["deleted"] = deletedRefs;
        removeParts(extra);
    }
    pruneGhosts();  // (its inputs may no longer be ghosts)
    e["changed"] = changedRefs;
    if (!madeRefs.isEmpty()) e["made"] = madeRefs;
    addJournal(e);
    updateVisibility();
    updateRemakeStyles();
    return touched;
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
    finishOperation(false);
    beginUndoGroup();
    setUpdatesEnabled(false);  // the panels opened and closed meanwhile: not drawn
    // The 3D views not drawn meanwhile either (each step of each operation made again redrew them: most of the
    // time), drawn once at the end.
    pauseViews();
    QJsonArray changed;
    struct Problem {
        qint64 uid, source;  // the object, the source in question (0: none known)
        QString why;
    };
    std::vector<Problem> problems;
    std::set<qint64> failed;  // what could not be made: its descendants wait, the others go on
    for (Part* p : order) {
        if (auto waiting = std::find_if(p->parents.begin(), p->parents.end(), [&](qint64 u) { return failed.count(u) > 0; });
            waiting != p->parents.end()) {
            failed.insert(p->uid);  // (stays out of date: made again once its parent is)
            const Part* parent = partByUid(*waiting);
            problems.push_back({p->uid, *waiting, "waits for " + (parent ? parent->name : QString("its parent"))});
            continue;
        }
        myRemakeBadSource = 0;
        TopoDS_Shape shape;
        QString error;
        if (p->kind == PrimKind::PartFile) {  // a Part: its file read again (headless: as it is)
            if (myHeadless) continue;
            if (!updatePartFile(p, error)) {
                p->remakeError = error;
                refreshGeometry(p, [] {});
                problems.push_back({p->uid, 0, error});
                failed.insert(p->uid);
                continue;
            }
            changed.append(journalRef(p));
            continue;
        }
        Part primitive;  // (a primitive: its parameters too)
        primitive.kind = PrimKind::Compound;
        if (p->remake["op"].toString() == "Sketch") {  // a sketch: from its sources, solved
            if (!remakeSketch(p, error)) {
                p->remakeError = error;
                refreshGeometry(p, [] {});
                problems.push_back({p->uid, myRemakeBadSource, error});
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
            problems.push_back({p->uid, 0, error});
            failed.insert(p->uid);
            continue;  // its descendants wait; the others are made
        }
        p->remake["inputs"] = myRemakeResolved;  // its sources as found this time
        applyRemade(p, shape, primitive);
        changed.append(journalRef(p));
        // Its parametric children are out of date now (those later in the order are made again below).
        markDescendantsStale({p->uid});
    }
    if (!changed.isEmpty()) addJournal({{"kind", "edit"}, {"title", "Update"}, {"changed", changed}});
    setUpdatesEnabled(true);
    updateRemakeStyles();
    updateVisibility();
    resumeViews();  // (drawn once, now)
    setModified(true);
    endUndoGroup();
    if (problems.empty()) {
        statusBar()->showMessage(QString("Updated: %1 object(s).").arg(changed.size()), 3000);
        return;
    }
    if (myHeadless) return;  // (--library-build: the caller reads the object's error)
    // The report: one row per object not made (why), a row clicked selects it (and the source in question).
    if (myUpdateReport) myUpdateReport->close();
    auto* dialog = new QDialog(this);
    myUpdateReport = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Update");
    auto* layout = new QVBoxLayout(dialog);
    layout->addWidget(new QLabel(QString("<b>%1 object(s) updated, %2 not made.</b>").arg(changed.size()).arg(problems.size())));
    auto* table = new QTableWidget(int(problems.size()), 3);
    table->setHorizontalHeaderLabels({"Object", "Problem", "Source"});
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    for (int r = 0; r < int(problems.size()); ++r) {
        const Problem& pr = problems[size_t(r)];
        const Part* obj = partByUid(pr.uid);
        const Part* src = pr.source ? partByUid(pr.source) : nullptr;
        auto* name = new QTableWidgetItem(obj ? obj->name : QString::number(pr.uid));
        name->setData(Qt::UserRole, pr.uid);
        name->setData(Qt::UserRole + 1, pr.source);
        table->setItem(r, 0, name);
        auto* why = new QTableWidgetItem(pr.why);
        why->setToolTip(pr.why);
        if (!pr.why.startsWith("waits for")) why->setForeground(QColor(200, 30, 30));
        table->setItem(r, 1, why);
        table->setItem(r, 2, new QTableWidgetItem(src ? src->name : QString()));
    }
    connect(table, &QTableWidget::itemSelectionChanged, this, [this, table] {
        Channel c;
        for (const QModelIndex& row : table->selectionModel()->selectedRows())
            for (int column : {0}) {
                const QTableWidgetItem* it = table->item(row.row(), column);
                for (int role : {int(Qt::UserRole), int(Qt::UserRole) + 1})
                    if (const Part* part = partByUid(it->data(role).toLongLong()))
                        if (std::find(c.parts.begin(), c.parts.end(), part->id) == c.parts.end()) c.parts.push_back(part->id);
            }
        restoreSelection(c);
        noteChange();
    });
    layout->addWidget(table);
    auto* close = new QPushButton("Close");
    connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    auto* row = new QHBoxLayout;
    row->addStretch();
    row->addWidget(close);
    layout->addLayout(row);
    dialog->resize(640, std::min(500, 120 + 30 * int(problems.size())));
    dialog->show();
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
        showError("Dissociate: select a parametric object and its parent.");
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
    if (refused.isEmpty()) statusBar()->showMessage(QString("Parametric now: %1 object(s).").arg(changed.size()), 3000);
    else showError("Not made parametric (not made by an operation, or before Cadeos kept it): " + refused.join(", "));
}

/// Whether a sketch refers to an object (its plane's source, its projected edges, its anchors' sources: {uid...}).
static bool sketchRefersTo(const QJsonValue& v, qint64 uid) {
    if (v.isArray()) {
        for (const QJsonValue& x : v.toArray())
            if (sketchRefersTo(x, uid)) return true;
        return false;
    }
    if (!v.isObject()) return false;
    const QJsonObject o = v.toObject();
    if (o.contains("uid") && o["uid"].toInteger() == uid) return true;
    for (auto it = o.begin(); it != o.end(); ++it)
        if ((it.value().isObject() || it.value().isArray()) && sketchRefersTo(it.value(), uid)) return true;
    return false;
}

/// Every object a sketch refers to (the uids in its plane's source, projected edges, anchors).
static void sketchUids(const QJsonValue& v, std::vector<qint64>& uids) {
    if (v.isArray()) {
        for (const QJsonValue& x : v.toArray()) sketchUids(x, uids);
    } else if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (o.contains("uid")) uids.push_back(o["uid"].toInteger());
        for (auto it = o.begin(); it != o.end(); ++it)
            if (it.value().isObject() || it.value().isArray()) sketchUids(it.value(), uids);
    }
}

bool MainWindow::isRemakeInput(qint64 uid) const {
    for (const auto& up : myParts) {
        if (up->uid == uid || !up->hasRemake()) continue;
        const QJsonObject inputs = up->remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (v.toObject()["uid"].toInteger() == uid) return true;
        // A parametric sketch: what it is made again from (its plane, projected edges, anchors).
        if (up->kind == PrimKind::Sketch && !up->sketch.isEmpty() && up.get() != mySketchEdited && sketchRefersTo(up->sketch, uid))
            return true;
    }
    // The sketch being drawn: its sources too (they stay, as ghosts, if deleted meanwhile).
    if (mySketching && sketchRefersTo(sketch::toJson(mySketch), uid)) return true;
    return false;
}

/// The ghosts nothing visible is made from any more are forgotten (really deleted).
void MainWindow::pruneGhosts() {
    std::set<qint64> needed;  // what objects (not ghosts) are made from, all the way up
    std::vector<qint64> todo;
    auto from = [&](const Part& p) {
        std::vector<qint64> uids(p.parents.begin(), p.parents.end());
        const QJsonObject inputs = p.remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray()) uids.push_back(v.toObject()["uid"].toInteger());
        if (p.kind == PrimKind::Sketch && !p.sketch.isEmpty()) sketchUids(p.sketch, uids);  // (its plane, projections...)
        for (qint64 u : uids)
            if (needed.insert(u).second) todo.push_back(u);
    };
    for (const auto& up : myParts)
        if (!up->ghost) from(*up);
    for (qint64 u : myInputsKept)  // the inputs of the operation being validated (its recipe comes after)
        if (needed.insert(u).second) todo.push_back(u);
    if (mySketching) {  // the sketch being drawn: what it refers to stays
        std::vector<qint64> uids;
        sketchUids(sketch::toJson(mySketch), uids);
        for (qint64 u : uids)
            if (needed.insert(u).second) todo.push_back(u);
    }
    while (!todo.empty()) {
        const qint64 u = todo.back();
        todo.pop_back();
        if (const Part* p = partByUid(u)) from(*p);
    }
    std::vector<qint64> forgotten;  // (uids: each found again, its item never used once deleted)
    for (const auto& up : myParts)
        if (up->ghost && !needed.count(up->uid)) forgotten.push_back(up->uid);
    {
        const QScopedValueRollback forgetting(myForgettingGhosts, true);
        for (qint64 uid : forgotten)
            if (Part* g = partByUid(uid))
                if (QTreeWidgetItem* it = itemFor(g)) removePartItem(it);
    }
    refreshGhostTree();
}

/// Older studies kept their ghosts apart (app data "ghosts"): they become ghost objects at the root.
void MainWindow::readGhosts(const QJsonArray& ghosts) {
    for (const QJsonValue& v : ghosts) {
        const QJsonObject o = v.toObject();
        auto g = std::make_unique<Part>();
        g->kind = PrimKind::Imported;  // (a plain shape)
        g->uid = o["uid"].toInteger();
        if (g->uid == 0 || partByUid(g->uid)) continue;
        g->name = o["name"].toString();
        for (const QJsonValue& p : o["parents"].toArray()) g->parents.push_back(p.toInteger());
        g->remake = o["remake"].toObject();
        std::istringstream brep(QByteArray::fromBase64(o["brep"].toString().toLatin1()).toStdString());
        BRep_Builder builder;
        TopoDS_Shape shape;
        BRepTools::Read(shape, brep, builder);
        g->setShape(shape);
        g->ghost = true;
        g->visible = false;
        insertPart(std::move(g), nullptr);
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
        error = "a source object is gone";
        return {};
    }
    myRemakeBadSource = uid;  // (the last source read: the one in question when the remake fails)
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
        if (edge.ShapeType() == TopAbs_VERTEX && e.type == sketch::Element::Type::Point) {  // a projected point
            e.a = sketch::toPlane(s, BRep_Tool::Pnt(TopoDS::Vertex(edge)));
            for (sketch::Constraint& c : s.constraints)
                if (c.first.element == int(i) && c.type == C::Anchor) c.target = e.a;
            continue;
        }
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
