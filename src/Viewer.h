// Qt widget hosting the OpenCascade 3D view, with Salome-like navigation.
#pragma once

#include <AIS_InteractiveContext.hxx>
#include <AIS_Shape.hxx>
#include <Bnd_Box.hxx>
#include <V3d_View.hxx>
#include <V3d_Viewer.hxx>
#include <QJsonObject>
#include <QWidget>
#include <optional>

/// Presentation of an object: an AIS_Shape with one more display mode used for
/// highlighting, the wireframe with every edge solid (the wireframe display
/// dashes the edges shared by several faces; a dashed highlight over the black
/// edges of a shaded object would look broken).
class PartPresentation : public AIS_Shape {
public:
    static constexpr int kHighlightMode = 3;
    using AIS_Shape::AIS_Shape;
    Standard_Boolean AcceptDisplayMode(const Standard_Integer mode) const override {
        return mode == kHighlightMode || AIS_Shape::AcceptDisplayMode(mode);
    }

protected:
    void Compute(const Handle(PrsMgr_PresentationManager)& manager,
                 const Handle(Prs3d_Presentation)& prs, const Standard_Integer mode) override;
};

class Viewer : public QWidget {
    Q_OBJECT
public:
    explicit Viewer(QWidget* parent = nullptr);

    const Handle(AIS_InteractiveContext)& context() const { return myContext; }
    const Handle(V3d_View)& view() const { return myView; }

    void fitAll();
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
    /// Enables/disables highlighting of the object under the cursor.
    void setHoverEnabled(bool enabled);

    /// Camera position/orientation/zoom, for saving in a study.
    QJsonObject cameraState() const;
    void setCameraState(const QJsonObject& state);

    // OpenGL renders straight into the native window: Qt must not paint this widget.
    QPaintEngine* paintEngine() const override { return nullptr; }

signals:
    /// Emitted when the selection changes after a click (or a box / polygon) in
    /// the 3D view.
    void selectionChanged();
    /// A short message for the status bar.
    void message(const QString& text);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyReleaseEvent(QKeyEvent*) override;

private:
    enum class Mode { None, PendingClick, Rotate, Pan, Zoom, BoxSelect, PolygonSelect };

    // Box selection (right drag): what is entirely inside, hidden or not.
    // Polygon selection (Shift + right button held; left click: next vertex;
    // releasing either closes it): what is inside or touches it.
    void updateSelectionOverlay();
    void finishBoxSelection();
    void finishPolygonSelection();
    void clearOverlay();
    void addOverlay(const std::vector<QPoint>& points, Quantity_NameOfColor color, bool dashed);
    /// True if the segment a-b crosses an edge of the open chain `chain`
    /// (edges sharing an end point with a-b are not counted).
    static bool crossesChain(const QPoint& a, const QPoint& b, const std::vector<QPoint>& chain);
    static bool isSimplePolygon(const std::vector<QPoint>& polygon);
    std::vector<QPoint> myPolygon;   // fixed vertices (physical pixels)
    std::vector<Handle(AIS_Shape)> myOverlay;

    QPoint toPixels(const QPointF& p) const;

    Handle(V3d_Viewer) myViewer;
    Handle(V3d_View) myView;
    Handle(AIS_InteractiveContext) myContext;

    Mode myMode = Mode::None;
    QPoint myPressPos;  // position where the button was pressed (physical pixels)
    QPoint myLastPos;   // last known cursor position
    bool myShiftAtPress = false;
    bool myHoverEnabled = true;
    bool myCameraLocked = false;
    double myRotationZoneRatio = 0.45;
    bool myShowRotationZone = true;
    bool myRotationZoneSquare = false;  // circle by default
    Handle(AIS_Shape) myZoneCircle;
    double rotationZoneRadius() const;  // in physical pixels
};
