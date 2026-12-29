// Parts: another study's content as one object of this study (PrimKind::PartFile). What its Part view shows (the
// top-left 3D view, its first tab) and the joints between those come under it in the tree (rows hidden: it is one
// object), placed by a frame. Its pieces keep their colors, materials, joints: Drag moves them as there. Their
// sub-shapes are this study's like any (sources of operations, mates); the pieces themselves are never changed here.
// Its file is followed: changed, the Part is out of date (Update reads it again); gone, the copy kept here stays.
// Edit: its study in another Cadeos window. Its public parameters: given when it is inserted (another Cadeos,
// headless, makes the study again with them).

#include "Assembly.h"
#include "Expression.h"
#include "Log.h"
#include "MainWindow.h"
#include "OpPanel.h"
#include "Study.h"
#include "Viewer.h"

#include <BRepBuilderAPI_Copy.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Iterator.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QDockWidget>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMainWindow>
#include <QProcess>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QTabBar>
#include <QTreeWidget>

#include <functional>
#include <QCryptographicHash>
#include <set>


namespace {

constexpr int kColName = 0;  // the study tree's name column (see MainWindow.cpp)

/// A file's content in short (SHA-1, hexadecimal), empty if it cannot be read.
QString fileHash(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash h(QCryptographicHash::Sha1);
    h.addData(&f);
    return QString::fromLatin1(h.result().toHex());
}

/// Every uid a mate refers to (its parts, its path...: any {"uid": ...} in it).
void refsIn(const QJsonValue& v, std::set<qint64>& uids) {
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (o.contains("uid")) uids.insert(o["uid"].toInteger());
        for (auto it = o.begin(); it != o.end(); ++it) refsIn(it.value(), uids);
    } else if (v.isArray()) {
        for (const QJsonValue& e : v.toArray()) refsIn(e, uids);
    }
}

/// The same with each uid taken through `to` (a reference's, a motor's joint).
QJsonValue remapRefs(const QJsonValue& v, const std::map<qint64, qint64>& to) {
    if (v.isObject()) {
        QJsonObject o = v.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) it.value() = remapRefs(it.value(), to);
        for (const char* key : {"uid", "joint"})  // (a motor names its joint by its uid alone)
            if (o.contains(key) && o[key].isDouble())
                if (const auto f = to.find(o[key].toInteger()); f != to.end()) o[key] = f->second;
        return o;
    }
    if (v.isArray()) {
        QJsonArray a = v.toArray();
        for (int i = 0; i < a.size(); ++i) a[i] = remapRefs(a[i], to);
        return a;
    }
    return v;
}

QJsonArray trsfJson(const gp_Trsf& t) {
    QJsonArray a;
    for (int r = 1; r <= 3; ++r)
        for (int c = 1; c <= 4; ++c) a.append(t.Value(r, c));
    return a;
}

gp_Trsf trsfOf(const QJsonArray& a) {
    gp_Trsf t;
    if (a.size() == 12)
        t.SetValues(a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble(), a[4].toDouble(), a[5].toDouble(),
                    a[6].toDouble(), a[7].toDouble(), a[8].toDouble(), a[9].toDouble(), a[10].toDouble(), a[11].toDouble());
    return t;
}

}  // namespace

// ---------------------------------------------------------------------------
// What a study gives as a Part
// ---------------------------------------------------------------------------

/// The view a Part shows: the top-left one of the 3D views (the first tab of its group). Headless: the study's own.
int MainWindow::partViewId() const {
    if (myHeadless) return myLoadedPartView;
    auto idOf = [this](QDockWidget* d) {
        for (Viewer* v : myViews)
            if (d->isAncestorOf(v)) return v->id();
        return 1;
    };
    QDockWidget* best = nullptr;
    QRect at;
    for (QDockWidget* d : myViewDocks) {
        if (d->isFloating() || !d->isVisible()) continue;  // (a tab behind another one: its group's front tab counts)
        const QRect g = d->geometry();
        if (!best || g.top() < at.top() - 4 || (std::abs(g.top() - at.top()) <= 4 && g.left() < at.left())) {
            best = d;
            at = g;
        }
    }
    if (!best) return 1;
    const QList<QDockWidget*> group = myViewArea->tabifiedDockWidgets(best);
    if (group.isEmpty()) return idOf(best);
    // In tabs: the first one (the tab bar holding them, its tab 0).
    for (QTabBar* bar : myViewArea->findChildren<QTabBar*>(Qt::FindDirectChildrenOnly)) {
        if (bar->count() < 2) continue;
        auto dockAt = [&](int i) -> QDockWidget* {
            if (auto* d = reinterpret_cast<QDockWidget*>(bar->tabData(i).value<quintptr>());
                d && (d == best || group.contains(d)))
                return d;
            for (QDockWidget* d : group + QList<QDockWidget*>{best})
                if (d->windowTitle() == bar->tabText(i)) return d;
            return nullptr;
        };
        bool holds = false;
        for (int i = 0; i < bar->count() && !holds; ++i) holds = dockAt(i) == best;
        if (holds)
            if (QDockWidget* first = dockAt(0)) return idOf(first);
    }
    return idOf(best);
}

/// A study read as a Part: the objects its Part view shows (not its origin, its measures, cutting planes...) and its
/// joints between those; Fix there holds its fixed pieces together here (a Rigid joint: the Part moves as a whole).
std::shared_ptr<MainWindow::PartContent> MainWindow::readPartContent(const QString& file) {
    auto out = std::make_shared<PartContent>();
    std::vector<study::LoadedEntry> entries;
    study::Content content;
    QString error;
    if (!study::load(file, entries, content, &error)) {
        out->error = QFileInfo(file).fileName() + ": " + error;
        return out;
    }
    out->parameters = content.app["parameters"].toArray();
    const int view = content.app["views"].toObject()["partView"].toInt(1);
    std::vector<std::unique_ptr<Part>> mates;
    std::function<void(study::LoadedEntry&, bool, bool)> walk = [&](study::LoadedEntry& e, bool shown, bool origin) {
        if (e.part) {
            std::unique_ptr<Part> p = std::move(e.part);
            for (const QJsonValue& v : p->remake["values"].toArray()) out->usedNames << expr::namesIn(v.toObject()["value"].toString());
            for (const QJsonValue& c : p->sketch["constraints"].toArray())
                out->usedNames << expr::namesIn(c.toObject()["expression"].toString());
            const bool here = shown && !p->ghost && p->lookIn(view).visible;
            const bool piece = here && !origin && !isViewAid(p->kind) && p->kind != PrimKind::PartFile &&
                               !p->shape.IsNull() && TopExp_Explorer(p->shape, TopAbs_VERTEX).More();
            for (auto& c : e.children) walk(c, here, origin);  // (a Part's pieces, an object's groups)
            if (p->kind == PrimKind::Mate && !p->ghost && !p->mate.isEmpty()) mates.push_back(std::move(p));
            else if (piece) out->pieces.push_back(std::move(p));
            return;
        }
        if (e.label) return;
        const auto own = e.collectionViews.find(view);
        const bool visible = view != 1 && own != e.collectionViews.end() ? own->second : e.collectionVisible;
        for (auto& c : e.children) walk(c, shown && visible, origin);
    };
    for (auto& e : entries) walk(e, true, !e.part && !e.label && e.collection == "Origin");
    std::map<qint64, Part*> byUid;
    for (const auto& p : out->pieces) byUid[p->uid] = p.get();
    // Its joints between its pieces (and what holds on them: a motor on a joint); its fixed pieces (Fix) held
    // together.
    std::vector<Part*> fixed;
    std::set<qint64> kept;  // the pieces and the joints kept
    for (const auto& p : out->pieces) kept.insert(p->uid);
    for (bool more = true; more;) {
        more = false;
        for (auto& m : mates) {
            if (!m) continue;
            std::set<qint64> uids;
            refsIn(m->mate, uids);
            if (uids.empty() || !std::all_of(uids.begin(), uids.end(), [&](qint64 u) { return kept.count(u) > 0; })) continue;
            more = true;
            if (m->mate["kind"].toString() == assembly::kindId(assembly::Kind::Fix)) {
                for (qint64 u : uids)
                    if (byUid.count(u) && std::find(fixed.begin(), fixed.end(), byUid[u]) == fixed.end()) fixed.push_back(byUid[u]);
                m.reset();
                continue;
            }
            kept.insert(m->uid);
            out->joints.push_back(std::move(m));
        }
    }
    if (fixed.size() >= 2) {
        Part* a = fixed.front();
        QJsonObject rigid{{"kind", assembly::kindId(assembly::Kind::Rigid)}, {"a", QJsonObject{{"uid", a->uid}, {"name", a->name}}},
                          {"value", 0}, {"flip", false}};
        QJsonArray more;
        for (size_t k = 1; k < fixed.size(); ++k) {
            const QJsonObject piece{{"b", QJsonObject{{"uid", fixed[k]->uid}, {"name", fixed[k]->name}}},
                                    {"rel", trsfJson(a->placement.Inverted() * fixed[k]->placement)}};
            if (k == 1)
                for (auto it = piece.begin(); it != piece.end(); ++it) rigid[it.key()] = it.value();
            else
                more.append(piece);
        }
        if (!more.isEmpty()) rigid["more"] = more;
        auto joint = std::make_unique<Part>();
        joint->kind = PrimKind::Mate;
        joint->name = "Fixed together";
        joint->mate = rigid;
        TopoDS_Compound none;
        BRep_Builder().MakeCompound(none);
        joint->setShape(none);
        joint->kind = PrimKind::Mate;
        for (const Part* f : fixed) joint->parents.push_back(f->uid);
        out->joints.push_back(std::move(joint));
    }
    for (const Part* f : fixed) out->base.insert(f->uid);
    out->anchor = !fixed.empty() ? fixed.front()->uid : !out->pieces.empty() ? out->pieces.front()->uid : 0;
    if (out->pieces.empty()) out->error = QFileInfo(file).completeBaseName() + ": its Part view shows nothing.";
    return out;
}

// ---------------------------------------------------------------------------
// A Part in this study
// ---------------------------------------------------------------------------

bool MainWindow::isPartPiece(const Part* p) {
    return p && p->link.contains("src");
}

Part* MainWindow::partFileOf(const Part* p) const {
    if (!isPartPiece(p)) return nullptr;
    QTreeWidgetItem* it = itemFor(p);
    Part* up = it ? partOf(it->parent()) : nullptr;
    return up && up->kind == PrimKind::PartFile ? up : nullptr;
}

std::vector<Part*> MainWindow::partFilePieces(const Part* part, bool joints) const {
    std::vector<Part*> out;
    QTreeWidgetItem* it = part && part->kind == PrimKind::PartFile ? itemFor(part) : nullptr;
    for (int i = 0; it && i < it->childCount(); ++i)
        if (Part* p = partOf(it->child(i)); p && !p->ghost && (joints || p->kind != PrimKind::Mate)) out.push_back(p);
    return out;
}

/// What a mate holds when given a whole Part: its anchor piece (a Part is not one body: its pieces are).
Part* MainWindow::mateBody(Part* p) const {
    if (!p || p->kind != PrimKind::PartFile) return p;
    const std::vector<Part*> pieces = partFilePieces(p, false);
    for (Part* q : pieces)
        if (q->link["src"].toInteger() == p->link["anchor"].toInteger()) return q;
    return pieces.empty() ? p : pieces.front();
}

/// Its shape: its pieces' (a compound sharing them), made again when they moved or changed.
void MainWindow::syncPartFileShape(Part* part) {
    if (!part || part->kind != PrimKind::PartFile) return;
    std::vector<TopoDS_Shape> now;
    for (const Part* p : partFilePieces(part, false))
        if (!p->shape.IsNull()) now.push_back(p->shape);
    std::vector<TopoDS_Shape> was;
    if (!part->geometry.IsNull())
        for (TopoDS_Iterator it(part->geometry); it.More(); it.Next()) was.push_back(it.Value());
    if (was.size() == now.size() &&
        std::equal(was.begin(), was.end(), now.begin(), [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return a.IsEqual(b); }))
        return;
    TopoDS_Compound all;
    BRep_Builder builder;
    builder.MakeCompound(all);
    for (const TopoDS_Shape& s : now) builder.Add(all, s);
    part->placement = gp_Trsf();
    part->setShape(all);  // (not drawn: its pieces are)
}

/// Its file: from the study's folder, or where it was.
QString MainWindow::partFilePath(const Part* part) const {
    const QString rel = part->link["path"].toString();
    if (!rel.isEmpty() && !myStudyPath.isEmpty()) {
        const QString there = QDir(QFileInfo(myStudyPath).absolutePath()).absoluteFilePath(rel);
        if (QFileInfo::exists(there)) return QDir::cleanPath(there);
    }
    return part->link["abs"].toString();
}

/// Where it comes from, as kept: the path from the study's folder too (the whole folder moved: still found).
QJsonObject MainWindow::partFileLink(const QString& file, const QJsonObject& params, qint64 anchor) const {
    const QFileInfo info(file);
    QJsonObject link{{"abs", QDir::cleanPath(info.absoluteFilePath())},
                     {"stamp", info.lastModified().toMSecsSinceEpoch()},
                     {"size", info.size()},
                     {"hash", fileHash(file)},
                     {"anchor", anchor}};
    if (!myStudyPath.isEmpty()) link["path"] = QDir(QFileInfo(myStudyPath).absolutePath()).relativeFilePath(info.absoluteFilePath());
    if (!params.isEmpty()) link["params"] = params;
    return link;
}

/// A piece or a joint of a Part, as it goes into this study: a copy of its own (its geometry too: two Parts of the
/// same file share nothing), no recipe (made there, not here), its look in the Part view.
std::unique_ptr<Part> MainWindow::partFileCopy(const Part& from, int view) {
    auto p = std::make_unique<Part>(from);
    p->nullifyPresentations();
    p->id = 0;
    if (!p->geometry.IsNull() && p->kind != PrimKind::Mate) {
        try {
            BRepBuilderAPI_Copy copy(p->geometry, Standard_True, Standard_True);  // (its mesh too: not made again)
            if (copy.IsDone()) {
                const auto keep = std::make_tuple(p->subColors, p->subDisplay, p->subTransparency, p->subDeflection,
                                                  p->hiddenFaces, p->hiddenSolids, p->dashedEdges);
                const PrimKind kind = p->kind;
                const gp_Trsf placement = p->placement;
                p->setShape(copy.Shape());  // (same sub-shape order: its colors stay right)
                std::tie(p->subColors, p->subDisplay, p->subTransparency, p->subDeflection, p->hiddenFaces,
                         p->hiddenSolids, p->dashedEdges) = keep;
                p->kind = kind;
                p->setPlacement(placement);
                p->meshDeflection = from.meshDeflection;  // (its mesh copied: not made again for the drawings)
            }
        } catch (const Standard_Failure&) {
        }
    }
    const Part::ViewLook look = from.lookIn(view);
    p->visible = true;
    p->display = look.display;
    p->transparency = look.transparency;
    p->front = false;
    p->viewLooks.clear();
    p->selectable = true;
    p->locked = false;
    p->ghost = false;
    p->highlight.clear();
    p->remake = QJsonObject();
    p->stale = false;
    p->remakeError.clear();
    if (p->kind != PrimKind::Mate) p->parents.clear();
    return p;
}

/// Its pieces and joints put under it: each piece at `frame` x its placement there; the joints' parts taken
/// through the uids given here. `reuse`: pieces already here (by their uid there), changed in place (their uid kept:
/// what is made from them follows).
void MainWindow::placePartContent(Part* part, const PartContent& content, const gp_Trsf& frame,
                                  const std::map<qint64, Part*>& reuse) {
    std::map<qint64, qint64> uids;  // there -> here
    QTreeWidgetItem* item = itemFor(part);
    if (!item) return;
    for (const auto& from : content.pieces) {
        std::unique_ptr<Part> p = partFileCopy(*from, content.view);
        p->link = QJsonObject{{"src", from->uid}, {"srcPlacement", trsfJson(from->placement)}};
        if (content.base.count(from->uid)) p->link["base"] = true;  // (fixed there: the Part's base)
        p->setPlacement(frame * from->placement);
        if (const auto r = reuse.find(from->uid); r != reuse.end()) {
            Part* e = r->second;
            const Part fresh = *p;
            refreshGeometry(e, [e, &fresh] {
                const Part::Presentations own = e->savePresentations();
                const int id = e->id;
                const qint64 uid = e->uid;
                const QString name = e->name;
                *e = fresh;
                e->id = id;
                e->uid = uid;
                e->name = name;
                e->restorePresentations(own);
                e->updatePlacedShape();
            });
            recolor(e);
            uids[from->uid] = e->uid;
            continue;
        }
        p->uid = 0;
        QTreeWidgetItem* it = insertPart(std::move(p), item);
        uids[from->uid] = partOf(it)->uid;
    }
    std::vector<std::pair<Part*, const Part*>> joints;  // (their uids first: a motor names its joint)
    for (const auto& from : content.joints) {
        std::unique_ptr<Part> j = partFileCopy(*from, content.view);
        j->uid = 0;
        j->link = QJsonObject{{"src", from->uid}};
        Part* made = partOf(insertPart(std::move(j), item));
        uids[from->uid] = made->uid;
        joints.emplace_back(made, from.get());
    }
    for (auto& [j, from] : joints) {
        j->mate = remapRefs(from->mate, uids).toObject();
        std::vector<qint64> parents;
        for (qint64 u : from->parents)
            if (const auto f = uids.find(u); f != uids.end()) parents.push_back(f->second);
        j->parents = parents;
    }
    syncPartFileShape(part);
}

/// The study made again with these parameters (name=value) by another Cadeos without a window, on a copy; read as
/// a Part. Null and why if it could not be.
std::shared_ptr<MainWindow::PartContent> MainWindow::buildPartContent(const QString& file, const QStringList& sets,
                                                                      QString& error) {
    QTemporaryDir temp;
    const QString copy = temp.filePath("part.cdos"), out = temp.filePath("made.cdos");
    if (!QFile::copy(file, copy)) {
        error = "its study could not be copied";
        return nullptr;
    }
    QStringList args{"--no-splash", "--library-build", copy, "--out", out};
    for (const QString& s : sets) args << "--set" << s;
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QCoreApplication::applicationFilePath(), args);
    statusBar()->showMessage("Making " + QFileInfo(file).completeBaseName() + " with its parameters...");
    if (!process.waitForFinished(600000) || process.exitCode() != 0) {
        const QString said = QString::fromUtf8(process.readAll()).trimmed().split('\n').filter("library:").join(" ");
        error = !said.isEmpty() ? said.section("library:", 1).trimmed() : QString("it could not be made with its parameters");
        return nullptr;
    }
    return readPartContent(out);
}

/// Insert part: a new Part (its pieces placed in `frame`), named after its file.
Part* MainWindow::insertPartFile(const PartContent& content, const QString& file, const QJsonObject& params,
                                 const gp_Trsf& frame, const QString& name, QTreeWidgetItem* folder) {
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::PartFile;
    part->name = name;
    part->color = Quantity_Color(0.53, 0.53, 0.55, Quantity_TOC_sRGB);  // (not drawn: its pieces have their own)
    part->remake = QJsonObject{{"op", "Part"}};  // (Update reads its file again)
    part->link = partFileLink(file, params, content.anchor);
    part->inputs = QStringList{QFileInfo(file).fileName()};
    part->sourceFile = file;
    TopoDS_Compound none;
    BRep_Builder().MakeCompound(none);
    part->setShape(none);
    part->kind = PrimKind::PartFile;
    QTreeWidgetItem* item = insertPart(std::move(part), folder);
    Part* made = partOf(item);
    placePartContent(made, content, frame, {});
    followPartFiles();
    return made;
}

/// Its place: where its anchor piece is now, from where it was in its study.
gp_Trsf MainWindow::partFileFrame(const Part* part) const {
    const qint64 anchor = part->link["anchor"].toInteger();
    const std::vector<Part*> pieces = partFilePieces(part, false);
    const Part* a = nullptr;
    for (const Part* p : pieces)
        if (p->link["src"].toInteger() == anchor) a = p;
    if (!a && !pieces.empty()) a = pieces.front();
    if (!a) return gp_Trsf();
    return assembly::rigid(a->placement * trsfOf(a->link["srcPlacement"].toArray()).Inverted());
}

/// Its file again (Update): its pieces made again where it is (each keeping its uid: what is made from it follows,
/// out of date), its joints again; its pieces moved by its joints come back to where they are there.
bool MainWindow::updatePartFile(Part* part, QString& error, std::shared_ptr<PartContent> content) {
    const QString file = partFilePath(part);
    if (!QFileInfo::exists(file)) {
        error = "its study is gone (" + part->link["abs"].toString() + "): the copy kept here stays.";
        return false;
    }
    const QJsonObject params = part->link["params"].toObject();
    if (content) {  // (made already: its parameters changed)
    } else if (params.isEmpty()) {
        content = readPartContent(file);
    } else {
        QStringList sets;
        for (auto it = params.begin(); it != params.end(); ++it) {
            double v = 0;
            QString why;
            if (!expr::evaluate(it.value().toString(), [this](const QString& n, double& x) { return parameterValue(n, x); }, v, &why)) {
                error = it.key() + ": " + why;
                return false;
            }
            sets << it.key() + "=" + QString::number(v, 'g', 17);
        }
        content = buildPartContent(file, sets, error);
        if (!content) return false;
    }
    if (!content->error.isEmpty()) {
        error = content->error;
        return false;
    }
    const gp_Trsf frame = partFileFrame(part);
    // The pieces still there: changed in place; the others gone (ghosts if something is made from them); its joints
    // made again.
    std::set<qint64> there;
    for (const auto& p : content->pieces) there.insert(p->uid);
    std::map<qint64, Part*> reuse;
    std::vector<Part*> gone;
    std::set<qint64> changed;
    for (Part* p : partFilePieces(part, true)) {
        const qint64 src = p->link["src"].toInteger();
        if (p->kind != PrimKind::Mate && there.count(src) && !reuse.count(src)) {
            reuse[src] = p;
            changed.insert(p->uid);
        } else {
            gone.push_back(p);
        }
    }
    removeParts(gone);
    placePartContent(part, *content, frame, reuse);
    part->link = partFileLink(file, params, content->anchor);
    part->stale = false;
    part->remakeError.clear();
    markDescendantsStale(changed);
    followPartFiles();
    return true;
}

/// Parameters: Insert part again for it, its values in the table; OK makes it again where it is.
void MainWindow::editPartParameters(Part* part) {
    if (!part || part->kind != PrimKind::PartFile) return;
    const QString file = partFilePath(part);
    if (!QFileInfo::exists(file)) {
        showError(part->name + ": its study is gone (" + part->link["abs"].toString() + ").");
        return;
    }
    startLibraryImport(file);
    if (!myOpPanel) return;
    myOpPanel->setText("part", QString::number(part->uid));
    const QJsonObject params = part->link["params"].toObject();
    myOpPanel->setText("params", params.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact)));
    myLibraryParamsEntry.clear();  // (the table filled again with them)
    updateOp();
}

/// Its file changed since it was read: out of date; gone: said (the copy here stays).
void MainWindow::checkPartFiles() {
    bool any = false;
    for (const auto& up : myParts) {
        Part* p = up.get();
        if (p->kind != PrimKind::PartFile || p->ghost) continue;
        const QFileInfo info(partFilePath(p));
        const bool missing = !info.exists();
        bool changed = !missing && (info.lastModified().toMSecsSinceEpoch() != p->link["stamp"].toInteger() ||
                                    info.size() != p->link["size"].toInteger());
        // Only its date: the same content (a copy, the folder moved...) is not a change; the date kept for next time.
        if (changed && info.size() == p->link["size"].toInteger() && !p->link["hash"].toString().isEmpty() &&
            fileHash(info.absoluteFilePath()) == p->link["hash"].toString()) {
            p->link["stamp"] = info.lastModified().toMSecsSinceEpoch();
            changed = false;
        }
        const QString why = missing ? "its study is gone: " + p->link["abs"].toString() : QString();
        if (changed != p->stale || (missing && p->remakeError != why) || (!missing && !changed && !p->remakeError.isEmpty())) {
            p->stale = changed;
            p->remakeError = why;
            any = true;
        }
    }
    if (any) updateRemakeStyles();
    followPartFiles();
}

/// Their files followed (a change there: checked at once).
void MainWindow::followPartFiles() {
    if (myHeadless) return;
    if (!myPartFileWatcher) {
        myPartFileWatcher = new QFileSystemWatcher(this);
        connect(myPartFileWatcher, &QFileSystemWatcher::fileChanged, this, [this] {
            QTimer::singleShot(500, this, [this] { checkPartFiles(); });  // (saving writes it in steps)
        });
    }
    QStringList files;
    for (const auto& up : myParts)
        if (up->kind == PrimKind::PartFile && !up->ghost)
            if (const QString f = partFilePath(up.get()); QFileInfo::exists(f) && !files.contains(f)) files << f;
    const QStringList now = myPartFileWatcher->files();
    for (const QString& f : now)
        if (!files.contains(f)) myPartFileWatcher->removePath(f);
    for (const QString& f : files)
        if (!now.contains(f)) myPartFileWatcher->addPath(f);  // (again after a save replaced it: removed, added)
}

/// Edit: its study, in another Cadeos window (saved there: this one is out of date).
void MainWindow::editPartFile(const Part* part) {
    const QString file = partFilePath(part);
    if (!QFileInfo::exists(file)) {
        showError("Edit: " + part->name + "'s study is gone (" + part->link["abs"].toString() + ").");
        return;
    }
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {file}))
        showError("Edit: another Cadeos could not be started.");
    else
        statusBar()->showMessage("Edit " + part->name + ": its study opens in another window (saved there: Update here).", 6000);
}
