// Reading and writing shapes in exchange formats: BREP, STEP, IGES.
// The format is chosen from the file extension.
#pragma once

#include <Quantity_Color.hxx>
#include <TopoDS_Shape.hxx>
#include <QString>
#include <vector>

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

/// Length unit of the shapes in memory (meters or millimeters); STEP / IGES
/// files are converted from / to it.
void setModelUnitMeters(bool meters);

/// Reads a whole file as one shape (a compound when it holds several).
bool read(const QString& path, TopoDS_Shape& shape, QString* error);

/// One part of an imported file, at its position in the assembly.
struct Item {
    QString name;
    TopoDS_Shape shape;
    bool hasColor = false;
    Quantity_Color color;
    /// STEP: the sub-assemblies it is in, from the top one down (name, and a key
    /// telling apart two instances of the same sub-assembly).
    std::vector<std::pair<QString, QString>> assemblies;
};

/// Reads a file as separate parts. For a STEP assembly, every part (with its
/// name and color) is an item, with the sub-assemblies it belongs to, and
/// isAssembly is set. Other files give a single item.
bool readItems(const QString& path, std::vector<Item>& items, bool& isAssembly, QString* error);

/// Writes a shape; lengths in millimeters for STEP and IGES.
bool write(const QString& path, const TopoDS_Shape& shape, QString* error);

/// A node of an assembly to export: a part (shape set, no children) or a
/// sub-assembly (children, shape null).
struct AssemblyNode {
    QString name;
    TopoDS_Shape shape;
    Quantity_Color color;
    std::vector<AssemblyNode> children;
};

/// Writes a STEP assembly (recursively), with the names and colors of the parts.
bool writeStepAssembly(const QString& path, const AssemblyNode& root, QString* error);

}  // namespace shapeio
