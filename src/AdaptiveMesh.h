// Adaptive triangle meshes of B-Rep shapes for export (STL, VTK), made for the
// fewest triangles within a distance to the exact shape.
//
// No fine mesh is ever made: every edge is cut where its chord leaves the
// curve by more than the tolerance (shared by its faces: the mesh is
// watertight); every face starts from the fewest triangles joining its
// boundary nodes in its (u, v) space and is refined only where a triangle
// leaves the exact surface by more than the tolerance, by cutting the edge
// across the curvature: long thin triangles where the surface is curved in one
// direction only (a wing's span), small ones where it is curved in both.
// Edges are flipped whenever that brings the triangles closer to the surface.
// The work grows with the triangles made, never with the tolerance itself,
// and a limit on the triangles stops it instead of running forever.
#pragma once

#include <TopoDS_Shape.hxx>
#include <gp_Pnt.hxx>
#include <array>
#include <atomic>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace adaptivemesh {

struct Options {
    double tolerance = 1e-3;             // the largest distance to the exact shape (model units)
    std::size_t maxTriangles = 20000000; // beyond: refinement stops (a warning), never a frozen application
    /// Called from the calling thread several times a second: faces done, faces,
    /// triangles so far. Returns false to cancel.
    std::function<bool(int, int, std::size_t)> progress;
};

struct FaceMesh {
    /// Triangles on the nodes, counterclockwise in the face's (u, v) space: along
    /// the surface's natural normal (flip them for a reversed face).
    std::vector<std::array<int, 3>> triangles;
};

struct Result {
    std::vector<gp_Pnt> nodes;
    std::vector<FaceMesh> faces;           // in TopExp_Explorer(shape, TopAbs_FACE) order
    std::vector<std::vector<int>> lines;   // edges outside faces, as polylines
    std::vector<int> points;               // vertices outside edges
    bool cancelled = false;
    /// Faces meshed with trouble (tolerance missed, fallback mesher): one line each.
    std::vector<std::string> warnings;
};

/// Meshes the shape. False with a message if it cannot (cancelled: false, the
/// message empty, `cancelled` set).
bool mesh(const TopoDS_Shape& shape, const Options& options, Result& result, std::string* error);

}  // namespace adaptivemesh
