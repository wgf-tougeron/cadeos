// What the operations' panels are built with (startOp, MainWindowSetup*.cpp): common fields and tabs.
#pragma once

#include "OpPanel.h"
#include "OperationPanel.h"

#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

#include <vector>

namespace setup {
using F = OpPanel::FieldSpec;
using K = OpPanel::FieldKind;
constexpr TopAbs_ShapeEnum userMode = OperationPanel::kUserSelectionMode;

/// Whole parts, one or more (a joint's, a belt's, Fix's): never their sub-shapes.
inline F partsField(const QString& name, const QString& label) {
    F f{name, label, "click the parts", K::Set, {}, TopAbs_SHAPE};
    f.explode = false;
    return f;
}

/// The shapes an operation processes (common to its tabs, kept by Ctrl+Z).
inline F shapesField(const QString& placeholder) { return F{"shapes", "Shapes", placeholder, K::Set, {}, userMode, true}; }

inline F single(const QString& name, const QString& label, const QString& placeholder, TopAbs_ShapeEnum type) {
    return F{name, label, placeholder, K::Single, {type}, type};
}

inline const F pointsList{"points", "Points", "click points (in order)", K::List, {TopAbs_VERTEX}, TopAbs_VERTEX};
inline const F edgesList{"edges", "Edges", "click edges", K::List, {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE};

/// Fillet / chamfer given a whole object, a face or a wire: "2D" (no face, or one) = its corners (the vertices where
/// two edges meet), otherwise its edges (3D).
inline std::vector<TopoDS_Shape> cornersOrEdges(const TopoDS_Shape& shape) {
    std::vector<TopoDS_Shape> result;
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    if (faces.Extent() <= 1) {
        TopTools_IndexedDataMapOfShapeListOfShape edgesOf;
        TopExp::MapShapesAndUniqueAncestors(shape, TopAbs_VERTEX, TopAbs_EDGE, edgesOf);
        for (int i = 1; i <= edgesOf.Extent(); ++i)
            if (edgesOf(i).Extent() >= 2) result.push_back(edgesOf.FindKey(i));
        if (!result.empty()) return result;
    }
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) result.push_back(edges(i));
    return result;
}

/// The vector tabs shared by extrusion and translation.
inline void vectorTabs(OpPanel* p) {
    const int components = p->addTab("Components");
    p->addNumber(components, "dx", "DX", 0, -1e6, 1e6, 3, 1);
    p->addNumber(components, "dy", "DY", 0, -1e6, 1e6, 3, 1);
    p->addNumber(components, "dz", "DZ", 0, -1e6, 1e6, 3, 1);
    const int vector = p->addTab("Vector");
    p->addField(vector, single("vector", "Vector", "click a straight edge", TopAbs_EDGE));
    p->addNumber(vector, "distance", "Distance (0: its length)", 0, -1e6, 1e6, 3, 1);
    const int points = p->addTab("Two points");
    p->addField(points, single("from", "From", "click a point", TopAbs_VERTEX));
    p->addField(points, single("to", "To", "click a point", TopAbs_VERTEX));
}
}  // namespace setup
