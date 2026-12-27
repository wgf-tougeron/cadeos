#include "ToolTabs.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QSet>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QWheelEvent>

#include <cmath>

namespace {

const char* kButtonMime = "application/x-cadeos-button";  // from the palette: an id (a copy)
const char* kMoveMime = "application/x-cadeos-button-move";  // from the bar: "tab index" (moved; tab -2: pinned)

bool ours(const QMimeData* data) {
    return data->hasFormat(kButtonMime) || data->hasFormat(kMoveMime);
}

/// A separator on the bar: a thin vertical line.
class SeparatorMark : public QWidget {
public:
    explicit SeparatorMark(QWidget* parent) : QWidget(parent) {
        setFixedWidth(9);
        setCursor(Qt::OpenHandCursor);
    }
    QSize sizeHint() const override { return QSize(9, 24); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(QPen(palette().color(QPalette::Dark), 1));
        p.drawLine(4, 4, 4, height() - 5);
    }
};

QIcon separatorIcon(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setPen(QPen(QColor(0x1E, 0x24, 0x30), 2));
    p.drawLine(size / 2, 2, size / 2, size - 3);
    return QIcon(pix);
}

/// The palette's list of one category: its buttons with their labels, dragged onto the bar.
class PaletteList : public QListWidget {
public:
    PaletteList(int iconSize, QWidget* parent) : QListWidget(parent) {
        setViewMode(QListView::IconMode);
        setMovement(QListView::Static);
        setResizeMode(QListView::Adjust);
        setWrapping(true);
        setWordWrap(true);
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setSelectionMode(QAbstractItemView::SingleSelection);
        setIconSize(QSize(iconSize, iconSize));
        setGridSize(QSize(std::max(78, iconSize + 40), iconSize + 38));
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        viewport()->setAutoFillBackground(false);
    }
    void fit() {  // as tall as its rows
        const int columns = std::max(1, viewport()->width() / gridSize().width());
        const int rows = std::max(1, int(std::ceil(double(count()) / columns)));
        setFixedHeight(rows * gridSize().height() + 6);
    }
protected:
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        auto* data = new QMimeData;
        if (!items.isEmpty()) data->setData(kButtonMime, items.front()->data(Qt::UserRole).toString().toUtf8());
        return data;
    }
    QStringList mimeTypes() const override { return {kButtonMime}; }
    void resizeEvent(QResizeEvent* e) override {
        QListWidget::resizeEvent(e);
        fit();
    }
};

}  // namespace

ToolTabs::ToolTabs(QWidget* parent) : QWidget(parent) {
    setObjectName("ToolTabs");
    setAcceptDrops(true);
    myFont = QApplication::font();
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
    myPinnedMark = new QWidget(myPinned);
    myPinnedMark->setStyleSheet("background: #2f6fd6");
    myPinnedMark->hide();
    layout->addWidget(myRow);
    myArea = new QWidget;
    myArea->setAcceptDrops(true);
    myAreaScroll = new QScrollArea;  // (one row always: no layout jumping from one row to two)
    myAreaScroll->setFrameShape(QFrame::NoFrame);
    myAreaScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    myAreaScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    myAreaScroll->setWidgetResizable(false);
    myAreaScroll->setWidget(myArea);
    myAreaScroll->viewport()->installEventFilter(this);
    layout->addWidget(myAreaScroll, 1);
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
    connect(this, &ToolTabs::changed, this, &ToolTabs::markUnused);  // (the palette open: kept up to date)
    connect(myBar, &QTabBar::currentChanged, this, [this] {
        if (myRebuilding) return;
        buildPieces();
        emit changed();
    });
    connect(myBar, &QTabBar::customContextMenuRequested, this, [this](const QPoint& at) {
        const int index = myBar->tabAt(at);
        QMenu menu;
        menu.addAction("Edit buttons...", this, [this] { showPalette(); });
        menu.addSeparator();
        menu.addAction("New tab", this, [this] { emit newTabAsked(); });
        if (index >= 0) {
            menu.addAction("Rename", this, [this, index] { emit renameAsked(index); });
            QAction* remove = menu.addAction("Delete (its buttons too)", this, [this, index] { removeTab(index); });
            remove->setEnabled(myTabs.size() > 1);
        }
        menu.exec(myBar->mapToGlobal(at));
    });
}

void ToolTabs::setCatalog(const std::vector<Category>& categories, std::function<QString(QAction*)> idOf) {
    myCatalog = categories;
    myIdOf = std::move(idOf);
    myActions.clear();
    for (const Category& c : myCatalog)
        for (QAction* a : c.actions)
            if (a && !a->isSeparator()) myActions.emplace(myIdOf(a), a);
}

QAction* ToolTabs::actionOf(const QString& id) const {
    const auto it = myActions.find(id);
    return it == myActions.end() ? nullptr : it->second;
}

void ToolTabs::setPinned(const QStringList& items) {
    myPinnedItems.clear();
    for (const QString& id : items)  // (buttons that no longer exist: dropped)
        if (id == kSeparator || myActions.count(id)) myPinnedItems << id;
    buildPinned();
}

void ToolTabs::buildPinned() {
    auto* row = static_cast<QHBoxLayout*>(myPinned->layout());
    while (QLayoutItem* item = row->takeAt(0)) {
        if (QWidget* w = item->widget()) w->deleteLater();
        delete item;
    }
    for (int i = 0; i < myPinnedItems.size(); ++i) {
        QWidget* w = nullptr;
        if (myPinnedItems[i] == kSeparator) {
            w = new SeparatorMark(myPinned);
        } else {
            auto* button = new QToolButton(myPinned);
            button->setDefaultAction(actionOf(myPinnedItems[i]));
            button->setAutoRaise(true);
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
            button->setIconSize(QSize(myIconSize, myIconSize));
            w = button;
        }
        w->setProperty("pinnedItem", i);
        w->installEventFilter(this);
        row->addWidget(w);
        w->show();  // (made after the window was shown)
    }
    if (myPinnedItems.isEmpty()) row->addSpacing(40);  // (somewhere to drop the first one)
    row->activate();
    myPinned->adjustSize();
    placeRow();
    updateGeometry();
}

QStringList* ToolTabs::itemsOf(int tab) {
    if (tab == kPinnedTab) return &myPinnedItems;
    return tab >= 0 && tab < int(myTabs.size()) ? &myTabs[size_t(tab)].items : nullptr;
}

void ToolTabs::refresh(int tab) {
    rebuild();
    if (tab != kPinnedTab) myBar->setCurrentIndex(tab);
    buildPieces();
    buildPinned();
    emit changed();
}

bool ToolTabs::overPinned(const QPoint& pos) const {
    return myPinnedScroll->geometry().contains(myRow->mapFrom(this, pos));
}

int ToolTabs::pinnedIndexAt(const QPoint& p) const {
    for (QWidget* w : myPinned->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
        const QVariant index = w->property("pinnedItem");
        if (!index.isValid() || w->isHidden()) continue;
        if (p.x() < w->geometry().center().x()) return index.toInt();
    }
    return int(myPinnedItems.size());
}

void ToolTabs::setButtonLook(Qt::ToolButtonStyle style, const QFont& font, int iconSize) {
    myStyle = style;
    myFont = font;
    myIconSize = iconSize;
    buildPieces();
    buildPinned();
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
    for (Tab& t : myTabs) {  // buttons that no longer exist: dropped
        QStringList kept;
        for (const QString& id : t.items)
            if (id == kSeparator || myActions.count(id)) kept << id;
        t.items = kept;
    }
    rebuild();
    myBar->setCurrentIndex(std::clamp(current, 0, int(myTabs.size()) - 1));
    buildPieces();
}

int ToolTabs::currentTab() const {
    return myBar->currentIndex();
}

QIcon ToolTabs::iconOf(const Tab& tab) const {
    for (const QString& id : tab.items)
        if (QAction* a = actionOf(id); a && !a->icon().isNull()) return a->icon();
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

void ToolTabs::buildPieces() {
    for (Piece& p : myPieces) p.widget->deleteLater();
    myPieces.clear();
    const int tab = myBar->currentIndex();
    if (tab >= 0 && tab < int(myTabs.size())) {
        const QStringList& items = myTabs[size_t(tab)].items;
        for (int i = 0; i < items.size(); ++i) {
            Piece piece;
            piece.first = piece.last = i;
            if (items[i] == kSeparator) {
                piece.separator = true;
                piece.widget = new SeparatorMark(myArea);
            } else {
                auto* button = new QToolButton(myArea);
                button->setDefaultAction(actionOf(items[i]));
                button->setAutoRaise(true);
                button->setToolButtonStyle(myStyle);
                button->setIconSize(QSize(myIconSize, myIconSize));
                button->setFont(myFont);
                piece.widget = button;
            }
            piece.widget->setProperty("toolItem", i);
            piece.widget->installEventFilter(this);
            piece.widget->show();
            myPieces.push_back(piece);
        }
    }
    layoutPieces();
}

int ToolTabs::rowsHeight(int width, bool place) const {
    // One row (scrolled sideways when longer than the window), as tall in every tab: the height of a button with
    // its label.
    (void)width;
    int x = 0, y = 0, rowHeight = 0;
    {
        QToolButton probe;
        probe.setToolButtonStyle(myStyle);
        probe.setIconSize(QSize(myIconSize, myIconSize));
        probe.setFont(myFont);
        probe.setIcon(QIcon(QPixmap(myIconSize, myIconSize)));
        probe.setText("Xy");
        probe.setAutoRaise(true);
        rowHeight = probe.sizeHint().height();
    }
    int lastHeight = myIconSize + 8;
    auto put = [&](const Piece& p) {
        QSize s = p.widget->sizeHint();
        if (p.separator) s.setHeight(rowHeight);  // (as tall as the row)
        else lastHeight = s.height();
        if (place) p.widget->setGeometry(x, y + (rowHeight - s.height()) / 2, s.width(), s.height());
        x += s.width();
        rowHeight = std::max(rowHeight, s.height());
    };
    size_t i = 0;
    while (i < myPieces.size()) {
        if (myPieces[i].separator) {
            if (x > 0) put(myPieces[i]);  // (never at the start of a row)
            else if (place) myPieces[i].widget->setGeometry(-100, -100, 1, 1);
            ++i;
            continue;
        }
        put(myPieces[i]);
        ++i;
    }
    if (place) myArea->resize(std::max(x + 40, myAreaScroll->viewport()->width()), rowHeight);  // (room to drop at the end)
    return y + rowHeight;
}

void ToolTabs::layoutPieces() {
    rowsHeight(width(), true);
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
    rowsHeight(width(), true);
    if (height() != heightForWidth(width())) updateGeometry();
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
    myTabs.erase(myTabs.begin() + index);
    rebuild();
    buildPieces();
    emit changed();
}

void ToolTabs::insertItem(int tab, int position, const QString& id) {
    QStringList* items = itemsOf(tab);
    if (!items || (id != kSeparator && !actionOf(id))) return;
    if (position < 0 || position > items->size()) position = int(items->size());
    items->insert(position, id);
    refresh(tab);
}

void ToolTabs::moveItem(int fromTab, int fromIndex, int toTab, int toIndex) {
    QStringList* from = itemsOf(fromTab);
    QStringList* to = itemsOf(toTab);
    if (!from || !to || fromIndex < 0 || fromIndex >= from->size()) return;
    const QString id = from->takeAt(fromIndex);
    if (fromTab == toTab && toIndex > fromIndex) --toIndex;
    if (toIndex < 0 || toIndex > to->size()) toIndex = int(to->size());
    to->insert(toIndex, id);
    refresh(toTab);
}

void ToolTabs::removeItem(int tab, int index) {
    QStringList* items = itemsOf(tab);
    if (!items || index < 0 || index >= items->size()) return;
    items->removeAt(index);
    refresh(tab == kPinnedTab ? kPinnedTab : myBar->currentIndex());
}

int ToolTabs::itemAt(const QPoint& p, bool* onItem) const {
    // The first piece whose middle comes after the point (row by row).
    if (onItem) *onItem = false;
    for (const Piece& piece : myPieces) {
        const QRect r = piece.widget->geometry();
        if (r.x() < 0) continue;
        if (onItem && r.contains(p)) *onItem = true;
        if (p.y() < r.top()) return piece.first;
        if (p.y() <= r.bottom() && p.x() < r.center().x()) return piece.first;
    }
    const int tab = myBar->currentIndex();
    return tab >= 0 && tab < int(myTabs.size()) ? int(myTabs[size_t(tab)].items.size()) : 0;
}

void ToolTabs::startItemDrag(int tab, int index, QWidget* source) {
    auto* drag = new QDrag(this);
    auto* data = new QMimeData;
    data->setData(kMoveMime, QString("%1 %2").arg(tab).arg(index).toUtf8());
    drag->setMimeData(data);
    drag->setPixmap(source->grab());
    drag->setHotSpot(QPoint(source->width() / 2, source->height() / 2));
    if (auto* button = qobject_cast<QToolButton*>(source)) button->setDown(false);
    drag->exec(Qt::MoveAction);
}

void ToolTabs::contextMenuEvent(QContextMenuEvent* event) {
    QMenu menu;
    const int target = overPinned(event->pos()) ? kPinnedTab : -1;
    menu.addAction("Edit buttons...", this, [this, target] { showPalette(target); });
    menu.exec(event->globalPos());
}

bool ToolTabs::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Wheel && ((myPinnedScroll && watched == myPinnedScroll->viewport()) ||
                                           (myAreaScroll && watched == myAreaScroll->viewport()))) {
        // (the pinned groups, the tab's buttons: scrolled sideways)
        QScrollBar* bar = static_cast<QScrollArea*>(static_cast<QWidget*>(watched)->parentWidget())->horizontalScrollBar();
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
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {  // a button held over a tab
            auto* e = static_cast<QDragMoveEvent*>(event);
            if (!ours(e->mimeData())) return false;
            const int index = myBar->tabAt(e->position().toPoint());
            if (index >= 0 && index != myBar->currentIndex()) myBar->setCurrentIndex(index);
            e->acceptProposedAction();
            return true;
        }
        if (event->type() == QEvent::Drop) {  // dropped on a tab: at its end
            auto* e = static_cast<QDropEvent*>(event);
            if (!ours(e->mimeData())) return false;
            const int index = myBar->tabAt(e->position().toPoint());
            const int tab = index >= 0 ? index : myBar->currentIndex();
            if (e->mimeData()->hasFormat(kMoveMime)) {
                const QStringList from = QString::fromUtf8(e->mimeData()->data(kMoveMime)).split(' ');
                if (from.size() == 2) moveItem(from[0].toInt(), from[1].toInt(), tab, -1);
                e->acceptProposedAction();
            } else {  // (a copy: the palette keeps it)
                insertItem(tab, -1, QString::fromUtf8(e->mimeData()->data(kButtonMime)));
                e->setDropAction(Qt::CopyAction);
                e->accept();
            }
            return true;
        }
        return QWidget::eventFilter(watched, event);
    }
    // A button or a separator of the bar or of the pinned row: dragged (moved), right click (its menu).
    auto* w = qobject_cast<QWidget*>(watched);
    const bool onArea = w && w->parentWidget() == myArea && w->property("toolItem").isValid();
    const bool onPinned = w && w->parentWidget() == myPinned && w->property("pinnedItem").isValid();
    if (onArea || onPinned) {
        const int index = w->property(onArea ? "toolItem" : "pinnedItem").toInt();
        const int tab = onArea ? myBar->currentIndex() : kPinnedTab;
        switch (event->type()) {
            case QEvent::MouseButtonPress: {
                auto* e = static_cast<QMouseEvent*>(event);
                if (e->button() == Qt::LeftButton) {
                    myPressPos = e->globalPosition().toPoint();
                    myPressed = w;
                    myPressedItem = index;
                }
                break;
            }
            case QEvent::MouseMove: {
                auto* e = static_cast<QMouseEvent*>(event);
                if (myPressed == w && (e->buttons() & Qt::LeftButton) &&
                    (e->globalPosition().toPoint() - myPressPos).manhattanLength() >= QApplication::startDragDistance()) {
                    myPressed = nullptr;
                    startItemDrag(tab, myPressedItem, w);
                    return true;
                }
                break;
            }
            case QEvent::MouseButtonRelease:
                myPressed = nullptr;
                break;
            case QEvent::ContextMenu: {
                auto* e = static_cast<QContextMenuEvent*>(event);
                const QStringList* items = itemsOf(tab);
                const QString id = items && index < items->size() ? (*items)[index] : QString();
                QMenu menu;
                menu.addAction("Edit buttons...", this, [this, onPinned] { showPalette(onPinned ? kPinnedTab : -1); });
                menu.addAction("Remove", this, [this, tab, index] { removeItem(tab, index); });
                if (id != kSeparator && !id.isEmpty()) {
                    if (onArea) menu.addAction("Rename", this, [this, id] { emit labelAsked(id); });  // (pinned: icons only)
                    menu.addAction("Shortcut", this, [this, id] { emit shortcutAsked(id); });
                }
                menu.exec(e->globalPos());
                return true;
            }
            default:
                break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ToolTabs::dragEnterEvent(QDragEnterEvent* event) {
    if (ours(event->mimeData())) event->acceptProposedAction();
}

void ToolTabs::dragMoveEvent(QDragMoveEvent* event) {
    if (!ours(event->mimeData())) return;
    event->acceptProposedAction();
    if (overPinned(event->position().toPoint())) {  // the pinned row: a blue bar where it would go
        myDropMark->hide();
        const QPoint p = myPinned->mapFrom(this, event->position().toPoint());
        const int index = pinnedIndexAt(p);
        int x = myPinned->width() - 3;
        for (QWidget* w : myPinned->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
            if (w->property("pinnedItem").toInt() == index && w->property("pinnedItem").isValid()) x = std::max(0, w->x() - 2);
        myPinnedMark->setGeometry(x, 2, 3, myPinned->height() - 4);
        myPinnedMark->raise();
        myPinnedMark->show();
        return;
    }
    myPinnedMark->hide();
    // Near an end of the row: it scrolls (to drop beyond what is seen).
    {
        const QPoint v = myAreaScroll->viewport()->mapFrom(this, event->position().toPoint());
        QScrollBar* bar = myAreaScroll->horizontalScrollBar();
        if (v.x() < 30) bar->setValue(bar->value() - 20);
        else if (v.x() > myAreaScroll->viewport()->width() - 30) bar->setValue(bar->value() + 20);
    }
    // Where it would go: a blue bar before that piece.
    const QPoint p = myArea->mapFrom(this, event->position().toPoint());
    const int index = itemAt(p);
    QRect mark(0, 0, 3, myIconSize + 8);
    const Piece* before = nullptr;
    const Piece* last = nullptr;
    for (const Piece& piece : myPieces) {
        if (piece.widget->x() < 0) continue;
        if (!before && piece.first >= index) before = &piece;
        last = &piece;
    }
    if (before) mark = QRect(before->widget->x() - 2, before->widget->y(), 3, before->widget->height());
    else if (last) mark = QRect(last->widget->geometry().right(), last->widget->y(), 3, last->widget->height());
    myDropMark->setGeometry(mark);
    myDropMark->raise();
    myDropMark->show();
}

void ToolTabs::dragLeaveEvent(QDragLeaveEvent*) {
    myDropMark->hide();
    myPinnedMark->hide();
}

void ToolTabs::dropEvent(QDropEvent* event) {
    myDropMark->hide();
    myPinnedMark->hide();
    if (!ours(event->mimeData())) return;
    const QPoint pos = event->position().toPoint();
    const bool pinned = overPinned(pos);
    const int index = pinned ? pinnedIndexAt(myPinned->mapFrom(this, pos)) : itemAt(myArea->mapFrom(this, pos));
    const int tab = pinned ? kPinnedTab : myBar->currentIndex();
    if (event->mimeData()->hasFormat(kMoveMime)) {
        const QStringList from = QString::fromUtf8(event->mimeData()->data(kMoveMime)).split(' ');
        if (from.size() == 2) moveItem(from[0].toInt(), from[1].toInt(), tab, index);
        event->acceptProposedAction();
    } else {  // (a copy: the palette keeps it)
        insertItem(tab, index, QString::fromUtf8(event->mimeData()->data(kButtonMime)));
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void ToolTabs::showPalette(int target) {
    myPaletteTarget = target;
    if (myPalette) {
        myPalette->setWindowTitle(target == kPinnedTab ? "Buttons: pinned row" : "Buttons");
        myPalette->raise();
        myPalette->activateWindow();
        return;
    }
    auto* dialog = new QDialog(window());
    myPalette = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(target == kPinnedTab ? "Buttons: pinned row" : "Buttons");
    auto* layout = new QVBoxLayout(dialog);
    layout->addWidget(new QLabel("Drag buttons onto the bar (onto a tab: it opens) or onto the row right of the tabs. "
                                 "There: drag to move, right click to remove."));
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget;
    auto* column = new QVBoxLayout(content);
    std::vector<Category> sections = myCatalog;
    sections.insert(sections.begin(), Category{"Layout", {}});
    for (const Category& c : sections) {
        auto* title = new QLabel("<b>" + c.name.toHtmlEscaped() + "</b>");
        column->addWidget(title);
        auto* list = new PaletteList(myIconSize, content);
        if (c.name == "Layout" && c.actions.empty()) {
            auto* item = new QListWidgetItem(separatorIcon(myIconSize), "Separator");
            item->setData(Qt::UserRole, QString(kSeparator));
            list->addItem(item);
        }
        for (QAction* a : c.actions) {
            if (!a || a->isSeparator()) continue;
            QString label = a->iconText();
            if (label.isEmpty()) label = a->text();
            label.remove('&');
            auto* item = new QListWidgetItem(a->icon(), label);
            item->setData(Qt::UserRole, myIdOf(a));
            QString tip = a->text();
            tip.remove('&');
            item->setToolTip(tip);
            item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
            list->addItem(item);
        }
        // A double click: at the end of the bar the palette was opened from (the pinned row or the open tab).
        connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
            insertItem(myPaletteTarget == kPinnedTab ? kPinnedTab : myBar->currentIndex(), -1,
                       item->data(Qt::UserRole).toString());
        });
        column->addWidget(list);
    }
    column->addStretch();
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);
    dialog->resize(720, 620);
    markUnused();
    dialog->show();
}

void ToolTabs::markUnused() {
    if (!myPalette) return;
    QSet<QString> used;
    for (const Tab& t : myTabs)
        for (const QString& id : t.items) used.insert(id);
    for (const QString& id : myPinnedItems) used.insert(id);
    for (QListWidget* list : myPalette->findChildren<QListWidget*>())
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem* item = list->item(i);
            const QString id = item->data(Qt::UserRole).toString();
            const bool unused = id != kSeparator && !used.contains(id);
            item->setBackground(unused ? QBrush(QColor(128, 128, 128, 70)) : QBrush());
            QString tip = item->toolTip();
            tip.remove(" (unused)");
            item->setToolTip(unused ? tip + " (unused)" : tip);
        }
}
