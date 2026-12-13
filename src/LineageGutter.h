// The lineage of the selected object, drawn inside the scene tree on its right side:
// arrows from its parents to it (blue) and from it to its children (green), parametric links
// in their own colors (light red from the parents, amber brown to the children), on two
// vertical lines (parents nearer to the names, children further right), the shortest
// arrows over the longer ones. Each arrow ends at the other object's row with a filled
// circle; all the circles are on one vertical (the children's branches are longer).
// An item inside a collapsed folder is reached at the folder's row; an item out of
// sight, at the top or bottom edge. The arrow under the cursor stands for its group (all
// the parents or all the children): drawn twice as thick, a click gives all their objects.
#pragma once

#include <QPoint>
#include <vector>

class QPainter;
class QTreeWidget;
class QTreeWidgetItem;

namespace lineage {

struct Links {
    QTreeWidgetItem* selected = nullptr;
    std::vector<QTreeWidgetItem*> parents, children;
    bool parametricParents = false;          // the selected object is made again from its parents
    std::vector<bool> parametricChildren;    // each child: made again from the selected object
};

struct Arrow {
    QTreeWidgetItem* target = nullptr;  // the parent or the child
    int self = 0, far = 0;              // rows (y in the viewport): the selected object's, the other's
    bool parent = false;
    bool parametric = false;
};

/// The arrows in drawing order (the longest first).
std::vector<Arrow> arrows(const QTreeWidget* tree, const Links& links);
/// The arrow under a point of the viewport (the one drawn on top), -1 if none.
int arrowAt(const QTreeWidget* tree, const std::vector<Arrow>& arrows, const QPoint& pos);
/// Paints on the tree's viewport (after the rows); `hovered`: drawn thick, on top.
void paint(QPainter& painter, const QTreeWidget* tree, const std::vector<Arrow>& arrows, int hovered);

}  // namespace lineage
