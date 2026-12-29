// MainWindow: sketches: drawing, constraints, projection, the sketch object.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

// ---------------------------------------------------------------------------
// Sketches: elements and geometric constraints
// ---------------------------------------------------------------------------

namespace {
const Quantity_Color kSketchFixedColor(0.0, 0.5, 0.1, Quantity_TOC_RGB);         // fully constrained elements
const Quantity_Color kSketchConstraintColor(0.0, 0.33, 0.1, Quantity_TOC_RGB);   // symbols, driving dimensions
const Quantity_Color kSketchMeasureColor(0.25, 0.3, 0.6, Quantity_TOC_RGB);      // measuring dimensions
/// The symbol shown next to a constrained element.
QString constraintSymbol(sketch::Constraint::Type type) {
    using C = sketch::Constraint::Type;
    switch (type) {
        case C::Coincident: return QString::fromUtf8("⊙");     // ⊙ a point on a curve
        case C::Horizontal: return "H";
        case C::Vertical: return "V";
        case C::Parallel: return QString::fromUtf8("∥");       // ∥
        case C::Perpendicular: return QString::fromUtf8("⊥");  // ⊥
        case C::Tangent: return "T";
        case C::Equal: return "=";
        case C::Anchor: return QString::fromUtf8("\u2693");  // ⚓
        default: return {};  // dimensions are drawn as dimensions
    }
    return {};
}
/// How many references a constraint takes.
int constraintArity(sketch::Constraint::Type type) {
    return sketch::arity(type);
}
QString constraintName(sketch::Constraint::Type type) {
    using C = sketch::Constraint::Type;
    switch (type) {
        case C::Coincident: return "Coincident";
        case C::Horizontal: return "Horizontal";
        case C::Vertical: return "Vertical";
        case C::Parallel: return "Parallel";
        case C::Perpendicular: return "Perpendicular";
        case C::Tangent: return "Tangent";
        case C::Equal: return "Equal";
        case C::Distance: return "Distance";
        case C::HorizontalDistance: return "Horizontal distance";
        case C::VerticalDistance: return "Vertical distance";
        case C::Radius: return "Radius";
        case C::Angle: return "Angle";
        case C::Anchor: return "Anchor";
    }
    return {};
}
QString constraintHint(sketch::Constraint::Type type) {
    using C = sketch::Constraint::Type;
    switch (type) {
        case C::Coincident: return "two points, or a point and a curve";
        case C::Horizontal:
        case C::Vertical: return "a segment";
        case C::Parallel: return "two segments";
        case C::Perpendicular: return "two segments, or a segment and a projected curve";
        case C::Tangent: return "a segment and an arc or circle, two arcs or circles, or one of them and a projected curve";
        case C::Equal: return "two segments, or two arcs or circles";
        case C::Distance: return "a segment, two points, or a point and a segment";
        case C::HorizontalDistance:
        case C::VerticalDistance: return "a segment, or two points";
        case C::Radius: return "an arc or a circle";
        case C::Angle: return "two segments";
        case C::Anchor: return "a point";
    }
    return {};
}
}  // namespace

/// The sketch mode's bar of buttons (it replaces the toolbars while sketching).
void MainWindow::createSketchBar() {
    DLOG_SLOW("MainWindow::createSketchBar");
    mySketchBar = new QToolBar("Sketch", this);
    mySketchBar->setObjectName("SketchToolbar");
    mySketchBar->setIconSize(QSize(myIconSize, myIconSize));
    mySketchBar->setFloatable(false);  // (moved from edge to edge, never a window of its own)
    addToolBar(mySketchBar);
    auto* tools = new QActionGroup(this);
    tools->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);  // none = select and drag
    auto addTool = [&](SketchTool t, const QIcon& icon, const QString& label) {
        QAction* a = mySketchBar->addAction(icon, label);
        a->setCheckable(true);
        tools->addAction(a);
        mySketchToolActs[t] = a;
        connect(a, &QAction::triggered, this, [this, t, a](bool on) { setSketchTool(on ? t : SketchTool::None); });
    };
    addTool(SketchTool::Point, icons::primitive(PrimKind::Point), "Point");
    addTool(SketchTool::Segment, icons::primitive(PrimKind::Edge), "Segment");
    addTool(SketchTool::Arc, icons::arc(), "Arc");
    addTool(SketchTool::Circle, icons::circle(), "Circle");
    addTool(SketchTool::Rectangle, icons::sketchTool(0), "Rectangle");
    addTool(SketchTool::Ellipse, icons::sketchTool(1), "Ellipse");
    addTool(SketchTool::Spline, icons::sketchTool(2), "Spline (through points)");
    addTool(SketchTool::BSpline, icons::sketchTool(3), "B-spline (poles)");
    addTool(SketchTool::Bezier, icons::bezierPath(), "Path (B\u00e9zier: a click makes a corner node, a drag a smooth one)");
    addTool(SketchTool::Node, icons::newNode(), "New node (click a spline or a path; on an end: extended)");
    mySketchMergeAct = mySketchBar->addAction(icons::mergeEdges(), "Merge splines", this, [this] { mergeSelectedSplines(); });
    mySketchMergeAct->setEnabled(false);  // (two splines selected, joined end to end)
    mySketchBar->addSeparator();  // (Auxiliary apart from the drawing tools)
    // Auxiliary: like the constraint tools, it takes the selection (all become
    // references "---- - ----", or all plain again if they all were), then each
    // clicked element changes.
    addTool(SketchTool::Auxiliary, icons::sketchAuxiliary(), "Auxiliary");
    addTool(SketchTool::Project, icons::sketchProject(), "Project");  // (next to Auxiliary: elements from elsewhere)
    mySketchBar->addSeparator();
    using C = sketch::Constraint::Type;
    for (C c : {C::Coincident, C::Horizontal, C::Vertical, C::Parallel, C::Perpendicular, C::Tangent, C::Equal})
        addTool(SketchTool(int(SketchTool::Coincident) + int(c)), icons::sketchConstraint(int(c)), constraintName(c));
    mySketchBar->addSeparator();
    for (C c : {C::Distance, C::HorizontalDistance, C::VerticalDistance, C::Radius, C::Angle})
        addTool(SketchTool(int(SketchTool::Coincident) + int(c)), icons::sketchConstraint(int(c)), constraintName(c));
    mySketchMeasureAct = mySketchBar->addAction(icons::sketchMeasure(), "Measure only");
    mySketchMeasureAct->setCheckable(true);
    // The dimension tools' icons say what they make: green constraints, gray-blue measures.
    connect(mySketchMeasureAct, &QAction::toggled, this, [this](bool measure) {
        for (C c : {C::Distance, C::HorizontalDistance, C::VerticalDistance, C::Radius, C::Angle})
            mySketchToolActs[SketchTool(int(SketchTool::Coincident) + int(c))]->setIcon(icons::sketchConstraint(int(c), measure));
    });
    addTool(SketchTool::Anchor, icons::sketchConstraint(int(C::Anchor)), constraintName(C::Anchor));
    mySketchBar->addSeparator();
    mySketchBar->addAction(icons::sketchFace(), "Face the sketch", this, [this] { faceSketchPlane(); });
    mySketchBar->addSeparator();
    mySketchBar->addAction(icons::accept(), "Finish sketch", this, [this] { finishSketch(true); });
    mySketchBar->addAction(icons::reject(), "Cancel sketch", this, [this] { finishSketch(false); });
    // Short labels by default (the toolbars' label rule: a reminder only); the user's own win (Toolbar labels).
    static const std::map<QString, QString> shortLabels = {
        {"Point", "Point"}, {"Segment", "Seg."}, {"Arc", "Arc"}, {"Circle", "Circle"}, {"Rectangle", "Rect."},
        {"Ellipse", "Ellipse"}, {"Spline (through points)", "Spline"}, {"B-spline (poles)", "B-spl."},
        {"Path (B\u00e9zier: a click makes a corner node, a drag a smooth one)", "Path"},
        {"Project", "Proj."}, {"New node (click a spline or a path; on an end: extended)", "Node"}, {"Auxiliary", "Aux."}, {"Coincident", "Coinc."}, {"Horizontal", "Horiz."},
        {"Vertical", "Vert."}, {"Parallel", "Para."}, {"Perpendicular", "Perp."}, {"Tangent", "Tang."},
        {"Equal", "Equal"}, {"Distance", "Dist."}, {"Horizontal distance", "H dist."},
        {"Vertical distance", "V dist."}, {"Radius", "Radius"}, {"Angle", "Angle"}, {"Measure only", "Meas."},
        {"Anchor", "Anchor"}, {"Face the sketch", "Face"}, {"Finish sketch", "Finish"}, {"Cancel sketch", "Cancel"}};
    for (QAction* a : mySketchBar->actions())
        if (const auto it = shortLabels.find(a->text()); it != shortLabels.end()) a->setProperty("shortLabel", it->second);
    mySketchBar->hide();
}

/// New sketch: its plane chosen first, an origin if wanted (an operation panel: by default the plane OXY of
/// the Origin folder, no origin: the plane's center; a planar face selected before is taken); OK starts drawing.
void MainWindow::startSketch() {
    DLOG_SLOW("MainWindow::startSketch");
    if (mySketching) return;
    startOp(Op::Sketch);
    if (!myOpPanel) return;
    // The default plane: OXY of the Origin folder, if it is still there (no origin: the plane's center).
    for (QTreeWidgetItem* it : partItems()) {
        const Part* part = partOf(it);
        if (!part || !it->parent() || it->parent()->text(kColName) != "Origin") continue;
        if (part->name == "OXY" && myOpPanel->shape("plane").IsNull())
            myOpPanel->setFieldShape("plane", part->shape, part->name);
    }
    myOpPanel->activateField("plane");  // the plane first, even given (not the optional directions)
    applyPanelSelectionMode();
    updateOp();
    updateInputMarker();
}

/// The one selected object if it is a sketch (to edit it again).
Part* MainWindow::selectedSketch() const {
    DLOG_SLOW("MainWindow::selectedSketch");
    const auto parts = selectedObjects();
    if (parts.size() != 1 || parts.front()->kind != PrimKind::Sketch || parts.front()->sketch.isEmpty()) return nullptr;
    return parts.front();
}

/// Edit sketch: the sketch mode on its elements and constraints; the object is
/// hidden meanwhile and changed on Finish (one undo step).
void MainWindow::editSelectedSketch() {
    DLOG_SLOW("MainWindow::editSelectedSketch");
    Part* part = selectedSketch();
    if (!part || mySketching) return;
    finishOperation(false);  // like starting an operation: the one open is cancelled
    sketch::Sketch loaded;
    if (!sketch::fromJson(part->sketch, loaded)) {
        showError("This sketch cannot be read.");
        return;
    }
    // Placed (moved) since: its plane moves with it.
    if (part->placement.Form() != gp_Identity) loaded.plane.Transform(part->placement);
    enterSketch(loaded.plane, part);
    mySketch = loaded;
    sketchChanged();
}

/// The sketch mode, on a plane: the toolbars give way to the sketch's; the
/// active view faces the plane; the left button draws.
void MainWindow::enterSketch(const gp_Ax3& plane, Part* edited) {
    DLOG_SLOW("MainWindow::enterSketch");
    scheduleKeyHints();
    if (mySketching) return;
    finishOperation();
    mySketchEdited = edited;
    if (edited) mySketchInputs = QJsonArray();
    mySketchSnapRefs = QJsonArray();
    clearSelectionNow();
    mySketch = sketch::Sketch();
    mySketch.plane = plane;
    if (!edited) mySketch.planeSource = myPendingPlaneSource;  // (New sketch: where its plane comes from)
    myPendingPlaneSource = QJsonObject();
    mySketchUndo.clear();
    mySketchUndoOrder.clear();
    mySketchRedo.clear();
    mySketchRedoOrder.clear();
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchCursor.reset();
    mySketching = true;
    if (!mySketchBar) createSketchBar();
    mySketchHiddenBars.clear();
    if (myToolTabs) myToolTabs->hide();  // (the sketch's own bar meanwhile)
    for (QToolBar* bar : findChildren<QToolBar*>())
        if (bar->parentWidget() == this && bar != mySketchBar && bar->isVisible()) {
            mySketchHiddenBars.push_back(bar);
            bar->hide();
        }
    // Always at the top, whatever the saved layout made of it (floating, squeezed into a row of hidden bars).
    removeToolBar(mySketchBar);
    addToolBar(Qt::TopToolBarArea, mySketchBar);
    mySketchBar->show();
    // Only the camera stays available: the other commands (and their keys) and
    // the tree wait for the end of the sketch.
    mySketchDisabledActs.clear();
    const std::set<QAction*> kept(mySketchKeptActs.begin(), mySketchKeptActs.end());
    for (QAction* a : findChildren<QAction*>()) {
        if (!a->isEnabled() || a->menu() || a->isSeparator() || kept.count(a)) continue;
        bool own = false;  // the sketch's bar, the 3D views' own bars
        for (QObject* o = a->parent(); o; o = o->parent())
            if (o == mySketchBar || o == myViewArea) own = true;
        if (own) continue;
        a->setEnabled(false);
        mySketchDisabledActs.push_back(a);
    }
    {  // the edited sketch: blue in the tree (it can be selected and moved, not deleted nor edited meanwhile)
        QSignalBlocker block(myTree);
        if (QTreeWidgetItem* it = edited ? itemFor(edited) : nullptr) {
            it->setData(0, Qt::UserRole + 41, true);
            applyRemakeStyle(it, edited);
        }
    }
    mySketchTreeKey.clear();
    mySketchTree->setPalette(myTree->palette());  // the selection in the active channel's color
    mySketchTree->show();
    if (!tabifiedDockWidgets(myDock).contains(mySketchDock)) tabifyDockWidget(myDock, mySketchDock);
    mySketchDock->show();  // over the tree's panel (their tabs), in front
    mySketchDock->raise();
    for (Viewer* v : myViews) {
        v->setSketchMode(true);
        v->setHoverEnabled(false);
    }
    setSketchTool(SketchTool::None);  // no tool at first: the user picks one
    if (!edited) faceSketchPlane();  // new: the view turns to face it (edited: the view as it is; Face the sketch for that)
    if (edited) updateVisibility();  // the object hidden while it is edited
    dlog::write("sketch", edited ? "edit " + edited->name : QString("start"));
    sketchChanged();
}

/// Edit on a sketch: New sketch's panel, filled from where its plane comes from; OK puts the sketch on the plane given
/// (its elements keep their coordinates in it).
void MainWindow::editSketchPlane(Part* part) {
    DLOG_SLOW("MainWindow::editSketchPlane");
    sketch::Sketch s;
    if (!part || mySketching || !sketch::fromJson(part->sketch, s)) return;
    clearSelectionNow();  // (the sketch itself is no plane)
    mySketchPlaneEdited = part->uid;
    startOp(Op::Sketch);
    if (!myOpPanel) {
        mySketchPlaneEdited = 0;
        return;
    }
    for (const char* key : {"plane", "origin", "xdir", "ydir"}) {
        if (!s.planeSource.contains(key)) continue;
        const QJsonObject ref = s.planeSource[key].toObject();
        QString error;
        const TopoDS_Shape shape = shapeOfRef(ref, error);
        const Part* owner = partByUid(ref["uid"].toInteger());
        if (shape.IsNull() || !owner) continue;
        const int index = ref["index"].toInt(0);
        const QString name = index > 0 ? QString("%1:%2_%3").arg(owner->name, typeName(TopAbs_ShapeEnum(ref["type"].toInt()))).arg(index)
                                       : owner->name;
        myOpPanel->setFieldShape(key, shape, name);
    }
    if (auto* heading = myOpPanel->findChild<QLabel*>("opTitle")) heading->setText("<b>Sketch plane: " + part->name.toHtmlEscaped() + "</b>");
    myOpPanel->activateField("plane");
    applyPanelSelectionMode();
    updateOp();
    statusBar()->showMessage("Edit " + part->name + ": its plane, origin and directions; OK moves it there.");
}

void MainWindow::setSketchTool(SketchTool tool) {
    scheduleKeyHints();
    DLOG_SLOW("MainWindow::setSketchTool");
    // Projecting: the other objects' edges can be picked meanwhile, within the
    // snap distance (not the 3 pixels of ordinary clicks), highlighted under the cursor.
    if (tool == SketchTool::Project && projectSelectionIntoSketch()) {  // objects selected in the tree: projected at once
        for (const auto& [t, a] : mySketchToolActs) a->setChecked(t == mySketchTool);
        return;
    }
    if (tool == SketchTool::Project) {
        setSubShapeTypes({TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE});  // (a face: where it meets the sketch's plane)
        myViewer->context()->SetPixelTolerance(int(gSnapPixels * myViewer->devicePixelRatioF()));
    } else if (mySketchTool == SketchTool::Project) {
        setSubShapeTypes({});
        myViewer->context()->SetPixelTolerance(3);
        myViewer->context()->ClearDetected(Standard_True);
    }
    mySketchTool = tool;
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchChainStart.reset();
    for (const auto& [t, a] : mySketchToolActs) a->setChecked(t == tool);
    // Auxiliary and the constraint tools take what is selected first.
    if (tool == SketchTool::Auxiliary) {
        std::vector<int> chosen;
        for (const sketch::Ref& r : mySketchSelection)
            if (r.part == sketch::Ref::Part::Curve && r.element >= 0) chosen.push_back(r.element);
        mySketchPicks.clear();
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        setSketchAuxiliary(chosen);
    } else if (tool >= SketchTool::Coincident) {
        mySketchPicks = mySketchSelection;
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        tryConstraint();
    } else {
        mySketchPicks.clear();
    }
    updateSketchStatus();
    updateSketchDisplay();
}

/// The active view faces the sketch's plane (its Y direction up).
void MainWindow::faceSketchPlane() {
    DLOG_SLOW("MainWindow::faceSketchPlane");
    if (!mySketching) return;
    // Like Look at face: the shortest smooth turn about the rotation center, no pan, no zoom (the view's up is not
    // imposed), from the side of the plane the view is on now (seen from below: it stays below).
    myViewer->lookAtNearSide(mySketch.plane.Direction());
    updateSketchDisplay();
}

/// Elements become auxiliary (references), or plain again if they all were.
void MainWindow::setSketchAuxiliary(const std::vector<int>& elements) {
    DLOG_SLOW("MainWindow::setSketchAuxiliary");
    std::vector<int> chosen;
    for (int i : elements)
        if (i >= 0 && i < int(mySketch.elements.size()) && mySketch.elements[i].type != sketch::Element::Type::Point)
            chosen.push_back(i);
    if (chosen.empty()) return;
    bool all = true;
    for (int i : chosen) all = all && mySketch.elements[i].auxiliary;
    pushSketchUndo();
    for (int i : chosen) mySketch.elements[i].auxiliary = !all;
    sketchChanged();
}

/// The point of the sketch's plane under a pixel (false: the plane is seen edge on).
bool MainWindow::sketchPlanePoint(const QPoint& pixel, gp_Pnt2d& point) const {
    DLOG_SLOW("MainWindow::sketchPlanePoint");
    const gp_Lin ray = myViewer->rayAt(pixel);
    const gp_Ax3& a = mySketch.plane;
    const double along = gp_Vec(ray.Direction()).Dot(gp_Vec(a.Direction()));
    if (std::abs(along) < 1e-9) return false;
    const double t = gp_Vec(ray.Location(), a.Location()).Dot(gp_Vec(a.Direction())) / along;
    point = sketch::toPlane(mySketch, ray.Location().Translated(gp_Vec(ray.Direction()) * t));
    return true;
}

double MainWindow::sketchPixelDistance(const gp_Pnt2d& p, const QPoint& pixel) const {
    DLOG_SLOW("MainWindow::sketchPixelDistance");
    const QPoint at = myViewer->pixelOf(sketch::toSpace(mySketch, p));
    return std::hypot(at.x() - pixel.x(), at.y() - pixel.y());
}

/// The point of the sketch's plane under a pixel, snapped like the New point
/// probe: nothing by default; Ctrl = the nearest point (an element's end or
/// center, the origin, or a visible vertex of another object), Shift = the
/// nearest curve point (an element, or a visible edge of another object),
/// within the snap distance; the sketch's own wins over the others. What is
/// found outside the sketch is projected onto its plane (`external`).
bool MainWindow::sketchPointAt(const QPoint& pixel, gp_Pnt2d& point, std::optional<sketch::Ref>* snapped, bool* external) {
    DLOG_SLOW("MainWindow::sketchPointAt");
    if (snapped) snapped->reset();
    if (external) *external = false;
    if (!sketchPlanePoint(pixel, point)) return false;
    const Qt::KeyboardModifiers keys = QGuiApplication::queryKeyboardModifiers();
    const bool ctrl = keys & Qt::ControlModifier, shift = keys & Qt::ShiftModifier;
    if (!ctrl && !shift) return true;  // no snapping
    const double reach = gSnapPixels * myViewer->devicePixelRatioF();
    double best = reach;
    bool found = false;
    if (ctrl) {
        for (const auto& [ref, p] : sketch::snapPoints(mySketch)) {
            const double d = sketchPixelDistance(p, pixel);
            if (d <= best) {
                best = d;
                point = p;
                found = true;
                if (snapped) *snapped = ref;
            }
        }
        for (const gp_Pnt2d& p : mySketchClicks) {  // the element being drawn
            const double d = sketchPixelDistance(p, pixel);
            if (d < best) {
                best = d;
                point = p;
                found = true;
                if (snapped) snapped->reset();
            }
        }
    } else {  // Shift: the nearest point of an element's curve
        const gp_Pnt2d cursor = point;
        for (int i = 0; i < int(mySketch.elements.size()); ++i) {
            const sketch::Element& e = mySketch.elements[i];
            gp_Pnt2d on;
            if (e.type == sketch::Element::Type::Segment) {
                const gp_Vec2d d(e.a, e.b);
                if (d.SquareMagnitude() < 1e-30) continue;
                const double t = std::clamp(gp_Vec2d(e.a, cursor).Dot(d) / d.SquareMagnitude(), 0.0, 1.0);
                on = e.a.Translated(d * t);
            } else if (e.type == sketch::Element::Type::Point) {
                continue;
            } else if (e.type == sketch::Element::Type::Curve || e.type == sketch::Element::Type::Ellipse ||
                       e.type == sketch::Element::Type::Spline) {
                double nearest = 1e300;
                for (int k = 0; k <= 200; ++k) {
                    const gp_Pnt2d q = sketch::pointOn(e, k / 200.0);
                    if (q.Distance(cursor) < nearest) {
                        nearest = q.Distance(cursor);
                        on = q;
                    }
                }
            } else {
                const double r = sketch::radiusOf(e);
                gp_Vec2d d(e.c, cursor);
                if (d.Magnitude() < 1e-15 || r < 1e-15) continue;
                on = e.c.Translated(d.Normalized() * r);
                if (e.type == sketch::Element::Type::Arc) {  // within the arc, else its nearer end
                    const double from = std::atan2(e.a.Y() - e.c.Y(), e.a.X() - e.c.X());
                    double to = std::atan2(e.b.Y() - e.c.Y(), e.b.X() - e.c.X()), u = std::atan2(d.Y(), d.X());
                    while (to <= from) to += 2 * M_PI;
                    while (u < from) u += 2 * M_PI;
                    if (u > to) on = cursor.Distance(e.a) < cursor.Distance(e.b) ? e.a : e.b;
                }
            }
            const double dist = sketchPixelDistance(on, pixel);
            if (dist <= best) {
                best = dist;
                point = on;
                found = true;
                if (snapped) *snapped = sketch::Ref{i, sketch::Ref::Part::Curve};
            }
        }
    }
    if (found) return true;
    // Another object: a visible vertex (Ctrl) or edge (Shift), projected.
    gp_Pnt hit;
    if (myViewer->snapAt(pixel, gSnapPixels * myViewer->devicePixelRatioF(), hit)) {
        point = sketch::toPlane(mySketch, hit);
        if (external) *external = true;
    }
    return true;
}

/// What is under a pixel: a constraint's symbol or a dimension's value first,
/// else a point (ends, centers, the origin), else a curve, within the snap distance.
MainWindow::SketchPick MainWindow::sketchPick(const QPoint& pixel) const {
    DLOG_SLOW("MainWindow::sketchPick");
    SketchPick pick;
    const double ratio = myViewer->devicePixelRatioF(), reach = gSnapPixels * ratio;
    // A dimension's value first, anywhere on its text (the nearest center if several).
    double nearest = std::numeric_limits<double>::max();
    for (const auto& [index, box] : mySketchDimensionBoxes)
        if (box.contains(QPointF(pixel))) {
            const double d = QLineF(box.center(), QPointF(pixel)).length();
            if (d < nearest) {
                nearest = d;
                pick.constraint = index;
            }
        }
    if (pick.constraint >= 0) return pick;
    // Otherwise the nearest thing under the cursor wins: a constraint's symbol only when the cursor is on it (it lies
    // next to its curve: it must not take the curve's place), a point within the snap distance (counted half the snap
    // distance nearer: close to it, it wins over the curves through it), a curve within the snap distance.
    double best = std::numeric_limits<double>::max();
    for (const auto& [index, at] : mySketchLabelPixels) {
        const double d = std::hypot(at.x() - pixel.x(), at.y() - pixel.y());
        if (d <= 10 * ratio && d < best) {
            best = d;
            pick.constraint = index;
        }
    }
    for (const auto& [ref, p] : sketch::snapPoints(mySketch)) {
        const double d = sketchPixelDistance(p, pixel);
        if (d <= reach && d - 0.5 * reach < best) {  // (within half the reach: before any curve)
            best = d - 0.5 * reach;
            pick.ref = ref;
            pick.constraint = -1;
        }
    }
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        const sketch::Element& e = mySketch.elements[i];
        if (e.type == sketch::Element::Type::Point) continue;  // picked as a point
        const int samples = e.type == sketch::Element::Type::Segment ? 1 : 96;
        QPointF previous = myViewer->pixelOf(sketch::toSpace(mySketch, sketch::pointOn(e, 0)));
        for (int k = 1; k <= samples; ++k) {
            const QPointF next = myViewer->pixelOf(sketch::toSpace(mySketch, sketch::pointOn(e, double(k) / samples)));
            // Distance from the pixel to the screen segment previous -> next.
            const QPointF d = next - previous, v = QPointF(pixel) - previous;
            const double length2 = QPointF::dotProduct(d, d);
            const double t = length2 > 0 ? std::clamp(QPointF::dotProduct(v, d) / length2, 0.0, 1.0) : 0.0;
            const QPointF closest = previous + d * t;
            const double dist = std::hypot(closest.x() - pixel.x(), closest.y() - pixel.y());
            if (dist <= reach && dist < best) {
                best = dist;
                pick.ref = sketch::Ref{i, sketch::Ref::Part::Curve};
                pick.constraint = -1;
            }
            previous = next;
        }
        // A path's handles: lines too (constrained like segments).
        if (e.type == sketch::Element::Type::Spline && e.bezier)
            for (int k = 1; k + 1 < int(e.points.size()); ++k) {
                if (k % 3 == 0) continue;
                const sketch::Ref handle{i, sketch::Ref::Part::Handle, k};
                gp_Pnt2d a, b;
                if (!sketch::lineEnds(mySketch, handle, a, b) || a.Distance(b) < 1e-12) continue;
                const QPointF pa = myViewer->pixelOf(sketch::toSpace(mySketch, a)), pb = myViewer->pixelOf(sketch::toSpace(mySketch, b));
                const QPointF d = pb - pa, v = QPointF(pixel) - pa;
                const double length2 = QPointF::dotProduct(d, d);
                const double t = length2 > 0 ? std::clamp(QPointF::dotProduct(v, d) / length2, 0.0, 1.0) : 0.0;
                const QPointF closest = pa + d * t;
                const double dist = std::hypot(closest.x() - pixel.x(), closest.y() - pixel.y());
                if (dist <= reach && dist < best) {
                    best = dist;
                    pick.ref = handle;
                    pick.constraint = -1;
                }
            }
    }
    return pick;
}

void MainWindow::pushSketchUndo() {
    DLOG_SLOW("MainWindow::pushSketchUndo");
    mySketchUndo.push_back(mySketch);
    mySketchUndoOrder.push_back('S');
    mySketchRedo.clear();  // (a new change: nothing to redo)
    mySketchRedoOrder.clear();
}

/// After a change of the sketch: the degrees of freedom in the status line.
void MainWindow::sketchChanged() {
    DLOG_SLOW("MainWindow::sketchChanged");
    mySketchFreedom = sketch::freedom(mySketch);
    mySketchFixed = sketch::fixedness(mySketch);
    updateSketchStatus();
    updateSketchDisplay();
}

void MainWindow::updateSketchStatus() {
    DLOG_SLOW("MainWindow::updateSketchStatus");
    if (!mySketching) return;
    QString text = mySketch.elements.empty() ? QString("Sketch")
                   : mySketchFreedom == 0    ? QString("Fully constrained")
                                             : QString("Degrees of freedom: %1").arg(mySketchFreedom);
    if (mySketchTool >= SketchTool::Coincident) {
        const auto type = sketch::Constraint::Type(int(mySketchTool) - int(SketchTool::Coincident));
        text += QString(" | %1: %2").arg(constraintName(type), constraintHint(type));
    }
    if (mySketchTool == SketchTool::Node) text += " | New node: click a spline or a path where the node goes (on an end: one more piece)";
    statusBar()->showMessage(text);
}

/// The constraint tool's picks, once there are enough: the constraint added and
/// solved (refused if it does not fit or conflicts). The tool stays.
void MainWindow::tryConstraint() {
    DLOG_SLOW("MainWindow::tryConstraint");
    if (mySketchTool < SketchTool::Coincident) return;
    using C = sketch::Constraint::Type;
    sketch::Constraint c;
    c.type = sketch::Constraint::Type(int(mySketchTool) - int(SketchTool::Coincident));
    const int arity = constraintArity(c.type);
    // A distance of a segment alone: between its ends.
    const bool lengthOfSegment = (c.type == C::Distance || c.type == C::HorizontalDistance || c.type == C::VerticalDistance) &&
                                 !mySketchPicks.empty() && mySketchPicks[0].part == sketch::Ref::Part::Curve &&
                                 mySketchPicks[0].element >= 0 &&
                                 mySketch.elements[mySketchPicks[0].element].type == sketch::Element::Type::Segment;
    if (lengthOfSegment) {
        const int i = mySketchPicks[0].element;
        c.first = sketch::Ref{i, sketch::Ref::Part::Start};
        c.second = sketch::Ref{i, sketch::Ref::Part::End};
    } else {
        if (int(mySketchPicks.size()) < arity) return;
        c.first = mySketchPicks[0];
        if (arity == 2) c.second = mySketchPicks[1];
    }
    mySketchPicks.clear();
    if (!sketch::fits(mySketch, c)) {
        showError(QString("%1: %2.").arg(constraintName(c.type), constraintHint(c.type)));
        return;
    }
    // Its value: asked (the current one proposed), unless it only measures.
    if (sketch::isDimension(c.type)) {
        c.value = sketch::measured(mySketch, c);
        if (mySketchMeasureAct->isChecked()) {
            c.measure = true;
        } else {
            std::vector<std::pair<QString, double>> values{{c.type == C::Angle ? "Angle (degrees)" : "Value", c.value}};
            std::vector<QString> expressions{c.expression};
            if (!askSketchValues(constraintName(c.type), values, nullptr, &expressions)) {
                updateSketchDisplay();
                return;
            }
            c.value = values[0].second;
            c.expression = expressions[0];
        }
    } else if (c.type == C::Anchor) {
        const gp_Pnt at = sketch::toSpace(mySketch, sketch::pointOf(mySketch, c.first));
        std::vector<std::pair<QString, double>> values{{"X", at.X()}, {"Y", at.Y()}, {"Z", at.Z()}};
        if (!askSketchValues(constraintName(c.type), values, nullptr)) {
            updateSketchDisplay();
            return;
        }
        const gp_Pnt target(values[0].second, values[1].second, values[2].second);
        if (gp_Pln(mySketch.plane).Distance(target) > 1e-7 * std::max(1.0, target.Distance(gp::Origin()))) {
            showError("Anchor: this position is not on the sketch's plane.");
            updateSketchDisplay();
            return;
        }
        c.target = sketch::toPlane(mySketch, target);
    }
    const sketch::Sketch before = mySketch;
    mySketch.constraints.push_back(c);
    // A path's handle line constrained: its node stays, the handle turns about it.
    std::vector<sketch::Ref> held;
    for (const sketch::Ref* r : {&c.first, &c.second})
        if (r->part == sketch::Ref::Part::Handle && r->element >= 0) {
            const int node = r->index % 3 == 1 ? r->index - 1 : r->index + 1;
            const int n = int(mySketch.elements[size_t(r->element)].points.size());
            sketch::Ref h{r->element, node == 0 ? sketch::Ref::Part::Start : node == n - 1 ? sketch::Ref::Part::End : sketch::Ref::Part::Pole};
            if (h.part == sketch::Ref::Part::Pole) h.index = node;
            held.push_back(h);
        }
    if (!sketch::solve(mySketch, held)) {
        mySketch = before;
        showError(QString("%1: not added, it conflicts with the other constraints.").arg(constraintName(c.type)));
        return;
    }
    mySketchUndo.push_back(before);
    dlog::write("sketch", QString("constraint %1").arg(constraintName(c.type)));
    sketchChanged();
    // Made: the tool released, like the drawing tools (next: another constraint, another element...).
    QTimer::singleShot(0, this, [this] {
        if (mySketching && mySketchTool >= SketchTool::Coincident) setSketchTool(SketchTool::None);
    });
}

void MainWindow::sketchMoved(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchMoved");
    if (!mySketching) return;
    if (mySketchPress && (QGuiApplication::mouseButtons() & Qt::LeftButton)) {
        const int pressed = mySketchPress->pick.constraint;
        const bool movable = mySketchPress->pick.ref ||
                             (pressed >= 0 && pressed < int(mySketch.constraints.size()) &&
                              sketch::isDimension(mySketch.constraints[pressed].type));
        if (!mySketchDragging && (pixel - mySketchPress->pixel).manhattanLength() > 4 && movable) mySketchDragging = true;
        // Dragged from the void (no tool): a box, or a polygon with Shift.
        if (!movable && mySketchTool == SketchTool::None && (pixel - mySketchPress->pixel).manhattanLength() > 4) {
            const QPoint from = mySketchPress->pixel;
            mySketchPress.reset();
            myViewer->startRegionSelection(from);
            return;
        }
        if (mySketchDragging) {
            dragSketch(pixel);
            return;
        }
    }
    gp_Pnt2d p;
    if (mySketchTool == SketchTool::Project) {
        mySketchCursor.reset();
        mySketchHover.reset();
        myViewer->context()->MoveTo(pixel.x(), pixel.y(), myViewer->view(), Standard_True);  // the edge highlighted
        return;
    } else if (mySketchTool != SketchTool::None && mySketchTool < SketchTool::Project) {  // drawing
        if (sketchPointAt(pixel, p, nullptr)) mySketchCursor = p;
        else mySketchCursor.reset();
        mySketchHover.reset();
    } else {
        mySketchCursor.reset();
        mySketchHover = sketchPick(pixel);
    }
    updateSketchDisplay();
}

/// Dragging a point (it follows the cursor), a segment or an arc (moved), a
/// circle (its radius): the constraints are solved at each move.
void MainWindow::dragSketch(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::dragSketch");
    gp_Pnt2d p;
    if (!sketchPlanePoint(pixel, p)) return;
    const SketchPress& press = *mySketchPress;
    if (!press.pick.ref) {  // a dimension's value: placed there
        sketch::Constraint& c = mySketch.constraints[press.pick.constraint];
        c.hasText = true;
        c.textAt = p;
        updateSketchDisplay();
        return;
    }
    const sketch::Ref ref = *press.pick.ref;
    using P = sketch::Ref::Part;
    if (ref.element < 0) return;  // the origin does not move
    if (mySketch.elements[ref.element].type == sketch::Element::Type::Curve) return;  // nor a fixed curve
    // From the last solved position (smooth), with the dragged thing at the cursor.
    sketch::Sketch start = mySketch;
    sketch::Element& e = start.elements[ref.element];
    const sketch::Element& before = press.before.elements[ref.element];
    const gp_Vec2d delta(press.point, p);
    const bool spline = e.type == sketch::Element::Type::Spline;
    switch (ref.part) {
        case P::Start: (spline ? e.points.front() : e.a) = p; break;
        case P::End: (spline ? e.points.back() : e.b) = p; break;
        case P::Center: e.c = p; break;
        case P::Pole:
            if (ref.index >= 0 && ref.index < int(e.points.size())) e.points[ref.index] = p;
            break;
        case P::Curve:
            if (e.type == sketch::Element::Type::Circle) {
                e.r = e.c.Distance(p);
            } else {
                e.a = before.a.Translated(delta);
                e.b = before.b.Translated(delta);
                e.c = before.c.Translated(delta);
                for (size_t k = 0; k < e.points.size() && k < before.points.size(); ++k)
                    e.points[k] = before.points[k].Translated(delta);
            }
            break;
        default:  // (a handle: dragged elsewhere)
            break;
    }
    // A path: a node carries its handles; a handle of a smooth node turns the other one (kept as long), of a
    // symmetric node mirrors it.
    if (spline && e.bezier && ref.part != P::Curve) {
        const int n = int(e.points.size());
        const int at = sketch::splinePointIndex(start, ref);
        if (at >= 0 && at % 3 == 0) {
            const gp_Vec2d moved(before.points[size_t(at)], e.points[size_t(at)]);
            for (int h : {at - 1, at + 1})
                if (h >= 0 && h < n && h < int(before.points.size())) e.points[size_t(h)] = before.points[size_t(h)].Translated(moved);
        } else if (at > 0 && at < n - 1) {
            const int node = at % 3 == 1 ? at - 1 : at + 1, other = at % 3 == 1 ? at - 2 : at + 2;
            const int j = node / 3;
            if (other >= 0 && other < n && j < int(e.nodes.size()) && e.nodes[size_t(j)] != sketch::Element::Node::Corner) {
                const gp_Vec2d mine(e.points[size_t(node)], e.points[size_t(at)]);
                if (mine.Magnitude() > 1e-12) {
                    const double length = e.nodes[size_t(j)] == sketch::Element::Node::Symmetric
                                              ? mine.Magnitude()
                                              : e.points[size_t(node)].Distance(e.points[size_t(other)]);
                    e.points[size_t(other)] = e.points[size_t(node)].Translated(-mine.Normalized() * length);
                }
            }
        }
    }
    if (sketch::solve(start, {ref})) {
        mySketch = start;
        updateSketchDisplay();
    }
}

void MainWindow::sketchClicked(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchClicked");
    if (!mySketching) return;
    const size_t elementsBefore = mySketch.elements.size();
    // An element made with a one-click tool: the tool is left (a constraint or another element comes next).
    const auto releaseIfMade = qScopeGuard([this, elementsBefore] {
        const SketchTool t = mySketchTool;
        if ((t == SketchTool::Point || t == SketchTool::Arc || t == SketchTool::Circle || t == SketchTool::Rectangle ||
             t == SketchTool::Ellipse) &&
            mySketch.elements.size() > elementsBefore && mySketchClicks.empty())
            QTimer::singleShot(0, this, [this] { setSketchTool(SketchTool::None); });
    });
    mySketchDragging = false;
    mySketchPress.reset();
    gp_Pnt2d p;
    if (mySketchTool == SketchTool::Project) {
        projectIntoSketch(pixel);
        return;
    }
    if (mySketchTool == SketchTool::Node) {  // a node where the spline / path is clicked (then the tool is left)
        if (!addSplineNode(pixel)) statusBar()->showMessage("New node: click a spline or a path (on it, or on an end to extend it).", 4000);
        else setSketchTool(SketchTool::None);
        return;
    }
    // Select / drag, or a constraint's picks: what is under the cursor.
    if (mySketchTool == SketchTool::None || mySketchTool >= SketchTool::Auxiliary) {
        const SketchPick pick = sketchPick(pixel);
        if (mySketchTool == SketchTool::Auxiliary) {
            if (pick.ref && pick.ref->part == sketch::Ref::Part::Curve && pick.ref->element >= 0)
                setSketchAuxiliary({pick.ref->element});
            updateSketchDisplay();
            return;
        }
        if (mySketchTool >= SketchTool::Coincident) {
            if (pick.ref) {
                auto it = std::find(mySketchPicks.begin(), mySketchPicks.end(), *pick.ref);
                if (it != mySketchPicks.end()) mySketchPicks.erase(it);  // clicked again: dropped
                else mySketchPicks.push_back(*pick.ref);
                updateSketchStatus();
                tryConstraint();  // its refusal stays in the status line
            } else if (pick.constraint >= 0) {
                // A constraint or a dimension clicked (highlighted under the cursor):
                // the tool is left and it is selected.
                setSketchTool(SketchTool::None);
                mySketchSelection.clear();
                mySketchSelectedConstraints = {pick.constraint};
            }
            updateSketchDisplay();
            return;
        }
        if (!sketchPlanePoint(pixel, p)) return;
        mySketchPress = SketchPress{pixel, p, pick, mySketch};
        return;  // a click (selection) or a drag: decided on release
    }
    std::optional<sketch::Ref> snapped;
    bool external = false;
    if (!sketchPointAt(pixel, p, &snapped, &external)) return;
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    // A new element, coincident with the points it was snapped to.
    auto add = [this](const E& e, const std::vector<std::pair<P, std::optional<sketch::Ref>>>& joins,
                      const std::vector<std::tuple<P, gp_Pnt2d, QJsonObject>>& anchors = {}) {
        if (e.type != E::Type::Point && sketch::edgeOf(mySketch, e).IsNull()) {
            showError("Not drawn: degenerate (zero length, aligned points...).");
            return false;
        }
        pushSketchUndo();
        mySketch.elements.push_back(e);
        const int index = int(mySketch.elements.size()) - 1;
        for (const auto& [part, ref] : joins) {
            if (!ref) continue;
            sketch::Constraint c;
            c.type = sketch::Constraint::Type::Coincident;
            c.first = sketch::Ref{index, part};
            c.second = *ref;
            if (sketch::fits(mySketch, c)) {
                mySketch.constraints.push_back(c);
            } else if (ref->part == sketch::Ref::Part::Curve && ref->element >= 0 &&
                       mySketch.elements[ref->element].type == sketch::Element::Type::Curve) {
                // On a fixed curve (no "point on curve" for it): anchored where it is.
                c.type = sketch::Constraint::Type::Anchor;
                c.target = sketch::pointOf(mySketch, c.first);
                mySketch.constraints.push_back(c);
            }
        }
        // Points snapped outside the sketch: anchored where they are.
        for (const auto& [part, at, source] : anchors) {
            sketch::Constraint c;
            c.type = sketch::Constraint::Type::Anchor;
            c.first = sketch::Ref{index, part};
            c.target = at;
            c.source = source;  // (made again from it on Update: a parametric sketch)
            if (sketch::fits(mySketch, c)) mySketch.constraints.push_back(c);
        }
        sketch::solve(mySketch);
        sketchChanged();
        return true;
    };
    mySketchClicks.push_back(p);
    mySketchClickRefs.push_back(snapped);
    mySketchClickExternal.push_back(external);
    mySketchClickSources.push_back(QJsonObject());
    if (external) {  // snapped to another object: journaled with the sketch, a parent of it; its anchor's source
        const QJsonObject ref = snapRef(myViewer);
        if (!ref.isEmpty() && !mySketchSnapRefs.contains(ref)) mySketchSnapRefs.append(ref);
        if (!ref.isEmpty()) mySketchClickSources.back() = QJsonObject{{"uid", ref["uid"]}, {"type", ref["type"]}, {"index", ref["index"]}};
    }
    // The anchors of the element's points that were snapped outside the sketch.
    auto anchorsOf = [this](const std::vector<std::pair<P, int>>& points) {
        std::vector<std::tuple<P, gp_Pnt2d, QJsonObject>> anchors;
        for (const auto& [part, click] : points)
            if (click < int(mySketchClickExternal.size()) && mySketchClickExternal[click])
                anchors.push_back({part, mySketchClicks[click], click < int(mySketchClickSources.size()) ? mySketchClickSources[click] : QJsonObject()});
        return anchors;
    };
    switch (mySketchTool) {
        case SketchTool::Segment: {
            if (mySketchClicks.size() == 1) {
                if (!mySketchChainStart) mySketchChainStart = mySketchClicks[0];
                break;
            }
            E e;
            e.type = E::Type::Segment;
            e.a = mySketchClicks[0];
            e.b = mySketchClicks[1];
            const bool closing = mySketchChainStart && p.Distance(*mySketchChainStart) < 1e-12;
            if (!add(e, {{P::Start, mySketchClickRefs[0]}, {P::End, mySketchClickRefs[1]}},
                     anchorsOf({{P::Start, 0}, {P::End, 1}}))) {
                mySketchClicks.pop_back();
                mySketchClickRefs.pop_back();
                mySketchClickExternal.pop_back();
                mySketchClickSources.pop_back();
                break;
            }
            // The line goes on from the new end, unless it came back to its start.
            if (closing) {
                mySketchClicks.clear();
                mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
                mySketchClickExternal.clear();
    mySketchClickSources.clear();
                mySketchChainStart.reset();
            } else {
                const int index = int(mySketch.elements.size()) - 1;
                mySketchClicks = {mySketch.elements[index].b};
                mySketchClickRefs = {sketch::Ref{index, P::End}};
                mySketchClickExternal = {false};
                mySketchClickSources = {QJsonObject()};
            }
            break;
        }
        case SketchTool::Arc:
            if (mySketchClicks.size() == 3) {
                E e;
                if (sketch::arcThrough(mySketchClicks[0], mySketchClicks[1], mySketchClicks[2], e)) {
                    const bool same = e.a.Distance(mySketchClicks[0]) < 1e-12;  // not swapped to run counterclockwise
                    add(e, {{same ? P::Start : P::End, mySketchClickRefs[0]}, {same ? P::End : P::Start, mySketchClickRefs[1]}},
                        anchorsOf({{same ? P::Start : P::End, 0}, {same ? P::End : P::Start, 1}}));
                } else {
                    showError("Not drawn: the three points are aligned.");
                }
                mySketchClicks.clear();
                mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
            }
            break;
        case SketchTool::Circle:
            if (mySketchClicks.size() == 2) {
                E e;
                e.type = E::Type::Circle;
                e.c = mySketchClicks[0];
                e.r = mySketchClicks[0].Distance(mySketchClicks[1]);
                // The center joins its snap point; a point clicked on the circle lies on it.
                std::vector<std::pair<P, std::optional<sketch::Ref>>> joins{{P::Center, mySketchClickRefs[0]}};
                const bool onIt = mySketchClickRefs[1] && mySketchClickRefs[1]->isPoint();
                const sketch::Ref through = mySketchClickRefs[1].value_or(sketch::Ref{});
                if (add(e, joins, anchorsOf({{P::Center, 0}})) && onIt) {
                    sketch::Constraint c;
                    c.type = sketch::Constraint::Type::Coincident;
                    c.first = through;
                    c.second = sketch::Ref{int(mySketch.elements.size()) - 1, P::Curve};
                    if (sketch::fits(mySketch, c)) {
                        mySketch.constraints.push_back(c);
                        sketch::solve(mySketch);
                        sketchChanged();
                    }
                }
                mySketchClicks.clear();
                mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
            }
            break;
        case SketchTool::Point: {
            E e;
            e.type = E::Type::Point;
            e.a = mySketchClicks[0];
            add(e, {{P::Start, mySketchClickRefs[0]}}, anchorsOf({{P::Start, 0}}));
            mySketchClicks.clear();
            mySketchClickRefs.clear();
            mySketchClickExternal.clear();
    mySketchClickSources.clear();
            break;
        }
        case SketchTool::Rectangle: {
            if (mySketchClicks.size() == 1) {
                mySketchFirstPixel = pixel;
                break;
            }
            // Four segments, corners joined, two horizontal and two vertical.
            const gp_Pnt2d p0 = mySketchClicks[0], p2 = mySketchClicks[1];
            const auto refs = mySketchClickRefs;
            const auto anchors = anchorsOf({{P::Start, 0}, {P::End, 1}});
            mySketchClicks.clear();
            mySketchClickRefs.clear();
            mySketchClickExternal.clear();
    mySketchClickSources.clear();
            if (std::abs(p2.X() - p0.X()) < 1e-12 || std::abs(p2.Y() - p0.Y()) < 1e-12) {
                showError("Not drawn: the two corners must differ in both directions.");
                break;
            }
            pushSketchUndo();
            const gp_Pnt2d corners[4] = {p0, gp_Pnt2d(p2.X(), p0.Y()), p2, gp_Pnt2d(p0.X(), p2.Y())};
            const int first = int(mySketch.elements.size());
            for (int k = 0; k < 4; ++k) {
                E side;
                side.a = corners[k];
                side.b = corners[(k + 1) % 4];
                mySketch.elements.push_back(side);
            }
            using C = sketch::Constraint::Type;
            auto constrain = [this](C type, sketch::Ref a, sketch::Ref b = {}) {
                sketch::Constraint c;
                c.type = type;
                c.first = a;
                c.second = b;
                if (sketch::fits(mySketch, c)) mySketch.constraints.push_back(c);
            };
            for (int k = 0; k < 4; ++k)
                constrain(C::Coincident, sketch::Ref{first + k, P::End}, sketch::Ref{first + (k + 1) % 4, P::Start});
            constrain(C::Horizontal, sketch::Ref{first, P::Curve});
            constrain(C::Horizontal, sketch::Ref{first + 2, P::Curve});
            constrain(C::Vertical, sketch::Ref{first + 1, P::Curve});
            constrain(C::Vertical, sketch::Ref{first + 3, P::Curve});
            // The clicked corners: joined to what they were snapped to, or anchored.
            const sketch::Ref clicked[2] = {sketch::Ref{first, P::Start}, sketch::Ref{first + 1, P::End}};
            for (int k = 0; k < 2; ++k)
                if (refs[k]) constrain(C::Coincident, clicked[k], *refs[k]);
            for (const auto& [part, at, source] : anchors) {
                sketch::Constraint c;
                c.type = C::Anchor;
                c.first = part == P::Start ? clicked[0] : clicked[1];
                c.target = at;
                c.source = source;
                mySketch.constraints.push_back(c);
            }
            sketch::solve(mySketch);
            sketchChanged();
            break;
        }
        case SketchTool::Ellipse:
            if (mySketchClicks.size() == 3) {
                // Center, a vertex of one axis, then the other half axis: the third
                // point's distance to the first axis.
                E e;
                e.type = E::Type::Ellipse;
                e.c = mySketchClicks[0];
                e.a = mySketchClicks[1];
                const gp_Vec2d axis(e.c, e.a);
                if (axis.Magnitude() > 1e-12) e.r = std::abs(axis.Normalized().Crossed(gp_Vec2d(e.c, mySketchClicks[2])));
                add(e, {{P::Center, mySketchClickRefs[0]}, {P::Start, mySketchClickRefs[1]}},
                    anchorsOf({{P::Center, 0}, {P::Start, 1}}));
                mySketchClicks.clear();
                mySketchClickRefs.clear();
                mySketchClickExternal.clear();
    mySketchClickSources.clear();
            }
            break;
        case SketchTool::Spline:
        case SketchTool::BSpline:
        case SketchTool::Bezier:
            // Points until Esc, a right click or Return: then the spline is made. A path: each node's handle
            // given by dragging from it (sketchReleased).
            if (mySketchTool == SketchTool::Bezier) {
                if (mySketchClicks.size() == 1) mySketchHandles.clear();
                mySketchHandles.resize(mySketchClicks.size(), gp_Vec2d(0, 0));
                mySketchFirstPixel = pixel;
            }
            if (mySketchClicks.size() >= 2 && mySketchClicks.back().Distance(mySketchClicks[mySketchClicks.size() - 2]) < 1e-12) {
                mySketchClicks.pop_back();  // the same point again (a double click)
                mySketchClickRefs.pop_back();
                mySketchClickExternal.pop_back();
                mySketchClickSources.pop_back();
                if (mySketchTool == SketchTool::Bezier) mySketchHandles.resize(mySketchClicks.size());
            }
            break;
        default: break;
    }
    updateSketchDisplay();
}

sketch::Element MainWindow::bezierPath(const std::vector<gp_Pnt2d>& nodes, const std::vector<gp_Vec2d>& handles) {
    using E = sketch::Element;
    E e;
    e.type = E::Type::Spline;
    e.interpolate = false;
    e.bezier = true;
    auto handle = [&](size_t k) { return k < handles.size() ? handles[k] : gp_Vec2d(0, 0); };
    for (size_t k = 0; k < nodes.size(); ++k) {
        e.nodes.push_back(handle(k).Magnitude() > 1e-12 ? E::Node::Smooth : E::Node::Corner);
        if (k > 0) {  // the piece from the node before: its handles (dragged, or at the thirds of a straight piece)
            const gp_Vec2d third(nodes[k - 1], nodes[k]);
            const gp_Vec2d out = handle(k - 1).Magnitude() > 1e-12 ? handle(k - 1) : third / 3;
            const gp_Vec2d in = handle(k).Magnitude() > 1e-12 ? handle(k) : third / 3;
            e.points.push_back(nodes[k - 1].Translated(out));
            e.points.push_back(nodes[k].Translated(-in));
        }
        e.points.push_back(nodes[k]);
    }
    return e;
}

/// The spline being drawn (its points clicked so far) becomes an element.
void MainWindow::finishSketchSpline() {
    DLOG_SLOW("MainWindow::finishSketchSpline");
    if ((mySketchTool != SketchTool::Spline && mySketchTool != SketchTool::BSpline && mySketchTool != SketchTool::Bezier) ||
        mySketchClicks.size() < 2)
        return;
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    const bool path = mySketchTool == SketchTool::Bezier;
    E e;
    if (path) {
        mySketchHandles.resize(mySketchClicks.size(), gp_Vec2d(0, 0));
        e = bezierPath(mySketchClicks, mySketchHandles);
    } else {
        e.type = E::Type::Spline;
        e.interpolate = mySketchTool == SketchTool::Spline;
        e.points = mySketchClicks;
    }
    if (sketch::curve2dOf(e).IsNull()) {
        showError("Not drawn: the spline cannot be made through these points.");
        return;
    }
    pushSketchUndo();
    mySketch.elements.push_back(e);
    const int index = int(mySketch.elements.size()) - 1;
    const int n = int(e.points.size());
    for (int click = 0; click < int(mySketchClicks.size()); ++click) {
        const int k = path ? 3 * click : click;  // (a path's nodes: every third point)
        const sketch::Ref here = k == 0 ? sketch::Ref{index, P::Start} : k == n - 1 ? sketch::Ref{index, P::End}
                                                                           : sketch::Ref{index, P::Pole, k};
        sketch::Constraint c;
        if (mySketchClickRefs[click]) {
            c.type = sketch::Constraint::Type::Coincident;
            c.first = here;
            c.second = *mySketchClickRefs[click];
            if (sketch::fits(mySketch, c)) mySketch.constraints.push_back(c);
        } else if (mySketchClickExternal[click]) {
            c.type = sketch::Constraint::Type::Anchor;
            c.first = here;
            c.target = e.points[k];
            if (click < int(mySketchClickSources.size())) c.source = mySketchClickSources[click];
            mySketch.constraints.push_back(c);
        }
    }
    sketch::solve(mySketch);
    sketchChanged();
}

/// Left button released: after a drag, one undo step; otherwise a click selects
/// what is under the cursor (again: unselects it; in the void: nothing selected).
void MainWindow::sketchReleased(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchReleased");
    if (!mySketching) return;
    // Rectangle by a drag: released elsewhere = the opposite corner.
    if (mySketchTool == SketchTool::Rectangle && mySketchClicks.size() == 1 &&
        (pixel - mySketchFirstPixel).manhattanLength() > 8) {
        sketchClicked(pixel);
        return;
    }
    // Path: dragged from the node just clicked = its handle (a smooth node).
    if (mySketchTool == SketchTool::Bezier && !mySketchClicks.empty() && (pixel - mySketchFirstPixel).manhattanLength() > 8) {
        gp_Pnt2d to;
        if (sketchPlanePoint(pixel, to)) {
            mySketchHandles.resize(mySketchClicks.size(), gp_Vec2d(0, 0));
            mySketchHandles.back() = gp_Vec2d(mySketchClicks.back(), to);
        }
        updateSketchDisplay();
        return;
    }
    if (!mySketchPress) return;
    const SketchPress press = *mySketchPress;
    mySketchPress.reset();
    if (mySketchDragging) {
        mySketchDragging = false;
        mySketchUndo.push_back(press.before);
        sketchChanged();
        return;
    }
    // Shift: added to (or removed from) the selection; otherwise it is the selection.
    const bool adding = QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier;
    if ((press.pick.ref || press.pick.constraint >= 0) && !adding) {
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
    }
    if (press.pick.ref) {
        auto it = std::find(mySketchSelection.begin(), mySketchSelection.end(), *press.pick.ref);
        if (it != mySketchSelection.end()) mySketchSelection.erase(it);
        else mySketchSelection.push_back(*press.pick.ref);
    } else if (press.pick.constraint >= 0) {
        if (!mySketchSelectedConstraints.erase(press.pick.constraint))
            mySketchSelectedConstraints.insert(press.pick.constraint);
    } else {
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
    }
    updateSketchDisplay();
}

/// A box (points and elements entirely inside) or a polygon (inside or
/// touching) drawn in the sketch: the new selection.
void MainWindow::sketchRegion(const std::vector<QPoint>& corners, bool box) {
    DLOG_SLOW("MainWindow::sketchRegion");
    if (!mySketching) return;
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    QPolygonF polygon;
    for (const QPoint& c : corners) polygon << QPointF(c);
    auto pixel = [this](const gp_Pnt2d& p) { return QPointF(myViewer->pixelOf(sketch::toSpace(mySketch, p))); };
    auto inside = [&](const QPointF& q) { return polygon.containsPoint(q, Qt::OddEvenFill); };
    auto add = [this](const sketch::Ref& r) {
        if (std::find(mySketchSelection.begin(), mySketchSelection.end(), r) == mySketchSelection.end())
            mySketchSelection.push_back(r);
    };
    for (const auto& [ref, at] : sketch::snapPoints(mySketch))
        if (ref.element >= 0 && inside(pixel(at))) add(ref);
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        if (mySketch.elements[i].type == sketch::Element::Type::Point) continue;  // its point: above
        constexpr int kSamples = 64;
        std::vector<QPointF> samples;
        for (int k = 0; k <= kSamples; ++k) samples.push_back(pixel(sketch::pointOn(mySketch.elements[i], double(k) / kSamples)));
        bool all = true, some = false;
        for (const QPointF& q : samples) {
            if (inside(q)) some = true;
            else all = false;
        }
        if (!box && !some)  // a side of the polygon crossing the curve
            for (int k = 0; k < kSamples && !some; ++k)
                for (int j = 0; j < polygon.size() && !some; ++j)
                    some = QLineF(samples[k], samples[k + 1]).intersects(QLineF(polygon[j], polygon[(j + 1) % polygon.size()]),
                                                                       nullptr) == QLineF::BoundedIntersection;
        if (box ? all : some) add(sketch::Ref{i, sketch::Ref::Part::Curve});
    }
    updateSketchDisplay();
}

bool MainWindow::addSplineNode(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::addSplineNode");
    const SketchPick pick = sketchPick(pixel);
    if (pick.constraint < 0 && pick.ref && pick.ref->element >= 0 &&
        mySketch.elements[pick.ref->element].type == sketch::Element::Type::Spline) {
        const int element = pick.ref->element;
        const sketch::Element& e = mySketch.elements[element];
        const int n = int(e.points.size()), at = sketch::splinePointIndex(mySketch, *pick.ref);
        if (e.bezier) {  // a path: a node where the curve is double-clicked (its shape kept), or a piece out of an end
            gp_Pnt2d point;
            int atEnd = -1;
            if (pick.ref->part == sketch::Ref::Part::Curve) {
                if (!sketchPlanePoint(pixel, point)) return false;
            } else if (at == 0 || at == n - 1) {
                const gp_Pnt2d end = e.points[size_t(at)], handle = e.points[size_t(at == 0 ? 1 : n - 2)];
                const gp_Pnt2d next = e.points[size_t(at == 0 ? 3 : n - 4)];
                gp_Vec2d away(handle, end);
                if (away.Magnitude() < 1e-12) away = gp_Vec2d(next, end);
                if (away.Magnitude() < 1e-12) return false;
                point = end.Translated(away.Normalized() * end.Distance(next) * 0.5);
                atEnd = at == 0 ? 0 : 1;
            } else {
                return false;
            }
            pushSketchUndo();
            const int index = sketch::insertBezierNode(mySketch, element, point, atEnd);
            if (index < 0) return false;
            sketch::solve(mySketch);
            const int count = int(mySketch.elements[element].points.size());
            sketch::Ref added{element, index == 0 ? sketch::Ref::Part::Start : index == count - 1 ? sketch::Ref::Part::End
                                                                                                  : sketch::Ref::Part::Pole};
            if (added.part == sketch::Ref::Part::Pole) added.index = index;
            mySketchSelection = {added};
            mySketchSelectedConstraints.clear();
            dlog::write("sketch", QString("path node added at %1").arg(index));
            sketchChanged();
            return true;
        }
        int index = -1;
        gp_Pnt2d point;
        if (pick.ref->part == sketch::Ref::Part::Curve) {
            if (!sketchPlanePoint(pixel, point)) return false;
            if (const Handle(Geom2d_Curve) c = sketch::curve2dOf(e); !c.IsNull()) {  // on the curve itself
                Geom2dAPI_ProjectPointOnCurve foot(point, c);
                if (foot.NbPoints() > 0) point = foot.NearestPoint();
            }
            index = sketch::splineInsertIndex(mySketch, element, point);
        } else if (at == 0 || at == n - 1) {  // an end: one more point beyond it
            const gp_Pnt2d end = e.points[size_t(at)], next = e.points[size_t(at == 0 ? 1 : n - 2)];
            point = end.Translated(gp_Vec2d(next, end) * 0.5);
            index = at == 0 ? 0 : n;
        }
        if (index < 0) return false;
        pushSketchUndo();
        sketch::insertSplinePoint(mySketch, element, index, point);
        sketch::solve(mySketch);
        mySketchSelection = {sketch::Ref{element, index == 0 ? sketch::Ref::Part::Start
                                                  : index == n ? sketch::Ref::Part::End
                                                               : sketch::Ref::Part::Pole}};
        if (index != 0 && index != n) mySketchSelection.front().index = index;
        mySketchSelectedConstraints.clear();
        dlog::write("sketch", QString("spline point added at %1").arg(index));
        sketchChanged();
        return true;
    }
    return false;
}

/// Double click (no tool) on a dimension's value or an anchor's symbol: edited.
void MainWindow::sketchDoubleClicked(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchDoubleClicked");
    if (mySketchTool == SketchTool::Node) return;  // (its press added the node already)
    if (!mySketching || mySketchTool != SketchTool::None) {
        sketchClicked(pixel);  // a click like the others for the tools
        return;
    }
    mySketchPress.reset();
    const SketchPick pick = sketchPick(pixel);
    // A spline: a point added where the curve is double-clicked, or after the end double-clicked (then selected,
    // to be dragged).
    if (addSplineNode(pixel)) return;
    if (pick.constraint < 0) return;
    mySketchSelectedConstraints.clear();
    dlog::write("sketch", QString("double click on constraint %1").arg(pick.constraint));
    editSketchConstraint(pick.constraint);
}

/// Del: the selected elements go (with their constraints), and the selected
/// constraints; a selected point loses its coincidences.
/// A sketch element's name: its type and its number among those of its type.
QString MainWindow::sketchElementName(int element) const {
    if (element < 0) return "Origin";
    if (element >= int(mySketch.elements.size())) return QString();
    using T = sketch::Element::Type;
    const T type = mySketch.elements[element].type;
    int number = 0;
    for (int i = 0; i <= element; ++i)
        if (mySketch.elements[i].type == type) ++number;
    QString name;
    switch (type) {
        case T::Segment: name = "Segment"; break;
        case T::Arc: name = "Arc"; break;
        case T::Circle: name = "Circle"; break;
        case T::Curve: name = "Projected curve"; break;
        case T::Point: name = "Point"; break;
        case T::Ellipse: name = "Ellipse"; break;
        case T::Spline:
            name = mySketch.elements[element].bezier ? "Path" : mySketch.elements[element].interpolate ? "Spline" : "B-spline";
            break;
    }
    return QString("%1 %2").arg(name).arg(number);
}

/// A point's or a curve's name ("Segment 1 end").
QString MainWindow::sketchRefName(const sketch::Ref& ref) const {
    if (ref.element < 0) return "Origin";
    const QString element = sketchElementName(ref.element);
    const bool point = ref.element < int(mySketch.elements.size()) &&
                       mySketch.elements[ref.element].type == sketch::Element::Type::Point;
    switch (ref.part) {
        case sketch::Ref::Part::Curve: return element;
        case sketch::Ref::Part::Start: return point ? element : element + (mySketch.elements[ref.element].type ==
                                                                          sketch::Element::Type::Ellipse ? " vertex" : " start");
        case sketch::Ref::Part::End: return element + " end";
        case sketch::Ref::Part::Center: return element + " center";
        case sketch::Ref::Part::Handle:
            return element + QString(" handle line of node %1").arg((ref.index % 3 == 1 ? ref.index - 1 : ref.index + 1) / 3 + 1);
        case sketch::Ref::Part::Pole:
            if (mySketch.elements[ref.element].bezier)  // a path: its nodes, and their handles
                return ref.index % 3 == 0 ? element + QString(" node %1").arg(ref.index / 3 + 1)
                                          : element + QString(" handle of node %1").arg((ref.index % 3 == 1 ? ref.index - 1 : ref.index + 1) / 3 + 1);
            return element + QString(" point %1").arg(ref.index + 1);
    }
    return element;
}

sketch::Ref MainWindow::sketchTreeRef(QTreeWidgetItem* item) const {
    sketch::Ref ref;
    ref.element = item->data(0, kSkElement).toInt();
    ref.part = sketch::Ref::Part(item->data(0, kSkPart).toInt());
    ref.index = item->data(0, kSkIndex).toInt();
    return ref;
}

/// The sketch's tree: rebuilt when the sketch's elements or constraints change,
/// its selection following the sketch's (or the constraint tool's picks).
void MainWindow::syncSketchTree() {
    if (!mySketchTree || !mySketching) return;
    using C = sketch::Constraint::Type;
    using T = sketch::Element::Type;
    using P = sketch::Ref::Part;
    auto constraintText = [this](int i) {
        const sketch::Constraint& c = mySketch.constraints[i];
        QStringList refs{sketchRefName(c.first)};
        if (constraintArity(c.type) > 1) refs << sketchRefName(c.second);
        QString text = constraintName(c.type);
        if (c.type >= C::Distance && c.type <= C::Angle)
            text += " " + NumberEdit::format(c.value) + (c.type == C::Angle ? QString("°") : QString());
        if (c.type == C::Anchor)
            text += QString(" (%1, %2)").arg(NumberEdit::format(c.target.X()), NumberEdit::format(c.target.Y()));
        text += ": " + refs.join(", ");
        if (c.measure) text += " (measure)";
        return text;
    };
    // Rebuilt only when what it shows changes.
    QString key;
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        const auto& e = mySketch.elements[i];
        key += QString("e%1,%2,%3,%4;").arg(int(e.type)).arg(e.auxiliary).arg(e.points.size()).arg(e.interpolate);
    }
    for (int i = 0; i < int(mySketch.constraints.size()); ++i) key += constraintText(i) + ";";
    const QSignalBlocker block(mySketchTree);
    if (key != mySketchTreeKey) {
        mySketchTreeKey = key;
        std::set<int> expanded;  // elements whose points are shown
        for (int i = 0; i < mySketchTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* group = mySketchTree->topLevelItem(i);
            for (int j = 0; j < group->childCount(); ++j)
                if (group->child(j)->isExpanded()) expanded.insert(group->child(j)->data(0, kSkElement).toInt());
        }
        mySketchTree->clear();
        auto refItem = [this](QTreeWidgetItem* parent, const sketch::Ref& ref, const QString& text) {
            auto* item = new QTreeWidgetItem(parent, {text});
            item->setData(0, kSkKind, 0);
            item->setData(0, kSkElement, ref.element);
            item->setData(0, kSkPart, int(ref.part));
            item->setData(0, kSkIndex, ref.index);
            return item;
        };
        auto group = [this](const QString& text) {
            auto* item = new QTreeWidgetItem(mySketchTree, {text});
            item->setData(0, kSkKind, 2);
            item->setFlags(Qt::ItemIsEnabled);
            QFont f = item->font(0);
            f.setBold(true);
            item->setFont(0, f);
            item->setExpanded(true);
            return item;
        };
        QTreeWidgetItem* elements = group("Elements");
        refItem(elements, sketch::Ref{-1, P::Start, 0}, "Origin")->setIcon(0, icons::shapeType(PrimKind::Point));
        for (int i = 0; i < int(mySketch.elements.size()); ++i) {
            const auto& e = mySketch.elements[i];
            const bool point = e.type == T::Point;
            QTreeWidgetItem* item = refItem(elements, sketch::Ref{i, point ? P::Start : P::Curve, 0},
                                            sketchElementName(i) + (e.auxiliary ? " (auxiliary)" : ""));
            item->setIcon(0, icons::shapeType(point ? PrimKind::Point : PrimKind::Edge));
            std::vector<sketch::Ref> points;
            switch (e.type) {
                case T::Segment:
                case T::Curve: points = {{i, P::Start, 0}, {i, P::End, 0}}; break;
                case T::Arc: points = {{i, P::Center, 0}, {i, P::Start, 0}, {i, P::End, 0}}; break;
                case T::Circle: points = {{i, P::Center, 0}}; break;
                case T::Ellipse: points = {{i, P::Center, 0}, {i, P::Start, 0}}; break;
                case T::Spline:
                    for (int k = 0; k < int(e.points.size()); ++k)
                        points.push_back(k == 0 ? sketch::Ref{i, P::Start, 0}
                                         : k + 1 == int(e.points.size()) ? sketch::Ref{i, P::End, 0}
                                                                         : sketch::Ref{i, P::Pole, k});
                    break;
                case T::Point: break;
            }
            for (const sketch::Ref& r : points) {
                QString name = sketchRefName(r);
                name = name.mid(sketchElementName(i).size() + 1);  // "end", "center"...
                refItem(item, r, name.isEmpty() ? sketchRefName(r) : name)->setIcon(0, icons::shapeType(PrimKind::Point));
            }
            item->setExpanded(expanded.count(i) > 0);
        }
        QTreeWidgetItem* constraints = group("Constraints");
        QTreeWidgetItem* dimensions = group("Dimensions");
        for (int i = 0; i < int(mySketch.constraints.size()); ++i) {
            const C type = mySketch.constraints[i].type;
            const bool dimension = type >= C::Distance && type <= C::Angle;
            auto* item = new QTreeWidgetItem(dimension ? dimensions : constraints, {constraintText(i)});
            item->setData(0, kSkKind, 1);
            item->setData(0, kSkConstraint, i);
            item->setForeground(0, mySketch.constraints[i].measure ? QColor(90, 110, 140) : QColor(20, 110, 40));
        }
        constraints->setHidden(constraints->childCount() == 0);
        dimensions->setHidden(dimensions->childCount() == 0);
    }
    // The selection: the sketch's, or the constraint tool's picks.
    const bool picking = mySketchTool >= SketchTool::Coincident;
    const std::vector<sketch::Ref>& refs = picking ? mySketchPicks : mySketchSelection;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        const int kind = it->data(0, kSkKind).toInt();
        bool selected = false;
        if (kind == 0) selected = std::find(refs.begin(), refs.end(), sketchTreeRef(it)) != refs.end();
        else if (kind == 1) selected = !picking && mySketchSelectedConstraints.count(it->data(0, kSkConstraint).toInt());
        if (it->isSelected() != selected) it->setSelected(selected);
        for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
    };
    for (int i = 0; i < mySketchTree->topLevelItemCount(); ++i) walk(mySketchTree->topLevelItem(i));
}

/// Selected in the sketch's tree (no tool): the sketch's selection.
void MainWindow::sketchTreeSelectionChanged() {
    if (!mySketching || mySketchTool != SketchTool::None) return;  // tools: sketchTreeClicked
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    for (QTreeWidgetItem* it : mySketchTree->selectedItems()) {
        const int kind = it->data(0, kSkKind).toInt();
        if (kind == 0) {
            const sketch::Ref ref = sketchTreeRef(it);
            if (std::find(mySketchSelection.begin(), mySketchSelection.end(), ref) == mySketchSelection.end())
                mySketchSelection.push_back(ref);
        } else if (kind == 1) {
            mySketchSelectedConstraints.insert(it->data(0, kSkConstraint).toInt());
        }
    }
    updateSketchDisplay();
}

/// A click in the sketch's tree with a tool: like a click on that point or curve
/// in the view (a constraint's pick, auxiliary).
void MainWindow::sketchTreeClicked(QTreeWidgetItem* item) {
    if (!mySketching || mySketchTool == SketchTool::None) return;
    if (item->data(0, kSkKind).toInt() != 0) {
        updateSketchDisplay();
        return;
    }
    const sketch::Ref ref = sketchTreeRef(item);
    if (mySketchTool == SketchTool::Auxiliary) {
        if (ref.part == sketch::Ref::Part::Curve && ref.element >= 0) setSketchAuxiliary({ref.element});
    } else if (mySketchTool >= SketchTool::Coincident) {
        auto it = std::find(mySketchPicks.begin(), mySketchPicks.end(), ref);
        if (it != mySketchPicks.end()) mySketchPicks.erase(it);
        else mySketchPicks.push_back(ref);
        updateSketchStatus();
        tryConstraint();
    }
    updateSketchDisplay();
}

void MainWindow::deleteSketchSelection() {
    DLOG_SLOW("MainWindow::deleteSketchSelection");
    if (mySketchSelection.empty() && mySketchSelectedConstraints.empty()) return;
    pushSketchUndo();
    // A spline's selected points (and nothing else selected on it): removed from it, the last ones first (two at
    // least are left).
    {
        std::vector<std::pair<int, int>> splinePoints;  // element, point number
        for (const sketch::Ref& r : mySketchSelection)
            if (r.part != sketch::Ref::Part::Curve)
                if (const int at = sketch::splinePointIndex(mySketch, r); at >= 0) splinePoints.emplace_back(r.element, at);
        std::sort(splinePoints.rbegin(), splinePoints.rend());
        bool any = false;
        for (const auto& [element, at] : splinePoints)
            if (mySketch.elements[size_t(element)].bezier) any = sketch::removeBezierNode(mySketch, element, at) || any;  // (a handle: not)
            else any = sketch::removeSplinePoint(mySketch, element, at) || any;
        if (any) {
            sketch::solve(mySketch);
            mySketchSelection.clear();
            mySketchSelectedConstraints.clear();
            mySketchHover.reset();
            sketchChanged();
            return;
        }
    }
    std::set<int> constraints = mySketchSelectedConstraints, elements;
    for (const sketch::Ref& r : mySketchSelection) {
        // A curve, or a point element (the Point tool's: its point is all of it): deleted.
        if (r.part == sketch::Ref::Part::Curve ||
            (r.element >= 0 && r.element < int(mySketch.elements.size()) &&
             mySketch.elements[size_t(r.element)].type == sketch::Element::Type::Point)) {
            elements.insert(r.element);
            continue;
        }
        for (int i = 0; i < int(mySketch.constraints.size()); ++i) {
            const sketch::Constraint& c = mySketch.constraints[i];
            if (c.type == sketch::Constraint::Type::Coincident && (c.first == r || c.second == r)) constraints.insert(i);
        }
    }
    for (auto it = constraints.rbegin(); it != constraints.rend(); ++it)
        if (*it < int(mySketch.constraints.size())) mySketch.constraints.erase(mySketch.constraints.begin() + *it);
    for (auto it = elements.rbegin(); it != elements.rend(); ++it) sketch::removeElement(mySketch, *it);
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    mySketchHover.reset();
    sketchChanged();
}

/// Keys while sketching: Esc stops what is being drawn (or picked), then leaves
/// the tool, then empties the selection; Return finishes the sketch; Ctrl+Z
/// undoes the last change of the sketch; Del deletes the sketch's selection.
/// Other shortcuts are off (their actions are disabled).
bool MainWindow::handleSketchKey(QEvent* event) {
    DLOG_SLOW("MainWindow::handleSketchKey");
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::ShortcutOverride) return false;
    auto* key = static_cast<QKeyEvent*>(event);
    if (QApplication::activeModalWidget() || QApplication::activeWindow() != this) return false;
    const QKeyCombination combo = key->keyCombination();
    const int k = key->key();
    const bool undo = combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Z);
    const bool redo = combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Y) ||
                      combo == QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier, Qt::Key_Z);
    // Shift+C / Shift+S / Shift+Y (as in Inkscape): the selected path nodes made corner / smooth / symmetric.
    const bool nodeKind = key->modifiers() == Qt::ShiftModifier && (k == Qt::Key_C || k == Qt::Key_S || k == Qt::Key_Y) &&
                          std::any_of(mySketchSelection.begin(), mySketchSelection.end(), [this](const sketch::Ref& r) {
                              return r.element >= 0 && r.part != sketch::Ref::Part::Curve &&
                                     sketch::bezierNode(mySketch.elements[size_t(r.element)], sketch::splinePointIndex(mySketch, r)) >= 0;
                          });
    if (nodeKind) {
        if (event->type() == QEvent::ShortcutOverride) {
            event->accept();
            return true;
        }
        using N = sketch::Element::Node;
        const N kind = k == Qt::Key_C ? N::Corner : k == Qt::Key_S ? N::Smooth : N::Symmetric;
        pushSketchUndo();
        for (const sketch::Ref& r : mySketchSelection) {
            if (r.element < 0 || r.part == sketch::Ref::Part::Curve) continue;
            sketch::Element& e = mySketch.elements[size_t(r.element)];
            const int at = sketch::splinePointIndex(mySketch, r), node = sketch::bezierNode(e, at);
            if (node < 0) continue;
            e.nodes.resize((e.points.size() - 1) / 3 + 1, N::Corner);
            e.nodes[size_t(node)] = kind;
            if (node == 0 || node == int(e.nodes.size()) - 1) e.nodes.front() = e.nodes.back() = kind;  // (a closed path's junction: both ends)
            // Its handles aligned at once (through the node, each its own length; symmetric: their mean).
            const int n = int(e.points.size());
            if (kind != N::Corner && at > 0 && at < n - 1) {
                const gp_Pnt2d p = e.points[size_t(at)];
                gp_Vec2d in(e.points[size_t(at - 1)], p), out(p, e.points[size_t(at + 1)]);
                gp_Vec2d dir = in.Magnitude() > 1e-12 ? in.Normalized() : gp_Vec2d(0, 0);
                if (out.Magnitude() > 1e-12) dir += out.Normalized();
                if (dir.Magnitude() > 1e-12) {
                    dir.Normalize();
                    double a = in.Magnitude(), b = out.Magnitude();
                    if (kind == N::Symmetric) a = b = (a + b) / 2;
                    e.points[size_t(at - 1)] = p.Translated(-dir * a);
                    e.points[size_t(at + 1)] = p.Translated(dir * b);
                }
            }
        }
        sketch::solve(mySketch);
        dlog::write("sketch", QString("path nodes made %1").arg(k == Qt::Key_C ? "corner" : k == Qt::Key_S ? "smooth" : "symmetric"));
        sketchChanged();
        return true;
    }
    const bool ours = k == Qt::Key_Escape || k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Delete || undo || redo;
    if (!ours) return false;
    if (event->type() == QEvent::ShortcutOverride) {  // the key comes as a key press
        event->accept();
        return true;
    }
    if (k == Qt::Key_Escape) {
        sketchEscape();
    } else if (k == Qt::Key_Return || k == Qt::Key_Enter) {
        // Ends what is being drawn (a spline is made, a chain of segments stops), never the sketch
        // (Finish does).
        if ((mySketchTool == SketchTool::Spline || mySketchTool == SketchTool::BSpline || mySketchTool == SketchTool::Bezier) &&
            !mySketchClicks.empty()) {
            // The point under the cursor is the last one (Esc / a right click: without it); then made, and a new
            // one can start.
            if (mySketchCursor && myViewer->rect().contains(myViewer->mapFromGlobal(QCursor::pos()))) {
                sketchClicked(cursorPixel());
                sketchReleased(cursorPixel());
            }
            finishSketchSpline();
            sketchEndChain();
            setSketchTool(SketchTool::None);  // (made: the tool is left)
        }
        else if (!mySketchClicks.empty() || !mySketchPicks.empty())
            sketchEscape();
    } else if (k == Qt::Key_Delete) {
        // In the study's tree: its selected objects (not the sketch being edited); elsewhere the sketch's selection.
        QWidget* focus = QApplication::focusWidget();
        if (focus && (focus == myTree || myTree->isAncestorOf(focus)) && !myTree->visibleRegion().isEmpty()) deleteSelection();
        else deleteSketchSelection();
    } else if (undo && [this] {
                   if (myCommitPending) commitUndoStep();  // (an eye just clicked: its step first)
                   return !mySketchUndoOrder.empty() && mySketchUndoOrder.back() == 'T';
               }()) {
        // The study's last change (made while sketching): undone; the sketch as it is.
        mySketchUndoOrder.pop_back();
        mySketchRedoOrder.push_back('T');
        const qint64 edited = mySketchEdited ? mySketchEdited->uid : 0;
        do {  // (the selections made since: undone with it)
            myLastUndoChangedContent = false;
            MainWindow::undo();
        } while (!myLastUndoChangedContent && !myUndoSteps.empty());
        mySketchEdited = edited ? partByUid(edited) : nullptr;
        if (QTreeWidgetItem* it = mySketchEdited ? itemFor(mySketchEdited) : nullptr) {  // (the tree was made again)
            it->setData(0, Qt::UserRole + 41, true);
            applyRemakeStyle(it, mySketchEdited);
        }
        updateVisibility();
        updateSketchDisplay();
    } else if (redo) {  // what Ctrl+Z undid, in its order
        if (myCommitPending) commitUndoStep();
        if (mySketchRedoOrder.empty()) return true;
        const char kind = mySketchRedoOrder.back();
        mySketchRedoOrder.pop_back();
        if (kind == 'T') {
            const qint64 edited = mySketchEdited ? mySketchEdited->uid : 0;
            do {
                myLastRedoChangedContent = false;
                MainWindow::redo();
            } while (!myLastRedoChangedContent && !myRedoSteps.empty());
            mySketchUndoOrder.push_back('T');
            mySketchEdited = edited ? partByUid(edited) : nullptr;
            if (QTreeWidgetItem* it = mySketchEdited ? itemFor(mySketchEdited) : nullptr) {
                it->setData(0, Qt::UserRole + 41, true);
                applyRemakeStyle(it, mySketchEdited);
            }
            updateVisibility();
            updateSketchDisplay();
        } else if (!mySketchRedo.empty()) {
            mySketchUndo.push_back(mySketch);
            mySketchUndoOrder.push_back('S');
            mySketch = mySketchRedo.back();
            mySketchRedo.pop_back();
            mySketchClicks.clear();
            mySketchSelection.clear();
            mySketchSelectedConstraints.clear();
            mySketchHover.reset();
            sketchChanged();
        }
    } else if (undo && !mySketchUndo.empty()) {
        if (!mySketchUndoOrder.empty()) mySketchUndoOrder.pop_back();
        mySketchRedo.push_back(mySketch);
        mySketchRedoOrder.push_back('S');
        mySketch = mySketchUndo.back();
        mySketchUndo.pop_back();
        mySketchClicks.clear();
        mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
        mySketchChainStart.reset();
        mySketchPicks.clear();
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        mySketchHover.reset();
        sketchChanged();
    }
    return true;
}

/// Esc or a right click: stops what is being drawn (or picked), else leaves the
/// tool, else empties the selection.
void MainWindow::sketchEscape() {
    DLOG_SLOW("MainWindow::sketchEscape");
    if (!mySketching) return;
    if (!mySketchClicks.empty() || !mySketchPicks.empty()) {
        finishSketchSpline();  // a spline: made with its points so far
        sketchEndChain();
        // Something drawn ends (a chain of segments, a spline): the tool is left.
        if (mySketchTool >= SketchTool::Point && mySketchTool <= SketchTool::Bezier) setSketchTool(SketchTool::None);
    }
    else if (mySketchTool != SketchTool::None) setSketchTool(SketchTool::None);
    else {
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        updateSketchDisplay();
    }
}

/// The element being drawn (or the line, or the picks) stops.
void MainWindow::sketchEndChain() {
    DLOG_SLOW("MainWindow::sketchEndChain");
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchChainStart.reset();
    mySketchPicks.clear();
    updateSketchDisplay();
}

/// The sketch while editing, in the active view: its elements (in the lines'
/// color, their ends as points), the constraints' symbols, the element being
/// drawn and the cursor (magenta), what is selected or picked (the selection's
/// color), what is under the cursor (hover color).
void MainWindow::updateSketchDisplay() {
    if (mySketchMergeAct) {  // Merge splines: two splines selected
        int splines = 0;
        for (const sketch::Ref& r : mySketchSelection)
            if (r.part == sketch::Ref::Part::Curve && r.element >= 0 && r.element < int(mySketch.elements.size()) &&
                mySketch.elements[size_t(r.element)].type == sketch::Element::Type::Spline)
                ++splines;
        mySketchMergeAct->setEnabled(splines == 2);
    }
    DLOG_SLOW("MainWindow::updateSketchDisplay");
    syncSketchTree();
    const auto& ctx = myViewer->context();
    for (Handle(AIS_InteractiveObject)& o : mySketchShown) ctx->Remove(o, Standard_False);
    mySketchShown.clear();
    mySketchLabelPixels.clear();
    mySketchDimensionBoxes.clear();
    if (!mySketching) {
        ctx->UpdateCurrentViewer();
        return;
    }
    auto show = [&](const TopoDS_Shape& shape, const Quantity_Color& color, double extraWidth, bool dashed = false) {
        Handle(AIS_Shape) ais = new AIS_Shape(shape);
        ais->SetColor(color);
        ais->SetWidth(gEdgeWidth + extraWidth);
        if (dashed) {
            Handle(Prs3d_LineAspect) line = new Prs3d_LineAspect(color, Aspect_TOL_DASH, gEdgeWidth + extraWidth);
            line->Aspect()->SetLinePattern(PartPresentation::kAuxiliaryPattern);
            ais->Attributes()->SetWireAspect(line);
        }
        // (Its points bigger than the other objects', like its edges thicker.)
        ais->Attributes()->SetPointAspect(pointAspect(color, extraWidth > 0 ? int(gPointSize) + 4 : -1));
        ctx->Display(ais, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(ais, Graphic3d_ZLayerId_Topmost);
        myViewer->showOnlyHere(ais);
        mySketchShown.push_back(ais);
    };
    BRep_Builder builder;
    auto compound = [&] {
        TopoDS_Compound c;
        builder.MakeCompound(c);
        return c;
    };
    auto shapeOf = [&](const sketch::Ref& r) -> TopoDS_Shape {
        if (r.part == sketch::Ref::Part::Curve) return sketch::edgeOf(mySketch, mySketch.elements[r.element]);
        if (r.part == sketch::Ref::Part::Handle) {  // a handle line
            gp_Pnt2d a, b;
            if (!sketch::lineEnds(mySketch, r, a, b) || a.Distance(b) < 1e-12) return TopoDS_Shape();
            return BRepBuilderAPI_MakeEdge(sketch::toSpace(mySketch, a), sketch::toSpace(mySketch, b)).Shape();
        }
        return BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, sketch::pointOf(mySketch, r))).Shape();
    };
    // The elements and their points: green once the constraints fix them
    // completely, in the lines' color while they can still move.
    TopoDS_Compound drawing = compound(), fixed = compound(), drawingAux = compound(), fixedAux = compound();
    const bool known = mySketchFixed.elements.size() == mySketch.elements.size();
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        const TopoDS_Shape edge = sketch::edgeOf(mySketch, mySketch.elements[i]);
        const bool aux = mySketch.elements[i].auxiliary, isFixed = known && mySketchFixed.elements[i];
        if (!edge.IsNull()) builder.Add(isFixed ? (aux ? fixedAux : fixed) : (aux ? drawingAux : drawing), edge);
    }
    for (const auto& [ref, p] : sketch::snapPoints(mySketch)) {
        if (ref.element >= 0 && ref.part == sketch::Ref::Part::Pole && mySketch.elements[size_t(ref.element)].bezier &&
            ref.index % 3 != 0)
            continue;  // a path's handle: a ring at the end of its line (below)
        builder.Add(known && mySketchFixed.point(ref) ? fixed : drawing,
                    BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, p)).Shape());
    }
    // Paths: each node's handles, a gray line from the node ending in a ring.
    {
        TopoDS_Compound handles = compound(), knobs = compound();
        for (const sketch::Element& e : mySketch.elements) {
            if (e.type != sketch::Element::Type::Spline || !e.bezier) continue;
            for (int k = 0; k < int(e.points.size()); ++k) {
                if (k % 3 == 0) continue;
                const int node = k % 3 == 1 ? k - 1 : k + 1;
                if (node >= int(e.points.size()) || e.points[size_t(k)].Distance(e.points[size_t(node)]) < 1e-12) continue;
                builder.Add(handles, BRepBuilderAPI_MakeEdge(sketch::toSpace(mySketch, e.points[size_t(node)]),
                                                             sketch::toSpace(mySketch, e.points[size_t(k)])).Shape());
                builder.Add(knobs, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, e.points[size_t(k)])).Shape());
            }
        }
        const Quantity_Color gray(0.20, 0.22, 0.26, Quantity_TOC_RGB);  // (dark: seen on any part of the background)
        show(handles, gray, 0);
        if (TopoDS_Iterator(knobs).More()) {
            Handle(AIS_Shape) rings = new AIS_Shape(knobs);
            rings->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O, gray, 2.5));
            ctx->Display(rings, AIS_WireFrame, -1, Standard_False);
            ctx->SetZLayer(rings, Graphic3d_ZLayerId_Topmost);
            myViewer->showOnlyHere(rings);
            mySketchShown.push_back(rings);
        }
    }
    // (Much thicker than the other objects' edges: the sketch's own are not mistaken for them.)
    show(drawing, occColor(gTheme.lines), 2.0);
    show(fixed, kSketchFixedColor, 2.0);
    show(drawingAux, occColor(gTheme.lines), 2.0, true);
    show(fixedAux, kSketchFixedColor, 2.0, true);
    // Hover, then the selection / picks over it.
    // (auxiliary curves stay dashed).
    auto showRefs = [&](const std::vector<sketch::Ref>& refs, const Quantity_Color& color) {
        TopoDS_Compound plain = compound(), dashed = compound();
        for (const sketch::Ref& r : refs) {
            const bool aux = r.part == sketch::Ref::Part::Curve && r.element >= 0 && mySketch.elements[r.element].auxiliary;
            const TopoDS_Shape shape = shapeOf(r);
            if (!shape.IsNull()) builder.Add(aux ? dashed : plain, shape);
        }
        show(plain, color, 3.0);
        show(dashed, color, 3.0, true);
    };
    if (mySketchHover && mySketchHover->ref) showRefs({*mySketchHover->ref}, occColor(gTheme.hover));
    const std::vector<sketch::Ref>& chosen = mySketchTool >= SketchTool::Coincident ? mySketchPicks : mySketchSelection;
    if (!chosen.empty()) showRefs(chosen, occColor(gTheme.channels[myActiveChannel]));
    // The constraints' symbols, next to their curves (a point on a curve: at the point).
    const double step = myViewer->view()->Convert(int(18 * myViewer->devicePixelRatioF()));
    std::map<int, int> count;  // symbols already next to each element
    auto label = [&](int constraint, const gp_Pnt2d& at, const QString& text, bool selected) {
        Handle(AIS_TextLabel) l = new AIS_TextLabel();
        l->SetText(TCollection_ExtendedString(text.toUtf8().constData(), Standard_True));
        l->SetPosition(sketch::toSpace(mySketch, at));
        l->SetFont("DejaVu Sans");
        l->SetHeight(17 * myViewer->devicePixelRatioF());
        l->SetFontAspect(Font_FA_Bold);
        l->SetHJustification(Graphic3d_HTA_CENTER);
        l->SetVJustification(Graphic3d_VTA_CENTER);
        l->SetColor(selected ? occColor(gTheme.channels[myActiveChannel])
                    : mySketchHover && mySketchHover->constraint == constraint ? occColor(gTheme.hover)
                                                                               : kSketchConstraintColor);
        ctx->Display(l, 0, -1, Standard_False);
        ctx->SetZLayer(l, Graphic3d_ZLayerId_Topmost);
        myViewer->showOnlyHere(l);
        mySketchShown.push_back(l);
        mySketchLabelPixels.push_back({constraint, myViewer->pixelOf(sketch::toSpace(mySketch, at))});
    };
    for (int i = 0; i < int(mySketch.constraints.size()); ++i) {
        const sketch::Constraint& c = mySketch.constraints[i];
        const bool selected = mySketchSelectedConstraints.count(i) > 0;
        const QString symbol = constraintSymbol(c.type);
        if (sketch::isDimension(c.type)) {
            const Quantity_Color color = selected ? occColor(gTheme.channels[myActiveChannel])
                                         : mySketchHover && mySketchHover->constraint == i ? occColor(gTheme.hover)
                                         : c.measure ? kSketchMeasureColor
                                                     : kSketchConstraintColor;
            const Handle(PrsDim_Dimension) dim = sketchDimension(c, color);
            if (dim.IsNull()) continue;
            ctx->Display(dim, 0, -1, Standard_False);
            ctx->SetZLayer(dim, Graphic3d_ZLayerId_Topmost);
            myViewer->showOnlyHere(dim);
            mySketchShown.push_back(dim);
            mySketchLabelPixels.push_back({i, myViewer->pixelOf(dim->GetTextPosition())});
            // Its value's box (screen text, 16 px high): a click anywhere on it picks
            // the dimension, before anything else.
            {
                const double ratio = myViewer->devicePixelRatioF();
                const double shown = c.measure ? sketch::measured(mySketch, c) : c.value;
                const int chars = QString::asprintf("%.6g", shown).size();
                const QPointF center = myViewer->pixelOf(dim->GetTextPosition());
                const double w = (chars * 10 + 16) * ratio, h = 26 * ratio;
                mySketchDimensionBoxes.push_back({i, QRectF(center.x() - w / 2, center.y() - h / 2, w, h)});
            }
            continue;
        }
        if (c.type == sketch::Constraint::Type::Anchor) {
            const gp_Pnt2d p = sketch::pointOf(mySketch, c.first);
            label(i, gp_Pnt2d(p.X() - step * 0.7, p.Y() - step * 0.7), symbol, selected);
            continue;
        }
        if (c.type == sketch::Constraint::Type::Coincident) {
            if (c.second.isPoint()) continue;  // two points: they are one
            const gp_Pnt2d p = sketch::pointOf(mySketch, c.first);
            label(i, gp_Pnt2d(p.X() + step * 0.7, p.Y() + step * 0.7), symbol, selected);
            continue;
        }
        // On a handle line: its symbol at its middle, off to its left.
        bool onHandle = false;
        for (const sketch::Ref* r : {&c.first, &c.second}) {
            if (r->part != sketch::Ref::Part::Handle || (r == &c.second && constraintArity(c.type) != 2)) continue;
            gp_Pnt2d a, b;
            if (!sketch::lineEnds(mySketch, *r, a, b) || a.Distance(b) < 1e-12) continue;
            const gp_Vec2d along = gp_Vec2d(a, b).Normalized();
            label(i, gp_Pnt2d((a.XY() + b.XY()) / 2).Translated(gp_Vec2d(-along.Y(), along.X()) * step), symbol, selected);
            onHandle = true;
        }
        if (onHandle) continue;
        std::vector<int> elements{c.first.element};
        if (constraintArity(c.type) == 2) elements.push_back(c.second.element);
        for (int index : elements) {
            if (index < 0 || index >= int(mySketch.elements.size())) continue;
            const sketch::Element& e = mySketch.elements[index];
            const double t = e.type == sketch::Element::Type::Circle ? 0.125 : 0.5;
            const gp_Pnt2d at = sketch::pointOn(e, t);
            // Off the curve (to its left, or outside a circle), then along it.
            const gp_Pnt2d ahead = sketch::pointOn(e, std::min(1.0, t + 0.01));
            const gp_Pnt2d behind = sketch::pointOn(e, std::max(0.0, t - 0.01));
            gp_Vec2d tangent(behind, ahead);
            if (tangent.Magnitude() < 1e-15) continue;
            tangent.Normalize();
            gp_Vec2d normal(-tangent.Y(), tangent.X());
            if (e.type != sketch::Element::Type::Segment) normal = gp_Vec2d(e.c, at).Normalized();
            const int k = count[index]++;
            const gp_Pnt2d place = at.Translated(normal * step + tangent * (1.5 * step * k));
            label(i, place, symbol, selected);
        }
    }
    // The element being drawn, up to the cursor.
    if (mySketchCursor) {
        using E = sketch::Element;
        const gp_Pnt2d c = *mySketchCursor;
        TopoDS_Compound rubber = compound();
        E e;
        bool element = false;
        if ((mySketchTool == SketchTool::Segment || mySketchTool == SketchTool::Arc) && mySketchClicks.size() == 1) {
            e.type = E::Type::Segment;  // an arc: start to end, before its third point
            e.a = mySketchClicks[0];
            e.b = c;
            element = true;
        } else if (mySketchTool == SketchTool::Arc && mySketchClicks.size() == 2) {
            element = sketch::arcThrough(mySketchClicks[0], mySketchClicks[1], c, e);
        } else if (mySketchTool == SketchTool::Circle && mySketchClicks.size() == 1) {
            e.type = E::Type::Circle;
            e.c = mySketchClicks[0];
            e.r = mySketchClicks[0].Distance(c);
            element = true;
        } else if (mySketchTool == SketchTool::Rectangle && mySketchClicks.size() == 1) {
            const gp_Pnt2d p0 = mySketchClicks[0];
            const gp_Pnt2d corners[4] = {p0, gp_Pnt2d(c.X(), p0.Y()), c, gp_Pnt2d(p0.X(), c.Y())};
            for (int k = 0; k < 4; ++k) {
                E side;
                side.a = corners[k];
                side.b = corners[(k + 1) % 4];
                const TopoDS_Shape edge = sketch::edgeOf(mySketch, side);
                if (!edge.IsNull()) builder.Add(rubber, edge);
            }
        } else if (mySketchTool == SketchTool::Ellipse && mySketchClicks.size() == 1) {
            e.type = E::Type::Segment;  // the first axis
            e.a = mySketchClicks[0];
            e.b = c;
            element = true;
        } else if (mySketchTool == SketchTool::Ellipse && mySketchClicks.size() == 2) {
            e.type = E::Type::Ellipse;
            e.c = mySketchClicks[0];
            e.a = mySketchClicks[1];
            const gp_Vec2d axis(e.c, e.a);
            if (axis.Magnitude() > 1e-12) e.r = std::abs(axis.Normalized().Crossed(gp_Vec2d(e.c, c)));
            element = true;
        } else if (mySketchTool == SketchTool::Bezier && !mySketchClicks.empty()) {
            // The path so far; dragging from the last node: its handle (both sides shown), else a piece to the cursor.
            std::vector<gp_Pnt2d> nodes = mySketchClicks;
            std::vector<gp_Vec2d> handles = mySketchHandles;
            handles.resize(nodes.size(), gp_Vec2d(0, 0));
            const bool dragging = (QGuiApplication::mouseButtons() & Qt::LeftButton) &&
                                  (cursorPixel() - mySketchFirstPixel).manhattanLength() > 8;
            if (dragging) handles.back() = gp_Vec2d(nodes.back(), c);
            else if (c.Distance(nodes.back()) > 1e-12) {
                nodes.push_back(c);
                handles.push_back(gp_Vec2d(0, 0));
            }
            if (nodes.size() >= 2) {
                e = bezierPath(nodes, handles);
                element = true;
            }
            for (size_t k = 0; k < mySketchClicks.size(); ++k) {
                const gp_Pnt2d q = mySketchClicks[k];
                builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, q)).Shape());
                if (handles[k].Magnitude() > 1e-12)
                    for (double side : {1.0, -1.0}) {
                        E line;
                        line.a = q;
                        line.b = q.Translated(handles[k] * side);
                        const TopoDS_Shape edge = sketch::edgeOf(mySketch, line);
                        if (!edge.IsNull()) builder.Add(rubber, edge);
                        builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, line.b)).Shape());
                    }
            }
        } else if ((mySketchTool == SketchTool::Spline || mySketchTool == SketchTool::BSpline) && !mySketchClicks.empty()) {
            e.type = E::Type::Spline;
            e.interpolate = mySketchTool == SketchTool::Spline;
            e.points = mySketchClicks;
            if (c.Distance(e.points.back()) > 1e-12) e.points.push_back(c);
            element = e.points.size() >= 2;
            for (const gp_Pnt2d& q : mySketchClicks) builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, q)).Shape());
            if (!e.interpolate)  // the control polygon
                for (size_t k = 1; k < e.points.size(); ++k) {
                    E side;
                    side.a = e.points[k - 1];
                    side.b = e.points[k];
                    const TopoDS_Shape edge = sketch::edgeOf(mySketch, side);
                    if (!edge.IsNull()) builder.Add(rubber, edge);
                }
        }
        if (element) {
            const TopoDS_Shape edge = sketch::edgeOf(mySketch, e);
            if (!edge.IsNull()) builder.Add(rubber, edge);
        }
        builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, c)).Shape());
        show(rubber, previewColor(), 0.5);
    }
    ctx->UpdateCurrentViewer();
}

/// Leaves the sketch mode: on accept, the sketch becomes an object (one undo
/// step; nothing if it is empty); the toolbars come back.
void MainWindow::finishSketch(bool accept) {
    DLOG_SLOW("MainWindow::finishSketch");
    scheduleKeyHints();
    if (!mySketching) return;
    if (accept) finishSketchSpline();  // a spline being drawn is kept
    if (mySketchTool == SketchTool::Project) {
        setSubShapeTypes({});
        myViewer->context()->SetPixelTolerance(3);
        myViewer->context()->ClearDetected(Standard_False);
    }
    mySketchTool = SketchTool::None;
    mySketching = false;
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchChainStart.reset();
    mySketchCursor.reset();
    mySketchHover.reset();
    mySketchPress.reset();
    mySketchPicks.clear();
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    mySketchUndo.clear();
    updateSketchDisplay();  // removes the sketch's drawing
    for (Viewer* v : myViews) {
        v->setSketchMode(false);
        v->setHoverEnabled(myHoverAct->isChecked());
    }
    mySketchBar->hide();
    for (QToolBar* bar : mySketchHiddenBars) bar->show();
    mySketchHiddenBars.clear();
    if (myToolTabs) myToolTabs->show();
    for (QAction* a : mySketchDisabledActs) a->setEnabled(true);
    mySketchDisabledActs.clear();
    mySketchDock->hide();
    myDock->raise();  // the Tree in front again (not another panel tabbed with it)
    // (the sketch's tree stays in its panel, hidden with it)
    mySketchTree->clear();
    myTreePage->show();
    if (QTreeWidgetItem* it = mySketchEdited ? itemFor(mySketchEdited) : nullptr) {
        it->setData(0, Qt::UserRole + 41, QVariant());  // (its own look again)
        applyRemakeStyle(it, mySketchEdited);
    }
    updateDisplayActions();
    statusBar()->clearMessage();
    dlog::write("sketch", QString("finish (%1, %2 elements, %3 constraints)")
                              .arg(accept ? "OK" : "Cancel")
                              .arg(mySketch.elements.size())
                              .arg(mySketch.constraints.size()));
    Part* edited = mySketchEdited;
    mySketchEdited = nullptr;
    if (edited) updateVisibility();  // shown again
    if (!accept) return;
    QString error;
    std::vector<int> auxiliary;
    // Empty: an empty shape (a plane prepared for later), like any empty object.
    TopoDS_Compound empty;
    BRep_Builder().MakeCompound(empty);
    const TopoDS_Shape shape = mySketch.elements.empty() ? TopoDS_Shape(empty) : sketch::build(mySketch, &error, &auxiliary);
    if (shape.IsNull()) {
        QMessageBox::warning(this, "Sketch", "The sketch makes no shape: " + error);
        return;
    }
    if (edited) {  // the same object, its new lines (where it was placed: none now)
        updateSketchObject(edited, mySketch, shape, auxiliary);
        QJsonObject entry{{"kind", "sketch"}, {"title", "Edit sketch"}, {"changed", QJsonArray{journalRef(edited)}}};
        if (!mySketchSnapRefs.isEmpty()) {
            entry["inputs"] = QJsonArray{QJsonObject{{"label", "Snapped to"}, {"items", mySketchSnapRefs}}};
            for (const QJsonValue& v : mySketchSnapRefs)
                if (const qint64 uid = v.toObject()["uid"].toInteger(); uid != edited->uid)
                    if (std::find(edited->parents.begin(), edited->parents.end(), uid) == edited->parents.end())
                        edited->parents.push_back(uid);
        }
        addJournal(entry);
        setModified(true);
        return;
    }
    const std::set<int> before = partIds();
    makeSketchObject(mySketch, shape, auxiliary, QString());
    // Its plane / origin and what it was snapped to: the sketch's inputs and parents.
    QJsonArray inputs = mySketchInputs;
    if (!mySketchSnapRefs.isEmpty()) inputs.append(QJsonObject{{"label", "Snapped to"}, {"items", mySketchSnapRefs}});
    std::vector<qint64> parents;
    for (const QJsonValue& f : inputs)
        for (const QJsonValue& v : f.toObject()["items"].toArray())
            if (const qint64 uid = v.toObject()["uid"].toInteger()) parents.push_back(uid);
    QJsonObject entry{{"kind", "sketch"}, {"title", "New sketch"}};
    if (!inputs.isEmpty()) entry["inputs"] = inputs;
    journalAction(entry, before, parents);
    mySketchInputs = QJsonArray();
}

Part* MainWindow::makeSketchObject(const sketch::Sketch& s, const TopoDS_Shape& shape, const std::vector<int>& auxiliary,
                                   const QString& name) {
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Sketch;
    ++myCounters[PrimKind::Sketch];
    part->name = name.isEmpty() ? QString("Sketch_%1").arg(myCounters[PrimKind::Sketch]) : name;
    part->color = occColor(gTheme.lines);  // lines, like new edges and wires
    part->display = kShowPoints | kShowEdges;  // its points (ends, centers) shown too
    part->sketch = sketch::toJson(s);
    part->setShape(shape);
    part->dashedEdges = auxiliary;
    if (parametricMode()) part->remake = QJsonObject{{"op", "Sketch"}};  // made again from its sources
    addPart(std::move(part));
    return myParts.back().get();
}

void MainWindow::updateSketchObject(Part* part, const sketch::Sketch& s, const TopoDS_Shape& shape,
                                    const std::vector<int>& auxiliary) {
    refreshGeometry(part, [&] {
        part->placement = gp_Trsf();  // (the plane was moved with it)
        part->sketch = sketch::toJson(s);
        part->setShape(shape);
        part->dashedEdges = auxiliary;
    });
    markDescendantsStale({part->uid});
    updateVisibility();
}

/// A small dialog asking numbers (and, for a dimension, whether it only
/// measures); false if cancelled or a field is not a number.
bool MainWindow::askSketchValues(const QString& title, std::vector<std::pair<QString, double>>& values, bool* measure,
                                 std::vector<QString>* expressions) {
    DLOG_SLOW("MainWindow::askSketchValues");
    // Sketches are parametric by nature: a parameter typed stays a reference ("h=10").
    const QScopedValueRollback keep(myKeepReferences, expressions != nullptr);
    QDialog dialog(this);
    dialog.setWindowTitle(title);
    auto* form = new QFormLayout(&dialog);
    std::vector<NumberEdit*> edits;
    for (size_t i = 0; i < values.size(); ++i) {
        auto* edit = new NumberEdit(values[i].second, &dialog);
        if (expressions && i < expressions->size() && !(*expressions)[i].isEmpty()) {
            const QString& e = (*expressions)[i];
            edit->setText(expr::isName(e) ? e + "=" + NumberEdit::format(values[i].second) : e);
        }
        form->addRow(values[i].first, edit);
        edits.push_back(edit);
    }
    QCheckBox* measureBox = nullptr;
    if (measure) {
        measureBox = new QCheckBox("Measure only", &dialog);
        measureBox->setChecked(*measure);
        form->addRow(measureBox);
        auto enable = [&edits, measureBox] {
            for (NumberEdit* e : edits) e->setEnabled(!measureBox->isChecked());
        };
        connect(measureBox, &QCheckBox::toggled, &dialog, enable);
        enable();
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!edits.empty()) {
        edits[0]->setFocus();
        edits[0]->selectAll();
    }
    // Placed near the cursor.
    dialog.adjustSize();
    dialog.move(QCursor::pos() + QPoint(16, 16));
    while (true) {
        if (dialog.exec() != QDialog::Accepted) return false;
        bool ok = true;
        for (size_t i = 0; i < edits.size() && ok; ++i) {
            emit edits[i]->editingFinished();  // ("h = 10": h set before it is read)
            values[i].second = edits[i]->value(&ok);
            if (expressions) {
                if (expressions->size() <= i) expressions->resize(i + 1);
                double plain = 0;
                const QString text = edits[i]->text().trimmed();
                const QString reference = NumberEdit::referenceIn(text);
                (*expressions)[i] = NumberEdit::parse(text, plain) ? QString() : reference.isEmpty() ? text : reference;
            }
        }
        if (measure) *measure = measureBox->isChecked();
        if (ok || (measure && *measure)) return true;
        showError(title + ": not a number.");
    }
}

/// Double click on a dimension (its value, or measure only) or an anchor (its
/// position): changed and solved, refused if the constraints cannot hold.
void MainWindow::editSketchConstraint(int index) {
    DLOG_SLOW("MainWindow::editSketchConstraint");
    if (index < 0 || index >= int(mySketch.constraints.size())) return;
    using C = sketch::Constraint::Type;
    const sketch::Sketch before = mySketch;
    sketch::Constraint& c = mySketch.constraints[index];
    if (sketch::isDimension(c.type)) {
        bool measure = c.measure;
        std::vector<std::pair<QString, double>> values{
            {c.type == C::Angle ? "Angle (degrees)" : "Value", c.measure ? sketch::measured(mySketch, c) : c.value}};
        std::vector<QString> expressions{c.expression};
        if (!askSketchValues(constraintName(c.type), values, &measure, &expressions)) return;
        c.measure = measure;
        if (!measure) {
            c.value = values[0].second;
            c.expression = expressions[0];
        }
    } else if (c.type == C::Anchor) {
        const gp_Pnt at = sketch::toSpace(mySketch, c.target);
        std::vector<std::pair<QString, double>> values{{"X", at.X()}, {"Y", at.Y()}, {"Z", at.Z()}};
        if (!askSketchValues(constraintName(c.type), values, nullptr)) return;
        const gp_Pnt target(values[0].second, values[1].second, values[2].second);
        if (gp_Pln(mySketch.plane).Distance(target) > 1e-7 * std::max(1.0, target.Distance(gp::Origin()))) {
            showError("Anchor: this position is not on the sketch's plane.");
            return;
        }
        c.target = sketch::toPlane(mySketch, target);
    } else {
        return;
    }
    const C type = c.type;
    if (!sketch::solve(mySketch)) {
        mySketch = before;
        showError(QString("%1: not changed, it conflicts with the other constraints.").arg(constraintName(type)));
        updateSketchDisplay();
        return;
    }
    mySketchUndo.push_back(before);
    sketchChanged();
}

/// The dimension showing a sketch's distance, radius or angle (lines and arrows
/// on the sketch's plane, its value as screen text), null if it cannot be drawn.
Handle(PrsDim_Dimension) MainWindow::sketchDimension(const sketch::Constraint& c, const Quantity_Color& color) {
    using C = sketch::Constraint::Type;
    const double pixel = myViewer->view()->Convert(int(myViewer->devicePixelRatioF()));  // model units per pixel
    const gp_Pln plane(mySketch.plane);
    auto space = [this](const gp_Pnt2d& p) { return sketch::toSpace(mySketch, p); };
    Handle(PrsDim_Dimension) dim;
    try {
        switch (c.type) {
            case C::Distance:
            case C::HorizontalDistance:
            case C::VerticalDistance: {
                const gp_Pnt2d p = sketch::pointOf(mySketch, c.first);
                gp_Pnt2d q;
                if (c.second.isPoint()) {
                    q = sketch::pointOf(mySketch, c.second);
                } else {  // the foot of the point on the segment's line
                    const sketch::Element& l = mySketch.elements[c.second.element];
                    const gp_Vec2d d(l.a, l.b);
                    if (d.Magnitude() < 1e-15) return dim;
                    const double t = gp_Vec2d(l.a, p).Dot(d) / d.SquareMagnitude();
                    q = l.a.Translated(d * t);
                }
                if (sketch::measured(mySketch, c) < 1e-12) return dim;
                Handle(PrsDim_LengthDimension) length = new PrsDim_LengthDimension(space(p), space(q), plane);
                if (c.type == C::HorizontalDistance) length->SetDirection(mySketch.plane.XDirection());
                if (c.type == C::VerticalDistance) length->SetDirection(mySketch.plane.YDirection());
                length->SetFlyout(-28 * pixel);  // on the other side than the constraints' symbols
                dim = length;
                break;
            }
            case C::Radius: {
                const sketch::Element& e = mySketch.elements[c.first.element];
                const double r = sketch::radiusOf(e);
                if (r < 1e-12) return dim;
                const gp_Circ circle(gp_Ax2(space(e.c), mySketch.plane.Direction(), mySketch.plane.XDirection()), r);
                const gp_Pnt anchor = space(sketch::pointOn(e, e.type == sketch::Element::Type::Circle ? 0.125 : 0.5));
                dim = new PrsDim_RadiusDimension(circle, anchor);
                break;
            }
            case C::Angle: {
                const sketch::Element& e1 = mySketch.elements[c.first.element];
                const sketch::Element& e2 = mySketch.elements[c.second.element];
                const gp_Vec2d d1(e1.a, e1.b), d2(e2.a, e2.b);
                const double den = d1.Crossed(d2);
                if (std::abs(den) < 1e-12 * d1.Magnitude() * d2.Magnitude()) return dim;  // parallel
                const double t = gp_Vec2d(e1.a, e2.a).Crossed(d2) / den;
                const gp_Pnt2d corner = e1.a.Translated(d1 * t);
                // The first segment's far end; the second's direction as the
                // constraint takes it (the angle shown is the one constrained).
                const bool firstFromB = corner.Distance(e1.b) >= corner.Distance(e1.a);
                const gp_Pnt2d f1 = firstFromB ? e1.b : e1.a;
                gp_Vec2d u2 = c.reversed ? d2.Reversed() : d2;
                if (!firstFromB) u2.Reverse();  // the first taken backwards: the second too
                const double reach = std::max(corner.Distance(e2.a), corner.Distance(e2.b));
                const gp_Pnt2d f2 = corner.Translated(u2.Normalized() * reach);
                if (corner.Distance(f1) < 1e-12 || corner.Distance(f2) < 1e-12) return dim;
                dim = new PrsDim_AngleDimension(space(f1), space(corner), space(f2));
                break;
            }
            default: return dim;
        }
        Handle(Prs3d_DimensionAspect) aspect = new Prs3d_DimensionAspect();
        aspect->MakeText3d(false);  // screen text: same size at any zoom
        aspect->MakeUnitsDisplayed(false);
        aspect->SetValueStringFormat("%.6g");
        aspect->TextAspect()->SetHeight(16);
        aspect->SetCommonColor(color);
        aspect->ArrowAspect()->SetLength(gArrowPixels * pixel);
        aspect->SetExtensionSize(12 * pixel);  // the defaults are model units (6), far too long here
        aspect->SetArrowTailSize(12 * pixel);
        aspect->SetTextHorizontalPosition(Prs3d_DTHP_Center);
        aspect->SetArrowOrientation(Prs3d_DAO_Fit);
        dim->SetDimensionAspect(aspect);
        if (c.hasText) dim->SetTextPosition(space(c.textAt));
        dim->SetInfiniteState(true);
    } catch (const Standard_Failure&) {
        dim.Nullify();
    }
    return dim;
}

/// Project an edge: the edge of another object under the cursor, projected
/// onto the sketch's plane, becomes an element, its points anchored (its
/// radius fixed for a circle). Straight edges, and circles / arcs parallel to
/// the plane.
/// A sketch's plane: the planar face's (upright: Y up, X to the right), through the origin brought onto it; X /
/// Y given by straight edges in the plane (one: the other follows; both: perpendicular, their order sets the side).
bool MainWindow::sketchPlaneFrom(const TopoDS_Shape& face, const TopoDS_Shape& origin, const TopoDS_Shape& xEdge,
                                 const TopoDS_Shape& yEdge, gp_Ax3& plane, QString& error) {
    if (face.IsNull() || face.ShapeType() != TopAbs_FACE) {
        error = "Click a planar face.";
        return false;
    }
    BRepAdaptor_Surface surface(TopoDS::Face(face));
    if (surface.GetType() != GeomAbs_Plane) {
        error = "The face is not planar.";
        return false;
    }
    const gp_Ax3 position = surface.Plane().Position();
    const gp_Dir normal = face.Orientation() == TopAbs_REVERSED ? -position.Direction() : position.Direction();
    // The origin gives the plane's position, the face only its orientation (issue 183); no origin: the face's
    // center (at the middle of its parameters).
    gp_Pnt onPlane;
    if (origin.IsNull()) {
        double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
        BRepTools::UVBounds(TopoDS::Face(face), u0, u1, v0, v1);
        onPlane = surface.Value((u0 + u1) / 2, (v0 + v1) / 2);
    } else {
        onPlane = pointOf(origin);
    }
    gp_Vec xdir, ydir;
    gp_Pnt start;
    const bool hasX = !xEdge.IsNull(), hasY = !yEdge.IsNull();
    if (hasX && !edgeVector(xEdge, start, xdir)) error = "The X direction must be a straight edge.";
    else if (hasY && !edgeVector(yEdge, start, ydir)) error = "The Y direction must be a straight edge.";
    auto inPlane = [&](const gp_Vec& v) { return std::abs(v.Normalized().Dot(gp_Vec(normal))) < 1e-6; };
    if (error.isEmpty() && hasX && !inPlane(xdir)) error = "The X direction is not in the plane.";
    if (error.isEmpty() && hasY && !inPlane(ydir)) error = "The Y direction is not in the plane.";
    if (error.isEmpty() && hasX && hasY && std::abs(xdir.Normalized().Dot(ydir.Normalized())) > 1e-6)
        error = "The X and Y directions are not perpendicular.";
    if (!error.isEmpty()) return false;
    plane = sketch::uprightPlane(onPlane, normal);
    if (hasX && hasY) plane = gp_Ax3(onPlane, gp_Dir(xdir.Crossed(ydir)), gp_Dir(xdir));
    else if (hasX) plane = gp_Ax3(onPlane, normal, gp_Dir(xdir));
    else if (hasY) plane = gp_Ax3(onPlane, normal, gp_Dir(ydir.Crossed(gp_Vec(normal))));
    return true;
}

/// An edge brought onto a sketch's plane: a segment, a circle / arc parallel to the plane, else its exact projection
/// (a fixed curve); the parts to anchor where they are, and whether its radius is to be held.
bool edgeToSketchElement(const sketch::Sketch& s, const TopoDS_Edge& edge, sketch::Element& e,
                         std::vector<sketch::Ref::Part>& anchored, bool& radius, QString& error) {
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    BRepAdaptor_Curve curve(edge);
    const gp_Dir normal = s.plane.Direction();
    auto flat = [&s](const gp_Pnt& p) { return sketch::toPlane(s, p); };
    anchored.clear();
    radius = false;
    // What the curve really is: a B-spline (often so in STEP files) may be a
    // straight line or a circle; recognized from points along it.
    GeomAbs_CurveType type = curve.GetType();
    gp_Circ fitted;
    if (type != GeomAbs_Line && type != GeomAbs_Circle) {
        const double t0 = curve.FirstParameter(), t1 = curve.LastParameter();
        std::vector<gp_Pnt> samples;
        for (int k = 0; k <= 24; ++k) samples.push_back(curve.Value(t0 + (t1 - t0) * k / 24));
        const gp_Pnt first = samples.front(), last = samples.back();
        double size = 0;
        for (const gp_Pnt& q : samples) size = std::max(size, q.Distance(first));
        const double tolerance = std::max(1e-7, 1e-6 * size);
        bool straight = first.Distance(last) > tolerance;
        for (const gp_Pnt& q : samples)
            if (straight && gp_Lin(first, gp_Dir(gp_Vec(first, last))).Distance(q) > tolerance) straight = false;
        if (straight) {
            type = GeomAbs_Line;
        } else {
            // A circle through three of its points (a quarter apart when it is closed).
            const gp_Pnt a = samples[0], b = samples[first.Distance(last) < tolerance ? 8 : 12],
                         c = samples[first.Distance(last) < tolerance ? 16 : 24];
            GC_MakeCircle circle(a, b, c);
            if (circle.IsDone()) {
                const gp_Circ candidate = circle.Value()->Circ();
                bool round = true;
                for (const gp_Pnt& q : samples)
                    if (std::abs(q.Distance(candidate.Location()) - candidate.Radius()) > tolerance ||
                        std::abs(gp_Vec(candidate.Location(), q).Dot(gp_Vec(candidate.Axis().Direction()))) > tolerance)
                        round = false;
                if (round) {
                    type = GeomAbs_Circle;
                    fitted = candidate;
                    // Its turning sense: that of the curve (the axis follows it).
                    const gp_Vec turn = gp_Vec(candidate.Location(), samples[0]).Crossed(gp_Vec(candidate.Location(), samples[1]));
                    if (turn.Dot(gp_Vec(fitted.Axis().Direction())) < 0) fitted.SetAxis(fitted.Axis().Reversed());
                }
            }
        }
    } else if (type == GeomAbs_Circle) {
        fitted = curve.Circle();
    }
    if (type == GeomAbs_Line) {
        e.type = E::Type::Segment;
        e.a = flat(curve.Value(curve.FirstParameter()));
        e.b = flat(curve.Value(curve.LastParameter()));
        anchored = {P::Start, P::End};
    } else if (type == GeomAbs_Circle && fitted.Axis().Direction().IsParallel(normal, 1e-6)) {
        const gp_Pnt start = curve.Value(curve.FirstParameter()), end = curve.Value(curve.LastParameter());
        const bool full = start.Distance(end) < 1e-7 * std::max(1.0, fitted.Radius());
        if (full) {
            e.type = E::Type::Circle;
            e.c = flat(fitted.Location());
            e.r = fitted.Radius();
            anchored = {P::Center};
            radius = true;
        } else {
            e.type = E::Type::Arc;
            e.c = flat(fitted.Location());
            // The curve turns counterclockwise around its axis from start to end: the
            // same on the sketch's plane if the axis points the same way, else reversed.
            const bool same = fitted.Axis().Direction().Dot(normal) > 0;
            e.a = flat(same ? start : end);
            e.b = flat(same ? end : start);
            anchored = {P::Center, P::Start, P::End};
        }
    } else {
        // Any other curve (a free B-spline, a tilted circle...): its exact projection,
        // a fixed curve of the sketch.
        try {
            double first = 0, last = 0;
            const Handle(Geom_Curve) c3d = BRep_Tool::Curve(edge, first, last);
            if (c3d.IsNull()) throw Standard_Failure("no 3D curve");
            const gp_Pln pln(s.plane);
            const Handle(Geom_Curve) projected = GeomProjLib::ProjectOnPlane(new Geom_TrimmedCurve(c3d, first, last),
                                                                             new Geom_Plane(pln), normal, Standard_True);
            const Handle(Geom2d_Curve) flat2d = GeomAPI::To2d(projected, pln);
            const Handle(Geom2d_BSplineCurve) spline = Geom2dConvert::CurveToBSplineCurve(flat2d);
            if (spline.IsNull()) throw Standard_Failure("no B-spline");
            e = sketch::curveElement(spline);
        } catch (const Standard_Failure& failure) {
            dlog::write("sketch", QString("project: failed (%1)").arg(failure.GetMessageString()));
            error = "its projection could not be made";
            return false;
        }
        anchored.clear();  // a fixed curve: nothing to anchor
    }
    if (sketch::edgeOf(s, e).IsNull()) {
        error = "its projection is a point";
        return false;
    }
    return true;
}

void MainWindow::projectIntoSketch(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::projectIntoSketch");
    const auto& ctx = myViewer->context();
    ctx->MoveTo(pixel.x(), pixel.y(), myViewer->view(), Standard_False);
    TopoDS_Shape picked;
    if (ctx->HasDetected())
        if (const auto brep = Handle(StdSelect_BRepOwner)::DownCast(ctx->DetectedOwner()); !brep.IsNull() && brep->HasShape())
            picked = brep->Shape();
    dlog::write("sketch", QString("project at %1,%2: %3").arg(pixel.x()).arg(pixel.y())
                              .arg(picked.IsNull() ? QString("nothing") : QString("shape type %1").arg(int(picked.ShapeType()))));
    if (picked.IsNull() || (picked.ShapeType() != TopAbs_EDGE && picked.ShapeType() != TopAbs_FACE &&
                            picked.ShapeType() != TopAbs_VERTEX)) {
        showError("Project: click a point, an edge or a face of another object.");
        return;
    }
    QString why;
    const sketch::Sketch before = mySketch;
    const Part* owner = partOf(itemOf(ctx->DetectedInteractive()));
    if (picked.ShapeType() == TopAbs_VERTEX) {  // a point: a point of the sketch, anchored
        projectVertexIntoSketch(TopoDS::Vertex(picked), owner);
    } else if (picked.ShapeType() == TopAbs_FACE) {  // a face: its intersection with the sketch's plane
        TopoDS_Shape section;
        try {
            BRepAlgoAPI_Section cut(picked, gp_Pln(mySketch.plane));
            if (cut.IsDone()) section = cut.Shape();
        } catch (const Standard_Failure&) {
        }
        int made = 0;
        for (TopExp_Explorer e(section, TopAbs_EDGE); e.More(); e.Next())
            if (projectEdgeIntoSketch(TopoDS::Edge(e.Current()), owner, why)) ++made;
        if (made == 0) {
            showError("Project: this face does not meet the sketch's plane.");
            mySketch = before;
            return;
        }
    } else if (!projectEdgeIntoSketch(TopoDS::Edge(picked), owner, why)) {
        showError("Project an edge: " + why + ".");
        return;
    }
    mySketchUndo.push_back(before);
    mySketchUndoOrder.push_back('S');
    sketch::solve(mySketch);
    dlog::write("sketch", "edge projected");
    sketchChanged();
    setSketchTool(SketchTool::None);  // (projected: the tool is left)
}

/// Every edge of the objects selected in the study's tree projected into the sketch (one undo step); false: nothing
/// selected.
bool MainWindow::projectSelectionIntoSketch() {
    DLOG_SLOW("MainWindow::projectSelectionIntoSketch");
    std::vector<Part*> parts;
    for (Part* p : selectedObjects())
        if (p != mySketchEdited && !isViewAid(p->kind) && !p->shape.IsNull()) parts.push_back(p);
    if (parts.empty()) return false;
    const sketch::Sketch before = mySketch;
    int made = 0, refused = 0;
    QString why;
    for (Part* p : parts) {
        const TopTools_IndexedMapOfShape& edges = subShapeMap(p, TopAbs_EDGE);
        if (edges.Extent() == 0) {  // a point (O, any point): a point of the sketch, anchored where it projects
            const TopTools_IndexedMapOfShape& vertices = subShapeMap(p, TopAbs_VERTEX);
            for (int i = 1; i <= vertices.Extent(); ++i) {
                projectVertexIntoSketch(TopoDS::Vertex(vertices(i)), p);
                ++made;
            }
            continue;
        }
        for (int i = 1; i <= edges.Extent(); ++i) {
            if (BRep_Tool::Degenerated(TopoDS::Edge(edges(i)))) continue;
            if (projectEdgeIntoSketch(TopoDS::Edge(edges(i)), p, why)) ++made;
            else ++refused;
        }
    }
    if (made == 0) {
        showError("Project: none of their edges can be projected (" + why + ").");
        return true;
    }
    mySketchUndo.push_back(before);
    mySketchUndoOrder.push_back('S');
    sketch::solve(mySketch);
    {  // projected: the selection has been used (emptied without an undo step of its own)
        const QScopedValueRollback quiet(myLoading, true);
        myTree->clearSelection();
    }
    dlog::write("sketch", QString("selection projected: %1 edge(s), %2 not").arg(made).arg(refused));
    sketchChanged();
    statusBar()->showMessage(QString("Projected: %1 edge(s)%2.").arg(made).arg(refused ? QString(", %1 seen end on (points)").arg(refused) : QString()), 4000);
    return true;
}

/// An edge of another object becomes a fixed curve of the sketch (its exact projection), anchored; false with `why`.
void MainWindow::projectVertexIntoSketch(const TopoDS_Vertex& vertex, const Part* owner) {
    const QJsonObject ref = shapeRef(owner, vertex);
    if (!ref.isEmpty() && !mySketchSnapRefs.contains(ref)) mySketchSnapRefs.append(ref);  // (journaled, a parent)
    sketch::Element e;
    e.type = sketch::Element::Type::Point;
    e.a = sketch::toPlane(mySketch, BRep_Tool::Pnt(vertex));
    if (!ref.isEmpty()) e.source = QJsonObject{{"uid", ref["uid"]}, {"type", ref["type"]}, {"index", ref["index"]}};
    mySketch.elements.push_back(e);
    sketch::Constraint c;
    c.type = sketch::Constraint::Type::Anchor;
    c.first = sketch::Ref{int(mySketch.elements.size()) - 1, sketch::Ref::Part::Start};
    c.target = e.a;
    if (!ref.isEmpty()) c.source = QJsonObject{{"uid", ref["uid"]}, {"type", ref["type"]}, {"index", ref["index"]}};
    mySketch.constraints.push_back(c);
}

bool MainWindow::projectEdgeIntoSketch(const TopoDS_Edge& edge, const Part* owner, QString& why) {
    {  // the projected edge: journaled with the sketch, its object a parent of it
        const QJsonObject ref = shapeRef(owner, edge);
        if (!ref.isEmpty() && !mySketchSnapRefs.contains(ref)) mySketchSnapRefs.append(ref);
    }
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    E e;
    std::vector<P> anchored;
    bool radius = false;
    if (!edgeToSketchElement(mySketch, edge, e, anchored, radius, why)) return false;
    // Where it comes from: made again from it on Update (a parametric sketch).
    if (const QJsonObject ref = shapeRef(owner, edge); !ref.isEmpty())
        e.source = QJsonObject{{"uid", ref["uid"]}, {"type", ref["type"]}, {"index", ref["index"]}};
    mySketch.elements.push_back(e);
    const int index = int(mySketch.elements.size()) - 1;
    for (P part : anchored) {
        sketch::Constraint c;
        c.type = sketch::Constraint::Type::Anchor;
        c.first = sketch::Ref{index, part};
        c.target = sketch::pointOf(mySketch, c.first);
        mySketch.constraints.push_back(c);
    }
    if (radius) {
        sketch::Constraint c;
        c.type = sketch::Constraint::Type::Radius;
        c.first = sketch::Ref{index, P::Curve};
        c.value = e.r;
        mySketch.constraints.push_back(c);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Meshes (Mesh menu): computed on demand, kept in memory, drawn instead of the
// object in the views where they are shown; only their settings are saved.
// ---------------------------------------------------------------------------

void MainWindow::addToBox(const Part* p, Bnd_Box& box) {
    BRepBndLib::Add(p->shape, box);
    if (p->deadMesh.isEmpty()) return;  // an imported mesh: its nodes (its shape is empty)
    MeshState* m = freshMesh(const_cast<Part*>(p));
    if (!m) return;
    for (const meshview::Mesh::Face& f : m->mesh->faces)
        for (int i = 1; i <= f.triangulation->NbNodes(); ++i) box.Add(f.triangulation->Node(i).Transformed(p->placement));
    for (const auto& polyline : m->mesh->edges)
        for (const gp_Pnt& q : polyline) box.Add(q.Transformed(p->placement));
}
