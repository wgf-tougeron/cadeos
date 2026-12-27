// Toolbar tabs: tabs (an icon and a label each, the wheel goes from one to the next) holding the buttons the user put
// there, in any order, with separators, duplicates allowed (no fixed groups). Buttons come from a palette (Edit, a
// right click on the bar: every button, by category, dragged onto the bar); on the bar they are moved by drag and drop
// (onto another tab: it opens when hovered) and removed, renamed or given a shortcut by a right click. The runs of
// buttons are on one row, scrolled sideways. The pinned row (right of the tabs, icons only, always shown) is edited the
// same way. Our own widget, not QMainWindow's toolbars.
#pragma once

#include <QFont>
#include <QIcon>
#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <map>
#include <vector>

class QAction;
class QDialog;
class QTabBar;
class QToolBar;
class QVBoxLayout;

class ToolTabs : public QWidget {
    Q_OBJECT
public:
    static constexpr const char* kSeparator = "|";
    static constexpr int kPinnedTab = -2;  // the pinned row, where a tab index is expected
    struct Tab {
        QString name;
        QStringList items;  // action ids, kSeparator for a separator
    };
    struct Category {  // a part of the palette
        QString name;
        std::vector<QAction*> actions;
    };
    explicit ToolTabs(QWidget* parent = nullptr);
    /// Every button there can be, by category, and each one's id (saved in the tabs).
    void setCatalog(const std::vector<Category>& categories, std::function<QString(QAction*)> idOf);
    void setTabs(const std::vector<Tab>& tabs, int current);
    /// Buttons always shown (icons only) on the tabs' row, on its right; the row shared half and half when narrow,
    /// each part scrolled with the wheel (no scroll bar).
    void setPinned(const QStringList& items);
    const QStringList& pinned() const { return myPinnedItems; }
    /// How the buttons look (the preferences: labels under / beside / none, their font, the icon size).
    void setButtonLook(Qt::ToolButtonStyle style, const QFont& font, int iconSize);
    const std::vector<Tab>& tabs() const { return myTabs; }
    int currentTab() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QIcon iconOf(const Tab& tab) const;  // its first button's
    void addTab(const QString& name);
    void renameTab(int index, const QString& name);
    void removeTab(int index);
    void showPalette(int target = -1);  // the window of every button; a double click adds to target (-1: the open tab)
    QAction* actionOf(const QString& id) const;
signals:
    void changed();  // the tabs or their buttons (to save)
    void renameAsked(int index);
    void newTabAsked();
    void labelAsked(const QString& id);     // Rename on a button: its line in the labels' table
    void shortcutAsked(const QString& id);  // Shortcut on a button: its line in the shortcuts' table
protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
private:
    struct Piece {  // a widget of the current tab: a run of buttons (a toolbar) or a separator
        QWidget* widget = nullptr;
        int first = 0, last = -1;  // the items it shows (a separator: first == last, its index)
        bool separator = false;
    };
    void rebuild();        // the tab bar
    void buildPieces();    // the current tab's runs and separators
    void buildPinned();    // the pinned row's buttons
    QStringList* itemsOf(int tab);  // a tab's items, or the pinned row's (kPinnedTab); null if none
    void refresh(int tab);  // everything built again, that tab shown (kPinnedTab: the current one kept)
    int pinnedIndexAt(const QPoint& pinnedPos) const;
    bool overPinned(const QPoint& pos) const;  // (this widget's coordinates)
    void layoutPieces();
    int rowsHeight(int width, bool place) const;
    int itemAt(const QPoint& areaPos, bool* onItem = nullptr) const;  // where something dropped there goes
    void insertItem(int tab, int position, const QString& id);
    void moveItem(int fromTab, int fromIndex, int toTab, int toIndex);
    void removeItem(int tab, int index);
    void placeRow();
    void startItemDrag(int tab, int index, QWidget* source);
    void markUnused();  // the palette's buttons on no tab: on a light gray
    QTabBar* myBar = nullptr;
    QWidget* myRow = nullptr;
    class QScrollArea* myTabScroll = nullptr;
    class QScrollArea* myPinnedScroll = nullptr;
    QWidget* myPinned = nullptr;
    QStringList myPinnedItems;
    QWidget* myPinnedMark = nullptr;  // where a button dropped on the pinned row goes
    QWidget* myArea = nullptr;  // the buttons' place: one row, scrolled sideways with the wheel (no scroll bar)
    class QScrollArea* myAreaScroll = nullptr;
    std::vector<Tab> myTabs;
    std::vector<Category> myCatalog;
    std::function<QString(QAction*)> myIdOf;
    std::map<QString, QAction*> myActions;  // id -> action
    std::vector<Piece> myPieces;
    QWidget* myDropMark = nullptr;
    bool myRebuilding = false;
    Qt::ToolButtonStyle myStyle = Qt::ToolButtonIconOnly;
    QFont myFont;
    int myIconSize = 24;
    QPoint myPressPos;
    QPointer<QWidget> myPressed;  // a button pressed (a drag may start from it)
    int myPressedItem = -1;
    QPointer<QDialog> myPalette;
    int myPaletteTarget = -1;  // where a double click in the palette adds (kPinnedTab: the pinned row)
};
