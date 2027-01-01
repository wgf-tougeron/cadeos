#include "MainWindowIncludes.h"
#include <QLockFile>
#include "MainWindowSetup.h"


/// A menu entry's text as the shortcut registry names it (no "&", no key after a tab).
QString cleanMenuText(const QString& text) { return QString(text).remove('&').section('\t', 0, 0).trimmed(); }

// The default look of the labels of the tree (preference "Labels").
QJsonObject gLabelStyle;

/// A label's font and color: its own style over the default one.
void labelLook(const QString& own, QFont& font, QColor& color) {
    QJsonObject style = gLabelStyle;
    const QJsonObject mine = QJsonDocument::fromJson(own.toUtf8()).object();
    for (auto it = mine.begin(); it != mine.end(); ++it) style[it.key()] = it.value();
    if (style.contains("family")) font.setFamily(style["family"].toString());
    font.setPointSizeF(style["size"].toDouble(font.pointSizeF()));
    font.setBold(style["bold"].toBool(true));
    font.setItalic(style["italic"].toBool(false));
    color = QColor(style["color"].toString("#1e5aa8"));
}







Theme gTheme;
QColor treeHoverColor() { return gTheme.hover; }

/// Tree icon: the shape's type (a box is a solid, a vector an edge); measures
/// keep their own.
/// A shape made of shapes of its own kind's parts: compound, compsolid (solids),
/// shell (faces), wire (edges).
bool isAggregate(const TopoDS_Shape& shape) {
    if (shape.IsNull()) return false;
    const TopAbs_ShapeEnum t = shape.ShapeType();
    return t == TopAbs_COMPOUND || t == TopAbs_COMPSOLID || t == TopAbs_SHELL || t == TopAbs_WIRE;
}

/// A grayed copy of an icon (an empty object): light gray, its shapes still readable.
QIcon grayedIcon(const QIcon& icon) {
    QIcon result;
    for (const QSize& size : icon.availableSizes()) {
        QImage im = icon.pixmap(size).toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < im.height(); ++y)
            for (int x = 0; x < im.width(); ++x) {
                const QColor c = im.pixelColor(x, y);
                const int g = 150 + qGray(c.rgb()) * 90 / 255;  // 150..240
                im.setPixelColor(x, y, QColor(g, g, g, c.alpha()));
            }
        result.addPixmap(QPixmap::fromImage(im));
    }
    return result;
}

/// An icon in a state of the tree: 0 as it is, 1 blue (shown and active), 2
/// faded (shown, inactive: folders), 3 grayed (hidden, or empty). The same
/// pixmaps when selected: the row's background already says it (no blue tint).
QIcon iconVariant(const QIcon& icon, int variant) {
    static std::map<std::pair<qint64, int>, QIcon> cache;
    const auto key = std::make_pair(icon.cacheKey(), variant);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    QIcon result;
    for (const QSize& size : icon.availableSizes()) {
        QImage im = icon.pixmap(size).toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < im.height(); ++y)
            for (int x = 0; x < im.width(); ++x) {
                const QColor c = im.pixelColor(x, y);
                if (c.alpha() == 0) continue;
                const int l = qGray(c.rgb());
                QColor out = c;
                if (variant == 1) {  // dark blue (ink) to light blue (fills)
                    out = QColor(30 + l * (215 - 30) / 255, 64 + l * (230 - 64) / 255, 150 + l * (252 - 150) / 255);
                } else if (variant == 2) {  // halfway to gray
                    out = QColor((c.red() + l) / 2, (c.green() + l) / 2, (c.blue() + l) / 2);
                } else if (variant == 3) {
                    const int g = 150 + l * 90 / 255;  // 150..240
                    out = QColor(g, g, g);
                } else if (variant == 4) {  // dark red (ink) to light red (fills)
                    out = QColor(120 + l * (250 - 120) / 255, 20 + l * (205 - 20) / 255, 20 + l * (205 - 20) / 255);
                } else if (variant == 5) {  // dark orange (ink) to light orange (fills): parametric
                    out = QColor(150 + l * (255 - 150) / 255, 70 + l * (225 - 70) / 255, 0 + l * (180 - 0) / 255);
                }
                out.setAlpha(c.alpha());
                im.setPixelColor(x, y, out);
            }
        const QPixmap pm = QPixmap::fromImage(im);
        result.addPixmap(pm, QIcon::Normal);
        result.addPixmap(pm, QIcon::Selected);
        result.addPixmap(pm, QIcon::Active);
    }
    return cache.emplace(key, result).first->second;
}

/// Whether a shape holds no basic shape at all (no vertex: no edge, face or
/// solid either), like a shell left without faces.
bool isEmptyShape(const TopoDS_Shape& shape) {
    return shape.IsNull() || !TopExp_Explorer(shape, TopAbs_VERTEX).More();
}

/// state: 0 shown, inactive; 1 shown and active (blue; parametric: orange); 2 hidden (grayed); an
/// empty object (no vertex) is grayed too; a stale parametric one shown: red.
QIcon treeIcon(const Part& part, int state) {
    static std::map<std::pair<PrimKind, bool>, QIcon> cache;
    PrimKind kind = part.kind;
    if (!isViewAid(kind) && kind != PrimKind::Sketch && kind != PrimKind::PartFile && !part.shape.IsNull()) {  // its shape type
        switch (part.shape.ShapeType()) {
            case TopAbs_VERTEX: kind = PrimKind::Point; break;
            case TopAbs_EDGE: kind = PrimKind::Edge; break;
            case TopAbs_WIRE: kind = PrimKind::Wire; break;
            case TopAbs_FACE: kind = PrimKind::Face; break;
            case TopAbs_SHELL: kind = PrimKind::Shell; break;
            case TopAbs_SOLID: kind = PrimKind::Solid; break;
            case TopAbs_COMPSOLID: kind = PrimKind::CompSolid; break;
            default: kind = PrimKind::Compound; break;
        }
    }
    // An empty object (no vertex): its icon grayed.
    const bool empty = !isViewAid(kind) && isEmptyShape(part.shape);
    // An image, a plane: their own icons (kept under the Box / Point kinds' second key).
    const bool image = !part.image.isEmpty(), plane = !image && part.isPlane();
    const std::pair<PrimKind, bool> key{image ? PrimKind::Box : plane ? PrimKind::Point : kind, image || plane};
    auto it = cache.find(key);
    if (it == cache.end())
        it = cache.emplace(key, image ? icons::treeImageIcon() : plane ? icons::treePlaneIcon() : icons::shapeType(kind)).first;
    // Out of date (or its Update failed): orange while shown and active; otherwise the usual blue.
    const bool stale = part.hasRemake() && (part.stale || !part.remakeError.isEmpty());
    return iconVariant(it->second, empty || state == 2 ? 3 : state == 1 ? (stale ? 5 : 1) : 0);
}



TopoDS_Shape emptyCompound() {
    TopoDS_Compound empty;
    BRep_Builder().MakeCompound(empty);
    return empty;
}

/// Compound of all the distinct sub-shapes of the given type.
TopoDS_Shape subShapesOf(const TopoDS_Shape& shape, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, type, map);
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (int i = 1; i <= map.Extent(); ++i) builder.Add(compound, map(i));
    return compound;
}

/// Compound of all the edges of a shape with faces; empty for wireframe or
/// point objects (their lines keep their own color in every display mode).
TopoDS_Shape edgesOf(const TopoDS_Shape& shape) {
    if (!TopExp_Explorer(shape, TopAbs_FACE).More()) {
        TopoDS_Compound empty;
        BRep_Builder().MakeCompound(empty);
        return empty;
    }
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, TopAbs_EDGE, map);
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (int i = 1; i <= map.Extent(); ++i) builder.Add(compound, map(i));
    return compound;
}

// Preferences "Point size", "Edge width", "Isoline width" (pixels).
int gPointSize = 11;
double gEdgeWidth = 1.5;
double gIsoWidth = 1.0;
double gMeshEdgeWidth = 0.5;
double gArrowPixels = 10;          // preference "Measure arrow size": arrows of measures and sketch dimensions (pixels)
double gMeasureArrowLength = 0;    // the measures' arrows in model units for the active view (0: not known yet)  // preference "Mesh edge width": the triangles' edges (Mesh > Triangle edges)
double gPreviewLimit = 20000;  // preference "Preview limit": inputs with more vertices get no automatic preview
OperationOptions gOptions;

/// Points are drawn as filled circles, whatever the display mode.
Handle(Prs3d_PointAspect) pointAspect(const Quantity_Color& color, int size) {
    const int kSize = size > 0 ? size : gPointSize;  // pixels (preference; a sketch being edited: bigger)
    const int kRowBytes = (kSize + 7) / 8;
    static Handle(TColStd_HArray1OfByte) bitmap;
    static int bitmapSize = 0;
    if (bitmap.IsNull() || bitmapSize != kSize) {
        bitmapSize = kSize;
        bitmap = new TColStd_HArray1OfByte(0, kSize * kRowBytes - 1, 0);
        const double c = (kSize - 1) / 2.0;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                if ((x - c) * (x - c) + (y - c) * (y - c) <= (c + 0.5) * (c + 0.5))
                    bitmap->ChangeValue(y * kRowBytes + x / 8) |= Standard_Byte(0x80 >> (x % 8));
    }
    return new Prs3d_PointAspect(color, kSize, kSize, bitmap);
}

/// Diamond marker (free ends of wires), in the same bitmap form as pointAspect().
Handle(Prs3d_PointAspect) diamondAspect(const Quantity_Color& color) {
    const int kSize = gPointSize;
    const int kRowBytes = (kSize + 7) / 8;
    static Handle(TColStd_HArray1OfByte) bitmap;
    static int bitmapSize = 0;
    if (bitmap.IsNull() || bitmapSize != kSize) {
        bitmapSize = kSize;
        bitmap = new TColStd_HArray1OfByte(0, kSize * kRowBytes - 1, 0);
        const int c = kSize / 2;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                if (std::abs(x - c) + std::abs(y - c) <= c)
                    bitmap->ChangeValue(y * kRowBytes + x / 8) |= Standard_Byte(0x80 >> (x % 8));
    }
    return new Prs3d_PointAspect(color, kSize, kSize, bitmap);
}

int gIsoLines = 1;  // isolines per face direction in wireframe (preference)
/// Color of the edges in wireframe: a dark shade of the object's color, so that
/// they stand out on the light background; edge-only objects with a color of
/// their own (blue vectors...) keep it.
Quantity_Color edgeColor(const Part& part) {
    const bool hasFaces = TopExp_Explorer(part.shape, TopAbs_FACE).More();
    Standard_Real r, g, b;
    part.color.Values(r, g, b, Quantity_TOC_RGB);
    const bool grayish = std::abs(r - g) < 0.05 && std::abs(g - b) < 0.05 && r > 0.5;
    if (!hasFaces && !grayish) return part.color;
    return Quantity_Color(r * 0.3, g * 0.3, b * 0.3, Quantity_TOC_RGB);
}


/// Colors of sub-shapes (faces, edges, vertices, solids) on the object's
/// presentation; faces in wireframe while the object is shaded: invisible
/// (fully transparent: still selectable), their edges come from `subEdges`.

void applySubAppearance(Part& part) {
    auto colored = Handle(AIS_ColoredShape)::DownCast(part.ais);
    if (colored.IsNull()) return;
    colored->ClearCustomAspects();
    // Connections: faces shared by two solids get twice the isolines (at least 1).
    std::vector<TopoDS_Shape> sharedFaces;
    if ((part.display & kShowConnections) && TopExp_Explorer(part.shape, TopAbs_SOLID).More()) {
        TopTools_IndexedDataMapOfShapeListOfShape solidsOfFace;
        TopExp::MapShapesAndUniqueAncestors(part.shape, TopAbs_FACE, TopAbs_SOLID, solidsOfFace);
        for (int i = 1; i <= solidsOfFace.Extent(); ++i)
            if (solidsOfFace(i).Extent() >= 2) sharedFaces.push_back(solidsOfFace.FindKey(i));
    }
    if (part.subColors.empty() && part.subDisplay.empty() && part.subTransparency.empty() && sharedFaces.empty() &&
        part.dashedEdges.empty())
        return;
    // Auxiliary edges (sketches): "---- - ----" in their color.
    if (!part.dashedEdges.empty()) {
        TopTools_IndexedMapOfShape edges;
        TopExp::MapShapes(part.shape, TopAbs_EDGE, edges);
        for (int index : part.dashedEdges) {
            if (index < 1 || index > edges.Extent()) continue;
            const auto rgb = part.subColors.find({TopAbs_EDGE, index});
            const Quantity_Color color = rgb != part.subColors.end() ? fromRgb(rgb->second) : part.color;
            Handle(Prs3d_LineAspect) dashed = new Prs3d_LineAspect(color, Aspect_TOL_DASH, gEdgeWidth);
            dashed->Aspect()->SetLinePattern(PartPresentation::kAuxiliaryPattern);
            colored->CustomAspects(edges(index))->SetWireAspect(dashed);
        }
    }
    for (const TopoDS_Shape& face : sharedFaces) {
        const int isos = std::max(1, 2 * gIsoLines);
        const Handle(AIS_ColoredDrawer)& d = colored->CustomAspects(face);
        d->SetUIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, isos));
        d->SetVIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, isos));
        d->SetIsoOnPlane(true);
    }
    std::map<int, TopTools_IndexedMapOfShape> maps;
    auto sub = [&](int type, int index) -> TopoDS_Shape {
        auto& m = maps[type];
        if (m.IsEmpty()) TopExp::MapShapes(part.shape, TopAbs_ShapeEnum(type), m);
        return index >= 1 && index <= m.Extent() ? m(index) : TopoDS_Shape();
    };
    // Solids first: their faces' own colors then win.
    for (int pass : {0, 1})
        for (const auto& [key, rgb] : part.subColors) {
            if ((key.first == TopAbs_SOLID) != (pass == 0)) continue;
            const TopoDS_Shape s = sub(key.first, key.second);
            if (!s.IsNull()) colored->SetCustomColor(s, fromRgb(rgb));
        }
    // Transparency: solids, then faces (theirs or their solid's); every other
    // face / solid with an aspect of its own keeps the object's.
    TopTools_MapOfShape done;
    for (const auto& [key, value] : part.subTransparency)
        if (key.first == TopAbs_SOLID)
            if (const TopoDS_Shape s = sub(key.first, key.second); !s.IsNull()) {
                colored->SetCustomTransparency(s, value);
                done.Add(s);
            }
    for (const auto& [face, value] : part.faceValues(part.subTransparency))
        if (const TopoDS_Shape s = sub(TopAbs_FACE, face); !s.IsNull()) {
            colored->SetCustomTransparency(s, value);
            done.Add(s);
        }
    if (part.transparency > 0) {
        std::vector<TopoDS_Shape> others;
        for (AIS_DataMapOfShapeDrawer::Iterator it(colored->CustomAspectsMap()); it.More(); it.Next()) {
            const TopAbs_ShapeEnum t = it.Key().ShapeType();
            if ((t == TopAbs_FACE || t == TopAbs_SOLID) && !done.Contains(it.Key())) others.push_back(it.Key());
        }
        for (const TopoDS_Shape& s : others) colored->SetCustomTransparency(s, part.transparency);
    }
    if (part.display & kShowFaces)  // faces not showing their face: invisible, still selectable
        for (const auto& [face, flags] : part.faceModes())
            if (!(flags & kShowFaces)) {
                const TopoDS_Shape s = sub(TopAbs_FACE, face);
                if (!s.IsNull()) colored->SetCustomTransparency(s, 1.0);
            }
}

/// Edges shared by faces of a shell (connectivity check): "---- - ----", a
/// long dash and a dot (16 pixels: 12 on, 1 off, 2 on, 1 off).

/// Deviation angle following the coefficient (20° at the default 0.001), so
/// that a coarse precision is coarse on curved faces too.
double deviationAngle(double coefficient) {
    return std::clamp(20.0 * std::sqrt(coefficient / 0.001), 1.0, 60.0) * M_PI / 180;
}

/// Faces with a display precision of their own (Part::subDeflection): the
/// shape is meshed here (the presentations do not mesh it then), the coarsest
/// faces first, so that the edges they share with finer ones end up fine.
/// Already meshed finely enough: nothing is done (BRepTools::Clean first to
/// mesh again).
void meshSubDeflection(Part& part) {
    if (part.subDeflection.empty() || part.shape.IsNull()) return;
    const auto own = part.faceValues(part.subDeflection);
    const double objectCoef = part.deflection > 0 ? part.deflection : gDefaultDeflection;
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(part.shape, TopAbs_FACE, faces);
    std::map<double, TopoDS_Compound, std::greater<double>> groups;  // coarse first
    BRep_Builder builder;
    for (int f = 1; f <= faces.Extent(); ++f) {
        const auto it = own.find(f);
        const double coef = it != own.end() && it->second > 0 ? it->second : objectCoef;
        auto [group, isNew] = groups.try_emplace(coef);
        if (isNew) builder.MakeCompound(group->second);
        builder.Add(group->second, faces(f));
    }
    Bnd_Box box;
    BRepBndLib::Add(part.shape, box);
    const double chord = part.ais.IsNull() ? 0.1 : part.ais->Attributes()->MaximalChordialDeviation();
    for (const auto& [coef, compound] : groups) {
        IMeshTools_Parameters params;  // on every core; Stop can interrupt it
        params.Deflection = Prs3d::GetDeflection(box, coef, chord);
        params.Angle = deviationAngle(coef);
        params.InParallel = Standard_True;
        const BRepMesh_IncrementalMesh mesh(compound, params, build::progress());
        if (mesh.IsModified()) part.meshChanged = true;
    }
}

/// The shape meshed at the precision of its drawings, on every core (the
/// presentations would mesh it on one); faces with a precision of their own:
/// meshSubDeflection. Marks the geometry to be saved again with its mesh.
void meshForDisplay(Part& part) {
    DLOG_SLOW("meshForDisplay");
    if (part.shape.IsNull() || part.ais.IsNull() || !part.subDeflection.empty()) return;
    if (!TopExp_Explorer(part.shape, TopAbs_FACE).More()) return;
    const Handle(Prs3d_Drawer)& drawer = part.ais->Attributes();
    const double deflection = StdPrs_ToolTriangulatedShape::GetDeflection(part.shape, drawer);
    // Already meshed with this deflection (e.g. saved with its mesh) and every face
    // has its mesh: nothing to do. (Asking the mesher costs seconds on big shapes,
    // even when it changes nothing.)
    if (part.meshDeflection > 0 && std::abs(part.meshDeflection - deflection) <= 1e-9 * deflection &&
        BRepTools::Triangulation(part.shape, Precision::Infinite()))
        return;
    IMeshTools_Parameters params;  // on every core; Stop can interrupt it
    params.Deflection = deflection;
    params.Angle = drawer->DeviationAngle();
    params.InParallel = Standard_True;
    const BRepMesh_IncrementalMesh mesh(part.shape, params, build::progress());
    if (mesh.IsModified() || part.meshDeflection != deflection) part.meshChanged = true;
    part.meshDeflection = deflection;
}

void tintWith(Part& part, const Quantity_Color& c);

Graphic3d_MaterialAspect objectMaterial(const Part& part) {
    Graphic3d_MaterialAspect m(Graphic3d_NameOfMaterial_Plastified);
    const double r = materialValue(part, 0), a = materialValue(part, 1), d = materialValue(part, 2);
    m.SetSpecularColor(Quantity_Color(r, r, r, Quantity_TOC_RGB));
    m.SetShininess(0.3 + 0.6 * r);  // a stronger reflection, sharper too (1: a mirror's point)
    m.SetAmbientColor(Quantity_Color(a, a, a, Quantity_TOC_RGB));
    m.SetDiffuseColor(Quantity_Color(d, d, d, Quantity_TOC_RGB));
    return m;
}

/// The same material on the faces colored apart (sub-shape colors, transparencies): their color kept.
void setMaterialOfCustomAspects(const Handle(AIS_Shape)& shape, const Part& part) {
    auto colored = Handle(AIS_ColoredShape)::DownCast(shape);
    if (colored.IsNull()) return;
    for (AIS_DataMapOfShapeDrawer::Iterator it(colored->CustomAspectsMap()); it.More(); it.Next()) {
        const Handle(AIS_ColoredDrawer)& d = it.Value();
        if (!d->HasOwnShadingAspect()) continue;
        Graphic3d_MaterialAspect m = objectMaterial(part);
        const Quantity_Color color = d->ShadingAspect()->Color();
        const double transparency = d->ShadingAspect()->Transparency();
        d->ShadingAspect()->SetMaterial(m);
        d->ShadingAspect()->SetColor(color);
        d->ShadingAspect()->SetTransparency(transparency);
    }
}

/// Color, line width, isolines and point marker of a part.
void applyAppearance(Part& part) {
    DLOG_SLOW("applyAppearance");
    part.ais->SetMaterial(objectMaterial(part));
    part.ais->SetColor(part.color);
    part.ais->SetWidth(gEdgeWidth);  // wireframe mode and edge highlighting
    const Handle(Prs3d_Drawer)& drawer = part.ais->Attributes();
    // Wireframe, Salome-like: free edges (no face) and face boundaries solid,
    // edges shared by several faces dashed (long dashes, short gaps) to check
    // the connectivity.
    const Quantity_Color edges = edgeColor(part);
    drawer->SetWireAspect(new Prs3d_LineAspect(edges, Aspect_TOL_SOLID, gEdgeWidth));
    drawer->SetFreeBoundaryAspect(new Prs3d_LineAspect(edges, Aspect_TOL_SOLID, gEdgeWidth));
    // Dashed with "Connections" on.
    const bool connections = part.display & kShowConnections;
    Handle(Prs3d_LineAspect) shared =
        new Prs3d_LineAspect(edges, connections ? Aspect_TOL_DASH : Aspect_TOL_SOLID, gEdgeWidth);
    if (connections) shared->Aspect()->SetLinePattern(PartPresentation::kSharedEdgePattern);
    drawer->SetUnFreeBoundaryAspect(shared);
    drawer->SetFreeBoundaryDraw(Standard_True);
    drawer->SetUnFreeBoundaryDraw(Standard_True);
    // Gray isolines on the faces (number: preference); set per object, each
    // object gets its own copy of these aspects.
    drawer->SetUIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, gIsoLines));
    drawer->SetVIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, gIsoLines));
    drawer->SetIsoOnPlane(gIsoLines > 0);
    drawer->SetPointAspect(pointAspect(part.color));
    part.ais->SetPolygonOffsets(Aspect_POM_Fill, 3.0f, 6.0f);  // faces behind their edges
    if (part.transparency > 0) part.ais->SetTransparency(part.transparency);
    else part.ais->UnsetTransparency();
    applySubAppearance(part);  // after: faces with a transparency of their own
    setMaterialOfCustomAspects(part.ais, part);
    for (const Handle(AIS_Shape)& o : {part.ais, part.edges, part.subEdges, part.subShaded}) {
        if (o.IsNull()) continue;
        // Its own precision, or the preferences' default. The angle tolerance follows
        // (20° at 0.001), so that a coarse precision is coarse on curved faces too.
        const double coefficient = part.deflection > 0 ? part.deflection : gDefaultDeflection;
        o->SetOwnDeviationCoefficient(coefficient);
        o->SetOwnDeviationAngle(deviationAngle(coefficient));
        // Not "changed since before" for OpenCascade: it would clear the shape's
        // mesh and mesh it again on one core; Cadeos meshes it (meshForDisplay)
        // and clears it itself when the precision changes (BRepTools::Clean).
        o->Attributes()->UpdatePreviousDeviationCoefficient();
        o->Attributes()->UpdatePreviousDeviationAngle();
    }
    // Faces / solids with a precision of their own: meshed here, face by face.
    meshSubDeflection(part);
    // Cadeos meshes the shapes itself, on every core (meshForDisplay,
    // meshSubDeflection): OpenCascade's own meshing is off (its check says "not
    // meshed" for shells and it would mesh them again, on one core).
    for (const Handle(AIS_Shape)& o : {part.ais, part.subShaded})
        if (!o.IsNull()) o->Attributes()->SetAutoTriangulation(Standard_False);
    // (out of date: drawn as usual; the tree's orange icon says it)
}


void tint(Part& part, bool preview) {
    if (!preview) {
        applyAppearance(part);
        return;
    }
    tintWith(part, previewColor());
}

/// The whole object in one color, matte (sub-shape colors set aside).
void tintWith(Part& part, const Quantity_Color& c) {
    if (auto colored = Handle(AIS_ColoredShape)::DownCast(part.ais)) colored->ClearCustomAspects();
    part.ais->SetColor(c);
    // Matte: a face seen straight on reflected the light and looked white.
    Graphic3d_MaterialAspect matte = part.ais->Attributes()->ShadingAspect()->Material();
    matte.SetSpecularColor(Quantity_Color(0, 0, 0, Quantity_TOC_RGB));
    part.ais->SetMaterial(matte);
    part.ais->Attributes()->SetPointAspect(pointAspect(c));
    // Its points (the vertices overlay) in that color too (issue 210: the preview's in magenta).
    if (!part.vertices.IsNull()) {
        part.vertices->SetColor(c);
        part.vertices->Attributes()->SetPointAspect(pointAspect(c));
    }
}

/// Builds the two presentations of a part from its geometry.
/// The edges are a separate, non-selectable object: selection and hover
/// highlighting recolor the faces only, so the edges always stay black
/// (OCCT highlighting would otherwise recolor the edges as well).
/// Straight edge as a line (start, direction); false if not straight.
bool lineOf(const TopoDS_Shape& edge, gp_Pnt& start, gp_Pnt& end) {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) return false;
    BRepAdaptor_Curve c(TopoDS::Edge(edge));
    if (c.GetType() != GeomAbs_Line) return false;
    start = c.Value(c.FirstParameter());
    end = c.Value(c.LastParameter());
    return start.Distance(end) > 1e-12;
}

/// The three points of an angle between two straight edges: on the first one,
/// the corner (where their lines meet, or come closest), on the second one.
bool anglePoints(const TopoDS_Shape& e1, const TopoDS_Shape& e2, gp_Pnt& first, gp_Pnt& corner,
                 gp_Pnt& second) {
    gp_Pnt a0, a1, b0, b1;
    if (!lineOf(e1, a0, a1) || !lineOf(e2, b0, b1)) return false;
    const gp_Vec u(a0, a1), v(b0, b1), w(b0, a0);
    const double a = u.Dot(u), b = u.Dot(v), c = v.Dot(v), d = u.Dot(w), e = v.Dot(w);
    const double den = a * c - b * b;
    if (std::abs(den) < 1e-12 * a * c) return false;  // parallel
    const double s = (b * e - c * d) / den, t = (a * e - b * d) / den;
    const gp_Pnt pa = a0.Translated(u * s), pb = b0.Translated(v * t);
    corner = gp_Pnt((pa.XYZ() + pb.XYZ()) / 2);
    // Each side points from the corner towards its edge (its farther end).
    const gp_Pnt fa = corner.Distance(a0) > corner.Distance(a1) ? a0 : a1;
    const gp_Pnt fb = corner.Distance(b0) > corner.Distance(b1) ? b0 : b1;
    first = fa;
    second = fb;
    return corner.Distance(first) > 1e-12 && corner.Distance(second) > 1e-12;
}


/// The dimension (PrsDim) showing a measure: lines and arrows in the model,
/// its value as 2D text on the screen (constant size), at the position the
/// user dragged it to if any.
void updateDimension(Part& part, const Quantity_Color& color) {
    std::vector<TopoDS_Shape> items;
    for (TopoDS_Iterator it(part.shape); it.More(); it.Next()) items.push_back(it.Value());
    using T = Part::MeasureType;
    Handle(PrsDim_Dimension) dim = Handle(PrsDim_Dimension)::DownCast(part.dimension);
    try {
        switch (part.measureType) {
            case T::Distance:
            case T::DX:
            case T::DY:
            case T::DZ: {
                if (items.size() != 2) return;
                const gp_Pnt p1 = BRep_Tool::Pnt(TopoDS::Vertex(items[0]));
                const gp_Pnt p2 = BRep_Tool::Pnt(TopoDS::Vertex(items[1]));
                gp_Vec along(p1, p2);
                if (part.measureType == T::DX) along = gp_Vec(gp::DX());
                if (part.measureType == T::DY) along = gp_Vec(gp::DY());
                if (part.measureType == T::DZ) along = gp_Vec(gp::DZ());
                if (along.Magnitude() < 1e-12) along = gp_Vec(gp::DX());
                // The plane holding the dimension: as horizontal as possible
                // (its normal: Z without its component along the measure).
                const gp_Vec dir = along.Normalized();
                gp_Vec normal = gp_Vec(gp::DZ()) - dir * dir.Dot(gp_Vec(gp::DZ()));
                if (normal.Magnitude() < 1e-9) normal = dir.Crossed(gp_Vec(gp::DY()));
                const gp_Pln plane(p1, gp_Dir(normal));
                Handle(PrsDim_LengthDimension) length = Handle(PrsDim_LengthDimension)::DownCast(dim);
                if (length.IsNull()) length = new PrsDim_LengthDimension(p1, p2, plane);
                else length->SetMeasuredGeometry(p1, p2, plane);
                if (part.measureType != T::Distance) length->SetDirection(gp_Dir(along));
                dim = length;
                break;
            }
            case T::Angle: {
                gp_Pnt first, corner, second;
                if (items.size() != 2 || !anglePoints(items[0], items[1], first, corner, second)) return;
                Handle(PrsDim_AngleDimension) angle = Handle(PrsDim_AngleDimension)::DownCast(dim);
                if (angle.IsNull()) angle = new PrsDim_AngleDimension(first, corner, second);
                else angle->SetMeasuredGeometry(first, corner, second);
                dim = angle;
                break;
            }
            case T::Radius: {
                if (items.size() != 1) return;
                BRepAdaptor_Curve c(TopoDS::Edge(items[0]));
                if (c.GetType() != GeomAbs_Circle) return;
                Handle(PrsDim_RadiusDimension) radius = Handle(PrsDim_RadiusDimension)::DownCast(dim);
                if (radius.IsNull()) radius = new PrsDim_RadiusDimension(c.Circle());
                else radius->SetMeasuredGeometry(c.Circle());
                dim = radius;
                break;
            }
        }
    } catch (const Standard_Failure&) {
        return;
    }
    if (dim.IsNull()) return;
    Handle(Prs3d_DimensionAspect) aspect = new Prs3d_DimensionAspect();
    aspect->MakeText3d(false);  // screen text: same size at any zoom
    aspect->MakeUnitsDisplayed(false);
    aspect->SetValueStringFormat("%.6g");
    aspect->TextAspect()->SetHeight(16);
    aspect->SetCommonColor(color);
    // Constant on screen: gArrowPixels at the active view's zoom (followed by refreshMeasureArrows).
    aspect->ArrowAspect()->SetLength(gMeasureArrowLength > 0 ? gMeasureArrowLength : prim::baseSize() * 0.05);
    aspect->SetTextHorizontalPosition(Prs3d_DTHP_Center);  // the value between the arrows
    aspect->SetArrowOrientation(Prs3d_DAO_Internal);
    dim->SetDimensionAspect(aspect);
    // A short offset from the measured points (lengths only).
    double value = 0;
    if (part.measureType != Part::MeasureType::Angle && part.measureType != Part::MeasureType::Radius &&
        measureValue(part, value))
        dim->SetFlyout(std::max(value * 0.15, prim::baseSize() * 0.02));
    if (part.hasTextPosition) dim->SetTextPosition(part.textPosition);
    dim->SetInfiniteState(true);  // its screen text would spoil "fit all" (like the origin axes)
    part.dimension = dim;
}


void updatePresentation(Part& part) {
    DLOG_SLOW("updatePresentation");
    const TopoDS_Shape shown = part.displayShape();
    // Vertices of the geometry itself (not of display decorations); a point
    // object already shows its vertex.
    const TopoDS_Shape vertices =
        part.kind == PrimKind::Point ? TopoDS_Shape() : subShapesOf(part.shape, TopAbs_VERTEX);
    // Vertices of free edges (wires): shared by two edge ends or more
    // (junctions), or by one only (free ends, where a wire is open).
    TopTools_IndexedDataMapOfShapeListOfShape edgesOfVertex;
    TopTools_IndexedMapOfShape inFaces;
    TopExp::MapShapes(part.shape, TopAbs_FACE, inFaces);
    TopTools_IndexedMapOfShape faceEdges;
    for (int i = 1; i <= inFaces.Extent(); ++i) TopExp::MapShapes(inFaces(i), TopAbs_EDGE, faceEdges);
    TopoDS_Compound junctionShape, endShape;
    BRep_Builder jb;
    jb.MakeCompound(junctionShape);
    jb.MakeCompound(endShape);
    TopExp::MapShapesAndUniqueAncestors(part.shape, TopAbs_VERTEX, TopAbs_EDGE, edgesOfVertex);
    for (int i = 1; i <= edgesOfVertex.Extent(); ++i) {
        int ends = 0;  // edge ends at this vertex (a closed edge counts twice)
        for (const TopoDS_Shape& e : edgesOfVertex(i)) {
            if (faceEdges.Contains(e)) continue;
            TopoDS_Vertex v1, v2;
            TopExp::Vertices(TopoDS::Edge(e), v1, v2);
            ends += !v1.IsNull() && v1.IsSame(v2) ? 2 : 1;
        }
        if (ends >= 2) jb.Add(junctionShape, edgesOfVertex.FindKey(i));
        else if (ends == 1) jb.Add(endShape, edgesOfVertex.FindKey(i));
    }
    // Connections: the vertices overlay leaves the junctions and free ends to
    // their own markers.
    TopoDS_Shape plainVertices = vertices;
    if ((part.display & kShowConnections) && !vertices.IsNull() &&
        (TopoDS_Iterator(junctionShape).More() || TopoDS_Iterator(endShape).More())) {
        TopTools_IndexedMapOfShape typed;
        TopExp::MapShapes(junctionShape, TopAbs_VERTEX, typed);
        TopExp::MapShapes(endShape, TopAbs_VERTEX, typed);
        TopoDS_Compound plain;
        jb.MakeCompound(plain);
        for (TopExp_Explorer ex(vertices, TopAbs_VERTEX); ex.More(); ex.Next())
            if (!typed.Contains(ex.Current())) jb.Add(plain, ex.Current());
        plainVertices = plain;
    }
    const Quantity_Color markColor = occColor(gTheme.edges);
    if (part.junctions.IsNull()) {
        part.junctions = new AIS_Shape(junctionShape);
        part.wireEnds = new AIS_Shape(endShape);
    } else {
        part.junctions->SetShape(junctionShape);
        part.wireEnds->SetShape(endShape);
    }
    part.junctions->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O, markColor, 2.0 * gPointSize / 11.0));
    part.wireEnds->Attributes()->SetPointAspect(diamondAspect(markColor));
    // Orientation: the arrow heads, in the edges' color (computed only when shown).
    {
        const TopoDS_Shape arrows =
            (part.display & kShowOrientation) ? edgeArrows(part.displayShape()) : TopoDS_Shape(TopoDS_Compound());
        if (part.orientation.IsNull()) part.orientation = new AIS_Shape(arrows);
        else part.orientation->SetShape(arrows);
        const bool faces = TopExp_Explorer(part.shape, TopAbs_FACE).More();
        part.orientation->Attributes()->SetWireAspect(
            new Prs3d_LineAspect(faces ? markColor : part.color, Aspect_TOL_SOLID, gEdgeWidth));
        part.orientation->SetToUpdate();
    }
    // Display flags of faces (their own, or their solid's; otherwise the
    // object's): `edges` = the edges wanted (an edge of faces: one of them shows
    // edges; a free edge: the object), drawn over the faces; `subEdges` = the
    // others (shown while edges are selectable); `subShaded` = faces showing
    // their face while the object does not; `someVertices` = vertices of faces
    // showing points while the object does not.
    const std::map<int, int> faceModes = part.faceModes();
    TopTools_IndexedMapOfShape faceIndex;
    TopExp::MapShapes(part.shape, TopAbs_FACE, faceIndex);
    auto flagsOf = [&](const TopoDS_Shape& face) {
        const auto it = faceModes.find(faceIndex.FindIndex(face));
        return it == faceModes.end() ? part.display : it->second;
    };
    TopoDS_Compound wanted, unwanted, wantShading, someVertices;
    BRep_Builder sb;
    for (TopoDS_Compound* c : {&wanted, &unwanted, &wantShading, &someVertices}) sb.MakeCompound(*c);
    {
        TopTools_IndexedDataMapOfShapeListOfShape facesOfEdge;
        TopExp::MapShapesAndAncestors(shown, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);
        for (TopExp_Explorer ex(edgesOf(shown), TopAbs_EDGE); ex.More(); ex.Next()) {
            const int i = facesOfEdge.FindIndex(ex.Current());
            bool want = false;
            if (i == 0 || facesOfEdge(i).IsEmpty()) want = part.display & kShowEdges;
            else
                for (const TopoDS_Shape& f : facesOfEdge(i))
                    if (flagsOf(f) & kShowEdges) want = true;
            sb.Add(want ? wanted : unwanted, ex.Current());
        }
        if (!faceModes.empty()) {
            TopTools_IndexedMapOfShape points;
            for (TopExp_Explorer ex(shown, TopAbs_FACE); ex.More(); ex.Next()) {
                const int flags = flagsOf(ex.Current());
                if (!(part.display & kShowFaces) && (flags & kShowFaces)) sb.Add(wantShading, ex.Current());
                if (!(part.display & kShowPoints) && (flags & kShowPoints))
                    TopExp::MapShapes(ex.Current(), TopAbs_VERTEX, points);
            }
            for (int k = 1; k <= points.Extent(); ++k) sb.Add(someVertices, points(k));
        }
    }
    const TopoDS_Shape overEdges = wanted, wantEdges = unwanted;
    part.allVertices = plainVertices.IsNull() ? emptyCompound() : plainVertices;
    part.someVertices = someVertices;
    if (part.ais.IsNull()) {
        part.ais = new PartPresentation(shown);
        part.edges = new AIS_ColoredShape(overEdges);
        part.vertices = new AIS_ColoredShape(part.allVertices);
        part.subEdges = new AIS_ColoredShape(wantEdges);
        part.subShaded = new AIS_ColoredShape(wantShading);
    } else {
        part.ais->SetShape(shown);
        part.edges->SetShape(overEdges);
        part.vertices->SetShape(part.allVertices);
        if (part.subEdges.IsNull()) part.subEdges = new AIS_ColoredShape(wantEdges);
        else part.subEdges->SetShape(wantEdges);
        if (part.subShaded.IsNull()) part.subShaded = new AIS_ColoredShape(wantShading);
        else part.subShaded->SetShape(wantShading);
    }
    applyAppearance(part);
    part.edges->SetColor(occColor(gTheme.edges));
    part.edges->SetWidth(gEdgeWidth);
    part.vertices->SetColor(occColor(gTheme.edges));
    part.vertices->Attributes()->SetPointAspect(pointAspect(occColor(gTheme.edges)));
    part.subEdges->SetColor(occColor(gTheme.edges));
    part.subEdges->SetWidth(gEdgeWidth);
    part.subShaded->SetMaterial(objectMaterial(part));
    part.subShaded->SetColor(part.color);
    part.subShaded->SetPolygonOffsets(Aspect_POM_Fill, 3.0f, 6.0f);
    // Colors of edges and vertices on the overlays; of faces on the shaded ones.
    for (const Handle(AIS_Shape)& overlay : {part.edges, part.vertices, part.subEdges, part.subShaded})
        Handle(AIS_ColoredShape)::DownCast(overlay)->ClearCustomAspects();
    if (!part.subColors.empty()) {
        TopTools_IndexedMapOfShape edgeMap, vertexMap, faceMap;
        TopExp::MapShapes(part.shape, TopAbs_EDGE, edgeMap);
        TopExp::MapShapes(part.shape, TopAbs_VERTEX, vertexMap);
        TopExp::MapShapes(part.shape, TopAbs_FACE, faceMap);
        for (const auto& [key, rgb] : part.subColors) {
            if (key.first == TopAbs_EDGE && key.second <= edgeMap.Extent())
                for (const Handle(AIS_Shape)& o : {part.edges, part.subEdges})
                    Handle(AIS_ColoredShape)::DownCast(o)->SetCustomColor(edgeMap(key.second), fromRgb(rgb));
            if (key.first == TopAbs_VERTEX && key.second <= vertexMap.Extent())
                Handle(AIS_ColoredShape)::DownCast(part.vertices)->SetCustomColor(vertexMap(key.second), fromRgb(rgb));
        }
        for (TopExp_Explorer ex(wantShading, TopAbs_FACE); ex.More(); ex.Next())
            Handle(AIS_ColoredShape)::DownCast(part.subShaded)
                ->SetCustomColor(ex.Current(), part.faceColor(faceMap.FindIndex(ex.Current())));
        setMaterialOfCustomAspects(part.subShaded, part);
    }
    // Connections: the edges drawn over the shading are dashed where faces
    // meet, like in wireframe.
    if ((part.display & kShowConnections) && TopExp_Explorer(part.shape, TopAbs_FACE).More()) {
        TopTools_IndexedDataMapOfShapeListOfShape facesOfEdge;
        TopExp::MapShapesAndUniqueAncestors(part.shape, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);
        TopTools_IndexedMapOfShape edgeMap;
        TopExp::MapShapes(part.shape, TopAbs_EDGE, edgeMap);
        for (const Handle(AIS_Shape)& o : {part.edges, part.subEdges}) {
            auto colored = Handle(AIS_ColoredShape)::DownCast(o);
            for (TopExp_Explorer ex(o->Shape(), TopAbs_EDGE); ex.More(); ex.Next()) {
                const int i = facesOfEdge.FindIndex(ex.Current());
                // (a seam, the face meeting itself (sphere, torus...): a connection too, as OpenCascade counts it)
                if (i == 0 || (facesOfEdge(i).Extent() < 2 &&
                               !BRep_Tool::IsClosed(TopoDS::Edge(ex.Current()), TopoDS::Face(facesOfEdge(i).First()))))
                    continue;
                const auto rgb = part.subColors.find({TopAbs_EDGE, edgeMap.FindIndex(ex.Current())});
                const Quantity_Color color = rgb != part.subColors.end() ? fromRgb(rgb->second) : occColor(gTheme.edges);
                Handle(Prs3d_LineAspect) dashed = new Prs3d_LineAspect(color, Aspect_TOL_DASH, gEdgeWidth);
                dashed->Aspect()->SetLinePattern(PartPresentation::kSharedEdgePattern);
                colored->CustomAspects(ex.Current())->SetWireAspect(dashed);
            }
        }
    }
    if (part.kind == PrimKind::Measure) updateDimension(part, part.color);
    if (part.kind == PrimKind::Analysis && part.marks.empty()) MainWindow::analysisMarks(part, part.color);
}





/// Display precision of the objects without their own (preference, level n: 10^-n).
double gDefaultDeflection = 0.001;  // preference "Snap distance": New point "On click"

Quantity_Color fromRgb(quint32 c) {
    return Quantity_Color(((c >> 16) & 0xFF) / 255.0, ((c >> 8) & 0xFF) / 255.0, (c & 0xFF) / 255.0,
                          Quantity_TOC_sRGB);
}

/// The material of an object (set again at each drawing: a tint never stays), its color doing the rest:
/// drawn color x (ambient + diffuse x lighting) + reflection. By default a little reflection (not white
/// when facing the light, not flat black either).
double gDefaultMaterial[3] = {0.06, 0.3, 0.7};  // reflection, ambient, diffuse (preferences)

double materialValue(const Part& part, int i) { return part.material[i] >= 0 ? part.material[i] : gDefaultMaterial[i]; }


/// The value a measure shows (length, angle in degrees, radius); false if its
/// shape does not fit.
bool measureValue(const Part& part, double& value) {
    std::vector<TopoDS_Shape> items;
    for (TopoDS_Iterator it(part.shape); it.More(); it.Next()) items.push_back(it.Value());
    using T = Part::MeasureType;
    switch (part.measureType) {
        case T::Distance:
        case T::DX:
        case T::DY:
        case T::DZ: {
            if (items.size() != 2 || items[0].ShapeType() != TopAbs_VERTEX ||
                items[1].ShapeType() != TopAbs_VERTEX)
                return false;
            const gp_Pnt p1 = BRep_Tool::Pnt(TopoDS::Vertex(items[0]));
            const gp_Pnt p2 = BRep_Tool::Pnt(TopoDS::Vertex(items[1]));
            value = part.measureType == T::Distance ? p1.Distance(p2)
                    : part.measureType == T::DX   ? std::abs(p2.X() - p1.X())
                    : part.measureType == T::DY   ? std::abs(p2.Y() - p1.Y())
                                                  : std::abs(p2.Z() - p1.Z());
            return true;
        }
        case T::Angle: {
            gp_Pnt first, corner, second;
            if (items.size() != 2 || !anglePoints(items[0], items[1], first, corner, second)) return false;
            value = gp_Vec(corner, first).Angle(gp_Vec(corner, second)) * 180.0 / M_PI;
            return true;
        }
        case T::Radius: {
            if (items.size() != 1 || items[0].ShapeType() != TopAbs_EDGE) return false;
            BRepAdaptor_Curve c(TopoDS::Edge(items[0]));
            if (c.GetType() != GeomAbs_Circle) return false;
            value = c.Circle().Radius();
            return true;
        }
    }
    return false;
}

Quantity_Color occColor(const QColor& c) {
    return Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB);
}

Quantity_Color defaultColor(PrimKind kind) {
    const bool pointOrLine = kind == PrimKind::Point || kind == PrimKind::Vector ||
                             kind == PrimKind::Edge || kind == PrimKind::Wire || kind == PrimKind::Sketch;
    return occColor(pointOrLine ? gTheme.lines : gTheme.object);
}

double gSnapPixels = 10;

/// Color of what an operation is making (preview, moved objects) and of the
/// inputs selected in the panel's lists.
Quantity_Color previewColor() {
    return occColor(gTheme.preview);
}

/// Orientation: an arrow head (like a vector's: 8 lines and a circle) at the end of every edge, along its
/// direction as it lies in the shape (its orientation counted); 10 % of the edge's length, at most 5 % of the
/// shape's size. Every face: its normal as a vector from its parametric center (its orientation counted),
/// An arrow's head: a cone of 8 lines from its tip to the circle at its base.
void addArrowHead(BRep_Builder& builder, TopoDS_Compound& arrows, const gp_Pnt& tip, const gp_Ax2& base, double radius) {
    for (int k = 0; k < 8; ++k) {
        const double angle = 2 * M_PI * k / 8;
        const gp_Pnt rim = base.Location()
                               .Translated(gp_Vec(base.XDirection()) * radius * std::cos(angle))
                               .Translated(gp_Vec(base.YDirection()) * radius * std::sin(angle));
        builder.Add(arrows, BRepBuilderAPI_MakeEdge(tip, rim).Shape());
    }
    builder.Add(arrows, BRepBuilderAPI_MakeEdge(gp_Circ(base, radius)).Shape());
}

/// 10 % of the shape's size long.
TopoDS_Shape edgeArrows(const TopoDS_Shape& shape) {
    TopoDS_Compound arrows;
    BRep_Builder builder;
    builder.MakeCompound(arrows);
    if (shape.IsNull()) return arrows;
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge& e = TopoDS::Edge(edges(i));
        if (BRep_Tool::Degenerated(e)) continue;
        try {
            BRepAdaptor_Curve c(e);
            const double length = GCPnts_AbscissaPoint::Length(c);
            if (length < 1e-12) continue;
            // The edge's own sense (its curve's), whatever way a face or a wire uses it:
            // a face's side is shown by its normal.
            gp_Pnt tip;
            gp_Vec d;
            c.D1(c.LastParameter(), tip, d);
            if (d.Magnitude() < 1e-12) continue;
            const gp_Dir dir(d);
            const double headLength = std::min(0.1 * length, 0.05 * size);
            const double headRadius = 0.175 * headLength;
            const gp_Ax2 axis(tip.Translated(-gp_Vec(dir) * headLength), dir);
            addArrowHead(builder, arrows, tip, axis, headRadius);
        } catch (const Standard_Failure&) {
        }
    }
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    for (int i = 1; i <= faces.Extent(); ++i) {
        const TopoDS_Face& f = TopoDS::Face(faces(i));
        try {
            BRepAdaptor_Surface surface(f);
            double u0, u1, v0, v1;
            BRepTools::UVBounds(f, u0, u1, v0, v1);
            BRepLProp_SLProps props(surface, (u0 + u1) / 2, (v0 + v1) / 2, 1, 1e-9);
            if (!props.IsNormalDefined()) continue;
            gp_Dir n = props.Normal();
            if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
            const gp_Pnt from = props.Value();
            const double length = 0.1 * size;
            const gp_Pnt tip = from.Translated(gp_Vec(n) * length);
            builder.Add(arrows, BRepBuilderAPI_MakeEdge(from, tip).Shape());
            const double headLength = 0.2 * length, headRadius = 0.175 * headLength;
            const gp_Ax2 axis(tip.Translated(-gp_Vec(n) * headLength), n);
            addArrowHead(builder, arrows, tip, axis, headRadius);
        } catch (const Standard_Failure&) {
        }
    }
    return arrows;
}


/// User preferences: ~/.config/cadeos/cadeos.ini (INI text file).
std::unique_ptr<QSettings> openSettings() {
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, "cadeos", "cadeos");
}

MainWindow::MainWindow(const QString& devStudyPath) : myDevStudyPath(devStudyPath) {
    // Diagnostic log (issue 215): everything the terminal shows, also written on the fly to cadeos.log (development
    // mode: next to the dev study; otherwise the current folder, or the cache folder when it cannot be written),
    // with what helps a developer (versions, system); a crash's backtrace too. Saving the study renames it.
    {
        QString logPath;
        if (!devStudyPath.isEmpty()) {
            logPath = QFileInfo(devStudyPath).absoluteDir().filePath("cadeos.log");
        } else {
            logPath = QDir::current().filePath("cadeos.log");
            if (!QFileInfo(QDir::currentPath()).isWritable()) {
                const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
                QDir().mkpath(cache);
                logPath = QDir(cache).filePath("cadeos.log");
            }
        }
        // Another Cadeos writing there (a Part opened beside, from the same folder): this one's log is cadeos-2.log...
        const QString base = logPath.chopped(4);
        for (int k = 1; k < 100; ++k) {
            const QString path = k == 1 ? logPath : QString("%1-%2.log").arg(base).arg(k);
            auto lock = std::make_unique<QLockFile>(path + ".lock");
            lock->setStaleLockTime(0);  // (a crashed Cadeos's lock: taken over)
            if (lock->tryLock(0)) {
                myLogLock = std::move(lock);
                logPath = path;
                break;
            }
        }
        dlog::capture(logPath);
    }
    dlog::write("start", QString("Cadeos %1, %2").arg(CADEOS_VERSION, QDateTime::currentDateTime().toString(Qt::ISODate)));
    dlog::write("start", QString("System: %1 (%2, kernel %3, %4), %5 threads")
                             .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(),
                                  QSysInfo::kernelVersion(), QSysInfo::kernelType())
                             .arg(QThread::idealThreadCount()));
    dlog::write("start", QString("Qt %1, OpenCascade %2, screen scale %3, platform %4")
                             .arg(qVersion(), OCC_VERSION_COMPLETE)
                             .arg(qApp->devicePixelRatio())
                             .arg(QGuiApplication::platformName()));
    dlog::write("start", "Command line: " + QCoreApplication::arguments().join(' '));
    dlog::write("start", "Log: " + dlog::path());
    applyDefaultSettings();
    // Measures' arrows constant on screen: their length follows the active view's zoom.
    myArrowTimer = new QTimer(this);
    myArrowTimer->setInterval(150);
    connect(myArrowTimer, &QTimer::timeout, this, [this] { refreshMeasureArrows(); });
    myArrowTimer->start();
    // The length unit first: it sizes the origin of a new study; the colors too.
    setUnitMeters(openSettings()->value("model/unitMeters", true).toBool());
    loadTheme();
    icons::setPixelated(openSettings()->value("ui/pixelIcons", true).toBool());


    setWindowTitle("Cadeos[*]");  // the [*] placeholder must exist before setWindowModified()
    resize(1400, 900);

    // 3D views: docks in the central area (side by side, tabbed, floating);
    // one scene, one selection, a camera each. myViewer = the active view (the
    // last one clicked or focused).
    myViewArea = new QMainWindow(this);
    myViewArea->setWindowFlags(Qt::Widget);  // QMainWindow makes itself a window: a plain widget here
    myViewArea->setObjectName("ViewArea");
    myViewArea->setDockOptions(QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks |
                               QMainWindow::AnimatedDocks);
    setCentralWidget(myViewArea);
    myViewArea->show();
    // Views in tabs: the view whose tab is clicked becomes the active one (the
    // active view is never hidden behind another tab).
    connect(myViewArea, &QMainWindow::tabifiedDockWidgetActivated, this, [this](QDockWidget* dock) {
        if (Viewer* v = dock ? dock->findChild<Viewer*>() : nullptr) setActiveView(v);
    });
    addView();

    setAcceptDrops(true);  // files dropped from a file browser: imported
    createSidePanel();
    createActions();
    restoreLayout();
    applyTheme();
    watchLayoutChanges();
    qApp->installEventFilter(this);  // keypad views, keyboard navigation...
    myNavTimer = new QTimer(this);
    myNavTimer->setTimerType(Qt::PreciseTimer);
    myNavTimer->setInterval(10);
    connect(myNavTimer, &QTimer::timeout, this, &MainWindow::navigationTick);
    buildShortcutRegistry();
    applyShortcuts();
    loadToolTabs();  // (the buttons' ids: from the registry)
    updateUndoActions();
    if (!mySketchBar) createSketchBar();  // now (hidden): its buttons get their labels like the others'
    applyToolbarLabels();

    // Left of the status bar: the keys usable now (hidden while a message is shown).
    myKeyHints = new QLabel;
    myKeyHints->setObjectName("keyHints");
    statusBar()->addWidget(myKeyHints, 1);
    // Right of the status bar: the selection and what the active view shows.
    // Stop (issue 116): shown while a long computation runs.
    myStopButton = new QToolButton;
    myStopButton->setObjectName("stopComputation");
    myStopButton->setIcon(style()->standardIcon(QStyle::SP_BrowserStop));
    myStopButton->setText("Stop");
    myStopButton->setToolTip("Stop the computation (Esc)");
    myStopButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    myStopButton->setAutoRaise(true);
    myStopButton->hide();
    connect(myStopButton, &QToolButton::clicked, this, [this] { myStopAsked = true; });
    statusBar()->addPermanentWidget(myStopButton);
    myStatusCounts = new QLabel;
    myStatusCounts->setObjectName("statusCounts");
    statusBar()->addPermanentWidget(myStatusCounts);
    myStatusTimer = new QTimer(this);
    myStatusTimer->setSingleShot(true);
    myStatusTimer->setInterval(100);
    connect(myStatusTimer, &QTimer::timeout, this, &MainWindow::updateStatusCounts);
    // AI agents (preference): the MCP server on this computer.
    if (openSettings()->value("agent/enabled", false).toBool())
        QTimer::singleShot(0, this, [this] {
            if (myAgentServer && myAgentServer->running()) return;  // (--agent-port's, for this run: kept)
            startAgentServer(openSettings()->value("agent/port", 8765).toInt());
        });
    else
        QTimer::singleShot(0, this, [this] { updateAgentLabel(); });  // "MCP (empty)"

    // Development mode: restore the session saved on the last close.
    bool restored = false;
    if (!myDevStudyPath.isEmpty() && QFileInfo::exists(myDevStudyPath)) {
        myDrawingsDeferred = true;  // the window first (drawDeferred, called by main)
        QJsonObject app;
        QString error;
        restored = readStudy(myDevStudyPath, &app, &error);
        if (restored) {
            const QJsonObject dev = app["dev"].toObject();
            myStudyPath = dev["studyPath"].toString();
            myModified = dev["modified"].toBool();
            if (mySaveAct) mySaveAct->setEnabled(myModified);
        } else {
            QMessageBox::warning(this, "Development mode",
                                 "Could not restore the session from\n" + myDevStudyPath +
                                     "\n\n" + error);
        }
    }
    if (!restored) {
        createBaseObjects();
        myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
        QTimer::singleShot(0, myViewer, &Viewer::fitAll);  // framed on the Origin
    }
    updateTitle();
    resetUndo();
}

// Default toolbar labels (the user's own, as short as possible); Preferences > Toolbar labels
// replaces them. Keys: the shortcut registry's ids (menu/<menu>/<entry>).
const std::map<QString, QString>& defaultToolbarLabels() {
    static const std::map<QString, QString> labels{
    {"menu/New/New arc", "Arc"},
    {"menu/Edit/Parametric", "Param."},
    {"menu/Edit/Edit", "Edit"},
    {"menu/Edit/Dissociate", "Dissoc."},
    {"menu/Edit/Make parametric", "Make"},
    {"menu/Edit/Update all", "All"},
    {"menu/Generate/Block", "Block"},
    {"menu/New/New circle", "Circle"},
    {"menu/New/New ellipse", "Ellipse"},
    {"menu/New/New ellipse arc", "Ell. Arc"},
    {"menu/Generate/Filling", "Filling"},
    {"menu/Generate/Loft from outlines", "Loft outl."},
    {"menu/Generate/Sweep", "Sweep"},
    {"menu/Generate/Trim surfaces", "Trim"},
    {"menu/Generate/Rolling fillet", "Roll"},
    {"menu/Generate/Wrap", "Wrap"},
    {"menu/Generate/Flatten", "Flat."},
    {"menu/Modify/Rebuild", "Rebld."},
    {"menu/Modify/Match surface", "Match"},
    {"menu/Modify/Patch", "Patch"},
    {"menu/Transform/Flow along curve", "Flow"},
    {"menu/Measure/Deviation", "Dev."},
    {"menu/Edit/Edit sketch", "Sketch"},
    {"menu/New/New compound", "Comp."},
    {"menu/New/New compsolid", "Comps."},
    {"menu/New/New edge", "Edge"},
    {"menu/New/New face", "Face"},
    {"menu/New/New folder", "Folder"},
    {"menu/New/New point", "Point"},
    {"menu/New/New shell", "Shell"},
    {"menu/New/New sketch", "Sketch"},
    {"menu/New/New cutting plane", "Cut"},
    {"menu/New/New solid", "Solid"},
    {"menu/New/New vector", "Vector"},
    {"menu/New/New wire", "Wire"},
    {"menu/Edit/Add to selection", "Add"},
    {"menu/Edit/Circle selection", "Circle"},
    {"menu/Edit/Duplicate", "Dupl."},
    {"menu/Edit/Empty selection", "Empty"},
    {"menu/Edit/Remove from selection", "Remove"},
    {"menu/Edit/Select all in contact", "Contact"},
    {"menu/Edit/Select sub-shapes/Whole objects", "None"},
    {"menu/Edit/Selection channel 1", "1"},
    {"menu/Edit/Selection channel 2", "2"},
    {"menu/Edit/Selection channel 3", "3"},
    {"menu/Edit/Selection channel 4", "4"},
    {"menu/File/Batch export...", "Batch"},
    {"menu/File/New study", "New"},
    {"menu/File/Open study...", "Open"},
    {"menu/Generate/Extrusion", "Extr."},
    {"menu/Generate/Helical extrusion", "Helical"},
    {"menu/Generate/Revolution", "Rev."},
    {"menu/Measure/Distance", "Dist."},
    {"menu/Modify/Add sub-shapes", "Add"},
    {"menu/Modify/Chamfer", "Chamf."},
    {"menu/Modify/Remove sub-shapes", "Remove"},
    {"menu/Modify/Sewing", "Sew."},
    {"menu/Operations/Closest points", "Closest"},
    {"menu/Operations/Normal", "Norm."},
    {"menu/Operations/Projection", "Proj."},
    {"menu/Primitives/Cylinder", "Cyl."},
    {"menu/New/Rectangle", "Rect."},
    {"menu/Transform/Move to", "Move"},
    {"menu/Transform/Rotation", "Rot."},
    {"menu/Transform/Translation", "Transl."},
    {"menu/Display/Bring to front", "To Front"},
    {"menu/Display/Change color", "Color"},
    {"menu/Display/Connections", "Connect."},
    {"menu/Display/Orientation", "Orient."},
    {"menu/Measure/Get boundary shapes", "Bound."},
    {"menu/Display/Shading with edges", "Edges"},
    {"menu/Display/Wireframe", "Wirefr."},
    {"menu/Display/Display precision", "Prec."},
    {"menu/View/Highlight under cursor", "Hover"},
    {"menu/Display/Set random colors", "Random"},
    {"menu/Display/Transparency", "Transp."},
    {"menu/Measure/Closest points", "Closest"},
    {"menu/Measure/Normal", "Norm."},
    {"menu/Measure/Tangent", "Tang."},
    {"menu/Modify/Merge", "Merge"},
    {"menu/Transform/Projection", "Proj."},
    };
    return labels;
}

/// Tree items of all objects, at the root or in collections, in tree order.
/// Depth-first walk of the tree (tree order).
void walk(QTreeWidgetItem* item, const std::function<void(QTreeWidgetItem*)>& visit) {
    visit(item);
    for (int i = 0; i < item->childCount(); ++i) walk(item->child(i), visit);
}

/// Tree item of an object, at the root (collection null) or in a collection.

/// The tree items selected, without those inside a selected folder.
std::vector<QTreeWidgetItem*> topSelected(QTreeWidget* tree) {
    std::vector<QTreeWidgetItem*> items;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (it->isSelected()) {
            items.push_back(it);  // in tree order; its content goes with it
            return;
        }
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i) walk(tree->topLevelItem(i));
    return items;
}

/// Ctrl + click (Blender-like): the shortest path from the last selected
/// sub-shape of the same type and object to the clicked one is added to the
/// selection: vertices along edges, edges through shared vertices, faces
/// through shared edges, solids through shared faces (lengths between their
/// middle points). Nothing selected before: the clicked one only.
/// The neighbors of each sub-shape of a type (by index in `nodes`, from 1):
/// vertices joined by an edge; other types sharing a sub-shape of the dimension
/// below (the same one, not a duplicate at the same place).
std::vector<std::vector<int>> subShapeNeighbors(const TopoDS_Shape& shape, TopAbs_ShapeEnum type,
                                                       const TopTools_IndexedMapOfShape& nodes) {
    std::vector<std::vector<int>> next(nodes.Extent() + 1);
    if (type == TopAbs_VERTEX) {
        TopTools_IndexedMapOfShape edges;
        TopExp::MapShapes(shape, TopAbs_EDGE, edges);
        for (int e = 1; e <= edges.Extent(); ++e) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(TopoDS::Edge(edges(e)), a, b);
            const int ia = a.IsNull() ? 0 : nodes.FindIndex(a), ib = b.IsNull() ? 0 : nodes.FindIndex(b);
            if (ia && ib && ia != ib) {
                next[ia].push_back(ib);
                next[ib].push_back(ia);
            }
        }
        return next;
    }
    const TopAbs_ShapeEnum link = type == TopAbs_EDGE ? TopAbs_VERTEX
                                  : type == TopAbs_FACE ? TopAbs_EDGE
                                  : type == TopAbs_SOLID ? TopAbs_FACE
                                  : type == TopAbs_WIRE  ? TopAbs_VERTEX
                                                         : TopAbs_EDGE;
    TopTools_IndexedDataMapOfShapeListOfShape owners;
    TopExp::MapShapesAndUniqueAncestors(shape, link, type, owners);
    for (int l = 1; l <= owners.Extent(); ++l) {
        std::vector<int> around;
        for (const TopoDS_Shape& s : owners(l))
            if (const int k = nodes.FindIndex(s)) around.push_back(k);
        for (int a : around)
            for (int b : around)
                if (a != b) next[a].push_back(b);
    }
    return next;
}

MainWindow::~MainWindow() {
    // The drawings first, then the extra 3D views, the first one (which owns
    // the scene and its OpenGL context) last.
    for (auto& [partId, drawings] : myDrawings)
        for (Drawing& d : drawings)
            for (const Handle(AIS_Shape)& o : d.shadow->presentations())
                if (!o.IsNull() && myViewer) myViewer->context()->Remove(o, Standard_False);
    myDrawings.clear();
    while (myViewDocks.size() > 1) {
        QDockWidget* dock = myViewDocks.back();
        myViewDocks.pop_back();
        myViews.pop_back();
        dock->setAttribute(Qt::WA_DeleteOnClose, false);
        disconnect(dock, nullptr, this, nullptr);
        delete dock;
    }
    myViewer = myViews.empty() ? nullptr : myViews.front();
}

/// Hide all (issue 191): every object hidden in the active view.
/// A row of buttons: their text while the row has room for all of it, else their icon only (the text then their
/// tooltip). Their text never keeps the row wide. Returns the fitting (called again if a text changes).
std::function<void()> iconsWhenNarrow(QWidget* row, const std::vector<QPushButton*>& buttons) {
    struct Narrow : QObject {
        std::function<void()> fit;
        bool eventFilter(QObject*, QEvent* e) override {
            if (e->type() == QEvent::Resize) fit();
            return false;
        }
    };
    for (QPushButton* b : buttons) {
        b->setProperty("fullText", b->text());
        b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);  // only their icon's width is a minimum
        b->setMinimumWidth(30);
    }
    auto fit = [row, buttons] {
        int needed = 0;
        for (QPushButton* b : buttons) {
            QPushButton probe(b->icon(), b->property("fullText").toString());
            needed += probe.sizeHint().width() + 6;
        }
        const bool iconsOnly = row->width() < needed;
        for (QPushButton* b : buttons) {
            const QString full = b->property("fullText").toString();
            b->setText(iconsOnly ? QString() : full);
            b->setToolTip(iconsOnly ? full : QString());
        }
    };
    auto* narrow = new Narrow;
    narrow->setParent(row);
    narrow->fit = fit;
    row->installEventFilter(narrow);
    return fit;
}

/// A cutting plane's plane: through the middle of its square face, its normal the side kept.
bool cutPlaneOf(const TopoDS_Shape& shape, gp_Pln& plane) {
    TopExp_Explorer faces(shape, TopAbs_FACE);
    if (!faces.More()) return false;
    const TopoDS_Face face = TopoDS::Face(faces.Current());
    const BRepAdaptor_Surface surface(face, Standard_False);
    if (surface.GetType() != GeomAbs_Plane) return false;
    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    gp_Dir normal = surface.Plane().Axis().Direction();
    if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
    plane = gp_Pln(surface.Value((u0 + u1) / 2, (v0 + v1) / 2), normal);
    return true;
}

// ---------------------------------------------------------------------------
// Operations: one OpPanel each (fields, tabs, values), result computed live
// ---------------------------------------------------------------------------

SceneTree::SceneTree(DropRule rule, QWidget* parent) : QTreeWidget(parent), myRule(std::move(rule)) {}

/// The item the dragged ones would go under (null: the root), from the drop indicator.
void SceneTree::setLineage(std::function<lineage::Links()> links,
                           std::function<void(const std::vector<QTreeWidgetItem*>&)> clicked) {
    myLineage = std::move(links);
    myLineageClicked = std::move(clicked);
    viewport()->setMouseTracking(true);  // the arrow under the cursor
    auto repaint = [this] { viewport()->update(); };  // the whole height: the arrows cross rows
    connect(this, &QTreeWidget::itemSelectionChanged, this, repaint);
    connect(this, &QTreeWidget::currentItemChanged, this, repaint);
    connect(this, &QTreeWidget::itemExpanded, this, repaint);
    connect(this, &QTreeWidget::itemCollapsed, this, repaint);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, repaint);
}

void SceneTree::paintEvent(QPaintEvent* event) {
    QTreeWidget::paintEvent(event);
    if (!myLineage) return;
    QPainter painter(viewport());
    const auto arrows = lineage::arrows(this, myLineage());
    lineage::paint(painter, this, arrows, myHoveredArrow < int(arrows.size()) ? myHoveredArrow : -1);
}

void SceneTree::hoverArrow(int index) {
    if (index == myHoveredArrow) return;
    myHoveredArrow = index;
    if (index >= 0) viewport()->setCursor(Qt::PointingHandCursor);
    else viewport()->unsetCursor();
    viewport()->update();
}

void SceneTree::setHoverMark(QTreeWidgetItem* item) {
    if (item == myHoverMark) return;
    myHoverMark = item;
    viewport()->update();
}

void SceneTree::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() == Qt::NoButton) {
        QTreeWidgetItem* row = itemAt(shifted(event->position()).toPoint());
        if (row != myHoverRow) {
            myHoverRow = row;
            if (myHovered) myHovered(row);
        }
    }
    if (myLineage && event->buttons() == Qt::NoButton)
        hoverArrow(lineage::arrowAt(this, lineage::arrows(this, myLineage()), event->position().toPoint()));
    if (myArrowPressed) return;
    QTreeWidget::mouseMoveEvent(event);
}

void SceneTree::mousePressEvent(QMouseEvent* event) {
    if (myNameScroll > 0 && shifted(event->position()) != event->position()) {  // the names column as laid out
        QMouseEvent moved(event->type(), shifted(event->position()), event->scenePosition(), event->globalPosition(),
                          event->button(), event->buttons(), event->modifiers());
        QTreeWidget::mousePressEvent(&moved);
        return;
    }
    if (myLineage && event->button() == Qt::LeftButton) {
        const auto arrows = lineage::arrows(this, myLineage());
        const int i = lineage::arrowAt(this, arrows, event->position().toPoint());
        if (i >= 0) {  // an arrow: its object, not the row under it
            myArrowPressed = true;
            hoverArrow(-1);
            // The whole group: all the parents, or all the children.
            std::vector<QTreeWidgetItem*> group;
            for (const lineage::Arrow& a : arrows)
                if (a.parent == arrows[size_t(i)].parent) group.push_back(a.target);
            if (myLineageClicked) myLineageClicked(group);
            event->accept();
            return;
        }
    }
    QTreeWidget::mousePressEvent(event);
}

void SceneTree::mouseReleaseEvent(QMouseEvent* event) {
    if (myArrowPressed) {
        myArrowPressed = false;
        event->accept();
        return;
    }
    if (myNameScroll > 0 && shifted(event->position()) != event->position()) {
        QMouseEvent moved(event->type(), shifted(event->position()), event->scenePosition(), event->globalPosition(),
                          event->button(), event->buttons(), event->modifiers());
        QTreeWidget::mouseReleaseEvent(&moved);
        return;
    }
    QTreeWidget::mouseReleaseEvent(event);
}

void SceneTree::leaveEvent(QEvent* event) {
    hoverArrow(-1);
    if (myHoverRow) {
        myHoverRow = nullptr;
        if (myHovered) myHovered(nullptr);
    }
    QTreeWidget::leaveEvent(event);
}

void SceneTree::setMenuItem(QTreeWidgetItem* item) {
    if (item == myMenuItem) return;
    myMenuItem = item;
    viewport()->update();
}

void SceneTree::drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    if (myNameScroll <= 0) {
        QTreeWidget::drawRow(painter, option, index);
    } else {
        // The names column (branches, icon, name) drawn shifted left inside its own place; the
        // other columns where they are.
        const QRect names(columnViewportPosition(0), option.rect.y(), columnWidth(0), option.rect.height());
        painter->save();
        painter->setClipRegion(QRegion(option.rect) - names);
        QTreeWidget::drawRow(painter, option, index);
        painter->restore();
        painter->save();
        painter->setClipRect(names);
        painter->translate(-myNameScroll, 0);
        myNamesOnly = true;  // the other columns' icons, shifted too, would land among the names
        QTreeWidget::drawRow(painter, option, index);
        myNamesOnly = false;
        painter->restore();
    }
    if (!myMenuItem || itemFromIndex(index) != myMenuItem) return;
    painter->save();
    painter->setPen(QPen(palette().color(QPalette::Text), 1, Qt::DotLine));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(QRect(0, option.rect.y(), viewport()->width(), option.rect.height()).adjusted(0, 0, -1, -1));
    painter->restore();
}

QTreeWidgetItem* SceneTree::dropParent(QDropEvent* e) const {
    QTreeWidgetItem* at = itemAt(e->position().toPoint());
    if (!at) return nullptr;
    switch (dropIndicatorPosition()) {
        case OnItem: return at;
        case AboveItem:
        case BelowItem: return at->parent();
        default: return nullptr;
    }
}

void SceneTree::dragEnterEvent(QDragEnterEvent* e) {
    if (e->source() != this && e->mimeData()->hasUrls() && myUrlDrop) return e->acceptProposedAction();
    QTreeWidget::dragEnterEvent(e);
}

void SceneTree::dragMoveEvent(QDragMoveEvent* e) {
    if (e->source() != this && e->mimeData()->hasUrls() && myUrlDrop) {
        QTreeWidget::dragMoveEvent(e);  // (the drop indicator)
        return e->acceptProposedAction();
    }
    QTreeWidget::dragMoveEvent(e);  // updates the drop indicator
    if (e->isAccepted() && !myRule(selectedItems(), dropParent(e))) e->ignore();
}

void SceneTree::scrollTo(const QModelIndex& index, ScrollHint hint) {
    QModelIndex shown = index;  // the outermost folded folder above it, else itself
    for (QModelIndex up = index.parent(); up.isValid(); up = up.parent())
        if (!isExpanded(up)) shown = up;
    QTreeWidget::scrollTo(shown, hint);
}

void SceneTree::startDrag(Qt::DropActions) {
    QModelIndexList indexes;
    for (const QModelIndex& i : selectedIndexes())
        if (i.column() == 0) indexes << i;
    if (indexes.isEmpty()) return;
    QMimeData* data = model()->mimeData(indexes);
    if (!data) return;
    QStringList paths;
    for (QTreeWidgetItem* it : selectedItems()) {
        QStringList names{it->text(0)};
        for (QTreeWidgetItem* up = it->parent(); up; up = up->parent()) names.prepend(up->text(0));
        QString text = myDragPrefix + ":" + names.join('/');  // where it comes from (issues 131, 163)
        if (const qint64 uid = myUidOf ? myUidOf(it) : 0) text += ":" + QString::number(uid);  // the object's unique id
        paths << text;
    }
    data->setText(paths.join('\n'));
    auto* drag = new QDrag(this);
    drag->setMimeData(data);
    drag->exec(Qt::MoveAction | Qt::CopyAction, Qt::MoveAction);  // inside the tree: moved (dropEvent)
}

void SceneTree::dropEvent(QDropEvent* e) {
    if (e->source() != this && e->mimeData()->hasUrls() && myUrlDrop) {
        QStringList files;
        for (const QUrl& url : e->mimeData()->urls())
            if (url.isLocalFile()) files << url.toLocalFile();
        QTreeWidgetItem* parent = dropParent(e);
        e->acceptProposedAction();
        setDropIndicatorShown(false);
        setDropIndicatorShown(true);
        if (!files.isEmpty()) myUrlDrop(files, parent);
        return;
    }
    if (!myRule(selectedItems(), dropParent(e))) {
        e->ignore();
        return;
    }
    QTreeWidget::dropEvent(e);
}



// ---------------------------------------------------------------------------
// Looks per 3D view: each object has a "carrier" (its `ais`: selection and
// highlight, drawing nothing) and, per view, a drawing (a shadow Part with the
// view's look: visibility, display flags, transparency), shown in that view only.
// ---------------------------------------------------------------------------

/// Startup: the objects of the restored session are drawn once the window is shown.
void MainWindow::drawDeferred() {
    DLOG_SLOW("MainWindow::drawDeferred");
    if (!myDrawingsDeferred) return;
    myDrawingsDeferred = false;
    updateVisibility();
}

/// A parametric object's row: stale in red, a failed Update in red and underlined (its tooltip says why).
void applyRemakeStyle(QTreeWidgetItem* it, const Part* p) {
    if (it->data(kColName, kRoleHighlighted).toString() != p->highlight)
        it->setData(kColName, kRoleHighlighted, p->highlight.isEmpty() ? QVariant() : QVariant(p->highlight));
    // Out of date: the name in red; a failed Update: in red, underlined (bold is the target's).
    QFont f = it->font(kColName);
    const bool failed = p->hasRemake() && !p->remakeError.isEmpty();
    const bool stale = p->hasRemake() && p->stale;
    if (f.underline() || f.italic()) {
        f.setUnderline(false);
        f.setItalic(false);
        it->setFont(kColName, f);
    }
    // (a ghost: gray; the sketch being edited: blue)
    const QBrush brush = it->data(0, Qt::UserRole + 41).toBool() ? QBrush(QColor(0x2F, 0x5F, 0xD0))
                         : p->ghost                              ? QBrush(QColor(0x90, 0x90, 0x90))
                                                                 : QBrush();
    if (f.bold() != p->ghost) {
        f.setBold(p->ghost);
        it->setFont(kColName, f);
    }
    // A ghost is named after its operation (New box, Split...): what it is in the history.
    QString title = p->name;
    if (p->ghost && p->hasRemake()) {
        title = p->remake["op"].toString();
        if (title == "New primitive") title = "New " + p->remake["prim"].toString();
    }
    if (it->text(kColName) != title) it->setText(kColName, title);
    if (it->foreground(kColName) != brush && !it->data(0, Qt::UserRole + 40).toBool())  // (marked: white on #ff0055)
        it->setForeground(kColName, brush);
    it->setToolTip(kColName, failed  ? "Update failed: " + p->remakeError
                             : stale ? "Out of date: what it is made from changed (Update)"
                                     : QString());
}

void SceneTree::setNameScroll(int pixels) {
    const int value = std::clamp(pixels, 0, maxNameScroll());
    if (value == myNameScroll) return;
    myNameScroll = value;
    viewport()->update();
}

int SceneTree::maxNameScroll() const {
    // Every row shown when scrolled vertically (all its folders unfolded), its whole width.
    int widest = 0;
    const int indent = indentation();
    const int icon = iconSize().isValid() ? iconSize().width() : 16;
    for (QTreeWidgetItemIterator it(const_cast<SceneTree*>(this)); *it; ++it) {
        QTreeWidgetItem* item = *it;
        int depth = 0;
        bool shown = !item->isHidden();
        for (QTreeWidgetItem* up = item->parent(); up && shown; up = up->parent()) {
            shown = up->isExpanded() && !up->isHidden();
            ++depth;
        }
        if (!shown) continue;
        QFont f = item->font(0);
        f.setBold(true);  // (targets and labels are bold: the widest case)
        const int text = QFontMetrics(f).horizontalAdvance(item->text(0));
        widest = std::max(widest, indent * (depth + (rootIsDecorated() ? 1 : 0)) + icon + text + 16);
    }
    return std::max(0, widest - columnWidth(0));
}

void SceneTree::wheelEvent(QWheelEvent* event) {
    // Shift + wheel (or a sideways wheel): the names column sideways.
    const QPoint delta = event->angleDelta();
    const int sideways = (event->modifiers() & Qt::ShiftModifier) ? (delta.y() != 0 ? delta.y() : delta.x()) : delta.x();
    if (sideways != 0 && ((event->modifiers() & Qt::ShiftModifier) || delta.y() == 0)) {
        setNameScroll(myNameScroll - sideways / 3);
        event->accept();
        return;
    }
    QTreeWidget::wheelEvent(event);
}

QPointF SceneTree::shifted(const QPointF& pos) const {
    const int x0 = columnViewportPosition(0), w0 = columnWidth(0);
    if (myNameScroll <= 0 || pos.x() < x0 || pos.x() >= x0 + w0) return pos;
    return QPointF(std::min(pos.x() + myNameScroll, double(x0 + w0 - 1)), pos.y());
}

void SceneTree::mouseDoubleClickEvent(QMouseEvent* event) {
    QMouseEvent moved(event->type(), shifted(event->position()), event->scenePosition(), event->globalPosition(),
                      event->button(), event->buttons(), event->modifiers());
    if (event->button() == Qt::LeftButton && !itemAt(moved.position().toPoint()) && myVoidDoubleClicked) {
        myVoidDoubleClicked();  // (the void: the target unset)
        return;
    }
    QTreeWidget::mouseDoubleClickEvent(&moved);
}

bool SceneTree::edit(const QModelIndex& index, EditTrigger trigger, QEvent* event) {
    // Renaming: the names column scrolled to the item's start (its folders' indentation hidden).
    if (index.isValid() && index.column() == 0 && (trigger == AllEditTriggers || trigger == EditKeyPressed)) {
        int depth = 0;
        for (QModelIndex up = index.parent(); up.isValid(); up = up.parent()) ++depth;
        const int start = indentation() * depth;
        if (myNameScroll > start || myNameScroll + columnWidth(0) < start + 60) setNameScroll(start);
    }
    return QTreeWidget::edit(index, trigger, event);
}


