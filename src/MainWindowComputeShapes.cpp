// MainWindow: computing the shapes operations (updateOpNow: their preview, their result).
#include "MainWindowIncludes.h"

bool MainWindow::computeOpFace(OpCompute& oc) {  // Face
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        if (tab == 4) {  // Continuity: joined to the faces along the contour
            const auto edges = p->shapes("joinEdges");
            if (edges.empty()) {
                need = "Click the edges of a closed contour.";
                break;
            }
            // Each edge's face: the one face of its object holding it (none, or two: joined only).
            std::vector<TopoDS_Shape> supports;
            for (const TopoDS_Shape& e : edges) {
                int index = 0;
                Part* owner = ownerOf(e, index);
                TopoDS_Shape support;
                if (owner && !owner->shape.IsNull()) {
                    TopTools_IndexedDataMapOfShapeListOfShape faces;
                    TopExp::MapShapesAndAncestors(owner->shape, TopAbs_EDGE, TopAbs_FACE, faces);
                    const int k = faces.FindIndex(e);
                    if (k > 0 && faces(k).Extent() == 1) support = faces(k).First();
                }
                supports.push_back(support);
            }
            QString report;
            const int continuity[] = {1, 2, 0};  // (the choice's order: G1, G2, G0)
            shape = surf::boundarySurface(edges, supports, continuity[std::clamp(p->choice("joinContinuity"), 0, 2)], p->shapes("through"),
                                          int(std::lround(p->number("joinDetail"))), &report, &myOpWarning, &error);
            if (!report.isEmpty()) extra << "(" + report + ")";
            break;
        }
        if (tab == 1) {  // Tangent
            const auto edges = p->shapes("contour");
            QStringList names;
            for (const OpPanel::FieldInputs& f : p->visibleInputs())
                if (f.name == "contour") names = f.names;
            QString pickError;
            std::vector<double> strengths;
            const std::vector<TopoDS_Shape> perEdge = tangentSupports(edges, &pickError, &strengths);
            if (edges.size() < 2) need = "Click the edges of a closed contour.";
            else {
                shape = build::tangentFilling(edges, perEdge, &error, &myOpWarning, strengths);
                if (!pickError.isEmpty()) myOpWarning = pickError;  // (the face made without it)
            }
            updateTangentTable(edges, names);
            break;
        }
        if (tab == 3) {  // on a face
            if (p->shape("surfaceFace").IsNull()) need = "Click the face (its surface).";
            else if (p->shapes("boundary").empty()) need = "Click the edges or wires of the contour.";
            else shape = build::faceOnFace(p->shape("surfaceFace"), p->shapes("boundary"), &error);
            break;
        }
        if (tab == 0 && p->shapes("edges").empty())
            need = "Click edges forming a closed planar contour.";
        else if (tab == 2 && p->shapes("points").size() < 3)
            need = "Click three points or more (in order).";
        else
            shape = build::make(kind, p->shapes(tab == 0 ? "edges" : "points"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpShell(OpCompute& oc) {  // Shell, Solid
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = myOp == Op::Shell ? PrimKind::Shell : PrimKind::Solid;
        if (p->shapes("faces").empty()) need = "Click faces.";
        else shape = build::make(kind, p->shapes("faces"), &error, myOp == Op::Shell ? p->number("tolerance") : 1e-6);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCompSolid(OpCompute& oc) {  // CompSolid
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::CompSolid;
        if (p->shapes("solids").empty()) need = "Click solids.";
        else shape = build::make(kind, p->shapes("solids"), &error, p->number("tolerance"));
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpCompound(OpCompute& oc) {  // Compound
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    do {  // (break: computed)
        if (p->shapes("shapes").empty()) need = "Click the shapes.";
        else shape = build::make(PrimKind::Compound, p->shapes("shapes"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpBlock(OpCompute& oc) {  // Block
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Solid;
        baseName = "Block";
        if (p->shape("bottom").IsNull()) need = "Click the bottom face (a quadrangle).";
        else if (p->shape("top").IsNull()) need = "Click the top face (a quadrangle).";
        else shape = build::block(p->shape("bottom"), p->shape("top"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFilling(OpCompute& oc) {  // Filling
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Filling";
        const bool broken = p->option("broken");
        extra << (broken ? "(broken at each profile)" : "(smooth)");
        const auto profiles = p->shapes(tab == 0 ? "edges" : "wires");
        const auto guides = p->shapes("guides");
        const TopoDS_Shape startFace = p->shape("startTangent"), endFace = p->shape("endTangent");
        if (profiles.size() < 2) need = "Click two profiles or more, in order.";
        else if (!startFace.IsNull() || !endFace.IsNull()) {  // tangent to faces at its ends
            extra.clear();
            extra << "(tangent at its ends)";
            if (profiles.size() == 2 && tab == 0)
                shape = build::tangentLoft(profiles[0], profiles[1], startFace, endFace, &error, &myOpWarning);
            else if (!guides.empty()) error = "Tangent at the ends: without guides.";
            else shape = surf::tangentLoft(profiles, startFace, endFace, &error);
        } else if (!guides.empty()) {
            // A network (two guides or more, each crossing every profile): a Gordon surface, exactly through all the
            // curves; otherwise (or if it cannot be made) the filling following the guides.
            extra.clear();
            QString why;
            if (profiles.size() >= 2 && guides.size() >= 2) shape = build::gordon(profiles, guides, &why);
            if (!shape.IsNull()) {
                extra << "(Gordon: through every curve)";
            } else {
                extra << "(guided)";
                shape = build::guidedFilling(profiles, guides, &error);
                if (!shape.IsNull() && !why.isEmpty()) myOpWarning = "Not a Gordon surface (" + why + "): a filling, near the guides.";
            }
        } else
            shape = build::filling(profiles, !broken, &error);
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpRevolution(OpCompute& oc) {  // Revolution
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Revolution";
        const double angle = p->number(tab == 0 ? "axisAngle" : "dirAngle");
        extra << QString("(%1°)").arg(angle);
        // The axis: an edge, or the point and the direction (an edge made of them).
        TopoDS_Shape axis = tab == 0 ? p->shape("axis") : TopoDS_Shape();
        if (tab == 1 && !p->shape("point").IsNull()) {
            const gp_Vec d(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
            const gp_Pnt at = pointOf(p->shape("point"));
            if (d.Magnitude() < 1e-12) error = "The direction is null.";
            else axis = BRepBuilderAPI_MakeEdge(at, at.Translated(d.Normalized() * prim::baseSize())).Shape();
        }
        if (p->shapes("shapes").empty()) need = "Click the shapes to revolve.";
        else if (!error.isEmpty()) break;
        else if (axis.IsNull()) need = tab == 0 ? "Click the axis (a straight edge)." : "Click the point of the axis.";
        else if (std::abs(angle) < 1e-9) error = "A revolution of 0° makes no shape.";
        else if ((std::abs(p->number("scale") - 1) > 0 || std::abs(p->number("turn")) > 0) &&
                 std::abs(p->number("pitch")) > 0)
            error = "A pitch with a scale or a turning: not possible yet.";
        else if (std::abs(p->number("scale") - 1) > 0 || std::abs(p->number("turn")) > 0) {
            if (std::abs(p->number("scale") - 1) > 0) extra << QString("(scale %1 at the end)").arg(p->number("scale"));
            if (std::abs(p->number("turn")) > 0) extra << QString("(turning %1°)").arg(p->number("turn"));
            shape = oc.eachSource([&](const TopoDS_Shape& src) {
                return build::scaledRevolution(src, axis, angle, p->number("scale"), p->number("turn"), &error,
                                               p->option("bothSides"));
            });
        } else if (std::abs(p->number("pitch")) > 0) {  // helical: along the axis by the pitch per turn
            const double pitch = p->number("pitch");
            extra << QString("(pitch %1)").arg(pitch);
            TopoDS_Vertex first, last;
            TopExp::Vertices(TopoDS::Edge(axis), first, last, Standard_True);  // oriented, like the revolution
            const gp_Pnt a = BRep_Tool::Pnt(first), b = BRep_Tool::Pnt(last);
            if (a.Distance(b) < 1e-12) error = "The axis has no length.";
            else {
                const gp_Ax1 ax(a, gp_Dir(gp_Vec(a, b)));
                double turns = std::abs(angle) / 360;
                const bool left = angle < 0;
                shape = oc.eachSource([&](const TopoDS_Shape& src) {
                    TopoDS_Shape base = src;
                    double n = turns;
                    if (p->option("bothSides")) {  // from the shape screwed back, twice the turns
                        gp_Trsf turn, move;
                        turn.SetRotation(ax, -angle * M_PI / 180);
                        move.SetTranslation(gp_Vec(ax.Direction()) * (-pitch * turns));
                        base = BRepBuilderAPI_Transform(src, move * turn, Standard_True).Shape();
                        n = 2 * turns;
                    }
                    return build::helicalSweep(base, ax, pitch, n, left, &error);
                });
            }
        } else
            shape = oc.eachSource([&](const TopoDS_Shape& src) {
                return build::revolution(src, axis, angle, &error, p->option("bothSides"));
            });
        if (p->option("bothSides")) extra << "(both sides)";
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpExtrusion(OpCompute& oc) {  // Extrusion
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Extrusion";
        gp_Vec vector(0, 0, 0);
        // Scale S reached at the end: rate (S - 1) / length (build::scaledExtrusion: 1 + rate d);
        // both sides: 2 - S at the other end.
        const double endScale = p->number("scale");
        const bool scaled = std::abs(endScale - 1) > 0;
        if (scaled) extra << QString("(scale %1 at the end)").arg(endScale);
        const double turn = p->number("turn");
        if (std::abs(turn) > 0) extra << QString("(turning %1°)").arg(turn);
        auto extrude = [&](const TopoDS_Shape& src, const gp_Vec& v) {
            const double length = v.Magnitude();
            if (std::abs(turn) > 0 && length >= 1e-12 && p->option("continuousTurn"))  // an exact sweep
                return build::twistedExtrusion(src, v, turn, endScale, &error, p->option("bothSides"));
            if ((!scaled && std::abs(turn) == 0) || length < 1e-12)
                return build::extrusion(src, v, &error, p->option("bothSides"));
            // Linear: ruled between the start and the end section, scaled and turned (issue 145).
            const gp_XYZ rates = gp_XYZ(1, 1, 1) * ((endScale - 1) / length);
            return build::scaledExtrusion(src, v, rates, &error, p->option("bothSides"), turn);
        };
        if (tab == 0) {
            vector.SetCoord(p->number("dx"), p->number("dy"), p->number("dz"));
            if (vector.Magnitude() < 1e-9) error = "An extrusion of length 0 makes no shape.";
        } else if (tab == 1) {
            gp_Pnt start;
            if (p->shape("vector").IsNull()) need = "Click the vector (a straight edge).";
            else if (!edgeVector(p->shape("vector"), start, vector))
                error = "The vector must be a straight edge.";
            else if (p->number("distance") != 0)
                vector = vector.Normalized() * p->number("distance");
        } else if (tab == 2) {
            if (p->shape("from").IsNull()) need = "Click the start point.";
            else if (p->shape("to").IsNull()) need = "Click the end point.";
            else vector = gp_Vec(pointOf(p->shape("from")), pointOf(p->shape("to")));
        }
        if (tab == 4) {  // along a path (the former Sweep)
            const auto edges = p->shapes("path");
            if (p->shapes("shapes").empty()) need = "Click the profiles.";
            else if (edges.empty()) need = "Click the path.";
            if (!need.isEmpty()) break;
            TopoDS_Compound all;
            BRep_Builder builder;
            builder.MakeCompound(all);
            for (const TopoDS_Shape& e : edges) builder.Add(all, e);
            const TopoDS_Shape path = edges.size() == 1 ? edges.front() : TopoDS_Shape(all);
            const bool keep = p->option("keepOrientation");
            if (keep) extra << "(orientation kept)";
            const TopoDS_Shape guide = p->shape("guide");
            const bool scaled = !guide.IsNull() && p->option("scaleToGuide");
            if (!guide.IsNull()) extra << (scaled ? "(guided, scaled)" : "(guided)");
            shape = oc.eachSource([&](const TopoDS_Shape& src) { return build::sweep(src, path, keep, &error, guide, scaled); });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        if (tab == 3) {  // along each face's normal
            const double distance = p->number("normalDistance");
            extra << QString("(normal, %1)").arg(distance);
            if (p->shapes("shapes").empty()) need = "Click the faces to extrude.";
            else if (distance == 0) need = "Set the distance.";
            else shape = oc.eachSource([&](const TopoDS_Shape& src) {
                gp_Pnt origin;
                gp_Dir normal;
                if (src.ShapeType() != TopAbs_FACE) {
                    error = "Along the normal: faces only.";
                    return TopoDS_Shape();
                }
                if (!build::faceNormal(src, nullptr, origin, normal, &error)) return TopoDS_Shape();
                return extrude(src, gp_Vec(normal) * distance);
            });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        if (p->shapes("shapes").empty()) need = "Click the shapes to extrude.";
        if (need.isEmpty() && error.isEmpty()) {
            extra << QString("(vector %1, %2, %3)").arg(vector.X()).arg(vector.Y()).arg(vector.Z());
            shape = oc.eachSource([&](const TopoDS_Shape& src) { return extrude(src, vector); });
            if (p->option("bothSides")) extra << "(both sides)";
        }
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpProjection(OpCompute& oc) {  // Projection
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Projection";
        const TopoDS_Shape target = p->shape(tab == 0 ? "face" : "edge");
        if (p->shapes("shapes").empty()) need = "Click the vertices or edges to project.";
        else if (target.IsNull()) need = tab == 0 ? "Click the face." : "Click the edge.";
        else shape = oc.eachSource([&](const TopoDS_Shape& src) {
            return build::projection(src, target, &error);
        });
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpExtend(OpCompute& oc) {  // Extend
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Extended";
        if (p->shape("face").IsNull()) need = "Click the face to extend.";
        else if (p->shape("edge").IsNull()) need = "Click the edge of the side to extend.";
        else {
            const int continuity = p->choice("continuity") == 0 ? 0 : p->choice("continuity") == 1 ? 2 : 1;
            const TopoDS_Shape until = p->shape("until");
            double length = p->number("length");
            if (!until.IsNull()) {  // far enough to cross it, then cut back
                Bnd_Box box;
                BRepBndLib::Add(p->shape("face"), box);
                BRepBndLib::Add(until, box);
                length = 1.5 * std::sqrt(box.SquareExtent());
                p->setValueEnabled("length", false);
            } else
                p->setValueEnabled("length", true);
            shape = build::extendFace(p->shape("face"), p->shape("edge"), length, continuity, &error);
            if (!shape.IsNull() && !until.IsNull()) shape = surf::cutAtLimit(shape, p->shape("face"), until, &error);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFitSurface(OpCompute& oc) {  // FitSurface
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Fitted";
        std::vector<gp_Pnt> points;
        for (const TopoDS_Shape& s : p->shapes("points")) {
            if (const Part* part = wholePartOf(s); part && !part->deadMesh.isEmpty()) {  // an imported mesh: its nodes
                if (MeshState* m = freshMesh(const_cast<Part*>(part)))
                    for (const meshview::Mesh::Face& f : m->mesh->faces)
                        for (int i = 1; i <= f.triangulation->NbNodes(); ++i)
                            points.push_back(f.triangulation->Node(i).Transformed(part->placement));
                continue;
            }
            TopTools_IndexedMapOfShape vertices;
            TopExp::MapShapes(s, TopAbs_VERTEX, vertices);
            for (int i = 1; i <= vertices.Extent(); ++i) points.push_back(BRep_Tool::Pnt(TopoDS::Vertex(vertices(i))));
        }
        if (points.empty()) {
            need = "Click the points (vertices, a point cloud, an imported mesh).";
            break;
        }
        double deviation = 0;
        shape = build::fitSurface(points, int(std::lround(p->number("grid"))), p->number("tolerance"), &deviation, &error);
        if (!shape.IsNull())
            extra << QString("(%1 points, the farthest at %2)").arg(points.size()).arg(QString::number(deviation, 'g', 3));
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpDeform(OpCompute& oc) {  // Deform
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Deformed";
        const TopoDS_Shape face = p->shape("face");
        const auto points = p->shapes("points");
        QStringList names;
        for (const OpPanel::FieldInputs& f : p->visibleInputs())
            if (f.name == "points") names = f.names;
        if (myPulls.size() != points.size()) {
            const double lift = prim::baseSize() / 10;  // (a new point: pulled along the normal by a tenth)
            while (myPulls.size() < points.size()) myPulls.push_back({lift, 0, 0, 0});
            myPulls.resize(points.size());
        }
        // The table, rebuilt only when its rows change.
        if (myPullTable) {
            QString key = names.join('|');
            for (const Pull& q : myPulls) key += QString("|%1/%2/%3/%4").arg(q.normal).arg(q.dx).arg(q.dy).arg(q.dz);
            if (key != myPullTableKey) {
                myPullTableKey = key;
                QSignalBlocker block(myPullTable);
                myPullTable->setRowCount(int(myPulls.size()));
                for (int r = 0; r < int(myPulls.size()); ++r) {
                    auto* name = new QTableWidgetItem(r < names.size() ? names[r] : QString("Point %1").arg(r + 1));
                    name->setFlags(Qt::ItemIsEnabled);
                    myPullTable->setItem(r, 0, name);
                    const Pull& q = myPulls[size_t(r)];
                    const double values[] = {q.normal, q.dx, q.dy, q.dz};
                    for (int c = 0; c < 4; ++c) myPullTable->setItem(r, c + 1, new QTableWidgetItem(NumberEdit::format(values[c])));
                }
            }
        }
        if (face.IsNull()) {
            need = "Click the face to deform.";
            break;
        }
        if (points.empty()) {
            need = "Click the points to pull (on the face; G: made on the fly).";
            break;
        }
        std::vector<std::pair<gp_Pnt, gp_Vec>> pulls;
        for (size_t i = 0; i < points.size(); ++i) {
            const gp_Pnt at = BRep_Tool::Pnt(TopoDS::Vertex(points[i]));
            const Pull& q = myPulls[i];
            pulls.push_back({at, build::faceNormalAt(face, at) * q.normal + gp_Vec(q.dx, q.dy, q.dz)});
        }
        double radius = p->number("radius");
        if (radius > 0 && p->option("radiusRelative")) {  // of the face's size (its box's diagonal)
            Bnd_Box box;
            BRepBndLib::Add(face, box);
            radius *= box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
        }
        shape = build::deformFace(face, pulls, p->option("keepBorder"), int(std::lround(p->number("detail"))), radius, &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpBlend(OpCompute& oc) {  // Blend
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Blend";
        for (const char* f : {"edge1", "face1", "edge2", "face2"})
            if (p->shape(f).IsNull() && need.isEmpty()) need = QString("Click %1.").arg(QString(f).replace("1", " 1").replace("2", " 2"));
        if (!need.isEmpty()) break;
        const bool g2 = p->choice("continuity") == 0;
        extra << (g2 ? "(G2)" : "(G1)");
        shape = build::blend(p->shape("edge1"), p->shape("face1"), p->shape("edge2"), p->shape("face2"), g2,
                             p->number("tension1"), p->number("tension2"), &error);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpRuled(OpCompute& oc) {  // Ruled
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] const int tab = oc.tab;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        kind = PrimKind::Face;
        baseName = "Ruled";
        const auto edges = p->shapes("edges");
        if (edges.empty()) {
            need = "Click the edges (lying on a face).";
            break;
        }
        if (p->shape("face").IsNull()) {
            need = "Click the face they lie on.";
            break;
        }
        const double angle = tab == 0 ? 90 : tab == 1 ? 0 : p->number("angle");
        shape = build::ruledSurface(edges, p->shape("face"), angle, p->number("length"), p->option("flip"),
                                    p->option("bothSides"), &error);
        if (!shape.IsNull()) {
            shape = build::simplest(shape);
            kind = kindFor(shape);
        }
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpOffset(OpCompute& oc) {  // Offset
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Offset";
        if (p->shapes("shapes").empty()) {
            need = "Click faces or shells.";
            break;
        }
        const int tab = oc.tab;
        if (tab == 2 && p->shape("other").IsNull()) {
            need = "Click the other surface.";
            break;
        }
        shape = oc.eachSource([&](const TopoDS_Shape& src) {
            if (tab == 1)
                return surf::variableOffset(src, p->choice("along") == 1, p->number("startDistance"), p->number("endDistance"), &error);
            if (tab == 2) return surf::midSurface(src, p->shape("other"), &error);
            return build::offset(src, p->number("distance"), p->option("fill"), &error);
        });
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpSweep(OpCompute& oc) {  // Sweep, Helix
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = myOp == Op::Sweep ? "Sweep" : "Helix";
        const auto sources = p->shapes("shapes");
        if (sources.empty()) {
            need = "Click the profiles.";
            break;
        }
        gp_Ax1 axis(gp::Origin(), gp::DZ());
        auto compound = [](const std::vector<TopoDS_Shape>& shapes) {
            TopoDS_Compound all;
            BRep_Builder builder;
            builder.MakeCompound(all);
            for (const TopoDS_Shape& s : shapes) builder.Add(all, s);
            return shapes.size() == 1 ? shapes.front() : TopoDS_Shape(all);
        };
        if (myOp == Op::Sweep) {  // one sweep through all the profiles
            if (p->shapes("path").empty()) {
                need = "Click the path.";
                break;
            }
            surf::SweepSpec spec;
            spec.profiles = sources;
            spec.path = compound(p->shapes("path"));
            if (!p->shapes("guide").empty()) spec.guide = compound(p->shapes("guide"));
            spec.touchGuide = p->option("touchGuide");
            spec.widthOnly = p->option("widthOnly");
            spec.keepOrientation = p->option("keepOrientation");
            spec.endScale = p->number("scale");
            spec.turnDeg = p->number("turn");
            spec.sections = int(std::lround(p->number("sections")));
            p->setOptionEnabled("touchGuide", !spec.guide.IsNull());
            p->setOptionEnabled("widthOnly", !spec.guide.IsNull() && spec.touchGuide);
            p->setOptionEnabled("keepOrientation", spec.guide.IsNull());
            if (spec.endScale == 0) {
                error = "A scale of 0 makes no shape.";
                break;
            }
            shape = surf::sweep(spec, &error);
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        // Helix: each profile screwed about the axis.
        gp_Pnt origin = p->shape("origin").IsNull() ? gp::Origin() : pointOf(p->shape("origin"));
        gp_Vec direction(0, 0, 1);
        if (!p->shape("axis").IsNull()) {
            gp_Pnt start;
            if (!edgeVector(p->shape("axis"), start, direction)) {
                error = "The axis must be a straight edge.";
                break;
            }
            if (p->shape("origin").IsNull()) origin = start;  // on the axis
        }
        axis = gp_Ax1(origin, gp_Dir(direction));
        std::vector<TopoDS_Shape> results;
        for (const TopoDS_Shape& src : sources) {
            const TopoDS_Shape r = build::helicalSweep(src, axis, p->number("pitch"), p->number("turns"),
                                                       p->option("leftHanded"), &error);
            if (r.IsNull()) break;
            results.push_back(r);
        }
        if (!error.isEmpty()) break;
        shape = oneOrCompound(results);
        kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpBoundary(OpCompute& oc) {  // Boundary
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Boundary";
        const auto sources = p->shapes("shapes");
        if (sources.empty()) {
            need = "Click the wires / shells / compsolids.";
            break;
        }
        std::vector<TopoDS_Shape> results;
        for (const TopoDS_Shape& s : sources) {
            const TopoDS_Shape b = build::boundary(s, &error);
            if (b.IsNull()) break;
            results.push_back(b);
        }
        if (!error.isEmpty()) break;
        shape = oneOrCompound(results);
        kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpLoftOutlines(OpCompute& oc) {  // LoftOutlines
    OpPanel* const p = oc.p;
    oc.baseName = "Loft";
    if (p->shapes("plan").empty()) oc.need = "Click its outline seen from above.";
    else if (p->shapes("upper").empty()) oc.need = "Click its top line seen from the side.";
    else if (p->shapes("lower").empty()) oc.need = "Click its bottom line seen from the side.";
    if (!oc.need.isEmpty()) return true;
    oc.shape = build::loftFromOutlines(p->shapes("plan"), p->shapes("upper"), p->shapes("lower"), int(p->number("sections")),
                                       p->number("roundTop"), p->number("roundBottom"), p->number("widest"), p->option("closed"),
                                       &oc.error);
    if (!oc.shape.IsNull()) oc.kind = kindFor(oc.shape);
    return true;
}

bool MainWindow::computeOpTrimSurfaces(OpCompute& oc) {  // TrimSurfaces
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Trimmed";
        if (p->shape("first").IsNull()) need = "Click the first surface.";
        else if (p->shape("second").IsNull()) need = "Click the second surface.";
        if (!need.isEmpty()) break;
        shape = surf::trim(p->shape("first"), p->shape("second"), p->option("flipFirst"), p->option("flipSecond"), &error);
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFaceFillet(OpCompute& oc) {  // FaceFillet
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Fillet";
        if (p->shape("first").IsNull()) need = "Click the first surface.";
        else if (p->shape("second").IsNull()) need = "Click the second surface.";
        if (!need.isEmpty()) break;
        surf::FaceFilletSpec spec;
        spec.radius = p->number("radius");
        spec.section = p->choice("section");
        spec.rho = p->number("rho");
        spec.tension = p->number("tension");
        spec.flipFirst = p->option("flipFirst");
        spec.flipSecond = p->option("flipSecond");
        spec.trimFaces = p->option("trimFaces");
        shape = surf::faceFillet(p->shape("first"), p->shape("second"), spec, &myOpWarning, &error);
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpWrap(OpCompute& oc) {  // Wrap
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Wrapped";
        if (p->shapes("shapes").empty()) need = "Click the flat shapes to wrap.";
        else if (p->shape("face").IsNull()) need = "Click the face to wrap onto.";
        if (!need.isEmpty()) break;
        auto point = [&](const char* name) -> std::optional<gp_Pnt> {
            const TopoDS_Shape v = p->shape(name);
            return v.IsNull() ? std::nullopt : std::optional<gp_Pnt>(pointOf(v));
        };
        shape = surf::wrap(p->shapes("shapes"), p->shape("face"), point("from"), point("to"), p->number("angle"), &error);
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFlatten(OpCompute& oc) {  // Flatten
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] QStringList& extra = oc.extra;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Flat";
        if (p->shape("face").IsNull()) {
            need = "Click the face to lay flat.";
            break;
        }
        double distortion = 0;
        shape = surf::flatten(p->shape("face"), &distortion, &error);
        if (shape.IsNull()) break;
        extra << QString("(stretched up to %1 %)").arg(distortion * 100, 0, 'g', 2);
        if (distortion > 0.02)
            myOpWarning = QString("The face is not developable: lengths are stretched up to %1 %.").arg(distortion * 100, 0, 'f', 1);
        kind = kindFor(shape);
        break;
    } while (false);
    return true;
}

bool MainWindow::computeOpFlow(OpCompute& oc) {  // Flow
    [[maybe_unused]] OpPanel* const p = oc.p;
    [[maybe_unused]] QString& need = oc.need;
    [[maybe_unused]] QString& error = oc.error;
    [[maybe_unused]] QString& baseName = oc.baseName;
    [[maybe_unused]] TopoDS_Shape& shape = oc.shape;
    [[maybe_unused]] PrimKind& kind = oc.kind;
    do {  // (break: computed)
        baseName = "Flowed";
        if (p->shapes("shapes").empty()) need = "Click the shapes to bend.";
        else if (p->shape("base").IsNull()) need = "Click the base (a straight edge along the shapes).";
        else if (p->shapes("curve").empty()) need = "Click the curve to follow.";
        if (!need.isEmpty()) break;
        TopoDS_Compound curve;
        BRep_Builder builder;
        builder.MakeCompound(curve);
        for (const TopoDS_Shape& e : p->shapes("curve")) builder.Add(curve, e);
        shape = oc.eachSource([&](const TopoDS_Shape& src) {
            return surf::flow(src, p->shape("base"), curve, p->option("stretch"), &error);
        });
        if (!shape.IsNull()) kind = kindFor(shape);
        break;
    } while (false);
    return true;
}
