// MainWindow: computing the modify operations (updateOpNow: their preview, their result).
#include "MainWindowIncludes.h"

bool MainWindow::computeOpScale(OpCompute& oc) {  // Scale
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Scale";
        myInPlaceCopies.Nullify();
        if (p->shapes("shapes").empty()) need = "Click the shapes to scale.";
        if (!need.isEmpty()) break;
        // The point clicked, or each shape's own geometric center.
        const bool clicked = !p->shape("center").IsNull();
        const gp_Pnt given = clicked ? pointOf(p->shape("center")) : gp::Origin();
        auto centerOf = [&](const TopoDS_Shape& src) { return clicked ? given : build::centerOf({src}); };
        if (tab == 0) {
            const double f = p->number("factor");
            extra << QString("(factor %1)").arg(f);
            shape = oc.eachSource([&](const TopoDS_Shape& src) {
                return build::scale(src, centerOf(src), f, f, f, &error);
            });
        } else if (tab == 1) {
            const double fx = p->number("fx"), fy = p->number("fy"), fz = p->number("fz");
            extra << QString("(factors %1, %2, %3)").arg(fx).arg(fy).arg(fz);
            shape = oc.eachSource([&](const TopoDS_Shape& src) {
                return build::scale(src, centerOf(src), fx, fy, fz, &error);
            });
        } else {
            const double f = p->number("axisFactor");
            extra << QString("(factor %1 along the axis)").arg(f);
            gp_Pnt start;
            gp_Vec direction;
            if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
            else if (!edgeVector(p->shape("axis"), start, direction))
                error = "The axis must be a straight edge.";
            else shape = oc.eachSource([&](const TopoDS_Shape& src) {
                return build::scaleAlong(src, centerOf(src), gp_Dir(direction), f, &error);
            });
        }
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpMirror(OpCompute& oc) {  // Mirror
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Mirror";
        myInPlaceCopies.Nullify();
        gp_Trsf mirror;
        if (p->shapes("shapes").empty()) need = "Click the shapes to mirror.";
        else if (tab == 0) {
            const TopoDS_Shape face = p->shape("plane");
            if (face.IsNull()) need = "Click the plane (a planar face).";
            else {
                BRepAdaptor_Surface surface(TopoDS::Face(face));
                if (surface.GetType() != GeomAbs_Plane) error = "The face is not planar.";
                else mirror.SetMirror(surface.Plane().Position().Ax2());
            }
        } else if (tab == 1) {
            gp_Pnt start;
            gp_Vec direction;
            if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
            else if (!edgeVector(p->shape("axis"), start, direction)) error = "The axis must be a straight edge.";
            else mirror.SetMirror(gp_Ax1(start, gp_Dir(direction)));
        } else {
            if (p->shape("point").IsNull()) need = "Click the point.";
            else mirror.SetMirror(pointOf(p->shape("point")));
        }
        if (!need.isEmpty() || !error.isEmpty()) break;
        shape = oc.eachSource([&](const TopoDS_Shape& src) {
            try {
                return BRepBuilderAPI_Transform(src, mirror, Standard_True).Shape();
            } catch (const Standard_Failure& e) {
                error = QString("OpenCascade error: %1").arg(e.GetMessageString());
                return TopoDS_Shape();
            }
        });
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpRestore(OpCompute& oc) {  // Restore
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Restored";
        if (p->shapes("shapes").empty()) need = "Click the edges or faces.";
        else shape = oc.eachSource([&](const TopoDS_Shape& src) {
            return src.ShapeType() == TopAbs_FACE
                       ? build::restoreFace(src, p->number("uMin"), p->number("uMax"), p->number("vMin"),
                                            p->number("vMax"), &error)
                       : build::restoreEdge(src, p->number("uMin"), p->number("uMax"), &error);
        });
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFlange(OpCompute& oc) {  // Flange
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const TopoDS_Shape edge = p->shape("edge");
        if (edge.IsNull()) {
            need = "Click a straight edge of a plate.";
            break;
        }
        int index = 0;
        Part* owner = subShapeOwner(edge, index);
        if (!owner) {
            error = "The edge must be of an object.";
            break;
        }
        const TopoDS_Shape result = build::flange(owner->shape, edge, p->number("length"), p->number("angle"),
                                                  p->number("radius"), p->option("down"), &error);
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = build::simplest(result);
        kind = kindFor(shape);
        baseName = "Flanged";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpHole(OpCompute& oc) {  // Hole
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const TopoDS_Shape face = p->shape("face");
        if (face.IsNull()) {
            need = "Click the planar face to drill.";
            break;
        }
        std::vector<gp_Pnt> points;
        for (const TopoDS_Shape& v : p->shapes("points"))
            if (v.ShapeType() == TopAbs_VERTEX) points.push_back(BRep_Tool::Pnt(TopoDS::Vertex(v)));
        if (points.empty()) {
            need = "Click the points where the holes go.";
            break;
        }
        int index = 0;
        Part* owner = subShapeOwner(face, index);
        if (!owner) {
            error = "The face must be of an object.";
            break;
        }
        const int t = tab;
        const TopoDS_Shape result = build::holes(owner->shape, face, points, t, p->number("diameter"), p->number("depth"),
                                                 t == 1 ? p->number("cbDiameter") : p->number("csDiameter"),
                                                 p->number("cbDepth"), p->number("csAngle"), &error);
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = build::simplest(result);
        kind = kindFor(shape);
        baseName = "Drilled";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpTaper(OpCompute& oc) {  // Taper
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const auto faces = p->shapes("faces");
        const TopoDS_Shape neutral = p->shape("neutral");
        if (p->shape("shape").IsNull()) {
            need = "Click the object.";
            break;
        }
        if (neutral.IsNull()) {
            need = "Click the neutral plane (a planar face).";
            break;
        }
        if (faces.empty()) {
            need = "Click the faces to taper.";
            break;
        }
        Part* owner = wholePartOf(p->shape("shape"));
        if (!owner) {
            need = "Click the object.";
            break;
        }
        for (const TopoDS_Shape& f : faces) {
            int i = 0;
            if (subShapeOwner(f, i) != owner) {
                error = "The faces must be " + owner->name + "'s.";
                break;
            }
        }
        if (!error.isEmpty()) break;
        gp_Dir pull = gp::DZ();
        if (const TopoDS_Shape axis = p->shape("pull"); !axis.IsNull() && axis.ShapeType() == TopAbs_EDGE) {
            BRepAdaptor_Curve c(TopoDS::Edge(axis));
            if (c.GetType() != GeomAbs_Line) {
                error = "The pull direction must be a straight edge.";
                break;
            }
            pull = c.Line().Direction();
            if (axis.Orientation() == TopAbs_REVERSED) pull.Reverse();
        }
        const TopoDS_Shape result = build::taperFaces(owner->shape, faces, pull, neutral, p->number("angle"), &error);
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = build::simplest(result);
        kind = kindFor(shape);
        baseName = "Tapered";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpThread(OpCompute& oc) {  // Thread
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const TopoDS_Shape face = p->shape("face");
        if (face.IsNull()) {
            need = "Click a cylindrical face.";
            break;
        }
        int index = 0;
        Part* owner = subShapeOwner(face, index);
        if (!owner) {
            error = "The face must be of an object.";
            break;
        }
        const TopoDS_Shape result = build::thread(owner->shape, face, p->number("pitch"), p->number("depth"),
                                                  p->number("length"), p->option("leftHanded"), p->number("angle"),
                                                  p->number("width"), &error);
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = build::simplest(result);
        kind = kindFor(shape);
        baseName = "Threaded";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpGear(OpCompute& oc) {  // Gear
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] auto& analysisLines = oc.analysisLines;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const bool rack = tab == 1;
        const TopoDS_Shape input = p->shape(rack ? "rackFace" : "face");
        if (input.IsNull()) {
            need = rack ? "Click the planar face." : "Click a circle, a disk or a cylindrical face.";
            break;
        }
        int index = 0;
        Part* owner = wholePartOf(input);
        const bool whole = owner != nullptr;
        if (!owner) owner = subShapeOwner(input, index);
        if (!owner) {
            error = "It must be of an object.";
            break;
        }
        build::GearParams g;
        g.teeth = int(p->number("teeth"));
        g.pressureDeg = p->number("pressure");
        g.helixDeg = p->number("helix");
        g.length = p->number("length");
        g.addendum = p->number("addendum");
        g.dedendum = p->number("dedendum");
        g.shift = p->number("shift");
        g.backlash = p->number("backlash");
        build::GearInfo info;
        // An edge of a bigger object (a sketch's circle): a new object, the toothed outline; otherwise in place.
        const bool alone = !rack && input.ShapeType() == TopAbs_EDGE && !whole;
        const TopoDS_Shape result = rack ? build::rackTeeth(owner->shape, input, p->shape("along"), g, p->number("module"), &error, &info)
                                         : build::gearTeeth(alone ? TopoDS_Shape() : owner->shape, input, g, &error, &info);
        if (result.IsNull()) break;
        auto value = [](double v) {  // (at most 4 decimals)
            QString t = QString::number(v, 'f', 4);
            while (t.contains('.') && (t.endsWith('0') || t.endsWith('.'))) t.chop(1);
            return t;
        };
        analysisLines << QPair<QString, QString>{"Module", value(info.module)};
        if (rack) {
            analysisLines << QPair<QString, QString>{"Addendum", value(info.tipDiameter)}
                          << QPair<QString, QString>{"Dedendum", value(info.rootDiameter)};
        } else {
            analysisLines << QPair<QString, QString>{"Pitch diameter", value(info.pitchDiameter)}
                          << QPair<QString, QString>{"Tip diameter", value(info.tipDiameter)}
                          << QPair<QString, QString>{"Root diameter", value(info.rootDiameter)};
        }
        if (!alone) myInPlace.emplace_back(owner, build::simplest(result));
        shape = build::simplest(result);
        kind = kindFor(shape);
        baseName = rack ? "Rack" : "Gear";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpHollow(OpCompute& oc) {  // Hollow
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const TopoDS_Shape solid = p->shape("solid");
        if (solid.IsNull()) {
            need = "Click the solid to hollow.";
            break;
        }
        int index = 0;
        Part* owner = wholePartOf(solid);
        if (!owner) owner = subShapeOwner(solid, index);
        if (!owner) {
            error = "The solid must be of an object.";
            break;
        }
        const auto faces = p->shapes("open");
        for (const TopoDS_Shape& f : faces) {
            int i = 0;
            if (subShapeOwner(f, i) != owner) {
                error = "The open faces must be of the solid.";
                break;
            }
        }
        if (!error.isEmpty()) break;
        const TopoDS_Shape result = build::hollow(owner->shape, faces, p->number("thickness"), p->option("outward"), &error);
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = build::simplest(result);
        kind = kindFor(shape);
        baseName = "Hollow";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpBend(OpCompute& oc) {  // Bend
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const TopoDS_Shape plate = p->shape("plate"), line = p->shape("line");
        if (plate.IsNull()) {
            need = "Click the plate.";
            break;
        }
        if (line.IsNull()) {
            need = "Click a straight line on the plate's face.";
            break;
        }
        int index = 0;
        Part* owner = wholePartOf(plate);
        if (!owner) owner = subShapeOwner(plate, index);
        if (!owner) {
            error = "The plate must be an object.";
            break;
        }
        const TopoDS_Shape result = build::bendAlong(owner->shape, line, p->number("angle"), p->number("radius"),
                                                     p->number("k"), p->option("down"), p->option("otherSide"), &error);
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = build::simplest(result);
        kind = kindFor(shape);
        baseName = "Bent";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpUnfold(OpCompute& oc) {  // Unfold
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        const TopoDS_Shape base = p->shape("base");
        if (base.IsNull()) {
            need = "Click the planar face that stays in place.";
            break;
        }
        int index = 0;
        Part* owner = subShapeOwner(base, index);
        if (!owner) {
            error = "The face must be of an object.";
            break;
        }
        shape = build::unfold(owner->shape, base, p->number("k"), &error);
        if (!shape.IsNull()) shape = build::simplest(shape);
        kind = PrimKind::Solid;
        baseName = "Unfolded";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpExplode(OpCompute& oc) {  // Explode
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        std::vector<Part*> parts;
        for (const TopoDS_Shape& s : p->shapes("shapes")) {
            int index = 0;
            Part* part = wholePartOf(s);
            if (!part) part = subShapeOwner(s, index);
            if (part && std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
        }
        if (parts.size() < 2) {
            need = "Click two parts or more.";
            break;
        }
        // Each part's center moved away from the assembly's center: its distance times the spread (along one
        // direction only when an edge is given).
        std::optional<gp_Dir> along;
        if (const TopoDS_Shape e = p->shape("along"); !e.IsNull() && e.ShapeType() == TopAbs_EDGE) {
            BRepAdaptor_Curve c(TopoDS::Edge(e));
            if (c.GetType() != GeomAbs_Line) {
                error = "The direction must be a straight edge.";
                break;
            }
            along = c.Line().Direction();
        }
        std::vector<TopoDS_Shape> all;
        for (Part* part : parts) all.push_back(part->shape);
        const gp_Pnt center = build::centerOf(all);
        const double factor = p->number("factor");
        TopoDS_Compound moved;
        BRep_Builder builder;
        builder.MakeCompound(moved);
        for (Part* part : parts) {
            gp_Vec d(center, build::centerOf({part->shape}));
            if (along) d = gp_Vec(*along) * d.Dot(gp_Vec(*along));
            gp_Trsf t;
            t.SetTranslation(d * (factor - 1));
            builder.Add(moved, BRepBuilderAPI_Copy(part->shape).Shape().Moved(TopLoc_Location(t)));
        }
        shape = moved;
        kind = PrimKind::Compound;
        baseName = "Exploded";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpRemoveSubShapes(OpCompute& oc) {  // RemoveSubShapes, Detach
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        // Grouped by object: each object loses its own sub-shapes.
        const auto removed = p->shapes("subShapes");
        if (removed.empty()) {
            need = "Click the sub-shapes.";
            break;
        }
        std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byPart;
        for (const TopoDS_Shape& sub : removed) {
            int ignoredIndex = 0;
            Part* owner = subShapeOwner(sub, ignoredIndex);  // (an Update: a ghost too)
            if (!owner) continue;
            auto it = std::find_if(byPart.begin(), byPart.end(),
                                   [owner](const auto& e) { return e.first == owner; });
            if (it == byPart.end()) byPart.push_back({owner, {sub}});
            else it->second.push_back(sub);
        }
        std::vector<TopoDS_Shape> results;
        for (const auto& [part, subs] : byPart) {
            const TopoDS_Shape r = build::removeSubShapes(part->shape, subs, &error);
            if (r.IsNull()) {
                myInPlace.clear();
                results.clear();
                break;
            }
            myInPlace.emplace_back(part, build::simplest(r));
            results.push_back(r);
        }
        if (!results.empty()) {
            shape = oneOrCompound(results);  // the preview
            kind = kindFor(shape);
        }
        if (myOp == Op::Detach && !myInPlace.empty()) {
            // The preview is what goes into the new object (the objects
            // lose it on OK, like Remove sub-shapes).
            const TopAbs_ShapeEnum original = byPart.front().first->shape.ShapeType();
            shape = build::detached(removed, original, &error);
            if (shape.IsNull()) myInPlace.clear();
            else kind = kindFor(shape);
            baseName = "Detached";
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpAddSubShapes(OpCompute& oc) {  // AddSubShapes
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        Part* part = wholePartOf(p->shape("object"));
        if (!part) need = "Click the object to add to.";
        else if (p->shapes("added").empty()) need = "Click the shapes to add.";
        else shape = build::addSubShapes(part->shape, p->shapes("added"), &error);
        if (!shape.IsNull()) {
            myInPlace.emplace_back(part, build::simplest(shape));
            kind = kindFor(shape);
            // Moved rather than copied: whole objects are deleted, sub-shapes
            // removed from their objects (an object left empty is deleted).
            if (p->option("removeOriginals")) removeSources(p->shapes("added"), part);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpChamfer(OpCompute& oc) {  // Chamfer
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        myInPlace.clear();
        const auto edges = p->shapes("edges");
        if (edges.empty()) {
            need = "Click the edges to chamfer.";
            rebuildChamferSides({}, {});
            break;
        }
        Part* owner = wholePartOf(p->shape("shape"));
        if (!owner) {
            need = "Click the object.";
            break;
        }
        for (const TopoDS_Shape& e : edges) {
            int i = 0;
            if (subShapeOwner(e, i) != owner) {
                error = "The edges must be " + owner->name + "'s.";
                break;
            }
        }
        if (!error.isEmpty()) break;
        const bool points = std::all_of(edges.begin(), edges.end(), [](const TopoDS_Shape& e) { return e.ShapeType() == TopAbs_VERTEX; });
        if (!points && std::any_of(edges.begin(), edges.end(), [](const TopoDS_Shape& e) { return e.ShapeType() == TopAbs_VERTEX; })) {
            error = "Edges or points, not both.";
            break;
        }
        std::vector<build::FilletContour> contours;
        QStringList keys;
        std::vector<QString> titles;
        if (points) {  // 2D: each point a row of the tables (its distances along its two edges)
            for (const TopoDS_Shape& v : edges) {
                keys << "v" + QString::number(subShapeMap(owner, TopAbs_VERTEX).FindIndex(v));
                titles.push_back(QString("point %1").arg(subShapeMap(owner, TopAbs_VERTEX).FindIndex(v)));
            }
        } else {
            contours = build::filletContours(owner->shape, edges, &error);
            if (contours.empty()) break;
            for (const auto& c : contours) {
                keys << QString::number(subShapeMap(owner, TopAbs_EDGE).FindIndex(c.edges.front()));
                titles.push_back(QString("%1 edge%2").arg(c.edges.size()).arg(c.edges.size() > 1 ? "s" : ""));
            }
        }
        bool rebuild = keys != myFilletKeys;
        for (int i = 0; i < keys.size() && i < myContourRestore.size(); ++i) {  // the recipe's (Edit, Update)
            const QJsonObject o = myContourRestore[i].toObject();
            myChamferValues[keys[i]] = {o["distance"].toString(), o["distance1"].toString(), o["distance2"].toString(),
                                        o["distanceA"].toString(), o["angle"].toString(), o["otherFace"].toBool()};
            rebuild = true;
        }
        myContourRestore = QJsonArray();
        if (rebuild) rebuildChamferSides(keys, titles);
        std::vector<bool> swapped;  // Distance and angle: the other face
        std::vector<std::pair<double, double>> values;
        for (int i = 0; i < keys.size() && error.isEmpty(); ++i) {
            const ChamferValues& v = myChamferValues[keys[i]];
            swapped.push_back(tab == 2 && v.otherFace);
            const QString ta = tab == 0 ? v.distance : tab == 1 ? v.distance1 : v.distanceA;
            const QString tb = tab == 1 ? v.distance2 : tab == 2 ? v.angle : QString("0");
            double a = 0, b = 0;
            if (!NumberEdit::evaluate(ta, a) || !NumberEdit::evaluate(tb, b))
                error = QString("Contour %1: not a number.").arg(i + 1);
            values.push_back({a, b});
        }
        if (!error.isEmpty()) break;
        if (points) {  // 2D: the distances along each point's two edges (an angle: the second from the first)
            std::vector<std::pair<double, double>> distances;
            for (const auto& [a, b] : values)
                distances.push_back(tab == 0 ? std::pair{a, a} : tab == 1 ? std::pair{a, b} : std::pair{a, a * std::tan(b * M_PI / 180)});
            const TopoDS_Shape result = build::chamfer2d(owner->shape, edges, distances, &error);
            if (result.IsNull()) break;
            myInPlace.emplace_back(owner, result);
            shape = result;
            break;
        }
        // The contours in their colors; the face taking the first distance tinted.
        showFilletMarks(contours, {}, false);
        if (tab > 0)
            for (size_t i = 0; i < contours.size(); ++i) {
                const auto faces = build::contourFaces(owner->shape, contours[i]);
                if (faces.size() != 2) continue;
                Handle(AIS_Shape) face = addOpMark(faces[swapped[i] ? 1 : 0], occColor(filletColor(int(i))), 1.0, AIS_Shaded);
                myViewer->context()->SetTransparency(face, 0.5, Standard_False);
            }
        if (p->number("scale") <= 0) {
            error = "The OCC factor must be positive.";
            break;
        }
        const TopoDS_Shape result = build::chamfer(owner->shape, contours, tab, values, swapped, &error, p->number("scale"));
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = result;
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFillet(OpCompute& oc) {  // Fillet
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        myInPlace.clear();
        const auto edges = p->shapes("edges");
        if (edges.empty()) {
            need = "Click the edges to round.";
            rebuildFilletTables({}, {});
            break;
        }
        // The edges of one object.
        Part* owner = wholePartOf(p->shape("shape"));
        if (!owner) {
            need = "Click the object.";
            break;
        }
        for (const TopoDS_Shape& e : edges) {
            int i = 0;
            if (subShapeOwner(e, i) != owner) {
                error = "The edges must be " + owner->name + "'s.";
                break;
            }
        }
        if (!error.isEmpty()) break;
        const bool points = std::all_of(edges.begin(), edges.end(), [](const TopoDS_Shape& e) { return e.ShapeType() == TopAbs_VERTEX; });
        if (!points && std::any_of(edges.begin(), edges.end(), [](const TopoDS_Shape& e) { return e.ShapeType() == TopAbs_VERTEX; })) {
            error = "Edges or points, not both.";
            break;
        }
        if (points) {  // 2D: a face's corners, a wire's junctions; Variable radius: one radius per point
            QStringList keys;
            std::vector<QString> titles;
            QStringList names;
            for (const OpPanel::FieldInputs& f : p->visibleInputs())
                if (f.name == "edges") names = f.names;
            const TopTools_IndexedMapOfShape& vertices = subShapeMap(owner, TopAbs_VERTEX);
            for (size_t k = 0; k < edges.size(); ++k) {
                keys << QString("v%1").arg(vertices.FindIndex(edges[k]));
                titles.push_back(k < size_t(names.size()) ? names[int(k)] : keys.back());
            }
            bool rebuild = keys != myFilletKeys;
            for (int i = 0; i < keys.size() && i < myContourRestore.size(); ++i) {  // (Edit, Update)
                const QJsonArray rows = myContourRestore[i].toArray();
                if (!rows.isEmpty())
                    myFilletRows[keys[i]] = {{"0", rows.at(0).toArray().at(1).toString()}};
                myFilletEdited.insert(keys[i]);
                rebuild = true;
            }
            myContourRestore = QJsonArray();
            const QString uniform = NumberEdit::format(p->number("radius"));
            for (const QString& key : keys)
                if (!myFilletEdited.count(key) && myFilletRows[key] != std::vector<std::pair<QString, QString>>{{"0", uniform}}) {
                    myFilletRows[key] = {{"0", uniform}};
                    rebuild = true;
                }
            if (rebuild) rebuildPointRadii(keys, titles);
            std::vector<double> radii;
            if (tab == 0) {
                radii = {p->number("radius")};
            } else {
                for (int i = 0; i < keys.size() && error.isEmpty(); ++i) {
                    double r = 0;
                    const auto& rows = myFilletRows[keys[i]];
                    if (rows.empty() || !NumberEdit::evaluate(rows.front().second, r))
                        error = QString("%1: its radius is not a number.").arg(titles[size_t(i)]);
                    radii.push_back(r);
                }
                if (!error.isEmpty()) break;
            }
            const TopoDS_Shape result = build::fillet2d(owner->shape, edges, radii, &error);
            if (result.IsNull()) break;
            myInPlace.emplace_back(owner, result);
            shape = result;
            break;
        }
        const auto contours = build::filletContours(owner->shape, edges, &error);
        if (contours.empty()) break;
        QStringList keys;
        std::vector<QString> titles;
        for (const auto& c : contours) {
            keys << QString::number(subShapeMap(owner, TopAbs_EDGE).FindIndex(c.edges.front()));
            titles.push_back(QString("%1 edge%2%3").arg(c.edges.size()).arg(c.edges.size() > 1 ? "s" : "")
                                 .arg(c.closed ? ", closed" : ""));
        }
        bool rebuild = keys != myFilletKeys;
        // The recipe's tables (Edit, Update): by contour, in order.
        for (int i = 0; i < keys.size() && i < myContourRestore.size(); ++i) {
            auto& rows = myFilletRows[keys[i]];
            rows.clear();
            auto text = [](const QJsonValue& v) { return v.isString() ? v.toString() : NumberEdit::format(v.toDouble()); };
            for (const QJsonValue& row : myContourRestore[i].toArray())
                rows.push_back({text(row.toArray().at(0)), text(row.toArray().at(1))});
            myFilletEdited.insert(keys[i]);
            rebuild = true;
        }
        myContourRestore = QJsonArray();
        // A table never changed: the uniform radius (issue 231).
        const QString uniform = NumberEdit::format(p->number("radius"));
        for (const QString& key : keys)
            if (!myFilletEdited.count(key)) {
                const std::vector<std::pair<QString, QString>> one{{"0", uniform}};
                if (myFilletRows[key] != one) {
                    myFilletRows[key] = one;
                    rebuild = true;
                }
            }
        if (rebuild) rebuildFilletTables(keys, titles);
        std::vector<std::vector<std::pair<double, double>>> laws;
        if (tab == 0) {
            laws = {{{0.0, p->number("radius")}}};
        } else {
            for (int i = 0; i < keys.size() && error.isEmpty(); ++i) {
                std::vector<std::pair<double, double>> law;
                for (const auto& [ptext, rtext] : myFilletRows[keys[i]]) {
                    double pos = 0, radius = 0;
                    if (!NumberEdit::evaluate(ptext, pos) || !NumberEdit::evaluate(rtext, radius)) {
                        error = QString("Contour %1: \"%2\" / \"%3\" is not a number.").arg(i + 1).arg(ptext, rtext);
                        break;
                    }
                    if (pos < 0 || pos > 1) {
                        error = QString("Contour %1: the positions go from 0 to 1.").arg(i + 1);
                        break;
                    }
                    law.push_back({pos, radius});
                }
                std::sort(law.begin(), law.end());
                for (size_t k = 1; k < law.size() && error.isEmpty(); ++k)
                    if (law[k].first == law[k - 1].first) error = QString("Contour %1: two points at the same position.").arg(i + 1);
                if (law.empty() && error.isEmpty()) error = QString("Contour %1: no point.").arg(i + 1);
                laws.push_back(law);
            }
        }
        showFilletMarks(contours, laws, tab == 1 && error.isEmpty());
        if (!error.isEmpty()) break;
        if (p->number("scale") <= 0) {
            error = "The OCC factor must be positive.";
            break;
        }
        const TopoDS_Shape result = build::fillet(owner->shape, contours, laws, &error, p->number("scale"));
        if (result.IsNull()) break;
        myInPlace.emplace_back(owner, build::simplest(result));
        shape = result;
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpMergeEdges(OpCompute& oc) {  // MergeEdges
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        if (tab == 1) {  // faces: in place (one object) or a new object (faces of several)
            baseName = "Face";
            myInPlace.clear();
            const auto faces = p->shapes("faces");
            if (faces.empty()) {
                need = "Click the faces to merge (neighbours on one surface).";
                break;
            }
            Part* owner = nullptr;
            bool one = true;
            for (const TopoDS_Shape& f : faces) {
                int index = 0;
                Part* o = subShapeOwner(f, index);
                if (!o) o = wholePartOf(f);
                if (!owner) owner = o;
                if (!o || o != owner) one = false;
            }
            auto count = [](const TopoDS_Shape& s) {
                TopTools_IndexedMapOfShape m;
                TopExp::MapShapes(s, TopAbs_FACE, m);
                return m.Extent();
            };
            if (one && owner) {
                const TopoDS_Shape result = build::mergeFaces(owner->shape, faces, p->option("mergeEdges"), &error);
                if (result.IsNull()) break;
                if (count(result) == count(owner->shape)) {
                    error = "Nothing merged: no two of these faces are neighbours on one surface.";
                    break;
                }
                myInPlace.emplace_back(owner, build::simplest(result));
                shape = result;
            } else {
                shape = build::mergeLooseFaces(faces, p->option("mergeEdges"), &error);
                if (!shape.IsNull() && count(shape) == int(faces.size())) {
                    shape.Nullify();
                    error = "Nothing merged: no two of these faces are neighbours on one surface.";
                    break;
                }
            }
            if (!shape.IsNull()) {
                shape = build::simplest(shape);
                kind = kindFor(shape);
            }
            break;
        }
        baseName = "Edge";
        myInPlace.clear();
        const auto edges = p->shapes("edges");
        if (edges.size() < 2) {
            need = "Click the edges to merge (two or more, joined end to end).";
            break;
        }
        // Edges of one object (not the whole of it: a wire given is merged into a new edge, as before): merged in
        // place, its wires / faces / solids made again around the new edge.
        Part* owner = nullptr;
        bool sub = true;
        for (const TopoDS_Shape& e : edges) {
            int index = 0;
            Part* o = subShapeOwner(e, index);
            if (!o || wholePartOf(e) || (owner && o != owner)) sub = false;
            if (!owner) owner = o;
        }
        if (sub && owner) {
            const TopoDS_Shape result = build::mergeEdgesIn(owner->shape, edges, &error);
            if (result.IsNull()) break;
            if (!p->option("copyEdges")) myInPlace.emplace_back(owner, build::simplest(result));
            shape = build::simplest(result);
            kind = kindFor(shape);
            baseName = owner->name;
            break;
        }
        shape = build::mergeEdges(edges, &error);
        kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpReverseEdges(OpCompute& oc) {  // ReverseEdges
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        myInPlaceDeleted.clear();
        // Per object: the edges and faces to reverse. A face: its normal; an edge: its own direction; a whole
        // object (or a wire, shell, solid of it): all its faces and all its edges.
        struct Targets {
            Part* owner;
            std::vector<TopoDS_Shape> edges, faces;
        };
        auto addTargets = [](const TopoDS_Shape& src, std::vector<TopoDS_Shape>& edges, std::vector<TopoDS_Shape>& faces) {
            if (src.ShapeType() == TopAbs_EDGE) {
                edges.push_back(src);
                return;
            }
            for (TopExp_Explorer ex(src, TopAbs_FACE); ex.More(); ex.Next()) faces.push_back(ex.Current());
            if (src.ShapeType() != TopAbs_FACE)
                for (TopExp_Explorer ex(src, TopAbs_EDGE); ex.More(); ex.Next()) edges.push_back(ex.Current());
        };
        std::vector<Targets> byOwner;
        for (const TopoDS_Shape& src : p->shapes("shapes")) {
            int index = 0;
            Part* owner = wholePartOf(src);
            if (!owner) owner = subShapeOwner(src, index);
            if (!owner) continue;
            auto it = std::find_if(byOwner.begin(), byOwner.end(), [owner](const Targets& t) { return t.owner == owner; });
            if (it == byOwner.end()) it = byOwner.insert(byOwner.end(), Targets{owner, {}, {}});
            addTargets(src, it->edges, it->faces);
        }
        if (byOwner.empty()) {
            need = "Click the edges / faces to reverse (or shapes: all of theirs).";
            break;
        }
        // Make a copy: each shape clicked reversed on its own (a face copied alone is no solid's: its side
        // can turn). In place: each object changed (on OK); the preview only what was processed: each
        // shape clicked as it became.
        int kept = 0;
        TopTools_DataMapOfShapeShape history;
        if (p->hasOption("copy") && p->option("copy")) {
            std::vector<TopoDS_Shape> pieces;
            for (const TopoDS_Shape& src : p->shapes("shapes")) {
                std::vector<TopoDS_Shape> edges, faces;
                addTargets(src, edges, faces);
                int k = 0;
                // A copy of its own (new sub-shapes: not the same as the object's, as a reversed face
                // alone would be).
                pieces.push_back(BRepBuilderAPI_Copy(build::reverse(src, edges, faces, &k)).Shape());
                kept += k;
            }
            if (kept > 0) myOpWarning = QString("%1 face(s) of solids not reversed: a solid gives its faces' side.").arg(kept);
            shape = oneOrCompound(pieces);
            kind = kindFor(shape);
            addOpMark(edgeArrows(shape), previewColor(), 2.0);
            break;
        }
        for (const Targets& t : byOwner) {
            int k = 0;
            const TopoDS_Shape r = build::reverse(t.owner->shape, t.edges, t.faces, &k, &history);
            kept += k;
            if (r.IsNull()) continue;
            myInPlace.emplace_back(t.owner, r);
            history.Bind(t.owner->shape, r);
        }
        if (kept > 0) myOpWarning = QString("%1 face(s) of solids not reversed: a solid gives its faces' side.").arg(kept);
        std::vector<TopoDS_Shape> pieces;
        for (const TopoDS_Shape& src : p->shapes("shapes")) pieces.push_back(history.IsBound(src) ? history(src) : src);
        shape = oneOrCompound(pieces);
        kind = kindFor(shape);
        // The new orientation on the preview (the start's: in the original, Show original).
        addOpMark(edgeArrows(shape), previewColor(), 2.0);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpMergeFaces(OpCompute& oc) {  // MergeFaces
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        std::vector<TopoDS_Shape> results;
        for (const TopoDS_Shape& src : p->shapes("shapes")) {
            Part* part = wholePartOf(src);
            if (!part) {
                error = "Merge faces: whole objects only.";
                break;
            }
            const TopoDS_Shape result = build::mergeFaces(part->shape, p->option("mergeEdges"), &error);
            if (result.IsNull()) break;
            myInPlace.emplace_back(part, build::simplest(result));
            results.push_back(result);
        }
        if (results.empty() && error.isEmpty()) need = "Click the objects.";
        if (!error.isEmpty()) {
            myInPlace.clear();
            break;
        }
        if (!results.empty()) {
            shape = oneOrCompound(results);
            kind = kindFor(shape);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpSew(OpCompute& oc) {  // Sew
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        myInPlaceDeleted.clear();
        std::vector<Part*> parts;
        for (const TopoDS_Shape& src : p->shapes("shapes")) {
            Part* part = wholePartOf(src);
            if (!part) {
                error = "Sewing: whole objects only.";
                break;
            }
            if (std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
        }
        if (!error.isEmpty()) break;
        if (parts.empty()) {
            need = "Click the objects to sew.";
            p->setNote("report", QString());
            break;
        }
        const double tolerance = p->number("tolerance");
        const bool nonManifold = p->option("nonManifold");
        int free = 0;
        // Several objects: sewn together into a new object, the inputs unchanged
        // ("Make a copy" grayed out: there is nothing else to do).
        p->setOptionEnabled("copy", parts.size() < 2);
        std::vector<TopoDS_Shape> all;
        for (Part* part : parts) all.push_back(part->shape);
        const TopoDS_Shape result = build::sew(all, tolerance, nonManifold, &free, &error);
        if (result.IsNull()) break;
        if (parts.size() == 1) myInPlace.emplace_back(parts.front(), build::simplest(result));
        p->setNote("report", QString("Free edges: %1").arg(free));
        shape = build::simplest(result);
        kind = kindFor(shape);  // a new object (several objects, Make a copy): named after its type
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpSplit(OpCompute& oc) {  // Split
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        if (p->shapes("shapes").empty()) {
            need = "Click the objects (or sub-shapes) to split.";
            break;
        }
        myInPlace.clear();
        const auto selected = p->shapes("shapes");
        const bool anySub = std::any_of(selected.begin(), selected.end(), [this](const TopoDS_Shape& s) { return !wholePartOf(s); });
        if (tab == 1 && selected.size() > 1 && anySub) {
            // Sub-shapes (and objects): cut where they meet one another; each object split there, in place.
            std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> owners;  // no sub-shape: the whole object
            for (const TopoDS_Shape& src : selected) {
                Part* part = wholePartOf(src);
                int index = 0;
                const bool whole = part != nullptr;
                if (!part) part = subShapeOwner(src, index);
                if (!part) continue;
                auto it = std::find_if(owners.begin(), owners.end(), [&](const auto& o) { return o.first == part; });
                if (it == owners.end()) it = owners.insert(owners.end(), {part, {}});
                if (whole) it->second = {TopoDS_Shape()};
                else if (it->second.empty() || !it->second.front().IsNull()) it->second.push_back(src);
            }
            std::vector<TopoDS_Shape> results;
            for (const auto& [part, subs] : owners) {
                const bool whole = !subs.empty() && subs.front().IsNull();
                std::vector<TopoDS_Shape> others;  // what cuts it: every other shape given
                for (const auto& [other, otherSubs] : owners) {
                    if (other == part) continue;
                    if (!otherSubs.empty() && otherSubs.front().IsNull()) others.push_back(other->shape);
                    else others.insert(others.end(), otherSubs.begin(), otherSubs.end());
                }
                const TopoDS_Shape result = whole ? build::split(part->shape, others, &error)
                                                  : build::splitSubShapesTogether(part->shape, subs, others, &error);
                if (result.IsNull()) break;
                myInPlace.emplace_back(part, result);
                results.push_back(result);
            }
            if (!error.isEmpty()) myInPlace.clear();
            else shape = oneOrCompound(results);
            break;
        }
        if (tab == 1 && p->shapes("shapes").size() > 1) {
            // Several objects: cut by one another, as the parts of one compound (issue 222); each its pieces.
            std::vector<Part*> objects;
            std::vector<TopoDS_Shape> shapes, pieces;
            for (const TopoDS_Shape& src : p->shapes("shapes")) {
                Part* part = wholePartOf(src);
                if (!part) {
                    error = "Between their parts: whole objects only.";
                    break;
                }
                objects.push_back(part);
                shapes.push_back(part->shape);
            }
            if (!error.isEmpty() || !build::splitTogether(shapes, pieces, &error)) break;
            for (size_t i = 0; i < objects.size(); ++i) myInPlace.emplace_back(objects[i], pieces[i]);
            shape = oneOrCompound(pieces);
            break;
        }
        if (tab == 1) {  // one object: its parts cut one another
            std::vector<TopoDS_Shape> results;
            for (const TopoDS_Shape& src : p->shapes("shapes")) {
                Part* part = wholePartOf(src);
                if (!part) {
                    error = "Between their parts: whole objects (compounds) only.";
                    break;
                }
                const TopoDS_Shape result = build::splitBetweenParts(part->shape, &error);
                if (result.IsNull()) break;
                myInPlace.emplace_back(part, result);
                results.push_back(result);
            }
            if (!error.isEmpty()) myInPlace.clear();
            else shape = oneOrCompound(results);
            break;
        }
        if (p->shapes("tools").empty()) {
            need = "Click the cutting shapes (tools).";
            break;
        }
        // Each object changed: split whole, or only its sub-shapes in Shapes.
        myInPlace.clear();
        std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> owners;  // no sub-shape: whole
        for (const TopoDS_Shape& src : p->shapes("shapes")) {
            Part* part = wholePartOf(src);
            int index = 0;
            const bool whole = part != nullptr;
            if (!part) part = subShapeOwner(src, index);
            if (!part) continue;
            auto it = std::find_if(owners.begin(), owners.end(), [&](const auto& o) { return o.first == part; });
            if (it == owners.end()) it = owners.insert(owners.end(), {part, {}});
            if (whole) {
                it->second = {TopoDS_Shape()};  // a null: the whole object
            } else if (it->second.empty() || !it->second.front().IsNull()) {
                it->second.push_back(src);
            }
        }
        std::vector<TopoDS_Shape> results;
        for (const auto& [part, subs] : owners) {
            const bool whole = !subs.empty() && subs.front().IsNull();
            // In place: the whole object (on OK); the preview (and a copy): what was clicked, split.
            TopoDS_Shape pieces;
            const TopoDS_Shape result = whole ? build::split(part->shape, p->shapes("tools"), &error)
                                              : build::splitSubShapes(part->shape, subs, p->shapes("tools"), &error, &pieces);
            if (result.IsNull()) {
                myInPlace.clear();
                results.clear();
                break;
            }
            myInPlace.emplace_back(part, build::simplest(result));
            results.push_back(whole ? result : pieces);
        }
        if (!results.empty()) shape = oneOrCompound(results);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFuse(OpCompute& oc) {  // Fuse, Common, Cut
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        const auto op = myOp == Op::Fuse   ? build::BooleanOp::Fuse
                        : myOp == Op::Common ? build::BooleanOp::Common
                                             : build::BooleanOp::Cut;
        baseName = myOp == Op::Fuse ? "Fuse" : myOp == Op::Common ? "Common" : "Cut";
        if (myOp != Op::Cut && p->shapes("shapes").size() < 2) need = "Click two shapes or more.";
        else if (myOp == Op::Cut && p->shapes("shapes").empty()) need = "Click the shapes to cut.";
        else if (myOp == Op::Cut && p->shapes("tools").empty()) need = "Click the tools.";
        else shape = build::boolean(op, p->shapes("shapes"), p->shapes("tools"), &error, &myOpWarning);
        if (!shape.IsNull()) kind = kindFor(shape);
        // Cut without "Make a copy" (issue 169): each object of Shapes is cut in place (sub-shapes: a new object).
        myInPlace.clear();
        if (myOp == Op::Cut && !shape.IsNull() && p->hasOption("copy") && !p->option("copy")) {
            std::vector<std::pair<Part*, TopoDS_Shape>> cut;
            for (const TopoDS_Shape& s : p->shapes("shapes")) {
                Part* whole = wholePartOf(s);
                if (!whole) {
                    cut.clear();
                    break;
                }
                QString ignored;
                const TopoDS_Shape r = build::boolean(op, {s}, p->shapes("tools"), &ignored, nullptr);
                if (r.IsNull()) {
                    cut.clear();
                    break;
                }
                cut.emplace_back(whole, build::simplest(r));
            }
            myInPlace = cut;
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpDuplicate(OpCompute& oc) {  // Duplicate
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    [[maybe_unused]] std::unique_ptr<Part>& custom = oc.custom;
    do {  // (break: computed)
        const auto sources = p->shapes("shapes");
        if (sources.empty()) {
            need = "Click the shapes to duplicate.";
            break;
        }
        // A single whole object keeps everything (kind, parameters, placement,
        // color); otherwise copies of the shapes, in a compound if several.
        Part* whole = nullptr;
        if (sources.size() == 1)
            for (const auto& up : myParts)
                if (up->shape.IsSame(sources.front())) whole = up.get();
        if (whole) {
            custom = std::make_unique<Part>(*whole);
            custom->nullifyPresentations();
            custom->id = 0;
            custom->uid = 0;
            custom->parents.clear();
            custom->setShape(build::copy(whole->geometry));  // independent sub-shapes
        } else {
            // Whole objects: copies; sub-shapes: copies assembled like their object
            // (Detach without taking them away: faces of a solid -> a shell...).
            std::vector<TopoDS_Shape> copies;
            std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byOwner;
            for (const TopoDS_Shape& s : sources) {
                int index = 0;
                Part* owner = wholePartOf(s) ? nullptr : subShapeOwner(s, index);
                if (!owner) {
                    copies.push_back(build::copy(s));
                    continue;
                }
                auto it = std::find_if(byOwner.begin(), byOwner.end(), [&](const auto& e) { return e.first == owner; });
                if (it == byOwner.end()) byOwner.push_back({owner, {s}});
                else it->second.push_back(s);
            }
            for (const auto& [owner, subs] : byOwner) {
                const TopoDS_Shape assembled = build::detached(subs, owner->shape.ShapeType(), &error);
                if (!assembled.IsNull()) copies.push_back(assembled);
            }
            shape = oneOrCompound(copies);
            kind = kindFor(shape);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpTranslation(OpCompute& oc) {  // Translation, Rotation, MoveTo
    do {  // (break: computed)
        break;
    } while (false);
    return true;
}

TopoDS_Shape MainWindow::faceOfEdge(const TopoDS_Shape& edge) const {
    int index = 0;
    Part* owner = ownerOf(edge, index);
    if (!owner || owner->shape.IsNull()) return TopoDS_Shape();
    TopTools_IndexedDataMapOfShapeListOfShape faces;
    TopExp::MapShapesAndAncestors(owner->shape, TopAbs_EDGE, TopAbs_FACE, faces);
    const int k = faces.FindIndex(edge);
    return k > 0 && faces(k).Extent() == 1 ? faces(k).First() : TopoDS_Shape();
}

bool MainWindow::computeOpRebuild(OpCompute& oc) {  // Rebuild
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const auto shapes = p->shapes("shapes");
        if (shapes.empty()) {
            need = "Click the faces, edges or objects to rebuild.";
            break;
        }
        // By object: its sub-shapes given (a whole object: all its faces and free edges).
        std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byObject;
        for (const TopoDS_Shape& s : shapes) {
            int index = 0;
            Part* owner = wholePartOf(s);
            const bool whole = owner != nullptr;
            if (!owner) owner = subShapeOwner(s, index);
            if (!owner) continue;
            auto it = std::find_if(byObject.begin(), byObject.end(), [&](const auto& e) { return e.first == owner; });
            if (it == byObject.end()) {
                byObject.push_back({owner, {}});
                it = byObject.end() - 1;
            }
            it->second.push_back(whole ? owner->shape : s);
        }
        surf::RebuildSpec spec;
        spec.degree = int(std::lround(p->number("degree")));
        spec.poles = int(std::lround(p->number("poles")));
        spec.smoothing = p->number("smoothing");
        double worst = 0;
        std::vector<TopoDS_Shape> results;
        for (const auto& [owner, subs] : byObject) {
            double deviation = 0;
            const TopoDS_Shape r = surf::rebuild(owner->shape, subs, spec, &deviation, &error);
            if (r.IsNull()) break;
            worst = std::max(worst, deviation);
            myInPlace.emplace_back(owner, build::simplest(r));
            results.push_back(build::simplest(r));
        }
        if (!error.isEmpty() || results.empty()) break;
        extra << QString("(deviation %1)").arg(worst, 0, 'g', 3);
        shape = oneOrCompound(results);
        kind = kindFor(shape);
        baseName = "Rebuilt";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpMatch(OpCompute& oc) {  // Match
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const TopoDS_Shape face = p->shape("face"), edge = p->shape("edge"), target = p->shape("target");
        if (face.IsNull()) need = "Click the face to change.";
        else if (edge.IsNull()) need = "Click the side to move (an edge of the face).";
        else if (target.IsNull()) need = "Click the target edge.";
        if (!need.isEmpty()) break;
        int index = 0;
        Part* owner = subShapeOwner(face, index);
        if (!owner) owner = wholePartOf(face);
        if (!owner) {
            error = "The face must belong to an object.";
            break;
        }
        const int continuity[] = {2, 1, 0};  // (the choice's order: G2, G1, G0)
        const int wanted = continuity[std::clamp(p->choice("continuity"), 0, 2)];
        TopoDS_Shape targetFace = p->shape("targetFace");
        if (targetFace.IsNull()) targetFace = faceOfEdge(target);
        if (wanted > 0 && targetFace.IsNull()) {
            error = "The target edge has no single face: click its face (Target face) for G1 / G2.";
            break;
        }
        QString report;
        const TopoDS_Shape r = surf::matchSurface(owner->shape, face, edge, target, targetFace, wanted, p->number("reach"),
                                                  &report, &error);
        if (r.IsNull()) break;
        if (!report.isEmpty()) extra << "(" + report + ")";
        myInPlace.emplace_back(owner, build::simplest(r));
        shape = build::simplest(r);
        kind = kindFor(shape);
        baseName = "Matched";
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpPatch(OpCompute& oc) {  // Patch
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        myInPlace.clear();
        const auto faces = p->shapes("faces");
        if (faces.empty()) {
            need = "Click the faces to replace.";
            break;
        }
        int index = 0;
        Part* owner = subShapeOwner(faces.front(), index);
        if (!owner) owner = wholePartOf(faces.front());
        for (const TopoDS_Shape& f : faces) {
            int i = 0;
            if (owner && subShapeOwner(f, i) != owner && wholePartOf(f) != owner) owner = nullptr;
        }
        if (!owner) {
            error = "The faces must be of one object.";
            break;
        }
        const int continuity[] = {1, 2, 0};  // (the choice's order: G1, G2, G0)
        QString report;
        const TopoDS_Shape r = surf::patchFaces(owner->shape, faces, continuity[std::clamp(p->choice("continuity"), 0, 2)],
                                                int(std::lround(p->number("detail"))), &report, &myOpWarning, &error);
        if (r.IsNull()) break;
        if (!report.isEmpty()) extra << "(" + report + ")";
        myInPlace.emplace_back(owner, build::simplest(r));
        shape = build::simplest(r);
        kind = kindFor(shape);
        baseName = "Patched";
        break;
    } while (false);
    return true;
}
