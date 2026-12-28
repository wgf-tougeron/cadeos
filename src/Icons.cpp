#include "Icons.h"

#include "PixelIcons.h"

#include <QBuffer>
#include <QImage>
#include <QPainter>
#include <QLinearGradient>
#include <QRadialGradient>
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

QIcon render(const Painter& paint, bool smooth = false) {
    QIcon icon;
    for (int size : kIconSizes) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, smooth || !gPixelated);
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


/// A 16 x 16 pixel-art icon (scene tree): scaled by whole factors, centered.
QIcon renderSmallPixels(const QImage& image) {
    QIcon icon;
    for (int size : kIconSizes) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        const int factor = std::max(1, size / 16);
        const QImage scaled = image.scaled(image.size() * factor, Qt::IgnoreAspectRatio, Qt::FastTransformation);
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

QIcon rotationMode(int mode) {
    return renderPixels(pixelicons::rotationMode(mode));
}
QIcon turnView(bool clockwise) {
    return renderPixels(pixelicons::turnView(clockwise));
}
QIcon rotationCenter(bool reset) {
    return renderPixels(pixelicons::rotationCenter(reset));
}

QIcon channel(int number, const QColor& color) {
    // The square in pixel art, the number in a smooth font.
    const QImage square = pixelicons::channel(number, color, false);
    QIcon icon;
    for (int size : kIconSizes) {
        const int factor = size / pixelicons::kSize;
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        const QImage scaled = factor >= 1 ? square.scaled(square.size() * factor, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                                          : square.scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const int offset = (size - scaled.width()) / 2;
        p.drawImage(offset, offset, scaled);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.setRenderHint(QPainter::Antialiasing);
        QFont font("Ubuntu");
        font.setPixelSize(scaled.height() * 15 / 24);
        font.setBold(true);
        p.setFont(font);
        p.setPen(color.lightness() > 150 ? QColor(30, 36, 48) : QColor(Qt::white));
        p.drawText(QRect(offset, offset, scaled.width(), scaled.height()), Qt::AlignCenter, QString::number(number));
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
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

QIcon orientation() {
    return renderPixels(pixelicons::orientation());
}

QIcon collapseAll() {
    // A small arrow to the right, like the one before a folded folder.
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(30, 36, 48));
        const QPointF arrow[] = {{22, 14}, {46, 32}, {22, 50}};
        p.drawPolygon(arrow, 3);
    }, true);
}

QIcon parametric() {
    // Two chain links (the result kept linked to what it is made from), in the parametric links' red.
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0xc0, 0x30, 0x30), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(6, 20, 30, 18), 9, 9);
        p.setPen(QPen(QColor(0x8a, 0x55, 0x2a), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(28, 26, 30, 18), 9, 9);
    }, true);
}

QIcon updateParametric() {
    // A circular arrow (made again), in the parametric links' red.
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor red(0xc0, 0x30, 0x30);
        p.setPen(QPen(red, 6, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(12, 12, 40, 40), 60 * 16, 290 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(red);
        const QPointF head[] = {{44, 4}, {56, 18}, {38, 22}};
        p.drawPolygon(head, 3);
    }, true);
}

QIcon parameters() {
    // Three sliders (values to change), their knobs in the parametric links' red.
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(30, 36, 48), 4, Qt::SolidLine, Qt::RoundCap));
        for (int y : {16, 32, 48}) p.drawLine(QPointF(8, y), QPointF(56, y));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xc0, 0x30, 0x30));
        p.drawEllipse(QPointF(20, 16), 6, 6);
        p.drawEllipse(QPointF(42, 32), 6, 6);
        p.drawEllipse(QPointF(28, 48), 6, 6);
    }, true);
}

QIcon makeParametric() {
    // The two chain links joined, a plus (linked now).
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0xe8, 0x4a, 0x4a), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(4, 28, 26, 16), 8, 8);
        p.setPen(QPen(QColor(0xc8, 0x8a, 0x10), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(20, 36, 26, 16), 8, 8);
        p.setPen(QPen(QColor(30, 36, 48), 5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(48, 6), QPointF(48, 26));
        p.drawLine(QPointF(38, 16), QPointF(58, 16));
    }, true);
}

QIcon dissociate() {
    // The two chain links apart, a gap between them.
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0xc0, 0x30, 0x30), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(4, 14, 26, 18), 9, 9);
        p.setPen(QPen(QColor(0x8a, 0x55, 0x2a), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(34, 32, 26, 18), 9, 9);
    }, true);
}

QIcon updateAllParametric() {
    // Two circular arrows (everything made again).
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor red(0xc0, 0x30, 0x30);
        for (const QPointF& at : {QPointF(0, 0), QPointF(14, 14)}) {
            p.setPen(QPen(red, 5, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(at.x() + 6, at.y() + 6, 36, 36), 60 * 16, 290 * 16);
            p.setPen(Qt::NoPen);
            p.setBrush(red);
            const QPointF head[] = {{at.x() + 34, at.y() + 0}, {at.x() + 46, at.y() + 12}, {at.x() + 30, at.y() + 16}};
            p.drawPolygon(head, 3);
        }
    }, true);
}

QIcon editParametric() {
    // A big red pencil, slanted (its tip at the bottom left), as Edit sketch's.
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor ink(30, 36, 48);
        p.translate(32, 32);
        p.rotate(-45);
        // Along x: the tip at -28, the end at +26; 16 wide.
        const QPointF body[] = {{-14, -8}, {20, -8}, {20, 8}, {-14, 8}};
        const QPointF tip[] = {{-14, -8}, {-28, 0}, {-14, 8}};
        p.setPen(QPen(ink, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor(0x3a, 0x7b, 0xd5));  // blue
        p.drawPolygon(body, 4);
        p.setBrush(QColor(0xf0, 0xd8, 0xa8));  // the wood
        p.drawPolygon(tip, 3);
        p.setBrush(ink);  // the lead
        const QPointF lead[] = {{-23, -2.9}, {-28, 0}, {-23, 2.9}};
        p.drawPolygon(lead, 3);
        p.setBrush(QColor(0xa8, 0xc8, 0xf0));  // the eraser
        p.drawRect(QRectF(20, -8, 7, 16));
    }, true);
}

QIcon lookAt() {
    // A blue face seen straight on, an arrow coming at it from the viewer (a circle with a dot).
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        p.setPen(QPen(ink, 3, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(QColor(0x5B, 0x86, 0xF0));
        p.drawRect(QRectF(8, 8, 48, 48));
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(32, 32), 13, 13);
        p.setBrush(ink);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(32, 32), 4.5, 4.5);
    }, true);
}

QIcon boundary() {
    return renderPixels(pixelicons::boundary());
}

QIcon reverseEdges() {
    return renderPixels(pixelicons::reverseEdges());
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

// ---------------------------------------------------------------------------
// Tree icons: the pixel-art designs drawn as vectors, anti-aliased (in the
// tree they are few and small: crisp pixels are for the toolbars).
// ---------------------------------------------------------------------------

namespace {

/// An icon drawn on a 16 x 16 grid, scaled to every size, anti-aliased.
QIcon smoothTreeIcon(const std::function<void(QPainter&)>& draw) {
    QIcon icon;
    for (int size : kIconSizes) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 16.0, size / 16.0);
        draw(p);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

const QColor kTreeInk("#1E2430");
const QColor kTreeTop("#E6E6E6"), kTreeLeft("#C8C8C8"), kTreeRight("#A6A6A6");

/// A cutting plane seen face on: a big transparent blue square, the section in its middle (a hatched square);
/// drawn on 64 x 64 (`line`: the outlines' width).
static void paintCutCube(QPainter& p, double line) {
    const QColor ink(30, 36, 48), blue(0x2F, 0x5F, 0xD0);
    p.setPen(QPen(blue, line * 0.8));
    p.setBrush(QColor(0x5B, 0x86, 0xF0, 90));
    p.drawRect(QRectF(4, 4, 56, 56));
    const QRectF section(18, 18, 28, 28);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(206, 210, 218));
    p.drawRect(section);
    p.save();
    p.setClipRect(section);
    p.setPen(QPen(ink, line * 0.6));
    for (double x = section.left() - section.height(); x < section.right(); x += 7)
        p.drawLine(QPointF(x, section.bottom()), QPointF(x + section.height(), section.top()));
    p.restore();
    p.setPen(QPen(ink, line, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRect(section);
}

QPen treePen(double width = 1.0) {
    QPen pen(kTreeInk, width);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    return pen;
}

/// An iso box (2:1 edges): top vertex t, a units along the right-down edge
/// (2, 1), b along the left-down edge (-2, 1), h high; its three visible faces.
void treeBox(QPainter& p, QPointF t, double a, double b, double h, const QColor& top, const QColor& left,
             const QColor& right, double pen = 0.8) {
    const QPointF R(2 * a, a), L(-2 * b, b), H(0, h);
    p.setPen(treePen(pen));
    p.setBrush(left);
    p.drawPolygon(QPolygonF({t + L, t + R + L, t + R + L + H, t + L + H}));
    p.setBrush(right);
    p.drawPolygon(QPolygonF({t + R, t + R + L, t + R + L + H, t + R + H}));
    p.setBrush(top);
    p.drawPolygon(QPolygonF({t, t + R, t + R + L, t + L}));
}

void treeDot(QPainter& p, QPointF c, double r) {
    p.setPen(Qt::NoPen);
    p.setBrush(kTreeInk);
    p.drawEllipse(c, r, r);
}

}  // namespace

QIcon treeImageIcon() {
    return smoothTreeIcon([](QPainter& p) {
        p.setPen(treePen(0.9));
        p.setBrush(QColor("#FAFAFA"));
        p.drawRect(QRectF(1.5, 1.5, 13, 13));  // the print
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#9DC3F0"));  // the picture: sky...
        p.drawRect(QRectF(3.5, 3.5, 9, 7));
        p.setBrush(QColor("#5E9E58"));  // ... and a hill
        p.drawPolygon(QPolygonF({{3.5, 10.5}, {6.5, 7}, {9, 9}, {10.5, 8}, {12.5, 10.5}}));
        p.setPen(treePen(0.6));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(3.5, 3.5, 9, 7));
    });
}

QIcon treePlaneIcon() {
    return smoothTreeIcon([](QPainter& p) {
        p.setPen(treePen(0.9));
        p.setBrush(QColor("#C8C8C8"));
        p.drawPolygon(QPolygonF({{8, 7}, {15, 10.5}, {8, 14}, {1, 10.5}}));
        const QColor blue("#1A3A8F");
        p.setPen(QPen(blue, 1.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8, 10.5), QPointF(8, 3.5));  // the normal
        p.setPen(Qt::NoPen);
        p.setBrush(blue);
        p.drawPolygon(QPolygonF({{8, 0.8}, {10.2, 4.4}, {5.8, 4.4}}));
    });
}

QIcon treeIcon(PrimKind kind) {
    switch (kind) {
        case PrimKind::Point:
            return smoothTreeIcon([](QPainter& p) { treeDot(p, {8, 8}, 3); });
        case PrimKind::Vector:
        case PrimKind::Edge:
            return smoothTreeIcon([](QPainter& p) {
                p.setPen(treePen(1.1));
                p.drawLine(QPointF(3, 13), QPointF(13, 3));
                treeDot(p, {3, 13}, 1.8);
                treeDot(p, {13, 3}, 1.8);
            });
        case PrimKind::Wire:
            return smoothTreeIcon([](QPainter& p) {
                const QPolygonF pts({{1.5, 14}, {5.5, 6}, {9.5, 14}, {14.5, 4}});
                p.setPen(treePen(1.1));
                p.setBrush(Qt::NoBrush);
                p.drawPolyline(pts);
                for (const QPointF& q : pts) treeDot(p, q, 1.6);
            });
        case PrimKind::Face:
            return smoothTreeIcon([](QPainter& p) {
                p.setPen(treePen(0.9));
                p.setBrush(QColor("#C8C8C8"));
                p.drawPolygon(QPolygonF({{8, 4}, {15, 7.5}, {8, 11}, {1, 7.5}}));
            });
        case PrimKind::Shell:
            return smoothTreeIcon([](QPainter& p) {
                p.setPen(treePen(0.8));
                p.setBrush(kTreeRight);  // the wall at the back left
                p.drawPolygon(QPolygonF({{1, 4.5}, {8, 1}, {8, 7}, {1, 10.5}}));
                p.setBrush(kTreeTop);  // the floor
                p.drawPolygon(QPolygonF({{8, 7}, {15, 10.5}, {8, 14}, {1, 10.5}}));
            });
        case PrimKind::Box:
        case PrimKind::Cylinder:
        case PrimKind::Sphere:
        case PrimKind::Cone:
        case PrimKind::Torus:
        case PrimKind::Solid:
            return smoothTreeIcon([](QPainter& p) { treeBox(p, {8, 1}, 3.5, 3.5, 7, kTreeTop, kTreeLeft, kTreeRight); });
        case PrimKind::CompSolid:
            return smoothTreeIcon([](QPainter& p) {
                // A cube cut in two along its right edges: a gray half, a blue half in front.
                treeBox(p, {8, 1}, 1.75, 3.5, 7, kTreeTop, kTreeLeft, kTreeRight);
                treeBox(p, {11.5, 2.75}, 1.75, 3.5, 7, QColor("#C9D7F7"), QColor("#7E9FE8"), QColor("#5B86F0"));
            });
        case PrimKind::Measure:
            return smoothTreeIcon([](QPainter& p) {
                p.setPen(treePen(1));
                p.drawLine(QPointF(1, 3), QPointF(1, 13));
                p.drawLine(QPointF(15, 3), QPointF(15, 13));
                const QColor blue("#1A3A8F");
                p.setPen(QPen(blue, 1));
                p.drawLine(QPointF(3, 8), QPointF(13, 8));
                p.setPen(Qt::NoPen);
                p.setBrush(blue);
                p.drawPolygon(QPolygonF({{2, 8}, {5, 6}, {5, 10}}));
                p.drawPolygon(QPolygonF({{14, 8}, {11, 6}, {11, 10}}));
            });
        case PrimKind::Sketch:
            return smoothTreeIcon([](QPainter& p) {  // a sheet lying flat, a square drawn on it
                p.setPen(treePen(0.9));
                p.setBrush(QColor("#EEF3FC"));
                p.drawPolygon(QPolygonF({{8, 2.5}, {15.5, 6.25}, {8, 10}, {0.5, 6.25}}));
                p.setPen(QPen(QColor("#5B86F0").darker(130), 1.1));
                p.setBrush(Qt::NoBrush);
                p.drawPolygon(QPolygonF({{8, 4.25}, {12, 6.25}, {8, 8.25}, {4, 6.25}}));
            });
        case PrimKind::CutPlane:
            return smoothTreeIcon([](QPainter& p) {  // (the Cutting plane button's, smaller)
                p.scale(0.25, 0.25);
                paintCutCube(p, 4);
            });
        case PrimKind::Analysis:
            return curvature();
        case PrimKind::Mate:
            return smoothTreeIcon([](QPainter& p) {  // two parts held together: two blocks and a clip
                p.setPen(treePen(0.8));
                p.setBrush(kTreeLeft);
                p.drawRect(QRectF(1.5, 6, 6, 8));
                p.setBrush(QColor("#5B86F0"));
                p.drawRect(QRectF(8.5, 2, 6, 8));
                p.setPen(QPen(QColor("#1A3A8F"), 1.6, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(5, 8), QPointF(11, 8));
            });
        case PrimKind::PartFile:
            return smoothTreeIcon([](QPainter& p) {  // a box from another study: a page with its corner folded
                treeBox(p, {5.5, 0.5}, 3.2, 3.2, 6.5, kTreeTop, kTreeLeft, kTreeRight);
                p.setPen(treePen(0.8));
                p.setBrush(QColor("#FFFFFF"));
                p.drawPolygon(QPolygonF({{8.5, 7.5}, {13, 7.5}, {15.5, 10}, {15.5, 15.5}, {8.5, 15.5}}));
                p.setBrush(QColor("#C8C8C8"));
                p.drawPolygon(QPolygonF({{13, 7.5}, {13, 10}, {15.5, 10}}));
                p.setPen(QPen(QColor("#1A3A8F"), 1.1, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(10, 12), QPointF(14, 12));
                p.drawLine(QPointF(10, 14), QPointF(14, 14));
            });
        case PrimKind::Compound:
        case PrimKind::Imported:
            break;
    }
    return smoothTreeIcon([](QPainter& p) {  // a box and a ball
        treeBox(p, {6, 0.5}, 3, 3, 6.5, kTreeTop, kTreeLeft, kTreeRight);
        QRadialGradient shade(QPointF(10.3, 10.3), 4.5);
        shade.setColorAt(0, QColor("#D8D8D8"));
        shade.setColorAt(1, QColor("#8C8C8C"));
        p.setPen(treePen(0.8));
        p.setBrush(shade);
        p.drawEllipse(QPointF(11.5, 11.5), 3.8, 3.8);
    });
}

QIcon shapeType(PrimKind kind) {
    return treeIcon(kind);
}

QIcon pixelShapeType(PrimKind kind) {
    using S = pixelicons::Small;
    S which = S::Compound;
    switch (kind) {
        case PrimKind::Point: which = S::Point; break;
        case PrimKind::Vector:
        case PrimKind::Edge: which = S::Edge; break;
        case PrimKind::Wire: which = S::Wire; break;
        case PrimKind::Face: which = S::Face; break;
        case PrimKind::Shell: which = S::Shell; break;
        case PrimKind::Box:
        case PrimKind::Cylinder:
        case PrimKind::Sphere:
        case PrimKind::Cone:
        case PrimKind::Torus:
        case PrimKind::Solid: which = S::Solid; break;
        case PrimKind::CompSolid: which = S::CompSolid; break;
        case PrimKind::Measure: which = S::Measure; break;
        case PrimKind::Sketch: which = S::Wire; break;
        case PrimKind::CutPlane: which = S::Face; break;
        case PrimKind::Mate:
        case PrimKind::Analysis: which = S::Measure; break;
        case PrimKind::Compound:
        case PrimKind::PartFile:
        case PrimKind::Imported: which = S::Compound; break;
    }
    return renderSmallPixels(pixelicons::small(which));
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
        case PrimKind::Sketch: return renderPixels(pixelicons::icon(I::Sketch));
        case PrimKind::CutPlane: return cutPlane();
        case PrimKind::Mate: return treeIcon(PrimKind::Mate);
        case PrimKind::Analysis: return curvature();
        case PrimKind::PartFile: return treeIcon(PrimKind::PartFile);
        case PrimKind::Imported: break;
    }
    return {};
}

QIcon measure(int type) {
    using I = pixelicons::Icon;
    return renderPixels(pixelicons::icon(type == 1 ? I::Angle : type == 2 ? I::Radius : I::Distance));
}
QIcon folder() {
    return smoothTreeIcon([](QPainter& p) {
        p.setPen(treePen(0.9));
        p.setBrush(QColor("#D4A94A"));  // the tab
        p.drawRoundedRect(QRectF(1, 2.5, 6, 3), 0.8, 0.8);
        p.setBrush(QColor("#E8C46A"));
        p.drawRoundedRect(QRectF(1, 4.5, 14, 9.5), 1, 1);
    });
}
QIcon sketch() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Sketch));
}
QIcon sketchConstraint(int type, bool measure) {
    const auto which = pixelicons::Icon(int(pixelicons::Icon::ConstraintCoincident) + type);
    return renderPixels(measure ? pixelicons::icon(which, QColor(64, 77, 153)) : pixelicons::icon(which));
}
QIcon sketchAuxiliary() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SketchAuxiliary));
}
QIcon sketchTool(int which) {
    using I = pixelicons::Icon;
    const I icons[] = {I::SketchRectangle, I::SketchEllipse, I::SketchSpline, I::SketchBSpline};
    return renderPixels(pixelicons::icon(icons[which]));
}
QIcon editSketch() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::EditSketch));
}
QIcon selectInContact() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SelectInContact));
}
QIcon bringToFront() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::BringToFront));
}
QIcon plane() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Plane));
}
QIcon saveView() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SaveView));
}
QIcon sketchFace() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SketchFace));
}
QIcon sketchProject() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SketchProject));
}
QIcon sketchMeasure() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::SketchMeasure));
}
QIcon accept() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Accept));
}
QIcon reject() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Reject));
}
QIcon batchExport() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::BatchExport));
}
QIcon synchronize() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Synchronize));
}
QIcon mergeEdges() {
    // Two curved edges joined at a vertex (crossed out): one curve.
    return render([](QPainter& p) {
        QPainterPath curve(QPointF(4, 50));
        curve.cubicTo(QPointF(16, 8), QPointF(48, 56), QPointF(60, 14));
        p.setPen(QPen(QColor(0, 0, 255), 5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(curve);
        const QPointF at = curve.pointAtPercent(0.5);
        p.setPen(QPen(QColor(30, 36, 48), 3));
        p.setBrush(Qt::white);
        p.drawEllipse(at, 6, 6);
        p.setPen(QPen(QColor(210, 63, 210), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(at + QPointF(-10, -10), at + QPointF(10, 10));
        p.drawLine(at + QPointF(-10, 10), at + QPointF(10, -10));
    }, true);
}

QIcon tangent() {
    // A curved edge (gray) and the tangent vector at its middle (blue arrow).
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        QPainterPath curve(QPointF(4, 56));
        curve.cubicTo(QPointF(14, 18), QPointF(40, 14), QPointF(60, 34));
        p.setPen(QPen(QColor(110, 115, 125), 4, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(curve);
        const QPointF at = curve.pointAtPercent(0.45);
        const double angle = curve.angleAtPercent(0.45) * M_PI / 180;
        const QPointF dir(std::cos(angle), -std::sin(angle));
        const QPointF tip = at + dir * 36;  // (about 2 px longer at the toolbar size)
        p.setPen(QPen(QColor(91, 134, 240), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(at, tip);
        const QPointF side(-dir.y(), dir.x());
        p.setBrush(QColor(91, 134, 240));
        const QPointF head[] = {tip + dir * 4, tip - dir * 10 + side * 7, tip - dir * 10 - side * 7};
        p.drawPolygon(head, 3);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(at, 4, 4);
    }, true);
}

QIcon cameraStep(bool forward) {
    // A bold arrow, left (previous camera) or right (next).
    return render([forward](QPainter& p) {
        if (!forward) {
            p.translate(64, 0);
            p.scale(-1, 1);
        }
        p.setPen(QPen(QColor(30, 36, 48), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor(91, 134, 240));
        const QPointF arrow[] = {{8, 24}, {32, 24}, {32, 10}, {56, 32}, {32, 54}, {32, 40}, {8, 40}};
        p.drawPolygon(arrow, 7);
    }, true);
}

QString copyImageHtml() {
    static const QString html = [] {
        QImage icon(QSize(12, 12), QImage::Format_ARGB32_Premultiplied);
        icon.fill(Qt::transparent);
        QPainter painter(&icon);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(0x80, 0x88, 0x96), 1));
        painter.setBrush(Qt::white);
        painter.drawRoundedRect(QRectF(0.5, 0.5, 7, 8), 1, 1);
        painter.drawRoundedRect(QRectF(3.5, 3.5, 7, 8), 1, 1);
        painter.end();
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        icon.save(&buffer, "PNG");
        return QString("<img src='data:image/png;base64,%1'>").arg(QString::fromLatin1(png.toBase64()));
    }();
    return html;
}

QIcon zVertical() {
    // An upright arrow labelled Z, a circular arrow turning around it.
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48), blue(91, 134, 240);
        p.setPen(QPen(blue, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(32, 58), QPointF(32, 12));
        p.setBrush(blue);
        const QPointF head[] = {{32, 4}, {23, 18}, {41, 18}};
        p.drawPolygon(head, 3);
        p.setPen(QPen(ink, 3, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(8, 30, 48, 22), 200 * 16, 300 * 16);
        const QPointF tip(9, 38);
        p.drawLine(tip, tip + QPointF(-2, -8));
        p.drawLine(tip, tip + QPointF(7, -4));
        QFont f = p.font();
        f.setPixelSize(20);
        f.setBold(true);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF(40, 0, 24, 26), Qt::AlignCenter, "Z");
    }, true);
}

QIcon newView() {
    // A view's frame (its title bar dark) and a plus.
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        p.setPen(QPen(ink, 3, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(Qt::white);
        p.drawRect(QRectF(4, 8, 44, 38));
        p.setBrush(ink);
        p.drawRect(QRectF(4, 8, 44, 8));
        p.setPen(QPen(QColor(91, 134, 240), 7, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(48, 34), QPointF(48, 62));
        p.drawLine(QPointF(34, 48), QPointF(62, 48));
    }, true);
}

QIcon mergeFaces() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::MergeFaces));
}

QIcon mirror() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Mirror));
}

QIcon sew() {
    // Two plates meeting, stitched across their seam (magenta).
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        p.setPen(QPen(ink, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor(150, 155, 165));
        const QPointF left[] = {{4, 20}, {30, 8}, {30, 44}, {4, 56}};
        p.drawPolygon(left, 4);
        const QPointF right[] = {{34, 8}, {60, 20}, {60, 56}, {34, 44}};
        p.drawPolygon(right, 4);
        p.setPen(QPen(QColor(210, 63, 210), 4, Qt::SolidLine, Qt::RoundCap));
        for (double y : {14.0, 24.0, 34.0, 44.0}) p.drawLine(QPointF(24, y), QPointF(40, y + 4));
    }, true);
}

QIcon ellipse() {
    return render([](QPainter& p) {
        p.setPen(QPen(QColor(30, 36, 48), 4));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(6, 18, 52, 28));
    }, true);
}

QIcon ellipseArc() {
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        p.setPen(QPen(ink, 4, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(6, 18, 52, 28), 0, 180 * 16);  // the upper half
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(6, 32), 4, 4);
        p.drawEllipse(QPointF(58, 32), 4, 4);
    }, true);
}



QIcon resetColor() {
    // Two arcs turning clockwise in a circle, each ending with an arrow head.
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        const QRectF circle(12, 12, 40, 40);
        p.setPen(QPen(ink, 5, Qt::SolidLine, Qt::FlatCap));
        p.setBrush(Qt::NoBrush);
        // Qt's angles: counterclockwise from 3 o'clock, in 1/16 degree.
        p.drawArc(circle, 200 * 16, -150 * 16);  // upper arc, from left to right
        p.drawArc(circle, 20 * 16, -150 * 16);   // lower arc, from right to left
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        auto head = [&](double angleDeg) {  // at the end of an arc, pointing clockwise
            const double a = angleDeg * M_PI / 180;
            const QPointF c(32 + 20 * std::cos(a), 32 - 20 * std::sin(a));
            const QPointF along(std::sin(a), std::cos(a));  // clockwise tangent (y down)
            const QPointF out(std::cos(a), -std::sin(a));
            const QPointF tip = c + along * 9;
            const QPointF polygon[] = {tip, c - along * 3 + out * 9, c - along * 3 - out * 9};
            p.drawPolygon(polygon, 3);
        };
        head(50);   // the upper arc ends at 50 degrees
        head(230);  // the lower one at 230 degrees
    }, true);
}

QIcon restore() {
    // A trimmed face (magenta) and the whole surface it lies on, dashed around it.
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        p.setPen(QPen(ink, 3, Qt::DashLine, Qt::FlatCap, Qt::MiterJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(5, 5, 54, 54));
        p.setPen(QPen(ink, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor(210, 63, 210));
        QPainterPath trimmed;
        trimmed.moveTo(18, 18);
        trimmed.lineTo(46, 18);
        trimmed.quadTo(36, 32, 46, 46);
        trimmed.lineTo(18, 46);
        trimmed.closeSubpath();
        p.drawPath(trimmed);
    }, true);
}

QIcon selectContent() {
    // A folder and, one level below it, its items selected (magenta).
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        p.setPen(QPen(ink, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor(232, 194, 106));
        QPainterPath folder;
        folder.moveTo(4, 24);
        folder.lineTo(4, 4);
        folder.lineTo(16, 4);
        folder.lineTo(21, 9);
        folder.lineTo(38, 9);
        folder.lineTo(38, 24);
        folder.closeSubpath();
        p.drawPath(folder);
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(13, 24), QPointF(13, 52));
        for (double y : {36.0, 52.0}) {
            p.drawLine(QPointF(13, y), QPointF(24, y));
            p.setBrush(QColor(210, 63, 210));
            p.drawRect(QRectF(24, y - 7, 14, 14));
            p.setBrush(Qt::NoBrush);
            p.drawLine(QPointF(45, y), QPointF(60, y));
        }
    }, true);
}

QIcon newLabel() {
    // A tag: a pointed card with a hole, and a line of text.
    return render([](QPainter& p) {
        p.setPen(QPen(QColor(30, 36, 48), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor(91, 134, 240));
        const QPointF tag[] = {{6, 18}, {44, 18}, {58, 32}, {44, 46}, {6, 46}};
        p.drawPolygon(tag, 5);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(44, 32), 4, 4);
        p.setPen(QPen(Qt::white, 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(13, 32), QPointF(32, 32));
    }, true);
}

QIcon newFolder() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::NewFolder));
}
QIcon treeFilter(int which) {
    using I = pixelicons::Icon;
    const I icons[] = {I::Filter, I::FilterEdit, I::FilterRefresh, I::FilterReset};
    return renderPixels(pixelicons::icon(icons[which]));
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
    // Built once: used for every row of the scene tree. Anti-aliased, like the
    // check marks: not meant to catch the eye.
    static const QIcon visible = render([](QPainter& p) { paintEye(p, QColor(40, 40, 40)); }, true);
    static const QIcon byParent = render([](QPainter& p) { paintEye(p, QColor(115, 115, 115)); }, true);
    static const QIcon hidden = render([](QPainter& p) { paintEye(p, QColor(190, 190, 190)); }, true);
    static const QIcon partly = render([](QPainter& p) {
        paintEye(p, QColor(40, 40, 40));
        p.setClipRect(QRectF(32, 0, 32, 64));  // right half: light gray
        p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        p.fillRect(QRectF(32, 0, 32, 64), QColor(190, 190, 190));
    }, true);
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
            // A mouse pointer: the object can be clicked in the 3D view.
            p.setPen(QPen(c, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(c);
            const QPointF arrow[] = {{20, 6}, {20, 50}, {30, 40}, {37, 56}, {45, 52}, {38, 37}, {51, 37}};
            p.drawPolygon(arrow, 7);
        }, true);
    };
    static const QIcon on = paint(QColor(40, 40, 40));
    static const QIcon byParent = paint(QColor(115, 115, 115));
    static const QIcon off = paint(QColor(190, 190, 190));
    static const QIcon partly = render([](QPainter& p) {  // a folder holding active and inactive objects
        p.setPen(QPen(QColor(40, 40, 40), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor(40, 40, 40));
        const QPointF arrow[] = {{20, 6}, {20, 50}, {30, 40}, {37, 56}, {45, 52}, {38, 37}, {51, 37}};
        p.drawPolygon(arrow, 7);
        p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        p.fillRect(QRectF(32, 0, 32, 64), QColor(190, 190, 190));
    }, true);
    switch (state) {
        case EyeState::Visible: return on;
        case EyeState::PartlyHidden: return partly;
        case EyeState::HiddenByParent: return byParent;
        case EyeState::Hidden: return off;
    }
    return on;
}

// A triangle cut into four by its midpoints (a mesh); `faces`: the corner triangles'
// color, `middle`: the middle one's, `ink`: the lines (none: transparent).
static void paintMeshTriangle(QPainter& p, const QColor& ink, double width, const QColor& faces,
                              const QColor& middle) {
    const QPointF a(6, 54), b(58, 54), c(32, 9);
    const QPointF ab = (a + b) / 2, bc = (b + c) / 2, ca = (c + a) / 2;
    p.setPen(Qt::NoPen);
    auto tri = [&](QPointF x, QPointF y, QPointF z, const QColor& color) {
        if (!color.isValid()) return;
        p.setBrush(color);
        const QPointF t[] = {x, y, z};
        p.drawPolygon(t, 3);
    };
    tri(a, ab, ca, faces);
    tri(ab, b, bc, faces);
    tri(ca, bc, c, faces);
    tri(ab, bc, ca, middle);
    p.setPen(QPen(ink, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const QPointF outline[] = {a, b, c};
    p.drawPolygon(outline, 3);
    const QPointF inner[] = {ab, bc, ca};
    p.drawPolygon(inner, 3);
}

QIcon meshState(int state, bool trouble) {
    auto paint = [](const QColor& ink, const QColor& faces, const QColor& middle, bool bang) {
        return render([=](QPainter& p) {
            paintMeshTriangle(p, ink, 4, faces, middle);
            if (bang) {  // a red "!" on the right: some faces could not be meshed
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0xD0, 0x10, 0x10));
                p.drawRoundedRect(QRectF(48, 4, 10, 36), 4, 4);
                p.drawEllipse(QRectF(48, 46, 10, 10));
            }
        }, true);
    };
    static const QIcon never = paint(QColor(215, 215, 215), QColor(), QColor(), false);
    static const QIcon settings = paint(QColor(175, 175, 175), QColor(), QColor(), false);
    static const QIcon meshed = paint(QColor(115, 115, 115), QColor(), QColor(), false);
    static const QIcon shown = paint(QColor(40, 40, 40), QColor(0xBF, 0xD0, 0xF8), QColor(0x5B, 0x86, 0xF0), false);
    static const QIcon meshedBad = paint(QColor(115, 115, 115), QColor(), QColor(), true);
    static const QIcon shownBad = paint(QColor(40, 40, 40), QColor(0xBF, 0xD0, 0xF8), QColor(0x5B, 0x86, 0xF0), true);
    switch (state) {
        case 0: return never;
        case 1: return settings;
        case 2: return trouble ? meshedBad : meshed;
        default: return trouble ? shownBad : shown;
    }
}

QIcon newNode() {
    // A curve with a square node on it and a green plus above.
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48), blue(0x2F, 0x5F, 0xD0), green(0x2E, 0x9E, 0x44);
        QPainterPath path(QPointF(4, 56));
        path.cubicTo(QPointF(16, 24), QPointF(40, 60), QPointF(60, 30));
        p.setPen(QPen(blue, 4.5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        const QPointF at = path.pointAtPercent(0.5);
        p.setPen(QPen(ink, 2.5));
        p.setBrush(Qt::white);
        p.drawRect(QRectF(at.x() - 6, at.y() - 6, 12, 12));
        p.setPen(QPen(green, 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(44, 6), QPointF(44, 26));
        p.drawLine(QPointF(34, 16), QPointF(54, 16));
    });  // (crisp when the icons are pixelated)
}

QIcon bezierPath() {
    // An S curve between two square nodes, each with its handle (a line ending in a round knob).
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48), blue(0x2F, 0x5F, 0xD0);
        const QPointF a(8, 52), b(56, 12), ha(36, 54), hb(28, 10);
        p.setPen(QPen(QColor(120, 128, 140), 2.5));
        p.drawLine(a, ha);
        p.drawLine(b, hb);
        QPainterPath path(a);
        path.cubicTo(ha, hb, b);
        p.setPen(QPen(blue, 4.5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.setPen(QPen(ink, 2.5));
        p.setBrush(Qt::white);
        for (const QPointF& h : {ha, hb}) p.drawEllipse(h, 4.5, 4.5);
        p.setBrush(ink);
        for (const QPointF& n : {a, b}) p.drawRect(QRectF(n.x() - 5, n.y() - 5, 10, 10));
    });  // (crisp when the icons are pixelated)
}

QIcon cutPlane() {
    return render([](QPainter& p) { paintCutCube(p, 3); });  // (crisp when the icons are pixelated)
}

QIcon curvature() {
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        // A curve (an arc), its comb: teeth outwards, longer where it bends more, and their envelope.
        const QPointF c(32, 70);
        std::vector<QPointF> tips;
        p.setPen(QPen(QColor(0x2E, 0x9C, 0x8E), 2));
        for (int k = 0; k <= 8; ++k) {
            const double a = M_PI * (0.18 + 0.64 * k / 8.0);
            const double r = 46, len = 6 + 12 * std::sin(M_PI * k / 8.0);
            const QPointF at(c.x() - r * std::cos(a), c.y() - r * std::sin(a));
            const QPointF tip(c.x() - (r + len) * std::cos(a), c.y() - (r + len) * std::sin(a));
            p.drawLine(at, tip);
            tips.push_back(tip);
        }
        QPolygonF envelope;
        for (const QPointF& q : tips) envelope << q;
        p.drawPolyline(envelope);
        p.setPen(QPen(QColor(30, 36, 48), 4, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(c.x() - 46, c.y() - 46, 92, 92), int(180 * 16 * 0.18) + 0, int(180 * 16 * 0.64));
    }, true);
}

QIcon zebra() {
    return render([](QPainter& p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath ball;
        ball.addEllipse(QPointF(32, 32), 26, 26);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawPath(ball);
        p.save();
        p.setClipPath(ball);
        p.setBrush(QColor(30, 36, 48));
        for (int k = -3; k <= 3; ++k) {  // bands bent like reflections on a ball
            QPainterPath band;
            const double y = 32 + 9 * k;
            band.moveTo(0, y - 2.5);
            band.cubicTo(20, y - 2.5 - 6 * k, 44, y - 2.5 - 6 * k, 64, y - 2.5);
            band.lineTo(64, y + 2.5);
            band.cubicTo(44, y + 2.5 - 6 * k, 20, y + 2.5 - 6 * k, 0, y + 2.5);
            band.closeSubpath();
            p.drawPath(band);
        }
        p.restore();
        p.setPen(QPen(QColor(30, 36, 48), 3));
        p.setBrush(Qt::NoBrush);
        p.drawPath(ball);
    }, true);
}

QIcon antialiasing() {
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        for (int k = 0; k < 4; ++k) p.drawRect(QRectF(6 + 6 * k, 50 - 6 * k, 8, 6));  // stairs
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(0x5B, 0x86, 0xF0), 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(34, 30), QPointF(58, 8));  // smooth
    }, true);
}

QIcon offset() {
    // Two slanted faces overlapping a lot: the source (gray) below, its offset (blue) above, no arrow.
    return render([](QPainter& p) {
        p.setPen(QPen(QColor(30, 36, 48), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        auto face = [&](double dx, double dy, const QColor& fill) {
            const QPointF q[] = {{6 + dx, 26 + dy}, {40 + dx, 10 + dy}, {40 + dx, 40 + dy}, {6 + dx, 56 + dy}};
            p.setBrush(fill);
            p.drawPolygon(q, 4);
        };
        face(0, 0, QColor(190, 190, 190));
        face(16, 0, QColor(0x5B, 0x86, 0xF0));  // shifted sideways only: the same height
    }, true);
}

QIcon newSolid() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::NewSolid));
}

QIcon triangulate() {
    return render([](QPainter& p) {
        paintMeshTriangle(p, QColor(30, 36, 48), 3.5, QColor(0xBF, 0xD0, 0xF8), QColor(0x5B, 0x86, 0xF0));
    }, true);
}

QIcon clearMesh() {
    // Triangulate's triangle, grayed, crossed out in red.
    return render([](QPainter& p) {
        paintMeshTriangle(p, QColor(30, 36, 48), 3.5, QColor(214, 218, 224), QColor(160, 166, 176));
        p.setPen(QPen(QColor(208, 32, 32), 7, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(14, 14), QPointF(50, 50));
        p.drawLine(QPointF(50, 14), QPointF(14, 50));
    }, true);
}

QIcon meshEdges() {
    // A square cut into triangles (a 3 x 3 grid and its diagonals): the triangles' edges, on
    // light gray, no blue (Triangulate's icon is a blue triangle).
    return render([](QPainter& p) {
        const QColor ink(30, 36, 48);
        const QRectF square(8, 8, 48, 48);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(214, 218, 224));
        p.drawRect(square);
        p.setPen(QPen(ink, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(Qt::NoBrush);
        for (int k = 1; k < 3; ++k) {
            p.drawLine(QPointF(8 + 16 * k, 8), QPointF(8 + 16 * k, 56));
            p.drawLine(QPointF(8, 8 + 16 * k), QPointF(56, 8 + 16 * k));
        }
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b) p.drawLine(QPointF(8 + 16 * a, 24 + 16 * b), QPointF(24 + 16 * a, 8 + 16 * b));
        p.setPen(QPen(ink, 4, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.drawRect(square);
    }, true);
}

QIcon lock(EyeState state) {
    // A padlock: closed (locked: dark; by a folder: gray), open and light (free).
    auto paint = [](const QColor& c, bool closed) {
        return render([c, closed](QPainter& p) {
            p.setPen(QPen(c, 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            QPainterPath shackle;  // the arc over the body (open: lifted to the right)
            const double dx = closed ? 0 : 12, dy = closed ? 0 : -6;
            shackle.moveTo(20 + dx, 30 + dy);
            shackle.lineTo(20 + dx, 22 + dy);
            shackle.arcTo(QRectF(20 + dx, 8 + dy, 24, 28), 180, -180);
            shackle.lineTo(44 + dx, 30 + dy);
            p.drawPath(shackle);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawRoundedRect(QRectF(12, 30, 40, 26), 4, 4);
        }, true);
    };
    static const QIcon locked = paint(QColor(40, 40, 40), true);
    static const QIcon byParent = paint(QColor(115, 115, 115), true);
    static const QIcon free = paint(QColor(200, 200, 200), false);
    static const QIcon partly = render([](QPainter& p) {  // a folder holding locked and free objects
        p.setPen(QPen(QColor(40, 40, 40), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        QPainterPath shackle;
        shackle.moveTo(20, 30);
        shackle.lineTo(20, 22);
        shackle.arcTo(QRectF(20, 8, 24, 28), 180, -180);
        shackle.lineTo(44, 30);
        p.drawPath(shackle);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(40, 40, 40));
        p.drawRoundedRect(QRectF(12, 30, 40, 26), 4, 4);
        p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        p.fillRect(QRectF(32, 0, 32, 64), QColor(200, 200, 200));
    }, true);
    switch (state) {
        case EyeState::Visible: return locked;
        case EyeState::PartlyHidden: return partly;
        case EyeState::HiddenByParent: return byParent;
        case EyeState::Hidden: return free;
    }
    return free;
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

QIcon chamfer() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Chamfer));
}
QIcon fillet() {
    return renderPixels(pixelicons::icon(pixelicons::Icon::Fillet));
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

QIcon pixel(int which) {
    return renderPixels(pixelicons::icon(pixelicons::Icon(which)));
}

}  // namespace icons
