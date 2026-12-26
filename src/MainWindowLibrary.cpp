// The library: entries kept for every study, in one folder on disk ("the place", its sub-folders as a tree). An entry
// is a study (*.cdos): an object and all its parents, saved when the object is dropped on the Library panel (or any
// study saved there). Edit opens it in another Cadeos window (Save: the entry changes; Save as: a new entry).
// A double click or a drag to the tree / the 3D view opens Import from library: where it goes (origin, X, Y) and its
// public parameters; the entry's only object without children is made again with the values given (another Cadeos,
// headless, on a copy) and added as a plain shape with its colors.
#include "Expression.h"
#include "Log.h"
#include "MainWindow.h"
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
#include <QDir>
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
constexpr int kColName = 0;                          // the study tree's name column (see MainWindow.cpp)
constexpr int kRoleCollVisible = Qt::UserRole + 2;  // a folder's own visibility (see MainWindow.cpp)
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

    QString folderAt(const QPoint& pos) const {
        QTreeWidgetItem* it = itemAt(pos);
        if (!it) return topLevelItemCount() ? topLevelItem(0)->data(0, kRolePath).toString() : QString();
        if (!it->data(0, kRoleIsDir).toBool()) it = it->parent();
        return it ? it->data(0, kRolePath).toString() : QString();
    }

protected:
    void startDrag(Qt::DropActions) override {
        QList<QUrl> urls;
        QStringList paths;
        for (QTreeWidgetItem* it : selectedItems()) {
            if (!it->parent()) continue;  // (the place itself stays)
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
        if (myLibraryFilling || !it->parent()) return;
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
        if (!it) {
            menu.addAction(icons::newFolder(), "New folder", this, [this] { newLibraryFolder(libraryPlace()); });
            menu.addAction(icons::openStudy(), "Set place...", place, &QToolButton::click);
            menu.exec(tree->viewport()->mapToGlobal(pos));
            return;
        }
        const QString path = it->data(0, kRolePath).toString();
        const bool isDir = it->data(0, kRoleIsDir).toBool();
        if (!isDir) {
            menu.addAction(icons::importShape(), "Import", this, [this, path] { startLibraryImport(path); });
            menu.addAction(icons::editParametric(), "Edit", this, [this, path] {
                // In another Cadeos window (this study stays): Save there changes the entry, Save as makes another.
                if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {path}))
                    showError("Library: another Cadeos could not be started.");
            });
            menu.addSeparator();
        } else {
            menu.addAction(icons::newFolder(), it->parent() ? "New sub-folder" : "New folder", this,
                           [this, path] { newLibraryFolder(path); });
            menu.addAction(icons::saveStudy(), "Save the selected object here", this, [this, path] { saveToLibrary(path); });
            menu.addSeparator();
        }
        if (it->parent()) {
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
    return it ? it->data(0, kRolePath).toString() : libraryPlace();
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
    const QIcon entryIcon = icons::openStudy();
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
            it->setToolTip(0, "Double click or drag to the tree / the 3D view: imported. Right click: Edit.");
            if (it->data(0, kRolePath).toString() == current) currentItem = it;
        }
    };
    const QString root = libraryPlace();
    auto* it = new QTreeWidgetItem(myLibraryTree, {QFileInfo(root).fileName()});
    it->setIcon(0, folderIcon);
    it->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
    it->setToolTip(0, root);
    it->setData(0, kRolePath, root);
    it->setData(0, kRoleIsDir, true);
    QFont bold = it->font(0);
    bold.setBold(true);
    it->setFont(0, bold);
    if (root == current) currentItem = it;
    if (QFileInfo::exists(root)) fill(it, root);
    else it->setForeground(0, Qt::gray);  // (made when something is saved there)
    it->setExpanded(true);  // (the place: always open)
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
/// parameters, the journal entries about them.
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
    std::function<study::EntryToSave(QTreeWidgetItem*)> entryOf = [&](QTreeWidgetItem* it) {
        study::EntryToSave e;
        e.uid = itemUid(it);
        if (const Part* p = partOf(it)) {
            e.part = p;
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
// Reading an entry (cached): its only object without children, its public parameters
// ---------------------------------------------------------------------------

std::shared_ptr<MainWindow::LibraryEntry> MainWindow::libraryEntry(const QString& path) {
    const qint64 stamp = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    if (auto it = myLibraryCache.find(path); it != myLibraryCache.end() && it->second->stamp == stamp) return it->second;
    auto entry = std::make_shared<LibraryEntry>();
    entry->stamp = stamp;
    myLibraryCache[path] = entry;
    std::vector<study::LoadedEntry> entries;
    study::Content content;
    QString error;
    if (!study::load(path, entries, content, &error)) {
        entry->error = QFileInfo(path).fileName() + ": " + error;
        return entry;
    }
    // Every object, the origin's apart.
    std::vector<Part*> parts;
    std::function<void(study::LoadedEntry&, bool)> walk = [&](study::LoadedEntry& e, bool inOrigin) {
        if (e.part) {
            if (!inOrigin) parts.push_back(e.part.get());
            entry->owned.push_back(std::move(e.part));
        }
        for (auto& c : e.children) walk(c, inOrigin || (e.collection == "Origin" && !e.part));
    };
    for (auto& e : entries) walk(e, !e.part && e.collection == "Origin");
    std::set<qint64> parents;
    for (const Part* p : parts)
        for (qint64 u : p->parents) parents.insert(u);
    std::vector<Part*> leaves;
    for (Part* p : parts)
        if (!p->ghost && !parents.count(p->uid)) leaves.push_back(p);
    if (leaves.size() != 1) {
        QStringList names;
        for (const Part* p : leaves) names << p->name;
        entry->error = leaves.empty() ? QFileInfo(path).completeBaseName() + ": no object without children (Edit it to correct it)."
                                      : QFileInfo(path).completeBaseName() + ": several objects without children (" +
                                            names.join(", ") + "): Edit it to keep one.";
        return entry;
    }
    entry->leaf = leaves.front();
    // Its parameters: their values (computed among themselves), used or not, public or not.
    std::map<QString, QString> expressions;
    std::vector<QString> order;
    for (const QJsonValue& v : content.app["parameters"].toArray()) {
        const QJsonObject o = v.toObject();
        expressions[o["name"].toString()] = o["expression"].toString();
        order.push_back(o["name"].toString());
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
    QStringList usedNames;
    for (const Part* p : parts) {
        for (const QJsonValue& v : p->remake["values"].toArray()) usedNames << expr::namesIn(v.toObject()["value"].toString());
        for (const QJsonValue& c : p->sketch["constraints"].toArray()) usedNames << expr::namesIn(c.toObject()["expression"].toString());
    }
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

/// The entry made again with these parameter values (name=value), by another Cadeos without a window, on a copy;
/// the result read back when it is done (then the operation is computed again).
void MainWindow::requestLibraryBuild(const QString& path, const QStringList& sets, const QString& key) {
    myLibraryPending = {path, sets, key};
    if (myLibraryProcess && myLibraryProcess->state() != QProcess::NotRunning) return;  // (started when it ends)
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
    const QString out = myLibraryTemp->filePath("result.json");
    QFile::remove(out);
    QStringList args{"--no-splash", "--library-build", copy, "--out", out};
    for (const QString& s : values) args << "--set" << s;
    if (!myLibraryProcess) {
        myLibraryProcess = new QProcess(this);
        myLibraryProcess->setProcessChannelMode(QProcess::MergedChannels);
    }
    disconnect(myLibraryProcess, nullptr, this, nullptr);
    connect(myLibraryProcess, &QProcess::finished, this, [this, out, wanted](int code) {
        QString error;
        std::unique_ptr<Part> made = code == 0 ? readLibraryItem(out, &error) : nullptr;
        if (made) myLibraryResults[wanted] = std::shared_ptr<Part>(std::move(made));
        else {
            const QString said = QString::fromUtf8(myLibraryProcess->readAll()).trimmed().split('\n').filter("library:").join(" ");
            myLibraryFailures[wanted] = !said.isEmpty() ? said.section("library:", 1).trimmed() : error.isEmpty() ? "it could not be made" : error;
        }
        if (!myLibraryPending.key.isEmpty()) {
            const auto next = myLibraryPending;
            requestLibraryBuild(next.path, next.sets, next.key);
        }
        if (myOp == Op::LibraryImport && myOpPanel) updateOp();
    });
    myLibraryProcess->start(QCoreApplication::applicationFilePath(), args);
}

/// The operation's result: the entry's object (made again when parameters are changed), placed in the frame.
bool MainWindow::computeLibraryImport(TopoDS_Shape& shape, PrimKind& kind, QString& baseName, QString& need, QString& error) {
    const QString path = myOpPanel->text("entry");
    if (path.isEmpty()) {
        need = "Double click an entry of the library (or drag it here).";
        return false;
    }
    baseName = safeFileName(QFileInfo(path).completeBaseName());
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
    std::shared_ptr<Part> made;
    if (sets.isEmpty()) {
        made = std::shared_ptr<Part>(entry, entry->leaf);  // (the entry's own: kept alive with it)
    } else {
        const QString key = path + "|" + QString::number(entry->stamp) + "|" + sets.join(";");
        if (auto it = myLibraryResults.find(key); it != myLibraryResults.end()) made = it->second;
        else if (auto f = myLibraryFailures.find(key); f != myLibraryFailures.end()) {
            error = "With these parameters: " + f->second;
            return false;
        } else {
            requestLibraryBuild(path, sets, key);
            need = "Making it with these parameters...";
            return false;
        }
    }
    // The frame: origin, X, Y (made perpendicular), Z = X x Y.
    const gp_Pnt origin = myOpPanel->shape("origin").IsNull() ? gp::Origin() : BRep_Tool::Pnt(TopoDS::Vertex(myOpPanel->shape("origin")));
    gp_Vec x(1, 0, 0), y(0, 1, 0);
    for (auto [field, vec] : {std::pair<const char*, gp_Vec*>{"xDir", &x}, {"yDir", &y}}) {
        const TopoDS_Shape s = myOpPanel->shape(field);
        if (s.IsNull()) continue;
        TopoDS_Vertex a, b;
        TopExp::Vertices(TopoDS::Edge(s), a, b, Standard_True);
        if (a.IsNull() || b.IsNull() || BRep_Tool::Pnt(a).Distance(BRep_Tool::Pnt(b)) < 1e-12) {
            error = "The directions must be edges of some length.";
            return false;
        }
        *vec = gp_Vec(BRep_Tool::Pnt(a), BRep_Tool::Pnt(b));
    }
    const gp_Vec yFlat = y - x.Normalized() * y.Dot(x.Normalized());
    if (yFlat.Magnitude() < 1e-9) {
        error = "The Y direction must not be along the X direction.";
        return false;
    }
    gp_Trsf place;
    place.SetDisplacement(gp::XOY(), gp_Ax3(origin, gp_Dir(x.Crossed(yFlat)), gp_Dir(x)));
    shape = made->shape.Moved(TopLoc_Location(place));
    kind = made->kind == PrimKind::Sketch ? PrimKind::Imported : made->kind;
    if (!made->isParametric() && made->kind != PrimKind::Face) kind = PrimKind::Imported;
    myImportLook = made;
    return true;
}

/// Its looks on the object made (color, transparency, colors of sub-shapes...).
void MainWindow::applyLibraryLook(Part& part) const {
    if (!myImportLook) return;
    part.color = myImportLook->color;
    part.transparency = myImportLook->transparency;
    part.subColors = myImportLook->subColors;
    part.subDisplay = myImportLook->subDisplay;
    part.subTransparency = myImportLook->subTransparency;
    part.image = myImportLook->image;
    part.deadMesh = myImportLook->deadMesh;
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
    updateAllParametric();
    std::set<qint64> parents;
    for (const auto& up : myParts)
        for (qint64 u : up->parents) parents.insert(u);
    std::vector<Part*> leaves;
    for (const auto& up : myParts)
        if (!up->ghost && !isOriginPart(up.get()) && !parents.count(up->uid)) leaves.push_back(up.get());
    if (leaves.size() != 1) {
        std::fprintf(stderr, "library: %s object without children\n", leaves.empty() ? "no" : "more than one");
        return 1;
    }
    Part* leaf = leaves.front();
    if (!leaf->remakeError.isEmpty() || leaf->stale) {
        std::fprintf(stderr, "library: %s\n", qPrintable(leaf->remakeError.isEmpty() ? QString("it could not be made again")
                                                                                     : leaf->remakeError));
        return 1;
    }
    QString error;
    if (!writeLibraryItem(*leaf, leaf->name, out, &error)) {
        std::fprintf(stderr, "library: %s\n", qPrintable(error));
        return 1;
    }
    return 0;
}

/// A shape with its looks, as a file (the result of --library-build): JSON with the geometry (BREP text), the color,
/// transparency, display, colors of sub-shapes, a picture's image, a mesh's triangles.
bool MainWindow::writeLibraryItem(const Part& p, const QString& name, const QString& path, QString* error) const {
    std::ostringstream brep;
    try {
        BRepTools::Write(p.shape, brep);
    } catch (const Standard_Failure&) {
        *error = "the geometry could not be written";
        return false;
    }
    QJsonObject o{{"format", "cadeos-shape"}, {"version", 1}, {"name", name}, {"kind", prim::kindId(p.kind)},
                  {"brep", QString::fromStdString(brep.str())}};
    Standard_Real r = 0, g = 0, b = 0;
    p.color.Values(r, g, b, Quantity_TOC_sRGB);
    o["color"] = QColor::fromRgbF(float(r), float(g), float(b)).name();
    if (p.transparency != 0) o["transparency"] = p.transparency;
    o["display"] = p.display;
    QJsonArray colors, modes, transparencies;
    for (const auto& [key, rgb] : p.subColors) colors.append(QJsonArray{key.first, key.second, QColor(QRgb(rgb)).name()});
    for (const auto& [key, mode] : p.subDisplay) modes.append(QJsonArray{key.first, key.second, mode});
    for (const auto& [key, value] : p.subTransparency) transparencies.append(QJsonArray{key.first, key.second, value});
    o["subColors"] = colors;
    o["subDisplay"] = modes;
    o["subTransparency"] = transparencies;
    if (!p.image.isEmpty()) o["image"] = QString::fromLatin1(p.image.toBase64());
    if (!p.deadMesh.isEmpty()) o["deadMesh"] = QString::fromLatin1(p.deadMesh.toBase64());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    return true;
}

std::unique_ptr<Part> MainWindow::readLibraryItem(const QString& path, QString* error) const {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = "the result cannot be read";
        return nullptr;
    }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    TopoDS_Shape shape;
    try {
        std::istringstream in(o["brep"].toString().toStdString());
        BRep_Builder builder;
        BRepTools::Read(shape, in, builder);
    } catch (const Standard_Failure&) {
    }
    auto part = std::make_unique<Part>();
    part->deadMesh = QByteArray::fromBase64(o["deadMesh"].toString().toLatin1());
    if (shape.IsNull() && part->deadMesh.isEmpty()) {
        *error = "its geometry cannot be read";
        return nullptr;
    }
    if (shape.IsNull()) {
        TopoDS_Compound none;
        BRep_Builder().MakeCompound(none);
        shape = none;
    }
    part->kind = PrimKind::Imported;
    if (PrimKind k; prim::kindFromId(o["kind"].toString(), k)) part->kind = k;
    part->image = QByteArray::fromBase64(o["image"].toString().toLatin1());
    part->name = o["name"].toString();
    part->setShape(shape);
    const QColor c(o["color"].toString("#c0c0c0"));
    part->color = Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB);
    part->transparency = o["transparency"].toDouble(0);
    if (o.contains("display")) part->display = o["display"].toInt();
    for (const QJsonValue& v : o["subColors"].toArray())
        if (const QJsonArray a = v.toArray(); a.size() == 3)
            part->subColors[{a[0].toInt(), a[1].toInt()}] = QColor(a[2].toString()).rgb() & 0xFFFFFF;
    for (const QJsonValue& v : o["subDisplay"].toArray())
        if (const QJsonArray a = v.toArray(); a.size() == 3) part->subDisplay[{a[0].toInt(), a[1].toInt()}] = a[2].toInt();
    for (const QJsonValue& v : o["subTransparency"].toArray())
        if (const QJsonArray a = v.toArray(); a.size() == 3) part->subTransparency[{a[0].toInt(), a[1].toInt()}] = a[2].toDouble();
    return part;
}
