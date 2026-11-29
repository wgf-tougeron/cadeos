#include "Icons.h"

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

void setPixelated(bool pixelated) {
    gPixelated = pixelated;
}

QIcon circle() {
    return render([](QPainter& p) {
        p.setPen(QPen(kOutline, 4.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(32, 32), 24, 24);
    });
}

QIcon disk() {
    return render([](QPainter& p) {
        p.setPen(outlinePen());
        p.setBrush(QColor(192, 191, 188));
        p.drawEllipse(QPointF(32, 32), 25, 25);
    });
}

QIcon arc() {
    return render([](QPainter& p) {
        p.setPen(QPen(kOutline, 4.5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(8, 14, 48, 48), 10 * 16, 160 * 16);  // Qt angles: 1/16 degree
        p.setPen(Qt::NoPen);
        p.setBrush(kOutline);
        const double r = 24, cx = 32, cy = 38;
        for (double deg : {10.0, 170.0})
            p.drawEllipse(QPointF(cx + r * std::cos(deg * M_PI / 180), cy - r * std::sin(deg * M_PI / 180)), 5, 5);
    });
}

QIcon rectangle() {
    return render([](QPainter& p) {
        p.setPen(outlinePen());
        p.setBrush(QColor(192, 191, 188));
        p.drawRect(QRectF(8, 16, 48, 32));
    });
}

QIcon changeColor() {
    return render([](QPainter& p) {
        // Three overlapping color drops.
        const std::pair<QPointF, QColor> drops[] = {{{24, 24}, QColor(220, 60, 50)},
                                                    {{40, 24}, QColor(60, 160, 70)},
                                                    {{32, 40}, QColor(50, 100, 210)}};
        p.setPen(outlinePen(2.5));
        for (const auto& [c, color] : drops) {
            p.setBrush(color);
            p.drawEllipse(c, 15, 15);
        }
    });
}

QIcon randomColors() {
    return render([](QPainter& p) {
        // A 3 x 3 grid of the palette's first colors.
        const QColor colors[] = {QColor(255, 0, 0),   QColor(0, 0, 255),   QColor(0, 255, 0),
                                 QColor(0, 255, 255), QColor(255, 0, 128), QColor(255, 128, 0),
                                 QColor(255, 255, 0), QColor(235, 235, 235), QColor(20, 20, 20)};
        p.setPen(outlinePen(2));
        for (int i = 0; i < 9; ++i) {
            p.setBrush(colors[i]);
            p.drawRect(QRectF(5 + (i % 3) * 18, 5 + (i / 3) * 18, 17, 17));
        }
    });
}

namespace {
void paintPointer(QPainter& p) {
    QPainterPath arrow;
    arrow.moveTo(8, 4);
    arrow.lineTo(8, 42);
    arrow.lineTo(17, 34);
    arrow.lineTo(24, 50);
    arrow.lineTo(31, 47);
    arrow.lineTo(24, 31);
    arrow.lineTo(37, 31);
    arrow.closeSubpath();
    p.setPen(outlinePen(3.5));
    p.setBrush(Qt::white);
    p.drawPath(arrow);
}
void paintSign(QPainter& p, bool plus, const QColor& color) {
    p.setPen(QPen(color, 7, Qt::SolidLine, Qt::FlatCap));
    p.drawLine(QPointF(38, 47), QPointF(60, 47));
    if (plus) p.drawLine(QPointF(49, 36), QPointF(49, 58));
}
}  // namespace

QIcon selectionAdd() {
    return render([](QPainter& p) {
        paintPointer(p);
        paintSign(p, true, QColor(30, 140, 60));
    });
}

QIcon selectionRemove() {
    return render([](QPainter& p) {
        paintPointer(p);
        paintSign(p, false, QColor(200, 40, 40));
    });
}

QIcon selectionEmpty() {
    return render([](QPainter& p) {
        QPen dashed(kOutline, 3, Qt::DashLine);
        p.setPen(dashed);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(6, 6, 40, 40));
        p.setPen(QPen(QColor(200, 40, 40), 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(36, 36), QPointF(58, 58));
        p.drawLine(QPointF(58, 36), QPointF(36, 58));
    });
}

QIcon circleSelection() {
    return render([](QPainter& p) {
        // A brush circle over selected dots.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(221, 102, 37));
        for (const QPointF& d : {QPointF(24, 26), QPointF(36, 22), QPointF(30, 38), QPointF(42, 36)})
            p.drawEllipse(d, 4.5, 4.5);
        p.setBrush(kOutline);
        for (const QPointF& d : {QPointF(10, 52), QPointF(54, 10), QPointF(56, 54)}) p.drawEllipse(d, 4, 4);
        p.setPen(QPen(kOutline, 3.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(32, 31), 20, 20);
    });
}

QIcon rotationCenter(bool reset) {
    return render([reset](QPainter& p) {
        // A curved arrow around a target.
        p.setPen(QPen(kOutline, 4, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(8, 8, 48, 48), 30 * 16, 280 * 16);
        const QPointF tip(32 + 24 * std::cos(30 * M_PI / 180), 32 - 24 * std::sin(30 * M_PI / 180));
        p.drawLine(tip, tip + QPointF(-10, -2));
        p.drawLine(tip, tip + QPointF(1, 10));
        const QColor red(210, 40, 40);
        p.setPen(QPen(red, 4));
        p.drawEllipse(QPointF(32, 32), 7, 7);
        p.drawLine(QPointF(32, 20), QPointF(32, 44));
        p.drawLine(QPointF(20, 32), QPointF(44, 32));
        if (reset) {
            p.setPen(QPen(kOutline, 5, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(40, 40), QPointF(58, 58));
            p.drawLine(QPointF(58, 40), QPointF(40, 58));
        }
    });
}

QIcon channel(int number, const QColor& color) {
    return render([number, color](QPainter& p) {
        p.setPen(outlinePen(3));
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6, 6, 52, 52), 8, 8);
        QFont font("Sans");
        font.setPixelSize(40);
        font.setBold(true);
        p.setFont(font);
        p.setPen(color.lightness() > 150 ? Qt::black : Qt::white);
        p.drawText(QRectF(6, 6, 52, 52), Qt::AlignCenter, QString::number(number));
    });
}

QIcon detach() {
    return render([](QPainter& p) {
        // A cube losing its top face, which goes up.
        const QColor c(192, 191, 188), o(240, 140, 30);
        p.save();
        p.translate(0, 10);
        p.scale(0.85, 0.85);
        drawFace(p, cubeFace(V3d_Xneg), c, outlinePen());
        drawFace(p, cubeFace(V3d_Yneg), c.darker(120), outlinePen());
        p.translate(0, -26);
        drawFace(p, cubeFace(V3d_Zpos), o, outlinePen());
        p.restore();
    });
}

QIcon transparency() {
    return render([](QPainter& p) {
        // Two overlapping squares, the front one see-through.
        p.setPen(outlinePen(3));
        p.setBrush(QColor(120, 120, 120));
        p.drawRect(QRectF(6, 6, 34, 34));
        QColor glass(170, 200, 240, 140);
        p.setBrush(glass);
        p.drawRect(QRectF(24, 24, 34, 34));
    });
}

QIcon deflection() {
    return render([](QPainter& p) {
        // A curve and its facets.
        p.setPen(QPen(QColor(150, 150, 150), 3));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(6, 14, 52, 76), 30 * 16, 120 * 16);
        p.setPen(outlinePen(3.5));
        const double r = 26, cx = 32, cy = 52;
        QPointF prev;
        for (int i = 0; i <= 4; ++i) {
            const double a = (30 + i * 30) * M_PI / 180;
            const QPointF pt(cx + r * std::cos(a), cy - 38 * std::sin(a));
            if (i) p.drawLine(prev, pt);
            p.setBrush(kOutline);
            p.drawEllipse(pt, 3, 3);
            prev = pt;
        }
    });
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
    return render([](QPainter& p) {
        // Two faces meeting along a dashed edge, a hollow circle and a diamond.
        p.setPen(outlinePen(3));
        p.drawLine(QPointF(6, 46), QPointF(32, 58));
        p.drawLine(QPointF(32, 58), QPointF(58, 46));
        QPen dashed = outlinePen(3.5);
        dashed.setDashPattern({4, 1, 1, 1});
        p.setPen(dashed);
        p.drawLine(QPointF(32, 58), QPointF(32, 14));
        p.setPen(outlinePen(3));
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(32, 12), 6, 6);
        QPolygonF diamond({QPointF(6, 40), QPointF(12, 46), QPointF(6, 52), QPointF(0.5, 46)});
        p.setBrush(kOutline);
        p.drawPolygon(diamond);
    });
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

QIcon view(V3d_TypeOfOrientation orientation) {
    return render([orientation](QPainter& p) { paintView(p, orientation); });
}

QIcon subShapeType(TopAbs_ShapeEnum type) {
    return render([type](QPainter& p) { paintSubShapeType(p, type); });
}

QIcon translation() {
    return render(paintTranslation);
}

QIcon moveTo() {
    return render([](QPainter& p) {
        // A point going to a target (crosshair).
        p.setPen(QPen(QColor(200, 40, 40), 3.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(46, 18), 11, 11);
        p.drawLine(QPointF(46, 2), QPointF(46, 34));
        p.drawLine(QPointF(30, 18), QPointF(62, 18));
        p.setPen(QPen(kOutline, 4, Qt::DashLine, Qt::RoundCap));
        p.drawLine(QPointF(14, 50), QPointF(38, 26));
        p.setPen(Qt::NoPen);
        p.setBrush(kOutline);
        p.drawEllipse(QPointF(12, 52), 7, 7);
    });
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

QIcon displayFlag(int flag) {
    return render([flag](QPainter& p) {
        // A square lying flat (iso view), a little bigger than the cube's top.
        const QPointF c(32, 34);
        const Face top = cubeFace(V3d_Zpos);
        QPointF center(0, 0);
        for (const QPointF& q : top) center += q / 4;
        std::array<QPointF, 4> sq;
        for (int i = 0; i < 4; ++i) sq[i] = c + (top[i] - center) * 1.25;
        const QColor fill(120, 160, 220);
        if (flag == kShowFaces) {
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawPolygon(sq.data(), 4);
        } else if (flag == kShowEdges) {
            p.setPen(outlinePen(3.5));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(sq.data(), 4);
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(kOutline);
            for (const QPointF& q : sq) p.drawEllipse(q, 5.5, 5.5);
        }
    });
}

QIcon displayMode(DisplayMode mode) {
    return render([mode](QPainter& p) { paintDisplayMode(p, mode); });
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
    return render([](QPainter& p) {
        // A skewed hexahedron: bottom and top quadrangles (the inputs) joined.
        const QColor c(192, 191, 188);
        const QPointF b[] = {{6, 50}, {30, 60}, {58, 48}, {34, 40}};
        const QPointF t[] = {{12, 18}, {32, 26}, {52, 14}, {32, 6}};
        auto quad = [&](QPointF a, QPointF bb, QPointF cc, QPointF d, const QColor& col) {
            const QPointF q[] = {a, bb, cc, d};
            p.setPen(outlinePen());
            p.setBrush(col);
            p.drawPolygon(q, 4);
        };
        quad(b[0], b[1], t[1], t[0], c);
        quad(b[1], b[2], t[2], t[1], c.darker(125));
        quad(t[0], t[1], t[2], t[3], QColor(120, 170, 230));
    });
}

QIcon filling() {
    return render([](QPainter& p) {
        // A curved surface stretched between two curves (the profiles).
        QPainterPath top, bottom, surface;
        top.moveTo(8, 18);
        top.cubicTo(22, 4, 38, 30, 56, 14);
        bottom.moveTo(8, 50);
        bottom.cubicTo(24, 36, 40, 62, 56, 46);
        surface = top;
        surface.lineTo(56, 46);
        surface.cubicTo(40, 62, 24, 36, 8, 50);
        surface.closeSubpath();
        p.setPen(Qt::NoPen);
        QLinearGradient g(0, 10, 0, 56);
        g.setColorAt(0, QColor(150, 190, 235));
        g.setColorAt(1, QColor(90, 130, 190));
        p.setBrush(g);
        p.drawPath(surface);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kOutline, 4, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(top);
        p.drawPath(bottom);
    });
}

QIcon extrusion() {
    return render([](QPainter& p) {
        // A flat profile at the bottom, pushed up into a prism (arrow).
        const QColor c(192, 191, 188);
        const QPointF b[] = {{8, 48}, {30, 58}, {54, 48}, {32, 38}};
        const QPointF t[] = {{8, 26}, {30, 36}, {54, 26}, {32, 16}};
        auto quad = [&](QPointF a, QPointF bb, QPointF cc, QPointF d, const QColor& col) {
            const QPointF q[] = {a, bb, cc, d};
            p.setPen(outlinePen());
            p.setBrush(col);
            p.drawPolygon(q, 4);
        };
        quad(b[0], b[1], t[1], t[0], c);
        quad(b[1], b[2], t[2], t[1], c.darker(125));
        quad(t[0], t[1], t[2], t[3], QColor(120, 170, 230));
        drawArrowHead(p, QPointF(31, 2), QPointF(0, -1), QColor(200, 40, 40));
        p.setPen(QPen(QColor(200, 40, 40), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(31, 24), QPointF(31, 12));
    });
}

QIcon revolution() {
    return render([](QPainter& p) {
        // A vertical axis, a profile and the circular arrow around the axis.
        p.setPen(QPen(kOutline, 2.5, Qt::DashLine));
        p.drawLine(QPointF(32, 4), QPointF(32, 60));
        p.setPen(QPen(QColor(120, 170, 230).darker(130), 4, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(QColor(120, 170, 230));
        const QPointF profile[] = {{36, 14}, {50, 20}, {46, 40}, {36, 46}};
        p.drawPolygon(profile, 4);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(200, 40, 40), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(6, 44, 52, 16), 200 * 16, 300 * 16);
        drawArrowHead(p, QPointF(56, 48), QPointF(0.6, -1), QColor(200, 40, 40));
    });
}

QIcon scale() {
    return render([](QPainter& p) {
        // A small square and its enlarged copy, with a diagonal arrow.
        p.setPen(QPen(kOutline, 2.5, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(6, 30, 26, 26));
        p.setPen(outlinePen());
        p.setBrush(QColor(120, 170, 230, 160));
        p.drawRect(QRectF(6, 6, 50, 50));
        p.setPen(QPen(QColor(200, 40, 40), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(24, 38), QPointF(44, 18));
        drawArrowHead(p, QPointF(50, 12), QPointF(1, -1), QColor(200, 40, 40));
    });
}

namespace {
/// A shell of three faces (floor, back, side) with one of them marked.
QIcon subShapeEdit(bool add) {
    return render([add](QPainter& p) {
        const QColor c(192, 191, 188);
        drawFace(p, cubeFace(V3d_Ypos), c.darker(120), outlinePen());
        drawFace(p, cubeFace(V3d_Zneg), c, outlinePen());
        const QColor mark = add ? QColor(30, 140, 50) : QColor(200, 40, 40);
        p.setPen(QPen(mark, 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(42, 48), QPointF(58, 48));
        if (add) p.drawLine(QPointF(50, 40), QPointF(50, 56));
    });
}
}  // namespace

QIcon removeSubShapes() {
    return subShapeEdit(false);
}
QIcon addSubShapes() {
    return subShapeEdit(true);
}

QIcon split() {
    return render([](QPainter& p) {
        // A block cut in two by a knife line.
        const QColor c(192, 191, 188);
        p.setPen(outlinePen());
        p.setBrush(c);
        p.drawRect(QRectF(6, 20, 24, 34));
        p.setBrush(c.darker(115));
        p.drawRect(QRectF(34, 20, 24, 34));
        p.setPen(QPen(QColor(200, 40, 40), 3, Qt::DashLine));
        p.drawLine(QPointF(32, 4), QPointF(32, 60));
    });
}

namespace {
/// Two overlapping disks; which parts are filled tells the boolean operation.
QIcon booleanIcon(int mode) {  // 0 fuse, 1 common, 2 cut
    return render([mode](QPainter& p) {
        QPainterPath a, b;
        a.addEllipse(QPointF(24, 32), 18, 18);
        b.addEllipse(QPointF(40, 32), 18, 18);
        const QColor fill(120, 170, 230);
        QPainterPath filled = mode == 0 ? a.united(b) : mode == 1 ? a.intersected(b) : a.subtracted(b);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawPath(filled);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kOutline, 2.5));
        p.drawPath(a);
        p.drawPath(b);
    });
}
}  // namespace

QIcon fuse() {
    return booleanIcon(0);
}
QIcon common() {
    return booleanIcon(1);
}
QIcon cut() {
    return booleanIcon(2);
}

QIcon projection() {
    return render([](QPainter& p) {
        // A point above a face, projected straight down onto it.
        const QPointF quad[] = {{4, 46}, {28, 34}, {60, 42}, {36, 56}};
        p.setPen(outlinePen());
        p.setBrush(QColor(192, 191, 188));
        p.drawPolygon(quad, 4);
        p.setPen(QPen(kOutline, 2.5, Qt::DashLine));
        p.drawLine(QPointF(32, 10), QPointF(32, 44));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(30, 60, 200));
        p.drawEllipse(QPointF(32, 10), 5, 5);
        p.setBrush(QColor(200, 40, 40));
        p.drawEllipse(QPointF(32, 45), 5, 5);
    });
}

QIcon normal() {
    return render([](QPainter& p) {
        const QPointF quad[] = {{4, 46}, {28, 34}, {60, 42}, {36, 56}};
        p.setPen(outlinePen());
        p.setBrush(QColor(192, 191, 188));
        p.drawPolygon(quad, 4);
        p.setPen(QPen(QColor(30, 60, 200), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(32, 45), QPointF(32, 14));
        drawArrowHead(p, QPointF(32, 4), QPointF(0, -1), QColor(30, 60, 200));
    });
}

QIcon closestPoints() {
    return render([](QPainter& p) {
        // Two shapes, their closest points joined by a dashed segment.
        p.setPen(outlinePen());
        p.setBrush(QColor(192, 191, 188));
        p.drawEllipse(QPointF(16, 18), 13, 13);
        p.drawRect(QRectF(34, 36, 24, 22));
        p.setPen(QPen(QColor(200, 40, 40), 2.5, Qt::DashLine));
        p.drawLine(QPointF(25, 27), QPointF(34, 36));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(200, 40, 40));
        p.drawEllipse(QPointF(25, 27), 4, 4);
        p.drawEllipse(QPointF(34, 36), 4, 4);
    });
}

QIcon duplicate() {
    return render([](QPainter& p) {
        p.setPen(outlinePen());
        p.setBrush(QColor(192, 191, 188).darker(115));
        p.drawRoundedRect(QRectF(6, 6, 34, 34), 4, 4);
        p.setBrush(QColor(192, 191, 188));
        p.drawRoundedRect(QRectF(22, 22, 34, 34), 4, 4);
        p.setPen(QPen(QColor(30, 120, 40), 5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(39, 31), QPointF(39, 47));
        p.drawLine(QPointF(31, 39), QPointF(47, 39));
    });
}

QIcon importShape() {
    return render([](QPainter& p) { paintTransfer(p, true); });
}

QIcon exportShape() {
    return render([](QPainter& p) { paintTransfer(p, false); });
}

}  // namespace icons
