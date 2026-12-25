// Qt widget hosting the OpenCascade 3D view, with Salome-like navigation.
#pragma once

#include <map>

class QTimer;

#include <map>
#include <array>
#include <functional>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <Graphic3d_ClipPlane.hxx>

#include <AIS_InteractiveContext.hxx>
#include <AIS_ColoredShape.hxx>
#include <AIS_Shape.hxx>
#include <PrsDim_Dimension.hxx>
#include <Bnd_Box.hxx>
#include <V3d_View.hxx>
#include <V3d_Viewer.hxx>
#include <QJsonObject>
#include <QWidget>
#include <optional>
#include <unordered_map>
#include <TopoDS_Edge.hxx>

/// The selectable presentation of an object: colors per sub-shape
/// (AIS_ColoredShape), plus two display modes: the highlight (the wireframe,
/// edges styled like the wireframe display: dashed shared edges with
/// Connections on) and an empty one (an object showing neither faces nor
/// edges: nothing drawn, still selectable).
class PartPresentation : public AIS_ColoredShape {
public:
    /// Auxiliary edges (a sketch's references): 8 on, 3 off, 2 on, 3 off; an edge
    /// whose own wire aspect has this pattern stays dashed when highlighted.
    static constexpr uint16_t kAuxiliaryPattern = 0xFF18;
    static constexpr uint16_t kSharedEdgePattern = 0xFFF6;  // Connections: edges shared by several faces
    static constexpr int kHighlightMode = 3;
    static constexpr int kEmptyMode = 4;
    using AIS_ColoredShape::AIS_ColoredShape;
    Standard_Boolean AcceptDisplayMode(const Standard_Integer mode) const override {
        return mode == kHighlightMode || mode == kEmptyMode || AIS_ColoredShape::AcceptDisplayMode(mode);
    }
    /// The shape's box whatever the display mode: shown in the empty mode (the
    /// selection carrier of an object), it must still be picked (OpenCascade
    /// leaves objects with a void box out of the selection).
    void BoundingBox(Bnd_Box& box) override;
    /// The owner of the whole object, even when its selection as a whole was never
    /// computed (an object shown while only sub-shapes are selectable, an inactive
    /// one): selecting it in the tree must highlight it all the same.
    Handle(SelectMgr_EntityOwner) GlobalSelOwner() const override;

protected:
    void Compute(const Handle(PrsMgr_PresentationManager)& manager,
                 const Handle(Prs3d_Presentation)& prs, const Standard_Integer mode) override;
    /// Auxiliary edges get owners highlighting them dashed.
    void ComputeSelection(const Handle(SelectMgr_Selection)& selection, const Standard_Integer mode) override;

private:
    mutable Handle(SelectMgr_EntityOwner) myWholeOwner;  // see GlobalSelOwner
};

class Viewer : public QWidget {
    Q_OBJECT
public:
    /// shared: another view whose scene (objects, selection) this one shows
    /// with its own camera; null: a new scene.
    explicit Viewer(QWidget* parent = nullptr, Viewer* shared = nullptr);
    ~Viewer() override;
    bool hoverEnabled() const { return myHoverEnabled; }
    /// Number of the view (1, 2...): the key of the objects' looks per view.
    int id() const { return myId; }
    void setId(int id) { myId = id; }
    /// Shows an object of the shared scene in this view only (not in the others).
    void showOnlyHere(const Handle(AIS_InteractiveObject)& object) { onlyHere(object); }

    const Handle(AIS_InteractiveContext)& context() const { return myContext; }
    const Handle(V3d_View)& view() const { return myView; }

    void fitAll();
    /// What "fit all" frames (void: everything displayed).
    void setFitAllBox(std::function<Bnd_Box()> box) { myFitAllBox = std::move(box); }
    /// How an object looks in this view, for the point probe: kLookFaces (its faces
    /// shown), kLookOpaque (they hide what is behind), kLookFront (brought to front).
    static constexpr int kLookFaces = 1, kLookOpaque = 2, kLookFront = 4;
    void setProbeLook(std::function<int(const Handle(AIS_InteractiveObject)&, int view)> look) { myProbeLook = std::move(look); }
    /// Frames the given box (with a margin).
    void fitBox(const Bnd_Box& box);

    /// Keyboard navigation, applied together then redrawn once by
    /// moveCamera(): the camera moves right by `rightPixels` (screen pixels,
    /// fractional), zooms by `zoomFactor` (> 1 zooms in) on the view center,
    /// and orbits around `orbitCenter`: by `orbitAngle` (radians, positive: the
    /// camera goes right) around the screen's vertical axis, and by `pitchAngle`
    /// (positive: the camera goes up) around the screen's horizontal axis.
    /// `rollAngle` (positive: the camera rolls clockwise) turns around the
    /// viewing axis through `orbitCenter` (rotation in the screen plane).
    /// The zoom keeps the point under `zoomAnchor` (widget coordinates) in
    /// place, like the wheel; a null anchor zooms on the view center.
    void moveCamera(double rightPixels, double zoomFactor, double orbitAngle, double pitchAngle,
                    double rollAngle, const gp_Pnt& orbitCenter,
                    const std::optional<QPoint>& zoomAnchor = std::nullopt);
    /// True when a rotation started at this position (widget coordinates) turns
    /// in the screen plane: outside the circle (or square, Salome's rule) of
    /// radius (half side) ratio * (w + h) / 2 around the view center.
    bool inScreenPlaneRotationZone(const QPoint& position) const;
    void setRotationZoneRatio(double ratio);
    /// Mouse rotation: around OpenCascade's gravity point (its own algorithm),
    /// or step by step around the center of the visible objects' bounding box
    /// (horizontal moves: around the screen's vertical axis; vertical moves:
    /// around its horizontal axis). The screen-plane zone works with both.
    enum class RotationStyle { GravityPoint, SceneCenter };
    void setRotationStyle(RotationStyle style) { myRotationStyle = style; }
    /// Rotation center chosen by the user: the next left click casts a ray,
    /// the first visible object hit gives the point (a marker shows it). It is
    /// used by both styles (step-by-step rotation around it) until reset.
    void startPickingRotationCenter();
    void resetRotationCenter();
    bool hasUserRotationCenter() const { return myUserCenter.has_value(); }
    bool isPickingRotationCenter() const { return myPickingCenter; }
    enum class CenterMode { Auto, Cursor, ViewCenter };
    void setCenterMode(CenterMode mode);
    CenterMode centerMode() const { return myCenterMode; }
    void dropCenterOutOfView();
    /// Preference: a thin black "+" at the user's rotation center (off by default).
    void setRotationCenterShown(bool shown) {
        myShowCenter = shown;
        showCenterMarker();
    }
    bool rotationCenterShown() const { return myShowCenter; }
    RotationStyle rotationStyle() const { return myRotationStyle; }
    double rotationZoneRatio() const { return myRotationZoneRatio; }
    /// Gray circle showing that zone, displayed during rotations (unless the
    /// preference turns it off).
    void setRotationZoneVisible(bool visible);
    void setRotationZoneShown(bool shown) { myShowRotationZone = shown; }
    void setRotationZoneSquare(bool square) { myRotationZoneSquare = square; }
    bool rotationZoneSquare() const { return myRotationZoneSquare; }
    bool rotationZoneShown() const { return myShowRotationZone; }
    /// Center the mouse rotation turns around (gravity point of the scene).
    gp_Pnt rotationCenter() const;
    /// While locked (keyboard navigation), the mouse does not move the camera;
    /// a mouse rotation / pan / zoom in progress is stopped.
    void setCameraLocked(bool locked);
    void setStandardView(V3d_TypeOfOrientation orientation);
    /// The orientation cube (one for the scene, every view: bottom right), its size in pixels; a click on a face, an
    /// edge or a corner turns the view to look at it.
    void setViewCube(bool on, int size);
    bool makeZVertical();
    /// Frozen: nothing drawn (OpenCascade's view inactive: what is displayed meanwhile is only recorded), then
    /// everything drawn once when thawed. An agent's call (issue 235): one drawing instead of dozens.
    void setFrozen(bool frozen);
    bool animating() const { return myLookTimer && myLookTimer->isActive(); }  // a smooth camera move going on  // turned about the viewing axis: Z straight up on the screen
    void turnView(bool clockwise);
    /// Look at a face (its outward normal `normal`): the camera turns about the rotation center only (no
    /// pan, no zoom), smoothly, to look against the normal; the screen's up becomes the world axis (X, Y or
    /// Z, projected on the face's plane, either way) nearest to the present up: the least turning.
    /// `ups`: the directions the up may take (either way); none: the world's X, Y, Z.
    /// `exactUp`: the first of `ups` is the up, as it is (a sketch: its Y up, its X to the right).
    /// lookAt from the side of the plane the view is on now: the normal or its opposite, whichever turns the least
    /// (seen from below, it stays below).
    void lookAtNearSide(const gp_Dir& normal) {
        lookAt(myView->Camera()->Direction().Dot(normal) > 0 ? normal.Reversed() : normal);
    }
    void lookAt(const gp_Dir& normal, const std::vector<gp_Dir>& ups = {}, bool exactUp = false);
    /// A camera change (a standard view, a fit) made smoothly: the camera goes from where it is to where
    /// `change` puts it in 0.3 s.
    void smoothly(const std::function<void()>& change);
    /// Sketch mode: a box (or a polygon with Shift) drawn from there by the left
    /// button held; given back by sketchRegion.
    void startRegionSelection(const QPoint& from);
    QImage image() const;
    /// The view rendered `width` pixels wide (its proportions kept; 0: its own size).
    QImage image(int width) const;
    enum class ImageBackground { View, White, Transparent };
    QImage image(bool trihedron, ImageBackground background, bool cube = true) const;  // cube: the orientation cube
    void resizeLater();  // the window's new size read again a bit later (X applies it late)
    void setBackground(const Quantity_Color& top, const Quantity_Color& bottom);  // a vertical gradient  // what it shows (an empty image on failure)
    /// Highlight colors: hover, selected objects, selected sub-shapes.
    void setMatteFill(const Handle(Prs3d_Drawer)& style, const Quantity_Color& color);
    void setHighlightColors(const Quantity_Color& hover, const Quantity_Color& selected,
                            const Quantity_Color& subSelected);
    /// Mouse: left drag = box / polygon selection and right drag = rotation
    /// (true), or the other way round (false, Salome-like).
    void setLeftDragSelects(bool on) { myLeftDragSelects = on; }
    /// Zoom the other way (wheel and mouse drag), for every view (preference, issue 138).
    static void setInvertZoom(bool on);
    bool leftDragSelects() const { return myLeftDragSelects; }
    /// Width of selected sub-shape edges (the drawn width + 1).
    void setSelectedEdgeWidth(double width);
    /// Enables/disables highlighting of the object under the cursor.
    void setHoverEnabled(bool enabled);
    /// Antialiasing (multisampling, 4 samples) of this view.
    void setAntialiasing(bool on);
    bool antialiasing() const;
    /// Zebra stripes: black and white bands reflected by every shaded object of this view (continuity at a glance:
    /// a band broken at a seam: G0; bent: G1; its width jumping: G2). `bands`: how many.
    void setZebra(bool on, int bands = 16);
    bool zebra() const { return myZebra; }
    /// Cutting planes (issue 173): what lies behind each plane (against its normal) is cut away; `filled`: the
    /// cut solids closed by flat caps. Empty: none.
    struct Cut {
        gp_Pln plane;
        bool filled = true;
        int hatch = 0;         // the caps: 0 plain, 1 lines, 2 crossed lines
        double spacing = 1;    // between the lines (model units: they follow the zoom)
        double angle = 45;     // of the lines, degrees
    };
    void setCutPlanes(const std::vector<Cut>& cuts);
    int cutPlaneCount() const { return int(myCuts.size()); }
    /// This object never cut (the cutting plane drawn in the preview).
    static void keepUncut(const Handle(PrsMgr_PresentableObject)& object);
    /// What clicks, boxes and polygons do to the selection: Replace (Shift:
    /// toggle), Add or Remove.
    void setSelectionScheme(AIS_SelectionScheme scheme) { myScheme = scheme; }
    AIS_SelectionScheme selectionScheme() const { return myScheme; }
    /// The scheme of the last click / box / circle stroke (Shift in replace
    /// mode: toggle).
    AIS_SelectionScheme lastClickScheme() const { return myLastScheme; }

    /// Circle selection (Blender-like): a circle follows the cursor; left
    /// button held: what it touches is added to the selection, Shift + left:
    /// removed; wheel: radius (Ctrl + wheel: zoom); right click / Esc: leave.
    void setCircleSelection(bool on);
    /// Point probe (New point "On click"): the cursor gives a point (no key:
    /// on the face under it, or in the void the face point nearest to it within
    /// `snapPixels`; Shift: the nearest visible edge point; Ctrl: the nearest
    /// visible vertex); clicks give a point instead of selecting. The
    /// selection (modes, tolerance) is never touched.
    void setPointProbe(bool on, double snapPixels = 10);
    /// Probe again at the cursor (Ctrl / Shift pressed or released).
    void refreshProbe();
    bool pointProbe() const { return myProbe; }
    /// Adds these owners to the selection (as a click adding them would) and
    /// emits selectionChanged().
    void addToSelection(const std::vector<Handle(SelectMgr_EntityOwner)>& owners);
    bool circleSelection() const { return myCircleMode; }

    /// Camera position/orientation/zoom, for saving in a study.
    /// Eye, center, up and scale of the camera (synchronized views compare them).
    std::array<double, 10> cameraKey() const;
    /// Takes the other view's camera (eye, center, up, scale, projection) and redraws.
    void copyCameraFrom(const Viewer& other);
    QJsonObject cameraState() const;
    /// Sketch mode: the left button draws (sketchClicked) instead of selecting;
    /// navigation (wheel, middle, right drag) is unchanged.
    void setSketchMode(bool on) { mySketchMode = on; }
    /// A right click without drag is first offered to this handler (true: taken,
    /// no context menu): an operation in progress is cancelled, like Esc.
    void setRightClickHandler(std::function<bool()> handler) { myRightClickHandler = std::move(handler); }
    bool sketchMode() const { return mySketchMode; }
    /// The line of sight under a pixel (physical pixels); its screen position of a point.
    gp_Lin rayAt(const QPoint& pixel) const;
    QPoint pixelOf(const gp_Pnt& point) const;
    /// Like the point probe, once: with Ctrl the nearest visible vertex, with
    /// Shift the nearest visible edge point, within snapPixels (false: none).
    bool snapAt(const QPoint& pixel, double snapPixels, gp_Pnt& point, int target = -1) {
        mySnapPixels = snapPixels;
        myProbeTarget = target;  // a type (vertex, edge, face) rather than the keys'
        const bool found = probeModelAt(pixel, point);
        myProbeTarget = -1;
        return found;
    }
    /// What the last probe / snap took its point from: the object (its selection
    /// carrier) and the face, edge or vertex (null: nothing, or a point in the void).
    void lastSnap(Handle(AIS_InteractiveObject)& object, TopoDS_Shape& shape) const {
        object = mySnapObject;
        shape = mySnapShape;
    }
    /// Shown but inactive objects under a pixel (physical), nearest first.
    std::vector<Handle(AIS_InteractiveObject)> inactiveAt(const QPoint& pixel);
    /// The last right click (context menu): where, and whether it was on something active.
    QPoint contextPixel() const { return myContextPixel; }
    bool contextHit() const { return myContextHit; }
    /// Objects the probe ignores (those being moved by the mouse).
    void setProbeExcluded(std::vector<const AIS_InteractiveObject*> excluded) { myProbeExcluded = std::move(excluded); }
    /// The camera as saved (cameraState); smooth: moved there smoothly. Returns the key of the camera reached.
    std::array<double, 10> setCameraState(const QJsonObject& state, bool smooth = false);

    // OpenGL renders straight into the native window: Qt must not paint this widget.
    QPaintEngine* paintEngine() const override { return nullptr; }

public:
    void setCornerAxes(bool on);  // the clickable axes in the lower left corner (the scene's, all views)
signals:
    /// A corner axes' element clicked: that origin object ("O", "OX"... "OZX"); add: with Shift.
    void originClicked(const QString& name, bool add);
    /// The user's rotation center was set, reset, or the picking was abandoned.
    void rotationCenterChanged();
    /// Right click (no drag) at that screen position, after selecting what is there.
    void contextMenuRequested(const QPoint& globalPos);
    /// Emitted when the selection changes after a click (or a box / polygon) in
    /// the 3D view.
    void selectionChanged();
    void voidClicked();  // a left click on nothing (after its selectionChanged)
    /// The object under the cursor (hover highlight) changed: null when none.
    void hoveredChanged(const Handle(AIS_InteractiveObject)& object);
    /// A short message for the status bar.
    void message(const QString& text, bool error = false);  // error: said in a window
    /// Ctrl + left click without drag on something (Ctrl + left drag zooms):
    /// what was under the cursor (shortest path selection, see MainWindow).
    void pathClicked(const Handle(SelectMgr_EntityOwner)& owner);
    /// A polygon selection starts (true) or ends (false).
    void polygonSelection(bool active);
    /// Point probe: the point under the cursor (found = false: nothing there).
    void pointProbed(bool found, const gp_Pnt& point);
    /// Point probe: a click (no drag) there.
    void pointClicked(bool found, const gp_Pnt& point);
    /// Circle selection was turned on or off (by the viewer itself too).
    void circleSelectionChanged(bool on);
    /// The label of a dimension (measure) was dragged to a new position.
    void labelMoved(const Handle(AIS_InteractiveObject)& dimension, const gp_Pnt& position);
    /// Sketch mode: the cursor moved / the left button was pressed / a right click
    /// without drag (pixel: physical pixels, as the view's).
    void sketchMoved(const QPoint& pixel);
    void sketchClicked(const QPoint& pixel);
    void sketchRightClicked();
    void sketchReleased(const QPoint& pixel);
    void sketchDoubleClicked(const QPoint& pixel);
    /// A box (its four corners; entirely inside) or a polygon (inside or
    /// touching) drawn in the sketch mode, in physical pixels.
    void sketchRegion(const std::vector<QPoint>& polygon, bool box);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyReleaseEvent(QKeyEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    QTimer* myLookTimer = nullptr;  // lookAt / smoothly: the smooth move
    bool myHoldRedraw = false;      // smoothly: the change computed, not drawn
    void animateCamera(const std::function<void(double)>& step);
    enum class Mode { None, PendingClick, Rotate, Pan, Zoom, BoxSelect, PolygonSelect, DragLabel, CirclePaint, PendingCtrlClick, PendingRightClick };
    bool myLeftDragSelects = true;  // preference: left drag = box / polygon, right drag = rotation
    bool mySketchMode = false;
    std::function<bool()> myRightClickHandler;
    Qt::MouseButton selectButton() const { return myLeftDragSelects ? Qt::LeftButton : Qt::RightButton; }
    /// Polygon: the other button fixes the vertices.
    // The polygon's vertices: a left click (the polygon is drawn with Ctrl + right button held); in the sketch
    // (Shift + left drag) a right click.
    Qt::MouseButton vertexButton() const { return mySketchMode ? Qt::RightButton : Qt::LeftButton; }
    void contextClick(const QPoint& pixel);
    bool myProbe = false;
    double mySnapPixels = 10;
    bool probeAt(const QPoint& pixel, gp_Pnt& point, bool verbose = false);
    bool probeModelAt(const QPoint& pixel, gp_Pnt& point, bool verbose = false);  // on the objects only
    /// Edge polylines for the probe, by TShape (kept alive by the handle).
    std::unordered_map<const void*, std::pair<Handle(Standard_Transient), std::vector<gp_Pnt>>> myProbeCurves;
    const std::vector<gp_Pnt>& probeCurve(const TopoDS_Edge& edge);
    bool myCircleMode = false;
    double myCircleRadius = 40;  // physical pixels
    AIS_SelectionScheme myCircleScheme = AIS_SelectionScheme_Add;  // of the stroke in progress
    bool myCircleChanged = false;  // the stroke selected / deselected something
    void showCircle(const QPoint& center);
    void paintCircle(const QPoint& center);  // selects / deselects under the circle
    void finishCircleStroke();
    /// During a stroke, faces of shaded objects are pickable (mode 4) so that
    /// what they hide is not selected; owners of those added modes are not
    /// candidates.
    void setOccluders(bool on);
    std::vector<Handle(AIS_InteractiveObject)> myOccluders;
    Handle(PrsDim_Dimension) myDraggedDimension;  // a press on a dimension's label: drag it
    bool labelPosition(const QPoint& pixel, gp_Pnt& position) const;

    // Box selection (right drag): what is entirely inside, hidden or not.
    // Polygon selection (Shift + right button held; left click: next vertex;
    // releasing either closes it): what is inside or touches it.
    void updateSelectionOverlay();
    void finishBoxSelection();
    void finishPolygonSelection();
    void clearOverlay();
    void addOverlay(const std::vector<QPoint>& points, Quantity_NameOfColor color, bool dashed);
    /// Shown in this view only (overlays, markers: not in the other views).
    void onlyHere(const Handle(AIS_InteractiveObject)& object);
    bool visibleHere(const Handle(AIS_InteractiveObject)& object) const;
    bool myOwnsScene = true;  // false: a view of another viewer's scene
    int myId = 1;
    /// True if the segment a-b crosses an edge of the open chain `chain`
    /// (edges sharing an end point with a-b are not counted).
    static bool crossesChain(const QPoint& a, const QPoint& b, const std::vector<QPoint>& chain);
    static bool isSimplePolygon(const std::vector<QPoint>& polygon);
    std::vector<QPoint> myPolygon;   // fixed vertices (physical pixels)
    std::vector<Handle(AIS_Shape)> myOverlay;
    std::vector<Handle(AIS_InteractiveObject)> myOverlayClouds;  // checkered outlines (pixels)

    QPoint toPixels(const QPointF& p) const;
    void createView(const Handle(Aspect_DisplayConnection)& display);

    Handle(V3d_Viewer) myViewer;
    Handle(V3d_View) myView;
    std::vector<Handle(Graphic3d_ClipPlane)> myCuts;
    std::vector<std::array<double, 3>> myCutLooks;  // each cut's hatching (kind, spacing, angle)
    Handle(AIS_InteractiveContext) myContext;
    static inline Handle(AIS_InteractiveObject) theViewCube;  // shared by the views (one scene)
    /// The corner axes (lower left): O's sphere, the X / Y / Z arrows, the XY / YZ / ZX squares, shortcuts to the
    /// origin's objects (their names); always pre-selected under the cursor, like the cube.
    static inline std::vector<Handle(AIS_InteractiveObject)> theCornerObjects;
    static inline std::map<const AIS_InteractiveObject*, QString> theCornerNames;
    bool alwaysHovered(const Handle(AIS_InteractiveObject)& object) const;
    QString detectedCornerName() const;  // the corner axes' element detected: "O", "OX"...; empty: none
    bool clickedViewCube();
    bool myPressOnCube = false;  // the left button pressed on the orientation cube       // the detected owner is the cube's: the view turned, true
    void dropViewCubeSelection();  // the cube never stays selected (region selections)

    Mode myMode = Mode::None;
    QPoint myPressPos;  // position where the button was pressed (physical pixels)
    QPoint myLastPos;   // last known cursor position
    bool myShiftAtPress = false;
    bool myHoverEnabled = true;
    bool myZebra = false;
    Handle(AIS_InteractiveObject) myHovered;  // the last one hoveredChanged gave
    void noteHovered();  // hoveredChanged if it changed
    AIS_SelectionScheme myScheme = AIS_SelectionScheme_Replace;
    AIS_SelectionScheme myLastScheme = AIS_SelectionScheme_Replace;
    AIS_SelectionScheme clickScheme() const {
        if (myScheme != AIS_SelectionScheme_Replace) return myScheme;
        return myShiftAtPress ? AIS_SelectionScheme_XOR : AIS_SelectionScheme_Replace;
    }
    /// A box or polygon: Shift adds to the selection (issue 165), like a Shift click.
    AIS_SelectionScheme regionScheme() const {
        if (myScheme != AIS_SelectionScheme_Replace) return myScheme;
        return myShiftAtPress ? AIS_SelectionScheme_Add : AIS_SelectionScheme_Replace;
    }
    bool myCameraLocked = false;
    double myRotationZoneRatio = 0.45;
    RotationStyle myRotationStyle = RotationStyle::GravityPoint;
    std::optional<gp_Pnt> myUserCenter;
    CenterMode myCenterMode = CenterMode::Auto;
    bool myRotAroundGravity = false;  // the rotation going on: OpenCascade's own
    std::function<Bnd_Box()> myFitAllBox;
    std::function<int(const Handle(AIS_InteractiveObject)&, int)> myProbeLook;
    int myProbeTarget = -1;
    QPoint myContextPixel;
    bool myContextHit = false;
    Handle(AIS_InteractiveObject) mySnapObject;  // the last probe's (lastSnap)
    TopoDS_Shape mySnapShape;
    std::vector<const AIS_InteractiveObject*> myProbeExcluded;
    bool myPickingCenter = false;
    bool myShowCenter = false;
    Handle(AIS_InteractiveObject) myCenterMarker;
    void showCenterMarker();
    gp_Pnt myRotCenter;      // SceneCenter: the point the camera turns around
    bool myRotInPlane = false;
    QPoint myRotLast;        // last cursor position (physical pixels)
    void beginRotation(const QPoint& pixels, bool inPlane);
    void rotateTo(const QPoint& pixels);
    bool myShowRotationZone = true;
    bool myRotationZoneSquare = false;  // circle by default
    Handle(AIS_Shape) myZoneCircle;
    double rotationZoneRadius() const;  // in physical pixels
};
