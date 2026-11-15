#include "TransformPanel.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax1.hxx>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace {
constexpr double kLarge = 1e6;
}  // namespace

TransformPanel::TransformPanel(Kind kind, const QString& targets, EdgePicker pickEdge,
                               PointPicker pickPoint, QWidget* parent)
    : QWidget(parent), myKind(kind), myPickEdge(std::move(pickEdge)),
      myPickPoint(std::move(pickPoint)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* title = new QLabel(QString("<b>%1</b><br>%2")
                                 .arg(kind == Kind::Translation ? "Translation" : "Rotation",
                                      targets.toHtmlEscaped()));
    title->setWordWrap(true);
    layout->addWidget(title);

    myTabs = new QTabWidget;
    layout->addWidget(myTabs);

    if (kind == Kind::Translation) {
        // Components
        auto* components = new QWidget;
        auto* f1 = new QFormLayout(components);
        f1->addRow("DX", myDx = spin(0, -kLarge, kLarge));
        f1->addRow("DY", myDy = spin(0, -kLarge, kLarge));
        f1->addRow("DZ", myDz = spin(0, -kLarge, kLarge));
        myTabs->addTab(components, "Components");

        // Vector
        auto* vector = new QWidget;
        auto* f2 = new QFormLayout(vector);
        f2->addRow("Vector", edgeRow(myVector, "Use the selected vector or straight edge"));
        f2->addRow("Distance", myDistance = spin(0, -kLarge, kLarge));
        myDistance->setToolTip("Distance along the vector (its length by default; negative to "
                               "go backwards)");
        myTabs->addTab(vector, "Vector");

        // Two points
        auto* points = new QWidget;
        auto* f3 = new QFormLayout(points);
        f3->addRow("From", pointRow(myFrom));
        f3->addRow("To", pointRow(myTo));
        myTabs->addTab(points, "Two points");
    } else {
        // Axis (vector or edge) + angle
        auto* axis = new QWidget;
        auto* f1 = new QFormLayout(axis);
        f1->addRow("Axis", edgeRow(myAxis, "Use the selected vector or straight edge as axis"));
        f1->addRow("Angle (°)", myAxisAngle = spin(0, -360, 360));
        myTabs->addTab(axis, "Axis");

        // Point + direction + angle
        auto* typed = new QWidget;
        auto* f2 = new QFormLayout(typed);
        f2->addRow(new QLabel("<i>Point on the axis</i>"));
        f2->addRow("X", myPx = spin(0, -kLarge, kLarge));
        f2->addRow("Y", myPy = spin(0, -kLarge, kLarge));
        f2->addRow("Z", myPz = spin(0, -kLarge, kLarge));
        f2->addRow(new QLabel("<i>Direction</i>"));
        f2->addRow("DX", myDirX = spin(0, -kLarge, kLarge));
        f2->addRow("DY", myDirY = spin(0, -kLarge, kLarge));
        f2->addRow("DZ", myDirZ = spin(1, -kLarge, kLarge));
        f2->addRow("Angle (°)", myDirAngle = spin(0, -360, 360));
        myTabs->addTab(typed, "Point + direction");
    }
    connect(myTabs, &QTabWidget::currentChanged, this, &TransformPanel::update);

    // Object names: stable handles for scripted tests.
    const std::pair<QWidget*, const char*> names[] = {
        {myDx, "dx"},         {myDy, "dy"},     {myDz, "dz"},     {myDistance, "distance"},
        {myAxisAngle, "axisAngle"}, {myPx, "px"}, {myPy, "py"},     {myPz, "pz"},
        {myDirX, "dirX"},     {myDirY, "dirY"}, {myDirZ, "dirZ"}, {myDirAngle, "dirAngle"},
    };
    for (const auto& [widget, name] : names)
        if (widget) widget->setObjectName(name);
    myTabs->setObjectName("tabs");

    myStatus = new QLabel;
    myStatus->setWordWrap(true);
    myStatus->setStyleSheet("color: #a03000");
    layout->addWidget(myStatus);

    auto* buttons = new QHBoxLayout;
    auto* done = new QPushButton("Done");
    done->setDefault(true);
    done->setToolTip("Keep the new position");
    auto* cancel = new QPushButton("Cancel");
    cancel->setToolTip("Put the objects back where they were");
    connect(done, &QPushButton::clicked, this, [this] { emit finished(true); });
    connect(cancel, &QPushButton::clicked, this, [this] { emit finished(false); });
    buttons->addStretch();
    buttons->addWidget(done);
    buttons->addWidget(cancel);
    layout->addLayout(buttons);
    layout->addStretch();
}

QDoubleSpinBox* TransformPanel::spin(double value, double min, double max, int decimals) {
    auto* s = new QDoubleSpinBox;
    s->setRange(min, max);
    s->setDecimals(decimals);
    s->setValue(value);
    connect(s, &QDoubleSpinBox::valueChanged, this, &TransformPanel::update);
    return s;
}

/// Read-only field showing the chosen input, and a button taking it from the
/// current selection (Salome style).
QWidget* TransformPanel::edgeRow(EdgeInput& input, const QString& tooltip) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* pick = new QToolButton;
    pick->setText("◀");
    pick->setToolTip(tooltip);
    pick->setObjectName(&input == &myVector ? "pickVector" : "pickAxis");
    input.field = new QLineEdit;
    input.field->setReadOnly(true);
    input.field->setPlaceholderText("select, then ◀");
    h->addWidget(pick);
    h->addWidget(input.field);
    connect(pick, &QToolButton::clicked, this, [this, &input] {
        TopoDS_Edge edge;
        QString name;
        if (!myPickEdge(edge, name)) {
            setStatus("Select a vector or a straight edge first.");
            return;
        }
        BRepAdaptor_Curve curve(edge);
        if (curve.GetType() != GeomAbs_Line) {
            setStatus("The selected edge is not straight.");
            return;
        }
        TopoDS_Vertex v1, v2;
        TopExp::Vertices(edge, v1, v2, Standard_True);  // in the edge's orientation
        input.start = BRep_Tool::Pnt(v1);
        input.end = BRep_Tool::Pnt(v2);
        if (input.start.Distance(input.end) < 1e-9) {
            setStatus("The selected edge has no length.");
            return;
        }
        input.edge = edge;
        input.valid = true;
        input.field->setText(name);
        // Translation by a vector: its length by default.
        if (&input == &myVector) {
            QSignalBlocker block(myDistance);
            myDistance->setValue(input.start.Distance(input.end));
        }
        setStatus(QString());
        update();
    });
    return row;
}

QWidget* TransformPanel::pointRow(PointInput& input) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* pick = new QToolButton;
    pick->setText("◀");
    pick->setToolTip("Use the selected point or vertex");
    pick->setObjectName(&input == &myFrom ? "pickFrom" : "pickTo");
    input.field = new QLineEdit;
    input.field->setReadOnly(true);
    input.field->setPlaceholderText("select, then ◀");
    h->addWidget(pick);
    h->addWidget(input.field);
    connect(pick, &QToolButton::clicked, this, [this, &input] {
        gp_Pnt point;
        QString name;
        if (!myPickPoint(point, name)) {
            setStatus("Select a point or a vertex first.");
            return;
        }
        input.point = point;
        input.valid = true;
        input.field->setText(name);
        setStatus(QString());
        update();
    });
    return row;
}

void TransformPanel::setStatus(const QString& text) {
    myStatus->setText(text);
}

gp_Trsf TransformPanel::transformation() const {
    gp_Trsf t;
    const int tab = myTabs->currentIndex();
    if (myKind == Kind::Translation) {
        if (tab == 0) {
            t.SetTranslation(gp_Vec(myDx->value(), myDy->value(), myDz->value()));
        } else if (tab == 1 && myVector.valid) {
            const gp_Dir dir(gp_Vec(myVector.start, myVector.end));
            t.SetTranslation(gp_Vec(dir) * myDistance->value());
        } else if (tab == 2 && myFrom.valid && myTo.valid) {
            t.SetTranslation(myFrom.point, myTo.point);
        }
    } else {
        if (tab == 0 && myAxis.valid) {
            const gp_Ax1 axis(myAxis.start, gp_Dir(gp_Vec(myAxis.start, myAxis.end)));
            t.SetRotation(axis, myAxisAngle->value() * M_PI / 180.0);
        } else if (tab == 1) {
            const gp_Vec dir(myDirX->value(), myDirY->value(), myDirZ->value());
            if (dir.Magnitude() > 1e-12) {
                const gp_Ax1 axis(gp_Pnt(myPx->value(), myPy->value(), myPz->value()), gp_Dir(dir));
                t.SetRotation(axis, myDirAngle->value() * M_PI / 180.0);
            }
        }
    }
    return t;
}

void TransformPanel::setComponents(const gp_Vec& delta) {
    if (myKind != Kind::Translation) return;
    {
        QSignalBlocker b0(myTabs), b1(myDx), b2(myDy), b3(myDz);
        myTabs->setCurrentIndex(0);
        myDx->setValue(delta.X());
        myDy->setValue(delta.Y());
        myDz->setValue(delta.Z());
    }
    update();
}

void TransformPanel::update() {
    emit changed(transformation());
}
