#include "Viewer.h"
#include "Log.h"
#include <limits>
#include <gp_Lin.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <set>
#include <TColStd_ListOfInteger.hxx>
#include <TopoDS.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <cmath>
#include <QCursor>
#include <Prs3d_PointAspect.hxx>
#include <Geom_CartesianPoint.hxx>
#include <AIS_Point.hxx>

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

namespace {
const char* typeName(TopAbs_ShapeEnum t) {
    static const char* names[] = {"compound", "compsolid", "solid", "shell", "face", "wire", "edge", "vertex", "shape"};
    return names[int(t)];
}
/// For the log: kind of owner, shape type, a short id of the shape.
QString describe(const Handle(SelectMgr_EntityOwner)& owner) {
    if (owner.IsNull()) return "nothing";
    const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
    if (brep.IsNull() || !brep->HasShape()) return "owner (no shape)";
    return QString("%1%2 #%3")
        .arg(owner->ComesFromDecomposition() ? "sub-shape " : "object ")
        .arg(typeName(brep->Shape().ShapeType()))
        .arg(quintptr(brep->Shape().TShape().get()) % 100000);
}
}  // namespace

Viewer::Viewer(QWidget* parent, Viewer* shared) : QWidget(parent) {
    // The OpenGL view draws directly into a native X11 window.
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NoSystemBackground);
    setMouseTracking(true);  // for pre-selection on hover
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(200, 200);

    if (shared) {  // another camera on the same scene
        myOwnsScene = false;
        myViewer = shared->myViewer;
        myContext = shared->myContext;
        myHoverEnabled = shared->myHoverEnabled;
        createView(myViewer->Driver()->GetDisplayConnection());
        return;
    }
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
        style->SetDisplayMode(PartPresentation::kHighlightMode);  // wireframe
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
    setSelectedEdgeWidth(2.5);
    createView(display);
}

Viewer::~Viewer() {
    clearOverlay();
    if (!myZoneCircle.IsNull()) myContext->Remove(myZoneCircle, Standard_False);
    if (!myCenterMarker.IsNull()) myContext->Remove(myCenterMarker, Standard_False);
    if (!myOwnsScene && !myView.IsNull()) myView->Remove();
}

void Viewer::onlyHere(const Handle(AIS_InteractiveObject)& object) {
    for (V3d_ListOfViewIterator it = myViewer->DefinedViewIterator(); it.More(); it.Next())
        if (it.Value() != myView) myContext->SetViewAffinity(object, it.Value(), Standard_False);
}

void Viewer::createView(const Handle(Aspect_DisplayConnection)& display) {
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
    if (mode == kEmptyMode) return;  // nothing drawn
    if (mode != kHighlightMode) {
        AIS_ColoredShape::Compute(manager, prs, mode);
        return;
    }
    // The wireframe, edges styled like the display (shared edges dashed or
    // not), one pixel wider: a selected edge shows even over an identical edge
    // drawn in front of it.
    auto wider = [](const Handle(Prs3d_LineAspect)& a) {
        Handle(Prs3d_LineAspect) w = new Prs3d_LineAspect(a->Aspect()->Color(), a->Aspect()->Type(),
                                                          a->Aspect()->Width() + 1.0);
        w->Aspect()->SetLinePattern(a->Aspect()->LinePattern());
        return w;
    };
    const Handle(Prs3d_LineAspect) wire = myDrawer->WireAspect(), free = myDrawer->FreeBoundaryAspect(),
                                   shared = myDrawer->UnFreeBoundaryAspect();
    myDrawer->SetWireAspect(wider(wire));
    myDrawer->SetFreeBoundaryAspect(wider(free));
    myDrawer->SetUnFreeBoundaryAspect(wider(shared));
    AIS_Shape::Compute(manager, prs, AIS_WireFrame);
    myDrawer->SetWireAspect(wire);
    myDrawer->SetFreeBoundaryAspect(free);
    myDrawer->SetUnFreeBoundaryAspect(shared);
}

QPoint Viewer::toPixels(const QPointF& p) const {
    const double r = devicePixelRatioF();
    return QPoint(int(p.x() * r), int(p.y() * r));
}

void Viewer::setSelectedEdgeWidth(double width) {
    // Selected sub-shape edges: seen even over an identical edge drawn in front.
    const Handle(Prs3d_Drawer)& style = myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected);
    const Quantity_Color color = style->Color();
    style->SetWireAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
    style->SetLineAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
    style->SetFreeBoundaryAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
    style->SetUnFreeBoundaryAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
}

void Viewer::setHighlightColors(const Quantity_Color& hover, const Quantity_Color& selected,
                                const Quantity_Color& subSelected) {
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Dynamic)->SetColor(hover);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalDynamic)->SetColor(hover);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Selected)->SetColor(selected);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected)->SetColor(subSelected);
    myView->Redraw();
}

void Viewer::fitAll() {
    // Twice: screen-size texts (measures) take their size from the current zoom.
    myView->FitAll(0.1, false);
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

void Viewer::beginRotation(const QPoint& pixels, bool inPlane) {
    myRotInPlane = inPlane;
    myRotLast = pixels;
    if (myRotationStyle == RotationStyle::GravityPoint && !myUserCenter) {
        myView->StartRotation(pixels.x(), pixels.y(), inPlane ? kAlwaysInPlane : 0.0);
        return;
    }
    myRotCenter = rotationCenter();
}

void Viewer::rotateTo(const QPoint& pixels) {
    if (myRotationStyle == RotationStyle::GravityPoint && !myUserCenter) {
        myView->Rotation(pixels.x(), pixels.y());
        return;
    }
    const QPoint last = myRotLast;
    myRotLast = pixels;
    if (pixels == last) return;
    if (myRotInPlane) {
        // The scene turns in the screen plane by the angle the cursor turns
        // around the view's center (the zone is centered there too).
        Standard_Integer w = 0, h = 0;
        myView->Window()->Size(w, h);
        const double cx = w / 2.0, cy = h / 2.0;
        const double a0 = std::atan2(last.y() - cy, last.x() - cx);
        const double a1 = std::atan2(pixels.y() - cy, pixels.x() - cx);
        double da = a1 - a0;
        if (da > M_PI) da -= 2 * M_PI;
        if (da < -M_PI) da += 2 * M_PI;
        moveCamera(0, 1.0, 0, 0, -da, myRotCenter, std::nullopt);  // the scene follows the cursor
        return;
    }
    // 200 degrees for a move across the whole view (like VTK's trackball camera).
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    const double yaw = -(pixels.x() - last.x()) * (200.0 * M_PI / 180.0) / std::max(1, w);
    const double pitch = (pixels.y() - last.y()) * (200.0 * M_PI / 180.0) / std::max(1, h);
    moveCamera(0, 1.0, yaw, pitch, 0, myRotCenter, std::nullopt);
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
        onlyHere(myZoneCircle);
        myContext->SetZLayer(myZoneCircle, Graphic3d_ZLayerId_TopOSD);
    }
    myView->Redraw();
}

void Viewer::startPickingRotationCenter() {
    myPickingCenter = true;
    setCursor(Qt::CrossCursor);
    emit message("Click where the rotation center goes.");
}

void Viewer::resetRotationCenter() {
    myPickingCenter = false;
    unsetCursor();
    myUserCenter.reset();
    showCenterMarker();
    emit rotationCenterChanged();
}

/// A thin black "+" at the user's rotation center, always on top (if wanted).
void Viewer::showCenterMarker() {
    if (!myCenterMarker.IsNull()) {
        myContext->Remove(myCenterMarker, Standard_False);
        myCenterMarker.Nullify();
    }
    if (myUserCenter && myShowCenter) {
        Handle(AIS_Point) marker = new AIS_Point(new Geom_CartesianPoint(*myUserCenter));
        marker->SetMarker(Aspect_TOM_PLUS);
        marker->SetColor(Quantity_NOC_BLACK);
        marker->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_PLUS, Quantity_NOC_BLACK, 5.0));
        marker->SetInfiniteState(true);  // not part of "fit all" nor of the scene's center
        myContext->Display(marker, 0, -1, Standard_False);  // not selectable
        onlyHere(marker);
        myContext->SetZLayer(marker, Graphic3d_ZLayerId_Topmost);
        myCenterMarker = marker;
    }
    myView->Redraw();
}

gp_Pnt Viewer::rotationCenter() const {
    if (myUserCenter) return *myUserCenter;
    if (myRotationStyle == RotationStyle::GravityPoint) return myView->GravityPoint();
    // The center of what is displayed (infinite objects, like the origin axes,
    // left out): stable, whatever the camera does.
    const Bnd_Box box = myView->View()->MinMaxValues();
    if (box.IsVoid()) return myView->Camera()->Center();
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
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
    dlog::write("mouse", QString("press button %1%2%3 at %4,%5 (physical %6,%7, scale %8) probe %9 circle %10 scheme %11")
                             .arg(int(e->button()))
                             .arg(myShiftAtPress ? " +Shift" : "")
                             .arg(ctrl ? " +Ctrl" : "")
                             .arg(e->position().x()).arg(e->position().y())
                             .arg(p.x()).arg(p.y())
                             .arg(devicePixelRatioF())
                             .arg(myProbe).arg(myCircleMode).arg(int(myScheme)));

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
    if (myCircleMode) {
        if (e->button() == Qt::RightButton) {  // leaves the mode
            setCircleSelection(false);
            return;
        }
        if (e->button() == Qt::LeftButton && !ctrl) {
            myMode = Mode::CirclePaint;
            myCircleScheme = myShiftAtPress ? AIS_SelectionScheme_Remove : AIS_SelectionScheme_Add;
            myCircleChanged = false;
            setOccluders(true);
            paintCircle(p);
            return;
        }
        // Middle (pan), Ctrl + buttons (zoom, pan, rotate): as usual below.
    }
    if (myPickingCenter) {
        myPickingCenter = false;
        unsetCursor();
        if (e->button() == Qt::LeftButton) {
            // A ray from the cursor: the nearest visible object hit.
            const Handle(StdSelect_ViewerSelector3d)& selector = myContext->MainSelector();
            selector->Pick(p.x(), p.y(), myView);
            if (selector->NbPicked() > 0) {
                myUserCenter = selector->PickedPoint(1);
                showCenterMarker();
                emit message("Rotation center set.");
            } else {
                emit message("Nothing there: the rotation center is unchanged.");
            }
        }
        emit rotationCenterChanged();
        myMode = Mode::None;
        return;
    }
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
            // Ctrl: a zoom when dragged, a path selection when clicked.
            myMode = ctrl ? Mode::PendingCtrlClick : Mode::PendingClick;
            // On a dimension: a drag moves its label (a click still selects it).
            myDraggedDimension.Nullify();
            if (!ctrl) {
                myContext->MoveTo(p.x(), p.y(), myView, Standard_False);
                if (myContext->HasDetected())
                    myDraggedDimension = Handle(PrsDim_Dimension)::DownCast(myContext->DetectedInteractive());
                // That detection must not show a pre-selection when hover is off.
                if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
            }
            break;
        case Qt::MiddleButton:
            myMode = Mode::Pan;
            break;
        case Qt::RightButton:
            if (ctrl) {
                myMode = Mode::Rotate;
                beginRotation(p, inScreenPlaneRotationZone(e->position().toPoint()));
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

    if (myMode == Mode::PendingClick && !myDraggedDimension.IsNull() &&
        (p - myPressPos).manhattanLength() > kDragThreshold)
        myMode = Mode::DragLabel;
    if (myMode == Mode::DragLabel) {
        gp_Pnt position;
        if (labelPosition(p, position)) {
            myDraggedDimension->SetTextPosition(position);
            myContext->Redisplay(myDraggedDimension, Standard_True);
        }
        myLastPos = p;
        return;
    }
    if (myMode == Mode::PendingCtrlClick && (p - myPressPos).manhattanLength() > kDragThreshold) {
        myMode = Mode::Zoom;
        myLastPos = myPressPos;  // the zoom starts where the button was pressed
    }
    if (myMode == Mode::PendingClick &&
        (p - myPressPos).manhattanLength() > kDragThreshold) {
        // The press becomes a rotation, started at the press position.
        myMode = Mode::Rotate;
        const double r = devicePixelRatioF();
        const QPoint pressWidget(int(myPressPos.x() / r), int(myPressPos.y() / r));
        beginRotation(myPressPos, inScreenPlaneRotationZone(pressWidget));
        setRotationZoneVisible(true);
    }

    if (myMode == Mode::CirclePaint) {
        paintCircle(p);
        myLastPos = p;
        return;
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
            rotateTo(p);
            break;
        case Mode::Pan:
            myView->Pan(p.x() - myLastPos.x(), myLastPos.y() - p.y());
            break;
        case Mode::Zoom:
            myView->Zoom(myLastPos.x(), myLastPos.y(), p.x(), p.y());
            break;
        case Mode::None:
            if (myProbe) {
                gp_Pnt point;
                const bool found = probeAt(p, point);
                emit pointProbed(found, point);
                break;
            }
            if (myCircleMode) {
                showCircle(p);  // no hover: the circle says what would be selected
                break;
            }
            // Pre-selection on hover.
            if (myHoverEnabled) myContext->MoveTo(p.x(), p.y(), myView, Standard_True);
            break;
        case Mode::CirclePaint:
        case Mode::PendingClick:
        case Mode::PendingCtrlClick:
            break;
    }
    myLastPos = p;
}

void Viewer::mouseReleaseEvent(QMouseEvent* e) {
    if (myMode == Mode::CirclePaint && e->button() == Qt::LeftButton) {
        finishCircleStroke();
        return;
    }
    if (myMode == Mode::DragLabel && e->button() == Qt::LeftButton) {
        gp_Pnt position;
        if (labelPosition(toPixels(e->position()), position)) emit labelMoved(myDraggedDimension, position);
        myDraggedDimension.Nullify();
        myContext->ClearDetected(Standard_False);  // no stale hover highlight at the old place
        myContext->UpdateCurrentViewer();
        myMode = Mode::None;
        return;
    }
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
    if (myMode == Mode::PendingCtrlClick && e->button() == Qt::LeftButton) {
        myMode = Mode::None;
        myContext->MoveTo(myPressPos.x(), myPressPos.y(), myView, Standard_False);
        const Handle(SelectMgr_EntityOwner) owner = myContext->HasDetected() ? myContext->DetectedOwner()
                                                                            : Handle(SelectMgr_EntityOwner)();
        if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
        if (!owner.IsNull()) emit pathClicked(owner);
        return;
    }
    if (myMode == Mode::PendingClick && e->button() == Qt::LeftButton && myProbe) {
        myMode = Mode::None;
        gp_Pnt point;
        const bool found = probeAt(myPressPos, point, true);
        dlog::write("probe", found ? QString("click: point %1, %2, %3").arg(point.X()).arg(point.Y()).arg(point.Z())
                                   : QString("click: nothing"));
        emit pointClicked(found, point);
        return;
    }
    if (myMode == Mode::PendingClick && e->button() == Qt::LeftButton) {
        myContext->MoveTo(myPressPos.x(), myPressPos.y(), myView, Standard_False);
        myLastScheme = clickScheme();
        {
            // What the click finds (the first detected) and what else is under it.
            QStringList all;
            for (int i = 1; i <= myContext->MainSelector()->NbPicked() && i <= 6; ++i)
                all << describe(myContext->MainSelector()->Picked(i));
            dlog::write("click", QString("at %1,%2 scheme %3: detected %4; picked: %5")
                                     .arg(myPressPos.x()).arg(myPressPos.y()).arg(int(myLastScheme))
                                     .arg(myContext->HasDetected() ? describe(myContext->DetectedOwner()) : QString("nothing"))
                                     .arg(all.join(", ")));
        }
        myContext->SelectDetected(myLastScheme);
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
    const QPoint p = toPixels(e->position());
    if (myCircleMode && !(e->modifiers() & Qt::ControlModifier)) {  // the circle's radius
        const double notches = e->angleDelta().y() / 120.0;
        myCircleRadius = std::clamp(myCircleRadius * std::pow(1.15, notches), 3.0, 5000.0);
        showCircle(p);
        return;
    }
    if (myCameraLocked) return;
    // One wheel notch = 120 -> about 20% zoom, centered on the cursor.
    const int d = int(e->angleDelta().y() / 12);
    if (d == 0) return;
    myView->StartZoomAtPoint(p.x(), p.y());
    myView->ZoomAtPoint(0, 0, d, d);
}

void Viewer::leaveEvent(QEvent* e) {
    if (myCircleMode && myMode != Mode::CirclePaint) {  // no circle left behind
        clearOverlay();
        myView->Redraw();
    }
    QWidget::leaveEvent(e);
}

void Viewer::setCircleSelection(bool on) {
    if (on == myCircleMode) return;
    if (!on && myMode == Mode::CirclePaint) finishCircleStroke();
    myCircleMode = on;
    clearOverlay();
    if (on) {
        myContext->ClearDetected(Standard_False);
        setCursor(Qt::CrossCursor);
        const QPoint cursor = mapFromGlobal(QCursor::pos());
        if (rect().contains(cursor)) showCircle(toPixels(cursor));
    } else {
        unsetCursor();
    }
    myView->Redraw();
    emit circleSelectionChanged(on);
}

namespace {
std::vector<QPoint> circlePoints(const QPoint& c, double r, int n) {
    std::vector<QPoint> points;
    for (int i = 0; i <= n; ++i) {
        const double a = 2 * M_PI * i / n;
        points.emplace_back(c.x() + int(std::lround(r * std::cos(a))), c.y() + int(std::lround(r * std::sin(a))));
    }
    return points;
}
}  // namespace

void Viewer::showCircle(const QPoint& center) {
    clearOverlay();
    addOverlay(circlePoints(center, myCircleRadius, 48), Quantity_NOC_WHITE, false);
    myView->Redraw();
}


void Viewer::setPointProbe(bool on, double snapPixels) {
    mySnapPixels = snapPixels;
    if (on == myProbe) return;
    myProbe = on;
    dlog::write("probe", on ? "on" : QString("off (modes added for it, removed: %1)").arg(myProbeModes.size()));
    if (!on) {
        for (const auto& [obj, mode] : myProbeModes)
            myContext->SetSelectionModeActive(obj, mode, Standard_False, AIS_SelectionModesConcurrency_Multiple);
        myProbeModes.clear();
        unsetCursor();
        return;
    }
    setCursor(Qt::CrossCursor);
    myContext->ClearDetected(Standard_True);
    ensureProbeModes();
}

/// Vertices, edges and faces of selectable displayed objects pickable (the
/// application may reset selection modes meanwhile: checked at every probe).
void Viewer::ensureProbeModes() {
    AIS_ListOfInteractive shown;
    myContext->DisplayedObjects(shown);
    for (const Handle(AIS_InteractiveObject)& obj : shown) {
        if (Handle(PartPresentation)::DownCast(obj).IsNull()) continue;
        TColStd_ListOfInteger modes;
        myContext->ActivatedModes(obj, modes);
        if (modes.IsEmpty()) continue;  // not selectable (or a preview)
        for (TopAbs_ShapeEnum type : {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE}) {
            const int mode = AIS_Shape::SelectionMode(type);
            if (std::find(modes.begin(), modes.end(), mode) != modes.end()) continue;
            myContext->SetSelectionModeActive(obj, mode, Standard_True, AIS_SelectionModesConcurrency_Multiple);
            if (std::find(myProbeModes.begin(), myProbeModes.end(), std::make_pair(obj, mode)) == myProbeModes.end())
                myProbeModes.emplace_back(obj, mode);
        }
    }
}

bool Viewer::probeAt(const QPoint& pixel, gp_Pnt& point, bool verbose) {
    ensureProbeModes();
    const Handle(StdSelect_ViewerSelector3d)& selector = myContext->MainSelector();
    auto shapeOf = [](const Handle(SelectMgr_EntityOwner)& owner, TopAbs_ShapeEnum& type) {
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (brep.IsNull() || !brep->HasShape()) return TopoDS_Shape();
        type = brep->Shape().ShapeType();
        return owner->HasLocation() ? brep->Shape().Moved(owner->Location()) : brep->Shape();
    };
    // The first face under the cursor (exact ray).
    bool onFace = false;
    double faceDepth = std::numeric_limits<double>::infinity();
    selector->Pick(pixel.x(), pixel.y(), myView);
    for (int i = 1; i <= selector->NbPicked(); ++i) {
        TopAbs_ShapeEnum type = TopAbs_SHAPE;
        shapeOf(selector->Picked(i), type);
        if (type != TopAbs_FACE) continue;
        point = selector->PickedPoint(i);
        faceDepth = selector->PickedData(i).Depth;
        onFace = true;
        break;
    }
    if (verbose)
        dlog::write("probe", onFace ? QString("at %1,%2: face %3 (of %4 picked) point %5, %6, %7 depth %8")
                                          .arg(pixel.x()).arg(pixel.y()).arg(describe(selector->Picked(1)))
                                          .arg(selector->NbPicked()).arg(point.X()).arg(point.Y()).arg(point.Z()).arg(faceDepth)
                                    : QString("at %1,%2: no face (%3 picked)").arg(pixel.x()).arg(pixel.y()).arg(selector->NbPicked()));
    // Vertices / edges within the snap distance, not behind that face: the
    // nearest on screen (vertices first when as near).
    Standard_Real ox, oy, oz, dx, dy, dz;
    myView->ConvertWithProj(pixel.x(), pixel.y(), ox, oy, oz, dx, dy, dz);
    const gp_Lin ray(gp_Pnt(ox, oy, oz), gp_Dir(dx, dy, dz));
    const double depthTolerance = myView->Convert(int(std::ceil(mySnapPixels)) + 2);
    const int tolerance = selector->PixelTolerance();
    selector->SetPixelTolerance(int(std::ceil(mySnapPixels)));
    selector->Pick(pixel.x(), pixel.y(), myView);
    selector->SetPixelTolerance(tolerance);
    double best = std::numeric_limits<double>::infinity();
    bool bestIsVertex = false;
    gp_Pnt snapped;
    for (int i = 1; i <= selector->NbPicked(); ++i) {
        TopAbs_ShapeEnum type = TopAbs_SHAPE;
        const TopoDS_Shape s = shapeOf(selector->Picked(i), type);
        if (type != TopAbs_VERTEX && type != TopAbs_EDGE) continue;
        if (selector->PickedData(i).Depth > faceDepth + depthTolerance) {  // hidden by the face
            if (verbose) dlog::write("probe", QString("  %1: hidden (depth %2)").arg(describe(selector->Picked(i))).arg(selector->PickedData(i).Depth));
            continue;
        }
        gp_Pnt candidate;
        if (type == TopAbs_VERTEX) {
            candidate = BRep_Tool::Pnt(TopoDS::Vertex(s));
        } else {  // the point of the edge nearest to the cursor's ray
            const double far = 100 * myView->Convert(4000);  // well beyond what is in view
            BRepExtrema_DistShapeShape closest(
                s, BRepBuilderAPI_MakeEdge(ray.Location().Translated(gp_Vec(ray.Direction()) * -far),
                                           ray.Location().Translated(gp_Vec(ray.Direction()) * far)).Edge());
            if (!closest.IsDone() || closest.NbSolution() == 0) continue;
            candidate = closest.PointOnShape1(1);
        }
        Standard_Integer x, y;
        myView->Convert(candidate.X(), candidate.Y(), candidate.Z(), x, y);
        const double d = std::hypot(x - pixel.x(), y - pixel.y());
        if (verbose)
            dlog::write("probe", QString("  %1: %2 px away at %3, %4, %5%6").arg(describe(selector->Picked(i))).arg(d)
                                     .arg(candidate.X()).arg(candidate.Y()).arg(candidate.Z())
                                     .arg(d > mySnapPixels ? " (too far)" : ""));
        if (d > mySnapPixels) continue;
        const bool vertex = type == TopAbs_VERTEX;
        if (d < best - 0.5 || (vertex && !bestIsVertex && d <= best + 0.5)) {
            best = d;
            bestIsVertex = vertex;
            snapped = candidate;
        }
    }
    if (std::isfinite(best)) {
        point = snapped;
        return true;
    }
    return onFace;
}

void Viewer::setOccluders(bool on) {
    const int faceMode = AIS_Shape::SelectionMode(TopAbs_FACE);
    if (!on) {
        for (const auto& obj : myOccluders)
            myContext->SetSelectionModeActive(obj, faceMode, Standard_False, AIS_SelectionModesConcurrency_Multiple);
        myOccluders.clear();
        return;
    }
    AIS_ListOfInteractive shown;
    myContext->DisplayedObjects(shown);
    for (const Handle(AIS_InteractiveObject)& obj : shown) {
        if (Handle(PartPresentation)::DownCast(obj).IsNull() || obj->DisplayMode() != AIS_Shaded) continue;
        TColStd_ListOfInteger modes;
        myContext->ActivatedModes(obj, modes);
        if (std::find(modes.begin(), modes.end(), faceMode) != modes.end()) continue;  // faces already pickable
        myContext->SetSelectionModeActive(obj, faceMode, Standard_True, AIS_SelectionModesConcurrency_Multiple);
        myOccluders.push_back(obj);
    }
}

/// What the circle touches (inside or crossing it) and can be seen there is
/// added / removed: something hidden behind a face is left alone.
void Viewer::paintCircle(const QPoint& center) {
    const std::vector<QPoint> ring = circlePoints(center, myCircleRadius, 24);
    TColgp_Array1OfPnt2d points(1, 24);
    for (int i = 0; i < 24; ++i) points.SetValue(i + 1, gp_Pnt2d(ring[i].x(), ring[i].y()));
    const Handle(StdSelect_ViewerSelector3d)& selector = myContext->MainSelector();
    auto occluderOnly = [&](const Handle(SelectMgr_EntityOwner)& owner) {
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (brep.IsNull() || !brep->HasShape() || brep->Shape().ShapeType() != TopAbs_FACE) return false;
        const auto obj = Handle(AIS_InteractiveObject)::DownCast(owner->Selectable());
        return std::find(myOccluders.begin(), myOccluders.end(), obj) != myOccluders.end();
    };
    // Candidates: inside or crossing the circle.
    std::vector<Handle(SelectMgr_EntityOwner)> candidates;
    selector->AllowOverlapDetection(Standard_True);
    selector->Pick(points, myView);
    selector->AllowOverlapDetection(Standard_False);
    for (int i = 1; i <= selector->NbPicked(); ++i) {
        const Handle(SelectMgr_EntityOwner) owner = selector->Picked(i);
        if (owner.IsNull() || occluderOnly(owner)) continue;
        const bool selected = owner->IsSelected();
        if (myCircleScheme == AIS_SelectionScheme_Remove ? selected : !selected) candidates.push_back(owner);
    }
    // Visible: the first thing picked at a pixel inside the circle.
    const double r2 = myCircleRadius * myCircleRadius;
    auto inside = [&](double x, double y) {
        return (x - center.x()) * (x - center.x()) + (y - center.y()) * (y - center.y()) <= r2;
    };
    auto topAt = [&](int x, int y) {
        selector->Pick(x, y, myView);
        return selector->NbPicked() > 0 ? selector->Picked(1) : Handle(SelectMgr_EntityOwner)();
    };
    std::set<SelectMgr_EntityOwner*> onTop;  // faces, solids, objects: a grid of pixels
    bool gridDone = false;
    std::vector<Handle(SelectMgr_EntityOwner)> visible;
    for (const auto& owner : candidates) {
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        const TopAbs_ShapeEnum type =
            !brep.IsNull() && brep->HasShape() && owner->ComesFromDecomposition() ? brep->Shape().ShapeType()
                                                                                : TopAbs_SHAPE;
        if (type == TopAbs_VERTEX || type == TopAbs_EDGE) {
            // Points of it inside the circle: visible if first at one of them.
            std::vector<gp_Pnt> samples;
            const gp_Trsf where = owner->Location().Transformation();
            if (type == TopAbs_VERTEX) {
                samples.push_back(BRep_Tool::Pnt(TopoDS::Vertex(brep->Shape())).Transformed(where));
            } else {
                try {
                    BRepAdaptor_Curve c(TopoDS::Edge(brep->Shape()));
                    for (int k = 1; k < 24; ++k)
                        samples.push_back(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 24.0)
                                              .Transformed(where));
                } catch (const Standard_Failure&) {
                }
            }
            for (const gp_Pnt& s : samples) {
                Standard_Integer x, y;
                myView->Convert(s.X(), s.Y(), s.Z(), x, y);
                if (!inside(x, y)) continue;
                if (topAt(x, y) == owner) {
                    visible.push_back(owner);
                    break;
                }
            }
            continue;
        }
        if (!gridDone) {
            gridDone = true;
            const int step = std::max(3, int(myCircleRadius / 10));
            const int r = int(myCircleRadius);
            for (int dy = -r; dy <= r; dy += step)
                for (int dx = -r; dx <= r; dx += step)
                    if (dx * dx + dy * dy <= r * r)
                        if (const auto top = topAt(center.x() + dx, center.y() + dy); !top.IsNull())
                            onTop.insert(top.get());
        }
        if (onTop.count(owner.get())) visible.push_back(owner);
    }
    for (const auto& owner : visible) myContext->AddOrRemoveSelected(owner, Standard_False);
    if (!visible.empty()) myCircleChanged = true;
    clearOverlay();
    addOverlay(circlePoints(center, myCircleRadius, 48), Quantity_NOC_WHITE, false);
    myContext->UpdateCurrentViewer();
}

void Viewer::addToSelection(const std::vector<Handle(SelectMgr_EntityOwner)>& owners) {
    for (const auto& owner : owners)
        if (!owner->IsSelected()) myContext->AddOrRemoveSelected(owner, Standard_False);
    myContext->UpdateCurrentViewer();
    myLastScheme = AIS_SelectionScheme_Add;
    emit selectionChanged();
}

void Viewer::finishCircleStroke() {
    myMode = Mode::None;
    setOccluders(false);
    if (!myCircleChanged) return;
    myLastScheme = myCircleScheme;  // adding / removing: hidden selected things stay
    emit selectionChanged();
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
    onlyHere(ais);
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
    if ((a - c).manhattanLength() < 4) {  // a right click: the context menu
        myView->Redraw();
        // On something not selected: it becomes the selection (like in the tree).
        myContext->MoveTo(a.x(), a.y(), myView, Standard_False);
        if (myContext->HasDetected() && !myContext->DetectedOwner()->IsSelected()) {
            myLastScheme = AIS_SelectionScheme_Replace;
            myContext->SelectDetected(AIS_SelectionScheme_Replace);
            if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
            myContext->UpdateCurrentViewer();
            emit selectionChanged();
        } else if (!myHoverEnabled) {
            myContext->ClearDetected(Standard_True);
        }
        const double r = devicePixelRatioF();
        emit contextMenuRequested(mapToGlobal(QPoint(int(a.x() / r), int(a.y() / r))));
        return;
    }
    if (std::abs(a.x() - c.x()) < 3 || std::abs(a.y() - c.y()) < 3) {  // no box drawn
        myView->Redraw();
        return;
    }
    myContext->MainSelector()->AllowOverlapDetection(Standard_False);  // entirely inside
    myLastScheme = clickScheme();
    myContext->SelectRectangle(Graphic3d_Vec2i(std::min(a.x(), c.x()), std::min(a.y(), c.y())),
                               Graphic3d_Vec2i(std::max(a.x(), c.x()), std::max(a.y(), c.y())),
                               myView, clickScheme());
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
    myLastScheme = myScheme;
    myContext->SelectPolygon(points, myView, myScheme);  // Shift draws the polygon: no toggle
    myContext->MainSelector()->AllowOverlapDetection(Standard_False);
    myContext->UpdateCurrentViewer();
    emit selectionChanged();
}

/// Where the cursor points, at the depth of the dragged dimension's label.
bool Viewer::labelPosition(const QPoint& pixel, gp_Pnt& position) const {
    if (myDraggedDimension.IsNull()) return false;
    Standard_Real x, y, z, vx, vy, vz;
    myView->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, vx, vy, vz);
    // On the plane facing the camera through the label (works from any view).
    const gp_Pln plane(myDraggedDimension->GetTextPosition(), myView->Camera()->Direction());
    const gp_Vec ray(vx, vy, vz);
    const gp_Vec normal(plane.Axis().Direction());
    const double denom = ray.Dot(normal);
    if (std::abs(denom) < 1e-12) return false;  // plane seen edge-on
    const gp_Pnt origin(x, y, z);
    const double t = gp_Vec(origin, plane.Location()).Dot(normal) / denom;
    position = origin.Translated(ray * t);
    return true;
}
