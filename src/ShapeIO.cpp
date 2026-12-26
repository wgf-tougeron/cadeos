#include "ShapeIO.h"
#include <BRepBuilderAPI_Transform.hxx>

#include <TDF_Tool.hxx>

#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESControl_Controller.hxx>
#include <IGESControl_Writer.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Controller.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <STEPControl_Reader.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <functional>
#include <STEPCAFControl_Writer.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <QFile>
#include <QFileInfo>

namespace shapeio {

namespace {
QByteArray localPath(const QString& path) {
    return QFile::encodeName(path);
}

QString nameOf(const TDF_Label& label) {
    Handle(TDataStd_Name) name;
    if (!label.FindAttribute(TDataStd_Name::GetID(), name)) return QString();
    const TCollection_ExtendedString& s = name->Get();
    return QString::fromUtf16(reinterpret_cast<const char16_t*>(s.ToExtString()), s.Length());
}

bool colorOf(const Handle(XCAFDoc_ColorTool)& colors, const TDF_Label& label,
             Quantity_Color& color) {
    for (XCAFDoc_ColorType type : {XCAFDoc_ColorSurf, XCAFDoc_ColorGen, XCAFDoc_ColorCurv})
        if (colors->GetColor(label, type, color)) return true;
    return false;
}

/// Model units per file millimeter (1 in mm, 0.001 in meters). OpenCascade
/// itself always works in mm: its conversion to meters during the transfer is
/// about 5 times slower; the shapes are scaled once instead.
double gScale = 1.0;

TopoDS_Shape scaled(const TopoDS_Shape& shape, double factor) {
    if (shape.IsNull() || factor == 1.0) return shape;
    gp_Trsf t;
    t.SetScale(gp::Origin(), factor);
    return BRepBuilderAPI_Transform(shape, t, Standard_True).Shape();
}
TopoDS_Shape fromFile(const TopoDS_Shape& shape) {
    return scaled(shape, gScale);
}
TopoDS_Shape toFile(const TopoDS_Shape& shape) {
    return scaled(shape, 1.0 / gScale);
}

/// STEP through XDE: assembly structure, names and colors.
bool readStepAssembly(const QByteArray& file, std::vector<Item>& items, bool& isAssembly) {
    Handle(TDocStd_Document) doc;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", doc);
    STEPCAFControl_Reader reader;
    reader.SetColorMode(true);
    reader.SetNameMode(true);
    if (reader.ReadFile(file.constData()) != IFSelect_RetDone) return false;
    if (!reader.Transfer(doc)) return false;

    const Handle(XCAFDoc_ShapeTool) shapes = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
    const Handle(XCAFDoc_ColorTool) colors = XCAFDoc_DocumentTool::ColorTool(doc->Main());
    TDF_LabelSequence roots;
    shapes->GetFreeShapes(roots);

    // label: a shape or a component (instance); location: accumulated placement.
    using Path = std::vector<std::pair<QString, QString>>;
    std::function<void(const TDF_Label&, const TopLoc_Location&, bool, const Quantity_Color&,
                       const Path&, bool)>
        visit = [&](const TDF_Label& label, const TopLoc_Location& location, bool inheritedColor,
                    const Quantity_Color& inherited, const Path& path, bool root) {
            TDF_Label shapeLabel = label;
            if (XCAFDoc_ShapeTool::IsReference(label))
                XCAFDoc_ShapeTool::GetReferredShape(label, shapeLabel);
            Quantity_Color color = inherited;
            bool hasColor = inheritedColor;
            if (colorOf(colors, label, color) || colorOf(colors, shapeLabel, color)) hasColor = true;

            if (XCAFDoc_ShapeTool::IsAssembly(shapeLabel)) {
                isAssembly = true;
                // A sub-assembly (not the file's top one) is a level of the path.
                Path subPath = path;
                if (!root) {
                    QString name = nameOf(shapeLabel);
                    if (name.isEmpty()) name = nameOf(label);
                    TCollection_AsciiString key;
                    TDF_Tool::Entry(label, key);  // the instance: two uses stay apart
                    subPath.emplace_back(name, QString::fromLatin1(key.ToCString()));
                }
                TDF_LabelSequence components;
                XCAFDoc_ShapeTool::GetComponents(shapeLabel, components);
                for (int i = 1; i <= components.Length(); ++i) {
                    const TDF_Label& c = components.Value(i);
                    visit(c, location * XCAFDoc_ShapeTool::GetLocation(c), hasColor, color, subPath,
                          false);
                }
                return;
            }
            Item item;
            item.shape = XCAFDoc_ShapeTool::GetShape(shapeLabel);
            if (item.shape.IsNull()) return;
            if (!location.IsIdentity()) item.shape = item.shape.Moved(location);
            item.shape = fromFile(item.shape);
            item.name = nameOf(shapeLabel);  // the part (product) name
            if (item.name.isEmpty()) item.name = nameOf(label);
            item.hasColor = hasColor;
            item.color = color;
            item.assemblies = path;
            items.push_back(item);
        };
    for (int i = 1; i <= roots.Length(); ++i)
        visit(roots.Value(i), XCAFDoc_ShapeTool::GetLocation(roots.Value(i)), false, Quantity_Color(),
              {}, roots.Length() == 1);
    if (roots.Length() > 1) isAssembly = true;
    return !items.empty();
}
}  // namespace

bool readItems(const QString& path, std::vector<Item>& items, bool& isAssembly, QString* error) {
    items.clear();
    isAssembly = false;
    if (formatOf(path) == Format::Step) {
        try {
            if (readStepAssembly(localPath(path), items, isAssembly)) return true;
        } catch (const Standard_Failure&) {
            // fall back to the plain reader below
        }
        items.clear();
        isAssembly = false;
    }
    Item item;
    if (!read(path, item.shape, error)) return false;
    items.push_back(item);
    return true;
}

Format formatOf(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "brep" || ext == "brp") return Format::Brep;
    if (ext == "step" || ext == "stp") return Format::Step;
    if (ext == "iges" || ext == "igs") return Format::Iges;
    return Format::Unknown;
}

void setModelUnitMeters(bool meters) {
    // The unit of the shapes in memory: files (in their own unit) are converted
    // on reading and writing.
    STEPControl_Controller::Init();
    IGESControl_Controller::Init();
    Interface_Static::SetCVal("xstep.cascade.unit", "MM");
    gScale = meters ? 0.001 : 1.0;
}

QString importFilter() {
    return "All supported files (*.step *.stp *.STEP *.STP *.iges *.igs *.IGES *.IGS *.brep *.brp "
           "*.BREP *.BRP *.stl *.STL *.obj *.OBJ *.vtk *.VTK *.csv *.CSV *.xyz *.XYZ *.txt *.TXT "
           "*.png *.PNG *.jpg *.JPG *.jpeg *.JPEG *.bmp *.BMP *.gif *.GIF *.tif *.TIF *.tiff *.TIFF *.webp *.WEBP *.cdlib);;"
           "STEP files (*.step *.stp *.STEP *.STP);;IGES files (*.iges *.igs *.IGES *.IGS);;"
           "BREP files (*.brep *.brp *.BREP *.BRP);;"
           "STL files (*.stl *.STL);;OBJ files (*.obj *.OBJ);;VTK files (*.vtk *.VTK);;"
           "CSV files (*.csv *.CSV *.xyz *.XYZ *.txt *.TXT);;"
           "Images (*.png *.PNG *.jpg *.JPG *.jpeg *.JPEG *.bmp *.BMP *.gif *.GIF *.tif *.TIF *.tiff *.TIFF *.webp *.WEBP);;"
           "Library shapes (*.cdlib);;"
           "All files (*)";
}

QString exportFilter() {
    return "STEP files (*.step *.stp *.STEP *.STP);;IGES files (*.iges *.igs *.IGES *.IGS);;"
           "BREP files (*.brep *.brp *.BREP *.BRP)";
}

Format formatOfFilter(const QString& filter) {
    if (filter.startsWith("STEP")) return Format::Step;
    if (filter.startsWith("IGES")) return Format::Iges;
    if (filter.startsWith("BREP")) return Format::Brep;
    return Format::Unknown;
}

QString defaultSuffix(Format format) {
    switch (format) {
        case Format::Iges: return "iges";
        case Format::Brep: return "brep";
        default: return "step";
    }
}

bool read(const QString& path, TopoDS_Shape& shape, QString* error) {
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    const QByteArray file = localPath(path);
    try {
        switch (formatOf(path)) {
            case Format::Brep: {
                BRep_Builder builder;
                if (!BRepTools::Read(shape, file.constData(), builder)) return fail("Unreadable BREP file.");
                break;
            }
            case Format::Step: {
                STEPControl_Reader reader;
                if (reader.ReadFile(file.constData()) != IFSelect_RetDone)
                    return fail("Unreadable STEP file.");
                reader.TransferRoots();
                shape = fromFile(reader.OneShape());
                break;
            }
            case Format::Iges: {
                IGESControl_Reader reader;
                if (reader.ReadFile(file.constData()) != IFSelect_RetDone)
                    return fail("Unreadable IGES file.");
                reader.TransferRoots();
                shape = fromFile(reader.OneShape());
                break;
            }
            case Format::Unknown:
                return fail("Unknown file type (expected .step, .stp, .iges, .igs, .brep or .brp).");
        }
    } catch (const Standard_Failure& e) {
        return fail(QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
    if (shape.IsNull()) return fail("The file contains no shape.");
    return true;
}

bool writeStepAssembly(const QString& path, const AssemblyNode& modelRoot, QString* error) {
    // In file units (mm).
    std::function<AssemblyNode(const AssemblyNode&)> inFileUnits = [&](const AssemblyNode& n) {
        AssemblyNode copy = n;
        copy.shape = toFile(n.shape);
        copy.children.clear();
        for (const AssemblyNode& c : n.children) copy.children.push_back(inFileUnits(c));
        return copy;
    };
    const AssemblyNode root = inFileUnits(modelRoot);
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    try {
        Handle(TDocStd_Document) doc;
        XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", doc);
        const Handle(XCAFDoc_ShapeTool) shapes = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
        const Handle(XCAFDoc_ColorTool) colors = XCAFDoc_DocumentTool::ColorTool(doc->Main());
        auto setName = [](const TDF_Label& label, const QString& name) {
            TDataStd_Name::Set(label, TCollection_ExtendedString(name.toUtf8().constData(), true));
        };

        // Adds the children of an assembly node under an assembly label.
        std::function<void(const TDF_Label&, const AssemblyNode&)> fill =
            [&](const TDF_Label& assembly, const AssemblyNode& node) {
                for (const AssemblyNode& child : node.children) {
                    if (child.children.empty()) {  // a part, placed by its own location
                        if (child.shape.IsNull()) continue;
                        const TDF_Label component = shapes->AddComponent(assembly, child.shape);
                        TDF_Label part;
                        XCAFDoc_ShapeTool::GetReferredShape(component, part);
                        setName(component, child.name);
                        setName(part, child.name);
                        colors->SetColor(part, child.color, XCAFDoc_ColorSurf);
                    } else {  // a sub-assembly
                        const TDF_Label sub = shapes->NewShape();
                        setName(sub, child.name);
                        fill(sub, child);
                        const TDF_Label component = shapes->AddComponent(assembly, sub, TopLoc_Location());
                        setName(component, child.name);
                    }
                }
            };
        const TDF_Label top = shapes->NewShape();
        setName(top, root.name);
        fill(top, root);
        shapes->UpdateAssemblies();

        STEPCAFControl_Writer writer;
        writer.SetColorMode(true);
        writer.SetNameMode(true);
        if (!writer.Transfer(doc, STEPControl_AsIs)) return fail("The assembly cannot be converted to STEP.");
        if (writer.Write(localPath(path).constData()) != IFSelect_RetDone)
            return fail("Cannot write the file.");
        return true;
    } catch (const Standard_Failure& e) {
        return fail(QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
}

bool write(const QString& path, const TopoDS_Shape& shape, QString* error) {
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    const QByteArray file = localPath(path);
    try {
        switch (formatOf(path)) {
            case Format::Brep:
                if (!BRepTools::Write(shape, file.constData())) return fail("Cannot write the file.");
                return true;
            case Format::Step: {
                STEPControl_Writer writer;
                if (writer.Transfer(toFile(shape), STEPControl_AsIs) != IFSelect_RetDone)
                    return fail("The shape cannot be converted to STEP.");
                if (writer.Write(file.constData()) != IFSelect_RetDone)
                    return fail("Cannot write the file.");
                return true;
            }
            case Format::Iges: {
                IGESControl_Writer writer("MM", 1);  // 1: B-Rep (solids, faces) mode
                if (!writer.AddShape(toFile(shape))) return fail("The shape cannot be converted to IGES.");
                writer.ComputeModel();
                if (!writer.Write(file.constData())) return fail("Cannot write the file.");
                return true;
            }
            case Format::Unknown:
                return fail("Unknown file type (expected .step, .stp, .iges, .igs, .brep or .brp).");
        }
    } catch (const Standard_Failure& e) {
        return fail(QString("OpenCascade error: %1").arg(e.GetMessageString()));
    }
    return false;
}

}  // namespace shapeio
