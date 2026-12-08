// Triangle meshes of shapes for other tools (finite volume meshers, viewers):
// STL (binary or ASCII) and VTK (legacy polydata, binary or ASCII).
//
// Made for quality rather than speed: the shape is meshed on a copy with a
// linear deflection and an angle (both controlled), interior vertices and
// surface deviation control; degenerate triangles are dropped, normals follow
// the faces' orientation, and closed shells / solids are checked to be
// watertight (adjacent faces share their edge nodes).
#pragma once

#include <TopoDS_Shape.hxx>
#include <QString>
#include <QStringList>
#include <cstddef>
#include <functional>

namespace meshexport {

struct Settings {
    /// Level n: the linear deflection is 10^-n times the shape's size (its
    /// bounding box diagonal), the angle follows (like the display precision);
    /// absolute: the values below.
    bool absolute = false;
    double level = 4;  // half levels too (4.5: 10^-4.5)
    double deflection = 0.001;  // model units (absolute)
    double angleDeg = 10;       // degrees (absolute)
};

/// The deflection and angle (degrees) a level gives for a shape.
void levelValues(const TopoDS_Shape& shape, double level, double& deflection, double& angleDeg);

struct Report {
    int triangles = 0;
    int degenerate = 0;  // dropped (zero area)
    int openEdges = 0;   // triangle edges with one triangle only, in closed shells / solids
    int faces = 0;       // faces meshed
    bool cancelled = false;
    QStringList warnings;  // faces meshed with trouble
};

/// Faces done, faces, triangles so far; false cancels. Called from the calling
/// thread several times a second while the faces are meshed (in other threads).
using Progress = std::function<bool(int, int, std::size_t)>;

enum class Format { Stl, Vtk };

/// Writes the faces of a shape as a triangle mesh; coordinates multiplied by
/// `scale` (units). False with a message if it cannot (no faces, file...).
bool write(const QString& path, Format format, const TopoDS_Shape& shape, const Settings& settings, bool ascii,
           double scale, Report& report, QString* error, const Progress& progress = {});

}  // namespace meshexport
