#pragma once

#include <QByteArray>
#include <QString>

#include <memory>

namespace meshview {
struct Mesh;
}

/// Meshes imported as they are (STL, OBJ, VTK): "dead" objects, nothing but their triangles (and polylines), shown as
/// their mesh. GUI-independent.
namespace meshimport {

/// A file read (STL ASCII / binary; OBJ; VTK legacy polydata or unstructured grid, ASCII / binary: triangles, polygons
/// (fanned), triangle strips, lines): its triangles and lines in Cadeos's own compact form (saved with the object).
/// Empty with `error` if it cannot be read.
QByteArray read(const QString& path, QString* error, int* triangles = nullptr);

/// The mesh to draw from that compact form (null if it is not one).
std::shared_ptr<meshview::Mesh> toMesh(const QByteArray& data);

}  // namespace meshimport
