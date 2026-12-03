// The journal (every operation with its inputs and values, kept in the study and
// following undo / redo) and the lineage of objects (their closest existing parents).
#include "LineageGutter.h"
#include "Log.h"
#include "MainWindow.h"
#include "OpPanel.h"
#include "Viewer.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDockWidget>
#include <QMenu>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <set>

namespace {

void addUnique(std::vector<qint64>& list, qint64 uid) {
    if (uid != 0 && std::find(list.begin(), list.end(), uid) == list.end()) list.push_back(uid);
}

}  // namespace

// ---------------------------------------------------------------------------
// Objects and their parents
// ---------------------------------------------------------------------------

Part* MainWindow::partByUid(qint64 uid) const {
    if (uid == 0) return nullptr;
    for (const auto& up : myParts)
        if (up->uid == uid) return up.get();
    return nullptr;
}

QJsonObject MainWindow::journalRef(const Part* part) const {
    return QJsonObject{{"uid", part->uid}, {"name", part->name}};
}

std::vector<qint64> MainWindow::liveParents(const std::vector<qint64>& uids) const {
    std::vector<qint64> live;
    std::set<qint64> seen;
    std::function<void(qint64)> add = [&](qint64 uid) {
        if (!seen.insert(uid).second) return;
        if (partByUid(uid)) {
            addUnique(live, uid);
            return;
        }
        if (auto it = myRemovedParents.find(uid); it != myRemovedParents.end())
            for (qint64 p : it->second) add(p);
    };
    for (qint64 uid : uids) add(uid);
    return live;
}

void MainWindow::inheritParents(const Part* removed) {
    if (myLoading || removed->uid == 0) return;
    myRemovedParents[removed->uid] = removed->parents;
    for (const auto& up : myParts) {
        Part* q = up.get();
        if (q == removed) continue;
        auto it = std::find(q->parents.begin(), q->parents.end(), removed->uid);
        if (it == q->parents.end()) continue;
        q->parents.erase(it);
        for (qint64 p : removed->parents)
            if (p != q->uid) addUnique(q->parents, p);
    }
}

void MainWindow::giveUids() {
    qint64 highest = 0;
    for (const auto& up : myParts) highest = std::max(highest, up->uid);
    myNextUid = std::max(myNextUid, highest + 1);
    for (const auto& up : myParts)
        if (up->uid == 0) up->uid = newUid();
}

Part* MainWindow::ownerOf(const TopoDS_Shape& shape, int& index) const {
    index = 0;
    if (shape.IsNull()) return nullptr;
    if (Part* whole = wholePartOf(shape)) return whole;
    if (Part* owner = subShapeOwner(shape, index)) return owner;
    // Moved since it was picked (a live move written into the placement): the same
    // shape at another place.
    for (const auto& up : myParts)
        if (!up->shape.IsNull() && up->shape.IsPartner(shape)) return up.get();
    for (const auto& up : myParts) {
        if (up->kind == PrimKind::Measure || up->shape.IsNull()) continue;
        const TopTools_IndexedMapOfShape& map = subShapeMap(up.get(), shape.ShapeType());
        for (int i = 1; i <= map.Extent(); ++i)
            if (map(i).IsPartner(shape)) {
                index = i;
                return up.get();
            }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Recording
// ---------------------------------------------------------------------------

MainWindow::OpRecord MainWindow::recordOperation() const {
    OpRecord record;
    const OpPanel* p = myOpPanel;
    if (!p) return record;
    record.valid = true;
    QJsonObject e{{"kind", "operation"}, {"title", myOpTitle}};
    if (const auto it = opTitles().find(myOp); it != opTitles().end()) e["op"] = it->second;
    if (myOp == Op::Primitive) e["prim"] = prim::kindId(myPrimKind);
    if (p->currentTab() >= 0) {
        e["tab"] = p->currentTabLabel();
        e["tabIndex"] = p->currentTab();
    }
    QJsonArray inputs;
    bool first = true;
    for (const OpPanel::FieldInputs& f : p->visibleInputs()) {
        QJsonArray items;
        for (size_t i = 0; i < f.shapes.size(); ++i) {
            QJsonObject item{{"name", int(i) < f.names.size() ? f.names[int(i)] : QString()}};
            int index = 0;
            if (const Part* owner = ownerOf(f.shapes[i], index)) {
                item["uid"] = owner->uid;
                if (index > 0) {  // a sub-shape: found again only while its object is the same
                    item["type"] = int(f.shapes[i].ShapeType());
                    item["index"] = index;
                    item["geom"] = owner->geomKey;
                }
                addUnique(record.inputs, owner->uid);
                if (!first) addUnique(record.tools, owner->uid);
            }
            items.append(item);
        }
        first = false;
        if (!items.isEmpty()) inputs.append(QJsonObject{{"label", f.label}, {"items", items}});
    }
    if (!inputs.isEmpty()) e["inputs"] = inputs;
    const QJsonArray values = p->values();
    if (!values.isEmpty()) e["values"] = values;
    if (!myInPlace.empty()) e["inPlace"] = true;
    record.entry = e;
    return record;
}

void MainWindow::journalOperation(const OpRecord& record, const std::set<int>& before, const std::set<int>& changed,
                                  const QJsonArray& deleted) {
    if (!record.valid) return;
    QJsonObject e = record.entry;
    const std::vector<qint64> parents = liveParents(record.inputs);
    const std::vector<qint64> tools = liveParents(record.tools);
    const bool inPlace = e["inPlace"].toBool();
    e.remove("inPlace");
    QJsonArray made, modified;
    for (const auto& up : myParts) {
        Part* part = up.get();
        if (!before.count(part->id)) {  // made by the operation
            part->parents.clear();
            for (qint64 uid : parents)
                if (uid != part->uid) part->parents.push_back(uid);
            made.append(journalRef(part));
        } else if (changed.count(part->id)) {
            // Changed in place: the tools (Split, Add sub-shapes...) are parents too.
            if (inPlace)
                for (qint64 uid : tools)
                    if (uid != part->uid) addUnique(part->parents, uid);
            modified.append(journalRef(part));
        }
    }
    if (!made.isEmpty()) e["made"] = made;
    if (!modified.isEmpty()) e["changed"] = modified;
    if (!deleted.isEmpty()) e["deleted"] = deleted;
    addJournal(e);
}

std::set<int> MainWindow::partIds() const {
    std::set<int> ids;
    for (const auto& up : myParts) ids.insert(up->id);
    return ids;
}

QJsonArray MainWindow::refsOf(const std::vector<QTreeWidgetItem*>& items) const {
    QJsonArray refs;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (const Part* p = partOf(it)) refs.append(journalRef(p));
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (QTreeWidgetItem* it : items) walk(it);
    return refs;
}

void MainWindow::journalAction(QJsonObject entry, const std::set<int>& before, const std::vector<qint64>& parents) {
    QJsonArray made;
    const std::vector<qint64> live = liveParents(parents);
    for (const auto& up : myParts) {
        if (before.count(up->id)) continue;
        if (!parents.empty()) {
            up->parents.clear();
            for (qint64 uid : live)
                if (uid != up->uid) up->parents.push_back(uid);
        }
        made.append(journalRef(up.get()));
    }
    if (!made.isEmpty()) entry["made"] = made;
    if (made.isEmpty() && !entry.contains("changed") && !entry.contains("deleted")) return;
    addJournal(entry);
}

void MainWindow::addJournal(QJsonObject entry) {
    entry["time"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    myJournal.append(entry);
    dlog::write("journal", QString("%1 (%2 entries)").arg(entry["title"].toString()).arg(myJournal.size()));
    scheduleJournal();
}

// ---------------------------------------------------------------------------
// The Journal dock
// ---------------------------------------------------------------------------

void MainWindow::createJournalDock() {
    auto* box = new QWidget;
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(4, 4, 4, 4);
    myJournalFilter = new QCheckBox("Selection only");
    myJournalFilter->setObjectName("journalSelectionOnly");
    layout->addWidget(myJournalFilter);
    myJournalView = new QTextBrowser;
    myJournalView->setObjectName("journal");
    myJournalView->setOpenLinks(false);
    myJournalView->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(myJournalView, 1);
    connect(myJournalFilter, &QCheckBox::toggled, this, [this] { scheduleJournal(); });
    connect(myJournalView, &QTextBrowser::anchorClicked, this, &MainWindow::journalLinkClicked);
    connect(myJournalView, &QWidget::customContextMenuRequested, this, &MainWindow::journalContextMenu);
    myJournalDock = new QDockWidget("Journal", this);
    myJournalDock->setObjectName("JournalDock");
    myJournalDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable |
                               QDockWidget::DockWidgetFloatable);
    myJournalDock->setWidget(box);
    myJournalDock->setMinimumWidth(280);
    addDockWidget(Qt::LeftDockWidgetArea, myJournalDock);
    connect(myJournalDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) scheduleJournal();
    });
    // The tree's selection: the filter, and the lineage arrows.
    connect(myTree, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (myJournalFilter && myJournalFilter->isChecked()) scheduleJournal();
    });
}

void MainWindow::scheduleJournal() {
    if (myJournalQueued) return;
    myJournalQueued = true;
    QTimer::singleShot(0, this, [this] {
        myJournalQueued = false;
        refreshJournal();
    });
}

void MainWindow::refreshJournal() {
    if (myLineage) myLineage->update();
    if (!myJournalView || !myJournalDock->isVisible() || myJournalDock->visibleRegion().isEmpty()) return;
    DLOG_SLOW("MainWindow::refreshJournal");
    // Selection only: the entries naming a selected object.
    std::set<qint64> selected;
    const bool filter = myJournalFilter->isChecked();
    if (filter) {
        for (const Part* p : selectedObjects()) selected.insert(p->uid);
        for (const SubShape& s : selectedSubShapes())
            if (s.part) selected.insert(s.part->uid);
    }
    auto ref = [this](const QJsonObject& r) {
        const QString name = r["name"].toString().toHtmlEscaped();
        const qint64 uid = r["uid"].toInteger();
        if (!partByUid(uid)) return QString("<span style='color:gray'>%1</span>").arg(name);
        if (r.contains("index"))
            return QString("<a href='sub:%1:%2:%3:%4'>%5</a>")
                .arg(uid)
                .arg(r["type"].toInt())
                .arg(r["index"].toInt())
                .arg(r["geom"].toString(), name);
        return QString("<a href='obj:%1'>%2</a>").arg(uid).arg(name);
    };
    auto refs = [&](const QJsonArray& list) {
        QStringList out;
        for (const QJsonValue& v : list) out << ref(v.toObject());
        return out.join(", ");
    };
    auto names = [](const QJsonObject& e, std::set<qint64>& uids) {
        for (const char* key : {"made", "changed", "deleted"})
            for (const QJsonValue& v : e[key].toArray()) uids.insert(v.toObject()["uid"].toInteger());
        for (const QJsonValue& f : e["inputs"].toArray())
            for (const QJsonValue& v : f.toObject()["items"].toArray()) uids.insert(v.toObject()["uid"].toInteger());
    };
    QString html;
    QString day;
    for (int i = 0; i < myJournal.size(); ++i) {
        const QJsonObject e = myJournal[i].toObject();
        if (filter) {
            std::set<qint64> uids;
            names(e, uids);
            bool hit = false;
            for (qint64 u : uids) hit = hit || selected.count(u);
            if (!hit) continue;
        }
        const QDateTime time = QDateTime::fromString(e["time"].toString(), Qt::ISODate);
        const QString d = time.date().toString(Qt::ISODate);
        if (d != day) {
            day = d;
            html += QString("<p style='margin-top:8px'><b>%1</b></p>").arg(d);
        }
        QString text = QString("<a name='e%1'><span style='color:gray'>%2</span></a> <b>%3</b>")
                           .arg(i)
                           .arg(time.time().toString("hh:mm"), e["title"].toString().toHtmlEscaped());
        if (e.contains("tab")) text += QString(" <i>(%1)</i>").arg(e["tab"].toString().toHtmlEscaped());
        if (e.contains("file")) text += " " + e["file"].toString().toHtmlEscaped();
        if (e.contains("from"))
            text += QString(" <span style='color:gray'>%1</span> &rarr;").arg(e["from"].toString().toHtmlEscaped());
        for (const QJsonValue& f : e["inputs"].toArray()) {
            const QJsonObject field = f.toObject();
            text += QString("<br>&nbsp;&nbsp;%1: %2")
                        .arg(field["label"].toString().toHtmlEscaped(), refs(field["items"].toArray()));
        }
        QStringList values;
        for (const QJsonValue& v : e["values"].toArray()) {
            const QJsonObject o = v.toObject();
            const QJsonValue value = o["value"];
            const QString shown = value.isBool() ? (value.toBool() ? "yes" : "no") : value.toString();
            values << QString("%1: %2").arg(o["label"].toString(), shown).toHtmlEscaped();
        }
        if (!values.isEmpty()) text += "<br>&nbsp;&nbsp;" + values.join(" &middot; ");
        if (e.contains("made")) text += "<br>&nbsp;&nbsp;&rarr; " + refs(e["made"].toArray());
        if (e.contains("changed")) text += "<br>&nbsp;&nbsp;Changed: " + refs(e["changed"].toArray());
        if (e.contains("deleted")) text += "<br>&nbsp;&nbsp;Deleted: " + refs(e["deleted"].toArray());
        html += "<p>" + text + "</p>";
    }
    myJournalView->setHtml(html);
    myJournalView->verticalScrollBar()->setValue(myJournalView->verticalScrollBar()->maximum());
}

void MainWindow::journalLinkClicked(const QUrl& url) {
    const QStringList parts = url.toString().split(':');
    if (parts.size() < 2) return;
    Part* part = partByUid(parts[1].toLongLong());
    QTreeWidgetItem* item = itemFor(part);
    if (!item) return;
    for (QTreeWidgetItem* up = item->parent(); up; up = up->parent()) up->setExpanded(true);
    // A sub-shape: selected itself while its object is still the one it was taken from.
    if (parts[0] == "sub" && parts.size() >= 5 && parts[4] == part->geomKey) {
        const auto type = TopAbs_ShapeEnum(parts[2].toInt());
        const int index = parts[3].toInt();
        const TopTools_IndexedMapOfShape& map = subShapeMap(part, type);
        if (index >= 1 && index <= map.Extent()) {
            Channel c;
            c.subShapes.push_back({part->id, map(index), url.toString()});
            restoreSelection(c);
            myTree->scrollToItem(item);
            return;
        }
    }
    myTree->clearSelection();
    item->setSelected(true);
    myTree->setCurrentItem(item);
    myTree->scrollToItem(item);
}

void MainWindow::journalContextMenu(const QPoint& pos) {
    // The entry under the cursor: the anchor "e<index>" at the start of its paragraph.
    const QTextBlock block = myJournalView->cursorForPosition(pos).block();
    int index = -1;
    for (auto it = block.begin(); !it.atEnd() && index < 0; ++it)
        for (const QString& name : it.fragment().charFormat().anchorNames())
            if (name.startsWith('e')) index = name.mid(1).toInt();
    if (index < 0 || index >= myJournal.size()) return;
    const QJsonObject e = myJournal[index].toObject();
    QMenu menu(myJournalView);
    QAction* again = menu.addAction("Do it again");
    again->setEnabled(e["kind"].toString() == "operation" && !e["op"].toString().isEmpty() && !myPanel);
    if (menu.exec(myJournalView->viewport()->mapToGlobal(pos)) == again) redoJournalEntry(index);
}

void MainWindow::redoJournalEntry(int index) {
    const QJsonObject e = myJournal[index].toObject();
    const QString title = e["op"].toString();
    for (const auto& [op, name] : opTitles()) {
        if (name != title) continue;
        if (op == Op::Primitive && !prim::kindFromId(e["prim"].toString(), myPrimKind)) return;
        startOp(op);
        if (!myOpPanel) return;
        const int tab = e["tabIndex"].toInt(-1);
        if (tab >= 0) myOpPanel->setCurrentTab(tab);
        myOpPanel->applyValues(e["values"].toArray());
        updateOp();
        tryStartMouseMode();
        return;
    }
}
