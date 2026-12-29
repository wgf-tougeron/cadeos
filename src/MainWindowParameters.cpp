// The study's parameters: the Parameters panel (a table name / expression / value), their values, where they are used.
#include "Expression.h"
#include "Log.h"
#include "MainWindow.h"
#include "Icons.h"
#include "Sketch.h"
#include "Viewer.h"

#include <QClipboard>
#include <QToolTip>
#include <AIS_InteractiveContext.hxx>
#include <AIS_Shape.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>

#include <QDialog>
#include <QHBoxLayout>
#include <QScopedValueRollback>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QStatusBar>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>
#include <set>

namespace {
constexpr int kColParamName = 0, kColParamExpression = 1, kColParamValue = 2, kColParamPublic = 3;
}

void MainWindow::createParametersPanel(QDockWidget::DockWidgetFeatures features) {
    auto* box = new QWidget;
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(2, 2, 2, 2);
    auto* buttons = new QHBoxLayout;
    auto* add = new QToolButton;
    add->setText("+");
    add->setToolTip("New parameter");
    auto* remove = new QToolButton;
    remove->setText("−");
    remove->setToolTip("Delete the selected parameters");
    auto* help = new QToolButton;
    help->setText("?");
    help->setToolTip("What can be written");
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    buttons->addWidget(help);
    layout->addLayout(buttons);
    myParametersTable = new QTableWidget(0, 4);
    myParametersTable->setHorizontalHeaderLabels({"Name", "Expression", "Value", "Public"});
    myParametersTable->horizontalHeaderItem(kColParamPublic)->setToolTip("Shown when this study is a library entry being imported");
    // Narrow columns (each one's borders can be moved): a name like "length_2", an expression and a value like
    // "-1.2346e+06" (the value: 5 digits, its copy button before it), Public no wider than its title.
    {
        QHeaderView* header = myParametersTable->horizontalHeader();
        header->setSectionResizeMode(QHeaderView::Interactive);
        header->setStretchLastSection(false);
        const QFontMetrics fm(myParametersTable->font());
        header->resizeSection(kColParamName, fm.horizontalAdvance("length_2") + 18);
        header->resizeSection(kColParamExpression, fm.horizontalAdvance("-1.2346e+06") + 18);
        header->resizeSection(kColParamValue, fm.horizontalAdvance("-1.2346e+06") + 40);
        header->setSectionResizeMode(kColParamPublic, QHeaderView::ResizeToContents);
    }
    myParametersTable->verticalHeader()->hide();
    myParametersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    layout->addWidget(myParametersTable);
    myParametersDock = new QDockWidget("Parameters", this);
    myParametersDock->setObjectName("ParametersDock");
    myParametersDock->setFeatures(features);
    myParametersDock->setWidget(box);
    myParametersDock->setMinimumWidth(200);
    addDockWidget(Qt::LeftDockWidgetArea, myParametersDock);

    connect(add, &QToolButton::clicked, this, [this] {
        int n = 1;
        auto taken = [this](const QString& name) {
            return std::any_of(myParameters.begin(), myParameters.end(), [&](const Parameter& p) { return p.name == name; });
        };
        while (taken(QString("p%1").arg(n))) ++n;
        myParameters.push_back({QString("p%1").arg(n), "0"});
        recomputeParameters();
        setModified(true);
        myParametersTable->editItem(myParametersTable->item(int(myParameters.size()) - 1, kColParamName));
    });
    connect(remove, &QToolButton::clicked, this, [this] {
        std::set<int> rows;
        for (const QModelIndex& i : myParametersTable->selectionModel()->selectedRows()) rows.insert(i.row());
        QStringList refused;
        for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
            const QString name = myParameters[*it].name;
            const QStringList users = parameterUsers(name);
            if (!users.isEmpty()) {
                refused << name + " (" + users.join(", ") + ")";
                continue;
            }
            myParameters.erase(myParameters.begin() + *it);
        }
        if (!refused.isEmpty()) showError("Used, not deleted: " + refused.join("; "));
        recomputeParameters();
        setModified(true);
    });
    connect(help, &QToolButton::clicked, this, [this] {
        auto* text = new QTextBrowser;
        text->setHtml(expr::help());
        QDialog dialog(this);
        dialog.setWindowTitle("Parameters and expressions");
        auto* l = new QVBoxLayout(&dialog);
        l->addWidget(text);
        dialog.resize(560, 560);
        dialog.exec();
    });
    connect(myParametersTable, &QTableWidget::cellChanged, this, &MainWindow::parameterCellChanged);
    // A parameter selected: the objects using it highlighted in the tree and in the active view (magenta).
    connect(myParametersTable, &QTableWidget::itemSelectionChanged, this, [this] {
        std::vector<Part*> users;
        for (const QModelIndex& i : myParametersTable->selectionModel()->selectedRows())
            if (i.row() < int(myParameters.size())) parameterUsers(myParameters[size_t(i.row())].name, &users);
        markInTree(users);
        std::vector<TopoDS_Shape> shapes;
        for (Part* p : users) {
            QString ignored;
            if (ensureShape(p, ignored) && !p->shape.IsNull()) shapes.push_back(p->shape);
        }
        myJournalMarked.clear();  // (the journal's mark replaced)
        showMarks(shapes, false);
        myViewer->context()->UpdateCurrentViewer();
    });
}

bool MainWindow::parameterValue(const QString& name, double& value) const {
    for (const Parameter& p : myParameters)
        if (p.name == name && p.error.isEmpty() && !p.empty) {
            value = p.value;
            return true;
        }
    return false;
}

void MainWindow::recomputeParameters() {
    DLOG_SLOW("MainWindow::recomputeParameters");
    std::map<QString, int> state;  // 1: being computed (a loop if met again), 2: done
    std::function<bool(size_t)> compute = [&](size_t i) -> bool {
        Parameter& p = myParameters[i];
        if (state[p.name] == 2) return p.error.isEmpty();
        if (state[p.name] == 1) {
            p.error = "Uses itself (a loop)";
            return false;
        }
        state[p.name] = 1;
        double v = 0;
        QString why, used;  // used: a parameter it uses that has an error (a loop...)
        bool usesEmpty = p.expression.trimmed().isEmpty();  // (no value: empty, not an error)
        const bool ok = !usesEmpty && expr::evaluate(p.expression, [&](const QString& name, double& out) {
            for (size_t j = 0; j < myParameters.size(); ++j)
                if (myParameters[j].name == name) {
                    if (!compute(j)) {
                        if (myParameters[j].empty) usesEmpty = true;
                        else if (used.isEmpty()) used = name;
                        return false;
                    }
                    out = myParameters[j].value;
                    return true;
                }
            return false;
        }, v, &why);
        Parameter& self = myParameters[i];  // (the vector is not resized meanwhile)
        self.value = ok ? v : 0;
        self.empty = !ok && usesEmpty && used.isEmpty();
        self.error = ok || self.empty ? QString() : used.isEmpty() ? why : QString("Uses %1, which has an error (a loop?)").arg(used);
        state[p.name] = 2;
        return ok;
    };
    for (size_t i = 0; i < myParameters.size(); ++i) compute(i);
    refreshParametersTable();
}

void MainWindow::refreshParametersTable() {
    if (!myParametersTable) return;
    const QScopedValueRollback filling(myFillingParameters, true);
    myParametersTable->setRowCount(int(myParameters.size()));
    for (int r = 0; r < int(myParameters.size()); ++r) {
        const Parameter& p = myParameters[size_t(r)];
        auto cell = [&](int c, const QString& text, bool editable) {
            QTableWidgetItem* it = myParametersTable->item(r, c);
            if (!it) {
                it = new QTableWidgetItem;
                myParametersTable->setItem(r, c, it);
            }
            if (it->text() != text) it->setText(text);
            it->setFlags(editable ? Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable
                                  : Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            return it;
        };
        cell(kColParamName, p.name, true);
        cell(kColParamExpression, p.expression, true);
        // The value: 5 digits, its copy button before it (every digit copied); an error in red; empty: nothing.
        QTableWidgetItem* value = cell(kColParamValue, QString(), false);
        value->setToolTip(p.error.isEmpty() ? QString::number(p.value, 'g', 17) : p.error);
        auto* label = qobject_cast<QLabel*>(myParametersTable->cellWidget(r, kColParamValue));
        if (!label) {
            label = new QLabel;
            label->setContentsMargins(3, 0, 3, 0);
            label->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::TextSelectableByMouse);
            connect(label, &QLabel::linkActivated, this, [label](const QString& link) {
                QApplication::clipboard()->setText(link.mid(5));
                QToolTip::showText(QCursor::pos(), "Copied: " + link.mid(5), label);
            });
            myParametersTable->setCellWidget(r, kColParamValue, label);
        }
        static const QString copyIcon = icons::copyImageHtml();
        label->setText(p.empty ? QString()
                       : !p.error.isEmpty() ? QString("<span style='color:#d00000'>error</span>")
                       : QString("<a href='copy:%1'>%2</a> %3").arg(QString::number(p.value, 'g', 17), copyIcon,
                                                                     QString::number(p.value, 'g', 5)));
        label->setToolTip(value->toolTip());
        QTableWidgetItem* pub = cell(kColParamPublic, QString(), false);
        pub->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        pub->setCheckState(p.isPublic ? Qt::Checked : Qt::Unchecked);
        // Used by nothing (no object, no sketch, no other parameter): grayed.
        const bool unused = parameterUsers(p.name).isEmpty();
        for (int c : {kColParamName, kColParamExpression})
            if (QTableWidgetItem* it = myParametersTable->item(r, c)) {
                it->setForeground(unused ? QBrush(QColor(150, 150, 150)) : QBrush());
                it->setToolTip(unused ? "Used by nothing" : QString());
            }
    }
}

void MainWindow::parameterCellChanged(int row, int column) {
    if (myFillingParameters || row >= int(myParameters.size())) return;
    Parameter& p = myParameters[size_t(row)];
    const QString text = myParametersTable->item(row, column)->text().trimmed();
    const QString old = p.name;
    if (column == kColParamName) {
        if (text == p.name) return;
        const bool taken = std::any_of(myParameters.begin(), myParameters.end(), [&](const Parameter& q) { return q.name == text; });
        if (!expr::isName(text) || taken) {
            showError(taken ? text + ": another parameter has this name."
                                           : text + ": a name starts with a letter or _, then letters, digits or _ "
                                                    "(not a function or a constant).");
            refreshParametersTable();
            return;
        }
        if (!parameterUsers(old).isEmpty()) {
            showError(old + " is used (" + parameterUsers(old).join(", ") + "): not renamed.");
            refreshParametersTable();
            return;
        }
        p.name = text;
    } else if (column == kColParamExpression) {
        if (text == p.expression) return;
        p.expression = text;
    } else if (column == kColParamPublic) {
        const bool on = myParametersTable->item(row, column)->checkState() == Qt::Checked;
        if (on == p.isPublic) return;
        p.isPublic = on;
        setModified(true);
        return;
    } else {
        return;
    }
    recomputeParameters();
    markParameterUsersStale(p.name);
    followParameters();
    setModified(true);
}

QStringList MainWindow::parameterUsers(const QString& name, std::vector<Part*>* objects) const {
    QStringList users;
    for (const Parameter& p : myParameters)
        if (p.name != name && expr::namesIn(p.expression).contains(name)) users << p.name;
    for (const auto& up : myParts) {  // sketches: their dimensions
        if (up->kind != PrimKind::Sketch || up->sketch.isEmpty()) continue;
        bool uses = false;
        for (const QJsonValue& c : up->sketch["constraints"].toArray())
            if (expr::namesIn(c.toObject()["expression"].toString()).contains(name)) uses = true;
        if (!uses) continue;
        users << up->name;
        if (objects) objects->push_back(up.get());
    }
    for (const auto& up : myParts) {
        if (!up->hasRemake()) continue;
        bool uses = false;
        for (const QJsonValue& v : up->remake["values"].toArray())
            if (expr::namesIn(v.toObject()["value"].toString()).contains(name)) uses = true;
        if (!uses) continue;
        users << up->name;
        if (objects) objects->push_back(up.get());
    }
    return users;
}

/// The parametric objects using this parameter (or a parameter using it) are out of date.
void MainWindow::markParameterUsersStale(const QString& name) {
    std::set<QString> names{name};
    bool grew = true;
    while (grew) {
        grew = false;
        for (const Parameter& p : myParameters)
            if (!names.count(p.name))
                for (const QString& n : expr::namesIn(p.expression))
                    if (names.count(n) && names.insert(p.name).second) grew = true;
    }
    std::set<qint64> users;
    for (const QString& n : names) {
        std::vector<Part*> objects;
        parameterUsers(n, &objects);
        for (Part* o : objects)
            if (o->hasRemake() && !o->stale) {  // (a sketch: made again with the new values, below)
                refreshGeometry(o, [o] { o->stale = true; });
                users.insert(o->uid);
            }
    }
    if (users.empty()) return;
    markDescendantsStale(users);
    updateRemakeStyles();
    updateVisibility();
}

QJsonArray MainWindow::parametersJson() const {
    QJsonArray list;
    for (const Parameter& p : myParameters) {
        QJsonObject o{{"name", p.name}, {"expression", p.expression}};
        if (!p.isPublic) o["public"] = false;
        list.append(o);
    }
    return list;
}

void MainWindow::readParameters(const QJsonArray& list) {
    myParameters.clear();
    for (const QJsonValue& v : list) {
        Parameter p{v.toObject()["name"].toString(), v.toObject()["expression"].toString()};
        p.isPublic = v.toObject()["public"].toBool(true);
        myParameters.push_back(p);
    }
    recomputeParameters();
}

void MainWindow::setParameter(const QString& name, const QString& expression) {
    auto it = std::find_if(myParameters.begin(), myParameters.end(), [&](const Parameter& p) { return p.name == name; });
    if (it == myParameters.end()) myParameters.push_back({name, expression});
    else if (it->expression == expression) return;
    else it->expression = expression;
    recomputeParameters();
    markParameterUsersStale(name);
    followParameters();
    setModified(true);
}

void MainWindow::followParameters() {
    DLOG_SLOW("MainWindow::followParameters");
    QStringList failed;
    for (const auto& up : myParts) {
        Part* part = up.get();
        if (part->kind != PrimKind::Sketch || part->sketch.isEmpty() || part == mySketchEdited) continue;
        sketch::Sketch s;
        if (!sketch::fromJson(part->sketch, s)) continue;
        bool changed = false;
        for (sketch::Constraint& c : s.constraints) {
            if (c.expression.isEmpty() || c.measure) continue;
            double v = 0;
            if (!expr::evaluate(c.expression, [this](const QString& n, double& out) { return parameterValue(n, out); }, v)) continue;
            if (std::abs(v - c.value) > 1e-12 * std::max(1.0, std::abs(v))) {
                c.value = v;
                changed = true;
            }
        }
        if (!changed) continue;
        QString why;
        std::vector<int> auxiliary;
        TopoDS_Shape shape;
        if (!sketch::solve(s) || (shape = sketch::build(s, &why, &auxiliary)).IsNull()) {
            failed << part->name;
            continue;
        }
        updateSketchObject(part, s, shape, auxiliary);  // (its parametric children out of date)
    }
    if (!failed.isEmpty()) showError("Not solved with the new values (unchanged): " + failed.join(", "));
    // The joints' values typed (a parameter in them): the assembly takes them.
    if (anyDrivenJoint()) {
        QString report;
        solveMates(&report);
        statusBar()->showMessage("Joints: " + report, 6000);
    }
}

void MainWindow::markInTree(const std::vector<Part*>& parts) {
    const QBrush mark(QColor(0xff, 0x00, 0x55)), text(Qt::white);
    QSignalBlocker block(myTree);
    bool first = true;
    for (QTreeWidgetItem* it : partItems()) {
        const bool marked = std::find(parts.begin(), parts.end(), partOf(it)) != parts.end();
        if (marked == it->data(0, Qt::UserRole + 40).toBool()) continue;
        it->setData(0, Qt::UserRole + 40, marked);
        for (int c = 0; c < myTree->columnCount(); ++c) {
            it->setBackground(c, marked ? mark : QBrush());
            it->setForeground(c, marked ? text : QBrush());
        }
        if (marked && first) {
            for (QTreeWidgetItem* up = it->parent(); up; up = up->parent()) up->setExpanded(true);
            myTree->scrollToItem(it);
            first = false;
        }
    }
    updateRemakeStyles();  // (unmarked: a stale object's own look again)
}

void MainWindow::showJournalMarks(const std::vector<Part*>& parts, const std::vector<TopoDS_Shape>& shapes, const QString& link) {
    const auto& ctx = myViewer->context();
    if (!myJournalMarker.IsNull()) ctx->Remove(myJournalMarker, Standard_False);
    myJournalMarker.Nullify();
    const bool again = link == myJournalMarked;
    myJournalMarked = again ? QString() : link;
    markInTree(again ? std::vector<Part*>{} : parts);
    if (!again) showMarks(shapes, true);
    ctx->UpdateCurrentViewer();
}

/// These shapes in thick magenta wireframe in the active view (hidden objects' too; above everything or not), in
/// place of the last ones (none: the mark goes).
void MainWindow::showMarks(const std::vector<TopoDS_Shape>& shapes, bool aboveAll) {
    const auto& ctx = myViewer->context();
    if (!myJournalMarker.IsNull()) ctx->Remove(myJournalMarker, Standard_False);
    myJournalMarker.Nullify();
    if (shapes.empty()) return;
    TopoDS_Compound all;
    BRep_Builder b;
    b.MakeCompound(all);
    for (const TopoDS_Shape& s : shapes) b.Add(all, s);
    myJournalMarker = new AIS_Shape(all);
    const Quantity_Color color(1.0, 0.0, 0x55 / 255.0, Quantity_TOC_sRGB);  // (the tree's mark)
    myJournalMarker->SetColor(color);
    myJournalMarker->SetWidth(3.0);
    ctx->Display(myJournalMarker, AIS_WireFrame, -1, Standard_False);  // not selectable
    ctx->SetZLayer(myJournalMarker, aboveAll ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Top);
    myViewer->showOnlyHere(myJournalMarker);
}
