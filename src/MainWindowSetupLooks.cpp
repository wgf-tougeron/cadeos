// MainWindow: the panels of the looks operations (startOp: their tabs, fields, options).
#include <QInputDialog>
#include <QRegularExpression>
#include <optional>
#include <QComboBox>
#include <Prs3d_ShadingAspect.hxx>
#include <TColStd_HArray1OfInteger.hxx>
#include <AIS_Triangulation.hxx>
#include <AIS_ColorScale.hxx>
#include <Aspect_SequenceOfColor.hxx>
#include <QWheelEvent>
#include <QCollator>
#include <QDrag>
#include <QJsonDocument>
#include "CadeosVersion.h"
#include "MainWindow.h"
#include "MainWindowShared.h"
#include "Expression.h"
#include "AgentServer.h"
#include "LineageGutter.h"
#include "Log.h"
#include <limits>
#include <queue>
#include "Build.h"
#include "Icons.h"
#include "KeyboardLayout.h"
#include "ShapeIO.h"
#include "MeshExport.h"
#include "MeshView.h"
#include "MeshImport.h"
#include "ToolTabs.h"
#include "PixelIcons.h"
#include "Assembly.h"
#include "Study.h"
#include "Palette.h"
#include "OpPanel.h"
#include <BRepMesh_IncrementalMesh.hxx>
#include <IMeshTools_Parameters.hxx>
#include <StdPrs_ToolTriangulatedShape.hxx>
#include <Prs3d.hxx>
#include <TopTools_MapOfShape.hxx>
#include <AIS_TextLabel.hxx>
#include <AIS_DataMapOfShapeDrawer.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Prs3d_TextAspect.hxx>
#include <Prs3d_ArrowAspect.hxx>
#include <Prs3d_DimensionAspect.hxx>
#include <PrsDim_RadiusDimension.hxx>
#include <PrsDim_AngleDimension.hxx>
#include <PrsDim_LengthDimension.hxx>
#include <gp_Pln.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <Precision.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepLProp_SLProps.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GC_MakeCircle.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2dConvert.hxx>
#include <GeomAPI.hxx>
#include <Geom_Plane.hxx>
#include <GeomProjLib.hxx>
#include <Geom_Circle.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include "Viewer.h"
#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <ElSLib.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <GProp_PrincipalProps.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepTools.hxx>
#include <Bnd_Box.hxx>
#include <Graphic3d_Camera.hxx>
#include <QCursor>
#include <QDateTime>
#include <QGuiApplication>
#include <QMouseEvent>
#include <BRep_Builder.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_IsoAspect.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Prs3d_PointAspect.hxx>
#include <TColStd_HArray1OfByte.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Iterator.hxx>
#include <Standard_Version.hxx>
#include <Geom2dAPI_ProjectPointOnCurve.hxx>
#include <Geom_Line.hxx>
#include <GeomAPI_ExtremaCurveSurface.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TColStd_ListOfInteger.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QColorDialog>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QRadioButton>
#include <QProgressDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QJsonArray>
#include <QHeaderView>
#include <QTableWidget>
#include <QLabel>
#include <QToolButton>
#include <sstream>
#include <cstring>
#include <Image_PixMap.hxx>
#include <AIS_TexturedShape.hxx>
#include <Message_ProgressScope.hxx>
#include <Message_ProgressIndicator.hxx>
#include <QTabBar>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScreen>
#include <QFrame>
#include <QAbstractSpinBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QMenu>
#include <QMenuBar>
#include <QBuffer>
#include <QThread>
#include <QStandardPaths>
#include <QSysInfo>
#include <QClipboard>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QScrollArea>
#include <QScrollBar>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QActionGroup>
#include "NumberEdit.h"
#include <QKeySequenceEdit>
#include <QPointer>
#include "MainWindowSetup.h"

using namespace setup;

void MainWindow::setupOpTransparency(OpSetup& os) {  // Transparency, Deflection
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        F shapes{"shapes", "Shapes", "click objects", K::Set, {}, TopAbs_SHAPE, true};
        shapes.explode = false;
        p->addField(-1, shapes);
        const bool any = !lookTargets().empty();
        if (op == Op::Transparency) {  // from 0 (opaque) to 1 (issue 179)
            p->addNumber(-1, "value", "Transparency", any ? selectedLook(false) : 0.5, 0, 1, 2, 0.1);
        } else {  // precision level n = deviation coefficient 10^-n, by half levels
            const double coef = selectedLook(true);
            const double level = -std::log10(coef > 0 ? coef : gDefaultDeflection);
            p->addStepped(-1, "value", "Precision level", std::round(level * 2) / 2, 0.5);
            p->addNote(-1, "coefficient");
        }
        myLookOriginals.clear();
        myLookView = activeViewId();
        break;
    } while (false);
}

void MainWindow::setupOpTriangulate(OpSetup& os) {  // Triangulate
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        F shapes = shapesField("click objects or sub-shapes");
        shapes.explode = false;  // a sub-shape is meshed as itself
        p->addField(-1, shapes);
        myTriangulateShown.Nullify();
        myMeshedUnhighlighted = false;
        // Starts from the settings of the first selected object meshed before.
        meshview::Settings start;
        for (Part* q : lookTargets())
            if (!q->meshSettings.isEmpty()) {
                start = meshview::Settings::fromJson(q->meshSettings);
                break;
            }
        // One tab per mesher, its options (the same as the export options); a field is named
        // "mesher/option" (an option of every mesher is in each tab).
        const QJsonObject values = start.toJson();
        for (const QString& mesher : meshview::meshers()) {
            const int tab = p->addTab(mesher);
            for (const meshview::Option& o : meshview::options()) {
                if (!o.forMesher(mesher)) continue;
                const QString name = mesher + "/" + o.name;
                using K = meshview::Option::Kind;
                if (o.kind == K::Choice) p->addChoice(tab, name, o.label, o.items);
                else if (o.kind == K::Check) p->addOption(tab, name, o.label, values[o.name].toBool());
                else if (o.kind == K::Number) p->addNumber(tab, name, o.label, values[o.name].toDouble(), 0, 1e12, 6, 0);
                else p->addStepped(tab, name, o.label, values[o.name].toDouble(), o.step);
            }
        }
        p->setCurrentTab(std::max(0, int(meshview::meshers().indexOf(start.mesher))));
        break;
    } while (false);
}

void MainWindow::setupOpChangeColor(OpSetup& os) {  // ChangeColor
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        F shapes = shapesField("click objects or sub-shapes");
        shapes.explode = false;  // an object is colored as a whole
        p->addField(-1, shapes);
        // Starts from the color of what is selected.
        QColor start = toQColor(defaultColor(PrimKind::Solid));
        const auto subs = selectedSubShapes();
        if (!subs.empty() && subs.front().part) {
            int index = 0;
            Part* owner = subShapeOwner(subs.front().shape, index);
            const Part::SubKey key{subs.front().shape.ShapeType(), index};
            start = owner && owner->subColors.count(key)
                        ? toQColor(fromRgb(owner->subColors.at(key)))
                        : toQColor(subs.front().part->color);
        } else if (const auto parts = selectedObjects(); !parts.empty()) {
            start = toQColor(parts.front()->color);
        }
        p->addColor(-1, "color", "Color", start);
        // The material (of the objects: their sub-shapes' objects), the first one's shown.
        const auto targets = lookTargets();
        const Part* first = targets.empty() ? nullptr : targets.front();
        auto initial = [first](int i) { return first ? materialValue(*first, i) : gDefaultMaterial[i]; };
        p->addNumber(-1, "reflection", "Reflection (0 matte, 1 mirror)", initial(0), 0, 1, 2, 0.05);
        p->addNumber(-1, "ambient", "Ambient (faces away from the light)", initial(1), 0, 1, 2, 0.05);
        p->addNumber(-1, "diffuse", "Diffuse (added facing the light)", initial(2), 0, 1, 2, 0.05);
        myColorOriginals.clear();
        break;
    } while (false);
}
