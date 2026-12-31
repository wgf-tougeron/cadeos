// MainWindow: the study files, import and export.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

/// The written files put into an archive (then removed); false with a message
/// in the report if it cannot.
/// The archive kind of the compression choice (1 .zip, 2 .tar.gz, 3 .gz).
archive::Kind archiveKind(int compression) {
    return compression == 1 ? archive::Kind::Zip : compression == 2 ? archive::Kind::TarGz : archive::Kind::Gz;
}

// ---------------------------------------------------------------------------
// Study files
// ---------------------------------------------------------------------------

void MainWindow::setModified(bool modified) {
    DLOG_SLOW("MainWindow::setModified");
    if (myLoading) return;
    myModified = modified;
    if (mySaveAct) mySaveAct->setEnabled(modified);
    setWindowModified(modified);
    if (modified) noteChange();  // a step for undo
    if (modified && !myParameters.empty() && !myParametersRefreshQueued) {  // (which parameters are used: grayed or not)
        myParametersRefreshQueued = true;
        QTimer::singleShot(0, this, [this] {
            myParametersRefreshQueued = false;
            refreshParametersTable();
        });
    }
}

void MainWindow::updateTitle() {
    DLOG_SLOW("MainWindow::updateTitle");
    const QString name = myStudyPath.isEmpty() ? "Untitled" : QFileInfo(myStudyPath).fileName();
    QString title = name + "[*] - Cadeos";
    if (!myDevStudyPath.isEmpty()) title += "  [development mode]";
    setWindowTitle(title);
    setWindowModified(myModified);
}

bool MainWindow::maybeSave() {
    DLOG_SLOW("MainWindow::maybeSave");
    if (!myModified) return true;
    const auto answer = QMessageBox::warning(
        this, "Cadeos", "The study has unsaved changes. Save them?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) return saveStudy();
    return answer == QMessageBox::Discard;
}

void MainWindow::newStudy() {
    DLOG_SLOW("MainWindow::newStudy");
    if (!maybeSave()) return;
    clearScene();
    closeExtraViews();  // a new study: one view, plain
    if (!myViews.empty())  // with the rotation mode last chosen (issue 125)
        myViews.front()->setCenterMode(
            Viewer::CenterMode(std::clamp(openSettings()->value("view/centerMode", 0).toInt(), 0, 2)));
    if (!myViews.empty()) setViewAntialiasing(myViews.front(), openSettings()->value("view/antialiasing", false).toBool());
    restoreCameras({});
    myExportFolder.clear();
    myViewBackgrounds.clear();
    applyBackground(myViewer);
    setViewSize(myViewer, QSize());
    createBaseObjects();
    myStudyPath.clear();
    myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
    updateTitle();
    resetUndo();
    myViewer->setStandardView(V3d_XnegYnegZpos);
}

void MainWindow::openStudy() {
    DLOG_SLOW("MainWindow::openStudy");
    if (!maybeSave()) return;
    const QString path = QFileDialog::getOpenFileName(this, "Open study", QString(),
                                                      study::kFileFilter);
    if (path.isEmpty()) return;
    openStudyFile(path);
}

/// Opens a study (File > Open, or given on the command line); a message if it cannot.
bool MainWindow::openStudyFile(const QString& path, QString* errorOut) {
    DLOG_SLOW("MainWindow::openStudyFile");
    QString error;
    if (!QFileInfo::exists(path)) error = "No such file.";
    else if (readStudy(path, nullptr, &error)) {
        myStudyPath = QFileInfo(path).absoluteFilePath();
        myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
        updateTitle();
        return true;
    }
    if (errorOut) *errorOut = error;
    else QMessageBox::warning(this, "Open study", "Could not open\n" + path + "\n\n" + error);
    return false;
}

bool MainWindow::saveStudy() {
    DLOG_SLOW("MainWindow::saveStudy");
    return myStudyPath.isEmpty() ? saveStudyAs() : saveStudyTo(myStudyPath);
}

bool MainWindow::saveStudyAs() {
    DLOG_SLOW("MainWindow::saveStudyAs");
    QString path = QFileDialog::getSaveFileName(
        this, "Save study as", myStudyPath.isEmpty() ? "untitled.cdos" : myStudyPath,
        study::kFileFilter);
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path += QString(".") + study::kSuffix;
    return saveStudyTo(path);
}

bool MainWindow::saveStudyTo(const QString& path) {
    DLOG_SLOW("MainWindow::saveStudyTo");
    // Save the final positions; Triangulate stays open (saving must not triangulate, issue 175).
    if (!(myPanel && myOp == Op::Triangulate)) finishOperation();
    QString error;
    if (!writeStudy(path, QJsonObject(), &error)) {
        QMessageBox::warning(this, "Save study", "Could not save\n" + path + "\n\n" + error);
        return false;
    }
    myStudyPath = path;
    myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
    // The log takes the study's name, next to it (issue 215; not the development session's).
    if (myDevStudyPath.isEmpty()) {
        const QFileInfo study(path);
        dlog::moveTo(study.absoluteDir().filePath(study.completeBaseName() + ".log"));
    }
    updateTitle();
    statusBar()->showMessage("Saved " + path, 5000);
    return true;
}

/// Writes the current scene to a study file. extraAppData is merged into the
/// application data (used by the development mode).
bool MainWindow::writeStudy(const QString& path, const QJsonObject& extraAppData, QString* error) {
    DLOG_SLOW("MainWindow::writeStudy");
    std::function<study::EntryToSave(QTreeWidgetItem*)> entryOf = [&](QTreeWidgetItem* it) {
        study::EntryToSave e;
        e.uid = itemUid(it);
        if (isLabel(it)) {
            e.label = true;
            e.collection = it->text(kColName);
            e.labelStyle = it->data(kColName, kRoleLabel).toString();
            return e;
        }
        if (const Part* p = partOf(it)) {
            e.part = p;
            for (int j = 0; j < it->childCount(); ++j) e.children.push_back(entryOf(it->child(j)));  // groups
            return e;
        }
        e.collection = it->text(kColName);
        e.collectionVisible = it->data(kColName, kRoleCollVisible).toBool();
        e.collectionViews = collectionViews(it);
        e.collectionSelectable = isCollectionSelectable(it);
        e.collectionLocked = it->data(kColName, kRoleCollLocked).toBool();
        e.collectionHighlight = it->data(kColName, kRoleHighlighted).toString();
        e.collectionExpanded = it->isExpanded();
        for (int j = 0; j < it->childCount(); ++j) e.children.push_back(entryOf(it->child(j)));
        return e;
    };
    std::vector<study::EntryToSave> entries;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) entries.push_back(entryOf(myTree->topLevelItem(i)));
    // The target collection: its path of indices from the root.
    QJsonArray activePath;
    for (QTreeWidgetItem* c = myActiveCollection; c; c = c->parent())
        activePath.prepend(c->parent() ? c->parent()->indexOfChild(c) : myTree->indexOfTopLevelItem(c));

    study::Content content;
    content.view = myViewer->cameraState();
    QJsonObject counters;
    for (const auto& [kind, n] : myCounters) counters[prim::kindId(kind)] = n;
    content.app["counters"] = counters;
    QJsonObject names;
    for (const auto& [base, n] : myNameCounters) names[base] = n;
    content.app["nameCounters"] = names;
    content.app["collectionCounter"] = myCollectionCounter;
    content.app["activeCollection"] = activePath;  // indices from the root; empty: none
    content.app["views"] = viewsState();
    content.app["cameras"] = camerasState();
    content.app["nextUid"] = myNextUid;
    if (!myExportFolder.isEmpty()) content.app["exportFolder"] = myExportFolder;
    content.app["journal"] = myJournal;
    if (!myParameters.empty()) content.app["parameters"] = parametersJson();
    for (auto it = extraAppData.begin(); it != extraAppData.end(); ++it)
        content.app[it.key()] = it.value();

    if (!study::save(path, entries, content, error)) return false;
    for (const auto& up : myParts) up->meshChanged = false;  // saved with their meshes
    return true;
}

/// Replaces the current scene with the content of a study file.
/// On failure the current scene is left untouched.
bool MainWindow::readStudy(const QString& path, QJsonObject* appData, QString* error) {
    DLOG_SLOW("MainWindow::readStudy");
    std::vector<study::LoadedEntry> entries;
    study::Content content;
    if (!study::load(path, entries, content, error)) return false;

    myLoading = true;
    clearScene();
    closeExtraViews();  // the study's own views come back below
    std::function<void(study::LoadedEntry&, QTreeWidgetItem*)> add = [&](study::LoadedEntry& entry,
                                                                         QTreeWidgetItem* parent) {
        if (entry.part) {
            QTreeWidgetItem* item = insertPart(std::move(entry.part), parent);
            for (auto& child : entry.children) add(child, item);  // its groups
            return;
        }
        if (entry.label) {
            setItemUid(addLabel(entry.collection, entry.labelStyle, parent), entry.uid);
            return;
        }
        QTreeWidgetItem* item = addCollection(entry.collection, entry.collectionVisible,
                                              entry.collectionSelectable, parent);
        setItemUid(item, entry.uid);
        item->setData(kColName, kRoleCollLocked, entry.collectionLocked);
        if (!entry.collectionHighlight.isEmpty()) item->setData(kColName, kRoleHighlighted, entry.collectionHighlight);
        setCollectionViews(item, entry.collectionViews);
        for (auto& child : entry.children) add(child, item);
        item->setExpanded(entry.collectionExpanded);  // as it was saved
    };
    for (auto& entry : entries) add(entry, nullptr);
    // Target collection: a path of indices (older files: a top-level index).
    const QJsonValue active = content.app["activeCollection"];
    QJsonArray activePath = active.isArray() ? active.toArray() : QJsonArray();
    if (!active.isArray() && active.toInt(-1) >= 0) activePath.append(active.toInt());
    QTreeWidgetItem* target = nullptr;
    for (int k = 0; k < activePath.size(); ++k) {
        const int index = activePath[k].toInt();
        target = k == 0 ? myTree->topLevelItem(index) : (target ? target->child(index) : nullptr);
    }
    if (target) setActiveCollection(target);  // a folder, an object or a label
    const QJsonObject counters = content.app["counters"].toObject();
    for (auto it = counters.begin(); it != counters.end(); ++it) {
        PrimKind kind;
        if (prim::kindFromId(it.key(), kind)) myCounters[kind] = it.value().toInt();
    }
    const QJsonObject names = content.app["nameCounters"].toObject();
    for (auto it = names.begin(); it != names.end(); ++it) myNameCounters[it.key()] = it.value().toInt();
    myCollectionCounter =
        std::max(myCollectionCounter, content.app["collectionCounter"].toInt());
    restoreViews(content.app["views"].toObject());
    restoreCameras(content.app["cameras"].toArray());
    myNextUid = std::max<qint64>(1, content.app["nextUid"].toInteger(1));
    giveItemUids();  // (an older study: its folders and labels get theirs now, after the objects')
    myExportFolder = content.app["exportFolder"].toString();
    giveUids();
    myJournal = content.app["journal"].toArray();
    readGhosts(content.app["ghosts"].toArray());
    for (const auto& up : myParts)  // (a point made on the fly in the void before it got a recipe: one, so that Edit moves it)
        if (up->ghost && up->kind == PrimKind::Point && !up->hasRemake())
            up->remake = pointRemake(gp_Pnt(up->base[0], up->base[1], up->base[2]));
    readParameters(content.app["parameters"].toArray());
    for (const auto& up : myParts)  // (a Part's shape: its pieces', not saved)
        if (up->kind == PrimKind::PartFile) syncPartFileShape(up.get());
    if (!myHeadless) QTimer::singleShot(0, this, [this] { checkPartFiles(); });  // (their files changed meanwhile?)
    for (int i = 0; i < myJournal.size(); ++i) {  // (no times kept: older journals had them)
        QJsonObject e = myJournal[i].toObject();
        if (e.remove("time"), true) myJournal[i] = e;
    }
    scheduleJournal();
    flattenFolderFlags();  // older studies: what their folders hid, deactivated or locked
    updateVisibility();
    refreshGhostTree();  // the ghosts' rows hidden (issue 240)
    myTree->clearSelection();
    myLoading = false;

    // Restore the camera once the window has its final size (older studies: the
    // active view's only; otherwise every view's, restoreViews).
    const QJsonObject view = content.view;
    if (!content.app.contains("views")) {
        if (view.isEmpty())
            QTimer::singleShot(0, myViewer, &Viewer::fitAll);
        else
            QTimer::singleShot(0, myViewer, [this, view] { myViewer->setCameraState(view); });
    }

    if (appData) *appData = content.app;
    resetUndo();
    return true;
}

// ---------------------------------------------------------------------------
// File: BREP import / export
// ---------------------------------------------------------------------------

void MainWindow::importShapes() {
    DLOG_SLOW("MainWindow::importShapes");
    const QStringList files =
        QFileDialog::getOpenFileNames(this, "Import", studyFolder(), shapeio::importFilter());
    if (files.isEmpty()) return;
    importFiles(files);
}

/// Files dropped on the window: imported (a study: opened).
void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* event) {
    QStringList files;
    for (const QUrl& url : event->mimeData()->urls())
        if (url.isLocalFile()) files << url.toLocalFile();
    if (files.isEmpty()) return;
    event->acceptProposedAction();
    // Not while the drop is delivered (the import can take long).
    QTimer::singleShot(0, this, [this, files] {
        QStringList shapes;
        for (const QString& f : files) {
            const QString suffix = QFileInfo(f).suffix().toLower();
            if (isLibraryEntry(f)) {  // an entry of the library: imported (where, its parameters)
                startLibraryImport(f);
                return;
            }
            if (suffix == "cdos" || suffix == "cadeos") {
                if (maybeSave()) openStudyFile(f);
                return;
            }
            shapes << f;
        }
        importFiles(shapes);
    });
}

void MainWindow::importFiles(const QStringList& files, QStringList* failedOut) {
    finishOperation();

    QStringList failed;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString& file : files) {
        const std::set<int> before = partIds();
        struct Journal {  // the file's objects, once made
            MainWindow* w;
            const std::set<int>& before;
            QString file;
            ~Journal() { w->journalAction({{"kind", "import"}, {"title", "Import"}, {"file", file}}, before); }
        } journal{this, before, QFileInfo(file).fileName()};
        std::vector<shapeio::Item> items;
        bool assembly = false;
        QString error;
        const QString suffix = QFileInfo(file).suffix().toLower();
        static const QStringList images{"png", "jpg", "jpeg", "bmp", "gif", "tif", "tiff", "webp"};
        if (images.contains(suffix)) {  // a face showing it
            if (QImage(file).isNull()) failed << QFileInfo(file).fileName() + ": cannot be read";
            else importImage(file);
            continue;
        }
        if (suffix == "csv" || suffix == "xyz" || suffix == "txt") {  // a point cloud
            if (!importPointCloud(file, &error)) failed << QFileInfo(file).fileName() + ": " + error;
            continue;
        }
        // A mesh (STL, OBJ, VTK): a "dead" object, its triangles only (no geometry), always shown as its mesh.
        if (suffix == "stl" || suffix == "obj" || suffix == "vtk") {
            int triangles = 0;
            const QByteArray mesh = meshimport::read(file, &error, &triangles);
            if (mesh.isEmpty()) {
                failed << QFileInfo(file).fileName() + ": " + error;
                continue;
            }
            auto part = std::make_unique<Part>();
            part->kind = PrimKind::Imported;
            part->name = QFileInfo(file).completeBaseName();
            TopoDS_Compound none;
            BRep_Builder().MakeCompound(none);
            part->setShape(none);
            part->deadMesh = mesh;
            part->sourceFile = file;
            addPart(std::move(part));
            continue;
        }
        if (!shapeio::readItems(file, items, assembly, &error)) {
            failed << QFileInfo(file).fileName() + ": " + error;
            continue;
        }
        const QString base = QFileInfo(file).completeBaseName();
        auto makePart = [&](const shapeio::Item& item, const QString& fallbackName) {
            auto part = std::make_unique<Part>();
            part->kind = PrimKind::Imported;
            part->name = item.name.isEmpty() ? fallbackName : item.name;
            part->color = item.hasColor ? item.color : defaultColor(PrimKind::Imported);
            part->setShape(item.shape);
            part->sourceFile = file;
            return part;
        };
        if (!assembly) {  // one object, in the active collection
            auto part = makePart(items.front(), base);
            const Quantity_Color color = part->color;
            addPart(std::move(part));
            myParts.back()->color = color;  // keep the file's color (addPart sets the default)
            recolor(myParts.back().get());
            continue;
        }
        // An assembly: a collection named after the file, one object per part,
        // one sub-collection per sub-assembly (any depth).
        QTreeWidgetItem* coll = addCollection(base);
        std::map<QString, QTreeWidgetItem*> subs;  // path of keys -> collection
        int index = 0;
        for (const shapeio::Item& item : items) {
            QTreeWidgetItem* parent = coll;
            QString key;
            for (const auto& [name, id] : item.assemblies) {
                key += "/" + id;
                auto found = subs.find(key);
                if (found == subs.end())
                    found = subs.emplace(key, addCollection(name.isEmpty() ? QString("Assembly") : name,
                                                            true, true, parent)).first;
                parent = found->second;
            }
            insertPart(makePart(item, QString("%1_%2").arg(base).arg(++index)), parent);
        }
        coll->setExpanded(true);
    }
    updateVisibility();
    setModified(true);
    QApplication::restoreOverrideCursor();
    myViewer->fitAll();
    if (failedOut) *failedOut = failed;
    else if (!failed.isEmpty())
        QMessageBox::warning(this, "Import", "Could not import:\n" + failed.join("\n"));
}

/// Assembly tree of a tree item: a collection is an assembly of its content
/// (recursively), an object is a part.
shapeio::AssemblyNode MainWindow::assemblyNode(QTreeWidgetItem* item) const {
    DLOG_SLOW("MainWindow::assemblyNode");
    shapeio::AssemblyNode node;
    node.name = item->text(kColName);
    if (const Part* p = partOf(item)) {
        node.shape = p->shape;
        node.color = p->color;
        return node;
    }
    for (int i = 0; i < item->childCount(); ++i) node.children.push_back(assemblyNode(item->child(i)));
    return node;
}

// ---------------------------------------------------------------------------
// Export (one file per selected item) and batch export
// ---------------------------------------------------------------------------

namespace {
// Mesh formats first (STL, VTK, OBJ: index <= kLastMeshFormat), then the B-Rep ones.
const QStringList kExportFormats = {"STL", "VTK", "OBJ", "BREP", "STEP", "IGES"};
const QStringList kExportSuffixes = {"stl", "vtk", "obj", "brep", "step", "iges"};
constexpr int kLastMeshFormat = 2;
constexpr int kStepFormat = 4;
/// Format index (kExportFormats) of a file name; -1 if unknown.
int exportFormatOf(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "stl") return 0;
    if (ext == "vtk") return 1;
    if (ext == "obj") return 2;
    if (ext == "brep" || ext == "brp") return 3;
    if (ext == "step" || ext == "stp") return 4;
    if (ext == "iges" || ext == "igs") return 5;
    return -1;
}
QString exportFilter() {
    return "All supported (*.stl *.vtk *.obj *.brep *.brp *.step *.stp *.iges *.igs);;STL (*.stl);;VTK (*.vtk);;OBJ (*.obj);;"
           "BREP (*.brep *.brp);;STEP (*.step *.stp);;IGES (*.iges *.igs)";
}
QString fileNameOf(QString name) {
    name.replace('/', '_');
    return name.isEmpty() ? QString("object") : name;
}
}  // namespace

/// The selected tree items, in tree order: an object, or a folder (one file
/// with all its content: it does not stand for its objects one by one).
std::vector<MainWindow::ExportItem> MainWindow::batchExportItems(const QString& separator) const {
    std::vector<ExportItem> items;
    std::function<void(QTreeWidgetItem*, QStringList)> walk = [&](QTreeWidgetItem* it, QStringList folders) {
        if (Part* p = partOf(it)) {
            if (!it->isSelected()) return;
            ExportItem e;
            e.item = it;
            e.name = p->name;
            // A "/" in the separator makes sub-folders (issue 144); a "/" in a name does not.
            folders << p->name;
            for (QString& f : folders) f.replace('/', '_');
            e.pathName = folders.join(separator);
            e.shape = p->shape;
            items.push_back(e);
            return;
        }
        if (isLabel(it)) return;
        if (it->isSelected()) folders << it->text(kColName);  // only the selected folders name the files
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i), folders);
    };
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) walk(myTree->topLevelItem(i), {});
    return items;
}

std::vector<MainWindow::ExportItem> MainWindow::exportItems() const {
    DLOG_SLOW("MainWindow::exportItems");
    std::vector<ExportItem> items;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (it->isSelected() && (isCollection(it) || partOf(it))) {
            ExportItem e;
            e.item = it;
            e.folder = isCollection(it);
            e.name = it->text(kColName);
            e.pathName = e.name;
            for (QTreeWidgetItem* c = it->parent(); c; c = c->parent()) e.pathName = c->text(kColName) + e.pathName;
            if (e.folder) {
                TopoDS_Compound compound;
                BRep_Builder builder;
                builder.MakeCompound(compound);
                bool any = false;
                for (const Part* p : partsBelow(it))
                    if (!p->shape.IsNull() && !isViewAid(p->kind)) {
                        builder.Add(compound, p->shape);
                        any = true;
                    }
                if (any) e.shape = compound;
            } else if (const Part* p = partOf(it); p && !isViewAid(p->kind)) {
                e.shape = p->shape;
            }
            items.push_back(e);
        }
        for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
    };
    for (int k = 0; k < myTree->topLevelItemCount(); ++k) walk(myTree->topLevelItem(k));
    return items;
}

/// The export options (remembered): for the batch export the folder and the
/// format too; the mesh (STL, VTK): a level or a deflection and an angle, ASCII,
/// units. `sample`: an item the level's values are shown for. False if cancelled.
/// Where Import / Export dialogs start (issue 178): the study file's folder, else (not saved yet) the current directory.
QString MainWindow::studyFolder() const {
    return myStudyPath.isEmpty() ? QDir::currentPath() : QFileInfo(myStudyPath).absolutePath();
}

bool MainWindow::exportOptionsDialog(bool batch, const ExportItem& sample, ExportChoices& c, bool meshFormat) {
    QLineEdit* separatorEdit = nullptr;  // batch export only
    DLOG_SLOW("MainWindow::exportOptionsDialog");
    const auto settings = openSettings();
    // The folder of this study's batch exports (issue 160): its own, else the study file's folder (unsaved:
    // the current directory).
    c.folder = !myExportFolder.isEmpty()       ? myExportFolder
               : !myStudyPath.isEmpty()        ? QFileInfo(myStudyPath).absolutePath()
                                               : QDir::currentPath();
    c.format = std::max<int>(0, kExportFormats.indexOf(settings->value("export/format", "STL").toString()));
    c.meshSettings = QJsonDocument::fromJson(settings->value("export/meshSettings").toString().toUtf8()).object();
    c.mesh.level = meshview::Settings::fromJson(c.meshSettings).level;
    c.ascii = settings->value("export/ascii", false).toBool();
    c.units = settings->value("export/units", 0).toInt();
    c.compression = settings->value("export/compression", 0).toInt();
    c.archiveName = settings->value("export/archiveName", "cadeos-export").toString();
    c.separator = settings->value("export/separator", "_").toString();
    c.archiveEach = settings->value("export/archiveEach", true).toBool();

    QDialog dialog(this);
    dialog.setWindowTitle(batch ? "Batch export" : "Export options");
    auto* form = new QFormLayout(&dialog);
    auto* folder = new QLineEdit(c.folder);
    auto* format = new QComboBox;
    format->addItems(kExportFormats);
    format->setCurrentIndex(c.format);
    if (batch) {
        auto* browse = new QPushButton("Browse...");
        auto* folderRow = new QHBoxLayout;
        folderRow->addWidget(folder, 1);
        folderRow->addWidget(browse);
        connect(browse, &QPushButton::clicked, &dialog, [&] {
            // The files are shown too: what the export would overwrite.
            const QString dir = QFileDialog::getExistingDirectory(&dialog, "Output folder", folder->text(),
                                                                  QFileDialog::DontUseNativeDialog);
            if (!dir.isEmpty()) folder->setText(dir);
        });
        form->addRow("Folder", folderRow);
        separatorEdit = new QLineEdit(c.separator);  // the file names: the selected folders' and the object's
        form->addRow("Name separator", separatorEdit);
        form->addRow("Format", format);
    } else {
        format->hide();
    }
    // The objects without a mesh of their own (Mesh menu) are meshed with these: Triangulate's
    // options, from the same list (meshview::options).
    const QJsonObject meshStart = meshview::Settings::fromJson(c.meshSettings).toJson();
    std::vector<std::pair<meshview::Option, QWidget*>> meshEdits;
    std::vector<std::pair<QString, QLayout*>> meshRows;
    NumberEdit* level = nullptr;  // (for the note below)
    auto* mesherCombo = new QComboBox;  // the mesher: only its options are shown
    mesherCombo->addItems(meshview::meshers());
    mesherCombo->setCurrentIndex(std::max(0, int(meshview::meshers().indexOf(meshStart["mesher"].toString()))));
    {
        auto* row = new QHBoxLayout;
        row->addWidget(mesherCombo, 1);
        meshRows.emplace_back("Mesher", row);
    }
    for (const meshview::Option& o : meshview::options()) {
        if (o.kind == meshview::Option::Kind::Check) {
            auto* box = new QCheckBox;
            box->setChecked(meshStart[o.name].toBool());
            auto* row = new QHBoxLayout;
            row->addWidget(box, 1);
            meshEdits.emplace_back(o, box);
            meshRows.emplace_back(o.label, row);
            continue;
        }
        if (o.kind == meshview::Option::Kind::Choice) {
            auto* combo = new QComboBox;
            combo->addItems(o.items);
            combo->setCurrentIndex(std::max(0, int(o.items.indexOf(meshStart[o.name].toString()))));
            auto* row = new QHBoxLayout;
            row->addWidget(combo, 1);
            meshEdits.emplace_back(o, combo);
            meshRows.emplace_back(o.label, row);
            continue;
        }
        auto* edit = new NumberEdit(meshStart[o.name].toDouble());
        edit->setStep(o.step);
        auto* row = new QHBoxLayout;
        row->addWidget(edit, 1);
        const double step = o.step;
        for (int delta : {-1, 1}) {
            if (o.kind == meshview::Option::Kind::Number) break;  // (a plain number: no - / +)
            auto* b = new QToolButton;
            b->setText(delta < 0 ? QString::fromUtf8("−") : QString("+"));
            b->setAutoRepeat(true);
            connect(b, &QToolButton::clicked, edit, [edit, delta, step] {
                bool ok = false;
                const double v = edit->value(&ok);
                if (ok) edit->setValue(std::round(v / step) * step + delta * step);
            });
            row->addWidget(b);
        }
        meshEdits.emplace_back(o, edit);
        meshRows.emplace_back(o.label, row);
        if (o.name == "level") level = edit;
    }
    auto* levelNote = new QLabel;
    auto* ascii = new QCheckBox("ASCII");
    ascii->setChecked(c.ascii);
    auto* units = new QComboBox;
    units->addItems({"Model", "Millimeters", "Meters"});
    units->setCurrentIndex(c.units);
    auto* meshBox = new QWidget;
    auto* meshForm = new QFormLayout(meshBox);
    meshForm->setContentsMargins(0, 0, 0, 0);
    for (const auto& [label, row] : meshRows) meshForm->addRow(label, row);
    // The rows of the options of the mesher chosen only.
    auto showMesherRows = [meshForm, mesherCombo, &meshEdits, &meshRows] {
        for (size_t i = 0; i < meshEdits.size(); ++i)  // (meshRows: the mesher's row first)
            meshForm->setRowVisible(meshRows[i + 1].second, meshEdits[i].first.forMesher(mesherCombo->currentText()));
    };
    showMesherRows();
    connect(mesherCombo, &QComboBox::currentIndexChanged, &dialog, showMesherRows);
    meshForm->addRow("", levelNote);
    meshForm->addRow("", ascii);
    meshForm->addRow("Units", units);
    form->addRow(meshBox);
    // Compression: each file in its own archive, or all of them in one (named here).
    auto* compression = new QComboBox;
    compression->addItems({"No", ".zip", ".tar.gz", ".gz"});
    compression->setCurrentIndex(std::clamp(c.compression, 0, 3));
    form->addRow("Compress", compression);
    auto* grouping = new QComboBox;
    grouping->addItems({"One archive per file", "One archive for all"});
    grouping->setCurrentIndex(c.archiveEach ? 0 : 1);
    form->addRow("Archives", grouping);
    auto* archiveName = new QLineEdit(c.archiveName);
    form->addRow("Archive name", archiveName);

    // What the level gives, for one of the shapes (it depends on each one's size).
    auto update = [&] {
        bool ok = false;
        const double n = level ? level->value(&ok) : 0;
        double d = 0, a = 0;
        if (ok && !sample.shape.IsNull()) meshexport::levelValues(sample.shape, n, d, a);
        levelNote->setText(ok ? QString("10^-%1 of each object's size (%2: deflection %3, angle %4%5)")
                                    .arg(n).arg(sample.name).arg(d, 0, 'g', 3).arg(a, 0, 'g', 3)
                                    .arg(QString::fromUtf8("°"))
                              : QString());
        meshBox->setEnabled(batch ? format->currentIndex() <= kLastMeshFormat : meshFormat);
        if (compression->currentIndex() == 3) grouping->setCurrentIndex(0);  // .gz: one file each
        grouping->setEnabled(compression->currentIndex() > 0 && compression->currentIndex() != 3);
        archiveName->setEnabled(compression->currentIndex() > 0 && grouping->currentIndex() == 1);
    };
    if (level) connect(level, &NumberEdit::edited, &dialog, update);
    connect(format, &QComboBox::currentIndexChanged, &dialog, update);
    connect(compression, &QComboBox::currentIndexChanged, &dialog, update);
    connect(grouping, &QComboBox::currentIndexChanged, &dialog, update);
    update();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return false;

    // The meshing options, read back by name (invalid numbers: refused below).
    bool levelOk = true;
    QJsonObject meshValues{{"mesher", mesherCombo->currentText()}};
    for (const auto& [o, w] : meshEdits) {
        if (!o.forMesher(mesherCombo->currentText())) continue;
        if (auto* box = qobject_cast<QCheckBox*>(w)) {
            meshValues[o.name] = box->isChecked();
        } else if (auto* combo = qobject_cast<QComboBox*>(w)) {
            meshValues[o.name] = combo->currentText();
        } else if (auto* edit = qobject_cast<NumberEdit*>(w)) {
            bool ok = false;
            const double v = edit->value(&ok);
            if (ok) meshValues[o.name] = v;
            else levelOk = false;
        }
    }
    c.folder = folder->text();
    c.format = format->currentIndex();
    c.mesh.absolute = false;
    if (levelOk) {
        c.meshSettings = meshValues;
        c.mesh.level = meshview::Settings::fromJson(meshValues).level;
    }
    c.ascii = ascii->isChecked();
    c.units = units->currentIndex();
    c.compression = compression->currentIndex();
    c.archiveEach = grouping->currentIndex() == 0;
    c.archiveName = archiveName->text().trimmed().isEmpty() ? QString("cadeos-export") : archiveName->text().trimmed();
    if (batch && separatorEdit) c.separator = separatorEdit->text();  // anything, several characters too (even nothing)
    // Remembered for the next time.
    if (batch) {
        if (myExportFolder != c.folder) {  // this study's (saved with it)
            myExportFolder = c.folder;
            setModified(true);
        }
        settings->setValue("export/format", kExportFormats[c.format]);
    }
    settings->setValue("export/meshSettings", QString::fromUtf8(QJsonDocument(c.meshSettings).toJson(QJsonDocument::Compact)));
    settings->setValue("export/ascii", c.ascii);
    settings->setValue("export/units", c.units);
    settings->setValue("export/compression", c.compression);
    settings->setValue("export/archiveEach", c.archiveEach);
    settings->setValue("export/archiveName", c.archiveName);
    settings->setValue("export/separator", c.separator);
    if (!levelOk && (batch ? c.format <= kLastMeshFormat : meshFormat)) {
        QMessageBox::warning(this, "Export", "The mesh values are not numbers.");
        return false;
    }
    return true;
}

/// Writes one item: STL / VTK: its faces meshed; STEP and a folder: an assembly
/// (its folders are sub-assemblies, names and colors); otherwise its shape (a
/// folder: a compound of its content). Results go into the report's lists.
void MainWindow::writeExportItem(const QString& givenPath, int format, const ExportItem& item, const ExportChoices& c,
                                 ExportReport& report) {
    DLOG_SLOW("MainWindow::writeExportItem");
    QString path = givenPath;
    // STL holds triangles only: a shape without faces (edges, points) goes to VTK instead (issue 112), its edges
    // cut into separate segments like STL's triangles (issue 238).
    bool segments = false;
    // Imported meshes (dead objects) in it: written as they are (their shapes are empty).
    bool dead = false;
    if (const Part* p = partOf(item.item)) dead = !p->deadMesh.isEmpty();
    else if (item.item && isCollection(item.item))
        walk(item.item, [&](QTreeWidgetItem* it) { if (const Part* q = partOf(it); q && !q->deadMesh.isEmpty()) dead = true; });
    if (!dead && format == 0 && !item.shape.IsNull() && !TopExp_Explorer(item.shape, TopAbs_FACE).More() &&
        TopExp_Explorer(item.shape, TopAbs_VERTEX).More()) {
        format = 1;
        segments = true;
        const QFileInfo info(path);
        path = info.dir().filePath(info.completeBaseName() + ".vtk");
    }
    const QString label = QFileInfo(path).fileName();
    const bool mesh = format <= kLastMeshFormat;
    // STL: faces only; VTK, OBJ: faces, edges (polylines) or points.
    if (!(dead && mesh) && (item.shape.IsNull() || (format == 0 && !TopExp_Explorer(item.shape, TopAbs_FACE).More()) ||
                            ((format == 1 || format == 2) && !TopExp_Explorer(item.shape, TopAbs_VERTEX).More()))) {
        report.skipped << item.name;
        return;
    }
    // Its folder is made when missing (a "/" in the batch export separator: sub-folders).
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        report.failed << QString("%1: its folder cannot be made").arg(label);
        return;
    }
    QString error;
    bool ok = false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (mesh) {
        const double modelMeters = myUnitMeters ? 1.0 : 0.001;
        const double scale = c.units == 1 ? modelMeters / 0.001 : c.units == 2 ? modelMeters : 1.0;
        meshexport::Report r;
        // Each object meshed in Cadeos (Mesh menu): its mesh as it is (what is seen is what is
        // written); the others meshed with the export's settings (like Triangulate).
        meshexport::Triangles triangles;
        const auto fileFormat = format == 0   ? meshexport::Format::Stl
                                : format == 2 ? meshexport::Format::Obj
                                : segments    ? meshexport::Format::VtkSegments
                                              : meshexport::Format::Vtk;
        meshview::Settings others = meshview::Settings::fromJson(c.meshSettings);
        QStringList failed;
        if (meshedTriangles(item.item, others, triangles, failed)) {
            ok = meshexport::writeTriangles(path, fileFormat, triangles, c.ascii, scale, r, &error);
            bool closed = false;  // open triangle edges are holes only in closed shells
            for (TopExp_Explorer e(item.shape, TopAbs_SHELL); e.More() && !closed; e.Next())
                closed = BRep_Tool::IsClosed(e.Current());
            if (!closed) r.openEdges = 0;
        } else {
            error = failed.isEmpty() ? QString("Nothing to mesh.") : failed.join("; ");
        }
        for (const QString& f : failed) r.warnings << f;
        if (ok && r.needles > 0) r.warnings << QString("%1 needle-like triangle(s) (nearly no area)").arg(r.needles);
        if (ok && r.openEdges > 0) report.holes << QString("%1: %2 open triangle edges").arg(label).arg(r.openEdges);
        for (const QString& w : r.warnings) report.meshWarnings << QString("%1: %2").arg(label, w);
        dlog::write("export", QString("%1: %2 triangles, %3 degenerate dropped, %4 open edges")
                                  .arg(path).arg(r.triangles).arg(r.degenerate).arg(r.openEdges));
    } else if (format == kStepFormat && item.folder) {
        ok = shapeio::writeStepAssembly(path, assemblyNode(item.item), &error);
    } else {
        ok = shapeio::write(path, item.shape, &error);
    }
    QApplication::restoreOverrideCursor();
    if (ok) {
        report.written << label;
        report.paths << path;
    } else {
        report.failed << QString("%1: %2").arg(label, error);
    }
}

/// A file's own archive: name.zip / name.tar.gz, or name.stl.gz (.gz keeps the extension).
static QString perFileArchive(const QFileInfo& info, int compression) {
    const archive::Kind kind = archiveKind(compression);
    return info.dir().filePath((kind == archive::Kind::Gz ? info.fileName() : info.completeBaseName()) +
                               archive::suffix(kind));
}

static bool compressInto(const QString& archivePath, int compression, const QStringList& files, QStringList& failed,
                         const QString& base = {}) {
    QString error;
    const archive::Kind kind = archiveKind(compression);
    if (!archive::write(archivePath, kind, files, &error, base)) {
        failed << QString("%1: %2").arg(QFileInfo(archivePath).fileName(), error);
        return false;
    }
    for (const QString& f : files) QFile::remove(f);
    return true;
}

/// The end of an export: a message when something is worth telling, otherwise
/// the status line.
void MainWindow::showExportReport(const QString& title, const QString& where, const ExportReport& r) {
    updateVisibility();  // meshes made by the export: the tree's mesh icons
    DLOG_SLOW("MainWindow::showExportReport");
    if (r.skipped.isEmpty() && r.renamed.isEmpty() && r.holes.isEmpty() && r.failed.isEmpty() && r.meshWarnings.isEmpty()) {
        statusBar()->showMessage(QString("%1 file(s) written in %2").arg(r.written.size()).arg(where), 6000);
        return;
    }
    QString text = QString("%1 file(s) written in\n%2").arg(r.written.size()).arg(where);
    auto section = [&](const QString& head, const QStringList& lines) {
        if (lines.isEmpty()) return;
        QStringList shown = lines.mid(0, 15);
        if (lines.size() > 15) shown << QString("... (%1 more)").arg(lines.size() - 15);
        text += "\n\n" + head + "\n" + shown.join("\n");
    };
    section("Not exported (nothing to write in this format):", r.skipped);
    section("Renamed (same name as another):", r.renamed);
    section("Not watertight (closed shells or solids with holes in their mesh):", r.holes);
    section("Meshed with trouble (the file is written):", r.meshWarnings);
    section("Failed:", r.failed);
    QMessageBox::information(this, title, text);
}

/// The image of a view (its size), in a file whose format is its extension
/// (PNG by default; JPEG, BMP...).
void MainWindow::saveViewImage(Viewer* view) {
    DLOG_SLOW("MainWindow::saveViewImage");
    const auto settings = openSettings();
    const QString dir = settings->value("image/lastDir", QDir::homePath()).toString();
    QString suffix = settings->value("image/lastSuffix", "png").toString();
    // The name proposed: view.png, or view-2.png, view-3.png... the first one not there yet.
    QString proposed = QDir(dir).filePath("view." + suffix);
    for (int n = 2; QFileInfo::exists(proposed); ++n) proposed = QDir(dir).filePath(QString("view-%1.%2").arg(n).arg(suffix));
    QString file = QFileDialog::getSaveFileName(this, "Save image of the view", proposed,
                                                "Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp)");
    if (file.isEmpty()) return;
    if (QFileInfo(file).suffix().isEmpty()) file += ".png";
    settings->setValue("image/lastDir", QFileInfo(file).absolutePath());
    settings->setValue("image/lastSuffix", QFileInfo(file).suffix().toLower());
    // Options: the axes trihedron, the background (remembered).
    QDialog options(this);
    options.setWindowTitle("Save image");
    auto* form = new QFormLayout(&options);
    auto* axes = new QCheckBox("Axes (lower left corner)");
    axes->setChecked(settings->value("image/trihedron", true).toBool());
    form->addRow(axes);
    auto* cube = new QCheckBox("Orientation cube (lower right corner)");
    cube->setChecked(settings->value("image/viewCube", true).toBool());
    form->addRow(cube);
    auto* background = new QComboBox;
    background->addItems({"As in the view", "White", "Transparent"});
    background->setCurrentIndex(settings->value("image/background", 0).toInt());
    form->addRow("Background", background);
    // JPEG: its quality (0 smallest file .. 100 best image), remembered.
    const bool jpeg = QFileInfo(file).suffix().toLower() == "jpg" || QFileInfo(file).suffix().toLower() == "jpeg";
    auto* quality = new QSpinBox;
    quality->setRange(0, 100);
    quality->setValue(settings->value("image/jpegQuality", 92).toInt());
    if (jpeg) form->addRow("JPEG quality (0-100)", quality);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &options, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &options, &QDialog::reject);
    form->addRow(buttons);
    if (options.exec() != QDialog::Accepted) return;
    settings->setValue("image/trihedron", axes->isChecked());
    settings->setValue("image/viewCube", cube->isChecked());
    settings->setValue("image/background", background->currentIndex());
    if (jpeg) settings->setValue("image/jpegQuality", quality->value());
    const auto suffixOf = QFileInfo(file).suffix().toLower();
    const QString noAlpha = background->currentIndex() == 2 && suffixOf != "png" && suffixOf != "webp" &&
                                    suffixOf != "tif" && suffixOf != "tiff"
                                ? QString(" This format has no transparency: PNG keeps it.")
                                : QString();
    const QImage im = view->image(axes->isChecked(), Viewer::ImageBackground(background->currentIndex()), cube->isChecked());
    if (im.isNull()) {
        QMessageBox::warning(this, "Save image", "The view could not be read.");
        return;
    }
    if (!im.save(file, nullptr, jpeg ? quality->value() : -1)) {
        QMessageBox::warning(this, "Save image", "Cannot write " + file + " (unknown format or no permission).");
        return;
    }
    statusBar()->showMessage(QString("Saved %1 (%2 x %3).").arg(file).arg(im.width()).arg(im.height()) + noAlpha, 8000);
}

/// File > Export: each selected object or folder in a file of its own, its name
/// asked (the item's name by default); the mesh options (STL, VTK) asked once.
void MainWindow::exportShapes() {
    DLOG_SLOW("MainWindow::exportShapes");
    finishOperation();  // export the final positions
    const std::vector<ExportItem> items = exportItems();
    if (items.empty()) return;  // the action is disabled without a selection
    const auto settings = openSettings();
    QString dir = studyFolder();  // (issue 178; then the folder chosen for the item before)
    QString suffix = settings->value("export/lastSuffix", "step").toString();
    ExportChoices choices;
    bool meshAsked = false;
    ExportReport report;
    for (const ExportItem& item : items) {
        QString filter;
        QString file = QFileDialog::getSaveFileName(this, "Export " + item.name,
                                                    QDir(dir).filePath(fileNameOf(item.name) + "." + suffix),
                                                    exportFilter(), &filter);
        if (file.isEmpty()) break;  // cancelled: the next ones are not exported either
        if (exportFormatOf(file) < 0) {  // no known extension: the chosen filter's
            const int fromFilter = kExportFormats.indexOf(filter.section(' ', 0, 0));
            file += "." + kExportSuffixes[fromFilter >= 0 ? fromFilter : kStepFormat];
        }
        QDir().mkpath(QFileInfo(file).absolutePath());  // a folder typed that does not exist yet: made
        const int format = exportFormatOf(file);
        if (!meshAsked) {  // once: compression, and the mesh for STL / VTK
            if (!exportOptionsDialog(false, item, choices, format <= kLastMeshFormat)) break;
            meshAsked = true;
        }
        dir = QFileInfo(file).absolutePath();
        suffix = QFileInfo(file).suffix();
        settings->setValue("export/lastSuffix", suffix);
        const int before = int(report.paths.size());
        writeExportItem(file, format, item, choices, report);
        if (choices.compression > 0 && (choices.archiveEach || choices.compression == 3) && int(report.paths.size()) > before) {  // its own archive
            const QFileInfo info(file);
            const QString archivePath = perFileArchive(info, choices.compression);
            if (compressInto(archivePath, choices.compression, {file}, report.failed))
                report.written.last() = QFileInfo(archivePath).fileName();
        }
    }
    if (choices.compression > 0 && choices.compression != 3 && !choices.archiveEach && !report.paths.isEmpty())  // all in one archive
        archiveAll(QDir(dir), choices, report);
    if (!report.written.isEmpty() || !report.failed.isEmpty() || !report.skipped.isEmpty())
        showExportReport("Export", dir, report);
}

/// All the files written in one archive (named in the options), in that folder.
void MainWindow::archiveAll(const QDir& dir, const ExportChoices& choices, ExportReport& report) {
    DLOG_SLOW("MainWindow::archiveAll");
    const QString archivePath = dir.filePath(fileNameOf(choices.archiveName) + archive::suffix(
                                    archiveKind(choices.compression)));
    if (compressInto(archivePath, choices.compression, report.paths, report.failed, dir.absolutePath())) {
        report.written = QStringList{QString("%1 (%2 files)").arg(QFileInfo(archivePath).fileName()).arg(report.paths.size())};
        // The sub-folders the files were written in, now empty, go too (rmdir leaves a folder holding anything).
        for (const QString& f : report.paths)
            for (QDir d = QFileInfo(f).dir(); d.absolutePath().startsWith(dir.absolutePath() + "/") && d.rmdir(d.absolutePath());)
                if (!d.cdUp()) break;
    }
}

/// File > Batch export: each selected object or folder in a file of its own, in
/// one folder, named by the names of its folders and its own end to end
/// ("hello-" / "there" / "-1234" -> hello-there-1234.stl); the same name again
/// gets _1, _2...
QJsonObject MainWindow::agentExport(const QJsonObject& args, QString& error) {
    const QString formatName = args["format"].toString("stl").toLower();
    const int format = kExportSuffixes.indexOf(formatName == "stp" ? "step" : formatName == "igs" ? "iges" : formatName);
    if (format < 0) {
        error = "format: stl, vtk, obj, brep, step or iges.";
        return {};
    }
    QString folderPath = args["folder"].toString().trimmed();
    if (folderPath.startsWith("~/")) folderPath = QDir::homePath() + folderPath.mid(1);
    if (folderPath.isEmpty() || (!QDir(folderPath).exists() && !QDir().mkpath(folderPath))) {
        error = "folder: an output folder (made if missing).";
        return {};
    }
    std::vector<ExportItem> items;
    for (const QJsonValue& v : args["objects"].toArray()) {
        Part* p = agentObject(v, error);
        if (!p) return {};
        ExportItem e;
        e.item = itemFor(p);
        e.name = e.pathName = p->name;
        e.shape = p->shape;
        items.push_back(e);
    }
    for (const QJsonValue& v : args["folders"].toArray()) {
        QTreeWidgetItem* f = agentFolder(v.toString(), false, error);
        if (!f) return {};
        ExportItem e;
        e.item = f;
        e.folder = true;
        e.name = e.pathName = f->text(kColName);
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
            if (const Part* p = partOf(it); p && !isViewAid(p->kind) && !p->shape.IsNull()) builder.Add(all, p->shape);
            for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
        };
        walk(f);
        e.shape = all;
        items.push_back(e);
    }
    if (items.empty()) {
        error = "Nothing to export (objects, folders).";
        return {};
    }
    ExportChoices c;
    c.folder = folderPath;
    c.format = format;
    c.mesh.level = args["level"].toDouble(4);
    c.meshSettings = QJsonObject{{"level", c.mesh.level}};
    // A level asked: objects meshed with other settings (by Triangulate or an earlier export) are meshed again
    // with it (issue 157); without one, every mesh is written as it is.
    if (args.contains("level")) {
        const QJsonObject wanted = meshview::Settings::fromJson(c.meshSettings).toJson();
        for (const ExportItem& item : items) {
            std::vector<Part*> parts;
            if (Part* p = partOf(item.item)) parts.push_back(p);
            else if (item.item && isCollection(item.item))
                walk(item.item, [&](QTreeWidgetItem* it) { if (Part* p = partOf(it)) parts.push_back(p); });
            for (Part* p : parts)
                if (meshview::Settings::fromJson(p->meshSettings).toJson() != wanted) dropMesh(p->id);
        }
    }
    c.ascii = args["ascii"].toBool(false);
    ExportReport report;
    const QDir dir(folderPath);
    for (const ExportItem& item : items)
        writeExportItem(dir.filePath(fileNameOf(item.name) + "." + kExportSuffixes[format]), format, item, c, report);
    QJsonObject result{{"folder", dir.absolutePath()}, {"written", QJsonArray::fromStringList(report.paths)}};
    for (const auto& [key, list] : {std::pair{"skipped", &report.skipped}, {"notWatertight", &report.holes},
                                    {"meshedWithTrouble", &report.meshWarnings}, {"failed", &report.failed}})
        if (!list->isEmpty()) result[key] = QJsonArray::fromStringList(*list);
    return result;
}

void MainWindow::batchExport() {
    DLOG_SLOW("MainWindow::batchExport");
    finishOperation();
    // The selected objects (a folder alone exports nothing: Export makes one file of a folder).
    std::vector<ExportItem> items = batchExportItems("_");
    if (items.empty()) {
        showError("Batch export: select objects (their selected folders name the files).");
        return;
    }
    ExportChoices choices;
    if (!exportOptionsDialog(true, items.front(), choices)) return;
    items = batchExportItems(choices.separator);
    const QDir dir(choices.folder);
    // A folder that does not exist yet is made, with its missing parents (like mkdir -p).
    if (choices.folder.isEmpty() || (!dir.exists() && !QDir().mkpath(choices.folder))) {
        QMessageBox::warning(this, "Batch export", "This folder cannot be made:\n" + choices.folder);
        return;
    }
    ExportReport report;
    QSet<QString> used;
    QProgressDialog progress("Exporting...", "Stop", 0, int(items.size()), this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    for (size_t i = 0; i < items.size(); ++i) {
        progress.setValue(int(i));
        if (progress.wasCanceled()) break;
        QString name = items[i].pathName;  // names already free of "/", the separator's make folders
        if (name.isEmpty()) name = "object";
        QString fileName = name;
        for (int k = 1; used.contains(fileName.toLower()); ++k) fileName = QString("%1_%2").arg(name).arg(k);
        if (fileName != name) report.renamed << QString("%1 -> %2").arg(name, fileName);
        used.insert(fileName.toLower());
        writeExportItem(dir.filePath(fileName + "." + kExportSuffixes[choices.format]), choices.format, items[i], choices,
                        report);
    }
    progress.setValue(int(items.size()));
    if (choices.compression > 0 && !report.paths.isEmpty()) {
        if (!choices.archiveEach && choices.compression != 3) {
            archiveAll(dir, choices, report);
        } else {  // each file in its own archive: name.zip / name.tar.gz
            for (int k = 0; k < report.paths.size(); ++k) {
                const QFileInfo info(report.paths[k]);
                const QString archivePath = perFileArchive(info, choices.compression);
                if (compressInto(archivePath, choices.compression, {report.paths[k]}, report.failed))
                    for (QString& w : report.written)
                        if (w == info.fileName()) w = QFileInfo(archivePath).fileName();
            }
        }
    }
    showExportReport("Batch export", dir.absolutePath(), report);
}

/// File > Import image: a face the picture's proportions (a pixel 1 mm), showing it, in the XY plane from O.
void MainWindow::importImage(const QString& path) {
    DLOG_SLOW("MainWindow::importImage");
    QImage picture(path);
    if (picture.isNull()) {
        showError("Import image: " + QFileInfo(path).fileName() + " cannot be read.");
        return;
    }
    const double pixel = myUnitMeters ? 0.001 : 1.0;  // (a pixel: 1 mm)
    QByteArray png;
    {
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        picture.save(&buffer, "PNG");
    }
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Face;
    part->name = nextName(QFileInfo(path).completeBaseName());
    part->color = Quantity_Color(1, 1, 1, Quantity_TOC_RGB);
    part->display = kShowEdges;  // (the picture is its face)
    part->image = png;
    part->sourceFile = path;
    part->setShape(BRepBuilderAPI_MakeFace(gp_Pln(gp::XOY()), 0, picture.width() * pixel, 0, picture.height() * pixel).Shape());
    addPart(std::move(part));
    updateVisibility();
    setModified(true);
    statusBar()->showMessage(QString("Imported: %1 (%2 x %3 pixels).").arg(QFileInfo(path).fileName()).arg(picture.width()).arg(picture.height()), 4000);
}

/// A point cloud from a CSV file (Import): the separator found by itself (the one that gives 2 or 3 numbers
/// on most lines: ";", tab, ",", spaces; a decimal comma taken); lines whose fields are not all numbers
/// (headers, text) are skipped; two columns = X Y (Z 0), three = X Y Z (in the model's unit).
/// One object: a compound of the points.
bool MainWindow::importPointCloud(const QString& file, QString* error) {
    DLOG_SLOW("MainWindow::importPointCloud");
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        *error = "cannot be read";
        return false;
    }
    QStringList lines;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (!line.isEmpty()) lines << line;
    }
    auto numbers = [](const QString& line, const QString& separator) {
        const QStringList fields = separator.isEmpty() ? line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)
                                                       : line.split(separator);
        std::vector<double> values;
        for (QString field : fields) {
            field = field.trimmed();
            if (field.isEmpty()) continue;
            if (separator != ",") field.replace(',', '.');  // a decimal comma
            bool number = false;
            const double v = QLocale::c().toDouble(field, &number);
            if (!number) return std::vector<double>();
            values.push_back(v);
        }
        return values;
    };
    QString separator;
    int best = -1;
    for (const QString candidate : {";", "\t", ",", ""}) {
        int good = 0;
        for (int i = 0; i < lines.size() && i < 200; ++i) {
            const size_t n = numbers(lines[i], candidate).size();
            good += n == 2 || n == 3;
        }
        if (good > best) best = good, separator = candidate;
    }
    std::vector<std::array<double, 3>> points;
    int skipped = 0, twoColumns = 0, threeColumns = 0;
    for (const QString& line : lines) {
        const std::vector<double> values = numbers(line, separator);
        if (values.size() == 2) ++twoColumns;
        else if (values.size() == 3) ++threeColumns;
        else {
            ++skipped;
            continue;
        }
        points.push_back({values[0], values[1], values.size() == 3 ? values[2] : 0.0});
    }
    if (points.empty()) {
        *error = "no line of 2 or 3 numbers";
        return false;
    }
    TopoDS_Compound cloud;
    BRep_Builder builder;
    builder.MakeCompound(cloud);
    for (const auto& p : points) builder.Add(cloud, BRepBuilderAPI_MakeVertex(gp_Pnt(p[0], p[1], p[2])).Vertex());
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Imported;
    part->name = QFileInfo(file).completeBaseName();
    part->setShape(cloud);
    part->sourceFile = file;
    addPart(std::move(part));
    statusBar()->showMessage(QString("%1 points (%2)%3").arg(points.size())
                                 .arg(threeColumns >= twoColumns ? "X Y Z" : "X Y")
                                 .arg(skipped ? QString(", %1 lines skipped").arg(skipped) : QString()),
                             6000);
    return true;
}
