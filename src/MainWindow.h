#pragma once

#include "Model.h"

#include <QJsonObject>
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
    /// devStudyPath: development mode. When not empty, the session is saved to
    /// this file on close (without asking) and restored from it on startup.
    explicit MainWindow(const QString& devStudyPath = QString());

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    // UI construction
    void createSidePanel();
    void createActions();

    // Collections and objects
    QTreeWidgetItem* addCollection(const QString& name);
    QTreeWidgetItem* newCollection();
    QTreeWidgetItem* targetCollection();
    QTreeWidgetItem* insertPart(std::unique_ptr<Part> part, QTreeWidgetItem* collection);
    void addPart(std::unique_ptr<Part> part);
    void addPrimitive(PrimKind kind);
    void deleteSelection();
    void rebuild(Part* part);
    void recolor(Part* part);
    void updateVisibility();
    void clearScene();
    std::vector<Part*> selectedParts() const;

    // Display modes
    void setDisplayMode(DisplayMode mode);
    void updateDisplayActions();

    // Study files
    void newStudy();
    void openStudy();
    bool saveStudy();
    bool saveStudyAs();
    bool saveStudyTo(const QString& path);
    bool maybeSave();  // asks to save unsaved changes; false if the user cancels
    bool writeStudy(const QString& path, const QJsonObject& extraAppData, QString* error);
    bool readStudy(const QString& path, QJsonObject* appData, QString* error);
    void setModified(bool modified);
    void updateTitle();

    // Import / export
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
    std::map<DisplayMode, QAction*> myDisplayActions;

    std::vector<std::unique_ptr<Part>> myParts;
    std::map<PrimKind, int> myCounters;  // to name Box_1, Box_2...
    int myCollectionCounter = 0;
    bool mySyncing = false;  // prevents selection sync loops
    bool myLoading = false;  // true while a study is being loaded

    QString myStudyPath;  // file of the current study, empty if never saved
    bool myModified = false;
    QString myDevStudyPath;
};
