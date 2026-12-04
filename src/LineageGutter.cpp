#include "LineageGutter.h"

#include <QPainter>
#include <QTreeWidget>
#include <algorithm>
#include <cmath>

namespace lineage {

namespace {

const QColor kParentColor(0x2f, 0x6f, 0xd0);  // from a parent to the selected object
const QColor kChildColor(0x2e, 0x9a, 0x4a);   // from the selected object to a child

/// y of the row showing the item (a collapsed folder's), at the edge if out of sight.
int rowY(const QTreeWidget* tree, QTreeWidgetItem* item) {
    QTreeWidgetItem* shown = item;
    for (QTreeWidgetItem* it = item->parent(); it; it = it->parent())
        if (!it->isExpanded()) shown = it;
    const QRect r = tree->visualItemRect(shown);
    const int height = tree->viewport()->height();
    if (!r.isValid()) return 3;
    return std::clamp(r.center().y(), 3, height - 4);
}

}  // namespace

void paint(QPainter& painter, const QTreeWidget* tree, const Links& links) {
    if (!links.selected) return;
    struct Arrow {
        int from, to;
        bool parent;
    };
    std::vector<Arrow> arrows;
    const int self = rowY(tree, links.selected);
    for (QTreeWidgetItem* p : links.parents) arrows.push_back({rowY(tree, p), self, true});
    for (QTreeWidgetItem* c : links.children) arrows.push_back({self, rowY(tree, c), false});
    // The longest first: the shortest are drawn over them.
    std::stable_sort(arrows.begin(), arrows.end(),
                     [](const Arrow& a, const Arrow& b) { return std::abs(a.to - a.from) > std::abs(b.to - b.from); });
    const int width = tree->viewport()->width();
    painter.setRenderHint(QPainter::Antialiasing);
    for (const Arrow& a : arrows) {
        const QColor color = a.parent ? kParentColor : kChildColor;
        const double x = a.parent ? width - 13.5 : width - 6.5;  // one vertical line each
        const double tick = 7;
        double y0 = a.from, y1 = a.to;
        if (std::abs(y1 - y0) < 1) {  // the same row (inside one collapsed folder): a small loop
            y0 -= 3;
            y1 += 3;
        }
        painter.setPen(QPen(color, 1.5));
        painter.setBrush(Qt::NoBrush);
        QPolygonF line;
        line << QPointF(x - tick, y0) << QPointF(x, y0) << QPointF(x, y1) << QPointF(x - tick, y1);
        painter.drawPolyline(line);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(x - tick, y1), 2.6, 2.6);
    }
}

}  // namespace lineage
