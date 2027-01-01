#pragma once

#include "Archive.h"
#include "Build.h"
#include "Icons.h"
#include "LineageGutter.h"
#include "MeshExport.h"
#include "Model.h"
#include "ShapeIO.h"
#include "Sketch.h"
#include <PrsDim_Dimension.hxx>

#include <TopAbs_ShapeEnum.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <QDir>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QMainWindow>
#include <QDockWidget>
#include <QTableWidget>
#include <QDialog>
#include <QTemporaryDir>
#include <QPointer>
#include <QSet>
#include <array>
#include <functional>
#include <map>
#include <unordered_map>
#include <set>
#include <memory>
#include <optional>
#include <vector>

class Bnd_Box;
class QSettings;
/// User preferences: ~/.config/cadeos/cadeos.ini (INI text file).
std::unique_ptr<QSettings> openSettings();
namespace assembly { struct Mate; struct Path; }
class QAction;
class QToolButton;
class QCheckBox;
class QLabel;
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

/// The scene tree: internal drag and drop, checked by a rule (objects go into
/// collections or to the root, never under an object).
namespace meshview { struct Mesh; struct Settings; struct Local; }

class SceneTree : public QTreeWidget {
public:
    using DropRule = std::function<bool(const QList<QTreeWidgetItem*>& moved, QTreeWidgetItem* parent)>;
    explicit SceneTree(DropRule rule, QWidget* parent = nullptr);
    /// The item whose context menu is open: framed with a dotted line (null: none).
    void setMenuItem(QTreeWidgetItem* item);
    /// The row under the cursor (null: none) given to `hovered`; the row marked in the hover color (the object under
    /// the cursor in the 3D view, or the row under the cursor here).
    void setHovered(std::function<void(QTreeWidgetItem*)> hovered) { myHovered = std::move(hovered); }
    void setHoverMark(QTreeWidgetItem* item);
    QTreeWidgetItem* hoverMark() const { return myHoverMark; }
    QTreeWidgetItem* itemAtIndex(const QModelIndex& index) const { return itemFromIndex(index); }
    /// The lineage arrows of the selected object (asked at each paint); a click on an
    /// arrow gives its object (the parent or the child) to `clicked`.
    void setLineage(std::function<lineage::Links()> links,
                    std::function<void(const std::vector<QTreeWidgetItem*>&)> clicked);
    /// The names column scrolled sideways (Shift + wheel, issue 139): its branches, icons and names
    /// drawn that many pixels to the left; the icon columns stay. 0: as usual.
    int nameScroll() const { return myNameScroll; }
    /// What names the tree in the text of a drag ("cadeos-1": "cadeos-1:Folder/Box_1").
    void setDragPrefix(const QString& prefix) { myDragPrefix = prefix; }
    /// An object's unique id, added to its drag text ("cadeos-1:Folder/Box_1:42"); 0: none (a folder).
    void setUidOf(std::function<qint64(QTreeWidgetItem*)> uidOf) { myUidOf = std::move(uidOf); }
    /// A double click in the void (no item under it).
    void setVoidDoubleClicked(std::function<void()> f) { myVoidDoubleClicked = std::move(f); }
    /// Files dropped from elsewhere (the library, a file manager): given with the folder they fell in (null: root).
    void setUrlDrop(std::function<void(const QStringList&, QTreeWidgetItem*)> f) { myUrlDrop = std::move(f); }
    bool drawingNamesOnly() const { return myNamesOnly; }  // (the shifted pass: the names column alone)
    void setNameScroll(int pixels);
    int maxNameScroll() const;  // how far the longest shown name needs (its rows unfolded)

protected:
    void wheelEvent(QWheelEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    bool edit(const QModelIndex& index, EditTrigger trigger, QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    void drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    void paintEvent(QPaintEvent* event) override;
    /// The drag also carries the items' paths as text ("folder/sub/name", one per line): dropped in a
    /// terminal (an AI agent's), they name the objects (issue 107).
    void startDrag(Qt::DropActions supportedActions) override;
    // Never unfolds a folder (Qt's own scrollTo expands every folded parent): an item
    // inside a folded folder scrolls to that folder.
    void scrollTo(const QModelIndex& index, ScrollHint hint = EnsureVisible) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    std::function<void(const QStringList&, QTreeWidgetItem*)> myUrlDrop;
    QTreeWidgetItem* dropParent(QDropEvent* e) const;
    DropRule myRule;
    QTreeWidgetItem* myMenuItem = nullptr;
    std::function<lineage::Links()> myLineage;
    std::function<void(const std::vector<QTreeWidgetItem*>&)> myLineageClicked;
    int myHoveredArrow = -1;
    bool myArrowPressed = false;  // the press was on an arrow: its release is ours too
    int myNameScroll = 0;
    QString myDragPrefix = "cadeos";
    std::function<qint64(QTreeWidgetItem*)> myUidOf;
    std::function<void()> myVoidDoubleClicked;
    std::function<void(QTreeWidgetItem*)> myHovered;
    QTreeWidgetItem* myHoverMark = nullptr;
    QTreeWidgetItem* myHoverRow = nullptr;  // the row under the cursor
    mutable bool myNamesOnly = false;
    QPointF shifted(const QPointF& pos) const;  // a point of the names column as drawn -> as laid out
    void hoverArrow(int index);
};

/// "face", "edge"... (sub-shape names: Box_1:face_3).
const char* typeName(TopAbs_ShapeEnum type);

class MainWindow : public QMainWindow {
    Q_OBJECT

signals:
    /// The user's selection changed (in the tree or in a 3D view).
    void userSelectionChanged();

public:
    /// A study file read without opening it (read_study_file, cadeos --read): its objects, its journal (args: path,
    /// uid: that object's history, journal: the whole journal). Empty with `error` if it cannot be read.
    static QJsonObject readStudyFile(const QJsonObject& args, QString& error);
    /// devStudyPath: development mode. When not empty, the session is saved to
    /// this file on close (without asking) and restored from it on startup.
    explicit MainWindow(const QString& devStudyPath = QString());
    /// Opens a study file (as File > Open; given on the command line); false and a
    /// message if it cannot.
    bool openStudyFile(const QString& path, QString* errorOut = nullptr);  // errorOut: no message box
    /// The MCP server for AI agents on 127.0.0.1:port (0: stopped); false (and a
    /// message) if it cannot listen.
    bool startAgentServer(int port);
    /// How to connect an agent (Claude Code): the command to run once, with a Copy button.
    void showAgentHelp(int port, QWidget* parent);
    static QString agentServerName(int port);  // 8765: cadeos-1, 8766: cadeos-2...
    QWidget* agentHelpWidget(int port);         // the command to run, what to do then, Copy
    void updateAgentLabel();                    // status bar: "MCP cadeos-1", or "MCP (empty)" when off
    void batchExport();  // the selected objects and folders, one file each, in one folder
    /// Draws the objects of the session restored at startup (once the window is shown).
    void drawDeferred();
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;  // files dropped: imported
    void dropEvent(QDropEvent* event) override;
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
    /// In a view: like objects, folders are shown or hidden view by view.
    bool ancestorsVisibleIn(QTreeWidgetItem* item, int view) const;
    static bool ancestorsSelectable(QTreeWidgetItem* item);
    static bool ancestorSelected(QTreeWidgetItem* item);  // one of its collections is selected
    void removeCollectionItem(QTreeWidgetItem* collection);  // with all its content
    /// Objects below an item (itself if it is an object), any depth.
    std::vector<Part*> partsBelow(QTreeWidgetItem* item) const;
    static bool isCollectionSelectable(QTreeWidgetItem* collection);
    /// Interactive in the 3D view: selectable itself and in its collection, and
    /// not the object being built by the current operation.
    bool isSelectableInView(const Part* p) const;
    bool collectionVisibleIn(QTreeWidgetItem* collection, int view) const;
    void setCollectionVisibleIn(QTreeWidgetItem* collection, int view, bool visible);
    /// A folder's own visibility in the views other than view 1 (view -> visible).
    static std::map<int, bool> collectionViews(QTreeWidgetItem* collection);
    static void setCollectionViews(QTreeWidgetItem* collection, const std::map<int, bool>& views);
    // null: at the root; `after`: right after that item, in its folder (issue 132)
    QTreeWidgetItem* newCollection(QTreeWidgetItem* parent = nullptr, QTreeWidgetItem* after = nullptr);
    /// Where new objects go: the operation's own folder (its Folder field), else the target folder.
    QTreeWidgetItem* targetCollection() const;  // where new objects go: the target folder, or the target's folder
    /// The target: a folder (new objects at its end) or an object / label (new objects right after it,
    /// at its level); the operation's own target first.
    QTreeWidgetItem* targetItem() const;
    bool inTree(const QTreeWidgetItem* item) const;  // (a pointer still in the tree)
    void placeAtTarget(QTreeWidgetItem* item);       // after the target when it is not a folder
    QTreeWidgetItem* myTargetLast = nullptr;         // the last item placed after it
    const QTreeWidgetItem* myTargetLastFor = nullptr;
    QTreeWidgetItem* myOpFolder = nullptr;  // the Folder field of the open operation
    void setActiveCollection(QTreeWidgetItem* collection);
    std::vector<QTreeWidgetItem*> partItems() const;
    bool canDrop(const QList<QTreeWidgetItem*>& moved, QTreeWidgetItem* parent) const;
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
    // Ctrl+C / Ctrl+X / Ctrl+V on the objects and folders selected in the tree.
    void copySelection();
    void cutSelection();
    void pasteClipboard();
    void updateCutMarks();  // names of cut items in gray
    void removePartItem(QTreeWidgetItem* item);  // deletes an object and its tree item
    void groupIntoCollection();                  // New collection (from the selection)
    void compoundToCollection();
    void collectionToCompound();
    void collectionTo(PrimKind kind);  // a folder to a compound, wire, shell or compsolid (issue 202)
    void rebuild(Part* part);
    void refreshGeometry(Part* part, const std::function<void()>& change, bool updateView = true);
    void recolor(Part* part);
    void updateVisibility();
    /// The cutting planes shown in each view cut it (and the one being made or edited, in the active view).
    void updateCutPlanes();
    bool myCutPlaneShown = true;  // Cutting plane: the plane drawn in magenta while it is made or edited
    Handle(AIS_Shape) myCutPreview;  // that plane, as wide as the scene many times over
    void clearScene();
    std::vector<Part*> selectedParts() const;    // objects selected directly in the tree
    std::vector<Part*> selectedObjects() const;  // ...plus the content of selected collections
    Part* editTarget() const;  // what Edit edits (a ghost too), or null

    // Window layout (toolbars, panels, size), saved as soon as it changes
    void restoreLayout();
    void showPreferences(const QString& tab = QString());
    void setIconSize(int pixels);
    void setIsoLines(int count);
    void reapplyAppearances();
    /// The display precision of the objects without their own (coefficient), applied.
    void setDefaultPrecision(double coefficient);  // preference: isolines per direction in wireframe
    void setUnitMeters(bool meters);  // preference: model length unit (base size 1 m / 1000 mm)
    void loadTheme();
    void saveTheme();
    void applyTheme();  // preference: colors (highlights, edges, new objects)
    bool myUnitMeters = true;
    bool myOpSeveral = false;  // the operation processes several shapes (results: a collection)
    void setSelectionFlags(bool setVisible, bool visible, bool setSelectable, bool selectable);
    void setSelectionLocked(bool locked);
    void lookAtSelectedFace(Viewer* view);
    // Look at face, nothing selected: the button stays down until a face is clicked in its view (the view
    // turns to it; a pick of its own: no selection, no channel changed), the button again or Esc.
    std::map<Viewer*, QAction*> myLookAtActs;
    Viewer* myLookAtView = nullptr;
    QPoint myLookAtPress{-1, -1};
    void setLookAtPicking(Viewer* view, bool on);
    bool lookAtPickEvent(QEvent* event);
    TopoDS_Face faceUnder(Viewer* view, const QPoint& pixel) const;
    static bool lookAtFace(Viewer* view, const TopoDS_Face& face);
    /// What a folder's objects are, for its icons (and the objects themselves).
    struct FolderStates {
        icons::EyeState eye = icons::EyeState::Visible, selectable = icons::EyeState::Visible,
                        locked = icons::EyeState::Hidden;
        std::vector<Part*> parts;
    };
    FolderStates folderStates(QTreeWidgetItem* folder);
    bool hideSelectedFaces();  // the selected sub-faces stop being displayed
    void setPartVisible(Part* p, bool visible);  // shown again: all its faces
    void showAllFaces();       // of the selected objects
    void ungroupCollection(QTreeWidgetItem* collection);  // all toolbars (preference)
    int myIconSize = 24;  // the pixel-art icons are drawn on 24 x 24
    void saveLayout();
    void scheduleLayoutSave();
    void watchLayoutChanges();

    // Sub-shape selection (vertices, edges, faces, solids of the visible objects)
    struct SubShape {
        Part* part;
        TopoDS_Shape shape;
        QString name;  // e.g. "Box_1:edge_5" (index among the object's edges, from 1)
    };
    /// Sub-shapes that stay selected while hidden (H): used as inputs like the
    /// others, highlighted again when shown. Kept by object id (deleted objects
    /// and changed geometry drop them).
    struct KeptSubShape {
        int partId;
        TopoDS_Shape shape;
        QString name;
    };
    std::vector<KeptSubShape> myKeptSubShapes;
    void keepSubShapes(const std::vector<SubShape>& subs);
    void reviveKeptSelection();  // the shown ones: selected in the 3D view again
    /// Clicks, boxes and polygons replace (default), add to or remove from the selection.
    enum class SelectMode { Replace, Add, Remove };
    void setSelectMode(SelectMode mode);
    void emptySelection();
    QAction* myAddSelectionAct = nullptr;
    QAction* myRemoveSelectionAct = nullptr;
    /// Selection channels: four independent selections. The active one is the
    /// selection (3D view, tree, kept hidden sub-shapes), highlighted in its own
    /// color; the others are stored here. At the start of an operation, when
    /// channels other than the active one hold something, channel i fills the
    /// panel's field i (then the channels used are emptied). Not saved.
    struct Channel {
        std::vector<int> parts;                     // object ids
        std::vector<std::vector<int>> collections;  // paths of indices from the root
        std::vector<KeptSubShape> subShapes;
        bool empty() const { return parts.empty() && collections.empty() && subShapes.empty(); }
    };
    static constexpr int kChannels = 4;
    std::array<Channel, kChannels> myChannels;
    int myActiveChannel = 0;
    std::array<QAction*, kChannels> myChannelActs{};
    Channel captureSelection() const;
    std::vector<int> itemPath(QTreeWidgetItem* item) const;
    QTreeWidgetItem* itemAtPath(const std::vector<int>& path) const;
    static bool sameChannel(const Channel& a, const Channel& b);
    void restoreSelection(const Channel& channel);
    void setActiveChannel(int channel);
    /// The channel switch itself (the selection saved in the channel left, the other one restored).
    void switchChannel(int channel);
    // --- Operation fields and channels: the active Set / List field shows its channel's selection, a
    // Single field takes the active channel's; the other fields are frozen (drawn white / red) ---
    QString myPanelFieldKey;     // the active field last synchronized
    // The channels when the operation started: given back by Cancel (issue 166).
    std::set<int> myOpHiddenParts;  // Hide tools: not drawn in the active view during the operation
    bool hiddenForOp(const Part* p, int view) const { return myOpHiddenParts.count(p->id) && view == activeViewId(); }
    // Operations whose result lies over their sources (split, fillet...): the preview always shown (the sources
    // themselves until there is a result); meanwhile the sources are blind: not drawn in the active view, their
    // carriers there clickable only while the main field (their sub-shapes) is active.
    bool resultOverSources() const;  // (the operation open)
    std::set<int> myOpBlindParts;
    bool myBlindPickable = false;
    bool mySourcePreview = false;  // the preview is only the sources (nothing done yet): OK refused
    bool blindForOp(const Part* p, int view) const { return myOpBlindParts.count(p->id) && view == activeViewId(); }
    void updateBlindSources();
    // Imported pictures (File > Import image): a face showing the picture, its presentation by object (rebuilt when
    // the object moves or changes).
    struct ImageDrawing {
        Handle(AIS_InteractiveObject) prs;
        QString key;
    };
    std::map<int, ImageDrawing> myImageDrawings;
    void importImage(const QString& path);
    void showImage(Part* p, const std::set<int>& views);
    // Objects moving themselves (translation... without copy), Hide sources unchecked: drawn at their start
    // too (active view, not selectable), by object id.
    std::map<int, Handle(AIS_Shape)> myStartGhosts;
    void showStartGhosts(const std::set<int>& ids);
    QString myExportFolder;  // this study's batch export folder (app data "exportFolder")
    std::array<Channel, kChannels> myChannelsAtStart;
    int myActiveChannelAtStart = -1;  // -1: nothing to give back (agents)
    bool mySyncingPanel = false;
    /// The active field changed: its channel becomes active and holds what the field holds.
    void syncPanelField(bool force = false);
    /// A channel button of the active field: the field shows that channel.
    void panelChannelChosen(int channel);
    /// The selection of the active channel becomes these shapes (objects and sub-shapes).
    void selectShapes(const std::vector<std::pair<TopoDS_Shape, QString>>& shapes);
    std::vector<std::pair<TopoDS_Shape, QString>> selectionInputs() const;
    /// The shapes of a channel, as inputs (objects of collections included).
    std::vector<std::pair<TopoDS_Shape, QString>> channelInputs(const Channel& channel) const;
    /// Fills the operation's fields from the channels (see above); false if
    /// only the active channel (or none) holds something.
    std::set<int> myOpChannels;  // channels used by the open operation: emptied on OK
    void setSubShapeSelectable(TopAbs_ShapeEnum type, bool selectable);
    void setSubShapeTypes(const std::set<TopAbs_ShapeEnum>& types);  // presses the buttons
    void applySelectionModes(Part* part);
    void resyncSelection(bool redraw = true);
    std::vector<SubShape> selectedSubShapes() const;
    /// Selected sub-shapes and objects in the order they were selected in the
    /// 3D view, then the other selected objects (tree, collections).
    std::vector<SubShape> selectionInOrder() const;

    // Every operation, in an OpPanel (fields, tabs, values): startOp() describes
    // its panel, updateOp() computes its result (a preview, or a transformation
    // of the objects) whenever an input or a value changes.
    enum class Op { Point, Edge, Wire, Face, Shell, Solid, Compound, Block, Filling, Revolution,
                    Extrusion, Translation, Rotation, Duplicate, Scale, Split, Fuse, Common,
                    Cut, RemoveSubShapes, AddSubShapes, Projection, Normal, ClosestPoints,
                    MeasureDistance, MeasureAngle, MeasureRadius, Primitive, Circle, Arc, Disk,
                    Rectangle, ChangeColor, Detach, Transparency, Deflection, CompSolid, MoveTo, Sketch, Plane, Fillet, Chamfer, Mirror, Sew, Restore,
                    Ellipse, EllipseArc, Sweep, Helix, Triangulate, Offset, ReverseEdges, Boundary, Tangent, MergeEdges, CutPlane, MergeFaces, Path, Curvature, Continuity, Ruled, Blend, Deform, Draft, FitSurface, Extend, Mate, Flange, Unfold, Bend, Hollow, Interference, Thread, Gear, Curve, LibraryImport, MateCoincident, MateParallel, MatePerpendicular, MateConcentric, MateDistance, MateAngle, MateFix, MateGear, MateRack, JointRigid, JointRevolute, JointSlider, JointCylindrical, JointPlanar, JointBall, AssemblyDrag, MotorRotation, MotorTranslation, AssemblyPlay, Taper, Text, Hole, MassProps, Explode, Touch,
                    JointHelical, JointPoint, JointSphereCylinder, JointLine, JointPin, MateBelt, LoftOutlines, Rebuild, Match, TrimSurfaces, FaceFillet, Wrap, Flatten, Flow, Deviation, Patch };
    /// Not offered to agents yet (being validated by the user).
    static bool agentHidden(Op op) {
        return op == Op::Ellipse || op == Op::EllipseArc || op == Op::Helix ||
               op == Op::ReverseEdges || op == Op::Boundary || op == Op::Path;  // (Triangulate: offered, issue 157)
    }
    /// Operations reshaping their objects in place (their shapes replaced on OK, or a copy made).
    static bool reshapesInPlace(Op op) {
        return op == Op::Flange || op == Op::Bend || op == Op::Hollow || op == Op::Thread || op == Op::Gear ||
               op == Op::Taper || op == Op::Hole || op == Op::Rebuild || op == Op::Match || op == Op::Patch;
    }
    static const std::map<Op, QString>& opTitles();
    static QString opBaseName(Op op);  // what it makes is named after it (Merged_1); empty: its type
    static std::optional<Op> opOfTitle(const QString& title);
    // --- Agents (MainWindowAgent.cpp): the MCP server's tools ---
    void setupAgentServer();
    void addAgentReadingTools();
    void addAgentWorkTools();
    void addAgentDisplayTools();
    void addAgentSketchTools();
    void addAgentFilesTools();
    bool agentRefused(QString& error) const;
    Viewer* agentView(const QJsonObject& args, QString& error);
    /// The journal entries leading to these objects' state (indices, in order): the
    /// entries that made or changed them, back through what they were made from.
    std::vector<int> historyOf(std::set<qint64> uids) const;
    static std::vector<int> historyIn(const QJsonArray& journal, std::set<qint64> uids);  // any journal (a file's)

    /// What an agent needs about an object (geometry summary, lineage...); subShapes:
    /// "faces", "edges", "vertices" or "solids" listed with their geometry (at most `max`).
    QJsonObject objectInfo(const Part* part, const QString& subShapes, int max) const;
    QJsonArray operationCatalog();  // every operation's panel described (built once)
    static bool measureOf(const Part& part, double& value);
    static std::vector<PrimKind> primitiveKinds();
    // An agent at work (begin_work ... end_work): the user's clicks and keys are
    // held (the camera stays free), a banner with Stop, one undo step for it all.
    void beginAgentWork(const QString& message);
    void endAgentWork(bool stoppedByUser);
    bool agentInputBlocked(QObject* watched, QEvent* event) const;
    /// An agent's reference to a shape: a uid, "Box_1", "Box_1:face_3", "12:face:3" or
    /// {uid, type, index}; the shape and its name, or false and why.
    bool agentRef(const QJsonValue& ref, std::pair<TopoDS_Shape, QString>& shape, QString& error) const;
    Part* agentObject(const QJsonValue& ref, QString& error) const;  // a whole object only
    /// A folder by its path ("dice", "parts/dice"; empty: none = the root); missing ones
    /// made when `create`. Null (and why) if it cannot be found.
    QTreeWidgetItem* agentFolder(const QString& path, bool create, QString& error);
    /// The objects of "objects" (references) and "folders" (paths: their content), or false and why.
    bool agentTargets(const QJsonObject& args, std::vector<Part*>& parts, QString& error);
    /// The views of "view": missing = the active one, "all" = every one, or a view number.
    bool agentViews(const QJsonValue& view, std::vector<int>& views, QString& error) const;
    void agentMoveItems(const std::vector<QTreeWidgetItem*>& items, QTreeWidgetItem* folder);  // null: the root
    // Sketches for agents (MainWindowAgent.cpp).
    /// A plane: "XY" / "XZ" / "YZ", {origin, normal, xDirection}, or a planar face (reference);
    /// `origin`: [x, y, z] or a point (reference), projected on it.
    bool agentPlane(const QJsonValue& plane, const QJsonValue& origin, gp_Ax3& ax, QJsonArray& inputs, QString& error);
    /// Elements and constraints (get_sketch's format) into `s` (its plane set), each one checked,
    /// then solved; false and why.
    bool agentSketchContent(const QJsonValue& elements, const QJsonValue& constraints, sketch::Sketch& s, QString& error,
                            bool autoCoincident = true);
    int myAgentCoincidentsAdded = 0;  // by the last agentSketchContent
    /// What get_sketch shows: plane, numbered elements, constraints with measured values, freedom.
    QJsonObject agentSketchJson(const sketch::Sketch& s) const;
    QJsonObject runAgentOperation(const QJsonObject& args, QString& error);
    // --- Help of the operations (MainWindowHelp.cpp): "?" in the panel, Try it, the doc images ---
    /// docs/operations.json (a resource): per operation title, per tab label ("" without tabs): text, example.
    static const QJsonObject& operationHelp();
    static QString helpSlug(const QString& title, const QString& tab);  // its image's name
    void showOperationHelp(int tab);
    /// The example of an operation's tab made in a folder of its own ("Examples/<title>"), its last step left
    /// open in the panel (the user sees how it is filled, then OK); one undo step. False with `error`.
    /// withoutLast: every step but the last (the doc's image of the inputs only).
    bool tryExample(const QString& title, const QString& tab, QString& error, bool open = true, bool withoutLast = false,
                    int which = 0);
    /// A tab's examples: [{steps, caption, view}] ("examples", or the old single "example" + "caption").
    static QJsonArray helpExamples(const QJsonObject& entry);
    static QString exampleSlug(const QString& title, const QString& tab, int which);  // its pictures' name
    /// A field's / value's explanation: its tab's, else any tab's, else the operation's, else the common one.
    static QString helpText(const QString& title, const QString& tab, const QString& kind, const QString& name);
    void applyHelpTooltips(OpPanel* p, const QString& title);  // the explanations as the labels' tooltips
    /// The doc's color of each input field of a panel's tab (described: OpPanel::describe; tab -1: no tabs), in the
    /// fields' order: the same in the pictures (the inputs) and in the help (the fields' names).
    static std::map<QString, QColor> helpFieldColors(const QJsonObject& described, int tab);
    QJsonObject myLastExampleStep;    // tryExample: the last step as run (its references made uids)
    QJsonObject myLastExampleResult;  // tryExample: what that step answered (empty: not run)
    void colorExampleInputs(const std::map<QString, QColor>& colors);  // the last step's inputs, a color per field
    void hideOtherPoints();  // the points the example was built from, but the last step's inputs and results
public:
    /// --make-doc-images <dir>: every example run, its view (the preview open) saved as <dir>/<slug>.png; quits.
    void makeDocImages(const QString& dir);
private:
    QString agentRefusal() const;  // why an action cannot be done now (empty: it can)
    bool myAgentStart = false;     // an operation opened by an agent: no selection taken
    bool myDescribing = false;
    QString myOpWarning;  // what looks wrong in the result made (shown, given to agents)
    QString myOpNote;     // what is being done meanwhile (shown in gray: nothing wrong)
    bool myAgentActing = false;    // an agent's tool is running: what it journals is marked "agent"     // panels opened only to be described: nothing computed or shown
    bool myAgentWorking = false;
    bool myAgentStopped = false;   // the user pressed Stop: actions refused until begin_work
    QByteArray myAgentOwner;       // the session (agent) whose work it is: the others wait
    QString myAgentMessage;
    QWidget* myAgentBanner = nullptr;
    QLabel* myAgentBannerText = nullptr;
    QTimer* myAgentIdle = nullptr;  // an agent silent for long: its work ends
    class AgentServer* myAgentServer = nullptr;
    QLabel* myAgentLabel = nullptr;  // status bar: the port agents connect to
    QJsonArray myOpCatalog;
    // --- Journal and lineage (MainWindowJournal.cpp) ---
    /// An operation as the journal keeps it, read from its panel before OK.
    struct OpRecord {
        QJsonObject entry;           // operation, tab, inputs (uid + name), values
        std::vector<qint64> inputs;  // the input objects (owners of the sub-shapes)
        std::vector<qint64> tools;   // ... of the fields after the first one
        std::vector<qint64> snaps;   // what the values were snapped to
        QJsonObject remake;          // the operation again, for parametric objects (Part::remake)
        bool valid = false;
    };
    // Parametric (a button staying down): the objects made get their remake; what deletes inputs (Detach,
    // Delete the sources / tools, Remove originals) off.
    QAction* myParametricAct = nullptr;
    QAction* myDetachAct = nullptr;
    QAction* myUpdateAct = nullptr;
    QAction* myEditAct = nullptr;
    QAction* myUpdateAllAct = nullptr;
    /// An operation nobody watches being filled (Update, an agent's): no preview, marks or mouse mode.
    /// A mate's own operation (Coincident... Fix): its kind (assembly::Kind order); Op::Mate (older): -1.
    static int mateKindOf(Op op) {
        const Op ops[] = {Op::MateCoincident, Op::MateParallel, Op::MatePerpendicular, Op::MateConcentric,
                          Op::MateDistance, Op::MateAngle, Op::MateFix, Op::MateGear, Op::MateRack,
                          Op::JointRigid, Op::JointRevolute, Op::JointSlider, Op::JointCylindrical, Op::JointPlanar, Op::JointBall,
                          Op::JointHelical, Op::JointPoint, Op::JointSphereCylinder, Op::JointLine, Op::JointPin,
                          Op::MateBelt};
        for (int k = 0; k < 21; ++k)
            if (ops[k] == op) return k;
        return -1;
    }
    static bool isMateOp(Op op) {
        return op == Op::Mate || mateKindOf(op) >= 0 || op == Op::MotorRotation || op == Op::MotorTranslation;
    }
    bool unseenOperation() const { return myQuietRemake || myAgentActing || myAgentWorking; }
    bool parametricMode() const { return true; }  // every operation keeps its recipe (Edit, Update)
    /// Parametric down (or a parametric object edited): the Operation panel framed in red.
    void showParametricMode();
    /// These objects changed: their parametric descendants (through parametric links only) are stale.
    void markDescendantsStale(const std::set<qint64>& changedUids);
    /// The tree's look of parametric objects: stale in red, a failed Update in red and underlined.
    void updateRemakeStyles();
    /// `primitive` (optional): a primitive made again gives its kind, parameters, base and placement there.
    bool remakeShape(const Part* part, TopoDS_Shape& result, QString& error, Part* primitive = nullptr);
    /// remakeShape while an operation that makes nothing is open (Drag, Play: the Live objects): set aside meanwhile.
    bool remakeAside(const Part* part, TopoDS_Shape& result, QString& error, Part* primitive);
    /// What remakeShape gave, now the object's (its stale mark gone).
    void applyRemade(Part* p, const TopoDS_Shape& shape, const Part& primitive);
    void setSelectionLive(bool live);
    bool openRemakePanel(const Part* part, QString& error);
    /// Edit (parametric): the panel of a parametric object's operation, opened with its inputs and values; OK
    /// changes that object (no new one) and makes its parametric children stale.
    void editOperation(Part* part);
    /// Edit of a ghost (from the journal): its values and tab only (its inputs are not in the view).
    void editGhost(qint64 uid);
    /// A ghost back among the objects (its shape made again if needed, shown in the active view).
    bool restoreGhost(Part* p, QString& why);
    qint64 myRemakeEdited = 0;  // the object whose parameters the panel shows (0: none)
    bool myQuietRemake = false;
    // Change color, Transparency, Precision: instant. A new value is applied at once to what the field
    // holds and kept (nothing put back when the field changes or the panel closes; no OK / Cancel); a new
    // selection alone changes nothing. One undo step per panel.
    static bool isInstantOp(Op op) {
        return op == Op::ChangeColor || op == Op::Transparency || op == Op::Deflection;
    }
    void updateMaterialOp();
    QString myInstantValue;            // the value last applied (or found at the opening)
    std::set<int> myInstantChanged;    // the objects changed since the panel opened (journal, selection)
    void updateInstantOp();  // Update: operations computed unseen (no preview, marks, hidden sources)
    std::vector<Part*> applyRemakeEdit(const OpRecord& record);  // the objects it changed (all the operation made)
    /// Dissociate: the selected parametric objects whose parent is selected too become ordinary; they keep their
    /// shape.
    void dissociateSelection();
    /// Make parametric: the selected ordinary objects made by an operation take its remake (from the
    /// journal): they become parametric, children of what they were made from.
    void makeSelectionParametric();
    QAction* myMakeParametricAct = nullptr;
    QAction* myDissociateAct = nullptr;
    /// Update: its stale parametric ancestors made again (the oldest first), then itself; not its children
    /// (they become stale). One undo step; a failure stops the chain (that object keeps its shape, red).
    void updateParametric(Part* target);
    /// Update all: every stale parametric object made again (parents first). One undo step.
    void updateAllParametric();
    /// What is made from this object (objects and ghosts, through parents and recipe inputs).
    std::set<qint64> descendantsOf(qint64 uid) const;
    void remakeInOrder(const std::vector<Part*>& targets);
    OpRecord recordOperation() const;
    /// After OK / OK & Continue: the new objects get their parents, everything is journaled.
    void journalOperation(const OpRecord& record, const std::set<int>& before, const std::set<int>& changed,
                          const QJsonArray& deleted);
    void addJournal(QJsonObject entry);
    /// An action outside the panels (import, paste, sketch...): the objects not in
    /// `before` are what it made (given these parents when not empty); journaled if it
    /// made, changed or deleted something.
    void journalAction(QJsonObject entry, const std::set<int>& before, const std::vector<qint64>& parents = {});
    std::set<int> partIds() const;
    /// The objects of these tree items (folders: their content), as journal references.
    QJsonArray refsOf(const std::vector<QTreeWidgetItem*>& items) const;
    QJsonObject journalRef(const Part* part) const;  // {uid, name}
    Part* partByUid(qint64 uid) const;
    qint64 newUid() { return myNextUid++; }
    /// These uids, the deleted ones replaced by their own parents (recursively).
    std::vector<qint64> liveParents(const std::vector<qint64>& uids) const;
    /// An object about to be deleted: its children take its parents.
    void inheritParents(const Part* removed);
    void giveUids();  // after loading: objects without one get one; the counter above all
    /// The object owning a shape (index 0: the whole object; otherwise the sub-shape's).
    Part* ownerOf(const TopoDS_Shape& shape, int& index) const;
    void createJournalDock();
    void scheduleJournal();
    /// keepScroll: where it was (a fold); otherwise at the end (the latest operation).
    void refreshJournal(bool keepScroll = false);
    void journalLinkClicked(const QUrl& url);
    void journalLinkHovered(const QUrl& url);
    bool journalLinkTargets(const QUrl& url, std::vector<Part*>& parts, std::vector<TopoDS_Shape>& shapes);
    void journalContextMenu(const QPoint& pos);
    void redoJournalEntry(int index);
    /// A journal reference to an object, or to its sub-shape (name "Box_1:face_3").
    QJsonObject shapeRef(const Part* part, const TopoDS_Shape& sub) const;
    /// Left of the status bar: the keys and modifiers usable now (snapping, axes...).
    void scheduleKeyHints();
    void updateKeyHints();
    QLabel* myKeyHints = nullptr;
    bool myApplyingPanelMode = false;  // the selection mode set by the panel's field, not by the user
    bool myPolygonSelecting = false;  // a polygon selection being drawn (its keys shown)
    bool myKeyHintsQueued = false;
    /// What the view's last probe / snap took its point from (empty: nothing).
    QJsonObject snapRef(const Viewer* view) const;
    /// What the operation's values were snapped to (point on a face, grab onto a vertex...):
    /// journaled as "Snapped to", parents of what it makes or moves.
    QJsonArray mySnapRefs;
    QJsonArray mySketchSnapRefs;  // the sketch's: snapped outside it, projected edges
    QJsonArray mySketchInputs;    // New sketch: its panel's fields (plane, origin)
    qint64 myNextUid = 1;
    QJsonArray myJournal;
    std::map<qint64, std::vector<qint64>> myRemovedParents;  // deleted objects' parents (session)
    QDockWidget* myJournalDock = nullptr;
    class QTextBrowser* myJournalView = nullptr;
    bool myJournalQueued = false;
    std::vector<QString> myJournalCopies;
    std::vector<QJsonArray> myJournalGroups;  // a field's references: its name selects them all
    std::set<int> myJournalFolded;  // the journal's entries folded (their title only)  // the values the journal's copy buttons give (link "copy:<i>")
    QString myMoveToKey;  // Move to: the inputs X, Y, Z were filled for
    /// Transparency / display precision operations: the values before (Cancel).
    struct Look {
        double transparency = 0, deflection = 0;
        std::map<Part::SubKey, double> subTransparency, subDeflection;
    };
    std::map<Part*, Look> myLookOriginals;
    int myLookView = 1;  // the view whose transparency the Transparency panel changes
    void updateLookOp();
    void restoreLooks();
    std::vector<Part*> lookTargets() const;  // objects of the selection (owners of sub-shapes too)
    /// Transparency (0-1) or deflection coefficient (0: default) of the first
    /// selected object or face / solid (its own, its solid's or its object's).
    double selectedLook(bool precision);
    void changeTransparency(double delta);
    void setRandomColors();
    void selectShortestPath(const Handle(SelectMgr_EntityOwner)& clicked);
    QAction* myRandomColorsAct = nullptr;
    QAction* myResetColorAct = nullptr;
    QAction* mySaveAct = nullptr;
    class QLineEdit* myTreeFind = nullptr;  // Ctrl+F: find in the tree
    /// The selected objects take their default color back (their sub-shapes' colors
    /// dropped); selected sub-shapes lose their own color.
    void resetColors();
    void randomColorsFor(std::vector<Part*> parts, const std::vector<SubShape>& subShapes);
    void resetColorsFor(const std::vector<Part*>& parts, const std::vector<SubShape>& subShapes);
    void sortSelectionByName();  // within each folder, from the first selected one's place
    void toggleConnections();  // View > Connections: on the selected objects
    void setLineStyle(int pointSize, double edgeWidth, double isoWidth);  // preferences
    int myPreviewDisplay = kDefaultDisplay;   // panel's Preview buttons: what the preview shows
    void operationFollowsActiveView();  // preview, inputs, moved objects: in the active view
    bool myShowOriginal = true;  // panel's "Show original" (the white inputs)
    double myPreviewLevel = 3;  // panel's preview detail: precision level n (coefficient 10^-n; 3 = the default)
    QString myPreviewCountKey;  // the inputs whose vertices were counted (preview limit)
    bool myPreviewDefault = true;  // the operation's preview by default (off for Duplicate, Detach...: issue 102)
    int myPreviewCount = 0;
    int myOpResultDisplay = kDefaultDisplay;  // the preview object's own display (back on OK)
    bool myProbeFound = false;  // New point, live: the point under the cursor
    bool myPointLive = false;   // New point: X, Y, Z follow the cursor (until a click / typing)
    bool myProbeFilling = false;  // X, Y, Z being filled by the probe (not typed)
    gp_Pnt myProbePoint;
    QAction* myOrientationAct = nullptr;
    void toggleOrientation();
    QAction* myConnectionsAct = nullptr;   // shortcuts: +/- 10 %
    /// Change color: the colors before the operation (restored by Cancel).
    std::map<Part*, std::pair<Quantity_Color, std::map<Part::SubKey, quint32>>> myColorOriginals;
    void updateColorOp();
    void restoreColors();
    /// The object holding a sub-shape (displayed, in its maps), and its index.
    Part* subShapeOwner(const TopoDS_Shape& sub, int& index) const;
    struct SubShapeMap {
        TopoDS_Shape of;  // the shape mapped
        TopTools_IndexedMapOfShape map;
    };
    mutable std::map<std::pair<const Part*, int>, SubShapeMap> mySubShapeMaps;
    const TopTools_IndexedMapOfShape& subShapeMap(const Part* part, TopAbs_ShapeEnum type) const;
    void showContextMenu(const QPoint& globalPos);
    /// Context menu entries acting on the selection (3D view and tree).
    void addSelectionActions(QMenu& menu);
    PrimKind myPrimKind = PrimKind::Box;  // Op::Primitive: which one
    void moveMeasureLabel(const Handle(AIS_InteractiveObject)& dimension, const gp_Pnt& position);
    void okAndContinue();
    /// Modify operations (scale, split) change the objects themselves: the new
    /// shape of each, written on OK (the preview shows them meanwhile).
    std::vector<std::pair<Part*, TopoDS_Shape>> myInPlace;
    TopoDS_Shape myInPlaceCopies;  // Scale: the scaled copies of sub-shapes (a new object)
    std::vector<Part*> myInPlaceDeleted;  // objects removed on OK (moved into another one)
    void applyInPlace();
    Part* wholePartOf(const TopoDS_Shape& shape) const;  // the object whose shape it is, if any
    void startOp(Op op);
    void updateOp();
    void updateOpNow();  // (updateOp's computation, which Stop can interrupt)
    // An operation's panel being built (startOp): what its setupOp... fills.
    struct OpSetup {
        OpPanel* p;
        Op op;
        TopAbs_ShapeEnum selectedType;  // what is selected (the tab it suggests)
        QString title;
    };
    void setupOpPoint(OpSetup& os);
    void setupOpEdge(OpSetup& os);
    void setupOpWire(OpSetup& os);
    void setupOpPath(OpSetup& os);
    void setupOpFace(OpSetup& os);
    void setupOpShell(OpSetup& os);
    void setupOpCompSolid(OpSetup& os);
    void setupOpCompound(OpSetup& os);
    void setupOpBlock(OpSetup& os);
    void setupOpFilling(OpSetup& os);
    void setupOpRevolution(OpSetup& os);
    void setupOpExtrusion(OpSetup& os);
    void setupOpFillet(OpSetup& os);
    void setupOpChamfer(OpSetup& os);
    void setupOpCurvature(OpSetup& os);
    void setupOpFlange(OpSetup& os);
    void setupOpHole(OpSetup& os);
    void setupOpText(OpSetup& os);
    void setupOpTaper(OpSetup& os);
    void setupOpRebuild(OpSetup& os);
    void setupOpMatch(OpSetup& os);
    void setupOpTrimSurfaces(OpSetup& os);
    void setupOpFaceFillet(OpSetup& os);
    void setupOpWrap(OpSetup& os);
    void setupOpFlatten(OpSetup& os);
    void setupOpFlow(OpSetup& os);
    void setupOpDeviation(OpSetup& os);
    void setupOpPatch(OpSetup& os);
    void setupOpThread(OpSetup& os);
    void setupOpGear(OpSetup& os);
    void setupOpHollow(OpSetup& os);
    void setupOpBend(OpSetup& os);
    void setupOpUnfold(OpSetup& os);
    void setupOpMate(OpSetup& os);
    void setupOpMateCoincident(OpSetup& os);
    void setupOpMateFix(OpSetup& os);
    void setupOpJointRigid(OpSetup& os);
    void setupOpJointRevolute(OpSetup& os);
    void setupOpJointSlider(OpSetup& os);
    void setupOpJointPlanar(OpSetup& os);
    void setupOpJointBall(OpSetup& os);
    void setupOpJointHelical(OpSetup& os);
    void setupOpJointPoint(OpSetup& os);
    void setupOpJointSphereCylinder(OpSetup& os);
    void setupOpMateGear(OpSetup& os);
    void setupOpMateRack(OpSetup& os);
    void setupOpTouch(OpSetup& os);
    void setupOpMateBelt(OpSetup& os);
    void setupOpAssemblyDrag(OpSetup& os);
    void setupOpMotorRotation(OpSetup& os);
    void setupOpAssemblyPlay(OpSetup& os);
    void setupOpExtend(OpSetup& os);
    void setupOpFitSurface(OpSetup& os);
    void setupOpDeform(OpSetup& os);
    void setupOpBlend(OpSetup& os);
    void setupOpRuled(OpSetup& os);
    void setupOpLoftOutlines(OpSetup& os);
    void setupOpDraft(OpSetup& os);
    void setupOpExplode(OpSetup& os);
    void setupOpMassProps(OpSetup& os);
    void setupOpInterference(OpSetup& os);
    void setupOpContinuity(OpSetup& os);
    void setupOpMergeFaces(OpSetup& os);
    void setupOpSew(OpSetup& os);
    void setupOpSplit(OpSetup& os);
    void setupOpMergeEdges(OpSetup& os);
    void setupOpBoundary(OpSetup& os);
    void setupOpReverseEdges(OpSetup& os);
    void setupOpRestore(OpSetup& os);
    void setupOpProjection(OpSetup& os);
    void setupOpSketch(OpSetup& os);
    void setupOpCutPlane(OpSetup& os);
    void setupOpTangent(OpSetup& os);
    void setupOpNormal(OpSetup& os);
    void setupOpPrimitive(OpSetup& os);
    void setupOpCircle(OpSetup& os);
    void setupOpArc(OpSetup& os);
    void setupOpLibraryImport(OpSetup& os);
    void setupOpCurve(OpSetup& os);
    void setupOpEllipse(OpSetup& os);
    void setupOpOffset(OpSetup& os);
    void setupOpSweep(OpSetup& os);
    void setupOpHelix(OpSetup& os);
    void setupOpPlane(OpSetup& os);
    void setupOpRectangle(OpSetup& os);
    void setupOpMeasureDistance(OpSetup& os);
    void setupOpMeasureAngle(OpSetup& os);
    void setupOpMeasureRadius(OpSetup& os);
    void setupOpClosestPoints(OpSetup& os);
    void setupOpRemoveSubShapes(OpSetup& os);
    void setupOpAddSubShapes(OpSetup& os);
    void setupOpFuse(OpSetup& os);
    void setupOpCut(OpSetup& os);
    void setupOpScale(OpSetup& os);
    void setupOpMirror(OpSetup& os);
    void setupOpTranslation(OpSetup& os);
    void setupOpMoveTo(OpSetup& os);
    void setupOpRotation(OpSetup& os);
    void setupOpDuplicate(OpSetup& os);
    void setupOpTransparency(OpSetup& os);
    void setupOpTriangulate(OpSetup& os);
    void setupOpChangeColor(OpSetup& os);
    // An operation's result being computed (updateOpNow): what its computeOp... gives (false: updateOpNow stops there,
    // the panel said why).
    struct OpCompute {
        OpPanel* p = nullptr;
        int tab = 0;
        QString need, error, baseName;
        QString analysis;      // an analysis's result (Curvature, Continuity): shown as a measured value, nothing made
        QString analysisNote;  // a result's note (a mate: the freedom left), shown with it
        QList<QPair<QString, QString>> analysisLines;  // an analysis's values, one line each (copy buttons)
        bool analysisQuiet = false;                    // an analysis drawn, nothing to say
        QString resultCopy;    // a measured value, every digit (the result's copy button)
        QStringList extra;
        TopoDS_Shape shape;
        PrimKind kind = PrimKind::Compound;
        std::unique_ptr<Part> custom;  // results that are not plain shapes (point, duplicate)
        /// The same operation on each source shape: one result, or a compound (null: one failed).
        TopoDS_Shape eachSource(const std::function<TopoDS_Shape(const TopoDS_Shape&)>& make) const;
    };
    bool computeOpPoint(OpCompute& oc);
    bool computeOpEdge(OpCompute& oc);
    bool computeOpWire(OpCompute& oc);
    bool computeOpPath(OpCompute& oc);
    bool computeOpFace(OpCompute& oc);
    bool computeOpShell(OpCompute& oc);
    bool computeOpCompSolid(OpCompute& oc);
    bool computeOpCompound(OpCompute& oc);
    bool computeOpBlock(OpCompute& oc);
    bool computeOpFilling(OpCompute& oc);
    bool computeOpRevolution(OpCompute& oc);
    bool computeOpExtrusion(OpCompute& oc);
    bool computeOpScale(OpCompute& oc);
    bool computeOpMirror(OpCompute& oc);
    bool computeOpRestore(OpCompute& oc);
    bool computeOpProjection(OpCompute& oc);
    bool computeOpSketch(OpCompute& oc);
    bool computeOpCutPlane(OpCompute& oc);
    bool computeOpFlange(OpCompute& oc);
    bool computeOpHole(OpCompute& oc);
    bool computeOpText(OpCompute& oc);
    bool computeOpTaper(OpCompute& oc);
    bool computeOpRebuild(OpCompute& oc);
    bool computeOpMatch(OpCompute& oc);
    bool computeOpTrimSurfaces(OpCompute& oc);
    bool computeOpFaceFillet(OpCompute& oc);
    bool computeOpWrap(OpCompute& oc);
    bool computeOpFlatten(OpCompute& oc);
    bool computeOpFlow(OpCompute& oc);
    bool computeOpDeviation(OpCompute& oc);
    bool computeOpPatch(OpCompute& oc);
    /// The one face of its object holding an edge (none, or several: null).
    TopoDS_Shape faceOfEdge(const TopoDS_Shape& edge) const;
    bool computeOpThread(OpCompute& oc);
    bool computeOpGear(OpCompute& oc);
    bool computeOpHollow(OpCompute& oc);
    bool computeOpBend(OpCompute& oc);
    bool computeOpUnfold(OpCompute& oc);
    bool computeOpMate(OpCompute& oc);
    bool computeOpExtend(OpCompute& oc);
    bool computeOpFitSurface(OpCompute& oc);
    bool computeOpDeform(OpCompute& oc);
    bool computeOpBlend(OpCompute& oc);
    bool computeOpRuled(OpCompute& oc);
    bool computeOpLoftOutlines(OpCompute& oc);
    bool computeOpDraft(OpCompute& oc);
    bool computeOpExplode(OpCompute& oc);
    bool computeOpMassProps(OpCompute& oc);
    bool computeOpInterference(OpCompute& oc);
    bool computeOpContinuity(OpCompute& oc);
    bool computeOpCurvature(OpCompute& oc);
    bool computeOpTangent(OpCompute& oc);
    bool computeOpNormal(OpCompute& oc);
    bool computeOpPrimitive(OpCompute& oc);
    bool computeOpCircle(OpCompute& oc);
    bool computeOpArc(OpCompute& oc);
    bool computeOpLibraryImport(OpCompute& oc);
    bool computeOpAssemblyDrag(OpCompute& oc);
    bool computeOpMateBelt(OpCompute& oc);
    bool computeOpTouch(OpCompute& oc);
    bool computeOpAssemblyPlay(OpCompute& oc);
    bool computeOpMotorRotation(OpCompute& oc);
    bool computeOpCurve(OpCompute& oc);
    bool computeOpEllipse(OpCompute& oc);
    bool computeOpOffset(OpCompute& oc);
    bool computeOpSweep(OpCompute& oc);
    bool computeOpPlane(OpCompute& oc);
    bool computeOpRectangle(OpCompute& oc);
    bool computeOpMeasureDistance(OpCompute& oc);
    bool computeOpClosestPoints(OpCompute& oc);
    bool computeOpRemoveSubShapes(OpCompute& oc);
    bool computeOpAddSubShapes(OpCompute& oc);
    bool computeOpChamfer(OpCompute& oc);
    bool computeOpFillet(OpCompute& oc);
    bool computeOpMergeEdges(OpCompute& oc);
    bool computeOpBoundary(OpCompute& oc);
    bool computeOpReverseEdges(OpCompute& oc);
    bool computeOpMergeFaces(OpCompute& oc);
    bool computeOpSew(OpCompute& oc);
    bool computeOpSplit(OpCompute& oc);
    bool computeOpFuse(OpCompute& oc);
    bool computeOpDuplicate(OpCompute& oc);
    bool computeOpTranslation(OpCompute& oc);
    // Commands standing for options of the panel: Above all (onTop) in the preview's row, Hide parents under OK.
    QPointer<QToolButton> myPreviewAboveAll;
    QPointer<QCheckBox> myHideParentsBox, myDeleteParentsBox;
    QPointer<QDialog> myUpdateReport;
    QAction* myUndoButton = nullptr;  // the palette's Undo / Redo: grayed when nothing to undo / redo
    QAction* myRedoButton = nullptr;
    // Drag assembly (MainWindowAssembly.cpp): parts dragged, the whole assembly solved at each move, shown in place.
    std::map<int, gp_Trsf> myDragStart;  // part id -> its placement when the operation started
    std::map<int, gp_Trsf> myDragNow;    // part id -> its placement now (shown by display locations)
    int myDragPart = 0;                  // the part being dragged (0: none)
    // The mates as the solver sees them, read once per drag (nothing they hold changes meanwhile: geometry in the
    // parts' own coordinates), from the press to the release (MainWindowAssembly.cpp).
    std::shared_ptr<struct DragMates> myDragMates;
    QPoint myDragPending;       // the last cursor of a drag, solved once the events waiting are read
    bool myDragQueued = false;
    void dragTo(const QPoint& pixel);
    bool dragPlanePoint(const QPoint& pixel, gp_Pnt& at);
    gp_Pnt myDragAnchor;                 // where it was grabbed, on the plane facing the camera
    gp_Dir myDragNormal;
    gp_Trsf myDragFrom;                  // its placement when grabbed
    QString myDragReport;                // what the solver said last
    gp_Pnt myDragLastCursor;             // the cursor at the last move (a part no longer following: at its limit)
    bool myDragHasLast = false;
    bool myClosingDrag = false;
    QJsonArray myOpResultLines;  // the operation's output values ([label, value]): kept with what it makes
    std::set<qint64> myInputsKept;  // inputs of the parametric operation being validated: ghosts when deleted
    // Play assembly: the motors driven along time, the assembly solved at each instant.
    class QTimer* myPlayTimer = nullptr;
    int myPlayDirection = 0;  // 1 forward, -1 backward, 0 paused
    QElapsedTimer myPlayClock;
    bool solveMatesAt(double t, QString* report);
    bool handleAssemblyDrag(QObject* watched, QEvent* event);
    bool solveMatesFor(Part* dragged, std::map<int, gp_Trsf>& placements, QString* report,
                       const std::set<int>* pinned = nullptr,  // pinned: parts held where `placements` puts them
                       const gp_Pnt* grabbed = nullptr, const gp_Pnt* cursor = nullptr,  // the dragged part's point
                       const gp_Dir* sight = nullptr);  // (the cursor's line of sight: pulled onto it)
    void showDragPlacements();
    // Live objects made again from where the parts are now (shown in place of theirs; OK keeps them).
    struct LiveMade {
        TopoDS_Shape shape;  // what is shown
        TopoDS_Shape made;   // remakeShape's result
        Part primitive;
        QJsonObject inputs;  // its sources as found
    };
    std::map<qint64, LiveMade> myLive;
    QString remakeLive();  // the problems ("" none)
    void dropLive();       // their own shapes shown again
    void finishAssemblyDrag(bool accept);  // Update: the objects not made, why (a row selects them)
    qint64 myRemakeBadSource = 0;       // Update: the source that failed (shapeOfRef)
    void syncPanelProxies();
    // Stop (issue 116): long computations interrupted by the status bar's Stop button or Esc.
    friend class StopProgress;
    friend struct ComputeScope;
    QToolButton* myStopButton = nullptr;
    bool myComputing = false, myStopAsked = false, myRecomputeWanted = false;
    QElapsedTimer myComputeClock;
    qint64 myLastStopPoll = 0;
    void pollStop();  // during a computation: Stop shown after a moment, its clicks (and Esc) taken, nothing else
    void updateTransformOp();  // translation / rotation
    OpPanel* myOpPanel = nullptr;
    Op myOp = Op::Point;
    /// Kind of object for a built shape of that type (vertex: point...).
    static PrimKind kindFor(const TopoDS_Shape& shape);
    /// Empties the selection without reacting to it (inputs consumed by a panel).
    void clearSelectionQuietly();
    void clearSelectionNow();
    bool removeSelectedSubShapes();  // Del on sub-shapes: Remove sub-shapes at once
    QAction* myWholeObjectsAct = nullptr;  // selection toolbar: no sub-shape mode
    void resetViewLayout();  // the 3D views side by side again
    std::vector<int> viewIds() const;  // the numbers of the open 3D views
    // Export: one file per selected object or folder (MainWindow.cpp).
    struct ExportItem {
        QTreeWidgetItem* item = nullptr;
        bool folder = false;
        QString name;        // its own
        QString pathName;    // its folders' names and its own, end to end
        TopoDS_Shape shape;  // a folder: a compound of its content
    };
    struct ExportChoices {
        QString folder;
        int format = 0;  // STL, VTK, BREP, STEP, IGES
        meshexport::Settings mesh;  // its level: the objects without a mesh of their own
        QJsonObject meshSettings;  // the export's meshing options (meshview::Settings, like Triangulate)
        bool ascii = false;
        int units = 0;  // model, millimeters, meters
        int compression = 0;  // none, .zip, .tar.gz
        bool archiveEach = true;  // one archive per file (or one for all, named archiveName)
        QString archiveName;      // the archive for all (without extension)
        QString separator = "_";  // batch export: between the selected folders' names and the object's
    };
    struct ExportReport {
        QStringList written, skipped, renamed, holes, failed, meshWarnings;
        QStringList paths;  // the files written
    };
    std::vector<ExportItem> exportItems() const;
    /// Batch export: the selected objects only (a folder alone exports nothing), each named after its
    /// selected folders (top first) and itself, joined by `separator`.
    std::vector<ExportItem> batchExportItems(const QString& separator) const;
    bool exportOptionsDialog(bool batch, const ExportItem& sample, ExportChoices& choices, bool meshFormat = true);
    /// Agents (issue 109): objects / folders written into a folder, one file each (a folder: one file
    /// of its content), format stl / vtk / brep / step / iges, mesh level for stl / vtk.
    QJsonObject agentExport(const QJsonObject& args, QString& error);
    void writeExportItem(const QString& path, int format, const ExportItem& item, const ExportChoices& choices,
                         ExportReport& report);
    void showExportReport(const QString& title, const QString& where, const ExportReport& report);
    void archiveAll(const QDir& dir, const ExportChoices& choices, ExportReport& report);
    // Each 3D view's bar (fit, standard views, rotation center, synchronize).
    struct ViewBar {
        QAction* pickCenter = nullptr;
        QAction* resetCenter = nullptr;
        std::vector<QAction*> modes;  // the rotation modes: automatic, around the cursor, the view's center
    };
    std::map<Viewer*, ViewBar> myViewBars;
    // Each view's last cameras (issue 186): Previous / Next camera on its bar.
    struct CameraHistory {
        std::vector<QJsonObject> states;
        std::vector<std::array<double, 10>> keys;
        int index = -1;  // the camera shown (-1: none yet)
        std::array<double, 10> seen{};
        qint64 changedAt = 0;
        bool pending = false;  // moved: remembered once still for a second
        QAction* back = nullptr;
        QAction* next = nullptr;
    };
    std::map<Viewer*, CameraHistory> myCameraHistory;
    QTimer* myCameraHistoryTimer = nullptr;
    qint64 myLastWheelMs = 0;  // the last wheel event: a wheel zoom is remembered 0.2 s after it
    void recordCameras();
    void stepCamera(Viewer* view, int step);
    QToolBar* createViewBar(Viewer* view, QWidget* parent);
    // Synchronized views (view numbers, smaller first): moved together.
    std::set<std::pair<int, int>> mySyncPairs;
    std::map<int, std::array<double, 10>> mySyncKeys;  // cameras last seen
    QTimer* mySyncTimer = nullptr;
    void setViewsSynchronized(int one, int two, bool on);
    void syncViews();

    /// Closes the open operation panel. accept (OK, a click elsewhere, another
    /// operation...): its result is kept / created; otherwise (Cancel, Esc) it
    /// is dropped (a transformation goes back to the start).
    void deleteOperationTools(std::set<int>& changed, std::set<int>& reshaped, QJsonArray& deletedRefs);
    std::vector<Part*> operationSources();
    void hideOrDeleteParents(const std::set<int>& changed, QJsonArray& deletedRefs);
    void changeCopyKind(Part* p, bool toInPlace, const OpRecord& record);
    void repointChildren(qint64 from, qint64 to, const std::set<const Part*>& skip, const std::set<qint64>& keep);
    void takeRemakeInPlace(Part* part, const Part& was, const OpRecord& record, const std::set<int>& existing);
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
    Handle(AIS_Shape) myMateMarker;       // what the selected mates hold (fluorescent wireframe, hidden ones too)
    Handle(AIS_Shape) myMateMarkerSource;  // (what holds it: its reference)
    qint64 myHoveredMate = 0;             // the mate under the cursor in the tree (pre-selection on)
    bool myMateMarkerQueued = false;
    void updateMateMarker();
    QJsonArray jointReference(const Part* a, const Part* b) const;
    bool jointValue(const QString& text, double& value, QString* error = nullptr) const;
    bool anyDrivenJoint() const;
    qint64 myRemaking = 0;  // the object being made again (Update, Live): its uid
    bool readMate(const QJsonObject& m, assembly::Mate& mate, Part*& a, Part*& b) const;  // b's placement relative to a's
    void scheduleMateMarker();  // (once the selection has settled)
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
    Handle(AIS_Shape) mySecondaryMarker;  // the other fields' inputs (axis, tools...), in red
    void onUserSelectionChanged();     // feeds the panel, or ends the operation
    void updateOwnerHighlight();       // tree: objects owning the selected sub-shapes
    std::set<TopAbs_ShapeEnum> mySubShapeTypesBefore;  // restored when the panel closes

    // Interactive translation (Blender-like "grab"): T, then the mouse moves the
    // selection; X / Y / Z constrain the axis; Return validates, Esc cancels.
    /// The mouse mode of an operation (translation, rotation, extrusion, revolution,
    /// scale) starts by itself once its shapes (and a revolution's axis) are given:
    /// at the start, after OK & Continue; a click (or Return) validates it, a typed
    /// value stops it; it follows the cursor only inside the view.
    void beginGrab(bool rotation, bool extrude, bool scale, bool iso);
    void tryStartMouseMode();
    bool myMouseModeDone = false;  // validated / stopped: not again before OK & Continue
    bool myMouseModeWanted = false;  // asked for by G (issue 224): the mouse mode may start
    QAction* myGrabAct = nullptr;
    bool myPointPick = false;  // points made on the fly in the active field (issues 226, 227)
    void setPointPick(bool on);
    Handle(AIS_Shape) myPickPreview;  // the point the next click makes, and the side to it
    void showPickPreview(const std::optional<gp_Pnt>& at);
    static QJsonObject pointRemake(const gp_Pnt& at);  // New point there (a recipe)
    Part* createGhostPoint(const gp_Pnt& at);
    QJsonObject snapRecipe(const QJsonObject& ref, const gp_Pnt& point) const;  // a snapped point's place on its shape
    bool snappedPoint(const QJsonObject& snap, gp_Pnt& point, QString& error);
    // New path (3D): per node, its type, handle lengths and tangency (an index in the hidden "tangents" field).
    struct PathNodeChoice {
        int type = 1;  // build::PathNode::Type: 0 corner, 1 smooth, 2 symmetric
        double in = 1, out = 1;
        int tangent = -1;
        bool normal = false;  // a face: along its normal
        bool custom = false;  // its out handle dragged: node -> handle point
        gp_Vec handle;
        bool customIn = false;  // its in handle dragged
        gp_Vec inHandle;
    };
    std::vector<std::pair<gp_Pnt, gp_Pnt>> myPathHandles;  // as last computed (in, out points per node)
    int myGrabPathRow = -1;  // G on a node: its handle follows the cursor
    int myPathDragRow = -1;      // New path: the node whose handle is dragged in the view
    bool myPathDragIn = false;   // its in handle (otherwise its out one)
    gp_Pnt myPathDragFrom;       // where the handle was when pressed
    bool pathHandleEvent(QObject* watched, QEvent* event);  // a handle pressed / dragged / released in the view
    // A point made on the fly, in a field of the open operation, dragged in the view (snapped like when it was made).
    qint64 myGhostDragUid = 0;
    gp_Pnt myGhostDragFrom;
    bool ghostPointDragEvent(QObject* watched, QEvent* event);
    void moveGhostPoint(Part* ghost, const gp_Pnt& at, const QJsonObject& snapRef);
    std::vector<PathNodeChoice> myPathNodesAtGrab;
    std::vector<PathNodeChoice> myPathNodes;
    /// Deform face: per pulled point, along its normal and / or by a vector (its table).
    struct Pull {
        double normal = 0, dx = 0, dy = 0, dz = 0;
    };
    std::vector<Pull> myPulls;
    class QTableWidget* myPullTable = nullptr;
    QString myPullTableKey;
    class QTableWidget* myPathTable = nullptr;
    bool myPathPickNormal = false;
    int myPathPickRow = -1;  // the node waiting for its tangent shape
    QString myPathTableKey;
    void updatePathTable(const QStringList& nodeNames, const QStringList& tangentNames);
    class QTableWidget* myTangentTable = nullptr;  // Tangent face: per edge, the face it is tangent to
    /// Tangent face: the faces each edge lies on (shown objects), by edge (its TShape), and the one chosen (-1: none).
    struct TangentChoice {
        std::vector<std::pair<TopoDS_Shape, QString>> faces;  // (a face, or an edge to leave along)
        int chosen = -1;
        double strength = 1;
    };
    std::vector<const void*> myTangentRowKeys;  // the table's rows: their edges
    QString myTangentRowsWritten;  // what the table last wrote (else: given from outside, read again)
    std::vector<TopoDS_Shape> myTangentSupportsWritten;
    TopoDS_Shape myTangentGlow;  // the edge whose tangency is being picked (fluorescent yellow)
    std::map<const void*, TangentChoice> myTangentChoices;
    int myTangentPickRow = -1;  // New face, Tangent: the row whose face is being picked
    QString myTangentPickError;  // New face, Tangent: a face picked that does not hold its edge (said until the next pick)
    /// Per contour edge, its tangent face (null: none): the table's choices (the user), else the supports field's
    /// (agents, Update); also written into the supports field (journal, Update).
    std::vector<TopoDS_Shape> tangentSupports(const std::vector<TopoDS_Shape>& edges, QString* error = nullptr,
                                              std::vector<double>* strengths = nullptr);
    void updateTangentTable(const std::vector<TopoDS_Shape>& edges, const QStringList& names);
    bool myGrabIso = false;  // New edge from a face: the mouse mode moves the iso-line (issue 225)
    void updateIsoGrab(const QPoint& pixel);
    bool myGrabStarted = false;    // the cursor moved in the view since the mode started
    bool myGrabViewTurn = false;   // a right drag turning the view during the mouse mode
    bool myGrabPassClick = false;  // a Shift + click let through (a shape added / removed)
    bool myGrabHasAngle = false;   // rotation: the first angle read
    Handle(AIS_Shape) myGrabRefLine, myGrabTurnLine;  // rotation / revolution: 0° and the angle
    void showGrabLines(const gp_Pnt& at, const gp_Dir& axis, const gp_Vec& reference, double degrees, double length);
    void clearGrabLines();
    /// Origin/OX, OY or OZ (index 0, 1, 2): the axis along X / Y / Z, found in the Origin
    /// folder by its direction (OX, else OX.org, OX.org.org...), created there if none is.
    Part* originAxis(int index);
    void endGrab();
    QJsonArray myGrabStartValues;  // the panel's values when the mouse mode started (Esc: back to them)
    void updateGrab(const QPoint& pixel, bool snap);
    QPoint cursorPixel() const;
    /// Snapping (Ctrl held during mouse operations): round step adapted to the
    /// zoom, 1, 2 or 5 x 10^n, about kSnapPixels on screen.
    double snapStep() const;
    bool handleGrabEvent(QObject* watched, QEvent* event);
    bool cursorRay(const QPoint& pixel, gp_Pnt& origin, gp_Dir& direction) const;
    /// free: on the plane facing the camera whatever the constraint (grabConstraint).
    bool grabPosition(const QPoint& pixel, gp_Vec& position, bool free = false) const;
    /// Translation / extrusion: the line the movement keeps to, from the tab (Components:
    /// X / Y / Z if one is pressed; Vector: its edge; Normal: the first face's normal).
    std::optional<gp_Vec> grabConstraint() const;
    /// X / Y / Z (N, V) in an operation with a mouse mode, adapted to its tab (see the .cpp).
    bool axisKey(int key);
    bool myGrabbing = false;
    int myGrabAxis = -1;      // -1: free (camera plane), 0 / 1 / 2: X / Y / Z
    bool myGrabRotation = false;  // R (rotation) rather than T (translation)
    bool myGrabScale = false;       // Scale with the mouse
    double myGrabScaleBase = 1;     // the cursor's distance to the center for the factor 1 (pixels)
    double myGrabScaleFactor = 1;
    void updateScaleGrab(const QPoint& pixel, bool snap);
    bool myGrabExtrude = false;   // E (extrusion): the vector follows the mouse
    gp_Dir myGrabNormal;          // E: normal of the first face (N constraint, axis 3)
    double myGrabAngle = 0;       // R: accumulated screen angle (radians, counterclockwise)
    double myGrabLastAngle = 0;   // R: screen angle of the cursor at the last update
    void updateRotateGrab(const QPoint& pixel, bool snap);
    gp_Pnt myGrabCenter;      // center of the selection when the grab started
    QPoint myGrabStartPixel;  // cursor position when the grab started

    // Undo / redo (MainWindowUndo.cpp). Every committed change of the scene is
    // a step; operation sessions (transformation panel, T) are one step.
    // Ghosts: objects deleted while parametric objects are made from them, kept unseen (out of the tree,
    // never drawn; saved, undone) as whole objects: their remake (parametric: made again on Update) and
    // their last shape (frozen: an ordinary one, or when its remake fails). The operations find them as the
    // owners of their sub-shapes (Fillet, Split...), first during a remake (`myRemakeOwners`). Forgotten
    // when nothing depends on them any more.
    void removeParts(const std::vector<Part*>& parts);
    bool myPruneDeferred = false;  // several objects being deleted: the ghosts forgotten once, after
    bool myForgettingGhosts = false;  // pruneGhosts: a ghost really deleted (not made a ghost again)
    std::vector<const Part*> myRemakeOwners;  // the ghosts a remake works on: owners before the others
    class QPushButton* myGhostsButton = nullptr;
    // The Tree's filter (MainWindowTreeFilter.cpp): rules all to be met, applied on OK / Refresh only; what is made
    // afterwards stays in sight (not in myTreeFilterSeen). Rule types: Lineage (uids, ancestors, descendants), Kind and
    // State (chosen: any of them), Name (text: part of the name, or a pattern with * ?).
    struct TreeFilterRule {
        QString type;
        bool active = true;
        std::vector<qint64> uids;
        bool ancestors = true, descendants = true;
        QStringList chosen;
        QString text;
    };
    std::vector<TreeFilterRule> myTreeFilter;
    bool myTreeFilterOn = false;
    std::set<qint64> myTreeFilterSeen, myTreeFilterKept;
    QWidget* myFilterOffRow = nullptr;  // Filter
    QWidget* myFilterOnRow = nullptr;   // Edit filter, Refresh filter, Reset filter
    QPointer<class QDialog> myTreeFilterDialog;
    void editTreeFilter();
    void applyTreeFilter();
    void resetTreeFilter();
    std::vector<qint64> selectedUids();  // the objects selected, in the tree or in a view (a sub-shape: its object)
    void filterLineage(const std::vector<qint64>& uids);
    /// The objects these are made from (ancestors) and / or made from them (descendants), these included.
    std::set<qint64> lineageOf(const std::vector<qint64>& uids, bool ancestors, bool descendants) const;
    /// A row hidden: a Part's piece, out of the filter, or a ghost while Show ghosts is up.
    bool treeRowHidden(const Part* p) const;
    void refreshTreeFolders();
    /// Ghosts no longer in the tree: hidden in every view (seen only while their row is). True if one was shown.
    bool hideGhostsOutOfTree();
    std::function<void()> myFitTreeButtons;  // the tree's buttons: full text or icon only, by the room they have
    /// A refusal or an error, said in a window (never only in the status bar, easily missed).
    void showError(const QString& text);
    class QMessageBox* myErrorBox = nullptr;
    QString studyFolder() const;
    void hideAll();
    void applyDefaultSettings();
    void applyViewCube();
    void syncCarrierConnections();
    void setSelectionHighlighted(bool on);  // in the active channel's color
    void refreshGhostTree();
    void makeGhost(Part* p);
    /// A ghost read without its shape (not saved): made again from its recipe (its inputs first).
    bool ensureShape(Part* p, QString& error);
    /// The shape itself, or a deep copy when it shares vertices / edges with an object (a shell of faces taken
    /// from a solid): two objects never share geometry (a sub-shape belongs to one object only).
    TopoDS_Shape ownGeometry(const TopoDS_Shape& shape, const Part* except = nullptr);
    QJsonObject myRemakeResolved;  // the last remake's inputs as found (numbers and looks now)
    /// Whether a parametric object (or a ghost needed by one) is made from this uid.
    bool isRemakeInput(qint64 uid) const;
    void pruneGhosts();
    void readGhosts(const QJsonArray& ghosts);
    // The study's parameters (Parameters panel): a name and an expression (numbers, other parameters,
    // functions); its value computed (error: why not).
    struct Parameter {
        QString name, expression;
        double value = 0;
        QString error;
        bool empty = false;    // no value (its expression empty, or it uses an empty one): what uses it is empty too
        bool isPublic = true;  // shown when the study is a library entry being imported
    };
    std::vector<Parameter> myParameters;
    QDockWidget* myParametersDock = nullptr;
    QTableWidget* myParametersTable = nullptr;
    bool myFillingParameters = false;
    bool myParametersRefreshQueued = false;
    void createParametersPanel(QDockWidget::DockWidgetFeatures features);
    // The library (MainWindowLibrary.cpp): entries = studies (*.cdos) in one folder of the disk and its sub-folders.
    struct PartContent;
    struct LibraryEntry {
        struct Param {
            QString name, expression;
            double value = 0;
            bool ok = false, used = false, isPublic = true;
        };
        qint64 stamp = 0;  // the file's time when read
        QString error;     // why it cannot be imported
        std::shared_ptr<PartContent> content;  // what it gives as a Part
        std::vector<Param> params;
    };
    struct LibraryBuild {
        QString path;
        QStringList sets;
        QString key;
    };
    QDockWidget* myLibraryDock = nullptr;
    QTreeWidget* myLibraryTree = nullptr;
    class QFileSystemWatcher* myLibraryWatcher = nullptr;
    bool myLibraryRefreshQueued = false, myLibraryFilling = false;
    QString myLibraryNewFolder;
    std::map<QString, std::shared_ptr<LibraryEntry>> myLibraryCache;
    std::map<QString, std::shared_ptr<PartContent>> myLibraryResults;  // made again with parameters: key -> it
    std::map<QString, QString> myLibraryFailures;               // key -> why not
    class QProcess* myLibraryProcess = nullptr;  // the Cadeos making entries (--library-worker), kept open
    bool myLibraryBusy = false;                   // making one
    QString myLibraryWanted, myLibraryOut, myLibraryOutput;  // its key, its file, what it said so far
    void readLibraryWorker(bool stopped = false);
    std::unique_ptr<QTemporaryDir> myLibraryTemp;
    LibraryBuild myLibraryPending;
    QTableWidget* myLibraryParams = nullptr;  // the import's parameters
    QString myLibraryParamsEntry;
    // Parts (PrimKind::PartFile, MainWindowPartFile.cpp): another study's content as one object.
    struct PartContent {
        std::vector<std::unique_ptr<Part>> pieces;  // what its Part view shows (placed as there)
        std::vector<std::unique_ptr<Part>> joints;  // its mates between them (Fix: a Rigid joint between the fixed ones)
        qint64 anchor = 0;  // the piece giving the Part's place (its first fixed one, else its first)
        std::set<qint64> base;  // its fixed pieces there (here: they move as little as they can)
        int view = 1;       // its Part view (the pieces' looks there)
        QJsonArray parameters;  // its parameters (name, expression, public)
        QStringList usedNames;  // the names its objects' values use (its parameters used or not)
        QString error;
    };
    std::shared_ptr<PartContent> myPartPreview;  // Insert part: what OK makes
    QString myPartPreviewPath;  // the entry myPartPreview was made from (shown while other values are being made)
    bool myLibrarySync = false; // OK of Insert part: the entry made with its values now, not in the background
    int myLoadedPartView = 1;  // headless: the opened study's Part view (its layout is not laid out)
    class QFileSystemWatcher* myPartFileWatcher = nullptr;
    int partViewId() const;
    static std::shared_ptr<PartContent> readPartContent(const QString& file);
    std::shared_ptr<PartContent> buildPartContent(const QString& file, const QStringList& sets, QString& error);
    static bool isPartPiece(const Part* p);  // a piece or a joint of a Part
    Part* partFileOf(const Part* p) const;   // the Part it belongs to
    std::vector<Part*> partFilePieces(const Part* part, bool joints) const;
    void syncPartFileShape(Part* part);
    Part* mateBody(Part* p) const;
    QString partFilePath(const Part* part) const;
    QJsonObject partFileLink(const QString& file, const QJsonObject& params, qint64 anchor) const;
    static std::unique_ptr<Part> partFileCopy(const Part& from, int view);
    void placePartContent(Part* part, const PartContent& content, const gp_Trsf& frame, const std::map<qint64, Part*>& reuse);
    Part* insertPartFile(const PartContent& content, const QString& file, const QJsonObject& params, const gp_Trsf& frame,
                         const QString& name, QTreeWidgetItem* folder);
    gp_Trsf partFileFrame(const Part* part) const;
    bool updatePartFile(Part* part, QString& error, std::shared_ptr<PartContent> content = nullptr);
    void editPartParameters(Part* part);
    static const std::vector<std::array<QString, 3>>& demoList();
    /// Cadeos's demos (<place>/Demos/<title>.cdos) and its own entries (Foils...) in the library: written when missing, again when
    /// Cadeos brings another version and the user did not change the copy.
    void installDemos(const QString& place);
    void checkPartFiles();
    void followPartFiles();
    void editPartFile(const Part* part);
    /// Why these cannot be changed (moving: moved) here, or empty: a Part or its pieces (changed in its own study,
    /// only moved here), a ghost (a state kept for what is made from it: restored first).
    QString sealedRefusal(const std::vector<Part*>& parts, bool moving = false) const;
    std::unique_ptr<class QLockFile> myLogLock;  // the log file held (another Cadeos takes another one)
    bool myHeadless = false;  // --library-build: no window, errors on the error output
    void createLibraryPanel(QDockWidget::DockWidgetFeatures features);
    QString libraryPlace() const;
    QString selectedLibraryFolder() const;
    void refreshLibrary();
    void queueLibraryRefresh();
    void newLibraryFolder(const QString& in);
    void saveToLibrary(const QString& folder);
    bool writeLibraryEntry(const Part* leaf, const QString& path, QString* error);
    std::shared_ptr<LibraryEntry> libraryEntry(const QString& path);
    void fillLibraryParams(const LibraryEntry& entry, const QString& path);
    void requestLibraryBuild(const QString& path, const QStringList& sets, const QString& key);
    bool computeLibraryImport(TopoDS_Shape& shape, PrimKind& kind, QString& baseName, QString& need, QString& error);
    gp_Trsf libraryImportFrame(QString& error) const;
public:
    bool isLibraryEntry(const QString& path) const;
    void startLibraryImport(const QString& path, QTreeWidgetItem* folder = nullptr);
    int buildLibraryEntry(const QString& path, const QStringList& sets, const QString& out);  // --library-build
    int libraryWorker();  // --library-worker
private:
    /// The values again (each after those it uses; a loop: an error), then the table.
    void recomputeParameters();
    bool parameterValue(const QString& name, double& value) const;
    void refreshParametersTable();
    void parameterCellChanged(int row, int column);
    /// Where a parameter is used: other parameters, parametric objects (their remakes' values).
    QStringList parameterUsers(const QString& name, std::vector<Part*>* objects = nullptr) const;
    void markParameterUsersStale(const QString& name);
    /// Tree rows marked (#ff0055) without selecting them: a parameter's users, the journal's links.
    void markInTree(const std::vector<Part*>& parts);
    /// A journal link clicked: its shapes marked in the tree and the active view (#ff0055), the selection kept
    /// (the same link again: unmarked).
    void showJournalMarks(const std::vector<Part*>& parts, const std::vector<TopoDS_Shape>& shapes, const QString& link);
    void showMarks(const std::vector<TopoDS_Shape>& shapes, bool aboveAll);
    Handle(AIS_Shape) myJournalMarker;
    QString myJournalMarked;
    /// A field's "h = expression": h made or changed (its users out of date).
    void setParameter(const QString& name, const QString& expression);
    QJsonArray parametersJson() const;
    void readParameters(const QJsonArray& list);
    struct SceneState {
        struct Entry {
            bool isCollection = false;
            bool isLabel = false;
            QString labelStyle;
            QString name;  // collection name (label: its text)
            bool active = false;
            bool visible = true;  // collection visibility (view 1)
            std::map<int, bool> views;  // ... in the other views
            bool selectable = true;
            bool locked = false;          // a folder locking its content
            bool expanded = true;         // unfolded in the tree
            QString highlight;            // its name framed in this color (issues 194, 218)
            qint64 uid = 0;               // a folder's or a label's unique id
            std::vector<Part> parts;      // an object: itself (one part)
            std::vector<Entry> children;  // a collection: its content, any depth
        };
        std::vector<Entry> entries;
        // The selection (all channels) is undone too, like in Blender.
        std::array<Channel, 4> channels;
        int activeChannel = 0;
        QString label;  // what made this state (shown as "Undo <label>")
        QJsonArray journal;  // the journal follows undo / redo

        QJsonArray parameters;           // ... and the parameters (name, expression)
    };
    static QString describeChange(const SceneState& before, const SceneState& after);
    QString myNextUndoLabel;  // the next step's name (an operation's), else worked out
    QString myOpTitle;        // the operation open
    static bool sameSceneContent(const SceneState& a, const SceneState& b);
    SceneState captureScene() const;
    void restoreScene(const SceneState& state);
    void noteChange();
    void commitUndoStep();
    void beginUndoGroup();
    void endUndoGroup();
    void resetUndo();
    void undo();
    bool myLastUndoChangedContent = false;  // the last undo changed more than the selection
    bool myLastRedoChangedContent = false;  // (the same for a redo)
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
    void toggleDisplayFlag(int flag);
    void resetSubDisplay();
    void changeDisplay(const std::function<int(int)>& change);
    int currentDisplay() const;
    std::map<Part*, std::vector<Part::SubKey>> selectedDisplaySubs() const;
    void addDisplayMenu(QMenu& menu);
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
    void showDemos();  // Help > Demos
    bool playDemo(const QString& name, QString& error);
    qint64 stepResult(const QJsonObject& result) const;
    void showAbout();

    // Tree <-> 3D view selection sync
    void onTreeSelectionChanged();
    void onViewerSelectionChanged();
    void unselectParameters();
    void onItemChanged(QTreeWidgetItem* item, int column);

    // Properties panel
    void refreshProperties();

    static Part* partOf(QTreeWidgetItem* item);
    static bool isCollection(QTreeWidgetItem* item);
    static bool isLabel(QTreeWidgetItem* item);
    void flattenFolderFlags();
    QTreeWidgetItem* addLabel(const QString& text, const QString& style, QTreeWidgetItem* parent, int index = -1);
    /// A folder's or a label's unique id (the objects' counter, never used again; 0: none yet).
    static qint64 itemUid(const QTreeWidgetItem* it);
    static void setItemUid(QTreeWidgetItem* it, qint64 uid);
    void giveItemUids();  // to the folders and labels without one (an older study)
    /// The row under the cursor in the tree: what it shows in the active view drawn in the hover color (and its row
    /// washed in it); null: nothing.
    void treeHovered(QTreeWidgetItem* item);
    Handle(AIS_Shape) myTreeHoverMarker;
    QTreeWidgetItem* folderByUid(qint64 uid) const;
    QTreeWidgetItem* newLabel(QTreeWidgetItem* at, bool inside = false);
    bool askLabelStyle(QJsonObject& style, bool own);
    void editLabelStyle(QTreeWidgetItem* label);
    QTreeWidgetItem* itemOf(const Handle(AIS_InteractiveObject)& obj) const;
    QTreeWidgetItem* itemFor(const Part* part) const;  // the object's tree item
    void buildItemIndex() const;
    mutable std::unordered_map<const Part*, QTreeWidgetItem*> myItemOfPart;
    mutable std::unordered_map<const void*, QTreeWidgetItem*> myItemOfAis;
    mutable bool myItemIndexValid = false;
    bool myVisibilityQueued = false;  // an update of the visibility is on its way

    Viewer* myViewer = nullptr;
    QTreeWidget* myTree = nullptr;
    QDockWidget* myDock = nullptr;
    QWidget* myProps = nullptr;
    QVBoxLayout* myPropsLayout = nullptr;
    QDockWidget* myOperationDock = nullptr;  // properties, or the open operation's panel
    QDockWidget* myInfoDock = nullptr;
    // 3D views (docks in myViewArea); myViewer: the active one.
    QMainWindow* myViewArea = nullptr;
    std::vector<Viewer*> myViews;
    std::map<int, std::pair<QColor, QColor>> myViewBackgrounds;
    std::map<int, QSize> myViewSizes;  // views with a size of their own (physical pixels)  // views with their own background (top, bottom)
    std::vector<QDockWidget*> myViewDocks;
    int myViewCounter = 0;
    Viewer* addView(int wantedId = 0);
    // The drawings of the objects (see MainWindow.cpp): one per look, shared by the
    // views showing the object with that look, built when first shown.
    struct Drawing {
        Part::ViewLook look;
        bool tinted = false;  // the active view's, during an operation (preview color, moved)
        std::unique_ptr<Part> shadow;
        std::set<int> views;  // where it is shown (empty: kept for later, not displayed)
    };
    std::map<int, std::vector<Drawing>> myDrawings;  // part id -> its drawings
    // Meshes (Mesh menu): in memory only (the settings are saved in the objects); shown
    // instead of the object's drawing in the views listed.
    struct MeshState {
        std::shared_ptr<const meshview::Mesh> mesh;
        Handle(AIS_InteractiveObject) prs;  // a meshview::Presentation
        std::set<int> views;                // where it is shown
    };
    std::map<int, MeshState> myMeshes;  // part id -> its mesh
    bool myMeshEdges = false;           // the triangles' edges drawn (Mesh menu)
    MeshState* freshMesh(Part* part);   // its mesh if made for its present geometry (else dropped)
    void addToBox(const Part* part, Bnd_Box& box);  // its shape, or an imported mesh's nodes
    /// Assemblies (MainWindowAssembly.cpp): every mate of the study solved, the parts moved (their placements; one
    /// undo step); `extra`: a mate not made yet, taken with them (the panel's test). The report: holds / freedom.
    bool solveMates(QString* report, const QJsonObject* extra = nullptr, bool apply = true);
    TopoDS_Shape mateSubShape(const QJsonObject& ref, Part** owner) const;
    bool isGrounded(const Part* part) const;  // fixed by a Fix part, or locked
    bool partBaseHeld(const Part* piece) const;
    static std::vector<QJsonObject> matePieces(const QJsonObject& mate);
    struct VideoSettings {  // (MainWindowVideo.cpp)
        double from = 0, to = 6, speed = 1, fps = 25;  // seconds of the assembly; its seconds per second of video
        int width = 960;                               // pixels (0: the view's)
        QString path;                                  // .mp4, .webm or .gif
    };
    bool saveVideo(const VideoSettings& v, QString* error, const std::function<bool(int, int)>& progress = {});
    void showVideoDialog();
    bool repointMates(const Part* from, const std::vector<Part*>& pieces);  // a part split: its mates onto the pieces  // one per part ("more": several)
    bool updateTouch(const TopoDS_Shape& shape, const TopoDS_Shape& target, QString& said);  // Touch: shown where it touches
    static QJsonArray placementJson(const gp_Trsf& t);  // a placement as 12 numbers (mates)
    std::shared_ptr<const assembly::Path> beltPath(const QJsonObject& ref, QString* why = nullptr) const;
    mutable std::map<QString, std::shared_ptr<const assembly::Path>> myPaths;  // (by uid and geometry)
    void readMates(const QJsonObject* extra, bool couplings, std::vector<Part*>& parts,
                   std::vector<assembly::Mate>& solved, Bnd_Box& box) const;  // the mates as the solver sees them
    /// An analysis's colored mesh (nodes, triangles, normals; a color per node), drawn while the panel is open.
    void showColorMesh(const std::vector<gp_Pnt>& nodes, const std::vector<std::array<int, 3>>& triangles,
                       const std::vector<gp_Dir>& normals, const std::vector<QColor>& colors);
    /// The 3D views not drawn while many objects change one by one (Update, out-of-date marks), drawn once at the
    /// end (nested: only the outermost resume draws them).
    void pauseViews();
    void resumeViews(bool draw = true);  // draw false: the caller draws them
    int myViewsPaused = 0;
    void dropMesh(int partId);
    /// added: sub-shapes meshed on their own just now, over its present mesh (kept), when it has one.
    bool computeMesh(Part* part, QString* error, const std::vector<meshview::Local>* added = nullptr);
    void displayMesh(Part* part, const std::set<int>& views);
    void toggleMesh(Part* part);  // the tree's mesh column
    /// Show / Hide mesh (menus): in the active view; never meshed objects are left as they are.
    void setMeshesShown(const std::vector<Part*>& parts, bool shown);
    void renameView(Viewer* view);
    void setFullScreenView(bool on);
    bool myMiddleClickOk = false;  // preference: a middle click (no drag) does OK in operations
    QPoint myMiddlePress;
    void setViewAntialiasing(Viewer* view, bool on);  // the view and its bar's button
    bool myFullScreen = false;
    QByteArray myFullScreenState, myFullScreenViewArea;  // the window and the views as they were
    bool myFullScreenWasMaximized = false;
    int meshStateOf(Part* part);  // icons::meshState
    void applyTriangulate(std::set<int>& changed);
    /// Clear mesh (Mesh menu): the objects lose their mesh and their settings (their sub-shapes'
    /// too), the sub-shapes their own (meshed with the object's again). Triangulate open: its Shapes,
    /// otherwise the selection.
    void clearMeshes();
    /// Meshed before (settings of its own or of sub-shapes).
    static bool hasMeshSettings(const Part* part) { return !part->meshSettings.isEmpty() || !part->meshLocal.isEmpty(); }
    /// Its sub-shapes meshed on their own, in its geometry.
    std::vector<meshview::Local> meshLocals(const Part* part) const;
    /// What an object or a sub-shape is meshed with (a sub-shape: its own, else its object's); empty: never meshed.
    QJsonObject meshSettingsOf(const TopoDS_Shape& shape) const;
    TopoDS_Shape myTriangulateShown;  // Triangulate: the shape whose settings the panel shows
    /// Triangulate: after meshing, the selection (the field) is not highlighted (the mesh is seen),
    /// until the field changes (these: its shapes then).
    bool myMeshedUnhighlighted = false;
    std::vector<TopoDS_Shape> myMeshedShapes;
    static QString subShapeTypeName(TopAbs_ShapeEnum type);  // "face", "edge"...
    void showMeshingProblems(const std::vector<qint64>& uids);
    void publishUnmeshedFaces(const std::vector<qint64>& uids);
    void refreshMeasureArrows(bool force = false);
    QTimer* myArrowTimer = nullptr;
    /// The meshes of an exported item (an object, a folder's objects), placed: an object's own
    /// mesh in memory as it is, the others meshed with `others` (export options, not kept).
    bool importPointCloud(const QString& file, QString* error);  // Import: a CSV of points (X Y or X Y Z) -> one object
    bool meshedTriangles(QTreeWidgetItem* item, const meshview::Settings& others, meshexport::Triangles& out,
                         QStringList& failed);
    int activeViewId() const;
    /// Where an object is shown (itself and its folders, view by view), and so
    /// which drawings it needs; `item`: its tree item (found if null).
    void updateDrawings(Part* part, QTreeWidgetItem* item = nullptr);
    void syncShadows(Part* part);
    void removeShadows(int partId);
    std::vector<Handle(AIS_Shape)> allPresentations(Part* part);
    void displayDrawing(Part* drawing, const std::set<int>& views, bool interactive);
    void connectViewer(Viewer* view);
    void setActiveView(Viewer* view);
    void updateCenterActions();
    void updateActiveFrame();  // the active 3D view framed (several views)
    void logSelectionModes(const QString& why);
    QAction* myPickCenterAct = nullptr;
    QAction* myResetCenterAct = nullptr;
    std::vector<QAction*> myCenterModeActs;  // View menu: the rotation modes
    QAction* myFrontAct = nullptr;
    QAction* myCircleAct = nullptr;    // counts of the selection's sub-shapes
    std::vector<QLabel*> myInfoValues;
    QLabel* myInfoDetails = nullptr;  // points / vectors: coordinates
    QString myInfoMeasureKey;  // the selection whose measures were asked for (issue 192)
    std::vector<std::pair<QString, QString>> myInfoMeasureRows;  // ... computed for this selection (issue 219)
    QString myInfoMeasureRowsKey;
    QString infoSelectionKey();
    void updateInfo();
    void scheduleStatusCounts();  // updateStatusCounts soon (once for many changes)
    void updateStatusCounts();
    QLabel* myStatusCounts = nullptr;
    QTimer* myStatusTimer = nullptr;
    QVBoxLayout* myOperationLayout = nullptr;
    QScrollArea* myPropsScroll = nullptr;
    OperationPanel* myPanel = nullptr;                     // open operation panel (any)
    QAction* myExportAct = nullptr;
    std::set<Part*> myTinted;  // moved objects shown in the preview color
    void setTinted(Part* part, bool tinted);
    std::vector<std::pair<Part*, gp_Trsf>> myTransformed;  // objects and their placement
                                                           // when the panel was opened
    QAction* myHoverAct = nullptr;
    QTimer* myLayoutTimer = nullptr;
    /// Copied objects and folders (a snapshot taken by Ctrl+C), or what Ctrl+X
    /// will move (object ids and folder paths, looked up again on Ctrl+V).
    struct ClipNode {
        std::unique_ptr<Part> part;  // null: a folder (or a label)
        bool label = false;
        QString style;  // a label's
        QString name;
        bool visible = true, selectable = true;
        std::map<int, bool> views;
        std::vector<ClipNode> children;
    };
    std::vector<ClipNode> myClipboard;
    std::vector<int> myCutParts;
    std::vector<std::vector<int>> myCutFolders;
    QTreeWidgetItem* myActiveCollection = nullptr;  // receives new objects; null = tree root

    // Numeric keypad view shortcuts, handled in eventFilter(): Qt on Linux does
    // not match shortcuts that use Qt::KeypadModifier.
    // Keyboard navigation (FPS-like) on the physical W A S D keys, whatever the
    // layout: A / D pan left / right, W / S zoom in / out, Shift: faster.
    bool handleNavigationKey(QEvent* event);
    void navigationTick();
    QSet<int> myNavHeld;               // navigation roles whose key is held down
    std::map<int, QKeySequence> myNavKeys;  // navigation role -> key (none by default)
    QKeySequence myClickKey;                // key acting as the left mouse button
    QKeySequence myPanelOkKey, myPanelAgainKey;  // operation panel: OK, OK & Continue
    QKeySequence myPanelOkKey2, myPanelAgainKey2;  // (their second keys)
    /// Keyboard shortcuts: every menu entry, plus keys without menu entries.
    struct ShortcutEntry {
        QString id;        // stable key in the preferences
        QString category;  // menu path ("View", "View/Display mode"...)
        QString label;
        QKeySequence defaultKey;
        QAction* action = nullptr;  // null: a key of its own (navigation, click)
        int role = -1;              // navigation role, or -2 for the click key
    };
    std::vector<ShortcutEntry> myShortcuts;
    // Saved cameras (study): a "Cameras" folder above the tree.
    QTreeWidget* myCameraTree = nullptr;
    QWidget* myCamerasBox = nullptr;  // the Cameras panel's content
    QDockWidget* myCamerasDock = nullptr;
    int cameraKind(const QTreeWidgetItem* item) const;
    QTreeWidgetItem* addCameraItem(QTreeWidgetItem* parent, int kind, const QString& name, const QJsonObject& camera = {});
    void placeCameraItem(QTreeWidgetItem* item);
    void newCameraItem(int kind);  // 1 a folder, 2 a label
    void placeCamerasDock();
    void saveCamera();  // the active view's camera, a new entry
    void applyCamera(QTreeWidgetItem* item);
    void deleteSelectedCameras();
    QJsonArray camerasState() const;
    void restoreCameras(const QJsonArray& cameras);
    void buildShortcutRegistry();
    /// Toolbar labels (preferences "toolbar/..."): none / under / beside the icons, their
    /// font, and each button's own text.
    void applyToolbarLabels();
    void editToolbarLabels(QWidget* parent, const QString& focusId = QString());  // focusId: that button's line
    QString toolbarActionId(QAction* action) const;
    void applyShortcuts();
    void showShortcuts(const QString& focusId = QString());  // focusId: that command's line
    void refreshTooltips();
    QTimer* myNavTimer = nullptr;
    QElapsedTimer myNavClock;
    gp_Pnt myNavOrbitCenter;           // computed when an orbit starts
    bool myNavOrbiting = false;
    bool myNavZooming = false;
    bool myNavShowingZone = false;  // rotation zone circle shown by the keyboard orbit
    bool myNavZoomFollowsCursor = false;  // the zoom started with the cursor in the 3D view

    struct KeypadView {
        Qt::Key key, keyNoLock;
        bool ctrl;
        QAction* action;
    };
    std::vector<KeypadView> myKeypadViews;
    bool handleKeypadView(QKeyEvent* event);
    std::map<DisplayMode, QAction*> myDisplayActions;  // presets
    QAction* myDisplayFlagActs[3] = {};  // Points, Edges, Faces toggles
    QAction* myResetDisplayAct = nullptr;
    std::vector<QAction*> mySelectionActions;  // enabled only when objects are selected
    QAction* myFitSelectionAct = nullptr;
    QAction* myChangeColorAct = nullptr;
    QAction* myTransparencyAct = nullptr;
    QAction* myDeflectionAct = nullptr;
    QAction* myHideAct = nullptr;
    QAction* myShowOnlyAct = nullptr;
    QAction* myActivateOnlyAct = nullptr;
    QAction* myRenameAct = nullptr;
    void fitSelection();
    std::set<TopAbs_ShapeEnum> mySubShapeTypes;  // empty: whole objects are selected
    std::map<TopAbs_ShapeEnum, QAction*> mySubShapeActions;

    std::vector<std::unique_ptr<Part>> myParts;
    std::map<PrimKind, int> myCounters;  // to name Box_1, Box_2...
    int myCollectionCounter = 0;
    bool mySyncing = false;  // prevents selection sync loops
    bool myLoading = false;  // true while a study is being loaded
    bool myDrawingsDeferred = false;  // startup: the objects drawn once the window is shown
    bool myKeepLooks = false;  // inserted objects keep their looks (undo): not only in the active view

    QString myStudyPath;  // file of the current study, empty if never saved
    bool myModified = false;
    QString myDevStudyPath;

    // Sketch mode (MainWindow.cpp, "Sketches"): its own bar of buttons replaces
    // the toolbars; the left button draws, picks or drags on the sketch's plane.
    // The constraint tools are in the order of sketch::Constraint::Type.
    enum class SketchTool {
        None, Point, Segment, Arc, Circle, Rectangle, Ellipse, Spline, BSpline, Bezier,  // drawing tools
        Project, Node, Auxiliary,  // Node: a click on a spline / path adds a node there
        Coincident, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal,
        Distance, HorizontalDistance, VerticalDistance, Radius, Angle, Anchor
    };
    struct SketchPick {
        std::optional<sketch::Ref> ref;  // a point or a curve
        int constraint = -1;             // or a constraint's symbol
    };
    struct SketchPress {  // the left button pressed (no tool): a click or a drag
        QPoint pixel;
        gp_Pnt2d point;
        SketchPick pick;
        sketch::Sketch before;
    };
    void createSketchBar();
    void startSketch();  // the plane and origin first (operation panel)
    void enterSketch(const gp_Ax3& plane, Part* edited);  // the sketch mode
    void editSelectedSketch();
    Part* selectedSketch() const;  // the one selected sketch object, if any
    /// A new sketch object (Sketch_n, or that name) made of this sketch and its shape; added like
    /// any new object (target folder).
    Part* makeSketchObject(const sketch::Sketch& s, const TopoDS_Shape& shape, const std::vector<int>& auxiliary,
                           const QString& name);
    /// A sketch object takes this sketch and its shape (placement reset).
    void updateSketchObject(Part* part, const sketch::Sketch& s, const TopoDS_Shape& shape,
                            const std::vector<int>& auxiliary);
    std::optional<gp_Ax3> mySketchPlaneChoice;  // New sketch's panel: its plane and origin
    Part* mySketchEdited = nullptr;  // a sketch object edited again (hidden meanwhile)
    void finishSketch(bool accept);
    void setSketchTool(SketchTool tool);
    void saveViewImage(Viewer* view);
    void selectInContact();
    void selectFolderContent(const std::vector<QTreeWidgetItem*>& folders);
    std::vector<QTreeWidgetItem*> selectedFolders() const;
    bool myKeepMenuSelection = false;
    bool myTreeIconPress = false;  // a press on a tree icon column: the mouse is ignored until released  // a context menu action made the selection: not restored
    bool isLocked(const Part* part) const;  // itself or a folder above it
    bool isOriginPart(const Part* part) const;  // O, OX, OY, OZ, OXY, OYZ, OZX of the Origin folder: locked for good
    QStringList lockedAmong(const std::vector<Part*>& parts) const;
    QStringList lockedTouched() const;
    bool refuseLocked();
    double filletScale() const;
    /// failed: the files not imported and why (none: a message box says it).
    void importFiles(const QStringList& files, QStringList* failedOut = nullptr);
    bool myComputeOnOk = false;  // the preview off: the result computed for OK
    void removeSources(const std::vector<TopoDS_Shape>& sources, Part* keep);
    // Fillet: the contours' tables (variable radius) and their marks in the view.
    QWidget* myFilletTables = nullptr;
    void rebuildPointRadii(const QStringList& keys, const std::vector<QString>& titles);
    QStringList myFilletKeys;  // the contours shown (first edge's index)
    std::map<QString, std::vector<std::pair<QString, QString>>> myFilletRows;  // contour -> (position, radius) texts
    std::set<QString> myFilletEdited;  // the contours whose table was changed (the others: the uniform radius)
    // Fillet, chamfer: each contour's values from the recipe (Edit, Update), in the contours' order, given
    // to the contours once found.
    QJsonArray myContourRestore;
    void rebuildFilletTables(const QStringList& keys, const std::vector<QString>& titles);
    void showFilletMarks(const std::vector<build::FilletContour>& contours,
                         const std::vector<std::vector<std::pair<double, double>>>& laws, bool points);
    // The marks an operation draws besides its preview (fillet contours, chamfer faces, orientation
    // arrows): active view only, on top, never selectable; all removed at each update (updateOp) and
    // when the operation ends.
    std::vector<Handle(AIS_InteractiveObject)> myOpMarks;
    // Orientation shown on selected objects / sub-shapes: their arrows (and normals) drawn again in the
    // selection color, over the others (active view).
    Handle(AIS_Shape) myOrientationSelected;
    void updateOrientationSelected();
    Handle(AIS_Shape) addOpMark(const TopoDS_Shape& shape, const Quantity_Color& color, double width,
                                int mode = AIS_WireFrame);
    void clearOpMarks();
    std::map<Part*, std::map<int, quint32>> myDraftFaceColors;  // Draft analysis: per object, its faces' colors
    void applyDraftColors();
    void selectByName(const QString& name);  // a shape named in a result (Box_1:edge_3): selected  // an operation panel's error, in the popup too
    qint64 myExampleEdit = 0;
    int myMateKind = -1;  // Assembly: the mate kind of the button clicked (Mate: the panel's choice)  // Try it: the result to open by Edit once the example is made
    /// A color map's color at f (0..1): 0 Cool to warm (ParaView's), 1 Rainbow, 2 Viridis.
    static QColor colormapColor(int map, double f);
    static Handle(Prs3d_ShadingAspect) colorMapShading();  // unlit (the shading baked into the colors)
    static QColor shadedColor(const QColor& c, const gp_Dir& normal);
    /// The color map's legend (a bar with its values, the view's lower left).
    static Handle(AIS_InteractiveObject) colorLegend(const QString& title, double low, double high, int map);
public:
    /// An analysis object's drawings (combs, normals, a color map and its legend), built from its shape and settings
    /// (Part::analysis) in that color (a color map keeps its colors); its old ones removed. lines: its values.
    static std::vector<Handle(AIS_InteractiveObject)> analysisMarks(Part& part, const Quantity_Color& color,
                                                                    QList<QPair<QString, QString>>* lines = nullptr,
                                                                    QString* why = nullptr);
private:
    // Chamfer: a one-row table per contour in each tab (Symmetric, Two distances,
    // Distance and angle), the texts typed kept per contour.
    struct ChamferValues {
        QString distance, distance1, distance2, distanceA, angle;
        bool otherFace = false;  // Distance and angle: the distance on the other face
    };
    QWidget* myChamferSides[3] = {nullptr, nullptr, nullptr};
    std::map<QString, ChamferValues> myChamferValues;
    ChamferValues myChamferLast;  // a new contour takes the last values typed
    void rebuildChamferSides(const QStringList& keys, const std::vector<QString>& titles);
    std::optional<gp_Pnt> grabAnchor();
    void reanchorGrab(const std::optional<gp_Pnt>& start);
    std::optional<gp_Pnt> myGrabPanAnchor;
    void toggleTreeColumn(QTreeWidgetItem* item, int column);
    void toggleFront();
    void sketchRegion(const std::vector<QPoint>& corners, bool box);
    void applyBackground(Viewer* view);
    QJsonObject viewsState() const;
    void closeExtraViews();
    void setViewSize(Viewer* view, const QSize& size);
    void chooseViewSize(Viewer* view);
    void restoreViews(const QJsonObject& state);
    void chooseViewBackground(Viewer* view);
    void faceSketchPlane();  // the active view faces the sketch's plane
    void setSketchAuxiliary(const std::vector<int>& elements);
    bool sketchPlanePoint(const QPoint& pixel, gp_Pnt2d& point) const;
    double sketchPixelDistance(const gp_Pnt2d& p, const QPoint& pixel) const;
    /// external: the point was snapped to something outside the sketch.
    bool sketchPointAt(const QPoint& pixel, gp_Pnt2d& point, std::optional<sketch::Ref>* snapped, bool* external = nullptr);
    SketchPick sketchPick(const QPoint& pixel) const;
    void sketchMoved(const QPoint& pixel);
    void sketchClicked(const QPoint& pixel);
    void sketchReleased(const QPoint& pixel);
    void sketchDoubleClicked(const QPoint& pixel);
    void dragSketch(const QPoint& pixel);
    void sketchEndChain();
    void sketchEscape();
    void projectIntoSketch(const QPoint& pixel);
    void tryConstraint();
    bool askSketchValues(const QString& title, std::vector<std::pair<QString, double>>& values, bool* measure,
                         std::vector<QString>* expressions = nullptr);
    /// Sketch dimensions given by parameters: their values again, the sketches solved and rebuilt (their
    /// parametric children out of date).
    void followParameters();
    bool sketchPlaneFrom(const TopoDS_Shape& face, const TopoDS_Shape& origin, const TopoDS_Shape& xEdge,
                         const TopoDS_Shape& yEdge, gp_Ax3& plane, QString& error);
    QJsonObject myPendingPlaneSource;  // New sketch: where its plane comes from (given to the sketch drawn)
    /// A reference {uid, type, index} made again into its shape (an object or a ghost); null with the reason.
    TopoDS_Shape shapeOfRef(const QJsonObject& ref, QString& error);
    /// A parametric sketch made again: its plane, projected edges and anchors from their sources, solved.
    bool remakeSketch(Part* part, QString& error);
    bool myKeepReferences = false;  // number fields keep references whatever the mode (sketch dimensions)
    void editSketchConstraint(int index);
    Handle(PrsDim_Dimension) sketchDimension(const sketch::Constraint& constraint, const Quantity_Color& color);
    QAction* mySketchMeasureAct = nullptr;
    QAction* myEditSketchAct = nullptr;

    void deleteSketchSelection();
    void pushSketchUndo();
    void sketchChanged();
    void updateSketchStatus();
    void updateSketchDisplay();
    bool handleSketchKey(QEvent* event);
    bool mySketching = false;
    sketch::Sketch mySketch;
    QTreeWidget* mySketchTree = nullptr;  // the sketch's elements and constraints, while sketching
    // While sketching: tabs over the trees, the study's (Tree: its buttons, find field and tree) and the sketch's.
    QDockWidget* mySketchDock = nullptr;
    QWidget* myTreePage = nullptr;
    bool projectSelectionIntoSketch();
    void projectVertexIntoSketch(const TopoDS_Vertex& vertex, const Part* owner);  // a point, anchored
    bool projectEdgeIntoSketch(const TopoDS_Edge& edge, const Part* owner, QString& why);
    // While sketching, Ctrl+Z undoes the last change, the sketch's or the study's (an eye, a deletion...): their order
    // ('S' a step of the sketch, 'T' one of the study).
    std::vector<char> mySketchUndoOrder;
    QWidget* myTreeButtons = nullptr;     // New folder, New label (hidden while sketching)
    QString mySketchTreeKey;              // what the sketch's tree shows (rebuilt when it changes)
    void syncSketchTree();
    void sketchTreeSelectionChanged();
    void sketchTreeClicked(QTreeWidgetItem* item);
    sketch::Ref sketchTreeRef(QTreeWidgetItem* item) const;
    QString sketchElementName(int element) const;
    QString sketchRefName(const sketch::Ref& ref) const;
    std::vector<sketch::Sketch> mySketchUndo;  // Ctrl+Z inside the sketch
    std::vector<sketch::Sketch> mySketchRedo;  // Ctrl+Y: what Ctrl+Z undid
    std::vector<char> mySketchRedoOrder;       // (like mySketchUndoOrder: 'S' the sketch's, 'T' the study's)
    int mySketchFreedom = 0;
    sketch::Fixedness mySketchFixed;  // what is drawn green
    SketchTool mySketchTool = SketchTool::Segment;
    std::vector<gp_Pnt2d> mySketchClicks;      // the points of the element being drawn
    std::vector<std::optional<sketch::Ref>> mySketchClickRefs;  // ...and what each was snapped to
    std::vector<bool> mySketchClickExternal;  // ...or snapped outside the sketch (an anchor)
    std::vector<QJsonObject> mySketchClickSources;  // ...what it was snapped to (the anchor's source)
    std::optional<gp_Pnt2d> mySketchChainStart;  // the first point of the current line
    std::optional<gp_Pnt2d> mySketchCursor;     // the cursor on the plane (snapped)
    std::optional<SketchPick> mySketchHover;    // under the cursor (no tool, constraint tools)
    std::optional<SketchPress> mySketchPress;
    bool mySketchDragging = false;
    QPoint mySketchFirstPixel;  // a rectangle's first corner (a drag makes it too)
    // A path being drawn (Bezier): each clicked node's handle (dragged from it; null: a corner node).
    std::vector<gp_Vec2d> mySketchHandles;
    // Edit on a sketch: its plane only (New sketch's panel); OK puts the sketch there.
    qint64 mySketchPlaneEdited = 0;
    void editSketchPlane(Part* part);
    /// A node (a point) added to the spline or path under the pixel (on an end: one more beyond it), selected; false:
    /// no spline there.
    bool addSplineNode(const QPoint& pixel);
    /// The path of these nodes and handles (straight pieces where a node has no handle).
    static sketch::Element bezierPath(const std::vector<gp_Pnt2d>& nodes, const std::vector<gp_Vec2d>& handles);
    void finishSketchSpline();  // the spline being drawn becomes an element
    std::vector<sketch::Ref> mySketchSelection;  // selected points and curves (no tool)
    QAction* mySketchMergeAct = nullptr;  // Merge splines: two splines selected
    void mergeSelectedSplines();
    std::set<int> mySketchSelectedConstraints;
    std::vector<sketch::Ref> mySketchPicks;      // a constraint tool's picks
    std::vector<std::pair<int, QPoint>> mySketchLabelPixels;  // constraint symbols on screen
    std::vector<std::pair<int, QRectF>> mySketchDimensionBoxes;  // dimensions: their value's box (physical pixels)
    QToolBar* mySketchBar = nullptr;
    // Toolbar tabs (ToolTabs): the main toolbars in tabs, under the menu bar.
    class ToolTabs* myToolTabs = nullptr;
    class QMenuBar* myMenuBar = nullptr;  // (the menu widget is a box holding it and the tabs)
    void setupToolTabs(const std::vector<QToolBar*>& bars);
    void loadToolTabs();
    std::vector<QToolBar*> myCatalogBars;  // the palette's categories (hidden toolbars)
    void saveToolTabs();
    std::vector<QToolBar*> allToolbars() const;  // the window's and the tabs' toolbars
    std::map<SketchTool, QAction*> mySketchToolActs;
    std::vector<QToolBar*> mySketchHiddenBars;  // the toolbars hidden while sketching
    std::vector<QAction*> mySketchKeptActs;     // camera actions, still available while sketching
    std::vector<QAction*> mySketchDisabledActs; // the others, disabled while sketching
    std::vector<Handle(AIS_InteractiveObject)> mySketchShown;
};
