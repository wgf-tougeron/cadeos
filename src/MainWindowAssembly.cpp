// Assemblies: mates between parts (Part::mate) solved by moving the parts (their placements).

#include "Assembly.h"
#include "MainWindow.h"
#include "Viewer.h"

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <gp_Quaternion.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

#include <QStatusBar>
#include <QTimer>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <AIS_InteractiveContext.hxx>
#include <V3d_View.hxx>
#include "OpPanel.h"
#include <AIS_Shape.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>
#include "Expression.h"
#include <set>

namespace {
/// A placement as 12 numbers (3 rows of 4) and back.
QJsonArray trsfToJson(const gp_Trsf& t) {
    QJsonArray a;
    for (int r = 1; r <= 3; ++r)
        for (int c = 1; c <= 4; ++c) a.append(t.Value(r, c));
    return a;
}
gp_Trsf trsfFromJson(const QJsonArray& a) {
    gp_Trsf t;
    if (a.size() == 12)
        t.SetValues(a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble(), a[4].toDouble(), a[5].toDouble(),
                    a[6].toDouble(), a[7].toDouble(), a[8].toDouble(), a[9].toDouble(), a[10].toDouble(), a[11].toDouble());
    return t;
}
}  // namespace

QJsonArray MainWindow::jointReference(const Part* a, const Part* b) const {
    return trsfToJson(a->placement.Inverted() * b->placement);
}

/// A part that never moves: fixed by a Fix part, or locked.
bool MainWindow::isGrounded(const Part* part) const {
    if (!part) return false;
    if (isLocked(part)) return true;
    for (const auto& up : myParts) {
        if (up->kind != PrimKind::Mate || up->ghost || up->mate["kind"].toString() != assembly::kindId(assembly::Kind::Fix)) continue;
        Part* fixed = nullptr;
        mateSubShape(up->mate["a"].toObject(), &fixed);
        if (fixed == part) return true;
    }
    return false;
}

TopoDS_Shape MainWindow::mateSubShape(const QJsonObject& ref, Part** owner) const {
    Part* part = partByUid(ref["uid"].toInteger());
    if (owner) *owner = part;
    if (!part || part->shape.IsNull()) return {};
    const int index = ref["index"].toInt(0);
    if (index <= 0) return part->shape;
    const TopTools_IndexedMapOfShape& map = subShapeMap(part, TopAbs_ShapeEnum(ref["type"].toInt()));
    return index <= map.Extent() ? map(index) : TopoDS_Shape();
}

bool MainWindow::solveMates(QString* report, const QJsonObject* extra, bool apply) {
    std::vector<QJsonObject> mates;
    for (const auto& up : myParts)
        if (up->kind == PrimKind::Mate && !up->ghost && !up->mate.isEmpty()) mates.push_back(up->mate);
    if (extra) mates.push_back(*extra);
    if (mates.empty()) {
        if (report) *report = "No mate in the study.";
        return true;
    }
    // The parts in them, their placements, the mates' geometry in each part's own coordinates.
    std::vector<Part*> parts;
    auto indexOf = [&](Part* p) {
        const auto it = std::find(parts.begin(), parts.end(), p);
        if (it != parts.end()) return int(it - parts.begin());
        parts.push_back(p);
        return int(parts.size()) - 1;
    };
    std::vector<assembly::Mate> solved;
    std::vector<double> weights;
    Bnd_Box box;
    for (const QJsonObject& m : mates) {
        assembly::Mate mate;
        if (!assembly::kindFromId(m["kind"].toString(), mate.kind)) continue;
        Part* a = nullptr;
        const TopoDS_Shape subA = mateSubShape(m["a"].toObject(), &a);
        if (!a) continue;
        mate.a = indexOf(a);
        // In the part's own coordinates: the placed sub-shape taken back by its placement.
        mate.ga = assembly::geomOf(subA.Moved(TopLoc_Location(a->placement.Inverted())));
        BRepBndLib::Add(a->shape, box);
        if (mate.kind != assembly::Kind::Fix) {
            Part* b = nullptr;
            const TopoDS_Shape subB = mateSubShape(m["b"].toObject(), &b);
            if (!b) continue;
            mate.b = indexOf(b);
            mate.gb = assembly::geomOf(subB.Moved(TopLoc_Location(b->placement.Inverted())));
            BRepBndLib::Add(b->shape, box);
        }
        mate.value = m["value"].toDouble();
        mate.flip = m["flip"].toBool();
        mate.rel = trsfFromJson(m["rel"].toArray());
        mate.hasRel = !m["rel"].toArray().isEmpty();
        solved.push_back(mate);
    }
    // The first part of each mate stays rather than the second (the one clicked first: the reference).
    weights.assign(parts.size(), 1.0);
    for (const assembly::Mate& m : solved)
        if (m.a >= 0) weights[size_t(m.a)] = std::min(weights[size_t(m.a)], 1e-3);
    for (const assembly::Mate& m : solved)
        if (m.b >= 0) weights[size_t(m.b)] = 1.0;
    std::vector<gp_Trsf> placements;
    std::vector<bool> fixed;
    for (Part* p : parts) {
        placements.push_back(p->placement);
        fixed.push_back(isLocked(p));  // (a locked part never moves)
    }
    // Nothing fixed (no Fix mate, nothing locked): the first part of the first mate is the ground (it stays).
    const bool anyFixed = std::any_of(fixed.begin(), fixed.end(), [](bool f) { return f; }) ||
                          std::any_of(solved.begin(), solved.end(), [](const assembly::Mate& m) { return m.kind == assembly::Kind::Fix; });
    if (!anyFixed && !solved.empty() && solved.front().a >= 0) fixed[size_t(solved.front().a)] = true;
    const double size = box.IsVoid() ? prim::baseSize() : std::sqrt(box.SquareExtent());
    const assembly::Result r = assembly::solve(placements, fixed, weights, solved, size);
    if (report) {
        *report = r.ok ? QString("The mates hold: %1 degree%2 of freedom left.").arg(r.freedom).arg(r.freedom == 1 ? "" : "s")
                       : r.message;
    }
    if (!apply || !r.ok) return r.ok;
    bool moved = false;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (r.moves[i].Form() == gp_Identity) continue;
        const gp_Trsf move = r.moves[i];
        Part* p = parts[i];
        const gp_Trsf before = p->placement;
        gp_Trsf after = move * before;
        if (after.TranslationPart().IsEqual(before.TranslationPart(), 1e-12) &&
            after.GetRotation().IsEqual(before.GetRotation()))
            continue;
        refreshGeometry(p, [p, after] {
            p->placement = after;
            p->updatePlacedShape();
        });
        moved = true;
    }
    if (moved) {
        updateVisibility();
        setModified(true);
    }
    return true;
}


// ---------------------------------------------------------------------------
// Drag assembly: a part dragged, the whole assembly solved at each move, shown in place
// ---------------------------------------------------------------------------

/// The mates solved from these placements (part id -> placement; the others: their own), the dragged part staying
/// where it is put as much as the mates let it (the others following); `placements` gets the result. False: they
/// do not hold (`placements` unchanged).
bool MainWindow::solveMatesFor(Part* dragged, std::map<int, gp_Trsf>& placements, QString* report,
                               const std::set<int>* pinned, const gp_Pnt* grabbed, const gp_Pnt* cursor) {
    std::vector<QJsonObject> mates;
    for (const auto& up : myParts)
        if (up->kind == PrimKind::Mate && !up->ghost && !up->mate.isEmpty()) mates.push_back(up->mate);
    std::vector<Part*> parts;
    auto indexOf = [&](Part* p) {
        const auto it = std::find(parts.begin(), parts.end(), p);
        if (it != parts.end()) return int(it - parts.begin());
        parts.push_back(p);
        return int(parts.size()) - 1;
    };
    std::vector<assembly::Mate> solved;
    Bnd_Box box;
    for (const QJsonObject& m : mates) {
        assembly::Mate mate;
        if (!assembly::kindFromId(m["kind"].toString(), mate.kind)) continue;
        Part* a = nullptr;
        const TopoDS_Shape subA = mateSubShape(m["a"].toObject(), &a);
        if (!a) continue;
        mate.a = indexOf(a);
        mate.ga = assembly::geomOf(subA.Moved(TopLoc_Location(a->placement.Inverted())));
        BRepBndLib::Add(a->shape, box);
        if (mate.kind != assembly::Kind::Fix) {
            Part* b = nullptr;
            const TopoDS_Shape subB = mateSubShape(m["b"].toObject(), &b);
            if (!b) continue;
            mate.b = indexOf(b);
            mate.gb = assembly::geomOf(subB.Moved(TopLoc_Location(b->placement.Inverted())));
            BRepBndLib::Add(b->shape, box);
        }
        mate.value = m["value"].toDouble();
        mate.flip = m["flip"].toBool();
        mate.rel = trsfFromJson(m["rel"].toArray());
        mate.hasRel = !m["rel"].toArray().isEmpty();
        solved.push_back(mate);
    }
    const auto draggedIt = std::find(parts.begin(), parts.end(), dragged);
    if (dragged && draggedIt == parts.end()) {  // in no mate: it goes where it is put (its point to the cursor)
        if (grabbed && cursor) {
            const gp_Trsf now = placements.count(dragged->id) ? placements[dragged->id] : dragged->placement;
            gp_Trsf move;
            move.SetTranslation(gp_Vec(grabbed->Transformed(now), *cursor));
            placements[dragged->id] = move * now;
        }
        if (report) *report = dragged->name + " has no mate: it moves freely.";
        return true;
    }
    std::vector<gp_Trsf> start;
    std::vector<bool> fixed;
    std::vector<double> weights;
    for (Part* p : parts) {
        const auto it = placements.find(p->id);
        start.push_back(it != placements.end() ? it->second : p->placement);
        fixed.push_back(isLocked(p) || (pinned && pinned->count(p->id)));
        weights.push_back(p == dragged && !grabbed ? 1e-6 : 1.0);  // (put there: it stays; pulled: as the others)
    }
    const bool anyFixed = std::any_of(fixed.begin(), fixed.end(), [](bool f) { return f; }) ||
                          std::any_of(solved.begin(), solved.end(), [](const assembly::Mate& m) { return m.kind == assembly::Kind::Fix; });
    if (parts.empty()) return true;  // (no mate: the pinned parts go where they are put)
    if (!anyFixed && !solved.empty() && solved.front().a >= 0 && parts[size_t(solved.front().a)] != dragged)
        fixed[size_t(solved.front().a)] = true;  // (the ground: the first mate's first part)
    const double size = box.IsVoid() ? prim::baseSize() : std::sqrt(box.SquareExtent());
    std::vector<gp_Trsf> previous;  // where each part is shown now (gears and racks link the motions from there)
    for (Part* p : parts) previous.push_back(myDragNow.count(p->id) ? myDragNow.at(p->id) : p->placement);
    assembly::Target pull;  // the dragged part's grabbed point pulled to the cursor (it slides, or turns if it cannot)
    if (dragged && grabbed && cursor) {
        pull.part = int(draggedIt - parts.begin());
        pull.local = *grabbed;
        pull.place = *cursor;
    }
    const assembly::Result r = assembly::solve(start, fixed, weights, solved, size, previous, pull.part >= 0 ? &pull : nullptr);
    if (report)
        *report = r.ok ? QString("The mates hold: %1 degree%2 of freedom left.").arg(r.freedom).arg(r.freedom == 1 ? "" : "s")
                       : r.message;
    if (!r.ok) return false;
    for (size_t i = 0; i < parts.size(); ++i) placements[parts[i]->id] = r.moves[i] * start[i];
    return true;
}

/// The parts drawn where they are now (display locations: nothing computed again), in every view.
void MainWindow::showDragPlacements() {
    const auto& ctx = myViewer->context();
    for (const auto& [id, now] : myDragNow) {
        Part* p = nullptr;
        for (const auto& up : myParts)
            if (up->id == id) p = up.get();
        if (!p) continue;
        const gp_Trsf delta = now * p->placement.Inverted();
        const bool still = delta.TranslationPart().Modulus() < 1e-12 && delta.GetRotation().IsEqual(gp_Quaternion());
        for (const Handle(AIS_Shape)& obj : allPresentations(p)) {
            if (obj.IsNull()) continue;
            if (still) ctx->ResetLocation(obj);
            else ctx->SetLocation(obj, TopLoc_Location(delta));
        }
    }
    for (Viewer* v : myViews) v->view()->Redraw();
}

bool MainWindow::handleAssemblyDrag(QObject* watched, QEvent* event) {
    if (watched != myViewer) return false;
    const auto pixelOf = [this](QMouseEvent* m) {
        const double r = myViewer->devicePixelRatioF();
        return QPoint(int(m->position().x() * r), int(m->position().y() * r));
    };
    auto onPlane = [this](const QPoint& pixel, gp_Pnt& at) {
        gp_Pnt o;
        gp_Dir d;
        if (!cursorRay(pixel, o, d)) return false;
        const double den = gp_Vec(d).Dot(gp_Vec(myDragNormal));
        if (std::abs(den) < 1e-12) return false;
        const double t = gp_Vec(o, myDragAnchor).Dot(gp_Vec(myDragNormal)) / den;
        at = o.Translated(gp_Vec(d) * t);
        return true;
    };
    switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* m = static_cast<QMouseEvent*>(event);
            if (m->button() != Qt::LeftButton) return false;  // (the view turns and pans as usual)
            const auto& ctx = myViewer->context();
            ctx->MoveTo(int(m->position().x() * myViewer->devicePixelRatioF()), int(m->position().y() * myViewer->devicePixelRatioF()),
                        myViewer->view(), Standard_False);
            Part* p = ctx->HasDetected() ? partOf(itemOf(ctx->DetectedInteractive())) : nullptr;
            ctx->ClearDetected(Standard_True);  // (no hover outline left behind where it was)
            if (!p || p->kind == PrimKind::Mate || isOriginPart(p)) return true;
            bool fix = isLocked(p);
            for (const auto& up : myParts)
                if (up->kind == PrimKind::Mate && !up->ghost && up->mate["kind"].toString() == assembly::kindId(assembly::Kind::Fix) &&
                    up->mate["a"].toObject()["uid"].toInteger() == p->uid)
                    fix = true;
            if (fix) {
                myDragReport = p->name + " is fixed (Fix mate or locked): it does not move.";
                myOpPanel->setResult(myDragReport);
                return true;
            }
            myDragPart = p->id;
            myDragHasLast = false;
            myDragFrom = myDragNow.count(p->id) ? myDragNow[p->id] : p->placement;
            Bnd_Box b;
            BRepBndLib::Add(p->shape.Moved(TopLoc_Location(myDragFrom * p->placement.Inverted())), b);
            Standard_Real x0, y0, z0, x1, y1, z1;
            b.Get(x0, y0, z0, x1, y1, z1);
            Standard_Real vx, vy, vz;
            myViewer->view()->Proj(vx, vy, vz);
            myDragNormal = gp_Dir(vx, vy, vz);
            myDragAnchor = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
            gp_Pnt at;
            if (onPlane(pixelOf(m), at)) myDragAnchor = at;
            return true;
        }
        case QEvent::MouseMove: {
            auto* m = static_cast<QMouseEvent*>(event);
            if (!myDragPart || !(m->buttons() & Qt::LeftButton)) return false;
            Part* p = nullptr;
            for (const auto& up : myParts)
                if (up->id == myDragPart) p = up.get();
            gp_Pnt at;
            if (!p || !onPlane(pixelOf(m), at)) return true;
            // Its grabbed point (in its own coordinates) pulled to the cursor: it slides where its mates let it,
            // turns where it can only turn.
            const gp_Pnt grabbed = myDragAnchor.Transformed(myDragFrom.Inverted());
            std::map<int, gp_Trsf> placements = myDragNow;
            if (!placements.count(p->id)) placements[p->id] = myDragFrom;
            QString report;
            const gp_Pnt pointBefore = grabbed.Transformed(placements[p->id]);
            if (solveMatesFor(p, placements, &report, nullptr, &grabbed, &at)) {
                // The cursor goes on, the part no longer follows: at its limit (said).
                const double cursorMoved = myDragLastCursor.Distance(at), partMoved = pointBefore.Distance(grabbed.Transformed(placements[p->id]));
                if (myDragHasLast && cursorMoved > 1e-9 && partMoved < 0.02 * cursorMoved)
                    report = p->name + " is at its limit (its joints hold it there).";
                for (const auto& [id, t] : placements)
                    if (!myDragStart.count(id))
                        for (const auto& up : myParts)
                            if (up->id == id) myDragStart[id] = up->placement;
                myDragNow = placements;
                showDragPlacements();
            }
            myDragReport = report;
            myOpPanel->setResult(report);
            myDragLastCursor = at;
            myDragHasLast = true;
            return true;
        }
        case QEvent::MouseButtonRelease:
            if (static_cast<QMouseEvent*>(event)->button() != Qt::LeftButton || !myDragPart) return false;
            myDragPart = 0;
            return true;
        default:
            return false;
    }
}

/// OK: the parts keep the placements they were dragged to (one step); Cancel / Esc: all back where they were.
void MainWindow::finishAssemblyDrag(bool accept) {
    const bool playing = myOp == Op::AssemblyPlay;
    if (myPlayTimer) myPlayTimer->stop();
    const std::map<int, gp_Trsf> moves = accept ? myDragNow : std::map<int, gp_Trsf>();
    const auto& ctx = myViewer->context();
    for (const auto& [id, now] : myDragNow)
        for (const auto& up : myParts)
            if (up->id == id)
                for (const Handle(AIS_Shape)& obj : allPresentations(up.get()))
                    if (!obj.IsNull()) ctx->ResetLocation(obj);
    myDragNow.clear();
    myDragStart.clear();
    myDragPart = 0;
    myDragReport.clear();
    {
        const QScopedValueRollback closing(myClosingDrag, true);
        finishOperation(false);  // (the panel closed)
    }
    QJsonArray changed;
    bool moved = false;
    for (const auto& [id, after] : moves)
        for (const auto& up : myParts) {
            Part* p = up.get();
            if (p->id != id) continue;
            if (after.TranslationPart().IsEqual(p->placement.TranslationPart(), 1e-12) && after.GetRotation().IsEqual(p->placement.GetRotation()))
                continue;
            refreshGeometry(p, [p, after] {
                p->placement = after;
                p->updatePlacedShape();
            });
            changed.append(journalRef(p));
            moved = true;
        }
    if (moved) {  // (journaled: the parts moved, by dragging or playing)
        addJournal({{"kind", "edit"}, {"title", playing ? "Play assembly" : "Drag assembly"}, {"changed", changed}});
        updateVisibility();
        setModified(true);
    }
    for (Viewer* v : myViews) v->view()->Redraw();
}


/// Play assembly: every active motor's part where its law puts it at time t (from where it is: time 0), the other
/// parts following their mates (from the previous instant: no jump to another solution).
bool MainWindow::solveMatesAt(double t, QString* report) {
    std::map<int, gp_Trsf> imposed;
    QStringList problems;
    int motors = 0;
    for (const auto& up : myParts) {
        if (up->kind != PrimKind::Mate || up->ghost) continue;
        const QString kind = up->mate["kind"].toString();
        if (kind != "motorRotation" && kind != "motorTranslation") continue;
        if (!up->mate["active"].toBool(true)) continue;
        Part* a = nullptr;
        Part* b = nullptr;
        mateSubShape(up->mate["a"].toObject(), &a);
        const TopoDS_Shape axis = mateSubShape(up->mate["b"].toObject(), &b);
        const assembly::Geom g = assembly::geomOf(axis);
        if (!a || g.type != assembly::Geom::Type::Axis) {
            problems << up->name + ": its part or its axis is gone";
            continue;
        }
        double v = 0;
        QString why;
        if (!expr::evaluate(up->mate["law"].toString(), [this, t](const QString& n, double& x) {
                if (n == "t") {
                    x = t;
                    return true;
                }
                return parameterValue(n, x);
            }, v, &why)) {
            problems << up->name + ": " + why;
            continue;
        }
        gp_Trsf m;
        if (kind == "motorRotation") m.SetRotation(gp_Ax1(g.p, g.d), v * M_PI / 180);
        else m.SetTranslation(gp_Vec(g.d) * v);
        const auto it = imposed.find(a->id);
        imposed[a->id] = m * (it != imposed.end() ? it->second : a->placement);
        ++motors;
    }
    if (motors == 0) {
        if (report) *report = problems.isEmpty() ? QString("No active motor (Assembly > Rotation / Translation motor).") : problems.join("; ");
        return false;
    }
    std::map<int, gp_Trsf> placements = myDragNow;
    std::set<int> pinned;
    for (const auto& [id, trsf] : imposed) {
        placements[id] = trsf;
        pinned.insert(id);
    }
    QString said;
    const bool ok = solveMatesFor(nullptr, placements, &said, &pinned);
    if (ok) {
        myDragNow = placements;
        showDragPlacements();
    }
    if (report)
        *report = QString("t = %1 s: ").arg(t, 0, 'g', 6) + (ok ? said : "the mates do not hold here (" + said + ")") +
                  (problems.isEmpty() ? QString() : " " + problems.join("; "));
    return ok;
}


void MainWindow::scheduleMateMarker() {
    if (myMateMarkerQueued) return;
    myMateMarkerQueued = true;
    QTimer::singleShot(0, this, [this] {
        myMateMarkerQueued = false;
        updateMateMarker();
    });
}

/// The selected mates and motors (and the one under the cursor in the tree): the faces, edges, vertices they hold,
/// in fluorescent yellow wireframe (hidden objects' too; above everything when the mate is in front), active view.
void MainWindow::updateMateMarker() {
    const auto& ctx = myViewer->context();
    if (!myMateMarker.IsNull()) {
        ctx->Remove(myMateMarker, Standard_False);
        myMateMarker.Nullify();
    }
    TopoDS_Compound held;
    BRep_Builder builder;
    builder.MakeCompound(held);
    bool any = false, front = false;
    std::vector<Part*> mates = selectedParts();
    if (Part* hovered = myHoveredMate ? partByUid(myHoveredMate) : nullptr) mates.push_back(hovered);
    for (const Part* p : mates) {
        if (p->kind != PrimKind::Mate || p->mate.isEmpty()) continue;
        front = front || p->front || p->lookIn(activeViewId()).front;  // (above all only when the mate is)
        for (const char* key : {"a", "b"}) {
            if (!p->mate.contains(key)) continue;
            const TopoDS_Shape s = mateSubShape(p->mate[key].toObject(), nullptr);
            if (s.IsNull()) continue;
            builder.Add(held, s);
            any = true;
        }
    }
    if (any) {
        const Quantity_Color fluo(0.85, 1.0, 0.0, Quantity_TOC_sRGB);
        myMateMarker = new AIS_Shape(held);
        myMateMarker->SetColor(fluo);
        myMateMarker->SetWidth(4.0);
        ctx->Display(myMateMarker, AIS_WireFrame, -1, Standard_False);  // (not selectable)
        ctx->SetZLayer(myMateMarker, front ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Top);
        myViewer->showOnlyHere(myMateMarker);
    }
    ctx->UpdateCurrentViewer();
}
