// MainWindow: the panels of the modify operations (startOp: their tabs, fields, options).
#include "MainWindowIncludes.h"
#include "MainWindowSetup.h"

using namespace setup;

/// in place; a radius for all, or along each contour
void MainWindow::setupOpFillet(OpSetup& os) {  // Fillet
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // (points too: a planar face's corners, a planar wire's junctions, rounded in 2D)
        p->addField(-1, F{"shape", "Shape", "click the object", K::Single, {}, TopAbs_SHAPE, false, false, true});  // the object first
        {
            OpPanel::FieldSpec edges{"edges", "Edges", "click the edges (or points) to round", K::Set, {TopAbs_EDGE, TopAbs_VERTEX}, TopAbs_EDGE, true};
            edges.explodeInto = cornersOrEdges;  // (a flat object: its corners, 2D; otherwise its edges)
            p->addField(-1, edges);
        }
        const int uniform = p->addTab("Uniform radius");
        p->addNumber(uniform, "radius", "Radius", prim::baseSize() / 10, 1e-9, 1e9, 4, prim::baseSize() / 100);
        const int variable = p->addTab("Variable radius");
        p->addNumber(-1, "scale", "OCC factor", filletScale(), 1e-9, 1e9, 4, 10);
        myFilletTables = new QWidget;
        new QVBoxLayout(myFilletTables);
        myFilletTables->layout()->setContentsMargins(0, 0, 0, 0);
        p->addWidget(variable, myFilletTables);
        myFilletKeys.clear();
        myFilletRows.clear();
        myFilletEdited.clear();
        myContourRestore = QJsonArray();
        break;
    } while (false);
}

/// in place; a table per contour: one distance, two, or distance and angle
void MainWindow::setupOpChamfer(OpSetup& os) {  // Chamfer
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"shape", "Shape", "click the object", K::Single, {}, TopAbs_SHAPE, false, false, true});  // the object first
        {
            OpPanel::FieldSpec edges{"edges", "Edges", "click the edges (or points) to chamfer", K::Set, {TopAbs_EDGE, TopAbs_VERTEX}, TopAbs_EDGE, true};
            edges.explodeInto = cornersOrEdges;  // (a flat object: its corners, 2D; otherwise its edges)
            p->addField(-1, edges);
        }
        const int tabs[3] = {p->addTab("Symmetric"), p->addTab("Two distances"), p->addTab("Distance and angle")};
        for (int k = 0; k < 3; ++k) {
            myChamferSides[k] = new QWidget;
            new QVBoxLayout(myChamferSides[k]);
            myChamferSides[k]->layout()->setContentsMargins(0, 0, 0, 0);
            p->addWidget(tabs[k], myChamferSides[k]);
        }
        const QString d = NumberEdit::format(prim::baseSize() / 10), half = NumberEdit::format(prim::baseSize() / 20);
        myChamferLast = {d, d, half, d, "45", false};
        p->addNumber(-1, "scale", "OCC factor", filletScale(), 1e-9, 1e9, 4, 10);
        myFilletKeys.clear();
        myChamferValues.clear();
        myContourRestore = QJsonArray();
        break;
    } while (false);
}

/// in place: a flange bent along a straight edge of a plate
void MainWindow::setupOpFlange(OpSetup& os) {  // Flange
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("edge", "Edge", "click a straight edge of a plate's face", TopAbs_EDGE));
        p->addNumber(-1, "length", "Length", prim::baseSize() / 4, -1e12, 1e12, 6, prim::baseSize() / 20);
        p->addNumber(-1, "angle", "Angle (\u00b0)", 90, -1e12, 1e12, 6, 5);
        p->addNumber(-1, "radius", "Radius", prim::baseSize() / 50, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addOption(-1, "down", "Reverse");
        break;
    } while (false);
}

/// in place: holes drilled into a planar face (simple, counterbore, countersink)
void MainWindow::setupOpHole(OpSetup& os) {  // Hole
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click the planar face to drill", TopAbs_FACE));
        p->addField(-1, F{"points", "Points", "click the points (vertices) where the holes go", K::Set, {TopAbs_VERTEX}, TopAbs_VERTEX});
        const int simple = p->addTab("Simple");
        (void)simple;
        const int counterbore = p->addTab("Counterbore");
        p->addNumber(counterbore, "cbDiameter", "Head diameter", prim::baseSize() / 5, -1e12, 1e12, 6, prim::baseSize() / 50);
        p->addNumber(counterbore, "cbDepth", "Head depth", prim::baseSize() / 20, -1e12, 1e12, 6, prim::baseSize() / 100);
        const int countersink = p->addTab("Countersink");
        p->addNumber(countersink, "csDiameter", "Head diameter", prim::baseSize() / 5, -1e12, 1e12, 6, prim::baseSize() / 50);
        p->addNumber(countersink, "csAngle", "Angle (\u00b0)", 90, -1e12, 1e12, 6, 5);
        p->addNumber(-1, "diameter", "Diameter", prim::baseSize() / 10, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addNumber(-1, "depth", "Depth", 0, -1e12, 1e12, 6, prim::baseSize() / 20);
        break;
    } while (false);
}

/// in place: faces tapered about a neutral plane (a draft for molds)
void MainWindow::setupOpTaper(OpSetup& os) {  // Taper
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"shape", "Shape", "click the object", K::Single, {}, TopAbs_SHAPE, false, false, true});
        {
            F neutral = single("neutral", "Neutral plane", "click a planar face", TopAbs_FACE);
            neutral.primary = true;
            p->addField(-1, neutral);
        }
        p->addField(-1, F{"faces", "Faces", "click the faces to taper", K::Set, {TopAbs_FACE}, TopAbs_FACE, false, false, true});
        p->addField(-1, single("pull", "Pull direction", "Z", TopAbs_EDGE));
        p->addNumber(-1, "angle", "Angle (\u00b0)", 3, -1e12, 1e12, 6, 0.5);
        break;
    } while (false);
}

/// in place: a real thread cut into a shaft or a hole
void MainWindow::setupOpThread(OpSetup& os) {  // Thread
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click a cylindrical face (a shaft or a hole)", TopAbs_FACE));
        p->addNumber(-1, "pitch", "Pitch", prim::baseSize() / 20, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addNumber(-1, "depth", "Depth (0: ISO)", 0, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addNumber(-1, "angle", "Angle (\u00b0)", 60, -1e12, 1e12, 6, 5);
        p->addNumber(-1, "width", "Width", 0, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addNumber(-1, "length", "Length", 0, -1e12, 1e12, 6, prim::baseSize() / 10);
        p->addOption(-1, "leftHanded", "Left-handed");
        break;
    } while (false);
}

/// involute teeth on a pitch circle (Gear) or on a planar face (Rack)
void MainWindow::setupOpGear(OpSetup& os) {  // Gear
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        const int gearTab = p->addTab("Gear");
        p->addField(gearTab, F{"face", "Circle", "click a circle, a disk or a cylindrical face (its pitch circle)", K::Single,
                               {TopAbs_EDGE, TopAbs_FACE}, TopAbs_FACE});
        p->addInteger(gearTab, "teeth", "Teeth", 20);
        p->addNumber(gearTab, "helix", "Helix angle (\u00b0)", 0, -1e12, 1e12, 6, 5);
        p->addNumber(gearTab, "length", "Length", 0, -1e12, 1e12, 6, prim::baseSize() / 10);
        const int rackTab = p->addTab("Rack");
        p->addField(rackTab, single("rackFace", "Face", "click the planar face (its pitch line)", TopAbs_FACE));
        p->addField(rackTab, F{"along", "Direction", "optional: a straight edge along the teeth row", K::Single, {TopAbs_EDGE}, TopAbs_EDGE});
        p->addNumber(rackTab, "module", "Module", prim::baseSize() / 20, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addNumber(-1, "pressure", "Pressure angle (\u00b0)", 20, -1e12, 1e12, 6, 1);
        p->addNumber(-1, "addendum", "Addendum", 1, -1e12, 1e12, 6, 0.05);
        p->addNumber(-1, "dedendum", "Dedendum", 1.25, -1e12, 1e12, 6, 0.05);
        p->addNumber(-1, "shift", "Profile shift", 0, -1e12, 1e12, 6, 0.05);
        p->addNumber(-1, "backlash", "Backlash", 0, -1e12, 1e12, 6, prim::baseSize() / 1000);
        break;
    } while (false);
}

/// in place: a solid hollowed out, faces left open
void MainWindow::setupOpHollow(OpSetup& os) {  // Hollow
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("solid", "Solid", "click the solid", TopAbs_SOLID));
        p->addField(-1, F{"open", "Open faces", "optional: click the faces to leave open", K::Set, {TopAbs_FACE}, TopAbs_FACE});
        p->addNumber(-1, "thickness", "Thickness", prim::baseSize() / 20, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addOption(-1, "outward", "Outward");
        break;
    } while (false);
}

/// in place: the plate bent along a line lying on its face
void MainWindow::setupOpBend(OpSetup& os) {  // Bend
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("plate", "Plate", "click the plate", TopAbs_SOLID));
        p->addField(-1, single("line", "Line", "click a straight line on the plate's face (a sketch's...)", TopAbs_EDGE));
        p->addNumber(-1, "angle", "Angle (\u00b0)", 90, -1e12, 1e12, 6, 5);
        p->addNumber(-1, "radius", "Radius", prim::baseSize() / 50, -1e12, 1e12, 6, prim::baseSize() / 100);
        p->addNumber(-1, "k", "K-factor", 0.5, -1e12, 1e12, 6, 0.05);
        p->addOption(-1, "down", "Reverse");
        p->addOption(-1, "otherSide", "Other side");
        break;
    } while (false);
}

/// a new object: the plate laid flat
void MainWindow::setupOpUnfold(OpSetup& os) {  // Unfold
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("base", "Fixed face", "click the planar face that stays in place", TopAbs_FACE));
        p->addNumber(-1, "k", "K-factor", 0.5, -1e12, 1e12, 6, 0.05);
        break;
    } while (false);
}

/// copies of the parts moved away from the assembly's center (a folder of them)
void MainWindow::setupOpExplode(OpSetup& os) {  // Explode
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the parts (a folder: its parts)", K::Set, {}, userMode, true, false});
        p->addNumber(-1, "factor", "Spread", 2, -1e12, 1e12, 6, 0.25);
        p->addField(-1, single("along", "Along", "every direction", TopAbs_EDGE));
        break;
    } while (false);
}

/// each object: its faces on one surface made one (in place, or a copy)
void MainWindow::setupOpMergeFaces(OpSetup& os) {  // MergeFaces
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the objects", K::Set, {}, userMode, true});
        p->addOption(-1, "mergeEdges", "Merge edges too (those on one curve)", true);
        break;
    } while (false);
}

/// one object: sewn in place (or a copy); several: a new object, the inputs kept
void MainWindow::setupOpSew(OpSetup& os) {  // Sew
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the objects to sew", K::Set, {}, userMode, true});
        p->addNumber(-1, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
        p->addOption(-1, "nonManifold", "Non-manifold");
        p->addNote(-1, "report");
        break;
    } while (false);
}

/// whole objects, or some of their sub-shapes only
void MainWindow::setupOpSplit(OpSetup& os) {  // Split
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the objects (or sub-shapes) to split", K::Set, {},
                         userMode, true});
        p->addField(p->addTab("With tools"), {"tools", "Tools", "click the cutting shapes", K::Set, {}, userMode});
        p->addTab("Between their parts");  // each compound: its shapes cut one another
        break;
    } while (false);
}

/// edges in a chain (or a wire: its edges) made one edge (issue 204); faces on one surface
void MainWindow::setupOpMergeEdges(OpSetup& os) {  // MergeEdges
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        const int edgesTab = p->addTab("Edges");
        p->addField(edgesTab, {"edges", "Edges", "click the edges (or a wire)", K::Set, {TopAbs_EDGE}, TopAbs_EDGE});
        p->addOption(edgesTab, "copyEdges", "Make a copy", false);  // (edges of one object: merged in place)
        const int faces = p->addTab("Faces");
        p->addField(faces, {"faces", "Faces", "click the faces (or objects: all of theirs)", K::Set, {TopAbs_FACE}, TopAbs_FACE});
        p->addOption(faces, "mergeEdges", "Merge edges too (those on one curve)", true);
        p->addOption(faces, "copy", "Make a copy", false);
        break;
    } while (false);
}

/// edges, or whole objects / sub-shapes for all their edges
void MainWindow::setupOpReverseEdges(OpSetup& os) {  // ReverseEdges
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the edges / faces (or shapes: all of theirs)", K::Set, {},
                         userMode, true, false});
        break;
    } while (false);
}

/// each edge / face: its curve / surface between relative bounds
void MainWindow::setupOpRestore(OpSetup& os) {  // Restore
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the edges / faces", K::Set, {TopAbs_EDGE, TopAbs_FACE},
                         userMode, true});
        p->addNumber(-1, "uMin", "U min", 0, -1e6, 1e6, 4, 0.1);
        p->addNumber(-1, "uMax", "U max", 1, -1e6, 1e6, 4, 0.1);
        p->addNumber(-1, "vMin", "V min (faces)", 0, -1e6, 1e6, 4, 0.1);
        p->addNumber(-1, "vMax", "V max (faces)", 1, -1e6, 1e6, 4, 0.1);
        break;
    } while (false);
}

void MainWindow::setupOpRemoveSubShapes(OpSetup& os) {  // RemoveSubShapes, Detach
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        F removed{"subShapes", "Sub-shapes", "click the sub-shapes", K::Set,
                  {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_WIRE, TopAbs_FACE, TopAbs_SHELL, TopAbs_SOLID},
                  userMode};
        removed.explode = false;
        p->addField(-1, removed);
        break;
    } while (false);
}

void MainWindow::setupOpAddSubShapes(OpSetup& os) {  // AddSubShapes
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"object", "Object", "click the object to add to", K::Single, {},
                         TopAbs_SHAPE});  // any whole object
        F added{"added", "Add", "click the shapes to add", K::Set, {}, userMode};
        added.explode = false;
        p->addField(-1, added);
        p->addOption(-1, "removeOriginals",
                     "Remove the added shapes from where they were (a moved object is deleted)",
                     true);
        break;
    } while (false);
}

void MainWindow::setupOpFuse(OpSetup& os) {  // Fuse, Common
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click two shapes or more", K::Set, {}, userMode, true});
        break;
    } while (false);
}

void MainWindow::setupOpCut(OpSetup& os) {  // Cut
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the shapes to cut"));
        p->addField(-1, {"tools", "Tools", "click the shapes to remove", K::Set, {}, userMode});
        break;
    } while (false);
}

void MainWindow::setupOpScale(OpSetup& os) {  // Scale
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // Whole objects: scaled in place; sub-shapes: scaled copies (a new object).
        p->addField(-1, {"shapes", "Shapes", "click the shapes to scale", K::Set, {}, userMode, true});
        p->addField(-1, single("center", "Center", "geometric center", TopAbs_VERTEX));
        const int uniform = p->addTab("Factor");
        p->addNumber(uniform, "factor", "Factor", 1, -1e6, 1e6, 4, 0.1);
        const int xyz = p->addTab("X, Y, Z");
        p->addNumber(xyz, "fx", "Factor X", 1, -1e6, 1e6, 4, 0.1);
        p->addNumber(xyz, "fy", "Factor Y", 1, -1e6, 1e6, 4, 0.1);
        p->addNumber(xyz, "fz", "Factor Z", 1, -1e6, 1e6, 4, 0.1);
        const int along = p->addTab("Along an axis");
        p->addField(along, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
        p->addNumber(along, "axisFactor", "Factor", 1, -1e6, 1e6, 4, 0.1);
        break;
    } while (false);
}

void MainWindow::setupOpMirror(OpSetup& os) {  // Mirror
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // Whole objects: mirrored in place; sub-shapes: mirrored copies (a new object).
        p->addField(-1, {"shapes", "Shapes", "click the shapes to mirror", K::Set, {}, userMode, true});
        const int plane = p->addTab("Plane");
        p->addField(plane, single("plane", "Plane", "click a planar face", TopAbs_FACE));
        const int axis = p->addTab("Axis");
        p->addField(axis, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
        const int point = p->addTab("Point");
        p->addField(point, single("point", "Point", "click a point", TopAbs_VERTEX));
        break;
    } while (false);
}

void MainWindow::setupOpTranslation(OpSetup& os) {  // Translation
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the shapes to move"));
        vectorTabs(p);
        // Position (formerly Move to): the reference point (default: the geometric center) goes to
        // X, Y, Z (filled with the reference's position; a target point fills them).
        const double b = prim::baseSize();
        const int position = p->addTab("Position");
        p->addField(position, single("reference", "Reference", "geometric center", TopAbs_VERTEX));
        p->addField(position, single("target", "Target", "optional", TopAbs_VERTEX));
        p->addNumber(position, "x", "X", 0, -1e9, 1e9, 4, b / 10);
        p->addNumber(position, "y", "Y", 0, -1e9, 1e9, 4, b / 10);
        p->addNumber(position, "z", "Z", 0, -1e9, 1e9, 4, b / 10);
        myMoveToKey.clear();
        p->addOptionAndNumber(-1, "series", "Series", false, "count", "Nb.", 2, 1);  // (Nb.: shapes, the original's copy included)
        break;
    } while (false);
}

void MainWindow::setupOpMoveTo(OpSetup& os) {  // MoveTo
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        // The reference point (default: the geometric center) goes to X, Y, Z
        // (filled with the reference's position; a target point fills them).
        const double b = prim::baseSize();
        p->addField(-1, shapesField("click the shapes to move"));
        p->addField(-1, single("reference", "Reference", "geometric center", TopAbs_VERTEX));
        p->addField(-1, single("target", "Target", "optional", TopAbs_VERTEX));
        p->addNumber(-1, "x", "X", 0, -1e9, 1e9, 4, b / 10);
        p->addNumber(-1, "y", "Y", 0, -1e9, 1e9, 4, b / 10);
        p->addNumber(-1, "z", "Z", 0, -1e9, 1e9, 4, b / 10);
        myMoveToKey.clear();
        break;
    } while (false);
}

void MainWindow::setupOpRotation(OpSetup& os) {  // Rotation
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the shapes to rotate"));
        const int axis = p->addTab("Axis");
        p->addField(axis, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
        p->addNumber(axis, "axisAngle", "Angle (°)", 0, -360, 360, 3, 1);
        const int typed = p->addTab("Point + direction");
        // Empty: the shapes' center (like the mouse mode).
        p->addField(typed, single("point", "Point", "geometric center", TopAbs_VERTEX));
        p->addNumber(typed, "dirX", "DX", 0, -1e6, 1e6, 3, 1);
        p->addNumber(typed, "dirY", "DY", 0, -1e6, 1e6, 3, 1);
        p->addNumber(typed, "dirZ", "DZ", 1, -1e6, 1e6, 3, 1);
        p->addNumber(typed, "dirAngle", "Angle (°)", 0, -360, 360, 3, 1);
        p->addOptionAndNumber(-1, "series", "Series", false, "count", "Nb.", 2, 1);  // (Nb.: shapes, the original's copy included)
        break;
    } while (false);
}

void MainWindow::setupOpDuplicate(OpSetup& os) {  // Duplicate
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, shapesField("click the shapes to duplicate"));
        break;
    } while (false);
}

/// faces / free edges fitted again: degree, poles, smoothing
void MainWindow::setupOpRebuild(OpSetup& os) {  // Rebuild
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"shapes", "Shapes", "click faces, edges or objects", K::Set, {}, userMode, true, false});
        p->addInteger(-1, "degree", "Degree", 3);
        p->addInteger(-1, "poles", "Poles (each way)", 8);
        p->addNumber(-1, "smoothing", "Smoothing (0..1)", 0, 0, 1, 4, 0.05);
        break;
    } while (false);
}

/// a face's side moved onto a target edge, joined G0 / G1 / G2 to its face
void MainWindow::setupOpMatch(OpSetup& os) {  // Match
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click the face to change", TopAbs_FACE));
        p->addField(-1, single("edge", "Side", "click the side to move (its edge)", TopAbs_EDGE));
        p->addField(-1, single("target", "Target", "click the target edge", TopAbs_EDGE));
        {
            F targetFace = single("targetFace", "Target face", "its face", TopAbs_FACE);
            targetFace.secondary = true;
            p->addField(-1, targetFace);
        }
        p->addChoice(-1, "continuity", "Continuity", {"G2", "G1", "G0"});
        p->addNumber(-1, "reach", "Reach (0..1)", 0.5, 0, 1, 4, 0.05);
        break;
    } while (false);
}

/// faces removed, their holes filled again (G1 / G2 with the faces around)
void MainWindow::setupOpPatch(OpSetup& os) {  // Patch
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, F{"faces", "Faces", "click the faces to replace (one object)", K::Set, {TopAbs_FACE}, TopAbs_FACE, true});
        p->addChoice(-1, "continuity", "With the faces", {"G1", "G2", "G0"});
        p->addInteger(-1, "detail", "Detail (1..5)", 3);
        break;
    } while (false);
}
