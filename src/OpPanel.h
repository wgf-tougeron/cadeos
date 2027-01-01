// The side panel of every operation (new point / edge / face..., extrusion,
// revolution, translation, rotation, duplicate...).
//
// An operation has input fields, optional tabs (the different ways of defining
// it) and values (numbers, choices, check boxes). There are three kinds of
// input fields:
//   - Single: one shape (an axis, a point...);
//   - Set:    several shapes (the shapes to extrude, to move...);
//   - List:   several shapes in a meaningful order (the points of a spline),
//             reordered by drag and drop.
// Fields above the tabs ("common") are shared by all the tabs.
//
// The *active* field (its frame outlined, "pick mode") follows the selection; the
// others are frozen. A Set / List field shows one selection channel (4 buttons
// under its name; by default the channel active when the panel opened): while
// active it is a copy of that channel's selection, made with any selection tool.
// A Single field, while active, takes the active channel's selection. The selection
// mode follows the active field. (Older description, for Single fields and for the
// agents' / programmatic fillings:) After a click, a Single field
// hands over to the next empty field (if any); a Set / List field stays active.
// A click in a field makes it active. A shape already
// in the active Set / List field is removed by a click; in a Set / List, items
// selected in the panel are shown in magenta in the 3D view and Del removes
// them from the field. What is selected before the operation goes, in
// selection order, into the first field (and the next ones), like clicks.
// The main window empties the selection after each click (consumesSelection()),
// the inputs being drawn in white instead.
#pragma once

#include <map>

#include "OperationPanel.h"

#include <QColor>
#include <QIcon>
#include <QJsonArray>
#include <QStringList>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QTabWidget;
class QToolButton;
class QVBoxLayout;

class OpPanel : public OperationPanel {
    Q_OBJECT
public:
    enum class FieldKind { Single, Set, List };
    struct FieldSpec {
        QString name;         // object name, and key for shapes() / shape()
        QString label;
        QString placeholder;  // shown while empty
        FieldKind kind = FieldKind::Single;
        std::vector<TopAbs_ShapeEnum> accepted;           // empty: anything
        TopAbs_ShapeEnum selectionMode = TopAbs_SHAPE;    // or kUserSelectionMode
        bool keepOnReset = false;  // Ctrl+Z in the operation keeps it (the shapes to process)
        bool explode = true;  // a bigger shape gives its sub-shapes of the accepted type
        bool primary = false;  // on the primary blue even though it has a default (issue 181: a plane's point)
        /// Filled by buttons (addToField), not by clicks: clicks just select
        /// (the selection mode still follows the field).
        bool manual = false;
        /// Never the main field (the shapes processed, white): a point placing a primitive... Not active
        /// at the opening.
        bool secondary = false;
        /// Not shown (filled by the caller, e.g. from a table of its own; agents and Update still give it).
        bool hidden = false;
        /// A bigger shape given: which of its sub-shapes (default: all those of the first accepted type).
        std::function<std::vector<TopoDS_Shape>(const TopoDS_Shape&)> explodeInto;
    };
    /// The selected shapes (sub-shapes and objects), in selection order.
    using InputsPicker = std::function<std::vector<std::pair<TopoDS_Shape, QString>>()>;

    OpPanel(const QString& title, InputsPicker pick, QWidget* parent = nullptr);

    // --- Building the panel (then call finish()) ---
    /// A tab; returns its index. Without tabs, everything is "common" (tab -1).
    int addTab(const QString& label);
    /// tab -1: common, above the tabs.
    void addField(int tab, const FieldSpec& spec);
    void addNumber(int tab, const QString& name, const QString& label, double value, double min,
                   double max, int decimals, double step);
    /// A whole number with "-" / "+" buttons (and the wheel), any value accepted.
    void addInteger(int tab, const QString& name, const QString& label, int value);
    /// Like addInteger, by steps of `step` (0.5: half levels); any value typed is kept.
    void addStepped(int tab, const QString& name, const QString& label, double value, double step);
    /// A line of text for information (setNote changes it).
    void addNote(int tab, const QString& name);
    void addWidget(int tab, QWidget* widget);  // a widget of the caller's (a row of its own)
    void setNote(const QString& name, const QString& text);
    void addChoice(int tab, const QString& name, const QString& label, const QStringList& items);
    /// A line of free text (a text to write...); text(name) reads it.
    void addText(int tab, const QString& name, const QString& label, const QString& value);
    QString text(const QString& name) const;
    bool hasText(const QString& name) const;
    void setPlaceholder(const QString& name, const QString& text);  // a text field's gray text while it is empty
    void setText(const QString& name, const QString& value);  // (no signal)
    void hideValue(const QString& name);  // a value kept out of sight (filled by the code: journal, Update)
    void addOption(int tab, const QString& name, const QString& text, bool checked = false);
    /// A number with an option on the same row, right of it (e.g. Turning + Continuous rotation).
    void addNumberAndOption(int tab, const QString& name, const QString& label, double value, double step,
                            const QString& option, const QString& text, bool checked = false);
    /// An option with a number right of it, on one row; the number grayed while the option is unchecked (Series + Nb.).
    void addOptionAndNumber(int tab, const QString& option, const QString& text, bool checked, const QString& name,
                            const QString& label, double value, double step);
    void addButton(int tab, const QString& name, const QString& text, std::function<void()> onClick);
    /// Any widget as a row (label may be empty).
    void addRow(int tab, const QString& label, QWidget* widget, const QString& name = QString());  // name: where it goes
    /// A color (a button showing it; a click opens the color dialog).
    void addColor(int tab, const QString& name, const QString& label, const QColor& value);
    QColor color(const QString& name) const;
    void setColor(const QString& name, const QColor& value);  // no changed() signal
    /// "Name" of the new object (under the title); empty: automatic name.
    void addNameField();
    QString resultName() const;
    void setResultName(const QString& name);
    /// "Folder" of the new objects (under the name): a click in it, then a click on a
    /// folder of the tree (pick: its name, empty if no folder is selected); a click on
    /// anything else, or Del, empties it (the target folder then).
    void addFolderField(std::function<QString()> pick);
    bool folderChosen() const;
    void setFolderName(const QString& name);  // (an agent's choice; the caller knows the folder)
    /// Adds / removes shapes to / from a Set or List field (programmatically).
    void addToField(const QString& field, const std::vector<std::pair<TopoDS_Shape, QString>>& shapes);
    /// The active field takes these shapes, as if they were clicked.
    bool fillActive(const std::vector<std::pair<TopoDS_Shape, QString>>& shapes);
    /// Del: the active field emptied when it holds one shape (a Single field: no list to pick an item in).
    bool clearActiveSingle();
    /// The field of the current tab (or the first common one), for manual fields.
    QString activeField() const;
    void finish();
    /// The channel buttons' icons (set once by the main window, before panels are made).
    static void setChannelIcons(const std::vector<QIcon>& icons);
    /// Every Set / List field shows this channel (at opening: the active one).
    void setChannels(int channel);
    /// The active field follows a channel's selection (a Set / List field, not manual).
    bool activeMirrors() const;
    int activeChannel() const;  // the active field's channel (-1: none)
    bool activeIsSingle() const;
    /// Leaves the pick mode: no field active (all frozen).
    void deactivate();
    /// Identifies the active field ("": none, "folder": the folder field).
    QString activeFieldKey() const;
    /// What the active field holds.
    std::vector<std::pair<TopoDS_Shape, QString>> activeContent() const;
    /// The active Set / List field becomes these shapes (those it takes, bigger shapes giving their
    /// sub-shapes of its type); false if nothing changed.
    bool mirrorActive(const std::vector<std::pair<TopoDS_Shape, QString>>& picks);
    /// The inputs of the visible fields: the first field's (main: drawn in white) or the others'
    /// (secondary: axis, tools...), the active field left out unless `withActive`.
    TopoDS_Shape markedShape(bool main, bool withActive) const;

    // --- Values ---
    int currentTab() const;  // -1 without tabs
    void setCurrentTab(int tab);
    QString currentTabLabel() const;  // empty without tabs
    int tabIndexOf(const QString& label) const;  // -1: no such tab
    /// Fields of different tabs holding the same thing (New face's edges): their content goes with a change of tab.
    void setTabCarry(const QStringList& fields) { myTabCarry = fields; }
    /// The input fields shown (common ones, then the current tab's) and what they hold.
    struct FieldInputs {
        QString name, label;
        std::vector<TopoDS_Shape> shapes;
        QStringList names;
    };
    std::vector<FieldInputs> visibleInputs() const;
    /// The values shown (numbers as typed, choices, options, colors), for the journal:
    /// [{name, label, value (, index) (, default: left as the panel started)}]; how the
    /// preview is shown is left out.
    QJsonArray values() const;
    /// Gives these values (values()) back to the fields of the same names; no changed() signal.
    void applyValues(const QJsonArray& values);
    /// What the panel asks (for agents): its tabs, fields (name, label, kind, accepted
    /// types, tab, optional) and values (name, label, type, tab, default, choices).
    QJsonObject describe() const;
    // --- Filled by an agent (no clicks) ---
    /// The field's tab (-1: common), or -2 if there is no such field.
    int fieldTab(const QString& field) const;
    /// The field holds these shapes (a Single field: the first); false if the field
    /// does not exist or does not take one of them (why in `error`).
    /// Every field holding `from` holds `to` instead (a point made on the fly, moved); false: none held it.
    bool replaceShape(const TopoDS_Shape& from, const TopoDS_Shape& to);
    bool setFieldShapes(const QString& field, const std::vector<std::pair<TopoDS_Shape, QString>>& shapes,
                        QString* error);
    /// Values by name: numbers (or their text), choices (text or index), options
    /// (true / false), colors ("#rrggbb"); false and why if one cannot be given.
    bool setValues(const QJsonObject& values, QString* error);
    QString statusText() const;
    bool statusIsError() const { return myStatusError; }
    std::vector<TopoDS_Shape> shapes(const QString& field) const;
    TopoDS_Shape shape(const QString& field) const;  // first one, or null
    /// While computing: the shapes of the fields other than the main one, as the caller sees them (a plane made
    /// infinite); null: as they are.
    void setShapeFilter(std::function<TopoDS_Shape(const TopoDS_Shape&)> filter) { myShapeFilter = std::move(filter); }
    QStringList names(const QString& field) const;
    double number(const QString& name) const;
    /// A visible number field whose text is not a number (its label); false if none.
    bool invalidNumber(QString* which = nullptr) const;
    void setNumber(const QString& name, double value);  // no changed() signal
    /// The main values of the operation (a distance, an angle...): a blue background.
    void setPrimary(const QStringList& names);
    int choice(const QString& name) const;
    bool option(const QString& name) const;
    /// Checks / unchecks an option (no changed() signal; not "touched").
    void setOption(const QString& name, bool checked, bool asTheUser = false);
    /// Grays an option out (its value is then ignored by the operation) or back.
    void setOptionEnabled(const QString& name, bool enabled);
    void setValueEnabled(const QString& name, bool enabled);  // any value (a number grayed while unused)
    /// A field's or value's explanation: the tooltip of its label and of the field / value itself.
    void setHelp(const QString& name, const QString& text);
    /// The user clicked this option at least once.
    bool optionTouched(const QString& name) const;
    bool hasOption(const QString& name) const;
    /// Fills a Single field (e.g. the center of an interactive rotation); no
    /// changed() signal.
    void setFieldShape(const QString& field, const TopoDS_Shape& shape, const QString& name);
    /// This field becomes the active one (the next clicks fill it), filled or not.
    void activateField(const QString& name);
    /// The main field (the shapes processed): the first visible one not secondary; empty: none.
    QString mainFieldName() const;
    /// Tab: the primary fields and values first (required fields, main values), then the general ones (name,
    /// target, options), the secondary ones last.
    void updateTabOrder();
    /// A value clicked leaves the active field active (instant panels: the color is picked for the shapes).
    void setValuesKeepField(bool keep) { myValuesKeepField = keep; }
    /// Every field emptied, the first one active (OK & Continue: the values stay).
    void clearInputs();
    /// Del: removes the items selected in the lists from them; false if none.
    bool removeHighlighted();
    /// Names of all the inputs of the visible fields, for "Built from".
    QStringList inputNames() const;
    /// What is missing (error = false) or why the operation fails.
    void setStatus(const QString& text, bool error);
    void setResult(const QString& text, const QString& copy = QString());  // a measured value: plain, bold, selectable
    /// Results, one line each: "label: value" and a copy button (the value); bold, selectable.
    void setResultLines(const QList<QPair<QString, QString>>& lines, const QStringList& copies = {});
    /// A number as results show it: at most 4 digits after the point (trailing zeros dropped).
    static QString number4(double value);
    bool statusIsResult() const { return myStatusResult; }  // the status is a measured value, not something missing
    bool myStatusResult = false;
    /// A problem that does not stop the operation (the trouble color, like faces that could not be meshed).
    void setInProgress(const QString& text);  // what is being done meanwhile (nothing wrong): in bold blue
    void setWarning(const QString& text);

    // --- OperationPanel ---
    TopAbs_ShapeEnum expectedInput() const override;
    Pick takeSelection() override;
    TopoDS_Shape inputsShape() const override;
    TopoDS_Shape highlightedShape() const override;
    void resetOperation() override;
    void selectTabFor(TopAbs_ShapeEnum type) override;
    bool consumesSelection() const override { return !(myActive && myActive->spec.manual); }
    void setReplacing(bool on) override { myReplacing = on; }
    bool clearActiveField() override;
    /// The shapes selected before went to the first field (the shapes to
    /// process): the next empty field becomes active (axis, points...).
    void initialSelectionTaken() override;

signals:
    /// A channel button of the active field was clicked: the field now shows this channel.
    void channelChosen(int channel);
    /// An input or a value changed: the result must be recomputed.
    void changed();
    /// A display option of the preview changed (on top, show original): nothing to recompute.
    void lookChanged(const QString& name);
    /// "?" clicked (the tab open then).
    void helpRequested(int tab);
    /// An error just said in the status (a new one): shown in a popup too (errors must be seen).
    void errorShown(const QString& text);
    /// A shape's name clicked in the results: to select.
    void selectRequested(const QString& name);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;  // a click on the panel itself: no field active

private:
    struct Field {
        FieldSpec spec;
        int tab = -1;
        std::vector<TopoDS_Shape> shapes;
        QStringList names;
        std::vector<int> ids;  // List / Set: id of each entry (item data), for reordering
        QLineEdit* line = nullptr;   // Single
        QListWidget* list = nullptr; // Set / List
        QToolButton* button = nullptr;
        int channel = 0;  // Set / List: the selection channel it shows
        std::vector<QToolButton*> channelButtons;
    };
    struct Value {
        QString name;
        int tab = -1;
        QWidget* widget = nullptr;
        double defaultValue = 0;
        QString label;
    };

    static std::vector<QIcon>& channelIcons();
    QFormLayout* form(int tab);
    QFormLayout* fieldForm(int tab, const FieldSpec& spec);
    std::vector<std::pair<TopoDS_Shape, QString>> explodeOf(const Field* f, const TopoDS_Shape& shape, const QString& label) const;
    /// Where a value goes: its tab; common to all tabs: the general options (show original, preview,
    /// make a copy...) above the tabs, the others (both sides, scale, repetitions...) below them.
    QFormLayout* valueForm(int tab, const QString& name);
    std::vector<Field*> visibleFields() const;
    bool myFieldsFrozen = false;
    bool myValuesKeepField = false;
    Field* field(const QString& name) const;
    Field* mainField() const;
    const Value* valueNamed(const QString& name) const;
    bool accepts(const Field* f, TopAbs_ShapeEnum type) const;
    void activate(Field* f);
    void activateFirstEmpty();
    void refresh();
    QString fieldStyle(const Field* f, bool active) const;
    void removeSelectedItems(Field* f);
    void syncOrder(Field* f);  // after a drag and drop in a List
    void emitAllChanged();

    InputsPicker myPick;
    std::function<TopoDS_Shape(const TopoDS_Shape&)> myShapeFilter;
    std::optional<std::vector<std::pair<TopoDS_Shape, QString>>> myPicksOverride;
    bool myReplacing = false;  // a click without Shift: the active Set / List gets only what it brings
    QVBoxLayout* myLayout = nullptr;
    QWidget* myCommon = nullptr;
    QWidget* mySecondary = nullptr;  // common values below the tabs
    QGridLayout* myGeneral = nullptr;  // the general options (copy, preview...): two columns
    int myGeneralCount = 0;
    QTabWidget* myTabs = nullptr;
    int myTabWheel = 0;  // wheel steps not yet turned into a tab scroll
    std::vector<QWidget*> myPages;
    QLabel* myStatus = nullptr;
    QStringList myTabCarry;
    QString myLastError;
    bool myStatusError = false;
    QLineEdit* myName = nullptr;
    QLineEdit* myFolder = nullptr;
    std::function<QString()> myFolderPick;
    bool myFolderActive = false;  // the next click in the tree gives the folder
    std::vector<std::unique_ptr<Field>> myFields;
    std::vector<Value> myValues;
    std::map<QString, QLabel*> myNotes;
    Field* myActive = nullptr;
    int myNextId = 0;
    bool myRefreshing = false;
};
