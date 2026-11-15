#pragma once

#include "Model.h"

#include <QMainWindow>
#include <map>
#include <memory>
#include <vector>

class QDockWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;
class QWidget;
class Viewer;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();

private:
    // UI construction
    void createSidePanel();
    void createActions();

    // Collections and objects
    QTreeWidgetItem* addCollection(const QString& name);
    QTreeWidgetItem* newCollection();
    QTreeWidgetItem* targetCollection();
    void addPart(std::unique_ptr<Part> part);
    void addPrimitive(PrimKind kind);
    void deleteSelection();
    void rebuild(Part* part);
    void updateVisibility();

    // File
    void importBrep();
    void exportBrep();

    // Help
    void showMouseControls();
    void showAbout();

    // Tree <-> 3D view selection sync
    void onTreeSelectionChanged();
    void onViewerSelectionChanged();
    void onItemChanged(QTreeWidgetItem* item, int column);

    // Properties panel
    void refreshProperties();

    static Part* partOf(QTreeWidgetItem* item);
    static bool isCollection(QTreeWidgetItem* item);
    QTreeWidgetItem* itemOf(const Handle(AIS_InteractiveObject)& obj) const;

    Viewer* myViewer = nullptr;
    QTreeWidget* myTree = nullptr;
    QDockWidget* myDock = nullptr;
    QWidget* myProps = nullptr;
    QVBoxLayout* myPropsLayout = nullptr;

    std::vector<std::unique_ptr<Part>> myParts;
    std::map<PrimKind, int> myCounters;  // to name Box_1, Box_2...
    int myCollectionCounter = 0;
    bool mySyncing = false;  // prevents selection sync loops
};
