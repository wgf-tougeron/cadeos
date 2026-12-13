// Common base of the side panels of operations (transformation, new point...).
//
// An operation panel takes its geometric inputs from the selection
// automatically (takeSelection(), called by the main window whenever the user
// changes the selection), tells which kind of sub-shape it expects
// (expectedInput(): the main window switches the selection mode), and shows
// its inputs (inputsShape(): drawn in white). Its tabs are the different ways
// of defining the operation; the relevant tab is chosen from what is selected
// when the panel opens (selectTabFor()).
#pragma once

#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS_Shape.hxx>
#include <QWidget>
#include <functional>

class OperationPanel : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;

    /// Result of takeSelection().
    enum class Pick {
        None,     // the selection holds nothing the current tab can use
        Same,     // it holds the current input again
        Taken,    // a new input was taken
        Invalid,  // the right kind of input, but unusable (curved edge...)
    };

    /// Takes a sub-shape of the given type (or an object of that type) from
    /// the current selection; returns false if there is none.
    using Picker = std::function<bool(TopAbs_ShapeEnum type, TopoDS_Shape& shape, QString& name)>;

    /// expectedInput() value: whatever selection mode the user chose before the
    /// operation (e.g. the shape to revolve can be an object, a face, an edge...).
    static constexpr TopAbs_ShapeEnum kUserSelectionMode = TopAbs_COMPSOLID;

    /// Kind of sub-shape the current tab expects (TopAbs_SHAPE: nothing).
    virtual TopAbs_ShapeEnum expectedInput() const = 0;
    /// Fills the input expected by the current tab from the selection.
    virtual Pick takeSelection() = 0;
    /// The inputs of the current tab, to draw them in white. Null if none.
    virtual TopoDS_Shape inputsShape() const = 0;
    /// Inputs selected in the panel's lists, drawn in magenta. Null if none.
    virtual TopoDS_Shape highlightedShape() const { return TopoDS_Shape(); }
    /// Called once what was selected before the operation has been taken (the main field stays active).
    virtual void initialSelectionTaken() {}
    /// Back to the start of the operation (values reset, inputs kept).
    virtual void resetParameters() = 0;
    /// Shows the tab using that kind of input, if any (called at opening with
    /// the type of what is selected).
    virtual void selectTabFor(TopAbs_ShapeEnum type) = 0;
    /// True if the selection is emptied after each input taken (inputs are then
    /// toggled one click at a time, see OpPanel).
    virtual bool consumesSelection() const { return false; }
    /// The next clicks replace what the active field holds (no Shift), or add
    /// to it / remove from it (Shift).
    virtual void setReplacing(bool) {}
    /// Empties the active field if it holds several shapes' kind (Set / List)
    /// and something; false otherwise.
    virtual bool clearActiveField() { return false; }

signals:
    /// A new input replaces the previous one: what was done so far is a
    /// finished operation, a new one starts.
    void newOperation();
    /// The current tab changed: it may expect another kind of input.
    void expectedInputChanged();
    /// The inputs shown by inputsShape() changed.
    void inputsChanged();
};
