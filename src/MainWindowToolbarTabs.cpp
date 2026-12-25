// Toolbar tabs: pages of the main toolbars, chosen by tabs in the menu bar's right corner. The toolbars stay Qt's own
// (dragged, rows added as ever); a tab shows its toolbars and hides the others. A toolbar dragged onto a tab and held
// there half a second switches to that tab and goes with it.

#include "MainWindow.h"

#include <QInputDialog>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QSettings>
#include <QStatusBar>

namespace {
std::unique_ptr<QSettings> openSettings() {  // (the same file as MainWindow.cpp's preferences)
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, "cadeos", "cadeos");
}
}  // namespace

std::vector<QToolBar*> MainWindow::mainToolbars() const {
    std::vector<QToolBar*> bars;
    for (QToolBar* b : findChildren<QToolBar*>())
        if (b->parentWidget() == this && b != mySketchBar && !b->objectName().isEmpty()) bars.push_back(b);
    return bars;
}

void MainWindow::setupToolbarTabs() {
    if (!myBarTabs) {
        myBarTabs = new QTabBar;
        myBarTabs->setObjectName("ToolbarTabs");
        myBarTabs->setExpanding(false);
        myBarTabs->setDrawBase(false);
        myBarTabs->setDocumentMode(true);
        myBarTabs->setContextMenuPolicy(Qt::CustomContextMenu);
        menuBar()->setCornerWidget(myBarTabs, Qt::TopRightCorner);
        connect(myBarTabs, &QTabBar::currentChanged, this, [this] {
            if (myBarTabsLoading) return;
            applyToolbarPage();
            saveToolbarTabs();
        });
        connect(myBarTabs, &QTabBar::customContextMenuRequested, this, [this](const QPoint& at) {
            const int index = myBarTabs->tabAt(at);
            QMenu menu;
            menu.addAction("New tab", this, [this] { addToolbarTab(); });
            if (index >= 0) {
                menu.addAction("Rename", this, [this, index] { renameToolbarTab(index); });
                menu.addAction("Delete", this, [this, index] { removeToolbarTab(index); });
            }
            menu.exec(myBarTabs->mapToGlobal(at));
        });
        myBarTabHover = new QTimer(this);
        myBarTabHover->setSingleShot(true);
        myBarTabHover->setInterval(500);
        connect(myBarTabHover, &QTimer::timeout, this, [this] {  // a toolbar held over a tab: it goes there
            if (!myDraggedBar || myBarTabHoverIndex < 0 || myBarTabHoverIndex >= int(myBarPages.size())) return;
            for (BarPage& page : myBarPages) page.bars.removeAll(myDraggedBar->objectName());
            myBarPages[size_t(myBarTabHoverIndex)].bars << myDraggedBar->objectName();
            myBarTabs->setCurrentIndex(myBarTabHoverIndex);  // (the dragged one stays shown: applyToolbarPage)
        });
    }
    // The pages saved: names and their toolbars.
    const auto s = openSettings();
    const QStringList names = s->value("toolbarTabs/names").toStringList();
    myBarPages.clear();
    for (int i = 0; i < names.size(); ++i)
        myBarPages.push_back(BarPage{names[i], s->value(QString("toolbarTabs/page%1").arg(i)).toStringList()});
    myBarTabsLoading = true;
    while (myBarTabs->count() > 0) myBarTabs->removeTab(0);
    for (const BarPage& page : myBarPages) myBarTabs->addTab(page.name);
    myBarTabs->setCurrentIndex(std::clamp(s->value("toolbarTabs/current", 0).toInt(), 0, std::max(0, myBarTabs->count() - 1)));
    myBarTabsLoading = false;
    myBarTabs->setVisible(!myBarPages.empty());
    // Once the window is up (its toolbars all made and shown): the tab's toolbars only; their drags watched.
    QTimer::singleShot(0, this, [this] {
        for (QToolBar* b : mainToolbars()) {
            b->removeEventFilter(this);
            b->installEventFilter(this);
        }
        applyToolbarPage();
    });
}

void MainWindow::applyToolbarPage() {
    if (myBarPages.empty() || mySketching) return;
    const int current = myBarTabs->currentIndex();
    for (QToolBar* b : mainToolbars()) {
        int page = -1;
        for (size_t i = 0; i < myBarPages.size() && page < 0; ++i)
            if (myBarPages[i].bars.contains(b->objectName())) page = int(i);
        if (page < 0) {  // (a toolbar of no tab: the first one's)
            myBarPages.front().bars << b->objectName();
            page = 0;
        }
        const bool shown = page == current || b == myDraggedBar;
        if (b->isVisible() != shown) b->setVisible(shown);
    }
}

void MainWindow::saveToolbarTabs() {
    if (!myBarTabs) return;
    const auto s = openSettings();
    QStringList names;
    for (const BarPage& page : myBarPages) names << page.name;
    s->setValue("toolbarTabs/names", names);
    for (int i = 0; i < 64; ++i) s->remove(QString("toolbarTabs/page%1").arg(i));
    for (size_t i = 0; i < myBarPages.size(); ++i) s->setValue(QString("toolbarTabs/page%1").arg(i), myBarPages[i].bars);
    s->setValue("toolbarTabs/current", myBarTabs->currentIndex());
}

void MainWindow::addToolbarTab() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New tab", "Name", QLineEdit::Normal,
                                               QString("Tab %1").arg(std::max<size_t>(myBarPages.size(), 1) + 1), &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) return;
    if (myBarPages.empty()) {  // the first tab: every toolbar shown now in it, the new one empty
        BarPage main{"Main", {}};
        for (QToolBar* b : mainToolbars())
            if (b->isVisible()) main.bars << b->objectName();
        myBarPages.push_back(main);
        myBarTabsLoading = true;
        myBarTabs->addTab(main.name);
        myBarTabsLoading = false;
    }
    myBarPages.push_back(BarPage{name, {}});
    myBarTabsLoading = true;
    myBarTabs->addTab(name);
    myBarTabsLoading = false;
    myBarTabs->show();
    saveToolbarTabs();
    statusBar()->showMessage("Drag a group of buttons by its grip onto a tab and hold it there: it goes to that tab.", 8000);
}

void MainWindow::renameToolbarTab(int index) {
    if (index < 0 || index >= int(myBarPages.size())) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Rename tab", "Name", QLineEdit::Normal, myBarPages[size_t(index)].name, &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    myBarPages[size_t(index)].name = name;
    myBarTabs->setTabText(index, name);
    saveToolbarTabs();
}

void MainWindow::removeToolbarTab(int index) {
    if (index < 0 || index >= int(myBarPages.size())) return;
    const QStringList bars = myBarPages[size_t(index)].bars;
    myBarPages.erase(myBarPages.begin() + index);
    myBarTabsLoading = true;
    myBarTabs->removeTab(index);
    myBarTabsLoading = false;
    if (myBarPages.size() <= 1) {  // one tab left (or none): no tabs, every toolbar shown
        myBarPages.clear();
        myBarTabsLoading = true;
        while (myBarTabs->count() > 0) myBarTabs->removeTab(0);
        myBarTabsLoading = false;
        myBarTabs->hide();
        for (QToolBar* b : mainToolbars()) b->show();
    } else {  // its toolbars go to the tab before it
        myBarPages[size_t(std::max(0, index - 1))].bars << bars;
        applyToolbarPage();
    }
    saveToolbarTabs();
}

bool MainWindow::toolbarTabsEvent(QObject* watched, QEvent* event) {
    auto* bar = qobject_cast<QToolBar*>(watched);
    if (!bar || !myBarTabs || myBarPages.empty()) return false;
    switch (event->type()) {
        case QEvent::MouseButtonPress:
            if (static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) myDraggedBar = bar;  // (its grip)
            break;
        case QEvent::MouseMove:
            if (myDraggedBar == bar && myBarTabs->isVisible()) {
                const int index = myBarTabs->tabAt(myBarTabs->mapFromGlobal(QCursor::pos()));
                if (index >= 0 && index != myBarTabs->currentIndex()) {
                    if (index != myBarTabHoverIndex || !myBarTabHover->isActive()) {
                        myBarTabHoverIndex = index;
                        myBarTabHover->start();
                    }
                } else {
                    myBarTabHover->stop();
                    myBarTabHoverIndex = -1;
                }
            }
            break;
        case QEvent::MouseButtonRelease:
            if (myDraggedBar == bar) {
                myDraggedBar = nullptr;
                myBarTabHover->stop();
                myBarTabHoverIndex = -1;
                saveToolbarTabs();
            }
            break;
        default:
            break;
    }
    return false;
}

QMenu* MainWindow::createPopupMenu() {
    QMenu* menu = QMainWindow::createPopupMenu();  // (the toolbars and panels to show)
    if (menu) {
        menu->addSeparator();
        menu->addAction("New toolbar tab", this, [this] { addToolbarTab(); });
    }
    return menu;
}
