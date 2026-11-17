// Qt widget hosting the OpenCascade 3D view, with Salome-like navigation.
#pragma once

#include <AIS_InteractiveContext.hxx>
#include <Bnd_Box.hxx>
#include <V3d_View.hxx>
#include <V3d_Viewer.hxx>
#include <QJsonObject>
#include <QWidget>

class Viewer : public QWidget {
    Q_OBJECT
public:
    explicit Viewer(QWidget* parent = nullptr);

    const Handle(AIS_InteractiveContext)& context() const { return myContext; }
    const Handle(V3d_View)& view() const { return myView; }

    void fitAll();
    /// Frames the given box (with a margin).
    void fitBox(const Bnd_Box& box);
    void setStandardView(V3d_TypeOfOrientation orientation);
    /// Enables/disables highlighting of the object under the cursor.
    void setHoverEnabled(bool enabled);

    /// Camera position/orientation/zoom, for saving in a study.
    QJsonObject cameraState() const;
    void setCameraState(const QJsonObject& state);

    // OpenGL renders straight into the native window: Qt must not paint this widget.
    QPaintEngine* paintEngine() const override { return nullptr; }

signals:
    /// Emitted when the selection changes after a click in the 3D view.
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    enum class Mode { None, PendingClick, Rotate, Pan, Zoom };

    QPoint toPixels(const QPointF& p) const;

    Handle(V3d_Viewer) myViewer;
    Handle(V3d_View) myView;
    Handle(AIS_InteractiveContext) myContext;

    Mode myMode = Mode::None;
    QPoint myPressPos;  // position where the button was pressed (physical pixels)
    QPoint myLastPos;   // last known cursor position
    bool myShiftAtPress = false;
    bool myHoverEnabled = true;
};
