// The library: entries kept for every study, in one folder on disk ("the place", its sub-folders as a tree). An entry
// is a study (*.cdos): an object and all its parents (only the object shown), saved when the object is dropped on the
// Library panel, or any study saved there. Edit opens it in another Cadeos window (Save: the entry changes; Save as:
// a new entry). A double click or a drag to the tree / the 3D view opens Insert part: where it goes (origin, X, Y)
// and its public parameters; it comes in as a Part (MainWindowPartFile.cpp: what its Part view shows, its joints),
// made again with the values given when they are changed (another Cadeos, headless, on a copy).
#include "Expression.h"
#include "Log.h"
#include "MainWindow.h"
#include "MainWindowShared.h"
#include "Icons.h"
#include "OpPanel.h"
#include "Study.h"
#include "Viewer.h"

#include <BRepBuilderAPI_Transform.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Ax3.hxx>
#include <gp_Trsf.hxx>

#include <QCoreApplication>
#include <QDesktopServices>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <iostream>
#include <QScopedValueRollback>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <functional>
#include <set>
#include <sstream>

namespace {

constexpr int kRolePath = Qt::UserRole, kRoleIsDir = Qt::UserRole + 1;
const char* kLibraryMime = "application/x-cadeos-library";  // paths of entries / folders dragged in the panel

QSettings librarySettings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "cadeos", "cadeos");
}

QString safeFileName(QString name) {
    name.replace(QRegularExpression(R"([\\/:*?"<>|])"), "_");
    return name.trimmed().isEmpty() ? QString("Entry") : name.trimmed();
}

/// The library's tree: entries and folders dragged (moved between folders; entries out to the tree or the 3D view as
/// file URLs), objects of the study's tree dropped on a folder (saved there), names edited in place.
class LibraryTree : public QTreeWidget {
public:
    std::function<void(const QStringList& paths, const QString& folder)> moved;
    std::function<void(const QString& folder)> objectsDropped;
    std::function<bool(QObject* source)> isStudyTree;
    std::function<QString()> place;  // the library's folder (its own content at the top level)

    QString folderAt(const QPoint& pos) const {
        QTreeWidgetItem* it = itemAt(pos);
        if (it && !it->data(0, kRoleIsDir).toBool()) it = it->parent();
        return it ? it->data(0, kRolePath).toString() : place ? place() : QString();
    }

protected:
    void startDrag(Qt::DropActions) override {
        QList<QUrl> urls;
        QStringList paths;
        for (QTreeWidgetItem* it : selectedItems()) {
            if (it->data(0, kRolePath).toString().isEmpty()) continue;
            const QString path = it->data(0, kRolePath).toString();
            paths << path;
            if (!it->data(0, kRoleIsDir).toBool()) urls << QUrl::fromLocalFile(path);
        }
        if (paths.isEmpty()) return;
        auto* data = new QMimeData;
        data->setUrls(urls);
        data->setData(kLibraryMime, paths.join('\n').toUtf8());
        auto* drag = new QDrag(this);
        drag->setMimeData(data);
        drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::CopyAction);
    }
    bool accepts(QDropEvent* e) const {
        if (e->source() == this) return e->mimeData()->hasFormat(kLibraryMime);
        return isStudyTree && isStudyTree(e->source());
    }
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (accepts(e)) e->acceptProposedAction();
        else e->ignore();
    }
    void dragMoveEvent(QDragMoveEvent* e) override {
        if (accepts(e)) e->acceptProposedAction();
        else e->ignore();
    }
    void dropEvent(QDropEvent* e) override {
        if (!accepts(e)) return e->ignore();
        const QString folder = folderAt(e->position().toPoint());
        if (folder.isEmpty()) return e->ignore();
        e->setDropAction(Qt::CopyAction);  // (the drag's source keeps its items: the files are moved below)
        e->accept();
        if (e->source() == this) {
            if (moved) moved(QString::fromUtf8(e->mimeData()->data(kLibraryMime)).split('\n', Qt::SkipEmptyParts), folder);
        } else if (objectsDropped) {
            objectsDropped(folder);
        }
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// The panel
// ---------------------------------------------------------------------------

QString MainWindow::libraryPlace() const {
    const QSettings s = librarySettings();
    QString place = s.value("library/place").toString();
    if (place.isEmpty()) place = s.value("library/folders").toStringList().value(0);  // (the former places' first)
    if (place.isEmpty()) place = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/library";
    return QDir::cleanPath(place);
}

bool MainWindow::isLibraryEntry(const QString& path) const {
    const QFileInfo info(path);
    return info.suffix().toLower() == "cdos" &&
           QDir::cleanPath(info.absoluteFilePath()).startsWith(QDir::cleanPath(QFileInfo(libraryPlace()).absoluteFilePath()) + "/");
}

void MainWindow::createLibraryPanel(QDockWidget::DockWidgetFeatures features) {
    auto* box = new QWidget;
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(2, 2, 2, 2);
    auto* buttons = new QHBoxLayout;
    auto button = [&](const QIcon& icon, const QString& text) {
        auto* b = new QToolButton;
        b->setIcon(icon);
        b->setText(text);
        b->setToolTip(text);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        buttons->addWidget(b);
        return b;
    };
    QToolButton* folder = button(icons::newFolder(), "New folder");
    QToolButton* save = button(icons::saveStudy(), "Save");
    save->setToolTip("The selected object (with all its parents) saved as an entry, in the selected folder");
    buttons->addStretch();
    QToolButton* place = button(icons::openStudy(), "Set place");
    place->setToolTip("The folder of the disk the library is in");
    layout->addLayout(buttons);
    auto* tree = new LibraryTree;
    myLibraryTree = tree;
    tree->setHeaderHidden(true);
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree->setDragEnabled(true);
    tree->setAcceptDrops(true);
    tree->setDropIndicatorShown(true);
    tree->setDragDropMode(QAbstractItemView::DragDrop);
    tree->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    tree->setExpandsOnDoubleClick(false);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(tree);
    myLibraryDock = new QDockWidget("Library", this);
    myLibraryDock->setObjectName("LibraryDock");
    myLibraryDock->setFeatures(features);
    myLibraryDock->setWidget(box);
    myLibraryDock->setMinimumWidth(200);
    addDockWidget(Qt::LeftDockWidgetArea, myLibraryDock);
    // The folders of the disk followed: a change there (another window saving an entry, a file manager) shown here.
    myLibraryWatcher = new QFileSystemWatcher(this);
    connect(myLibraryWatcher, &QFileSystemWatcher::directoryChanged, this, [this] { queueLibraryRefresh(); });

    tree->isStudyTree = [this](QObject* source) { return source == myTree; };
    tree->place = [this] { return libraryPlace(); };
    tree->objectsDropped = [this](const QString& folder) { saveToLibrary(folder); };
    tree->moved = [this](const QStringList& paths, const QString& folder) {
        QStringList failed;
        for (const QString& from : paths) {
            const QFileInfo info(from);
            const QString target = QDir(folder).filePath(info.fileName());
            if (QDir::cleanPath(info.absolutePath()) == QDir::cleanPath(folder) || QDir::cleanPath(from) == QDir::cleanPath(folder))
                continue;
            if (info.isDir() && (QDir::cleanPath(folder) + "/").startsWith(QDir::cleanPath(from) + "/")) {
                failed << info.fileName() + " (into itself)";
                continue;
            }
            if (QFileInfo::exists(target) || !QDir().rename(from, target)) failed << info.fileName();
        }
        if (!failed.isEmpty()) showError("Library: not moved (one of that name is there?): " + failed.join(", "));
        refreshLibrary();
    };
    // A name edited in place: the file or folder renamed on the disk.
    connect(tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* it, int) {
        if (myLibraryFilling) return;
        const QString path = it->data(0, kRolePath).toString();
        const QFileInfo info(path);
        const QString name = safeFileName(it->text(0));
        const QString target = info.absolutePath() + "/" + name + (info.isDir() ? QString() : ".cdos");
        if (target == path) return;
        if (QFileInfo::exists(target) || !QDir().rename(path, target)) showError("Library: not renamed (" + name + " is there already?).");
        refreshLibrary();
    });
    connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) {
        if (!it) return;
        if (it->data(0, kRoleIsDir).toBool()) it->setExpanded(!it->isExpanded());
        else startLibraryImport(it->data(0, kRolePath).toString());
    });
    connect(folder, &QToolButton::clicked, this, [this] { newLibraryFolder(libraryPlace()); });  // (at the end)
    connect(save, &QToolButton::clicked, this, [this] { saveToLibrary(selectedLibraryFolder()); });
    connect(place, &QToolButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, "The library's folder", libraryPlace());
        if (dir.isEmpty()) return;
        QSettings s = librarySettings();
        s.setValue("library/place", dir);
        s.remove("library/folders");
        refreshLibrary();
    });
    connect(tree, &QWidget::customContextMenuRequested, this, [this, tree, place](const QPoint& pos) {
        QTreeWidgetItem* it = tree->itemAt(pos);
        QMenu menu(this);
        const QIcon renameIcon = style()->standardIcon(QStyle::SP_FileDialogDetailedView);
        const QIcon trashIcon = style()->standardIcon(QStyle::SP_TrashIcon);
        const QIcon showIcon = style()->standardIcon(QStyle::SP_DirOpenIcon);
        if (!it) {  // the void: the library's folder itself
            const QString root = libraryPlace();
            menu.addAction(icons::newFolder(), "New folder", this, [this] { newLibraryFolder(libraryPlace()); });
            menu.addAction(icons::saveStudy(), "Save the selected object here", this, [this, root] { saveToLibrary(root); });
            menu.addAction(icons::openStudy(), "Set place...", place, &QToolButton::click);
            menu.addAction(showIcon, "Show in the file manager", this, [root] {
                QDir().mkpath(root);
                QDesktopServices::openUrl(QUrl::fromLocalFile(root));
            });
            menu.exec(tree->viewport()->mapToGlobal(pos));
            return;
        }
        const QString path = it->data(0, kRolePath).toString();
        const bool isDir = it->data(0, kRoleIsDir).toBool();
        if (!isDir) {
            menu.addAction(icons::importShape(), "Insert", this, [this, path] { startLibraryImport(path); });
            menu.addAction(icons::editParametric(), "Edit", this, [this, path] {
                // In another Cadeos window (this study stays): Save there changes the entry, Save as makes another.
                if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {path}))
                    showError("Library: another Cadeos could not be started.");
            });
            menu.addSeparator();
        } else {
            menu.addAction(icons::newFolder(), "New sub-folder", this,
                           [this, path] { newLibraryFolder(path); });
            menu.addAction(icons::saveStudy(), "Save the selected object here", this, [this, path] { saveToLibrary(path); });
            menu.addSeparator();
        }
        {
            menu.addAction(renameIcon, "Rename", this, [tree, it] { tree->editItem(it, 0); });
            menu.addAction(trashIcon, "Delete (to the trash)", this, [this, path] {
                if (QMessageBox::question(this, "Library", "Move " + QFileInfo(path).fileName() + " to the trash?") !=
                    QMessageBox::Yes)
                    return;
                if (!QFile::moveToTrash(path)) showError("Library: " + QFileInfo(path).fileName() + " could not go to the trash.");
                refreshLibrary();
            });
        }
        menu.addAction(showIcon, "Show in the file manager", this, [path] {
            const QFileInfo info(path);
            QDesktopServices::openUrl(QUrl::fromLocalFile(info.isDir() ? path : info.absolutePath()));
        });
        menu.exec(tree->viewport()->mapToGlobal(pos));
    });
    refreshLibrary();
}

QString MainWindow::selectedLibraryFolder() const {
    QTreeWidgetItem* it = myLibraryTree->currentItem();
    if (it && !it->isSelected()) it = nullptr;
    if (it && !it->data(0, kRoleIsDir).toBool()) it = it->parent();
    const QString path = it ? it->data(0, kRolePath).toString() : QString();
    return path.isEmpty() ? libraryPlace() : path;
}

void MainWindow::queueLibraryRefresh() {
    if (myLibraryRefreshQueued) return;
    myLibraryRefreshQueued = true;
    QTimer::singleShot(300, this, [this] {
        myLibraryRefreshQueued = false;
        refreshLibrary();
    });
}

/// A new folder (named Folder, Folder_1...) at the end of `in`, its name ready to type.
void MainWindow::newLibraryFolder(const QString& in) {
    if (!QDir().mkpath(in)) {
        showError("Library: " + in + " cannot be made.");
        return;
    }
    QString name = "Folder";
    for (int n = 1; QFileInfo::exists(QDir(in).filePath(name)); ++n) name = QString("Folder_%1").arg(n);
    if (!QDir(in).mkdir(name)) {
        showError("Library: the folder could not be made in " + in + ".");
        return;
    }
    const QString made = QDir::cleanPath(QDir(in).filePath(name));
    myLibraryNewFolder = made;  // (placed at the end, then renamed: refreshLibrary)
    refreshLibrary();
    std::function<QTreeWidgetItem*(QTreeWidgetItem*)> find = [&](QTreeWidgetItem* it) -> QTreeWidgetItem* {
        if (QDir::cleanPath(it->data(0, kRolePath).toString()) == made) return it;
        for (int i = 0; i < it->childCount(); ++i)
            if (QTreeWidgetItem* f = find(it->child(i))) return f;
        return nullptr;
    };
    for (int i = 0; i < myLibraryTree->topLevelItemCount(); ++i)
        if (QTreeWidgetItem* it = find(myLibraryTree->topLevelItem(i))) {
            for (QTreeWidgetItem* up = it->parent(); up; up = up->parent()) up->setExpanded(true);
            myLibraryTree->setCurrentItem(it);
            myLibraryTree->editItem(it, 0);
        }
}

void MainWindow::installDemos(const QString& place) {
    QSettings s = librarySettings();
    // Each bundled file at its place: written when missing, written again when Cadeos brings another version and the
    // copy is the one written last (the user's changes kept).
    auto install = [&](const QString& resource, const QString& relative, const QString& key) {
        QFile bundled(resource);
        const QByteArray bytes = bundled.open(QIODevice::ReadOnly) ? bundled.readAll() : QByteArray();
        if (bytes.isEmpty()) return;
        const QString path = place + "/" + relative;
        const QByteArray written = s.value(key).toByteArray(), bundledHash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
        QFile copy(path);
        if (copy.exists()) {
            if (!copy.open(QIODevice::ReadOnly)) return;
            const QByteArray now = QCryptographicHash::hash(copy.readAll(), QCryptographicHash::Sha1);
            copy.close();
            if (now == bundledHash || now != written) return;  // (the same, or changed by the user: kept)
        }
        if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !copy.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            copy.write(bytes) != bytes.size())
            return;
        s.setValue(key, bundledHash);
    };
    for (const auto& [name, title, about] : demoList())
        install(":/docs/demos/" + name + ".cdos", "Demos/" + safeFileName(title) + ".cdos", "library/demo/" + name);
    // Entries of Cadeos's own library (wing profiles...): in their folders.
    for (QDirIterator it(":/library", {"*.cdos"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QString resource = it.next();
        const QString relative = resource.mid(QString(":/library/").size());
        install(resource, relative, "library/bundled/" + relative);
    }
}

/// The tree again from the disk: the place, its folders, its entries (*.cdos); what was unfolded stays so. Folders
/// keep the order they were made in (the newest at the end), entries by name.
void MainWindow::refreshLibrary() {
    DLOG_SLOW("MainWindow::refreshLibrary");
    if (!myLibraryTree) return;
    QSet<QString> open;
    const QString current = myLibraryTree->currentItem() ? myLibraryTree->currentItem()->data(0, kRolePath).toString() : QString();
    std::function<void(QTreeWidgetItem*)> note = [&](QTreeWidgetItem* it) {
        if (it->isExpanded()) open.insert(it->data(0, kRolePath).toString());
        for (int i = 0; i < it->childCount(); ++i) note(it->child(i));
    };
    for (int i = 0; i < myLibraryTree->topLevelItemCount(); ++i) note(myLibraryTree->topLevelItem(i));
    const QScopedValueRollback filling(myLibraryFilling, true);
    myLibraryTree->clear();
    if (!myLibraryWatcher->directories().isEmpty()) myLibraryWatcher->removePaths(myLibraryWatcher->directories());
    const QIcon folderIcon = icons::folder();
    const QIcon entryIcon = icons::treeIcon(PrimKind::PartFile);  // (an entry is inserted as a Part)
    QTreeWidgetItem* currentItem = nullptr;
    const Qt::ItemFlags editable = Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable | Qt::ItemIsDragEnabled;
    std::function<void(QTreeWidgetItem*, const QString&)> fill = [&](QTreeWidgetItem* parent, const QString& dir) {
        myLibraryWatcher->addPath(dir);
        const QDir d(dir);
        QFileInfoList dirs = d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
        std::stable_sort(dirs.begin(), dirs.end(), [](const QFileInfo& a, const QFileInfo& b) {
            return a.birthTime().isValid() && b.birthTime().isValid() ? a.birthTime() < b.birthTime() : false;
        });
        for (const QFileInfo& sub : dirs) {
            auto* it = new QTreeWidgetItem(parent, {sub.fileName()});
            it->setIcon(0, folderIcon);
            it->setFlags(editable | Qt::ItemIsDropEnabled);
            it->setData(0, kRolePath, QDir::cleanPath(sub.absoluteFilePath()));
            it->setData(0, kRoleIsDir, true);
            if (it->data(0, kRolePath).toString() == current) currentItem = it;
            fill(it, sub.absoluteFilePath());
            it->setExpanded(open.contains(it->data(0, kRolePath).toString()));
        }
        for (const QFileInfo& f : d.entryInfoList({"*.cdos"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
            auto* it = new QTreeWidgetItem(parent, {f.completeBaseName()});
            it->setIcon(0, entryIcon);
            it->setFlags(editable);
            it->setData(0, kRolePath, QDir::cleanPath(f.absoluteFilePath()));
            it->setData(0, kRoleIsDir, false);
            it->setToolTip(0, "Double click or drag to the tree: inserted as a Part. Right click: Edit.");
            if (it->data(0, kRolePath).toString() == current) currentItem = it;
        }
    };
    // The library's folder: its content at the top level (Cadeos's demos in its folder Demos).
    const QString root = libraryPlace();
    installDemos(root);
    if (QFileInfo::exists(root)) fill(myLibraryTree->invisibleRootItem(), root);
    if (currentItem) myLibraryTree->setCurrentItem(currentItem);
    myLibraryCache.clear();  // (entries read again when used)
}

// ---------------------------------------------------------------------------
// Saving an entry: the object and all its parents, a study of their own
// ---------------------------------------------------------------------------

void MainWindow::saveToLibrary(const QString& folder) {
    DLOG_SLOW("MainWindow::saveToLibrary");
    std::vector<Part*> parts;
    for (Part* p : selectedObjects())
        if (!p->ghost && !isOriginPart(p)) parts.push_back(p);
    if (parts.empty()) {
        showError("Library: select the object to save first.");
        return;
    }
    if (folder.isEmpty() || !QDir().mkpath(folder)) {
        showError("Library: the folder " + folder + " cannot be made.");
        return;
    }
    QString single;
    if (parts.size() == 1) {
        bool ok = false;
        single = QInputDialog::getText(this, "Save in the library", "Name", QLineEdit::Normal, parts.front()->name, &ok);
        if (!ok || single.trimmed().isEmpty()) return;
    }
    QStringList saved, failed;
    for (Part* p : parts) {
        const QString name = safeFileName(single.isEmpty() ? p->name : single);
        const QString path = QDir(folder).filePath(name + ".cdos");
        if (QFileInfo::exists(path) &&
            QMessageBox::question(this, "Library", name + " is in this folder already. Replace it?") != QMessageBox::Yes)
            continue;
        QString error;
        if (QFileInfo::exists(path)) QFile::remove(path);
        if (writeLibraryEntry(p, path, &error)) saved << name;
        else failed << name + ": " + error;
    }
    refreshLibrary();
    if (!failed.isEmpty()) showError("Library: not saved:\n" + failed.join("\n"));
    if (!saved.isEmpty()) statusBar()->showMessage("Saved in the library: " + saved.join(", "), 4000);
}

/// A study holding `leaf` and every object it was made from (parents of parents...), in their folders; the study's
/// parameters, the journal entries about them. Only `leaf` shown (its view 1: what it gives as a Part).
bool MainWindow::writeLibraryEntry(const Part* leaf, const QString& path, QString* error) {
    std::set<qint64> keep;
    std::function<void(const Part*)> climb = [&](const Part* p) {
        if (!p || !keep.insert(p->uid).second) return;
        for (qint64 u : p->parents) climb(partByUid(u));
        if (p->hasRemake())  // (its inputs: the objects it is made from again)
            for (const QJsonValue& in : p->remake["inputs"].toArray())
                for (const QJsonValue& item : in.toObject()["items"].toArray()) climb(partByUid(item.toObject()["uid"].toInteger()));
    };
    climb(leaf);
    std::function<bool(QTreeWidgetItem*)> holds = [&](QTreeWidgetItem* it) {
        if (const Part* p = partOf(it)) return keep.count(p->uid) > 0;
        for (int i = 0; i < it->childCount(); ++i)
            if (holds(it->child(i))) return true;
        return false;
    };
    std::vector<std::unique_ptr<Part>> hidden;  // the others, hidden there
    std::function<study::EntryToSave(QTreeWidgetItem*)> entryOf = [&](QTreeWidgetItem* it) {
        study::EntryToSave e;
        e.uid = itemUid(it);
        if (const Part* p = partOf(it)) {
            e.part = p;
            if (p != leaf && !isPartPiece(p)) {
                auto copy = std::make_unique<Part>(*p);
                copy->nullifyPresentations();
                copy->visible = false;
                copy->viewLooks.clear();
                e.part = copy.get();
                hidden.push_back(std::move(copy));
            }
            for (int j = 0; j < it->childCount(); ++j) e.children.push_back(entryOf(it->child(j)));  // (a Part's pieces)
            return e;
        }
        e.collection = it->text(kColName);
        e.collectionVisible = it->data(kColName, kRoleCollVisible).toBool();
        e.collectionSelectable = isCollectionSelectable(it);
        e.collectionExpanded = it->isExpanded();
        for (int j = 0; j < it->childCount(); ++j)
            if (!isLabel(it->child(j)) && holds(it->child(j))) e.children.push_back(entryOf(it->child(j)));
        return e;
    };
    std::vector<study::EntryToSave> entries;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i)
        if (QTreeWidgetItem* it = myTree->topLevelItem(i); !isLabel(it) && holds(it)) entries.push_back(entryOf(it));
    study::Content content;
    content.view = myViewer->cameraState();
    content.app["nextUid"] = myNextUid;
    if (!myParameters.empty()) content.app["parameters"] = parametersJson();
    QJsonArray journal;  // what made or changed these objects
    for (const QJsonValue& v : myJournal) {
        const QJsonObject e = v.toObject();
        bool about = false;
        for (const char* key : {"made", "changed"})
            for (const QJsonValue& r : e[key].toArray()) about = about || keep.count(r.toObject()["uid"].toInteger()) > 0;
        if (about) journal.append(e);
    }
    content.app["journal"] = journal;
    return study::save(path, entries, content, error);
}

// ---------------------------------------------------------------------------
// Reading an entry (cached): what it gives as a Part, its public parameters
// ---------------------------------------------------------------------------

std::shared_ptr<MainWindow::LibraryEntry> MainWindow::libraryEntry(const QString& path) {
    const qint64 stamp = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    if (auto it = myLibraryCache.find(path); it != myLibraryCache.end() && it->second->stamp == stamp) return it->second;
    auto entry = std::make_shared<LibraryEntry>();
    entry->stamp = stamp;
    myLibraryCache[path] = entry;
    entry->content = readPartContent(path);
    entry->error = entry->content->error;
    // Its parameters: their values (computed among themselves), used or not, public or not.
    std::map<QString, QString> expressions;
    for (const QJsonValue& v : entry->content->parameters) {
        const QJsonObject o = v.toObject();
        expressions[o["name"].toString()] = o["expression"].toString();
        LibraryEntry::Param prm;
        prm.name = o["name"].toString();
        prm.expression = o["expression"].toString();
        prm.isPublic = o["public"].toBool(true);
        entry->params.push_back(prm);
    }
    std::map<QString, double> values;
    std::set<QString> computing;
    std::function<bool(const QString&, double&)> valueOf = [&](const QString& name, double& value) -> bool {
        if (auto it = values.find(name); it != values.end()) {
            value = it->second;
            return true;
        }
        if (!expressions.count(name) || computing.count(name)) return false;
        computing.insert(name);
        const bool ok = expr::evaluate(expressions[name], valueOf, value);
        computing.erase(name);
        if (ok) values[name] = value;
        return ok;
    };
    QStringList usedNames = entry->content->usedNames;
    for (const auto& [name, text] : expressions) usedNames << expr::namesIn(text);
    for (LibraryEntry::Param& prm : entry->params) {
        prm.ok = valueOf(prm.name, prm.value);
        prm.used = usedNames.contains(prm.name);
    }
    return entry;
}

// ---------------------------------------------------------------------------
// Importing: the operation (where, its parameters), the entry made again with them
// ---------------------------------------------------------------------------

void MainWindow::startLibraryImport(const QString& path, QTreeWidgetItem* folder) {
    startOp(Op::LibraryImport);
    if (!myOpPanel) return;
    myOpPanel->setText("entry", path);
    myOpPanel->setText("params", QString());
    if (folder && isCollection(folder)) {
        myOpFolder = folder;
        myOpPanel->setFolderName(folder->text(kColName));
    }
    updateOp();
}

/// The table of the entry's public parameters (Name, Expression, Value): its values first; an expression refers to
/// THIS study's parameters. Unused ones grayed.
void MainWindow::fillLibraryParams(const LibraryEntry& entry, const QString& path) {
    if (!myLibraryParams) return;
    const QScopedValueRollback filling(myLibraryFilling, true);
    const QJsonObject given = QJsonDocument::fromJson(myOpPanel->text("params").toUtf8()).object();
    myLibraryParams->setRowCount(0);
    for (const LibraryEntry::Param& prm : entry.params) {
        if (!prm.isPublic) continue;
        const int r = myLibraryParams->rowCount();
        myLibraryParams->insertRow(r);
        auto* name = new QTableWidgetItem(prm.name);
        name->setFlags(Qt::ItemIsEnabled);
        const QString original = prm.ok ? QString::number(prm.value, 'g', 12) : prm.expression;
        auto* expression = new QTableWidgetItem(given.contains(prm.name) ? given[prm.name].toString() : original);
        expression->setData(Qt::UserRole, original);
        auto* value = new QTableWidgetItem;
        value->setFlags(Qt::ItemIsEnabled);
        if (!prm.used)
            for (QTableWidgetItem* it : {name, expression, value}) {
                it->setForeground(QColor(150, 150, 150));
                it->setToolTip("Used by nothing in the entry");
            }
        myLibraryParams->setItem(r, 0, name);
        myLibraryParams->setItem(r, 1, expression);
        myLibraryParams->setItem(r, 2, value);
    }
    myLibraryParams->setVisible(myLibraryParams->rowCount() > 0);
    myLibraryParamsEntry = path;
}

/// The entry made again with these parameter values (name=value), by another Cadeos without a window kept open for it
/// (started once: each entry then takes a moment, not a whole start), on a copy; the result read back when it is done
/// (then the operation is computed again). One at a time: the last one asked meanwhile comes next.
void MainWindow::requestLibraryBuild(const QString& path, const QStringList& sets, const QString& key) {
    if (myLibraryResults.count(key) || myLibraryFailures.count(key)) return;  // (made already)
    if (myLibraryBusy && key == myLibraryWanted) return;                     // (being made)
    myLibraryPending = {path, sets, key};
    if (myLibraryBusy) return;  // (sent when the one being made is done)
    if (!myLibraryTemp) myLibraryTemp = std::make_unique<QTemporaryDir>();
    const auto [entry, values, wanted] = myLibraryPending;
    myLibraryPending = {};
    const QString copy = myLibraryTemp->filePath("entry.cdos");
    QFile::remove(copy);
    if (!QFile::copy(entry, copy)) {
        myLibraryFailures[wanted] = "the entry could not be copied";
        updateOp();
        return;
    }
    const QString out = myLibraryTemp->filePath("made.cdos");
    QFile::remove(out);
    if (!myLibraryProcess || myLibraryProcess->state() == QProcess::NotRunning) {
        if (!myLibraryProcess) {
            myLibraryProcess = new QProcess(this);
            myLibraryProcess->setProcessChannelMode(QProcess::MergedChannels);
            myLibraryProcess->setWorkingDirectory(myLibraryTemp->path());  // (its log there, not beside the session's)
            connect(myLibraryProcess, &QProcess::readyRead, this, [this] { readLibraryWorker(); });
            connect(myLibraryProcess, &QProcess::finished, this, [this] {  // (stopped: the one being made failed)
                if (!myLibraryBusy) return;
                myLibraryOutput += "\nlibrary-done 1\n";
                readLibraryWorker(true);
            });
        }
        myLibraryProcess->start(QCoreApplication::applicationFilePath(), {"--no-splash", "--library-worker"});
    }
    myLibraryBusy = true;
    myLibraryWanted = wanted;
    myLibraryOut = out;
    myLibraryOutput.clear();
    const QJsonObject request{{"entry", copy}, {"out", out}, {"sets", QJsonArray::fromStringList(values)}};
    myLibraryProcess->write(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
}

/// What the Cadeos making entries said: once it says the one asked is done, its result read (or why not).
void MainWindow::readLibraryWorker(bool stopped) {
    if (!stopped && myLibraryProcess) myLibraryOutput += QString::fromUtf8(myLibraryProcess->readAll());
    const QRegularExpressionMatch done = QRegularExpression("library-done (\\d+)").match(myLibraryOutput);
    if (!done.hasMatch() || !myLibraryBusy) return;
    const int code = done.captured(1).toInt();
    const QString said = myLibraryOutput.left(done.capturedStart()).trimmed().split('\n').filter("library:").join(" ");
    myLibraryOutput.clear();
    myLibraryBusy = false;
    std::shared_ptr<PartContent> made = code == 0 ? readPartContent(myLibraryOut) : nullptr;
    if (made && made->error.isEmpty()) {
        myLibraryResults[myLibraryWanted] = made;
    } else {
        myLibraryFailures[myLibraryWanted] = !said.isEmpty() ? said.section("library:", 1).trimmed()
                                             : made ? made->error
                                             : stopped ? QString("the Cadeos making it stopped")
                                                       : QString("it could not be made");
    }
    if (!myLibraryPending.key.isEmpty()) {
        const auto next = myLibraryPending;
        requestLibraryBuild(next.path, next.sets, next.key);
    }
    if (myOp == Op::LibraryImport && myOpPanel) updateOp();
}

/// --library-worker: entries made one after the other, as another Cadeos asks on the standard input (one JSON a line:
/// entry, out, sets); after each, "library-done <code>" on the error output (its "library:" lines before it).
int MainWindow::libraryWorker() {
    std::string line;
    while (std::getline(std::cin, line)) {
        const QJsonObject r = QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
        QStringList sets;
        for (const QJsonValue& v : r["sets"].toArray()) sets << v.toString();
        const int code = buildLibraryEntry(r["entry"].toString(), sets, r["out"].toString());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // (the panels it opened and closed)
        std::fprintf(stderr, "library-done %d\n", code);
        std::fflush(stderr);
    }
    return 0;
}

/// The operation's result: the entry's object (made again when parameters are changed), placed in the frame.
bool MainWindow::computeLibraryImport(TopoDS_Shape& shape, PrimKind& kind, QString& baseName, QString& need, QString& error) {
    const QString path = myOpPanel->text("entry");
    if (path.isEmpty()) {
        need = "Double click an entry of the library (or drag it here).";
        return false;
    }
    baseName = safeFileName(QFileInfo(path).completeBaseName());
    if (!myStudyPath.isEmpty() && QFileInfo(path).canonicalFilePath() == QFileInfo(myStudyPath).canonicalFilePath()) {
        error = "A study cannot hold itself.";
        return false;
    }
    std::shared_ptr<LibraryEntry> entry = libraryEntry(path);
    if (!entry->error.isEmpty()) {
        error = entry->error;
        return false;
    }
    if (myLibraryParamsEntry != path) fillLibraryParams(*entry, path);
    // The values typed: an expression of this study's parameters.
    QStringList sets;
    QJsonObject changed;
    {
        const QScopedValueRollback filling(myLibraryFilling, true);
        for (int r = 0; myLibraryParams && r < myLibraryParams->rowCount(); ++r) {
            const QString name = myLibraryParams->item(r, 0)->text();
            QTableWidgetItem* expression = myLibraryParams->item(r, 1);
            QTableWidgetItem* value = myLibraryParams->item(r, 2);
            double v = 0;
            QString why;
            if (!expr::evaluate(expression->text(), [this](const QString& n, double& x) { return parameterValue(n, x); }, v, &why)) {
                value->setText("error");
                value->setForeground(QColor(0xd0, 0, 0));
                if (error.isEmpty()) error = name + ": " + why;
                continue;
            }
            value->setText(QString::number(v, 'g', 12));
            value->setForeground(QBrush());
            if (expression->text().trimmed() != expression->data(Qt::UserRole).toString()) {
                changed[name] = expression->text().trimmed();
                sets << name + "=" + QString::number(v, 'g', 17);
            }
        }
    }
    myOpPanel->setText("params", changed.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(changed).toJson(QJsonDocument::Compact)));
    if (!error.isEmpty()) return false;
    std::shared_ptr<PartContent> made;
    if (sets.isEmpty()) {
        made = entry->content;
    } else {
        const QString key = path + "|" + QString::number(entry->stamp) + "|" + sets.join(";");
        if (auto it = myLibraryResults.find(key); it != myLibraryResults.end()) made = it->second;
        else if (auto f = myLibraryFailures.find(key); f != myLibraryFailures.end()) {
            error = "With these parameters: " + f->second;
            return false;
        } else if (myLibrarySync) {  // (OK: made now)
            QString why;
            made = buildPartContent(path, sets, why);
            if (!made || !made->error.isEmpty()) {
                myLibraryFailures[key] = !why.isEmpty() ? why : made ? made->error : QString("it could not be made");
                error = "With these parameters: " + myLibraryFailures[key];
                return false;
            }
            myLibraryResults[key] = made;
        } else {
            requestLibraryBuild(path, sets, key);
            // Meanwhile the last one shown stays (OK makes it with these values anyway).
            if (!myPartPreview || myPartPreviewPath != path) {
                need = "Making it with these parameters...";  // (nothing shown yet)
                return false;
            }
            made = myPartPreview;
            QStringList typed;  // (as typed: "camber = -0.03")
            for (auto it = changed.begin(); it != changed.end(); ++it) typed << it.key() + " = " + it.value().toString();
            myOpNote = "Making it with " + typed.join(", ") + "...";
        }
    }
    const Part* edited = partByUid(myOpPanel->text("part").toLongLong());  // (its parameters changed: where it is)
    const gp_Trsf place = edited ? partFileFrame(edited) : libraryImportFrame(error);
    if (!error.isEmpty()) return false;
    // The preview: its pieces in the frame (OK: the Part, its pieces and joints under it).
    TopoDS_Compound all;
    BRep_Builder builder;
    builder.MakeCompound(all);
    for (const auto& p : made->pieces) builder.Add(all, p->shape.Moved(TopLoc_Location(place)));
    shape = all;
    kind = PrimKind::Compound;
    myPartPreview = made;
    myPartPreviewPath = path;
    return true;
}

/// Where Insert part puts it: origin, X, Y (made perpendicular), Z = X x Y.
gp_Trsf MainWindow::libraryImportFrame(QString& error) const {
    const gp_Pnt origin = myOpPanel->shape("origin").IsNull() ? gp::Origin() : BRep_Tool::Pnt(TopoDS::Vertex(myOpPanel->shape("origin")));
    gp_Vec x(1, 0, 0), y(0, 1, 0);
    for (auto [field, vec] : {std::pair<const char*, gp_Vec*>{"xDir", &x}, {"yDir", &y}}) {
        const TopoDS_Shape s = myOpPanel->shape(field);
        if (s.IsNull()) continue;
        TopoDS_Vertex a, b;
        TopExp::Vertices(TopoDS::Edge(s), a, b, Standard_True);
        if (a.IsNull() || b.IsNull() || BRep_Tool::Pnt(a).Distance(BRep_Tool::Pnt(b)) < 1e-12) {
            error = "The directions must be edges of some length.";
            return {};
        }
        *vec = gp_Vec(BRep_Tool::Pnt(a), BRep_Tool::Pnt(b));
    }
    const gp_Vec yFlat = y - x.Normalized() * y.Dot(x.Normalized());
    if (yFlat.Magnitude() < 1e-9) {
        error = "The Y direction must not be along the X direction.";
        return {};
    }
    gp_Trsf place;
    place.SetDisplacement(gp::XOY(), gp_Ax3(origin, gp_Dir(x.Crossed(yFlat)), gp_Dir(x)));
    return place;
}

/// --library-build: this (a copy of an entry) opened without a window, the parameters set, every object made again;
/// its only object without children written to `out`. 0: done; otherwise "library: why" on the error output.
int MainWindow::buildLibraryEntry(const QString& path, const QStringList& sets, const QString& out) {
    myHeadless = true;
    QString opened;
    if (!openStudyFile(path, &opened)) {
        std::fprintf(stderr, "library: the entry cannot be opened (%s)\n", qPrintable(opened));
        return 1;
    }
    for (const QString& s : sets) {
        const QString name = s.section('=', 0, 0).trimmed(), value = s.section('=', 1).trimmed();
        if (!std::any_of(myParameters.begin(), myParameters.end(), [&](const Parameter& p) { return p.name == name; })) {
            std::fprintf(stderr, "library: no parameter %s in the entry\n", qPrintable(name));
            return 1;
        }
        setParameter(name, value);
    }
    if (!sets.isEmpty()) updateAllParametric();
    QString error;
    if (!writeStudy(out, {}, &error)) {
        std::fprintf(stderr, "library: %s\n", qPrintable(error));
        return 1;
    }
    return 0;
}
