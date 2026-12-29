// Assemblies: mates between parts (Part::mate) solved by moving the parts (their placements).

#include "Log.h"
#include "Assembly.h"
#include "MainWindow.h"
#include "Viewer.h"

#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <gp_Lin.hxx>
#include <Bnd_Box.hxx>
#include <StdSelect_ViewerSelector3d.hxx>
#include <gp_Quaternion.hxx>
#include <optional>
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
/// Where it was (the solver's rounding aside: a part that did not move is not moved).
bool samePlacement(const gp_Trsf& a, const gp_Trsf& b) {
    if (a.TranslationPart().Subtracted(b.TranslationPart()).Modulus() > 1e-9 * prim::baseSize()) return false;
    gp_Vec axis;
    double angle = 0;
    (a.GetRotation() * b.GetRotation().Inverted()).GetVectorAndAngle(axis, angle);
    return std::min(std::abs(angle), std::abs(2 * M_PI - angle)) < 1e-9;
}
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

QJsonArray MainWindow::placementJson(const gp_Trsf& t) {
    return trsfToJson(t);
}

QJsonArray MainWindow::jointReference(const Part* a, const Part* b) const {
    return trsfToJson(a->placement.Inverted() * b->placement);
}

/// Some joint has values typed (driven).
bool MainWindow::anyDrivenJoint() const {
    return std::any_of(myParts.begin(), myParts.end(), [](const auto& up) {
        return up->kind == PrimKind::Mate && !up->ghost && !up->mate["drive"].toObject().isEmpty();
    });
}

/// A joint's value typed: a number or an expression of the parameters; false: free (empty, or of an empty parameter,
/// or wrong: `error` says why).
bool MainWindow::jointValue(const QString& text, double& value, QString* error) const {
    if (text.trimmed().isEmpty()) return false;
    QString why;
    if (expr::evaluate(text, [this](const QString& n, double& x) { return parameterValue(n, x); }, value, &why)) return true;
    const bool emptyParameter = std::any_of(myParameters.begin(), myParameters.end(), [&](const Parameter& p) {
        return p.empty && expr::namesIn(text).contains(p.name);
    });
    if (error && !emptyParameter) *error = why;
    return false;
}

/// One mate (or one piece of a joint) as the solver sees it: its kind, its geometry in its parts' own coordinates (the
/// placed sub-shapes taken back by the placements), its values; its parts `a` and `b` (b: none for Fix). False if it
/// cannot be read (a part gone).
bool MainWindow::readMate(const QJsonObject& m, assembly::Mate& mate, Part*& a, Part*& b) const {
    if (!assembly::kindFromId(m["kind"].toString(), mate.kind)) return false;
    if (mate.kind == assembly::Kind::Belt && !(mate.path = beltPath(m["path"].toObject()))) return false;
    a = nullptr;
    b = nullptr;
    const TopoDS_Shape subA = mateSubShape(m["a"].toObject(), &a);
    if (!a) return false;
    mate.ga = assembly::geomOf(subA.Moved(TopLoc_Location(a->placement.Inverted())));
    if (mate.kind != assembly::Kind::Fix) {
        const TopoDS_Shape subB = mateSubShape(m["b"].toObject(), &b);
        if (!b) return false;
        mate.gb = assembly::geomOf(subB.Moved(TopLoc_Location(b->placement.Inverted())));
    }
    mate.value = m["value"].toDouble();
    mate.flip = m["flip"].toBool();
    mate.rel = trsfFromJson(m["rel"].toArray());
    mate.hasRel = !m["rel"].toArray().isEmpty();
    const QJsonArray c = m["c"].toArray(), v = m["v"].toArray();
    if (c.size() == 3) mate.c = gp_Pnt(c[0].toDouble(), c[1].toDouble(), c[2].toDouble());
    if (v.size() == 3 && gp_Vec(v[0].toDouble(), v[1].toDouble(), v[2].toDouble()).Magnitude() > 1e-12)
        mate.v = gp_Dir(v[0].toDouble(), v[1].toDouble(), v[2].toDouble());
    // Its values typed (driven); empty, or of an empty parameter: free.
    const QJsonObject drive = m["drive"].toObject();
    for (auto [key, value, scale] : {std::tuple{"angle", &mate.driveAngle, M_PI / 180}, std::tuple{"slide", &mate.driveSlide, 1.0},
                                     std::tuple{"u", &mate.driveU, 1.0}, std::tuple{"v", &mate.driveV, 1.0}})
        if (double x = 0; jointValue(drive[key].toString(), x)) *value = x * scale;
    return true;
}

/// The study's mates as the solver sees them: the parts in them, each mate's geometry in its part's own coordinates
/// (the placed sub-shape taken back by the placement), their box. `extra`: one more (being made); `couplings`: the
/// Gear and Rack mates too (they link motions, not positions).
void MainWindow::readMates(const QJsonObject* extra, bool couplings, std::vector<Part*>& parts,
                           std::vector<assembly::Mate>& solved, Bnd_Box& box) const {
    std::vector<QJsonObject> mates;
    for (const auto& up : myParts)
        if (up->kind == PrimKind::Mate && !up->ghost && !up->mate.isEmpty() && !(extra && up->uid == myRemakeEdited))
            for (const QJsonObject& m : matePieces(up->mate)) mates.push_back(m);  // (the one edited: as it is made now)
    if (extra)
        for (const QJsonObject& m : matePieces(*extra)) mates.push_back(m);
    auto indexOf = [&](Part* p) {  // (its box added once)
        const auto it = std::find(parts.begin(), parts.end(), p);
        if (it != parts.end()) return int(it - parts.begin());
        parts.push_back(p);
        BRepBndLib::Add(p->shape, box);
        return int(parts.size()) - 1;
    };
    for (const QJsonObject& m : mates) {
        assembly::Mate mate;
        Part* a = nullptr;
        Part* b = nullptr;
        if (!readMate(m, mate, a, b)) continue;
        if (!couplings && (mate.kind == assembly::Kind::Gear || mate.kind == assembly::Kind::Rack ||
                           mate.kind == assembly::Kind::Belt))
            continue;
        mate.a = indexOf(a);
        if (b) mate.b = indexOf(b);
        solved.push_back(mate);
    }
    // The couplings' parts: the part each one turns on (its revolute, cylindrical, helical or slider joint's other part).
    auto turnsOn = [&](int part) {
        using K = assembly::Kind;
        for (const assembly::Mate& j : solved) {
            if (j.kind != K::Revolute && j.kind != K::Cylindrical && j.kind != K::Helical && j.kind != K::Slider) continue;
            if (j.b == part && j.a >= 0) return j.a;
            if (j.a == part && j.b >= 0) return j.b;
        }
        return -1;
    };
    for (assembly::Mate& m : solved)
        if (m.kind == assembly::Kind::Gear || m.kind == assembly::Kind::Rack || m.kind == assembly::Kind::Belt) {
            m.refA = turnsOn(m.a);
            m.refB = turnsOn(m.b);
        }
}

/// Touch: the part of `shape` moved along its only freedom (its revolute or slider joint; gear and rack mates left out:
/// they link motions, so a part can be set in phase with its gear) until `shape` touches `target`, by the smallest
/// motion one way or the other (conservative advancement: each step at most what the distance left allows, so no
/// contact is jumped over). Shown there (OK: it stays); false and why if it cannot.
bool MainWindow::updateTouch(const TopoDS_Shape& shape, const TopoDS_Shape& target, QString& said) {
    // Back where it was (the last trial shown).
    for (auto& [id, now] : myDragNow)
        for (const auto& up : myParts)
            if (up->id == id) now = up->placement;
    showDragPlacements();
    myDragNow.clear();
    if (shape.IsNull()) {
        said = "Click the shape of the part to move.";
        return false;
    }
    if (target.IsNull()) {
        said = "Click the shape it must touch.";
        return false;
    }
    int i = 0;
    Part* part = wholePartOf(shape);
    if (!part) part = subShapeOwner(shape, i);
    Part* other = wholePartOf(target);
    if (!other) other = subShapeOwner(target, i);
    if (!part || !other) {
        said = "Both must be of objects.";
        return false;
    }
    if (part == other) {
        said = "The target: of another part.";
        return false;
    }
    // Its freedom, the others held (the gear and rack mates left out): one, and that of a revolute or slider joint.
    std::vector<Part*> parts;
    std::vector<assembly::Mate> solved;
    Bnd_Box box;
    readMates(nullptr, false, parts, solved, box);
    const auto at = std::find(parts.begin(), parts.end(), part);
    if (at == parts.end()) {
        said = part->name + " is in no joint.";
        return false;
    }
    std::vector<gp_Trsf> placements;
    std::vector<bool> fixed;
    for (Part* p : parts) {
        placements.push_back(p->placement);
        fixed.push_back(p != part);
    }
    BRepBndLib::Add(other->shape, box);
    const double size = box.IsVoid() ? prim::baseSize() : std::sqrt(box.SquareExtent());
    const assembly::Result r = assembly::solve(placements, fixed, std::vector<double>(parts.size(), 1.0), solved, size);
    if (!r.ok) {
        said = r.message;
        return false;
    }
    if (r.freedom != 1) {
        said = QString("%1 must have one degree of freedom (it has %2).").arg(part->name).arg(r.freedom);
        return false;
    }
    bool turning = false;
    assembly::Geom axis;
    for (const auto& up : myParts) {
        if (up->kind != PrimKind::Mate || up->ghost) continue;
        const QString kind = up->mate["kind"].toString();
        const bool revolute = kind == assembly::kindId(assembly::Kind::Revolute);
        if (!revolute && kind != assembly::kindId(assembly::Kind::Slider)) continue;
        for (const QJsonObject& m : matePieces(up->mate)) {
            Part* a = nullptr;
            Part* b = nullptr;
            const TopoDS_Shape ref = mateSubShape(m["a"].toObject(), &a);
            mateSubShape(m["b"].toObject(), &b);
            if (a != part && b != part) continue;
            axis = assembly::geomOf(ref);  // (placed: where it is now)
            if (axis.type == assembly::Geom::Type::Axis) turning = revolute;
            break;
        }
        if (axis.type == assembly::Geom::Type::Axis) break;
    }
    if (axis.type != assembly::Geom::Type::Axis) {
        said = part->name + ": its freedom is not that of a revolute or slider joint.";
        return false;
    }
    auto motion = [&](double s) {
        gp_Trsf t;
        if (turning) t.SetRotation(gp_Ax1(axis.p, axis.d), s);
        else t.SetTranslation(gp_Vec(axis.d) * s);
        return t;
    };
    auto distance = [&](double s) {
        BRepExtrema_DistShapeShape d(shape.Moved(TopLoc_Location(motion(s))), target);
        return d.IsDone() ? d.Value() : -1.0;
    };
    const double tolerance = size * 1e-7;
    const double start = distance(0);
    if (start < 0) {
        said = "The distance between them cannot be computed.";
        return false;
    }
    if (start <= tolerance) {
        said = "They already touch (or overlap).";
        return false;
    }
    // How fast a point of the shape can move (per radian, or per length unit): its farthest point from the axis.
    double speed = 1;
    if (turning) {
        Bnd_Box b;
        BRepBndLib::Add(shape, b);
        double x0, y0, z0, x1, y1, z1;
        b.Get(x0, y0, z0, x1, y1, z1);
        speed = 1e-12;
        for (double x : {x0, x1})
            for (double y : {y0, y1})
                for (double z : {z0, z1})
                    speed = std::max(speed, gp_Lin(axis.p, axis.d).Distance(gp_Pnt(x, y, z)));
    }
    const double limit = turning ? 2 * M_PI : 2 * size;
    auto advance = [&](double way, double& reached) {
        double s = 0, d = start;
        for (int k = 0; k < 4000 && std::abs(s) < limit; ++k) {
            s += way * std::max(d / speed, tolerance / speed);
            d = distance(s);
            if (d < 0) return false;
            if (d <= tolerance) {
                reached = s;
                return true;
            }
        }
        return false;
    };
    double plus = 0, minus = 0;
    const bool up = advance(1, plus), down = advance(-1, minus);
    if (!up && !down) {
        said = "They never touch along its motion.";
        return false;
    }
    const double s = !down || (up && plus <= -minus) ? plus : minus;
    myDragNow[part->id] = motion(s) * part->placement;
    showDragPlacements();
    said = turning ? QString("%1 turns %2\u00b0.").arg(part->name).arg(s * 180 / M_PI, 0, 'f', 4)
                   : QString("%1 slides %2.").arg(part->name).arg(s, 0, 'f', 4);
    return true;
}

/// A belt's path, sampled once for each geometry (the solver reads it at every step of a drag).
std::shared_ptr<const assembly::Path> MainWindow::beltPath(const QJsonObject& ref, QString* why) const {
    Part* owner = nullptr;
    const TopoDS_Shape shape = mateSubShape(ref, &owner);
    if (!owner || shape.IsNull()) {
        if (why) *why = "The path is gone.";
        return nullptr;
    }
    const QString key = QString("%1:%2:%3").arg(owner->uid).arg(owner->geomKey).arg(ref["index"].toInt());
    if (const auto it = myPaths.find(key); it != myPaths.end()) return it->second;
    auto path = assembly::pathOf(shape, why);
    if (path) myPaths[key] = path;
    return path;
}

/// A mate's pieces: itself for its first part, then one for each more part ("more": a joint, a belt or Fix on several
/// parts: each one's part and what it keeps, the rest shared).
std::vector<QJsonObject> MainWindow::matePieces(const QJsonObject& mate) {
    std::vector<QJsonObject> out{mate};
    out.front().remove("more");
    for (const QJsonValue& v : mate["more"].toArray()) {
        QJsonObject m = out.front();
        const QJsonObject piece = v.toObject();
        for (auto it = piece.begin(); it != piece.end(); ++it) m[it.key()] = it.value();
        out.push_back(m);
    }
    return out;
}

QJsonObject subShapeSignature(const TopoDS_Shape& s);  // (MainWindowParametric.cpp)

/// A part split into pieces (To folder: the pieces share its sub-shapes, their geometry placed, no placement of their
/// own): the mates on it go onto the pieces (the one holding each sub-shape; the whole part: the first piece), what
/// they keep in its coordinates taken through its placement; their recipes too (Edit, Update). True if any did.
bool MainWindow::repointMates(const Part* from, const std::vector<Part*>& pieces) {
    if (pieces.empty()) return false;
    const gp_Trsf P = from->placement;
    const gp_Trsf Pi = P.Inverted();
    bool any = false;
    auto onto = [&](const QJsonObject& ref, TopoDS_Shape& sub) -> Part* {  // the piece holding what ref names
        sub = mateSubShape(ref, nullptr);
        if (ref["index"].toInt(0) <= 0 || sub.IsNull()) return pieces.front();
        for (Part* piece : pieces)
            if (subShapeMap(piece, sub.ShapeType()).Contains(sub)) return piece;
        return pieces.front();
    };
    auto point = [](const QJsonValue& v, const gp_Trsf& t) {
        const QJsonArray a = v.toArray();
        if (a.size() != 3) return v;
        const gp_Pnt p = gp_Pnt(a[0].toDouble(), a[1].toDouble(), a[2].toDouble()).Transformed(t);
        return QJsonValue(QJsonArray{p.X(), p.Y(), p.Z()});
    };
    auto direction = [](const QJsonValue& v, const gp_Trsf& t) {
        const QJsonArray a = v.toArray();
        if (a.size() != 3) return v;
        const gp_Vec d = gp_Vec(a[0].toDouble(), a[1].toDouble(), a[2].toDouble()).Transformed(t);
        return QJsonValue(QJsonArray{d.X(), d.Y(), d.Z()});
    };
    for (const auto& up : myParts) {
        if (up->kind != PrimKind::Mate || up->ghost || up->mate.isEmpty()) continue;
        QJsonObject mate = up->mate;
        const bool belt = mate["kind"].toString() == assembly::kindId(assembly::Kind::Belt);
        const bool aFrom = mate["a"].toObject()["uid"].toInteger() == from->uid;
        std::set<qint64> used;
        bool changed = false;
        // One piece's own data: its part (b), what it keeps (rel, c, v) from either side's placement.
        auto piece = [&](QJsonObject& m, bool top) {
            TopoDS_Shape sub;
            if (top)
                for (const char* key : {"a", "path"})
                    if (m.contains(key) && m[key].toObject()["uid"].toInteger() == from->uid) {
                        Part* to = onto(m[key].toObject(), sub);
                        m[key] = shapeRef(to, m[key].toObject()["index"].toInt(0) > 0 ? sub : to->shape);
                        used.insert(to->uid);
                        changed = true;
                    }
            const bool bFrom = m.contains("b") && m["b"].toObject()["uid"].toInteger() == from->uid;
            if (bFrom) {
                Part* to = onto(m["b"].toObject(), sub);
                m["b"] = shapeRef(to, m["b"].toObject()["index"].toInt(0) > 0 ? sub : to->shape);
                used.insert(to->uid);
                changed = true;
            }
            if (m.contains("rel")) {  // joints: a^-1 b; belts: frame^-1 b
                gp_Trsf rel = trsfFromJson(m["rel"].toArray());
                if (aFrom && !belt) rel = P * rel;
                if (bFrom) rel = rel * Pi;
                m["rel"] = trsfToJson(rel);
            }
            if (aFrom && !belt) {  // (in a's coordinates)
                if (m.contains("c")) m["c"] = point(m["c"], P);
                if (m.contains("v")) m["v"] = direction(m["v"], P);
            }
            if (bFrom && belt && m.contains("c")) m["c"] = point(m["c"], P);  // (in b's coordinates)
        };
        piece(mate, true);
        if (mate.contains("more")) {
            QJsonArray more = mate["more"].toArray();
            for (int i = 0; i < more.size(); ++i) {
                QJsonObject m = more[i].toObject();
                piece(m, false);
                more[i] = m;
            }
            mate["more"] = more;
        }
        if (!changed) continue;
        any = true;
        up->mate = mate;
        // Its recipe's inputs and its parents: the pieces now.
        QJsonObject inputs = up->remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it) {
            QJsonArray refs = it.value().toArray();
            for (int i = 0; i < refs.size(); ++i) {
                const QJsonObject r = refs[i].toObject();
                if (r["uid"].toInteger() != from->uid) continue;
                TopoDS_Shape sub;
                Part* to = onto(r, sub);
                QJsonObject now{{"uid", to->uid}};
                if (r["index"].toInt(0) > 0 && !sub.IsNull()) {
                    const TopTools_IndexedMapOfShape& map = subShapeMap(to, sub.ShapeType());
                    now = QJsonObject{{"uid", to->uid}, {"type", int(sub.ShapeType())}, {"index", map.FindIndex(sub)},
                                      {"sig", subShapeSignature(sub)}, {"n", map.Extent()}};
                }
                refs[i] = now;
                used.insert(to->uid);
            }
            inputs[it.key()] = refs;
        }
        if (!inputs.isEmpty()) up->remake["inputs"] = inputs;
        std::vector<qint64> parents;
        for (qint64 u : up->parents)
            if (u != from->uid) parents.push_back(u);
        for (qint64 u : used)
            if (std::find(parents.begin(), parents.end(), u) == parents.end()) parents.push_back(u);
        up->parents = parents;
    }
    return any;
}

/// A part that never moves: fixed by a Fix part, or locked.
/// A Part's base (its pieces fixed in its study) stays where the Part was put, unless a mate of this study holds one
/// of its pieces (then it moves with what holds it).
bool MainWindow::partBaseHeld(const Part* piece) const {
    if (!piece || !piece->link["base"].toBool()) return false;
    const Part* owner = partFileOf(piece);
    if (!owner) return false;
    for (const auto& up : myParts) {
        if (up->kind != PrimKind::Mate || up->ghost || isPartPiece(up.get())) continue;
        for (const QJsonObject& m : matePieces(up->mate))
            for (const char* key : {"a", "b"})
                if (const Part* q = partByUid(m[key].toObject()["uid"].toInteger()); q && (q == owner || partFileOf(q) == owner))
                    return false;
    }
    return true;
}

bool MainWindow::isGrounded(const Part* part) const {
    if (!part) return false;
    if (isLocked(part)) return true;
    for (const auto& up : myParts) {
        if (up->kind != PrimKind::Mate || up->ghost || up->mate["kind"].toString() != assembly::kindId(assembly::Kind::Fix)) continue;
        for (const QJsonObject& m : matePieces(up->mate)) {
            Part* fixed = nullptr;
            mateSubShape(m["a"].toObject(), &fixed);
            if (fixed == part) return true;
        }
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
    std::vector<Part*> parts;
    std::vector<assembly::Mate> solved;
    std::vector<double> weights;
    Bnd_Box box;
    readMates(extra, true, parts, solved, box);
    if (solved.empty()) {
        if (report) *report = "No mate in the study.";
        return true;
    }
    // The first part of each mate stays rather than the second (the one clicked first: the reference).
    weights.assign(parts.size(), 1.0);
    for (const assembly::Mate& m : solved)
        if (m.a >= 0) weights[size_t(m.a)] = std::min(weights[size_t(m.a)], 1e-3);
    for (const assembly::Mate& m : solved)
        if (m.b >= 0) weights[size_t(m.b)] = 1.0;
    for (size_t i = 0; i < parts.size(); ++i)  // a Part's base (fixed in its study) stays rather than its other pieces
        if (parts[i]->link["base"].toBool()) weights[i] = 1e-6;
    std::vector<gp_Trsf> placements;
    std::vector<bool> fixed;
    for (Part* p : parts) {
        placements.push_back(p->placement);
        fixed.push_back(isLocked(p) || partBaseHeld(p));  // (a locked part never moves)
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
    std::set<qint64> moved;
    QJsonArray changed;
    for (size_t i = 0; i < parts.size(); ++i) {
        Part* p = parts[i];
        const gp_Trsf after = assembly::rigid(r.moves[i] * p->placement);
        if (samePlacement(after, p->placement)) continue;
        refreshGeometry(p, [p, after] {
            p->placement = after;
            p->updatePlacedShape();
        });
        moved.insert(p->uid);
        changed.append(journalRef(p));
    }
    if (moved.empty()) return true;
    addJournal({{"kind", "edit"}, {"title", "Solve assembly"}, {"changed", changed}});
    // What is made from the parts moved: out of date; the Live objects among it made again at once.
    markDescendantsStale(moved);
    std::vector<Part*> live;
    for (const auto& up : myParts)
        if (up->live && up->stale && up->hasRemake() && !up->ghost) live.push_back(up.get());
    if (!live.empty()) remakeInOrder(live);
    updateVisibility();
    setModified(true);
    return true;
}


// ---------------------------------------------------------------------------
// Drag assembly: a part dragged, the whole assembly solved at each move, shown in place
// ---------------------------------------------------------------------------

/// The mates solved from these placements (part id -> placement; the others: their own), the dragged part staying
/// where it is put as much as the mates let it (the others following); `placements` gets the result. False: they
/// do not hold (`placements` unchanged).
struct DragMates {
    std::vector<Part*> parts;
    std::vector<assembly::Mate> mates;
    Bnd_Box box;
};

bool MainWindow::solveMatesFor(Part* dragged, std::map<int, gp_Trsf>& placements, QString* report,
                               const std::set<int>* pinned, const gp_Pnt* grabbed, const gp_Pnt* cursor, const gp_Dir* sight) {
    std::vector<Part*> parts;
    std::vector<assembly::Mate> solved;
    Bnd_Box box;
    if (myDragMates) {
        parts = myDragMates->parts;
        solved = myDragMates->mates;
        box = myDragMates->box;
    } else {
        readMates(nullptr, true, parts, solved, box);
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
    // Only these parts (by their index) solved, the mates among them.
    const auto keepOnly = [&](const std::vector<int>& order) {
        std::vector<int> keep(parts.size(), -1);
        for (int k = 0; k < int(order.size()); ++k) keep[size_t(order[size_t(k)])] = k;
        std::vector<Part*> p2;
        std::vector<gp_Trsf> s2;
        std::vector<bool> f2;
        std::vector<double> w2;
        for (int i : order) {
            p2.push_back(parts[size_t(i)]);
            s2.push_back(start[size_t(i)]);
            f2.push_back(fixed[size_t(i)]);
            w2.push_back(weights[size_t(i)]);
        }
        std::vector<assembly::Mate> m2;
        for (assembly::Mate m : solved) {
            bool inside = true;
            for (int* i : {&m.a, &m.b, &m.refA, &m.refB})
                if (*i >= 0) {
                    if (*i >= int(parts.size()) || keep[size_t(*i)] < 0) inside = false;
                    else *i = keep[size_t(*i)];
                }
            if (inside) m2.push_back(m);
        }
        parts = std::move(p2);
        start = std::move(s2);
        fixed = std::move(f2);
        weights = std::move(w2);
        solved = std::move(m2);
    };
    for (Part* p : parts) {
        const auto it = placements.find(p->id);
        start.push_back(it != placements.end() ? it->second : p->placement);
        fixed.push_back(isLocked(p) || (pinned && pinned->count(p->id)) || (p != dragged && partBaseHeld(p)));
        // (put there: it stays; pulled: as the others; a Part's base, fixed in its study: it stays rather than its
        // other pieces)
        weights.push_back((p == dragged && !grabbed) || (p != dragged && p->link["base"].toBool()) ? 1e-6 : 1.0);
    }
    // Only what the dragged part can move: the parts joined to it through mates, a fixed part ending the chain (the
    // brake lever of a bicycle: the lever and its brake arms, not the 345 other objects; each move solved again).
    if (dragged) {
        const int from = int(draggedIt - parts.begin());
        std::vector<std::vector<int>> linked(parts.size());
        for (const assembly::Mate& m : solved) {
            std::vector<int> ends;
            for (int i : {m.a, m.b, m.refA, m.refB})
                if (i >= 0 && i < int(parts.size())) ends.push_back(i);
            for (int i : ends)
                for (int j : ends)
                    if (i != j) linked[size_t(i)].push_back(j);
        }
        std::vector<bool> holds = fixed;  // (fixed, or held by a Fix mate)
        for (const assembly::Mate& m : solved)
            if (m.kind == assembly::Kind::Fix && m.a >= 0 && m.a < int(parts.size())) holds[size_t(m.a)] = true;
        std::vector<int> keep(parts.size(), -1);  // (reached: its place in the order)
        std::vector<int> order{from}, todo{from};
        keep[size_t(from)] = 0;
        while (!todo.empty()) {
            const int i = todo.back();
            todo.pop_back();
            if (holds[size_t(i)] && i != from) continue;  // (it holds the rest: nothing beyond it moves)
            for (int j : linked[size_t(i)])
                if (keep[size_t(j)] < 0) {
                    keep[size_t(j)] = int(order.size());
                    order.push_back(j);
                    todo.push_back(j);
                }
        }
        if (order.size() < parts.size()) keepOnly(order);
    }
    // A part held by one Rigid joint (as it holds now) and in no other mate (a cable's point on a handlebar): out of
    // the solve, it follows the part holding it (several such parts: not 6 unknowns each).
    std::vector<std::pair<Part*, Part*>> followers;  // (it, the part it follows), the held ones last
    for (bool again = true; again;) {
        again = false;
        std::vector<int> uses(parts.size(), 0);
        for (const assembly::Mate& m : solved)
            for (int i : {m.a, m.b, m.refA, m.refB})
                if (i >= 0 && i < int(parts.size())) ++uses[size_t(i)];
        for (const assembly::Mate& m : solved) {
            if (m.kind != assembly::Kind::Rigid || !m.hasRel || m.a < 0 || m.b < 0 || m.a == m.b ||
                m.a >= int(parts.size()) || m.b >= int(parts.size()) ||
                !samePlacement(start[size_t(m.a)].Inverted() * start[size_t(m.b)], m.rel))
                continue;
            for (const auto& [it, by] : {std::pair{m.b, m.a}, std::pair{m.a, m.b}}) {
                if (uses[size_t(it)] != 1 || fixed[size_t(it)] || parts[size_t(it)] == dragged) continue;
                followers.emplace_back(parts[size_t(it)], parts[size_t(by)]);
                std::vector<int> order;
                for (int i = 0; i < int(parts.size()); ++i)
                    if (i != it) order.push_back(i);
                keepOnly(order);
                again = true;
                break;
            }
            if (again) break;
        }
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
        pull.part = int(std::find(parts.begin(), parts.end(), dragged) - parts.begin());
        pull.local = *grabbed;
        pull.place = *cursor;
        if (sight) pull.sight = gp_Vec(*sight);
    }
    const assembly::Result r = assembly::solve(start, fixed, weights, solved, size, previous, pull.part >= 0 ? &pull : nullptr);
    if (report)
        *report = r.ok ? QString("The mates hold: %1 degree%2 of freedom left.").arg(r.freedom).arg(r.freedom == 1 ? "" : "s")
                       : r.message;
    if (!r.ok) return false;
    std::map<int, gp_Trsf> moves;  // (each part's motion: its followers' too)
    for (size_t i = 0; i < parts.size(); ++i) {
        placements[parts[i]->id] = assembly::rigid(r.moves[i] * start[i]);
        moves[parts[i]->id] = r.moves[i];
    }
    for (auto it = followers.rbegin(); it != followers.rend(); ++it) {  // (the holders first)
        const auto [follower, by] = *it;
        const gp_Trsf move = moves.count(by->id) ? moves[by->id] : gp_Trsf();
        const auto was = placements.find(follower->id);
        placements[follower->id] = assembly::rigid(move * (was != placements.end() ? was->second : follower->placement));
        moves[follower->id] = move;
    }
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
            if (obj.IsNull() || !ctx->IsDisplayed(obj)) continue;  // (moved only where drawn: a chain has hundreds)
            const gp_Trsf& was = obj->LocalTransformation();
            if (still ? was.Form() == gp_Identity
                      : was.TranslationPart().IsEqual(delta.TranslationPart(), 1e-12) && was.GetRotation().IsEqual(delta.GetRotation()))
                continue;
            if (still) ctx->ResetLocation(obj);
            else ctx->SetLocation(obj, TopLoc_Location(delta));
        }
    }
    for (Viewer* v : myViews) v->view()->Redraw();
}

/// The Live objects made from parts that moved (or from Live objects made from them): made again from where the
/// parts are now, oldest first, and shown in place of their own shapes (OK keeps them, Cancel drops them).
QString MainWindow::remakeLive() {
    DLOG_SLOW("MainWindow::remakeLive");
    std::set<qint64> moved;
    std::map<Part*, TopoDS_Shape> kept;  // the shapes lent meanwhile (back after)
    for (const auto& [id, now] : myDragNow)
        for (const auto& up : myParts)
            if (up->id == id && !samePlacement(now, up->placement)) {
                moved.insert(up->uid);
                kept[up.get()] = up->shape;
                up->shape = up->geometry.Moved(TopLoc_Location(now));
            }
    // Which Live objects follow (a parent moved, or is a Live object that follows), in an order where parents come first.
    std::map<qint64, bool> follows;
    std::vector<Part*> order;
    std::function<bool(Part*)> visit = [&](Part* p) -> bool {
        if (const auto it = follows.find(p->uid); it != follows.end()) return it->second;
        follows[p->uid] = false;  // (a loop: no)
        bool any = false;
        for (qint64 uid : p->parents) {
            if (moved.count(uid)) any = true;
            else if (Part* q = partByUid(uid); q && q->live && q->hasRemake() && !q->ghost && !myDragNow.count(q->id) && visit(q)) any = true;
        }
        follows[p->uid] = any;
        if (any) order.push_back(p);
        return any;
    };
    for (const auto& up : myParts)
        if (up->live && up->hasRemake() && !up->ghost && !myDragNow.count(up->id)) visit(up.get());
    QStringList problems;
    std::set<qint64> made;
    if (!order.empty()) {  // (the panels opened and closed meanwhile, the views: not drawn)
        setUpdatesEnabled(false);
        pauseViews();
    }
    for (Part* p : order) {
        LiveMade m;
        m.primitive.kind = PrimKind::Compound;
        QString error;
        const QScopedValueRollback noRemakeInputs(myRemakeResolved, QJsonObject());
        DLOG_SLOW("MainWindow::remakeLive (one)");
        if (!remakeAside(p, m.made, error, &m.primitive)) {
            problems << p->name + ": " + error;
            continue;  // (its last shape stays shown)
        }
        m.inputs = myRemakeResolved;
        m.shape = m.primitive.geometry.IsNull() ? m.made : m.primitive.geometry.Moved(TopLoc_Location(m.primitive.placement));
        kept.emplace(p, p->shape);  // (the first lent only: its own)
        p->shape = m.shape;         // (what follows it is made from this)
        myLive[p->uid] = m;
        made.insert(p->uid);
    }
    for (const auto& [p, shape] : kept) p->shape = shape;
    // Shown in place of theirs (the presentations' shapes only: nothing of the object changes until OK).
    const auto& ctx = myViewer->context();
    for (const qint64 uid : made) {
        Part* p = partByUid(uid);
        if (!p) continue;
        for (const Handle(AIS_Shape)& obj : allPresentations(p)) {
            if (obj.IsNull()) continue;
            obj->SetShape(myLive[uid].shape);
            if (ctx->IsDisplayed(obj)) ctx->Redisplay(obj, Standard_False);
        }
    }
    if (!order.empty()) {  // (drawn with the parts where they are now: showDragPlacements, after)
        setUpdatesEnabled(true);
        resumeViews(false);
    }
    return problems.join("; ");
}

/// The Live objects' own shapes shown again (Cancel; OK makes them theirs first).
void MainWindow::dropLive() {
    const auto& ctx = myViewer->context();
    for (const auto& [uid, m] : myLive)
        if (Part* p = partByUid(uid))
            for (const Handle(AIS_Shape)& obj : allPresentations(p)) {
                if (obj.IsNull()) continue;
                obj->SetShape(p->shape);
                if (ctx->IsDisplayed(obj)) ctx->Redisplay(obj, Standard_False);
            }
    myLive.clear();
}

/// The cursor's point on the plane facing the camera through the grabbed point.
bool MainWindow::dragPlanePoint(const QPoint& pixel, gp_Pnt& at) {
    gp_Pnt o;
    gp_Dir d;
    if (!cursorRay(pixel, o, d)) return false;
    const double den = gp_Vec(d).Dot(gp_Vec(myDragNormal));
    if (std::abs(den) < 1e-12) return false;
    const double t = gp_Vec(o, myDragAnchor).Dot(gp_Vec(myDragNormal)) / den;
    at = o.Translated(gp_Vec(d) * t);
    return true;
}

bool MainWindow::handleAssemblyDrag(QObject* watched, QEvent* event) {
    if (watched != myViewer) return false;
    const auto pixelOf = [this](QMouseEvent* m) {
        const double r = myViewer->devicePixelRatioF();
        return QPoint(int(m->position().x() * r), int(m->position().y() * r));
    };
    switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* m = static_cast<QMouseEvent*>(event);
            if (m->button() != Qt::LeftButton) return false;  // (the view turns and pans as usual)
            const auto& ctx = myViewer->context();
            ctx->MoveTo(int(m->position().x() * myViewer->devicePixelRatioF()), int(m->position().y() * myViewer->devicePixelRatioF()),
                        myViewer->view(), Standard_False);
            Part* p = ctx->HasDetected() ? partOf(itemOf(ctx->DetectedInteractive())) : nullptr;
            std::optional<gp_Pnt> clicked;  // the point of its surface under the cursor: where it is held
            if (p && ctx->MainSelector()->NbPicked() > 0) clicked = ctx->MainSelector()->PickedPoint(1);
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
            myDragMates = std::make_shared<DragMates>();
            readMates(nullptr, true, myDragMates->parts, myDragMates->mates, myDragMates->box);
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
            if (clicked) myDragAnchor = *clicked;
            else if (dragPlanePoint(pixelOf(m), at)) myDragAnchor = at;
            return true;
        }
        case QEvent::MouseMove: {
            auto* m = static_cast<QMouseEvent*>(event);
            if (!myDragPart || !(m->buttons() & Qt::LeftButton)) return false;
            // Solved once the events waiting are read, for the last cursor only: moves never pile up behind a solve.
            myDragPending = pixelOf(m);
            if (!myDragQueued) {
                myDragQueued = true;
                QTimer::singleShot(0, this, [this] {
                    myDragQueued = false;
                    if (myDragPart) dragTo(myDragPending);
                });
            }
            return true;
        }
        case QEvent::MouseButtonRelease:
            if (static_cast<QMouseEvent*>(event)->button() != Qt::LeftButton || !myDragPart) return false;
            myDragPart = 0;
            myDragMates.reset();
            return true;
        default:
            return false;
    }
}

void MainWindow::dragTo(const QPoint& pixel) {
    Part* p = nullptr;
    for (const auto& up : myParts)
        if (up->id == myDragPart) p = up.get();
    gp_Pnt at, eye;
    gp_Dir sight;
    if (!p || !dragPlanePoint(pixel, at) || !cursorRay(pixel, eye, sight)) return;
    // Its grabbed point (in its own coordinates) pulled under the cursor (onto its line of sight: what the hand does
    // on the screen, from any side): it slides where its mates let it, turns where it can only turn.
    const gp_Pnt grabbed = myDragAnchor.Transformed(myDragFrom.Inverted());
    std::map<int, gp_Trsf> placements = myDragNow;
    if (!placements.count(p->id)) placements[p->id] = myDragFrom;
    QString report;
    const gp_Pnt pointBefore = grabbed.Transformed(placements[p->id]);
    if (solveMatesFor(p, placements, &report, nullptr, &grabbed, &at, &sight)) {
        // The cursor goes on, the part no longer follows: at its limit (said).
        const double cursorMoved = myDragLastCursor.Distance(at), partMoved = pointBefore.Distance(grabbed.Transformed(placements[p->id]));
        if (myDragHasLast && cursorMoved > 1e-9 && partMoved < 0.02 * cursorMoved) {
            report = p->name + " is at its limit (its joints hold it there).";
            for (const auto& up : myParts)  // (a joint of it with values typed: that one)
                if (up->kind == PrimKind::Mate && !up->ghost && !up->mate["drive"].toObject().isEmpty())
                    for (const QJsonObject& m : matePieces(up->mate))
                        if (m["b"].toObject()["uid"].toInteger() == p->uid || m["a"].toObject()["uid"].toInteger() == p->uid)
                            report = p->name + " is held by " + up->name + " (its values typed: empty them to free it).";
        }
        for (const auto& [id, t] : placements)
            if (!myDragStart.count(id))
                for (const auto& up : myParts)
                    if (up->id == id) myDragStart[id] = up->placement;
        myDragNow = placements;
        if (const QString live = remakeLive(); !live.isEmpty()) report += " Live: " + live;
        showDragPlacements();
    }
    myDragReport = report;
    if (myOpPanel) myOpPanel->setResult(report);
    myDragLastCursor = at;
    myDragHasLast = true;
}

/// OK: the parts keep the placements they were dragged to (one step); Cancel / Esc: all back where they were.
void MainWindow::finishAssemblyDrag(bool accept) {
    const bool playing = myOp == Op::AssemblyPlay;
    const QString title = playing ? "Play assembly" : myOp == Op::Touch ? "Touch" : "Drag assembly";
    if (myPlayTimer) myPlayTimer->stop();
    const std::map<int, gp_Trsf> moves = accept ? myDragNow : std::map<int, gp_Trsf>();
    std::map<qint64, LiveMade> live;
    if (accept) live = myLive;
    dropLive();
    const auto& ctx = myViewer->context();
    for (const auto& [id, now] : myDragNow)
        for (const auto& up : myParts)
            if (up->id == id)
                for (const Handle(AIS_Shape)& obj : allPresentations(up.get()))
                    if (!obj.IsNull()) ctx->ResetLocation(obj);
    myDragNow.clear();
    myDragStart.clear();
    myDragPart = 0;
    myDragMates.reset();
    myDragReport.clear();
    {
        const QScopedValueRollback closing(myClosingDrag, true);
        finishOperation(false);  // (the panel closed)
    }
    QJsonArray changed;
    bool moved = false;
    std::set<qint64> movedUids;  // (what is made from them: out of date)
    for (const auto& [id, after] : moves)
        for (const auto& up : myParts) {
            Part* p = up.get();
            if (p->id != id) continue;
            if (samePlacement(after, p->placement)) continue;
            refreshGeometry(p, [p, after] {
                p->placement = after;
                p->updatePlacedShape();
            });
            changed.append(journalRef(p));
            movedUids.insert(p->uid);
            moved = true;
        }
    if (moved) markDescendantsStale(movedUids);
    for (const auto& [uid, m] : live)  // the Live objects as they were shown: theirs (up to date)
        if (Part* p = partByUid(uid); p && moved) {
            p->remake["inputs"] = m.inputs;
            applyRemade(p, m.made, m.primitive);
            changed.append(journalRef(p));
        }
    if (moved) {  // (journaled: the parts moved, by dragging or playing)
        addJournal({{"kind", "edit"}, {"title", title}, {"changed", changed}});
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
        // On a helical joint: the screw motion (turning and sliding by the pitch per turn), not one of the two.
        if (const Part* joint = partByUid(up->mate["joint"].toInteger());
            joint && joint->mate["kind"].toString() == assembly::kindId(assembly::Kind::Helical)) {
            const double pitch = joint->mate["value"].toDouble();
            const double turns = kind == "motorRotation" ? v / 360 : (std::abs(pitch) > 1e-15 ? v / pitch : 0);
            gp_Trsf turn, slide;
            turn.SetRotation(gp_Ax1(g.p, g.d), turns * 2 * M_PI);
            slide.SetTranslation(gp_Vec(g.d) * (pitch * turns));
            m = slide * turn;
        }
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
        if (const QString live = remakeLive(); !live.isEmpty()) problems << "Live: " + live;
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
/// in fluorescent wireframe, yellow what it holds, orange what holds it (hidden objects' too; above everything when
/// the mate is in front), active view.
void MainWindow::updateMateMarker() {
    const auto& ctx = myViewer->context();
    for (Handle(AIS_Shape)* marker : {&myMateMarker, &myMateMarkerSource})
        if (!marker->IsNull()) {
            ctx->Remove(*marker, Standard_False);
            marker->Nullify();
        }
    // What each mate holds (its shape: fluorescent yellow) and what holds it (its reference: fluorescent orange).
    TopoDS_Compound held[2];
    BRep_Builder builder;
    bool any[2] = {false, false}, front = false;
    for (TopoDS_Compound& c : held) builder.MakeCompound(c);
    std::vector<Part*> mates = selectedParts();
    if (Part* hovered = myHoveredMate ? partByUid(myHoveredMate) : nullptr) mates.push_back(hovered);
    for (const Part* p : mates) {
        if (p->kind != PrimKind::Mate || p->mate.isEmpty()) continue;
        front = front || p->front || p->lookIn(activeViewId()).front;  // (above all only when the mate is)
        for (const QJsonObject& m : matePieces(p->mate))
            for (int side : {0, 1}) {  // 0: "b", the shape held; 1: "a", its reference
                const char* key = side == 0 ? "b" : "a";
                if (!m.contains(key)) continue;
                const TopoDS_Shape s = mateSubShape(m[key].toObject(), nullptr);
                if (s.IsNull()) continue;
                builder.Add(held[side], s);
                any[side] = true;
            }
    }
    const Quantity_Color colors[2] = {Quantity_Color(0.85, 1.0, 0.0, Quantity_TOC_sRGB), Quantity_Color(1.0, 0.55, 0.0, Quantity_TOC_sRGB)};
    Handle(AIS_Shape)* markers[2] = {&myMateMarker, &myMateMarkerSource};
    for (int side : {0, 1}) {
        if (!any[side]) continue;
        Handle(AIS_Shape)& marker = *markers[side];
        marker = new AIS_Shape(held[side]);
        marker->SetColor(colors[side]);
        marker->SetWidth(4.0);
        ctx->Display(marker, AIS_WireFrame, -1, Standard_False);  // (not selectable)
        ctx->SetZLayer(marker, front ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Top);
        myViewer->showOnlyHere(marker);
    }
    ctx->UpdateCurrentViewer();
}
