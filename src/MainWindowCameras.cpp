// MainWindow: the saved cameras (the Cameras panel).
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

namespace {
constexpr int kRoleCameraKind = Qt::UserRole + 1;  // camera tree: 0 a camera, 1 a folder, 2 a label
}  // namespace

int MainWindow::cameraKind(const QTreeWidgetItem* item) const { return item ? item->data(0, kRoleCameraKind).toInt() : -1; }

/// A camera tree item: a camera (its state), a folder or a label, under `parent` (null: the root).
QTreeWidgetItem* MainWindow::addCameraItem(QTreeWidgetItem* parent, int kind, const QString& name, const QJsonObject& camera) {
    auto* item = parent ? new QTreeWidgetItem(parent, {name}) : new QTreeWidgetItem(myCameraTree, {name});
    item->setData(0, kRoleCameraKind, kind);
    Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsDragEnabled;
    if (kind == 0) {
        item->setIcon(0, icons::saveView());
        item->setData(0, Qt::UserRole, QString::fromUtf8(QJsonDocument(camera).toJson(QJsonDocument::Compact)));
    } else if (kind == 1) {
        item->setIcon(0, icons::folder());
        flags |= Qt::ItemIsDropEnabled;
    } else {  // a label: bold, gray
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        item->setForeground(0, QColor(0x70, 0x70, 0x70));
    }
    item->setFlags(flags);
    return item;
}

/// Where a new camera / folder / label goes: in the selected folder, after a selected camera or label, else at the end.
void MainWindow::placeCameraItem(QTreeWidgetItem* item) {
    QTreeWidgetItem* at = myCameraTree->currentItem();
    if (at && !at->isSelected()) at = nullptr;
    QTreeWidgetItem* parent = at && cameraKind(at) == 1 ? at : at ? at->parent() : nullptr;
    QTreeWidgetItem* holder = item->parent() ? item->parent() : myCameraTree->invisibleRootItem();
    holder->removeChild(item);
    QTreeWidgetItem* into = parent ? parent : myCameraTree->invisibleRootItem();
    const int index = at && cameraKind(at) != 1 ? into->indexOfChild(at) + 1 : into->childCount();
    into->insertChild(index, item);
    if (parent) parent->setExpanded(true);
    myCameraTree->scrollToItem(item);
    setModified(true);
}

void MainWindow::newCameraItem(int kind) {
    auto* item = addCameraItem(nullptr, kind, kind == 1 ? "Folder" : "Label");
    placeCameraItem(item);
    myCameraTree->setCurrentItem(item);
    myCameraTree->editItem(item, 0);
}

void MainWindow::saveCamera() {
    DLOG_SLOW("MainWindow::saveCamera");
    int n = 0;  // the next number after the cameras named so
    for (QTreeWidgetItemIterator it(myCameraTree); *it; ++it)
        if (cameraKind(*it) == 0 && (*it)->text(0).startsWith("Camera_")) n = std::max(n, (*it)->text(0).mid(7).toInt());
    auto* item = addCameraItem(nullptr, 0, QString("Camera_%1").arg(n + 1), myViewer->cameraState());
    placeCameraItem(item);
}

void MainWindow::applyCamera(QTreeWidgetItem* item) {
    DLOG_SLOW("MainWindow::applyCamera");
    if (cameraKind(item) != 0) return;
    const QJsonObject camera = QJsonDocument::fromJson(item->data(0, Qt::UserRole).toString().toUtf8()).object();
    if (!camera.isEmpty()) myViewer->setCameraState(camera, true);
}

void MainWindow::deleteSelectedCameras() {
    DLOG_SLOW("MainWindow::deleteSelectedCameras");
    std::vector<QTreeWidgetItem*> items;  // (not those inside a selected folder: deleted with it)
    for (QTreeWidgetItem* it : myCameraTree->selectedItems()) {
        bool inSelected = false;
        for (QTreeWidgetItem* up = it->parent(); up; up = up->parent()) inSelected = inSelected || up->isSelected();
        if (!inSelected) items.push_back(it);
    }
    if (items.empty()) return;
    for (QTreeWidgetItem* it : items) delete it;
    setModified(true);
}

/// Saved in the study: [{name, camera}] for cameras, {name, folder: true, expanded, content: [...]}, {name, label: true}.
QJsonArray MainWindow::camerasState() const {
    std::function<QJsonArray(const QTreeWidgetItem*)> save = [&](const QTreeWidgetItem* parent) {
        QJsonArray items;
        for (int i = 0; i < parent->childCount(); ++i) {
            const QTreeWidgetItem* it = parent->child(i);
            const int kind = it->data(0, kRoleCameraKind).toInt();
            if (kind == 1)
                items.append(QJsonObject{{"name", it->text(0)}, {"folder", true}, {"expanded", it->isExpanded()}, {"content", save(it)}});
            else if (kind == 2)
                items.append(QJsonObject{{"name", it->text(0)}, {"label", true}});
            else
                items.append(QJsonObject{{"name", it->text(0)},
                                         {"camera", QJsonDocument::fromJson(it->data(0, Qt::UserRole).toString().toUtf8()).object()}});
        }
        return items;
    };
    return save(myCameraTree->invisibleRootItem());
}

void MainWindow::restoreCameras(const QJsonArray& cameras) {
    QSignalBlocker block(myCameraTree);
    myCameraTree->clear();
    std::function<void(QTreeWidgetItem*, const QJsonArray&)> load = [&](QTreeWidgetItem* parent, const QJsonArray& items) {
        for (const QJsonValue& v : items) {
            const QJsonObject o = v.toObject();
            const int kind = o["folder"].toBool() ? 1 : o["label"].toBool() ? 2 : 0;
            QTreeWidgetItem* it = addCameraItem(parent, kind, o["name"].toString(), o["camera"].toObject());
            if (kind == 1) {
                load(it, o["content"].toArray());
                it->setExpanded(o["expanded"].toBool());
            }
        }
    };
    load(nullptr, cameras);
}

/// Each view's camera history (issue 186): a camera remembered as soon as it stops moving (the button released after
/// a rotation or a pan, the end of a smooth move to a standard view...), the wheel's zoom 0.2 s after its last notch;
/// the last 100 before it too.
void MainWindow::recordCameras() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool held = QGuiApplication::mouseButtons() != Qt::NoButton || now - myLastWheelMs < 200;
    for (auto& [view, h] : myCameraHistory) {
        const auto key = view->cameraKey();
        if (key != h.seen) {
            h.seen = key;
            h.changedAt = now;
            h.pending = true;
            continue;
        }
        if (!h.pending || held || view->animating() || now - h.changedAt < 40) continue;  // (still since the last look: stopped)
        h.pending = false;
        if (h.index >= 0 && h.keys[size_t(h.index)] == key) continue;
        h.states.resize(size_t(h.index + 1));  // the ones after it (gone back to): forgotten
        h.keys.resize(size_t(h.index + 1));
        h.states.push_back(view->cameraState());
        h.keys.push_back(key);
        while (h.states.size() > 101) {  // this one and the 100 before
            h.states.erase(h.states.begin());
            h.keys.erase(h.keys.begin());
        }
        h.index = int(h.states.size()) - 1;
        h.back->setEnabled(h.index > 0);
        h.next->setEnabled(false);
    }
}

void MainWindow::stepCamera(Viewer* view, int step) {
    auto it = myCameraHistory.find(view);
    if (it == myCameraHistory.end()) return;
    CameraHistory& h = it->second;
    if (h.pending) recordCameras();  // (moved, not a second ago: that camera is the last one)
    const int to = h.index + step;
    if (to < 0 || to >= int(h.states.size())) return;
    h.index = to;
    h.seen = view->setCameraState(h.states[size_t(to)], true);  // (the camera reached at the end of the move)
    h.keys[size_t(to)] = h.seen;
    h.pending = false;
    h.back->setEnabled(to > 0);
    h.next->setEnabled(to + 1 < int(h.states.size()));
}
