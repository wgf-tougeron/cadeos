#include "PixelIcons.h"

#include <QPainter>
#include <QPolygon>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <utility>
#include <vector>

namespace {

constexpr int N = pixelicons::kSize;
using Pix = std::set<std::pair<int, int>>;

const QColor kInk("#1E2430");
const QColor kHiddenInk("#B4BBC6");   // hidden edges
const QColor kBlue("#5B86F0");        // the face of a view
const QColor kHiddenBlue("#BFD0F8");  // ... when it is hidden
const QColor kGlass("#E3ECFB");       // magnifier glass
const QColor kCyan(0, 200, 230);      // hover highlight
const QColor kRed("#D02828");
const QColor kDisplay(120, 160, 220);  // display icons' faces

QImage blank() {
    QImage im(N, N, QImage::Format_ARGB32);
    im.fill(Qt::transparent);
    return im;
}
void px(QImage& im, int x, int y, const QColor& c) {
    if (x >= 0 && y >= 0 && x < N && y < N) im.setPixelColor(x, y, c);
}
void put(QImage& im, const Pix& p, const QColor& c) {
    for (auto [x, y] : p) px(im, x, y, c);
}
Pix unite(std::initializer_list<Pix> parts) {
    Pix r;
    for (const Pix& p : parts) r.insert(p.begin(), p.end());
    return r;
}
/// Horizontal, vertical or 45-degree segment.
Pix seg(QPoint a, QPoint b) {
    Pix r;
    const int n = std::max(std::abs(b.x() - a.x()), std::abs(b.y() - a.y()));
    for (int k = 0; k <= n; ++k)
        r.insert({a.x() + (b.x() - a.x()) * k / std::max(n, 1), a.y() + (b.y() - a.y()) * k / std::max(n, 1)});
    return r;
}
Pix vline(int x, int y0, int y1) {
    Pix r;
    for (int y = y0; y <= y1; ++y) r.insert({x, y});
    return r;
}
/// 2:1 line (the regular steps of an iso drawing): one pixel at the vertex,
/// then pairs; dx, dy = +1 / -1; n steps.
Pix iso21(int x, int y, int dx, int dy, int n) {
    Pix r{{x, y}};
    for (int k = 1; k <= n; ++k) {
        r.insert({x + dx * (2 * k - 1), y + dy * k});
        r.insert({x + dx * 2 * k, y + dy * k});
    }
    return r;
}
/// 4-connected region around (sx, sy), bounded by the walls.
Pix flood(const Pix& walls, int sx, int sy) {
    Pix r;
    std::vector<std::pair<int, int>> stack{{sx, sy}};
    while (!stack.empty()) {
        auto [x, y] = stack.back();
        stack.pop_back();
        if (x < 0 || y < 0 || x >= N || y >= N || walls.count({x, y}) || r.count({x, y})) continue;
        r.insert({x, y});
        stack.insert(stack.end(), {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}});
    }
    return r;
}
void fillPolygon(QImage& im, const QPolygon& q, const QColor& c) {
    QPainter p(&im);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPolygon(q);
}
/// Pixels whose center is in the circle of diameter d centered on (cx, cy).
Pix disk(double cx, double cy, double d) {
    Pix r;
    const double r2 = d * d / 4;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
            if (dx * dx + dy * dy <= r2) r.insert({x, y});
        }
    return r;
}
/// Pixel-art disk of even diameter d around the corner (cx, cy): rounded
/// half-widths per row, symmetric about both axes.
Pix roundDisk(int cx, int cy, int d) {
    const double radius = d / 2.0;
    Pix r;
    for (int v = 0; v < d / 2; ++v) {
        const int h = int(std::lround(std::sqrt(radius * radius - (v + 0.5) * (v + 0.5))));
        for (int u = 0; u < h; ++u)
            for (int sx : {-1, 1})
                for (int sy : {-1, 1}) r.insert({sx < 0 ? cx - 1 - u : cx + u, sy < 0 ? cy - 1 - v : cy + v});
    }
    return r;
}
Pix erode(const Pix& p) {  // 4-neighbourhood
    Pix r;
    for (auto [x, y] : p)
        if (p.count({x - 1, y}) && p.count({x + 1, y}) && p.count({x, y - 1}) && p.count({x, y + 1})) r.insert({x, y});
    return r;
}
Pix minus(const Pix& a, const Pix& b) {
    Pix r;
    for (auto q : a)
        if (!b.count(q)) r.insert(q);
    return r;
}
Pix outline(const Pix& p) {
    return minus(p, erode(p));
}
/// Square dot of d x d pixels centered on pixel (x, y) (d odd).
Pix dot(int x, int y, int d) {
    Pix r;
    for (int j = -d / 2; j <= d / 2; ++j)
        for (int i = -d / 2; i <= d / 2; ++i) r.insert({x + i, y + j});
    return r;
}

// --- Cavalier cube --------------------------------------------------------------
// Front square (Y-) at (x0, y0), side s; the back square (Y+) shifted by d up and
// to the left. Faces: 0 front, 1 back, 2 left (X-), 3 right (X+), 4 top, 5 bottom;
// the visible ones are front, left and top.

struct Cavalier {
    int x0, y0, s, d;

    QPoint at(int fx, int fz, bool back) const {
        return QPoint(x0 + fx * s - (back ? d : 0), y0 + (1 - fz) * s - (back ? d : 0));
    }
    QPolygon quad(QPoint a, QPoint b, QPoint c, QPoint e) const { return QPolygon() << a << b << c << e; }
    QPolygon face(int k) const {
        switch (k) {
            case 0: return quad(at(0, 1, 0), at(1, 1, 0), at(1, 0, 0), at(0, 0, 0));
            case 1: return quad(at(0, 1, 1), at(1, 1, 1), at(1, 0, 1), at(0, 0, 1));
            case 2: return quad(at(0, 1, 0), at(0, 1, 1), at(0, 0, 1), at(0, 0, 0));
            case 3: return quad(at(1, 1, 0), at(1, 1, 1), at(1, 0, 1), at(1, 0, 0));
            case 4: return quad(at(0, 1, 0), at(0, 1, 1), at(1, 1, 1), at(1, 1, 0));
            default: return quad(at(0, 0, 0), at(0, 0, 1), at(1, 0, 1), at(1, 0, 0));
        }
    }
    static bool hiddenFace(int k) { return k == 1 || k == 3 || k == 5; }
    /// The 12 edges; hidden = the three meeting at the back bottom right corner.
    Pix edges(bool hidden) const {
        struct E {
            QPoint a, b;
            bool hidden;
        };
        std::vector<E> all;
        for (int b : {0, 1}) {
            all.push_back({at(0, 1, b), at(1, 1, b), false});
            all.push_back({at(0, 0, b), at(1, 0, b), b == 1});
            all.push_back({at(0, 0, b), at(0, 1, b), false});
            all.push_back({at(1, 0, b), at(1, 1, b), b == 1});
        }
        for (int fx : {0, 1})
            for (int fz : {0, 1}) all.push_back({at(fx, fz, 0), at(fx, fz, 1), fx == 1 && fz == 0});
        Pix r;
        for (const E& e : all)
            if (e.hidden == hidden) {
                const Pix p = seg(e.a, e.b);
                r.insert(p.begin(), p.end());
            }
        return r;
    }
    /// Back to front: hidden colored faces (light), hidden edges, visible colored
    /// faces (opaque), visible edges.
    void draw(QImage& im, const std::vector<int>& colored, const QColor& color, const QColor& hiddenColor) const {
        for (int k : colored)
            if (hiddenFace(k)) fillPolygon(im, face(k), hiddenColor);
        put(im, edges(true), kHiddenInk);
        for (int k : colored)
            if (!hiddenFace(k)) fillPolygon(im, face(k), color);
        put(im, edges(false), kInk);
    }
    /// A solid cube: the visible faces in one color, the visible edges.
    void drawSolid(QImage& im, const QColor& color) const {
        fillPolygon(im, QPolygon() << at(0, 1, 1) << at(1, 1, 1) << at(1, 1, 0) << at(1, 0, 0) << at(0, 0, 0) << at(0, 0, 1),
                    color);
        put(im, edges(false), kInk);
    }
};

// --- Iso cube (2:1 lines) -------------------------------------------------------
// Top vertex (C, T), half-width 2H (H rows), vertical edges L.

constexpr int C = 11, T = 0, H = 5, L = 12;

Pix isoVisibleEdges() {
    return unite({iso21(C, T, -1, 1, H), iso21(C, T, 1, 1, H), iso21(C, T + 2 * H, -1, -1, H), iso21(C, T + 2 * H, 1, -1, H),
                  vline(C - 2 * H, T + H, T + H + L), vline(C + 2 * H, T + H, T + H + L), vline(C, T + 2 * H, T + 2 * H + L),
                  iso21(C, T + 2 * H + L, -1, -1, H), iso21(C, T + 2 * H + L, 1, -1, H)});
}
Pix isoHiddenEdges() {
    return unite({vline(C, T, T + L), iso21(C, T + L, -1, 1, H), iso21(C, T + L, 1, 1, H)});
}
void isoCube(QImage& im, bool faces, bool edges, bool hidden) {
    const QColor top = kDisplay.lighter(125), left = kDisplay, right = kDisplay.darker(125);
    const Pix walls = isoVisibleEdges();
    const Pix topFace = flood(walls, C, T + H), leftFace = flood(walls, C - 5, T + H + 7),
              rightFace = flood(walls, C + 5, T + H + 7);
    if (faces) {
        put(im, topFace, top);
        put(im, leftFace, left);
        put(im, rightFace, right);
        if (!edges)  // the edges take the color of the face below / beside them
            for (auto [x, y] : walls) {
                const std::pair<int, int> around[] = {{x, y + 1}, {x - 1, y}, {x + 1, y}, {x, y - 1}};
                for (auto q : around) {
                    if (topFace.count(q) && q.second != y + 1) { px(im, x, y, top); break; }
                    if (leftFace.count(q)) { px(im, x, y, left); break; }
                    if (rightFace.count(q)) { px(im, x, y, right); break; }
                    if (topFace.count(q)) { px(im, x, y, top); break; }
                }
            }
    }
    if (hidden) put(im, isoHiddenEdges(), kHiddenInk);
    if (edges) put(im, walls, kInk);
}

// Flat iso square: top vertex (C, FY), half-width 2 FH.
constexpr int FY = 6, FH = 5;
Pix flatSquare() {
    return unite({iso21(C, FY, -1, 1, FH), iso21(C, FY, 1, 1, FH), iso21(C, FY + 2 * FH, -1, -1, FH),
                  iso21(C, FY + 2 * FH, 1, -1, FH)});
}

// --- Arrow cursor: vertical left side, 45-degree right side, tail at 2:1.
const char* const kArrow[] = {
    "B",          "BB",         "BWB",        "BWWB",       "BWWWB",      "BWWWWB",     "BWWWWWB",    "BWWWWWWB",
    "BWWWWWWWB",  "BWWWWBBBBB", "BWWWBWWB",   "BWWB.BWWB",  "BWB..BWWB",  "BB....BWWB", "B.....BWWB", ".......BB",
};
void arrow(QImage& im, int x0, int y0) {
    for (int r = 0; r < int(std::size(kArrow)); ++r)
        for (int c = 0; kArrow[r][c]; ++c) {
            if (kArrow[r][c] == 'B') px(im, x0 + c, y0 + r, kInk);
            else if (kArrow[r][c] == 'W') px(im, x0 + c, y0 + r, Qt::white);
        }
}

}  // namespace

namespace pixelicons {

QImage view(V3d_TypeOfOrientation o) {
    QImage im = blank();
    std::vector<int> faces;
    switch (o) {
        case V3d_Yneg: faces = {0}; break;
        case V3d_Ypos: faces = {1}; break;
        case V3d_Xneg: faces = {2}; break;
        case V3d_Xpos: faces = {3}; break;
        case V3d_Zpos: faces = {4}; break;
        case V3d_Zneg: faces = {5}; break;
        case V3d_XnegYnegZpos: faces = {2, 4, 0}; break;
        case V3d_XposYposZneg: faces = {3, 5, 1}; break;
        default: break;
    }
    Cavalier{8, 8, 13, 6}.draw(im, faces, kBlue, kHiddenBlue);
    return im;
}

QImage fit(bool selection) {
    QImage im = blank();
    // Lens: a pixel-art circle of diameter 16 around the corner (9, 9), a 1-pixel ring.
    const int c = 9;
    const int widths[8] = {3, 5, 6, 7, 7, 8, 8, 8};  // half-widths per row from the top
    Pix lens;
    for (int row = 0; row < 8; ++row)
        for (int u = 0; u < widths[row]; ++u)
            for (int sx : {-1, 1})
                for (int sy : {-1, 1}) lens.insert({sx < 0 ? c - 1 - u : c + u, sy < 0 ? c - 8 + row : c + 7 - row});
    const Pix glass = erode(lens);
    for (auto [x, y] : lens) px(im, x, y, glass.count({x, y}) ? kGlass : kInk);
    // Shine: the second layer of glass along the upper-left contour.
    const Pix in1 = erode(glass), in2 = erode(in1);
    for (auto [x, y] : in1)
        if (!in2.count({x, y})) {
            const double a = std::atan2(c - (y + 0.5), (x + 0.5) - c) * 180 / M_PI;
            if (a > 118 && a < 152) px(im, x, y, Qt::white);
        }
    // Handle: 45 degrees, 3 pixels across.
    for (int k = c + 5; k <= 21; ++k) {
        px(im, k, k, kInk);
        px(im, k + 1, k, kInk);
        px(im, k, k + 1, kInk);
    }
    px(im, 22, 22, kInk);
    if (selection) Cavalier{7, 7, 5, 2}.drawSolid(im, kBlue);
    return im;
}

QImage hover() {
    QImage im = blank();
    Cavalier{6, 6, 11, 5}.drawSolid(im, kCyan);
    arrow(im, 11, 8);
    return im;
}

QImage rotationCenter(bool reset) {
    QImage im = blank();
    if (reset) {
        const int c = 12;
        put(im, roundDisk(c, c, 6), kInk);
        const Pix sign = roundDisk(c, c, 20);
        put(im, minus(sign, erode(erode(sign))), kRed);  // a 2-pixel ring
        for (int k = 5; k <= 18; ++k) {  // the bar: 45 degrees, 3 pixels across
            px(im, k, k, kRed);
            px(im, k + 1, k, kRed);
            px(im, k, k + 1, kRed);
        }
        return im;
    }
    const int cx = 12, cy = 13, d = 18;
    for (auto [x, y] : outline(roundDisk(cx, cy, d))) {
        const double a = std::atan2(cy - (y + 0.5), (x + 0.5) - cx) * 180 / M_PI;
        if (x >= cx && a > 45 && a <= 90) continue;  // the gap, right of the arrowhead
        px(im, x, y, kInk);
    }
    // Arrowhead at the top, pointing right (clockwise), symmetric about the ring.
    const int top = cy - d / 2, first = top - 3, last = top + 3;
    for (int y = first; y <= last; ++y)
        for (int k = 0; k <= std::min(y - first, last - y); ++k) px(im, cx + k, y, kInk);
    put(im, roundDisk(cx, cy, 6), kInk);
    return im;
}

QImage displayFlag(int flag) {
    QImage im = blank();
    const Pix square = flatSquare();
    if (flag == 4) {
        put(im, square, kDisplay);
        put(im, flood(square, C, FY + FH), kDisplay);
    } else if (flag == 2) {
        put(im, square, kInk);
    } else {
        for (auto [x, y] : std::vector<std::pair<int, int>>{{C, FY}, {C - 2 * FH, FY + FH}, {C + 2 * FH, FY + FH}, {C, FY + 2 * FH}})
            put(im, dot(x, y, 3), kInk);
    }
    return im;
}

QImage displayMode(int mode) {
    QImage im = blank();
    isoCube(im, mode != 0, mode != 1, mode == 0);
    return im;
}

QImage connections() {
    // Two half chain links facing each other, joined by a bar (2-pixel strokes).
    QImage im = blank();
    auto half = [](double cx, double cy, bool leftHalf) {
        Pix r;
        for (auto q : minus(disk(cx, cy, 10), disk(cx, cy, 6)))
            if (leftHalf ? q.first < cx : q.first >= cx) r.insert(q);
        return r;
    };
    Pix s = unite({half(6, 12, true), half(18, 12, false)});
    for (int x = 6; x <= 9; ++x)
        for (int y : {7, 8, 15, 16}) s.insert({x, y});
    for (int x = 14; x <= 17; ++x)
        for (int y : {7, 8, 15, 16}) s.insert({x, y});
    for (int x = 7; x <= 16; ++x)
        for (int y : {11, 12}) s.insert({x, y});
    put(im, s, kInk);
    return im;
}

QImage changeColor() {
    QImage im = blank();
    const std::pair<QPointF, QColor> drops[] = {
        {{8.5, 8.5}, QColor("#E15759")}, {{15.5, 8.5}, QColor("#59A14F")}, {{12, 15}, QColor("#4E79A7")}};
    for (const auto& [c, color] : drops) {
        const Pix d = disk(c.x(), c.y(), 13);
        put(im, d, color);
        put(im, outline(d), kInk);
    }
    return im;
}

QImage randomColors() {
    QImage im = blank();
    const QColor colors[9] = {QColor("#4E79A7"), QColor("#F28E2B"), QColor("#59A14F"), QColor("#E15759"), QColor("#EDC948"),
                              QColor("#76B7B2"), QColor("#B07AA1"), QColor("#FF9DA7"), QColor("#9C755F")};
    for (int y = 1; y <= 22; ++y)
        for (int x = 1; x <= 22; ++x) px(im, x, y, kInk);
    for (int i = 0; i < 9; ++i)
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 6; ++x) px(im, 2 + (i % 3) * 7 + x, 2 + (i / 3) * 7 + y, colors[i]);
    return im;
}

QImage transparency() {
    QImage im = blank();
    auto rect = [&](int x0, int y0, int x1, int y1, const QColor& c) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) px(im, x, y, c);
    };
    rect(1, 1, 14, 14, kInk);
    rect(2, 2, 13, 13, QColor("#787878"));
    rect(9, 9, 22, 22, kInk);
    rect(10, 10, 21, 21, QColor("#C8D8F2"));
    rect(10, 10, 13, 13, QColor("#8C99AE"));  // the gray square seen through the glass
    for (int k = 10; k <= 14; ++k) {           // and its edges
        px(im, k, 14, QColor("#5E6878"));
        px(im, 14, k, QColor("#5E6878"));
    }
    return im;
}

QImage deflection() {
    // A half circle (gray) and its two facets at 45 degrees, vertices on the curve.
    QImage im = blank();
    for (auto q : outline(disk(11.5, 17.5, 21)))
        if (q.second <= 17) px(im, q.first, q.second, QColor("#8C95A3"));
    Pix facets;
    for (int k = 0; k <= 10; ++k) {
        facets.insert({1 + k, 17 - k});
        facets.insert({21 - k, 17 - k});
    }
    put(im, facets, kInk);
    for (auto [x, y] : std::vector<std::pair<int, int>>{{1, 17}, {11, 7}, {21, 17}}) put(im, dot(x, y, 3), kInk);
    return im;
}

}  // namespace pixelicons
