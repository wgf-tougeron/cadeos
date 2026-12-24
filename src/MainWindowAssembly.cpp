// Assemblies: mates between parts (Part::mate) solved by moving the parts (their placements).

#include "Assembly.h"
#include "MainWindow.h"
#include "Viewer.h"

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <gp_Quaternion.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

#include <QStatusBar>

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
