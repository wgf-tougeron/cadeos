// The Tree's filter: rules (Lineage, Kind, Name, State), each active or not, all of them to be met. Applied on OK
// and on Refresh only (never live: a big study, and shapes picked in its fields that it would hide). What is made
// after it was applied stays in sight; the 3D views never change.
#include "MainWindow.h"

#include "Icons.h"
#include "Model.h"

#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QToolButton>
#include <QTreeWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

namespace {

const char* const kStates[] = {"Shown", "Hidden", "Stale", "Failed", "Ghost", "Parametric"};

/// Every uid in a recipe's inputs or a mate (any {"uid": ...}).
void uidsIn(const QJsonValue& v, std::set<qint64>& uids) {
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (o.contains("uid")) uids.insert(o["uid"].toInteger());
        for (auto it = o.begin(); it != o.end(); ++it) uidsIn(it.value(), uids);
    } else if (v.isArray()) {
        for (const QJsonValue& e : v.toArray()) uidsIn(e, uids);
    }
}

/// What an object is made from or tied to: its parents, its recipe's inputs, a mate's shapes.
std::set<qint64> sourcesOf(const Part& p) {
    std::set<qint64> uids(p.parents.begin(), p.parents.end());
    uidsIn(p.remake["inputs"], uids);
    uidsIn(p.mate, uids);
    uids.erase(p.uid);
    return uids;
}

/// The names of a rule's chosen items ("Box, Sketch"), or what it waits for.
QString chosenText(const QStringList& chosen, const QString& none) {
    return chosen.isEmpty() ? none : chosen.join(", ");
}

}  // namespace

std::set<qint64> MainWindow::lineageOf(const std::vector<qint64>& uids, bool ancestors, bool descendants) const {
    std::map<qint64, std::set<qint64>> up, down;  // (each object's sources, and what is made from each)
    for (const auto& p : myParts) {
        std::set<qint64> from = sourcesOf(*p);
        for (qint64 s : from) down[s].insert(p->uid);
        up[p->uid] = std::move(from);
    }
    std::set<qint64> found(uids.begin(), uids.end());
    auto walk = [&](const std::map<qint64, std::set<qint64>>& links) {
        std::vector<qint64> todo(uids.begin(), uids.end());
        std::set<qint64> reached(uids.begin(), uids.end());
        while (!todo.empty()) {
            const qint64 u = todo.back();
            todo.pop_back();
            const auto it = links.find(u);
            if (it == links.end()) continue;
            for (qint64 next : it->second)
                if (reached.insert(next).second) todo.push_back(next);
        }
        found.insert(reached.begin(), reached.end());
    };
    if (ancestors) walk(up);
    if (descendants) walk(down);
    return found;
}

bool MainWindow::treeRowHidden(const Part* p) const {
    if (isPartPiece(p)) return true;  // (a Part's pieces and joints: the Part is one object)
    if (myTreeFilterOn && myTreeFilterSeen.count(p->uid)) return !myTreeFilterKept.count(p->uid);
    return p->ghost && !(myGhostsButton && myGhostsButton->isChecked());
}

bool MainWindow::hideGhostsOutOfTree() {
    bool any = false;
    for (const auto& up : myParts) {
        if (!up->ghost || !treeRowHidden(up.get())) continue;
        for (int view : viewIds()) {
            Part::ViewLook look = up->lookIn(view);
            if (!look.visible) continue;
            look.visible = false;
            up->setLookIn(view, look, viewIds());
            any = true;
        }
    }
    return any;
}

void MainWindow::refreshTreeFolders() {
    // Under a filter: a folder seen while something in it is, labels away; without one, all of them seen.
    std::function<bool(QTreeWidgetItem*)> seen = [&](QTreeWidgetItem* it) {
        if (isLabel(it)) {
            if (it->isHidden() != myTreeFilterOn) it->setHidden(myTreeFilterOn);
            return false;
        }
        if (!isCollection(it)) return !it->isHidden();
        bool any = false;
        for (int i = 0; i < it->childCount(); ++i) any = seen(it->child(i)) || any;
        const bool hide = myTreeFilterOn && !any;
        if (it->isHidden() != hide) it->setHidden(hide);
        return !hide;
    };
    QSignalBlocker block(myTree);
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) seen(myTree->topLevelItem(i));
}

void MainWindow::applyTreeFilter() {
    const bool showGhosts = myGhostsButton && myGhostsButton->isChecked();
    std::vector<const TreeFilterRule*> rules;
    std::vector<std::set<qint64>> lineages;  // (each Lineage rule's objects)
    bool anyLineage = false;
    for (const TreeFilterRule& r : myTreeFilter) {
        if (!r.active) continue;
        rules.push_back(&r);
        lineages.push_back(r.type == "Lineage" ? lineageOf(r.uids, r.ancestors, r.descendants) : std::set<qint64>());
        anyLineage = anyLineage || r.type == "Lineage";
    }
    myTreeFilterOn = !rules.empty();
    myTreeFilterSeen.clear();
    myTreeFilterKept.clear();
    const int view = activeViewId();
    for (const auto& up : myParts) {
        const Part& p = *up;
        myTreeFilterSeen.insert(p.uid);
        // Ghosts: kept when Show ghosts is down, or on a lineage (where an object comes from).
        if (p.ghost && !showGhosts && !anyLineage) continue;
        bool keep = true;
        for (size_t i = 0; i < rules.size() && keep; ++i) {
            const TreeFilterRule& r = *rules[i];
            if (r.type == "Lineage") {
                keep = lineages[i].count(p.uid) > 0;
            } else if (r.type == "Kind") {
                keep = r.chosen.contains(prim::kindName(p.kind));
            } else if (r.type == "Name") {
                const QString text = r.text.trimmed();
                if (text.isEmpty()) continue;
                if (text.contains('*') || text.contains('?'))
                    keep = QRegularExpression::fromWildcard(text, Qt::CaseInsensitive).match(p.name).hasMatch();
                else
                    keep = p.name.contains(text, Qt::CaseInsensitive);
            } else if (r.type == "State") {
                const bool shown = !p.ghost && p.lookIn(view).visible;
                keep = (r.chosen.contains("Shown") && shown) || (r.chosen.contains("Hidden") && !shown) ||
                       (r.chosen.contains("Stale") && p.stale) ||
                       (r.chosen.contains("Failed") && !p.remakeError.isEmpty()) ||
                       (r.chosen.contains("Ghost") && p.ghost) || (r.chosen.contains("Parametric") && p.hasRemake());
            }
        }
        if (keep) myTreeFilterKept.insert(p.uid);
    }
    myFilterOffRow->setVisible(!myTreeFilterOn);
    myFilterOnRow->setVisible(myTreeFilterOn);
    refreshGhostTree();
    if (hideGhostsOutOfTree()) setModified(true);
    updateVisibility();
}

void MainWindow::resetTreeFilter() {
    myTreeFilterOn = false;
    myTreeFilterSeen.clear();
    myTreeFilterKept.clear();
    myFilterOffRow->setVisible(true);
    myFilterOnRow->setVisible(false);
    refreshGhostTree();
    if (hideGhostsOutOfTree()) setModified(true);
    updateVisibility();
    if (QTreeWidgetItem* it = myTree->currentItem(); it && it->isSelected()) myTree->scrollToItem(it);
}

/// The objects selected, in the tree or in a 3D view (a sub-shape: its object), once each.
std::vector<qint64> MainWindow::selectedUids() {
    std::vector<qint64> uids;
    const auto add = [&uids](const Part* p) {
        if (p && std::find(uids.begin(), uids.end(), p->uid) == uids.end()) uids.push_back(p->uid);
    };
    for (const Part* p : selectedObjects()) add(p);
    for (const SubShape& sub : selectedSubShapes()) add(sub.part);
    return uids;
}

void MainWindow::filterLineage(const std::vector<qint64>& uids) {
    if (uids.empty()) return;
    if (myTreeFilterDialog) myTreeFilterDialog->close();
    TreeFilterRule rule;
    rule.type = "Lineage";
    rule.uids = uids;
    myTreeFilter = {rule};
    applyTreeFilter();
}

/// The filter's window: its rules (each active or not; Add rule, a cross to remove one); OK applies them, Cancel
/// leaves the tree as it was. Not modal: a Lineage rule's field takes the objects selected meanwhile (in the tree or
/// a 3D view) while it is the active field (framed; a click on another one makes that one active).
void MainWindow::editTreeFilter() {
    if (myTreeFilterDialog) {
        myTreeFilterDialog->raise();
        myTreeFilterDialog->activateWindow();
        return;
    }
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Filter the tree");
    dialog->setWindowIcon(icons::treeFilter(0));
    myTreeFilterDialog = dialog;
    auto rules = std::make_shared<std::vector<TreeFilterRule>>(myTreeFilter);
    auto* layout = new QVBoxLayout(dialog);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* listBox = new QWidget;
    auto* list = new QVBoxLayout(listBox);
    list->setContentsMargins(0, 0, 0, 0);
    list->addStretch(1);
    scroll->setWidget(listBox);
    layout->addWidget(scroll, 1);

    // The active Lineage field (its rule's index), framed; the selection goes into it.
    auto active = std::make_shared<int>(-1);
    auto fields = std::make_shared<std::map<int, QLineEdit*>>();
    auto namesOf = [this](const std::vector<qint64>& uids) {
        QStringList names;
        for (qint64 u : uids)
            if (const Part* p = partByUid(u)) names << p->name;
        return names.join(", ");
    };
    auto frameActive = [active, fields] {
        for (auto& [i, f] : *fields) f->setStyleSheet(i == *active ? "border: 2px solid palette(highlight)" : "");
    };
    // A click on a Lineage field makes it the active one; the selection then fills it.
    struct Clicks : QObject {
        std::function<void(QObject*)> pressed;
        bool eventFilter(QObject* o, QEvent* e) override {
            if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::FocusIn) pressed(o);
            return false;
        }
    };
    auto* clicks = new Clicks;
    clicks->setParent(dialog);
    clicks->pressed = [=](QObject* o) {
        const QVariant index = o->property("ruleIndex");
        if (!index.isValid()) return;
        *active = index.toInt();
        frameActive();
    };
    auto rebuild = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> again = rebuild;  // (the rows' buttons: no cycle)
    *rebuild = [=, this] {
        while (list->count() > 1) {  // (the stretch stays last)
            QLayoutItem* item = list->takeAt(0);
            delete item->widget();
            delete item;
        }
        fields->clear();
        for (int i = 0; i < int(rules->size()); ++i) {
            TreeFilterRule& r = (*rules)[size_t(i)];
            auto* row = new QFrame;
            row->setFrameShape(QFrame::StyledPanel);
            auto* h = new QHBoxLayout(row);
            auto* on = new QCheckBox(r.type);
            on->setToolTip("Active (unchecked: kept, not applied)");
            on->setChecked(r.active);
            QObject::connect(on, &QCheckBox::toggled, row, [rules, i](bool b) { (*rules)[size_t(i)].active = b; });
            h->addWidget(on);
            if (r.type == "Lineage") {
                auto* field = new QLineEdit(namesOf(r.uids));
                field->setReadOnly(true);
                field->setPlaceholderText("Select the objects");
                field->installEventFilter(clicks);
                field->setProperty("ruleIndex", i);
                (*fields)[i] = field;
                h->addWidget(field, 1);
                auto* upBox = new QCheckBox("Ancestors");
                upBox->setChecked(r.ancestors);
                QObject::connect(upBox, &QCheckBox::toggled, row, [rules, i](bool b) { (*rules)[size_t(i)].ancestors = b; });
                auto* downBox = new QCheckBox("Descendants");
                downBox->setChecked(r.descendants);
                QObject::connect(downBox, &QCheckBox::toggled, row,
                                 [rules, i](bool b) { (*rules)[size_t(i)].descendants = b; });
                h->addWidget(upBox);
                h->addWidget(downBox);
            } else if (r.type == "Name") {
                auto* field = new QLineEdit(r.text);
                field->setPlaceholderText("Part of the name, or a pattern (Pedal*)");
                QObject::connect(field, &QLineEdit::textChanged, row, [rules, i](const QString& t) { (*rules)[size_t(i)].text = t; });
                h->addWidget(field, 1);
            } else {  // Kind, State: items to check (any of them)
                QStringList items;
                if (r.type == "Kind")
                    for (PrimKind k : kAllKinds) items << prim::kindName(k);
                else
                    for (const char* s : kStates) items << s;
                auto* button = new QToolButton;
                button->setPopupMode(QToolButton::InstantPopup);
                button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
                button->setText(chosenText(r.chosen, "Choose..."));
                auto* menu = new QMenu(button);
                for (const QString& item : items) {
                    QAction* a = menu->addAction(item);
                    a->setCheckable(true);
                    a->setChecked(r.chosen.contains(item));
                    QObject::connect(a, &QAction::toggled, button, [rules, i, item, button](bool b) {
                        QStringList& chosen = (*rules)[size_t(i)].chosen;
                        chosen.removeAll(item);
                        if (b) chosen << item;
                        button->setText(chosenText(chosen, "Choose..."));
                    });
                }
                button->setMenu(menu);
                h->addWidget(button, 1);
            }
            auto* remove = new QToolButton;
            remove->setIcon(icons::treeFilter(3));
            remove->setToolTip("Remove this rule");
            QObject::connect(remove, &QToolButton::clicked, dialog, [=] {
                rules->erase(rules->begin() + i);
                if (*active == i) *active = -1;
                else if (*active > i) --*active;
                QTimer::singleShot(0, dialog, [again] {
                    if (auto f = again.lock()) (*f)();
                });
            });
            h->addWidget(remove);
            list->insertWidget(list->count() - 1, row);
        }
        frameActive();
    };

    auto* add = new QPushButton(icons::treeFilter(0), "Add rule");
    auto* addMenu = new QMenu(add);
    for (const char* type : {"Lineage", "Kind", "Name", "State"})
        addMenu->addAction(type, dialog, [=, this] {
            TreeFilterRule r;
            r.type = type;
            if (r.type == "Lineage") {  // (the selection, if any; then the field that takes the next one)
                r.uids = selectedUids();
                *active = int(rules->size());
            }
            rules->push_back(r);
            (*rebuild)();
        });
    add->setMenu(addMenu);
    layout->addWidget(add, 0, Qt::AlignLeft);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(box);
    QObject::connect(box, &QDialogButtonBox::accepted, dialog, [=, this] {
        myTreeFilter = *rules;
        applyTreeFilter();
        dialog->close();
    });
    QObject::connect(box, &QDialogButtonBox::rejected, dialog, &QDialog::close);

    (*rebuild)();
    QObject::connect(this, &MainWindow::userSelectionChanged, dialog, [=, this] {
        if (*active < 0 || *active >= int(rules->size()) || !fields->count(*active)) return;
        const std::vector<qint64> uids = selectedUids();
        (*rules)[size_t(*active)].uids = uids;
        (*fields)[*active]->setText(namesOf(uids));
    });
    dialog->resize(620, 320);
    dialog->show();
}
