#include "Icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <array>
#include <cmath>
#include <functional>

namespace {

// All icons are drawn on a 64x64 logical canvas and rendered at several sizes.
using Painter = std::function<void(QPainter&)>;

QIcon render(const Painter& paint) {
    QIcon icon;
    for (int size : {16, 24, 32, 48, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 64.0, size / 64.0);
        paint(p);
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

bool isVisibleFace(V3d_TypeOfOrientation o) {
    return o == V3d_Zpos || o == V3d_Yneg || o == V3d_Xneg;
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

void paintTranslation(QPainter& p) {
    // Ghost cube, arrow, solid cube further.
    p.save();
    p.translate(-14, 10);
    p.scale(0.55, 0.55);
    QColor ghost(192, 191, 188, 110);
    drawIsoCube(p, ghost, ghost, ghost);
    p.restore();
    p.save();
    p.translate(22, -14);
    p.scale(0.6, 0.6);
    const QColor c(192, 191, 188);
    drawIsoCube(p, c.lighter(115), c, c.darker(125));
    p.restore();
    const QColor green(40, 160, 70);
    p.setPen(QPen(green, 5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(14, 44), QPointF(36, 30));
    drawArrowHead(p, QPointF(44, 25), QPointF(22, -14), green);
}

void paintRotation(QPainter& p) {
    p.save();
    p.translate(14, 14);
    p.scale(0.55, 0.55);
    const QColor c(192, 191, 188);
    drawIsoCube(p, c.lighter(115), c, c.darker(125));
    p.restore();
    // Circular arrow around the cube.
    const QColor green(40, 160, 70);
    p.setPen(QPen(green, 5, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(6, 6, 52, 52), 100 * 16, 250 * 16);
    drawArrowHead(p, QPointF(30, 7), QPointF(1, -0.15), green);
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

// --- View icons ---------------------------------------------------------------

void paintView(QPainter& p, V3d_TypeOfOrientation o) {
    const QColor face(225, 225, 225);
    if (o == V3d_XnegYnegZpos) {
        // Iso: whole cube highlighted.
        drawIsoCube(p, kHighlight.lighter(140), kHighlight, kHighlight.darker(130));
        return;
    }
    if (!isVisibleFace(o)) {
        // Hidden face: draw it first, the translucent cube on top, then its dashed outline.
        drawFace(p, cubeFace(o), kHighlight, Qt::NoPen);
        QColor glass = face;
        glass.setAlpha(150);
        drawIsoCube(p, glass, glass, glass);
        QPen dashed(kHighlight.darker(150), 2.0, Qt::DashLine);
        drawFace(p, cubeFace(o), Qt::NoBrush, dashed);
    } else {
        drawIsoCube(p, face, face.darker(110), face.darker(125));
        drawFace(p, cubeFace(o), kHighlight, outlinePen());
    }
}

void paintFitAll(QPainter& p) {
    // Corner brackets around a small cube.
    p.save();
    p.translate(32, 32);
    p.scale(0.55, 0.55);
    p.translate(-32, -32);
    const QColor c(200, 200, 200);
    drawIsoCube(p, c.lighter(115), c, c.darker(120));
    p.restore();
    p.setPen(QPen(kHighlight, 4.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.setBrush(Qt::NoBrush);
    const double a = 6, b = 58, l = 15;
    for (auto [x, dx] : {std::pair{a, 1.0}, {b, -1.0}})
        for (auto [y, dy] : {std::pair{a, 1.0}, {b, -1.0}}) {
            QPointF pts[] = {{x, y + dy * l}, {x, y}, {x + dx * l, y}};
            p.drawPolyline(pts, 3);
        }
}

void paintHover(QPainter& p) {
    // A cube highlighted in cyan (like the hover highlight) with a mouse cursor on it.
    p.save();
    p.translate(-4, -4);
    p.scale(0.85, 0.85);
    const QColor cyan(0, 200, 230);
    drawIsoCube(p, cyan.lighter(140), cyan, cyan.darker(130));
    p.restore();
    QPainterPath arrow;
    arrow.moveTo(30, 26);
    arrow.lineTo(30, 58);
    arrow.lineTo(38, 50);
    arrow.lineTo(44, 62);
    arrow.lineTo(50, 59);
    arrow.lineTo(44, 47);
    arrow.lineTo(55, 47);
    arrow.closeSubpath();
    p.setPen(outlinePen(2.5));
    p.setBrush(Qt::white);
    p.drawPath(arrow);
}

/// Small cube in the lower-left corner with a green arrow: towards the cube
/// (import) or away from it (export).
void paintTransfer(QPainter& p, bool incoming) {
    p.save();
    p.translate(-8, 8);
    p.scale(0.7, 0.7);
    const QColor c(200, 200, 200);
    drawIsoCube(p, c.lighter(115), c, c.darker(120));
    p.restore();

    const QColor green(40, 160, 70);
    QPointF from(58, 6), to(30, 34);
    if (!incoming) std::swap(from, to);
    QPen pen(green, 6, Qt::SolidLine, Qt::RoundCap);
    p.setPen(pen);
    const QPointF dir = (to - from) / std::hypot(to.x() - from.x(), to.y() - from.y());
    p.drawLine(from, to - dir * 8);
    // Arrow head.
    const QPointF n(-dir.y(), dir.x());
    QPointF head[] = {to, to - dir * 14 + n * 9, to - dir * 14 - n * 9};
    p.setPen(Qt::NoPen);
    p.setBrush(green);
    p.drawPolygon(head, 3);
}

void paintDisplayMode(QPainter& p, DisplayMode mode) {
    const QColor c(120, 160, 220);
    switch (mode) {
        case DisplayMode::ShadedWithEdges:
            drawIsoCube(p, c.lighter(130), c, c.darker(130));
            break;
        case DisplayMode::Shaded: {
            const QPen none(Qt::NoPen);
            drawFace(p, cubeFace(V3d_Xneg), c, none);
            drawFace(p, cubeFace(V3d_Yneg), c.darker(130), none);
            drawFace(p, cubeFace(V3d_Zpos), c.lighter(130), none);
            break;
        }
        case DisplayMode::Wireframe:
            // Hidden edges thin and dashed, visible edges solid.
            for (V3d_TypeOfOrientation f : {V3d_Zneg, V3d_Ypos, V3d_Xpos})
                drawFace(p, cubeFace(f), Qt::NoBrush, QPen(kOutline, 1.2, Qt::DashLine));
            for (V3d_TypeOfOrientation f : {V3d_Yneg, V3d_Xneg, V3d_Zpos})
                drawFace(p, cubeFace(f), Qt::NoBrush, outlinePen(3.0));
            break;
    }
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

QIcon primitive(PrimKind kind) {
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
        case PrimKind::Compound: return render(paintCompound);
        case PrimKind::Imported: break;
    }
    return {};
}

QIcon view(V3d_TypeOfOrientation orientation) {
    return render([orientation](QPainter& p) { paintView(p, orientation); });
}

QIcon subShapeType(TopAbs_ShapeEnum type) {
    return render([type](QPainter& p) { paintSubShapeType(p, type); });
}

QIcon translation() {
    return render(paintTranslation);
}

QIcon rotation() {
    return render(paintRotation);
}

QIcon fitSelected() {
    // Like "fit all", with the cube highlighted (the selection).
    return render([](QPainter& p) {
        p.save();
        p.translate(32, 32);
        p.scale(0.55, 0.55);
        p.translate(-32, -32);
        drawIsoCube(p, kHighlight.lighter(140), kHighlight, kHighlight.darker(130));
        p.restore();
        p.setPen(QPen(kHighlight.darker(120), 4.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(Qt::NoBrush);
        const double a = 6, b = 58, l = 15;
        for (auto [x, dx] : {std::pair{a, 1.0}, {b, -1.0}})
            for (auto [y, dy] : {std::pair{a, 1.0}, {b, -1.0}}) {
                QPointF pts[] = {{x, y + dy * l}, {x, y}, {x + dx * l, y}};
                p.drawPolyline(pts, 3);
            }
    });
}

QIcon fitAll() {
    return render(paintFitAll);
}

QIcon hover() {
    return render(paintHover);
}

QIcon displayMode(DisplayMode mode) {
    return render([mode](QPainter& p) { paintDisplayMode(p, mode); });
}

QIcon eye(EyeState state) {
    // Built once: used for every row of the scene tree.
    static const QIcon visible = render([](QPainter& p) { paintEye(p, QColor(40, 40, 40)); });
    static const QIcon byParent = render([](QPainter& p) { paintEye(p, QColor(115, 115, 115)); });
    static const QIcon hidden = render([](QPainter& p) { paintEye(p, QColor(190, 190, 190)); });
    switch (state) {
        case EyeState::Visible: return visible;
        case EyeState::HiddenByParent: return byParent;
        case EyeState::Hidden: return hidden;
    }
    return visible;
}

QIcon importShape() {
    return render([](QPainter& p) { paintTransfer(p, true); });
}

QIcon exportShape() {
    return render([](QPainter& p) { paintTransfer(p, false); });
}

}  // namespace icons
