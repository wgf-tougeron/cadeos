// A narrow strip on the right of the scene tree: arrows from the parents of the
// selected object to it, and from it to its children (what was made from it).
// An item inside a collapsed folder is reached at the folder's row; an item out of
// sight, at the top or bottom edge. A click near an arrow's end gives that item.
#pragma once

#include <QWidget>
#include <functional>
#include <vector>

class QTreeWidget;
class QTreeWidgetItem;

class LineageGutter : public QWidget {
    Q_OBJECT
public:
    struct Links {
        QTreeWidgetItem* selected = nullptr;
        std::vector<QTreeWidgetItem*> parents, children;
    };
    /// links: asked at each paint and click (never kept: items come and go).
    LineageGutter(QTreeWidget* tree, std::function<Links()> links, QWidget* parent = nullptr);
    QSize sizeHint() const override;

signals:
    void itemClicked(QTreeWidgetItem* item);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    struct Arrow {
        QTreeWidgetItem* target = nullptr;  // the parent or the child
        int from = 0, to = 0;               // y in this widget (arrow head at `to`)
        int lane = 0;
        bool parent = false;
    };
    std::vector<Arrow> arrows() const;
    /// y of the row showing the item (a collapsed folder's, the edge if out of sight).
    int rowY(QTreeWidgetItem* item) const;

    QTreeWidget* myTree;
    std::function<Links()> myLinks;
};
