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
#include <Prs3d_LineAspect.hxx>
#include <SelectMgr_ViewerSelector.hxx>
#include <StdSelect_ViewerSelector3d.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <QJsonArray>
#include <QKeyEvent>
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
        style->SetDisplayMode(PartPresentation::kHighlightMode);  // wireframe, solid edges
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

void PartPresentation::Compute(const Handle(PrsMgr_PresentationManager)& manager,
                               const Handle(Prs3d_Presentation)& prs, const Standard_Integer mode) {
    if (mode != kHighlightMode) {
        AIS_Shape::Compute(manager, prs, mode);
        return;
    }
    // The wireframe, with shared edges drawn solid like the others.
    const Handle(Prs3d_LineAspect) shared = myDrawer->UnFreeBoundaryAspect();
    myDrawer->SetUnFreeBoundaryAspect(myDrawer->FreeBoundaryAspect());
    AIS_Shape::Compute(manager, prs, AIS_WireFrame);
    myDrawer->SetUnFreeBoundaryAspect(shared);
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

    if (myMode == Mode::PolygonSelect) {
        if (e->button() == Qt::LeftButton) {  // fixes the next vertex, if valid
            const QPoint& last = myPolygon.back();
            if ((p - last).manhattanLength() < 3) return;
            if (crossesChain(last, p, myPolygon)) {
                emit message("The selection polygon cannot cross itself.");
                return;
            }
            myPolygon.push_back(p);
            updateSelectionOverlay();
        }
        return;
    }
    if (myMode == Mode::BoxSelect) return;
    // Right button (no Ctrl): box, or polygon with Shift. Also during keyboard
    // navigation (it does not move the camera).
    if (e->button() == Qt::RightButton && !ctrl) {
        myMode = myShiftAtPress ? Mode::PolygonSelect : Mode::BoxSelect;
        myPolygon = {p};
        myContext->ClearDetected(Standard_False);
        updateSelectionOverlay();
        return;
    }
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
        case Mode::BoxSelect:
        case Mode::PolygonSelect:
            myLastPos = p;
            // Releasing Shift ends the polygon (the key may go to another widget).
            if (myMode == Mode::PolygonSelect && !(e->modifiers() & Qt::ShiftModifier))
                finishPolygonSelection();
            else
                updateSelectionOverlay();
            return;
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
    if (e->button() == Qt::RightButton && myMode == Mode::BoxSelect) {
        myLastPos = toPixels(e->position());
        finishBoxSelection();
        return;
    }
    if (e->button() == Qt::RightButton && myMode == Mode::PolygonSelect) {
        myLastPos = toPixels(e->position());
        finishPolygonSelection();
        return;
    }
    if (myMode == Mode::BoxSelect || myMode == Mode::PolygonSelect) return;  // left click in a polygon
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

void Viewer::keyReleaseEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Shift && myMode == Mode::PolygonSelect) {
        finishPolygonSelection();
        return;
    }
    QWidget::keyReleaseEvent(e);
}

// ---------------------------------------------------------------------------
// Box and polygon selection
// ---------------------------------------------------------------------------

namespace {

/// Orientation of the triangle a, b, c (> 0: counterclockwise in pixel space).
long long cross(const QPoint& a, const QPoint& b, const QPoint& c) {
    return (long long)(b.x() - a.x()) * (c.y() - a.y()) - (long long)(b.y() - a.y()) * (c.x() - a.x());
}

bool onSegment(const QPoint& a, const QPoint& b, const QPoint& p) {
    return std::min(a.x(), b.x()) <= p.x() && p.x() <= std::max(a.x(), b.x()) &&
           std::min(a.y(), b.y()) <= p.y() && p.y() <= std::max(a.y(), b.y());
}

/// Segments a-b and c-d intersect (touching included).
bool segmentsIntersect(const QPoint& a, const QPoint& b, const QPoint& c, const QPoint& d) {
    const long long d1 = cross(c, d, a), d2 = cross(c, d, b), d3 = cross(a, b, c), d4 = cross(a, b, d);
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0)))
        return true;
    return (d1 == 0 && onSegment(c, d, a)) || (d2 == 0 && onSegment(c, d, b)) ||
           (d3 == 0 && onSegment(a, b, c)) || (d4 == 0 && onSegment(a, b, d));
}

}  // namespace

bool Viewer::crossesChain(const QPoint& a, const QPoint& b, const std::vector<QPoint>& chain) {
    for (size_t i = 0; i + 1 < chain.size(); ++i) {
        const QPoint& c = chain[i];
        const QPoint& d = chain[i + 1];
        // Edges sharing an end point only meet there (unless they fold back).
        const bool shared = c == a || c == b || d == a || d == b;
        if (shared) {
            const QPoint common = (c == a || c == b) ? c : d;
            const QPoint other1 = common == a ? b : a, other2 = common == c ? d : c;
            // Folding back onto the same line: overlapping edges.
            if (cross(common, other1, other2) == 0 &&
                (long long)(other1.x() - common.x()) * (other2.x() - common.x()) +
                        (long long)(other1.y() - common.y()) * (other2.y() - common.y()) > 0)
                return true;
            continue;
        }
        if (segmentsIntersect(a, b, c, d)) return true;
    }
    return false;
}

bool Viewer::isSimplePolygon(const std::vector<QPoint>& polygon) {
    const size_t n = polygon.size();
    if (n < 3) return false;
    for (size_t i = 0; i < n; ++i) {
        const QPoint& a = polygon[i];
        const QPoint& b = polygon[(i + 1) % n];
        if (a == b) return false;
        for (size_t j = i + 1; j < n; ++j) {
            const QPoint& c = polygon[j];
            const QPoint& d = polygon[(j + 1) % n];
            if (crossesChain(a, b, {c, d})) return false;
        }
    }
    return true;
}

void Viewer::clearOverlay() {
    for (const auto& ais : myOverlay) myContext->Remove(ais, Standard_False);
    myOverlay.clear();
}

/// A polyline in physical pixels (from the top left corner), drawn on top of
/// the view.
void Viewer::addOverlay(const std::vector<QPoint>& points, Quantity_NameOfColor color, bool dashed) {
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    BRepBuilderAPI_MakePolygon poly;
    for (const QPoint& p : points) poly.Add(gp_Pnt(p.x(), h - p.y(), 0));  // overlay: y goes up
    if (!poly.IsDone()) return;  // fewer than two distinct points
    Handle(AIS_Shape) ais = new AIS_Shape(poly.Shape());
    ais->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_LEFT_LOWER));
    ais->SetColor(color);
    ais->SetWidth(1.5);
    if (dashed) {
        ais->Attributes()->SetWireAspect(new Prs3d_LineAspect(color, Aspect_TOL_DASH, 1.5));
    }
    myContext->Display(ais, AIS_WireFrame, -1, Standard_False);  // not selectable
    myContext->SetZLayer(ais, Graphic3d_ZLayerId_TopOSD);
    myOverlay.push_back(ais);
}

void Viewer::updateSelectionOverlay() {
    clearOverlay();
    const QPoint c = myLastPos;
    if (myMode == Mode::BoxSelect) {
        const QPoint a = myPolygon.front();
        addOverlay({a, QPoint(c.x(), a.y()), c, QPoint(a.x(), c.y()), a}, Quantity_NOC_WHITE, false);
    } else if (myMode == Mode::PolygonSelect) {
        const QPoint& last = myPolygon.back();
        addOverlay(myPolygon, Quantity_NOC_WHITE, false);
        // The current segment, red when it crosses the polygon (no vertex there).
        addOverlay({last, c}, crossesChain(last, c, myPolygon) ? Quantity_NOC_RED : Quantity_NOC_WHITE,
                   false);
        if (myPolygon.size() >= 2) addOverlay({c, myPolygon.front()}, Quantity_NOC_GRAY60, true);
    }
    myView->Redraw();
}

void Viewer::finishBoxSelection() {
    myMode = Mode::None;
    clearOverlay();
    const QPoint a = myPolygon.front(), c = myLastPos;
    myPolygon.clear();
    if (std::abs(a.x() - c.x()) < 3 || std::abs(a.y() - c.y()) < 3) {  // no box drawn
        myView->Redraw();
        return;
    }
    myContext->MainSelector()->AllowOverlapDetection(Standard_False);  // entirely inside
    myContext->SelectRectangle(Graphic3d_Vec2i(std::min(a.x(), c.x()), std::min(a.y(), c.y())),
                               Graphic3d_Vec2i(std::max(a.x(), c.x()), std::max(a.y(), c.y())),
                               myView, AIS_SelectionScheme_Replace);
    myContext->UpdateCurrentViewer();
    emit selectionChanged();
}

/// Closes the polygon (with the cursor position as the last vertex if the
/// result does not cross itself, otherwise without it) and selects what is
/// inside or touches it.
void Viewer::finishPolygonSelection() {
    myMode = Mode::None;
    clearOverlay();
    std::vector<QPoint> polygon = myPolygon;
    myPolygon.clear();
    if ((myLastPos - polygon.back()).manhattanLength() >= 3) {
        std::vector<QPoint> withCursor = polygon;
        withCursor.push_back(myLastPos);
        if (isSimplePolygon(withCursor)) polygon = withCursor;
    }
    if (!isSimplePolygon(polygon)) {
        if (polygon.size() >= 3) emit message("The selection polygon crosses itself: nothing selected.");
        myView->Redraw();
        return;
    }
    TColgp_Array1OfPnt2d points(1, int(polygon.size()));
    for (size_t i = 0; i < polygon.size(); ++i)
        points.SetValue(int(i) + 1, gp_Pnt2d(polygon[i].x(), polygon[i].y()));
    myContext->MainSelector()->AllowOverlapDetection(Standard_True);  // touching counts
    myContext->SelectPolygon(points, myView, AIS_SelectionScheme_Replace);
    myContext->MainSelector()->AllowOverlapDetection(Standard_False);
    myContext->UpdateCurrentViewer();
    emit selectionChanged();
}
