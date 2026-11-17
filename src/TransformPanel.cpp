#include "TransformPanel.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax1.hxx>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace {
constexpr double kLarge = 1e6;
constexpr double kSamePoint = 1e-9;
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
        auto* components = new QWidget;
        auto* f1 = new QFormLayout(components);
        f1->addRow("DX", myDx = spin(0, -kLarge, kLarge));
        f1->addRow("DY", myDy = spin(0, -kLarge, kLarge));
        f1->addRow("DZ", myDz = spin(0, -kLarge, kLarge));
        myTabs->addTab(components, "Components");

        auto* vector = new QWidget;
        auto* f2 = new QFormLayout(vector);
        f2->addRow("Vector", myVector.field = inputField("click a vector or a straight edge"));
        f2->addRow("Distance", myDistance = spin(0, -kLarge, kLarge));
        myDistance->setToolTip("Distance along the vector (its length when picked; negative to "
                               "go backwards)");
        myTabs->addTab(vector, "Vector");

        // Two inputs: the pressed button designates the field receiving the
        // selected point ("From" first, then "To" automatically).
        auto* points = new QWidget;
        auto* f3 = new QFormLayout(points);
        f3->addRow("From", pointRow(myFrom));
        f3->addRow("To", pointRow(myTo));
        myTabs->addTab(points, "Two points");
        setActivePoint(&myFrom);
    } else {
        auto* axis = new QWidget;
        auto* f1 = new QFormLayout(axis);
        f1->addRow("Axis", myAxis.field = inputField("click a vector or a straight edge"));
        f1->addRow("Angle (°)", myAxisAngle = spin(0, -360, 360));
        myTabs->addTab(axis, "Axis");

        auto* typed = new QWidget;
        auto* f2 = new QFormLayout(typed);
        f2->addRow("Point", myAxisPoint.field = inputField("click a point or a vertex"));
        f2->addRow(new QLabel("<i>Direction</i>"));
        f2->addRow("DX", myDirX = spin(0, -kLarge, kLarge));
        f2->addRow("DY", myDirY = spin(0, -kLarge, kLarge));
        f2->addRow("DZ", myDirZ = spin(1, -kLarge, kLarge));
        f2->addRow("Angle (°)", myDirAngle = spin(0, -360, 360));
        myTabs->addTab(typed, "Point + direction");
    }
    connect(myTabs, &QTabWidget::currentChanged, this, [this] {
        emit expectedInputChanged();
        takeSelection();  // the new tab may expect what is already selected
        emit inputsChanged();
        update();
    });

    // Object names: stable handles for scripted tests.
    const std::pair<QWidget*, const char*> names[] = {
        {myDx, "dx"},     {myDy, "dy"},     {myDz, "dz"},     {myDistance, "distance"},
        {myAxisAngle, "axisAngle"},         {myDirX, "dirX"}, {myDirY, "dirY"},
        {myDirZ, "dirZ"}, {myDirAngle, "dirAngle"},           {myVector.field, "vector"},
        {myAxis.field, "axis"},             {myAxisPoint.field, "axisPoint"},
        {myFrom.field, "from"},             {myTo.field, "to"},
    };
    for (const auto& [widget, name] : names)
        if (widget) widget->setObjectName(name);
    myTabs->setObjectName("tabs");

    myStatus = new QLabel;
    myStatus->setWordWrap(true);
    myStatus->setStyleSheet("color: #a03000");
    layout->addWidget(myStatus);

    auto* hint = new QLabel(
        "Inputs are taken from the selection. Changes apply immediately. Clicking elsewhere "
        "ends the operation; Ctrl+Z undoes it.");
    hint->setWordWrap(true);
    hint->setEnabled(false);
    layout->addWidget(hint);
    layout->addStretch();
}

QLineEdit* TransformPanel::inputField(const QString& placeholder) {
    auto* field = new QLineEdit;
    field->setReadOnly(true);
    field->setPlaceholderText(placeholder);
    return field;
}

QWidget* TransformPanel::pointRow(PointInput& input) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    input.button = new QToolButton;
    input.button->setText("◀");
    input.button->setCheckable(true);
    input.button->setToolTip("The next selected point or vertex goes into this field");
    input.field = inputField("click a point or a vertex");
    h->addWidget(input.button);
    h->addWidget(input.field);
    connect(input.button, &QToolButton::clicked, this, [this, &input] {
        setActivePoint(&input);
        if (takeTwoPoints() == Pick::Taken) update();  // a point may already be selected
    });
    return row;
}

void TransformPanel::setActivePoint(PointInput* input) {
    myActivePoint = input;
    myFrom.button->setChecked(input == &myFrom);
    myTo.button->setChecked(input == &myTo);
}

QDoubleSpinBox* TransformPanel::spin(double value, double min, double max, int decimals) {
    auto* s = new QDoubleSpinBox;
    s->setRange(min, max);
    s->setDecimals(decimals);
    s->setValue(value);
    connect(s, &QDoubleSpinBox::valueChanged, this, &TransformPanel::update);
    return s;
}

void TransformPanel::setStatus(const QString& text) {
    myStatus->setText(text);
}

TopAbs_ShapeEnum TransformPanel::expectedInput() const {
    const int tab = myTabs->currentIndex();
    if (myKind == Kind::Translation) {
        if (tab == 1) return TopAbs_EDGE;
        if (tab == 2) return TopAbs_VERTEX;
        return TopAbs_SHAPE;  // components: typed
    }
    return tab == 0 ? TopAbs_EDGE : TopAbs_VERTEX;
}

/// Edge input (axis or vector) from the selection. A different edge than the
/// current one starts a new operation from the current position.
TransformPanel::Pick TransformPanel::takeEdge(EdgeInput& input) {
    TopoDS_Edge edge;
    QString name;
    if (!myPickEdge(edge, name)) return Pick::None;
    if (input.valid && edge.IsSame(input.edge)) return Pick::Same;
    if (BRepAdaptor_Curve(edge).GetType() != GeomAbs_Line) {
        setStatus("The selected edge is not straight.");
        return Pick::Invalid;
    }
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(edge, v1, v2, Standard_True);  // in the edge's orientation
    const gp_Pnt start = BRep_Tool::Pnt(v1), end = BRep_Tool::Pnt(v2);
    if (start.Distance(end) < kSamePoint) {
        setStatus("The selected edge has no length.");
        return Pick::Invalid;
    }
    if (input.valid) emit newOperation();
    input.edge = edge;
    input.start = start;
    input.end = end;
    input.valid = true;
    input.field->setText(name);
    {   // a new operation starts at "no transformation"; a vector moves by its length
        QSignalBlocker b1(myAxisAngle), b2(myDistance);
        if (myAxisAngle) myAxisAngle->setValue(0);
        if (myDistance) myDistance->setValue(&input == &myVector ? start.Distance(end) : 0);
    }
    setStatus(QString());
    return Pick::Taken;
}

/// Single point input (point of the rotation axis).
TransformPanel::Pick TransformPanel::takePoint(PointInput& input) {
    gp_Pnt point;
    QString name;
    if (!myPickPoint(point, name)) return Pick::None;
    if (input.valid && point.Distance(input.point) < kSamePoint) return Pick::Same;
    if (input.valid) emit newOperation();
    input.point = point;
    input.valid = true;
    input.field->setText(name);
    {
        QSignalBlocker block(myDirAngle);
        if (myDirAngle) myDirAngle->setValue(0);
    }
    setStatus(QString());
    return Pick::Taken;
}

/// Two points: the selected point goes into the designated field ("From",
/// then "To"). Changing a point of a complete pair starts a new operation.
TransformPanel::Pick TransformPanel::takeTwoPoints() {
    gp_Pnt point;
    QString name;
    if (!myPickPoint(point, name)) return Pick::None;
    PointInput& target = *myActivePoint;
    if (target.valid && point.Distance(target.point) < kSamePoint) return Pick::Same;
    if (myFrom.valid && myTo.valid) emit newOperation();
    target.point = point;
    target.valid = true;
    target.field->setText(name);
    if (&target == &myFrom && !myTo.valid) setActivePoint(&myTo);
    setStatus(QString());
    return Pick::Taken;
}

TransformPanel::Pick TransformPanel::takeSelection() {
    const int tab = myTabs->currentIndex();
    Pick pick = Pick::None;
    if (myKind == Kind::Translation) {
        if (tab == 1) pick = takeEdge(myVector);
        if (tab == 2) pick = takeTwoPoints();
    } else {
        pick = tab == 0 ? takeEdge(myAxis) : takePoint(myAxisPoint);
    }
    if (pick == Pick::Taken) {
        emit inputsChanged();
        update();
    }
    return pick;
}

TopoDS_Shape TransformPanel::inputsShape() const {
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    bool any = false;
    auto addEdge = [&](const EdgeInput& in) {
        if (!in.valid) return;
        builder.Add(compound, in.edge);
        any = true;
    };
    auto addPoint = [&](const PointInput& in) {
        if (!in.valid) return;
        builder.Add(compound, BRepBuilderAPI_MakeVertex(in.point).Shape());
        any = true;
    };
    const int tab = myTabs->currentIndex();
    if (myKind == Kind::Translation) {
        if (tab == 1) addEdge(myVector);
        if (tab == 2) {
            addPoint(myFrom);
            addPoint(myTo);
        }
    } else if (tab == 0) {
        addEdge(myAxis);
    } else {
        addPoint(myAxisPoint);
    }
    return any ? TopoDS_Shape(compound) : TopoDS_Shape();
}

void TransformPanel::resetParameters() {
    const QList<QDoubleSpinBox*> values = {myDx, myDy, myDz, myDistance, myAxisAngle, myDirAngle};
    for (QDoubleSpinBox* s : values) {
        if (!s) continue;
        QSignalBlocker block(s);
        s->setValue(0);
    }
    if (myKind == Kind::Translation && myTo.valid) {  // two points: keep "From" only
        myTo.valid = false;
        myTo.field->clear();
        setActivePoint(&myTo);
        emit inputsChanged();
    }
    update();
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
        } else if (tab == 1 && myAxisPoint.valid) {
            const gp_Vec dir(myDirX->value(), myDirY->value(), myDirZ->value());
            if (dir.Magnitude() > 1e-12) {
                const gp_Ax1 axis(myAxisPoint.point, gp_Dir(dir));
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
