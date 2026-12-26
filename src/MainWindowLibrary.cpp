// The library: shapes kept for every study, in folders on disk (several roots), one file per shape (*.cdlib: its
// geometry and its colors). The Library panel shows them as a tree; a double click or a drag (to the 3D view or the
// tree) adds one to the study as a plain shape (as an imported STEP); objects dragged from the tree are saved in it.
#include "Log.h"
#include "MainWindow.h"
#include "Viewer.h"

#include <BRepBuilderAPI_Transform.hxx>
#include <BRepTools.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Trsf.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Shape.hxx>

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QRegularExpression>
#include <QStyle>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <sstream>

namespace {

constexpr int kRolePath = Qt::UserRole, kRoleIsDir = Qt::UserRole + 1;
constexpr const char* kLibrarySuffix = "cdlib";

QSettings librarySettings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "cadeos", "cadeos");
}

/// The library's tree: its files dragged out as file URLs (the 3D view, the tree: added to the study), moved between
/// its folders by a drag inside it; objects of the study's tree dropped on it: saved.
class LibraryTree : public QTreeWidget {
public:
    std::function<void(const QStringList& files, const QString& folder)> moved;  // files dropped on a folder
    std::function<void(const QString& folder)> objectsDropped;                   // from the study's tree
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
        for (QTreeWidgetItem* it : selectedItems())
            if (!it->data(0, kRoleIsDir).toBool()) urls << QUrl::fromLocalFile(it->data(0, kRolePath).toString());
        if (urls.isEmpty()) return;
        auto* data = new QMimeData;
        data->setUrls(urls);
        auto* drag = new QDrag(this);
        drag->setMimeData(data);
        drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::CopyAction);
    }
    bool accepts(QDropEvent* e) const {
        if (e->source() == this) return e->mimeData()->hasUrls();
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
        e->acceptProposedAction();
        if (e->source() == this) {
            QStringList files;
            for (const QUrl& u : e->mimeData()->urls()) files << u.toLocalFile();
            if (moved) moved(files, folder);
        } else if (objectsDropped) {
            objectsDropped(folder);
        }
    }
};

QString safeFileName(QString name) {
    name.replace(QRegularExpression(R"([\\/:*?"<>|])"), "_");
    return name.trimmed().isEmpty() ? QString("Shape") : name.trimmed();
}

}  // namespace

QStringList MainWindow::libraryFolders() const {
    QStringList roots = librarySettings().value("library/folders").toStringList();
    roots.removeAll(QString());
    if (roots.isEmpty())  // the default one, made when first used
        roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/library";
    return roots;
}

void MainWindow::createLibraryPanel(QDockWidget::DockWidgetFeatures features) {
    auto* box = new QWidget;
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(2, 2, 2, 2);
    auto* buttons = new QHBoxLayout;
    auto button = [&](const QString& text, const QString& tip) {
        auto* b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        buttons->addWidget(b);
        return b;
    };
    QToolButton* save = button("+", "Save the selected objects in the library (in the selected folder)");
    QToolButton* folder = button("New folder", "A new folder in the selected one");
    QToolButton* root = button("Add place", "Another folder of the disk as a library");
    buttons->addStretch();
    layout->addLayout(buttons);
    auto* tree = new LibraryTree;
    myLibraryTree = tree;
    tree->setHeaderHidden(true);
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree->setDragEnabled(true);
    tree->setAcceptDrops(true);
    tree->setDropIndicatorShown(true);
    tree->setDragDropMode(QAbstractItemView::DragDrop);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    tree->setToolTip("Double click or drag to the 3D view / the tree: added to the study.\n"
                     "Objects dragged from the tree onto a folder: saved there.");
    layout->addWidget(tree);
    myLibraryDock = new QDockWidget("Library", this);
    myLibraryDock->setObjectName("LibraryDock");
    myLibraryDock->setFeatures(features);
    myLibraryDock->setWidget(box);
    myLibraryDock->setMinimumWidth(200);
    addDockWidget(Qt::LeftDockWidgetArea, myLibraryDock);

    tree->isStudyTree = [this](QObject* source) { return source == myTree; };
    tree->objectsDropped = [this](const QString& folder) { saveToLibrary(folder); };
    tree->moved = [this](const QStringList& files, const QString& folder) {
        QStringList failed;
        for (const QString& f : files) {
            const QString target = folder + "/" + QFileInfo(f).fileName();
            if (QFileInfo(f).absolutePath() == QFileInfo(folder).absoluteFilePath()) continue;
            if (QFileInfo::exists(target) || !QFile::rename(f, target)) failed << QFileInfo(f).fileName();
        }
        if (!failed.isEmpty()) showError("Not moved (one of that name is there?): " + failed.join(", "));
        refreshLibrary();
    };
    connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) {
        if (!it || it->data(0, kRoleIsDir).toBool()) return;
        importFiles({it->data(0, kRolePath).toString()});
    });
    connect(save, &QToolButton::clicked, this, [this] { saveToLibrary(selectedLibraryFolder()); });
    connect(folder, &QToolButton::clicked, this, [this] {
        const QString in = selectedLibraryFolder();
        if (in.isEmpty()) return;
        bool ok = false;
        const QString name = QInputDialog::getText(this, "New folder", "Name", QLineEdit::Normal, "Folder", &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        if (!QDir(in).mkpath(safeFileName(name))) showError("The folder could not be made in " + in + ".");
        refreshLibrary();
    });
    connect(root, &QToolButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, "A folder as a library");
        if (dir.isEmpty()) return;
        QStringList roots = libraryFolders();
        if (!roots.contains(dir)) roots << dir;
        librarySettings().setValue("library/folders", roots);
        refreshLibrary();
    });
    connect(tree, &QWidget::customContextMenuRequested, this, [this, tree](const QPoint& pos) {
        QTreeWidgetItem* it = tree->itemAt(pos);
        QMenu menu(this);
        const QString folder = tree->folderAt(pos);
        menu.addAction("Save the selected objects here", this, [this, folder] { saveToLibrary(folder); });
        if (it) {
            const QString path = it->data(0, kRolePath).toString();
            const bool isRoot = !it->parent();
            if (!it->data(0, kRoleIsDir).toBool())
                menu.addAction("Add to the study", this, [this, path] { importFiles({path}); });
            if (!isRoot) {
                menu.addAction("Rename", this, [this, path] {
                    const QFileInfo info(path);
                    bool ok = false;
                    const QString name = QInputDialog::getText(this, "Rename", "Name", QLineEdit::Normal,
                                                               info.isDir() ? info.fileName() : info.completeBaseName(), &ok);
                    if (!ok || name.trimmed().isEmpty()) return;
                    const QString target = info.absolutePath() + "/" + safeFileName(name) +
                                           (info.isDir() ? QString() : "." + QString(kLibrarySuffix));
                    if (QFileInfo::exists(target) || !QFile::rename(path, target))
                        showError("Not renamed: " + QFileInfo(target).fileName() + " is there already?");
                    refreshLibrary();
                });
                menu.addAction("Delete (to the trash)", this, [this, path] {
                    if (QMessageBox::question(this, "Library", "Move " + QFileInfo(path).fileName() + " to the trash?") !=
                        QMessageBox::Yes)
                        return;
                    if (!QFile::moveToTrash(path)) showError("Could not move " + QFileInfo(path).fileName() + " to the trash.");
                    refreshLibrary();
                });
            } else {
                menu.addAction("Remove this place (the files stay)", this, [this, path] {
                    QStringList roots = libraryFolders();
                    roots.removeAll(path);
                    librarySettings().setValue("library/folders", roots);
                    refreshLibrary();
                });
            }
            menu.addAction("Show in the file manager", this, [path] {
                const QFileInfo info(path);
                QDesktopServices::openUrl(QUrl::fromLocalFile(info.isDir() ? path : info.absolutePath()));
            });
        }
        menu.exec(tree->viewport()->mapToGlobal(pos));
    });
    refreshLibrary();
}

QString MainWindow::selectedLibraryFolder() const {
    auto* tree = static_cast<QTreeWidget*>(myLibraryTree);
    QTreeWidgetItem* it = tree->currentItem();
    if (it && !it->isSelected()) it = nullptr;
    if (it && !it->data(0, kRoleIsDir).toBool()) it = it->parent();
    if (it) return it->data(0, kRolePath).toString();
    const QStringList roots = libraryFolders();
    return roots.isEmpty() ? QString() : roots.front();
}

/// The library's tree again from the disk (the unfolded folders stay so).
void MainWindow::refreshLibrary() {
    DLOG_SLOW("MainWindow::refreshLibrary");
    auto* tree = static_cast<QTreeWidget*>(myLibraryTree);
    if (!tree) return;
    QSet<QString> open;
    QString current = tree->currentItem() ? tree->currentItem()->data(0, kRolePath).toString() : QString();
    std::function<void(QTreeWidgetItem*)> note = [&](QTreeWidgetItem* it) {
        if (it->isExpanded()) open.insert(it->data(0, kRolePath).toString());
        for (int i = 0; i < it->childCount(); ++i) note(it->child(i));
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i) note(tree->topLevelItem(i));
    const bool first = tree->topLevelItemCount() == 0;
    tree->clear();
    const QIcon folderIcon = style()->standardIcon(QStyle::SP_DirIcon);
    const QIcon fileIcon = style()->standardIcon(QStyle::SP_FileIcon);
    QTreeWidgetItem* currentItem = nullptr;
    std::function<void(QTreeWidgetItem*, const QString&)> fill = [&](QTreeWidgetItem* parent, const QString& dir) {
        const QDir d(dir);
        for (const QFileInfo& sub : d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
            auto* it = new QTreeWidgetItem(parent, {sub.fileName()});
            it->setIcon(0, folderIcon);
            it->setData(0, kRolePath, sub.absoluteFilePath());
            it->setData(0, kRoleIsDir, true);
            if (sub.absoluteFilePath() == current) currentItem = it;
            fill(it, sub.absoluteFilePath());
            it->setExpanded(open.contains(sub.absoluteFilePath()));
        }
        for (const QFileInfo& f :
             d.entryInfoList({QString("*.") + kLibrarySuffix}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
            auto* it = new QTreeWidgetItem(parent, {f.completeBaseName()});
            it->setIcon(0, fileIcon);
            it->setData(0, kRolePath, f.absoluteFilePath());
            it->setData(0, kRoleIsDir, false);
            it->setToolTip(0, f.absoluteFilePath());
            if (f.absoluteFilePath() == current) currentItem = it;
        }
    };
    for (const QString& root : libraryFolders()) {
        auto* it = new QTreeWidgetItem(tree, {QFileInfo(root).fileName()});
        it->setIcon(0, folderIcon);
        it->setToolTip(0, root);
        it->setData(0, kRolePath, QFileInfo(root).absoluteFilePath());
        it->setData(0, kRoleIsDir, true);
        QFont bold = it->font(0);
        bold.setBold(true);
        it->setFont(0, bold);
        if (QFileInfo(root).absoluteFilePath() == current) currentItem = it;
        if (QFileInfo::exists(root)) fill(it, root);
        else it->setForeground(0, Qt::gray);  // (made when something is saved there)
        it->setExpanded(first || open.contains(QFileInfo(root).absoluteFilePath()));
    }
    if (currentItem) tree->setCurrentItem(currentItem);
}

/// The selected objects saved in the library's folder `folder`: one file each (its name asked for a single one).
void MainWindow::saveToLibrary(const QString& folder) {
    DLOG_SLOW("MainWindow::saveToLibrary");
    std::vector<Part*> parts;
    for (Part* p : selectedObjects())
        if (!p->ghost && !p->shape.IsNull()) parts.push_back(p);
    if (parts.empty()) {
        showError("Library: select the objects to save first.");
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
        const QString path = folder + "/" + name + "." + kLibrarySuffix;
        if (QFileInfo::exists(path) &&
            QMessageBox::question(this, "Library", name + " is in this folder already. Replace it?") != QMessageBox::Yes)
            continue;
        QString error;
        if (writeLibraryItem(*p, name, path, &error)) saved << name;
        else failed << name + ": " + error;
    }
    refreshLibrary();
    if (!failed.isEmpty()) showError("Library: not saved:\n" + failed.join("\n"));
    if (!saved.isEmpty()) statusBar()->showMessage("Saved in the library: " + saved.join(", "), 4000);
}

/// A library file: JSON with the geometry (BREP text) and the looks (color, transparency, display, colors of
/// sub-shapes, a picture's image, a mesh's triangles).
bool MainWindow::writeLibraryItem(const Part& p, const QString& name, const QString& path, QString* error) const {
    std::ostringstream brep;
    try {
        BRepTools::Write(p.shape, brep);
    } catch (const Standard_Failure&) {
        *error = "the geometry could not be written";
        return false;
    }
    QJsonObject o{{"format", "cadeos-library"},
                  {"version", 1},
                  {"name", name},
                  {"lengthUnit", myUnitMeters ? "m" : "mm"},
                  {"brep", QString::fromStdString(brep.str())}};
    Standard_Real r = 0, g = 0, b = 0;
    p.color.Values(r, g, b, Quantity_TOC_sRGB);
    o["color"] = QColor::fromRgbF(float(r), float(g), float(b)).name();
    if (p.transparency != 0) o["transparency"] = p.transparency;
    o["display"] = p.display;
    if (!p.subColors.empty()) {
        QJsonArray colors;
        for (const auto& [key, rgb] : p.subColors)
            colors.append(QJsonArray{key.first, key.second, QColor(QRgb(rgb)).name()});
        o["subColors"] = colors;
    }
    if (!p.subDisplay.empty()) {
        QJsonArray modes;
        for (const auto& [key, mode] : p.subDisplay) modes.append(QJsonArray{key.first, key.second, mode});
        o["subDisplay"] = modes;
    }
    if (!p.subTransparency.empty()) {
        QJsonArray list;
        for (const auto& [key, value] : p.subTransparency) list.append(QJsonArray{key.first, key.second, value});
        o["subTransparency"] = list;
    }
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

/// A library file read as an object (not in the study yet); null with `error`.
std::unique_ptr<Part> MainWindow::readLibraryItem(const QString& path, QString* error) const {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = "cannot be read";
        return nullptr;
    }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o["format"].toString() != "cadeos-library") {
        *error = "not a Cadeos library file";
        return nullptr;
    }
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
    // Saved in another length unit: scaled to this study's.
    const bool savedMeters = o["lengthUnit"].toString("mm") == "m";
    if (!shape.IsNull() && savedMeters != myUnitMeters) {
        gp_Trsf scale;
        scale.SetScale(gp::Origin(), savedMeters ? 1000.0 : 0.001);
        shape = BRepBuilderAPI_Transform(shape, scale, true).Shape();
    }
    part->image = QByteArray::fromBase64(o["image"].toString().toLatin1());
    part->kind = !part->image.isEmpty() ? PrimKind::Face : PrimKind::Imported;
    part->name = o["name"].toString(QFileInfo(path).completeBaseName());
    if (shape.IsNull()) {
        TopoDS_Compound none;
        BRep_Builder().MakeCompound(none);
        shape = none;
    }
    part->setShape(shape);
    part->sourceFile = path;
    const QColor c(o["color"].toString("#c0c0c0"));
    part->color = Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB);
    part->transparency = o["transparency"].toDouble(0);
    if (o.contains("display")) part->display = o["display"].toInt();
    for (const QJsonValue& v : o["subColors"].toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() == 3) part->subColors[{a[0].toInt(), a[1].toInt()}] = QColor(a[2].toString()).rgb() & 0xFFFFFF;
    }
    for (const QJsonValue& v : o["subDisplay"].toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() == 3) part->subDisplay[{a[0].toInt(), a[1].toInt()}] = a[2].toInt();
    }
    for (const QJsonValue& v : o["subTransparency"].toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() == 3) part->subTransparency[{a[0].toInt(), a[1].toInt()}] = a[2].toDouble();
    }
    return part;
}
