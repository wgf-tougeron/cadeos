// The lineage of the selected object, drawn inside the scene tree on its right side:
// arrows from its parents to it (blue) and from it to its children (green), on two
// vertical lines (parents, children), the shortest arrows over the longer ones, a
// filled circle at the arrow's end. An item inside a collapsed folder is reached at
// the folder's row; an item out of sight, at the top or bottom edge.
#pragma once

#include <vector>

class QPainter;
class QTreeWidget;
class QTreeWidgetItem;

namespace lineage {

struct Links {
    QTreeWidgetItem* selected = nullptr;
    std::vector<QTreeWidgetItem*> parents, children;
};

/// Paints on the tree's viewport (after the rows).
void paint(QPainter& painter, const QTreeWidget* tree, const Links& links);

}  // namespace lineage
