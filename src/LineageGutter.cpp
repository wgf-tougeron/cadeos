#include "LineageGutter.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QTreeWidget>
#include <algorithm>
#include <cmath>

namespace {
constexpr int kWidth = 30;
constexpr int kLaneStep = 4;
const QColor kParentColor(0x2f, 0x6f, 0xd0);  // from a parent to the selected object
const QColor kChildColor(0xd0, 0x6a, 0x1a);   // from the selected object to a child
}  // namespace

LineageGutter::LineageGutter(QTreeWidget* tree, std::function<Links()> links, QWidget* parent)
    : QWidget(parent), myTree(tree), myLinks(std::move(links)) {
    setFixedWidth(kWidth);
    auto repaint = [this] { update(); };
    connect(tree, &QTreeWidget::itemSelectionChanged, this, repaint);
    connect(tree, &QTreeWidget::currentItemChanged, this, repaint);
    connect(tree, &QTreeWidget::itemExpanded, this, repaint);
    connect(tree, &QTreeWidget::itemCollapsed, this, repaint);
    connect(tree->verticalScrollBar(), &QScrollBar::valueChanged, this, repaint);
    connect(tree->model(), &QAbstractItemModel::rowsInserted, this, repaint);
    connect(tree->model(), &QAbstractItemModel::rowsRemoved, this, repaint);
    connect(tree->model(), &QAbstractItemModel::layoutChanged, this, repaint);
    connect(tree->model(), &QAbstractItemModel::modelReset, this, repaint);
}

QSize LineageGutter::sizeHint() const {
    return QSize(kWidth, 100);
}

int LineageGutter::rowY(QTreeWidgetItem* item) const {
    // The closest row shown: the item, or the first collapsed folder above it.
    QTreeWidgetItem* shown = item;
    for (QTreeWidgetItem* it = item->parent(); it; it = it->parent())
        if (!it->isExpanded()) shown = it;
    const QRect r = myTree->visualItemRect(shown);
    const QWidget* viewport = myTree->viewport();
    const int top = mapFromGlobal(viewport->mapToGlobal(QPoint(0, 0))).y();  // (siblings: through the screen)
    if (!r.isValid()) return top;
    const int y = top + r.center().y();
    return std::clamp(y, top + 2, top + viewport->height() - 2);  // out of sight: at the edge
}

std::vector<LineageGutter::Arrow> LineageGutter::arrows() const {
    std::vector<Arrow> list;
    const Links links = myLinks ? myLinks() : Links();
    if (!links.selected) return list;
    const int self = rowY(links.selected);
    for (QTreeWidgetItem* p : links.parents) list.push_back({p, rowY(p), self, 0, true});
    for (QTreeWidgetItem* c : links.children) list.push_back({c, self, rowY(c), 0, false});
    // The shortest arrows nearest to the tree.
    std::stable_sort(list.begin(), list.end(),
                     [](const Arrow& a, const Arrow& b) { return std::abs(a.to - a.from) < std::abs(b.to - b.from); });
    const int lanes = (kWidth - 8) / kLaneStep;
    for (size_t i = 0; i < list.size(); ++i) list[i].lane = int(i) % std::max(1, lanes);
    return list;
}

void LineageGutter::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    for (const Arrow& a : arrows()) {
        const QColor color = a.parent ? kParentColor : kChildColor;
        const double x = 6 + a.lane * kLaneStep;
        const double y0 = a.from, y1 = a.to;
        QPainterPath path;
        if (std::abs(y1 - y0) < 1) {  // the same row (inside the same collapsed folder): a loop
            path.moveTo(1, y0 - 3);
            path.lineTo(x, y0 - 3);
            path.lineTo(x, y0 + 3);
            path.lineTo(5, y0 + 3);
        } else {
            path.moveTo(1, y0);
            path.lineTo(x, y0);
            path.lineTo(x, y1);
            path.lineTo(5, y1);
        }
        painter.setPen(QPen(color, 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
        const double yh = std::abs(y1 - y0) < 1 ? y0 + 3 : y1;
        QPolygonF head;  // pointing at the tree
        head << QPointF(0.5, yh) << QPointF(5.5, yh - 3) << QPointF(5.5, yh + 3);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(head);
    }
}

void LineageGutter::mousePressEvent(QMouseEvent* event) {
    // The arrow end (the parent's or the child's row) nearest to the click.
    const int y = int(event->position().y());
    QTreeWidgetItem* best = nullptr;
    int bestDistance = 7;
    for (const Arrow& a : arrows()) {
        const int end = a.parent ? a.from : a.to;
        if (std::abs(end - y) < bestDistance) {
            bestDistance = std::abs(end - y);
            best = a.target;
        }
    }
    if (best) emit itemClicked(best);
}
