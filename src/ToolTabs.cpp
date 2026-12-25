#include "ToolTabs.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QToolBar>
#include <QWheelEvent>

namespace {

const char* kMime = "application/x-cadeos-group";

/// A group's grip: a column of dots; dragged, the group goes with it.
class Grip : public QWidget {
public:
    Grip(const QString& group, QWidget* parent) : QWidget(parent), myGroup(group) {
        setFixedWidth(9);
        setCursor(Qt::OpenHandCursor);
        setToolTip("Drag: move this group (to another tab: hold it over the tab)");
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(palette().color(QPalette::Mid));
        for (int y = height() / 2 - 12; y <= height() / 2 + 12; y += 6) p.drawEllipse(QPointF(4.5, y), 1.4, 1.4);
    }
    void mousePressEvent(QMouseEvent* e) override { myPress = e->position().toPoint(); }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (!(e->buttons() & Qt::LeftButton) || (e->position().toPoint() - myPress).manhattanLength() < 6) return;
        auto* drag = new QDrag(this);
        auto* data = new QMimeData;
        data->setData(kMime, myGroup.toUtf8());
        drag->setMimeData(data);
        if (QWidget* frame = parentWidget()) drag->setPixmap(frame->grab().scaledToHeight(frame->height() * 3 / 4, Qt::SmoothTransformation));
        drag->exec(Qt::MoveAction);
    }
private:
    QString myGroup;
    QPoint myPress;
};

}  // namespace

ToolTabs::ToolTabs(QWidget* parent) : QWidget(parent) {
    setObjectName("ToolTabs");
    setAcceptDrops(true);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    myBar = new QTabBar;
    myBar->setObjectName("ToolTabBar");
    myBar->setExpanding(false);
    myBar->setDocumentMode(true);
    myBar->setDrawBase(true);
    myBar->setContextMenuPolicy(Qt::CustomContextMenu);
    myBar->setAcceptDrops(true);
    myBar->installEventFilter(this);
    myBar->setUsesScrollButtons(false);  // (the wheel scrolls its row when it is too long)
    // The tabs' row: the tab bar, then the pinned groups on the right (each part scrolled when narrow).
    myRow = new QWidget;
    myTabScroll = new QScrollArea(myRow);
    myPinnedScroll = new QScrollArea(myRow);
    for (QScrollArea* area : {myTabScroll, myPinnedScroll}) {
        area->setFrameShape(QFrame::NoFrame);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->setWidgetResizable(false);
        area->viewport()->installEventFilter(this);
    }
    myTabScroll->setWidget(myBar);
    myPinned = new QWidget;
    auto* pinnedRow = new QHBoxLayout(myPinned);
    pinnedRow->setContentsMargins(0, 0, 0, 0);
    pinnedRow->setSpacing(4);
    myPinnedScroll->setWidget(myPinned);
    layout->addWidget(myRow);
    myArea = new QWidget;
    myArea->setAcceptDrops(true);
    layout->addWidget(myArea, 1);
    myDropMark = new QWidget(myArea);
    myDropMark->setStyleSheet("background: #2f6fd6");
    myDropMark->hide();
    // Tabs reordered by dragging them along the bar.
    myBar->setMovable(true);
    connect(myBar, &QTabBar::tabMoved, this, [this](int from, int to) {
        if (myRebuilding || from < 0 || to < 0 || from >= int(myTabs.size()) || to >= int(myTabs.size())) return;
        const Tab moved = myTabs[size_t(from)];
        myTabs.erase(myTabs.begin() + from);
        myTabs.insert(myTabs.begin() + to, moved);
        emit changed();
    });
    connect(myBar, &QTabBar::currentChanged, this, [this] {
        if (myRebuilding) return;
        layoutGroups();
        emit changed();
    });
    connect(myBar, &QTabBar::customContextMenuRequested, this, [this](const QPoint& at) {
        const int index = myBar->tabAt(at);
        QMenu menu;
        menu.addAction("New tab", this, [this] { emit newTabAsked(); });
        if (index >= 0) {
            menu.addAction("Rename", this, [this, index] { emit renameAsked(index); });
            QAction* remove = menu.addAction("Delete (its groups: to the tab before)", this, [this, index] { removeTab(index); });
            remove->setEnabled(myTabs.size() > 1);
        }
        menu.exec(myBar->mapToGlobal(at));
    });
}

void ToolTabs::setGroups(const std::vector<QToolBar*>& groups) {
    for (QToolBar* bar : groups) {
        const QString name = bar->objectName();
        auto* frame = new QWidget(myArea);
        auto* row = new QHBoxLayout(frame);
        row->setContentsMargins(0, 1, 4, 1);
        row->setSpacing(1);
        row->addWidget(new Grip(name, frame));
        bar->setParent(frame);
        bar->setMovable(false);
        bar->setFloatable(false);
        bar->setOrientation(Qt::Horizontal);
        bar->show();
        row->addWidget(bar);
        frame->hide();
        myFrames[name] = frame;
        myGroups[name] = bar;
    }
}

void ToolTabs::setPinned(const std::vector<QToolBar*>& groups) {
    auto* row = static_cast<QHBoxLayout*>(myPinned->layout());
    for (QToolBar* bar : groups) {
        bar->setParent(myPinned);
        bar->setMovable(false);
        bar->setFloatable(false);
        bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
        bar->show();
        row->addWidget(bar);
    }
    myPinned->adjustSize();
    placeRow();
}

void ToolTabs::placeRow() {
    // The tab bar as wide as it wants, the pinned groups too; not enough room: half each (at least what the other
    // leaves), each scrolled with the wheel.
    myBar->adjustSize();
    myPinned->adjustSize();
    const int w = width() > 0 ? width() : 1000;
    const int tabsWant = myBar->sizeHint().width(), pinnedWant = myPinned->sizeHint().width();
    int tabsWidth = tabsWant, pinnedWidth = pinnedWant;
    if (tabsWant + pinnedWant > w) {
        tabsWidth = std::max(std::min(tabsWant, w / 2), w - pinnedWant);
        pinnedWidth = w - tabsWidth;
    }
    const int h = std::max(myBar->sizeHint().height(), myPinned->sizeHint().height());
    myRow->setFixedHeight(h);
    myTabScroll->setGeometry(0, 0, tabsWidth, h);
    myPinnedScroll->setGeometry(w - pinnedWidth, 0, pinnedWidth, h);
    myBar->resize(std::max(tabsWant, tabsWidth), myBar->sizeHint().height());
    myPinned->resize(pinnedWant, myPinned->sizeHint().height());
}

void ToolTabs::setTabs(const std::vector<Tab>& tabs, int current) {
    myTabs = tabs;
    if (myTabs.empty()) myTabs.push_back({"Main", {}});
    // Every group in exactly one tab (unknown ones: the first tab; gone ones: dropped).
    for (Tab& t : myTabs) {
        QStringList kept;
        for (const QString& g : t.groups)
            if (myGroups.count(g) && !kept.contains(g)) kept << g;
        t.groups = kept;
    }
    for (const auto& [name, bar] : myGroups) {
        bool there = false;
        for (const Tab& t : myTabs) there = there || t.groups.contains(name);
        if (!there) myTabs.front().groups << name;
    }
    rebuild();
    myBar->setCurrentIndex(std::clamp(current, 0, int(myTabs.size()) - 1));
    layoutGroups();
}

int ToolTabs::currentTab() const {
    return myBar->currentIndex();
}

QIcon ToolTabs::iconOf(const Tab& tab) const {
    for (const QString& g : tab.groups)
        if (auto it = myGroups.find(g); it != myGroups.end())
            for (QAction* a : it->second->actions())
                if (!a->isSeparator() && !a->icon().isNull()) return a->icon();
    return QIcon();
}

void ToolTabs::rebuild() {
    myRebuilding = true;
    const int current = myBar->currentIndex();
    while (myBar->count() > 0) myBar->removeTab(0);
    for (const Tab& t : myTabs) myBar->addTab(iconOf(t), t.name);
    myBar->setCurrentIndex(std::clamp(current, 0, int(myTabs.size()) - 1));
    myRebuilding = false;
    placeRow();
}

int ToolTabs::rowsHeight(int width, bool place) const {
    const int tab = myBar->currentIndex();
    if (tab < 0 || tab >= int(myTabs.size())) return 0;
    int x = 0, y = 0, rowHeight = 0;
    for (const QString& g : myTabs[size_t(tab)].groups) {
        QWidget* frame = frameOf(g);
        if (!frame) continue;
        const QSize s = frame->sizeHint();
        if (x > 0 && x + s.width() > width) {  // the next row
            x = 0;
            y += rowHeight;
            rowHeight = 0;
        }
        if (place) frame->setGeometry(x, y, s.width(), s.height());
        x += s.width();
        rowHeight = std::max(rowHeight, s.height());
    }
    return y + rowHeight;
}

void ToolTabs::layoutGroups() {
    const int tab = myBar->currentIndex();
    for (const auto& [name, frame] : myFrames) {
        const bool shown = tab >= 0 && tab < int(myTabs.size()) && myTabs[size_t(tab)].groups.contains(name);
        frame->setVisible(shown);
    }
    rowsHeight(myArea->width() > 0 ? myArea->width() : width(), true);
    updateGeometry();
}

int ToolTabs::heightForWidth(int width) const {
    const int row = std::max(myBar->sizeHint().height(), myPinned ? myPinned->sizeHint().height() : 0);
    return row + rowsHeight(width, false);
}

QSize ToolTabs::sizeHint() const {
    const int w = width() > 0 ? width() : 1000;
    return QSize(w, heightForWidth(w));
}

QSize ToolTabs::minimumSizeHint() const {
    return QSize(100, heightForWidth(width() > 0 ? width() : 1000));
}

void ToolTabs::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    placeRow();
    rowsHeight(myArea->width(), true);
    if (height() != heightForWidth(width())) updateGeometry();
}

QWidget* ToolTabs::frameOf(const QString& group) const {
    auto it = myFrames.find(group);
    return it == myFrames.end() ? nullptr : it->second;
}

void ToolTabs::addTab(const QString& name) {
    myTabs.push_back({name, {}});
    rebuild();
    myBar->setCurrentIndex(int(myTabs.size()) - 1);
    emit changed();
}

void ToolTabs::renameTab(int index, const QString& name) {
    if (index < 0 || index >= int(myTabs.size()) || name.trimmed().isEmpty()) return;
    myTabs[size_t(index)].name = name.trimmed();
    myBar->setTabText(index, myTabs[size_t(index)].name);
    emit changed();
}

void ToolTabs::removeTab(int index) {
    if (index < 0 || index >= int(myTabs.size()) || myTabs.size() <= 1) return;
    const QStringList groups = myTabs[size_t(index)].groups;
    myTabs.erase(myTabs.begin() + index);
    myTabs[size_t(std::max(0, index - 1))].groups << groups;
    rebuild();
    layoutGroups();
    emit changed();
}

void ToolTabs::moveGroup(const QString& group, int tab, int position) {
    if (!myGroups.count(group) || tab < 0 || tab >= int(myTabs.size())) return;
    int from = -1, at = -1;
    for (size_t i = 0; i < myTabs.size(); ++i)
        if (const int k = int(myTabs[i].groups.indexOf(group)); k >= 0) from = int(i), at = k;
    if (from >= 0) {
        myTabs[size_t(from)].groups.removeAt(at);
        if (from == tab && position > at) --position;
    }
    QStringList& list = myTabs[size_t(tab)].groups;
    if (position < 0 || position > list.size()) position = int(list.size());
    list.insert(position, group);
    rebuild();
    myBar->setCurrentIndex(tab);
    layoutGroups();
    emit changed();
}

int ToolTabs::dropIndex(const QPoint& at) const {
    // The first group of the current tab whose middle comes after the point (row by row).
    const int tab = myBar->currentIndex();
    if (tab < 0) return -1;
    const QStringList& groups = myTabs[size_t(tab)].groups;
    const QPoint p = myArea->mapFrom(this, at);
    for (int i = 0; i < groups.size(); ++i) {
        QWidget* f = frameOf(groups[i]);
        if (!f || !f->isVisible()) continue;
        const QRect r = f->geometry();
        if (p.y() < r.top()) return i;
        if (p.y() <= r.bottom() && p.x() < r.center().x()) return i;
    }
    return int(groups.size());
}

bool ToolTabs::eventFilter(QObject* watched, QEvent* event) {
    if (watched == myPinnedScroll->viewport() && event->type() == QEvent::Wheel) {  // the pinned groups scrolled
        QScrollBar* bar = myPinnedScroll->horizontalScrollBar();
        const QPoint d = static_cast<QWheelEvent*>(event)->angleDelta();
        bar->setValue(bar->value() - (d.y() != 0 ? d.y() : d.x()) / 2);
        return true;
    }
    if (watched == myBar) {
        if (event->type() == QEvent::Wheel) {  // the wheel goes from one tab to the next
            const int step = static_cast<QWheelEvent*>(event)->angleDelta().y() > 0 ? -1 : 1;
            const int next = std::clamp(myBar->currentIndex() + step, 0, myBar->count() - 1);
            myBar->setCurrentIndex(next);
            return true;
        }
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {  // a group held over a tab
            auto* e = static_cast<QDragMoveEvent*>(event);
            if (!e->mimeData()->hasFormat(kMime)) return false;
            const int index = myBar->tabAt(e->position().toPoint());
            if (index >= 0 && index != myBar->currentIndex()) myBar->setCurrentIndex(index);
            e->acceptProposedAction();
            return true;
        }
        if (event->type() == QEvent::Drop) {  // dropped on a tab: at its end
            auto* e = static_cast<QDropEvent*>(event);
            if (!e->mimeData()->hasFormat(kMime)) return false;
            const int index = myBar->tabAt(e->position().toPoint());
            moveGroup(QString::fromUtf8(e->mimeData()->data(kMime)), index >= 0 ? index : myBar->currentIndex(), -1);
            e->acceptProposedAction();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ToolTabs::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat(kMime)) event->acceptProposedAction();
}

void ToolTabs::dragMoveEvent(QDragMoveEvent* event) {
    if (!event->mimeData()->hasFormat(kMime)) return;
    event->acceptProposedAction();
    // Where it would go: a blue bar before that group.
    const int tab = myBar->currentIndex();
    const int index = dropIndex(event->position().toPoint());
    const QStringList& groups = myTabs[size_t(tab)].groups;
    QRect mark;
    if (index < groups.size()) {
        if (QWidget* f = frameOf(groups[index])) mark = QRect(f->x() - 2, f->y(), 3, f->height());
    } else if (!groups.isEmpty()) {
        if (QWidget* f = frameOf(groups.back())) mark = QRect(f->geometry().right(), f->y(), 3, f->height());
    } else {
        mark = QRect(0, 0, 3, 30);
    }
    myDropMark->setGeometry(mark);
    myDropMark->raise();
    myDropMark->show();
}

void ToolTabs::dragLeaveEvent(QDragLeaveEvent*) {
    myDropMark->hide();
}

void ToolTabs::dropEvent(QDropEvent* event) {
    myDropMark->hide();
    if (!event->mimeData()->hasFormat(kMime)) return;
    moveGroup(QString::fromUtf8(event->mimeData()->data(kMime)), myBar->currentIndex(), dropIndex(event->position().toPoint()));
    event->acceptProposedAction();
}
