// MainWindow: meshes: computed, shown, exported.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

MainWindow::MeshState* MainWindow::freshMesh(Part* part) {
    if (!part->deadMesh.isEmpty()) {  // an imported mesh: made from its own data once, always shown
        MeshState& state = myMeshes[part->id];
        if (!state.mesh || state.mesh->geomKey != part->geomKey) {
            auto mesh = meshimport::toMesh(part->deadMesh);
            if (!mesh) {
                myMeshes.erase(part->id);
                return nullptr;
            }
            mesh->geomKey = part->geomKey;
            if (!state.prs.IsNull()) myViewer->context()->Remove(state.prs, Standard_False);
            state.prs.Nullify();
            state.mesh = mesh;
        }
        return &state;
    }
    const auto found = myMeshes.find(part->id);
    if (found == myMeshes.end()) return nullptr;
    if (found->second.mesh && found->second.mesh->geomKey == part->geomKey) return &found->second;
    dropMesh(part->id);  // made for another geometry
    return nullptr;
}

void MainWindow::dropMesh(int partId) {
    const auto found = myMeshes.find(partId);
    if (found == myMeshes.end()) return;
    if (!found->second.prs.IsNull()) myViewer->context()->Remove(found->second.prs, Standard_False);
    myMeshes.erase(found);
}

bool MainWindow::computeMesh(Part* part, QString* error, const std::vector<meshview::Local>* added) {
    DLOG_SLOW("MainWindow::computeMesh");
    if (!part->deadMesh.isEmpty()) {  // (an imported mesh: it is its mesh)
        if (error) *error = "an imported mesh: it is not meshed again";
        return false;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    // The whole shape with its settings (if any), its sub-shapes meshed on their own over it; only
    // the sub-shapes added when it has a mesh (the rest of it kept).
    const meshview::Settings global = meshview::Settings::fromJson(part->meshSettings);
    const MeshState* present = added ? freshMesh(part) : nullptr;
    auto mesh = present ? meshview::compute(part->geometry, nullptr, *added, error, nullptr, present->mesh.get())
                        : meshview::compute(part->geometry, part->meshSettings.isEmpty() ? nullptr : &global, meshLocals(part), error);
    QApplication::restoreOverrideCursor();
    if (!mesh) return false;
    std::const_pointer_cast<meshview::Mesh>(mesh)->geomKey = part->geomKey;
    const std::set<int> views = myMeshes.count(part->id) ? myMeshes[part->id].views : std::set<int>{};
    dropMesh(part->id);
    MeshState& state = myMeshes[part->id];
    state.mesh = mesh;
    state.views = views;
    return true;
}

void MainWindow::displayMesh(Part* part, const std::set<int>& views) {
    MeshState* m = freshMesh(part);
    if (!m) return;
    const auto& ctx = myViewer->context();
    if (views.empty()) {
        if (!m->prs.IsNull() && ctx->IsDisplayed(m->prs)) ctx->Erase(m->prs, Standard_False);
        return;
    }
    auto prs = Handle(meshview::Presentation)::DownCast(m->prs);
    if (prs.IsNull()) {
        prs = new meshview::Presentation(m->mesh, part->color, myMeshEdges, gMeshEdgeWidth);
        m->prs = prs;
    } else if (!prs->color().IsEqual(part->color) || prs->triangleEdges() != myMeshEdges ||
               prs->edgeWidth() != gMeshEdgeWidth) {
        prs->setLook(part->color, myMeshEdges, gMeshEdgeWidth);
        if (ctx->IsDisplayed(prs)) ctx->Redisplay(prs, Standard_False);
    }
    prs->SetLocalTransformation(part->placement);  // computed on the unplaced geometry
    if (!ctx->IsDisplayed(prs)) ctx->Display(prs, 0, -1, Standard_False);  // never selectable
    for (Viewer* v : myViews) ctx->SetViewAffinity(prs, v->view(), views.count(v->id()) > 0);
}

int MainWindow::meshStateOf(Part* part) {
    if (!part->deadMesh.isEmpty()) return 3;  // an imported mesh: shown, always
    if (MeshState* m = freshMesh(part)) return m->views.count(activeViewId()) ? 3 : 2;
    return hasMeshSettings(part) ? 1 : 0;
}

void MainWindow::toggleMesh(Part* part) {
    DLOG_SLOW("MainWindow::toggleMesh");
    if (!part->deadMesh.isEmpty()) {
        statusBar()->showMessage(part->name + ": an imported mesh, nothing but its triangles: always shown so.", 4000);
        return;
    }
    const int view = activeViewId();
    if (MeshState* m = freshMesh(part)) {
        if (!m->views.erase(view)) m->views.insert(view);
    } else if (!hasMeshSettings(part)) {  // never meshed: its settings first
        if (QTreeWidgetItem* item = itemFor(part)) {
            myTree->clearSelection();
            item->setSelected(true);
        }
        startOp(Op::Triangulate);
        return;
    } else {  // meshed before (another session, another geometry): made again
        QString error;
        if (!computeMesh(part, &error)) {
            showError(part->name + ": " + error);
            return;
        }
        myMeshes[part->id].views.insert(view);
    }
    updateDrawings(part);
    updateVisibility();
    updateInfo();
    for (Viewer* v : myViews) v->view()->Redraw();
}

namespace {
/// "face", "edge"... (the local meshes' entries).
const std::vector<std::pair<TopAbs_ShapeEnum, QString>>& subShapeTypeNames() {
    static const std::vector<std::pair<TopAbs_ShapeEnum, QString>> names{
        {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"},   {TopAbs_WIRE, "wire"},           {TopAbs_FACE, "face"},
        {TopAbs_SHELL, "shell"},   {TopAbs_SOLID, "solid"}, {TopAbs_COMPSOLID, "compsolid"}, {TopAbs_COMPOUND, "compound"}};
    return names;
}
}  // namespace

QString MainWindow::subShapeTypeName(TopAbs_ShapeEnum type) {
    for (const auto& [t, name] : subShapeTypeNames())
        if (t == type) return name;
    return "shape";
}

std::vector<meshview::Local> MainWindow::meshLocals(const Part* part) const {
    std::vector<meshview::Local> locals;
    std::map<TopAbs_ShapeEnum, TopTools_IndexedMapOfShape> maps;  // of the geometry (the mesh is not placed)
    for (const QJsonValue& v : part->meshLocal) {
        const QJsonObject e = v.toObject();
        const auto found = std::find_if(subShapeTypeNames().begin(), subShapeTypeNames().end(),
                                        [&e](const auto& t) { return t.second == e["type"].toString(); });
        if (found == subShapeTypeNames().end()) continue;
        if (!maps.count(found->first)) TopExp::MapShapes(part->geometry, found->first, maps[found->first]);
        const TopTools_IndexedMapOfShape& map = maps[found->first];
        const int index = e["index"].toInt();
        if (index < 1 || index > map.Extent()) continue;  // (another geometry since)
        locals.push_back({map(index), meshview::Settings::fromJson(e["settings"].toObject())});
    }
    return locals;
}

QJsonObject MainWindow::meshSettingsOf(const TopoDS_Shape& shape) const {
    if (Part* whole = wholePartOf(shape)) return whole->meshSettings;
    int index = 0;
    Part* owner = subShapeOwner(shape, index);
    if (!owner || index == 0) return {};
    const QString type = subShapeTypeName(shape.ShapeType());
    for (int k = int(owner->meshLocal.size()) - 1; k >= 0; --k) {
        const QJsonObject e = owner->meshLocal[k].toObject();
        if (e["type"].toString() == type && e["index"].toInt() == index) return e["settings"].toObject();
    }
    return owner->meshSettings;
}

void MainWindow::clearMeshes() {
    DLOG_SLOW("MainWindow::clearMeshes");
    std::vector<TopoDS_Shape> shapes;
    if (myOpPanel && myOp == Op::Triangulate) {
        shapes = myOpPanel->shapes("shapes");
    } else {
        for (Part* p : selectedObjects()) shapes.push_back(p->shape);
        for (const SubShape& sub : selectedSubShapes()) shapes.push_back(sub.shape);
    }
    std::vector<Part*> parts;
    for (const TopoDS_Shape& s : shapes) {
        Part* part = wholePartOf(s);
        if (part) {
            part->meshSettings = {};
            part->meshLocal = {};
        } else {
            int index = 0;
            part = subShapeOwner(s, index);
            if (!part || index == 0) continue;
            // Its entry and those of the sub-shapes inside it.
            QJsonArray kept;
            for (const QJsonValue& v : part->meshLocal) {
                const QJsonObject e = v.toObject();
                bool inside = false;
                const int index2 = e["index"].toInt();
                const auto found = std::find_if(subShapeTypeNames().begin(), subShapeTypeNames().end(),
                                                [&e](const auto& t) { return t.second == e["type"].toString(); });
                if (found != subShapeTypeNames().end()) {  // (s and the map: the placed shape's)
                    const TopTools_IndexedMapOfShape& map = subShapeMap(part, found->first);
                    if (index2 >= 1 && index2 <= map.Extent()) {
                        TopTools_IndexedMapOfShape in;
                        TopExp::MapShapes(s, found->first, in);
                        inside = in.Contains(map(index2));
                    }
                }
                if (!inside) kept.append(e);
            }
            part->meshLocal = kept;
        }
        if (std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
    }
    // Meshed again with what is left (shown where it was); nothing left: no mesh.
    QStringList failed;
    for (Part* part : parts) {
        if (!hasMeshSettings(part)) dropMesh(part->id);
        else if (freshMesh(part)) {
            QString error;
            if (!computeMesh(part, &error)) {
                failed << part->name + ": " + error;
                dropMesh(part->id);
            }
        }
        updateDrawings(part);
    }
    myTriangulateShown.Nullify();  // (its settings shown again)
    if (!parts.empty()) setModified(true);
    updateVisibility();
    updateInfo();
    for (Viewer* v : myViews) v->view()->Redraw();
    if (!failed.isEmpty()) showError(failed.join("\n"));
    const QString said = parts.empty() ? QString("Nothing to clear: select objects or sub-shapes.") : QString("Mesh cleared.");
    if (myOpPanel && myOp == Op::Triangulate) myOpPanel->setStatus(said, false);
    else statusBar()->showMessage(said, 4000);
}

/// Triangulate's OK: the objects of Shapes take the settings, are meshed and shown in
/// the active view; sub-shapes take their own settings, meshed over their object's mesh.
void MainWindow::applyTriangulate(std::set<int>& changed) {
    DLOG_SLOW("MainWindow::applyTriangulate");
    if (!myOpPanel) return;
    // The current tab's mesher, with its options.
    const QString mesher = meshview::meshers().value(std::max(0, myOpPanel->currentTab()));
    QJsonObject values{{"mesher", mesher}};
    for (const meshview::Option& o : meshview::options()) {
        if (!o.forMesher(mesher)) continue;
        const QString name = mesher + "/" + o.name;
        using K = meshview::Option::Kind;
        values[o.name] = o.kind == K::Choice  ? QJsonValue(o.items.value(myOpPanel->choice(name)))
                         : o.kind == K::Check ? QJsonValue(myOpPanel->option(name))
                                              : QJsonValue(myOpPanel->number(name));
    }
    const meshview::Settings settings = meshview::Settings::fromJson(values);
    const QJsonObject json = settings.toJson();
    // Objects: their settings (their sub-shapes meshed on their own keep theirs); sub-shapes: their
    // own settings, over the object's mesh. Each object meshed once.
    std::vector<Part*> parts;
    std::set<Part*> touched;  // settings changed: meshed again
    std::set<Part*> wholeTouched;  // its own settings changed: all meshed again
    std::map<Part*, int> added;    // sub-shapes added (the last entries): only they are meshed
    QStringList failed;
    auto add = [&parts](Part* part) {
        if (std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
    };
    for (const TopoDS_Shape& s : myOpPanel->shapes("shapes")) {
        if (Part* whole = wholePartOf(s)) {
            if (whole->meshSettings != json) {
                touched.insert(whole);
                wholeTouched.insert(whole);
            }
            whole->meshSettings = json;
            add(whole);
            continue;
        }
        int index = 0;
        Part* owner = subShapeOwner(s, index);
        if (!owner || index == 0) continue;
        const QString type = subShapeTypeName(s.ShapeType());
        const QString name = QString("%1:%2_%3").arg(owner->name, type).arg(index);
        if (s.ShapeType() == TopAbs_VERTEX) {
            failed << name + ": a vertex, nothing to mesh.";
            continue;
        }
        if (s.ShapeType() == TopAbs_EDGE) {  // an edge of faces: meshed with them
            TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
            TopExp::MapShapesAndAncestors(owner->shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
            if (edgeFaces.Contains(s) && !edgeFaces.FindFromKey(s).IsEmpty()) {
                failed << name + ": an edge of faces, meshed with them (mesh the faces).";
                continue;
            }
        }
        // Its entry, the last one (meshed again: over the others).
        QJsonArray local;
        bool same = false;
        for (const QJsonValue& v : owner->meshLocal) {
            const QJsonObject e = v.toObject();
            if (e["type"].toString() == type && e["index"].toInt() == index) same = e["settings"].toObject() == json;
            else local.append(e);
        }
        local.append(QJsonObject{{"type", type}, {"index", index}, {"settings", json}});
        if (!same || local != owner->meshLocal) {
            touched.insert(owner);
            ++added[owner];
        }
        owner->meshLocal = local;
        add(owner);
    }
    for (Part* part : parts) {
        // Meshed already with exactly these settings, for this geometry: nothing computed again.
        const bool same = freshMesh(part) && !touched.count(part);
        if (!same) {
            changed.insert(part->id);
            QString error;
            // Sub-shapes only (its mesh kept): those meshed, not the whole.
            std::vector<meshview::Local> fresh;
            if (!wholeTouched.count(part) && added.count(part)) {
                const std::vector<meshview::Local> all = meshLocals(part);
                fresh.assign(all.end() - std::min<std::ptrdiff_t>(added[part], std::ptrdiff_t(all.size())), all.end());
            }
            if (!computeMesh(part, &error, fresh.empty() ? nullptr : &fresh)) {
                failed << part->name + ": " + error;
                continue;
            }
        }
        myMeshes[part->id].views.insert(activeViewId());
        updateDrawings(part);
    }
    setModified(true);
    updateVisibility();
    updateInfo();
    if (!failed.isEmpty()) showError(failed.join("\n"));
    // Faces left unmeshed (new mesh or not): said in a window, which can publish them.
    std::vector<qint64> troubled;
    for (Part* part : parts)
        if (MeshState* m = freshMesh(part); m && m->mesh->failedFaces > 0) troubled.push_back(part->uid);
    if (!troubled.empty()) QTimer::singleShot(0, this, [this, troubled] { showMeshingProblems(troubled); });
    // The mesh seen: the selection (the field, kept to change the settings and mesh again) not
    // highlighted until it changes.
    myMeshedShapes = myOpPanel->shapes("shapes");
    myMeshedUnhighlighted = true;
    myViewer->context()->UnhilightSelected(Standard_False);
    for (Viewer* v : myViews) v->view()->Redraw();
}

/// After Triangulate: the objects with faces left unmeshed, their counts in red, and a button
/// publishing those faces (one compound of copies per object) at the target. Not modal: the
/// target can still be chosen in the tree before the button.
void MainWindow::showMeshingProblems(const std::vector<qint64>& uids) {
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Meshing problems");
    dialog->setModal(false);
    auto* layout = new QVBoxLayout(dialog);
    layout->addWidget(new QLabel("Meshing problems encountered:"));
    for (qint64 uid : uids) {
        Part* part = partByUid(uid);
        MeshState* m = part ? freshMesh(part) : nullptr;
        if (!m) continue;
        auto* line = new QLabel(QString("%1: <span style='color:#d00000; font-weight:bold'>%2 / %3 faces not meshed</span>")
                                    .arg(part->name.toHtmlEscaped())
                                    .arg(m->mesh->failedFaces)
                                    .arg(m->mesh->faceCount));
        layout->addWidget(line);
    }
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* publish = new QPushButton("Publish the faces in the tree");
    connect(publish, &QPushButton::clicked, dialog, [this, uids, dialog] {
        publishUnmeshedFaces(uids);
        dialog->close();
    });
    buttons->addWidget(publish);
    auto* close = new QPushButton("Close");
    connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    dialog->show();
}

void MainWindow::publishUnmeshedFaces(const std::vector<qint64>& uids) {
    DLOG_SLOW("MainWindow::publishUnmeshedFaces");
    if (myPanel) {  // (never OK an operation behind the user's back)
        showError("Finish the operation first, then publish the faces.");
        return;
    }
    const std::set<int> before = partIds();
    std::vector<qint64> parents;
    for (qint64 uid : uids) {
        Part* part = partByUid(uid);
        MeshState* m = part ? freshMesh(part) : nullptr;
        if (!m || m->mesh->failedFaceIndices.empty()) continue;
        const TopTools_IndexedMapOfShape& faces = subShapeMap(part, TopAbs_FACE);
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (int i : m->mesh->failedFaceIndices)
            if (i >= 1 && i <= faces.Extent()) builder.Add(compound, BRepBuilderAPI_Copy(faces(i)).Shape());
        auto made = std::make_unique<Part>();
        made->kind = PrimKind::Compound;
        made->name = part->name + "_unmeshed";
        made->color = defaultColor(PrimKind::Compound);
        made->setShape(compound);
        made->parents = {part->uid};
        parents.push_back(part->uid);
        placeAtTarget(insertPart(std::move(made), targetCollection()));
    }
    if (parents.empty()) {
        showError("Nothing to publish (the objects or their meshes changed).");
        return;
    }
    journalAction({{"kind", "edit"}, {"title", "Unmeshed faces"}}, before, parents);
    updateVisibility();
    setModified(true);
}

bool MainWindow::meshedTriangles(QTreeWidgetItem* item, const meshview::Settings& others,
                                 meshexport::Triangles& out, QStringList& failed) {
    std::vector<Part*> parts;
    if (Part* p = partOf(item)) parts.push_back(p);
    else if (isCollection(item)) walk(item, [&](QTreeWidgetItem* it) { if (Part* p = partOf(it)) parts.push_back(p); });
    bool any = false;
    for (Part* p : parts) {
        if (isViewAid(p->kind) || (isEmptyShape(p->shape) && p->deadMesh.isEmpty())) continue;
        std::shared_ptr<const meshview::Mesh> mesh;
        if (MeshState* m = freshMesh(p)) {
            mesh = m->mesh;
        } else {
            QString error;
            mesh = meshview::compute(p->geometry, &others, meshLocals(p), &error);
            if (!mesh) {
                failed << p->name + ": " + error;
                continue;
            }
            // The mesh made for the export becomes the object's (issue 136), with those settings.
            std::const_pointer_cast<meshview::Mesh>(mesh)->geomKey = p->geomKey;
            p->meshSettings = others.toJson();
            myMeshes[p->id].mesh = mesh;
            setModified(true);
        }
        if (mesh->failedFaces > 0) failed << QString("%1: %2 / %3 faces not meshed").arg(p->name).arg(mesh->failedFaces).arg(mesh->faceCount);
        any = true;
        const meshview::Mesh* m = mesh.get();
        for (const meshview::Mesh::Face& f : m->faces) {
            const gp_Trsf trsf = p->placement * f.location.Transformation();
            const int offset = int(out.nodes.size());
            const Handle(Poly_Triangulation)& t = f.triangulation;
            for (int k = 1; k <= t->NbNodes(); ++k) out.nodes.push_back(t->Node(k).Transformed(trsf));
            for (int k = 1; k <= t->NbTriangles(); ++k) {
                int a, b, c;
                t->Triangle(k).Get(a, b, c);
                out.triangles.push_back({offset + a - 1, offset + b - 1, offset + c - 1});
            }
        }
        for (const auto& e : m->edges) {
            std::vector<int> line;
            for (const gp_Pnt& q : e) {
                line.push_back(int(out.nodes.size()));
                out.nodes.push_back(q.Transformed(p->placement));
            }
            out.lines.push_back(std::move(line));
        }
    }
    return any;
}

void MainWindow::setMeshesShown(const std::vector<Part*>& parts, bool shown) {
    DLOG_SLOW("MainWindow::setMeshesShown");
    const int view = activeViewId();
    QStringList never, failed;
    for (Part* part : parts) {
        MeshState* m = freshMesh(part);
        if (!shown) {
            if (m) m->views.erase(view);
        } else if (m) {
            m->views.insert(view);
        } else if (!hasMeshSettings(part)) {
            never << part->name;
            continue;
        } else {
            QString error;
            if (!computeMesh(part, &error)) {
                failed << part->name + ": " + error;
                continue;
            }
            myMeshes[part->id].views.insert(view);
        }
        updateDrawings(part);
    }
    updateVisibility();
    updateInfo();
    for (Viewer* v : myViews) v->view()->Redraw();
    QStringList message;
    if (!never.isEmpty()) message << "Never meshed (Triangulate first): " + never.join(", ");
    if (!failed.isEmpty()) message << failed.join("  ");
    if (!message.isEmpty()) showError(message.join("\n"));
}
