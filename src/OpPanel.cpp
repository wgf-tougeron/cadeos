#include "OpPanel.h"
#include <functional>
#include "Icons.h"
#include "NumberEdit.h"

#include <QColorDialog>
#include <QPainter>

#include <BRep_Builder.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <cmath>
#include <map>
#include <QCheckBox>
#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QToolTip>
#include <QComboBox>
#include <QJsonObject>
#include <QFormLayout>
#include <QGridLayout>
#include <QMouseEvent>
#include <QHBoxLayout>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
const char* kOutline = "border: 2px solid palette(highlight)";
}  // namespace

OpPanel::OpPanel(const QString& title, InputsPicker pick, QWidget* parent)
    : OperationPanel(parent), myPick(std::move(pick)) {
    myLayout = new QVBoxLayout(this);
    myLayout->setContentsMargins(0, 0, 0, 0);
    auto* heading = new QLabel("<b>" + title.toHtmlEscaped() + "</b>");
    heading->setObjectName("opTitle");
    {  // its title, and "?" on the right: the operation's help (what for, an example, Try it)
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->addWidget(heading, 1);
        auto* help = new QToolButton;
        help->setObjectName("opHelp");
        help->setToolTip("Help");
        help->setAutoRaise(true);
        {  // a blue disk with a white "?": easy to see
            const int size = 22;
            const qreal dpr = help->devicePixelRatioF();
            QPixmap pm(int(size * dpr), int(size * dpr));
            pm.setDevicePixelRatio(dpr);
            pm.fill(Qt::transparent);
            QPainter painter(&pm);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor("#2f6fd6"));
            painter.drawEllipse(QRectF(1, 1, size - 2, size - 2));
            QFont font = help->font();
            font.setBold(true);
            font.setPixelSize(15);
            painter.setFont(font);
            painter.setPen(Qt::white);
            painter.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, "?");
            painter.end();
            help->setIcon(QIcon(pm));
            help->setIconSize(QSize(size, size));
        }
        connect(help, &QToolButton::clicked, this, [this] { emit helpRequested(currentTab()); });
        row->addWidget(help);
        myLayout->addLayout(row);
    }

    myCommon = new QWidget;
    auto* commonForm = new QFormLayout(myCommon);
    commonForm->setContentsMargins(0, 0, 0, 0);
    myCommon->hide();
    myLayout->addWidget(myCommon);

    myTabs = new QTabWidget;
    myTabs->setObjectName("tabs");
    myTabs->setTabBarAutoHide(true);
    myTabs->setUsesScrollButtons(true);
    myTabs->tabBar()->installEventFilter(this);  // the wheel scrolls the tab names, never changes the tab
    myTabs->hide();
    myLayout->addWidget(myTabs);

    mySecondary = new QWidget;
    auto* secondaryForm = new QFormLayout(mySecondary);
    secondaryForm->setContentsMargins(0, 0, 0, 0);
    mySecondary->hide();
    myLayout->addWidget(mySecondary);

    myStatus = new QLabel;
    myStatus->setObjectName("status");
    connect(myStatus, &QLabel::linkActivated, this, [this](const QString& link) {  // a measure's copy button
        if (link.startsWith("select:")) {
            emit selectRequested(link.mid(7));
            return;
        }
        if (!link.startsWith("copy:")) return;
        QGuiApplication::clipboard()->setText(link.mid(5));
        QToolTip::showText(QCursor::pos(), "Copied: " + link.mid(5), myStatus);
    });
    myStatus->setWordWrap(true);
    myStatus->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);  // (copied: an error to quote)
    myLayout->addWidget(myStatus);

    myLayout->addStretch();
}

// ---------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------

void OpPanel::addNameField() {
    if (myName) return;
    auto* row = new QWidget;
    auto* f = new QFormLayout(row);
    f->setContentsMargins(0, 0, 0, 0);
    myName = new QLineEdit;
    myName->setObjectName("resultName");
    myName->setPlaceholderText("automatic");
    f->addRow("N&ame", myName);  // Alt+A: to the name, its text selected
    myLayout->insertWidget(1, row);  // under the title
}

void OpPanel::addFolderField(std::function<QString()> pick) {
    if (myFolder) return;
    myFolderPick = std::move(pick);
    auto* row = new QWidget;
    auto* f = new QFormLayout(row);
    f->setContentsMargins(0, 0, 0, 0);
    myFolder = new QLineEdit;
    myFolder->setObjectName("resultFolder");
    myFolder->setReadOnly(true);
    myFolder->setPlaceholderText("target");
    myFolder->installEventFilter(this);
    f->addRow("Target", myFolder);
    myLayout->insertWidget(myName ? 2 : 1, row);  // under the name
}

bool OpPanel::folderChosen() const {
    return myFolder && !myFolder->text().isEmpty();
}

void OpPanel::setFolderName(const QString& name) {
    if (myFolder) myFolder->setText(name);
}

void OpPanel::setResultName(const QString& name) {
    if (myName) myName->setText(name);
}

QString OpPanel::resultName() const {
    return myName ? myName->text().trimmed() : QString();
}

int OpPanel::addTab(const QString& label) {
    auto* page = new QWidget;
    auto* f = new QFormLayout(page);
    f->setContentsMargins(4, 4, 4, 4);
    myPages.push_back(page);
    myTabs->show();
    return myTabs->addTab(page, label);
}

QFormLayout* OpPanel::valueForm(int tab, const QString& name) {
    static const QStringList general{"showOriginal", "preview", "onTop", "copy", "deleteSources", "deleteTools", "hideTools", "hideSources", "hideParents", "deleteParents", "Preview"};
    if (tab >= 0 || general.contains(name)) return form(tab);
    mySecondary->show();
    return static_cast<QFormLayout*>(mySecondary->layout());
}

QFormLayout* OpPanel::form(int tab) {
    if (tab < 0) {
        myCommon->show();
        return static_cast<QFormLayout*>(myCommon->layout());
    }
    return static_cast<QFormLayout*>(myPages[size_t(tab)]->layout());
}

/// Where a field goes: its tab; common to all tabs, a secondary one below the tabs (the main fields first), the
/// others above them.
QFormLayout* OpPanel::fieldForm(int tab, const FieldSpec& spec) {
    if (tab < 0 && spec.secondary) {
        mySecondary->show();
        return static_cast<QFormLayout*>(mySecondary->layout());
    }
    return form(tab);
}

/// The sub-shapes a bigger shape gives a field (named label:type_index, the index in the shape's map of that type).
std::vector<std::pair<TopoDS_Shape, QString>> OpPanel::explodeOf(const Field* f, const TopoDS_Shape& shape, const QString& label) const {
    static const std::map<TopAbs_ShapeEnum, const char*> typeNames = {
        {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"}, {TopAbs_WIRE, "wire"}, {TopAbs_FACE, "face"},
        {TopAbs_SHELL, "shell"}, {TopAbs_SOLID, "solid"}, {TopAbs_COMPSOLID, "compsolid"}};
    std::vector<std::pair<TopoDS_Shape, QString>> result;
    std::vector<TopoDS_Shape> subs;
    if (f->spec.explodeInto) {
        subs = f->spec.explodeInto(shape);
    } else if (!f->spec.accepted.empty()) {
        TopTools_IndexedMapOfShape map;
        TopExp::MapShapes(shape, f->spec.accepted.front(), map);
        for (int i = 1; i <= map.Extent(); ++i) subs.push_back(map(i));
    }
    for (const TopoDS_Shape& sub : subs) {
        TopTools_IndexedMapOfShape map;
        TopExp::MapShapes(shape, sub.ShapeType(), map);
        const char* type = typeNames.count(sub.ShapeType()) ? typeNames.at(sub.ShapeType()) : "shape";
        result.emplace_back(sub, QString("%1:%2_%3").arg(label, type).arg(map.FindIndex(sub)));
    }
    return result;
}

void OpPanel::addField(int tab, const FieldSpec& spec) {
    auto f = std::make_unique<Field>();
    Field* raw = f.get();
    f->spec = spec;
    f->tab = tab;
    auto* row = new QHBoxLayout;
    f->button = new QToolButton;
    f->button->setIcon(icons::pick());
    f->button->setCheckable(true);
    f->button->setObjectName("pick_" + spec.name);
    f->button->setToolTip("Pick");
    connect(f->button, &QToolButton::clicked, this, [this, raw] { activate(raw); });
    if (spec.kind == FieldKind::Single) {
        f->line = new QLineEdit;
        f->line->setReadOnly(true);
        f->line->setPlaceholderText(spec.placeholder);
        f->line->setObjectName(spec.name);
        f->line->installEventFilter(this);  // a click in it makes it active
        row->addWidget(f->line);
        row->addWidget(f->button);
    } else {
        f->list = new QListWidget;
        f->list->setObjectName(spec.name);
        f->list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        f->list->setMaximumHeight(110);
        f->list;
        if (spec.kind == FieldKind::List) {
            f->list->setDragDropMode(QAbstractItemView::InternalMove);
            f->list->setDefaultDropAction(Qt::MoveAction);
            // The new order is read once the move is over.
            auto later = [this, raw] { QTimer::singleShot(0, this, [this, raw] { syncOrder(raw); }); };
            connect(f->list->model(), &QAbstractItemModel::rowsMoved, this, later);
            connect(f->list->model(), &QAbstractItemModel::rowsInserted, this, later);
        }
        connect(f->list, &QListWidget::itemSelectionChanged, this, [this] {
            if (!myRefreshing) emit inputsChanged();  // magenta highlight
        });
        f->list->installEventFilter(this);
        f->list->viewport()->installEventFilter(this);  // a click in it makes it active
        row->addWidget(f->list);
        row->addWidget(f->button, 0, Qt::AlignTop);
    }
    f->button->hide();  // a click in the field itself makes it active (the button only shows the state)
    if (spec.hidden) {  // (kept out of the form: never seen, never clicked)
        auto* holder = new QWidget(this);
        holder->setLayout(row);
        holder->hide();
        myFields.push_back(std::move(f));
        return;
    }
    if (spec.kind != FieldKind::Single && !spec.manual && channelIcons().size() >= 4) {
        // Under its name, the channel it shows: a click makes the field active and shows that channel.
        auto* label = new QWidget;
        auto* v = new QVBoxLayout(label);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(2);
        v->addWidget(new QLabel(spec.label));
        auto* grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(1);
        for (int c = 0; c < 4; ++c) {
            auto* b = new QToolButton;
            b->setIcon(channelIcons()[size_t(c)]);
            b->setIconSize(QSize(14, 14));
            b->setCheckable(true);
            b->setAutoRaise(true);
            b->setObjectName(QString("channel%1_%2").arg(c + 1).arg(spec.name));
            b->setToolTip(QString("Channel %1").arg(c + 1));
            connect(b, &QToolButton::clicked, this, [this, raw, c] {
                raw->channel = c;
                if (myActive != raw) activate(raw);
                refresh();
                emit channelChosen(c);
            });
            grid->addWidget(b, c, 0);  // one column: 1 to 4 downwards
            raw->channelButtons.push_back(b);
        }
        v->addLayout(grid);
        v->addStretch();
        fieldForm(tab, spec)->addRow(label, row);
    } else {
        fieldForm(tab, spec)->addRow(spec.label, row);
    }
    myFields.push_back(std::move(f));
}

/// A number: any text can be typed or pasted (no range, no precision limit);
/// read when needed, red if it is not a number. min, max and decimals are not
/// enforced (the operation says what is wrong); step: the mouse wheel.
void OpPanel::addNumber(int tab, const QString& name, const QString& label, double value,
                        double /*min*/, double /*max*/, int /*decimals*/, double step) {
    auto* edit = new NumberEdit(value);
    edit->setObjectName(name);
    edit->setStep(step);  // wheel: one step; Ctrl + wheel: ten steps
    connect(edit, &NumberEdit::edited, this, &OpPanel::changed);
    valueForm(tab, name)->addRow(label, edit);
    myValues.push_back({name, tab, edit, value, label});
}

void OpPanel::addInteger(int tab, const QString& name, const QString& label, int value) {
    addStepped(tab, name, label, value, 1);
}

void OpPanel::addStepped(int tab, const QString& name, const QString& label, double value, double step) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* edit = new NumberEdit(value);
    edit->setObjectName(name);
    edit->setIntegerOnly(step == std::round(step));
    edit->setStep(step);
    connect(edit, &NumberEdit::edited, this, &OpPanel::changed);
    h->addWidget(edit, 1);
    for (int delta : {-1, 1}) {
        auto* b = new QToolButton;
        b->setText(delta < 0 ? QString::fromUtf8("\u2212") : QString("+"));
        b->setAutoRepeat(true);
        connect(b, &QToolButton::clicked, edit, [edit, delta, step] {
            bool ok = false;
            const double v = edit->value(&ok);
            edit->setValue(ok ? std::round(v / step) * step + delta * step : 0);  // edited() follows
        });
        h->addWidget(b);
    }
    valueForm(tab, name)->addRow(label, row);
    myValues.push_back({name, tab, edit, value, label});
}

void OpPanel::addWidget(int tab, QWidget* widget) {
    valueForm(tab, widget->objectName())->addRow(widget);
}

void OpPanel::addNote(int tab, const QString& name) {
    auto* note = new QLabel;
    note->setObjectName(name);
    note->setTextInteractionFlags(Qt::TextSelectableByMouse);
    valueForm(tab, name)->addRow(note);
    myNotes[name] = note;
}

void OpPanel::setNote(const QString& name, const QString& text) {
    if (auto it = myNotes.find(name); it != myNotes.end()) it->second->setText(text);
}

/// The first visible number that is not one (its label in `which`); false if all are.
bool OpPanel::invalidNumber(QString* which) const {
    const int tab = currentTab();
    for (const Value& v : myValues) {
        if (v.tab >= 0 && v.tab != tab) continue;
        auto* edit = qobject_cast<NumberEdit*>(v.widget);
        if (!edit || edit->isValid()) continue;
        if (which) {
            *which = v.name;
            // The field is the edit itself, or its row (with +/- buttons).
            for (QWidget* field = edit; field && field->parentWidget(); field = field->parentWidget())
                if (auto* f = qobject_cast<QFormLayout*>(field->parentWidget()->layout()))
                    if (auto* label = qobject_cast<QLabel*>(f->labelForField(field))) {
                        *which = label->text();
                        break;
                    }
        }
        return true;
    }
    return false;
}

void OpPanel::addChoice(int tab, const QString& name, const QString& label,
                        const QStringList& items) {
    auto* combo = new QComboBox;
    combo->setObjectName(name);
    combo->addItems(items);
    connect(combo, &QComboBox::currentIndexChanged, this, &OpPanel::changed);
    valueForm(tab, name)->addRow(label, combo);
    myValues.push_back({name, tab, combo, 0, label});
}

void OpPanel::addText(int tab, const QString& name, const QString& label, const QString& value) {
    auto* line = new QLineEdit(value);
    line->setObjectName(name);
    line->setProperty("freeText", true);
    connect(line, &QLineEdit::textChanged, this, &OpPanel::changed);
    valueForm(tab, name)->addRow(label, line);
    myValues.push_back({name, tab, line, 0, label});
}

void OpPanel::setText(const QString& name, const QString& value) {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* line = qobject_cast<QLineEdit*>(v.widget)) {
                QSignalBlocker block(line);
                line->setText(value);
            }
}

void OpPanel::hideValue(const QString& name) {
    for (const Value& v : myValues)
        if (v.name == name && v.widget->parentWidget())
            if (auto* form = qobject_cast<QFormLayout*>(v.widget->parentWidget()->layout())) form->setRowVisible(v.widget, false);
}

bool OpPanel::hasText(const QString& name) const {
    for (const Value& v : myValues)
        if (v.name == name && qobject_cast<QLineEdit*>(v.widget)) return true;
    return false;
}

void OpPanel::setPlaceholder(const QString& name, const QString& text) {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* line = qobject_cast<QLineEdit*>(v.widget); line && line->placeholderText() != text) line->setPlaceholderText(text);
}

QString OpPanel::text(const QString& name) const {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* line = qobject_cast<QLineEdit*>(v.widget)) return line->text();
    return {};
}

void OpPanel::addOption(int tab, const QString& name, const QString& text, bool checked) {
    auto* box = new QCheckBox(text);
    box->setObjectName(name);
    box->setChecked(checked);
    // Touched by the user before the change is handled (setOption blocks the signals):
    // otherwise the update gives the box its default back and a second click is needed.
    connect(box, &QCheckBox::toggled, this, [this, box, name] {
        box->setProperty("touched", true);
        if (name == "onTop" || name == "showOriginal") emit lookChanged(name);  // display only (issue 134)
        else emit changed();
    });
    static const QStringList general{"showOriginal", "preview", "onTop", "copy", "deleteSources", "deleteTools", "hideTools", "hideSources", "hideParents", "deleteParents"};
    // onTop, hideParents, deleteParents: shown by commands of their own (Above all, under OK); copy, copyEdges: "Make a
    // copy" is gone (Duplicate first), kept unseen for the recipes that still have it.
    if (name == "onTop" || name == "hideParents" || name == "deleteParents" || name == "copy" || name == "copyEdges") {
        box->setParent(this);
        box->hide();
    } else if (tab < 0 && general.contains(name)) {  // the general options side by side, two per row
        if (!myGeneral) {
            auto* grid = new QWidget;
            myGeneral = new QGridLayout(grid);
            myGeneral->setContentsMargins(0, 0, 0, 0);
            myGeneral->setHorizontalSpacing(16);
            myGeneral->setColumnStretch(2, 1);  // the two columns side by side, the rest of the width after (issue 161)
            form(-1)->addRow(grid);
        }
        myGeneral->addWidget(box, myGeneralCount / 2, myGeneralCount % 2);
        ++myGeneralCount;
    } else {
        valueForm(tab, name)->addRow(box);
    }
    myValues.push_back({name, tab, box, checked ? 1.0 : 0.0, text});
}

void OpPanel::addNumberAndOption(int tab, const QString& name, const QString& label, double value, double step,
                                 const QString& option, const QString& text, bool checked) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* edit = new NumberEdit(value);
    edit->setObjectName(name);
    edit->setStep(step);
    connect(edit, &NumberEdit::edited, this, &OpPanel::changed);
    h->addWidget(edit, 1);
    auto* box = new QCheckBox(text);
    box->setObjectName(option);
    box->setChecked(checked);
    connect(box, &QCheckBox::toggled, this, [this, box] {
        box->setProperty("touched", true);
        emit changed();
    });
    h->addWidget(box);
    valueForm(tab, name)->addRow(label, row);
    myValues.push_back({name, tab, edit, value, label});
    myValues.push_back({option, tab, box, checked ? 1.0 : 0.0, text});
}

void OpPanel::addOptionAndNumber(int tab, const QString& option, const QString& text, bool checked, const QString& name,
                                 const QString& label, double value, double step) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* box = new QCheckBox(text);
    box->setObjectName(option);
    box->setChecked(checked);
    h->addWidget(box);
    auto* caption = new QLabel(label);
    h->addWidget(caption);
    auto* edit = new NumberEdit(value);
    edit->setObjectName(name);
    edit->setStep(step);
    h->addWidget(edit, 1);
    auto gray = [caption, edit](bool on) {
        caption->setEnabled(on);
        edit->setEnabled(on);
    };
    gray(checked);
    connect(box, &QCheckBox::toggled, this, [this, box, gray](bool on) {
        box->setProperty("touched", true);
        gray(on);
        emit changed();
    });
    connect(edit, &NumberEdit::edited, this, &OpPanel::changed);
    valueForm(tab, option)->addRow(row);
    myValues.push_back({option, tab, box, checked ? 1.0 : 0.0, text});
    myValues.push_back({name, tab, edit, value, label});
}

void OpPanel::addRow(int tab, const QString& label, QWidget* widget, const QString& name) {
    QFormLayout* form = valueForm(tab, name.isEmpty() ? label : name);
    if (label.isEmpty()) form->addRow(widget);
    else form->addRow(label, widget);
}

void OpPanel::setOption(const QString& name, bool checked, bool asTheUser) {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* c = qobject_cast<QCheckBox*>(v.widget)) {
                QSignalBlocker block(c);
                c->setChecked(checked);
                if (asTheUser) c->setProperty("touched", true);  // (kept: no automatic choice takes it back)
            }
}

void OpPanel::setOptionEnabled(const QString& name, bool enabled) {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* c = qobject_cast<QCheckBox*>(v.widget)) c->setEnabled(enabled);
}

void OpPanel::setHelp(const QString& name, const QString& text) {
    QWidget* target = nullptr;
    for (const auto& f : myFields)
        if (f->spec.name == name) target = f->line ? static_cast<QWidget*>(f->line) : static_cast<QWidget*>(f->list);
    for (const Value& v : myValues)
        if (v.name == name) target = v.widget;
    if (!target) return;
    const QString tip = "<p>" + text + "</p>";  // (rich text: wrapped)
    target->setToolTip(tip);
    // Its label: the form row holding it (directly or in the row's own layout).
    std::function<bool(QLayoutItem*)> holds = [&](QLayoutItem* item) {
        if (!item) return false;
        if (item->widget() == target) return true;
        if (QLayout* l = item->layout())
            for (int i = 0; i < l->count(); ++i)
                if (holds(l->itemAt(i))) return true;
        return false;
    };
    for (QFormLayout* form : findChildren<QFormLayout*>())
        for (int r = 0; r < form->rowCount(); ++r)
            if (holds(form->itemAt(r, QFormLayout::FieldRole)) || holds(form->itemAt(r, QFormLayout::SpanningRole)))
                if (QLayoutItem* label = form->itemAt(r, QFormLayout::LabelRole); label && label->widget())
                    label->widget()->setToolTip(tip);
}

void OpPanel::setValueEnabled(const QString& name, bool enabled) {
    for (const Value& v : myValues)
        if (v.name == name && v.widget) v.widget->setEnabled(enabled);
}

bool OpPanel::hasOption(const QString& name) const {
    for (const Value& v : myValues)
        if (v.name == name && qobject_cast<QCheckBox*>(v.widget)) return true;
    return false;
}

bool OpPanel::optionTouched(const QString& name) const {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* c = qobject_cast<QCheckBox*>(v.widget)) return c->property("touched").toBool();
    return false;
}

void OpPanel::addColor(int tab, const QString& name, const QString& label, const QColor& value) {
    auto* button = new QPushButton;
    button->setObjectName(name);
    button->setProperty("color", value);
    auto paint = [button] {
        const QColor c = button->property("color").value<QColor>();
        button->setText(c.name());
        button->setStyleSheet(QString("background-color: %1; color: %2")
                                  .arg(c.name(), c.lightness() > 128 ? "black" : "white"));
    };
    paint();
    connect(button, &QPushButton::clicked, this, [this, button, paint] {
        // Live: the result follows the color while it is being chosen.
        const QColor before = button->property("color").value<QColor>();
        QColorDialog dialog(before, this);
        connect(&dialog, &QColorDialog::currentColorChanged, this, [this, button, paint](const QColor& c) {
            button->setProperty("color", c);
            paint();
            emit changed();
        });
        if (dialog.exec() != QDialog::Accepted) button->setProperty("color", before);
        else button->setProperty("color", dialog.selectedColor());
        paint();
        emit changed();
    });
    valueForm(tab, name)->addRow(label, button);
    myValues.push_back({name, tab, button, 0, label});
}

QColor OpPanel::color(const QString& name) const {
    for (const Value& v : myValues)
        if (v.name == name) return v.widget->property("color").value<QColor>();
    return QColor();
}

void OpPanel::setColor(const QString& name, const QColor& value) {
    for (const Value& v : myValues)
        if (v.name == name) {
            v.widget->setProperty("color", value);
            v.widget->setStyleSheet(QString("background-color: %1; color: %2")
                                        .arg(value.name(), value.lightness() > 128 ? "black" : "white"));
            static_cast<QPushButton*>(v.widget)->setText(value.name());
        }
}

void OpPanel::addButton(int tab, const QString& name, const QString& text,
                        std::function<void()> onClick) {
    auto* button = new QPushButton(text);
    button->setObjectName(name);
    connect(button, &QPushButton::clicked, this, std::move(onClick));
    valueForm(tab, name)->addRow(button);
}

void OpPanel::addToField(const QString& name,
                         const std::vector<std::pair<TopoDS_Shape, QString>>& shapes) {
    Field* f = field(name);
    if (!f) return;
    for (const auto& [shape, label] : shapes) {
        if (std::any_of(f->shapes.begin(), f->shapes.end(), [&](const TopoDS_Shape& s) { return s.IsSame(shape); }))
            continue;
        f->shapes.push_back(shape);
        f->names << label;
        f->ids.push_back(myNextId++);
    }
    refresh();
    emitAllChanged();
}

QString OpPanel::activeField() const {
    return myActive ? myActive->spec.name : QString();
}

void OpPanel::finish() {
    for (const Value& v : myValues)
        if (v.widget) v.widget->installEventFilter(this);  // clicked or focused: no field active
    // Another tab: its fields start empty (the common ones are kept, and the secondary ones: their defaults).
    connect(myTabs, &QTabWidget::currentChanged, this, [this] {
        // A carried field's content (the first one holding something) goes to the new tab's field.
        Field* carriedFrom = nullptr;
        for (auto& f : myFields)
            if (myTabCarry.contains(f->spec.name) && !f->shapes.empty() && f->tab != currentTab()) carriedFrom = f.get();
        std::vector<TopoDS_Shape> carriedShapes;
        QStringList carriedNames;
        auto carriedIds = carriedFrom ? carriedFrom->ids : decltype(carriedFrom->ids)();
        if (carriedFrom) carriedShapes = carriedFrom->shapes, carriedNames = carriedFrom->names;
        for (auto& f : myFields)
            if (carriedFrom && myTabCarry.contains(f->spec.name) && f->tab == currentTab() && f.get() != carriedFrom) {
                f->shapes = carriedShapes;
                f->names = carriedNames;
                f->ids = carriedIds;
                carriedFrom = nullptr;
                break;
            }
        for (auto& f : myFields)
            if (f->tab >= 0 && !f->spec.secondary && !(myTabCarry.contains(f->spec.name) && f->tab == currentTab())) {
                f->shapes.clear();
                f->names.clear();
                f->ids.clear();
            }
        myActive = nullptr;
        activateFirstEmpty();
        refresh();
        emit expectedInputChanged();
        emitAllChanged();
    });
    activateFirstEmpty();
    refresh();
}

// ---------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------

int OpPanel::currentTab() const {
    return myTabs->count() > 0 ? myTabs->currentIndex() : -1;
}

void OpPanel::setCurrentTab(int tab) {
    if (tab != currentTab()) myTabs->setCurrentIndex(tab);
}

int OpPanel::tabIndexOf(const QString& label) const {
    for (int i = 0; i < myTabs->count(); ++i)
        if (myTabs->tabText(i).remove('&') == label) return i;
    return -1;
}

QString OpPanel::currentTabLabel() const {
    const int tab = currentTab();
    return tab >= 0 ? myTabs->tabText(tab).remove('&') : QString();
}

std::vector<OpPanel::FieldInputs> OpPanel::visibleInputs() const {
    std::vector<FieldInputs> inputs;
    for (const Field* f : visibleFields())
        inputs.push_back({f->spec.name, f->spec.label, f->shapes, f->names});
    return inputs;
}

/// The placeholders of optional fields (they have a default): those, or any starting with "optional" ("optional: the
/// face's center").
struct OptionalPlaceholders {
    bool contains(const QString& p) const {
        static const QStringList list = {"optional", "geometric center", "origin", "Z", "X"};
        return list.contains(p) || p.startsWith("optional");
    }
};

QJsonArray OpPanel::values() const {
    // How the preview is shown is not part of the operation.
    static const QStringList ignored = {"preview", "onTop", "showOriginal", "hideParents", "deleteParents"};
    const int tab = currentTab();
    QJsonArray values;
    for (const Value& v : myValues) {
        if ((v.tab >= 0 && v.tab != tab) || ignored.contains(v.name)) continue;
        QJsonObject o{{"name", v.name}, {"label", QString(v.label).remove('&')}};
        bool isDefault = false;  // left as the panel started: not shown in the journal
        if (auto* edit = qobject_cast<NumberEdit*>(v.widget)) {
            // "h = 10" was set in the parameters: the value is the reference h (made again with h's value).
            const QString reference = NumberEdit::referenceIn(edit->text());
            o["value"] = reference.isEmpty() ? edit->text().trimmed() : reference;
            bool ok = false;
            const double value = edit->value(&ok);
            double plain = 0;  // (an expression is never the default: it is shown, it follows its parameters)
            isDefault = ok && value == v.defaultValue && NumberEdit::parse(edit->text(), plain);
        } else if (auto* combo = qobject_cast<QComboBox*>(v.widget)) {
            o["value"] = combo->currentText();
            o["index"] = combo->currentIndex();
            isDefault = combo->currentIndex() == 0;
        } else if (auto* box = qobject_cast<QCheckBox*>(v.widget)) {
            o["value"] = box->isChecked();
            isDefault = box->isChecked() == (v.defaultValue != 0);
        } else if (v.widget->property("color").isValid()) {
            o["value"] = v.widget->property("color").value<QColor>().name();
        } else if (v.widget->property("freeText").toBool()) {
            o["value"] = qobject_cast<QLineEdit*>(v.widget)->text();
        } else {
            continue;
        }
        if (isDefault) o["default"] = true;
        values.append(o);
    }
    return values;
}

QJsonObject OpPanel::describe() const {
    static const std::map<TopAbs_ShapeEnum, const char*> typeNames = {
        {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"},   {TopAbs_WIRE, "wire"},     {TopAbs_FACE, "face"},
        {TopAbs_SHELL, "shell"},   {TopAbs_SOLID, "solid"}, {TopAbs_COMPSOLID, "compsolid"},
        {TopAbs_COMPOUND, "compound"}, {TopAbs_SHAPE, "shape"}};
    static const OptionalPlaceholders optional;
    static const QStringList ignored = {"preview", "onTop", "showOriginal"};
    QJsonArray tabs;
    for (int i = 0; i < myTabs->count(); ++i) tabs.append(myTabs->tabText(i).remove('&'));
    QJsonArray fields;
    for (const auto& f : myFields) {
        QJsonArray accepts;
        for (TopAbs_ShapeEnum t : f->spec.accepted) accepts.append(typeNames.count(t) ? typeNames.at(t) : "shape");
        QJsonObject o{{"name", f->spec.name},
                      {"label", f->spec.label},
                      {"kind", f->spec.kind == FieldKind::Single ? "single" : f->spec.kind == FieldKind::Set ? "set" : "list"},
                      {"accepts", accepts.isEmpty() ? QJsonArray{"any"} : accepts},
                      {"tab", f->tab},
                      {"hint", f->spec.placeholder}};
        if (optional.contains(f->spec.placeholder)) o["optional"] = true;
        fields.append(o);
    }
    QJsonArray values;
    for (const Value& v : myValues) {
        if (ignored.contains(v.name)) continue;
        QJsonObject o{{"name", v.name}, {"label", QString(v.label).remove('&')}, {"tab", v.tab}};
        if (auto* edit = qobject_cast<NumberEdit*>(v.widget)) {
            o["type"] = edit->integerOnly() ? "integer" : "number";
            o["default"] = v.defaultValue;
        } else if (auto* combo = qobject_cast<QComboBox*>(v.widget)) {
            o["type"] = "choice";
            QJsonArray items;
            for (int i = 0; i < combo->count(); ++i) items.append(combo->itemText(i));
            o["choices"] = items;
        } else if (qobject_cast<QCheckBox*>(v.widget)) {
            o["type"] = "option";
            o["default"] = v.defaultValue != 0;
        } else if (v.widget->property("color").isValid()) {
            o["type"] = "color";
        } else if (v.widget->property("freeText").toBool()) {
            o["type"] = "text";
        } else {
            continue;
        }
        values.append(o);
    }
    QJsonObject d{{"fields", fields}, {"values", values}};
    if (!tabs.isEmpty()) d["tabs"] = tabs;
    return d;
}

void OpPanel::applyValues(const QJsonArray& values) {
    for (const QJsonValue& item : values) {
        const QJsonObject o = item.toObject();
        for (const Value& v : myValues) {
            if (v.name != o["name"].toString()) continue;
            if (auto* edit = qobject_cast<NumberEdit*>(v.widget)) {
                QSignalBlocker block(edit);
                edit->setText(o["value"].toString());
                edit->showValidity();
            } else if (auto* combo = qobject_cast<QComboBox*>(v.widget)) {
                QSignalBlocker block(combo);
                const int index = o["index"].toInt(-1);
                if (index >= 0 && index < combo->count()) combo->setCurrentIndex(index);
            } else if (auto* box = qobject_cast<QCheckBox*>(v.widget)) {
                QSignalBlocker block(box);
                box->setChecked(o["value"].toBool());
                box->setProperty("touched", true);
            } else if (v.widget->property("color").isValid()) {
                setColor(v.name, QColor(o["value"].toString()));
            } else if (v.widget->property("freeText").toBool()) {
                QSignalBlocker block(v.widget);
                qobject_cast<QLineEdit*>(v.widget)->setText(o["value"].toString());
            }
        }
    }
}

void OpPanel::activateField(const QString& name) {
    if (Field* f = field(name)) activate(f);
}

OpPanel::Field* OpPanel::mainField() const {
    for (Field* f : visibleFields())
        if (!f->spec.secondary) return f;
    return nullptr;
}

QString OpPanel::mainFieldName() const {
    const Field* f = mainField();
    return f ? f->spec.name : QString();
}

OpPanel::Field* OpPanel::field(const QString& name) const {
    for (const auto& f : myFields)
        if (f->spec.name == name) return f.get();
    return nullptr;
}

std::vector<TopoDS_Shape> OpPanel::shapes(const QString& name) const {
    const Field* f = field(name);
    if (!f) return {};
    if (!myShapeFilter || f == mainField()) return f->shapes;
    std::vector<TopoDS_Shape> seen;
    for (const TopoDS_Shape& s : f->shapes) seen.push_back(myShapeFilter(s));
    return seen;
}

TopoDS_Shape OpPanel::shape(const QString& name) const {
    const std::vector<TopoDS_Shape> all = shapes(name);
    return all.empty() ? TopoDS_Shape() : all.front();
}

QStringList OpPanel::names(const QString& name) const {
    const Field* f = field(name);
    return f ? f->names : QStringList();
}

/// A value by name: the current tab's (a name may be in several tabs), else the common one, else any.
const OpPanel::Value* OpPanel::valueNamed(const QString& name) const {
    const Value* common = nullptr;
    const Value* any = nullptr;
    for (const Value& v : myValues) {
        if (v.name != name) continue;
        if (v.tab >= 0 && v.tab == currentTab()) return &v;
        if (v.tab < 0 && !common) common = &v;
        if (!any) any = &v;
    }
    return common ? common : any;
}

double OpPanel::number(const QString& name) const {
    if (const Value* v = valueNamed(name))
        if (auto* e = qobject_cast<NumberEdit*>(v->widget)) return e->value();
    return 0;
}

void OpPanel::setPrimary(const QStringList& names) {
    for (const Value& v : myValues)
        if (names.contains(v.name)) {
            auto* e = qobject_cast<NumberEdit*>(v.widget);
            if (!e && v.widget) e = v.widget->findChild<NumberEdit*>();
            if (e) e->setPrimary(true);
        }
}

void OpPanel::setNumber(const QString& name, double value) {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* e = qobject_cast<NumberEdit*>(v.widget)) {
                QSignalBlocker block(e);
                e->setValue(value);
                e->showValidity();  // a valid number now
            }
}

int OpPanel::choice(const QString& name) const {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* c = qobject_cast<QComboBox*>(v.widget)) return c->currentIndex();
    return 0;
}

bool OpPanel::option(const QString& name) const {
    for (const Value& v : myValues)
        if (v.name == name)
            if (auto* c = qobject_cast<QCheckBox*>(v.widget)) return c->isChecked();
    return false;
}

void OpPanel::setFieldShape(const QString& name, const TopoDS_Shape& shape, const QString& label) {
    Field* f = field(name);
    if (!f) return;
    f->shapes = {shape};
    f->names = QStringList{label};
    f->ids = {myNextId++};
    if (myActive == f) {
        activateFirstEmpty();
        emit expectedInputChanged();  // the selection mode of the field now active
    }
    refresh();
    emit inputsChanged();
}

QStringList OpPanel::inputNames() const {
    QStringList names;
    for (const Field* f : visibleFields()) names << f->names;
    return names;
}

QString OpPanel::statusText() const {
    return myStatus->property("plain").isValid() ? myStatus->property("plain").toString() : myStatus->text();  // (not its HTML)
}

int OpPanel::fieldTab(const QString& name) const {
    const Field* f = field(name);
    return f ? f->tab : -2;
}

bool OpPanel::setFieldShapes(const QString& name, const std::vector<std::pair<TopoDS_Shape, QString>>& shapes,
                             QString* error) {
    Field* f = field(name);
    if (!f) {
        if (error) *error = "No field " + name + ".";
        return false;
    }
    for (const auto& [shape, label] : shapes) {
        if (shape.IsNull()) {  // (nothing to show or make from)
            if (error) *error = QString("%1: %2 has no shape.").arg(f->spec.label, label);
            return false;
        }
    }
    for (const auto& [shape, label] : shapes)
        if (!accepts(f, shape.ShapeType()) && !(f->spec.explode && f->spec.kind != FieldKind::Single)) {
            if (error) *error = QString("%1 does not take %2.").arg(f->spec.label, label);
            return false;
        }
    if (f->spec.kind == FieldKind::Single) {
        if (shapes.size() > 1) {
            if (error) *error = f->spec.label + " takes one shape.";
            return false;
        }
        if (shapes.empty()) {
            f->shapes.clear();
            f->names.clear();
            f->ids.clear();
            refresh();
            emitAllChanged();
        } else {
            setFieldShape(name, shapes.front().first, shapes.front().second);
            emitAllChanged();
        }
        return true;
    }
    // Like a click: a bigger shape (a compound, a sketch...) gives its sub-shapes of the
    // field's first accepted type.
    std::vector<std::pair<TopoDS_Shape, QString>> given;
    static const std::map<TopAbs_ShapeEnum, const char*> typeNames = {
        {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"}, {TopAbs_WIRE, "wire"}, {TopAbs_FACE, "face"},
        {TopAbs_SHELL, "shell"}, {TopAbs_SOLID, "solid"}};
    for (const auto& [shape, label] : shapes) {
        if (shape.IsNull() || accepts(f, shape.ShapeType()) || !f->spec.explode || f->spec.accepted.empty()) {
            given.emplace_back(shape, label);
            continue;
        }
        for (const auto& [sub, subName] : explodeOf(f, shape, label)) given.emplace_back(sub, subName);
    }
    f->shapes.clear();
    f->names.clear();
    f->ids.clear();
    addToField(name, given);
    return true;
}

bool OpPanel::setValues(const QJsonObject& values, QString* error) {
    for (auto it = values.begin(); it != values.end(); ++it) {
        // By name, else by the label shown (in the current tab or common to all).
        const Value* found = valueNamed(it.key());
        for (const Value& v : myValues)
            if (!found && (v.tab < 0 || v.tab == currentTab()) &&
                QString(v.label).remove('&').compare(it.key(), Qt::CaseInsensitive) == 0)
                found = &v;
        if (!found) {
            QStringList names;
            static const QStringList ignored = {"preview", "onTop", "showOriginal"};
            for (const Value& v : myValues)
                if ((v.tab < 0 || v.tab == currentTab()) && !ignored.contains(v.name))
                    names << v.name + " (" + QString(v.label).remove('&') + ")";
            if (error) *error = "No value " + it.key() + " here; values: " + names.join(", ") + ".";
            return false;
        }
        const QJsonValue value = it.value();
        if (auto* edit = qobject_cast<NumberEdit*>(found->widget)) {
            QSignalBlocker block(edit);
            if (value.isDouble()) edit->setValue(value.toDouble());
            else edit->setText(value.toString());
            edit->showValidity();
            if (!edit->isValid()) {
                if (error) *error = it.key() + ": not a number.";
                return false;
            }
        } else if (auto* combo = qobject_cast<QComboBox*>(found->widget)) {
            int index = value.isDouble() ? value.toInt() : combo->findText(value.toString(), Qt::MatchFixedString);
            if (index < 0 || index >= combo->count()) {
                QStringList items;
                for (int i = 0; i < combo->count(); ++i) items << combo->itemText(i);
                if (error) *error = it.key() + ": one of " + items.join(", ") + ".";
                return false;
            }
            QSignalBlocker block(combo);
            combo->setCurrentIndex(index);
        } else if (auto* box = qobject_cast<QCheckBox*>(found->widget)) {
            QSignalBlocker block(box);
            box->setChecked(value.isBool() ? value.toBool() : value.toVariant().toBool());
            box->setProperty("touched", true);
        } else if (found->widget->property("color").isValid()) {
            const QColor c(value.toString());
            if (!c.isValid()) {
                if (error) *error = it.key() + ": a color like #3080c0.";
                return false;
            }
            setColor(found->name, c);
        } else if (found->widget->property("freeText").toBool()) {
            QSignalBlocker block(found->widget);
            qobject_cast<QLineEdit*>(found->widget)->setText(value.toString());
        }
    }
    return true;
}

void OpPanel::setStatus(const QString& text, bool error) {
    if (error && !text.isEmpty() && text != myLastError) emit errorShown(text);  // (once per error: a popup)
    myLastError = error ? text : QString();
    myStatusError = error;
    myStatusResult = false;
    myStatus->setProperty("plain", QVariant());
    myStatus->setTextFormat(Qt::PlainText);
    myStatus->setStyleSheet(error ? "color: #a03000" : "color: palette(mid)");
    myStatus->setText(text);
}

/// A measured value (Closest points' distance, measures): in the text color, bold, selectable (issue 188).
/// `copy`: the value its copy button (before the value, as in Info) puts in the clipboard.
void OpPanel::setResult(const QString& text, const QString& copy) {
    // A value (copy given, "name: value"): one line as in Info; a sentence: as it is.
    const int colon = text.indexOf(": ");
    if (copy.isEmpty() || colon < 0) {
        setResultLines({{QString(), text}});
        return;
    }
    setResultLines({{text.left(colon), text.mid(colon + 2)}}, {copy});
}

/// The results as in Info: each value on a row, its name (blue, bold), then the copy button and the value; a line
/// without name (a sentence) spans the row, uncut. `copies`: what each copy button gives (empty: the value shown).
void OpPanel::setResultLines(const QList<QPair<QString, QString>>& lines, const QStringList& copies) {
    myStatusError = false;
    myStatusResult = true;
    QStringList plain;
    QString html = "<style>td.k{color:#2f5f9e; font-weight:bold; padding-right:10px; vertical-align:top}</style>"
                   "<table cellspacing=0 cellpadding=1>";
    for (int i = 0; i < lines.size(); ++i) {
        const auto& [label, value] = lines[i];
        if (label.isEmpty()) {  // a sentence
            plain << value;
            html += QString("<tr><td colspan=2>%1</td></tr>").arg(value.toHtmlEscaped());
            continue;
        }
        const bool shape = value.startsWith('@');  // a shape's name: a link selecting it
        const QString shown = shape ? value.mid(1) : value;
        const QString copy = i < copies.size() && !copies[i].isEmpty() ? copies[i] : shown;
        plain << label + ": " + shown;
        const QString text = shape ? QString("<a href='select:%1'>%1</a>").arg(shown.toHtmlEscaped()) : shown.toHtmlEscaped();
        html += QString("<tr><td class='k'>%1</td><td><a href='copy:%2'>%3</a> %4</td></tr>")
                    .arg(label.toHtmlEscaped(), copy.toHtmlEscaped(), icons::copyImageHtml(), text);
    }
    html += "</table>";
    myStatus->setProperty("plain", plain.join("\n"));
    myStatus->setStyleSheet("color: palette(text)");
    myStatus->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    myStatus->setTextFormat(Qt::RichText);
    myStatus->setText(html);
}

QString OpPanel::number4(double value) {
    if (std::abs(value) < 1e-12) return "0";  // (a numerical zero)
    if (value != 0 && (std::abs(value) >= 1e9 || std::abs(value) < 1e-4)) return QString::number(value, 'g', 4);
    QString s = QString::number(value, 'f', 4);
    if (s.contains('.')) {
        while (s.endsWith('0')) s.chop(1);
        if (s.endsWith('.')) s.chop(1);
    }
    return s == "-0" ? "0" : s;
}

void OpPanel::setInProgress(const QString& text) {
    myStatusError = false;
    myStatusResult = false;
    myStatus->setProperty("plain", QVariant());
    myStatus->setTextFormat(Qt::PlainText);
    myStatus->setStyleSheet("color: #1f5fd6; font-weight: bold");
    myStatus->setText(text);
}

void OpPanel::setWarning(const QString& text) {
    myStatusError = false;
    myStatusResult = false;
    myStatus->setProperty("plain", QVariant());
    myStatus->setTextFormat(Qt::PlainText);
    myStatus->setStyleSheet("color: #d00000; font-weight: bold");
    myStatus->setText(text);
}

// ---------------------------------------------------------------------------
// Fields
// ---------------------------------------------------------------------------

bool OpPanel::fillActive(const std::vector<std::pair<TopoDS_Shape, QString>>& shapes) {
    if (!myActive || myActive->spec.manual || shapes.empty()) return false;
    myPicksOverride = shapes;
    const Pick pick = takeSelection();
    myPicksOverride.reset();
    return pick != Pick::None;
}

std::vector<OpPanel::Field*> OpPanel::visibleFields() const {
    std::vector<Field*> fields;
    const int tab = currentTab();
    for (const auto& f : myFields)
        if (f->tab < 0) fields.push_back(f.get());
    for (const auto& f : myFields)
        if (f->tab >= 0 && f->tab == tab) fields.push_back(f.get());
    return fields;
}

bool OpPanel::accepts(const Field* f, TopAbs_ShapeEnum type) const {
    const auto& acc = f->spec.accepted;
    return acc.empty() || std::find(acc.begin(), acc.end(), type) != acc.end();
}

std::vector<QIcon>& OpPanel::channelIcons() {
    static std::vector<QIcon> icons;
    return icons;
}

void OpPanel::setChannelIcons(const std::vector<QIcon>& icons) {
    channelIcons() = icons;
}

void OpPanel::setChannels(int channel) {
    for (const auto& f : myFields) f->channel = channel;
    refresh();
}

bool OpPanel::activeMirrors() const {
    return !myFolderActive && myActive && myActive->spec.kind != FieldKind::Single && !myActive->spec.manual;
}

int OpPanel::activeChannel() const {
    return activeMirrors() ? myActive->channel : -1;
}

bool OpPanel::activeIsSingle() const {
    return !myFolderActive && myActive && myActive->spec.kind == FieldKind::Single;
}

void OpPanel::deactivate() {
    if (!myActive && !myFolderActive) return;
    myActive = nullptr;
    myFolderActive = false;
    refresh();
    emit expectedInputChanged();
}

void OpPanel::mousePressEvent(QMouseEvent* event) {
    deactivate();
    OperationPanel::mousePressEvent(event);
}

QString OpPanel::activeFieldKey() const {
    if (myFolderActive) return "folder";
    if (!myActive) return {};
    return QString("%1:%2").arg(myActive->spec.name).arg(myActive->tab);
}

std::vector<std::pair<TopoDS_Shape, QString>> OpPanel::activeContent() const {
    std::vector<std::pair<TopoDS_Shape, QString>> content;
    if (!myActive) return content;
    for (size_t i = 0; i < myActive->shapes.size(); ++i) content.emplace_back(myActive->shapes[i], myActive->names.value(int(i)));
    return content;
}

bool OpPanel::mirrorActive(const std::vector<std::pair<TopoDS_Shape, QString>>& picks) {
    if (!activeMirrors()) return false;
    Field* f = myActive;
    const std::vector<TopoDS_Shape> before = f->shapes;
    f->shapes.clear();
    f->names.clear();
    f->ids.clear();
    if (!picks.empty()) {  // taken like clicks into the emptied field (types, sub-shapes of bigger shapes)
        myPicksOverride = picks;
        takeSelection();
        myPicksOverride.reset();
    }
    const bool same = before.size() == f->shapes.size() &&
                      std::equal(before.begin(), before.end(), f->shapes.begin(),
                                 [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return a.IsSame(b); });
    if (same) return false;
    refresh();
    emit expectedInputChanged();
    emitAllChanged();
    return true;
}

TopoDS_Shape OpPanel::markedShape(bool main, bool withActive) const {
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    bool any = false;
    const auto fields = visibleFields();
    const Field* mainOne = mainField();
    for (size_t i = 0; i < fields.size(); ++i) {
        if ((fields[i] == mainOne) != main) continue;
        if (fields[i] == myActive && !myFolderActive && !withActive) continue;
        for (const TopoDS_Shape& s : fields[i]->shapes) {
            builder.Add(compound, s);
            any = true;
        }
    }
    return any ? TopoDS_Shape(compound) : TopoDS_Shape();
}

void OpPanel::updateTabOrder() {
    static const OptionalPlaceholders optional;
    static const QStringList general = {"showOriginal", "preview", "onTop", "copy", "deleteSources", "deleteTools",
                                        "hideTools", "hideSources", "hideParents", "deleteParents"};
    std::vector<QWidget*> primary, common, secondary;
    for (const auto& f : myFields) {
        QWidget* w = f->line ? static_cast<QWidget*>(f->line) : static_cast<QWidget*>(f->list);
        if (!w) continue;
        if (f->list) f->list->installEventFilter(this);  // (focus by Tab: the field active)
        const bool required = !f->spec.secondary && !optional.contains(f->spec.placeholder);
        (required ? primary : secondary).push_back(w);
    }
    if (myName) common.push_back(myName);
    if (myFolder) common.push_back(myFolder);
    for (const Value& v : myValues) {
        if (!v.widget) continue;
        auto* number = qobject_cast<NumberEdit*>(v.widget);
        if (!number) number = v.widget->findChild<NumberEdit*>();
        if (general.contains(v.name)) common.push_back(v.widget);
        else if (number && number->isPrimary()) primary.push_back(v.widget);
        else secondary.push_back(v.widget);
    }
    std::vector<QWidget*> chain = primary;
    chain.insert(chain.end(), common.begin(), common.end());
    chain.insert(chain.end(), secondary.begin(), secondary.end());
    for (size_t i = 1; i < chain.size(); ++i) QWidget::setTabOrder(chain[i - 1], chain[i]);
}

void OpPanel::activate(Field* f) {
    if (myFieldsFrozen && f) return;  // (frozen: no field takes clicks)
    myFolderActive = false;
    myActive = f;
    refresh();
    emit expectedInputChanged();
}

/// The first empty field; if none, the active one stays (or the first one).
void OpPanel::activateFirstEmpty() {
    if (myFieldsFrozen) {
        myActive = nullptr;
        return;
    }
    const auto fields = visibleFields();
    for (Field* f : fields)
        if (f->shapes.empty() && !f->spec.secondary) {
            myActive = f;
            return;
        }
    if (std::find(fields.begin(), fields.end(), myActive) != fields.end() && !(myActive && myActive->spec.secondary)) return;
    myActive = mainField();  // (only secondary fields: none active; a click on one activates it)
}

/// A required field (not "optional", no default) on the blue of the main values; the
/// active one outlined.
QString OpPanel::fieldStyle(const Field* f, bool active) const {
    static const OptionalPlaceholders optional;
    QStringList parts;
    if (f->spec.primary || !optional.contains(f->spec.placeholder)) parts << "background-color: #cfe0ff; color: black";
    if (active) parts << kOutline;
    return parts.join("; ");
}

void OpPanel::refresh() {
    myRefreshing = true;
    for (const auto& f : myFields)
        for (size_t c = 0; c < f->channelButtons.size(); ++c) f->channelButtons[c]->setChecked(int(c) == f->channel);
    if (myFolder) myFolder->setStyleSheet(myFolderActive ? kOutline : "");
    for (const auto& f : myFields) {
        const bool active = !myFolderActive && f.get() == myActive;
        f->button->setChecked(active);
        if (f->line) {
            f->line->setText(f->names.join(", "));
            f->line->setStyleSheet(fieldStyle(f.get(), active));
        } else {
            f->list->clear();
            for (int i = 0; i < f->names.size(); ++i) {
                auto* item = new QListWidgetItem(f->names[i]);
                item->setData(Qt::UserRole, f->ids[size_t(i)]);
                item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled |
                               (f->spec.kind == FieldKind::List ? Qt::ItemIsDragEnabled
                                                                : Qt::NoItemFlags));
                f->list->addItem(item);
            }
            if (f->names.isEmpty()) {  // placeholder
                auto* item = new QListWidgetItem(f->spec.placeholder);
                item->setFlags(Qt::NoItemFlags);
                item->setForeground(f->list->palette().color(QPalette::PlaceholderText));
                f->list->addItem(item);
                if (f->spec.selectionMode == TopAbs_VERTEX && !f->spec.manual) {  // points: G makes them (and how to)
                    auto* gap = new QListWidgetItem;
                    gap->setFlags(Qt::NoItemFlags);
                    f->list->addItem(gap);
                    auto* g = new QListWidgetItem("[G] to create on-the-fly");
                    g->setFlags(Qt::NoItemFlags);
                    g->setForeground(item->foreground());
                    QFont bold = f->list->font();
                    bold.setBold(true);
                    g->setFont(bold);
                    f->list->addItem(g);
                }
            }
            const QString style = fieldStyle(f.get(), active);
            f->list->setStyleSheet(style.isEmpty() ? QString() : QString("QListWidget { %1 }").arg(style));
        }
    }
    myRefreshing = false;
}

bool OpPanel::replaceShape(const TopoDS_Shape& from, const TopoDS_Shape& to) {
    bool any = false;
    for (const auto& f : myFields)
        for (TopoDS_Shape& s : f->shapes)
            if (s.IsSame(from)) s = to, any = true;
    if (any) {
        refresh();
        emitAllChanged();
    }
    return any;
}

void OpPanel::removeSelectedItems(Field* f) {
    std::vector<int> ids;
    for (QListWidgetItem* item : f->list->selectedItems())
        if (item->data(Qt::UserRole).isValid()) ids.push_back(item->data(Qt::UserRole).toInt());
    if (ids.empty()) return;
    for (int id : ids) {
        auto it = std::find(f->ids.begin(), f->ids.end(), id);
        if (it == f->ids.end()) continue;
        const auto i = it - f->ids.begin();
        f->ids.erase(it);
        f->shapes.erase(f->shapes.begin() + i);
        f->names.removeAt(int(i));
    }
    refresh();
    emitAllChanged();
}

bool OpPanel::clearActiveSingle() {
    if (!myActive || myActive->spec.kind != FieldKind::Single || myActive->shapes.empty()) return false;
    QString ignored;
    return setFieldShapes(myActive->spec.name, {}, &ignored);
}

bool OpPanel::removeHighlighted() {
    bool any = false;
    for (Field* f : visibleFields())
        if (f->list && !f->list->selectedItems().isEmpty()) {
            removeSelectedItems(f);
            any = true;
        }
    return any;
}

void OpPanel::syncOrder(Field* f) {
    if (myRefreshing || !f->list) return;
    std::vector<int> order;
    for (int row = 0; row < f->list->count(); ++row) {
        const QVariant id = f->list->item(row)->data(Qt::UserRole);
        if (id.isValid()) order.push_back(id.toInt());
    }
    if (order == f->ids || order.size() != f->ids.size()) return;
    std::vector<TopoDS_Shape> shapes;
    QStringList names;
    for (int id : order) {
        const auto i = std::find(f->ids.begin(), f->ids.end(), id) - f->ids.begin();
        shapes.push_back(f->shapes[size_t(i)]);
        names << f->names[int(i)];
    }
    f->shapes = shapes;
    f->names = names;
    f->ids = order;
    emitAllChanged();
}

void OpPanel::emitAllChanged() {
    emit inputsChanged();
    emit changed();
}

bool OpPanel::eventFilter(QObject* watched, QEvent* event) {
    // The wheel on the tab names: they scroll (by the bar's own arrow buttons), the tab stays.
    if (watched == myTabs->tabBar() && event->type() == QEvent::Wheel) {
        const auto* wheel = static_cast<QWheelEvent*>(event);
        const QPoint d = wheel->angleDelta();
        const int delta = std::abs(d.x()) > std::abs(d.y()) ? d.x() : d.y();
        myTabWheel += delta;
        QList<QToolButton*> arrows = myTabs->tabBar()->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly);
        for (; std::abs(myTabWheel) >= 120; myTabWheel -= myTabWheel > 0 ? 120 : -120)
            for (QToolButton* b : arrows)  // wheel up / left: towards the first tab
                if (b->isVisible() && b->isEnabled() && b->arrowType() == (myTabWheel > 0 ? Qt::LeftArrow : Qt::RightArrow))
                    b->click();
        return true;
    }
    // A value (number, choice, option...) clicked or focused: no field active.
    if (!myValuesKeepField && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::FocusIn) &&
        std::any_of(myValues.begin(), myValues.end(), [&](const Value& v) { return v.widget == watched; }))
        deactivate();
    if (myFolder && watched == myFolder) {
        if (event->type() == QEvent::MouseButtonPress && !myFolderActive) {  // the next tree click: the folder
            myFolderActive = true;
            refresh();
            emit expectedInputChanged();
        } else if (event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if ((key == Qt::Key_Delete || key == Qt::Key_Backspace) && !myFolder->text().isEmpty()) {
                myFolder->clear();
                return true;
            }
        }
    }
    if (event->type() == QEvent::MouseButtonPress)
        for (const auto& f : myFields)
            if (watched == f->line || (f->list && watched == f->list->viewport())) {
                if (f.get() != myActive) activate(f.get());
                break;
            }
    // Reached by Tab: the field becomes the active one (as a click).
    if (event->type() == QEvent::FocusIn) {
        const auto reason = static_cast<QFocusEvent*>(event)->reason();
        if (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason)
            for (const auto& f : myFields)
                if ((watched == f->line || watched == f->list) && f.get() != myActive) {
                    activate(f.get());
                    break;
                }
    }
    if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Delete || key == Qt::Key_Backspace)
            for (const auto& f : myFields)
                if (f->list == watched) {
                    removeSelectedItems(f.get());
                    return true;
                }
    }
    return OperationPanel::eventFilter(watched, event);
}

// ---------------------------------------------------------------------------
// OperationPanel
// ---------------------------------------------------------------------------

void OpPanel::initialSelectionTaken() {
    // The selection went into the main field: the next input to give becomes active, the first empty
    // required field after it (tools, axis...), never an optional one; none: the main field stays active. (Never a primitive's placing field, never one filled by buttons.)
    Field* f = mainField();
    if (!f) {
        if (myActive && myActive->spec.secondary) activate(nullptr);
        return;
    }
    if (!f->shapes.empty()) {
        static const OptionalPlaceholders optional;
        const std::vector<Field*> fields = visibleFields();
        auto after = std::find(fields.begin(), fields.end(), f);
        for (auto it = after == fields.end() ? fields.end() : after + 1; it != fields.end(); ++it) {
            Field* next = *it;
            if (next->spec.secondary || next->spec.manual || !next->shapes.empty()) continue;
            if (optional.contains(next->spec.placeholder)) continue;  // (optional fields: never)
            activate(next);
            return;
        }
    }
    activate(f);
}

TopAbs_ShapeEnum OpPanel::expectedInput() const {
    if (myFolderActive) return TopAbs_SHAPE;  // whole objects (a folder is clicked in the tree)
    return myActive ? myActive->spec.selectionMode : TopAbs_SHAPE;
}

OperationPanel::Pick OpPanel::takeSelection() {
    if (myFolderActive) {  // a folder of the tree (anything else: emptied), then back to the fields
        const QString name = myFolderPick ? myFolderPick() : QString();
        myFolder->setText(name);
        myFolderActive = false;
        refresh();
        emit expectedInputChanged();
        return name.isEmpty() ? Pick::Same : Pick::Taken;
    }
    // A field filled by buttons: clicks (even in the void) only select.
    // What is selected that is already in the list gets selected in the list
    // too (a group selected: its sub-shapes that are in the list).
    if (myActive && myActive->spec.manual) {
        Field* f = myActive;
        if (!f->list) return Pick::Same;
        const TopAbs_ShapeEnum type =
            f->spec.accepted.empty() ? TopAbs_SHAPE : f->spec.accepted.front();
        TopTools_IndexedMapOfShape picked;
        for (const auto& [shape, name] : myPick()) {
            if (type == TopAbs_SHAPE || shape.ShapeType() == type) picked.Add(shape);
            else TopExp::MapShapes(shape, type, picked);
        }
        f->list->blockSignals(true);
        bool any = false;
        for (int row = 0; row < f->list->count(); ++row) {
            QListWidgetItem* item = f->list->item(row);
            const auto it = std::find(f->ids.begin(), f->ids.end(), item->data(Qt::UserRole).toInt());
            const bool in = it != f->ids.end() && picked.Contains(f->shapes[size_t(it - f->ids.begin())]);
            item->setSelected(in);
            if (in && !any) f->list->scrollToItem(item);
            any = any || in;
        }
        f->list->blockSignals(false);
        emit inputsChanged();  // magenta highlight
        return Pick::Same;
    }
    const auto picks = myPicksOverride ? *myPicksOverride : myPick();
    if (picks.empty()) return Pick::None;
    // A click without Shift: the active Set / List gets only what it brings (it
    // is given back if the click brings nothing it takes).
    struct Saved {
        std::vector<TopoDS_Shape> shapes;
        QStringList names;
        std::vector<int> ids;
    };
    std::optional<Saved> saved;
    if (myReplacing && !myPicksOverride && myActive && myActive->spec.kind != FieldKind::Single) {
        saved = Saved{myActive->shapes, myActive->names, myActive->ids};
        myActive->shapes.clear();
        myActive->names.clear();
        myActive->ids.clear();
    }
    Field* const replaced = saved ? myActive : nullptr;
    bool any = false;
    std::vector<TopoDS_Shape> seen;  // an object may come both as a whole and as its vertex
    for (const auto& [shape, name] : picks) {
        if (std::any_of(seen.begin(), seen.end(), [&](const TopoDS_Shape& s) { return s.IsSame(shape); }))
            continue;
        seen.push_back(shape);
        Field* f = myActive;
        if (!f) break;
        if (f->spec.kind != FieldKind::Single) {
            auto it = std::find_if(f->shapes.begin(), f->shapes.end(),
                                   [&](const TopoDS_Shape& s) { return s.IsSame(shape); });
            if (it != f->shapes.end()) {  // clicked again: removed
                const auto i = it - f->shapes.begin();
                f->shapes.erase(it);
                f->names.removeAt(int(i));
                f->ids.erase(f->ids.begin() + i);
                any = true;
                continue;
            }
            if (!accepts(f, shape.ShapeType())) {
                // A bigger shape (a compound, a solid...) gives its sub-shapes of
                // the expected kind (its faces for a shell...); all of them again:
                // removed.
                const auto& acc = f->spec.accepted;
                if (!f->spec.explode || acc.empty() || acc.front() <= shape.ShapeType()) continue;
                TopTools_IndexedMapOfShape subs;
                for (const auto& [sub, subName] : explodeOf(f, shape, QString())) subs.Add(sub);
                if (subs.IsEmpty()) continue;
                static const std::map<TopAbs_ShapeEnum, const char*> typeNames = {
                    {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"}, {TopAbs_WIRE, "wire"},
                    {TopAbs_FACE, "face"},     {TopAbs_SHELL, "shell"}, {TopAbs_SOLID, "solid"},
                    {TopAbs_COMPSOLID, "compsolid"}};
                auto indexOf = [&](const TopoDS_Shape& sub) {
                    return std::find_if(f->shapes.begin(), f->shapes.end(),
                                        [&](const TopoDS_Shape& s) { return s.IsSame(sub); }) -
                           f->shapes.begin();
                };
                bool allIn = true;
                for (int i = 1; i <= subs.Extent(); ++i)
                    allIn = allIn && indexOf(subs(i)) < long(f->shapes.size());
                for (int i = 1; i <= subs.Extent(); ++i) {
                    const auto at = indexOf(subs(i));
                    if (allIn) {
                        f->shapes.erase(f->shapes.begin() + at);
                        f->names.removeAt(int(at));
                        f->ids.erase(f->ids.begin() + at);
                    } else if (at == long(f->shapes.size())) {
                        f->shapes.push_back(subs(i));
                        f->names << QString("%1:%2_%3").arg(name, typeNames.at(acc.front())).arg(i);
                        f->ids.push_back(myNextId++);
                    }
                }
                any = true;
                continue;
            }
            f->shapes.push_back(shape);
            f->names << name;
            f->ids.push_back(myNextId++);
            any = true;
            continue;  // a Set / List stays active
        }
        if (!accepts(f, shape.ShapeType())) continue;
        any = true;
        if (!f->shapes.empty() && f->shapes.front().IsSame(shape)) continue;
        f->shapes = {shape};
        f->names = QStringList{name};
        f->ids = {myNextId++};
        // A single shape: on to the next empty field, if any; otherwise no field is active (it is frozen).
        Field* next = nullptr;
        for (Field* g : visibleFields())
            if (g->shapes.empty()) {
                next = g;
                break;
            }
        myActive = next;
    }
    if (!any) {
        if (replaced) {
            replaced->shapes = saved->shapes;
            replaced->names = saved->names;
            replaced->ids = saved->ids;
        }
        return Pick::None;
    }
    refresh();
    emit expectedInputChanged();
    emitAllChanged();
    return Pick::Taken;
}

void OpPanel::clearInputs() {
    for (const auto& f : myFields) {
        f->shapes.clear();
        f->names.clear();
        f->ids.clear();
    }
    // The next one starts at its main field (not an optional, secondary one: Filling's Guides).
    const auto fields = visibleFields();
    const auto main = std::find_if(fields.begin(), fields.end(), [](const auto& f) { return !f->spec.secondary; });
    myActive = main != fields.end() ? *main : fields.empty() ? nullptr : fields.front();
    refresh();
    emit expectedInputChanged();
    emitAllChanged();
}

bool OpPanel::clearActiveField() {
    if (!myActive || myActive->spec.kind == FieldKind::Single || myActive->spec.manual || myActive->shapes.empty())
        return false;
    myActive->shapes.clear();
    myActive->names.clear();
    myActive->ids.clear();
    refresh();
    emit expectedInputChanged();
    emitAllChanged();
    return true;
}

TopoDS_Shape OpPanel::inputsShape() const {
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    bool any = false;
    for (const Field* f : visibleFields())
        for (const TopoDS_Shape& s : f->shapes) {
            builder.Add(compound, s);
            any = true;
        }
    return any ? TopoDS_Shape(compound) : TopoDS_Shape();
}

TopoDS_Shape OpPanel::highlightedShape() const {
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    bool any = false;
    for (const Field* f : visibleFields()) {
        if (!f->list) continue;
        for (QListWidgetItem* item : f->list->selectedItems()) {
            const QVariant id = item->data(Qt::UserRole);
            if (!id.isValid()) continue;
            const auto it = std::find(f->ids.begin(), f->ids.end(), id.toInt());
            if (it == f->ids.end()) continue;
            builder.Add(compound, f->shapes[size_t(it - f->ids.begin())]);
            any = true;
        }
    }
    return any ? TopoDS_Shape(compound) : TopoDS_Shape();
}

/// Ctrl+Z in the operation: back to its start (values and inputs), except the
/// shapes it processes.
void OpPanel::resetOperation() {
    for (const auto& f : myFields)
        if (!f->spec.keepOnReset) {
            f->shapes.clear();
            f->names.clear();
            f->ids.clear();
        }
    for (const Value& v : myValues) {
        if (auto* e = qobject_cast<NumberEdit*>(v.widget)) {
            QSignalBlocker block(e);
            e->setValue(v.defaultValue);
            e->showValidity();
        }
    }
    myActive = nullptr;
    activateFirstEmpty();
    refresh();
    emit expectedInputChanged();
    emitAllChanged();
}

/// The global rule: the tab using what is selected before the operation. With
/// common fields (the shapes to process), what is selected goes there instead.
void OpPanel::selectTabFor(TopAbs_ShapeEnum type) {
    for (const auto& f : myFields)
        if (f->tab < 0) return;
    for (int tab = 0; tab < myTabs->count(); ++tab)
        for (const auto& f : myFields)
            if (f->tab == tab) {
                if (!f->spec.accepted.empty() && accepts(f.get(), type)) {
                    setCurrentTab(tab);
                    return;
                }
                break;  // the first field of the tab decides
            }
}
