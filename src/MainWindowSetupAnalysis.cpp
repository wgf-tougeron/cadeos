// MainWindow: the panels of the analysis operations (startOp: their tabs, fields, options).
#include "MainWindowIncludes.h"
#include "MainWindowSetup.h"

using namespace setup;

/// an analysis, drawn while the panel is open: combs, normals, a color map
void MainWindow::setupOpCurvature(OpSetup& os) {  // Curvature
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the edges / faces (or objects)", K::Set, {}, userMode, true, false});
        const int combs = p->addTab("Combs");
        p->addInteger(combs, "teeth", "Nb. teeth", 40);
        p->addNumber(combs, "combScale", "Size", 1, 0, 1e9, 3, 0.1);
        p->addInteger(combs, "isoU", "Nb. U", 0);  // faces: combs on that many isolines too
        p->addInteger(combs, "isoV", "Nb. V", 0);
        const int normals = p->addTab("Normals");
        p->addInteger(normals, "normalCount", "Per face", 8);
        p->addNumber(normals, "normalLength", "Size", 0.05, 0, 1e9, 3, 0.01);
        const int colors = p->addTab("Color map");
        p->addChoice(colors, "measure", "Curvature", {"Mean", "Gaussian", "Largest", "Smallest radius"});
        p->addChoice(colors, "colormap", "Colors", {"Cool to warm", "Rainbow", "Viridis"});
        break;
    } while (false);
}

/// the faces colored by their draft angle for a pull direction (molds)
void MainWindow::setupOpDraft(OpSetup& os) {  // Draft
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the faces (or objects)", K::Set, {}, userMode, true, false});
        F direction = single("direction", "Pull direction", "optional: an edge (default: the values)", TopAbs_EDGE);
        direction.secondary = true;
        p->addField(-1, direction);
        p->addNumber(-1, "dirX", "DX", 0, -1e12, 1e12, 6, 1);
        p->addNumber(-1, "dirY", "DY", 0, -1e12, 1e12, 6, 1);
        p->addNumber(-1, "dirZ", "DZ", 1, -1e12, 1e12, 6, 1);
        p->addNumber(-1, "minDraft", "Draft at least (\u00b0)", 1, 0, 90, 3, 0.5);
        break;
    } while (false);
}

/// mass, center of mass, principal moments of inertia (the axes drawn while open)
void MainWindow::setupOpMassProps(OpSetup& os) {  // MassProps
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the objects (together: one body)", K::Set, {}, userMode, true, false});
        p->addNumber(-1, "density", "Density", 1, -1e12, 1e12, 6, 0.1);
        break;
    } while (false);
}

/// the parts that overlap, two by two: their common volumes, drawn while open
void MainWindow::setupOpInterference(OpSetup& os) {  // Interference
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the parts (a folder: its parts)", K::Set, {}, userMode, true, false});
        break;
    } while (false);
}

/// across the edges shared by two faces: G0, G1, G2 measured, drawn while open
void MainWindow::setupOpContinuity(OpSetup& os) {  // Continuity
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the objects (all their shared edges) or edges", K::Set, {}, userMode, true, false});
        p->addInteger(-1, "samples", "Samples per edge", 20);
        p->addNumber(-1, "gapTolerance", "G0: gap at most", prim::baseSize() * 1e-5, 0, 1e9, 8, prim::baseSize() * 1e-5);
        p->addNumber(-1, "angleTolerance", "G1: angle at most (\u00b0)", 0.5, 0, 180, 3, 0.1);
        p->addNumber(-1, "curvatureTolerance", "G2: curvature jump at most (%)", 10, 0, 1e9, 2, 1);
        p->addChoice(-1, "measure", "Colors by", {"Angle", "Curvature jump", "Gap"});
        p->addChoice(-1, "colormap", "Colors", {"Cool to warm", "Rainbow", "Viridis"});
        break;
    } while (false);
}

/// (issue 205) a unit vector along an edge: at a position along it, or at a point
void MainWindow::setupOpTangent(OpSetup& os) {  // Tangent
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("edge", "Edge", "click an edge", TopAbs_EDGE));
        const int along = p->addTab("At a position");
        p->addNumber(along, "position", "Position (0 start, 1 end)", 0.5, -1e9, 1e9, 4, 0.1);
        const int at = p->addTab("At a point");
        p->addField(at, single("point", "Point", "click a point", TopAbs_VERTEX));
        break;
    } while (false);
}

void MainWindow::setupOpNormal(OpSetup& os) {  // Normal
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("face", "Face", "click a face", TopAbs_FACE));
        p->addTab("At the center");
        const int at = p->addTab("At a point");
        p->addField(at, single("point", "Point", "click a point",
                               TopAbs_VERTEX));
        break;
    } while (false);
}

void MainWindow::setupOpMeasureDistance(OpSetup& os) {  // MeasureDistance
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("from", "From", "click a point", TopAbs_VERTEX));
        p->addField(-1, single("to", "To", "click a point", TopAbs_VERTEX));
        p->addChoice(-1, "what", "Measure", {"Distance", "DX", "DY", "DZ"});
        break;
    } while (false);
}

void MainWindow::setupOpMeasureAngle(OpSetup& os) {  // MeasureAngle
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("edge1", "Edge 1", "click a straight edge", TopAbs_EDGE));
        p->addField(-1, single("edge2", "Edge 2", "click another straight edge", TopAbs_EDGE));
        break;
    } while (false);
}

void MainWindow::setupOpMeasureRadius(OpSetup& os) {  // MeasureRadius
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, single("arc", "Arc", "click an arc or a circle", TopAbs_EDGE));
        break;
    } while (false);
}

void MainWindow::setupOpClosestPoints(OpSetup& os) {  // ClosestPoints
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shape1", "Shape 1", "click a shape", K::Single, {}, userMode});
        p->addField(-1, {"shape2", "Shape 2", "click another shape", K::Single, {}, userMode});
        break;
    } while (false);
}

/// points (vertices, a point cloud, an imported mesh) colored by their distance to surfaces
void MainWindow::setupOpDeviation(OpSetup& os) {  // Deviation
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        p->addField(-1, {"shapes", "Shapes", "click the surfaces (faces or objects)", K::Set, {}, userMode, true, false});
        F reference{"reference", "Points", "click the points, a point cloud or an imported mesh", K::Set, {}, userMode, false, false};
        reference.secondary = true;
        p->addField(-1, reference);
        p->addNumber(-1, "tolerance", "Tolerance", 0, 0, 1e12, 6, prim::baseSize() / 1000);
        p->addChoice(-1, "colormap", "Colors", {"Cool to warm", "Rainbow", "Viridis"});
        break;
    } while (false);
}
