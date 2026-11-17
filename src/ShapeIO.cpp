#include "ShapeIO.h"

#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESControl_Writer.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <QFile>
#include <QFileInfo>

namespace shapeio {

namespace {
QByteArray localPath(const QString& path) {
    return QFile::encodeName(path);
}
}  // namespace

Format formatOf(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "brep" || ext == "brp") return Format::Brep;
    if (ext == "step" || ext == "stp") return Format::Step;
    if (ext == "iges" || ext == "igs") return Format::Iges;
    return Format::Unknown;
}

QString importFilter() {
    return "All supported files (*.step *.stp *.iges *.igs *.brep *.brp);;"
           "STEP files (*.step *.stp);;IGES files (*.iges *.igs);;BREP files (*.brep *.brp);;"
           "All files (*)";
}

QString exportFilter() {
    return "STEP files (*.step *.stp);;IGES files (*.iges *.igs);;BREP files (*.brep *.brp)";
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
                shape = reader.OneShape();
                break;
            }
            case Format::Iges: {
                IGESControl_Reader reader;
                if (reader.ReadFile(file.constData()) != IFSelect_RetDone)
                    return fail("Unreadable IGES file.");
                reader.TransferRoots();
                shape = reader.OneShape();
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
                if (writer.Transfer(shape, STEPControl_AsIs) != IFSelect_RetDone)
                    return fail("The shape cannot be converted to STEP.");
                if (writer.Write(file.constData()) != IFSelect_RetDone)
                    return fail("Cannot write the file.");
                return true;
            }
            case Format::Iges: {
                IGESControl_Writer writer("MM", 1);  // 1: B-Rep (solids, faces) mode
                if (!writer.AddShape(shape)) return fail("The shape cannot be converted to IGES.");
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
