#include "LineageGutter.h"

#include <QPainter>
#include <QTreeWidget>
#include <algorithm>
#include <cmath>

namespace lineage {

namespace {

const QColor kParentColor(0x2f, 0x6f, 0xd0);  // from a parent to the selected object
const QColor kChildColor(0x2e, 0x9a, 0x4a);   // from the selected object to a child
const QColor kParametricParentColor(0xe8, 0x4a, 0x4a);  // the same, parametric links: a light red,
const QColor kParametricChildColor(0xc8, 0x8a, 0x10);   // an amber brown

// x of the circles and of the two vertical lines, from the viewport's right edge.
// The right edge: the end of the names column (columns may follow it: the mesh icons).
double rightX(const QTreeWidget* tree) { return tree->columnViewportPosition(0) + tree->columnWidth(0); }
double bulletX(const QTreeWidget* tree) { return rightX(tree) - 22.5; }
double laneX(const QTreeWidget* tree, bool parent) { return rightX(tree) - (parent ? 14.5 : 6.5); }

/// y of the row showing the item (a collapsed folder's), at the edge if out of sight.
int rowY(const QTreeWidget* tree, QTreeWidgetItem* item) {
    QTreeWidgetItem* shown = item;
    for (QTreeWidgetItem* it = item->parent(); it; it = it->parent())
        if (!it->isExpanded()) shown = it;
    const QRect r = tree->visualItemRect(shown);
    const int height = tree->viewport()->height();
    if (!r.isValid()) return 4;
    return std::clamp(r.center().y(), 4, height - 5);
}

/// The two ends' y: apart by 6 pixels when both rows are the same (a small loop).
void ends(const Arrow& a, double& self, double& far) {
    self = a.self;
    far = a.far;
    if (std::abs(far - self) < 1) {
        far -= 3;
        self += 3;
    }
}

}  // namespace

std::vector<Arrow> arrows(const QTreeWidget* tree, const Links& links) {
    std::vector<Arrow> list;
    if (!links.selected) return list;
    const int self = rowY(tree, links.selected);
    for (QTreeWidgetItem* p : links.parents) list.push_back({p, self, rowY(tree, p), true, links.parametricParents});
    for (size_t i = 0; i < links.children.size(); ++i)
        list.push_back({links.children[i], self, rowY(tree, links.children[i]), false,
                        i < links.parametricChildren.size() && links.parametricChildren[i]});
    std::stable_sort(list.begin(), list.end(),
                     [](const Arrow& a, const Arrow& b) { return std::abs(a.far - a.self) > std::abs(b.far - b.self); });
    return list;
}

int arrowAt(const QTreeWidget* tree, const std::vector<Arrow>& arrows, const QPoint& pos) {
    const double bx = bulletX(tree);
    for (int i = int(arrows.size()) - 1; i >= 0; --i) {  // the one on top first
        const Arrow& a = arrows[i];
        const double lane = laneX(tree, a.parent);
        double self, far;
        ends(a, self, far);
        const bool onLine = std::abs(pos.x() - lane) <= 3 && pos.y() >= std::min(self, far) - 3 &&
                            pos.y() <= std::max(self, far) + 3;
        const bool onFarEnd = std::abs(pos.y() - far) <= 4 && pos.x() >= bx - 5 && pos.x() <= lane + 3;
        if (onLine || onFarEnd) return i;
    }
    return -1;
}

void paint(QPainter& painter, const QTreeWidget* tree, const std::vector<Arrow>& arrows, int hovered) {
    painter.setRenderHint(QPainter::Antialiasing);
    const double bx = bulletX(tree);
    auto draw = [&](const Arrow& a, bool thick) {
        const QColor color = a.parent ? (a.parametric ? kParametricParentColor : kParentColor)
                                      : (a.parametric ? kParametricChildColor : kChildColor);
        const double lane = laneX(tree, a.parent);
        double self, far;
        ends(a, self, far);
        painter.setPen(QPen(color, thick ? 3.0 : 1.5));
        painter.setBrush(Qt::NoBrush);
        QPolygonF line;
        line << QPointF(bx, far) << QPointF(lane, far) << QPointF(lane, self) << QPointF(bx, self);
        painter.drawPolyline(line);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        const double r = thick ? 3.6 : 2.6;
        painter.drawEllipse(QPointF(bx, far), r, r);  // at the other object's row
    };
    // The arrow under the cursor stands for its whole group (all the parents, or all the children):
    // the group drawn thick, on top.
    const bool any = hovered >= 0 && hovered < int(arrows.size());
    const bool group = any && arrows[size_t(hovered)].parent;
    for (const Arrow& a : arrows)
        if (!any || a.parent != group) draw(a, false);
    if (any)
        for (const Arrow& a : arrows)
            if (a.parent == group) draw(a, true);
}

}  // namespace lineage
