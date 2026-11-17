// Reading and writing shapes in exchange formats: BREP, STEP, IGES.
// The format is chosen from the file extension.
#pragma once

#include <TopoDS_Shape.hxx>
#include <QString>

namespace shapeio {

enum class Format { Unknown, Brep, Step, Iges };

/// Format of a file from its extension (case-insensitive).
Format formatOf(const QString& path);

/// File dialog filters: all supported formats first, then one per format.
QString importFilter();
QString exportFilter();

/// Format designated by one entry of the filters above (Unknown for "all").
Format formatOfFilter(const QString& filter);

/// Extension used when the user typed a file name without one.
QString defaultSuffix(Format format);

/// Reads a whole file as one shape (a compound when it holds several).
bool read(const QString& path, TopoDS_Shape& shape, QString* error);

/// Writes a shape; lengths in millimeters for STEP and IGES.
bool write(const QString& path, const TopoDS_Shape& shape, QString* error);

}  // namespace shapeio
