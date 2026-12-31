// Toolbar icons drawn pixel by pixel on a 24 x 24 grid (pixel art): crisp at
// 24 pixels and at its multiples (scaled without smoothing).
#pragma once

#include <V3d_TypeOfOrientation.hxx>
#include <QImage>

namespace pixelicons {

constexpr int kSize = 24;

/// Standard view: a cavalier cube receding to the left, the face looked at in
/// blue (opaque when visible, light when hidden); the iso views: their three faces.
QImage view(V3d_TypeOfOrientation orientation);
/// A magnifier; with a blue cube in the glass for the selection.
QImage fit(bool selection);
/// A cyan cavalier cube under the arrow cursor (highlight under cursor).
QImage hover();
/// A black dot in a clockwise circular arrow; reset: the dot under a "no" sign.
QImage rotationCenter(bool reset);
/// Rotation around the point under the cursor, or under the view's center.
QImage rotationMode(int mode);  // 0 automatic, 1 the cursor, 2 the view's center
/// Turning the view by 90 degrees (the scene turns clockwise or counterclockwise).
QImage turnView(bool clockwise);
/// Display toggles: flag = 1 points, 2 edges, 4 faces (an iso square).
QImage displayFlag(int flag);
/// Display presets: 0 wireframe, 1 shading, 2 shading with edges (an iso cube).
QImage displayMode(int mode);
QImage connections();
QImage orientation();
QImage reverseEdges();
QImage boundary();
QImage changeColor();
QImage randomColors();
QImage transparency();
QImage deflection();

/// The other toolbar icons.
enum class Icon {
    SelectVertices, SelectEdges, SelectFaces, SelectSolids, SelectObjects, SelectAdd, SelectRemove, SelectEmpty, CircleSelection,
    NewPoint, NewEdge, NewWire, NewFace, NewShell, NewSolid, NewCompSolid, NewCompound, NewFolder, Filter, FilterEdit, FilterRefresh, FilterReset,
    Duplicate, Projection, Normal, ClosestPoints,
    Circle, Arc, Block, Filling,
    Extrusion, Revolution,
    Translation, Rotation, MoveTo, Mirror, MergeFaces,
    Split, Scale, RemoveSubShapes, Detach, AddSubShapes,
    Distance, Angle, Radius,
    Fuse, Common, Cut,
    Point, Vector, Rectangle, Disk, Box, Cylinder, Sphere, Cone, Torus,
    NewStudy, OpenStudy, Save, Import, Export,
    Synchronize, BatchExport, Sketch, Accept, Reject,
    ConstraintCoincident, ConstraintHorizontal, ConstraintVertical, ConstraintParallel, ConstraintPerpendicular,
    ConstraintTangent, ConstraintEqual, ConstraintDistance, ConstraintHorizontalDistance, ConstraintVerticalDistance,
    ConstraintRadius, ConstraintAngle, ConstraintAnchor, SketchMeasure, SketchAuxiliary, SketchProject, EditSketch, SketchEllipse, SketchSpline, SketchBSpline, SketchRectangle, SketchFace, SaveView, Plane, SelectInContact, BringToFront, Fillet, Chamfer,
    MateConcentric, Mate, Interferences, Explode, Flange, Bend, Unfold, Hollow, Thread, Gear, Curve, Undo, Redo, DragAssembly, TimePlay, TimePause, TimeBackward, TimeReset, JointRigid, JointRevolute, JointSlider, JointCylindrical, JointPlanar, JointBall, Rack, Taper, Holes, Text, MassProps, DraftAnalysis, Ruled, Blend, Deform, FitSurface, ExtendFace, Touch, JointHelical, JointPoint, JointPin, JointSphereCylinder, JointLine, Belt,
    LoftOutlines, MotorRotation, MotorTranslation, GearTooth, Sweep, Rebuild, Match, TrimSurfaces, FaceFillet, Wrap, Flatten, Flow, Deviation, Patch,
};
QImage icon(Icon which);
/// The same, the sketch constraints' and dimensions' part in that color.
QImage icon(Icon which, const QColor& accent);
/// A selection channel button: a rounded square of its color (with its number in
/// pixels, or without: the number is then drawn with a font).
QImage channel(int number, const QColor& color, bool withDigit = true);

/// Scene tree icons, 16 x 16 pixels.
enum class Small { Point, Edge, Wire, Face, Shell, Solid, CompSolid, Compound, Measure, Folder, Eye, Check };
/// `color`: the eye's / check mark's (its state).
QImage small(Small which, const QColor& color = QColor(30, 36, 48));

}  // namespace pixelicons
