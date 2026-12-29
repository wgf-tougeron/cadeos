// MainWindow: moving with the mouse during an operation (translation, rotation, scale, extrusion).
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

// ---------------------------------------------------------------------------
// Interactive translation ("grab")
// ---------------------------------------------------------------------------

void MainWindow::tryStartMouseMode() {
    DLOG_SLOW("MainWindow::tryStartMouseMode");
    if (!myOpPanel || myGrabbing || myMouseModeDone || !myMouseModeWanted || unseenOperation()) return;  // (never for agents)
    const Op op = myOp;
    // New edge from a face (issue 225): the iso-line goes through the cursor's point on the face.
    const bool iso = op == Op::Edge && myOpPanel->currentTab() == 1;
    if (!iso && op != Op::Translation && op != Op::Rotation && op != Op::Extrusion && op != Op::Revolution &&
        op != Op::Scale && op != Op::CutPlane && op != Op::Path)
        return;
    if (op == Op::Path) {  // the chosen node's handle follows the cursor (on the plane facing the camera through it)
        const int row = myPathTable ? myPathTable->currentRow() : -1;
        if (row < 0 || row >= int(myPathHandles.size()) || row >= int(myPathNodes.size())) return;
        const bool last = row + 1 == int(myPathHandles.size()) && !myOpPanel->option("closed");
        myGrabCenter = last ? myPathHandles[size_t(row)].first : myPathHandles[size_t(row)].second;
        myGrabPathRow = row;
        myPathNodesAtGrab = myPathNodes;
        myGrabNormal = gp::DZ();
        beginGrab(false, false, false, false);
        return;
    }
    if (op == Op::CutPlane) {  // the shift: the plane goes where the cursor is, along its normal
        gp_Ax3 frame;
        double half = 0;
        if (!cutPlaneStart(myOpPanel->shape("plane"), myOpPanel->shape("point"), myGrabCenter, frame, half)) return;
        myGrabNormal = frame.Direction();
        beginGrab(false, false, false, false);
        return;
    }
    const auto shapes = myOpPanel->shapes(iso ? "faces" : "shapes");
    if (shapes.empty()) return;
    // Shapes above the preview limit: no mouse mode at all (issue 151): the values are typed.
    if (myOpPanel->hasOption("preview")) {
        TopTools_IndexedMapOfShape vertices;
        for (const TopoDS_Shape& s : shapes) TopExp::MapShapes(s, TopAbs_VERTEX, vertices);
        if (vertices.Extent() > gPreviewLimit) return;
    }
    // Revolution, rotation in its Axis tab, translation / extrusion in their Vector tab: the
    // axis / vector first (X / Y / Z: the origin's); Two points: no mouse mode.
    const int tab = myOpPanel->currentTab();
    if ((op == Op::Revolution || op == Op::Rotation) && tab == 0 && myOpPanel->shape("axis").IsNull()) return;
    if ((op == Op::Translation || op == Op::Extrusion) && tab == 1 && myOpPanel->shape("vector").IsNull()) return;
    if ((op == Op::Translation || op == Op::Extrusion) && tab == 2) return;
    if (op == Op::Translation && tab == 3) return;  // Position: typed or picked, not moved by the mouse
    if (op == Op::Extrusion && tab == 4) return;    // Along path: no mouse mode
    Bnd_Box box;
    for (const TopoDS_Shape& s : shapes) BRepBndLib::Add(s, box);
    if (box.IsVoid()) return;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    myGrabCenter = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    if (op == Op::Extrusion) {
        myGrabNormal = gp::DZ();
        for (const TopoDS_Shape& s : shapes) {
            gp_Pnt origin;
            if (s.ShapeType() == TopAbs_FACE && build::faceNormal(s, nullptr, origin, myGrabNormal, nullptr)) break;
        }
    }
    beginGrab(op == Op::Rotation || op == Op::Revolution, op == Op::Extrusion, op == Op::Scale, iso);
}

/// The mouse mode on: what it does (turns, extrudes, scales, iso-line), from the operation's values now; the cursor's
/// first move in the view starts it.
void MainWindow::beginGrab(bool rotation, bool extrude, bool scale, bool iso) {
    myGrabAxis = -1;
    myGrabRotation = rotation;
    myGrabExtrude = extrude;
    myGrabScale = scale;
    myGrabIso = iso;
    myGrabStarted = false;
    myGrabHasAngle = false;
    myGrabPassClick = false;
    myGrabStartValues = myOpPanel->values();
    myGrabbing = true;
    myViewer->context()->ClearDetected(Standard_True);  // no hover highlight while moving
    scheduleKeyHints();
}

void MainWindow::updateScaleGrab(const QPoint& pixel, bool snap) {
    const QPoint c = myViewer->pixelOf(myGrabCenter);
    double factor = std::hypot(pixel.x() - c.x(), pixel.y() - c.y()) / myGrabScaleBase;
    if (snap) factor = std::round(factor * 10) / 10;
    myGrabScaleFactor = factor;
    const int tab = myOpPanel->currentTab();
    if (tab == 0) {
        myOpPanel->setNumber("factor", factor);
    } else if (tab == 1) {  // X, Y, Z: the axis pressed only (the others 1), or all three
        const bool one = myGrabAxis >= 0 && myGrabAxis <= 2;
        for (int k = 0; k < 3; ++k)
            myOpPanel->setNumber(QString("f") + QChar('x' + k), !one || k == myGrabAxis ? factor : 1.0);
    } else {
        myOpPanel->setNumber("axisFactor", factor);
    }
    updateOp();
}

/// Rotation / revolution with the mouse: the angle, around the axis, from a reference
/// direction (from the axis towards the shapes' center; the view's horizontal when the
/// axis goes through it) to the cursor's direction (the cursor brought onto the plane
/// through the center, normal to the axis). Two lines show them: aligned = 0°.
/// Followed continuously, so that it goes beyond 180° and turns several times.
void MainWindow::updateRotateGrab(const QPoint& pixel, bool snap) {
    DLOG_SLOW("MainWindow::updateRotateGrab");
    OpPanel* p = myOpPanel;
    gp_Pnt start;
    gp_Dir axis;
    const Handle(Graphic3d_Camera)& camera = myViewer->view()->Camera();
    const int tab = p->currentTab();
    const bool byEdge = tab == 0;  // the Axis tab: its edge
    if (byEdge) {
        gp_Vec v;
        if (p->shape("axis").IsNull() || !edgeVector(p->shape("axis"), start, v) || v.Magnitude() < 1e-12) return;
        axis = gp_Dir(v);
    } else {  // Point + direction: the point (empty: the shapes' center) and the panel's direction
        const gp_Vec dir(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
        if (dir.Magnitude() < 1e-12) return;
        axis = gp_Dir(dir);
        start = p->shape("point").IsNull() ? myGrabCenter : pointOf(p->shape("point"));
    }
    // The plane normal to the axis through the shapes' center; its point on the axis.
    const gp_Vec d(axis);
    const gp_Pnt at = start.Translated(d * gp_Vec(start, myGrabCenter).Dot(d));
    Bnd_Box box;
    for (const TopoDS_Shape& s : p->shapes("shapes")) BRepBndLib::Add(s, box);
    const double size = box.IsVoid() ? prim::baseSize() : std::sqrt(box.SquareExtent());
    auto flat = [&d](const gp_Vec& v) { return v - d * v.Dot(d); };
    gp_Vec reference = flat(gp_Vec(at, myGrabCenter));
    if (reference.Magnitude() < 1e-6 * std::max(size, 1e-9)) {  // the axis goes through the center
        const gp_Vec right = gp_Vec(camera->Direction()).Crossed(gp_Vec(camera->Up()));  // the view's right
        reference = flat(right);
        if (reference.Magnitude() < 1e-6) reference = flat(gp_Vec(camera->Up()));
    }
    if (reference.Magnitude() < 1e-12) return;
    reference.Normalize();
    // The cursor on that plane (seen edge-on: the ray's point nearest to the axis).
    gp_Pnt o;
    gp_Dir ray;
    if (!cursorRay(pixel, o, ray)) return;
    const gp_Vec r(ray);
    gp_Pnt cursor;
    if (std::abs(r.Dot(d)) > 0.15) {
        cursor = o.Translated(r * (gp_Vec(o, at).Dot(d) / r.Dot(d)));
    } else {
        const gp_Vec w0(o, at);  // closest points of the axis (at + s d) and the ray (o + t r)
        const double b = d.Dot(r), c = r.Dot(r), dd = d.Dot(w0), e = r.Dot(w0);
        const double denom = c - b * b;
        if (std::abs(denom) < 1e-12) return;
        cursor = o.Translated(r * ((e - b * dd) / denom));
    }
    const gp_Vec toCursor = flat(gp_Vec(at, cursor));
    if (toCursor.Magnitude() < 1e-9 * std::max(size, 1e-9)) return;
    const double raw = std::atan2(reference.Crossed(toCursor).Dot(d), reference.Dot(toCursor));
    if (!myGrabHasAngle) {
        myGrabAngle = raw;
        myGrabHasAngle = true;
    } else {
        double step = raw - myGrabLastAngle;
        while (step > M_PI) step -= 2 * M_PI;
        while (step < -M_PI) step += 2 * M_PI;
        myGrabAngle += step;
    }
    myGrabLastAngle = raw;
    double degrees = myGrabAngle * 180.0 / M_PI;
    if (snap) degrees = std::round(degrees / 5.0) * 5.0;
    if (byEdge) {
        p->setNumber("axisAngle", degrees);
    } else {  // Point + direction (an empty point: the center, shown)
        if (p->shape("point").IsNull())
            p->setFieldShape("point", BRepBuilderAPI_MakeVertex(myGrabCenter).Shape(), "center of the selection");
        p->setNumber("dirAngle", degrees);
    }
    showGrabLines(at, axis, reference, degrees,
                  1.3 * std::max(gp_Vec(at, myGrabCenter).Magnitude() + size / 2, size / 2));
    updateOp();
}

/// The two lines of a rotation / revolution with the mouse: the reference (0°, dashed)
/// and the angle reached (preview color), from the axis, in the active view only.
void MainWindow::showGrabLines(const gp_Pnt& at, const gp_Dir& axis, const gp_Vec& reference, double degrees,
                               double length) {
    DLOG_SLOW("MainWindow::showGrabLines");
    const auto& ctx = myViewer->context();
    gp_Trsf turn;
    turn.SetRotation(gp_Ax1(at, axis), degrees * M_PI / 180.0);
    const gp_Pnt refEnd = at.Translated(reference * length);
    const gp_Pnt turnEnd = refEnd.Transformed(turn);
    if (at.Distance(refEnd) < Precision::Confusion()) return;
    auto line = [&](Handle(AIS_Shape)& shape, const gp_Pnt& end, const Quantity_Color& color, bool dashed) {
        const TopoDS_Shape edge = BRepBuilderAPI_MakeEdge(at, end).Shape();
        if (shape.IsNull()) {
            shape = new AIS_Shape(edge);
            shape->SetColor(color);
            shape->SetWidth(2);
            Handle(Prs3d_LineAspect) aspect = new Prs3d_LineAspect(color, dashed ? Aspect_TOL_DASH : Aspect_TOL_SOLID, 2);
            shape->Attributes()->SetWireAspect(aspect);
            ctx->Display(shape, AIS_WireFrame, -1, Standard_False);
            ctx->SetZLayer(shape, Graphic3d_ZLayerId_Topmost);
        } else {
            shape->SetShape(edge);
            ctx->Redisplay(shape, Standard_False);
        }
        myViewer->showOnlyHere(shape);
    };
    line(myGrabRefLine, refEnd, Quantity_Color(0.25, 0.25, 0.28, Quantity_TOC_RGB), true);
    line(myGrabTurnLine, turnEnd, previewColor(), false);
}

Part* MainWindow::originAxis(int index) {
    DLOG_SLOW("MainWindow::originAxis");
    const gp_Dir wanted(index == 0, index == 1, index == 2);
    // The Origin folder (made again at the top if it is gone).
    QTreeWidgetItem* origin = nullptr;
    for (int i = 0; i < myTree->topLevelItemCount() && !origin; ++i) {
        QTreeWidgetItem* it = myTree->topLevelItem(i);
        if (isCollection(it) && !isLabel(it) && it->text(kColName) == "Origin") origin = it;
    }
    if (!origin) {
        origin = addCollection("Origin", true, true);
        --myCollectionCounter;  // not counted when naming new collections
        myTree->insertTopLevelItem(0, myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(origin)));
        myItemIndexValid = false;
    }
    // OX, else OX.org, OX.org.org...: the first one along X (its position and length do not matter).
    QString name = QString("O") + QChar('X' + index);
    for (;;) {
        Part* found = nullptr;
        for (int i = 0; i < origin->childCount() && !found; ++i)
            if (Part* p = partOf(origin->child(i)); p && p->name == name) found = p;
        if (!found) break;
        gp_Pnt start;
        gp_Vec v;
        if (found->shape.ShapeType() == TopAbs_EDGE && edgeVector(found->shape, start, v) && v.Magnitude() > 1e-12 &&
            gp_Dir(v).IsEqual(wanted, 1e-9))
            return found;
        name += ".org";
    }
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Vector;
    part->name = name;
    const double b = prim::baseSize();
    part->params = {index == 0 ? b : 0, index == 1 ? b : 0, index == 2 ? b : 0};
    Quantity_Color::ColorFromHex(index == 0 ? "#ff0000" : index == 1 ? "#00ff00" : "#0000ff", part->color);
    part->selectable = false;  // like the origin's own
    part->setShape(part->buildShape());
    Part* raw = part.get();
    insertPart(std::move(part), origin);
    updateVisibility();
    setModified(true);
    return raw;
}

void MainWindow::clearGrabLines() {
    for (Handle(AIS_Shape)* line : {&myGrabRefLine, &myGrabTurnLine})
        if (!line->IsNull()) {
            myViewer->context()->Remove(*line, Standard_False);
            line->Nullify();
        }
}

/// Ends the mouse movement; the result is kept and the panel stays open with
/// the values, which can still be edited (Ctrl+Z undoes the whole operation).
void MainWindow::endGrab() {
    DLOG_SLOW("MainWindow::endGrab");
    if (!myGrabbing) return;
    myGrabbing = false;
    myMouseModeDone = true;  // not again before OK & Continue
    clearGrabLines();
    myViewer->context()->UpdateCurrentViewer();
    statusBar()->clearMessage();
    scheduleKeyHints();
}

/// Ray going through a pixel of the view (physical pixels).
bool MainWindow::cursorRay(const QPoint& pixel, gp_Pnt& origin, gp_Dir& direction) const {
    DLOG_SLOW("MainWindow::cursorRay");
    Standard_Real x, y, z, vx, vy, vz;
    myViewer->view()->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, vx, vy, vz);
    const gp_Vec v(vx, vy, vz);
    if (v.Magnitude() < 1e-12) return false;
    origin.SetCoord(x, y, z);
    direction = gp_Dir(v);
    return true;
}

/// Position under the cursor: on the plane facing the camera through the
/// selection's center (free move), or along the constraint axis (closest
/// point between the axis and the cursor ray). Relative to the center.
bool MainWindow::grabPosition(const QPoint& pixel, gp_Vec& position, bool free) const {
    DLOG_SLOW("MainWindow::grabPosition");
    gp_Pnt o;
    gp_Dir d;
    if (!cursorRay(pixel, o, d)) return false;
    const std::optional<gp_Vec> line = free ? std::nullopt : grabConstraint();
    if (!line) {
        const gp_Dir n = myViewer->view()->Camera()->Direction();
        const double denom = gp_Vec(d).Dot(gp_Vec(n));
        if (std::abs(denom) < 1e-12) return false;
        const double t = gp_Vec(o, myGrabCenter).Dot(gp_Vec(n)) / denom;
        position = gp_Vec(myGrabCenter, o.Translated(gp_Vec(d) * t));
        return true;
    }
    const gp_Vec u = *line;
    const gp_Vec v(d);
    const gp_Vec w0(o, myGrabCenter);
    const double b = u.Dot(v), c = v.Dot(v), dd = u.Dot(w0), e = v.Dot(w0);
    const double denom = c - b * b;  // u is a unit vector
    if (std::abs(denom) < 1e-9) return false;  // axis seen end-on
    position = u * ((b * e - c * dd) / denom);
    return true;
}

std::optional<gp_Vec> MainWindow::grabConstraint() const {
    if (myOpPanel && myOp == Op::CutPlane) return gp_Vec(myGrabNormal);  // (its shift: along its normal)
    if (!myOpPanel || (myOp != Op::Translation && myOp != Op::Extrusion)) return std::nullopt;
    const int tab = myOpPanel->currentTab();
    if (tab == 0 && myGrabAxis >= 0 && myGrabAxis <= 2) return gp_Vec(myGrabAxis == 0, myGrabAxis == 1, myGrabAxis == 2);
    if (tab == 0 && myGrabAxis == 3) return gp_Vec(myGrabNormal);  // N: along the first face's normal
    if (tab == 1) {
        gp_Pnt start;
        gp_Vec v;
        if (!myOpPanel->shape("vector").IsNull() && edgeVector(myOpPanel->shape("vector"), start, v) &&
            v.Magnitude() > 1e-12)
            return v.Normalized();
    }
    if (tab == 3 && myOp == Op::Extrusion) return gp_Vec(myGrabNormal);
    return std::nullopt;
}

/// The axis keys, adapted to the operation's tab (they never change the tab; the mouse
/// mode follows the tab too):
/// - translation / extrusion: Components: X / Y / Z keep the mouse on that axis, N on the normal
///   of the first face (again: free);
///   Vector: Origin/OX, OY, OZ in its field (the mouse sets the distance along it); Two points,
///   Normal: nothing;
/// - rotation: Axis: Origin/OX... in its field; Point + direction: the direction (1, 0, 0)...,
///   V: the viewing direction; revolution: the same (same tabs);
/// - scale: X, Y, Z: that factor only (again: all three); Along an axis: Origin/OX... in its
///   field; Factor: nothing.
bool MainWindow::axisKey(int key) {
    DLOG_SLOW("MainWindow::axisKey");
    OpPanel* p = myOpPanel;
    if (!p) return false;
    const int tab = p->currentTab();
    const int index = key == Qt::Key_X ? 0 : key == Qt::Key_Y ? 1 : key == Qt::Key_Z ? 2 : -1;
    auto origin = [this, p](const QString& field, int i) {
        Part* axis = originAxis(i);
        if (axis) p->setFieldShape(field, axis->shape, "Origin/" + axis->name);
    };
    switch (myOp) {
        case Op::Revolution:
        case Op::Rotation:
            if (tab == 0) {
                if (index < 0) return false;
                origin("axis", index);
            } else if (index >= 0 || key == Qt::Key_V) {
                const gp_Dir d = index >= 0 ? gp_Dir(index == 0, index == 1, index == 2)
                                            : myViewer->view()->Camera()->Direction().Reversed();
                p->setNumber("dirX", d.X());
                p->setNumber("dirY", d.Y());
                p->setNumber("dirZ", d.Z());
            } else {
                return false;
            }
            break;
        case Op::Translation:
        case Op::Extrusion:
            if (key == Qt::Key_N && tab == 0) {
                gp_Dir normal;
                bool found = false;
                for (const TopoDS_Shape& s : p->shapes("shapes")) {
                    gp_Pnt origin;
                    if (s.ShapeType() == TopAbs_FACE && build::faceNormal(s, nullptr, origin, normal, nullptr)) {
                        found = true;
                        break;
                    }
                }
                if (!found) return false;
                myGrabNormal = normal;
                myGrabAxis = myGrabAxis == 3 ? -1 : 3;
                break;
            }
            if (index < 0 || tab >= 2) return false;  // (Two points, Normal, Position, Along path: no axis)
            if (tab == 1) origin("vector", index);
            else myGrabAxis = myGrabAxis == index ? -1 : index;
            break;
        case Op::Scale:
            if (index < 0 || tab == 0) return false;  // (Factor: the same in every direction)
            if (tab == 2) origin("axis", index);
            else myGrabAxis = myGrabAxis == index ? -1 : index;
            break;
        default:
            return false;
    }
    myGrabHasAngle = false;  // another axis: the angle read again, the reference drawn again
    updateInputMarker();
    if (myGrabbing && myGrabStarted)
        updateGrab(cursorPixel(), QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier);
    else
        updateOp();
    tryStartMouseMode();
    return true;
}

/// Cursor position in the 3D view, in physical pixels.
QPoint MainWindow::cursorPixel() const {
    DLOG_SLOW("MainWindow::cursorPixel");
    const double r = myViewer->devicePixelRatioF();
    const QPoint local = myViewer->mapFromGlobal(QCursor::pos());
    return QPoint(int(local.x() * r), int(local.y() * r));
}

double MainWindow::snapStep() const {
    DLOG_SLOW("MainWindow::snapStep");
    constexpr int kSnapPixels = 15;
    const double raw = myViewer->view()->Convert(kSnapPixels);  // model units
    if (raw <= 0) return 1.0;
    const double power = std::pow(10.0, std::floor(std::log10(raw)));
    const double m = raw / power;
    return (m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10) * power;
}

/// New edge from a face, mouse mode (issue 225): the position of the iso-line through the cursor's point on the
/// first face (where the ray meets it; off the face: its surface).
void MainWindow::updateIsoGrab(const QPoint& pixel) {
    const auto faces = myOpPanel->shapes("faces");
    if (faces.empty() || faces.front().ShapeType() != TopAbs_FACE) return;
    const TopoDS_Face& face = TopoDS::Face(faces.front());
    const gp_Lin ray = myViewer->rayAt(pixel);
    gp_Pnt point;
    bool found = false;
    try {
        IntCurvesFace_ShapeIntersector hit;
        hit.Load(face, Precision::Confusion());
        hit.Perform(ray, -Precision::Infinite(), Precision::Infinite());
        double best = Precision::Infinite();
        for (int i = 1; hit.IsDone() && i <= hit.NbPnt(); ++i)
            if (hit.WParameter(i) < best) {
                best = hit.WParameter(i);
                point = hit.Pnt(i);
                found = true;
            }
        if (!found) {  // off the face: the nearest point of its surface to the ray
            GeomAPI_ExtremaCurveSurface near(new Geom_Line(ray), BRep_Tool::Surface(face));
            if (near.NbExtrema() > 0) {
                gp_Pnt onRay;
                near.NearestPoints(onRay, point);
                found = true;
            }
        }
    } catch (const Standard_Failure&) {
        return;
    }
    if (!found) return;
    double u = 0, v = 0;
    if (!build::faceParameters(face, point, u, v, nullptr)) return;
    myOpPanel->setNumber("position", std::clamp(myOpPanel->choice("iso") == 0 ? u : v, 0.0, 1.0));
    updateOp();
}

void MainWindow::updateGrab(const QPoint& pixel, bool snap) {
    DLOG_SLOW("MainWindow::updateGrab");
    if (myGrabIso) {
        updateIsoGrab(pixel);
        return;
    }
    if (myGrabScale) {
        updateScaleGrab(pixel, snap);
        return;
    }
    if (myGrabRotation) {
        updateRotateGrab(pixel, snap);
        return;
    }
    (void)snap;
    // From the center of what moves to the point aimed at: snapped (Ctrl: a vertex,
    // Shift: an edge, Ctrl + Shift: a face; what moves is ignored), or the point
    // under the cursor (on the plane facing the camera, or on the axis).
    const Qt::KeyboardModifiers keys = QGuiApplication::queryKeyboardModifiers();
    const bool ctrl = keys & Qt::ControlModifier, shift = keys & Qt::ShiftModifier;
    gp_Vec delta;
    bool snapped = false;
    if (ctrl || shift) {
        std::vector<const AIS_InteractiveObject*> moving;
        for (const auto& [part, start] : myTransformed)
            if (!part->ais.IsNull()) moving.push_back(part->ais.get());
        myViewer->setProbeExcluded(moving);
        gp_Pnt target;
        snapped = myViewer->snapAt(pixel, gSnapPixels * myViewer->devicePixelRatioF(), target,
                                   ctrl && shift ? TopAbs_FACE : ctrl ? TopAbs_VERTEX : TopAbs_EDGE);
        myViewer->setProbeExcluded({});
        const QJsonObject ref = snapped ? snapRef(myViewer) : QJsonObject();
        mySnapRefs = ref.isEmpty() ? QJsonArray() : QJsonArray{ref};
        if (snapped) {
            delta = gp_Vec(myGrabCenter, target);
            if (const auto u = grabConstraint()) delta = *u * delta.Dot(*u);  // projected on the line
        }
    } else {
        mySnapRefs = QJsonArray();  // the free cursor
    }
    if (myOp == Op::Path) {  // the node's handle: where the cursor (or the snap) is
        if (!snapped && !grabPosition(pixel, delta)) return;
        if (myGrabPathRow < 0 || myGrabPathRow >= int(myPathNodes.size())) return;
        const auto points = myOpPanel->shapes("points");
        if (myGrabPathRow >= int(points.size())) return;
        const gp_Pnt node = BRep_Tool::Pnt(TopoDS::Vertex(points[size_t(myGrabPathRow)]));
        const gp_Vec handle(node, myGrabCenter.Translated(delta));
        if (handle.Magnitude() < 1e-12) return;
        myPathNodes[size_t(myGrabPathRow)].custom = true;
        myPathNodes[size_t(myGrabPathRow)].handle = handle;
        updateOp();
        return;
    }
    const int tab = myOpPanel->currentTab();
    if (tab == 2) return;  // Two points: clicked, not moved
    if (tab == 1 && !grabConstraint()) return;  // Vector: its edge first
    if (!snapped && !grabPosition(pixel, delta)) return;
    if (myOp == Op::CutPlane) {
        myOpPanel->setNumber("shift", delta.Dot(gp_Vec(myGrabNormal)));
        updateOp();
        return;
    }
    if (tab == 3 && myGrabExtrude) {  // along the normal: the "Normal" tab
        myOpPanel->setNumber("normalDistance", delta.Dot(gp_Vec(myGrabNormal)));
        updateOp();
        return;
    }
    if (tab == 1) {  // along the vector's edge
        myOpPanel->setNumber("distance", delta.Dot(*grabConstraint()));
        updateOp();
        return;
    }
    myOpPanel->setNumber("dx", delta.X());
    myOpPanel->setNumber("dy", delta.Y());
    myOpPanel->setNumber("dz", delta.Z());
    updateOp();
}

bool MainWindow::handleGrabEvent(QObject* watched, QEvent* event) {
    DLOG_SLOW("MainWindow::handleGrabEvent");
    if (!myOpPanel) {
        myGrabbing = false;
        clearGrabLines();
        return false;
    }
    // Typing in a field of the panel: the keys are the field's (a value typed stops the mode).
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        auto* line = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        if (line && !line->isReadOnly()) return false;
    }
    if (event->type() == QEvent::KeyRelease && (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Control ||
                                                static_cast<QKeyEvent*>(event)->key() == Qt::Key_Shift)) {
        QTimer::singleShot(0, this, [this] {  // (the keys read once released)
            if (myGrabbing && myGrabStarted) updateGrab(cursorPixel(), false);
        });
        return true;
    }
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        switch (key->key()) {
            case Qt::Key_X:
            case Qt::Key_Y:
            case Qt::Key_Z:
            case Qt::Key_V:
            case Qt::Key_N:
                return axisKey(key->key());
            case Qt::Key_B:  // E: Both sides on / off
                if (!myGrabExtrude) return false;
                myOpPanel->setOption("bothSides", !myOpPanel->option("bothSides"));
                if (myGrabStarted) updateGrab(cursorPixel(), key->modifiers() & Qt::ControlModifier);
                return true;
            case Qt::Key_Control:  // snapping on, at once (R: 5 degrees)
            case Qt::Key_Shift: {
                const bool ctrl = key->key() == Qt::Key_Control;
                QTimer::singleShot(0, this, [this, ctrl] {
                    if (myGrabbing && myGrabStarted) updateGrab(cursorPixel(), ctrl);
                });
                return true;
            }
            case Qt::Key_Return:
            case Qt::Key_Enter:
                endGrab();
                return true;
            case Qt::Key_Escape:  // leaves the mouse mode: the values back to the start, the panel stays open
                endGrab();
                if (myOp == Op::Path && myGrabPathRow >= 0) myPathNodes = myPathNodesAtGrab;  // (its handle back)
                myOpPanel->applyValues(myGrabStartValues);
                updateOp();
                return true;
            default:
                return false;
        }
    }
    // Mouse: only in the 3D view (the rest of the window keeps working).
    if (watched != myViewer) return false;
    switch (event->type()) {
        case QEvent::MouseMove: {
            auto* m = static_cast<QMouseEvent*>(event);
            if ((m->buttons() & Qt::MiddleButton) || ((m->buttons() & Qt::RightButton) && myGrabViewTurn))
                return false;  // the view pans / turns meanwhile
            const double r = myViewer->devicePixelRatioF();
            const QPoint pixel(int(m->position().x() * r), int(m->position().y() * r));
            if (!myGrabStarted) {  // the start of the movement: where the cursor enters / first moves
                myGrabStarted = true;
                myGrabStartPixel = pixel;
                if (myGrabScale) {
                    const QPoint c = myViewer->pixelOf(myGrabCenter);
                    myGrabScaleBase = std::max(8.0, std::hypot(pixel.x() - c.x(), pixel.y() - c.y()));
                }
            }
            updateGrab(pixel, m->modifiers() & Qt::ControlModifier);
            return true;
        }
        case QEvent::MouseButtonPress: {
            auto* m = static_cast<QMouseEvent*>(event);
            // A pan (middle) or a rotation of the view (right drag; a right click does nothing), as
            // usual; the movement goes on after it.
            const bool turns = m->button() == Qt::RightButton &&
                               (myViewer->leftDragSelects() || (m->modifiers() & Qt::ControlModifier));
            if (m->button() == Qt::MiddleButton || turns) {
                myGrabViewTurn = turns;
                myGrabPanAnchor = grabAnchor();
                return false;
            }
            // A click validates, with Shift too (Shift snaps to edges while moving: no selection
            // then, issue 121).
            if (m->button() == Qt::LeftButton) endGrab();
            return true;  // (a right click does nothing: Esc cancels)
        }
        case QEvent::Wheel: {
            // The view zooms as usual (below); the movement goes on in the new view.
            const std::optional<gp_Pnt> start = grabAnchor();
            QTimer::singleShot(0, this, [this, start] { reanchorGrab(start); });
            return false;
        }
        case QEvent::MouseButtonRelease:
            if (myGrabPassClick && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
                QTimer::singleShot(0, this, [this] { myGrabPassClick = false; });  // (after the click's selection)
                return false;
            }
            if (static_cast<QMouseEvent*>(event)->button() == Qt::MiddleButton ||
                (static_cast<QMouseEvent*>(event)->button() == Qt::RightButton && myGrabViewTurn)) {
                myGrabViewTurn = false;
                const std::optional<gp_Pnt> start = myGrabPanAnchor;
                QTimer::singleShot(0, this, [this, start] { reanchorGrab(start); });
                return false;
            }
            return true;
        case QEvent::MouseButtonDblClick:
            return true;
        default:
            return false;
    }
}

/// The movement's start as a 3D point (its pixel changes when the view zooms or
/// pans during the movement); none for a rotation.
std::optional<gp_Pnt> MainWindow::grabAnchor() {
    DLOG_SLOW("MainWindow::grabAnchor");
    if (myGrabRotation) return std::nullopt;
    gp_Vec v;
    std::optional<gp_Pnt> start;
    if (grabPosition(myGrabStartPixel, v, true)) start = myGrabCenter.Translated(v);  // (on the plane facing the camera)
    return start;
}

/// After a zoom or a pan: the movement goes on from the same start (a rotation:
/// from the cursor's new angle).
void MainWindow::reanchorGrab(const std::optional<gp_Pnt>& start) {
    DLOG_SLOW("MainWindow::reanchorGrab");
    if (!myGrabbing) return;
    if (myGrabRotation) {  // read again from the cursor (the angle is the cursor's own)
        updateGrab(cursorPixel(), QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier);
        return;
    }
    if (myGrabScale) {  // the same factor at the cursor's new distance
        const QPoint c = myViewer->pixelOf(myGrabCenter), at = cursorPixel();
        if (myGrabScaleFactor > 1e-6)
            myGrabScaleBase = std::max(1.0, std::hypot(at.x() - c.x(), at.y() - c.y()) / myGrabScaleFactor);
        return;
    }
    if (start) myGrabStartPixel = myViewer->pixelOf(*start);
    updateGrab(cursorPixel(), QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier);
}

/// Where a cutting plane starts (before its shift and rotations): the point (by default the face's center, at the
/// middle of its parameters), the face's frame (its normal: its outer side), half the face's size.
bool cutPlaneStart(const TopoDS_Shape& planeShape, const TopoDS_Shape& point, gp_Pnt& at, gp_Ax3& frame, double& half) {
    TopExp_Explorer faces(planeShape, TopAbs_FACE);
    if (!faces.More()) return false;
    const TopoDS_Face face = TopoDS::Face(faces.Current());
    const BRepAdaptor_Surface surface(face, Standard_False);
    if (surface.GetType() != GeomAbs_Plane) return false;
    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    const gp_Ax3 position = surface.Plane().Position();
    gp_Dir normal = position.Direction();
    if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
    at = point.IsNull() ? surface.Value((u0 + u1) / 2, (v0 + v1) / 2) : pointOf(point);
    frame = gp_Ax3(at, normal, position.XDirection());
    Bnd_Box box;
    BRepBndLib::Add(face, box);
    half = box.IsVoid() ? prim::baseSize() : std::max(1e-6, std::sqrt(box.SquareExtent()) / 2);
    return true;
}
