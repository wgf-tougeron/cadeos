// Side panel editing a translation or a rotation of objects in real time.
//
// Each tab is a different way of defining the transformation (like the
// "constructors" of Salome dialogs). Every change emits changed() with the
// transformation to apply on top of the objects' placement at opening time.
#pragma once

#include <TopoDS_Edge.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <QWidget>
#include <functional>

class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QTabWidget;

class TransformPanel : public QWidget {
    Q_OBJECT
public:
    enum class Kind { Translation, Rotation };

    /// Takes a straight edge (vector, edge object or selected edge) from the
    /// current selection. Returns false if the selection holds none.
    using EdgePicker = std::function<bool(TopoDS_Edge& edge, QString& name)>;
    /// Takes a point (point object or selected vertex) from the current selection.
    using PointPicker = std::function<bool(gp_Pnt& point, QString& name)>;

    TransformPanel(Kind kind, const QString& targets, EdgePicker pickEdge, PointPicker pickPoint,
                   QWidget* parent = nullptr);

    gp_Trsf transformation() const;

    /// Translation only: shows the "Components" tab with these values and
    /// applies them (used by the interactive grab).
    void setComponents(const gp_Vec& delta);

signals:
    /// Emitted whenever a parameter changes.
    void changed(const gp_Trsf& transformation);
    /// Done (keep = true) or Cancel (keep = false).
    void finished(bool keep);

private:
    // An input taken from the selection: a read-only field and a "<" button.
    struct EdgeInput {
        QLineEdit* field = nullptr;
        TopoDS_Edge edge;
        bool valid = false;
        gp_Pnt start, end;  // in the edge's direction
    };
    struct PointInput {
        QLineEdit* field = nullptr;
        bool valid = false;
        gp_Pnt point;
    };

    QWidget* edgeRow(EdgeInput& input, const QString& tooltip);
    QWidget* pointRow(PointInput& input);
    QDoubleSpinBox* spin(double value, double min, double max, int decimals = 3);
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

    // Rotation tabs
    EdgeInput myAxis;
    QDoubleSpinBox* myAxisAngle = nullptr;
    QDoubleSpinBox* myPx = nullptr;
    QDoubleSpinBox* myPy = nullptr;
    QDoubleSpinBox* myPz = nullptr;
    QDoubleSpinBox* myDirX = nullptr;
    QDoubleSpinBox* myDirY = nullptr;
    QDoubleSpinBox* myDirZ = nullptr;
    QDoubleSpinBox* myDirAngle = nullptr;
};
