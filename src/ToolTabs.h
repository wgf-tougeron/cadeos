// Toolbar tabs: the main toolbars ("groups") laid out in tabs (an icon and a label each, the wheel goes from one to
// the next), wrapping onto more rows when the window is narrow. Groups are moved by drag and drop (their grip: within a
// tab, or onto another tab, which opens when hovered); tabs made, renamed, deleted by a right click. Our own widget:
// the toolbars are no longer QMainWindow's (nothing floats, nothing hides behind a "»").
#pragma once

#include <QIcon>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <map>
#include <vector>

class QTabBar;
class QToolBar;
class QVBoxLayout;

class ToolTabs : public QWidget {
    Q_OBJECT
public:
    struct Tab {
        QString name;
        QStringList groups;  // the toolbars' object names, in order
    };
    explicit ToolTabs(QWidget* parent = nullptr);
    /// The groups (taken from the main window: reparented here) and the tabs (unknown groups: into the first tab).
    void setGroups(const std::vector<QToolBar*>& groups);
    void setTabs(const std::vector<Tab>& tabs, int current);
    /// Groups always shown (icons only) on the tabs' row, on its right; the row shared half and half when narrow,
    /// each part scrolled with the wheel (no scroll bar).
    void setPinned(const std::vector<QToolBar*>& groups);
    const std::vector<Tab>& tabs() const { return myTabs; }
    int currentTab() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    /// A tab's icon: its first group's first button's.
    QIcon iconOf(const Tab& tab) const;
    void addTab(const QString& name);
    void renameTab(int index, const QString& name);
    void removeTab(int index);
    void moveGroup(const QString& group, int tab, int position);  // position -1: at the end
signals:
    void changed();  // the tabs or their groups (to save)
    void renameAsked(int index);
    void newTabAsked();
protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
private:
    QWidget* frameOf(const QString& group) const;
    void rebuild();        // the tab bar and the current tab's groups
    void layoutGroups();   // the current tab's groups placed in rows
    int rowsHeight(int width, bool place) const;
    int dropIndex(const QPoint& at) const;  // where a group dropped at that point goes in the current tab
    void placeRow();  // the tab bar and the pinned groups on the row
    QTabBar* myBar = nullptr;
    QWidget* myRow = nullptr;
    class QScrollArea* myTabScroll = nullptr;
    class QScrollArea* myPinnedScroll = nullptr;
    QWidget* myPinned = nullptr;
    QWidget* myArea = nullptr;  // the groups' place
    std::vector<Tab> myTabs;
    std::map<QString, QWidget*> myFrames;  // group name -> its frame (grip + toolbar)
    std::map<QString, QToolBar*> myGroups;
    QWidget* myDropMark = nullptr;
    bool myRebuilding = false;
};
