#include "PixelIcons.h"
#include "IconPixels.h"

#include <QPainter>
#include <QPolygon>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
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
    "B",         "BB",         "BWB",      "BWWB",     "BWWWB",     "BWWWWB",    "BWWWWWB",   "BWWWWWWB",
    "BWWWWWWWB", "BWWWWWBBBB", "BWWBWWB",  "BWB.BWWB", "BB..BWWB",  "B....BWWB", ".....BWWB", "......BB",
};
void arrow(QImage& im, int x0, int y0) {
    for (int r = 0; r < int(std::size(kArrow)); ++r)
        for (int c = 0; kArrow[r][c]; ++c) {
            if (kArrow[r][c] == 'B') px(im, x0 + c, y0 + r, kInk);
            else if (kArrow[r][c] == 'W') px(im, x0 + c, y0 + r, Qt::white);
        }
}


// --- Generic helpers for the other icons -----------------------------------------

const QColor kGrayTop("#E6E6E6"), kGrayLeft("#C8C8C8"), kGrayRight("#A6A6A6");  // shapes
const QColor kGreen("#2E9E4F");
QColor kConstraint("#2E9E4F");  // sketch constraints and dimensions (green; see icon(which, accent))
const QColor kOrange("#EE8A3A");
const QColor kMeasure("#1A3A8F");
const QColor kMagenta("#D23FD2");  // selection modes

constexpr int gBigCircle = 21;  // diameter of the big circles
/// A big circle centered in the icon: even diameters around the center corner,
/// odd ones on the center pixel.
Pix bigDisk(int d) {
    return d % 2 == 0 ? roundDisk(12, 12, d) : disk(11.5, 11.5, d);
}

struct Tones {
    QColor top, left, right;
};
Tones tones(const QColor& base) {
    return {base.lighter(125), base, base.darker(125)};
}
const Tones kGray{kGrayTop, kGrayLeft, kGrayRight};

void rect(QImage& im, int x0, int y0, int x1, int y1, const QColor& c) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) px(im, x, y, c);
}
Pix rectPix(int x0, int y0, int x1, int y1) {
    Pix r;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) r.insert({x, y});
    return r;
}
void frame(QImage& im, int x0, int y0, int x1, int y1, const QColor& c) {
    for (int x = x0; x <= x1; ++x) { px(im, x, y0, c); px(im, x, y1, c); }
    for (int y = y0; y <= y1; ++y) { px(im, x0, y, c); px(im, x1, y, c); }
}
/// Dashed frame: 2 pixels on, 2 off, following the outline.
void dashedFrame(QImage& im, int x0, int y0, int x1, int y1, const QColor& c) {
    std::vector<std::pair<int, int>> path;
    for (int x = x0; x < x1; ++x) path.push_back({x, y0});
    for (int y = y0; y < y1; ++y) path.push_back({x1, y});
    for (int x = x1; x > x0; --x) path.push_back({x, y1});
    for (int y = y1; y > y0; --y) path.push_back({x0, y});
    for (size_t k = 0; k < path.size(); ++k)
        if (k % 4 < 2) px(im, path[k].first, path[k].second, c);
}
/// Pixels whose center is inside the axis-aligned ellipse.
Pix ellipse(double cx, double cy, double rx, double ry) {
    Pix r;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const double dx = (x + 0.5 - cx) / rx, dy = (y + 0.5 - cy) / ry;
            if (dx * dx + dy * dy <= 1) r.insert({x, y});
        }
    return r;
}
/// 1-pixel 8-connected outline (pixels with an 8-neighbour outside).
Pix outline8(const Pix& p) {
    Pix r;
    for (auto [x, y] : p)
        for (int j = -1; j <= 1 && !r.count({x, y}); ++j)
            for (int i = -1; i <= 1; ++i)
                if (!p.count({x + i, y + j})) { r.insert({x, y}); break; }
    return r;
}
Pix erodeAll(const Pix& p) {
    return minus(p, outline8(p));
}
/// Round dot: 3 = 3 x 3; 5 = 5 x 5 without its corners.
Pix roundDot(int x, int y, int d) {
    Pix r;
    const int h = d / 2;
    for (int j = -h; j <= h; ++j)
        for (int i = -h; i <= h; ++i)
            if (!(d >= 5 && std::abs(i) == h && std::abs(j) == h)) r.insert({x + i, y + j});
    return r;
}
/// 45-degree line, w pixels wide horizontally: from (x, y), n steps, dx / dy = +1 / -1.
Pix diag(int x, int y, int dx, int dy, int n, int w = 1) {
    Pix r;
    for (int k = 0; k <= n; ++k)
        for (int t = 0; t < w; ++t) r.insert({x + dx * k + t, y + dy * k});
    return r;
}
/// Arrowheads: filled triangles with 45-degree sides. Up / down / left / right:
/// tip at (x, y), h rows / columns.
Pix headUp(int x, int y, int h) {
    Pix r;
    for (int k = 0; k < h; ++k)
        for (int i = -k; i <= k; ++i) r.insert({x + i, y + k});
    return r;
}
Pix headDown(int x, int y, int h) {
    Pix r;
    for (int k = 0; k < h; ++k)
        for (int i = -k; i <= k; ++i) r.insert({x + i, y - k});
    return r;
}
Pix headLeft(int x, int y, int h) {
    Pix r;
    for (int k = 0; k < h; ++k)
        for (int i = -k; i <= k; ++i) r.insert({x + k, y + i});
    return r;
}
Pix headRight(int x, int y, int h) {
    Pix r;
    for (int k = 0; k < h; ++k)
        for (int i = -k; i <= k; ++i) r.insert({x - k, y + i});
    return r;
}
/// Diagonal arrowhead: a right triangle, the tip at (x, y), its legs horizontal
/// and vertical (n pixels), pointing (dx, dy) = (+1 / -1, +1 / -1).
Pix headDiag(int x, int y, int dx, int dy, int n) {
    Pix r;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n - j; ++i) r.insert({x - dx * i, y - dy * j});
    return r;
}
/// Slender arrowhead (longer than wide) pointing up-right at 45 degrees: the
/// pixels within the triangle from the tip (continuous coordinates) back `len`,
/// `half` wide on each side at its base.
Pix slenderHead(double tx, double ty, double len, double half) {
    Pix r;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const double dx = tx - (x + 0.5), dy = (y + 0.5) - ty;
            const double along = (dx + dy) / std::sqrt(2.0), across = std::abs(dx - dy) / std::sqrt(2.0);
            if (along >= 0 && along <= len && across <= half * along / len) r.insert({x, y});
        }
    return r;
}
Pix plusSign(int cx, int cy, int half, int thick = 3) {
    Pix r;
    for (int t = -(thick / 2); t <= thick / 2; ++t)
        for (int k = -half; k <= half; ++k) {
            r.insert({cx + k, cy + t});
            r.insert({cx + t, cy + k});
        }
    return r;
}
Pix minusSign(int cx, int cy, int half, int thick = 3) {
    Pix r;
    for (int t = -(thick / 2); t <= thick / 2; ++t)
        for (int k = -half; k <= half; ++k) r.insert({cx + k, cy + t});
    return r;
}
/// A sign with a 1-pixel white border (so that it stands out over a drawing).
void sign(QImage& im, const Pix& s, const QColor& c) {
    Pix border;
    for (auto [x, y] : s)
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i)
                if (!s.count({x + i, y + j})) border.insert({x + i, y + j});
    put(im, border, Qt::white);
    put(im, s, c);
}

/// Pixel fonts: 5 x 7 (channel numbers) and 3 x 5 (small numbers).
const char* const kDigits5x7[10][7] = {
    {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}, {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."},
    {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}, {"####.", "....#", "....#", ".###.", "....#", "....#", "####."},
    {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}, {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."},
    {".###.", "#....", "#....", "####.", "#...#", "#...#", ".###."}, {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."},
    {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}, {".###.", "#...#", "#...#", ".####", "....#", "....#", ".###."}};
const char* const kDigits3x5[10][5] = {
    {"###", "#.#", "#.#", "#.#", "###"}, {".#.", "##.", ".#.", ".#.", "###"}, {"###", "..#", "###", "#..", "###"},
    {"###", "..#", "###", "..#", "###"}, {"#.#", "#.#", "###", "..#", "..#"}, {"###", "#..", "###", "..#", "###"},
    {"###", "#..", "###", "#.#", "###"}, {"###", "..#", "..#", "..#", "..#"}, {"###", "#.#", "###", "#.#", "###"},
    {"###", "#.#", "###", "..#", "###"}};
void digit(QImage& im, int d, int x0, int y0, int scale, bool big, const QColor& c) {
    const int rows = big ? 7 : 5;
    for (int r = 0; r < rows; ++r) {
        const char* line = big ? kDigits5x7[d][r] : kDigits3x5[d][r];
        for (int k = 0; line[k]; ++k)
            if (line[k] == '#') rect(im, x0 + k * scale, y0 + r * scale, x0 + k * scale + scale - 1, y0 + r * scale + scale - 1, c);
    }
}

// --- Iso boxes (2:1 edges) --------------------------------------------------------
// Top (back) vertex at (u, v); a rows along the left-down edge, b rows along the
// right-down edge, height l pixels.
struct IsoBox {
    int u, v, a, b, l;

    QPoint left() const { return {u - 2 * a, v + a}; }
    QPoint right() const { return {u + 2 * b, v + b}; }
    QPoint front() const { return {u - 2 * a + 2 * b, v + a + b}; }
    Pix topEdges() const {
        const QPoint L = left(), R = right();
        return unite({iso21(u, v, -1, 1, a), iso21(u, v, 1, 1, b), iso21(L.x(), L.y(), 1, 1, b), iso21(R.x(), R.y(), -1, 1, a)});
    }
    Pix visibleEdges() const {
        const QPoint L = left(), R = right(), F = front();
        Pix r = topEdges();
        if (l > 0) {
            r = unite({r, vline(L.x(), L.y(), L.y() + l), vline(R.x(), R.y(), R.y() + l), vline(F.x(), F.y(), F.y() + l),
                       iso21(F.x(), F.y() + l, -1, -1, b), iso21(F.x(), F.y() + l, 1, -1, a)});
        }
        return r;
    }
    Pix hiddenEdges() const {
        return unite({vline(u, v, v + l), iso21(u, v + l, -1, 1, a), iso21(u, v + l, 1, 1, b)});
    }
    Pix topFace() const { return flood(topEdges(), u, v + 2); }
    Pix leftFace() const {
        const QPoint L = left(), F = front();
        return flood(visibleEdges(), (L.x() + F.x()) / 2, (L.y() + F.y()) / 2 + l / 2);
    }
    Pix rightFace() const {
        const QPoint R = right(), F = front();
        return flood(visibleEdges(), (R.x() + F.x()) / 2, (R.y() + F.y()) / 2 + l / 2);
    }
    void draw(QImage& im, const Tones& t, bool hidden = false) const {
        put(im, topFace(), t.top);
        if (l > 1) {
            put(im, leftFace(), t.left);
            put(im, rightFace(), t.right);
        }
        if (hidden) put(im, hiddenEdges(), kHiddenInk);
        put(im, visibleEdges(), kInk);
    }
};

// --- Ray casting (curved solids) ---------------------------------------------------
// Same projection as the iso boxes: X to the right-up, Y to the left-up, Z up;
// s pixels per unit horizontally (x - y), s / 2 vertically (x + y), 1.2 s for z.

struct Solid {
    std::function<double(double, double, double)> f;  // < 0 inside
    QColor color;
    std::function<bool(double, double, double)> special;  // plane faces of another color, where true
    QColor specialColor;
};

void rayCast(QImage& im, const std::vector<Solid>& solids, double cu, double cv, double s, int only = -1) {
    const double lz = 1.2 * s;
    double light[3] = {-0.9, 0.25, 1.6};
    const double ln = std::sqrt(light[0] * light[0] + light[1] * light[1] + light[2] * light[2]);
    for (double& c : light) c /= ln;
    struct Hit {
        int id = -1;  // solid * 16 + facet
        double depth = 0, x = 0, y = 0, z = 0, n[3] = {0, 0, 0};
        QColor color;
    };
    std::vector<Hit> hits(N * N);
    auto point = [&](double u, double v, double d, double& x, double& y, double& z) {
        const double a = (u - cu) / s, sum = (cv - v + lz * d) / (s / 2 + lz);
        x = (sum + a) / 2;
        y = (sum - a) / 2;
        z = sum - d;
    };
    for (int py = 0; py < N; ++py)
        for (int pxl = 0; pxl < N; ++pxl) {
            const double u = pxl + 0.5, v = py + 0.5;
            for (double d = -4; d < 4; d += 0.004) {
                double x, y, z;
                point(u, v, d, x, y, z);
                int found = -1;
                for (size_t i = 0; i < solids.size(); ++i)
                    if (solids[i].f(x, y, z) < 0) { found = int(i); break; }
                if (found < 0) continue;
                const auto& f = solids[found].f;
                const double e = 1e-3;
                double n[3] = {f(x + e, y, z) - f(x - e, y, z), f(x, y + e, z) - f(x, y - e, z), f(x, y, z + e) - f(x, y, z - e)};
                const double nn = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                for (double& c : n) c /= nn > 0 ? nn : 1;
                // A facet id for plane faces (the normal is the same a little
                // further along the surface); curved surfaces are one smooth piece.
                int facet = 15;
                auto normalAt = [&](double qx, double qy, double qz, double* m) {
                    m[0] = f(qx + e, qy, qz) - f(qx - e, qy, qz);
                    m[1] = f(qx, qy + e, qz) - f(qx, qy - e, qz);
                    m[2] = f(qx, qy, qz + e) - f(qx, qy, qz - e);
                    const double mm = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
                    for (int k = 0; k < 3; ++k) m[k] /= mm > 0 ? mm : 1;
                };
                // A unit tangent: the normal crossed with the axis it is least along.
                int least = 0;
                for (int k = 1; k < 3; ++k)
                    if (std::abs(n[k]) < std::abs(n[least])) least = k;
                double ax[3] = {0, 0, 0};
                ax[least] = 1;
                double t1[3] = {n[1] * ax[2] - n[2] * ax[1], n[2] * ax[0] - n[0] * ax[2], n[0] * ax[1] - n[1] * ax[0]};
                const double tn = std::sqrt(t1[0] * t1[0] + t1[1] * t1[1] + t1[2] * t1[2]);
                for (double& c : t1) c /= tn;
                const double t2[3] = {n[1] * t1[2] - n[2] * t1[1], n[2] * t1[0] - n[0] * t1[2], n[0] * t1[1] - n[1] * t1[0]};
                double m1[3], m2[3];  // both directions: a cone or a cylinder is flat along its lines
                normalAt(x + 0.04 * t1[0], y + 0.04 * t1[1], z + 0.04 * t1[2], m1);
                normalAt(x + 0.04 * t2[0], y + 0.04 * t2[1], z + 0.04 * t2[2], m2);
                if (m1[0] * n[0] + m1[1] * n[1] + m1[2] * n[2] > 0.9995 && m2[0] * n[0] + m2[1] * n[1] + m2[2] * n[2] > 0.9995) {
                    facet = 6;
                    for (int k = 0; k < 3; ++k)
                        if (std::abs(n[k]) > 0.97) facet = k * 2 + (n[k] > 0);
                }
                const double lit = n[0] * light[0] + n[1] * light[1] + n[2] * light[2];
                const bool special = facet != 15 && solids[found].special && solids[found].special(x, y, z);
                const QColor base = special ? solids[found].specialColor : solids[found].color;
                Hit& h = hits[py * N + pxl];
                h.id = found * 16 + facet;
                h.depth = d;
                h.x = x;
                h.y = y;
                h.z = z;
                for (int k = 0; k < 3; ++k) h.n[k] = n[k];
                h.color = lit > 0.72 ? base.lighter(125) : lit > 0.3 ? base : base.darker(130);
                break;
            }
        }
    // Ink: the silhouettes (against the background or a surface far behind: drawn
    // on the nearer pixel) and the creases between facets / solids (one side).
    const double far = 4.0 / s;  // 3D gap meaning another surface (about 4 pixels)
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const Hit& h = hits[y * N + x];
            if (h.id < 0) continue;
            if (only >= 0) {  // only that solid, outlined against everything else
                if (h.id / 16 != only) continue;
                bool border = false;
                const int around[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
                for (const auto& a : around) {
                    const int qx = x + a[0], qy = y + a[1];
                    border = border || qx < 0 || qy < 0 || qx >= N || qy >= N || hits[qy * N + qx].id / 16 != only ||
                             hits[qy * N + qx].id < 0;
                }
                px(im, x, y, border ? kInk : h.color);
                continue;
            }
            bool edge = false;
            const int around[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
            for (int k = 0; k < 4 && !edge; ++k) {
                const int qx = x + around[k][0], qy = y + around[k][1];
                if (qx < 0 || qy < 0 || qx >= N || qy >= N) { edge = true; break; }
                const Hit& q = hits[qy * N + qx];
                if (q.id < 0) { edge = true; break; }
                const double gap = std::sqrt((q.x - h.x) * (q.x - h.x) + (q.y - h.y) * (q.y - h.y) + (q.z - h.z) * (q.z - h.z));
                // Another surface behind: the neighbour's ray goes clearly beyond
                // this pixel's tangent plane (a steep continuous surface does not).
                double ax, ay, az, bx, by, bz;
                point(qx + 0.5, qy + 0.5, 0, ax, ay, az);
                point(qx + 0.5, qy + 0.5, 1, bx, by, bz);
                const double nb = (bx - ax) * h.n[0] + (by - ay) * h.n[1] + (bz - az) * h.n[2];
                const double na = (h.x - ax) * h.n[0] + (h.y - ay) * h.n[1] + (h.z - az) * h.n[2];
                const double onPlane = std::abs(nb) > 1e-3 ? na / nb : 1e9;  // depth where it meets the plane
                if (q.depth > h.depth && gap > far && (q.depth > onPlane + 0.15 || gap > 2 * far)) edge = true;
                else if (q.id != h.id && k < 2) edge = true;       // crease: one side only
            }
            px(im, x, y, edge ? kInk : h.color);
        }
}

double boxF(double x, double y, double z, double cx, double cy, double cz, double hx, double hy, double hz) {
    return std::max({std::abs(x - cx) - hx, std::abs(y - cy) - hy, std::abs(z - cz) - hz});
}
double torusF(double x, double y, double z, double big, double small) {
    const double q = std::sqrt(x * x + y * y) - big;
    return q * q + z * z - small * small;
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
    Cavalier{6, 6, 10, 5}.drawSolid(im, kCyan);
    arrow(im, 12, 8);
    return im;
}

/// An icon drawn by hand (tools/png_to_icon_pixels.py: src/IconPixels.h).
QImage handDrawn(const std::uint32_t* pixels) {
    QImage im = blank();
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) im.setPixel(x, y, pixels[y * N + x]);
    return im;
}

QImage turnView(bool clockwise) {
    return handDrawn(clockwise ? iconpixels::kTurnClockwise : iconpixels::kTurnCounterclockwise);
}

QImage rotationMode(int mode) {
    using namespace iconpixels;
    return handDrawn(mode == 0 ? kRotationAutomatic : mode == 1 ? kRotationAroundCursor : kRotationAroundViewCenter);
}

QImage rotationCenter(bool reset) {
    if (!reset) return handDrawn(iconpixels::kSetRotationCenter);
    QImage im = blank();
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

QImage orientation() {
    // An edge with an arrow head at its end (2-pixel strokes, 45-degree head).
    QImage im = blank();
    Pix s;
    for (int x = 3; x <= 19; ++x)
        for (int y : {11, 12}) s.insert({x, y});
    for (int k = 0; k <= 6; ++k)
        for (int t = 0; t <= 1; ++t) {
            s.insert({20 - k - t, 11 - k});
            s.insert({20 - k - t, 12 + k});
        }
    put(im, s, kInk);
    return im;
}

QImage boundary() {
    // A light square face, its outline in thick ink: the boundary.
    QImage im = blank();
    Pix inside, ring;
    for (int y = 4; y <= 19; ++y)
        for (int x = 4; x <= 19; ++x) (x <= 6 || x >= 17 || y <= 6 || y >= 17 ? ring : inside).insert({x, y});
    put(im, inside, kGrayTop);
    put(im, ring, kInk);
    return im;
}

QImage reverseEdges() {
    // Two edges, the top one pointing right, the bottom one left (2-pixel strokes, 45-degree heads).
    QImage im = blank();
    Pix s;
    auto arrow = [&s](int y, bool right) {
        for (int x = 3; x <= 20; ++x)
            for (int t : {0, 1}) s.insert({x, y + t});
        const int tip = right ? 20 : 3;
        for (int k = 0; k <= 4; ++k)
            for (int t = 0; t <= 1; ++t) {
                const int x = right ? tip - k - t : tip + k + t;
                s.insert({x, y - k});
                s.insert({x, y + 1 + k});
            }
    };
    arrow(6, true);
    arrow(16, false);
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


QImage channel(int number, const QColor& color, bool withDigit) {
    QImage im = blank();
    rect(im, 1, 1, 22, 22, color);
    frame(im, 1, 1, 22, 22, kInk);
    for (auto [x, y] : std::vector<std::pair<int, int>>{{1, 1}, {22, 1}, {1, 22}, {22, 22}}) {  // rounded corners
        px(im, x, y, Qt::transparent);
        px(im, x + (x == 1 ? 1 : -1), y + (y == 1 ? 1 : -1), kInk);
    }
    if (withDigit) digit(im, std::clamp(number, 0, 9), 7, 5, 2, true, color.lightness() > 150 ? kInk : QColor(Qt::white));
    return im;
}

QImage small(Small which, const QColor& color) {
    // Drawn in the top left 16 x 16 pixels of a 24 x 24 canvas (the helpers' grid).
    QImage im = blank();
    switch (which) {
        case Small::Point:
            put(im, roundDisk(8, 8, 6), kInk);
            break;
        case Small::Edge:
            put(im, diag(3, 12, 1, -1, 9, 1), kInk);
            put(im, dot(3, 12, 3), kInk);
            put(im, dot(12, 3, 3), kInk);
            break;
        case Small::Wire: {
            const std::vector<QPoint> pts = {{1, 14}, {5, 6}, {9, 14}, {14, 4}};
            Pix line;
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                const QPoint a = pts[i], b = pts[i + 1];
                const int n = std::abs(b.y() - a.y()), sx = b.x() > a.x() ? 1 : -1, sy = b.y() > a.y() ? 1 : -1;
                for (int k = 0; k <= n; ++k) line.insert({a.x() + sx * (k / 2), a.y() + sy * k});
            }
            put(im, line, kInk);
            put(im, dot(1, 14, 3), kInk);
            put(im, dot(14, 4, 3), kInk);
            put(im, dot(5, 6, 3), kInk);  // the vertices between the edges
            put(im, dot(9, 14, 3), kInk);
            break;
        }
        case Small::Face:
            IsoBox{8, 5, 3, 3, 0}.draw(im, kGray);
            break;
        case Small::Shell: {
            const IsoBox floor{9, 8, 3, 3, 0};
            const QPoint l = floor.left();
            const Pix wall = unite({iso21(l.x(), l.y() - 7, 1, -1, 3), vline(l.x(), l.y() - 7, l.y()), vline(floor.u, floor.v - 7, floor.v),
                                    iso21(l.x(), l.y(), 1, -1, 3)});
            floor.draw(im, kGray);
            put(im, flood(wall, l.x() + 2, l.y() - 3), kGrayRight);
            put(im, wall, kInk);
            break;
        }
        case Small::Solid:
            IsoBox{8, 0, 3, 3, 9}.draw(im, kGray);
            break;
        case Small::CompSolid:
            IsoBox{8, 0, 3, 1, 9}.draw(im, kGray);
            IsoBox{10, 1, 3, 2, 9}.draw(im, tones(kBlue));
            break;
        case Small::Compound: {
            IsoBox{6, 0, 3, 3, 8}.draw(im, kGray);
            const Pix ball = disk(11.5, 11.5, 7);  // 7 pixels, centered on pixel (11, 11)
            put(im, ball, QColor("#9C9C9C"));
            put(im, dot(10, 10, 3), QColor("#C4C4C4"));
            put(im, outline(ball), kInk);
            break;
        }
        case Small::Measure:
            put(im, unite({vline(0, 3, 13), vline(15, 3, 13)}), kInk);
            put(im, rectPix(2, 8, 13, 8), kMeasure);
            put(im, headLeft(1, 8, 3), kMeasure);
            put(im, headRight(14, 8, 3), kMeasure);
            break;
        case Small::Folder: {
            const QColor body("#E8C46A"), tab("#D4A94A");
            rect(im, 1, 3, 6, 4, tab);
            frame(im, 1, 2, 6, 4, kInk);
            rect(im, 1, 4, 14, 13, body);
            frame(im, 1, 4, 14, 13, kInk);
            break;
        }
        case Small::Eye: {
            const char* const rows[] = {".....######.....", "...##......##...", "..#...####...#..", ".#...######...#.", "#....######....#",
                                        "#....######....#", ".#...######...#.", "..#...####...#..", "...##......##...", ".....######....."};
            for (int r = 0; r < 10; ++r)
                for (int c = 0; c < 16; ++c)
                    if (rows[r][c] == '#') px(im, c, 3 + r, color);
            break;
        }
        case Small::Check: {
            for (int k = 0; k <= 4; ++k) { px(im, 2 + k, 7 + k, color); px(im, 2 + k, 8 + k, color); }
            for (int k = 0; k <= 8; ++k) { px(im, 6 + k, 11 - k, color); px(im, 6 + k, 12 - k, color); }
            break;
        }
    }
    return im.copy(0, 0, 16, 16);
}

/// A cavalier picture (depth one pixel right and one up per pixel: 45-degree steps): faces as polygons in the
/// picture, painted in order (a later one over an earlier one); each pixel the color of the face over it, the
/// silhouette and the lines where two faces meet in ink, one pixel wide.
struct CavalierFace {
    QPolygonF outline;
    QColor color;
};
void cavalier(QImage& im, const std::vector<CavalierFace>& faces) {
    int label[kSize][kSize] = {};
    for (size_t f = 0; f < faces.size(); ++f)
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                if (faces[f].outline.containsPoint(QPointF(x + 0.5, y + 0.5), Qt::OddEvenFill)) label[y][x] = int(f) + 1;
    auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= kSize || y >= kSize ? 0 : label[y][x]; };
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x) {
            const int a = label[y][x];
            if (!a) continue;
            const bool silhouette = !at(x - 1, y) || !at(x + 1, y) || !at(x, y - 1) || !at(x, y + 1);
            const bool seam = (at(x + 1, y) && at(x + 1, y) != a) || (at(x, y + 1) && at(x, y + 1) != a);
            px(im, x, y, silhouette || seam ? kInk : faces[size_t(a - 1)].color);
        }
}
/// A point (X right, Y depth, Z up) in a cavalier picture whose origin (X = Y = Z = 0) is at (x0, y0).
QPointF cav(double x0, double y0, double X, double Y, double Z) { return QPointF(x0 + X + Y, y0 - Z - Y); }

/// A picture drawn pixel by pixel: 24 rows of 24 characters, '.' nothing, 'k' the ink, 'g' the fill, 'l' the light
/// fill (the transformations: flat greens).
void ascii(QImage& im, const char* const rows[kSize]) {
    const QColor ink = kInk, fill("#3FA34D"), light("#BFE3C4");  // (black outlines, as everywhere)
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize && rows[y][x]; ++x)
            switch (rows[y][x]) {
                case 'k': px(im, x, y, ink); break;
                case 'g': px(im, x, y, fill); break;
                case 'l': px(im, x, y, light); break;
                case 'b': px(im, x, y, QColor("#5B86F0")); break;  // (faces: blues)
                case 'c': px(im, x, y, QColor("#C9D7F7")); break;
                case 'd': px(im, x, y, QColor("#8E96A3")); break;  // a seam fading
                case 'r': px(im, x, y, QColor("#D23C32")); break;  // red (a mark, an undercut)
                case 'y': px(im, x, y, QColor("#F0C81E")); break;
                case 'o': px(im, x, y, QColor("#F08C28")); break;
                case 'w': px(im, x, y, QColor("#FFFFFF")); break;
                case 'm': px(im, x, y, QColor("#B4BBC6")); break;  // light gray (metal)
                case 'n': px(im, x, y, QColor("#6E7682")); break;  // dark gray
                default: break;
            }
}

QImage icon(Icon which, const QColor& accent) {
    const QColor keep = kConstraint;
    kConstraint = accent;
    QImage im = icon(which);
    kConstraint = keep;
    return im;
}

QImage icon(Icon which) {
    QImage im = blank();
    switch (which) {
        // --- Selection -------------------------------------------------------------------
        case Icon::SelectObjects:  // no sub-shape mode: a plain gray cube
            IsoBox{11, 1, 5, 5, 11}.draw(im, kGray);
            break;
        case Icon::SelectVertices:
        case Icon::SelectEdges:
        case Icon::SelectFaces:
        case Icon::SelectSolids: {
            const IsoBox box{11, 1, 5, 5, 11};
            if (which == Icon::SelectSolids) box.draw(im, tones(kMagenta));
            else box.draw(im, kGray);
            if (which == Icon::SelectFaces) {
                put(im, box.rightFace(), kMagenta);
                put(im, box.visibleEdges(), kInk);
            } else if (which == Icon::SelectEdges) {
                const QPoint r = box.right();
                put(im, unite({vline(r.x(), r.y(), r.y() + box.l), vline(r.x() - 1, r.y() + 1, r.y() + box.l)}), kMagenta);
            } else if (which == Icon::SelectVertices) {
                const QPoint l = box.left(), r = box.right(), f = box.front();
                for (QPoint q : {QPoint(box.u, box.v), l, r, f, l + QPoint(0, box.l), r + QPoint(0, box.l), f + QPoint(0, box.l)})
                    put(im, dot(q.x(), q.y(), 3), kMagenta);
            }
            break;
        }
        case Icon::SelectAdd:
        case Icon::SelectRemove:
            arrow(im, 1, 1);
            sign(im, which == Icon::SelectAdd ? plusSign(18, 18, 4) : minusSign(18, 18, 4), which == Icon::SelectAdd ? kGreen : kRed);
            break;
        case Icon::BringToFront:
            // A shape behind (gray), another over it (blue), drawn whole.
            rect(im, 2, 2, 14, 14, kGrayLeft);
            frame(im, 2, 2, 14, 14, kHiddenInk);
            rect(im, 8, 8, 21, 21, kBlue);
            frame(im, 8, 8, 21, 21, kInk);
            break;
        case Icon::SelectInContact:
            // Three cells sharing their sides, selected (magenta); a separate one, not.
            for (const QPoint& c : {QPoint(1, 1), QPoint(9, 1), QPoint(1, 9)}) {
                rect(im, c.x(), c.y(), c.x() + 8, c.y() + 8, kMagenta);
                frame(im, c.x(), c.y(), c.x() + 8, c.y() + 8, kInk);
            }
            rect(im, 14, 14, 22, 22, kGrayLeft);
            frame(im, 14, 14, 22, 22, kInk);
            break;
        case Icon::SelectEmpty:
            dashedFrame(im, 1, 1, 16, 16, kInk);
            {
                Pix cross;  // centered on pixel (17, 17): the same arms in all four directions
                for (int dy = -5; dy <= 5; ++dy)
                    for (int dx = -5; dx <= 5; ++dx)
                        if (std::abs(dx - dy) <= 1 || std::abs(dx + dy) <= 1) cross.insert({17 + dx, 17 + dy});
                sign(im, cross, kRed);
            }
            break;
        case Icon::CircleSelection: {
            put(im, outline(bigDisk(gBigCircle)), kInk);
            for (auto [x, y] : std::vector<std::pair<int, int>>{{8, 9}, {14, 7}, {11, 14}, {16, 13}}) put(im, dot(x, y, 3), kOrange);
            break;
        }

        // --- Create ----------------------------------------------------------------------
        case Icon::Point:
        case Icon::NewPoint:
            put(im, roundDisk(12, 12, 8), kInk);
            break;
        case Icon::NewEdge:
            put(im, diag(4, 19, 1, -1, 15, 2), kInk);
            put(im, roundDot(4, 19, 5), kInk);
            put(im, roundDot(20, 4, 5), kInk);
            break;
        case Icon::NewWire: {
            // A polyline with 1:2 sides (two pixels down for one across).
            const std::vector<QPoint> pts = {{2, 20}, {8, 8}, {14, 18}, {20, 6}};
            Pix line;
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                const QPoint a = pts[i], b = pts[i + 1];
                const int n = std::abs(b.y() - a.y()), sx = b.x() > a.x() ? 1 : -1, sy = b.y() > a.y() ? 1 : -1;
                for (int k = 0; k <= n; ++k) {
                    line.insert({a.x() + sx * (k / 2), a.y() + sy * k});
                    line.insert({a.x() + sx * (k / 2) + 1, a.y() + sy * k});
                }
            }
            put(im, line, kInk);
            put(im, roundDot(2, 20, 5), kInk);
            put(im, roundDot(21, 6, 5), kInk);
            put(im, roundDot(8, 8, 5), kInk);  // the vertices between the edges
            put(im, roundDot(15, 18, 5), kInk);
            break;
        }
        case Icon::NewFace:
            IsoBox{11, 6, 5, 5, 0}.draw(im, kGray);
            break;
        case Icon::NewShell:
        case Icon::RemoveSubShapes:
        case Icon::AddSubShapes: {
            // A floor and a wall standing on its back-left side.
            const IsoBox floor{13, 11, 5, 5, 0};
            const QPoint l = floor.left();
            Pix wall = unite({iso21(l.x(), l.y() - 10, 1, -1, 5), vline(l.x(), l.y() - 10, l.y()), vline(floor.u, floor.v - 10, floor.v),
                              iso21(l.x(), l.y(), 1, -1, 5)});
            const Pix wallFace = flood(wall, l.x() + 2, l.y() - 5);
            floor.draw(im, kGray);
            put(im, wallFace, kGrayRight);
            put(im, wall, kInk);
            if (which == Icon::RemoveSubShapes) sign(im, minusSign(18, 19, 4), kRed);
            if (which == Icon::AddSubShapes) sign(im, plusSign(18, 18, 4), kGreen);
            break;
        }
        case Icon::NewSolid: {
            // The box of the other solids, its two left vertical edges leaning right (3 up, 1 right):
            // the top face narrower, any solid rather than the box primitive.
            // (3 up, 1 right: the top face stays an iso one, its edges 2:1, the right edge vertical.)
            const QPoint back(11, 2), left(5, 5), right(21, 7), front(15, 10);  // top face
            const QPoint leftBottom(1, 17), frontBottom(11, 22), rightBottom(21, 17);
            const Pix walls = unite({seg(left, back), seg(back, right), seg(right, front), seg(front, left),
                                     seg(leftBottom, left), seg(frontBottom, front), vline(21, 7, 17),
                                     seg(leftBottom, frontBottom), seg(frontBottom, rightBottom)});
            put(im, flood(walls, 13, 6), kGray.top);  // the faces between the edges
            put(im, flood(walls, 8, 14), kGray.left);
            put(im, flood(walls, 18, 14), kGray.right);
            put(im, walls, kInk);
            break;
        }
        case Icon::NewCompSolid:
            IsoBox{11, 0, 5, 2, 12}.draw(im, kGray);
            IsoBox{15, 2, 5, 3, 12}.draw(im, kGray);  // the same gray as the other solid
            break;
        case Icon::NewCompound:
            // The box drawn exactly (2:1 edges); the sphere ray cast against it, only
            // where it is in front. Box: half 0.4 x 0.4 x 0.375 = a, b = 4 rows, 9 pixels high.
            IsoBox{10, 3, 4, 4, 9}.draw(im, kGray);
            rayCast(im,
                    {{[](double x, double y, double z) { return std::hypot(x + 0.08, y + 0.5, z + 0.18) - 0.4; }, QColor("#9C9C9C")},
                     {[](double x, double y, double z) { return boxF(x, y, z, 0, 0, 0, 0.4, 0.4, 0.375); }, QColor("#BEBEBE")}},
                    10.5, 12, 10, 0);
            break;
        // The Tree's filter: a funnel; Edit filter (a pencil), Refresh filter (two arrows), Reset filter (a red cross).
        case Icon::Filter: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                ".kkkkkkkkkkkkkkkkkkkkkk.",
                ".kcccccccccccccccccccck.",
                "..kcccccccccccccccccck..",
                "...kcccccccccccccccck...",
                "....kcccccccccccccck....",
                ".....kcccccccccccck.....",
                "......kcccccccccck......",
                ".......kcccccccck.......",
                "........kcccccck........",
                ".........kcccck.........",
                "..........kcck..........",
                "..........kcck..........",
                "..........kcck..........",
                "..........kcck..........",
                "..........kcck..........",
                "..........kcck..........",
                "..........kcck..........",
                "..........kcck..........",
                "..........kkkk..........",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::FilterEdit: {
            static const char* const rows[kSize] = {
                "........................",
                "kkkkkkkkkkkkkkkk........",
                "kcccccccccccccck........",
                ".kcccccccccccck.........",
                "..kcccccccccck..........",
                "...kcccccccck...........",
                "....kcccccck............",
                ".....kcccck.............",
                "......kcck..............",
                "......kcck..............",
                "......kcck..............",
                "......kcck..............",
                "......kcck..............",
                "......kcck..............",
                "......kcck.........kk...",
                "......kkkk........kyyk..",
                ".................kyyyk..",
                "................kyyyk...",
                "...............kyyyk....",
                "..............kyyyk.....",
                ".............kyyyk......",
                "............koyyk.......",
                "............kook........",
                "............kkk.........",
            };
            ascii(im, rows);
            break;
        }
        case Icon::FilterRefresh: {
            static const char* const rows[kSize] = {
                "........................",
                "kkkkkkkkkkkkkkkk........",
                "kcccccccccccccck........",
                ".kcccccccccccck.........",
                "..kcccccccccck..........",
                "...kcccccccck...........",
                "....kcccccck............",
                ".....kcccck.............",
                "......kcck..............",
                "......kcck..............",
                "......kcck.........k....",
                "......kcck........kk....",
                "......kcck....k..kkkk...",
                "......kcck...kkk..kkkk..",
                "......kcck..kkk....kkkk.",
                "......kkkk..kk.......kk.",
                "............kk.......kk.",
                "............kk.......kk.",
                "............kk.......kk.",
                "............kk.......kk.",
                "............kkkk....kkk.",
                ".............kkkk..kkk..",
                "..............kkkk..k...",
                "...............kk.......",
            };
            ascii(im, rows);
            break;
        }
        case Icon::FilterReset: {
            static const char* const rows[kSize] = {
                "........................",
                "kkkkkkkkkkkkkkkk........",
                "kcccccccccccccck........",
                ".kcccccccccccck.........",
                "..kcccccccccck..........",
                "...kcccccccck...........",
                "....kcccccck............",
                ".....kcccck.............",
                "......kcck..............",
                "......kcck..............",
                "......kcck..............",
                "......kcck..............",
                "......kcck..............",
                "......kcck...rr......rr.",
                "......kcck....rr....rr..",
                "......kkkk.....rr..rr...",
                "................rrrr....",
                ".................rr.....",
                "................rrrr....",
                "...............rr..rr...",
                "..............rr....rr..",
                ".............rr......rr.",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::NewFolder: {
            const QColor body("#E8C46A"), tab("#D4A94A");
            rect(im, 1, 5, 9, 7, tab);
            frame(im, 1, 4, 9, 7, kInk);
            rect(im, 1, 7, 20, 20, body);
            frame(im, 1, 7, 20, 20, kInk);
            sign(im, plusSign(18, 18, 4), kGreen);
            break;
        }

        // --- Operations ------------------------------------------------------------------
        case Icon::Duplicate:
            rect(im, 1, 1, 14, 14, kGrayRight);
            frame(im, 1, 1, 14, 14, kInk);
            rect(im, 8, 8, 22, 22, kGrayTop);
            frame(im, 8, 8, 22, 22, kInk);
            put(im, plusSign(15, 15, 4), kGreen);
            break;
        case Icon::Projection: {
            // A point above a plane (its sides at 45 degrees), dashed down to its projection on it (flat greens).
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...........kk...........",
                "..........kggk..........",
                "..........kggk..........",
                "...........kk...........",
                "........................",
                "...........kk...........",
                "...........kk...........",
                "........................",
                "...........kk...........",
                "...........kk...........",
                "........................",
                "...........kk...........",
                "........kkkkkkkkkkkkkkk.",
                ".......klllllllllllllk..",
                "......klllllllllllllk...",
                ".....klllllkkllllllk....",
                "....kllllllkklllllk.....",
                "...klllllllllllllk......",
                "..klllllllllllllk.......",
                ".kkkkkkkkkkkkkkk........",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Normal:
            IsoBox{11, 13, 5, 5, 0}.draw(im, kGray);
            put(im, unite({vline(11, 4, 18), vline(12, 4, 18)}), kBlue);
            put(im, unite({headUp(11, 0, 5), headUp(12, 0, 5)}), kBlue);
            break;
        case Icon::ClosestPoints: {
            const Pix disc = roundDisk(7, 7, 12);
            put(im, disc, kGrayLeft);
            put(im, outline(disc), kInk);
            rect(im, 13, 13, 22, 22, kGrayLeft);
            frame(im, 13, 13, 22, 22, kInk);
            put(im, diag(11, 11, 1, 1, 2, 1), kRed);
            put(im, dot(10, 10, 3), kRed);
            put(im, dot(14, 14, 3), kRed);
            break;
        }

        // --- Build -----------------------------------------------------------------------
        case Icon::Circle: {
            const Pix d = bigDisk(gBigCircle);
            put(im, minus(d, erode(erode(d))), kInk);
            break;
        }
        case Icon::Arc: {
            const Pix d = roundDisk(12, 15, 20);
            for (auto q : minus(d, erode(erode(d))))
                if (q.second < 15) px(im, q.first, q.second, kInk);
            put(im, dot(3, 13, 3), kInk);
            put(im, dot(20, 13, 3), kInk);
            break;
        }
        case Icon::Block: {
            // Between a small top profile (half-width 6) and a big bottom one (10):
            // sides with 1:3 steps, a vertical front edge.
            const int cx = 11, yt = 1;
            const IsoBox top{cx, yt, 3, 3, 0}, bottom{cx, yt + 10, 5, 5, 0};
            auto steep = [](int x0, int y0, int dx, int n) {  // 1 across for 3 down
                Pix r;
                for (int k = 0; k <= 3 * n; ++k) r.insert({x0 + dx * ((k + 1) / 3), y0 + k});
                return r;
            };
            const QPoint tl = top.left(), tr = top.right(), tf = top.front(), bl = bottom.left(), br = bottom.right(), bf = bottom.front();
            const Pix edges = unite({top.topEdges(), steep(tl.x(), tl.y(), -1, 4), steep(tr.x(), tr.y(), 1, 4), vline(tf.x(), tf.y(), bf.y()),
                                     iso21(bf.x(), bf.y(), -1, -1, 5), iso21(bf.x(), bf.y(), 1, -1, 5)});
            put(im, flood(edges, tf.x() - 3, tf.y() + 6), kGrayLeft);
            put(im, flood(edges, tf.x() + 3, tf.y() + 6), kGrayRight);
            put(im, top.topFace(), kBlue.lighter(115));
            put(im, edges, kInk);
            (void)bl;
            (void)br;
            break;
        }
        case Icon::Filling: {
            auto wave = [](int x, double y0) { return int(std::lround(y0 + 2.2 * std::sin((x - 1) * 2 * M_PI / 21))); };
            for (int x = 1; x <= 22; ++x) {
                const int top = wave(x, 5), bottom = wave(x, 18);
                for (int y = top; y <= bottom; ++y) px(im, x, y, y < (top + bottom) / 2 ? kBlue.lighter(120) : kBlue);
                for (int t : {0, 1}) {
                    px(im, x, top + t, kInk);
                    px(im, x, bottom - t, kInk);
                }
            }
            break;
        }

        // --- Generate --------------------------------------------------------------------
        case Icon::Extrusion: {
            const IsoBox box{11, 9, 4, 4, 7};
            box.draw(im, kGray);
            put(im, box.topFace(), kBlue.lighter(115));
            put(im, box.visibleEdges(), kInk);
            put(im, rectPix(10, 5, 12, 13), kRed);
            put(im, headUp(11, 0, 5), kRed);
            break;
        }
        case Icon::Revolution:
            rayCast(im,
                    // half a torus behind the plane facing the viewer: both sections seen from
                    // the front, the arrival one (on the right) blue
                    {{[](double x, double y, double z) { return std::max(torusF(x, y, z, 0.5, 0.29), -(x + y)); }, QColor("#B4B4B4"),
                      [](double x, double, double) { return x > 0; }, kBlue}},
                    12.5, 16, 10);  // centered on pixel 12, the axis
            // The two sections redrawn as exact pixel ellipses (9 x 7, symmetric
            // about their center pixel), in the colors the ray casting gave them.
            for (int cx : {5, 19}) {
                const QColor inside = im.pixelColor(cx, 15);
                const Pix e = ellipse(cx + 0.5, 15.5, 4.5, 3.5);
                put(im, e, inside);
                put(im, outline(e), kInk);
            }
            for (int y = 0; y < N; y += 1)  // the axis, dash-dot, over everything
                if (y % 6 != 4) px(im, 12, y, kInk);
            break;

        // --- Transform -------------------------------------------------------------------
        case Icon::MergeFaces: {
            // A face, its middle seam fading (dotted): two faces become one.
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "..kccccccccddcccccccck..",
                "..kcccccccccccccccccck..",
                "..kccccccccddcccccccck..",
                "..kccccccccddcccccccck..",
                "..kcccccccccccccccccck..",
                "..kccccccccddcccccccck..",
                "..kccccccccddcccccccck..",
                "..kcccccccccccccccccck..",
                "..kccccccccddcccccccck..",
                "..kccccccccddcccccccck..",
                "..kcccccccccccccccccck..",
                "..kccccccccddcccccccck..",
                "..kccccccccddcccccccck..",
                "..kcccccccccccccccccck..",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Mirror: {
            // Two right triangles (sides in steps of two), a dashed axis exactly between them (flat greens).
            static const char* const rows[kSize] = {
                "........................",
                "...........kk...........",
                "...........kk...........",
                ".........k....k.........",
                ".........k.kk.k.........",
                "........kk.kk.kk........",
                "........kk....kk........",
                ".......kgk.kk.klk.......",
                ".......kgk.kk.klk.......",
                "......kggk....kllk......",
                "......kggk.kk.kllk......",
                ".....kgggk.kk.klllk.....",
                ".....kgggk....klllk.....",
                "....kggggk.kk.kllllk....",
                "....kggggk.kk.kllllk....",
                "...kgggggk....klllllk...",
                "...kgggggk.kk.klllllk...",
                "..kggggggk.kk.kllllllk..",
                "..kggggggk....kllllllk..",
                ".kgggggggk.kk.klllllllk.",
                ".kkkkkkkkk.kk.kkkkkkkkk.",
                "........................",
                "...........kk...........",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::MateConcentric: {
            static const char* const rows[kSize] = {
                "........................",
                "........kkkkkkk.........",
                "......kklllllllkk.......",
                ".....klllllllllllk......",
                "....klllllllllllllk.....",
                "...klllllllllllllllk....",
                "..kllllllkkkkkllllllk...",
                "..klllllkgggggklllllk...",
                ".klllllkgggggggklllllk..",
                ".kllllkgggggggggkllllk..",
                ".kllllkgggkkkgggkllllk..",
                ".kllllkgggkkkgggkllllk..",
                ".kllllkgggkkkgggkllllk..",
                ".kllllkgggggggggkllllk..",
                ".klllllkgggggggklllllk..",
                "..klllllkgggggklllllk...",
                "..kllllllkkkkkllllllk...",
                "...klllllllllllllllk....",
                "....klllllllllllllk.....",
                ".....klllllllllllk......",
                "......kklllllllkk.......",
                "........kkkkkkk.........",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Mate: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                ".............kkkkkkkkkk.",
                ".............kllllllllk.",
                ".............kllllllllk.",
                ".............kllllllllk.",
                ".............kllllllllk.",
                ".............kllllllllk.",
                ".kkkkkkkkkk..kllllllllk.",
                ".kggggggggk..kllllllllk.",
                ".kggggggggkrrkllllllllk.",
                ".kggggggggkrrkllllllllk.",
                ".kggggggggk..kllllllllk.",
                ".kggggggggk..kkkkkkkkkk.",
                ".kggggggggk.............",
                ".kggggggggk.............",
                ".kggggggggk.............",
                ".kggggggggk.............",
                ".kggggggggk.............",
                ".kkkkkkkkkk.............",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Interferences: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "..kkkkkkkkkkkkk.........",
                "..kccccccccccck.........",
                "..kccccccccccck.........",
                "..kccccccccccck.........",
                "..kccccccccccck.........",
                "..kccccccccccck.........",
                "..kccccccccccck.........",
                "..kcccccckkkkkkkkkkkkk..",
                "..kcccccckrrrrkcccccck..",
                "..kcccccckrrrrkcccccck..",
                "..kcccccckrrrrkcccccck..",
                "..kcccccckrrrrkcccccck..",
                "..kkkkkkkkkkkkkcccccck..",
                ".........kccccccccccck..",
                ".........kccccccccccck..",
                ".........kccccccccccck..",
                ".........kccccccccccck..",
                ".........kccccccccccck..",
                ".........kccccccccccck..",
                ".........kkkkkkkkkkkkk..",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Explode: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                ".................kkkkkkk",
                ".................kbbbbbk",
                ".................kbbbbbk",
                ".................kbbbbbk",
                ".................kbbbbbk",
                ".................kbbbbbk",
                ".........kkkkkkk.kkkkkkk",
                ".........kccccck........",
                ".........kccccck........",
                ".........kccccck........",
                "........dkccccck........",
                ".kkkkkkk.kccccck........",
                ".kbbbbbk.kkkkkkk........",
                ".kbbbbbk................",
                ".kbbbbbk................",
                ".kbbbbbk................",
                ".kbbbbbk................",
                ".kkkkkkk................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Flange: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "..................kkkkk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                "..................kbbbk.",
                ".kkkkkkkkkkkkkkkkkbbbbk.",
                ".kbbbbbbbbbbbbbbbbbbbk..",
                ".kbbbbbbbbbbbbbbbbbbk...",
                ".kbbbbbbbbbbbbbbbbbk....",
                ".kkkkkkkkkkkkkkkkkk.....",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Bend: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...........r............",
                "........................",
                "...........r............",
                "........................",
                "...........r.......k....",
                "...................kkk..",
                "...........r......kbbk..",
                ".................kbbbk..",
                "...........r....kbbbk...",
                "...............kbbbk....",
                "...........r..kbbbk.....",
                ".............kbbbk......",
                "...........rkbbbk.......",
                ".kkkkkkkkkkkbbbk........",
                ".kbbbbbbbbbrbbk.........",
                ".kbbbbbbbbbkbk..........",
                ".kkkkkkkkkkrk...........",
                "........................",
                "...........r............",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Unfold: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                ".kkk....................",
                ".kbk....................",
                ".kbk....................",
                ".kbk............g.......",
                ".kbk.............g......",
                ".kbk........ggggggg.....",
                ".kbk.............g......",
                ".kbk............g.......",
                ".kbk....................",
                ".kbk....................",
                ".kbkkkkkkk..............",
                ".kbbbbbbbk..............",
                ".kkkkkkkkk..............",
                "........................",
                "........................",
                "........................",
                "........................",
                ".kkkkkkkkkkkkkkkkkkkkkk.",
                ".kbbbbbbbbbbbbbbbbbbbbk.",
                ".kkkkkkkkkkkkkkkkkkkkkk.",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Hollow: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "..kkkkk..........kkkkk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbk..........kbbbk..",
                "..kbbbkkkkkkkkkkkkbbbk..",
                "..kbbbbbbbbbbbbbbbbbbk..",
                "..kbbbbbbbbbbbbbbbbbbk..",
                "..kbbbbbbbbbbbbbbbbbbk..",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Thread: {
            static const char* const rows[kSize] = {
                "........................",
                ".....kkkkkkkkkkkkkk.....",
                ".....kddddddddddddk.....",
                ".....kddddddddddddk.....",
                ".....kdddddddkddddk.....",
                ".....kkkkkkkkkkkkkk.....",
                "........kmkkmmkk........",
                "........kkkmmkmk........",
                "........kkmmkmmk........",
                "........kmkkmmkk........",
                "........kkkmmkmk........",
                "........kkmmkmmk........",
                "........kmkkmmkk........",
                "........kkkmmkmk........",
                "........kkmmkmmk........",
                "........kmkkmmkk........",
                "........kkkmmkmk........",
                "........kkmmkmmk........",
                "........kmkkmmmk........",
                "........kkkmmmmk........",
                "........kkmmmmmk........",
                "........kmmmmmmk........",
                "........kkkkkkkk........",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Gear: {  // a gear of 8 teeth seen along its axis
            static const char* const rows[kSize] = {
                "........................",
                "...........kk...........",
                "..........kddk..........",
                "..........kddk..........",
                ".....kk...kddk...kk.....",
                "....kddk.kddddk.kddk....",
                "....kdddkddddddkdddk....",
                ".....kddddddddddddk.....",
                "......kddddddddddk......",
                ".....kddddkkkkddddk.....",
                "..kkkddddk....kddddkkk..",
                ".kdddddddk....kdddddddk.",
                ".kdddddddk....kdddddddk.",
                "..kkkddddk....kddddkkk..",
                ".....kddddkkkkddddk.....",
                "......kddddddddddk......",
                ".....kddddddddddddk.....",
                "....kdddkddddddkdddk....",
                "....kddk.kddddk.kddk....",
                ".....kk...kddk...kk.....",
                "..........kddk..........",
                "..........kddk..........",
                "...........kk...........",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Curve: {  // a curve from formulas: a wave over two axes
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...m....................",
                "..mmm...................",
                "...m....................",
                "...m...bbb..............",
                "...m..b...b.............",
                "...m..b...b.............",
                "...m.b.....b............",
                "...m.b.....b............",
                "...mb.......b...........",
                "...mb.......b........b..",
                "...m.........b......b...",
                "...m.........b......b...",
                "...m..........b....b....",
                "...m..........b....b....",
                "...m...........b..b.....",
                "...m............bbb..m..",
                "..mmmmmmmmmmmmmmmmmmmm..",
                ".....................m..",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Undo:
        case Icon::Redo: {  // a curved arrow back (Redo: the same, mirrored)
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                ".......k................",
                "......kk................",
                ".....kbkkkkkkkkkk.......",
                "....kbbbbbbbbbbbbkk.....",
                "...kbbbbbbbbbbbbbbbk....",
                "....kbbbbbbbbbbbbbbbk...",
                ".....kbkkkkkkkkkkkbbk...",
                "......kk..........kbbk..",
                ".......k...........kbk..",
                "...................kbk..",
                "...................kbk..",
                "..................kbbk..",
                ".................kbbk...",
                "..........kkkkkkkbbk....",
                "..........kbbbbbbbk.....",
                "..........kkkkkkkk......",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            if (which == Icon::Redo) im = im.mirrored(true, false);
            break;
        }
        case Icon::DragAssembly: {  // a move cross: four arrows (parts dragged)
            static const char* const rows[kSize] = {
                "........................",
                "...........k............",
                "..........kkk...........",
                ".........kkkkk..........",
                "........kkkkkkk.........",
                "...........k............",
                "...........k............",
                "...........k............",
                "....k......k......k.....",
                "...kk......k......kk....",
                "..kkk......k......kkk...",
                ".kkkkkkkkkkkkkkkkkkkkk..",
                "..kkk......k......kkk...",
                "...kk......k......kk....",
                "....k......k......k.....",
                "...........k............",
                "...........k............",
                "...........k............",
                "........kkkkkkk.........",
                ".........kkkkk..........",
                "..........kkk...........",
                "...........k............",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::TimePlay: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "......kk................",
                "......kgkk..............",
                "......kgggkk............",
                "......kgggggkk..........",
                "......kgggggggkk........",
                "......kgggggggggkk......",
                "......kgggggggggggkk....",
                "......kgggggggggggggkk..",
                "......kgggggggggggggkk..",
                "......kgggggggggggkk....",
                "......kgggggggggkk......",
                "......kgggggggkk........",
                "......kgggggkk..........",
                "......kgggkk............",
                "......kgkk..............",
                "......kk................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::TimePause: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "......kkkk....kkkk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kmmk....kmmk......",
                "......kkkk....kkkk......",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::TimeBackward: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "................kk......",
                "..............kkmk......",
                "............kkmmmk......",
                "..........kkmmmmmk......",
                "........kkmmmmmmmk......",
                "......kkmmmmmmmmmk......",
                "....kkmmmmmmmmmmmk......",
                "..kkmmmmmmmmmmmmmk......",
                "..kkmmmmmmmmmmmmmk......",
                "....kkmmmmmmmmmmmk......",
                "......kkmmmmmmmmmk......",
                "........kkmmmmmmmk......",
                "..........kkmmmmmk......",
                "............kkmmmk......",
                "..............kkmk......",
                "................kk......",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::TimeReset: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "....kkk.................",
                "....kmk.................",
                "....kmk............kk...",
                "....kmk..........kkmk...",
                "....kmk........kkmmmk...",
                "....kmk......kkmmmmmk...",
                "....kmk....kkmmmmmmmk...",
                "....kmk..kkmmmmmmmmmk...",
                "....kmk..kkmmmmmmmmmk...",
                "....kmk....kkmmmmmmmk...",
                "....kmk......kkmmmmmk...",
                "....kmk........kkmmmk...",
                "....kmk..........kkmk...",
                "....kmk............kk...",
                "....kmk.................",
                "....kkk.................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointRigid: {  // fixed joint (French "encastrement"): the parts as thick lines, the blue one welded to the
            // green one (a small filled triangle at the root); no outline, no fill
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........ggb..........",
                "...........ggbb.........",
                "...........ggbbb........",
                ".ggggggggggggbbbbbbbbbb.",
                ".ggggggggggggbbbbbbbbbb.",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointRevolute: {  // revolute joint (French "pivot"): a bearing (a rectangle open at both ends, its stem on
            // top) and a shaft through it with shoulders either side
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                ".......gggggggggg.......",
                ".......gggggggggg.......",
                "....bb............bb....",
                "....bb............bb....",
                ".bbbbbbbbbbbbbbbbbbbbbb.",
                ".bbbbbbbbbbbbbbbbbbbbbb.",
                "....bb............bb....",
                "....bb............bb....",
                ".......gggggggggg.......",
                ".......gggggggggg.......",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointHelical: {  // helical joint (French "glissiere helicoidale"): the slide crossed by a thin diagonal
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                ".....gggggggggggggg.....",
                ".....gggggggggggggg.....",
                ".....gg.......k..gg.....",
                ".....gg......k...gg.....",
                ".bbbbgg.....k....ggbbbb.",
                ".bbbbgg....k.....ggbbbb.",
                ".....gg...k......gg.....",
                ".....gg..k.......gg.....",
                ".....gggggggggggggg.....",
                ".....gggggggggggggg.....",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointPoint: {  // point contact (French "ponctuelle"): an arrow touching a plane
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                ".............bb.........",
                ".............bb.........",
                "........g....bb.........",
                "........gg...bb.........",
                "........ggg..bb.........",
                "........gggg.bb.........",
                ".ggggggggggggbbbbbbbbbb.",
                ".ggggggggggggbbbbbbbbbb.",
                "........gggg.bb.........",
                "........ggg..bb.........",
                "........gg...bb.........",
                "........g....bb.........",
                ".............bb.........",
                ".............bb.........",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointSlider: {  // slider joint (French "glissiere"): a closed slide (its stem on top), the bar seen either side of it
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                ".....gggggggggggggg.....",
                ".....gggggggggggggg.....",
                ".....gg..........gg.....",
                ".....gg..........gg.....",
                ".bbbbgg..........ggbbbb.",
                ".bbbbgg..........ggbbbb.",
                ".....gg..........gg.....",
                ".....gg..........gg.....",
                ".....gggggggggggggg.....",
                ".....gggggggggggggg.....",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointCylindrical: {  // cylindrical joint (French "pivot glissant"): the pivot without shoulders
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                ".....gggggggggggggg.....",
                ".....gggggggggggggg.....",
                "........................",
                "........................",
                ".bbbbbbbbbbbbbbbbbbbbbb.",
                ".bbbbbbbbbbbbbbbbbbbbbb.",
                "........................",
                "........................",
                ".....gggggggggggggg.....",
                ".....gggggggggggggg.....",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointPlanar: {  // planar joint (French "appui plan"): two planes facing each other, as a capacitor
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".gggggggggg..bbbbbbbbbb.",
                ".gggggggggg..bbbbbbbbbb.",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                ".........gg..bb.........",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointPin: {  // pin in sphere (French "spherique a doigt"): the ball joint, a pin from the small
            // circle through the big one
            static const char* const rows[kSize] = {
                "........................",
                "...........bb...........",
                "...........bb...........",
                "...........bb...........",
                ".........ggbbgg.........",
                ".......ggggbbgggg.......",
                "......ggg..bb..ggg......",
                ".....ggg...bb...ggg.....",
                ".....gg...bbbb..........",
                "....gg...bbbbbb.........",
                "....gg..bb....bb........",
                ".ggggg..bb....bbbbbbbbb.",
                ".ggggg..bb....bbbbbbbbb.",
                "....gg..bb....bb........",
                "....gg...bbbbbb.........",
                ".....gg...bbbb..........",
                ".....ggg........ggg.....",
                "......ggg......ggg......",
                ".......gggggggggg.......",
                ".........gggggg.........",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointSphereCylinder: {  // sphere-cylinder (French "lineaire annulaire"): a circle (the sphere) in front of
            // a rectangle (the cylinder), resting on its bottom side; a line to each
            static const char* const rows[kSize] = {
                "...........bb...........",
                "...........bb...........",
                "...........bb...........",
                "..........bbbb..........",
                "........bbbbbbbb........",
                ".......bbb....bbb.......",
                ".......bb......bb.......",
                "......bb........bb......",
                "...gggbb........bbggg...",
                "...gggbb........bbggg...",
                "...gg.bb........bb.gg...",
                "...gg..bb......bb..gg...",
                ".gggg..bbb....bbb..gg...",
                ".gggg...bbbbbbbb...gg...",
                "...gg.....bbbb.....gg...",
                "...gggggggggggggggggg...",
                "...gggggggggggggggggg...",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointLine: {  // line contact (French "lineaire rectiligne"): a trapezoid (wider on top) resting on a
            // wide line, a line to each (the green one from below)
            static const char* const rows[kSize] = {
                "........................",
                "...........bb...........",
                "...........bb...........",
                "...........bb...........",
                "...........bb...........",
                "...........bb...........",
                "...........bb...........",
                "...bbbbbbbbbbbbbbbbbb...",
                "...bbbbbbbbbbbbbbbbbb...",
                "....bb............bb....",
                ".....bb..........bb.....",
                "......bb........bb......",
                ".......bbbbbbbbbb.......",
                "........bbbbbbbb........",
                ".gggggggggggggggggggggg.",
                ".gggggggggggggggggggggg.",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::JointBall: {  // ball joint (French "rotule"): a small circle in a bigger one open on its side, a line
            // to each
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                ".........gggggg.........",
                ".......gggggggggg.......",
                "......ggg......ggg......",
                ".....ggg........ggg.....",
                ".....gg...bbbb..........",
                "....gg...bbbbbb.........",
                "....gg..bb....bb........",
                ".ggggg..bb....bbbbbbbbb.",
                ".ggggg..bb....bbbbbbbbb.",
                "....gg..bb....bb........",
                "....gg...bbbbbb.........",
                ".....gg...bbbb..........",
                ".....ggg........ggg.....",
                "......ggg......ggg......",
                ".......gggggggggg.......",
                ".........gggggg.........",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Rack: {  // a toothed bar
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "...kkk..kkk..kkk..kkk...",
                "...kdk..kdk..kdk..kdk...",
                "..kdddkkdddkkdddkkdddk..",
                "..kddddddddddddddddddk..",
                "..kddddddddddddddddddk..",
                "..kddddddddddddddddddk..",
                "..kddddddddddddddddddk..",
                "..kddddddddddddddddddk..",
                "..kddddddddddddddddddk..",
                "..kddddddddddddddddddk..",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Touch: {  // a block pushed against another: their contact in green
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                ".............k..........",
                "............k...........",
                "...........kkkkkkkkk....",
                "............k...........",
                ".............k..........",
                "..kkkkkkkkgkkkkkkkkk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kmmmmmmkgkbbbbbbbk....",
                "..kkkkkkkkgkkkkkkkkk....",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Belt: {  // two pulleys and the belt around them
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "....kkkkkkkkkkkkkkkk....",
                "...kk..............kk...",
                "..kk................kk..",
                ".kk..................kk.",
                ".k....nn........nn....k.",
                ".k...nnnn......nnnn...k.",
                ".k...nnnn......nnnn...k.",
                ".k....nn........nn....k.",
                ".kk..................kk.",
                "..kk................kk..",
                "...kk..............kk...",
                "....kkkkkkkkkkkkkkkk....",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Taper: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "......kkkkkkkkkkkk...d..",
                ".....kkbbbbbbbbbbk......",
                "....k.kbbbbbbbbbbk...d..",
                "...k..kbbbbbbbbbbk......",
                "..k..kbbbbbbbbbbbbk..d..",
                ".....kbbbbbbbbbbbbk.....",
                ".....kbbbbbbbbbbbbk..d..",
                ".....kbbbbbbbbbbbbk.....",
                "....kbbbbbbbbbbbbbbk.d..",
                "....kbbbbbbbbbbbbbbk....",
                "....kbbbbbbbbbbbbbbk.d..",
                "....kbbbbbbbbbbbbbbk....",
                "...kbbbbbbbbbbbbbbbbkd..",
                "...kbbbbbbbbbbbbbbbbk...",
                "...kbbbbbbbbbbbbbbbbkd..",
                "...kbbbbbbbbbbbbbbbbk...",
                "..kbbbbbbbbbbbbbbbbbbd..",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Holes: {
            static const char* const rows[kSize] = {
                "........................",
                ".kkkkkkkkkkkkkkkkkkkkkk.",
                ".kcccccccccccccccccccck.",
                ".kccccccckkkkkcccccccck.",
                ".kccccckknnnnnkkcccccck.",
                ".kccccknnnnnnnnnkccccck.",
                ".kcccknnnnnnnnnnnkcccck.",
                ".kccknnnnnkkknnnnnkccck.",
                ".kccknnnkkwwwkknnnkccck.",
                ".kcknnnnkwwwwwknnnnkcck.",
                ".kcknnnkwwwwwwwknnnkcck.",
                ".kcknnnkwwwwwwwknnnkcck.",
                ".kcknnnkwwwwwwwknnnkcck.",
                ".kcknnnnkwwwwwknnnnkcck.",
                ".kccknnnkkwwwkknnnkccck.",
                ".kccknnnnnkkknnnnnkccck.",
                ".kcccknnnnnnnnnnnkcccck.",
                ".kccccknnnnnnnnnkccccck.",
                ".kccccckknnnnnkkcccccck.",
                ".kccccccckkkkkcccccccck.",
                ".kcccccccccccccccccccck.",
                ".kcccccccccccccccccccck.",
                ".kkkkkkkkkkkkkkkkkkkkkk.",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Text: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...kkkkkkkkkkkkkkkkkk...",
                "...knnnnnnnnnnnnnnnnk...",
                "...knnnnnnnnnnnnnnnnk...",
                "...knnnnnnnnnnnnnnnnk...",
                "...kkkkkkknnnnkkkkkkk...",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........knnnnk.........",
                ".........kkkkkk.........",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::MassProps: {
            static const char* const rows[kSize] = {
                "........................",
                "........kkkkkkk.........",
                "......kkkkkwwwwkk.......",
                ".....kkkkkkwwwwwwk......",
                "....kkkkkkkwwwwwwwk.....",
                "...kkkkkkkkwwwwwwwwk....",
                "..kkkkkkkkkwwwwwwwwwk...",
                "..kkkkkkkkkwwwwwwwwwk...",
                ".kkkkkkkkkkwwwwwwwwwwk..",
                ".kkkkkkkkkkwwwwwwwwwwk..",
                ".kkkkkkkkkkwwwwwwwwwwk..",
                ".kwwwwwwwwwwwwwwwwwwwk..",
                ".kwwwwwwwwwwkkkkkkkkkk..",
                ".kwwwwwwwwwwkkkkkkkkkk..",
                ".kwwwwwwwwwwkkkkkkkkkk..",
                "..kwwwwwwwwwkkkkkkkkk...",
                "..kwwwwwwwwwkkkkkkkkk...",
                "...kwwwwwwwwkkkkkkkk....",
                "....kwwwwwwwkkkkkkk.....",
                ".....kwwwwwwkkkkkk......",
                "......kkwwwwkkkkk.......",
                "........kkkkkkk.........",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::DraftAnalysis: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "......kkkkkkkkkkkk......",
                "......kggggggggggk......",
                "......kggggggggggk......",
                "......kggggggggggk......",
                ".....kggggggggggggk.....",
                ".....kggggggggggggk.....",
                ".....kggggggggggggk.....",
                ".....kyyyyyyyyyyyyk.....",
                "....kyyyyyyyyyyyyyyk....",
                "....kyyyyyyyyyyyyyyk....",
                "....kyyyyyyyyyyyyyyk....",
                "....kyyyyyyyyyyyyyyk....",
                "...krrrrrrrrrrrrrrrrk...",
                "...krrrrrrrrrrrrrrrrk...",
                "...krrrrrrrrrrrrrrrrk...",
                "...krrrrrrrrrrrrrrrrk...",
                "..krrrrrrrrrrrrrrrrrrk..",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Ruled: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..bcccb...b...b...b.....",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Blend: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "................kkkkkkk.",
                "...............k........",
                "...............kbbbbbbb.",
                "..............k.........",
                "..............k.........",
                ".............k..b.......",
                "............k..b........",
                "...........k..b.........",
                "..........k..b..........",
                "..........k.b...........",
                ".........k.b............",
                ".kkkkkkkk.b.............",
                ".........b..............",
                ".bbbbbbbb...............",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Deform: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "...........gg...........",
                "..........gggg..........",
                ".........g.gg.g.........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "...........gg...........",
                "........................",
                "........................",
                "..........kkkk..........",
                ".........kcccck.........",
                "........kcccccck........",
                ".......kcccccccck.......",
                ".kkkkkkcccccccccckkkkkk.",
                ".kcccccccccccccccccccck.",
                ".kcccccccccccccccccccck.",
                ".kcccccccccccccccccccck.",
                ".kkkkkkkkkkkkkkkkkkkkkk.",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::FitSurface: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "....................rrr.",
                "....................rrr.",
                "..........rrr.......rrr.",
                "..........rrr........b..",
                "..........rbbb.rrr..b...",
                ".....rrr.bb...bbrr.b....",
                ".....rrbb......rbbb.....",
                ".....rbr................",
                ".....b..................",
                "....b...................",
                ".rrb....................",
                ".rbr....................",
                ".brr....................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::ExtendFace: {
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
                ".kkkkkkkkkkkk.k.k.k.k.k.",
                ".kbbbbbbbbbbk.........k.",
                ".kbbbbbbbbbbk...........",
                ".kbbbbbbbbbbk.........k.",
                ".kbbbbbbbbbbk.....g.....",
                ".kbbbbbbbbbbk......g..k.",
                ".kbbbbbbbbbbk.ggggggg...",
                ".kbbbbbbbbbbk......g..k.",
                ".kbbbbbbbbbbk.....g.....",
                ".kbbbbbbbbbbk.........k.",
                ".kbbbbbbbbbbk...........",
                ".kbbbbbbbbbbk.........k.",
                ".kkkkkkkkkkkk.k.k.k.k.k.",
                "........................",
                "........................",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Translation: {
            // A big arrow, its head at 45 degrees (flat green).
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "........................",
                "............k...........",
                "............kk..........",
                "............kgk.........",
                "............kggk........",
                "............kgggk.......",
                "............kggggk......",
                "..kkkkkkkkkkggggggk.....",
                "..kggggggggggggggggk....",
                "..kgggggggggggggggggk...",
                "..kgggggggggggggggggk...",
                "..kggggggggggggggggk....",
                "..kkkkkkkkkkggggggk.....",
                "............kggggk......",
                "............kgggk.......",
                "............kggk........",
                "............kgk.........",
                "............kk..........",
                "............k...........",
                "........................",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Rotation: {
            // An octagonal ring (sides horizontal, vertical, at 45 degrees), its end an arrow head (flat green).
            static const char* const rows[kSize] = {
                "............k...........",
                "............kk..........",
                "............kgk.........",
                "........kkkkgggk........",
                ".......kggggggggk.......",
                "......kgggggggggk.......",
                ".....kggggggggggk.......",
                "....kggggkkkgggk........",
                "...kggggk...kgk.........",
                "..kggggk....kk..kkkkkk..",
                "..kgggk.....k....kgggk..",
                "..kgggk..........kgggk..",
                "..kgggk..........kgggk..",
                "..kgggk..........kgggk..",
                "..kgggk..........kgggk..",
                "..kgggk..........kgggk..",
                "..kggggk........kggggk..",
                "...kggggk......kggggk...",
                "....kggggkkkkkkggggk....",
                ".....kggggggggggggk.....",
                "......kggggggggggk......",
                ".......kggggggggk.......",
                "........kkkkkkkk........",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::MoveTo: {
            for (int k = 0; k <= 10; k += 2) {
                px(im, 6 + k, 17 - k, kInk);
                px(im, 7 + k, 17 - k, kInk);
            }
            put(im, roundDot(4, 19, 5), kInk);
            put(im, roundDot(19, 4, 5), kRed);
            break;
        }

        // --- Modify ----------------------------------------------------------------------
        case Icon::Chamfer: {
            // The front view (a block, its top right corner cut at 45 degrees) extruded in cavalier: the chamfer in red.
            const double x0 = 1, y0 = 22, w = 13, h = 13, d = 8, c = 6;
            cavalier(im, {{QPolygonF({cav(x0, y0, w, 0, 0), cav(x0, y0, w, d, 0), cav(x0, y0, w, d, h - c), cav(x0, y0, w, 0, h - c)}), kGrayRight},
                          {QPolygonF({cav(x0, y0, 0, 0, h), cav(x0, y0, w - c, 0, h), cav(x0, y0, w - c, d, h), cav(x0, y0, 0, d, h)}), kGrayTop},
                          {QPolygonF({cav(x0, y0, w, 0, h - c), cav(x0, y0, w, d, h - c), cav(x0, y0, w - c, d, h), cav(x0, y0, w - c, 0, h)}), kRed},
                          {QPolygonF({cav(x0, y0, 0, 0, 0), cav(x0, y0, w, 0, 0), cav(x0, y0, w, 0, h - c), cav(x0, y0, w - c, 0, h), cav(x0, y0, 0, 0, h)}), kGrayLeft}});
            break;
        }
        case Icon::Fillet: {
            // The front view (a block, its top right corner rounded) extruded in cavalier: the fillet in red.
            const double x0 = 1, y0 = 22, w = 13, h = 13, d = 8, r = 6;
            std::vector<std::pair<double, double>> arc;  // (X, Z) along the rounding, from the right side to the top
            for (int k = 0; k <= 12; ++k) {
                const double a = k * (M_PI / 2) / 12;
                arc.push_back({w - r + r * std::cos(a), h - r + r * std::sin(a)});
            }
            QPolygonF front, band;
            front << cav(x0, y0, 0, 0, 0) << cav(x0, y0, w, 0, 0);
            for (const auto& [X, Z] : arc) front << cav(x0, y0, X, 0, Z);
            front << cav(x0, y0, 0, 0, h);
            for (const auto& [X, Z] : arc) band << cav(x0, y0, X, 0, Z);
            for (auto it = arc.rbegin(); it != arc.rend(); ++it) band << cav(x0, y0, it->first, d, it->second);
            cavalier(im, {{QPolygonF({cav(x0, y0, w, 0, 0), cav(x0, y0, w, d, 0), cav(x0, y0, w, d, h - r), cav(x0, y0, w, 0, h - r)}), kGrayRight},
                          {QPolygonF({cav(x0, y0, 0, 0, h), cav(x0, y0, w - r, 0, h), cav(x0, y0, w - r, d, h), cav(x0, y0, 0, d, h)}), kGrayTop},
                          {band, kRed},
                          {front, kGrayLeft}});
            break;
        }
        case Icon::Split: {
            // A cavalier cube cut in two, its halves apart: the cut face in red.
            const double x0 = 1, y0 = 22, w = 6, h = 13, d = 7, gap = 2;
            auto box = [&](double X, const QColor& side) {
                return std::vector<CavalierFace>{
                    {QPolygonF({cav(x0, y0, X, 0, 0), cav(x0, y0, X + w, 0, 0), cav(x0, y0, X + w, 0, h), cav(x0, y0, X, 0, h)}), kGrayLeft},
                    {QPolygonF({cav(x0, y0, X, 0, h), cav(x0, y0, X + w, 0, h), cav(x0, y0, X + w, d, h), cav(x0, y0, X, d, h)}), kGrayTop},
                    {QPolygonF({cav(x0, y0, X + w, 0, 0), cav(x0, y0, X + w, d, 0), cav(x0, y0, X + w, d, h), cav(x0, y0, X + w, 0, h)}), side}};
            };
            std::vector<CavalierFace> faces = box(0, kRed);  // (its cut face seen through the gap)
            for (const CavalierFace& f : box(w + gap, kGrayRight)) faces.push_back(f);
            cavalier(im, faces);
            break;
        }
        case Icon::Scale: {
            // A small square in a big one, sharing a corner (flat greens).
            static const char* const rows[kSize] = {
                "........................",
                "........................",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kllllllllllllllllllk..",
                "..kkkkkkkkkklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kggggggggklllllllllk..",
                "..kkkkkkkkkkkkkkkkkkkk..",
                "........................",
                "........................",
            };
            ascii(im, rows);
            break;
        }
        case Icon::Detach: {
            const IsoBox floor{13, 14, 4, 4, 0};
            const QPoint l = floor.left();
            Pix wall = unite({iso21(l.x(), l.y() - 8, 1, -1, 4), vline(l.x(), l.y() - 8, l.y()), vline(floor.u, floor.v - 8, floor.v),
                              iso21(l.x(), l.y(), 1, -1, 4)});
            floor.draw(im, kGray);
            put(im, flood(wall, l.x() + 2, l.y() - 4), kGrayRight);
            put(im, wall, kInk);
            const IsoBox face{17, 0, 3, 3, 0};
            face.draw(im, tones(kOrange));
            break;
        }

        // --- Measure ---------------------------------------------------------------------
        case Icon::Distance:
            put(im, unite({vline(1, 4, 21), vline(22, 4, 21)}), kInk);
            put(im, rectPix(3, 14, 20, 14), kMeasure);
            put(im, headLeft(2, 14, 4), kMeasure);
            put(im, headRight(21, 14, 4), kMeasure);
            digit(im, 1, 8, 5, 1, false, kMeasure);
            digit(im, 2, 12, 5, 1, false, kMeasure);
            break;
        case Icon::Angle: {
            put(im, unite({rectPix(2, 21, 22, 21), diag(2, 21, 1, -1, 19, 1)}), kInk);
            const Pix d = roundDisk(2, 22, 28);
            for (auto [x, y] : outline8(d)) {
                const double a = std::atan2(22 - (y + 0.5), (x + 0.5) - 2) * 180 / M_PI;
                if (a > 4 && a < 41) px(im, x, y, kMeasure);
            }
            break;
        }
        case Icon::Radius: {
            const Pix d = bigDisk(gBigCircle);
            put(im, outline(d), kInk);
            put(im, roundDot(11, 11, 3), kInk);
            put(im, unite({diag(12, 10, 1, -1, 6, 1), slenderHead(19.2, 3.8, 6.6, 2.4)}), kMeasure);
            break;
        }

        // --- Boolean ---------------------------------------------------------------------
        case Icon::Fuse:
        case Icon::Common:
        case Icon::Cut: {
            const Pix a = roundDisk(9, 12, 16), b = roundDisk(15, 12, 16);
            Pix fill;
            if (which == Icon::Fuse) fill = unite({a, b});
            else if (which == Icon::Common)
                for (auto q : a) { if (b.count(q)) fill.insert(q); }
            else fill = minus(a, b);
            put(im, fill, QColor("#8FB0F4"));
            put(im, unite({outline(a), outline(b)}), kInk);
            break;
        }

        // --- Primitives ------------------------------------------------------------------
        case Icon::Vector: {
            // A 2-pixel shaft at 45 degrees and a slender head (longer than wide)
            // in one piece: pixels within the triangle tip / base.
            put(im, unite({diag(2, 21, 1, -1, 12, 2), slenderHead(23, 1, 11, 3.2)}), kInk);
            break;
        }
        case Icon::Plane:
            // A square lying flat, a small arrow (its normal) from its center: a 1-pixel stem, a small head.
            IsoBox{11, 7, 5, 5, 0}.draw(im, kGray);
            put(im, unite({vline(11, 6, 12), headUp(11, 3, 3)}), kBlue.darker(130));
            break;
        case Icon::Rectangle:  // an outline only (thick, black, not filled): "Filled" makes a face
            frame(im, 1, 5, 22, 18, kInk);
            frame(im, 2, 6, 21, 17, kInk);
            break;
        case Icon::Disk: {
            const Pix d = bigDisk(gBigCircle);
            put(im, d, kGrayLeft);
            put(im, outline(d), kInk);
            break;
        }
        case Icon::Box:
            IsoBox{11, 0, 5, 5, 12}.draw(im, tones(QColor("#F2C14E")));
            break;
        case Icon::Cylinder:
            rayCast(im, {{[](double x, double y, double z) { return std::max(std::hypot(x, y) - 0.74, std::abs(z) - 0.48); }, QColor("#6E9FE0")}},
                    12, 12, 10);
            break;
        case Icon::Sphere:
            rayCast(im, {{[](double x, double y, double z) { return std::hypot(x, y, z) - 0.74; }, QColor("#6CBF6C")}}, 12, 12, 10);
            break;
        case Icon::Cone:
            rayCast(im,
                    {{[](double x, double y, double z) { return std::max(std::hypot(x, y) - 0.8 * (0.85 - z) / 1.7, -z - 0.85); },
                      QColor("#EE8A5A")}},
                    12, 12, 11);
            break;
        case Icon::Torus:
            rayCast(im, {{[](double x, double y, double z) { return torusF(x, y, z, 0.52, 0.26); }, QColor("#A98BE0")}}, 12, 12, 10);
            break;

        // --- File ------------------------------------------------------------------------
        case Icon::NewStudy: {
            Pix page = unite({vline(4, 1, 22), vline(19, 7, 22), rectPix(4, 1, 13, 1), rectPix(4, 22, 19, 22), diag(13, 1, 1, 1, 6, 1)});
            put(im, flood(page, 8, 10), Qt::white);
            put(im, unite({vline(13, 1, 7), rectPix(13, 7, 19, 7)}), kInk);
            put(im, page, kInk);
            for (int y : {11, 14, 17}) put(im, rectPix(7, y, 16, y), kGrayRight);
            break;
        }
        case Icon::OpenStudy: {
            const QColor body("#E8C46A"), tab("#D4A94A");
            rect(im, 1, 5, 9, 7, tab);
            frame(im, 1, 4, 9, 7, kInk);
            rect(im, 1, 7, 20, 20, tab);
            frame(im, 1, 7, 20, 20, kInk);
            // the open flap: a parallelogram with 2:1 sides
            Pix flap = unite({rectPix(5, 11, 22, 11), rectPix(1, 20, 18, 20)});
            for (int k = 0; k <= 9; ++k) { flap.insert({5 - k / 2, 11 + k}); flap.insert({22 - k / 2, 11 + k}); }
            put(im, flood(flap, 10, 15), body);
            put(im, flap, kInk);
            break;
        }
        case Icon::Save: {
            const QColor blue("#4F78C8");
            rect(im, 2, 2, 21, 21, blue);
            frame(im, 2, 2, 21, 21, kInk);
            px(im, 21, 2, Qt::transparent);
            px(im, 20, 3, kInk);
            rect(im, 6, 3, 16, 9, QColor("#DDE4F0"));
            rect(im, 13, 4, 15, 8, blue);
            rect(im, 5, 13, 18, 21, Qt::white);
            frame(im, 5, 13, 18, 21, kInk);
            for (int y : {15, 17, 19}) put(im, rectPix(7, y, 16, y), kGrayLeft);
            break;
        }
        case Icon::Synchronize: {
            // Two views (screens) and a double arrow between them.
            for (int x0 : {1, 13}) {
                rect(im, x0, 5, x0 + 9, 18, QColor("#C8D8F2"));
                frame(im, x0, 5, x0 + 9, 18, kInk);
            }
            const Pix arrows = unite({rectPix(7, 11, 16, 12), headLeft(4, 11, 3), headLeft(4, 12, 3), headRight(19, 11, 3),
                                      headRight(19, 12, 3)});
            put(im, arrows, kGreen);
            break;
        }
        case Icon::SaveView:  // drawn by hand
            return handDrawn(iconpixels::kSaveView);
        case Icon::Sketch: {
            // A sheet lying flat (an iso square), a square drawn on it in blue.
            const IsoBox sheet{11, 5, 5, 5, 0};
            put(im, sheet.topFace(), QColor("#EEF3FC"));
            put(im, sheet.topEdges(), kInk);
            put(im, IsoBox{11, 7, 3, 3, 0}.topEdges(), kBlue.darker(130));
            break;
        }
        // Sketch constraints: the geometry in ink, the constraint in violet.
        case Icon::ConstraintCoincident:
            put(im, unite({diag(3, 20, 1, -1, 9, 2), rectPix(12, 11, 21, 12)}), kInk);
            put(im, roundDot(12, 11, 7), kConstraint);
            break;
        case Icon::ConstraintHorizontal:
            put(im, unite({rectPix(3, 16, 20, 17), dot(3, 16, 3), dot(20, 16, 3)}), kInk);
            put(im, unite({rectPix(8, 3, 9, 11), rectPix(14, 3, 15, 11), rectPix(10, 7, 13, 7)}), kConstraint);
            break;
        case Icon::ConstraintVertical:
            put(im, unite({rectPix(16, 3, 17, 20), dot(16, 3, 3), dot(16, 20, 3)}), kInk);
            {
                Pix v;  // a V with 2:1 sides
                for (int y = 4; y <= 12; ++y)
                    for (int t = 0; t < 2; ++t) {
                        v.insert({3 + (y - 4) / 2 + t, y});
                        v.insert({11 - (y - 4) / 2 - t, y});
                    }
                put(im, v, kConstraint);
            }
            break;
        case Icon::ConstraintParallel:
            put(im, diag(2, 15, 1, -1, 12, 2), kInk);
            put(im, diag(8, 21, 1, -1, 12, 2), kConstraint);
            break;
        case Icon::ConstraintPerpendicular:
            put(im, unite({rectPix(2, 19, 21, 20), rectPix(8, 3, 9, 18)}), kInk);
            put(im, unite({rectPix(10, 13, 15, 13), rectPix(15, 13, 15, 18)}), kConstraint);
            break;
        case Icon::ConstraintTangent: {
            const Pix d = roundDisk(12, 10, 14);
            put(im, minus(d, erode(erode(d))), kInk);
            put(im, rectPix(1, 17, 22, 18), kInk);
            put(im, rectPix(10, 17, 13, 18), kConstraint);
            break;
        }
        case Icon::ConstraintEqual:
            put(im, unite({rectPix(3, 4, 20, 5), rectPix(3, 18, 20, 19)}), kInk);
            put(im, unite({rectPix(7, 9, 16, 10), rectPix(7, 13, 16, 14)}), kConstraint);
            break;
        // Dimensions: the measured geometry in ink, the dimension in violet.
        case Icon::ConstraintDistance:
            put(im, unite({roundDot(3, 13, 5), roundDot(13, 3, 5), diag(4, 14, 1, 1, 4), diag(14, 4, 1, 1, 4)}), kInk);
            put(im, unite({diag(9, 18, 1, -1, 9), diag(10, 18, 1, -1, 8), headDiag(20, 7, 1, -1, 6), headDiag(7, 20, -1, 1, 6)}),
                kConstraint);
            break;
        case Icon::ConstraintHorizontalDistance:
            put(im, unite({roundDot(3, 19, 5), roundDot(20, 19, 5), rectPix(3, 7, 3, 16), rectPix(20, 7, 20, 16)}), kInk);
            put(im, unite({rectPix(5, 10, 18, 11), headLeft(5, 10, 4), headLeft(5, 11, 4), headRight(18, 10, 4), headRight(18, 11, 4)}),
                kConstraint);
            break;
        case Icon::ConstraintVerticalDistance:
            put(im, unite({roundDot(4, 3, 5), roundDot(4, 20, 5), rectPix(7, 3, 16, 3), rectPix(7, 20, 16, 20)}), kInk);
            put(im, unite({rectPix(12, 5, 13, 18), headUp(12, 5, 4), headUp(13, 5, 4), headDown(12, 18, 4), headDown(13, 18, 4)}),
                kConstraint);
            break;
        case Icon::ConstraintRadius: {
            const Pix d = bigDisk(gBigCircle);
            put(im, minus(d, erode(d)), kInk);
            put(im, roundDot(11, 11, 3), kInk);
            put(im, unite({diag(12, 10, 1, -1, 5, 2), headDiag(19, 3, 1, -1, 5)}), kConstraint);
            break;
        }
        case Icon::ConstraintAngle: {
            put(im, unite({rectPix(2, 20, 21, 21), diag(2, 20, 1, -1, 15, 2)}), kInk);
            const Pix d = roundDisk(2, 21, 28);
            Pix arc;  // the quarter between the two sides, 1 pixel wide
            for (auto q : minus(d, erode(erode(d))))
                if (q.first > 2 && q.second < 20 && q.first > 21 - q.second) arc.insert(q);
            put(im, arc, kConstraint);
            break;
        }
        case Icon::ConstraintAnchor: {
            // An anchor: ring, shank, stock, arms.
            const Pix ring = roundDisk(12, 4, 6);
            put(im, unite({minus(ring, erode(ring)), rectPix(11, 7, 12, 20), rectPix(7, 9, 16, 10)}), kConstraint);
            const Pix d = roundDisk(12, 12, 20);
            Pix arms;
            for (auto q : minus(d, erode(erode(d))))
                if (q.second >= 14) arms.insert(q);
            put(im, unite({arms, headUp(3, 12, 3), headUp(20, 12, 3)}), kConstraint);
            break;
        }
        case Icon::SketchAuxiliary: {
            // A 45-degree line "---- - ----" between two points.
            Pix line;
            for (int k = 0; k <= 15; ++k) {
                const int phase = k % 8;  // 4 on, 1 off, 2 on (the dot), 1 off
                if (phase < 4 || phase == 5) line.insert({4 + k, 19 - k}), line.insert({5 + k, 19 - k});
            }
            put(im, unite({line, roundDot(3, 20, 5), roundDot(20, 3, 5)}), kInk);
            break;
        }
        case Icon::SketchEllipse: {
            const Pix d = ellipse(11.5, 11.5, 10.5, 6.5);
            put(im, minus(d, erode(erode(d))), kInk);
            put(im, roundDot(12, 12, 3), kInk);
            break;
        }
        case Icon::SketchFace: {
            // The sketch's sheet seen face on: a light square, the blue square drawn on it.
            const Pix sheet = rectPix(2, 2, 21, 21);
            put(im, sheet, QColor("#EEF3FC"));
            put(im, minus(sheet, erode(sheet)), kInk);
            const Pix drawn = rectPix(7, 7, 16, 16);
            put(im, minus(drawn, erode(drawn)), kBlue.darker(130));
            break;
        }
        case Icon::SketchRectangle: {
            const Pix r = rectPix(2, 5, 21, 18);
            put(im, minus(r, erode(erode(r))), kInk);
            put(im, unite({roundDot(2, 5, 5), roundDot(21, 18, 5)}), kInk);
            break;
        }
        case Icon::SketchSpline:
        case Icon::SketchBSpline: {
            // A smooth curve (a cubic through / with four points).
            const double px[4] = {2, 7, 15, 21}, py[4] = {18, 3, 20, 6};
            const bool poles = which == Icon::SketchBSpline;
            if (poles) {  // the control polygon, light
                Pix polygon;
                for (int i = 0; i < 3; ++i) polygon = unite({polygon, seg(QPoint(int(px[i]), int(py[i])), QPoint(int(px[i + 1]), int(py[i + 1])))});
                put(im, polygon, kHiddenInk);
            }
            Pix curve;
            for (int k = 0; k <= 400; ++k) {
                const double t = k / 400.0, u = 1 - t;
                // Bezier with the four points as poles; "through": poles pushed out so it passes near them.
                double qx[4], qy[4];
                for (int i = 0; i < 4; ++i) qx[i] = px[i], qy[i] = py[i];
                if (!poles) qy[1] = 3 - 9, qy[2] = 20 + 9;
                const double x = u * u * u * qx[0] + 3 * u * u * t * qx[1] + 3 * u * t * t * qx[2] + t * t * t * qx[3];
                const double y = u * u * u * qy[0] + 3 * u * u * t * qy[1] + 3 * u * t * t * qy[2] + t * t * t * qy[3];
                for (int dx = 0; dx <= 1; ++dx) curve.insert({int(std::floor(x)) + dx, int(std::floor(y))});
            }
            put(im, curve, kInk);
            for (int i = 0; i < 4; ++i) {
                if (!poles && (i == 1 || i == 2)) continue;
                put(im, poles ? rectPix(int(px[i]) - 1, int(py[i]) - 1, int(px[i]) + 1, int(py[i]) + 1) : roundDot(int(px[i]), int(py[i]), 5),
                    poles ? kConstraint : kInk);
            }
            if (poles) put(im, unite({rectPix(6, 2, 8, 4), rectPix(14, 19, 16, 21)}), kConstraint);
            break;
        }
        case Icon::EditSketch:  // drawn by hand
            return handDrawn(iconpixels::kEditSketch);
        case Icon::SketchProject: {
            // An edge in space (ink), its projection on the sheet below (blue), an arrow down.
            const IsoBox sheet{11, 11, 5, 5, 0};
            put(im, sheet.topFace(), QColor("#EEF3FC"));
            put(im, sheet.topEdges(), kInk);
            put(im, unite({iso21(7, 16, 1, -1, 4)}), kBlue.darker(130));
            put(im, unite({iso21(7, 5, 1, -1, 4), roundDot(7, 5, 3), roundDot(15, 1, 3)}), kInk);
            put(im, unite({rectPix(11, 5, 11, 10), headDown(11, 12, 3)}), kConstraint);
            break;
        }
        case Icon::SketchMeasure: {
            // A ruler (light yellow, ink outline and graduations).
            const Pix body = rectPix(1, 8, 22, 15);
            put(im, body, QColor("#F4E3A1"));
            put(im, minus(body, erode(body)), kInk);
            for (int x = 4; x <= 20; x += 2) put(im, rectPix(x, 9, x, x % 4 == 0 ? 12 : 10), kInk);
            break;
        }
        case Icon::Accept: {
            // A check mark: two 3-pixel strokes at 45 degrees.
            Pix check;
            for (int k = 0; k <= 5; ++k)
                for (int t = 0; t < 3; ++t) check.insert({3 + k + t, 11 + k});
            for (int k = 0; k <= 12; ++k)
                for (int t = 0; t < 3; ++t) check.insert({8 + k + t, 16 - k});
            put(im, check, kGreen);
            break;
        }
        case Icon::Reject: {
            Pix cross;
            for (int dy = -8; dy <= 8; ++dy)
                for (int dx = -8; dx <= 8; ++dx)
                    if (std::abs(dx - dy) <= 1 || std::abs(dx + dy) <= 1) cross.insert({11 + dx, 11 + dy});
            put(im, cross, kRed);
            break;
        }
        case Icon::BatchExport: {
            // An open tray, two arrows going out of it (several files).
            put(im, unite({rectPix(2, 21, 21, 22), rectPix(2, 14, 3, 22), rectPix(20, 14, 21, 22)}), kInk);
            for (int cx : {7, 16}) {
                Pix a;
                for (int k = 0; k < 4; ++k)
                    for (int x = cx - k; x <= cx + 1 + k; ++x) a.insert({x, 1 + k});
                for (int y = 5; y <= 18; ++y)
                    for (int x = cx - 1; x <= cx + 2; ++x) a.insert({x, y});
                put(im, outline8(a), kInk);
                put(im, erodeAll(a), kGreen);
            }
            break;
        }
        case Icon::Import:
        case Icon::Export: {
            // An open tray, a wide arrow going into it (import) or out of it (export).
            put(im, unite({rectPix(2, 21, 21, 22), rectPix(2, 14, 3, 22), rectPix(20, 14, 21, 22)}), kInk);
            Pix arrowShape;
            const bool in = which == Icon::Import;
            const int tip = in ? 18 : 1, dir = in ? -1 : 1;  // dir: from the tip towards the shaft
            for (int k = 0; k < 6; ++k)                         // head: 45-degree sides, even width
                for (int x = 11 - k; x <= 12 + k; ++x) arrowShape.insert({x, tip + dir * k});
            for (int y = tip + dir * 6; in ? y >= 1 : y <= 18; y += dir)
                for (int x = 10; x <= 13; ++x) arrowShape.insert({x, y});
            put(im, outline8(arrowShape), kInk);
            put(im, erodeAll(arrowShape), kGreen);
            break;
        }
    }
    return im;
}

}  // namespace pixelicons
