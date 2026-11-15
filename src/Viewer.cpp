#include "Viewer.h"

#include <AIS_Trihedron.hxx>
#include <Aspect_DisplayConnection.hxx>
#include <Geom_Axis2Placement.hxx>
#include <Graphic3d_Camera.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <Prs3d_Drawer.hxx>
#include <Xw_Window.hxx>
#include <QJsonArray>
#include <QMouseEvent>
#include <QWheelEvent>

namespace {
// Salome-style rotation: if the drag starts farther than 45% of the half view
// size from the view center, the view rotates around the viewing axis (in the
// screen plane). This is the value used by Salome.
constexpr double kZRotationThreshold = 0.45;
// Distance (pixels) beyond which a press turns into a drag.
constexpr int kDragThreshold = 4;
}  // namespace

Viewer::Viewer(QWidget* parent) : QWidget(parent) {
    // The OpenGL view draws directly into a native X11 window.
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NoSystemBackground);
    setMouseTracking(true);  // for pre-selection on hover
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(200, 200);

    Handle(Aspect_DisplayConnection) display = new Aspect_DisplayConnection();
    Handle(OpenGl_GraphicDriver) driver = new OpenGl_GraphicDriver(display, false);

    myViewer = new V3d_Viewer(driver);
    myViewer->SetDefaultLights();
    myViewer->SetLightOn();

    myContext = new AIS_InteractiveContext(myViewer);
    myContext->SetDisplayMode(AIS_Shaded, false);
    // Hover (dynamic) and selection highlight colors.
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Dynamic)->SetColor(Quantity_NOC_CYAN1);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Dynamic)->SetDisplayMode(AIS_Shaded);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Selected)->SetColor(Quantity_NOC_ORANGE);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Selected)->SetDisplayMode(AIS_Shaded);

    myView = myViewer->CreateView();
    Handle(Xw_Window) window = new Xw_Window(display, (Aspect_Drawable)winId());
    myView->SetWindow(window);
    if (!window->IsMapped()) window->Map();

    myView->SetBgGradientColors(Quantity_Color(0.62, 0.68, 0.76, Quantity_TOC_sRGB),
                                Quantity_Color(0.93, 0.94, 0.96, Quantity_TOC_sRGB),
                                Aspect_GradientFillMethod_Vertical, false);
    // Small orientation trihedron in the lower-left corner.
    myView->TriedronDisplay(Aspect_TOTP_LEFT_LOWER, Quantity_NOC_BLACK, 0.1, V3d_ZBUFFER);

    // Reference axes at the origin: X red, Y green, Z blue (not selectable).
    Handle(AIS_Trihedron) axes = new AIS_Trihedron(new Geom_Axis2Placement(gp::XOY()));
    axes->SetDatumDisplayMode(Prs3d_DM_Shaded);
    axes->SetSize(100.0);
    const std::pair<Prs3d_DatumParts, Quantity_NameOfColor> colors[] = {
        {Prs3d_DatumParts_XAxis, Quantity_NOC_RED},  {Prs3d_DatumParts_XArrow, Quantity_NOC_RED},
        {Prs3d_DatumParts_YAxis, Quantity_NOC_GREEN}, {Prs3d_DatumParts_YArrow, Quantity_NOC_GREEN},
        {Prs3d_DatumParts_ZAxis, Quantity_NOC_BLUE1}, {Prs3d_DatumParts_ZArrow, Quantity_NOC_BLUE1},
    };
    for (const auto& [part, color] : colors) axes->SetDatumPartColor(part, color);
    axes->SetDatumPartColor(Prs3d_DatumParts_Origin, Quantity_NOC_GRAY40);
    axes->SetTextColor(Quantity_NOC_BLACK);
    myContext->Display(axes, Standard_False);
    myContext->Deactivate(axes);

    setStandardView(V3d_XposYnegZpos);
}

QPoint Viewer::toPixels(const QPointF& p) const {
    const double r = devicePixelRatioF();
    return QPoint(int(p.x() * r), int(p.y() * r));
}

void Viewer::fitAll() {
    myView->FitAll(0.1, false);
    myView->ZFitAll();
    myView->Redraw();
}

void Viewer::setStandardView(V3d_TypeOfOrientation orientation) {
    myView->SetProj(orientation);
    fitAll();
}

void Viewer::setHoverEnabled(bool enabled) {
    myHoverEnabled = enabled;
    if (!enabled) myContext->ClearDetected(Standard_True);  // remove current hover highlight
}

namespace {
QJsonArray toArray(const gp_XYZ& v) {
    return QJsonArray{v.X(), v.Y(), v.Z()};
}
bool fromArray(const QJsonValue& value, gp_XYZ& v) {
    const QJsonArray a = value.toArray();
    if (a.size() != 3) return false;
    v.SetCoord(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
    return true;
}
}  // namespace

QJsonObject Viewer::cameraState() const {
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    QJsonObject s;
    s["eye"] = toArray(cam->Eye().XYZ());
    s["center"] = toArray(cam->Center().XYZ());
    s["up"] = toArray(cam->Up().XYZ());
    s["scale"] = cam->Scale();
    s["projection"] = cam->IsOrthographic() ? "orthographic" : "perspective";
    return s;
}

void Viewer::setCameraState(const QJsonObject& s) {
    gp_XYZ eye, center, up;
    if (!fromArray(s["eye"], eye) || !fromArray(s["center"], center) || !fromArray(s["up"], up) ||
        s["scale"].toDouble() <= 0 || (eye - center).Modulus() < 1e-12 || up.Modulus() < 1e-12)
        return;
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    cam->SetProjectionType(s["projection"].toString() == "perspective"
                               ? Graphic3d_Camera::Projection_Perspective
                               : Graphic3d_Camera::Projection_Orthographic);
    cam->SetEyeAndCenter(gp_Pnt(eye), gp_Pnt(center));
    cam->SetUp(gp_Dir(up));
    cam->SetScale(s["scale"].toDouble());
    myView->ZFitAll();
    myView->Redraw();
}

void Viewer::paintEvent(QPaintEvent*) {
    myView->Redraw();
}

void Viewer::resizeEvent(QResizeEvent*) {
    myView->MustBeResized();
}

// ---------------------------------------------------------------------------
// Mouse
//   Left click        : select (Shift+click: toggle)
//   Left drag         : rotate (around the viewing axis when started far from the center)
//   Middle drag       : pan            Wheel : zoom towards the cursor
//   Salome shortcuts  : Ctrl+Left = zoom, Ctrl+Middle = pan, Ctrl+Right = rotate
// ---------------------------------------------------------------------------

void Viewer::mousePressEvent(QMouseEvent* e) {
    const QPoint p = toPixels(e->position());
    myPressPos = myLastPos = p;
    myShiftAtPress = e->modifiers() & Qt::ShiftModifier;
    const bool ctrl = e->modifiers() & Qt::ControlModifier;

    switch (e->button()) {
        case Qt::LeftButton:
            myMode = ctrl ? Mode::Zoom : Mode::PendingClick;
            break;
        case Qt::MiddleButton:
            myMode = Mode::Pan;
            break;
        case Qt::RightButton:
            if (ctrl) {
                myMode = Mode::Rotate;
                myView->StartRotation(p.x(), p.y(), kZRotationThreshold);
            }
            break;
        default:
            break;
    }
}

void Viewer::mouseMoveEvent(QMouseEvent* e) {
    const QPoint p = toPixels(e->position());

    if (myMode == Mode::PendingClick &&
        (p - myPressPos).manhattanLength() > kDragThreshold) {
        // The press becomes a rotation, started at the press position.
        myMode = Mode::Rotate;
        myView->StartRotation(myPressPos.x(), myPressPos.y(), kZRotationThreshold);
    }

    switch (myMode) {
        case Mode::Rotate:
            myView->Rotation(p.x(), p.y());
            break;
        case Mode::Pan:
            myView->Pan(p.x() - myLastPos.x(), myLastPos.y() - p.y());
            break;
        case Mode::Zoom:
            myView->Zoom(myLastPos.x(), myLastPos.y(), p.x(), p.y());
            break;
        case Mode::None:
            // Pre-selection on hover.
            if (myHoverEnabled) myContext->MoveTo(p.x(), p.y(), myView, Standard_True);
            break;
        case Mode::PendingClick:
            break;
    }
    myLastPos = p;
}

void Viewer::mouseReleaseEvent(QMouseEvent* e) {
    if (myMode == Mode::PendingClick && e->button() == Qt::LeftButton) {
        myContext->MoveTo(myPressPos.x(), myPressPos.y(), myView, Standard_False);
        myContext->SelectDetected(myShiftAtPress ? AIS_SelectionScheme_XOR
                                                 : AIS_SelectionScheme_Replace);
        // Without hover, do not leave the clicked object pre-highlighted.
        if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
        myContext->UpdateCurrentViewer();
        emit selectionChanged();
    }
    if (e->buttons() == Qt::NoButton) myMode = Mode::None;
}

void Viewer::wheelEvent(QWheelEvent* e) {
    const QPoint p = toPixels(e->position());
    // One wheel notch = 120 -> about 20% zoom, centered on the cursor.
    const int d = int(e->angleDelta().y() / 12);
    if (d == 0) return;
    myView->StartZoomAtPoint(p.x(), p.y());
    myView->ZoomAtPoint(0, 0, d, d);
}
