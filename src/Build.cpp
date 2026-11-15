#include "Build.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <ShapeFix_Solid.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shell.hxx>
#include <initializer_list>

namespace {

constexpr double kTolerance = 1e-6;  // gluing tolerance for wires and sewing

bool allOfTypes(const std::vector<TopoDS_Shape>& shapes,
                std::initializer_list<TopAbs_ShapeEnum> types) {
    for (const TopoDS_Shape& s : shapes) {
        bool ok = false;
        for (TopAbs_ShapeEnum t : types) ok = ok || s.ShapeType() == t;
        if (!ok) return false;
    }
    return true;
}

/// All distinct sub-shapes of the given type.
TopTools_IndexedMapOfShape collect(const std::vector<TopoDS_Shape>& shapes, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    for (const TopoDS_Shape& s : shapes) TopExp::MapShapes(s, type, map);
    return map;
}

/// Connects edges given in any order into wires.
Handle(TopTools_HSequenceOfShape) connectEdges(const TopTools_IndexedMapOfShape& edges) {
    Handle(TopTools_HSequenceOfShape) seq = new TopTools_HSequenceOfShape;
    for (int i = 1; i <= edges.Extent(); ++i) seq->Append(edges(i));
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(seq, kTolerance, Standard_False, wires);
    return wires;
}

/// Sews faces into shells; returns the single shell, or a null shell.
TopoDS_Shell sewIntoShell(const TopTools_IndexedMapOfShape& faces, int* pieces) {
    *pieces = 0;
    if (faces.Extent() == 1) {
        TopoDS_Shell shell;
        BRep_Builder builder;
        builder.MakeShell(shell);
        builder.Add(shell, faces(1));
        *pieces = 1;
        return shell;
    }
    BRepBuilderAPI_Sewing sewing(kTolerance);
    for (int i = 1; i <= faces.Extent(); ++i) sewing.Add(faces(i));
    sewing.Perform();
    const TopoDS_Shape sewn = sewing.SewedShape();
    TopoDS_Shell shell;
    for (TopExp_Explorer ex(sewn, TopAbs_SHELL); ex.More(); ex.Next()) {
        ++*pieces;
        shell = TopoDS::Shell(ex.Current());
    }
    // Faces left outside any shell also count as separate pieces.
    for (TopExp_Explorer ex(sewn, TopAbs_FACE, TopAbs_SHELL); ex.More(); ex.Next()) ++*pieces;
    return *pieces == 1 ? shell : TopoDS_Shell();
}

TopoDS_Shape fail(QString* error, const QString& message) {
    if (error) *error = message;
    return TopoDS_Shape();
}

}  // namespace

namespace build {

bool isBuildable(PrimKind kind) {
    switch (kind) {
        case PrimKind::Edge:
        case PrimKind::Wire:
        case PrimKind::Face:
        case PrimKind::Shell:
        case PrimKind::Solid:
        case PrimKind::Compound:
            return true;
        default:
            return false;
    }
}

QString inputHint(PrimKind kind) {
    switch (kind) {
        case PrimKind::Edge: return "two points";
        case PrimKind::Wire: return "connected edges";
        case PrimKind::Face: return "edges forming a closed planar contour";
        case PrimKind::Shell: return "faces";
        case PrimKind::Solid: return "a closed shell, or faces enclosing a volume";
        case PrimKind::Compound: return "any shapes";
        default: return {};
    }
}

TopoDS_Shape make(PrimKind kind, const std::vector<TopoDS_Shape>& inputs, QString* error) {
    if (inputs.empty())
        return fail(error, "Select the input shapes first: " + inputHint(kind) + ".");
    try {
        switch (kind) {
            case PrimKind::Edge: {
                if (inputs.size() != 2 || !allOfTypes(inputs, {TopAbs_VERTEX}))
                    return fail(error, "Select exactly two points.");
                const gp_Pnt a = BRep_Tool::Pnt(TopoDS::Vertex(inputs[0]));
                const gp_Pnt b = BRep_Tool::Pnt(TopoDS::Vertex(inputs[1]));
                if (a.Distance(b) < kTolerance) return fail(error, "The two points are coincident.");
                return BRepBuilderAPI_MakeEdge(a, b).Shape();
            }
            case PrimKind::Wire: {
                if (!allOfTypes(inputs, {TopAbs_EDGE, TopAbs_WIRE}))
                    return fail(error, "Select edges (or wires) only.");
                const auto wires = connectEdges(collect(inputs, TopAbs_EDGE));
                if (wires->Length() != 1)
                    return fail(error, QString("The edges do not form a single connected wire "
                                               "(%1 separate pieces).")
                                           .arg(wires->Length()));
                return wires->Value(1);
            }
            case PrimKind::Face: {
                if (!allOfTypes(inputs, {TopAbs_EDGE, TopAbs_WIRE}))
                    return fail(error, "Select edges (or a wire) only.");
                const auto wires = connectEdges(collect(inputs, TopAbs_EDGE));
                if (wires->Length() != 1)
                    return fail(error, QString("The edges do not form a single contour "
                                               "(%1 separate pieces).")
                                           .arg(wires->Length()));
                const TopoDS_Wire wire = TopoDS::Wire(wires->Value(1));
                if (!BRep_Tool::IsClosed(wire)) return fail(error, "The contour is not closed.");
                BRepBuilderAPI_MakeFace maker(wire, Standard_True);  // planar faces only
                if (!maker.IsDone())
                    return fail(error, "The contour is not planar (only planar faces for now).");
                return maker.Shape();
            }
            case PrimKind::Shell: {
                if (!allOfTypes(inputs, {TopAbs_FACE, TopAbs_SHELL}))
                    return fail(error, "Select faces (or shells) only.");
                int pieces = 0;
                const TopoDS_Shell shell = sewIntoShell(collect(inputs, TopAbs_FACE), &pieces);
                if (shell.IsNull())
                    return fail(error, QString("The faces do not form a single shell "
                                               "(%1 separate pieces).")
                                           .arg(pieces));
                return shell;
            }
            case PrimKind::Solid: {
                if (!allOfTypes(inputs, {TopAbs_FACE, TopAbs_SHELL}))
                    return fail(error, "Select a closed shell, or faces enclosing a volume.");
                TopoDS_Shell shell;
                if (inputs.size() == 1 && inputs[0].ShapeType() == TopAbs_SHELL) {
                    shell = TopoDS::Shell(inputs[0]);
                } else {
                    int pieces = 0;
                    shell = sewIntoShell(collect(inputs, TopAbs_FACE), &pieces);
                    if (shell.IsNull())
                        return fail(error, QString("The faces do not form a single shell "
                                                   "(%1 separate pieces).")
                                               .arg(pieces));
                }
                if (!BRep_Tool::IsClosed(shell))
                    return fail(error, "The shell is not closed: it does not enclose a volume.");
                return ShapeFix_Solid().SolidFromShell(shell);
            }
            case PrimKind::Compound: {
                TopoDS_Compound compound;
                BRep_Builder builder;
                builder.MakeCompound(compound);
                for (const TopoDS_Shape& s : inputs) builder.Add(compound, s);
                return compound;
            }
            default:
                break;
        }
    } catch (const Standard_Failure& e) {
        return fail(error, QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
    return fail(error, "This kind of object cannot be built.");
}

}  // namespace build
