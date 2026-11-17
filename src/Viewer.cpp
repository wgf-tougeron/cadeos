#include "Viewer.h"

#include <Aspect_DisplayConnection.hxx>
#include <Aspect_Window.hxx>
#include <Graphic3d_Camera.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <Graphic3d_TransformPers.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Circ.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_IsoAspect.hxx>
#include <Xw_Window.hxx>
#include <QJsonArray>
#include <QMouseEvent>
#include <QWheelEvent>

namespace {
// Salome-style rotation: a drag started far from the view center rotates
// around the viewing axis (in the screen plane). The zone is a circle (radius:
// myRotationZoneRatio, a preference, 0.45 like Salome); OpenCascade's own rule
// is a square, so the decision is made here and forced through
// StartRotation(): threshold 0 = never, tiny = always.
constexpr double kAlwaysInPlane = 1e-9;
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
    // Easier to pick thin lines and points.
    myContext->SetPixelTolerance(3);
    // Hover (dynamic) and selection highlight colors.
    // No isolines in wireframe (Salome GEOM default): wireframe shows the B-Rep edges only.
    myContext->DefaultDrawer()->SetUIsoAspect(
        new Prs3d_IsoAspect(Quantity_NOC_GRAY70, Aspect_TOL_SOLID, 1.0, 0));
    myContext->DefaultDrawer()->SetVIsoAspect(
        new Prs3d_IsoAspect(Quantity_NOC_GRAY70, Aspect_TOL_SOLID, 1.0, 0));

    // Salome-like highlighting: the edges (wireframe presentation) are drawn on top
    // of the object, cyan for hover (pre-selection) and white for selection, even
    // when the object does not normally show its edges. Faces keep their color.
    // The "Top" layer keeps depth testing, so hidden edges stay hidden.
    const std::pair<Prs3d_TypeOfHighlight, Quantity_NameOfColor> highlights[] = {
        {Prs3d_TypeOfHighlight_Dynamic, Quantity_NOC_CYAN1},
        {Prs3d_TypeOfHighlight_Selected, Quantity_NOC_WHITE},
    };
    for (const auto& [type, color] : highlights) {
        const Handle(Prs3d_Drawer)& style = myContext->HighlightStyle(type);
        style->SetColor(color);
        style->SetDisplayMode(AIS_WireFrame);
        style->SetZLayer(Graphic3d_ZLayerId_Top);
    }
    // Sub-shapes (vertices, edges, faces, solids): same colors, faces filled.
    const std::pair<Prs3d_TypeOfHighlight, Quantity_NameOfColor> localHighlights[] = {
        {Prs3d_TypeOfHighlight_LocalDynamic, Quantity_NOC_CYAN1},
        {Prs3d_TypeOfHighlight_LocalSelected, Quantity_NOC_WHITE},
    };
    for (const auto& [type, color] : localHighlights) {
        const Handle(Prs3d_Drawer)& style = myContext->HighlightStyle(type);
        style->SetColor(color);
        style->SetDisplayMode(AIS_Shaded);
        style->SetZLayer(Graphic3d_ZLayerId_Top);
    }

    myView = myViewer->CreateView();
    Handle(Xw_Window) window = new Xw_Window(display, (Aspect_Drawable)winId());
    myView->SetWindow(window);
    if (!window->IsMapped()) window->Map();

    // Salome's default background (light blue to blue).
    Quantity_Color top, bottom;
    Quantity_Color::ColorFromHex("#cddbff", top);
    Quantity_Color::ColorFromHex("#698fff", bottom);
    myView->SetBgGradientColors(top, bottom,
                                Aspect_GradientFillMethod_Vertical, false);
    // Small orientation trihedron in the lower-left corner.
    myView->TriedronDisplay(Aspect_TOTP_LEFT_LOWER, Quantity_NOC_BLACK, 0.1, V3d_ZBUFFER);


    setStandardView(V3d_XnegYnegZpos);
}

QPoint Viewer::toPixels(const QPointF& p) const {
    const double r = devicePixelRatioF();
    return QPoint(int(p.x() * r), int(p.y() * r));
}

void Viewer::fitAll() {
    myView->FitAll(0.1, false);
    // Empty scene: show a default area around the origin.
    if (myView->View()->MinMaxValues().IsVoid()) myView->SetSize(400.0);
    myView->ZFitAll();
    myView->Redraw();
}

void Viewer::fitBox(const Bnd_Box& box) {
    if (box.IsVoid()) return;
    Bnd_Box framed = box;
    // A point or a flat box cannot be framed as is: give it some extent.
    double x0, y0, z0, x1, y1, z1;
    framed.Get(x0, y0, z0, x1, y1, z1);
    const double size = std::max({x1 - x0, y1 - y0, z1 - z0});
    if (size < 1e-6) framed.Enlarge(10.0);
    myView->FitAll(framed, 0.1, false);
    myView->ZFitAll();
    myView->Redraw();
}

void Viewer::moveCamera(double rightPixels, double zoomFactor, double orbitAngle,
                        double pitchAngle, double rollAngle, const gp_Pnt& orbitCenter,
                        const std::optional<QPoint>& zoomAnchor) {
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    if (rightPixels != 0) {
        Standard_Integer w = 0, h = 0;
        myView->Window()->Size(w, h);
        const double unitsPerPixel = cam->Scale() / std::max(1, h);  // orthographic view height
        const gp_Vec right = gp_Vec(cam->Direction()).Crossed(gp_Vec(cam->Up()));
        const gp_Vec move = right.Normalized() * (rightPixels * unitsPerPixel);
        cam->SetEyeAndCenter(cam->Eye().Translated(move), cam->Center().Translated(move));
    }
    if (zoomFactor != 1.0) {
        if (zoomAnchor) {
            // The point under the anchor stays under it: compare its position
            // before and after the zoom, and shift the camera by the difference.
            const QPoint p = toPixels(*zoomAnchor);
            Standard_Real x0, y0, z0, x1, y1, z1;
            myView->Convert(p.x(), p.y(), x0, y0, z0);
            cam->SetScale(cam->Scale() / zoomFactor);
            myView->Convert(p.x(), p.y(), x1, y1, z1);
            const gp_Vec shift(x0 - x1, y0 - y1, z0 - z1);
            cam->SetEyeAndCenter(cam->Eye().Translated(shift), cam->Center().Translated(shift));
        } else {
            cam->SetScale(cam->Scale() / zoomFactor);
        }
    }
    if (orbitAngle != 0) {
        gp_Trsf rotation;
        // The scene turns the opposite way to the camera.
        rotation.SetRotation(gp_Ax1(orbitCenter, cam->Up()), orbitAngle);
        cam->Transform(rotation);
    }
    if (pitchAngle != 0) {
        // Around the screen's horizontal axis (direction x up): a negative
        // angle tilts the view direction down, i.e. the camera goes up.
        const gp_Dir right = cam->Direction().Crossed(cam->Up());
        gp_Trsf rotation;
        rotation.SetRotation(gp_Ax1(orbitCenter, right), -pitchAngle);
        cam->Transform(rotation);
    }
    if (rollAngle != 0) {
        // Around the viewing axis: seen from the camera, a positive angle turns
        // its up vector clockwise.
        gp_Trsf rotation;
        rotation.SetRotation(gp_Ax1(orbitCenter, cam->Direction()), rollAngle);
        cam->Transform(rotation);
    }
    myView->ZFitAll();
    myView->Redraw();
}

double Viewer::rotationZoneRadius() const {
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    return myRotationZoneRatio * (w + h) / 2.0;
}

bool Viewer::inScreenPlaneRotationZone(const QPoint& position) const {
    const QPoint p = toPixels(position);
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    const double dx = std::abs(p.x() - w / 2.0), dy = std::abs(p.y() - h / 2.0);
    const double r = rotationZoneRadius();
    return myRotationZoneSquare ? (dx > r || dy > r) : std::hypot(dx, dy) > r;
}

void Viewer::setRotationZoneRatio(double ratio) {
    myRotationZoneRatio = std::clamp(ratio, 0.05, 2.0);
}

void Viewer::setRotationZoneVisible(bool visible) {
    if (!myZoneCircle.IsNull()) {
        myContext->Remove(myZoneCircle, Standard_False);
        myZoneCircle.Nullify();
    }
    if (visible && myShowRotationZone) {
        // A circle or a square in screen pixels, centered on the view (2D overlay).
        const double r = rotationZoneRadius();
        TopoDS_Shape outline;
        if (myRotationZoneSquare) {
            BRepBuilderAPI_MakePolygon square(gp_Pnt(-r, -r, 0), gp_Pnt(r, -r, 0), gp_Pnt(r, r, 0),
                                              gp_Pnt(-r, r, 0), Standard_True);
            outline = square.Shape();
        } else {
            outline = BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(gp::Origin(), gp::DZ()), r)).Shape();
        }
        myZoneCircle = new AIS_Shape(outline);
        myZoneCircle->SetTransformPersistence(
            new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_CENTER));
        myZoneCircle->SetColor(Quantity_NOC_GRAY50);
        myZoneCircle->SetWidth(1.5);
        myContext->Display(myZoneCircle, AIS_WireFrame, -1, Standard_False);  // not selectable
        myContext->SetZLayer(myZoneCircle, Graphic3d_ZLayerId_TopOSD);
    }
    myView->Redraw();
}

gp_Pnt Viewer::rotationCenter() const {
    return myView->GravityPoint();
}

void Viewer::setCameraLocked(bool locked) {
    myCameraLocked = locked;
    if (locked && myMode != Mode::None && myMode != Mode::PendingClick) {
        if (myMode == Mode::Rotate) setRotationZoneVisible(false);
        myMode = Mode::None;
    }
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

    if (myCameraLocked) {  // keyboard navigation: clicks still select
        myMode = e->button() == Qt::LeftButton && !ctrl ? Mode::PendingClick : Mode::None;
        return;
    }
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
                myView->StartRotation(p.x(), p.y(),
                                      inScreenPlaneRotationZone(e->position().toPoint()) ? kAlwaysInPlane : 0.0);
                setRotationZoneVisible(true);
            }
            break;
        default:
            break;
    }
}

void Viewer::mouseMoveEvent(QMouseEvent* e) {
    const QPoint p = toPixels(e->position());
    if (myCameraLocked && myMode == Mode::PendingClick) {  // no drag-rotation while locked
        myLastPos = p;
        return;
    }

    if (myMode == Mode::PendingClick &&
        (p - myPressPos).manhattanLength() > kDragThreshold) {
        // The press becomes a rotation, started at the press position.
        myMode = Mode::Rotate;
        const double r = devicePixelRatioF();
        const QPoint pressWidget(int(myPressPos.x() / r), int(myPressPos.y() / r));
        myView->StartRotation(myPressPos.x(), myPressPos.y(),
                              inScreenPlaneRotationZone(pressWidget) ? kAlwaysInPlane : 0.0);
        setRotationZoneVisible(true);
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
    if (e->buttons() == Qt::NoButton) {
        if (myMode == Mode::Rotate) setRotationZoneVisible(false);
        myMode = Mode::None;
    }
}

void Viewer::wheelEvent(QWheelEvent* e) {
    if (myCameraLocked) return;
    const QPoint p = toPixels(e->position());
    // One wheel notch = 120 -> about 20% zoom, centered on the cursor.
    const int d = int(e->angleDelta().y() / 12);
    if (d == 0) return;
    myView->StartZoomAtPoint(p.x(), p.y());
    myView->ZoomAtPoint(0, 0, d, d);
}
