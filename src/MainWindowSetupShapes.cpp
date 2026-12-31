// MainWindow: the panels of the shapes operations (startOp: their tabs, fields, options).
#include "MainWindowIncludes.h"
#include "MainWindowSetup.h"

using namespace setup;

void MainWindow::setupOpFace(OpSetup& os) {  // Face
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(p->addTab("Edges"), edgesList);
        // Tangent: a closed contour of edges (any number), each edge tangent to the face picked for it in the
        // table (none by default; the hidden "supports" field holds the choices: journal, Update, agents).
        const int tangent = p->addTab("Tangent");
        p->addField(tangent, {"contour", "Edges", "click the edges (a closed contour)", K::List, {TopAbs_EDGE}, TopAbs_EDGE});
        OpPanel::FieldSpec supports{"supports", "Tangent to", "optional", K::Set, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE};
        supports.secondary = true;
        supports.hidden = true;
        p->addField(tangent, supports);
        OpPanel::FieldSpec tangentPick{"tangentPick", "Tangent to", "", K::Single, {TopAbs_FACE, TopAbs_EDGE}, TopAbs_FACE};
        tangentPick.secondary = true;
        tangentPick.hidden = true;  // (a row's pick: the next face or edge clicked)
        p->addField(tangent, tangentPick);
        // Per contour edge, "support index:strength" (-1: none): the table's rows (journal, Update, agents).
        p->addText(tangent, "tangentRows", "Rows", "");
        p->hideValue("tangentRows");
        p->addField(p->addTab("Points"), pointsList);
        p->setTabCarry({"edges", "contour"});  // (Edges <-> Tangent: the same edges kept)
        myTangentChoices.clear();
        myTangentRowsWritten.clear();
        myTangentSupportsWritten.clear();
        myTangentRowKeys.clear();
        myTangentGlow.Nullify();
        myTangentPickRow = -1;
        myTangentPickError.clear();
        myTangentTable = new QTableWidget(0, 3);
        myTangentTable->setObjectName("tangentTo");
        myTangentTable->setHorizontalHeaderLabels({"Edge", "Tangent to", "Strength"});
        myTangentTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        myTangentTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        myTangentTable->setSelectionMode(QAbstractItemView::NoSelection);
        myTangentTable->verticalHeader()->hide();
        myTangentTable->setMinimumHeight(myTangentTable->verticalHeader()->defaultSectionSize() * 5);
        p->addRow(tangent, QString(), myTangentTable);
        // On a face (issue 119): its surface, bounded by new contours (edges / wires; not exactly on it: projected).
        const int onFace = p->addTab("On a face");
        p->addField(onFace, single("surfaceFace", "Face", "click the face (its surface)", TopAbs_FACE));
        p->addField(onFace, {"boundary", "Contour", "click edges or wires (closed; several: holes)", K::List,
                             {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE});
        // Continuity: a closed contour filled, joined G0 / G1 / G2 to the faces its edges lie on, through
        // inner curves and points.
        const int join = p->addTab("Continuity");
        p->addField(join, {"joinEdges", "Edges", "click the edges (a closed contour)", K::List, {TopAbs_EDGE}, TopAbs_EDGE});
        p->addChoice(join, "joinContinuity", "With the faces", {"G1", "G2", "G0"});
        {
            F through{"through", "Through", "optional: curves and points inside", K::Set, {TopAbs_EDGE, TopAbs_VERTEX},
                      TopAbs_EDGE};
            through.secondary = true;
            p->addField(join, through);
        }
        p->addInteger(join, "joinDetail", "Detail (1..5)", 3);
        break;
    } while (false);
}

void MainWindow::setupOpShell(OpSetup& os) {  // Shell, Solid
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        p->addField(-1, {"faces", "Faces", "click faces", K::List, {TopAbs_FACE, TopAbs_SHELL},
                         TopAbs_FACE});
        if (op == Op::Shell) {
            p->addNumber(-1, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
            p->addNote(-1, "pieces");
        }
        break;
    } while (false);
}

void MainWindow::setupOpCompSolid(OpSetup& os) {  // CompSolid
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"solids", "Solids", "click solids", K::List, {TopAbs_SOLID, TopAbs_COMPSOLID},
                         TopAbs_SOLID});
        p->addNumber(-1, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
        p->addNote(-1, "pieces");
        break;
    } while (false);
}

void MainWindow::setupOpCompound(OpSetup& os) {  // Compound
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the shapes", K::List, {}, userMode, true});
        break;
    } while (false);
}

void MainWindow::setupOpBlock(OpSetup& os) {  // Block
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("bottom", "Bottom", "click a quadrangular face", TopAbs_FACE));
        p->addField(-1, single("top", "Top", "click the facing quadrangle", TopAbs_FACE));
        break;
    } while (false);
}

void MainWindow::setupOpFilling(OpSetup& os) {  // Filling
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // Only edges / wires themselves: a bigger shape (a solid, a shell...) never gives all its edges (issue 170).
        p->addField(p->addTab("Edges"), {"edges", "Profiles", "click edges (in order)", K::List,
                                         {TopAbs_EDGE}, TopAbs_EDGE, false, false});
        p->addField(p->addTab("Wires"), {"wires", "Profiles", "click wires (in order)", K::List,
                                         {TopAbs_WIRE}, TopAbs_SHAPE, false, false});
        p->addOption(-1, "broken",
                     "A surface between each pair of profiles (otherwise one surface "
                     "through all of them)");
        {  // Guides (a surface loft): curves the surface follows, from profile to profile
            F guides{"guides", "Guides", "optional: curves the surface follows", K::List, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE};
            guides.secondary = true;
            p->addField(-1, guides);
        }
        for (F f : {single("startTangent", "Tangent at start", "optional: a face along the first profile", TopAbs_FACE),
                    single("endTangent", "Tangent at end", "optional: a face along the last profile", TopAbs_FACE)}) {
            f.secondary = true;
            p->addField(-1, f);
        }
        break;
    } while (false);
}

void MainWindow::setupOpRevolution(OpSetup& os) {  // Revolution
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the shapes to revolve"));
        {  // the same two tabs as the rotation (wheel: 1°, Ctrl: 10°)
            const int axis = p->addTab("Axis");
            p->addField(axis, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
            p->addNumber(axis, "axisAngle", "Angle (°)", 0, -360, 360, 3, 1);
            const int typed = p->addTab("Point + direction");
            p->addField(typed, single("point", "Point", "click a point", TopAbs_VERTEX));
            p->addNumber(typed, "dirX", "DX", 0, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirY", "DY", 0, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirZ", "DZ", 1, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirAngle", "Angle (°)", 0, -360, 360, 3, 1);
        }
        p->addOption(-1, "bothSides", "Both sides");
        // Pitch: the distance along the axis per turn (0: a plain revolution); the angle gives the
        // turns (720: two), its sign the hand (the former Helical extrusion).
        p->addNumber(-1, "pitch", "Pitch (per turn)", 0, -1e9, 1e9, 4, prim::baseSize() / 20);
        // Like the extrusion: the section scaled to this factor at the end, and turning about its own
        // center by this angle in all (both linear along the revolution).
        p->addNumber(-1, "scale", "Scale", 1, -1e6, 1e6, 4, 0.05);
        p->addNumber(-1, "turn", "Turning (°)", 0, -1e9, 1e9, 3, 5);
        break;
    } while (false);
}

void MainWindow::setupOpExtrusion(OpSetup& os) {  // Extrusion
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the shapes to extrude"));
        p->addOption(-1, "bothSides", "Both sides");
        // The section scaled along the way: the factor reached at the end of the extrusion
        // (1: straight, below 1: narrowing, above 1: widening), linear in between.
        p->addNumber(-1, "scale", "Scale", 1, -1e6, 1e6, 4, 0.05);
        // Turning about the extrusion axis by this angle in all: by default the end section turned and
        // joined to the start by straight lines (issue 145); "Continuous" = at a constant rate (720: two turns).
        p->addNumberAndOption(-1, "turn", "Turning (°)", 0, 5, "continuousTurn", "Continuous");
        vectorTabs(p);
        {  // each face along its own normal (no vector to pick)
            const int normal = p->addTab("Normal");
            p->addNumber(normal, "normalDistance", "Distance", 0, -1e6, 1e6, 3, 1);
        }
        {  // along a path of edges (the former Sweep); the section turns with it unless kept
            const int path = p->addTab("Along path");
            p->addField(path, {"path", "Path", "click the path (edges, in order)", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                               TopAbs_EDGE});
            p->addOption(path, "keepOrientation", "Keep orientation");
            {  // a guide (optional): the section follows it, and touches it all along (scaled) if asked
                F guide{"guide", "Guide", "optional: a curve the section follows", K::Single, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE};
                guide.secondary = true;
                p->addField(path, guide);
            }
            p->addOption(path, "scaleToGuide", "The section touches the guide (scaled)");
        }
        break;
    } while (false);
}

/// a face extended beyond one of its sides, tangent or with its curvature
void MainWindow::setupOpExtend(OpSetup& os) {  // Extend
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click the face to extend", TopAbs_FACE));
        p->addField(-1, single("edge", "Side", "click the edge of the side to extend", TopAbs_EDGE));
        p->addNumber(-1, "length", "Length", prim::baseSize() / 4, 0, 1e12, 6, prim::baseSize() / 20);
        p->addChoice(-1, "continuity", "Continuity", {"The same surface", "Curvature (G2)", "Tangent (G1)"});
        {  // up to a surface: extended far, cut back on it
            F until{"until", "Up to", "optional: a surface to reach", K::Single, {TopAbs_FACE, TopAbs_SHELL}, TopAbs_FACE};
            until.secondary = true;
            p->addField(-1, until);
        }
        break;
    } while (false);
}

/// a surface fitted to points: vertices, point clouds, imported meshes
void MainWindow::setupOpFitSurface(OpSetup& os) {  // FitSurface
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"points", "Points", "click the points, point clouds or imported meshes", K::Set, {}, userMode, true, false});
        p->addInteger(-1, "grid", "Grid", 10);  // (20 diverged on the user's points)
        p->addNumber(-1, "tolerance", "Tolerance", prim::baseSize() * 1e-3, 0, 1e9, 6, prim::baseSize() * 1e-3);
        break;
    } while (false);
}

/// a face pulled at points (its control points moved as little as they can)
void MainWindow::setupOpDeform(OpSetup& os) {  // Deform
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click the face to deform", TopAbs_FACE));
        p->addField(-1, {"points", "Pulled points", "click points on the face", K::List, {TopAbs_VERTEX}, TopAbs_VERTEX});
        p->addOption(-1, "keepBorder", "Keep its border", true);
        p->addInteger(-1, "detail", "Detail", 4);
        p->addNumberAndOption(-1, "radius", "Radius", 0, 0.05, "radiusRelative", "Relative", true);
        myPulls.clear();
        myPullTableKey.clear();
        myPullTable = new QTableWidget(0, 5);
        myPullTable->setObjectName("pulls");
        myPullTable->setHorizontalHeaderLabels({"Point", "Along normal", "DX", "DY", "DZ"});
        myPullTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        myPullTable->verticalHeader()->hide();
        myPullTable->setMinimumHeight(myPullTable->verticalHeader()->defaultSectionSize() * 5);
        connect(myPullTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
            if (!item || item->column() < 1 || item->row() >= int(myPulls.size())) return;
            double v = 0;
            if (!NumberEdit::evaluate(item->text(), v)) return;
            Pull& pull = myPulls[size_t(item->row())];
            (item->column() == 1 ? pull.normal : item->column() == 2 ? pull.dx : item->column() == 3 ? pull.dy : pull.dz) = v;
            QTimer::singleShot(0, this, [this] {
                if (myOp == Op::Deform && myOpPanel) updateOp();
            });
        });
        p->addRow(-1, QString(), myPullTable, "pullTable");
        break;
    } while (false);
}

/// between an edge on a face and an edge on another: tangent (G1) or curvature-continuous (G2)
void MainWindow::setupOpBlend(OpSetup& os) {  // Blend
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("edge1", "Edge 1", "click an edge on the first face", TopAbs_EDGE));
        p->addField(-1, single("face1", "Face 1", "click the first face", TopAbs_FACE));
        p->addField(-1, single("edge2", "Edge 2", "click an edge on the second face", TopAbs_EDGE));
        p->addField(-1, single("face2", "Face 2", "click the second face", TopAbs_FACE));
        p->addChoice(-1, "continuity", "Continuity", {"Curvature (G2)", "Tangent (G1)"});
        p->addNumber(-1, "tension1", "Tension 1", 1, 0, 1e6, 3, 0.1);
        p->addNumber(-1, "tension2", "Tension 2", 1, 0, 1e6, 3, 0.1);
        break;
    } while (false);
}

/// a band along edges on a face: normal, tangent or at an angle to it
void MainWindow::setupOpRuled(OpSetup& os) {  // Ruled
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"edges", "Edges", "click the edges (on the face)", K::Set, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE});
        p->addField(-1, single("face", "Face", "click the face they lie on", TopAbs_FACE));
        p->addTab("Normal");
        p->addTab("Tangent");
        const int angled = p->addTab("Angle");
        p->addNumber(angled, "angle", "Angle from the face (\u00b0)", 45, -180, 180, 3, 5);
        p->addNumber(-1, "length", "Length", prim::baseSize() / 4, -1e12, 1e12, 6, prim::baseSize() / 20);
        p->addOption(-1, "flip", "The other side");
        p->addOption(-1, "bothSides", "Both sides");
        break;
    } while (false);
}

/// each shape: its boundary (free ends, boundary wires, boundary shells)
void MainWindow::setupOpBoundary(OpSetup& os) {  // Boundary
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the wires / shells / compsolids", K::Set, {}, userMode, true, false});
        break;
    } while (false);
}

void MainWindow::setupOpProjection(OpSetup& os) {  // Projection
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the vertices / edges to project", K::Set,
                         {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_WIRE}, userMode, true});
        const int onFace = p->addTab("On a face");
        p->addField(onFace, single("face", "Face", "click the face", TopAbs_FACE));
        const int onEdge = p->addTab("On an edge");
        p->addField(onEdge, single("edge", "Edge", "click the edge (vertices only)", TopAbs_EDGE));
        break;
    } while (false);
}

void MainWindow::setupOpOffset(OpSetup& os) {  // Offset
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // Faces or shells (bigger shapes: their faces); later edges / wires too. Fill: the solid
        // between the shape and its offset (later: the face or shell between edges / wires).
        F shapes{"shapes", "Shapes", "click faces or shells", K::Set, {TopAbs_FACE, TopAbs_SHELL}, userMode, true};
        p->addField(-1, shapes);
        const int constant = p->addTab("Constant");
        p->addNumber(constant, "distance", "Distance", prim::baseSize() / 10, -1e9, 1e9, 4, prim::baseSize() / 20);
        p->addOption(constant, "fill", "Fill");
        // Variable: from a distance to another along the faces' U or V (a tapering skin).
        const int variable = p->addTab("Variable");
        p->addChoice(variable, "along", "Along", {"U", "V"});
        p->addNumber(variable, "startDistance", "Start distance", prim::baseSize() / 10, -1e9, 1e9, 4, prim::baseSize() / 20);
        p->addNumber(variable, "endDistance", "End distance", prim::baseSize() / 20, -1e9, 1e9, 4, prim::baseSize() / 20);
        // Middle: half way to another surface.
        const int middle = p->addTab("Middle");
        p->addField(middle, F{"other", "Other surface", "click the other face or shell", K::Single, {TopAbs_FACE, TopAbs_SHELL}, TopAbs_FACE});
        break;
    } while (false);
}

void MainWindow::setupOpSweep(OpSetup& os) {  // Sweep
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // Profiles (alike: blended from one to the next, each at its place along the path), a path, an
        // optional guide the sections face (touching it: a second rail); scale and turning along the way.
        p->addField(-1, shapesField("click the profiles (edges, wires or faces)"));
        p->addField(-1, {"path", "Path", "click the path (edges, in order)", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                         TopAbs_EDGE});
        {
            F guide{"guide", "Guide", "optional: a curve the sections face", K::List, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE};
            guide.secondary = true;
            p->addField(-1, guide);
        }
        p->addOption(-1, "touchGuide", "Touch the guide (second rail)");
        p->addOption(-1, "widthOnly", "Scaled towards it only");
        p->addOption(-1, "keepOrientation", "Keep orientation");
        p->addNumber(-1, "scale", "Scale", 1, -1e6, 1e6, 4, 0.05);
        p->addNumber(-1, "turn", "Turning (°)", 0, -1e9, 1e9, 3, 5);
        p->addInteger(-1, "sections", "Sections", 40);
        break;
    } while (false);
}

void MainWindow::setupOpHelix(OpSetup& os) {  // Helix
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the profiles"));
        p->addField(-1, single("origin", "Origin", "origin", TopAbs_VERTEX));
        p->addField(-1, single("axis", "Axis", "Z", TopAbs_EDGE));
        p->addNumber(-1, "pitch", "Pitch (per turn)", prim::baseSize() / 5, -1e9, 1e9, 4, prim::baseSize() / 20);
        p->addNumber(-1, "turns", "Turns", 3, 0, 1e6, 3, 1);
        p->addOption(-1, "leftHanded", "Left-handed");
        break;
    } while (false);
}

/// A body (a fuselage...) from its outlines drawn on the views: from above, its half-width; from the side, its top and
/// its bottom.
void MainWindow::setupOpLoftOutlines(OpSetup& os) {
    OpPanel* const p = os.p;
    p->addField(-1, {"plan", "Seen from above", "click its outline from above (one side or both)", K::Set, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE});
    p->addField(-1, {"upper", "Top", "click its top line seen from the side", K::Set, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE});
    p->addField(-1, {"lower", "Bottom", "click its bottom line seen from the side", K::Set, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE});
    p->addInteger(-1, "sections", "Sections", 24);
    p->addNumber(-1, "roundTop", "Upper half: 2 round, more square", 2.3, 0.5, 20, 2, 0.1);
    p->addNumber(-1, "roundBottom", "Lower half: 2 round, more square", 3, 0.5, 20, 2, 0.1);
    p->addNumber(-1, "widest", "Widest at (from the bottom, 0 to 1)", 0.45, 0, 1, 2, 0.05);
    p->addOption(-1, "closed", "Closed (a solid)", true);
}

/// two surfaces cut by each other, a side of each kept
void MainWindow::setupOpTrimSurfaces(OpSetup& os) {  // TrimSurfaces
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"first", "First", "click a face or a surface object", K::Single, {TopAbs_FACE, TopAbs_SHELL}, TopAbs_FACE});
        p->addField(-1, F{"second", "Second", "click the other one", K::Single, {TopAbs_FACE, TopAbs_SHELL}, TopAbs_FACE});
        p->addOption(-1, "flipFirst", "The other side of the first");
        p->addOption(-1, "flipSecond", "The other side of the second");
        break;
    } while (false);
}

/// a ball rolling between two surfaces: its section circular, G2 or conic; the surfaces cut along it
void MainWindow::setupOpFaceFillet(OpSetup& os) {  // FaceFillet
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"first", "First", "click a face or a surface object", K::Single, {TopAbs_FACE, TopAbs_SHELL}, TopAbs_FACE});
        p->addField(-1, F{"second", "Second", "click the other one", K::Single, {TopAbs_FACE, TopAbs_SHELL}, TopAbs_FACE});
        p->addNumber(-1, "radius", "Radius", prim::baseSize() / 10, 0, 1e12, 6, prim::baseSize() / 50);
        p->addChoice(-1, "section", "Section", {"Circular", "Curvature (G2)", "Conic"});
        p->addNumber(-1, "rho", "Rho (conic)", 0.5, 0, 1, 4, 0.05);
        p->addNumber(-1, "tension", "Tension (G2)", 1, 0, 1e6, 4, 0.1);
        p->addOption(-1, "flipFirst", "The other side of the first");
        p->addOption(-1, "flipSecond", "The other side of the second");
        p->addOption(-1, "trimFaces", "Cut the surfaces along it (one shell)", true);
        break;
    } while (false);
}

/// flat shapes wrapped onto a face (lengths kept along its directions)
void MainWindow::setupOpWrap(OpSetup& os) {  // Wrap
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"shapes", "Shapes", "click the flat shapes (edges, wires, faces)", K::Set, {}, userMode, true, false});
        p->addField(-1, single("face", "Onto", "click the face to wrap onto", TopAbs_FACE));
        p->addField(-1, single("from", "From", "optional: their point to place (their middle)", TopAbs_VERTEX));
        p->addField(-1, single("to", "To", "optional: where on the face (its middle)", TopAbs_VERTEX));
        p->addNumber(-1, "angle", "Angle (\u00b0)", 0, -1e9, 1e9, 3, 5);
        break;
    } while (false);
}

/// a face laid flat (unrolled, lengths kept)
void MainWindow::setupOpFlatten(OpSetup& os) {  // Flatten
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click the face to lay flat", TopAbs_FACE));
        break;
    } while (false);
}

/// shapes bent along a curve (from a straight base)
void MainWindow::setupOpFlow(OpSetup& os) {  // Flow
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the shapes to bend"));
        p->addField(-1, single("base", "Base", "click a straight edge (the shapes' axis)", TopAbs_EDGE));
        p->addField(-1, F{"curve", "Curve", "click the curve to follow (edges, in order)", K::List, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE});
        p->addOption(-1, "stretch", "Stretched to the curve's length", true);
        break;
    } while (false);
}
