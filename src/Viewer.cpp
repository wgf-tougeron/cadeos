#include "Viewer.h"

#include <Graphic3d_TextureEnv.hxx>
#include <Image_PixMap.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_DataMapOfShapeInteger.hxx>
#include <memory>
#include <QScopeGuard>
#include <QTimer>
#include <QElapsedTimer>
#include <gp_QuaternionSLerp.hxx>
#include <gp_Quaternion.hxx>
#include <Graphic3d_AspectFillArea3d.hxx>
#include <map>
#include <AIS_ColoredDrawer.hxx>
#include <AIS_DataMapOfShapeDrawer.hxx>
#include <TopTools_MapOfShape.hxx>
#include <Select3D_SensitiveEntity.hxx>
#include <SelectMgr_SensitiveEntity.hxx>
#include <SelectMgr_Selection.hxx>
#include <Graphic3d_ArrayOfPoints.hxx>
#include <AIS_PointCloud.hxx>
#include <AIS_ViewCube.hxx>
#include <Prs3d_ShadingAspect.hxx>
#include <Graphic3d_MaterialAspect.hxx>
#include <Font_NameOfFont.hxx>
#include <Prs3d_TextAspect.hxx>
#include <Prs3d_Text.hxx>
#include <Prs3d_DatumAspect.hxx>
#include <Geom_Axis2Placement.hxx>
#include <AIS_TrihedronOwner.hxx>
#include <AIS_Trihedron.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <AIS_Shape.hxx>
#include <AIS_TextLabel.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Graphic3d_AspectLine3d.hxx>
#include <Graphic3d_ArrayOfTriangles.hxx>
#include <Graphic3d_ArrayOfSegments.hxx>
#include <V3d.hxx>
#include <Graphic3d_TransformPers.hxx>
#include <unordered_map>
#include <TopExp_Explorer.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <QGuiApplication>
#include <BRepBndLib.hxx>
#include <Geom_Line.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <GeomAPI_ExtremaCurveCurve.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Poly_Polygon3D.hxx>
#include <Poly_PolygonOnTriangulation.hxx>
#include <Poly_Triangulation.hxx>
#include "Log.h"
#include <limits>
#include <gp_Lin.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <set>
#include <TColStd_ListOfInteger.hxx>
#include <TopoDS.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <cmath>
#include <Graphic3d_SequenceOfHClipPlane.hxx>
#include <Graphic3d_Texture2Dmanual.hxx>
#include <Image_PixMap.hxx>
#include <algorithm>
#include <QCursor>
#include <Prs3d_PointAspect.hxx>
#include <Geom_CartesianPoint.hxx>
#include <AIS_Point.hxx>

#include <Aspect_DisplayConnection.hxx>
#include <Aspect_Window.hxx>
#include <Graphic3d_CView.hxx>
#include <Graphic3d_Camera.hxx>
#include <Image_PixMap.hxx>
#include <QImage>
#include <gp.hxx>
#include <gp_Ax1.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <Graphic3d_TransformPers.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Circ.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_IsoAspect.hxx>
#include <Xw_Window.hxx>
#include <Prs3d_LineAspect.hxx>
#include <SelectMgr_ViewerSelector.hxx>
#include <StdSelect_ViewerSelector3d.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <QJsonArray>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>

static bool gInvertZoom = false;  // preference "Invert zoom direction" (wheel and mouse drag)

namespace {
// Salome-style rotation: a drag started far from the view center rotates
// around the viewing axis (in the screen plane). The zone is a circle (radius:
// myRotationZoneRatio, a preference, 0.45 like Salome); OpenCascade's own rule
// is a square, so the decision is made here and forced through
// StartRotation(): threshold 0 = never, tiny = always.
constexpr double kAlwaysInPlane = 1e-9;
// Distance (pixels) beyond which a press turns into a drag.
constexpr int kDragThreshold = 4;
}  // namespace

namespace {
const char* typeName(TopAbs_ShapeEnum t) {
    static const char* names[] = {"compound", "compsolid", "solid", "shell", "face", "wire", "edge", "vertex", "shape"};
    return names[int(t)];
}
/// For the log: kind of owner, shape type, a short id of the shape.
QString describe(const Handle(SelectMgr_EntityOwner)& owner) {
    if (owner.IsNull()) return "nothing";
    const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
    if (brep.IsNull() || !brep->HasShape()) return "owner (no shape)";
    return QString("%1%2 #%3")
        .arg(owner->ComesFromDecomposition() ? "sub-shape " : "object ")
        .arg(typeName(brep->Shape().ShapeType()))
        .arg(quintptr(brep->Shape().TShape().get()) % 100000);
}
}  // namespace

Viewer::Viewer(QWidget* parent, Viewer* shared) : QWidget(parent) {
    // The OpenGL view draws directly into a native X11 window.
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NoSystemBackground);
    setMouseTracking(true);  // for pre-selection on hover
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(200, 200);

    if (shared) {  // another camera on the same scene
        myOwnsScene = false;
        myViewer = shared->myViewer;
        myContext = shared->myContext;
        myHoverEnabled = shared->myHoverEnabled;
        createView(myViewer->Driver()->GetDisplayConnection());
        return;
    }
    Handle(Aspect_DisplayConnection) display = new Aspect_DisplayConnection();
    Handle(OpenGl_GraphicDriver) driver = new OpenGl_GraphicDriver(display, false);

    myViewer = new V3d_Viewer(driver);
    myViewer->SetDefaultLights();
    myViewer->SetLightOn();

    myContext = new AIS_InteractiveContext(myViewer);
    myContext->SetDisplayMode(AIS_Shaded, false);
    // Easier to pick thin lines and points.
    myContext->SetPixelTolerance(3);
    // Hover (dynamic) and selection highlight colors.
    // No isolines in wireframe (Salome GEOM default): wireframe shows the B-Rep edges only.
    myContext->DefaultDrawer()->SetUIsoAspect(
        new Prs3d_IsoAspect(Quantity_NOC_GRAY70, Aspect_TOL_SOLID, 1.0, 0));
    myContext->DefaultDrawer()->SetVIsoAspect(
        new Prs3d_IsoAspect(Quantity_NOC_GRAY70, Aspect_TOL_SOLID, 1.0, 0));

    // Salome-like highlighting: the edges (wireframe presentation) are drawn on top
    // of the object, cyan for hover (pre-selection) and white for selection, even
    // when the object does not normally show its edges. Faces keep their color.
    // In the "Top" layer (the carriers' layer), which keeps depth testing, so hidden
    // edges stay hidden.
    const std::pair<Prs3d_TypeOfHighlight, Quantity_NameOfColor> highlights[] = {
        {Prs3d_TypeOfHighlight_Dynamic, Quantity_NOC_CYAN1},
        {Prs3d_TypeOfHighlight_Selected, Quantity_NOC_WHITE},
    };
    for (const auto& [type, color] : highlights) {
        const Handle(Prs3d_Drawer)& style = myContext->HighlightStyle(type);
        style->SetColor(color);
        style->SetDisplayMode(PartPresentation::kHighlightMode);  // wireframe
        style->SetZLayer(Graphic3d_ZLayerId_UNKNOWN);  // the object's layer: its carrier's ("Top", or in front)
    }
    // Sub-shapes (vertices, edges, faces, solids): same colors, faces filled.
    const std::pair<Prs3d_TypeOfHighlight, Quantity_NameOfColor> localHighlights[] = {
        {Prs3d_TypeOfHighlight_LocalDynamic, Quantity_NOC_CYAN1},
        {Prs3d_TypeOfHighlight_LocalSelected, Quantity_NOC_WHITE},
    };
    for (const auto& [type, color] : localHighlights) {
        const Handle(Prs3d_Drawer)& style = myContext->HighlightStyle(type);
        style->SetColor(color);
        setMatteFill(style, color);
        style->SetDisplayMode(AIS_Shaded);
        style->SetZLayer(Graphic3d_ZLayerId_UNKNOWN);  // the object's layer: its carrier's ("Top", or in front)
    }
    setSelectedEdgeWidth(2.5);
    createView(display);
}

Viewer::~Viewer() {
    clearOverlay();
    if (!myZoneCircle.IsNull()) myContext->Remove(myZoneCircle, Standard_False);
    if (!myCenterMarker.IsNull()) myContext->Remove(myCenterMarker, Standard_False);
    if (!myOwnsScene && !myView.IsNull()) myView->Remove();
}

bool Viewer::visibleHere(const Handle(AIS_InteractiveObject)& object) const {
    DLOG_SLOW("Viewer::visibleHere");
    const Handle(Graphic3d_NMapOfTransient)& hidden = myView->View()->HiddenObjects();
    return hidden.IsNull() || !hidden->Contains(object.get());
}

void Viewer::onlyHere(const Handle(AIS_InteractiveObject)& object) {
    DLOG_SLOW("Viewer::onlyHere");
    for (V3d_ListOfViewIterator it = myViewer->DefinedViewIterator(); it.More(); it.Next())
        myContext->SetViewAffinity(object, it.Value(), it.Value() == myView);
}

void Viewer::createView(const Handle(Aspect_DisplayConnection)& display) {
    DLOG_SLOW("Viewer::createView");
    myView = myViewer->CreateView();
    Handle(Xw_Window) window = new Xw_Window(display, (Aspect_Drawable)winId());
    myView->SetWindow(window);
    if (!window->IsMapped()) window->Map();

    // Salome's default background (light blue to blue); the theme's is set later.
    Quantity_Color top, bottom;
    Quantity_Color::ColorFromHex("#cddbff", top);
    Quantity_Color::ColorFromHex("#698fff", bottom);
    myView->SetBgGradientColors(top, bottom,
                                Aspect_GradientFillMethod_Vertical, false);
    // (The axes in the lower-left corner: setCornerAxes, clickable objects of the scene.)


    setStandardView(V3d_XnegYnegZpos);
}

void PartPresentation::BoundingBox(Bnd_Box& box) {
    box.SetVoid();
    if (!myshape.IsNull()) BRepBndLib::Add(myshape, box, Standard_False);
}

Handle(SelectMgr_EntityOwner) PartPresentation::GlobalSelOwner() const {
    Handle(SelectMgr_EntityOwner) owner = AIS_ColoredShape::GlobalSelOwner();
    if (!owner.IsNull()) return owner;
    auto whole = Handle(StdSelect_BRepOwner)::DownCast(myWholeOwner);
    if (whole.IsNull() || !whole->Shape().IsSame(myshape))
        myWholeOwner = new StdSelect_BRepOwner(myshape, const_cast<PartPresentation*>(this), 0, Standard_False);
    return myWholeOwner;
}

void PartPresentation::Compute(const Handle(PrsMgr_PresentationManager)& manager,
                               const Handle(Prs3d_Presentation)& prs, const Standard_Integer mode) {
    if (mode == kEmptyMode) return;  // nothing drawn
    if (mode != kHighlightMode) {
        AIS_ColoredShape::Compute(manager, prs, mode);
        return;
    }
    // The wireframe, edges styled like the display (shared edges dashed or
    // not), one pixel wider: a selected edge shows even over an identical edge
    // drawn in front of it.
    auto wider = [](const Handle(Prs3d_LineAspect)& a) {
        Handle(Prs3d_LineAspect) w = new Prs3d_LineAspect(a->Aspect()->Color(), a->Aspect()->Type(),
                                                          a->Aspect()->Width() + 1.0);
        w->Aspect()->SetLinePattern(a->Aspect()->LinePattern());
        return w;
    };
    const Handle(Prs3d_LineAspect) wire = myDrawer->WireAspect(), free = myDrawer->FreeBoundaryAspect(),
                                   shared = myDrawer->UnFreeBoundaryAspect();
    myDrawer->SetWireAspect(wider(wire));
    myDrawer->SetFreeBoundaryAspect(wider(free));
    myDrawer->SetUnFreeBoundaryAspect(wider(shared));
    // Edges with a style of their own (auxiliary edges: dashed) keep it, wider too.
    std::vector<std::pair<Handle(AIS_ColoredDrawer), Handle(Prs3d_LineAspect)>> own;
    for (AIS_DataMapOfShapeDrawer::Iterator it(myShapeColors); it.More(); it.Next())
        if (it.Value()->HasOwnWireAspect()) {
            own.push_back({it.Value(), it.Value()->WireAspect()});
            it.Value()->SetWireAspect(wider(it.Value()->WireAspect()));
        }
    if (own.empty()) AIS_Shape::Compute(manager, prs, AIS_WireFrame);
    else AIS_ColoredShape::Compute(manager, prs, AIS_WireFrame);
    for (const auto& [drawer, aspect] : own) drawer->SetWireAspect(aspect);
    myDrawer->SetWireAspect(wire);
    myDrawer->SetFreeBoundaryAspect(free);
    myDrawer->SetUnFreeBoundaryAspect(shared);
}

namespace {
/// The owner of a dashed edge (auxiliary; shared by faces with Connections on): its highlight dashed like its
/// display.
class DashedEdgeOwner : public StdSelect_BRepOwner {
public:
    DashedEdgeOwner(const TopoDS_Shape& shape, const Handle(SelectMgr_SelectableObject)& object, Standard_Integer priority,
                    Standard_Boolean decomposition, uint16_t pattern)
        : StdSelect_BRepOwner(shape, object, priority, decomposition), myPattern(pattern) {}
    void HilightWithColor(const Handle(PrsMgr_PresentationManager)& manager, const Handle(Prs3d_Drawer)& style,
                          const Standard_Integer mode) override {
        Handle(Prs3d_Drawer) dashed = new Prs3d_Drawer();
        dashed->Link(style);
        dashed->SetColor(style->Color());
        dashed->SetDisplayMode(style->DisplayMode());
        dashed->SetZLayer(style->ZLayer());
        dashed->SetMethod(style->Method());
        double width = 2;
        if (style->HasOwnWireAspect()) width = style->WireAspect()->Aspect()->Width();
        for (auto set : {&Prs3d_Drawer::SetWireAspect, &Prs3d_Drawer::SetLineAspect, &Prs3d_Drawer::SetFreeBoundaryAspect,
                         &Prs3d_Drawer::SetUnFreeBoundaryAspect}) {
            Handle(Prs3d_LineAspect) line = new Prs3d_LineAspect(style->Color(), Aspect_TOL_DASH, width);
            line->Aspect()->SetLinePattern(myPattern);
            (dashed.get()->*set)(line);
        }
        StdSelect_BRepOwner::HilightWithColor(manager, dashed, mode);
    }

private:
    uint16_t myPattern;
};
}  // namespace

void PartPresentation::ComputeSelection(const Handle(SelectMgr_Selection)& selection, const Standard_Integer mode) {
    AIS_ColoredShape::ComputeSelection(selection, mode);
    if (mode != SelectionMode(TopAbs_EDGE)) return;
    // The dashed edges: auxiliary ones (a dashed wire aspect of their own), and with Connections on (the shared
    // edges' aspect dashed) those shared by several faces.
    TopTools_DataMapOfShapeInteger dashed;
    if (myDrawer->UnFreeBoundaryAspect()->Aspect()->LinePattern() == kSharedEdgePattern) {
        TopTools_IndexedDataMapOfShapeListOfShape facesOf;
        TopExp::MapShapesAndUniqueAncestors(Shape(), TopAbs_EDGE, TopAbs_FACE, facesOf);
        for (int i = 1; i <= facesOf.Extent(); ++i)  // (a seam too: the face meeting itself)
            if (facesOf(i).Extent() >= 2 ||
                (facesOf(i).Extent() == 1 && BRep_Tool::IsClosed(TopoDS::Edge(facesOf.FindKey(i)), TopoDS::Face(facesOf(i).First()))))
                dashed.Bind(facesOf.FindKey(i), kSharedEdgePattern);
    }
    for (AIS_DataMapOfShapeDrawer::Iterator it(myShapeColors); it.More(); it.Next())
        if (it.Key().ShapeType() == TopAbs_EDGE && it.Value()->HasOwnWireAspect() &&
            it.Value()->WireAspect()->Aspect()->LinePattern() == kAuxiliaryPattern)
            dashed.Bind(it.Key(), kAuxiliaryPattern);
    if (dashed.IsEmpty()) return;
    std::map<const SelectMgr_EntityOwner*, Handle(SelectMgr_EntityOwner)> replaced;
    for (const Handle(SelectMgr_SensitiveEntity)& entity : selection->Entities()) {
        const Handle(Select3D_SensitiveEntity)& sensitive = entity->BaseSensitive();
        const auto owner = Handle(StdSelect_BRepOwner)::DownCast(sensitive->OwnerId());
        if (owner.IsNull() || !owner->HasShape() || !dashed.IsBound(owner->Shape())) continue;
        auto it = replaced.find(owner.get());
        if (it == replaced.end()) {
            Handle(DashedEdgeOwner) mine = new DashedEdgeOwner(owner->Shape(), this, owner->Priority(),
                                                               owner->ComesFromDecomposition(), uint16_t(dashed(owner->Shape())));
            if (owner->HasLocation()) mine->SetLocation(owner->Location());
            it = replaced.emplace(owner.get(), mine).first;
        }
        sensitive->Set(it->second);
    }
}

QPoint Viewer::toPixels(const QPointF& p) const {
    DLOG_SLOW("Viewer::toPixels");
    const double r = devicePixelRatioF();
    return QPoint(int(p.x() * r), int(p.y() * r));
}

void Viewer::setSelectedEdgeWidth(double width) {
    DLOG_SLOW("Viewer::setSelectedEdgeWidth");
    // Selected sub-shape edges: seen even over an identical edge drawn in front.
    const Handle(Prs3d_Drawer)& style = myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected);
    const Quantity_Color color = style->Color();
    style->SetWireAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
    style->SetLineAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
    style->SetFreeBoundaryAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
    style->SetUnFreeBoundaryAspect(new Prs3d_LineAspect(color, Aspect_TOL_SOLID, width));
}

/// Faces highlighted in a matte color: with the object's own material, a face seen
/// straight on reflected the light and looked almost white.
void Viewer::setMatteFill(const Handle(Prs3d_Drawer)& style, const Quantity_Color& color) {
    Graphic3d_MaterialAspect matte = myContext->DefaultDrawer()->ShadingAspect()->Material();
    matte.SetSpecularColor(Quantity_Color(0, 0, 0, Quantity_TOC_RGB));
    matte.SetColor(color);
    Handle(Graphic3d_AspectFillArea3d) fill = new Graphic3d_AspectFillArea3d;
    fill->SetInteriorStyle(Aspect_IS_SOLID);
    fill->SetInteriorColor(color);
    fill->SetFrontMaterial(matte);
    fill->SetBackMaterial(matte);
    style->SetBasicFillAreaAspect(fill);
}

void Viewer::setHighlightColors(const Quantity_Color& hover, const Quantity_Color& selected,
                                const Quantity_Color& subSelected) {
    DLOG_SLOW("Viewer::setHighlightColors");
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Dynamic)->SetColor(hover);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalDynamic)->SetColor(hover);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_Selected)->SetColor(selected);
    myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected)->SetColor(subSelected);
    setMatteFill(myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalDynamic), hover);
    setMatteFill(myContext->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected), subSelected);
    myView->Redraw();
}

/// Hatch lines for the caps of a cut: a tile (one line, or two crossed) repeated every `spacing` model units, turned
/// by `angle`; dark lines on white, multiplied by the object's color.
static Handle(Graphic3d_Texture2D) hatchTexture(int kind, double spacing, double angle) {
    const int n = 64;
    Handle(Image_PixMap) image = new Image_PixMap();
    image->InitZero(Image_Format_RGBA, n, n);
    auto ink = [n](int k) {  // how dark at row / column k: a line one eighth of the tile thick, its edges soft
        const double d = std::abs((k + 0.5) - n / 2.0) - n / 16.0;
        return std::clamp(0.5 - d, 0.0, 1.0);
    };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const double dark = kind == 2 ? std::max(ink(y), ink(x)) : ink(y);
            const auto v = Standard_Byte(255 - 200 * dark);
            Image_ColorRGBA& px = image->ChangeValue<Image_ColorRGBA>(y, x);
            px.r() = px.g() = px.b() = v;
            px.a() = 255;
        }
    Handle(Graphic3d_Texture2Dmanual) texture = new Graphic3d_Texture2Dmanual(image);
    texture->EnableModulate();
    texture->EnableRepeat();
    texture->GetParams()->SetFilter(Graphic3d_TOTF_TRILINEAR);
    texture->GetParams()->SetScale(Graphic3d_Vec2(float(1 / spacing)));
    texture->GetParams()->SetRotation(float(angle));
    return texture;
}

void Viewer::setCutPlanes(const std::vector<Cut>& cuts) {
    DLOG_SLOW("Viewer::setCutPlanes");
    bool same = cuts.size() == myCuts.size();
    for (size_t i = 0; same && i < cuts.size(); ++i) {
        const Graphic3d_ClipPlane::Equation e = myCuts[i]->GetEquation();
        double a, b, c, d;
        cuts[i].plane.Coefficients(a, b, c, d);
        same = std::abs(e.x() - a) + std::abs(e.y() - b) + std::abs(e.z() - c) + std::abs(e.w() - d) < 1e-12 &&
               bool(myCuts[i]->IsCapping()) == cuts[i].filled && i < myCutLooks.size() &&
               myCutLooks[i] == std::array<double, 3>{double(cuts[i].hatch), cuts[i].spacing, cuts[i].angle};
    }
    if (same) return;
    myCutLooks.clear();
    for (const Handle(Graphic3d_ClipPlane)& cut : myCuts) myView->RemoveClipPlane(cut);
    myCuts.clear();
    for (const Cut& c : cuts) {
        Handle(Graphic3d_ClipPlane) cut = new Graphic3d_ClipPlane(c.plane);
        cut->SetUseObjectMaterial(true);  // the caps in each object's color
        cut->SetCapping(c.filled);
        if (c.filled && c.hatch > 0 && c.spacing > 0) cut->SetCappingTexture(hatchTexture(c.hatch, c.spacing, c.angle));
        myView->AddClipPlane(cut);
        myCuts.push_back(cut);
        myCutLooks.push_back({double(c.hatch), c.spacing, c.angle});
    }
    myView->Redraw();
}

void Viewer::keepUncut(const Handle(PrsMgr_PresentableObject)& object) {
    if (object.IsNull()) return;
    Handle(Graphic3d_SequenceOfHClipPlane) none = new Graphic3d_SequenceOfHClipPlane();
    none->SetOverrideGlobal(true);  // (the views' planes ignored)
    object->SetClipPlanes(none);
}

void Viewer::fitAll() {
    DLOG_SLOW("Viewer::fitAll");
    if (myFitAllBox) {
        const Bnd_Box box = myFitAllBox();
        if (!box.IsVoid()) {
            fitBox(box);
            return;
        }
    }
    // Twice: screen-size texts (measures) take their size from the current zoom.
    myView->FitAll(0.1, false);
    myView->FitAll(0.1, false);
    // Empty scene: show a default area around the origin.
    if (myView->View()->MinMaxValues().IsVoid()) myView->SetSize(400.0);
    myView->ZFitAll();
    if (!myHoldRedraw) myView->Redraw();
}

void Viewer::fitBox(const Bnd_Box& box) {
    DLOG_SLOW("Viewer::fitBox");
    if (box.IsVoid()) return;
    Bnd_Box framed = box;
    // A point or a flat box cannot be framed as is: give it some extent.
    double x0, y0, z0, x1, y1, z1;
    framed.Get(x0, y0, z0, x1, y1, z1);
    const double size = std::max({x1 - x0, y1 - y0, z1 - z0});
    if (size < 1e-6) framed.Enlarge(10.0);
    myView->FitAll(framed, 0.1, false);
    myView->ZFitAll();
    if (!myHoldRedraw) myView->Redraw();
}

void Viewer::moveCamera(double rightPixels, double zoomFactor, double orbitAngle,
                        double pitchAngle, double rollAngle, const gp_Pnt& orbitCenter,
                        const std::optional<QPoint>& zoomAnchor) {
    DLOG_SLOW("Viewer::moveCamera");
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    if (rightPixels != 0) {
        Standard_Integer w = 0, h = 0;
        myView->Window()->Size(w, h);
        const double unitsPerPixel = cam->Scale() / std::max(1, h);  // orthographic view height
        const gp_Vec right = gp_Vec(cam->Direction()).Crossed(gp_Vec(cam->Up()));
        const gp_Vec move = right.Normalized() * (rightPixels * unitsPerPixel);
        cam->SetEyeAndCenter(cam->Eye().Translated(move), cam->Center().Translated(move));
    }
    if (zoomFactor != 1.0) {
        if (zoomAnchor) {
            // The point under the anchor stays under it: compare its position
            // before and after the zoom, and shift the camera by the difference.
            const QPoint p = toPixels(*zoomAnchor);
            Standard_Real x0, y0, z0, x1, y1, z1;
            myView->Convert(p.x(), p.y(), x0, y0, z0);
            cam->SetScale(cam->Scale() / zoomFactor);
            myView->Convert(p.x(), p.y(), x1, y1, z1);
            const gp_Vec shift(x0 - x1, y0 - y1, z0 - z1);
            cam->SetEyeAndCenter(cam->Eye().Translated(shift), cam->Center().Translated(shift));
        } else {
            cam->SetScale(cam->Scale() / zoomFactor);
        }
    }
    if (orbitAngle != 0) {
        gp_Trsf rotation;
        // The scene turns the opposite way to the camera.
        rotation.SetRotation(gp_Ax1(orbitCenter, cam->Up()), orbitAngle);
        cam->Transform(rotation);
    }
    if (pitchAngle != 0) {
        // Around the screen's horizontal axis (direction x up): a negative
        // angle tilts the view direction down, i.e. the camera goes up.
        const gp_Dir right = cam->Direction().Crossed(cam->Up());
        gp_Trsf rotation;
        rotation.SetRotation(gp_Ax1(orbitCenter, right), -pitchAngle);
        cam->Transform(rotation);
    }
    if (rollAngle != 0) {
        // Around the viewing axis: seen from the camera, a positive angle turns
        // its up vector clockwise.
        gp_Trsf rotation;
        rotation.SetRotation(gp_Ax1(orbitCenter, cam->Direction()), rollAngle);
        cam->Transform(rotation);
    }
    myView->ZFitAll();
    myView->Redraw();
}

/// The user's rotation center is forgotten once it is out of the view.
void Viewer::dropCenterOutOfView() {
    DLOG_SLOW("Viewer::dropCenterOutOfView");
    if (!myUserCenter) return;
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    const QPoint at = pixelOf(*myUserCenter);
    if (at.x() < 0 || at.y() < 0 || at.x() >= w || at.y() >= h) resetRotationCenter();
}

void Viewer::beginRotation(const QPoint& pixels, bool inPlane) {
    DLOG_SLOW("Viewer::beginRotation");
    dropCenterOutOfView();
    myRotInPlane = inPlane;
    myRotLast = pixels;
    // Around the point under the cursor / under the view's center (the nearest
    // object hit there), when that mode is on and there is one.
    std::optional<gp_Pnt> picked;
    if (!myUserCenter && myCenterMode != CenterMode::Auto) {
        Standard_Integer w = 0, h = 0;
        myView->Window()->Size(w, h);
        const QPoint at = myCenterMode == CenterMode::Cursor ? pixels : QPoint(w / 2, h / 2);
        const Handle(StdSelect_ViewerSelector3d)& selector = myContext->MainSelector();
        selector->Pick(at.x(), at.y(), myView);
        if (selector->NbPicked() > 0) picked = selector->PickedPoint(1);
    }
    myRotAroundGravity = myRotationStyle == RotationStyle::GravityPoint && !myUserCenter && !picked;
    if (myRotAroundGravity) {
        myView->StartRotation(pixels.x(), pixels.y(), inPlane ? kAlwaysInPlane : 0.0);
        return;
    }
    myRotCenter = picked ? *picked : rotationCenter();
}

/// The rotation mode: the center chosen at each rotation is Cadeos's, the point
/// under the cursor, or the one under the view's center; a center set by a click
/// (Set rotation center) overrides it until Reset or until it leaves the view.
void Viewer::setCenterMode(CenterMode mode) {
    DLOG_SLOW("Viewer::setCenterMode");
    myCenterMode = mode;  // a center set by a click stays above it
    emit rotationCenterChanged();
}

void Viewer::rotateTo(const QPoint& pixels) {
    DLOG_SLOW("Viewer::rotateTo");
    if (myRotAroundGravity) {
        myView->Rotation(pixels.x(), pixels.y());
        return;
    }
    const QPoint last = myRotLast;
    myRotLast = pixels;
    if (pixels == last) return;
    if (myRotInPlane) {
        // The scene turns in the screen plane by the angle the cursor turns
        // around the view's center (the zone is centered there too).
        Standard_Integer w = 0, h = 0;
        myView->Window()->Size(w, h);
        const double cx = w / 2.0, cy = h / 2.0;
        const double a0 = std::atan2(last.y() - cy, last.x() - cx);
        const double a1 = std::atan2(pixels.y() - cy, pixels.x() - cx);
        double da = a1 - a0;
        if (da > M_PI) da -= 2 * M_PI;
        if (da < -M_PI) da += 2 * M_PI;
        moveCamera(0, 1.0, 0, 0, -da, myRotCenter, std::nullopt);  // the scene follows the cursor
        return;
    }
    // 200 degrees for a move across the whole view (like VTK's trackball camera).
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    const double yaw = -(pixels.x() - last.x()) * (200.0 * M_PI / 180.0) / std::max(1, w);
    const double pitch = (pixels.y() - last.y()) * (200.0 * M_PI / 180.0) / std::max(1, h);
    moveCamera(0, 1.0, yaw, pitch, 0, myRotCenter, std::nullopt);
}

double Viewer::rotationZoneRadius() const {
    DLOG_SLOW("Viewer::rotationZoneRadius");
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    return myRotationZoneRatio * (w + h) / 2.0;
}

bool Viewer::inScreenPlaneRotationZone(const QPoint& position) const {
    DLOG_SLOW("Viewer::inScreenPlaneRotationZone");
    const QPoint p = toPixels(position);
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    const double dx = std::abs(p.x() - w / 2.0), dy = std::abs(p.y() - h / 2.0);
    const double r = rotationZoneRadius();
    return myRotationZoneSquare ? (dx > r || dy > r) : std::hypot(dx, dy) > r;
}

void Viewer::setRotationZoneRatio(double ratio) {
    DLOG_SLOW("Viewer::setRotationZoneRatio");
    myRotationZoneRatio = std::clamp(ratio, 0.05, 2.0);
}

void Viewer::setRotationZoneVisible(bool visible) {
    DLOG_SLOW("Viewer::setRotationZoneVisible");
    if (!myZoneCircle.IsNull()) {
        myContext->Remove(myZoneCircle, Standard_False);
        myZoneCircle.Nullify();
    }
    if (visible && myShowRotationZone) {
        // A circle or a square in screen pixels, centered on the view (2D overlay).
        const double r = rotationZoneRadius();
        TopoDS_Shape outline;
        if (myRotationZoneSquare) {
            BRepBuilderAPI_MakePolygon square(gp_Pnt(-r, -r, 0), gp_Pnt(r, -r, 0), gp_Pnt(r, r, 0),
                                              gp_Pnt(-r, r, 0), Standard_True);
            outline = square.Shape();
        } else {
            outline = BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(gp::Origin(), gp::DZ()), r)).Shape();
        }
        myZoneCircle = new AIS_Shape(outline);
        myZoneCircle->SetTransformPersistence(
            new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_CENTER));
        myZoneCircle->SetColor(Quantity_NOC_GRAY50);
        myZoneCircle->SetWidth(1.5);
        myContext->Display(myZoneCircle, AIS_WireFrame, -1, Standard_False);  // not selectable
        onlyHere(myZoneCircle);
        myContext->SetZLayer(myZoneCircle, Graphic3d_ZLayerId_TopOSD);
    }
    myView->Redraw();
}

void Viewer::startPickingRotationCenter() {
    DLOG_SLOW("Viewer::startPickingRotationCenter");
    myPickingCenter = true;
    setCursor(Qt::CrossCursor);
    emit message("Click where the rotation center goes.");
    emit rotationCenterChanged();  // the button pressed until the click
}

void Viewer::resetRotationCenter() {
    DLOG_SLOW("Viewer::resetRotationCenter");
    myPickingCenter = false;
    unsetCursor();
    myUserCenter.reset();
    showCenterMarker();
    emit rotationCenterChanged();
}

/// A thin black "+" at the user's rotation center, always on top (if wanted).
void Viewer::showCenterMarker() {
    DLOG_SLOW("Viewer::showCenterMarker");
    if (!myCenterMarker.IsNull()) {
        myContext->Remove(myCenterMarker, Standard_False);
        myCenterMarker.Nullify();
    }
    if (myUserCenter && myShowCenter) {
        Handle(AIS_Point) marker = new AIS_Point(new Geom_CartesianPoint(*myUserCenter));
        marker->SetMarker(Aspect_TOM_PLUS);
        marker->SetColor(Quantity_NOC_BLACK);
        marker->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_PLUS, Quantity_NOC_BLACK, 5.0));
        marker->SetInfiniteState(true);  // not part of "fit all" nor of the scene's center
        myContext->Display(marker, 0, -1, Standard_False);  // not selectable
        onlyHere(marker);
        myContext->SetZLayer(marker, Graphic3d_ZLayerId_Topmost);
        myCenterMarker = marker;
    }
    myView->Redraw();
}

gp_Pnt Viewer::rotationCenter() const {
    DLOG_SLOW("Viewer::rotationCenter");
    if (myUserCenter) return *myUserCenter;
    if (myRotationStyle == RotationStyle::GravityPoint) return myView->GravityPoint();
    // The center of what is displayed (infinite objects, like the origin axes,
    // left out): stable, whatever the camera does.
    const Bnd_Box box = myView->View()->MinMaxValues();
    if (box.IsVoid()) return myView->Camera()->Center();
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
}

void Viewer::setCameraLocked(bool locked) {
    DLOG_SLOW("Viewer::setCameraLocked");
    myCameraLocked = locked;
    if (locked && myMode != Mode::None && myMode != Mode::PendingClick) {
        if (myMode == Mode::Rotate) setRotationZoneVisible(false);
        myMode = Mode::None;
    }
}

namespace {
/// The orientation cube with the outline of each facet (faces, edge and corner chamfers) in wireframe: the
/// boundary of each part's triangles, drawn a hair outside the surface.
class OutlinedViewCube : public AIS_ViewCube {
protected:
    void Compute(const Handle(PrsMgr_PresentationManager)& manager, const Handle(Prs3d_Presentation)& prs,
                 const Standard_Integer mode) override {
        AIS_ViewCube::Compute(manager, prs, mode);
        if (mode != 0) return;
        std::vector<std::pair<gp_Pnt, gp_Pnt>> lines;
        for (int part = 0; part <= int(V3d_XnegYnegZneg); ++part) {
            const auto orientation = V3d_TypeOfOrientation(part);
            Standard_Integer nodes = 0, tris = 0;
            createBoxPartTriangles(Handle(Graphic3d_ArrayOfTriangles)(), nodes, tris, orientation);
            if (nodes == 0 || tris == 0) continue;
            Handle(Graphic3d_ArrayOfTriangles) array = new Graphic3d_ArrayOfTriangles(nodes, tris * 3, Graphic3d_ArrayFlags_None);
            nodes = tris = 0;
            createBoxPartTriangles(array, nodes, tris, orientation);
            // Its sides used by one triangle only: its outline.
            auto key = [](const gp_Pnt& p) {
                return std::array<long long, 3>{std::llround(p.X() * 1e4), std::llround(p.Y() * 1e4), std::llround(p.Z() * 1e4)};
            };
            std::map<std::pair<std::array<long long, 3>, std::array<long long, 3>>, std::pair<int, std::pair<gp_Pnt, gp_Pnt>>> sides;
            const bool indexed = array->EdgeNumber() > 0;
            const int count = indexed ? array->EdgeNumber() : array->VertexNumber();
            for (int t = 0; t + 2 < count; t += 3) {
                gp_Pnt v[3];
                for (int k = 0; k < 3; ++k) v[k] = array->Vertice(indexed ? array->Edge(t + k + 1) : t + k + 1);
                for (int k = 0; k < 3; ++k) {
                    auto a = key(v[k]), b = key(v[(k + 1) % 3]);
                    if (b < a) std::swap(a, b);
                    auto& side = sides[{a, b}];
                    ++side.first;
                    side.second = {v[k], v[(k + 1) % 3]};
                }
            }
            for (const auto& [k, side] : sides)
                if (side.first == 1) lines.push_back(side.second);
        }
        if (lines.empty()) return;
        Handle(Graphic3d_ArrayOfSegments) segments = new Graphic3d_ArrayOfSegments(int(lines.size()) * 2);
        for (const auto& [a, b] : lines) {  // (on the facets, which are pushed back: never hidden by them)
            segments->AddVertex(a.XYZ());
            segments->AddVertex(b.XYZ());
        }
        Handle(Graphic3d_Group) group = prs->NewGroup();
        group->SetGroupPrimitivesAspect(
            new Graphic3d_AspectLine3d(Quantity_Color(0.40, 0.42, 0.46, Quantity_TOC_RGB), Aspect_TOL_SOLID, 1.2));
        group->AddPrimitiveArray(segments);
    }
};
}  // namespace

void Viewer::setViewCube(bool on, int size) {
    if (!on) {
        if (!theViewCube.IsNull()) myContext->Remove(theViewCube, Standard_False);
        theViewCube.Nullify();
        myView->Redraw();
        return;
    }
    Handle(AIS_ViewCube) cube = Handle(AIS_ViewCube)::DownCast(theViewCube);
    if (cube.IsNull()) {
        cube = new OutlinedViewCube();
        // Soft and matte (a bright white hurt the eyes): gray-blue, no shine.
        Graphic3d_MaterialAspect matte(Graphic3d_NameOfMaterial_Plastered);
        matte.SetSpecularColor(Quantity_Color(0, 0, 0, Quantity_TOC_RGB));
        cube->SetMaterial(matte);
        // One light color for every facet; their outlines in wireframe (OutlinedViewCube) and the labels (bold) a
        // middle gray (issue 239: too dark before).
        cube->SetBoxColor(Quantity_Color(0.93, 0.95, 0.98, Quantity_TOC_RGB));
        for (const Handle(Prs3d_ShadingAspect)& style : {cube->BoxSideStyle(), cube->BoxEdgeStyle(), cube->BoxCornerStyle()})
            style->Aspect()->SetPolygonOffsets(Aspect_POM_Fill, 2.0f, 4.0f);  // (the facets behind their outlines)
        cube->SetTextColor(Quantity_Color(0.28, 0.30, 0.34, Quantity_TOC_RGB));
        cube->Attributes()->TextAspect()->Aspect()->SetTextFontAspect(Font_FA_Bold);
        cube->SetDrawAxes(Standard_False);
        // The faces named like the standard views (issue 208): front = the face seen in the front view (-X).
        cube->SetBoxSideLabel(V3d_Xneg, "FRONT");
        cube->SetBoxSideLabel(V3d_Xpos, "BACK");
        cube->SetBoxSideLabel(V3d_Yneg, "LEFT");
        cube->SetBoxSideLabel(V3d_Ypos, "RIGHT");
        cube->SetFixedAnimationLoop(Standard_False);
        cube->SetInfiniteState(Standard_True);  // (not in Fit all)
        theViewCube = cube;
    } else {
        myContext->Remove(cube, Standard_False);
    }
    // Faces, edges and corners: flat facets (chamfers), each clickable.
    cube->SetSize(size * 0.5, Standard_True);
    cube->SetBoxFacetExtension(size * 0.5 * 0.28);  // wide chamfers: edges and corners easy to click
    cube->SetBoxEdgeGap(0);
    cube->SetBoxEdgeMinSize(size * 0.06);
    cube->SetBoxCornerMinSize(size * 0.06);
    cube->SetRoundRadius(0);
    cube->SetFontHeight(std::max(8, size / 7));
    cube->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_TriedronPers, Aspect_TOTP_RIGHT_LOWER,
                                                              Graphic3d_Vec2i(int(size * 0.7), int(size * 0.7))));
    myContext->Display(cube, 0, 0, Standard_False);
    myView->Redraw();
}


QString Viewer::detectedCornerName() const {
    // The corner axes' element under the cursor (after MoveTo): "O", "OX"... "OZX"; empty: none.
    if (!myContext->HasDetected()) return {};
    const auto corner = theCornerNames.find(myContext->DetectedInteractive().get());
    if (corner == theCornerNames.end()) return {};
    if (!corner->second.isEmpty()) return corner->second;
    if (const auto owner = Handle(AIS_TrihedronOwner)::DownCast(myContext->DetectedOwner()); !owner.IsNull())
        switch (owner->DatumPart()) {  // the trihedron: which of its parts
            case Prs3d_DatumParts_Origin: return "O";
            case Prs3d_DatumParts_XAxis: case Prs3d_DatumParts_XArrow: return "OX";
            case Prs3d_DatumParts_YAxis: case Prs3d_DatumParts_YArrow: return "OY";
            case Prs3d_DatumParts_ZAxis: case Prs3d_DatumParts_ZArrow: return "OZ";
            default: break;
        }
    return {};
}

bool Viewer::alwaysHovered(const Handle(AIS_InteractiveObject)& object) const {
    return !object.IsNull() && (object == theViewCube || theCornerNames.count(object.get()));
}

namespace {
/// OpenCascade's trihedron (its parts clickable, highlighted one by one) with the former corner trihedron's labels:
/// a monospaced font 16 high, black, where V3d_Trihedron put them (Z centered above its axis).
class CornerTrihedron : public AIS_Trihedron {
public:
    explicit CornerTrihedron(const Handle(Geom_Axis2Placement)& placement) : AIS_Trihedron(placement) {
        for (Prs3d_DatumParts part : {Prs3d_DatumParts_XAxis, Prs3d_DatumParts_YAxis, Prs3d_DatumParts_ZAxis})
            SetLabel(part, "");  // (its own labels: drawn here)
    }
protected:
    void Compute(const Handle(PrsMgr_PresentationManager)& manager, const Handle(Prs3d_Presentation)& prs, const Standard_Integer mode) override {
        AIS_Trihedron::Compute(manager, prs, mode);
        Handle(Prs3d_TextAspect) text = new Prs3d_TextAspect;
        text->SetFont(Font_NOF_ASCII_MONO);
        text->SetHeight(16);
        text->SetColor(Quantity_NOC_BLACK);
        text->Aspect()->SetTextFontAspect(Font_FA_Regular);
        text->SetHorizontalJustification(Graphic3d_HTA_LEFT);
        text->SetVerticalJustification(Graphic3d_VTA_BOTTOM);
        const double scale = 40, rayon = scale / 30.0;  // (V3d_Trihedron at scale 0.1)
        const gp_Pnt points[3] = {gp_Pnt(scale + 2.0 * rayon, 0.0, -rayon), gp_Pnt(rayon, scale + 3.0 * rayon, 2.0 * rayon),
                                  gp_Pnt(-2.0 * rayon, 0.5 * rayon, scale + 3.0 * rayon)};
        const char* labels[3] = {"X", "Y", "Z"};
        Handle(Graphic3d_Group) group = prs->NewGroup();
        for (int k = 0; k < 3; ++k) Prs3d_Text::Draw(group, text, TCollection_ExtendedString(labels[k]), points[k]);
    }
};
}  // namespace

void Viewer::setCornerAxes(bool on) {
    for (const auto& o : theCornerObjects) myContext->Remove(o, Standard_False);
    theCornerObjects.clear();
    theCornerNames.clear();
    if (!on) {
        myView->Redraw();
        return;
    }
    // The trihedron as it was (OpenCascade's: shaded axes with arrows, a ball at the origin, X / Y / Z), in the lower
    // left corner, its origin and axes clickable; the base planes as black squares (a corner at O) in wireframe.
    const Handle(Graphic3d_TransformPers) corner =
        new Graphic3d_TransformPers(Graphic3d_TMF_TriedronPers, Aspect_TOTP_LEFT_LOWER, Graphic3d_Vec2i(50, 50));
    // The proportions of the former one (V3d_Trihedron at scale 0.1: length 40, tube radius 2 over 30, cone radius 4
    // and length 10, a white ball of radius 4 at the origin, 50 pixels from the corner).
    const double size = 40;
    Handle(AIS_Trihedron) trihedron = new CornerTrihedron(new Geom_Axis2Placement(gp::XOY()));
    trihedron->SetDatumDisplayMode(Prs3d_DM_Shaded);
    trihedron->SetDrawArrows(Standard_True);
    // (Each setting on its own: OpenCascade refuses some before the trihedron is drawn.)
    auto attempt = [](const std::function<void()>& f) {
        try {
            f();
        } catch (const Standard_Failure&) {
        }
    };
    trihedron->SetTransformPersistence(corner);
    trihedron->SetZLayer(Graphic3d_ZLayerId_Topmost);
    trihedron->SetInfiniteState(Standard_True);  // (not in Fit all)
    myContext->Display(trihedron, 0, AIS_TrihedronSelectionMode_Axes, Standard_False);  // (its only display mode)
    myContext->Activate(trihedron, AIS_TrihedronSelectionMode_Origin);
    // (Settings that update its selection: only once displayed.)
    attempt([&] { trihedron->SetSize(size); });
    attempt([&] {
        const Handle(Prs3d_DatumAspect) aspect = trihedron->Attributes()->DatumAspect();
        aspect->SetAttribute(Prs3d_DatumAttribute_ShadingTubeRadiusPercent, 0.05);
        aspect->SetAttribute(Prs3d_DatumAttribute_ShadingConeRadiusPercent, 0.10);
        aspect->SetAttribute(Prs3d_DatumAttribute_ShadingConeLengthPercent, 0.25);
        aspect->SetAttribute(Prs3d_DatumAttribute_ShadingOriginRadiusPercent, 0.10);
    });
    // The former material: no shine (specular black), its own colors, no environment map; pure red, green, blue, a
    // white ball.
    attempt([&] {
        Graphic3d_MaterialAspect matte;
        matte.SetSpecularColor(Quantity_NOC_BLACK);
        matte.SetMaterialType(Graphic3d_MATERIAL_ASPECT);
        const Handle(Prs3d_DatumAspect) aspect = trihedron->Attributes()->DatumAspect();
        const std::pair<Prs3d_DatumParts, Quantity_Color> parts[] = {
            {Prs3d_DatumParts_Origin, Quantity_NOC_WHITE},
            {Prs3d_DatumParts_XAxis, Quantity_NOC_RED}, {Prs3d_DatumParts_XArrow, Quantity_NOC_RED},
            {Prs3d_DatumParts_YAxis, Quantity_NOC_GREEN}, {Prs3d_DatumParts_YArrow, Quantity_NOC_GREEN},
            {Prs3d_DatumParts_ZAxis, Quantity_NOC_BLUE}, {Prs3d_DatumParts_ZArrow, Quantity_NOC_BLUE}};
        for (const auto& [part, color] : parts) {
            const Handle(Prs3d_ShadingAspect)& shading = aspect->ShadingAspect(part);
            if (shading.IsNull()) continue;
            shading->SetMaterial(matte);
            shading->SetColor(color);
            shading->Aspect()->SetTextureMapOn();
            shading->Aspect()->SetInteriorStyle(Aspect_IS_SOLID);
        }
    });
    myContext->Redisplay(trihedron, Standard_False);
    theCornerObjects.push_back(trihedron);
    theCornerNames[trihedron.get()] = "";  // (its part: the owner's datum part)
    const double square = 18;  // (below the arrow heads, which start at 30)
    const std::tuple<const char*, gp_Dir, gp_Dir> planes[] = {
        {"OXY", gp::DX(), gp::DY()}, {"OYZ", gp::DY(), gp::DZ()}, {"OZX", gp::DZ(), gp::DX()}};
    for (const auto& [name, u, v] : planes) {
        const gp_Pnt o = gp::Origin();
        BRepBuilderAPI_MakePolygon outline(o, o.Translated(gp_Vec(u) * square), o.Translated(gp_Vec(u) * square + gp_Vec(v) * square),
                                           o.Translated(gp_Vec(v) * square), true);
        Handle(AIS_Shape) prs = new AIS_Shape(outline.Wire());
        prs->SetColor(Quantity_NOC_BLACK);
        prs->SetWidth(1.0);
        prs->SetTransformPersistence(corner);
        prs->SetZLayer(Graphic3d_ZLayerId_Topmost);
        prs->SetInfiniteState(Standard_True);
        theCornerObjects.push_back(prs);
        theCornerNames[prs.get()] = name;
        myContext->Display(prs, AIS_WireFrame, 0, Standard_False);
    }
    myView->Redraw();
}

bool Viewer::clickedViewCube() {
    if (theViewCube.IsNull() || !myContext->HasDetected()) return false;
    const Handle(AIS_ViewCubeOwner) owner = Handle(AIS_ViewCubeOwner)::DownCast(myContext->DetectedOwner());
    if (owner.IsNull()) return false;
    // That facet looked at like Look at face: the smallest turn (the up: the world axis nearest to the present one,
    // never the labels' way up), the zoom and the target kept.
    lookAt(V3d::GetProjAxis(owner->MainOrientation()));
    return true;
}

void Viewer::dropViewCubeSelection() {
    if (theViewCube.IsNull()) return;
    std::vector<Handle(SelectMgr_EntityOwner)> cubeOwners;
    for (myContext->InitSelected(); myContext->MoreSelected(); myContext->NextSelected())
        if (myContext->SelectedInteractive() == theViewCube) cubeOwners.push_back(myContext->SelectedOwner());
    for (const auto& owner : cubeOwners) myContext->AddOrRemoveSelected(owner, Standard_False);
}

void Viewer::setStandardView(V3d_TypeOfOrientation orientation) {
    DLOG_SLOW("Viewer::setStandardView");
    myView->SetProj(orientation);
    fitAll();
}

void Viewer::setBackground(const Quantity_Color& top, const Quantity_Color& bottom) {
    DLOG_SLOW("Viewer::setBackground");
    myView->SetBgGradientColors(top, bottom, Aspect_GradientFillMethod_Vertical, false);
    myView->Redraw();
}

/// What the view shows, as an image of its size (physical pixels): without the
/// axes trihedron, on a white or a transparent background if asked (transparent:
/// drawn on black and on white, the alpha from the difference).
QImage Viewer::image(bool trihedron, ImageBackground background, bool cube) const {
    // Without the orientation cube (issue 229): erased meanwhile.
    const bool hideCube = !cube && !theViewCube.IsNull() && myContext->IsDisplayed(theViewCube);
    if (hideCube) myContext->Erase(theViewCube, Standard_False);
    const auto showCube = qScopeGuard([this, hideCube] {
        if (!hideCube) return;
        myContext->Display(theViewCube, 0, 0, Standard_False);
        myView->Redraw();
    });
    if (trihedron && background == ImageBackground::View) {
        myView->Redraw();
        return image();
    }
    const Aspect_GradientBackground gradient = myView->GradientBackground();
    Quantity_Color top, bottom;
    gradient.Colors(top, bottom);
    const Aspect_GradientFillMethod method = gradient.BgGradientFillMethod();
    if (!trihedron)
        for (const auto& o : theCornerObjects) myContext->Erase(o, Standard_False);
    auto plain = [this](const Quantity_Color& c) {
        myView->SetBgGradientColors(c, c, Aspect_GradientFillMethod_None, false);
        myView->SetBackgroundColor(c);
        myView->Redraw();
        return image();
    };
    QImage result;
    if (background == ImageBackground::White) {
        result = plain(Quantity_NOC_WHITE);
    } else if (background == ImageBackground::Transparent) {
        const QImage onBlack = plain(Quantity_NOC_BLACK), onWhite = plain(Quantity_NOC_WHITE);
        if (!onBlack.isNull() && onBlack.size() == onWhite.size()) {
            result = QImage(onBlack.size(), QImage::Format_ARGB32);
            for (int y = 0; y < result.height(); ++y)
                for (int x = 0; x < result.width(); ++x) {
                    const QRgb b = onBlack.pixel(x, y), w = onWhite.pixel(x, y);
                    // white - black = 1 - alpha on each channel (the most transparent one).
                    const int diff = std::max({qRed(w) - qRed(b), qGreen(w) - qGreen(b), qBlue(w) - qBlue(b), 0});
                    const int alpha = 255 - std::min(diff, 255);
                    auto un = [alpha](int c) { return alpha == 0 ? 0 : std::min(255, c * 255 / alpha); };
                    result.setPixel(x, y, qRgba(un(qRed(b)), un(qGreen(b)), un(qBlue(b)), alpha));
                }
        }
    } else {
        myView->Redraw();
        result = image();
    }
    myView->SetBgGradientColors(top, bottom, method, false);
    if (!trihedron)
        for (const auto& o : theCornerObjects)
            myContext->Display(o, o->DisplayMode(), theCornerNames.count(o.get()) ? 0 : -1, Standard_False);
    myView->Redraw();
    return result;
}

QImage Viewer::image() const {
    return image(0);
}

QImage Viewer::image(int width) const {
    DLOG_SLOW("Viewer::image");
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    if (width > 0 && w > 0) {  // rendered at that size (off screen), not stretched
        h = std::max(1, int(std::lround(double(h) * width / w)));
        w = width;
    }
    Image_PixMap pix;
    if (w <= 0 || h <= 0 || !myView->ToPixMap(pix, w, h, Graphic3d_BT_RGB)) return QImage();
    QImage im(int(pix.Width()), int(pix.Height()), QImage::Format_RGB32);
    for (int y = 0; y < im.height(); ++y)
        for (int x = 0; x < im.width(); ++x) {
            const Quantity_ColorRGBA c = pix.PixelColor(x, y);
            const Quantity_Color& rgb = c.GetRGB();
            im.setPixel(x, y,  // rows counted from the top, whatever the memory order
                        qRgb(int(std::lround(rgb.Red() * 255)), int(std::lround(rgb.Green() * 255)),
                             int(std::lround(rgb.Blue() * 255))));
        }
    return im;
}

/// The view turned by 90 degrees about its axis: the scene turns clockwise or
/// counterclockwise on the screen.
void Viewer::turnView(bool clockwise) {
    DLOG_SLOW("Viewer::turnView");
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    gp_Dir up = cam->Up();
    // Turning the up direction about the viewing direction (away from the
    // viewer) turns it clockwise on the screen: the scene turns the other way.
    up.Rotate(gp_Ax1(gp::Origin(), cam->Direction()), clockwise ? -M_PI / 2 : M_PI / 2);
    cam->SetUp(up);
    myView->Redraw();
}

/// The view turned about its viewing axis (like a mouse rotation far from the center) so that Z points straight up
/// on the screen; false when looking along Z (no such turn).
bool Viewer::makeZVertical() {
    DLOG_SLOW("Viewer::makeZVertical");
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    const gp_Vec dir(cam->Direction());
    const gp_Vec z = gp_Vec(gp::DZ()) - dir * gp_Vec(gp::DZ()).Dot(dir);  // Z seen on the screen
    if (z.Magnitude() < 1e-6) return false;
    const gp_Dir up(z);
    smoothly([this, up] { myView->Camera()->SetUp(up); });
    return true;
}

void Viewer::lookAt(const gp_Dir& normal, const std::vector<gp_Dir>& ups, bool exactUp) {
    DLOG_SLOW("Viewer::lookAt");
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    const gp_Dir dir0 = cam->Direction(), up0 = cam->Up();
    const gp_Dir dir1 = normal.Reversed();  // looking at the face from the side its normal points to
    // The up: the world axis, projected on the plane facing the camera, nearest to the present up.
    gp_Vec upNow = gp_Vec(up0) - gp_Vec(dir1) * gp_Vec(up0).Dot(gp_Vec(dir1));
    if (upNow.Magnitude() < 1e-9) upNow = gp_Vec(dir0) - gp_Vec(dir1) * gp_Vec(dir0).Dot(gp_Vec(dir1));
    gp_Dir up1 = gp::DZ();
    double best = -2;
    const std::vector<gp_Dir> axes = ups.empty() ? std::vector<gp_Dir>{gp::DX(), gp::DY(), gp::DZ()} : ups;
    if (exactUp && !ups.empty()) {  // that one, no choice
        const gp_Vec v = gp_Vec(ups.front()) - gp_Vec(dir1) * gp_Vec(ups.front()).Dot(gp_Vec(dir1));
        if (v.Magnitude() > 1e-6) {
            up1 = gp_Dir(v);
            best = 2;
        }
    }
    for (const gp_Dir& axis : axes)
        for (double sign : {1.0, -1.0}) {
            if (best >= 2) break;
            const gp_Vec v = gp_Vec(axis) * sign - gp_Vec(dir1) * (gp_Vec(axis) * sign).Dot(gp_Vec(dir1));
            if (v.Magnitude() < 1e-6) continue;  // along the viewing direction
            const double dot = upNow.Magnitude() < 1e-9 ? 0 : gp_Dir(v).Dot(gp_Dir(upNow));
            if (dot > best) {
                best = dot;
                up1 = gp_Dir(v);
            }
        }
    // The rotation taking the present frame (direction, up) to the new one, then slerped.
    auto frame = [](const gp_Dir& d, const gp_Dir& u) {
        const gp_Dir side = d.Crossed(u);
        return gp_Mat(d.X(), u.X(), side.X(), d.Y(), u.Y(), side.Y(), d.Z(), u.Z(), side.Z());
    };
    const gp_Mat turn = frame(dir1, up1) * frame(dir0, up0).Transposed();
    gp_Quaternion target;
    target.SetMatrix(turn);
    const gp_Pnt pivot = rotationCenter();
    const gp_Pnt eye0 = cam->Eye(), center0 = cam->Center();
    auto apply = [this, pivot, eye0, center0, up0](const gp_Quaternion& q) {
        const Handle(Graphic3d_Camera)& c = myView->Camera();
        auto turned = [&](const gp_Pnt& p) { return pivot.Translated(q.Multiply(gp_Vec(pivot, p))); };
        c->SetEyeAndCenter(turned(eye0), turned(center0));
        c->SetUp(gp_Dir(q.Multiply(gp_Vec(up0))));
        myView->Redraw();
    };
    animateCamera([apply, target](double eased) {
        gp_Quaternion q;
        gp_QuaternionSLerp(gp_Quaternion(), target).Interpolate(eased, q);
        apply(q);
    });
}

void Viewer::animateCamera(const std::function<void(double)>& step) {
    if (!myLookTimer) {
        myLookTimer = new QTimer(this);
        myLookTimer->setInterval(15);
    }
    myLookTimer->stop();
    myLookTimer->disconnect();
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    connect(myLookTimer, &QTimer::timeout, this, [this, step, clock] {
        const double t = std::min(1.0, clock->elapsed() / 300.0);
        step(t * t * (3 - 2 * t));  // smooth start and end
        if (t >= 1.0) myLookTimer->stop();
    });
    myLookTimer->start();
}

void Viewer::smoothly(const std::function<void()>& change) {
    DLOG_SLOW("Viewer::smoothly");
    if (myLookTimer) myLookTimer->stop();  // (a move under way: from where it is now)
    const Handle(Graphic3d_Camera) from = new Graphic3d_Camera(myView->Camera());
    // The change computed without being drawn, then the camera put back and moved there.
    const bool immediate = myView->SetImmediateUpdate(Standard_False);
    myHoldRedraw = true;
    change();
    myHoldRedraw = false;
    myView->SetImmediateUpdate(immediate);
    const Handle(Graphic3d_Camera) to = new Graphic3d_Camera(myView->Camera());
    myView->Camera()->Copy(from);
    animateCamera([this, from, to](double eased) {
        Handle(Graphic3d_Camera) now = new Graphic3d_Camera();
        Graphic3d_Camera::Interpolate(from, to, eased, now);
        myView->Camera()->Copy(eased >= 1 ? to : now);  // (the end exactly: the camera history knows it)
        myView->ZFitAll();
        myView->Redraw();
    });
}

void Viewer::setAntialiasing(bool on) {
    if (myView.IsNull()) return;
    myView->ChangeRenderingParams().NbMsaaSamples = on ? 4 : 0;
    myView->Redraw();
}

void Viewer::setZebra(bool on, int bands) {
    if (myView.IsNull()) return;
    myZebra = on;
    if (!on) {
        myView->SetTextureEnv(Handle(Graphic3d_TextureEnv)());
        myView->Redraw();
        return;
    }
    // A sphere map of horizontal bands: every shaded face reflects them.
    const int size = 512;
    Handle(Image_PixMap) image = new Image_PixMap;
    image->InitZero(Image_Format_RGB, size, size);
    const int band = std::max(1, size / std::max(2, 2 * bands));
    for (int y = 0; y < size; ++y) {
        const bool dark = (y / band) % 2 == 0;
        const Standard_Byte v = dark ? 20 : 250;
        for (int x = 0; x < size; ++x) {
            Standard_Byte* px = image->ChangeRawValue(y, x);
            px[0] = px[1] = px[2] = v;
        }
    }
    Handle(Graphic3d_TextureEnv) env = new Graphic3d_TextureEnv(image);
    // Not on what is drawn over everything (the orientation cube, the trihedron, overlays): only the objects.
    for (Graphic3d_ZLayerId layer : {Graphic3d_ZLayerId_Topmost, Graphic3d_ZLayerId_TopOSD, Graphic3d_ZLayerId_BotOSD}) {
        Graphic3d_ZLayerSettings settings = myView->Viewer()->ZLayerSettings(layer);
        if (settings.UseEnvironmentTexture()) {
            settings.SetEnvironmentTexture(false);
            myView->Viewer()->SetZLayerSettings(layer, settings);
        }
    }
    myView->SetTextureEnv(env);
    myView->Redraw();
}

bool Viewer::antialiasing() const {
    return !myView.IsNull() && myView->RenderingParams().NbMsaaSamples > 0;
}

void Viewer::noteHovered() {
    Handle(AIS_InteractiveObject) now = myContext->HasDetected() ? myContext->DetectedInteractive() : nullptr;
    if (now == theViewCube) now.Nullify();
    if (now == myHovered) return;
    myHovered = now;
    emit hoveredChanged(now);
}

void Viewer::setHoverEnabled(bool enabled) {
    DLOG_SLOW("Viewer::setHoverEnabled");
    myHoverEnabled = enabled;
    if (!enabled) myContext->ClearDetected(Standard_True);  // remove current hover highlight
}

namespace {
QJsonArray toArray(const gp_XYZ& v) {
    return QJsonArray{v.X(), v.Y(), v.Z()};
}
bool fromArray(const QJsonValue& value, gp_XYZ& v) {
    const QJsonArray a = value.toArray();
    if (a.size() != 3) return false;
    v.SetCoord(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
    return true;
}
}  // namespace

QJsonObject Viewer::cameraState() const {
    DLOG_SLOW("Viewer::cameraState");
    const Handle(Graphic3d_Camera)& cam = myView->Camera();
    QJsonObject s;
    s["eye"] = toArray(cam->Eye().XYZ());
    s["center"] = toArray(cam->Center().XYZ());
    s["up"] = toArray(cam->Up().XYZ());
    s["scale"] = cam->Scale();
    s["projection"] = cam->IsOrthographic() ? "orthographic" : "perspective";
    return s;
}

void Viewer::setFrozen(bool frozen) {
    if (myView.IsNull() || myView->View().IsNull()) return;
    const Handle(Graphic3d_CView)& view = myView->View();
    if (frozen == !view->IsActive()) return;
    if (frozen) {
        view->Deactivate();
        return;
    }
    view->Activate();
    myView->Redraw();
}

std::array<double, 10> Viewer::setCameraState(const QJsonObject& s, bool smooth) {
    DLOG_SLOW("Viewer::setCameraState");
    gp_XYZ eye, center, up;
    if (!fromArray(s["eye"], eye) || !fromArray(s["center"], center) || !fromArray(s["up"], up) ||
        s["scale"].toDouble() <= 0 || (eye - center).Modulus() < 1e-12 || up.Modulus() < 1e-12)
        return cameraKey();
    std::array<double, 10> key{};
    auto apply = [&] {
        const Handle(Graphic3d_Camera)& cam = myView->Camera();
        cam->SetProjectionType(s["projection"].toString() == "perspective"
                                   ? Graphic3d_Camera::Projection_Perspective
                                   : Graphic3d_Camera::Projection_Orthographic);
        cam->SetEyeAndCenter(gp_Pnt(eye), gp_Pnt(center));
        cam->SetUp(gp_Dir(up));
        cam->SetScale(s["scale"].toDouble());
        key = cameraKey();
    };
    if (smooth) {  // (issue 237: saved cameras, camera history)
        smoothly(apply);
        return key;
    }
    if (myLookTimer) myLookTimer->stop();
    apply();
    myView->ZFitAll();
    myView->Redraw();
    return key;
}

gp_Lin Viewer::rayAt(const QPoint& pixel) const {
    DLOG_SLOW("Viewer::rayAt");
    Standard_Real x, y, z, dx, dy, dz;
    myView->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, dx, dy, dz);
    return gp_Lin(gp_Pnt(x, y, z), gp_Dir(dx, dy, dz));
}

QPoint Viewer::pixelOf(const gp_Pnt& point) const {
    DLOG_SLOW("Viewer::pixelOf");
    Standard_Integer x = 0, y = 0;
    myView->Convert(point.X(), point.Y(), point.Z(), x, y);
    return QPoint(x, y);
}

std::array<double, 10> Viewer::cameraKey() const {
    DLOG_SLOW("Viewer::cameraKey");
    const Handle(Graphic3d_Camera)& c = myView->Camera();
    const gp_Pnt e = c->Eye(), m = c->Center();
    const gp_Dir u = c->Up();
    return {e.X(), e.Y(), e.Z(), m.X(), m.Y(), m.Z(), u.X(), u.Y(), u.Z(), c->Scale()};
}

void Viewer::copyCameraFrom(const Viewer& other) {
    DLOG_SLOW("Viewer::copyCameraFrom");
    const Handle(Graphic3d_Camera)& from = other.myView->Camera();
    const Handle(Graphic3d_Camera)& to = myView->Camera();
    to->SetProjectionType(from->ProjectionType());
    to->SetEyeAndCenter(from->Eye(), from->Center());
    to->SetUp(from->Up());
    to->SetScale(from->Scale());
    if (from->IsOrthographic() == Standard_False) to->SetFOVy(from->FOVy());
    myView->AutoZFit();
    myView->Redraw();
}

void Viewer::paintEvent(QPaintEvent*) {
    DLOG_SLOW("Viewer::paintEvent");
    myView->Redraw();
}

void Viewer::resizeEvent(QResizeEvent*) {
    DLOG_SLOW("Viewer::resizeEvent");
    myView->MustBeResized();
    resizeLater();
}

void Viewer::showEvent(QShowEvent*) {
    DLOG_SLOW("Viewer::showEvent");
    resizeLater();
}

/// The native window's new size may not be applied by the X server yet when Qt
/// says it changed: OpenCascade would read the old one (a black view, or the
/// image small in a corner). So the size is read again a little later, and the
/// view redrawn.
void Viewer::resizeLater() {
    DLOG_SLOW("Viewer::resizeLater");
    for (int delay : {0, 50, 250})
        QTimer::singleShot(delay, this, [this] {
            if (myView.IsNull()) return;
            myView->MustBeResized();
            myView->Redraw();
        });
}

// ---------------------------------------------------------------------------
// Mouse
//   Left click        : select (Shift+click: toggle)
//   Left drag         : rotate (around the viewing axis when started far from the center)
//   Middle drag       : pan            Wheel : zoom towards the cursor
//   Salome shortcuts  : Ctrl+Left = zoom, Ctrl+Middle = pan, Ctrl+Right = rotate
// ---------------------------------------------------------------------------

void Viewer::mousePressEvent(QMouseEvent* e) {
    myPressOnCube = false;
    DLOG_SLOW("Viewer::mousePressEvent");
    const QPoint p = toPixels(e->position());
    myPressPos = myLastPos = p;
    myShiftAtPress = e->modifiers() & Qt::ShiftModifier;
    const bool ctrl = e->modifiers() & Qt::ControlModifier;
    dlog::write("mouse", QString("press button %1%2%3 at %4,%5 (physical %6,%7, scale %8) probe %9 circle %10 scheme %11")
                             .arg(int(e->button()))
                             .arg(myShiftAtPress ? " +Shift" : "")
                             .arg(ctrl ? " +Ctrl" : "")
                             .arg(e->position().x()).arg(e->position().y())
                             .arg(p.x()).arg(p.y())
                             .arg(devicePixelRatioF())
                             .arg(myProbe).arg(myCircleMode).arg(int(myScheme)));

    if (mySketchMode && e->button() == Qt::LeftButton) {  // drawing: the sketch takes it (the corner axes: theirs)
        myContext->MoveTo(p.x(), p.y(), myView, Standard_False);
        const QString corner = detectedCornerName();
        if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
        if (!corner.isEmpty()) {
            emit originClicked(corner, e->modifiers() & Qt::ShiftModifier);
            return;
        }
        emit sketchClicked(p);
        return;
    }
    if (myMode == Mode::PolygonSelect) {
        if (e->button() == vertexButton()) {  // fixes the next vertex, if valid
            const QPoint& last = myPolygon.back();
            if ((p - last).manhattanLength() < 3) return;
            if (crossesChain(last, p, myPolygon)) {
                emit message("The selection polygon cannot cross itself.");
                return;
            }
            myPolygon.push_back(p);
            updateSelectionOverlay();
        }
        return;
    }
    if (myMode == Mode::BoxSelect) return;
    if (myCircleMode) {
        if (e->button() == Qt::RightButton) {  // leaves the mode
            setCircleSelection(false);
            return;
        }
        if (e->button() == Qt::LeftButton && !ctrl) {
            myMode = Mode::CirclePaint;
            myCircleScheme = myShiftAtPress ? AIS_SelectionScheme_Remove : AIS_SelectionScheme_Add;
            myCircleChanged = false;
            setOccluders(true);
            paintCircle(p);
            return;
        }
        // Middle (pan), Ctrl + buttons (zoom, pan, rotate): as usual below.
    }
    if (myPickingCenter) {
        myPickingCenter = false;
        unsetCursor();
        if (e->button() == Qt::LeftButton) {
            // A ray from the cursor: the nearest visible object hit.
            const Handle(StdSelect_ViewerSelector3d)& selector = myContext->MainSelector();
            selector->Pick(p.x(), p.y(), myView);
            if (selector->NbPicked() > 0) {
                myUserCenter = selector->PickedPoint(1);  // over the mode's center, until Reset / out of view
                showCenterMarker();
                emit message("Rotation center set.");
            } else {
                emit message("Nothing there: the rotation center is unchanged.", true);
            }
        }
        emit rotationCenterChanged();
        myMode = Mode::None;
        return;
    }
    // Ctrl + right button held: a selection polygon (issue 165); a left click fixes each vertex, releasing the
    // right button closes it; Shift too: added to the selection.
    if (!mySketchMode && e->button() == Qt::RightButton && ctrl) {
        myMode = Mode::PolygonSelect;
        myPolygon = {p};
        myContext->ClearDetected(Standard_False);
        updateSelectionOverlay();
        emit polygonSelection(true);
        return;
    }
    // Right drag rotates: a right click without drag still opens the context menu.
    if (myLeftDragSelects && e->button() == Qt::RightButton && !ctrl) {
        myMode = Mode::PendingRightClick;
        return;
    }
    // Right button (no Ctrl, right drag selects): box, or polygon with Shift.
    // Also during keyboard navigation (it does not move the camera).
    if (!myLeftDragSelects && e->button() == Qt::RightButton && !ctrl) {
        myMode = myShiftAtPress ? Mode::PolygonSelect : Mode::BoxSelect;
        myPolygon = {p};
        myContext->ClearDetected(Standard_False);
        updateSelectionOverlay();
        if (myMode == Mode::PolygonSelect) emit polygonSelection(true);
        return;
    }
    if (myCameraLocked) {  // keyboard navigation: clicks still select
        myMode = e->button() == Qt::LeftButton && !ctrl ? Mode::PendingClick : Mode::None;
        return;
    }
    switch (e->button()) {
        case Qt::LeftButton:
            // Ctrl: a zoom when dragged, a path selection when clicked.
            // (Point probe: Ctrl / Shift choose what the point goes on, a click is a click.)
            myMode = ctrl && !myProbe ? Mode::PendingCtrlClick : Mode::PendingClick;
            // On a dimension: a drag moves its label (a click still selects it).
            myDraggedDimension.Nullify();
            if (!ctrl) {
                myContext->MoveTo(p.x(), p.y(), myView, Standard_False);
                if (myContext->HasDetected())
                    myDraggedDimension = Handle(PrsDim_Dimension)::DownCast(myContext->DetectedInteractive());
                // A press on the orientation cube is a click on it, never a box or a rotation (issue 207).
                myPressOnCube = myContext->HasDetected() && alwaysHovered(myContext->DetectedInteractive());
                // That detection must not show a pre-selection when hover is off.
                if (!myHoverEnabled && !myPressOnCube) myContext->ClearDetected(Standard_False);
            }
            break;
        case Qt::MiddleButton:
            myMode = Mode::Pan;
            break;
        case Qt::RightButton:
            if (ctrl) {
                myMode = Mode::Rotate;
                beginRotation(p, inScreenPlaneRotationZone(e->position().toPoint()));
                setRotationZoneVisible(true);
            }
            break;
        default:
            break;
    }
}

void Viewer::mouseMoveEvent(QMouseEvent* e) {
    DLOG_SLOW("Viewer::mouseMoveEvent");
    const QPoint p = toPixels(e->position());
    const bool region = myMode == Mode::BoxSelect || myMode == Mode::PolygonSelect;
    if (mySketchMode && !region && !(e->buttons() & (Qt::MiddleButton | Qt::RightButton))) emit sketchMoved(p);
    if (myCameraLocked && (myMode == Mode::PendingRightClick ||
                           (myMode == Mode::PendingClick && !myLeftDragSelects))) {  // no drag-rotation while locked
        myLastPos = p;
        return;
    }
    // Right drag rotates (preference): started where the button was pressed.
    if (myMode == Mode::PendingRightClick && (p - myPressPos).manhattanLength() > kDragThreshold) {
        myMode = Mode::Rotate;
        const double r = devicePixelRatioF();
        beginRotation(myPressPos, inScreenPlaneRotationZone(QPoint(int(myPressPos.x() / r), int(myPressPos.y() / r))));
        setRotationZoneVisible(true);
    }
    // Left drag selects: a box from the press (Shift: added to the selection).
    if (myMode == Mode::PendingClick && myPressOnCube) {  // (the cube: a click whatever the cursor does)
        myLastPos = p;
        return;
    }
    if (myLeftDragSelects && myMode == Mode::PendingClick && myDraggedDimension.IsNull() &&
        (p - myPressPos).manhattanLength() > kDragThreshold) {
        myMode = Mode::BoxSelect;
        myPolygon = {myPressPos};
        myContext->ClearDetected(Standard_False);
    }

    if (myMode == Mode::PendingClick && !myDraggedDimension.IsNull() &&
        (p - myPressPos).manhattanLength() > kDragThreshold)
        myMode = Mode::DragLabel;
    if (myMode == Mode::DragLabel) {
        gp_Pnt position;
        if (labelPosition(p, position)) {
            myDraggedDimension->SetTextPosition(position);
            myContext->Redisplay(myDraggedDimension, Standard_True);
        }
        myLastPos = p;
        return;
    }
    if (myMode == Mode::PendingCtrlClick && (p - myPressPos).manhattanLength() > kDragThreshold) {
        myMode = Mode::Zoom;
        myLastPos = myPressPos;  // the zoom starts where the button was pressed
    }
    if (myMode == Mode::PendingClick &&
        (p - myPressPos).manhattanLength() > kDragThreshold) {
        // The press becomes a rotation, started at the press position.
        myMode = Mode::Rotate;
        const double r = devicePixelRatioF();
        const QPoint pressWidget(int(myPressPos.x() / r), int(myPressPos.y() / r));
        beginRotation(myPressPos, inScreenPlaneRotationZone(pressWidget));
        setRotationZoneVisible(true);
    }

    if (myMode == Mode::CirclePaint) {
        paintCircle(p);
        myLastPos = p;
        return;
    }
    switch (myMode) {
        case Mode::BoxSelect:
        case Mode::PolygonSelect:
            myLastPos = p;
            // The polygon ends when its button is released (the release may go to another widget): the right
            // button; in the sketch, Shift.
            if (myMode == Mode::PolygonSelect &&
                (mySketchMode ? !(e->modifiers() & Qt::ShiftModifier) : !(e->buttons() & Qt::RightButton)))
                finishPolygonSelection();
            else
                updateSelectionOverlay();
            return;
        case Mode::Rotate:
            rotateTo(p);
            break;
        case Mode::Pan:
            myView->Pan(p.x() - myLastPos.x(), myLastPos.y() - p.y());
            break;
        case Mode::Zoom: {
            // Down: in, up: out; sideways moves do nothing.
            const int dy = (p.y() - myLastPos.y()) * (gInvertZoom ? -1 : 1);
            if (dy != 0) {
                const double coef = 1.0 + std::abs(dy) / 100.0;
                myView->SetZoom(dy > 0 ? coef : 1.0 / coef);
            }
            break;
        }
        case Mode::None:
            if (myProbe) {
                gp_Pnt point;
                const bool found = probeAt(p, point);
                emit pointProbed(found, point);
                break;
            }
            if (myCircleMode) {
                showCircle(p);  // no hover: the circle says what would be selected
                break;
            }
            // Pre-selection on hover; the orientation cube's always (issue 230: one sees what a click turns to).
            if (myHoverEnabled) {
                myContext->MoveTo(p.x(), p.y(), myView, Standard_True);
                noteHovered();
            } else {
                const bool wasCube = myContext->HasDetected() && alwaysHovered(myContext->DetectedInteractive());
                myContext->MoveTo(p.x(), p.y(), myView, Standard_False);
                const bool onCube = myContext->HasDetected() && alwaysHovered(myContext->DetectedInteractive());
                if (!onCube) myContext->ClearDetected(Standard_False);
                if (onCube || wasCube) myContext->UpdateCurrentViewer();
            }
            break;
        case Mode::CirclePaint:
        case Mode::PendingClick:
        case Mode::PendingCtrlClick:
        case Mode::PendingRightClick:
            break;
    }
    myLastPos = p;
}

void Viewer::mouseDoubleClickEvent(QMouseEvent* e) {
    DLOG_SLOW("Viewer::mouseDoubleClickEvent");
    if (mySketchMode && e->button() == Qt::LeftButton) {
        emit sketchDoubleClicked(toPixels(e->position()));
        return;
    }
    QWidget::mouseDoubleClickEvent(e);  // a press, as before
}

void Viewer::mouseReleaseEvent(QMouseEvent* e) {
    DLOG_SLOW("Viewer::mouseReleaseEvent");
    if (mySketchMode && (myMode == Mode::BoxSelect || myMode == Mode::PolygonSelect)) {
        if (e->button() != Qt::LeftButton) return;  // the right button fixes polygon vertices
        myLastPos = toPixels(e->position());
        if (myMode == Mode::BoxSelect) finishBoxSelection();
        else finishPolygonSelection();
        return;
    }
    if (mySketchMode && e->button() == Qt::LeftButton) {
        emit sketchReleased(toPixels(e->position()));
        return;
    }
    if (myMode == Mode::CirclePaint && e->button() == Qt::LeftButton) {
        finishCircleStroke();
        return;
    }
    if (myMode == Mode::DragLabel && e->button() == Qt::LeftButton) {
        gp_Pnt position;
        if (labelPosition(toPixels(e->position()), position)) emit labelMoved(myDraggedDimension, position);
        myDraggedDimension.Nullify();
        myContext->ClearDetected(Standard_False);  // no stale hover highlight at the old place
        myContext->UpdateCurrentViewer();
        myMode = Mode::None;
        return;
    }
    if (myMode == Mode::PendingRightClick && e->button() == Qt::RightButton) {
        myMode = Mode::None;
        if (mySketchMode) emit sketchRightClicked();  // drawing: no context menu
        else if (!(myRightClickHandler && myRightClickHandler())) contextClick(myPressPos);
        return;
    }
    if (e->button() == selectButton() && myMode == Mode::BoxSelect) {
        myLastPos = toPixels(e->position());
        finishBoxSelection();
        return;
    }
    if (myMode == Mode::PolygonSelect && e->button() == (mySketchMode ? selectButton() : Qt::RightButton)) {
        myLastPos = toPixels(e->position());
        finishPolygonSelection();
        return;
    }
    if (myMode == Mode::BoxSelect || myMode == Mode::PolygonSelect) return;  // left click in a polygon
    if (myMode == Mode::PendingCtrlClick && e->button() == Qt::LeftButton) {
        myMode = Mode::None;
        myContext->MoveTo(myPressPos.x(), myPressPos.y(), myView, Standard_False);
        const Handle(SelectMgr_EntityOwner) owner = myContext->HasDetected() ? myContext->DetectedOwner()
                                                                            : Handle(SelectMgr_EntityOwner)();
        if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
        if (!owner.IsNull()) emit pathClicked(owner);
        return;
    }
    if (myMode == Mode::PendingClick && e->button() == Qt::LeftButton && myProbe) {
        myMode = Mode::None;
        gp_Pnt point;
        const bool found = probeAt(myPressPos, point, true);
        dlog::write("probe", found ? QString("click: point %1, %2, %3").arg(point.X()).arg(point.Y()).arg(point.Z())
                                   : QString("click: nothing"));
        emit pointClicked(found, point);
        return;
    }
    if (myMode == Mode::PendingClick && e->button() == Qt::LeftButton) {
        myContext->MoveTo(myPressPos.x(), myPressPos.y(), myView, Standard_False);
        myLastScheme = clickScheme();
        {
            // What the click finds (the first detected) and what else is under it.
            QStringList all;
            for (int i = 1; i <= myContext->MainSelector()->NbPicked() && i <= 6; ++i)
                all << describe(myContext->MainSelector()->Picked(i));
            dlog::write("click", QString("at %1,%2 scheme %3: detected %4; picked: %5")
                                     .arg(myPressPos.x()).arg(myPressPos.y()).arg(int(myLastScheme))
                                     .arg(myContext->HasDetected() ? describe(myContext->DetectedOwner()) : QString("nothing"))
                                     .arg(all.join(", ")));
        }
        if (myPressOnCube) {  // the orientation cube: the view turned to the facet pressed, nothing selected
            myPressOnCube = false;
            myMode = Mode::None;  // (left pending, the next move started a selection box)
            myContext->MoveTo(myPressPos.x(), myPressPos.y(), myView, Standard_False);
            const auto corner = myContext->HasDetected() ? theCornerNames.find(myContext->DetectedInteractive().get())
                                                         : theCornerNames.end();
            const QString name = detectedCornerName();
            if (!name.isEmpty()) emit originClicked(name, e->modifiers() & Qt::ShiftModifier);
            else if (corner == theCornerNames.end()) clickedViewCube();
            if (!myHoverEnabled) myContext->ClearDetected(Standard_True);
            return;
        }
        const bool hit = myContext->HasDetected();
        myContext->SelectDetected(myLastScheme);
        // Without hover, do not leave the clicked object pre-highlighted.
        if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
        myContext->UpdateCurrentViewer();
        dropViewCubeSelection();
        emit selectionChanged();
        if (!hit) emit voidClicked();
    }
    if (e->buttons() == Qt::NoButton) {
        if (myMode == Mode::Rotate) setRotationZoneVisible(false);
        myMode = Mode::None;
    }
}

void Viewer::setInvertZoom(bool on) { gInvertZoom = on; }

void Viewer::wheelEvent(QWheelEvent* e) {
    DLOG_SLOW("Viewer::wheelEvent");
    const QPoint p = toPixels(e->position());
    if (myCircleMode && !(e->modifiers() & Qt::ControlModifier)) {  // the circle's radius
        const double notches = e->angleDelta().y() / 120.0;
        myCircleRadius = std::clamp(myCircleRadius * std::pow(1.15, notches), 3.0, 5000.0);
        showCircle(p);
        return;
    }
    if (myCameraLocked) return;
    // One wheel notch = 120 -> about 20% zoom, centered on the cursor.
    const int d = int(e->angleDelta().y() / 12) * (gInvertZoom ? -1 : 1);
    if (d == 0) return;
    myView->StartZoomAtPoint(p.x(), p.y());
    myView->ZoomAtPoint(0, 0, d, d);
}

void Viewer::leaveEvent(QEvent* e) {
    DLOG_SLOW("Viewer::leaveEvent");
    if (myCircleMode && myMode != Mode::CirclePaint) {  // no circle left behind
        clearOverlay();
        myView->Redraw();
    }
    if (!myHovered.IsNull()) {
        myHovered.Nullify();
        emit hoveredChanged(myHovered);
    }
    QWidget::leaveEvent(e);
}

void Viewer::setCircleSelection(bool on) {
    DLOG_SLOW("Viewer::setCircleSelection");
    if (on == myCircleMode) return;
    if (!on && myMode == Mode::CirclePaint) finishCircleStroke();
    myCircleMode = on;
    clearOverlay();
    if (on) {
        myContext->ClearDetected(Standard_False);
        setCursor(Qt::CrossCursor);
        const QPoint cursor = mapFromGlobal(QCursor::pos());
        if (rect().contains(cursor)) showCircle(toPixels(cursor));
    } else {
        unsetCursor();
    }
    myView->Redraw();
    emit circleSelectionChanged(on);
}

namespace {
std::vector<QPoint> circlePoints(const QPoint& c, double r, int n) {
    std::vector<QPoint> points;
    for (int i = 0; i <= n; ++i) {
        const double a = 2 * M_PI * i / n;
        points.emplace_back(c.x() + int(std::lround(r * std::cos(a))), c.y() + int(std::lround(r * std::sin(a))));
    }
    return points;
}
}  // namespace

void Viewer::showCircle(const QPoint& center) {
    DLOG_SLOW("Viewer::showCircle");
    clearOverlay();
    addOverlay(circlePoints(center, myCircleRadius, 48), Quantity_NOC_WHITE, false);
    myView->Redraw();
}


void Viewer::setPointProbe(bool on, double snapPixels) {
    DLOG_SLOW("Viewer::setPointProbe");
    mySnapPixels = snapPixels;
    if (on == myProbe) return;
    myProbe = on;
    myProbeCurves.clear();
    dlog::write("probe", on ? "on" : "off");
    if (on) {
        setCursor(Qt::CrossCursor);
        myContext->ClearDetected(Standard_True);
    } else {
        unsetCursor();
    }
}

void Viewer::refreshProbe() {
    DLOG_SLOW("Viewer::refreshProbe");
    if (!myProbe || myMode != Mode::None) return;
    const QPoint cursor = mapFromGlobal(QCursor::pos());
    if (!rect().contains(cursor)) return;
    gp_Pnt point;
    const bool found = probeAt(toPixels(cursor), point);
    emit pointProbed(found, point);
}

namespace {
/// A probe candidate: a point of the model and its distance to the cursor on
/// screen (pixels) and along the cursor's ray (depth).
struct Hit {
    bool found = false;
    gp_Pnt point;
    double pixels = std::numeric_limits<double>::infinity();
    double depth = std::numeric_limits<double>::infinity();
    bool better(double px, double d) const {
        return px < pixels - 0.25 || (px <= pixels + 0.25 && d < depth);
    }
};

/// Closest point of segment a-b (screen) to c; t in [0, 1].
double closestOnSegment(const gp_XY& a, const gp_XY& b, const gp_XY& c, double& t) {
    const gp_XY ab = b - a;
    const double len2 = ab.SquareModulus();
    t = len2 > 0 ? std::clamp((c - a).Dot(ab) / len2, 0.0, 1.0) : 0.0;
    return (a + ab * t - c).Modulus();
}
}  // namespace

/// The point New point "On click" would make under the cursor (see the header):
/// computed on the display meshes of the objects near the cursor, without
/// touching the selection (modes, tolerance). Keys: none = faces (the face
/// under the cursor, or the face point nearest to it within the snap distance),
/// Shift = edges, Ctrl = vertices (the visible one nearest on screen).
/// The probed point; nothing under the cursor (nor near it): the point of the
/// plane through the rotation center facing the camera.
bool Viewer::probeAt(const QPoint& pixel, gp_Pnt& point, bool verbose) {
    DLOG_SLOW("Viewer::probeAt");
    if (probeModelAt(pixel, point, verbose)) return true;
    Standard_Real ox, oy, oz, dx, dy, dz;
    myView->ConvertWithProj(pixel.x(), pixel.y(), ox, oy, oz, dx, dy, dz);
    const gp_Vec d(dx, dy, dz);
    const gp_Vec n(myView->Camera()->Direction());
    const double along = d.Dot(n);
    if (std::abs(along) < 1e-12) return false;
    const gp_Pnt o(ox, oy, oz);
    point = o.Translated(d * (gp_Vec(o, rotationCenter()).Dot(n) / along));
    if (verbose) dlog::write("probe", "nothing near the cursor: the plane through the rotation center");
    return true;
}

bool Viewer::probeModelAt(const QPoint& pixel, gp_Pnt& point, bool verbose) {
    DLOG_SLOW("Viewer::probeModelAt");
    const Qt::KeyboardModifiers keys = QGuiApplication::queryKeyboardModifiers();
    const bool ctrl = keys & Qt::ControlModifier, shift = keys & Qt::ShiftModifier;
    // Shift: edges; Ctrl: vertices (both: vertices); none: faces.
    const TopAbs_ShapeEnum target = myProbeTarget >= 0 ? TopAbs_ShapeEnum(myProbeTarget)
                                    : ctrl ? TopAbs_VERTEX : shift ? TopAbs_EDGE : TopAbs_FACE;
    const Handle(Graphic3d_Camera)& camera = myView->Camera();
    Standard_Integer width = 0, height = 0;
    myView->Window()->Size(width, height);
    const gp_XY cursor(pixel.x(), pixel.y());
    auto toScreen = [&](const gp_Pnt& p, double& depth) {
        const gp_Pnt ndc = camera->Project(p);
        depth = ndc.Z();
        return gp_XY((ndc.X() + 1) / 2 * width, (1 - ndc.Y()) / 2 * height);
    };
    Standard_Real ox, oy, oz, dx, dy, dz;
    myView->ConvertWithProj(pixel.x(), pixel.y(), ox, oy, oz, dx, dy, dz);
    const gp_Pnt origin(ox, oy, oz);
    const gp_Vec ray(dx, dy, dz);
    const double snap = mySnapPixels;

    // The objects near the cursor: shown, selectable, their box on screen
    // within the snap distance (previews and decorations are not).
    mySnapObject.Nullify();
    mySnapShape.Nullify();
    struct Near {
        TopoDS_Shape shape;
        gp_Trsf trsf;
        int look;
        Handle(AIS_InteractiveObject) object;
    };
    std::vector<Near> near;
    AIS_ListOfInteractive shown;
    myContext->DisplayedObjects(shown);
    for (const Handle(AIS_InteractiveObject)& obj : shown) {
        const auto part = Handle(PartPresentation)::DownCast(obj);
        if (part.IsNull() || !visibleHere(obj)) continue;
        if (std::find(myProbeExcluded.begin(), myProbeExcluded.end(), obj.get()) != myProbeExcluded.end()) continue;
        TColStd_ListOfInteger modes;
        myContext->ActivatedModes(obj, modes);
        if (modes.IsEmpty()) continue;  // not selectable (or a preview)
        const gp_Trsf trsf = obj->Transformation();
        Bnd_Box box;
        BRepBndLib::Add(part->Shape(), box);
        if (box.IsVoid()) continue;
        box = box.Transformed(trsf);
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        double minX = 1e300, minY = 1e300, maxX = -1e300, maxY = -1e300, d;
        for (int k = 0; k < 8; ++k) {
            const gp_XY s = toScreen(gp_Pnt(k & 1 ? x1 : x0, k & 2 ? y1 : y0, k & 4 ? z1 : z0), d);
            minX = std::min(minX, s.X());
            maxX = std::max(maxX, s.X());
            minY = std::min(minY, s.Y());
            maxY = std::max(maxY, s.Y());
        }
        if (cursor.X() < minX - snap || cursor.X() > maxX + snap || cursor.Y() < minY - snap ||
            cursor.Y() > maxY + snap)
            continue;
        const int look = myProbeLook ? myProbeLook(obj, myId) : kLookFaces | kLookOpaque;
        near.push_back({part->Shape(), trsf, look, obj});
    }

    // The faces shown: the nearest one hit by the ray (brought to front first), and
    // the face point nearest to the cursor on screen; only opaque faces of objects
    // not in front hide what is behind them (`rayHit`): through wireframes,
    // transparent faces, and to what is brought to front, the probe goes on.
    double rayHit = std::numeric_limits<double>::infinity();  // the nearest hiding face, along the ray
    double faceRay = std::numeric_limits<double>::infinity();  // the face point taken
    bool faceRayFront = false;
    gp_Pnt rayPoint;
    Hit faceHit;
    Handle(AIS_InteractiveObject) rayObject, hitObject, bestObject;  // where each point comes from
    TopoDS_Shape rayFace, hitFace, bestShape;
    for (const auto& [shape, trsf, look, object] : near) {
        if (!(look & kLookFaces)) continue;  // wireframe: no face to take or to hide
        const bool front = look & kLookFront, hides = (look & kLookOpaque) && !front;
        for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(ex.Current()), loc);
            if (tri.IsNull()) continue;
            const gp_Trsf t = trsf * loc.Transformation();
            const int n = tri->NbNodes();
            std::vector<gp_Pnt> nodes(n + 1);
            std::vector<gp_XY> screen(n + 1);
            std::vector<double> depth(n + 1);
            for (int k = 1; k <= n; ++k) {
                nodes[k] = tri->Node(k).Transformed(t);
                screen[k] = toScreen(nodes[k], depth[k]);
            }
            for (int k = 1; k <= tri->NbTriangles(); ++k) {
                int a, b, c;
                tri->Triangle(k).Get(a, b, c);
                // Ray / triangle (Moller-Trumbore).
                const gp_Vec e1(nodes[a], nodes[b]), e2(nodes[a], nodes[c]);
                const gp_Vec pv = ray.Crossed(e2);
                const double det = e1.Dot(pv);
                if (std::abs(det) > 1e-30) {
                    const gp_Vec tv(nodes[a], origin);
                    const double u = tv.Dot(pv) / det;
                    const gp_Vec qv = tv.Crossed(e1);
                    const double v = ray.Dot(qv) / det;
                    if (u >= 0 && v >= 0 && u + v <= 1) {
                        const double along = e2.Dot(qv) / det;
                        if (hides && along < rayHit) rayHit = along;
                        // The face taken: in front first, then the nearest.
                        if ((front && !faceRayFront) || (front == faceRayFront && along < faceRay)) {
                            faceRay = along;
                            faceRayFront = front;
                            rayPoint = origin.Translated(ray * along);
                            rayObject = object;
                            rayFace = ex.Current();
                        }
                    }
                }
                if (target != TopAbs_FACE || std::isfinite(faceRay)) continue;
                // In the void: the nearest point of the triangle's outline on screen.
                const int idx[3] = {a, b, c};
                for (int e = 0; e < 3; ++e) {
                    const int i0 = idx[e], i1 = idx[(e + 1) % 3];
                    double tt;
                    const double px = closestOnSegment(screen[i0], screen[i1], cursor, tt);
                    if (px > snap) continue;
                    const double d = depth[i0] + (depth[i1] - depth[i0]) * tt;
                    if (faceHit.better(px, d)) {
                        faceHit.found = true;
                        faceHit.pixels = px;
                        faceHit.depth = d;
                        faceHit.point = nodes[i0].Translated(gp_Vec(nodes[i0], nodes[i1]) * tt);
                        hitObject = object;
                        hitFace = ex.Current();
                    }
                }
            }
        }
    }
    auto hidden = [&](const gp_Pnt& p, int look) {  // behind an opaque face hit by the ray
        if ((look & kLookFront) || !std::isfinite(rayHit)) return false;
        const double tolerance = myView->Convert(3);
        return gp_Vec(origin, p).Dot(ray) > rayHit + tolerance;
    };

    Hit best;
    if (target == TopAbs_FACE) {
        if (std::isfinite(faceRay)) {
            best.found = true;
            best.point = rayPoint;
            best.pixels = 0;
            bestObject = rayObject;
            bestShape = rayFace;
        } else {
            best = faceHit;
            bestObject = hitObject;
            bestShape = hitFace;
        }
    } else if (target == TopAbs_VERTEX) {
        for (const auto& [shape, trsf, look, object] : near) {
            TopTools_IndexedMapOfShape vertices;
            TopExp::MapShapes(shape, TopAbs_VERTEX, vertices);
            for (int k = 1; k <= vertices.Extent(); ++k) {
                const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(vertices(k))).Transformed(trsf);
                double d;
                const double px = (toScreen(p, d) - cursor).Modulus();
                if (px > snap || hidden(p, look) || !best.better(px, d)) continue;
                best.found = true;
                best.point = p;
                best.pixels = px;
                best.depth = d;
                bestObject = object;
                bestShape = vertices(k);
            }
        }
    } else {  // edges: their polylines on screen, then the exact curve
        TopoDS_Edge bestEdge;
        gp_Trsf bestTrsf;
        for (const auto& [shape, trsf, look, object] : near) {
            TopTools_IndexedMapOfShape edges;
            TopExp::MapShapes(shape, TopAbs_EDGE, edges);
            for (int k = 1; k <= edges.Extent(); ++k) {
                const TopoDS_Edge& edge = TopoDS::Edge(edges(k));
                if (BRep_Tool::Degenerated(edge)) continue;
                const std::vector<gp_Pnt>& poly = probeCurve(edge);
                for (size_t s = 0; s + 1 < poly.size(); ++s) {
                    const gp_Pnt p0 = poly[s].Transformed(trsf), p1 = poly[s + 1].Transformed(trsf);
                    double d0, d1, tt;
                    const double px = closestOnSegment(toScreen(p0, d0), toScreen(p1, d1), cursor, tt);
                    if (px > snap) continue;
                    const gp_Pnt p = p0.Translated(gp_Vec(p0, p1) * tt);
                    const double d = d0 + (d1 - d0) * tt;
                    if (hidden(p, look) || !best.better(px, d)) continue;
                    best.found = true;
                    best.point = p;
                    best.pixels = px;
                    best.depth = d;
                    bestEdge = edge;
                    bestTrsf = trsf;
                    bestObject = object;
                    bestShape = edge;
                }
            }
        }
        if (best.found && !bestEdge.IsNull()) {  // exactly on the curve, nearest to the ray
            try {
                double first, last;
                const Handle(Geom_Curve) curve = BRep_Tool::Curve(bestEdge, first, last);
                if (!curve.IsNull()) {
                    const Handle(Geom_Curve) placed = Handle(Geom_Curve)::DownCast(
                        curve->Transformed(bestTrsf * bestEdge.Location().Transformation()));
                    GeomAPI_ExtremaCurveCurve extrema(new Geom_TrimmedCurve(placed, first, last),
                                                      new Geom_Line(origin, gp_Dir(ray)));
                    if (extrema.NbExtrema() > 0) {
                        gp_Pnt onCurve, onRay;
                        extrema.NearestPoints(onCurve, onRay);
                        double d;
                        if ((toScreen(onCurve, d) - cursor).Modulus() <= snap + 1) best.point = onCurve;
                    }
                }
            } catch (const Standard_Failure&) {
            }
        }
    }
    if (verbose)
        dlog::write("probe", QString("at %1,%2 (%3): %4 objects near; ray %5; %6")
                                 .arg(pixel.x()).arg(pixel.y())
                                 .arg(target == TopAbs_FACE ? "faces" : target == TopAbs_EDGE ? "edges (Shift)" : "vertices (Ctrl)")
                                 .arg(near.size())
                                 .arg(std::isfinite(faceRay) ? "hits a face" : "in the void")
                                 .arg(best.found ? QString("point %1, %2, %3 (%4 px)").arg(best.point.X()).arg(best.point.Y())
                                                       .arg(best.point.Z()).arg(best.pixels)
                                                 : QString("nothing")));
    if (best.found) {
        point = best.point;
        mySnapObject = bestObject;
        mySnapShape = bestShape;
    }
    return best.found;
}

/// The polyline of an edge for the probe: its display polygon when there is one
/// (on a face's triangulation, or 3D), otherwise a discretization (cached).
/// The objects shown but not active (nothing can pick them) under a pixel,
/// nearest first: their faces hit by the ray through it, their edges and
/// vertices within the snap distance on screen.
std::vector<Handle(AIS_InteractiveObject)> Viewer::inactiveAt(const QPoint& pixel) {
    const Handle(Graphic3d_Camera)& camera = myView->Camera();
    Standard_Integer width = 0, height = 0;
    myView->Window()->Size(width, height);
    const gp_XY cursor(pixel.x(), pixel.y());
    auto toScreen = [&](const gp_Pnt& p, double& depth) {
        const gp_Pnt ndc = camera->Project(p);
        depth = ndc.Z();
        return gp_XY((ndc.X() + 1) / 2 * width, (1 - ndc.Y()) / 2 * height);
    };
    Standard_Real ox, oy, oz, dx, dy, dz;
    myView->ConvertWithProj(pixel.x(), pixel.y(), ox, oy, oz, dx, dy, dz);
    const gp_Pnt origin(ox, oy, oz);
    const gp_Vec ray(dx, dy, dz);
    const double snap = std::max(4.0, mySnapPixels);
    std::vector<std::pair<double, Handle(AIS_InteractiveObject)>> found;  // depth, object
    AIS_ListOfInteractive shown;
    myContext->DisplayedObjects(shown);
    for (const Handle(AIS_InteractiveObject)& obj : shown) {
        const auto part = Handle(PartPresentation)::DownCast(obj);
        if (part.IsNull() || !visibleHere(obj)) continue;
        TColStd_ListOfInteger modes;
        myContext->ActivatedModes(obj, modes);
        bool active = false;
        for (int m : modes) active = active || m >= 0;
        if (active) continue;
        const gp_Trsf trsf = obj->Transformation();
        {  // its box on screen, first (a huge inactive shape elsewhere costs nothing)
            Bnd_Box box;
            BRepBndLib::Add(part->Shape(), box);
            if (box.IsVoid()) continue;
            box = box.Transformed(trsf);
            double x0, y0, z0, x1, y1, z1, d;
            box.Get(x0, y0, z0, x1, y1, z1);
            double minX = 1e300, minY = 1e300, maxX = -1e300, maxY = -1e300;
            for (int k = 0; k < 8; ++k) {
                const gp_XY s = toScreen(gp_Pnt(k & 1 ? x1 : x0, k & 2 ? y1 : y0, k & 4 ? z1 : z0), d);
                minX = std::min(minX, s.X());
                maxX = std::max(maxX, s.X());
                minY = std::min(minY, s.Y());
                maxY = std::max(maxY, s.Y());
            }
            if (cursor.X() < minX - snap || cursor.X() > maxX + snap || cursor.Y() < minY - snap || cursor.Y() > maxY + snap)
                continue;
        }
        double best = std::numeric_limits<double>::infinity();
        for (TopExp_Explorer ex(part->Shape(), TopAbs_FACE); ex.More(); ex.Next()) {
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(ex.Current()), loc);
            if (tri.IsNull()) continue;
            const gp_Trsf t = trsf * loc.Transformation();
            for (int k = 1; k <= tri->NbTriangles(); ++k) {
                int a, b, c;
                tri->Triangle(k).Get(a, b, c);
                const gp_Pnt pa = tri->Node(a).Transformed(t), pb = tri->Node(b).Transformed(t), pc = tri->Node(c).Transformed(t);
                const gp_Vec e1(pa, pb), e2(pa, pc), pv = ray.Crossed(e2);
                const double det = e1.Dot(pv);
                if (std::abs(det) < 1e-30) continue;
                const gp_Vec tv(pa, origin);
                const double u = tv.Dot(pv) / det;
                const gp_Vec qv = tv.Crossed(e1);
                const double v = ray.Dot(qv) / det;
                if (u < 0 || v < 0 || u + v > 1) continue;
                double depth;
                toScreen(origin.Translated(ray * (e2.Dot(qv) / det)), depth);
                best = std::min(best, depth);
            }
        }
        TopTools_IndexedMapOfShape edges;
        TopExp::MapShapes(part->Shape(), TopAbs_EDGE, edges);
        for (int k = 1; k <= edges.Extent() && !std::isfinite(best); ++k) {
            const TopoDS_Edge& edge = TopoDS::Edge(edges(k));
            if (BRep_Tool::Degenerated(edge)) continue;
            const std::vector<gp_Pnt>& poly = probeCurve(edge);
            for (size_t i = 0; i + 1 < poly.size(); ++i) {
                double d0, d1, tt;
                const double px = closestOnSegment(toScreen(poly[i].Transformed(trsf), d0),
                                                   toScreen(poly[i + 1].Transformed(trsf), d1), cursor, tt);
                if (px <= snap) best = std::min(best, d0 + (d1 - d0) * tt);
            }
        }
        TopTools_IndexedMapOfShape vertices;
        TopExp::MapShapes(part->Shape(), TopAbs_VERTEX, vertices);
        for (int k = 1; k <= vertices.Extent(); ++k) {
            double d;
            const gp_XY s = toScreen(BRep_Tool::Pnt(TopoDS::Vertex(vertices(k))).Transformed(trsf), d);
            if ((s - cursor).Modulus() <= snap) best = std::min(best, d);
        }
        if (std::isfinite(best)) found.emplace_back(best, obj);
    }
    std::sort(found.begin(), found.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    std::vector<Handle(AIS_InteractiveObject)> result;
    for (const auto& [depth, obj] : found) result.push_back(obj);
    return result;
}

const std::vector<gp_Pnt>& Viewer::probeCurve(const TopoDS_Edge& edge) {
    DLOG_SLOW("Viewer::probeCurve");
    auto it = myProbeCurves.find(edge.TShape().get());
    if (it != myProbeCurves.end()) return it->second.second;
    std::vector<gp_Pnt> points;
    TopLoc_Location loc;
    Handle(Poly_PolygonOnTriangulation) onTri;
    Handle(Poly_Triangulation) tri;
    BRep_Tool::PolygonOnTriangulation(edge, onTri, tri, loc);
    if (!onTri.IsNull() && !tri.IsNull()) {
        const gp_Trsf t = loc.Transformation();
        for (int k = onTri->Nodes().Lower(); k <= onTri->Nodes().Upper(); ++k)
            points.push_back(tri->Node(onTri->Nodes()(k)).Transformed(t));
    } else if (const Handle(Poly_Polygon3D) poly = BRep_Tool::Polygon3D(edge, loc); !poly.IsNull()) {
        const gp_Trsf t = loc.Transformation();
        for (int k = poly->Nodes().Lower(); k <= poly->Nodes().Upper(); ++k)
            points.push_back(poly->Nodes()(k).Transformed(t));
    } else {
        try {
            BRepAdaptor_Curve c(edge);  // located
            Bnd_Box box;
            BRepBndLib::Add(edge, box);
            const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
            GCPnts_TangentialDeflection sampler(c, 0.1, std::max(1e-3 * size, 1e-7));
            for (int k = 1; k <= sampler.NbPoints(); ++k) points.push_back(sampler.Value(k));
        } catch (const Standard_Failure&) {
        }
    }
    // The edge's own location is in the polygons; the caller adds the object's.
    auto& slot = myProbeCurves[edge.TShape().get()];
    slot.first = edge.TShape();
    slot.second = std::move(points);
    return slot.second;
}

void Viewer::setOccluders(bool on) {
    DLOG_SLOW("Viewer::setOccluders");
    const int faceMode = AIS_Shape::SelectionMode(TopAbs_FACE);
    if (!on) {
        for (const auto& obj : myOccluders)
            myContext->SetSelectionModeActive(obj, faceMode, Standard_False, AIS_SelectionModesConcurrency_Multiple);
        myOccluders.clear();
        return;
    }
    AIS_ListOfInteractive shown;
    myContext->DisplayedObjects(shown);
    for (const Handle(AIS_InteractiveObject)& obj : shown) {
        // Selectable objects (carriers drawing nothing: their drawings are per
        // view) shown in this view hide what is behind them.
        if (Handle(PartPresentation)::DownCast(obj).IsNull()) continue;
        if (obj->DisplayMode() != AIS_Shaded && obj->DisplayMode() != PartPresentation::kEmptyMode) continue;
        if (!visibleHere(obj)) continue;
        TColStd_ListOfInteger modes;
        myContext->ActivatedModes(obj, modes);
        if (std::find(modes.begin(), modes.end(), faceMode) != modes.end()) continue;  // faces already pickable
        myContext->SetSelectionModeActive(obj, faceMode, Standard_True, AIS_SelectionModesConcurrency_Multiple);
        myOccluders.push_back(obj);
    }
}

/// What the circle touches (inside or crossing it) and can be seen there is
/// added / removed: something hidden behind a face is left alone.
void Viewer::paintCircle(const QPoint& center) {
    DLOG_SLOW("Viewer::paintCircle");
    const std::vector<QPoint> ring = circlePoints(center, myCircleRadius, 24);
    TColgp_Array1OfPnt2d points(1, 24);
    for (int i = 0; i < 24; ++i) points.SetValue(i + 1, gp_Pnt2d(ring[i].x(), ring[i].y()));
    const Handle(StdSelect_ViewerSelector3d)& selector = myContext->MainSelector();
    auto occluderOnly = [&](const Handle(SelectMgr_EntityOwner)& owner) {
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (brep.IsNull() || !brep->HasShape() || brep->Shape().ShapeType() != TopAbs_FACE) return false;
        const auto obj = Handle(AIS_InteractiveObject)::DownCast(owner->Selectable());
        return std::find(myOccluders.begin(), myOccluders.end(), obj) != myOccluders.end();
    };
    // Candidates: inside or crossing the circle.
    std::vector<Handle(SelectMgr_EntityOwner)> candidates;
    selector->AllowOverlapDetection(Standard_True);
    selector->Pick(points, myView);
    selector->AllowOverlapDetection(Standard_False);
    for (int i = 1; i <= selector->NbPicked(); ++i) {
        const Handle(SelectMgr_EntityOwner) owner = selector->Picked(i);
        if (owner.IsNull() || occluderOnly(owner)) continue;
        const bool selected = owner->IsSelected();
        if (myCircleScheme == AIS_SelectionScheme_Remove ? selected : !selected) candidates.push_back(owner);
    }
    // Visible: the first thing picked at a pixel inside the circle.
    const double r2 = myCircleRadius * myCircleRadius;
    auto inside = [&](double x, double y) {
        return (x - center.x()) * (x - center.x()) + (y - center.y()) * (y - center.y()) <= r2;
    };
    auto topAt = [&](int x, int y) {
        selector->Pick(x, y, myView);
        return selector->NbPicked() > 0 ? selector->Picked(1) : Handle(SelectMgr_EntityOwner)();
    };
    std::set<SelectMgr_EntityOwner*> onTop;  // faces, solids, objects: a grid of pixels
    bool gridDone = false;
    std::vector<Handle(SelectMgr_EntityOwner)> visible;
    for (const auto& owner : candidates) {
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        const TopAbs_ShapeEnum type =
            !brep.IsNull() && brep->HasShape() && owner->ComesFromDecomposition() ? brep->Shape().ShapeType()
                                                                                : TopAbs_SHAPE;
        if (type == TopAbs_VERTEX || type == TopAbs_EDGE) {
            // Points of it inside the circle: visible if first at one of them.
            std::vector<gp_Pnt> samples;
            const gp_Trsf where = owner->Location().Transformation();
            if (type == TopAbs_VERTEX) {
                samples.push_back(BRep_Tool::Pnt(TopoDS::Vertex(brep->Shape())).Transformed(where));
            } else {
                try {
                    BRepAdaptor_Curve c(TopoDS::Edge(brep->Shape()));
                    for (int k = 1; k < 24; ++k)
                        samples.push_back(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 24.0)
                                              .Transformed(where));
                } catch (const Standard_Failure&) {
                }
            }
            for (const gp_Pnt& s : samples) {
                Standard_Integer x, y;
                myView->Convert(s.X(), s.Y(), s.Z(), x, y);
                if (!inside(x, y)) continue;
                if (topAt(x, y) == owner) {
                    visible.push_back(owner);
                    break;
                }
            }
            continue;
        }
        if (!gridDone) {
            gridDone = true;
            const int step = std::max(3, int(myCircleRadius / 10));
            const int r = int(myCircleRadius);
            for (int dy = -r; dy <= r; dy += step)
                for (int dx = -r; dx <= r; dx += step)
                    if (dx * dx + dy * dy <= r * r)
                        if (const auto top = topAt(center.x() + dx, center.y() + dy); !top.IsNull())
                            onTop.insert(top.get());
        }
        if (onTop.count(owner.get())) visible.push_back(owner);
    }
    for (const auto& owner : visible) myContext->AddOrRemoveSelected(owner, Standard_False);
    if (!visible.empty()) myCircleChanged = true;
    clearOverlay();
    addOverlay(circlePoints(center, myCircleRadius, 48), Quantity_NOC_WHITE, false);
    myContext->UpdateCurrentViewer();
}

void Viewer::addToSelection(const std::vector<Handle(SelectMgr_EntityOwner)>& owners) {
    DLOG_SLOW("Viewer::addToSelection");
    for (const auto& owner : owners)
        if (!owner->IsSelected()) myContext->AddOrRemoveSelected(owner, Standard_False);
    myContext->UpdateCurrentViewer();
    myLastScheme = AIS_SelectionScheme_Add;
    dropViewCubeSelection();
        emit selectionChanged();
}

void Viewer::finishCircleStroke() {
    DLOG_SLOW("Viewer::finishCircleStroke");
    myMode = Mode::None;
    setOccluders(false);
    if (!myCircleChanged) return;
    myLastScheme = myCircleScheme;  // adding / removing: hidden selected things stay
    dropViewCubeSelection();
        emit selectionChanged();
}

void Viewer::keyReleaseEvent(QKeyEvent* e) {
    DLOG_SLOW("Viewer::keyReleaseEvent");
    if (e->key() == Qt::Key_Shift && myMode == Mode::PolygonSelect && mySketchMode) {
        finishPolygonSelection();
        return;
    }
    QWidget::keyReleaseEvent(e);
}

// ---------------------------------------------------------------------------
// Box and polygon selection
// ---------------------------------------------------------------------------

namespace {

/// Orientation of the triangle a, b, c (> 0: counterclockwise in pixel space).
long long cross(const QPoint& a, const QPoint& b, const QPoint& c) {
    return (long long)(b.x() - a.x()) * (c.y() - a.y()) - (long long)(b.y() - a.y()) * (c.x() - a.x());
}

bool onSegment(const QPoint& a, const QPoint& b, const QPoint& p) {
    return std::min(a.x(), b.x()) <= p.x() && p.x() <= std::max(a.x(), b.x()) &&
           std::min(a.y(), b.y()) <= p.y() && p.y() <= std::max(a.y(), b.y());
}

/// Segments a-b and c-d intersect (touching included).
bool segmentsIntersect(const QPoint& a, const QPoint& b, const QPoint& c, const QPoint& d) {
    const long long d1 = cross(c, d, a), d2 = cross(c, d, b), d3 = cross(a, b, c), d4 = cross(a, b, d);
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0)))
        return true;
    return (d1 == 0 && onSegment(c, d, a)) || (d2 == 0 && onSegment(c, d, b)) ||
           (d3 == 0 && onSegment(a, b, c)) || (d4 == 0 && onSegment(a, b, d));
}

}  // namespace

bool Viewer::crossesChain(const QPoint& a, const QPoint& b, const std::vector<QPoint>& chain) {
    DLOG_SLOW("Viewer::crossesChain");
    for (size_t i = 0; i + 1 < chain.size(); ++i) {
        const QPoint& c = chain[i];
        const QPoint& d = chain[i + 1];
        // Edges sharing an end point only meet there (unless they fold back).
        const bool shared = c == a || c == b || d == a || d == b;
        if (shared) {
            const QPoint common = (c == a || c == b) ? c : d;
            const QPoint other1 = common == a ? b : a, other2 = common == c ? d : c;
            // Folding back onto the same line: overlapping edges.
            if (cross(common, other1, other2) == 0 &&
                (long long)(other1.x() - common.x()) * (other2.x() - common.x()) +
                        (long long)(other1.y() - common.y()) * (other2.y() - common.y()) > 0)
                return true;
            continue;
        }
        if (segmentsIntersect(a, b, c, d)) return true;
    }
    return false;
}

bool Viewer::isSimplePolygon(const std::vector<QPoint>& polygon) {
    DLOG_SLOW("Viewer::isSimplePolygon");
    const size_t n = polygon.size();
    if (n < 3) return false;
    for (size_t i = 0; i < n; ++i) {
        const QPoint& a = polygon[i];
        const QPoint& b = polygon[(i + 1) % n];
        if (a == b) return false;
        for (size_t j = i + 1; j < n; ++j) {
            const QPoint& c = polygon[j];
            const QPoint& d = polygon[(j + 1) % n];
            if (crossesChain(a, b, {c, d})) return false;
        }
    }
    return true;
}

void Viewer::clearOverlay() {
    DLOG_SLOW("Viewer::clearOverlay");
    for (const auto& ais : myOverlay) myContext->Remove(ais, Standard_False);
    myOverlay.clear();
    for (const auto& ais : myOverlayClouds) myContext->Remove(ais, Standard_False);
    myOverlayClouds.clear();
}

/// A polyline in physical pixels (from the top left corner), drawn on top of
/// the view.
void Viewer::addOverlay(const std::vector<QPoint>& points, Quantity_NameOfColor color, bool dashed) {
    DLOG_SLOW("Viewer::addOverlay");
    Standard_Integer w = 0, h = 0;
    myView->Window()->Size(w, h);
    // A 1-pixel line through pixel centers (overlay: y goes up), shifted by (dx, dy) pixels.
    auto line = [&](int dx, int dy, Quantity_NameOfColor c, Aspect_TypeOfLine type, uint16_t pattern) {
        BRepBuilderAPI_MakePolygon poly;
        for (const QPoint& p : points) poly.Add(gp_Pnt(p.x() + dx + 0.5, h - (p.y() + dy) - 0.5, 0));
        if (!poly.IsDone()) return;  // fewer than two distinct points
        Handle(AIS_Shape) ais = new AIS_Shape(poly.Shape());
        ais->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_LEFT_LOWER));
        ais->SetColor(c);
        Handle(Prs3d_LineAspect) aspect = new Prs3d_LineAspect(c, type, 1.0);
        if (pattern) aspect->Aspect()->SetLinePattern(pattern);
        ais->Attributes()->SetWireAspect(aspect);
        myContext->Display(ais, AIS_WireFrame, -1, Standard_False);  // not selectable
        onlyHere(ais);
        myContext->SetZLayer(ais, Graphic3d_ZLayerId_TopOSD);
        myOverlay.push_back(ais);
    };
    if (color == Quantity_NOC_WHITE) {
        // Selection outlines (Salome-like): a 2-pixel band of 1-pixel black and
        // white checks, drawn pixel by pixel (black where x + y is even): exact
        // and continuous everywhere, corners included (line dash patterns follow
        // the screen in a way that differs between directions and drivers).
        std::set<std::pair<int, int>> band;
        for (size_t i = 0; i + 1 < points.size(); ++i) {
            int x0 = points[i].x(), y0 = points[i].y();
            const int x1 = points[i + 1].x(), y1 = points[i + 1].y();
            const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
            const bool steep = -dy > dx;
            int err = dx + dy;
            while (true) {
                band.insert({x0, y0});
                band.insert(steep ? std::make_pair(x0 + 1, y0) : std::make_pair(x0, y0 + 1));
                if (x0 == x1 && y0 == y1) break;
                const int e2 = 2 * err;
                if (e2 >= dy) { err += dy; x0 += sx; }
                if (e2 <= dx) { err += dx; y0 += sy; }
            }
        }
        if (band.empty()) return;
        Handle(Graphic3d_ArrayOfPoints) cloud = new Graphic3d_ArrayOfPoints(int(band.size()), Standard_True);
        for (const auto& [x, y] : band)
            cloud->AddVertex(gp_Pnt(x + 0.5, h - y - 0.5, 0),
                             (x + y) % 2 == 0 ? Quantity_Color(Quantity_NOC_BLACK) : Quantity_Color(Quantity_NOC_WHITE));
        Handle(AIS_PointCloud) ais = new AIS_PointCloud();
        ais->SetPoints(cloud);
        ais->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_LEFT_LOWER));
        ais->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_POINT, Quantity_NOC_BLACK, 1.0));
        myContext->Display(ais, AIS_PointCloud::DM_Points, -1, Standard_False);  // not selectable
        onlyHere(ais);
        myContext->SetZLayer(ais, Graphic3d_ZLayerId_TopOSD);
        myOverlayClouds.push_back(ais);
    } else {
        line(0, 0, color, dashed ? Aspect_TOL_DASH : Aspect_TOL_SOLID, 0);
    }
}

void Viewer::updateSelectionOverlay() {
    DLOG_SLOW("Viewer::updateSelectionOverlay");
    clearOverlay();
    const QPoint c = myLastPos;
    if (myMode == Mode::BoxSelect) {
        const QPoint a = myPolygon.front();
        addOverlay({a, QPoint(c.x(), a.y()), c, QPoint(a.x(), c.y()), a}, Quantity_NOC_WHITE, false);
    } else if (myMode == Mode::PolygonSelect) {
        const QPoint& last = myPolygon.back();
        addOverlay(myPolygon, Quantity_NOC_WHITE, false);
        // The current segment, red when it crosses the polygon (no vertex there).
        addOverlay({last, c}, crossesChain(last, c, myPolygon) ? Quantity_NOC_RED : Quantity_NOC_WHITE,
                   false);
        if (myPolygon.size() >= 2) addOverlay({c, myPolygon.front()}, Quantity_NOC_GRAY60, true);
    }
    myView->Redraw();
}

/// A right click without drag: what is under it gets selected (if it is not
/// already), then the context menu.
void Viewer::contextClick(const QPoint& a) {
    DLOG_SLOW("Viewer::contextClick");
    // On something not selected: it becomes the selection (like in the tree).
    myContext->MoveTo(a.x(), a.y(), myView, Standard_False);
    myContextPixel = a;
    myContextHit = myContext->HasDetected();
    if (myContext->HasDetected() && !myContext->DetectedOwner()->IsSelected()) {
        myLastScheme = AIS_SelectionScheme_Replace;
        myContext->SelectDetected(AIS_SelectionScheme_Replace);
        if (!myHoverEnabled) myContext->ClearDetected(Standard_False);
        myContext->UpdateCurrentViewer();
        dropViewCubeSelection();
        emit selectionChanged();
    } else if (!myHoverEnabled) {
        myContext->ClearDetected(Standard_True);
    }
    const double r = devicePixelRatioF();
    emit contextMenuRequested(mapToGlobal(QPoint(int(a.x() / r), int(a.y() / r))));
}

void Viewer::startRegionSelection(const QPoint& from) {
    DLOG_SLOW("Viewer::startRegionSelection");
    myMode = myShiftAtPress ? Mode::PolygonSelect : Mode::BoxSelect;
    myPolygon = {from};
    updateSelectionOverlay();
}

void Viewer::finishBoxSelection() {
    DLOG_SLOW("Viewer::finishBoxSelection");
    myMode = Mode::None;
    clearOverlay();
    const QPoint a = myPolygon.front(), c = myLastPos;
    myPolygon.clear();
    if (mySketchMode) {
        myView->Redraw();
        if (std::abs(a.x() - c.x()) >= 3 && std::abs(a.y() - c.y()) >= 3)
            emit sketchRegion({a, QPoint(c.x(), a.y()), c, QPoint(a.x(), c.y())}, true);
        return;
    }
    if ((a - c).manhattanLength() < 4) {  // a right click: the context menu
        myView->Redraw();
        contextClick(a);
        return;
    }
    if (std::abs(a.x() - c.x()) < 3 || std::abs(a.y() - c.y()) < 3) {  // no box drawn
        myView->Redraw();
        return;
    }
    myContext->MainSelector()->AllowOverlapDetection(Standard_False);  // entirely inside
    myLastScheme = regionScheme();
    myContext->SelectRectangle(Graphic3d_Vec2i(std::min(a.x(), c.x()), std::min(a.y(), c.y())),
                               Graphic3d_Vec2i(std::max(a.x(), c.x()), std::max(a.y(), c.y())),
                               myView, regionScheme());
    myContext->UpdateCurrentViewer();
    dropViewCubeSelection();
        emit selectionChanged();
}

/// Closes the polygon (with the cursor position as the last vertex if the
/// result does not cross itself, otherwise without it) and selects what is
/// inside or touches it.
void Viewer::finishPolygonSelection() {
    DLOG_SLOW("Viewer::finishPolygonSelection");
    myMode = Mode::None;
    emit polygonSelection(false);
    clearOverlay();
    std::vector<QPoint> polygon = myPolygon;
    myPolygon.clear();
    if ((myLastPos - polygon.back()).manhattanLength() >= 3) {
        std::vector<QPoint> withCursor = polygon;
        withCursor.push_back(myLastPos);
        if (isSimplePolygon(withCursor)) polygon = withCursor;
    }
    if (!isSimplePolygon(polygon)) {
        if (polygon.size() >= 3) emit message("The selection polygon crosses itself: nothing selected.", true);
        myView->Redraw();
        return;
    }
    if (mySketchMode) {
        myView->Redraw();
        if (polygon.size() >= 3) emit sketchRegion(polygon, false);
        return;
    }
    TColgp_Array1OfPnt2d points(1, int(polygon.size()));
    for (size_t i = 0; i < polygon.size(); ++i)
        points.SetValue(int(i) + 1, gp_Pnt2d(polygon[i].x(), polygon[i].y()));
    myContext->MainSelector()->AllowOverlapDetection(Standard_True);  // touching counts
    myLastScheme = regionScheme();
    myContext->SelectPolygon(points, myView, regionScheme());  // Shift: added
    myContext->MainSelector()->AllowOverlapDetection(Standard_False);
    myContext->UpdateCurrentViewer();
    dropViewCubeSelection();
        emit selectionChanged();
}

/// Where the cursor points, at the depth of the dragged dimension's label.
bool Viewer::labelPosition(const QPoint& pixel, gp_Pnt& position) const {
    DLOG_SLOW("Viewer::labelPosition");
    if (myDraggedDimension.IsNull()) return false;
    Standard_Real x, y, z, vx, vy, vz;
    myView->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, vx, vy, vz);
    // On the plane facing the camera through the label (works from any view).
    const gp_Pln plane(myDraggedDimension->GetTextPosition(), myView->Camera()->Direction());
    const gp_Vec ray(vx, vy, vz);
    const gp_Vec normal(plane.Axis().Direction());
    const double denom = ray.Dot(normal);
    if (std::abs(denom) < 1e-12) return false;  // plane seen edge-on
    const gp_Pnt origin(x, y, z);
    const double t = gp_Vec(origin, plane.Location()).Dot(normal) / denom;
    position = origin.Translated(ray * t);
    return true;
}
