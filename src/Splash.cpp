#include "Splash.h"

#include "Icons.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace splash {
namespace {

constexpr int kWidth = 800, kHeight = 500;

QColor color(const char* hex, int alpha = 255) {
    QColor c(hex);
    c.setAlpha(alpha);
    return c;
}

/// y of a wave at x: the sum of two sines.
struct Wave {
    double base, a1, f1, p1, a2, f2, p2;
    double y(double x) const { return base + a1 * std::sin(f1 * x + p1) + a2 * std::sin(f2 * x + p2); }
};

/// A band between a wave and the same wave lowered by a thickness going from
/// t0 (left) to t1 (right).
void band(QPainter& p, const Wave& w, double t0, double t1, const QBrush& brush) {
    QPainterPath path;
    path.moveTo(-10, w.y(-10));
    for (int x = -10; x <= kWidth + 10; x += 4) path.lineTo(x, w.y(x));
    for (int x = kWidth + 10; x >= -10; x -= 4) path.lineTo(x, w.y(x) + t0 + (t1 - t0) * x / kWidth);
    path.closeSubpath();
    p.setPen(Qt::NoPen);
    p.fillPath(path, brush);
}

/// Thin strands following a wave (silk), their color going from a to b.
void strands(QPainter& p, const Wave& w, int n, double spread, const QColor& a, const QColor& b) {
    for (int i = 0; i < n; ++i) {
        const double t = double(i) / std::max(1, n - 1);
        Wave s = w;
        s.base += spread * t;
        s.p1 += 0.6 * t;
        s.a1 *= 1 - 0.3 * t;
        QPainterPath path;
        path.moveTo(-10, s.y(-10));
        for (int x = -10; x <= kWidth + 10; x += 4) path.lineTo(x, s.y(x));
        const QColor c = QColor::fromRgbF(a.redF() + t * (b.redF() - a.redF()), a.greenF() + t * (b.greenF() - a.greenF()),
                                          a.blueF() + t * (b.blueF() - a.blueF()), a.alphaF() + t * (b.alphaF() - a.alphaF()));
        p.setPen(QPen(c, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

QLinearGradient horizontal(const QColor& from, const QColor& to) {
    QLinearGradient g(0, 0, kWidth, 0);
    g.setColorAt(0, from);
    g.setColorAt(1, to);
    return g;
}

}  // namespace

QPixmap pixmap(const QString& version, double devicePixelRatio) {
    QPixmap pixmap(int(kWidth * devicePixelRatio), int(kHeight * devicePixelRatio));
    pixmap.setDevicePixelRatio(devicePixelRatio);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient background(0, 0, kWidth, kHeight);
    background.setColorAt(0, color("#F2FAF8"));
    background.setColorAt(1, color("#E3EEFB"));
    p.fillRect(0, 0, kWidth, kHeight, background);
    band(p, {360, 40, 0.006, 0.3, 15, 0.016, 1.0}, 70, 120, horizontal(color("#7FD8C4", 140), color("#6FA8F5", 120)));
    band(p, {390, 30, 0.007, 2.0, 12, 0.013, 0.2}, 60, 90, horizontal(color("#4FB3D9", 120), color("#8FE3B8", 100)));
    strands(p, {380, 36, 0.0062, 0.8, 14, 0.016, 0.7}, 30, 70, color("#FFFFFF", 150), color("#3D9BC9", 60));
    icons::paintApplicationCube(p, QPointF(150, 170), 95);
    // "Cadeos": Ubuntu, the waves' blue to green.
    QFont title("Ubuntu");
    title.setPixelSize(76);
    title.setWeight(QFont::Normal);
    title.setLetterSpacing(QFont::PercentageSpacing, 102);
    QPainterPath name;
    name.addText(QPointF(250, 190), title, "Cadeos");
    QLinearGradient sea(250, 0, 560, 0);
    sea.setColorAt(0, color("#2E6FD8"));
    sea.setColorAt(1, color("#1FA38C"));
    p.setPen(Qt::NoPen);
    p.fillPath(name, sea);
    QFont small("Ubuntu");
    small.setPixelSize(19);
    small.setLetterSpacing(QFont::PercentageSpacing, 112);
    if (!version.isEmpty()) {  // (none: the repository's preview picture)
        QPainterPath line;
        line.addText(QPointF(254, 226), small, "version " + version);
        p.fillPath(line, color("#2B8C9E"));
    }
    p.end();
    return pixmap;
}

}  // namespace splash
