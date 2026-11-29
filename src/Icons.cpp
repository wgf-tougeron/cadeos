#include "Icons.h"

#include "PixelIcons.h"

#include <QPainter>
#include <QLinearGradient>
#include <QPainterPath>
#include <QPixmap>
#include <array>
#include <cmath>
#include <functional>

namespace {

// All icons are drawn on a 64x64 logical canvas and rendered at several sizes.
using Painter = std::function<void(QPainter&)>;

bool gPixelated = true;  // preference: crisp icons (no anti-aliasing), or smooth ones

// Every toolbar size gets its own pixmap (a scaled one would be blurred).
constexpr int kIconSizes[] = {16, 20, 22, 24, 28, 32, 40, 48, 64};

QIcon render(const Painter& paint) {
    QIcon icon;
    for (int size : kIconSizes) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, !gPixelated);
        p.scale(size / 64.0, size / 64.0);
        paint(p);
        icon.addPixmap(pm);
    }
    return icon;
}

/// A pixel-art icon (24 x 24): scaled by whole factors without smoothing (crisp at
/// 24, 48...), centered; smaller sizes are smooth reductions.
QIcon renderPixels(const QImage& image) {
    QIcon icon;
    for (int size : kIconSizes) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        const int factor = size / pixelicons::kSize;
        const QImage scaled = factor >= 1 ? image.scaled(image.size() * factor, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                                          : image.scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.drawImage((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

const QColor kOutline(40, 40, 40);
const QColor kHighlight(60, 130, 220);

QPen outlinePen(double width = 2.5) {
    QPen pen(kOutline, width);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    return pen;
}

QLinearGradient sideGradient(const QColor& base, double x0, double x1) {
    QLinearGradient g(x0, 0, x1, 0);
    g.setColorAt(0.0, base.lighter(130));
    g.setColorAt(1.0, base.darker(130));
    return g;
}

// --- Isometric unit cube ----------------------------------------------------
// Projection matching the "Iso" view (V3d_XnegYnegZpos): X goes right-up,
// Y goes left-up, Z goes up. Visible faces are -X (left), -Y (right), +Z (top).

QPointF iso(double x, double y, double z) {
    const double s = 26.0;  // edge length in pixels
    return QPointF(32 + (x - y) * 0.866 * s, 32 + (1.0 - (x + y) * 0.5 - z) * s);
}

using Face = std::array<QPointF, 4>;

Face cubeFace(V3d_TypeOfOrientation o) {
    switch (o) {
        case V3d_Zpos: return {iso(0, 0, 1), iso(1, 0, 1), iso(1, 1, 1), iso(0, 1, 1)};
        case V3d_Zneg: return {iso(0, 0, 0), iso(1, 0, 0), iso(1, 1, 0), iso(0, 1, 0)};
        case V3d_Yneg: return {iso(0, 0, 0), iso(1, 0, 0), iso(1, 0, 1), iso(0, 0, 1)};
        case V3d_Ypos: return {iso(0, 1, 0), iso(1, 1, 0), iso(1, 1, 1), iso(0, 1, 1)};
        case V3d_Xpos: return {iso(1, 0, 0), iso(1, 1, 0), iso(1, 1, 1), iso(1, 0, 1)};
        case V3d_Xneg: return {iso(0, 0, 0), iso(0, 1, 0), iso(0, 1, 1), iso(0, 0, 1)};
        default: return {};
    }
}

void drawFace(QPainter& p, const Face& f, const QBrush& brush, const QPen& pen) {
    p.setBrush(brush);
    p.setPen(pen);
    p.drawPolygon(f.data(), 4);
}

/// Cube seen in the iso view: top, left (-X) and right (-Y) faces.
void drawIsoCube(QPainter& p, const QColor& top, const QColor& left, const QColor& right) {
    drawFace(p, cubeFace(V3d_Xneg), left, outlinePen());
    drawFace(p, cubeFace(V3d_Yneg), right, outlinePen());
    drawFace(p, cubeFace(V3d_Zpos), top, outlinePen());
}

// --- Primitives ---------------------------------------------------------------

void paintPoint(QPainter& p) {
    p.setPen(Qt::NoPen);
    p.setBrush(kOutline);
    p.drawEllipse(QPointF(32, 32), 13, 13);
}

void paintVector(QPainter& p) {
    const QColor c = kOutline;
    p.setPen(QPen(c, 4.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(10, 54), QPointF(46, 18));
    // Wireframe arrow head.
    p.setPen(QPen(c, 2.5, Qt::SolidLine, Qt::RoundCap));
    const QPointF tip(56, 8), b1(36, 16), b2(48, 28);
    p.drawLine(tip, b1);
    p.drawLine(tip, b2);
    p.drawLine(tip, (b1 + b2) / 2);
    p.setBrush(Qt::NoBrush);
    p.drawLine(b1, b2);
}

void paintEdge(QPainter& p) {
    p.setPen(QPen(kOutline, 4.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(12, 50), QPointF(52, 14));
    p.setPen(Qt::NoPen);
    p.setBrush(kOutline);
    p.drawEllipse(QPointF(12, 50), 6, 6);
    p.drawEllipse(QPointF(52, 14), 6, 6);
}

void paintWire(QPainter& p) {
    const QPointF pts[] = {{8, 50}, {24, 22}, {42, 40}, {56, 12}};
    p.setPen(QPen(kOutline, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(pts, 4);
    p.setPen(Qt::NoPen);
    p.setBrush(kOutline);
    for (const QPointF& v : pts) p.drawEllipse(v, 4.5, 4.5);
}

void paintFace(QPainter& p) {
    const QPointF quad[] = {{6, 40}, {30, 20}, {58, 24}, {34, 46}};
    p.setPen(outlinePen());
    p.setBrush(QColor(192, 191, 188));
    p.drawPolygon(quad, 4);
}

void paintShell(QPainter& p) {
    // Only two faces sharing an edge, seen from the inside (a floor and a back
    // wall): it reads as a thin, hollow surface, not as a solid.
    const QColor c(192, 191, 188);
    drawFace(p, cubeFace(V3d_Ypos), c.darker(120), outlinePen());
    drawFace(p, cubeFace(V3d_Zneg), c, outlinePen());
}

void paintSolid(QPainter& p) {
    const QColor c(192, 191, 188);
    drawIsoCube(p, c.lighter(115), c, c.darker(125));
}

void paintCompSolid(QPainter& p) {
    // Two blocks side by side sharing a face (its edges dashed).
    const QColor a(192, 191, 188), b(150, 170, 200);
    auto face = [&](std::array<QPointF, 4> f, const QColor& c) { drawFace(p, f, c, outlinePen()); };
    for (int k = 0; k < 2; ++k) {
        const double x0 = k * 0.5, x1 = x0 + 0.5;
        const QColor c = k == 0 ? a : b;
        face({iso(x0, 0, 0), iso(x1, 0, 0), iso(x1, 0, 1), iso(x0, 0, 1)}, c);  // front (-Y)
        face({iso(x0, 0, 1), iso(x1, 0, 1), iso(x1, 1, 1), iso(x0, 1, 1)}, c.lighter(115));  // top
        if (k == 0) face({iso(0, 0, 0), iso(0, 1, 0), iso(0, 1, 1), iso(0, 0, 1)}, c.darker(125));
    }
    QPen dashed = outlinePen(2.5);
    dashed.setDashPattern({2, 1.5});
    p.setPen(dashed);
    p.drawLine(iso(0.5, 0, 0), iso(0.5, 0, 1));
    p.drawLine(iso(0.5, 0, 1), iso(0.5, 1, 1));
}

void paintCompound(QPainter& p) {
    p.save();
    p.translate(-8, -6);
    p.scale(0.7, 0.7);
    paintSolid(p);
    p.restore();
    QRadialGradient g(QPointF(42, 40), 18);
    g.setColorAt(0.0, QColor(235, 235, 232));
    g.setColorAt(1.0, QColor(150, 149, 146));
    p.setPen(outlinePen());
    p.setBrush(g);
    p.drawEllipse(QPointF(44, 44), 16, 16);
}

void drawArrowHead(QPainter& p, const QPointF& tip, const QPointF& dir, const QColor& c) {
    const double len = std::hypot(dir.x(), dir.y());
    const QPointF d = dir / len, n(-d.y(), d.x());
    QPointF head[] = {tip, tip - d * 13 + n * 8, tip - d * 13 - n * 8};
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPolygon(head, 3);
}

void paintSubShapeType(QPainter& p, TopAbs_ShapeEnum type) {
    const QColor light(235, 235, 235);
    if (type == TopAbs_SOLID) {
        drawIsoCube(p, kHighlight.lighter(140), kHighlight, kHighlight.darker(130));
        return;
    }
    drawIsoCube(p, light, light.darker(110), light.darker(125));
    if (type == TopAbs_FACE) {
        drawFace(p, cubeFace(V3d_Yneg), kHighlight, outlinePen());
    } else if (type == TopAbs_EDGE) {
        p.setPen(QPen(kHighlight, 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(iso(1, 0, 0), iso(1, 0, 1));
    } else if (type == TopAbs_VERTEX) {
        p.setPen(Qt::NoPen);
        p.setBrush(kHighlight);
        for (const QPointF& v : {iso(0, 0, 1), iso(1, 0, 1), iso(1, 1, 1), iso(0, 1, 1),
                                 iso(0, 0, 0), iso(1, 0, 0), iso(0, 1, 0)})
            p.drawEllipse(v, 6, 6);
    }
}

void paintBox(QPainter& p) {
    const QColor c(215, 175, 70);
    drawIsoCube(p, c.lighter(125), c, c.darker(125));
}

void paintCylinder(QPainter& p) {
    const QColor c(90, 140, 210);
    const QRectF top(14, 6, 36, 14), bottom(14, 44, 36, 14);
    QPainterPath body;
    body.moveTo(14, 13);
    body.lineTo(14, 51);
    body.arcTo(bottom, 180, 180);
    body.lineTo(50, 13);
    body.closeSubpath();
    p.setPen(outlinePen());
    p.setBrush(sideGradient(c, 14, 50));
    p.drawPath(body);
    p.setBrush(c.lighter(140));
    p.drawEllipse(top);
}

void paintSphere(QPainter& p) {
    QRadialGradient g(QPointF(25, 23), 30);
    g.setColorAt(0.0, QColor(200, 235, 180));
    g.setColorAt(1.0, QColor(70, 140, 60));
    p.setPen(outlinePen());
    p.setBrush(g);
    p.drawEllipse(QPointF(32, 32), 25, 25);
    // Equator, to suggest volume.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kOutline, 1.2, Qt::DashLine));
    p.drawEllipse(QRectF(7, 26, 50, 12));
}

void paintCone(QPainter& p) {
    const QColor c(220, 130, 100);
    const QRectF base(10, 44, 44, 14);
    QPainterPath body;
    body.moveTo(32, 5);
    body.lineTo(10, 51);
    body.arcTo(base, 180, 180);
    body.closeSubpath();
    p.setPen(outlinePen());
    p.setBrush(sideGradient(c, 10, 54));
    p.drawPath(body);
}

void paintTorus(QPainter& p) {
    QPainterPath ring;
    ring.addEllipse(QRectF(5, 16, 54, 32));
    ring.addEllipse(QRectF(21, 26, 22, 10));  // hole (odd-even fill)
    QLinearGradient g(0, 16, 0, 48);
    g.setColorAt(0.0, QColor(200, 175, 235));
    g.setColorAt(1.0, QColor(120, 90, 170));
    p.setPen(outlinePen());
    p.setBrush(g);
    p.drawPath(ring);
}

void paintEye(QPainter& p, const QColor& c) {
    QPainterPath almond;
    almond.moveTo(4, 32);
    almond.quadTo(32, 4, 60, 32);
    almond.quadTo(32, 60, 4, 32);
    p.setPen(QPen(c, 4.5));
    p.setBrush(Qt::NoBrush);
    p.drawPath(almond);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(QPointF(32, 32), 10, 10);
}

}  // namespace

namespace icons {

void setPixelated(bool pixelated) {
    gPixelated = pixelated;
}

QIcon circle() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Circle));
}

QIcon disk() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Disk));
}

QIcon arc() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Arc));
}

QIcon rectangle() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Rectangle));
}

QIcon changeColor() {
    return renderPixels(pixelicons::changeColor());
}

QIcon randomColors() {
    return renderPixels(pixelicons::randomColors());
}

QIcon selectionAdd() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SelectAdd));
}

QIcon selectionRemove() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SelectRemove));
}

QIcon selectionEmpty() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SelectEmpty));
}

QIcon circleSelection() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::CircleSelection));
}

QIcon rotationCenter(bool reset) {
    return renderPixels(pixelicons::rotationCenter(reset));
}

QIcon channel(int number, const QColor& color) {
    return renderPixels(pixelicons::channel(number, color));
}

QIcon detach() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Detach));
}

QIcon transparency() {
    return renderPixels(pixelicons::transparency());
}

QIcon deflection() {
    return renderPixels(pixelicons::deflection());
}

void paintApplicationCube(QPainter& p, const QPointF& center, double size) {
    auto iso = [&](double x, double y, double z) {
        return center + QPointF((x - y) * 0.866 * size, ((x + y) * 0.5 - z) * size);
    };
    auto gradient = [](const QPolygonF& q, const char* from, const char* to) {
        QLinearGradient g(q.boundingRect().topLeft(), q.boundingRect().bottomRight());
        g.setColorAt(0, QColor(from));
        g.setColorAt(1, QColor(to));
        return g;
    };
    auto slab = [&](double z0, double z1) {
        QPolygonF top, left, right;
        top << iso(-.5, -.5, z1) << iso(.5, -.5, z1) << iso(.5, .5, z1) << iso(-.5, .5, z1);
        left << iso(-.5, .5, z1) << iso(.5, .5, z1) << iso(.5, .5, z0) << iso(-.5, .5, z0);
        right << iso(.5, .5, z1) << iso(.5, -.5, z1) << iso(.5, -.5, z0) << iso(.5, .5, z0);
        p.setPen(Qt::NoPen);
        p.setBrush(gradient(top, "#E4ECFF", "#A9C0FF"));
        p.drawPolygon(top);
        p.setBrush(gradient(left, "#7FA0FF", "#4A6EE8"));
        p.drawPolygon(left);
        p.setBrush(gradient(right, "#3E5CCB", "#22377F"));
        p.drawPolygon(right);
    };
    slab(-.5, -1.0 / 6);  // the lower third first: the upper one is in front of it
    slab(1.0 / 6, .5);
}

QIcon application() {
    QIcon icon;
    for (int size : {16, 22, 24, 32, 48, 64, 128, 256, 512}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        paintApplicationCube(p, QPointF(size / 2.0, size / 2.0), size * 0.45);  // about 90 % of the height
        p.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

QIcon connections() {
    return renderPixels(pixelicons::connections());
}

QIcon pick() {
    return render([](QPainter& p) {
        QPainterPath arrow;  // classic mouse pointer
        arrow.moveTo(16, 6);
        arrow.lineTo(16, 50);
        arrow.lineTo(27, 40);
        arrow.lineTo(35, 58);
        arrow.lineTo(43, 54);
        arrow.lineTo(35, 37);
        arrow.lineTo(50, 37);
        arrow.closeSubpath();
        p.setPen(outlinePen(4));
        p.setBrush(Qt::white);
        p.drawPath(arrow);
    });
}

QIcon shapeType(PrimKind kind) {
    switch (kind) {
        case PrimKind::Point: return render(paintPoint);
        case PrimKind::Vector: return render(paintVector);
        case PrimKind::Box: return render(paintBox);
        case PrimKind::Cylinder: return render(paintCylinder);
        case PrimKind::Sphere: return render(paintSphere);
        case PrimKind::Cone: return render(paintCone);
        case PrimKind::Torus: return render(paintTorus);
        case PrimKind::Edge: return render(paintEdge);
        case PrimKind::Wire: return render(paintWire);
        case PrimKind::Face: return render(paintFace);
        case PrimKind::Shell: return render(paintShell);
        case PrimKind::Solid: return render(paintSolid);
        case PrimKind::CompSolid: return render(paintCompSolid);
        case PrimKind::Compound: return render(paintCompound);
        case PrimKind::Imported: break;
        case PrimKind::Measure:
            return render([](QPainter& p) {
                // A dimension line with two arrows and its extension lines.
                const QColor c(26, 58, 143);
                p.setPen(QPen(c, 3, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(8, 14), QPointF(8, 52));
                p.drawLine(QPointF(56, 14), QPointF(56, 52));
                p.drawLine(QPointF(12, 40), QPointF(52, 40));
                drawArrowHead(p, QPointF(9, 40), QPointF(-1, 0), c);
                drawArrowHead(p, QPointF(55, 40), QPointF(1, 0), c);
                p.setFont(QFont("Sans", 16, QFont::Bold));
                p.drawText(QRectF(8, 8, 48, 28), Qt::AlignCenter, "12");
            });
    }
    return {};
}

QIcon primitive(PrimKind kind) {
    using I = pixelicons::Icon;
    switch (kind) {
        case PrimKind::Point: return renderPixels(pixelicons::icon(I::Point));
        case PrimKind::Vector: return renderPixels(pixelicons::icon(I::Vector));
        case PrimKind::Box: return renderPixels(pixelicons::icon(I::Box));
        case PrimKind::Cylinder: return renderPixels(pixelicons::icon(I::Cylinder));
        case PrimKind::Sphere: return renderPixels(pixelicons::icon(I::Sphere));
        case PrimKind::Cone: return renderPixels(pixelicons::icon(I::Cone));
        case PrimKind::Torus: return renderPixels(pixelicons::icon(I::Torus));
        case PrimKind::Edge: return renderPixels(pixelicons::icon(I::NewEdge));
        case PrimKind::Wire: return renderPixels(pixelicons::icon(I::NewWire));
        case PrimKind::Face: return renderPixels(pixelicons::icon(I::NewFace));
        case PrimKind::Shell: return renderPixels(pixelicons::icon(I::NewShell));
        case PrimKind::Solid: return renderPixels(pixelicons::icon(I::NewSolid));
        case PrimKind::CompSolid: return renderPixels(pixelicons::icon(I::NewCompSolid));
        case PrimKind::Compound: return renderPixels(pixelicons::icon(I::NewCompound));
        case PrimKind::Measure: return renderPixels(pixelicons::icon(I::Distance));
        case PrimKind::Imported: break;
    }
    return {};
}

QIcon measure(int type) {
    using I = pixelicons::Icon;
    return renderPixels(pixelicons::icon(type == 1 ? I::Angle : type == 2 ? I::Radius : I::Distance));
}
QIcon newFolder() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::NewFolder));
}
QIcon newStudy() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::NewStudy));
}
QIcon openStudy() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::OpenStudy));
}
QIcon saveStudy() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Save));
}

QIcon view(V3d_TypeOfOrientation orientation) {
    return renderPixels(pixelicons::view(orientation));
}

QIcon subShapeType(TopAbs_ShapeEnum type) {
    using I = pixelicons::Icon;
    switch (type) {
        case TopAbs_VERTEX: return renderPixels(pixelicons::icon(I::SelectVertices));
        case TopAbs_EDGE: return renderPixels(pixelicons::icon(I::SelectEdges));
        case TopAbs_FACE: return renderPixels(pixelicons::icon(I::SelectFaces));
        case TopAbs_SOLID: return renderPixels(pixelicons::icon(I::SelectSolids));
        case TopAbs_SHAPE: return renderPixels(pixelicons::icon(I::SelectObjects));  // whole objects
        default: return render([type](QPainter& p) { paintSubShapeType(p, type); });
    }
}

QIcon translation() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Translation));
}

QIcon moveTo() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::MoveTo));
}

QIcon rotation() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Rotation));
}

QIcon fitSelected() {
    return renderPixels(pixelicons::fit(true));
}

QIcon fitAll() {
    return renderPixels(pixelicons::fit(false));
}

QIcon hover() {
    return renderPixels(pixelicons::hover());
}

QIcon displayFlag(int flag) {
    return renderPixels(pixelicons::displayFlag(flag));
}

QIcon displayMode(DisplayMode mode) {
    return renderPixels(pixelicons::displayMode(mode == DisplayMode::Wireframe ? 0 : mode == DisplayMode::Shaded ? 1 : 2));
}

QIcon eye(EyeState state) {
    // Built once: used for every row of the scene tree.
    static const QIcon visible = render([](QPainter& p) { paintEye(p, QColor(40, 40, 40)); });
    static const QIcon byParent = render([](QPainter& p) { paintEye(p, QColor(115, 115, 115)); });
    static const QIcon hidden = render([](QPainter& p) { paintEye(p, QColor(190, 190, 190)); });
    static const QIcon partly = render([](QPainter& p) {
        paintEye(p, QColor(40, 40, 40));
        p.setClipRect(QRectF(32, 0, 32, 64));  // right half: light gray
        p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        p.fillRect(QRectF(32, 0, 32, 64), QColor(190, 190, 190));
    });
    switch (state) {
        case EyeState::Visible: return visible;
        case EyeState::HiddenByParent: return byParent;
        case EyeState::Hidden: return hidden;
        case EyeState::PartlyHidden: return partly;
    }
    return visible;
}

QIcon check(EyeState state) {
    auto paint = [](const QColor& c) {
        return render([c](QPainter& p) {
            p.setPen(QPen(c, 7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            const QPointF tick[] = {{12, 34}, {26, 48}, {52, 16}};
            p.drawPolyline(tick, 3);
        });
    };
    static const QIcon on = paint(QColor(40, 40, 40));
    static const QIcon byParent = paint(QColor(115, 115, 115));
    static const QIcon off = paint(QColor(190, 190, 190));
    switch (state) {
        case EyeState::Visible:
        case EyeState::PartlyHidden: return on;
        case EyeState::HiddenByParent: return byParent;
        case EyeState::Hidden: return off;
    }
    return on;
}

QIcon block() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Block));
}

QIcon filling() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Filling));
}

QIcon extrusion() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Extrusion));
}

QIcon revolution() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Revolution));
}

QIcon scale() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Scale));
}

QIcon removeSubShapes() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::RemoveSubShapes));
}
QIcon addSubShapes() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::AddSubShapes));
}

QIcon split() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Split));
}

QIcon fuse() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Fuse));
}
QIcon common() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Common));
}
QIcon cut() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Cut));
}

QIcon projection() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Projection));
}

QIcon normal() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Normal));
}

QIcon closestPoints() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::ClosestPoints));
}

QIcon duplicate() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Duplicate));
}

QIcon importShape() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Import));
}

QIcon exportShape() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Export));
}

}  // namespace icons
