// Side panel editing a translation or a rotation of objects in real time.
//
// Each tab is a different way of defining the transformation (like the
// "constructors" of Salome dialogs). Inputs (vector, axis, points) are detected
// automatically from the selection: takeSelection() is called whenever the user
// changes the selection, and expectedInput() tells which kind of sub-shape the
// current tab needs (the main window switches the selection mode accordingly).
// Every change emits changed() with the transformation to apply on top of the
// objects' placement at the start of the operation.
#pragma once

#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <QWidget>
#include <functional>

class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QTabWidget;
class QToolButton;

class TransformPanel : public QWidget {
    Q_OBJECT
public:
    enum class Kind { Translation, Rotation };

    /// Result of takeSelection().
    enum class Pick {
        None,     // the selection holds nothing the current tab can use
        Same,     // it holds the current input again
        Taken,    // a new input was taken
        Invalid,  // the right kind of input, but unusable (curved edge...)
    };

    /// Takes a straight edge (vector, edge object or selected edge) from the
    /// current selection. Returns false if the selection holds none.
    using EdgePicker = std::function<bool(TopoDS_Edge& edge, QString& name)>;
    /// Takes a point (point object or selected vertex) from the current selection.
    using PointPicker = std::function<bool(gp_Pnt& point, QString& name)>;

    TransformPanel(Kind kind, const QString& targets, EdgePicker pickEdge, PointPicker pickPoint,
                   QWidget* parent = nullptr);

    gp_Trsf transformation() const;

    /// Kind of sub-shape the current tab expects: TopAbs_EDGE, TopAbs_VERTEX, or
    /// TopAbs_SHAPE when it expects nothing from the selection.
    TopAbs_ShapeEnum expectedInput() const;

    /// Fills the input expected by the current tab from the selection. A new
    /// input replacing a previous one starts a new operation (newOperation()).
    Pick takeSelection();

    /// The inputs of the current tab (axis edge, points as vertices), to show
    /// them highlighted in the 3D view while the panel is open. Null if none.
    TopoDS_Shape inputsShape() const;

    /// Back to "no transformation" (angle, components and distance 0); the
    /// inputs are kept. Emits changed().
    void resetParameters();

    /// Translation only: shows the "Components" tab with these values and
    /// applies them (used by the interactive grab).
    void setComponents(const gp_Vec& delta);

signals:
    /// Emitted whenever a parameter changes.
    void changed(const gp_Trsf& transformation);
    /// Emitted before a new input replaces the previous one: what was done so
    /// far is a finished operation, a new one starts from the current position.
    void newOperation();
    /// The current tab changed: it may expect another kind of input.
    void expectedInputChanged();
    /// The inputs shown by inputsShape() changed.
    void inputsChanged();

private:
    struct EdgeInput {
        QLineEdit* field = nullptr;
        TopoDS_Edge edge;
        bool valid = false;
        gp_Pnt start, end;  // in the edge's direction
    };
    struct PointInput {
        QLineEdit* field = nullptr;
        QToolButton* button = nullptr;  // two-point tab: designates the receiving field
        bool valid = false;
        gp_Pnt point;
    };

    QLineEdit* inputField(const QString& placeholder);
    QWidget* pointRow(PointInput& input);
    void setActivePoint(PointInput* input);
    QDoubleSpinBox* spin(double value, double min, double max, int decimals = 3);
    Pick takeEdge(EdgeInput& input);
    Pick takePoint(PointInput& input);
    Pick takeTwoPoints();
    void setStatus(const QString& text);
    void update();

    Kind myKind;
    EdgePicker myPickEdge;
    PointPicker myPickPoint;
    QTabWidget* myTabs = nullptr;
    QLabel* myStatus = nullptr;

    // Translation tabs
    QDoubleSpinBox* myDx = nullptr;
    QDoubleSpinBox* myDy = nullptr;
    QDoubleSpinBox* myDz = nullptr;
    EdgeInput myVector;
    QDoubleSpinBox* myDistance = nullptr;
    PointInput myFrom, myTo;
    PointInput* myActivePoint = &myFrom;  // receives the next selected point

    // Rotation tabs
    EdgeInput myAxis;
    QDoubleSpinBox* myAxisAngle = nullptr;
    PointInput myAxisPoint;
    QDoubleSpinBox* myDirX = nullptr;
    QDoubleSpinBox* myDirY = nullptr;
    QDoubleSpinBox* myDirZ = nullptr;
    QDoubleSpinBox* myDirAngle = nullptr;
};
