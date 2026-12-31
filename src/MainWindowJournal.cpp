// The journal (every operation with its inputs and values, kept in the study and
// following undo / redo) and the lineage of objects (their closest existing parents).
#include "LineageGutter.h"
#include "Log.h"
#include <QUuid>
#include "MainWindow.h"

#include <QTextCursor>

#include <QTextDocument>
QJsonObject subShapeSignature(const TopoDS_Shape& s);
#include "OpPanel.h"
#include "Viewer.h"

#include <QClipboard>
#include <QDockWidget>
#include <QGuiApplication>
#include <QPainter>
#include <QStatusBar>
#include <QMenu>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocumentFragment>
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
        if (isViewAid(up->kind) || up->shape.IsNull()) continue;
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

QJsonObject MainWindow::shapeRef(const Part* part, const TopoDS_Shape& sub) const {
    if (!part) return {};
    int index = 0;
    if (!sub.IsNull() && !sub.IsSame(part->shape)) {
        const TopTools_IndexedMapOfShape& map = subShapeMap(part, sub.ShapeType());
        index = map.FindIndex(sub);
        for (int i = 1; i <= map.Extent() && index == 0; ++i)
            if (map(i).IsPartner(sub)) index = i;
    }
    if (index == 0) return journalRef(part);
    static const std::map<TopAbs_ShapeEnum, const char*> typeNames = {
        {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"}, {TopAbs_FACE, "face"}, {TopAbs_SOLID, "solid"}};
    const auto type = typeNames.find(sub.ShapeType());
    return QJsonObject{{"uid", part->uid},
                       {"name", QString("%1:%2_%3")
                                    .arg(part->name, type != typeNames.end() ? type->second : "shape")
                                    .arg(index)},
                       {"type", int(sub.ShapeType())},
                       {"index", index},
                       {"geom", part->geomKey}};
}

QJsonObject MainWindow::snapRef(const Viewer* view) const {
    Handle(AIS_InteractiveObject) object;
    TopoDS_Shape shape;
    view->lastSnap(object, shape);
    if (object.IsNull()) return {};
    return shapeRef(partOf(itemOf(object)), shape);
}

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
    QJsonObject remakeInputs;  // by field name, by uid (names change)
    bool first = true;
    for (const OpPanel::FieldInputs& f : p->visibleInputs()) {
        QJsonArray items, refs;
        for (size_t i = 0; i < f.shapes.size(); ++i) {
            QJsonObject item{{"name", int(i) < f.names.size() ? f.names[int(i)] : QString()}};
            int index = 0;
            if (const Part* owner = ownerOf(f.shapes[i], index)) {
                item["uid"] = owner->uid;
                QJsonObject ref{{"uid", owner->uid}};
                if (index > 0) {  // a sub-shape: found again only while its object is the same
                    item["type"] = int(f.shapes[i].ShapeType());
                    item["index"] = index;
                    item["geom"] = owner->geomKey;
                    ref["type"] = int(f.shapes[i].ShapeType());
                    ref["index"] = index;
                    ref["sig"] = subShapeSignature(f.shapes[i]);  // (found again if renumbered)
                    ref["n"] = subShapeMap(owner, f.shapes[i].ShapeType()).Extent();  // (looks compared when it changes)
                }
                refs.append(ref);
                addUnique(record.inputs, owner->uid);
                if (!first) addUnique(record.tools, owner->uid);
            }
            items.append(item);
        }
        first = false;
        if (!items.isEmpty()) inputs.append(QJsonObject{{"label", f.label}, {"items", items}});
        if (!refs.isEmpty()) remakeInputs[f.name] = refs;
    }
    if (!mySnapRefs.isEmpty()) {  // what the values were snapped to
        inputs.append(QJsonObject{{"label", "Snapped to"}, {"items", mySnapRefs}});
        for (const QJsonValue& v : mySnapRefs) {
            addUnique(record.inputs, v.toObject()["uid"].toInteger());
            addUnique(record.snaps, v.toObject()["uid"].toInteger());
        }
    }
    if (!inputs.isEmpty()) e["inputs"] = inputs;
    const QJsonArray values = p->values();
    if (!values.isEmpty()) e["values"] = values;
    if (!myInPlace.empty()) e["inPlace"] = true;
    // The remake (the operation again, by field and uid): always in the journal (Make parametric takes it
    // later), on the objects made only when parametric.
    QJsonObject r{{"op", e["op"]}, {"tab", p->currentTab()}, {"tabLabel", p->currentTabLabel()}, {"inputs", remakeInputs},
                  {"values", values}, {"group", QUuid::createUuid().toString(QUuid::WithoutBraces)}};  // (all it makes)
    if (myOp == Op::Primitive) r["prim"] = prim::kindId(myPrimKind);
    // Fillet (variable radius), chamfer: each contour's table, in the contours' order.
    if (myOp == Op::Fillet && p->currentTab() == 1) {
        QJsonArray contours;
        for (const QString& key : myFilletKeys) {
            QJsonArray rows;
            for (const auto& [position, radius] : myFilletRows.at(key)) rows.append(QJsonArray{position, radius});
            contours.append(rows);
        }
        r["contours"] = contours;
    }
    if (myOp == Op::Chamfer) {
        QJsonArray contours;
        for (const QString& key : myFilletKeys) {
            const ChamferValues& c = myChamferValues.at(key);
            contours.append(QJsonObject{{"distance", c.distance}, {"distance1", c.distance1}, {"distance2", c.distance2},
                                        {"distanceA", c.distanceA}, {"angle", c.angle}, {"otherFace", c.otherFace}});
        }
        r["contours"] = contours;
    }
    // New path: each node's type, handles and tangency (the table's, not panel values).
    if (myOp == Op::Path) {
        QJsonArray nodes;
        for (const PathNodeChoice& c : myPathNodes)
        {
            QJsonObject o{{"type", c.type}, {"in", c.in}, {"out", c.out}, {"tangent", c.tangent}, {"normal", c.normal}};
            if (c.custom) o["handle"] = QJsonArray{c.handle.X(), c.handle.Y(), c.handle.Z()};
            if (c.customIn) o["inHandle"] = QJsonArray{c.inHandle.X(), c.inHandle.Y(), c.inHandle.Z()};
            nodes.append(o);
        }
        r["pathNodes"] = nodes;
        e["pathNodes"] = nodes;
    }
    // Deform face: each pulled point's displacement (its table).
    if (myOp == Op::Deform) {
        QJsonArray pulls;
        for (const Pull& q : myPulls) pulls.append(QJsonArray{q.normal, q.dx, q.dy, q.dz});
        r["pulls"] = pulls;
        e["pulls"] = pulls;
    }
    // New point snapped to one shape: it follows it (Update).
    if (myOp == Op::Point && p->currentTab() == 0 && mySnapRefs.size() == 1)
        if (const QJsonObject snap = snapRecipe(mySnapRefs.first().toObject(), gp_Pnt(p->number("x"), p->number("y"), p->number("z")));
            !snap.isEmpty())
            r["snap"] = snap;
    e["remake"] = r;
    record.entry = e;
    if (parametricMode() || myRemakeEdited) record.remake = r;
    return record;
}

void MainWindow::journalOperation(const OpRecord& record, const std::set<int>& before, const std::set<int>& changed,
                                  const QJsonArray& deleted) {
    if (!record.valid) return;
    QJsonObject e = record.entry;
    const std::vector<qint64> parents = liveParents(record.inputs);
    const std::vector<qint64> tools = liveParents(record.tools);
    const std::vector<qint64> snaps = liveParents(record.snaps);
    const bool inPlace = e["inPlace"].toBool();
    e.remove("inPlace");
    QJsonArray made, modified;
    int pieces = 0, piece = 0;  // several objects made (one result each): each its own piece
    for (const auto& up : myParts)
        if (!before.count(up->id)) ++pieces;
    for (const auto& up : myParts) {
        Part* part = up.get();
        if (!before.count(part->id)) {  // made by the operation
            part->parents.clear();
            for (qint64 uid : parents)
                if (uid != part->uid) part->parents.push_back(uid);
            part->remake = record.remake;  // parametric: made again from its parents (empty: not)
            if (!part->remake.isEmpty() && pieces > 1) part->remake["piece"] = piece;  // its own piece
            ++piece;
            made.append(journalRef(part));
        } else if (changed.count(part->id)) {
            // Changed in place: the tools (Split, Add sub-shapes...) are parents too.
            if (inPlace)
                for (qint64 uid : tools)
                    if (uid != part->uid) addUnique(part->parents, uid);
            for (qint64 uid : snaps)  // moved onto something: made from it too
                if (uid != part->uid) addUnique(part->parents, uid);
            modified.append(journalRef(part));
        }
    }
    if (made.isEmpty() && modified.isEmpty() && deleted.isEmpty()) return;  // OK on nothing: nothing done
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
    if (myAgentActing) entry["agent"] = true;  // done by an AI agent (shown in orange)
    myJournal.append(entry);  // (no time: the journal tells what was done, not when)
    dlog::write("journal", QString("%1 (%2 entries)").arg(entry["title"].toString()).arg(myJournal.size()));
    scheduleJournal();
}

// ---------------------------------------------------------------------------
// The Journal dock
// ---------------------------------------------------------------------------

void MainWindow::createJournalDock() {
    myJournalView = new QTextBrowser;
    myJournalView->setObjectName("journal");
    myJournalView->setOpenLinks(false);
    myJournalView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(myJournalView, &QTextBrowser::anchorClicked, this, &MainWindow::journalLinkClicked);
    connect(myJournalView, qOverload<const QUrl&>(&QTextBrowser::highlighted), this, &MainWindow::journalLinkHovered);
    connect(myJournalView, &QWidget::customContextMenuRequested, this, &MainWindow::journalContextMenu);
    myJournalDock = new QDockWidget("Journal", this);
    myJournalDock->setObjectName("JournalDock");
    myJournalDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable |
                               QDockWidget::DockWidgetFloatable);
    myJournalDock->setWidget(myJournalView);
    myJournalDock->setMinimumWidth(280);
    addDockWidget(Qt::LeftDockWidgetArea, myJournalDock);
    connect(myJournalDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) scheduleJournal();
    });
    connect(myTree, &QTreeWidget::itemSelectionChanged, this, [this] { scheduleJournal(); });
}

void MainWindow::scheduleJournal() {
    if (myJournalQueued) return;
    myJournalQueued = true;
    QTimer::singleShot(0, this, [this] {
        myJournalQueued = false;
        refreshJournal();
    });
}

std::vector<int> MainWindow::historyOf(std::set<qint64> wanted) const {
    return historyIn(myJournal, std::move(wanted));
}

std::vector<int> MainWindow::historyIn(const QJsonArray& journal, std::set<qint64> wanted) {
    const QJsonArray& myJournal = journal;
    auto touches = [&](const QJsonArray& refs) {
        for (const QJsonValue& v : refs)
            if (wanted.count(v.toObject()["uid"].toInteger())) return true;
        return false;
    };
    std::vector<int> history;
    for (int i = myJournal.size() - 1; i >= 0 && !wanted.empty(); --i) {
        const QJsonObject e = myJournal[i].toObject();
        const bool made = touches(e["made"].toArray());
        if (!made && !touches(e["changed"].toArray())) continue;
        history.push_back(i);
        const QJsonArray fields = e["inputs"].toArray();
        for (int k = made ? 0 : 1; k < fields.size(); ++k)  // changed: its first field is itself
            for (const QJsonValue& v : fields[k].toObject()["items"].toArray())
                if (const qint64 uid = v.toObject()["uid"].toInteger()) wanted.insert(uid);
    }
    std::reverse(history.begin(), history.end());
    return history;
}

/// The history of the selected objects (historyOf), with its folds and links.
void MainWindow::refreshJournal(bool keepScroll) {
    // Another selection: the marks of a link clicked go.
    if (!keepScroll && !myJournalMarked.isEmpty()) showJournalMarks({}, {}, QString());
    if (myTree) myTree->viewport()->update();  // the lineage arrows (parents may have changed)
    if (!myJournalView || !myJournalDock->isVisible() || myJournalDock->visibleRegion().isEmpty()) return;
    DLOG_SLOW("MainWindow::refreshJournal");
    // Global: everything done, in order (the lineage is in the tree's arrows).
    std::vector<int> history;
    for (int i = 0; i < myJournal.size(); ++i) history.push_back(i);

    const QString text = palette().color(QPalette::Text).name();
    myJournalView->document()->setDefaultStyleSheet(
        QString("a { color: %1; text-decoration: none; } td.k { color: #6f8fc4; font-weight: bold; padding-right: 4px; }"
                " td.a { color: #d0802a; font-weight: bold; padding-right: 4px; }"
                " td.c { padding-right: 6px; } td.v { color: %1; } .gone { color: gray; }")
            .arg(text));
    {  // the copy button: two sheets, drawn at the screen's scale
        const qreal ratio = myJournalView->devicePixelRatioF();
        QImage icon(QSize(12, 12) * ratio, QImage::Format_ARGB32_Premultiplied);
        icon.setDevicePixelRatio(ratio);
        icon.fill(Qt::transparent);
        QPainter painter(&icon);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(0x80, 0x88, 0x96), 1));
        painter.setBrush(palette().color(QPalette::Base));
        painter.drawRoundedRect(QRectF(0.5, 0.5, 7, 8), 1, 1);
        painter.drawRoundedRect(QRectF(3.5, 3.5, 7, 8), 1, 1);
        painter.end();
        myJournalView->document()->addResource(QTextDocument::ImageResource, QUrl("journal-copy"), icon);
        for (const bool open : {true, false}) {  // the fold triangles
            QImage fold(QSize(10, 10) * ratio, QImage::Format_ARGB32_Premultiplied);
            fold.setDevicePixelRatio(ratio);
            fold.fill(Qt::transparent);
            QPainter p(&fold);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x70, 0x78, 0x86));
            QPolygonF t;
            if (open) t << QPointF(1, 2.5) << QPointF(9, 2.5) << QPointF(5, 7.5);
            else t << QPointF(2.5, 1) << QPointF(7.5, 5) << QPointF(2.5, 9);
            p.drawPolygon(t);
            p.end();
            myJournalView->document()->addResource(QTextDocument::ImageResource,
                                                   QUrl(open ? "journal-open" : "journal-folded"), fold);
        }
    }
    myJournalCopies.clear();
    myJournalGroups.clear();
    auto ref = [this](const QJsonObject& r) {
        const QString name = r["name"].toString().toHtmlEscaped();
        const qint64 uid = r["uid"].toInteger();
        if (!partByUid(uid)) return QString("<span class='gone'>%1</span>").arg(name);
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
    // A row: the name, a button copying the value (as text), the value.
    bool byAgent = false;  // the entry being written: an agent's (its names in orange)
    bool editable = false;  // ...a parametric operation (Edit opens it again): every value in red, links too
    auto row = [this, &byAgent, &editable](const QString& key, const QString& given, const QJsonArray& group = {}) {
        myJournalCopies.push_back(QTextDocumentFragment::fromHtml(given).toPlainText());
        QString value = given;
        if (editable) {
            value.replace("<a href=", "<a style='color:#d00000' href=");
            value.replace("<span class='gone'>", "<span class='gone' style='color:#d00000'>");
            value = "<span style='color:#d00000'>" + value + "</span>";
        }
        // A field of several shapes: its name selects them all (in the names' color, not the links' one).
        QString name = key.toHtmlEscaped();
        if (group.size() > 1) {
            myJournalGroups.push_back(group);
            name = QString("<a href='all:%1' style='color:%3; font-weight:bold'>%2</a>")
                       .arg(myJournalGroups.size() - 1)
                       .arg(name, byAgent ? "#d0802a" : "#6f8fc4");
        }
        return QString("<tr><td class='%4'>%1</td><td class='c'><a href='copy:%2'><img src='journal-copy'></a></td>"
                       "<td class='v'>%3</td></tr>")
            .arg(name)
            .arg(myJournalCopies.size() - 1)
            .arg(value, byAgent ? "a" : "k");
    };
    QString html;
    for (int i : history) {
        const QJsonObject e = myJournal[i].toObject();
        byAgent = e["agent"].toBool();
        // A parametric operation (Edit can open it again): what it made, or changed in place, is parametric.
        editable = false;
        if (e["kind"].toString() == "operation") {
            auto parametric = [this](qint64 uid) {
                const Part* p = partByUid(uid);
                return p && p->hasRemake() ? p : nullptr;
            };
            for (const QJsonValue& m : e["made"].toArray())
                if (parametric(m.toObject()["uid"].toInteger())) editable = true;
            for (const QJsonValue& m : e["changed"].toArray())
                if (const Part* p = parametric(m.toObject()["uid"].toInteger());
                    p && p->remake["inPlace"].toBool() && p->remake["op"] == e["op"])
                    editable = true;
        }
        // A fold per operation: the triangle or the name folds / unfolds it.
        const bool folded = myJournalFolded.count(i) > 0;
        QString title = QString("<a href='fold:%1'><img src='%2'></a> <a name='e%1' href='fold:%1'><b>%3</b></a>")
                            .arg(i)
                            .arg(folded ? "journal-folded" : "journal-open")
                            .arg(e["title"].toString().toHtmlEscaped());
        if (e.contains("made")) title += " <span class='gone'>&rarr;</span> " + refs(e["made"].toArray());
        editable = false;  // (no red any more: everything is editable)
        if (editable) {
            title.replace("<a name=", "<a style='color:#d00000' name=");
            title.replace("<a href='obj:", "<a style='color:#d00000' href='obj:");
            title.replace("<span class='gone'>", "<span class='gone' style='color:#d00000'>");
        }
        QString rows;
        if (e.contains("tab")) rows += row("Mode", e["tab"].toString().toHtmlEscaped());
        if (e.contains("file")) rows += row("File", e["file"].toString().toHtmlEscaped());
        if (e.contains("from")) {
            rows += row("From", e["from"].toString().toHtmlEscaped());
            rows += row("To", refs(e["changed"].toArray()));
        }
        for (const QJsonValue& f : e["inputs"].toArray()) {
            const QJsonObject field = f.toObject();
            rows += row(field["label"].toString(), refs(field["items"].toArray()), field["items"].toArray());
        }
        for (const QJsonValue& v : e["values"].toArray()) {
            const QJsonObject o = v.toObject();
            if (o["default"].toBool()) continue;  // only what was set
            const QJsonValue value = o["value"];
            const QString text = (value.isBool() ? QString(value.toBool() ? "yes" : "no") : value.toString()).toHtmlEscaped();
            rows += row(o["label"].toString(), text);
        }
        if (e.contains("deleted")) rows += row("Deleted", refs(e["deleted"].toArray()));
        html += QString("<p style='margin-top:6px; margin-bottom:2px'>%1</p>").arg(title);
        if (!rows.isEmpty() && !folded)
            html += "<table style='margin-left:14px' cellspacing='0' cellpadding='1'>" + rows + "</table>";
    }
    QScrollBar* bar = myJournalView->verticalScrollBar();
    const int scroll = bar->value();
    myJournalView->setHtml(html);
    bar->setValue(keepScroll ? scroll : bar->maximum());  // a fold keeps the place; otherwise the latest
    // The document's height is known only once laid out: the end again after that (issue 153).
    if (!keepScroll)
        QTimer::singleShot(0, myJournalView, [bar] { bar->setValue(bar->maximum()); });
}

void MainWindow::journalLinkClicked(const QUrl& url) {
    const QStringList parts = url.toString().split(':');
    if (parts.size() < 2) return;
    if (parts[0] == "fold") {  // an operation folded / unfolded
        const int i = parts[1].toInt();
        if (!myJournalFolded.erase(i)) myJournalFolded.insert(i);
        refreshJournal(true);
        return;
    }
    if (parts[0] == "copy") {  // a value into the clipboard
        const size_t i = parts[1].toUInt();
        if (i < myJournalCopies.size()) {
            QGuiApplication::clipboard()->setText(myJournalCopies[i]);
            statusBar()->showMessage("Copied: " + myJournalCopies[i], 2000);
        }
        return;
    }
    // A shape, or every shape of a field (those still existing): selected (hovered: marked, journalLinkHovered).
    std::vector<Part*> objects;
    std::vector<TopoDS_Shape> shapes;
    if (!journalLinkTargets(url, objects, shapes)) return;
    showJournalMarks({}, {}, myJournalMarked);  // (the hover marks off)
    Channel c;
    for (Part* p : objects)
        if (QTreeWidgetItem* it = itemFor(p))
            for (QTreeWidgetItem* up = it->parent(); up; up = up->parent()) up->setExpanded(true);
    for (const TopoDS_Shape& shape : shapes) {
        Part* owner = nullptr;
        for (Part* p : objects)
            if (p->shape.IsSame(shape)) owner = p;
        if (owner) {
            if (std::find(c.parts.begin(), c.parts.end(), owner->id) == c.parts.end()) c.parts.push_back(owner->id);
            continue;
        }
        for (Part* p : objects) {
            int index = 0;
            if (const Part* o = ownerOf(shape, index); o == p) {
                c.subShapes.push_back({p->id, shape, url.toString()});
                break;
            }
        }
    }
    clearSelectionNow();
    restoreSelection(c);
    if (!objects.empty())
        if (QTreeWidgetItem* it = itemFor(objects.front())) myTree->scrollToItem(it);
}

/// What a journal link names: its objects (still existing) and their shapes / sub-shapes (unchanged since).
bool MainWindow::journalLinkTargets(const QUrl& url, std::vector<Part*>& marked, std::vector<TopoDS_Shape>& shapes) {
    const QStringList parts = url.toString().split(':');
    if (parts.size() < 2) return false;
    auto take = [&](const QJsonObject& r) {
        Part* p = partByUid(r["uid"].toInteger());
        if (!p) return;
        if (std::find(marked.begin(), marked.end(), p) == marked.end()) marked.push_back(p);
        if (r.contains("index")) {
            if (r["geom"].toString() != p->geomKey) return;  // its object changed since
            const TopTools_IndexedMapOfShape& map = subShapeMap(p, TopAbs_ShapeEnum(r["type"].toInt()));
            const int index = r["index"].toInt();
            if (index >= 1 && index <= map.Extent()) shapes.push_back(map(index));
        } else {
            shapes.push_back(p->shape);
        }
    };
    if (parts[0] == "all") {
        const size_t g = parts[1].toUInt();
        if (g >= myJournalGroups.size()) return false;
        for (const QJsonValue& v : myJournalGroups[g]) take(v.toObject());
    } else if (parts[0] == "sub" && parts.size() >= 5) {
        take(QJsonObject{{"uid", parts[1].toLongLong()}, {"type", parts[2].toInt()}, {"index", parts[3].toInt()}, {"geom", parts[4]}});
    } else if (parts[0] == "obj") {
        take(QJsonObject{{"uid", parts[1].toLongLong()}});
    } else if (parts[0] == "fold") {  // an operation's name: what it made (or changed in place)
        const int i = parts[1].toInt();
        if (i < 0 || i >= myJournal.size()) return false;
        const QJsonObject e = myJournal[i].toObject();
        for (const char* key : {"made", "changed"})
            for (const QJsonValue& v : e[key].toArray()) take(QJsonObject{{"uid", v.toObject()["uid"]}});
        if (marked.empty()) return false;
    } else {
        return false;
    }
    return true;
}

/// The cursor over a journal link: what it names marked in the tree and the view (#ff0055); off when it leaves.
void MainWindow::journalLinkHovered(const QUrl& url) {
    // The name under the cursor highlighted in the Journal too (white on #ff0055), every place it is written.
    {
        QList<QTextEdit::ExtraSelection> lit;
        const QString href = url.toString();
        if (!href.isEmpty() && !href.startsWith("copy:")) {
            QTextDocument* doc = myJournalView->document();
            for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
                for (auto it = b.begin(); !it.atEnd(); ++it) {
                    const QTextFragment f = it.fragment();
                    if (f.charFormat().anchorHref() != href || f.text().trimmed().isEmpty()) continue;
                    QTextEdit::ExtraSelection s;
                    s.cursor = QTextCursor(doc);
                    s.cursor.setPosition(f.position());
                    s.cursor.setPosition(f.position() + f.length(), QTextCursor::KeepAnchor);
                    s.format.setBackground(QColor(0xff, 0x00, 0x55));
                    s.format.setForeground(Qt::white);
                    lit.append(s);
                }
        }
        myJournalView->setExtraSelections(lit);
    }
    std::vector<Part*> parts;
    std::vector<TopoDS_Shape> shapes;
    if (url.isEmpty() || !journalLinkTargets(url, parts, shapes)) {
        showJournalMarks({}, {}, myJournalMarked);  // off
        return;
    }
    myJournalMarked.clear();  // (always shown, never toggled off by the same link)
    showJournalMarks(parts, shapes, url.toString());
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
    // Edit: the parametric object it made (first one), in the tree or a ghost (deleted: values only).
    qint64 editable = 0;
    if (e["kind"].toString() == "operation")
        for (const QJsonValue& v : e["made"].toArray()) {
            const qint64 uid = v.toObject()["uid"].toInteger();
            const Part* p = partByUid(uid);
            if (p && p->hasRemake()) {
                editable = uid;
                break;
            }
        }
    QAction* editAct = menu.addAction(icons::editParametric(), "Edit");
    editAct->setEnabled(editable != 0 && !myPanel);
    QAction* chosen = menu.exec(myJournalView->viewport()->mapToGlobal(pos));
    if (chosen == again) redoJournalEntry(index);
    if (chosen == editAct) {
        if (Part* p = partByUid(editable)) editOperation(p);
        else editGhost(editable);  // (unreachable: ghosts are objects)
    }
}

void MainWindow::redoJournalEntry(int index) {
    const QJsonObject e = myJournal[index].toObject();
    const QString title = e["op"].toString();
    for (const auto& [op, name] : opTitles()) {
        if (opOfTitle(title) != op) continue;  // (or its former title)
        if (op == Op::Primitive && !prim::kindFromId(e["prim"].toString(), myPrimKind)) return;
        startOp(op);
        if (!myOpPanel) return;
        int tab = myOpPanel->tabIndexOf(e["tab"].toString());  // (by its label: tabs may be reordered)
        if (tab < 0) tab = e["tabIndex"].toInt(-1);
        if (tab >= 0) myOpPanel->setCurrentTab(tab);
        myOpPanel->applyValues(e["values"].toArray());
        updateOp();
        tryStartMouseMode();
        return;
    }
}
