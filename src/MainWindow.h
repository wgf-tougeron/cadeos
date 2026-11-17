#pragma once

#include "Model.h"
#include "ShapeIO.h"

#include <TopAbs_ShapeEnum.hxx>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QSet>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <vector>

class QAction;
class QScrollArea;
class OperationPanel;
class OpPanel;
class QKeyEvent;
class QDockWidget;
class QSplitter;
class QTimer;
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
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // UI construction
    void createSidePanel();
    void createActions();

    // Collections and objects
    QTreeWidgetItem* addCollection(const QString& name, bool visible = true,
                                   bool selectable = true, QTreeWidgetItem* parent = nullptr);
    std::vector<QTreeWidgetItem*> collectionItems() const;  // all, any depth, tree order
    /// All the collections above an item are visible / selectable.
    static bool ancestorsVisible(QTreeWidgetItem* item);
    static bool ancestorsSelectable(QTreeWidgetItem* item);
    static bool ancestorSelected(QTreeWidgetItem* item);  // one of its collections is selected
    void removeCollectionItem(QTreeWidgetItem* collection);  // with all its content
    /// Objects below an item (itself if it is an object), any depth.
    std::vector<Part*> partsBelow(QTreeWidgetItem* item) const;
    static bool isCollectionSelectable(QTreeWidgetItem* collection);
    /// Interactive in the 3D view: selectable itself and in its collection, and
    /// not the object being built by the current operation.
    bool isSelectableInView(const Part* p) const;
    static bool isCollectionVisible(QTreeWidgetItem* collection);
    QTreeWidgetItem* newCollection();
    QTreeWidgetItem* targetCollection() const { return myActiveCollection; }
    void setActiveCollection(QTreeWidgetItem* collection);
    std::vector<QTreeWidgetItem*> partItems() const;
    QTreeWidgetItem* insertPart(std::unique_ptr<Part> part, QTreeWidgetItem* collection);
    QTreeWidgetItem* createPartItem(Part* part, QTreeWidgetItem* collection);
    void addPart(std::unique_ptr<Part> part);
    void addPrimitive(PrimKind kind);
    void createBaseObjects();
    void toggleSelectionVisibility();
    void showOnlySelection();  // Shift+H: the selection is shown, everything else hidden
    void toggleSelectionSelectable();  // C: like H, for the "selectable" check marks
    /// N (physical key): the left mouse button at the cursor, anywhere in the
    /// application (held = button held, Shift+N = Shift+click); typed as a letter
    /// in text fields where letters are typed.
    bool handleClickKey(QEvent* event);
    QPointer<QWidget> myClickTarget;  // widget that got the press, gets the release
    QPointer<QWidget> myLastClickTarget;
    QPoint myLastClickPos;
    QElapsedTimer myLastClickTime;
    void selectableOnlySelection();    // Shift+C: only the selection stays selectable
    void deleteSelection();
    void removePartItem(QTreeWidgetItem* item);  // deletes an object and its tree item
    void groupIntoCollection();                  // New collection (from the selection)
    void compoundToCollection();
    void collectionToCompound();
    void rebuild(Part* part);
    void refreshGeometry(Part* part, const std::function<void()>& change, bool updateView = true);
    void recolor(Part* part);
    void updateVisibility();
    void clearScene();
    std::vector<Part*> selectedParts() const;    // objects selected directly in the tree
    std::vector<Part*> selectedObjects() const;  // ...plus the content of selected collections

    // Window layout (toolbars, panels, size), saved as soon as it changes
    void restoreLayout();
    void showPreferences();
    void setIconSize(int pixels);
    void setIsoLines(int count);  // preference: isolines per direction in wireframe  // all toolbars (preference)
    int myIconSize = 20;
    void saveLayout();
    void scheduleLayoutSave();
    void watchLayoutChanges();

    // Sub-shape selection (vertices, edges, faces, solids of the visible objects)
    struct SubShape {
        Part* part;
        TopoDS_Shape shape;
        QString name;  // e.g. "Box_1:edge_5" (index among the object's edges, from 1)
    };
    void setSubShapeSelectable(TopAbs_ShapeEnum type, bool selectable);
    void setSubShapeTypes(const std::set<TopAbs_ShapeEnum>& types);  // presses the buttons
    void applySelectionModes(Part* part);
    void resyncSelection();
    std::vector<SubShape> selectedSubShapes() const;
    /// Selected sub-shapes and objects in the order they were selected in the
    /// 3D view, then the other selected objects (tree, collections).
    std::vector<SubShape> selectionInOrder() const;

    // Every operation, in an OpPanel (fields, tabs, values): startOp() describes
    // its panel, updateOp() computes its result (a preview, or a transformation
    // of the objects) whenever an input or a value changes.
    enum class Op { Point, Edge, Wire, Face, Shell, Solid, Compound, Block, Filling, Revolution,
                    Extrusion, Translation, Rotation, Duplicate, Scale, Split, Fuse, Common,
                    Cut, RemoveSubShapes, AddSubShapes };
    /// Modify operations (scale, split) change the objects themselves: the new
    /// shape of each, written on OK (the preview shows them meanwhile).
    std::vector<std::pair<Part*, TopoDS_Shape>> myInPlace;
    std::vector<Part*> myInPlaceDeleted;  // objects removed on OK (moved into another one)
    void applyInPlace();
    Part* wholePartOf(const TopoDS_Shape& shape) const;  // the object whose shape it is, if any
    void startOp(Op op);
    void updateOp();
    void updateTransformOp();  // translation / rotation
    OpPanel* myOpPanel = nullptr;
    Op myOp = Op::Point;
    /// Kind of object for a built shape of that type (vertex: point...).
    static PrimKind kindFor(const TopoDS_Shape& shape);
    /// Empties the selection without reacting to it (inputs consumed by a panel).
    void clearSelectionQuietly();
    void clearSelectionNow();

    /// Closes the open operation panel. accept (OK, a click elsewhere, another
    /// operation...): its result is kept / created; otherwise (Cancel, Esc) it
    /// is dropped (a transformation goes back to the start).
    void finishOperation(bool accept = true);
    QWidget* myPanelBox = nullptr;  // the panel with its OK / Cancel buttons
    bool transformInProgress() const;  // the open transformation has moved its objects
    bool operationInProgress() const;  // the open operation has changed something
    void openOperationPanel(OperationPanel* panel, TopAbs_ShapeEnum selectedType);
    TopAbs_ShapeEnum selectedInputType() const;  // type of what is selected (tab choice)

    /// Result of the current operation, previewed in the 3D view (not selectable)
    /// but not in the tree until the operation is accepted.
    std::unique_ptr<Part> myOpResult;
    Handle(AIS_Shape) myHighlightMarker;  // inputs selected in the panel's lists (magenta)
    QString myOpBaseName;  // name prefix of the result (empty: the kind's name)

    /// Removes the preview of the current operation's result, if any.
    void clearOpResult();
    /// Shows (or replaces) the preview of the current operation's result.
    void setOpResult(PrimKind kind, const QString& baseName, const TopoDS_Shape& shape,
                     const QStringList& inputs);
    void setOpResult(std::unique_ptr<Part> part, const QString& baseName);
    /// The previewed result becomes an object of the scene (tree, undo step).
    void commitOpResult();

    std::map<QString, int> myNameCounters;  // names that are not kind names (Block_1...)
    QString nextName(const QString& base) { return QString("%1_%2").arg(base).arg(++myNameCounters[base]); }
    void previewTransform(const gp_Trsf& delta);  // moves the display only (smooth, in block)
    void bakeTransform();                         // writes the result into the objects
    gp_Trsf myTransformDelta;                     // transformation shown by the preview
    void applyPanelSelectionMode();    // selection mode expected by the panel's inputs
    void updateInputMarker();          // the panel's inputs drawn in white
    Handle(AIS_Shape) myInputMarker;
    void onUserSelectionChanged();     // feeds the panel, or ends the operation
    std::set<TopAbs_ShapeEnum> mySubShapeTypesBefore;  // restored when the panel closes

    // Interactive translation (Blender-like "grab"): T, then the mouse moves the
    // selection; X / Y / Z constrain the axis; Return validates, Esc cancels.
    void startGrab();
    void endGrab();
    void updateGrab(const QPoint& pixel, bool snap);
    QPoint cursorPixel() const;
    /// Snapping (Ctrl held during mouse operations): round step adapted to the
    /// zoom, 1, 2 or 5 x 10^n, about kSnapPixels on screen.
    double snapStep() const;
    bool handleGrabEvent(QObject* watched, QEvent* event);
    bool cursorRay(const QPoint& pixel, gp_Pnt& origin, gp_Dir& direction) const;
    bool grabPosition(const QPoint& pixel, gp_Vec& position) const;
    bool myGrabbing = false;
    int myGrabAxis = -1;      // -1: free (camera plane), 0 / 1 / 2: X / Y / Z
    bool myGrabRotation = false;  // R (rotation) rather than T (translation)
    double myGrabAngle = 0;       // R: accumulated screen angle (radians, counterclockwise)
    double myGrabLastAngle = 0;   // R: screen angle of the cursor at the last update
    void startRotateGrab();
    void updateRotateGrab(const QPoint& pixel, bool snap);
    double screenAngle(const QPoint& pixel) const;  // around the center, counterclockwise
    gp_Pnt myGrabCenter;      // center of the selection when the grab started
    QPoint myGrabStartPixel;  // cursor position when the grab started

    // Undo / redo (MainWindowUndo.cpp). Every committed change of the scene is
    // a step; operation sessions (transformation panel, T) are one step.
    struct SceneState {
        struct Entry {
            bool isCollection = false;
            QString name;  // collection name
            bool active = false;
            bool visible = true;  // collection visibility
            bool selectable = true;
            std::vector<Part> parts;      // an object: itself (one part)
            std::vector<Entry> children;  // a collection: its content, any depth
        };
        std::vector<Entry> entries;
    };
    SceneState captureScene() const;
    void restoreScene(const SceneState& state);
    void noteChange();
    void commitUndoStep();
    void beginUndoGroup();
    void endUndoGroup();
    void resetUndo();
    void undo();
    void redo();
    void updateUndoActions();
    SceneState myUndoBase;  // state after the last committed step
    std::vector<SceneState> myUndoSteps, myRedoSteps;
    int myUndoGroup = 0;    // > 0: an operation session is open
    bool myCommitPending = false;
    QString myMergeKey;      // set before a change: consecutive changes with the
    QString myLastMergeKey;  // same key (e.g. one spin box) make a single step
    QAction* myUndoAct = nullptr;
    QAction* myRedoAct = nullptr;
    int myNextPartId = 1;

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
    void importShapes();  // BREP, STEP, IGES (format from the file extension)
    void exportShapes();
    shapeio::AssemblyNode assemblyNode(QTreeWidgetItem* item) const;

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
    QDockWidget* myParamsDock = nullptr;  // properties, or the open operation's panel
    QVBoxLayout* myParamsLayout = nullptr;
    QScrollArea* myPropsScroll = nullptr;
    OperationPanel* myPanel = nullptr;                     // open operation panel (any)
    std::set<Part*> myTinted;  // moved objects shown in the preview color
    void setTinted(Part* part, bool tinted);
    std::vector<std::pair<Part*, gp_Trsf>> myTransformed;  // objects and their placement
                                                           // when the panel was opened
    QAction* myHoverAct = nullptr;
    QTimer* myLayoutTimer = nullptr;
    QTreeWidgetItem* myActiveCollection = nullptr;  // receives new objects; null = tree root

    // Numeric keypad view shortcuts, handled in eventFilter(): Qt on Linux does
    // not match shortcuts that use Qt::KeypadModifier.
    // Keyboard navigation (FPS-like) on the physical W A S D keys, whatever the
    // layout: A / D pan left / right, W / S zoom in / out, Shift: faster.
    bool handleNavigationKey(QEvent* event);
    void navigationTick();
    void updateNavigationShortcuts();  // removes shortcuts on the letters of those keys
    QSet<int> myNavHeld;               // physical keys held down (X11 key codes)
    QTimer* myNavTimer = nullptr;
    QElapsedTimer myNavClock;
    gp_Pnt myNavOrbitCenter;           // computed when an orbit starts
    bool myNavOrbiting = false;
    bool myNavZooming = false;
    bool myNavShowingZone = false;  // rotation zone circle shown by the keyboard orbit
    bool myNavZoomFollowsCursor = false;  // the zoom started with the cursor in the 3D view
    std::map<QAction*, QKeySequence> myOriginalShortcuts;

    struct KeypadView {
        Qt::Key key, keyNoLock;
        bool ctrl;
        QAction* action;
    };
    std::vector<KeypadView> myKeypadViews;
    bool handleKeypadView(QKeyEvent* event);
    std::map<DisplayMode, QAction*> myDisplayActions;
    std::vector<QAction*> mySelectionActions;  // enabled only when objects are selected
    QAction* myFitSelectionAct = nullptr;
    void fitSelection();
    std::set<TopAbs_ShapeEnum> mySubShapeTypes;  // empty: whole objects are selected
    std::map<TopAbs_ShapeEnum, QAction*> mySubShapeActions;

    std::vector<std::unique_ptr<Part>> myParts;
    std::map<PrimKind, int> myCounters;  // to name Box_1, Box_2...
    int myCollectionCounter = 0;
    bool mySyncing = false;  // prevents selection sync loops
    bool myLoading = false;  // true while a study is being loaded

    QString myStudyPath;  // file of the current study, empty if never saved
    bool myModified = false;
    QString myDevStudyPath;
};
