#include <QInputDialog>
#include <QRegularExpression>
#include <optional>
#include <QComboBox>
#include <QCollator>
#include <QDrag>
#include <QJsonDocument>
#include "CadeosVersion.h"
#include "MainWindow.h"
#include "Expression.h"
#include "AgentServer.h"
#include "LineageGutter.h"
#include "Log.h"
#include <limits>
#include <queue>
#include "Build.h"
#include "Icons.h"
#include "KeyboardLayout.h"
#include "ShapeIO.h"
#include "MeshExport.h"
#include "MeshView.h"
#include "Study.h"
#include "Palette.h"
#include "OpPanel.h"
#include <BRepMesh_IncrementalMesh.hxx>
#include <IMeshTools_Parameters.hxx>
#include <StdPrs_ToolTriangulatedShape.hxx>
#include <Prs3d.hxx>
#include <TopTools_MapOfShape.hxx>
#include <AIS_TextLabel.hxx>
#include <AIS_DataMapOfShapeDrawer.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Prs3d_TextAspect.hxx>
#include <Prs3d_ArrowAspect.hxx>
#include <Prs3d_DimensionAspect.hxx>
#include <PrsDim_RadiusDimension.hxx>
#include <PrsDim_AngleDimension.hxx>
#include <PrsDim_LengthDimension.hxx>
#include <gp_Pln.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <Precision.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepLProp_SLProps.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GC_MakeCircle.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2dConvert.hxx>
#include <GeomAPI.hxx>
#include <Geom_Plane.hxx>
#include <GeomProjLib.hxx>
#include <Geom_Circle.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include "Viewer.h"

#include <BRepBndLib.hxx>
#include <ElSLib.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepTools.hxx>
#include <Bnd_Box.hxx>
#include <Graphic3d_Camera.hxx>
#include <QCursor>
#include <QDateTime>
#include <QGuiApplication>
#include <QMouseEvent>
#include <BRep_Builder.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_IsoAspect.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Prs3d_PointAspect.hxx>
#include <TColStd_HArray1OfByte.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Iterator.hxx>
#include <Standard_Version.hxx>
#include <Geom2dAPI_ProjectPointOnCurve.hxx>
#include <Geom_Line.hxx>
#include <GeomAPI_ExtremaCurveSurface.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TColStd_ListOfInteger.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QColorDialog>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QRadioButton>
#include <QProgressDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QJsonArray>
#include <QHeaderView>
#include <QTableWidget>
#include <QLabel>
#include <QToolButton>
#include <Message_ProgressScope.hxx>
#include <Message_ProgressIndicator.hxx>
#include <QTabBar>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScreen>
#include <QFrame>
#include <QAbstractSpinBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QMenu>
#include <QMenuBar>
#include <QBuffer>
#include <QThread>
#include <QStandardPaths>
#include <QSysInfo>
#include <QClipboard>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QScrollArea>
#include <QScrollBar>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QActionGroup>
#include "NumberEdit.h"
#include <QKeySequenceEdit>
#include <QPointer>

namespace {
/// A menu entry's text as the shortcut registry names it (no "&", no key after a tab).
QString cleanMenuText(const QString& text) { return QString(text).remove('&').section('\t', 0, 0).trimmed(); }
constexpr int kRolePart = Qt::UserRole;        // pointer to the Part (objects)
constexpr int kRoleIsColl = Qt::UserRole + 1;  // true for a collection
constexpr int kRoleCollVisible = Qt::UserRole + 2;  // collection: its own visibility
constexpr int kRoleCollSelectable = Qt::UserRole + 3;  // collection: its own selectability
constexpr int kRoleCut = Qt::UserRole + 4;  // waiting to be moved by Ctrl+V (name grayed)
constexpr int kRoleCollViews = Qt::UserRole + 5;  // collection: its visibility in views other than 1 (QVariantMap)
constexpr int kRoleShownIcon = Qt::UserRole + 6;  // the icon set in that column (its cache key): set again only if it changes
constexpr int kRoleOwnerMark = Qt::UserRole + 7;  // its background marks an owner of selected sub-shapes
constexpr int kRoleEmpty = Qt::UserRole + 8;  // an empty object (no vertex): its name grayed
constexpr int kRoleCollLocked = Qt::UserRole + 9;  // collection: locked (its content too)
constexpr int kRoleHighlighted = Qt::UserRole + 11;  // its name framed (issue 194; an object: Part::highlighted)
constexpr int kRoleLabel = Qt::UserRole + 10;  // a text label: its own style (JSON; empty: the default)

// The default look of the labels of the tree (preference "Labels").
QJsonObject gLabelStyle;

/// A label's font and color: its own style over the default one.
static void labelLook(const QString& own, QFont& font, QColor& color) {
    QJsonObject style = gLabelStyle;
    const QJsonObject mine = QJsonDocument::fromJson(own.toUtf8()).object();
    for (auto it = mine.begin(); it != mine.end(); ++it) style[it.key()] = it.value();
    if (style.contains("family")) font.setFamily(style["family"].toString());
    font.setPointSizeF(style["size"].toDouble(font.pointSizeF()));
    font.setBold(style["bold"].toBool(true));
    font.setItalic(style["italic"].toBool(false));
    color = QColor(style["color"].toString("#1e5aa8"));
}

/// Tree names: cut items (Ctrl+X) half way to the background, selected or not.
class CutItemDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    /// The names column scrolled sideways (SceneTree::nameScroll): drawn as wide as it needs.
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const auto* tree = dynamic_cast<const SceneTree*>(option.widget);
        if (tree && index.column() != 0 && tree->drawingNamesOnly()) return;
        if (tree && index.column() == 0 && tree->nameScroll() > 0) {
            QStyleOptionViewItem wide(option);
            wide.rect.setWidth(wide.rect.width() + tree->nameScroll());
            QStyledItemDelegate::paint(painter, wide, index);
            return;
        }
        QStyledItemDelegate::paint(painter, option, index);
        if (const QString lit = index.column() == 0 ? index.data(kRoleHighlighted).toString() : QString(); !lit.isEmpty()) {
            // highlighted (issues 194, 218): its name framed in the color it was given
            QStyleOptionViewItem o(option);
            initStyleOption(&o, index);
            const QStyle* style = o.widget ? o.widget->style() : QApplication::style();
            QRect text = style->subElementRect(QStyle::SE_ItemViewItemText, &o, o.widget);
            text.setWidth(std::min(text.width(), o.fontMetrics.horizontalAdvance(o.text) + 8));
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(QColor(lit), 2));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(text).adjusted(-1, 1, 0, -1), 3, 3);
            painter->restore();
        }
    }
    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyledItemDelegate::updateEditorGeometry(editor, option, index);
        const auto* tree = dynamic_cast<const SceneTree*>(option.widget);
        if (!tree || index.column() != 0 || tree->nameScroll() <= 0) return;
        QRect r = editor->geometry().translated(-tree->nameScroll(), 0);
        const int x0 = tree->columnViewportPosition(0);
        r.setLeft(std::max(r.left(), x0));
        r.setRight(x0 + tree->columnWidth(0) - 1);
        editor->setGeometry(r);
    }

    /// Renaming: the whole name selected, so that typing replaces it.
    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        QStyledItemDelegate::setEditorData(editor, index);
        if (auto* line = qobject_cast<QLineEdit*>(editor))
            QTimer::singleShot(0, line, [line] { line->selectAll(); });
    }

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        if (const QVariant label = index.data(kRoleLabel); label.isValid() && index.column() == 0) {  // (the name column)
            QColor color;
            labelLook(label.toString(), option->font, color);
            for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive})
                option->palette.setColor(g, QPalette::Text, color);
        }
        if (index.data(kRoleEmpty).toBool())
            for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive})
                option->palette.setColor(g, QPalette::Text, QColor(160, 160, 160));
        if (!index.data(kRoleCut).toBool()) return;
        auto mix = [](const QColor& a, const QColor& b) {
            return QColor((a.red() + b.red()) / 2, (a.green() + b.green()) / 2, (a.blue() + b.blue()) / 2);
        };
        QPalette& pal = option->palette;
        for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive}) {
            pal.setColor(g, QPalette::Text, mix(pal.color(g, QPalette::Text), pal.color(g, QPalette::Base)));
            pal.setColor(g, QPalette::HighlightedText,
                         mix(pal.color(g, QPalette::HighlightedText), pal.color(g, QPalette::Highlight)));
        }
    }
};

/// Swallows Return / Enter: a dialog whose default button must not answer them.
class ReturnEater : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if (key == Qt::Key_Return || key == Qt::Key_Enter) return true;
        }
        return QObject::eventFilter(watched, event);
    }
};

/// The sketch's tree: tells when the cursor leaves it (the hover in the view ends).
class SketchTreeWidget : public QTreeWidget {
public:
    std::function<void()> onLeave;

protected:
    void leaveEvent(QEvent* event) override {
        QTreeWidget::leaveEvent(event);
        if (onLeave) onLeave();
    }
};

// Sketch tree item data.
constexpr int kSkKind = Qt::UserRole;            // 0: a point or a curve, 1: a constraint, 2: a heading
constexpr int kSkElement = Qt::UserRole + 1;
constexpr int kSkPart = Qt::UserRole + 2;
constexpr int kSkIndex = Qt::UserRole + 3;       // a pole's index
constexpr int kSkConstraint = Qt::UserRole + 4;

// Physical keys used for keyboard navigation (X11 / evdev key codes): the keys
// labelled W, A, S, D on a QWERTY keyboard (Z, Q, S, D on AZERTY).
// Keyboard navigation roles (keys: Edit > Keyboard shortcuts, none by default).
constexpr int kKeyForward = 0;   // zoom in
constexpr int kKeyLeft = 1;      // pan left
constexpr int kKeyBackward = 2;  // zoom out
constexpr int kKeyRight = 3;     // pan right
constexpr int kKeySpace = 4;     // held: left / right orbit instead of panning
// Shortcut registry roles of the operation panel's buttons.
constexpr int kRolePanelOk = -3;
constexpr int kRolePanelAgain = -4;
constexpr int kRolePanelOk2 = -6, kRolePanelAgain2 = -7;  // (their second keys)
constexpr int kRolePanelCancel = -5;
// M ("mouse"): the left click, by the letter it types (its place differs between
// QWERTY and AZERTY). N is the normal constraint of the E extrusion.
constexpr double kNavPanSpeed = 700.0;        // pixels per second
constexpr double kNavZoomSpeed = 2.5;         // zoom factor per second
constexpr double kNavOrbitSpeed = M_PI / 2;   // radians per second
constexpr double kNavFastFactor = 3.0;        // with Shift
constexpr int kColName = 0;  // tree column (indented)
constexpr int kColEye = 1;   // visibility eye, displayed to the left of the names
constexpr int kColSel = 2;   // "selectable" check mark, right of the eye
constexpr int kColLock = 3;  // padlock: locked (neither changed nor deleted), right of the check mark
constexpr int kColMesh = 4;  // mesh: shown or not in the active view, at the far right


/// Default colors: pure blue for points and lines (vectors, edges, wires, like OZ),
/// light gray otherwise.
/// The color theme (Edit > Preferences > Colors), saved in the preferences.
struct Theme {
    QColor object{"#88878b"};       // new objects (faces, solids...)
    QColor lines{"#0000ff"};        // new points, vectors, edges, wires
    QColor edges{"#000000"};        // edges drawn over shaded objects
    QColor hover{"#00ffff"};        // pre-selection
    // Selection channels 1 to 4 (objects and sub-shapes).
    QColor channels[4] = {QColor("#dd6625"), QColor("#1f9e3a"), QColor("#2f6fe0"), QColor("#c9a400")};
    QColor preview{"#ff00ff"};      // what an operation is making; inputs picked in lists
    QColor backgroundTop{"#cddbff"};     // the 3D views' background, top to bottom
    QColor backgroundBottom{"#698fff"};
};
Theme gTheme;

/// Tree icon: the shape's type (a box is a solid, a vector an edge); measures
/// keep their own.
/// A shape made of shapes of its own kind's parts: compound, compsolid (solids),
/// shell (faces), wire (edges).
static bool isAggregate(const TopoDS_Shape& shape) {
    if (shape.IsNull()) return false;
    const TopAbs_ShapeEnum t = shape.ShapeType();
    return t == TopAbs_COMPOUND || t == TopAbs_COMPSOLID || t == TopAbs_SHELL || t == TopAbs_WIRE;
}

/// A grayed copy of an icon (an empty object): light gray, its shapes still readable.
QIcon grayedIcon(const QIcon& icon) {
    QIcon result;
    for (const QSize& size : icon.availableSizes()) {
        QImage im = icon.pixmap(size).toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < im.height(); ++y)
            for (int x = 0; x < im.width(); ++x) {
                const QColor c = im.pixelColor(x, y);
                const int g = 150 + qGray(c.rgb()) * 90 / 255;  // 150..240
                im.setPixelColor(x, y, QColor(g, g, g, c.alpha()));
            }
        result.addPixmap(QPixmap::fromImage(im));
    }
    return result;
}

/// An icon in a state of the tree: 0 as it is, 1 blue (shown and active), 2
/// faded (shown, inactive: folders), 3 grayed (hidden, or empty). The same
/// pixmaps when selected: the row's background already says it (no blue tint).
QIcon iconVariant(const QIcon& icon, int variant) {
    static std::map<std::pair<qint64, int>, QIcon> cache;
    const auto key = std::make_pair(icon.cacheKey(), variant);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    QIcon result;
    for (const QSize& size : icon.availableSizes()) {
        QImage im = icon.pixmap(size).toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < im.height(); ++y)
            for (int x = 0; x < im.width(); ++x) {
                const QColor c = im.pixelColor(x, y);
                if (c.alpha() == 0) continue;
                const int l = qGray(c.rgb());
                QColor out = c;
                if (variant == 1) {  // dark blue (ink) to light blue (fills)
                    out = QColor(30 + l * (215 - 30) / 255, 64 + l * (230 - 64) / 255, 150 + l * (252 - 150) / 255);
                } else if (variant == 2) {  // halfway to gray
                    out = QColor((c.red() + l) / 2, (c.green() + l) / 2, (c.blue() + l) / 2);
                } else if (variant == 3) {
                    const int g = 150 + l * 90 / 255;  // 150..240
                    out = QColor(g, g, g);
                } else if (variant == 4) {  // dark red (ink) to light red (fills)
                    out = QColor(120 + l * (250 - 120) / 255, 20 + l * (205 - 20) / 255, 20 + l * (205 - 20) / 255);
                } else if (variant == 5) {  // dark orange (ink) to light orange (fills): parametric
                    out = QColor(150 + l * (255 - 150) / 255, 70 + l * (225 - 70) / 255, 0 + l * (180 - 0) / 255);
                }
                out.setAlpha(c.alpha());
                im.setPixelColor(x, y, out);
            }
        const QPixmap pm = QPixmap::fromImage(im);
        result.addPixmap(pm, QIcon::Normal);
        result.addPixmap(pm, QIcon::Selected);
        result.addPixmap(pm, QIcon::Active);
    }
    return cache.emplace(key, result).first->second;
}

/// Whether a shape holds no basic shape at all (no vertex: no edge, face or
/// solid either), like a shell left without faces.
bool isEmptyShape(const TopoDS_Shape& shape) {
    return shape.IsNull() || !TopExp_Explorer(shape, TopAbs_VERTEX).More();
}

/// state: 0 shown, inactive; 1 shown and active (blue; parametric: orange); 2 hidden (grayed); an
/// empty object (no vertex) is grayed too; a stale parametric one shown: red.
QIcon treeIcon(const Part& part, int state = 0) {
    static std::map<std::pair<PrimKind, bool>, QIcon> cache;
    PrimKind kind = part.kind;
    if (!isViewAid(kind) && kind != PrimKind::Sketch && !part.shape.IsNull()) {  // its shape type
        switch (part.shape.ShapeType()) {
            case TopAbs_VERTEX: kind = PrimKind::Point; break;
            case TopAbs_EDGE: kind = PrimKind::Edge; break;
            case TopAbs_WIRE: kind = PrimKind::Wire; break;
            case TopAbs_FACE: kind = PrimKind::Face; break;
            case TopAbs_SHELL: kind = PrimKind::Shell; break;
            case TopAbs_SOLID: kind = PrimKind::Solid; break;
            case TopAbs_COMPSOLID: kind = PrimKind::CompSolid; break;
            default: kind = PrimKind::Compound; break;
        }
    }
    // An empty object (no vertex): its icon grayed.
    const bool empty = !isViewAid(kind) && isEmptyShape(part.shape);
    auto it = cache.find({kind, false});
    if (it == cache.end()) it = cache.emplace(std::make_pair(kind, false), icons::shapeType(kind)).first;
    // Out of date (or its Update failed): orange while shown and active; otherwise the usual blue.
    const bool stale = part.hasRemake() && (part.stale || !part.remakeError.isEmpty());
    return iconVariant(it->second, empty || state == 2 ? 3 : state == 1 ? (stale ? 5 : 1) : 0);
}

Quantity_Color occColor(const QColor& c) {
    return Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB);
}

Quantity_Color defaultColor(PrimKind kind) {
    const bool pointOrLine = kind == PrimKind::Point || kind == PrimKind::Vector ||
                             kind == PrimKind::Edge || kind == PrimKind::Wire || kind == PrimKind::Sketch;
    return occColor(pointOrLine ? gTheme.lines : gTheme.object);
}

TopoDS_Shape emptyCompound() {
    TopoDS_Compound empty;
    BRep_Builder().MakeCompound(empty);
    return empty;
}

/// Compound of all the distinct sub-shapes of the given type.
TopoDS_Shape subShapesOf(const TopoDS_Shape& shape, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, type, map);
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (int i = 1; i <= map.Extent(); ++i) builder.Add(compound, map(i));
    return compound;
}

/// Compound of all the edges of a shape with faces; empty for wireframe or
/// point objects (their lines keep their own color in every display mode).
TopoDS_Shape edgesOf(const TopoDS_Shape& shape) {
    if (!TopExp_Explorer(shape, TopAbs_FACE).More()) {
        TopoDS_Compound empty;
        BRep_Builder().MakeCompound(empty);
        return empty;
    }
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, TopAbs_EDGE, map);
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (int i = 1; i <= map.Extent(); ++i) builder.Add(compound, map(i));
    return compound;
}

// Preferences "Point size", "Edge width", "Isoline width" (pixels).
int gPointSize = 11;
double gEdgeWidth = 1.5;
double gIsoWidth = 1.0;
double gMeshEdgeWidth = 0.5;
double gArrowPixels = 10;          // preference "Measure arrow size": arrows of measures and sketch dimensions (pixels)
double gMeasureArrowLength = 0;    // the measures' arrows in model units for the active view (0: not known yet)  // preference "Mesh edge width": the triangles' edges (Mesh > Triangle edges)
double gSnapPixels = 10;
/// Display precision of the objects without their own (preference, level n: 10^-n).
double gDefaultDeflection = 0.001;  // preference "Snap distance": New point "On click"
double gPreviewLimit = 20000;  // preference "Preview limit": inputs with more vertices get no automatic preview
// Preferences > Operations: how the options of the operation panels start.
struct OperationOptions {
    bool copy = false;
    bool deleteSources = false;
    bool hideParents = false;  // (always for the operations whose result lies over its sources)
    bool showOriginal = true;
    bool preview = true;
    int onTop = 0;  // preview on top: 0 when it has no face, 1 always, 2 never
    int previewDisplay = kShowEdges | kShowFaces;
    double previewLevel = 3;
};
OperationOptions gOptions;
std::function<void()> iconsWhenNarrow(QWidget* row, const std::vector<QPushButton*>& buttons);  // (below)

/// Points are drawn as filled circles, whatever the display mode.
Handle(Prs3d_PointAspect) pointAspect(const Quantity_Color& color) {
    const int kSize = gPointSize;  // pixels (preference)
    const int kRowBytes = (kSize + 7) / 8;
    static Handle(TColStd_HArray1OfByte) bitmap;
    static int bitmapSize = 0;
    if (bitmap.IsNull() || bitmapSize != kSize) {
        bitmapSize = kSize;
        bitmap = new TColStd_HArray1OfByte(0, kSize * kRowBytes - 1, 0);
        const double c = (kSize - 1) / 2.0;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                if ((x - c) * (x - c) + (y - c) * (y - c) <= (c + 0.5) * (c + 0.5))
                    bitmap->ChangeValue(y * kRowBytes + x / 8) |= Standard_Byte(0x80 >> (x % 8));
    }
    return new Prs3d_PointAspect(color, kSize, kSize, bitmap);
}

/// Diamond marker (free ends of wires), in the same bitmap form as pointAspect().
Handle(Prs3d_PointAspect) diamondAspect(const Quantity_Color& color) {
    const int kSize = gPointSize;
    const int kRowBytes = (kSize + 7) / 8;
    static Handle(TColStd_HArray1OfByte) bitmap;
    static int bitmapSize = 0;
    if (bitmap.IsNull() || bitmapSize != kSize) {
        bitmapSize = kSize;
        bitmap = new TColStd_HArray1OfByte(0, kSize * kRowBytes - 1, 0);
        const int c = kSize / 2;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                if (std::abs(x - c) + std::abs(y - c) <= c)
                    bitmap->ChangeValue(y * kRowBytes + x / 8) |= Standard_Byte(0x80 >> (x % 8));
    }
    return new Prs3d_PointAspect(color, kSize, kSize, bitmap);
}

int gIsoLines = 1;  // isolines per face direction in wireframe (preference)
/// View > Connections: edges shared by faces dashed, wire vertices drawn by
/// type (junction: hollow circle, free end: diamond) wherever edges / vertices
/// are drawn. Only the style changes, never what is shown.

/// Color of the edges in wireframe: a dark shade of the object's color, so that
/// they stand out on the light background; edge-only objects with a color of
/// their own (blue vectors...) keep it.
Quantity_Color edgeColor(const Part& part) {
    const bool hasFaces = TopExp_Explorer(part.shape, TopAbs_FACE).More();
    Standard_Real r, g, b;
    part.color.Values(r, g, b, Quantity_TOC_RGB);
    const bool grayish = std::abs(r - g) < 0.05 && std::abs(g - b) < 0.05 && r > 0.5;
    if (!hasFaces && !grayish) return part.color;
    return Quantity_Color(r * 0.3, g * 0.3, b * 0.3, Quantity_TOC_RGB);
}

Quantity_Color fromRgb(quint32 c) {
    return Quantity_Color(((c >> 16) & 0xFF) / 255.0, ((c >> 8) & 0xFF) / 255.0, (c & 0xFF) / 255.0,
                          Quantity_TOC_sRGB);
}

/// Colors of sub-shapes (faces, edges, vertices, solids) on the object's
/// presentation; faces in wireframe while the object is shaded: invisible
/// (fully transparent: still selectable), their edges come from `subEdges`.
constexpr uint16_t kAuxiliaryPattern = PartPresentation::kAuxiliaryPattern;

void applySubAppearance(Part& part) {
    auto colored = Handle(AIS_ColoredShape)::DownCast(part.ais);
    if (colored.IsNull()) return;
    colored->ClearCustomAspects();
    // Connections: faces shared by two solids get twice the isolines (at least 1).
    std::vector<TopoDS_Shape> sharedFaces;
    if ((part.display & kShowConnections) && TopExp_Explorer(part.shape, TopAbs_SOLID).More()) {
        TopTools_IndexedDataMapOfShapeListOfShape solidsOfFace;
        TopExp::MapShapesAndUniqueAncestors(part.shape, TopAbs_FACE, TopAbs_SOLID, solidsOfFace);
        for (int i = 1; i <= solidsOfFace.Extent(); ++i)
            if (solidsOfFace(i).Extent() >= 2) sharedFaces.push_back(solidsOfFace.FindKey(i));
    }
    if (part.subColors.empty() && part.subDisplay.empty() && part.subTransparency.empty() && sharedFaces.empty() &&
        part.dashedEdges.empty())
        return;
    // Auxiliary edges (sketches): "---- - ----" in their color.
    if (!part.dashedEdges.empty()) {
        TopTools_IndexedMapOfShape edges;
        TopExp::MapShapes(part.shape, TopAbs_EDGE, edges);
        for (int index : part.dashedEdges) {
            if (index < 1 || index > edges.Extent()) continue;
            const auto rgb = part.subColors.find({TopAbs_EDGE, index});
            const Quantity_Color color = rgb != part.subColors.end() ? fromRgb(rgb->second) : part.color;
            Handle(Prs3d_LineAspect) dashed = new Prs3d_LineAspect(color, Aspect_TOL_DASH, gEdgeWidth);
            dashed->Aspect()->SetLinePattern(kAuxiliaryPattern);
            colored->CustomAspects(edges(index))->SetWireAspect(dashed);
        }
    }
    for (const TopoDS_Shape& face : sharedFaces) {
        const int isos = std::max(1, 2 * gIsoLines);
        const Handle(AIS_ColoredDrawer)& d = colored->CustomAspects(face);
        d->SetUIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, isos));
        d->SetVIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, isos));
        d->SetIsoOnPlane(true);
    }
    std::map<int, TopTools_IndexedMapOfShape> maps;
    auto sub = [&](int type, int index) -> TopoDS_Shape {
        auto& m = maps[type];
        if (m.IsEmpty()) TopExp::MapShapes(part.shape, TopAbs_ShapeEnum(type), m);
        return index >= 1 && index <= m.Extent() ? m(index) : TopoDS_Shape();
    };
    // Solids first: their faces' own colors then win.
    for (int pass : {0, 1})
        for (const auto& [key, rgb] : part.subColors) {
            if ((key.first == TopAbs_SOLID) != (pass == 0)) continue;
            const TopoDS_Shape s = sub(key.first, key.second);
            if (!s.IsNull()) colored->SetCustomColor(s, fromRgb(rgb));
        }
    // Transparency: solids, then faces (theirs or their solid's); every other
    // face / solid with an aspect of its own keeps the object's.
    TopTools_MapOfShape done;
    for (const auto& [key, value] : part.subTransparency)
        if (key.first == TopAbs_SOLID)
            if (const TopoDS_Shape s = sub(key.first, key.second); !s.IsNull()) {
                colored->SetCustomTransparency(s, value);
                done.Add(s);
            }
    for (const auto& [face, value] : part.faceValues(part.subTransparency))
        if (const TopoDS_Shape s = sub(TopAbs_FACE, face); !s.IsNull()) {
            colored->SetCustomTransparency(s, value);
            done.Add(s);
        }
    if (part.transparency > 0) {
        std::vector<TopoDS_Shape> others;
        for (AIS_DataMapOfShapeDrawer::Iterator it(colored->CustomAspectsMap()); it.More(); it.Next()) {
            const TopAbs_ShapeEnum t = it.Key().ShapeType();
            if ((t == TopAbs_FACE || t == TopAbs_SOLID) && !done.Contains(it.Key())) others.push_back(it.Key());
        }
        for (const TopoDS_Shape& s : others) colored->SetCustomTransparency(s, part.transparency);
    }
    if (part.display & kShowFaces)  // faces not showing their face: invisible, still selectable
        for (const auto& [face, flags] : part.faceModes())
            if (!(flags & kShowFaces)) {
                const TopoDS_Shape s = sub(TopAbs_FACE, face);
                if (!s.IsNull()) colored->SetCustomTransparency(s, 1.0);
            }
}

/// Edges shared by faces of a shell (connectivity check): "---- - ----", a
/// long dash and a dot (16 pixels: 12 on, 1 off, 2 on, 1 off).
constexpr uint16_t kSharedEdgePattern = PartPresentation::kSharedEdgePattern;

/// Deviation angle following the coefficient (20° at the default 0.001), so
/// that a coarse precision is coarse on curved faces too.
double deviationAngle(double coefficient) {
    return std::clamp(20.0 * std::sqrt(coefficient / 0.001), 1.0, 60.0) * M_PI / 180;
}

/// Faces with a display precision of their own (Part::subDeflection): the
/// shape is meshed here (the presentations do not mesh it then), the coarsest
/// faces first, so that the edges they share with finer ones end up fine.
/// Already meshed finely enough: nothing is done (BRepTools::Clean first to
/// mesh again).
void meshSubDeflection(Part& part) {
    if (part.subDeflection.empty() || part.shape.IsNull()) return;
    const auto own = part.faceValues(part.subDeflection);
    const double objectCoef = part.deflection > 0 ? part.deflection : gDefaultDeflection;
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(part.shape, TopAbs_FACE, faces);
    std::map<double, TopoDS_Compound, std::greater<double>> groups;  // coarse first
    BRep_Builder builder;
    for (int f = 1; f <= faces.Extent(); ++f) {
        const auto it = own.find(f);
        const double coef = it != own.end() && it->second > 0 ? it->second : objectCoef;
        auto [group, isNew] = groups.try_emplace(coef);
        if (isNew) builder.MakeCompound(group->second);
        builder.Add(group->second, faces(f));
    }
    Bnd_Box box;
    BRepBndLib::Add(part.shape, box);
    const double chord = part.ais.IsNull() ? 0.1 : part.ais->Attributes()->MaximalChordialDeviation();
    for (const auto& [coef, compound] : groups) {
        IMeshTools_Parameters params;  // on every core; Stop can interrupt it
        params.Deflection = Prs3d::GetDeflection(box, coef, chord);
        params.Angle = deviationAngle(coef);
        params.InParallel = Standard_True;
        const BRepMesh_IncrementalMesh mesh(compound, params, build::progress());
        if (mesh.IsModified()) part.meshChanged = true;
    }
}

/// The shape meshed at the precision of its drawings, on every core (the
/// presentations would mesh it on one); faces with a precision of their own:
/// meshSubDeflection. Marks the geometry to be saved again with its mesh.
void meshForDisplay(Part& part) {
    DLOG_SLOW("meshForDisplay");
    if (part.shape.IsNull() || part.ais.IsNull() || !part.subDeflection.empty()) return;
    if (!TopExp_Explorer(part.shape, TopAbs_FACE).More()) return;
    const Handle(Prs3d_Drawer)& drawer = part.ais->Attributes();
    const double deflection = StdPrs_ToolTriangulatedShape::GetDeflection(part.shape, drawer);
    // Already meshed with this deflection (e.g. saved with its mesh) and every face
    // has its mesh: nothing to do. (Asking the mesher costs seconds on big shapes,
    // even when it changes nothing.)
    if (part.meshDeflection > 0 && std::abs(part.meshDeflection - deflection) <= 1e-9 * deflection &&
        BRepTools::Triangulation(part.shape, Precision::Infinite()))
        return;
    IMeshTools_Parameters params;  // on every core; Stop can interrupt it
    params.Deflection = deflection;
    params.Angle = drawer->DeviationAngle();
    params.InParallel = Standard_True;
    const BRepMesh_IncrementalMesh mesh(part.shape, params, build::progress());
    if (mesh.IsModified() || part.meshDeflection != deflection) part.meshChanged = true;
    part.meshDeflection = deflection;
}

void tintWith(Part& part, const Quantity_Color& c);

/// The material of an object (set again at each drawing: a tint never stays), its color doing the rest:
/// drawn color x (ambient + diffuse x lighting) + reflection. By default a little reflection (not white
/// when facing the light, not flat black either).
double gDefaultMaterial[3] = {0.06, 0.3, 0.7};  // reflection, ambient, diffuse (preferences)
double materialValue(const Part& part, int i) { return part.material[i] >= 0 ? part.material[i] : gDefaultMaterial[i]; }
Graphic3d_MaterialAspect objectMaterial(const Part& part) {
    Graphic3d_MaterialAspect m(Graphic3d_NameOfMaterial_Plastified);
    const double r = materialValue(part, 0), a = materialValue(part, 1), d = materialValue(part, 2);
    m.SetSpecularColor(Quantity_Color(r, r, r, Quantity_TOC_RGB));
    m.SetShininess(0.3 + 0.6 * r);  // a stronger reflection, sharper too (1: a mirror's point)
    m.SetAmbientColor(Quantity_Color(a, a, a, Quantity_TOC_RGB));
    m.SetDiffuseColor(Quantity_Color(d, d, d, Quantity_TOC_RGB));
    return m;
}

/// The same material on the faces colored apart (sub-shape colors, transparencies): their color kept.
void setMaterialOfCustomAspects(const Handle(AIS_Shape)& shape, const Part& part) {
    auto colored = Handle(AIS_ColoredShape)::DownCast(shape);
    if (colored.IsNull()) return;
    for (AIS_DataMapOfShapeDrawer::Iterator it(colored->CustomAspectsMap()); it.More(); it.Next()) {
        const Handle(AIS_ColoredDrawer)& d = it.Value();
        if (!d->HasOwnShadingAspect()) continue;
        Graphic3d_MaterialAspect m = objectMaterial(part);
        const Quantity_Color color = d->ShadingAspect()->Color();
        const double transparency = d->ShadingAspect()->Transparency();
        d->ShadingAspect()->SetMaterial(m);
        d->ShadingAspect()->SetColor(color);
        d->ShadingAspect()->SetTransparency(transparency);
    }
}

/// Color, line width, isolines and point marker of a part.
void applyAppearance(Part& part) {
    DLOG_SLOW("applyAppearance");
    part.ais->SetMaterial(objectMaterial(part));
    part.ais->SetColor(part.color);
    part.ais->SetWidth(gEdgeWidth);  // wireframe mode and edge highlighting
    const Handle(Prs3d_Drawer)& drawer = part.ais->Attributes();
    // Wireframe, Salome-like: free edges (no face) and face boundaries solid,
    // edges shared by several faces dashed (long dashes, short gaps) to check
    // the connectivity.
    const Quantity_Color edges = edgeColor(part);
    drawer->SetWireAspect(new Prs3d_LineAspect(edges, Aspect_TOL_SOLID, gEdgeWidth));
    drawer->SetFreeBoundaryAspect(new Prs3d_LineAspect(edges, Aspect_TOL_SOLID, gEdgeWidth));
    // Dashed with "Connections" on.
    const bool connections = part.display & kShowConnections;
    Handle(Prs3d_LineAspect) shared =
        new Prs3d_LineAspect(edges, connections ? Aspect_TOL_DASH : Aspect_TOL_SOLID, gEdgeWidth);
    if (connections) shared->Aspect()->SetLinePattern(kSharedEdgePattern);
    drawer->SetUnFreeBoundaryAspect(shared);
    drawer->SetFreeBoundaryDraw(Standard_True);
    drawer->SetUnFreeBoundaryDraw(Standard_True);
    // Gray isolines on the faces (number: preference); set per object, each
    // object gets its own copy of these aspects.
    drawer->SetUIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, gIsoLines));
    drawer->SetVIsoAspect(new Prs3d_IsoAspect(Quantity_NOC_GRAY55, Aspect_TOL_SOLID, gIsoWidth, gIsoLines));
    drawer->SetIsoOnPlane(gIsoLines > 0);
    drawer->SetPointAspect(pointAspect(part.color));
    part.ais->SetPolygonOffsets(Aspect_POM_Fill, 3.0f, 6.0f);  // faces behind their edges
    if (part.transparency > 0) part.ais->SetTransparency(part.transparency);
    else part.ais->UnsetTransparency();
    applySubAppearance(part);  // after: faces with a transparency of their own
    setMaterialOfCustomAspects(part.ais, part);
    for (const Handle(AIS_Shape)& o : {part.ais, part.edges, part.subEdges, part.subShaded}) {
        if (o.IsNull()) continue;
        // Its own precision, or the preferences' default. The angle tolerance follows
        // (20° at 0.001), so that a coarse precision is coarse on curved faces too.
        const double coefficient = part.deflection > 0 ? part.deflection : gDefaultDeflection;
        o->SetOwnDeviationCoefficient(coefficient);
        o->SetOwnDeviationAngle(deviationAngle(coefficient));
        // Not "changed since before" for OpenCascade: it would clear the shape's
        // mesh and mesh it again on one core; Cadeos meshes it (meshForDisplay)
        // and clears it itself when the precision changes (BRepTools::Clean).
        o->Attributes()->UpdatePreviousDeviationCoefficient();
        o->Attributes()->UpdatePreviousDeviationAngle();
    }
    // Faces / solids with a precision of their own: meshed here, face by face.
    meshSubDeflection(part);
    // Cadeos meshes the shapes itself, on every core (meshForDisplay,
    // meshSubDeflection): OpenCascade's own meshing is off (its check says "not
    // meshed" for shells and it would mesh them again, on one core).
    for (const Handle(AIS_Shape)& o : {part.ais, part.subShaded})
        if (!o.IsNull()) o->Attributes()->SetAutoTriangulation(Standard_False);
    // (out of date: drawn as usual; the tree's orange icon says it)
}

/// Color of what an operation is making (preview, moved objects) and of the
/// inputs selected in the panel's lists.
Quantity_Color previewColor() {
    return occColor(gTheme.preview);
}

void tint(Part& part, bool preview) {
    if (!preview) {
        applyAppearance(part);
        return;
    }
    tintWith(part, previewColor());
}

/// The whole object in one color, matte (sub-shape colors set aside).
void tintWith(Part& part, const Quantity_Color& c) {
    if (auto colored = Handle(AIS_ColoredShape)::DownCast(part.ais)) colored->ClearCustomAspects();
    part.ais->SetColor(c);
    // Matte: a face seen straight on reflected the light and looked white.
    Graphic3d_MaterialAspect matte = part.ais->Attributes()->ShadingAspect()->Material();
    matte.SetSpecularColor(Quantity_Color(0, 0, 0, Quantity_TOC_RGB));
    part.ais->SetMaterial(matte);
    part.ais->Attributes()->SetPointAspect(pointAspect(c));
    // Its points (the vertices overlay) in that color too (issue 210: the preview's in magenta).
    if (!part.vertices.IsNull()) {
        part.vertices->SetColor(c);
        part.vertices->Attributes()->SetPointAspect(pointAspect(c));
    }
}

/// Builds the two presentations of a part from its geometry.
/// The edges are a separate, non-selectable object: selection and hover
/// highlighting recolor the faces only, so the edges always stay black
/// (OCCT highlighting would otherwise recolor the edges as well).
/// Straight edge as a line (start, direction); false if not straight.
bool lineOf(const TopoDS_Shape& edge, gp_Pnt& start, gp_Pnt& end) {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) return false;
    BRepAdaptor_Curve c(TopoDS::Edge(edge));
    if (c.GetType() != GeomAbs_Line) return false;
    start = c.Value(c.FirstParameter());
    end = c.Value(c.LastParameter());
    return start.Distance(end) > 1e-12;
}

/// The three points of an angle between two straight edges: on the first one,
/// the corner (where their lines meet, or come closest), on the second one.
bool anglePoints(const TopoDS_Shape& e1, const TopoDS_Shape& e2, gp_Pnt& first, gp_Pnt& corner,
                 gp_Pnt& second) {
    gp_Pnt a0, a1, b0, b1;
    if (!lineOf(e1, a0, a1) || !lineOf(e2, b0, b1)) return false;
    const gp_Vec u(a0, a1), v(b0, b1), w(b0, a0);
    const double a = u.Dot(u), b = u.Dot(v), c = v.Dot(v), d = u.Dot(w), e = v.Dot(w);
    const double den = a * c - b * b;
    if (std::abs(den) < 1e-12 * a * c) return false;  // parallel
    const double s = (b * e - c * d) / den, t = (a * e - b * d) / den;
    const gp_Pnt pa = a0.Translated(u * s), pb = b0.Translated(v * t);
    corner = gp_Pnt((pa.XYZ() + pb.XYZ()) / 2);
    // Each side points from the corner towards its edge (its farther end).
    const gp_Pnt fa = corner.Distance(a0) > corner.Distance(a1) ? a0 : a1;
    const gp_Pnt fb = corner.Distance(b0) > corner.Distance(b1) ? b0 : b1;
    first = fa;
    second = fb;
    return corner.Distance(first) > 1e-12 && corner.Distance(second) > 1e-12;
}

/// The value a measure shows (length, angle in degrees, radius); false if its
/// shape does not fit.
bool measureValue(const Part& part, double& value) {
    std::vector<TopoDS_Shape> items;
    for (TopoDS_Iterator it(part.shape); it.More(); it.Next()) items.push_back(it.Value());
    using T = Part::MeasureType;
    switch (part.measureType) {
        case T::Distance:
        case T::DX:
        case T::DY:
        case T::DZ: {
            if (items.size() != 2 || items[0].ShapeType() != TopAbs_VERTEX ||
                items[1].ShapeType() != TopAbs_VERTEX)
                return false;
            const gp_Pnt p1 = BRep_Tool::Pnt(TopoDS::Vertex(items[0]));
            const gp_Pnt p2 = BRep_Tool::Pnt(TopoDS::Vertex(items[1]));
            value = part.measureType == T::Distance ? p1.Distance(p2)
                    : part.measureType == T::DX   ? std::abs(p2.X() - p1.X())
                    : part.measureType == T::DY   ? std::abs(p2.Y() - p1.Y())
                                                  : std::abs(p2.Z() - p1.Z());
            return true;
        }
        case T::Angle: {
            gp_Pnt first, corner, second;
            if (items.size() != 2 || !anglePoints(items[0], items[1], first, corner, second)) return false;
            value = gp_Vec(corner, first).Angle(gp_Vec(corner, second)) * 180.0 / M_PI;
            return true;
        }
        case T::Radius: {
            if (items.size() != 1 || items[0].ShapeType() != TopAbs_EDGE) return false;
            BRepAdaptor_Curve c(TopoDS::Edge(items[0]));
            if (c.GetType() != GeomAbs_Circle) return false;
            value = c.Circle().Radius();
            return true;
        }
    }
    return false;
}

/// The dimension (PrsDim) showing a measure: lines and arrows in the model,
/// its value as 2D text on the screen (constant size), at the position the
/// user dragged it to if any.
void updateDimension(Part& part, const Quantity_Color& color) {
    std::vector<TopoDS_Shape> items;
    for (TopoDS_Iterator it(part.shape); it.More(); it.Next()) items.push_back(it.Value());
    using T = Part::MeasureType;
    Handle(PrsDim_Dimension) dim = Handle(PrsDim_Dimension)::DownCast(part.dimension);
    try {
        switch (part.measureType) {
            case T::Distance:
            case T::DX:
            case T::DY:
            case T::DZ: {
                if (items.size() != 2) return;
                const gp_Pnt p1 = BRep_Tool::Pnt(TopoDS::Vertex(items[0]));
                const gp_Pnt p2 = BRep_Tool::Pnt(TopoDS::Vertex(items[1]));
                gp_Vec along(p1, p2);
                if (part.measureType == T::DX) along = gp_Vec(gp::DX());
                if (part.measureType == T::DY) along = gp_Vec(gp::DY());
                if (part.measureType == T::DZ) along = gp_Vec(gp::DZ());
                if (along.Magnitude() < 1e-12) along = gp_Vec(gp::DX());
                // The plane holding the dimension: as horizontal as possible
                // (its normal: Z without its component along the measure).
                const gp_Vec dir = along.Normalized();
                gp_Vec normal = gp_Vec(gp::DZ()) - dir * dir.Dot(gp_Vec(gp::DZ()));
                if (normal.Magnitude() < 1e-9) normal = dir.Crossed(gp_Vec(gp::DY()));
                const gp_Pln plane(p1, gp_Dir(normal));
                Handle(PrsDim_LengthDimension) length = Handle(PrsDim_LengthDimension)::DownCast(dim);
                if (length.IsNull()) length = new PrsDim_LengthDimension(p1, p2, plane);
                else length->SetMeasuredGeometry(p1, p2, plane);
                if (part.measureType != T::Distance) length->SetDirection(gp_Dir(along));
                dim = length;
                break;
            }
            case T::Angle: {
                gp_Pnt first, corner, second;
                if (items.size() != 2 || !anglePoints(items[0], items[1], first, corner, second)) return;
                Handle(PrsDim_AngleDimension) angle = Handle(PrsDim_AngleDimension)::DownCast(dim);
                if (angle.IsNull()) angle = new PrsDim_AngleDimension(first, corner, second);
                else angle->SetMeasuredGeometry(first, corner, second);
                dim = angle;
                break;
            }
            case T::Radius: {
                if (items.size() != 1) return;
                BRepAdaptor_Curve c(TopoDS::Edge(items[0]));
                if (c.GetType() != GeomAbs_Circle) return;
                Handle(PrsDim_RadiusDimension) radius = Handle(PrsDim_RadiusDimension)::DownCast(dim);
                if (radius.IsNull()) radius = new PrsDim_RadiusDimension(c.Circle());
                else radius->SetMeasuredGeometry(c.Circle());
                dim = radius;
                break;
            }
        }
    } catch (const Standard_Failure&) {
        return;
    }
    if (dim.IsNull()) return;
    Handle(Prs3d_DimensionAspect) aspect = new Prs3d_DimensionAspect();
    aspect->MakeText3d(false);  // screen text: same size at any zoom
    aspect->MakeUnitsDisplayed(false);
    aspect->SetValueStringFormat("%.6g");
    aspect->TextAspect()->SetHeight(16);
    aspect->SetCommonColor(color);
    // Constant on screen: gArrowPixels at the active view's zoom (followed by refreshMeasureArrows).
    aspect->ArrowAspect()->SetLength(gMeasureArrowLength > 0 ? gMeasureArrowLength : prim::baseSize() * 0.05);
    aspect->SetTextHorizontalPosition(Prs3d_DTHP_Center);  // the value between the arrows
    aspect->SetArrowOrientation(Prs3d_DAO_Internal);
    dim->SetDimensionAspect(aspect);
    // A short offset from the measured points (lengths only).
    double value = 0;
    if (part.measureType != Part::MeasureType::Angle && part.measureType != Part::MeasureType::Radius &&
        measureValue(part, value))
        dim->SetFlyout(std::max(value * 0.15, prim::baseSize() * 0.02));
    if (part.hasTextPosition) dim->SetTextPosition(part.textPosition);
    dim->SetInfiniteState(true);  // its screen text would spoil "fit all" (like the origin axes)
    part.dimension = dim;
}

/// Orientation: an arrow head (like a vector's: 8 lines and a circle) at the end of every edge, along its
/// direction as it lies in the shape (its orientation counted); 10 % of the edge's length, at most 5 % of the
/// shape's size. Every face: its normal as a vector from its parametric center (its orientation counted),
/// 10 % of the shape's size long.
TopoDS_Shape edgeArrows(const TopoDS_Shape& shape) {
    TopoDS_Compound arrows;
    BRep_Builder builder;
    builder.MakeCompound(arrows);
    if (shape.IsNull()) return arrows;
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge& e = TopoDS::Edge(edges(i));
        if (BRep_Tool::Degenerated(e)) continue;
        try {
            BRepAdaptor_Curve c(e);
            const double length = GCPnts_AbscissaPoint::Length(c);
            if (length < 1e-12) continue;
            // The edge's own sense (its curve's), whatever way a face or a wire uses it:
            // a face's side is shown by its normal.
            gp_Pnt tip;
            gp_Vec d;
            c.D1(c.LastParameter(), tip, d);
            if (d.Magnitude() < 1e-12) continue;
            const gp_Dir dir(d);
            const double headLength = std::min(0.1 * length, 0.05 * size);
            const double headRadius = 0.175 * headLength;
            const gp_Ax2 axis(tip.Translated(-gp_Vec(dir) * headLength), dir);
            for (int k = 0; k < 8; ++k) {
                const double angle = 2 * M_PI * k / 8;
                const gp_Pnt rim = axis.Location()
                                       .Translated(gp_Vec(axis.XDirection()) * headRadius * std::cos(angle))
                                       .Translated(gp_Vec(axis.YDirection()) * headRadius * std::sin(angle));
                builder.Add(arrows, BRepBuilderAPI_MakeEdge(tip, rim).Shape());
            }
            builder.Add(arrows, BRepBuilderAPI_MakeEdge(gp_Circ(axis, headRadius)).Shape());
        } catch (const Standard_Failure&) {
        }
    }
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    for (int i = 1; i <= faces.Extent(); ++i) {
        const TopoDS_Face& f = TopoDS::Face(faces(i));
        try {
            BRepAdaptor_Surface surface(f);
            double u0, u1, v0, v1;
            BRepTools::UVBounds(f, u0, u1, v0, v1);
            BRepLProp_SLProps props(surface, (u0 + u1) / 2, (v0 + v1) / 2, 1, 1e-9);
            if (!props.IsNormalDefined()) continue;
            gp_Dir n = props.Normal();
            if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
            const gp_Pnt from = props.Value();
            const double length = 0.1 * size;
            const gp_Pnt tip = from.Translated(gp_Vec(n) * length);
            builder.Add(arrows, BRepBuilderAPI_MakeEdge(from, tip).Shape());
            const double headLength = 0.2 * length, headRadius = 0.175 * headLength;
            const gp_Ax2 axis(tip.Translated(-gp_Vec(n) * headLength), n);
            for (int k = 0; k < 8; ++k) {
                const double angle = 2 * M_PI * k / 8;
                const gp_Pnt rim = axis.Location()
                                       .Translated(gp_Vec(axis.XDirection()) * headRadius * std::cos(angle))
                                       .Translated(gp_Vec(axis.YDirection()) * headRadius * std::sin(angle));
                builder.Add(arrows, BRepBuilderAPI_MakeEdge(tip, rim).Shape());
            }
            builder.Add(arrows, BRepBuilderAPI_MakeEdge(gp_Circ(axis, headRadius)).Shape());
        } catch (const Standard_Failure&) {
        }
    }
    return arrows;
}

void updatePresentation(Part& part) {
    DLOG_SLOW("updatePresentation");
    const TopoDS_Shape shown = part.displayShape();
    // Vertices of the geometry itself (not of display decorations); a point
    // object already shows its vertex.
    const TopoDS_Shape vertices =
        part.kind == PrimKind::Point ? TopoDS_Shape() : subShapesOf(part.shape, TopAbs_VERTEX);
    // Vertices of free edges (wires): shared by two edge ends or more
    // (junctions), or by one only (free ends, where a wire is open).
    TopTools_IndexedDataMapOfShapeListOfShape edgesOfVertex;
    TopTools_IndexedMapOfShape inFaces;
    TopExp::MapShapes(part.shape, TopAbs_FACE, inFaces);
    TopTools_IndexedMapOfShape faceEdges;
    for (int i = 1; i <= inFaces.Extent(); ++i) TopExp::MapShapes(inFaces(i), TopAbs_EDGE, faceEdges);
    TopoDS_Compound junctionShape, endShape;
    BRep_Builder jb;
    jb.MakeCompound(junctionShape);
    jb.MakeCompound(endShape);
    TopExp::MapShapesAndUniqueAncestors(part.shape, TopAbs_VERTEX, TopAbs_EDGE, edgesOfVertex);
    for (int i = 1; i <= edgesOfVertex.Extent(); ++i) {
        int ends = 0;  // edge ends at this vertex (a closed edge counts twice)
        for (const TopoDS_Shape& e : edgesOfVertex(i)) {
            if (faceEdges.Contains(e)) continue;
            TopoDS_Vertex v1, v2;
            TopExp::Vertices(TopoDS::Edge(e), v1, v2);
            ends += !v1.IsNull() && v1.IsSame(v2) ? 2 : 1;
        }
        if (ends >= 2) jb.Add(junctionShape, edgesOfVertex.FindKey(i));
        else if (ends == 1) jb.Add(endShape, edgesOfVertex.FindKey(i));
    }
    // Connections: the vertices overlay leaves the junctions and free ends to
    // their own markers.
    TopoDS_Shape plainVertices = vertices;
    if ((part.display & kShowConnections) && !vertices.IsNull() &&
        (TopoDS_Iterator(junctionShape).More() || TopoDS_Iterator(endShape).More())) {
        TopTools_IndexedMapOfShape typed;
        TopExp::MapShapes(junctionShape, TopAbs_VERTEX, typed);
        TopExp::MapShapes(endShape, TopAbs_VERTEX, typed);
        TopoDS_Compound plain;
        jb.MakeCompound(plain);
        for (TopExp_Explorer ex(vertices, TopAbs_VERTEX); ex.More(); ex.Next())
            if (!typed.Contains(ex.Current())) jb.Add(plain, ex.Current());
        plainVertices = plain;
    }
    const Quantity_Color markColor = occColor(gTheme.edges);
    if (part.junctions.IsNull()) {
        part.junctions = new AIS_Shape(junctionShape);
        part.wireEnds = new AIS_Shape(endShape);
    } else {
        part.junctions->SetShape(junctionShape);
        part.wireEnds->SetShape(endShape);
    }
    part.junctions->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O, markColor, 2.0 * gPointSize / 11.0));
    part.wireEnds->Attributes()->SetPointAspect(diamondAspect(markColor));
    // Orientation: the arrow heads, in the edges' color (computed only when shown).
    {
        const TopoDS_Shape arrows =
            (part.display & kShowOrientation) ? edgeArrows(part.displayShape()) : TopoDS_Shape(TopoDS_Compound());
        if (part.orientation.IsNull()) part.orientation = new AIS_Shape(arrows);
        else part.orientation->SetShape(arrows);
        const bool faces = TopExp_Explorer(part.shape, TopAbs_FACE).More();
        part.orientation->Attributes()->SetWireAspect(
            new Prs3d_LineAspect(faces ? markColor : part.color, Aspect_TOL_SOLID, gEdgeWidth));
        part.orientation->SetToUpdate();
    }
    // Display flags of faces (their own, or their solid's; otherwise the
    // object's): `edges` = the edges wanted (an edge of faces: one of them shows
    // edges; a free edge: the object), drawn over the faces; `subEdges` = the
    // others (shown while edges are selectable); `subShaded` = faces showing
    // their face while the object does not; `someVertices` = vertices of faces
    // showing points while the object does not.
    const std::map<int, int> faceModes = part.faceModes();
    TopTools_IndexedMapOfShape faceIndex;
    TopExp::MapShapes(part.shape, TopAbs_FACE, faceIndex);
    auto flagsOf = [&](const TopoDS_Shape& face) {
        const auto it = faceModes.find(faceIndex.FindIndex(face));
        return it == faceModes.end() ? part.display : it->second;
    };
    TopoDS_Compound wanted, unwanted, wantShading, someVertices;
    BRep_Builder sb;
    for (TopoDS_Compound* c : {&wanted, &unwanted, &wantShading, &someVertices}) sb.MakeCompound(*c);
    {
        TopTools_IndexedDataMapOfShapeListOfShape facesOfEdge;
        TopExp::MapShapesAndAncestors(shown, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);
        for (TopExp_Explorer ex(edgesOf(shown), TopAbs_EDGE); ex.More(); ex.Next()) {
            const int i = facesOfEdge.FindIndex(ex.Current());
            bool want = false;
            if (i == 0 || facesOfEdge(i).IsEmpty()) want = part.display & kShowEdges;
            else
                for (const TopoDS_Shape& f : facesOfEdge(i))
                    if (flagsOf(f) & kShowEdges) want = true;
            sb.Add(want ? wanted : unwanted, ex.Current());
        }
        if (!faceModes.empty()) {
            TopTools_IndexedMapOfShape points;
            for (TopExp_Explorer ex(shown, TopAbs_FACE); ex.More(); ex.Next()) {
                const int flags = flagsOf(ex.Current());
                if (!(part.display & kShowFaces) && (flags & kShowFaces)) sb.Add(wantShading, ex.Current());
                if (!(part.display & kShowPoints) && (flags & kShowPoints))
                    TopExp::MapShapes(ex.Current(), TopAbs_VERTEX, points);
            }
            for (int k = 1; k <= points.Extent(); ++k) sb.Add(someVertices, points(k));
        }
    }
    const TopoDS_Shape overEdges = wanted, wantEdges = unwanted;
    part.allVertices = plainVertices.IsNull() ? emptyCompound() : plainVertices;
    part.someVertices = someVertices;
    if (part.ais.IsNull()) {
        part.ais = new PartPresentation(shown);
        part.edges = new AIS_ColoredShape(overEdges);
        part.vertices = new AIS_ColoredShape(part.allVertices);
        part.subEdges = new AIS_ColoredShape(wantEdges);
        part.subShaded = new AIS_ColoredShape(wantShading);
    } else {
        part.ais->SetShape(shown);
        part.edges->SetShape(overEdges);
        part.vertices->SetShape(part.allVertices);
        if (part.subEdges.IsNull()) part.subEdges = new AIS_ColoredShape(wantEdges);
        else part.subEdges->SetShape(wantEdges);
        if (part.subShaded.IsNull()) part.subShaded = new AIS_ColoredShape(wantShading);
        else part.subShaded->SetShape(wantShading);
    }
    applyAppearance(part);
    part.edges->SetColor(occColor(gTheme.edges));
    part.edges->SetWidth(gEdgeWidth);
    part.vertices->SetColor(occColor(gTheme.edges));
    part.vertices->Attributes()->SetPointAspect(pointAspect(occColor(gTheme.edges)));
    part.subEdges->SetColor(occColor(gTheme.edges));
    part.subEdges->SetWidth(gEdgeWidth);
    part.subShaded->SetMaterial(objectMaterial(part));
    part.subShaded->SetColor(part.color);
    part.subShaded->SetPolygonOffsets(Aspect_POM_Fill, 3.0f, 6.0f);
    // Colors of edges and vertices on the overlays; of faces on the shaded ones.
    for (const Handle(AIS_Shape)& overlay : {part.edges, part.vertices, part.subEdges, part.subShaded})
        Handle(AIS_ColoredShape)::DownCast(overlay)->ClearCustomAspects();
    if (!part.subColors.empty()) {
        TopTools_IndexedMapOfShape edgeMap, vertexMap, faceMap;
        TopExp::MapShapes(part.shape, TopAbs_EDGE, edgeMap);
        TopExp::MapShapes(part.shape, TopAbs_VERTEX, vertexMap);
        TopExp::MapShapes(part.shape, TopAbs_FACE, faceMap);
        for (const auto& [key, rgb] : part.subColors) {
            if (key.first == TopAbs_EDGE && key.second <= edgeMap.Extent())
                for (const Handle(AIS_Shape)& o : {part.edges, part.subEdges})
                    Handle(AIS_ColoredShape)::DownCast(o)->SetCustomColor(edgeMap(key.second), fromRgb(rgb));
            if (key.first == TopAbs_VERTEX && key.second <= vertexMap.Extent())
                Handle(AIS_ColoredShape)::DownCast(part.vertices)->SetCustomColor(vertexMap(key.second), fromRgb(rgb));
        }
        for (TopExp_Explorer ex(wantShading, TopAbs_FACE); ex.More(); ex.Next())
            Handle(AIS_ColoredShape)::DownCast(part.subShaded)
                ->SetCustomColor(ex.Current(), part.faceColor(faceMap.FindIndex(ex.Current())));
        setMaterialOfCustomAspects(part.subShaded, part);
    }
    // Connections: the edges drawn over the shading are dashed where faces
    // meet, like in wireframe.
    if ((part.display & kShowConnections) && TopExp_Explorer(part.shape, TopAbs_FACE).More()) {
        TopTools_IndexedDataMapOfShapeListOfShape facesOfEdge;
        TopExp::MapShapesAndUniqueAncestors(part.shape, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);
        TopTools_IndexedMapOfShape edgeMap;
        TopExp::MapShapes(part.shape, TopAbs_EDGE, edgeMap);
        for (const Handle(AIS_Shape)& o : {part.edges, part.subEdges}) {
            auto colored = Handle(AIS_ColoredShape)::DownCast(o);
            for (TopExp_Explorer ex(o->Shape(), TopAbs_EDGE); ex.More(); ex.Next()) {
                const int i = facesOfEdge.FindIndex(ex.Current());
                // (a seam, the face meeting itself (sphere, torus...): a connection too, as OpenCascade counts it)
                if (i == 0 || (facesOfEdge(i).Extent() < 2 &&
                               !BRep_Tool::IsClosed(TopoDS::Edge(ex.Current()), TopoDS::Face(facesOfEdge(i).First()))))
                    continue;
                const auto rgb = part.subColors.find({TopAbs_EDGE, edgeMap.FindIndex(ex.Current())});
                const Quantity_Color color = rgb != part.subColors.end() ? fromRgb(rgb->second) : occColor(gTheme.edges);
                Handle(Prs3d_LineAspect) dashed = new Prs3d_LineAspect(color, Aspect_TOL_DASH, gEdgeWidth);
                dashed->Aspect()->SetLinePattern(kSharedEdgePattern);
                colored->CustomAspects(ex.Current())->SetWireAspect(dashed);
            }
        }
    }
    if (part.kind == PrimKind::Measure) updateDimension(part, part.color);
}

QColor toQColor(const Quantity_Color& c) {
    Standard_Real r, g, b;
    c.Values(r, g, b, Quantity_TOC_sRGB);
    return QColor::fromRgbF(float(r), float(g), float(b));
}

// Standard views and their numeric keypad shortcuts (Blender-like): 1 front,
// 3 right, 7 top, 0 iso; Ctrl + the same key looks from the opposite side.
// Without NumLock the keypad sends End, PageDown, Home and Insert: also bound.
struct StandardView {
    const char* label;
    V3d_TypeOfOrientation orientation;
    Qt::Key key;        // keypad key, NumLock on
    Qt::Key keyNoLock;  // same keypad key, NumLock off
    bool ctrl;          // opposite view of the key's view
    bool inToolbar;
};
const StandardView kStandardViews[] = {
    {"Iso", V3d_XnegYnegZpos, Qt::Key_0, Qt::Key_Insert, false, true},
    {"Top", V3d_Zpos, Qt::Key_7, Qt::Key_Home, false, true},
    {"Bottom", V3d_Zneg, Qt::Key_7, Qt::Key_Home, true, true},
    // Named like a vehicle's views (issue 208): Z up, the front view showing Y to the left (looking along +X).
    {"Side", V3d_Yneg, Qt::Key_1, Qt::Key_End, false, true},
    {"Other side", V3d_Ypos, Qt::Key_1, Qt::Key_End, true, true},
    {"Front", V3d_Xneg, Qt::Key_3, Qt::Key_PageDown, false, true},
    {"Back", V3d_Xpos, Qt::Key_3, Qt::Key_PageDown, true, true},
    {"Opposite iso", V3d_XposYposZneg, Qt::Key_0, Qt::Key_Insert, true, false},
};

// (A cone: New cylinder with another top radius.)
const PrimKind kPrimitives[] = {PrimKind::Point, PrimKind::Vector, PrimKind::Box, PrimKind::Cylinder,
                                PrimKind::Sphere, PrimKind::Torus};

/// User preferences: ~/.config/cadeos/cadeos.ini (INI text file).
std::unique_ptr<QSettings> openSettings() {
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, "cadeos",
                                       "cadeos");
}
/// Increase when toolbars/docks change so much that an old layout must be ignored.
constexpr int kLayoutVersion = 3;  // 2: separate Scene and Parameters docks; 3: menus regrouped
}  // namespace

bool MainWindow::measureOf(const Part& part, double& value) {
    return measureValue(part, value);
}

std::vector<PrimKind> MainWindow::primitiveKinds() {
    return {std::begin(kPrimitives), std::end(kPrimitives)};
}

MainWindow::MainWindow(const QString& devStudyPath) : myDevStudyPath(devStudyPath) {
    // Diagnostic log (issue 215): everything the terminal shows, also written on the fly to cadeos.log (development
    // mode: next to the dev study; otherwise the current folder, or the cache folder when it cannot be written),
    // with what helps a developer (versions, system); a crash's backtrace too. Saving the study renames it.
    {
        QString logPath;
        if (!devStudyPath.isEmpty()) {
            logPath = QFileInfo(devStudyPath).absoluteDir().filePath("cadeos.log");
        } else {
            logPath = QDir::current().filePath("cadeos.log");
            if (!QFileInfo(QDir::currentPath()).isWritable()) {
                const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
                QDir().mkpath(cache);
                logPath = QDir(cache).filePath("cadeos.log");
            }
        }
        dlog::capture(logPath);
    }
    dlog::write("start", QString("Cadeos %1, %2").arg(CADEOS_VERSION, QDateTime::currentDateTime().toString(Qt::ISODate)));
    dlog::write("start", QString("System: %1 (%2, kernel %3, %4), %5 threads")
                             .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(),
                                  QSysInfo::kernelVersion(), QSysInfo::kernelType())
                             .arg(QThread::idealThreadCount()));
    dlog::write("start", QString("Qt %1, OpenCascade %2, screen scale %3, platform %4")
                             .arg(qVersion(), OCC_VERSION_COMPLETE)
                             .arg(qApp->devicePixelRatio())
                             .arg(QGuiApplication::platformName()));
    dlog::write("start", "Command line: " + QCoreApplication::arguments().join(' '));
    dlog::write("start", "Log: " + dlog::path());
    applyDefaultSettings();
    // Measures' arrows constant on screen: their length follows the active view's zoom.
    myArrowTimer = new QTimer(this);
    myArrowTimer->setInterval(150);
    connect(myArrowTimer, &QTimer::timeout, this, [this] { refreshMeasureArrows(); });
    myArrowTimer->start();
    // The length unit first: it sizes the origin of a new study; the colors too.
    setUnitMeters(openSettings()->value("model/unitMeters", true).toBool());
    loadTheme();
    icons::setPixelated(openSettings()->value("ui/pixelIcons", true).toBool());


    setWindowTitle("Cadeos[*]");  // the [*] placeholder must exist before setWindowModified()
    resize(1400, 900);

    // 3D views: docks in the central area (side by side, tabbed, floating);
    // one scene, one selection, a camera each. myViewer = the active view (the
    // last one clicked or focused).
    myViewArea = new QMainWindow(this);
    myViewArea->setWindowFlags(Qt::Widget);  // QMainWindow makes itself a window: a plain widget here
    myViewArea->setObjectName("ViewArea");
    myViewArea->setDockOptions(QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks |
                               QMainWindow::AnimatedDocks);
    setCentralWidget(myViewArea);
    myViewArea->show();
    // Views in tabs: the view whose tab is clicked becomes the active one (the
    // active view is never hidden behind another tab).
    connect(myViewArea, &QMainWindow::tabifiedDockWidgetActivated, this, [this](QDockWidget* dock) {
        if (Viewer* v = dock ? dock->findChild<Viewer*>() : nullptr) setActiveView(v);
    });
    addView();

    setAcceptDrops(true);  // files dropped from a file browser: imported
    createSidePanel();
    createActions();
    restoreLayout();
    applyTheme();
    watchLayoutChanges();
    qApp->installEventFilter(this);  // keypad views, keyboard navigation...
    myNavTimer = new QTimer(this);
    myNavTimer->setTimerType(Qt::PreciseTimer);
    myNavTimer->setInterval(10);
    connect(myNavTimer, &QTimer::timeout, this, &MainWindow::navigationTick);
    buildShortcutRegistry();
    applyShortcuts();
    if (!mySketchBar) createSketchBar();  // now (hidden): its buttons get their labels like the others'
    applyToolbarLabels();

    // Left of the status bar: the keys usable now (hidden while a message is shown).
    myKeyHints = new QLabel;
    myKeyHints->setObjectName("keyHints");
    statusBar()->addWidget(myKeyHints, 1);
    // Right of the status bar: the selection and what the active view shows.
    // Stop (issue 116): shown while a long computation runs.
    myStopButton = new QToolButton;
    myStopButton->setObjectName("stopComputation");
    myStopButton->setIcon(style()->standardIcon(QStyle::SP_BrowserStop));
    myStopButton->setText("Stop");
    myStopButton->setToolTip("Stop the computation (Esc)");
    myStopButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    myStopButton->setAutoRaise(true);
    myStopButton->hide();
    connect(myStopButton, &QToolButton::clicked, this, [this] { myStopAsked = true; });
    statusBar()->addPermanentWidget(myStopButton);
    myStatusCounts = new QLabel;
    myStatusCounts->setObjectName("statusCounts");
    statusBar()->addPermanentWidget(myStatusCounts);
    myStatusTimer = new QTimer(this);
    myStatusTimer->setSingleShot(true);
    myStatusTimer->setInterval(100);
    connect(myStatusTimer, &QTimer::timeout, this, &MainWindow::updateStatusCounts);
    // AI agents (preference): the MCP server on this computer.
    if (openSettings()->value("agent/enabled", false).toBool())
        QTimer::singleShot(0, this, [this] { startAgentServer(openSettings()->value("agent/port", 8765).toInt()); });
    else
        QTimer::singleShot(0, this, [this] { updateAgentLabel(); });  // "MCP (empty)"

    // Development mode: restore the session saved on the last close.
    bool restored = false;
    if (!myDevStudyPath.isEmpty() && QFileInfo::exists(myDevStudyPath)) {
        myDrawingsDeferred = true;  // the window first (drawDeferred, called by main)
        QJsonObject app;
        QString error;
        restored = readStudy(myDevStudyPath, &app, &error);
        if (restored) {
            const QJsonObject dev = app["dev"].toObject();
            myStudyPath = dev["studyPath"].toString();
            myModified = dev["modified"].toBool();
            if (mySaveAct) mySaveAct->setEnabled(myModified);
        } else {
            QMessageBox::warning(this, "Development mode",
                                 "Could not restore the session from\n" + myDevStudyPath +
                                     "\n\n" + error);
        }
    }
    if (!restored) {
        createBaseObjects();
        myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
        QTimer::singleShot(0, myViewer, &Viewer::fitAll);  // framed on the Origin
    }
    updateTitle();
    resetUndo();
}

// ---------------------------------------------------------------------------
// Menus and toolbars
// ---------------------------------------------------------------------------

void MainWindow::createActions() {
    DLOG_SLOW("MainWindow::createActions");
    // --- File ---
    QMenu* fileMenu = menuBar()->addMenu("&File");
    QAction* newAct = fileMenu->addAction(icons::newStudy(), "&New study",
                                          this, &MainWindow::newStudy);
    newAct->setShortcut(QKeySequence::New);
    QAction* openAct = fileMenu->addAction(icons::openStudy(),
                                           "&Open study...", this, &MainWindow::openStudy);
    openAct->setShortcut(QKeySequence::Open);
    fileMenu->addSeparator();
    QAction* saveAct = fileMenu->addAction(icons::saveStudy(),
                                           "&Save", this, &MainWindow::saveStudy);
    saveAct->setShortcut(QKeySequence::Save);
    mySaveAct = saveAct;  // grayed while nothing changed since the last save (issue 108)
    saveAct->setEnabled(myModified);
    QAction* saveAsAct = fileMenu->addAction("Save &as...", this, &MainWindow::saveStudyAs);
    saveAsAct->setShortcut(QKeySequence("Ctrl+Shift+S"));
    fileMenu->addSeparator();
    QAction* importAct = fileMenu->addAction(icons::importShape(), "&Import...", this,
                                             &MainWindow::importShapes);
    importAct->setShortcut(QKeySequence("Ctrl+I"));
    fileMenu->addAction("Import point cloud (CSV)...", this, &MainWindow::importPointCloud);
    QAction* exportAct = fileMenu->addAction(icons::exportShape(), "&Export...", this,
                                             &MainWindow::exportShapes);
    exportAct->setShortcut(QKeySequence("Ctrl+E"));
    QAction* batchExportAct = fileMenu->addAction(icons::batchExport(), "&Batch export...", this, &MainWindow::batchExport);
    fileMenu->addSeparator();
    QAction* quitAct = fileMenu->addAction("&Quit", qApp, &QApplication::closeAllWindows);
    quitAct->setShortcut(QKeySequence::Quit);

    // --- Edit ---
    QMenu* editMenu = menuBar()->addMenu("&Edit");
    myUndoAct = editMenu->addAction("&Undo", this, &MainWindow::undo);
    myUndoAct->setShortcut(QKeySequence::Undo);
    myRedoAct = editMenu->addAction("&Redo", this, &MainWindow::redo);
    myRedoAct->setShortcuts({QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")});
    editMenu->addSeparator();
    // Parametric (down until released): the objects made stay linked to what they are made from.
    myParametricAct = editMenu->addAction(icons::parametric(), "Parametric");
    myParametricAct->setCheckable(true);
    myParametricAct->setToolTip("Parametric: the objects made stay linked to their parents (Detach and the "
                                "options deleting inputs off)");
    connect(myParametricAct, &QAction::toggled, this, [this](bool on) {
        updateDisplayActions();
        showParametricMode();
        if (on) statusBar()->showMessage("Parametric: the objects made stay linked to their parents.", 4000);
    });
    // Update: the selected parametric objects made again (their stale ancestors first).
    QAction* updateAct = editMenu->addAction(icons::updateParametric(), "Update", this, [this] {
        std::vector<qint64> uids;
        for (const Part* p : selectedObjects())
            if (p->hasRemake()) uids.push_back(p->uid);
        if (uids.empty()) {
            showError("Update: select parametric objects.");
            return;
        }
        for (qint64 uid : uids) updateParametric(partByUid(uid));
    });
    myUpdateAct = updateAct;
    myUpdateAllAct = editMenu->addAction(icons::updateAllParametric(), "Update all", this, [this] { updateAllParametric(); });
    myDissociateAct = editMenu->addAction(icons::dissociate(), "Dissociate", this, [this] { dissociateSelection(); });
    myMakeParametricAct = editMenu->addAction(icons::makeParametric(), "Make parametric", this, [this] { makeSelectionParametric(); });
    // Everything keeps its recipe now: no Parametric mode, nothing to make parametric or dissociate.
    myParametricAct->setVisible(false);
    myMakeParametricAct->setVisible(false);
    myDissociateAct->setVisible(false);
    // Edit: the selected parametric object's operation again, its inputs and values to change (a sketch: its plane;
    // Edit sketch, next to it: its drawing).
    myEditAct = editMenu->addAction(icons::editParametric(), "Edit", this, [this] {
        for (Part* p : selectedObjects()) {
            if (p->kind == PrimKind::Sketch && !p->sketch.isEmpty()) {  // its plane (Edit sketch: its drawing)
                editSketchPlane(p);
                return;
            }
            if (p->hasRemake()) {
                editOperation(p);
                return;
            }
        }
        showError("Edit: select a parametric object or a sketch.");
    });
    editMenu->insertAction(myUpdateAct, myEditAct);  // second, after Parametric (as in its toolbar)
    // Edit sketch: the selected sketch's drawing (enabled while one sketch is selected, updateDisplayActions).
    myEditSketchAct = new QAction(icons::editSketch(), "Edit sketch", this);
    connect(myEditSketchAct, &QAction::triggered, this, [this] { editSelectedSketch(); });
    myEditSketchAct->setEnabled(false);
    editMenu->insertAction(myUpdateAct, myEditSketchAct);
    editMenu->addSeparator();
    editMenu->addAction(icons::newFolder(), "New &folder",
                        this, [this] { newCollection(); });
    // Grab with the mouse (issue 224): the operation's mouse mode (translation, rotation, extrusion, revolution,
    // scale), now or as soon as its shapes are given; never by itself.
    QAction* grabAct = editMenu->addAction("Grab with the mouse", this, [this] {
        if (!myOpPanel || myGrabbing) return;
        // New point, Coordinates: the point under the cursor (Ctrl a vertex, Shift an edge) until a click.
        if (myOp == Op::Point && myOpPanel->currentTab() == 0) {
            myPointLive = !myPointLive;
            myProbeFound = false;
            updateOp();  // (the probe on / off)
            scheduleKeyHints();
            return;
        }
        // A field waiting for points (an edge's or a polyline's points, a point tool...): the points are made on the
        // fly where the cursor is (like New point: Ctrl a vertex, Shift an edge), as ghosts (issues 226, 227).
        const int tab = myOpPanel->currentTab();
        const bool moves = myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::Extrusion ||
                           myOp == Op::Revolution || myOp == Op::Scale || (myOp == Op::Edge && tab == 1) ||
                           (myOp == Op::CutPlane && myOpPanel->activeField() != "point");  // (its Point: made on the fly)
        if (myPointPick || (!moves && myOpPanel->expectedInput() == TopAbs_VERTEX)) {
            setPointPick(!myPointPick);
            return;
        }
        myMouseModeWanted = true;
        myMouseModeDone = false;
        tryStartMouseMode();
        scheduleKeyHints();
    });
    grabAct->setShortcut(Qt::Key_G);
    myGrabAct = grabAct;
    editMenu->addAction(icons::newLabel(), "New &label", this, [this] {
        newLabel(myTree->currentItem() && myTree->currentItem()->isSelected() ? myTree->currentItem() : nullptr);
    });
    editMenu->addAction(style()->standardIcon(QStyle::SP_DialogSaveButton), "&Copy", this,
                        &MainWindow::copySelection)->setShortcut(QKeySequence::Copy);
    editMenu->addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Cu&t", this,
                        &MainWindow::cutSelection)->setShortcut(QKeySequence::Cut);
    editMenu->addAction(style()->standardIcon(QStyle::SP_DialogApplyButton), "&Paste", this,
                        &MainWindow::pasteClipboard)->setShortcut(QKeySequence::Paste);
    // The Delete key itself is bound to the tree and the 3D view only (see
    // createSidePanel), so that it keeps working normally in text fields.
    editMenu->addAction("&Delete selection\tDel", this, &MainWindow::deleteSelection);
    // Lock / Unlock (issue 148): the selected objects (a folder: what it holds).
    editMenu->addAction(icons::lock(icons::EyeState::Visible), "Lock", this, [this] { setSelectionLocked(true); });
    editMenu->addAction(icons::lock(icons::EyeState::Hidden), "Unlock", this, [this] { setSelectionLocked(false); });
    // F2 everywhere (not only in the tree): renames the item selected in the tree.
    // Find in the tree (issue 106): a field above it; what contains the text gets selected.
    QAction* findAct = editMenu->addAction("Find in tree", this, [this] {
        myTreeFind->show();
        myTreeFind->setFocus();
        myTreeFind->selectAll();
    });
    findAct->setShortcut(QKeySequence::Find);
    QAction* renameAct = myRenameAct = editMenu->addAction("&Rename", this, [this] {
        if (myCameraTree && myCameraTree->hasFocus()) {  // a saved camera
            QTreeWidgetItem* camera = myCameraTree->currentItem();
            if (camera) myCameraTree->editItem(camera, 0);
            return;
        }
        QTreeWidgetItem* item = myTree->currentItem();
        if (!item || !item->isSelected()) {
            const auto selected = myTree->selectedItems();
            item = selected.isEmpty() ? nullptr : selected.first();
        }
        if (!item) return;
        myTree->scrollToItem(item);
        myTree->setFocus();
        myTree->editItem(item, kColName);
    });
    renameAct->setShortcut(Qt::Key_F2);


    // --- View ---
    QMenu* viewMenu = menuBar()->addMenu("&View");
    QAction* fitAct = viewMenu->addAction(icons::fitAll(), "&Fit all", this, [this] { myViewer->fitAll(); });
    fitAct->setShortcut(Qt::Key_F);
    myFitSelectionAct = viewMenu->addAction(icons::fitSelected(), "Fit &selected", this,
                                            &MainWindow::fitSelection);
    myFitSelectionAct->setShortcut(QKeySequence("Shift+F"));
    viewMenu->addSeparator();
    for (const auto& v : kStandardViews) {
        const V3d_TypeOfOrientation o = v.orientation;
        QAction* a = viewMenu->addAction(icons::view(o), QString(v.label) + " view", this,
                                         [this, o] { myViewer->setStandardView(o); });
        // Not a QAction shortcut (see myKeypadViews): the key is only shown.
        const QString keyText =
            QString("%1Num %2").arg(v.ctrl ? "Ctrl+" : "", QKeySequence(v.key).toString());
        a->setText(a->text() + "\t" + keyText);
        myKeypadViews.push_back({v.key, v.keyNoLock, v.ctrl, a});
    }
    viewMenu->addAction(icons::saveView(), "Save image of the view...", this, [this] { saveViewImage(myViewer); });
    viewMenu->addAction(icons::turnView(false), "Turn 90° counterclockwise", this, [this] { myViewer->turnView(false); });
    viewMenu->addAction(icons::turnView(true), "Turn 90° clockwise", this, [this] { myViewer->turnView(true); });
    viewMenu->addAction(icons::zVertical(), "Z vertical", this, [this] { myViewer->makeZVertical(); });
    viewMenu->addSeparator();
    // Rotation: one of three modes (automatic, around the cursor, around the
    // view's center), always one; a center set by a click overrides it until
    // Reset or until it leaves the view.
    {
        using CM = Viewer::CenterMode;
        const std::tuple<CM, int, const char*> modes[] = {{CM::Auto, 0, "Automatic rotation center"},
                                                          {CM::Cursor, 1, "Rotate around the cursor"},
                                                          {CM::ViewCenter, 2, "Rotate around the view's center"}};
        for (const auto& [mode, icon, label] : modes) {
            const CM m = mode;
            QAction* a = viewMenu->addAction(icons::rotationMode(icon), label, this, [this, m] {
                myViewer->setCenterMode(m);
                openSettings()->setValue("view/centerMode", int(m));  // the default from now on (issue 125)
                setModified(true);                                    // saved in the study, view by view
                updateCenterActions();
            });
            a->setCheckable(true);
            myCenterModeActs.push_back(a);
        }
    }
    QAction* pickCenterAct = viewMenu->addAction(icons::rotationCenter(false), "Set rotation center");
    pickCenterAct->setCheckable(true);  // pressed until the click giving the center
    QAction* resetCenterAct = viewMenu->addAction(icons::rotationCenter(true), "Reset rotation center");
    resetCenterAct->setEnabled(false);
    connect(pickCenterAct, &QAction::triggered, this, [this, pickCenterAct] {
        pickCenterAct->setChecked(true);
        myViewer->startPickingRotationCenter();
    });
    connect(resetCenterAct, &QAction::triggered, this, [this] { myViewer->resetRotationCenter(); });
    myPickCenterAct = pickCenterAct;
    myResetCenterAct = resetCenterAct;
    // Fit, standard views and rotation center stay available in sketch mode.
    for (QAction* a : viewMenu->actions()) mySketchKeptActs.push_back(a);
    QAction* hoverAct = viewMenu->addAction(icons::hover(), "&Highlight under cursor");
    hoverAct->setCheckable(true);
    hoverAct->setChecked(true);
    connect(hoverAct, &QAction::toggled, this, [this](bool on) {
        for (Viewer* v : myViews) v->setHoverEnabled(on);
    });
    myHoverAct = hoverAct;
    viewMenu->addSeparator();
    // --- Display (next to View): everything applied to particular objects (the selection): shown or not, active or
    // not, mesh, points / edges / faces, connections, orientation, front, colors, transparency, precision ---
    QMenu* displayMenu = menuBar()->addMenu("&Display");
    using EyeState = icons::EyeState;
    QAction* hideAct = myHideAct = displayMenu->addAction(icons::eye(EyeState::PartlyHidden), "Show / &hide selection", this,
                                              &MainWindow::toggleSelectionVisibility);
    hideAct->setShortcut(Qt::Key_H);
    // Pure Show and Hide (issue 115), next to the H toggle; keys can be given in the shortcuts.
    displayMenu->addAction(icons::eye(EyeState::Visible), "Show selection", this,
                           [this] { setSelectionFlags(true, true, false, false); });
    displayMenu->addAction(icons::eye(EyeState::Hidden), "Hide selection", this, [this] {
        if (!hideSelectedFaces()) setSelectionFlags(true, false, false, false);
    });
    QAction* showOnlyAct = myShowOnlyAct = displayMenu->addAction(icons::eye(EyeState::Visible), "Show &only selection", this,
                                                  &MainWindow::showOnlySelection);
    showOnlyAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_H));
    displayMenu->addAction(icons::eye(EyeState::Hidden), "Hide all", this, &MainWindow::hideAll);  // (issue 191)
    displayMenu->addAction(icons::eye(EyeState::Visible), "Show all sub-shapes", this, &MainWindow::showAllFaces);
    displayMenu->addAction(icons::meshState(3), "Show mesh", this, [this] { setMeshesShown(selectedObjects(), true); });
    displayMenu->addAction(icons::meshState(2), "Hide mesh", this, [this] { setMeshesShown(selectedObjects(), false); });
    displayMenu->addSeparator();
    QAction* activateAct = displayMenu->addAction(icons::check(EyeState::PartlyHidden), "&Activate / deactivate selection", this,
                                                  &MainWindow::toggleSelectionSelectable);
    activateAct->setShortcut(Qt::Key_C);
    // Pure Activate and Deactivate (issue 150), like Show / Hide.
    displayMenu->addAction(icons::check(EyeState::Visible), "Activate selection", this,
                           [this] { setSelectionFlags(false, false, true, true); });
    displayMenu->addAction(icons::check(EyeState::Hidden), "Deactivate selection", this,
                           [this] { setSelectionFlags(false, false, true, false); });
    QAction* activateOnlyAct = myActivateOnlyAct = displayMenu->addAction(icons::check(EyeState::Visible), "Activate o&nly selection", this,
                                                          &MainWindow::selectableOnlySelection);
    activateOnlyAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_C));
    displayMenu->addSeparator();
    // Display of the selected objects (or faces / solids): points, edges and
    // faces, cumulative toggles (pressed = shown by the first of the selection);
    // then presets setting edges and faces; Reset display: faces / solids
    // display like their object again.
    const std::pair<int, const char*> flagActs[] = {
        {kShowPoints, "Points"}, {kShowEdges, "Edges"}, {kShowFaces, "Faces"}};
    for (int i = 0; i < 3; ++i) {
        const int flag = flagActs[i].first;
        myDisplayFlagActs[i] = displayMenu->addAction(icons::displayFlag(flag), flagActs[i].second, this,
                                                      [this, flag] { toggleDisplayFlag(flag); });
        myDisplayFlagActs[i]->setCheckable(true);
    }
    for (DisplayMode m : {DisplayMode::Wireframe, DisplayMode::Shaded, DisplayMode::ShadedWithEdges}) {
        QAction* a = displayMenu->addAction(icons::displayMode(m), display::name(m), this,
                                            [this, m] { setDisplayMode(m); });
        const QKeySequence key(m == DisplayMode::ShadedWithEdges ? QKeySequence(Qt::SHIFT | Qt::Key_E)
                               : m == DisplayMode::Shaded        ? QKeySequence(Qt::Key_S)
                                                                 : QKeySequence(Qt::Key_W));
        a->setShortcut(key);
        myDisplayActions[m] = a;
    }
    myResetDisplayAct = displayMenu->addAction("Reset display", this, &MainWindow::resetSubDisplay);
    displayMenu->addSeparator();
    // Connections: on / off for the selected objects (off if the first one has them), in the active view.
    myConnectionsAct = displayMenu->addAction(icons::connections(), "Connections", this, &MainWindow::toggleConnections);
    myConnectionsAct->setCheckable(true);
    // Orientation: arrow heads showing the edges' directions, on / off like Connections.
    myOrientationAct = displayMenu->addAction(icons::orientation(), "Orientation", this, &MainWindow::toggleOrientation);
    myOrientationAct->setCheckable(true);
    // Bring to front: the selected objects drawn over everything else, in the active view.
    myFrontAct = displayMenu->addAction(icons::bringToFront(), "Bring to front", this, &MainWindow::toggleFront);
    myFrontAct->setCheckable(true);
    displayMenu->addSeparator();
    myChangeColorAct = displayMenu->addAction(icons::changeColor(), "Change &color", this,
                                              [this] { startOp(Op::ChangeColor); });
    myRandomColorsAct = displayMenu->addAction(icons::randomColors(), "Set random colors", this,
                                               &MainWindow::setRandomColors);
    myResetColorAct = displayMenu->addAction(icons::resetColor(), "Reset color", this, &MainWindow::resetColors);
    displayMenu->addSeparator();
    myTransparencyAct = displayMenu->addAction(icons::transparency(), "Transparency", this,
                                               [this] { startOp(Op::Transparency); });
    QAction* moreTransparent = displayMenu->addAction("More transparent", this, [this] { changeTransparency(0.1); });
    moreTransparent->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
    QAction* lessTransparent = displayMenu->addAction("Less transparent", this, [this] { changeTransparency(-0.1); });
    lessTransparent->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Down));
    myDeflectionAct = displayMenu->addAction(icons::deflection(), "Display precision", this,
                                             [this] { startOp(Op::Deflection); });
    {  // these entries were in View (some in its Display mode submenu): the user's keys and toolbar labels follow them
        auto settings = openSettings();
        for (QAction* a : displayMenu->actions()) {
            const QString text = cleanMenuText(a->text());
            if (a->isSeparator() || text.isEmpty()) continue;
            for (const QString& group : {QString("shortcuts"), QString("toolbarLabels")}) {
                const QString newKey = group + "/menu/Display/" + text;
                for (const QString& from : {QString("View/"), QString("View/Display mode/")}) {
                    const QString oldKey = group + "/menu/" + from + text;
                    if (settings->contains(oldKey) && !settings->contains(newKey)) settings->setValue(newKey, settings->value(oldKey));
                    settings->remove(oldKey);
                }
            }
        }
    }
    viewMenu->addAction("New 3D view", this, [this] { setActiveView(addView()); });
    // Full screen (issue 128): the active 3D view alone; Esc leaves.
    viewMenu->addAction("Full screen", this, [this] { setFullScreenView(true); })->setShortcut(Qt::Key_F11);
    // Ctrl+Tab / Ctrl+Shift+Tab: the next / previous 3D view becomes the active one (issue 118).
    for (int step : {1, -1}) {
        QAction* a = viewMenu->addAction(step > 0 ? "Next 3D view" : "Previous 3D view", this, [this, step] {
            if (myViews.size() < 2) return;
            const auto at = std::find(myViews.begin(), myViews.end(), myViewer);
            const int i = at == myViews.end() ? 0 : int(at - myViews.begin());
            const int n = int(myViews.size());
            Viewer* next = myViews[size_t(((i + step) % n + n) % n)];
            setActiveView(next);
            for (QDockWidget* d : myViewDocks)
                if (d->isAncestorOf(next)) d->raise();  // a tabbed view comes to the front
            next->setFocus();
        });
        a->setShortcut(step > 0 ? QKeySequence(Qt::CTRL | Qt::Key_Tab) : QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab));
        a->setShortcutContext(Qt::ApplicationShortcut);
    }
    viewMenu->addAction(myDock->toggleViewAction());
    viewMenu->addAction(myOperationDock->toggleViewAction());
    viewMenu->addAction(myInfoDock->toggleViewAction());
    viewMenu->addAction(myParametersDock->toggleViewAction());
    viewMenu->addAction(myJournalDock->toggleViewAction());
    viewMenu->addAction(myCamerasDock->toggleViewAction());

    // --- New: every shape made from others or from scratch, from the lesser dimensions to the greater,
    // each type followed by its aggregation (wire after edge...: a wire is a polyline too), the compound
    // last, then the sketches and cutting planes; then Primitives (a menu and a bar) ---
    {  // the primitives were in New, the sketches in Sketch: the user's keys and toolbar labels follow them
        auto settings = openSettings();
        for (const QString& group : {QString("shortcuts"), QString("toolbarLabels")})
            for (const auto& [from, to] : {std::pair{"New/Box", "Primitives/Box"}, {"New/Cylinder", "Primitives/Cylinder"},
                                           {"New/Sphere", "Primitives/Sphere"}, {"New/Cone", "Primitives/Cone"},
                                           {"New/Torus", "Primitives/Torus"}, {"Sketch/New sketch", "New/New sketch"},
                                           {"Sketch/Edit sketch", "Edit/Edit sketch"}, {"New/Edit sketch", "Edit/Edit sketch"},
                                           {"New/Cutting plane", "New/New cutting plane"}}) {
                const QString oldKey = group + "/menu/" + from, newKey = group + "/menu/" + to;
                if (settings->contains(oldKey) && !settings->contains(newKey)) {
                    settings->setValue(newKey, settings->value(oldKey));
                    settings->remove(oldKey);
                }
            }
    }
    QMenu* newMenu = menuBar()->addMenu("&New");
    QMenu* primitivesMenu = menuBar()->addMenu("&Primitives");
    std::vector<QAction*> newActs, primitiveActs;
    QMenu* into = newMenu;
    std::vector<QAction*>* intoActs = &newActs;
    auto addNew = [&](const QIcon& icon, const QString& label, std::function<void()> f) {
        QAction* a = into->addAction(icon, label, this, std::move(f));
        intoActs->push_back(a);
        return a;
    };
    auto primitive = [this](PrimKind k) {
        return [this, k] {
            myPrimKind = k;  // previewed, created on OK, like every operation
            startOp(Op::Primitive);
        };
    };
    addNew(icons::primitive(PrimKind::Point), "New point", [this] { startOp(Op::Point); });
    addNew(icons::primitive(PrimKind::Vector), "New vector", primitive(PrimKind::Vector));
    addNew(icons::primitive(PrimKind::Edge), "New edge", [this] { startOp(Op::Edge); });
    addNew(icons::primitive(PrimKind::Wire), "New wire", [this] { startOp(Op::Wire); });
    addNew(icons::rectangle(), "Rectangle", [this] { startOp(Op::Rectangle); });
    addNew(icons::arc(), "New arc", [this] { startOp(Op::Arc); });
    addNew(icons::circle(), "New circle", [this] { startOp(Op::Circle); });  // filled: the former Disk
    addNew(icons::ellipseArc(), "New ellipse arc", [this] { startOp(Op::EllipseArc); });
    addNew(icons::ellipse(), "New ellipse", [this] { startOp(Op::Ellipse); });
    addNew(icons::plane(), "Plane", [this] { startOp(Op::Plane); });
    addNew(icons::primitive(PrimKind::Face), "New face", [this] { startOp(Op::Face); });
    addNew(icons::primitive(PrimKind::Shell), "New shell", [this] { startOp(Op::Shell); });
    addNew(icons::newSolid(), "New solid", [this] { startOp(Op::Solid); });
    addNew(icons::primitive(PrimKind::CompSolid), "New compsolid", [this] { startOp(Op::CompSolid); });
    addNew(icons::primitive(PrimKind::Compound), "New compound", [this] { startOp(Op::Compound); });
    newActs.push_back(newMenu->addSeparator());  // (sketches and cutting planes apart)
    addNew(icons::sketch(), "New sketch", [this] { startSketch(); });
    addNew(icons::cutPlane(), "New cutting plane", [this] { startOp(Op::CutPlane); });  // (issue 173)
    newMenu->addSeparator();  // (New folder: the tree's button)
    newMenu->addAction("To folder", this, &MainWindow::compoundToCollection);
    newMenu->addAction("To wire", this, [this] { collectionTo(PrimKind::Wire); });
    newMenu->addAction("To shell", this, [this] { collectionTo(PrimKind::Shell); });
    newMenu->addAction("To compsolid", this, [this] { collectionTo(PrimKind::CompSolid); });
    newMenu->addAction("To compound", this, &MainWindow::collectionToCompound);
    into = primitivesMenu;
    intoActs = &primitiveActs;
    for (PrimKind k : kPrimitives)
        if (k != PrimKind::Point && k != PrimKind::Vector) addNew(icons::primitive(k), prim::kindName(k), primitive(k));

    // Duplicate: in the Edit menu, and in Modify next to Detach (below).
    QAction* duplicateAct = new QAction(icons::duplicate(), "Duplicate", this);
    connect(duplicateAct, &QAction::triggered, this, [this] { startOp(Op::Duplicate); });
    duplicateAct->setShortcut(QKeySequence("Ctrl+D"));
    editMenu->insertAction(editMenu->actions().value(3), duplicateAct);  // after Undo / Redo
    // (Projection: Transform; Normal, Closest points: Measure; Restore: Modify.)

    // --- Generate: shapes swept from other shapes ---
    QMenu* generateMenu = menuBar()->addMenu("&Generate");
    std::vector<QAction*> generateActs;
    QAction* extrusionAct = generateMenu->addAction(icons::extrusion(), "Extrusion", this,
                                                    [this] { startOp(Op::Extrusion); });
    generateActs.push_back(extrusionAct);
    QAction* revolutionAct = generateMenu->addAction(icons::revolution(), "Revolution", this,
                                                     [this] { startOp(Op::Revolution); });
    generateActs.push_back(revolutionAct);
    generateActs.push_back(generateMenu->addAction(icons::filling(), "Filling", this, [this] { startOp(Op::Filling); }));
    generateActs.push_back(generateMenu->addAction(icons::block(), "Block", this, [this] { startOp(Op::Block); }));
    generateActs.push_back(generateMenu->addAction(icons::offset(), "Offset", this, [this] { startOp(Op::Offset); }));

    // --- Modify: the objects themselves change (in place) ---
    QMenu* modifyMenu = menuBar()->addMenu("&Modify");
    std::vector<QAction*> modifyActs;
    QAction* splitAct = modifyMenu->addAction(icons::split(), "Split", this,
                                              [this] { startOp(Op::Split); });
    modifyActs.push_back(splitAct);
    modifyActs.push_back(modifyMenu->addAction(icons::fillet(), "Fillet", this, [this] { startOp(Op::Fillet); }));
    modifyActs.push_back(modifyMenu->addAction(icons::chamfer(), "Chamfer", this, [this] { startOp(Op::Chamfer); }));
    modifyMenu->addSeparator();
    modifyActs.push_back(nullptr);  // (a separator on the bar)
    modifyActs.push_back(modifyMenu->addAction(icons::sew(), "Sewing", this, [this] { startOp(Op::Sew); }));
    modifyActs.push_back(modifyMenu->addAction(icons::restore(), "Restore", this, [this] { startOp(Op::Restore); }));
    modifyActs.push_back(modifyMenu->addAction(icons::reverseEdges(), "Reverse", this,
                                               [this] { startOp(Op::ReverseEdges); }));  // edges and faces
    modifyActs.push_back(modifyMenu->addAction(icons::mergeEdges(), "Merge edges", this,
                                               [this] { startOp(Op::MergeEdges); }));  // (issue 204)
    modifyMenu->addSeparator();
    modifyActs.push_back(nullptr);
    QAction* addSubAct = modifyMenu->addAction(icons::addSubShapes(), "Add sub-shapes", this,
                                               [this] { startOp(Op::AddSubShapes); });
    modifyActs.push_back(addSubAct);
    myDetachAct = modifyMenu->addAction(icons::detach(), "Detach", this, [this] { startOp(Op::Detach); });
    modifyActs.push_back(myDetachAct);
    modifyMenu->addAction(duplicateAct);  // (very much like Detach)
    modifyActs.push_back(duplicateAct);
    QAction* removeSubAct = modifyMenu->addAction(icons::removeSubShapes(), "Remove sub-shapes", this,
                                                  [this] { startOp(Op::RemoveSubShapes); });
    modifyActs.push_back(removeSubAct);

    // --- Measure: dimensions (objects of the tree; drag a label to move it) ---
    QMenu* measureMenu = menuBar()->addMenu("Mea&sure");
    std::vector<QAction*> measureActs;
    const std::tuple<Op, const char*, const char*> measures[] = {
        {Op::MeasureDistance, "Distance", "Distance between two points, or along X / Y / Z"},
        {Op::MeasureAngle, "Angle", "Angle between two straight edges"},
        {Op::MeasureRadius, "Radius", "Radius of an arc or a circle"}};
    int measureType = 0;
    for (const auto& [op, label, tip] : measures) {
        const Op o = op;
        QAction* a = measureMenu->addAction(icons::measure(measureType++), label, this,
                                            [this, o] { startOp(o); });
        measureActs.push_back(a);
    }
    measureActs.push_back(measureMenu->addAction(icons::normal(), "Normal", this, [this] { startOp(Op::Normal); }));
    measureActs.push_back(measureMenu->addAction(icons::tangent(), "Tangent", this, [this] { startOp(Op::Tangent); }));
    measureActs.push_back(
        measureMenu->addAction(icons::closestPoints(), "Closest points", this, [this] { startOp(Op::ClosestPoints); }));
    measureActs.push_back(measureMenu->addAction(icons::boundary(), "Get boundary shapes", this,
                                                 [this] { startOp(Op::Boundary); }));

    // --- Mesh: meshes of the objects, for viewing (in memory; their settings saved) ---
    QMenu* meshMenu = menuBar()->addMenu("Mes&h");
    QAction* triangulateAct =
        meshMenu->addAction(icons::triangulate(), "Triangulate", this, [this] { startOp(Op::Triangulate); });
    triangulateAct->setProperty("shortLabel", "Mesh");
    QAction* clearMeshAct = meshMenu->addAction(icons::clearMesh(), "Clear mesh", this, [this] { clearMeshes(); });
    clearMeshAct->setProperty("shortLabel", "Clear");
    meshMenu->addAction("Show mesh", this, [this] { setMeshesShown(selectedObjects(), true); });
    meshMenu->addAction("Hide mesh", this, [this] { setMeshesShown(selectedObjects(), false); });
    QAction* meshEdgesAct = meshMenu->addAction(icons::meshEdges(), "Triangle edges");
    meshEdgesAct->setProperty("shortLabel", "Edges");
    meshEdgesAct->setCheckable(true);
    myMeshEdges = openSettings()->value("mesh/triangleEdges", false).toBool();
    meshEdgesAct->setChecked(myMeshEdges);
    connect(meshEdgesAct, &QAction::toggled, this, [this](bool on) {
        myMeshEdges = on;
        openSettings()->setValue("mesh/triangleEdges", on);
        for (auto& [id, m] : myMeshes)
            if (auto prs = Handle(meshview::Presentation)::DownCast(m.prs); !prs.IsNull()) {
                prs->setLook(prs->color(), on, gMeshEdgeWidth);
                if (myViewer->context()->IsDisplayed(prs)) myViewer->context()->Redisplay(prs, Standard_False);
            }
        for (Viewer* v : myViews) v->view()->Redraw();
    });

    // --- Boolean: new objects from others ---
    QMenu* booleanMenu = menuBar()->addMenu("&Boolean");  // Alt+O: OK of the panels
    std::vector<QAction*> booleanActs;
    const std::tuple<Op, QIcon, const char*, const char*> booleans[] = {
        {Op::Fuse, icons::fuse(), "Fuse", "Union of the shapes (a new object)"},
        {Op::Common, icons::common(), "Common", "Intersection of the shapes (a new object)"},
        {Op::Cut, icons::cut(), "Cut", "The shapes minus the tools (a new object)"}};
    for (const auto& [op, icon, label, tip] : booleans) {
        const Op o = op;
        QAction* a = booleanMenu->addAction(icon, label, this, [this, o] { startOp(o); });
        booleanActs.push_back(a);
    }

    // --- Transform: translation / rotation of the selected objects ---
    QMenu* transformMenu = menuBar()->addMenu("&Transform");
    QAction* translateAct = transformMenu->addAction(icons::translation(), "&Translation", this,
                                                     [this] { startOp(Op::Translation); });
    QAction* rotateAct = transformMenu->addAction(icons::rotation(), "&Rotation", this,
                                                  [this] { startOp(Op::Rotation); });
    // Scale third (it moved here from Modify); Move to is the Translation's "Position" tab.
    QAction* scaleAct = transformMenu->addAction(icons::scale(), "Scale", this, [this] { startOp(Op::Scale); });
    QAction* mirrorAct = transformMenu->addAction(icons::mirror(), "M&irror", this, [this] { startOp(Op::Mirror); });
    QAction* projectionAct =
        transformMenu->addAction(icons::projection(), "Projection", this, [this] { startOp(Op::Projection); });
    // (No "with the mouse" entries: translation, rotation, extrusion, revolution and scale
    // start their mouse mode by themselves, tryStartMouseMode.)
    mySelectionActions = {exportAct};
    myExportAct = exportAct;

    // --- Selectable sub-shapes (Edit menu) ---
    QMenu* selectMenu = editMenu->addMenu("Select &sub-shapes");
    std::vector<QAction*> selectActs;
    const std::pair<TopAbs_ShapeEnum, const char*> subTypes[] = {
        {TopAbs_VERTEX, "Vertices"}, {TopAbs_EDGE, "Edges"}, {TopAbs_FACE, "Faces"},
        {TopAbs_SOLID, "Solids"}};
    for (const auto& [type, label] : subTypes) {
        const TopAbs_ShapeEnum t = type;
        QAction* a = selectMenu->addAction(icons::subShapeType(t), label);
        a->setCheckable(true);
        connect(a, &QAction::toggled, this, [this, t](bool on) { setSubShapeSelectable(t, on); });
        selectActs.push_back(a);
        mySubShapeActions[t] = a;
    }
    // Whole objects: no sub-shape mode (key 5); checked while none is active.
    myWholeObjectsAct = selectMenu->addAction(icons::subShapeType(TopAbs_SHAPE), "Whole objects");
    myWholeObjectsAct->setCheckable(true);
    myWholeObjectsAct->setChecked(true);
    connect(myWholeObjectsAct, &QAction::triggered, this, [this] {
        setSubShapeTypes({});
        myWholeObjectsAct->setChecked(true);  // a click on it never unchecks it
    });
    selectActs.push_back(myWholeObjectsAct);
    // Selection channels: four independent selections.
    editMenu->addSeparator();
    selectActs.push_back(nullptr);
    auto* channelGroup = new QActionGroup(this);
    for (int i = 0; i < kChannels; ++i) {
        QAction* a = editMenu->addAction(icons::channel(i + 1, gTheme.channels[i]),
                                         QString("Selection channel %1").arg(i + 1));
        a->setCheckable(true);
        a->setChecked(i == 0);
        channelGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { setActiveChannel(i); });
        myChannelActs[i] = a;
        selectActs.push_back(a);
    }
    // Cumulative selection: clicks add to / remove from it (none pressed: replace).
    editMenu->addSeparator();
    myAddSelectionAct = editMenu->addAction(icons::selectionAdd(), "Add to selection");
    myRemoveSelectionAct = editMenu->addAction(icons::selectionRemove(), "Remove from selection");
    for (QAction* a : {myAddSelectionAct, myRemoveSelectionAct}) {
        a->setCheckable(true);
        connect(a, &QAction::toggled, this, [this, a](bool on) {
            QAction* other = a == myAddSelectionAct ? myRemoveSelectionAct : myAddSelectionAct;
            if (on) {
                QSignalBlocker block(other);
                other->setChecked(false);
            }
            setSelectMode(!on ? SelectMode::Replace
                              : a == myAddSelectionAct ? SelectMode::Add : SelectMode::Remove);
        });
    }
    QAction* emptySelectionAct =
        editMenu->addAction(icons::selectionEmpty(), "Empty selection", this, &MainWindow::emptySelection);
    QAction* inContactAct = editMenu->addAction(icons::selectInContact(), "Select all in contact", this,
                                                &MainWindow::selectInContact);
    // Circle selection (Blender-like brush, see Viewer::setCircleSelection).
    QAction* circleAct = editMenu->addAction(icons::circleSelection(), "Circle selection");
    circleAct->setCheckable(true);
    circleAct->setShortcut(Qt::Key_O);
    connect(circleAct, &QAction::toggled, this, [this](bool on) {
        for (Viewer* v : myViews) v->setCircleSelection(on);
    });
    myCircleAct = circleAct;
    selectActs.push_back(nullptr);  // separator in the toolbar
    selectActs.push_back(myAddSelectionAct);
    selectActs.push_back(myRemoveSelectionAct);
    selectActs.push_back(emptySelectionAct);
    selectActs.push_back(inContactAct);
    selectActs.push_back(nullptr);
    selectActs.push_back(circleAct);

    editMenu->addSeparator();
    editMenu->addAction("&Keyboard shortcuts...", this, &MainWindow::showShortcuts);
    editMenu->addAction("&Preferences...", this, [this] { showPreferences(); });

    // --- Help ---
    QMenu* helpMenu = menuBar()->addMenu("&Help");
    helpMenu->addAction("&Mouse controls", this, &MainWindow::showMouseControls);
    helpMenu->addSeparator();
    helpMenu->addAction("&About Cadeos", this, &MainWindow::showAbout);
    helpMenu->addAction("About &Qt", qApp, &QApplication::aboutQt);

    // --- Toolbars: one per group of icons ---
    const QSize iconSize(myIconSize, myIconSize);  // see setIconSize() (preference)
    QToolBar* fileBar = addToolBar("File");
    fileBar->setObjectName("FileToolbar");
    fileBar->setIconSize(iconSize);
    fileBar->addAction(newAct);
    fileBar->addAction(openAct);
    fileBar->addAction(saveAct);
    fileBar->addSeparator();
    fileBar->addAction(importAct);
    fileBar->addAction(exportAct);
    fileBar->addAction(batchExportAct);

    QToolBar* viewBar = addToolBar("View");
    viewBar->setObjectName("ViewToolbar");
    viewBar->setIconSize(iconSize);
    // Fit, standard views and rotation center are on each 3D view's own bar
    // (createViewBar); here, what applies to every view.
    viewBar->addAction(hoverAct);

    QToolBar* displayBar = addToolBar("Display");
    displayBar->setObjectName("DisplayToolbar");
    displayBar->setIconSize(iconSize);
    for (QAction* a : myDisplayFlagActs) displayBar->addAction(a);
    displayBar->addSeparator();
    for (DisplayMode m : {DisplayMode::Wireframe, DisplayMode::Shaded, DisplayMode::ShadedWithEdges})
        displayBar->addAction(myDisplayActions[m]);
    displayBar->addSeparator();
    displayBar->addAction(myConnectionsAct);
    displayBar->addAction(myOrientationAct);
    displayBar->addAction(myFrontAct);
    displayBar->addSeparator();
    displayBar->addAction(myChangeColorAct);
    displayBar->addAction(myRandomColorsAct);
    displayBar->addAction(myTransparencyAct);
    displayBar->addAction(myDeflectionAct);
    updateDisplayActions();

    QToolBar* selectBar = addToolBar("Selection");
    selectBar->setObjectName("SelectionToolbar");
    selectBar->setIconSize(iconSize);
    for (QAction* a : selectActs) {
        if (a) selectBar->addAction(a);
        else selectBar->addSeparator();
    }

    QToolBar* newBar = addToolBar("New");
    newBar->setObjectName("NewToolbar");
    newBar->setIconSize(iconSize);
    for (QAction* a : newActs) newBar->addAction(a);
    QToolBar* primitivesBar = addToolBar("Primitives");
    primitivesBar->setObjectName("PrimitivesToolbar");
    primitivesBar->setIconSize(iconSize);
    for (QAction* a : primitiveActs) primitivesBar->addAction(a);

    QToolBar* generateBar = addToolBar("Generate");
    generateBar->setObjectName("GenerateToolbar");
    generateBar->setIconSize(iconSize);
    for (QAction* a : generateActs) generateBar->addAction(a);

    QToolBar* transformBar = addToolBar("Transform");
    transformBar->setObjectName("TransformToolbar");
    transformBar->setIconSize(iconSize);
    transformBar->addAction(translateAct);
    transformBar->addAction(rotateAct);
    transformBar->addAction(scaleAct);
    transformBar->addAction(mirrorAct);
    transformBar->addAction(projectionAct);

    QToolBar* modifyBar = addToolBar("Modify");
    modifyBar->setObjectName("ModifyToolbar");
    modifyBar->setIconSize(iconSize);
    for (QAction* a : modifyActs) {
        if (a) modifyBar->addAction(a);
        else modifyBar->addSeparator();
    }
    QToolBar* measureBar = addToolBar("Measure");
    measureBar->setObjectName("MeasureToolbar");
    measureBar->setIconSize(iconSize);
    for (QAction* a : measureActs) measureBar->addAction(a);
    QToolBar* meshBar = addToolBar("Mesh");
    meshBar->setObjectName("MeshToolbar");
    meshBar->setIconSize(iconSize);
    meshBar->addAction(triangulateAct);
    meshBar->addAction(clearMeshAct);
    meshBar->addAction(meshEdgesAct);
    QToolBar* booleanBar = addToolBar("Boolean");
    booleanBar->setObjectName("BooleanToolbar");
    booleanBar->setIconSize(iconSize);
    for (QAction* a : booleanActs) booleanBar->addAction(a);
    QToolBar* parametricBar = addToolBar("Parametric");
    parametricBar->setObjectName("ParametricToolbar");
    parametricBar->setIconSize(iconSize);
    parametricBar->addAction(myEditAct);  // Edit
    parametricBar->addAction(myEditSketchAct);
    parametricBar->addAction(myUpdateAct);
    parametricBar->addAction(myUpdateAllAct);

    QMenu* toolbarsMenu = viewMenu->addMenu("Toolbars");
    for (QToolBar* bar : {fileBar, viewBar, displayBar, selectBar, newBar, generateBar,
                          modifyBar, booleanBar, measureBar, meshBar, transformBar, parametricBar})
        toolbarsMenu->addAction(bar->toggleViewAction());

}

namespace {
QString cleanText(const QString& text) { return cleanMenuText(text); }
}  // namespace

/// Every menu entry (with the menu it is in), plus the keys without a menu
/// entry: the click key and keyboard navigation (no key by default).
void MainWindow::buildShortcutRegistry() {
    DLOG_SLOW("MainWindow::buildShortcutRegistry");
    myShortcuts.clear();
    std::function<void(QMenu*, const QString&)> walk = [&](QMenu* menu, const QString& path) {
        for (QAction* a : menu->actions()) {
            if (a->isSeparator()) continue;
            const QString text = cleanText(a->text());
            if (text.isEmpty()) continue;
            if (a->menu()) {
                walk(a->menu(), path + "/" + text);
                continue;
            }
            // The same action in two menus (Duplicate): one entry.
            if (std::any_of(myShortcuts.begin(), myShortcuts.end(),
                            [a](const ShortcutEntry& e) { return e.action == a; }))
                continue;
            myShortcuts.push_back({"menu/" + path + "/" + text, path, text, a->shortcut(), a, -1});
        }
    };
    for (QAction* top : menuBar()->actions())
        if (top->menu()) walk(top->menu(), cleanText(top->text()));
    // Default keys (issue 220, the user's): over the menus' own ("" = none).
    static const std::map<QString, QString> defaultKeys = {
        {"menu/Display/Activate / deactivate selection", ""},
        {"menu/Display/Hide selection", "H"},
        {"menu/Display/Shading", ""},
        {"menu/Display/Shading with edges", ""},
        {"menu/Display/Show / hide selection", ""},
        {"menu/Display/Show only selection", "Ctrl+H"},
        {"menu/Display/Show selection", "Shift+H"},
        {"menu/Edit/Add to selection", "+"},
        {"menu/Edit/Circle selection", "C"},
        {"menu/Edit/Redo", "Ctrl+Shift+Z"},
        {"menu/Edit/Remove from selection", "-"},
        {"menu/File/Batch export...", "Ctrl+E"},
        {"menu/File/Export...", ""},
        {"menu/Generate/Extrusion", "E"},
        {"menu/Generate/Revolution", "Shift+R"},
        {"menu/Modify/Detach", "D"},
        {"menu/Modify/Split", "Shift+S"},
        {"menu/New/New face", "F"},
        {"menu/Transform/Rotation", "R"},
        {"menu/Transform/Scale", "S"},
        {"menu/Transform/Translation", "T"},
        {"menu/View/Fit all", ""},
        {"menu/View/Highlight under cursor", "P"},
        {"menu/View/Save image of the view...", "Shift+E"},
    };
    for (ShortcutEntry& e : myShortcuts)
        if (const auto it = defaultKeys.find(e.id); it != defaultKeys.end()) {
            e.defaultKey = QKeySequence(it->second, QKeySequence::PortableText);
            if (e.action) e.action->setShortcut(e.defaultKey);
        }
    const QString keys = "Keys";
    myShortcuts.push_back({"key/click", keys, "Left mouse button", QKeySequence(Qt::Key_M), nullptr, -2});
    const std::pair<int, const char*> nav[] = {{kKeyForward, "Navigation: zoom in"},
                                               {kKeyBackward, "Navigation: zoom out"},
                                               {kKeyLeft, "Navigation: left"},
                                               {kKeyRight, "Navigation: right"},
                                               {kKeySpace, "Navigation: orbit (held)"}};
    for (const auto& [role, label] : nav)
        myShortcuts.push_back({QString("key/nav%1").arg(role), keys, label, QKeySequence(), nullptr, role});
    // Operation panels: keys of their buttons (Cancel is Esc, fixed).
    const QString panel = "Operation panel";
    // (Alt+A: under the fingers, as Salome's Apply and Close; Return / Ctrl+Return as well)
    myShortcuts.push_back({"panel/ok", panel, "OK", QKeySequence(Qt::ALT | Qt::Key_A), nullptr, kRolePanelOk});
    myShortcuts.push_back({"panel/ok2", panel, "OK (another key)", QKeySequence(Qt::Key_Return), nullptr, kRolePanelOk2});
    myShortcuts.push_back({"panel/again", panel, "OK & Continue", QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_A), nullptr,
                           kRolePanelAgain});
    myShortcuts.push_back({"panel/again2", panel, "OK & Continue (another key)", QKeySequence(Qt::CTRL | Qt::Key_Return),
                           nullptr, kRolePanelAgain2});
    myShortcuts.push_back({"panel/cancel", panel, "Cancel", QKeySequence(Qt::Key_Escape), nullptr, kRolePanelCancel});
}

/// A toolbar button's key in the preferences: its menu entry's, else its toolbar's.
// Default toolbar labels (the user's own, as short as possible); Preferences > Toolbar labels
// replaces them. Keys: the shortcut registry's ids (menu/<menu>/<entry>).
static const std::map<QString, QString>& defaultToolbarLabels() {
    static const std::map<QString, QString> labels{
    {"menu/New/New arc", "Arc"},
    {"menu/Edit/Parametric", "Param."},
    {"menu/Edit/Edit", "Edit"},
    {"menu/Edit/Dissociate", "Dissoc."},
    {"menu/Edit/Make parametric", "Make"},
    {"menu/Edit/Update all", "All"},
    {"menu/Generate/Block", "Block"},
    {"menu/New/New circle", "Circle"},
    {"menu/New/New ellipse", "Ellipse"},
    {"menu/New/New ellipse arc", "Ell. Arc"},
    {"menu/Generate/Filling", "Filling"},
    {"menu/Edit/Edit sketch", "Sketch"},
    {"menu/New/New compound", "Comp."},
    {"menu/New/New compsolid", "Comps."},
    {"menu/New/New edge", "Edge"},
    {"menu/New/New face", "Face"},
    {"menu/New/New folder", "Folder"},
    {"menu/New/New point", "Point"},
    {"menu/New/New shell", "Shell"},
    {"menu/New/New sketch", "Sketch"},
    {"menu/New/New cutting plane", "Cut"},
    {"menu/New/New solid", "Solid"},
    {"menu/New/New vector", "Vector"},
    {"menu/New/New wire", "Wire"},
    {"menu/Edit/Add to selection", "Add"},
    {"menu/Edit/Circle selection", "Circle"},
    {"menu/Edit/Duplicate", "Dupl."},
    {"menu/Edit/Empty selection", "Empty"},
    {"menu/Edit/Remove from selection", "Remove"},
    {"menu/Edit/Select all in contact", "Contact"},
    {"menu/Edit/Select sub-shapes/Whole objects", "None"},
    {"menu/Edit/Selection channel 1", "1"},
    {"menu/Edit/Selection channel 2", "2"},
    {"menu/Edit/Selection channel 3", "3"},
    {"menu/Edit/Selection channel 4", "4"},
    {"menu/File/Batch export...", "Batch"},
    {"menu/File/New study", "New"},
    {"menu/File/Open study...", "Open"},
    {"menu/Generate/Extrusion", "Extr."},
    {"menu/Generate/Helical extrusion", "Helical"},
    {"menu/Generate/Revolution", "Rev."},
    {"menu/Measure/Distance", "Dist."},
    {"menu/Modify/Add sub-shapes", "Add"},
    {"menu/Modify/Chamfer", "Chamf."},
    {"menu/Modify/Remove sub-shapes", "Remove"},
    {"menu/Modify/Sewing", "Sew."},
    {"menu/Operations/Closest points", "Closest"},
    {"menu/Operations/Normal", "Norm."},
    {"menu/Operations/Projection", "Proj."},
    {"menu/Primitives/Cylinder", "Cyl."},
    {"menu/New/Rectangle", "Rect."},
    {"menu/Transform/Move to", "Move"},
    {"menu/Transform/Rotation", "Rot."},
    {"menu/Transform/Translation", "Transl."},
    {"menu/Display/Bring to front", "To Front"},
    {"menu/Display/Change color", "Color"},
    {"menu/Display/Connections", "Connect."},
    {"menu/Display/Orientation", "Orient."},
    {"menu/Measure/Get boundary shapes", "Bound."},
    {"menu/Display/Shading with edges", "Edges"},
    {"menu/Display/Wireframe", "Wirefr."},
    {"menu/Display/Display precision", "Prec."},
    {"menu/View/Highlight under cursor", "Hover"},
    {"menu/Display/Set random colors", "Random"},
    {"menu/Display/Transparency", "Transp."},
    {"menu/Measure/Closest points", "Closest"},
    {"menu/Measure/Normal", "Norm."},
    {"menu/Measure/Tangent", "Tang."},
    {"menu/Modify/Merge edges", "Merge"},
    {"menu/Transform/Projection", "Proj."},
    };
    return labels;
}

QString MainWindow::toolbarActionId(QAction* action) const {
    for (const ShortcutEntry& e : myShortcuts)
        if (e.action == action) return e.id;
    for (QToolBar* bar : findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly))
        if (bar->actions().contains(action)) return "toolbar/" + bar->objectName() + "/" + cleanText(action->text());
    return cleanText(action->text());
}

void MainWindow::applyToolbarLabels() {
    DLOG_SLOW("MainWindow::applyToolbarLabels");
    const auto s = openSettings();
    const int position = s->value("toolbar/labelPosition", 0).toInt();
    const Qt::ToolButtonStyle style = position == 1   ? Qt::ToolButtonTextUnderIcon
                                      : position == 2 ? Qt::ToolButtonTextBesideIcon
                                                      : Qt::ToolButtonIconOnly;
    QFont font = QApplication::font();
    if (const double size = s->value("toolbar/labelFontSize", 0.0).toDouble(); size > 0) font.setPointSizeF(size);
    font.setBold(s->value("toolbar/labelBold", false).toBool());
    font.setItalic(s->value("toolbar/labelItalic", false).toBool());
    // The main window's toolbars (not the 3D views' own bars).
    for (QToolBar* bar : findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly)) {
        bar->setToolButtonStyle(style);
        bar->setFont(font);
        for (QAction* a : bar->actions()) {
            if (a->isSeparator() || a->text().isEmpty()) continue;
            // The user's label, else a short one of its own (a->property "shortLabel"), else its name.
            const QString id = toolbarActionId(a);
            QString own = s->value("toolbarLabels/" + id).toString();
            if (own.isEmpty())
                if (const auto found = defaultToolbarLabels().find(id); found != defaultToolbarLabels().end())
                    own = found->second;
            if (own.isEmpty()) own = a->property("shortLabel").toString();
            QString name = cleanText(a->text());
            if (name.endsWith("...")) name.chop(3);
            a->setIconText(own.isEmpty() ? name : own);
        }
    }
}

/// Each toolbar button's label (empty: its name).
void MainWindow::editToolbarLabels(QWidget* parent) {
    DLOG_SLOW("MainWindow::editToolbarLabels");
    QDialog dialog(parent);
    dialog.setWindowTitle("Toolbar labels");
    auto* layout = new QVBoxLayout(&dialog);
    auto* table = new QTableWidget;
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({"Button", "Label"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    const auto s = openSettings();
    std::vector<QString> ids;
    for (QToolBar* bar : findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly))
        for (QAction* a : bar->actions()) {
            if (a->isSeparator() || a->text().isEmpty()) continue;
            const QString id = toolbarActionId(a);
            if (std::find(ids.begin(), ids.end(), id) != ids.end()) continue;
            ids.push_back(id);
            const int row = table->rowCount();
            table->insertRow(row);
            auto* name = new QTableWidgetItem(a->icon(), cleanText(a->text()));
            name->setFlags(Qt::ItemIsEnabled);
            table->setItem(row, 0, name);
            QString fallback = a->property("shortLabel").toString();
            if (const auto found = defaultToolbarLabels().find(id); found != defaultToolbarLabels().end())
                fallback = found->second;
            auto* label = new QTableWidgetItem(s->value("toolbarLabels/" + id, fallback).toString());
            table->setItem(row, 1, label);
        }
    layout->addWidget(table);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(520, 600);
    if (dialog.exec() != QDialog::Accepted) return;
    for (int row = 0; row < table->rowCount(); ++row) {
        const QString text = table->item(row, 1)->text().trimmed();
        if (text.isEmpty()) s->remove("toolbarLabels/" + ids[size_t(row)]);
        else s->setValue("toolbarLabels/" + ids[size_t(row)], text);
    }
    s->sync();
    applyToolbarLabels();
}

/// The keys saved in the preferences (or the defaults) on the actions.
void MainWindow::applyShortcuts() {
    DLOG_SLOW("MainWindow::applyShortcuts");
    const auto settings = openSettings();
    settings->beginGroup("shortcuts");
    myNavKeys.clear();
    for (const ShortcutEntry& e : myShortcuts) {
        const QKeySequence key = settings->contains(e.id)
                                     ? QKeySequence(settings->value(e.id).toString(), QKeySequence::PortableText)
                                     : e.defaultKey;
        if (e.action) e.action->setShortcut(key);
        else if (e.role == -2) myClickKey = key;
        else if (e.role == kRolePanelOk) myPanelOkKey = key;
        else if (e.role == kRolePanelAgain) myPanelAgainKey = key;
        else if (e.role == kRolePanelOk2) myPanelOkKey2 = key;
        else if (e.role == kRolePanelAgain2) myPanelAgainKey2 = key;
        else if (e.role == kRolePanelCancel) continue;  // Esc, fixed
        else myNavKeys[e.role] = key;
    }
    refreshTooltips();
}

/// Tooltips: the name, and the shortcut if any (nothing more).
void MainWindow::refreshTooltips() {
    DLOG_SLOW("MainWindow::refreshTooltips");
    for (QAction* a : findChildren<QAction*>()) {
        QString tip = cleanText(a->text());
        if (!a->shortcut().isEmpty()) tip += " (" + a->shortcut().toString(QKeySequence::NativeText) + ")";
        a->setToolTip(tip);
    }
}

/// Edit > Keyboard shortcuts: one row per menu entry and key, grouped by menu;
/// conflicts are shown in red and must be solved before OK.
void MainWindow::showShortcuts() {
    DLOG_SLOW("MainWindow::showShortcuts");
    QDialog dialog(this);
    dialog.setWindowTitle("Keyboard shortcuts");
    dialog.resize(560, 640);
    auto* layout = new QVBoxLayout(&dialog);
    auto* filter = new QLineEdit;
    filter->setPlaceholderText("Search");
    filter->setClearButtonEnabled(true);
    // Search by key: press a shortcut, only the commands using it stay.
    auto* keyFilter = new QKeySequenceEdit;
    keyFilter->setToolTip("Press a shortcut");
    auto* keyClear = new QToolButton;
    keyClear->setIcon(style()->standardIcon(QStyle::SP_LineEditClearButton));
    connect(keyClear, &QToolButton::clicked, keyFilter, &QKeySequenceEdit::clear);
    auto* searchRow = new QHBoxLayout;
    searchRow->addWidget(filter, 2);
    searchRow->addWidget(new QLabel("Key:"));
    searchRow->addWidget(keyFilter, 1);
    searchRow->addWidget(keyClear);
    layout->addLayout(searchRow);
    auto* tree = new QTreeWidget;
    tree->setColumnCount(2);
    tree->setHeaderLabels({"Command", "Shortcut"});
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    tree->header()->resizeSection(1, 190);
    tree->header()->setStretchLastSection(false);
    layout->addWidget(tree, 1);
    auto* status = new QLabel;
    status->setStyleSheet("color: #c01c28");
    layout->addWidget(status);
    auto* buttons = new QHBoxLayout;
    auto* resetAll = new QPushButton("Reset all");
    buttons->addWidget(resetAll);
    buttons->addStretch();
    auto* cancel = new QPushButton("Cancel");
    auto* ok = new QPushButton("&OK");
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);

    // Current keys.
    std::vector<QKeySequence> keys;
    for (const ShortcutEntry& e : myShortcuts)
        keys.push_back(e.action                       ? e.action->shortcut()
                       : e.role == -2                 ? myClickKey
                       : e.role == kRolePanelOk       ? myPanelOkKey
                       : e.role == kRolePanelAgain    ? myPanelAgainKey
                       : e.role == kRolePanelOk2      ? myPanelOkKey2
                       : e.role == kRolePanelAgain2   ? myPanelAgainKey2
                       : e.role == kRolePanelCancel   ? QKeySequence(Qt::Key_Escape)
                                                      : myNavKeys[e.role]);
    std::vector<QKeySequenceEdit*> edits;
    std::vector<QTreeWidgetItem*> rows;
    std::map<QString, QTreeWidgetItem*> categories;
    // Keys used by Cadeos itself, never available.
    const QList<QKeySequence> reserved = {QKeySequence(Qt::Key_Escape), QKeySequence(Qt::Key_Delete),
                                          QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)};
    auto check = [&] {
        std::map<QString, std::vector<size_t>> byKey;
        for (size_t i = 0; i < edits.size(); ++i) {
            const QKeySequence k = edits[i]->keySequence();
            if (!k.isEmpty()) byKey[k.toString(QKeySequence::PortableText)].push_back(i);
        }
        QStringList problems;
        for (size_t i = 0; i < rows.size(); ++i) rows[i]->setBackground(0, QBrush());
        for (const auto& [key, users] : byKey) {
            // Reserved keys: only the operation panel's own entries may use them.
            const bool isReserved = reserved.contains(QKeySequence(key, QKeySequence::PortableText)) &&
                                    std::any_of(users.begin(), users.end(), [&](size_t i) {
                                        return myShortcuts[i].role != kRolePanelOk &&
                                               myShortcuts[i].role != kRolePanelAgain &&
                                               myShortcuts[i].role != kRolePanelOk2 &&
                                               myShortcuts[i].role != kRolePanelAgain2 &&
                                               myShortcuts[i].role != kRolePanelCancel;
                                    });
            if (users.size() < 2 && !isReserved) continue;
            QStringList names;
            for (size_t i : users) {
                rows[i]->setBackground(0, QColor(255, 200, 200));
                names << myShortcuts[i].label;
            }
            problems << (isReserved ? QString("%1 is reserved (%2)").arg(key, names.join(", "))
                                    : QString("%1: %2").arg(key, names.join(", ")));
        }
        status->setText(problems.isEmpty() ? QString() : "Conflicts: " + problems.join("; "));
        ok->setEnabled(problems.isEmpty());
    };
    for (size_t i = 0; i < myShortcuts.size(); ++i) {
        const ShortcutEntry& e = myShortcuts[i];
        QTreeWidgetItem*& cat = categories[e.category];
        if (!cat) {
            cat = new QTreeWidgetItem(tree, {e.category});
            cat->setFirstColumnSpanned(true);
            QFont bold = cat->font(0);
            bold.setBold(true);
            cat->setFont(0, bold);
            cat->setExpanded(true);
        }
        auto* row = new QTreeWidgetItem(cat, {e.label});
        if (e.action) row->setIcon(0, e.action->icon());
        auto* edit = new QKeySequenceEdit(keys[i]);
        edit->setEnabled(e.role != kRolePanelCancel);  // Esc cancels, always
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
        edit->setClearButtonEnabled(true);
#endif
        connect(edit, &QKeySequenceEdit::keySequenceChanged, &dialog, [edit, &check](const QKeySequence& k) {
            if (k.count() > 1) {  // one key combination only
                QSignalBlocker block(edit);
                edit->setKeySequence(QKeySequence(k[0]));
            }
            check();
        });
        tree->setItemWidget(row, 1, edit);
        edits.push_back(edit);
        rows.push_back(row);
    }
    auto applyFilter = [&] {
        const QString text = filter->text();
        // The key pressed: its first chord only (one key combination).
        const QKeySequence pressed = keyFilter->keySequence().isEmpty()
                                         ? QKeySequence()
                                         : QKeySequence(keyFilter->keySequence()[0]);
        for (auto& [name, cat] : categories) {
            bool any = false;
            for (int i = 0; i < cat->childCount(); ++i) {
                QTreeWidgetItem* row = cat->child(i);
                const auto idx = size_t(std::find(rows.begin(), rows.end(), row) - rows.begin());
                const QKeySequence own = edits[idx]->keySequence();
                const bool keyMatch = pressed.isEmpty() || (!own.isEmpty() && QKeySequence(own[0]) == pressed);
                const bool match = keyMatch &&
                                   (text.isEmpty() || row->text(0).contains(text, Qt::CaseInsensitive) ||
                                    name.contains(text, Qt::CaseInsensitive) ||
                                    own.toString().contains(text, Qt::CaseInsensitive));
                row->setHidden(!match);
                any = any || match;
            }
            cat->setHidden(!any);
        }
    };
    connect(filter, &QLineEdit::textChanged, &dialog, applyFilter);
    connect(keyFilter, &QKeySequenceEdit::keySequenceChanged, &dialog, applyFilter);
    connect(resetAll, &QPushButton::clicked, &dialog, [&] {
        for (size_t i = 0; i < edits.size(); ++i) {
            QSignalBlocker block(edits[i]);
            edits[i]->setKeySequence(myShortcuts[i].defaultKey);
        }
        check();
    });
    check();
    if (dialog.exec() != QDialog::Accepted) return;
    // Only what differs from the defaults is saved.
    const auto settings = openSettings();
    settings->beginGroup("shortcuts");
    for (size_t i = 0; i < edits.size(); ++i) {
        const QKeySequence k = edits[i]->keySequence();
        if (k == myShortcuts[i].defaultKey) settings->remove(myShortcuts[i].id);
        else settings->setValue(myShortcuts[i].id, k.toString(QKeySequence::PortableText));
    }
    settings->endGroup();
    settings->sync();
    applyShortcuts();
}

void MainWindow::createSidePanel() {
    DLOG_SLOW("MainWindow::createSidePanel");
    // --- Object tree (collections / objects, Blender-like) ---
    myTree = new SceneTree([this](const QList<QTreeWidgetItem*>& moved, QTreeWidgetItem* parent) {
        return canDrop(moved, parent);
    });
    myTree->setExpandsOnDoubleClick(false);  // a double click sets the target folder, never folds / unfolds it
    static_cast<SceneTree*>(myTree)->setUidOf([this](QTreeWidgetItem* it) -> qint64 {
        const Part* p = partOf(it);
        return p ? p->uid : 0;
    });
    myTree->setItemDelegate(new CutItemDelegate(myTree));
    myTree->setColumnCount(5);
    myTree->setHeaderHidden(true);
    myTree->header()->setStretchLastSection(false);
    myTree->header()->setSectionResizeMode(kColName, QHeaderView::Stretch);
    // Fixed widths (the icons' size): "resize to contents" measured every row again
    // at each icon set, seconds per update with thousands of objects.
    // Narrow: eye, check mark and padlock close together.
    const int iconColumn = myTree->style()->pixelMetric(QStyle::PM_SmallIconSize) + 4;
    // The header's minimum section size follows the font and the style (40 pixels and more
    // with some): it would widen the icon columns.
    myTree->header()->setMinimumSectionSize(iconColumn);
    for (int column : {kColEye, kColSel, kColLock, kColMesh}) {
        myTree->header()->setSectionResizeMode(column, QHeaderView::Fixed);
        myTree->header()->resizeSection(column, iconColumn);
    }
    // The eye and check columns are shown first (left), the names keep the tree
    // indentation.
    myTree->header()->moveSection(kColEye, 0);
    myTree->header()->moveSection(kColSel, 1);
    myTree->header()->moveSection(myTree->header()->visualIndex(kColLock), 2);
    myTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    myTree->setDragDropMode(QAbstractItemView::InternalMove);
    // Rename with F2 or the context menu; double-click activates a collection.
    myTree->setEditTriggers(QAbstractItemView::NoEditTriggers);  // F2: the Edit > Rename action
    myTree->setExpandsOnDoubleClick(false);
    myTree->setContextMenuPolicy(Qt::CustomContextMenu);
    // Ghosts selected in the tree: their shapes marked in the view (#ff0055).
    connect(myTree, &QTreeWidget::itemSelectionChanged, this, [this] {
        std::vector<TopoDS_Shape> shapes;
        for (QTreeWidgetItem* it : myTree->selectedItems())
            if (const Part* g = partOf(it); g && g->ghost && !g->shape.IsNull()) shapes.push_back(g->shape);
        if (shapes.empty() && myJournalMarked != "ghosts") return;
        myJournalMarked.clear();
        showJournalMarks({}, shapes, shapes.empty() ? QString() : "ghosts");
    });
    connect(myTree, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem* item, int) {
                if (const Part* g = partOf(item); g && g->ghost) {  // a ghost: Edit (never the target)
                    editGhost(g->uid);
                    return;
                }
                // Any item: the target (again: no target); renaming is F2 (issue 143).
                setActiveCollection(item == myActiveCollection ? nullptr : item);
            });

    connect(myTree, &QTreeWidget::itemSelectionChanged, this, &MainWindow::onTreeSelectionChanged);
    connect(myTree, &QTreeWidget::itemPressed, this, [this] {
        if (myTree->selectionMode() == QAbstractItemView::ExtendedSelection &&
            !(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
            myKeptSubShapes.clear();  // a new selection
    });
    connect(myTree, &QTreeWidget::itemChanged, this, &MainWindow::onItemChanged);
    // The eye and the check mark: handled on the press (eventFilter), never selecting.
    // After a drag and drop, visibility depends on the new collection.
    // One update for many insertions (an import, a study opened: thousands of
    // objects inserted one by one each asked for one, seconds each).
    connect(myTree->model(), &QAbstractItemModel::rowsInserted, this, [this] {
        myItemIndexValid = false;
        if (!myVisibilityQueued) {
            myVisibilityQueued = true;
            QTimer::singleShot(0, this, [this] {
                myVisibilityQueued = false;
                updateVisibility();
            });
        }
        if (!myLoading) setModified(true);
    });
    connect(myTree->model(), &QAbstractItemModel::rowsRemoved, this, [this] { myItemIndexValid = false; });
    connect(myTree->model(), &QAbstractItemModel::rowsMoved, this, [this] { myItemIndexValid = false; });
    connect(myTree->model(), &QAbstractItemModel::modelReset, this, [this] { myItemIndexValid = false; });
    connect(myTree->model(), &QAbstractItemModel::layoutChanged, this, [this] { myItemIndexValid = false; });
    connect(myTree, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu;
        const QIcon folder = icons::newFolder();
        QTreeWidgetItem* it = myTree->itemAt(pos);
        // The right-clicked item framed while its menu is open.
        static_cast<SceneTree*>(myTree)->setMenuItem(it);
        connect(&menu, &QMenu::aboutToHide, this, [this] { static_cast<SceneTree*>(myTree)->setMenuItem(nullptr); });
        if (Part* g = partOf(it); g && g->ghost) {  // a ghost: Edit, or back among the objects
            const qint64 uid = g->uid;
            QAction* edit = menu.addAction(icons::editParametric(), "Edit", this, [this, uid] { editGhost(uid); });
            edit->setEnabled(g->hasRemake() && !myPanel);
            menu.addAction("Restore", this, [this, uid] {
                Part* p = partByUid(uid);
                if (!p || !p->ghost) return;
                QString why;
                if (!ensureShape(p, why)) {
                    showError("Restore: " + why);
                    return;
                }
                p->ghost = false;
                setPartVisible(p, true);
                refreshGhostTree();
                updateRemakeStyles();
                updateVisibility();
                setModified(true);
            });
            menu.exec(myTree->viewport()->mapToGlobal(pos));
            return;
        }
        // First: Edit (its operation, a sketch's lines; it becomes the selection), then Update (a parametric object, its
        // stale ancestors first).
        if (const Part* p = partOf(it); p && (p->hasRemake() || (p->kind == PrimKind::Sketch && !p->sketch.isEmpty()))) {
            menu.addAction(icons::editParametric(), "Edit", this, [this, it] {
                myTree->clearSelection();
                it->setSelected(true);
                myEditAct->trigger();
            });
            if (p->kind == PrimKind::Sketch && !p->sketch.isEmpty() && !mySketching)  // its drawing (Edit: its plane)
                menu.addAction(icons::editSketch(), "Edit sketch", this, [this, it] {
                    myTree->clearSelection();
                    it->setSelected(true);
                    editSelectedSketch();
                });
            if (p->hasRemake()) {
                const qint64 uid = p->uid;
                menu.addAction(icons::updateParametric(), "Update", this, [this, uid] { updateParametric(partByUid(uid)); });
            }
            menu.addSeparator();
        }
        // New folder: after the right-clicked item, a folder too (issue 196); New sub-folder: inside a folder.
        menu.addAction(folder, "New folder", this, [this, it] { newCollection(nullptr, it); });
        if (isCollection(it) && !isLabel(it)) menu.addAction(folder, "New sub-folder", this, [this, it] { newCollection(it); });
        menu.addAction(icons::newLabel(), "New label", this, [this, it] { newLabel(it); });
        if (isCollection(it) && !isLabel(it))
            menu.addAction(icons::newLabel(), "New sub-label", this, [this, it] { newLabel(it, true); });  // (issue 211)
        // Collapse: the selected folders (and the folders inside them) folded; Collapse all (issue 171): every folder,
        // only the top level seen.
        if (!selectedFolders().empty() || (isCollection(it) && !isLabel(it)))
            menu.addAction(icons::collapseAll(), "Collapse", this, [this, it] {
                std::vector<QTreeWidgetItem*> folders = selectedFolders();
                if (!it->isSelected() && isCollection(it) && !isLabel(it)) folders = {it};
                std::function<void(QTreeWidgetItem*)> fold = [&](QTreeWidgetItem* f) {
                    for (int i = 0; i < f->childCount(); ++i)
                        if (isCollection(f->child(i)) && !isLabel(f->child(i))) fold(f->child(i));
                    f->setExpanded(false);
                };
                for (QTreeWidgetItem* f : folders) fold(f);
                myKeepMenuSelection = true;
            });
        menu.addAction(icons::collapseAll(), "Collapse all", this, [this] { myTree->collapseAll(); });
        if (isLabel(it)) {  // a label: its text, its style, deleted
            menu.addAction("Label style...", this, [this, it] { editLabelStyle(it); });
            menu.addAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView), "Rename", this,
                           [this, it] { myTree->editItem(it, kColName); });
            menu.addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Delete", this, [this, it] {
                myTree->clearSelection();
                it->setSelected(true);
                deleteSelection();
            });
            menu.exec(myTree->viewport()->mapToGlobal(pos));
            return;
        }
        // A right click outside the selection does not select: the actions act on
        // that item (selected while they run), then the selection comes back.
        std::optional<Channel> before;
        if (it && !it->isSelected()) {
            before = captureSelection();
            // Selected only as the menu closes (before the chosen action runs).
            connect(&menu, &QMenu::aboutToHide, this, [this, it] {
                mySyncing = true;
                {
                    QSignalBlocker block(myTree);
                    myTree->clearSelection();
                    it->setSelected(true);
                }
                mySyncing = false;
                resyncSelection(false);
            });
        }
        if (Part* p = partOf(it); p && isAggregate(p->shape))
            menu.addAction(icons::folder(), "To folder", this,
                           &MainWindow::compoundToCollection);
        if (isCollection(it) && !isLabel(it) && it->childCount() > 0)  // (any aggregate: issue 202)
            for (const auto& [kind, title] : {std::pair{PrimKind::Wire, "To wire"}, {PrimKind::Shell, "To shell"},
                                              {PrimKind::CompSolid, "To compsolid"}, {PrimKind::Compound, "To compound"}}) {
                const PrimKind k = kind;
                menu.addAction(icons::primitive(k), title, this, [this, k] { collectionTo(k); });
            }
        {  // any item can be the target: a folder (new objects inside), an object or a label (after it)
            menu.addSeparator();
            if (it == myActiveCollection)
                menu.addAction(style()->standardIcon(QStyle::SP_DialogCancelButton), "Unset target", this, [this] { setActiveCollection(nullptr); });
            else
                menu.addAction(style()->standardIcon(QStyle::SP_ArrowForward), "Set as target", this, [this, it] { setActiveCollection(it); });
        }
        if (isCollection(it)) {
            // On every selected folder (the right-clicked one is selected as the menu closes).
            menu.addAction(style()->standardIcon(QStyle::SP_DirOpenIcon), "Ungroup", this, [this] {
                std::vector<QTreeWidgetItem*> folders = selectedFolders();
                // The deepest first: their content goes into the folders above, ungrouped next.
                auto depth = [](QTreeWidgetItem* f) {
                    int d = 0;
                    for (QTreeWidgetItem* up = f->parent(); up; up = up->parent()) ++d;
                    return d;
                };
                std::stable_sort(folders.begin(), folders.end(),
                                 [&](QTreeWidgetItem* a, QTreeWidgetItem* b) { return depth(a) > depth(b); });
                for (QTreeWidgetItem* f : folders) ungroupCollection(f);
            });
            // Their objects themselves selected (a selected folder only stands for them).
            menu.addAction(icons::selectContent(), "Select content", this, [this] {
                selectFolderContent(selectedFolders());
                myKeepMenuSelection = true;  // the selection made stays
            });
            menu.addAction(icons::randomColors(), "Set random colors on content", this, [this] {
                selectFolderContent(selectedFolders());
                setRandomColors();
            });
        }
        if (it) {
            // On the selection; a right-click outside it: that item only.
            auto apply = [this, it](auto change) {
                return [this, it, change] {
                    if (!it->isSelected()) {
                        myTree->clearSelection();
                        it->setSelected(true);
                    }
                    change();
                };
            };
            menu.addSeparator();
            using ES = icons::EyeState;
            menu.addAction(icons::eye(ES::Visible), "Show", this, apply([this] { setSelectionFlags(true, true, false, false); }));
            if (Part* p = partOf(it); p && p->hasHiddenSubShapes())
                menu.addAction(icons::eye(icons::EyeState::Visible), "Show all sub-shapes", this,
                               apply([this] { showAllFaces(); }));
            menu.addAction(icons::eye(ES::Hidden), "Hide", this, apply([this] { setSelectionFlags(true, false, false, false); }));
            menu.addAction(icons::eye(ES::Visible), "Show only", this, [this, it] {
                if (!it->isSelected()) {  // right-click outside the selection: that item only
                    myTree->clearSelection();
                    it->setSelected(true);
                }
                showOnlySelection();
            })->setShortcut(myShowOnlyAct->shortcut());
            menu.addAction(icons::meshState(3), "Show mesh", this, apply([this] { setMeshesShown(selectedObjects(), true); }));
            menu.addAction(icons::meshState(2), "Hide mesh", this, apply([this] { setMeshesShown(selectedObjects(), false); }));
            menu.addAction(icons::check(ES::Visible), "Activate", this, apply([this] { setSelectionFlags(false, false, true, true); }));
            menu.addAction(icons::check(ES::Hidden), "Deactivate", this, apply([this] { setSelectionFlags(false, false, true, false); }));
            menu.addAction(icons::check(ES::Visible), "Activate only", this, [this, it] {
                if (!it->isSelected()) {
                    myTree->clearSelection();
                    it->setSelected(true);
                }
                selectableOnlySelection();
            })->setShortcut(myActivateOnlyAct->shortcut());
            menu.addAction(icons::lock(ES::Visible), "Lock", this, apply([this] { setSelectionLocked(true); }));
            menu.addAction(icons::lock(ES::Hidden), "Unlock", this, apply([this] { setSelectionLocked(false); }));
            // Highlight (issue 194): the names of the selected items framed in the tree, or no longer.
            const bool lit = partOf(it) ? !partOf(it)->highlight.isEmpty() : !it->data(kColName, kRoleHighlighted).toString().isEmpty();
            menu.addAction(lit ? "Remove highlight" : "Highlight", this, apply([this, lit] { setSelectionHighlighted(!lit); }));
            menu.addSeparator();
            addDisplayMenu(menu);
            menu.addAction(myChangeColorAct);
            menu.addAction(myRandomColorsAct);
            menu.addAction(myResetColorAct);
            menu.addAction(myTransparencyAct);
            menu.addAction(myDeflectionAct);
            menu.addSeparator();
            menu.addAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView), "Rename", this,
                           [this, it] { myTree->editItem(it, kColName); })->setShortcut(myRenameAct->shortcut());
            menu.addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Delete", this,
                           &MainWindow::deleteSelection)->setShortcut(QKeySequence::Delete);
        }
        // Out of their folders in one click (issue 100).
        bool inFolder = false;
        for (QTreeWidgetItem* s : myTree->selectedItems()) inFolder = inFolder || s->parent();
        if (inFolder)
            menu.addAction("Send to root", this, [this] {
                std::vector<QTreeWidgetItem*> items;
                for (QTreeWidgetItem* s : myTree->selectedItems())
                    if (s->parent() && !ancestorSelected(s)) items.push_back(s);
                agentMoveItems(items, nullptr);
                myKeepMenuSelection = true;
            });
        if (myTree->selectedItems().size() >= 2) {
            menu.addSeparator();
            menu.addAction("Sort by name", this, [this] {
                sortSelectionByName();
                myKeepMenuSelection = true;
            });
        }
        menu.exec(myTree->viewport()->mapToGlobal(pos));
        if (before && !myPanel && !myKeepMenuSelection) restoreSelection(*before);  // (an operation opened takes it)
        myKeepMenuSelection = false;
    });

    // Delete key: handled in the application event filter (any 3D view, the tree...).

    auto* newColl = new QPushButton(icons::newFolder(),
                                    "New folder");
    connect(newColl, &QPushButton::clicked, this, [this] {  // after the target, a folder too (issues 141, 221)
        QTreeWidgetItem* target = targetItem();
        if (!target) newCollection();
        else newCollection(nullptr, target);
    });

    auto* newLabelButton = new QPushButton(icons::newLabel(), "New label");
    connect(newLabelButton, &QPushButton::clicked, this, [this] { newLabel(myTree->currentItem() && myTree->currentItem()->isSelected() ? myTree->currentItem() : nullptr); });
    auto* treeBox = new QWidget;
    auto* treeLayout = new QVBoxLayout(treeBox);
    treeLayout->setContentsMargins(0, 0, 0, 0);
    myTreePage = new QWidget;
    auto* pageLayout = new QVBoxLayout(myTreePage);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    treeLayout->addWidget(myTreePage);
    myTreeButtons = new QWidget;
    auto* treeButtons = new QHBoxLayout(myTreeButtons);
    treeButtons->setContentsMargins(0, 0, 0, 0);
    treeButtons->addWidget(newColl);
    treeButtons->addWidget(newLabelButton);
    // Ghosts: what objects are made from but is no longer in the tree (deleted, or an object's state before
    // an in-place change), listed under the tree while pressed.
    myGhostsButton = new QPushButton(grayedIcon(icons::folder()), "Show ghosts");
    myGhostsButton->setCheckable(true);
    connect(myGhostsButton, &QPushButton::toggled, this, [this](bool on) {
        // Released: the ghosts shown in the views meanwhile are hidden again.
        bool any = false;
        if (!on)
            for (const auto& up : myParts) {
                if (!up->ghost) continue;
                for (int view : viewIds()) {
                    Part::ViewLook look = up->lookIn(view);
                    if (!look.visible) continue;
                    look.visible = false;
                    up->setLookIn(view, look, viewIds());
                    any = true;
                }
            }
        refreshGhostTree();
        updateVisibility();  // (ghosts are shown only while it is down)
        if (any) setModified(true);
    });
    treeButtons->addWidget(myGhostsButton);
    pageLayout->addWidget(myTreeButtons);
    // A narrow tree: the buttons show their icon only (their name stays the tooltip).
    myFitTreeButtons = iconsWhenNarrow(myTreeButtons, {newColl, newLabelButton, myGhostsButton});
    // Saved cameras: a panel of their own (issue 187), above the tree: Save camera, New folder, New label; the cameras
    // (double click: applied to the active view), folders and labels renamed, reordered by drag and drop, deleted.
    myCamerasBox = new QWidget;
    {
        auto* layout = new QVBoxLayout(myCamerasBox);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* buttonRow = new QWidget;
        auto* buttons = new QHBoxLayout(buttonRow);
        buttons->setContentsMargins(0, 0, 0, 0);
        auto* save = new QPushButton(icons::saveView(), "Save camera");
        connect(save, &QPushButton::clicked, this, &MainWindow::saveCamera);
        auto* folderButton = new QPushButton(icons::newFolder(), "New folder");
        connect(folderButton, &QPushButton::clicked, this, [this] { newCameraItem(1); });
        auto* labelButton = new QPushButton(icons::newLabel(), "New label");
        connect(labelButton, &QPushButton::clicked, this, [this] { newCameraItem(2); });
        for (QPushButton* b : {save, folderButton, labelButton}) buttons->addWidget(b);
        iconsWhenNarrow(buttonRow, {save, folderButton, labelButton});  // (like the tree's)
        layout->addWidget(buttonRow);
        myCameraTree = new QTreeWidget;
        layout->addWidget(myCameraTree);
    }
    myCameraTree->setObjectName("cameraTree");
    myCameraTree->setHeaderHidden(true);
    myCameraTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    myCameraTree->setDragDropMode(QAbstractItemView::InternalMove);
    myCameraTree->setEditTriggers(QAbstractItemView::EditKeyPressed);  // F2
    myCameraTree->setExpandsOnDoubleClick(false);
    myCameraTree->setContextMenuPolicy(Qt::CustomContextMenu);
    myCameraTree->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    connect(myCameraTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (cameraKind(item) == 1) item->setExpanded(!item->isExpanded());
        else applyCamera(item);
    });
    connect(myCameraTree, &QTreeWidget::itemChanged, this, [this] { setModified(true); });  // renamed
    connect(myCameraTree->model(), &QAbstractItemModel::rowsMoved, this, [this] { setModified(true); });
    connect(myCameraTree, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QTreeWidgetItem* it = myCameraTree->itemAt(pos);
        QMenu menu;
        if (it) {
            if (!it->isSelected()) {
                myCameraTree->clearSelection();
                it->setSelected(true);
            }
            if (cameraKind(it) == 0) menu.addAction("Apply", this, [this, it] { applyCamera(it); });
            menu.addAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView), "Rename", this,
                           [this, it] { myCameraTree->editItem(it, 0); });
            menu.addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Delete", this, &MainWindow::deleteSelectedCameras);
            menu.addSeparator();
        }
        menu.addAction(icons::saveView(), "Save camera", this, &MainWindow::saveCamera);
        menu.addAction(icons::newFolder(), "New folder", this, [this] { newCameraItem(1); });
        menu.addAction(icons::newLabel(), "New label", this, [this] { newCameraItem(2); });
        menu.exec(myCameraTree->viewport()->mapToGlobal(pos));
    });
    myTreeFind = new QLineEdit;
    myTreeFind->setObjectName("treeFind");
    myTreeFind->setPlaceholderText("Find");
    myTreeFind->setClearButtonEnabled(true);
    myTreeFind->hide();
    // The search runs on Return only (issue 217: one letter could select half a big study): the first object matching
    // after the one selected, from the top again after the last; Return again: the next one. Esc closes the field.
    connect(myTreeFind, &QLineEdit::returnPressed, this, [this] {
        const QString text = myTreeFind->text();
        if (text.isEmpty()) {
            myTreeFind->hide();
            return;
        }
        std::vector<QTreeWidgetItem*> order;  // every item, in the tree's order
        std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
            order.push_back(it);
            for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
        };
        for (int i = 0; i < myTree->topLevelItemCount(); ++i) walk(myTree->topLevelItem(i));
        auto matches = [&](QTreeWidgetItem* it) {
            return !isLabel(it) && !it->isHidden() && it->text(kColName).contains(text, Qt::CaseInsensitive);
        };
        // From the selected one (the current item if selected, else the last selected).
        int from = -1;
        for (int i = 0; i < int(order.size()); ++i)
            if (order[size_t(i)]->isSelected()) from = i;
        if (QTreeWidgetItem* current = myTree->currentItem(); current && current->isSelected())
            from = int(std::find(order.begin(), order.end(), current) - order.begin());
        int count = 0, rank = 0;
        QTreeWidgetItem* next = nullptr;
        for (int k = 1; k <= int(order.size()); ++k) {
            QTreeWidgetItem* it = order[size_t((from + k + int(order.size())) % int(order.size()))];
            if (matches(it) && !next) next = it;
        }
        for (QTreeWidgetItem* it : order)
            if (matches(it)) {
                ++count;
                if (it == next) rank = count;
            }
        if (!next) {
            statusBar()->showMessage("Not found", 3000);
            return;
        }
        for (QTreeWidgetItem* up = next->parent(); up; up = up->parent()) up->setExpanded(true);
        myTree->clearSelection();
        myTree->setCurrentItem(next);
        next->setSelected(true);
        myTree->scrollToItem(next);
        statusBar()->showMessage(QString("%1 / %2 found").arg(rank).arg(count), 3000);
    });
    pageLayout->addWidget(myTreeFind);
    // The lineage of the selected object: arrows inside the tree, on its right.
    static_cast<SceneTree*>(myTree)->setLineage([this] {
        lineage::Links links;
        QTreeWidgetItem* current = myTree->currentItem();
        if (!current || !current->isSelected()) {
            const auto selected = myTree->selectedItems();
            current = selected.size() == 1 ? selected.front() : nullptr;
        }
        const Part* part = partOf(current);
        if (!part) return links;
        links.selected = current;
        links.parametricParents = part->hasRemake() && part->stale;  // dashed: out of date
        for (qint64 uid : part->parents)
            if (QTreeWidgetItem* it = itemFor(partByUid(uid)); it && !it->isHidden()) links.parents.push_back(it);
        for (const auto& up : myParts)
            if (std::find(up->parents.begin(), up->parents.end(), part->uid) != up->parents.end())
                if (QTreeWidgetItem* it = itemFor(up.get()); it && !it->isHidden()) {
                    links.children.push_back(it);
                    links.parametricChildren.push_back(up->hasRemake() && up->stale);
                }
        return links;
    }, [this](const std::vector<QTreeWidgetItem*>& items) {  // a click on the arrows: all their objects
        if (items.empty()) return;
        {
            QSignalBlocker block(myTree);  // one selection change, below
            myTree->clearSelection();
            for (QTreeWidgetItem* item : items) {
                for (QTreeWidgetItem* up = item->parent(); up; up = up->parent()) up->setExpanded(true);
                item->setSelected(true);
            }
            myTree->setCurrentItem(items.front(), kColName, QItemSelectionModel::NoUpdate);
        }
        myTree->scrollToItem(items.front());
        onTreeSelectionChanged();
        myTree->viewport()->update();
    });
    pageLayout->addWidget(myTree, 1);
    // While sketching, the sketch's own tree (a tab over the study's).
    auto* sketchTree = new SketchTreeWidget;
    mySketchTree = sketchTree;
    mySketchTree->setHeaderHidden(true);
    mySketchTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mySketchTree->setMouseTracking(true);
    mySketchTree->setExpandsOnDoubleClick(false);
    // (its own panel, Sketch, over the tree's while sketching: below)
    connect(mySketchTree, &QTreeWidget::itemSelectionChanged, this, &MainWindow::sketchTreeSelectionChanged);
    connect(mySketchTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item) { sketchTreeClicked(item); });
    connect(mySketchTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (item->data(0, kSkKind).toInt() != 1) return;
        const int index = item->data(0, kSkConstraint).toInt();
        if (index >= 0 && index < int(mySketch.constraints.size()) &&
            mySketch.constraints[index].type >= sketch::Constraint::Type::Distance)
            editSketchConstraint(index);  // a dimension's value, an anchor's position
    });
    connect(mySketchTree, &QTreeWidget::itemEntered, this, [this](QTreeWidgetItem* item) {
        SketchPick pick;
        if (item->data(0, kSkKind).toInt() == 0) pick.ref = sketchTreeRef(item);
        else if (item->data(0, kSkKind).toInt() == 1) pick.constraint = item->data(0, kSkConstraint).toInt();
        else return;
        mySketchHover = pick;
        updateSketchDisplay();
    });
    sketchTree->onLeave = [this] {
        if (!mySketching || !mySketchHover) return;
        mySketchHover.reset();
        updateSketchDisplay();
    };

    // --- Properties of the selected object ---
    myProps = new QWidget;
    myPropsLayout = new QVBoxLayout(myProps);
    myPropsLayout->setAlignment(Qt::AlignTop);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(myProps);
    myPropsScroll = scroll;

    // Two docks, stacked on the left by default (draggable separator); each can
    // be moved anywhere (left, right, top, bottom, side by side) or floated.
    const auto features = QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable |
                          QDockWidget::DockWidgetFloatable;
    myDock = new QDockWidget("Tree", this);
    myDock->setObjectName("SceneDock");
    myDock->setFeatures(features);
    myDock->setWidget(treeBox);
    myDock->setMinimumWidth(120);  // narrow: the buttons above show their icon only
    addDockWidget(Qt::RightDockWidgetArea, myDock);  // the tree on the right, Operation / Info on the left
    // While sketching: the sketch's elements and constraints, a panel over the tree's (their tabs).
    mySketchDock = new QDockWidget("Sketch", this);
    mySketchDock->setObjectName("SketchDock");
    mySketchDock->setFeatures(features);
    mySketchDock->setWidget(mySketchTree);
    mySketchDock->setMinimumWidth(120);
    addDockWidget(Qt::RightDockWidgetArea, mySketchDock);
    tabifyDockWidget(myDock, mySketchDock);
    mySketchDock->hide();
    // The saved cameras: their own panel, above the tree (issue 187).
    myCamerasDock = new QDockWidget("Cameras", this);
    myCamerasDock->setObjectName("CamerasDock");
    myCamerasDock->setFeatures(features);
    myCamerasDock->setWidget(myCamerasBox);
    myCamerasDock->setMinimumWidth(120);
    addDockWidget(Qt::RightDockWidgetArea, myCamerasDock);
    placeCamerasDock();

    auto* params = new QWidget;
    params->setObjectName("operationArea");  // framed in red while Parametric is down
    params->setAttribute(Qt::WA_StyledBackground);
    myOperationLayout = new QVBoxLayout(params);
    myOperationLayout->setContentsMargins(0, 0, 0, 0);
    myOperationLayout->addWidget(scroll);
    myOperationDock = new QDockWidget("Operation", this);  // the operation panels
    myOperationDock->setObjectName("OperationDock");
    myOperationDock->setFeatures(features);
    myOperationDock->setWidget(params);
    myOperationDock->setMinimumWidth(280);
    addDockWidget(Qt::LeftDockWidgetArea, myOperationDock);

    // Info: counts of the selection's sub-shapes, a tab next to Operation.
    auto* info = new QWidget;
    auto* infoForm = new QFormLayout(info);
    // Objects, then aggregates, then basic elements.
    const char* infoRows[] = {"Objects", nullptr, "Compounds", "Compsolids", "Shells", "Wires", nullptr,
                              "Solids", "Faces", "Edges", "Points"};  // (vertices: "points" in Cadeos)
    for (const char* row : infoRows) {
        if (!row) {
            auto* line = new QFrame;
            line->setFrameShape(QFrame::HLine);
            line->setFrameShadow(QFrame::Sunken);
            infoForm->addRow(line);
            continue;
        }
        auto* value = new QLabel;
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        infoForm->addRow(row, value);
        myInfoValues.push_back(value);
    }
    // Points and vectors of the selection: their coordinates (and length).
    auto* line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    infoForm->addRow(line);
    myInfoDetails = new QLabel;
    myInfoDetails->setTextFormat(Qt::RichText);
    myInfoDetails->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    myInfoDetails->setWordWrap(true);
    // Links: "measure" computes the measures of the selection (issue 192), "copy:<value>" copies a value (issue 189).
    connect(myInfoDetails, &QLabel::linkActivated, this, [this](const QString& link) {
        if (link == "measure") {
            myInfoMeasureKey = infoSelectionKey();
            updateInfo();
        } else if (link.startsWith("copy:")) {
            QGuiApplication::clipboard()->setText(link.mid(5));
            statusBar()->showMessage("Copied: " + link.mid(5), 2000);
        }
    });
    infoForm->addRow(myInfoDetails);
    myInfoDock = new QDockWidget("Info", this);
    myInfoDock->setObjectName("InfoDock");
    myInfoDock->setFeatures(features);
    myInfoDock->setWidget(info);
    myInfoDock->setMinimumWidth(280);
    addDockWidget(Qt::LeftDockWidgetArea, myInfoDock);
    tabifyDockWidget(myOperationDock, myInfoDock);
    createParametersPanel(features);  // the study's parameters, a tab next to Info
    // Number fields read and set them (references kept when parametric).
    NumberEdit::setParameters([this](const QString& name, double& value) { return parameterValue(name, value); },
                              [this](const QString& name, const QString& expression) { setParameter(name, expression); },
                              [this] { return parametricMode() || myRemakeEdited != 0 || myKeepReferences; });
    tabifyDockWidget(myInfoDock, myParametersDock);
    myOperationDock->raise();
    connect(myInfoDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) updateInfo();
    });
    createJournalDock();  // a third tab: every operation, with its inputs and values
    tabifyDockWidget(myInfoDock, myJournalDock);
    myOperationDock->raise();

    refreshProperties();
}

// ---------------------------------------------------------------------------
// Collections and objects
// ---------------------------------------------------------------------------

Part* MainWindow::partOf(QTreeWidgetItem* item) {
    return item ? reinterpret_cast<Part*>(item->data(kColName, kRolePart).value<quintptr>()) : nullptr;
}

bool MainWindow::isCollection(QTreeWidgetItem* item) {
    return item && item->data(kColName, kRoleIsColl).toBool();
}

bool MainWindow::isLabel(QTreeWidgetItem* item) {
    return item && item->data(kColName, kRoleLabel).isValid();
}

/// A text label in the tree (at `index` in its parent, -1: at the end).
QTreeWidgetItem* MainWindow::addLabel(const QString& text, const QString& style, QTreeWidgetItem* parent, int index) {
    QSignalBlocker block(myTree);
    auto* item = new QTreeWidgetItem;
    item->setText(kColName, text);
    item->setData(kColName, kRoleLabel, style);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable | Qt::ItemIsDragEnabled);
    const int count = parent ? parent->childCount() : myTree->topLevelItemCount();
    if (index < 0 || index > count) index = count;
    if (parent) parent->insertChild(index, item);
    else myTree->insertTopLevelItem(index, item);
    return item;
}

/// New label: below the item selected (in its folder), at the end of a selected
/// folder, or at the end of the tree; its text typed at once.
/// A new label after `at` (a folder too, issue 211), or inside it (`inside`: New sub-label); none: at the end.
QTreeWidgetItem* MainWindow::newLabel(QTreeWidgetItem* at, bool inside) {
    // An item inside folded folders (selected in the view): the label goes after the outermost one.
    if (at)
        for (QTreeWidgetItem* up = at->parent(); up; up = up->parent())
            if (!up->isExpanded()) at = up;
    QTreeWidgetItem* parent = nullptr;
    int index = -1;
    if (at && inside && isCollection(at) && !isLabel(at)) {
        parent = at;
    } else if (at) {
        parent = at->parent();
        index = (parent ? parent->indexOfChild(at) : myTree->indexOfTopLevelItem(at)) + 1;
    }
    QTreeWidgetItem* label = addLabel("Label", "", parent, index);
    if (parent) parent->setExpanded(true);
    myTree->clearSelection();
    myTree->setCurrentItem(label);
    myTree->scrollToItem(label);
    myTree->editItem(label, kColName);
    setModified(true);
    return label;
}

/// The look of labels: font, size, bold, italic, color. `own`: a label's style
/// ("Default" gives the default style back: an empty style); otherwise the
/// default style. False: cancelled.
bool MainWindow::askLabelStyle(QJsonObject& style, bool own) {
    QFont font = myTree->font();
    QColor color;
    labelLook(QString::fromUtf8(QJsonDocument(style).toJson(QJsonDocument::Compact)), font, color);
    if (!own) {
        font = myTree->font();
        labelLook("", font, color);
    }
    QDialog dialog(this);
    dialog.setWindowTitle(own ? "Label style" : "Default label style");
    auto* form = new QFormLayout(&dialog);
    // The fonts built into Cadeos (issue 101: the same on every machine), the interface's first.
    auto* family = new QComboBox;
    family->addItem("Interface", QString());
    for (const char* name : {"Liberation Sans", "Liberation Serif", "Liberation Mono", "DejaVu Sans"})
        family->addItem(name, QString(name));
    {
        QJsonObject all = gLabelStyle;
        const QJsonObject mine = own ? style : QJsonObject();
        for (auto it = mine.begin(); it != mine.end(); ++it) all[it.key()] = it.value();
        const int i = family->findData(all["family"].toString());
        family->setCurrentIndex(std::max(0, i));
    }
    form->addRow("Font", family);
    auto* size = new NumberEdit(font.pointSizeF());
    form->addRow("Size", size);
    auto* bold = new QCheckBox("Bold");
    bold->setChecked(font.bold());
    auto* italic = new QCheckBox("Italic");
    italic->setChecked(font.italic());
    auto* boxes = new QHBoxLayout;
    boxes->addWidget(bold);
    boxes->addWidget(italic);
    boxes->addStretch();
    form->addRow("", boxes);
    auto* colorButton = new QPushButton;
    auto paintButton = [colorButton](const QColor& c) {
        QPixmap pix(32, 16);
        pix.fill(c);
        colorButton->setIcon(pix);
        colorButton->setText(c.name());
    };
    paintButton(color);
    connect(colorButton, &QPushButton::clicked, &dialog, [&] {
        const QColor chosen = QColorDialog::getColor(color, &dialog, "Color");
        if (chosen.isValid()) {
            color = chosen;
            paintButton(color);
        }
    });
    form->addRow("Color", colorButton);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bool reset = false;
    if (own)
        connect(buttons->addButton("Default", QDialogButtonBox::ResetRole), &QPushButton::clicked, &dialog, [&] {
            reset = true;
            dialog.accept();
        });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return false;
    if (reset) {
        style = QJsonObject();
        return true;
    }
    bool ok = false;
    const double pt = size->value(&ok);
    style = QJsonObject{{"bold", bold->isChecked()},
                        {"italic", italic->isChecked()},
                        {"color", color.name()}};
    if (ok && pt > 0) style["size"] = pt;
    if (!family->currentData().toString().isEmpty()) style["family"] = family->currentData().toString();
    return true;
}

/// Label style: of the selected labels (the one right-clicked).
void MainWindow::editLabelStyle(QTreeWidgetItem* label) {
    QJsonObject style = QJsonDocument::fromJson(label->data(kColName, kRoleLabel).toString().toUtf8()).object();
    if (!askLabelStyle(style, true)) return;
    const QString text = style.isEmpty() ? QString("") : QString::fromUtf8(QJsonDocument(style).toJson(QJsonDocument::Compact));
    {
        QSignalBlocker block(myTree);
        std::vector<QTreeWidgetItem*> labels{label};
        for (QTreeWidgetItem* it : myTree->selectedItems())
            if (isLabel(it) && it != label) labels.push_back(it);
        for (QTreeWidgetItem* it : labels) it->setData(kColName, kRoleLabel, text);
    }
    myTree->doItemsLayout();
    setModified(true);
}

/// Tree items of all objects, at the root or in collections, in tree order.
namespace {
/// Depth-first walk of the tree (tree order).
void walk(QTreeWidgetItem* item, const std::function<void(QTreeWidgetItem*)>& visit) {
    visit(item);
    for (int i = 0; i < item->childCount(); ++i) walk(item->child(i), visit);
}
}  // namespace

/// Drag and drop rules in the tree: objects go to the root or into
/// collections, never under an object.
bool MainWindow::canDrop(const QList<QTreeWidgetItem*>& moved, QTreeWidgetItem* parent) const {
    DLOG_SLOW("MainWindow::canDrop");
    return !moved.isEmpty() && (!parent || isCollection(parent));
}

std::vector<QTreeWidgetItem*> MainWindow::partItems() const {
    DLOG_SLOW("MainWindow::partItems");
    std::vector<QTreeWidgetItem*> items;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i)
        walk(myTree->topLevelItem(i), [&](QTreeWidgetItem* it) {
            if (partOf(it)) items.push_back(it);
        });
    return items;
}

std::vector<QTreeWidgetItem*> MainWindow::collectionItems() const {
    DLOG_SLOW("MainWindow::collectionItems");
    std::vector<QTreeWidgetItem*> items;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i)
        walk(myTree->topLevelItem(i), [&](QTreeWidgetItem* it) {
            if (isCollection(it)) items.push_back(it);
        });
    return items;
}

std::vector<Part*> MainWindow::partsBelow(QTreeWidgetItem* item) const {
    DLOG_SLOW("MainWindow::partsBelow");
    std::vector<Part*> parts;
    walk(item, [&](QTreeWidgetItem* it) {
        if (Part* p = partOf(it); p && !p->ghost) parts.push_back(p);  // (a folder never stands for its ghosts)
    });
    return parts;
}

bool MainWindow::ancestorsVisibleIn(QTreeWidgetItem* item, int view) const {
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent())
        if (isCollection(c) && !collectionVisibleIn(c, view)) return false;
    return true;
}

bool MainWindow::ancestorsSelectable(QTreeWidgetItem* item) {
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent())
        if (isCollection(c) && !isCollectionSelectable(c)) return false;
    return true;
}

bool MainWindow::ancestorSelected(QTreeWidgetItem* item) {
    DLOG_SLOW("MainWindow::ancestorSelected");
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent())
        if (isCollection(c) && c->isSelected()) return true;
    return false;
}

/// Objects deleted (or made ghosts), found again by uid one by one; the ghosts no longer needed forgotten once, after
/// (forgetting them in between deleted objects still listed: issue 216).
void MainWindow::removeParts(const std::vector<Part*>& parts) {
    std::vector<qint64> uids;
    for (const Part* p : parts)
        if (p) uids.push_back(p->uid);
    {
        const QScopedValueRollback deferred(myPruneDeferred, true);
        for (qint64 uid : uids)
            if (Part* p = partByUid(uid))
                if (QTreeWidgetItem* it = itemFor(p)) removePartItem(it);
    }
    if (!myPruneDeferred && !myForgettingGhosts) pruneGhosts();
}

void MainWindow::removeCollectionItem(QTreeWidgetItem* collection) {
    DLOG_SLOW("MainWindow::removeCollectionItem");
    const bool outer = !myPruneDeferred && !myForgettingGhosts;
    const QScopedValueRollback deferred(myPruneDeferred, true);  // (its objects: the ghosts forgotten once, after)
    const auto prune = qScopeGuard([this, outer] {
        if (outer) {
            myPruneDeferred = false;
            pruneGhosts();
        }
    });
    std::vector<QTreeWidgetItem*> children;
    for (int i = 0; i < collection->childCount(); ++i) children.push_back(collection->child(i));
    for (QTreeWidgetItem* child : children) {
        if (isCollection(child)) removeCollectionItem(child);
        else if (partOf(child)) removePartItem(child);
        else {  // a label
            if (child == myActiveCollection) myActiveCollection = nullptr;
            delete child;
        }
    }
    // Ghosts left (objects still made from them): where the folder was.
    {
        QSignalBlocker block(myTree);
        QTreeWidgetItem* up = collection->parent();
        int at = up ? up->indexOfChild(collection) : myTree->indexOfTopLevelItem(collection);
        while (collection->childCount() > 0) {
            QTreeWidgetItem* ghost = collection->takeChild(0);
            if (up) up->insertChild(at++, ghost);
            else myTree->insertTopLevelItem(at++, ghost);
        }
    }
    if (collection == myActiveCollection) myActiveCollection = nullptr;
    QSignalBlocker block(myTree);
    delete collection;
}

/// Sets an item's icon only if it is another one: each change makes the view
/// work, thousands of rows at every update otherwise.
static void setIconIfNew(QTreeWidgetItem* item, int column, const QIcon& icon) {
    const qint64 key = icon.cacheKey();
    if (item->data(column, kRoleShownIcon).toLongLong() == key) return;
    item->setIcon(column, icon);
    item->setData(column, kRoleShownIcon, key);
}

/// The tree items of the objects, by object and by presentation: built again
/// only after the tree changed (looking for an item through the whole tree for
/// each object made everything quadratic: 2000 objects, seconds per update).
void MainWindow::buildItemIndex() const {
    myItemOfPart.clear();
    myItemOfAis.clear();
    for (QTreeWidgetItem* it : partItems()) {
        const Part* p = partOf(it);
        myItemOfPart[p] = it;
        if (!p->ais.IsNull()) myItemOfAis[p->ais.get()] = it;
        if (!p->dimension.IsNull()) myItemOfAis[p->dimension.get()] = it;
    }
    myItemIndexValid = true;
}

QTreeWidgetItem* MainWindow::itemFor(const Part* part) const {
    if (!part) return nullptr;
    if (!myItemIndexValid) buildItemIndex();
    auto found = myItemOfPart.find(part);
    if (found != myItemOfPart.end() && partOf(found->second) == part) return found->second;
    buildItemIndex();  // stale (an item made or moved without a structural signal yet)
    found = myItemOfPart.find(part);
    return found != myItemOfPart.end() ? found->second : nullptr;
}

QTreeWidgetItem* MainWindow::itemOf(const Handle(AIS_InteractiveObject)& obj) const {
    if (obj.IsNull()) return nullptr;
    auto matches = [&](QTreeWidgetItem* it) {
        const Part* p = partOf(it);
        return p && (p->ais == obj || p->dimension == obj);
    };
    if (!myItemIndexValid) buildItemIndex();
    auto found = myItemOfAis.find(obj.get());
    if (found != myItemOfAis.end() && matches(found->second)) return found->second;
    buildItemIndex();
    found = myItemOfAis.find(obj.get());
    return found != myItemOfAis.end() && matches(found->second) ? found->second : nullptr;
}

std::map<int, bool> MainWindow::collectionViews(QTreeWidgetItem* collection) {
    std::map<int, bool> views;
    const QVariantMap map = collection->data(kColName, kRoleCollViews).toMap();
    for (auto it = map.begin(); it != map.end(); ++it) views[it.key().toInt()] = it.value().toBool();
    return views;
}

void MainWindow::setCollectionViews(QTreeWidgetItem* collection, const std::map<int, bool>& views) {
    DLOG_SLOW("MainWindow::setCollectionViews");
    QVariantMap map;
    for (const auto& [view, visible] : views) map[QString::number(view)] = visible;
    collection->setData(kColName, kRoleCollViews, map);
}

/// Folders have no visibility, activation or lock of their own any more (the
/// tree's eyes, check marks and padlocks are on objects only): what a folder
/// hid, deactivated or locked (older studies, pasted folders) goes to the objects
/// inside it, and the folder becomes neutral.
void MainWindow::flattenFolderFlags() {
    std::set<int> views;
    for (int id : viewIds()) views.insert(id);
    views.insert(1);
    for (QTreeWidgetItem* c : collectionItems())
        for (const auto& [view, visible] : collectionViews(c)) views.insert(view);
    const std::vector<int> ids(views.begin(), views.end());
    bool changed = false;
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        for (int view : ids)
            if (!ancestorsVisibleIn(it, view) && p->lookIn(view).visible) {
                Part::ViewLook look = p->lookIn(view);
                look.visible = false;
                p->setLookIn(view, look, viewIds());
                changed = true;
            }
        if (!ancestorsSelectable(it) && p->selectable) {
            p->selectable = false;
            changed = true;
        }
        bool lockedAbove = false;
        for (QTreeWidgetItem* up = it->parent(); up; up = up->parent())
            lockedAbove = lockedAbove || up->data(kColName, kRoleCollLocked).toBool();
        if (lockedAbove && !p->locked) {
            p->locked = true;
            changed = true;
        }
    }
    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* c : collectionItems()) {
        c->setData(kColName, kRoleCollVisible, true);
        c->setData(kColName, kRoleCollViews, QVariantMap());
        c->setData(kColName, kRoleCollSelectable, true);
        c->setData(kColName, kRoleCollLocked, false);
    }
    if (changed) dlog::write("study", "folder flags moved to their objects");
}

/// A folder's own visibility in a view: view 1's is the base, the other views
/// may have their own (like the objects' looks).
bool MainWindow::collectionVisibleIn(QTreeWidgetItem* collection, int view) const {
    if (!collection) return true;
    if (view != 1) {
        const auto views = collectionViews(collection);
        if (auto it = views.find(view); it != views.end()) return it->second;
    }
    return collection->data(kColName, kRoleCollVisible).toBool();
}

void MainWindow::setCollectionVisibleIn(QTreeWidgetItem* collection, int view, bool visible) {
    DLOG_SLOW("MainWindow::setCollectionVisibleIn");
    auto views = collectionViews(collection);
    if (view == 1) {
        // The views following view 1 keep what they show.
        const bool before = collection->data(kColName, kRoleCollVisible).toBool();
        for (int id : viewIds())
            if (id != 1 && !views.count(id)) views[id] = before;
        collection->setData(kColName, kRoleCollVisible, visible);
    } else {
        views[view] = visible;
    }
    setCollectionViews(collection, views);
}

bool MainWindow::isCollectionSelectable(QTreeWidgetItem* collection) {
    return !collection || collection->data(kColName, kRoleCollSelectable).toBool();
}

bool MainWindow::isSelectableInView(const Part* p) const {
    if (!p || !p->selectable) return false;
    QTreeWidgetItem* it = itemFor(p);
    return it ? ancestorsSelectable(it) : true;
}

namespace {
constexpr int kRoleCameraKind = Qt::UserRole + 1;  // camera tree: 0 a camera, 1 a folder, 2 a label
}  // namespace

int MainWindow::cameraKind(const QTreeWidgetItem* item) const { return item ? item->data(0, kRoleCameraKind).toInt() : -1; }

/// A camera tree item: a camera (its state), a folder or a label, under `parent` (null: the root).
QTreeWidgetItem* MainWindow::addCameraItem(QTreeWidgetItem* parent, int kind, const QString& name, const QJsonObject& camera) {
    auto* item = parent ? new QTreeWidgetItem(parent, {name}) : new QTreeWidgetItem(myCameraTree, {name});
    item->setData(0, kRoleCameraKind, kind);
    Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsDragEnabled;
    if (kind == 0) {
        item->setIcon(0, icons::saveView());
        item->setData(0, Qt::UserRole, QString::fromUtf8(QJsonDocument(camera).toJson(QJsonDocument::Compact)));
    } else if (kind == 1) {
        item->setIcon(0, icons::folder());
        flags |= Qt::ItemIsDropEnabled;
    } else {  // a label: bold, gray
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        item->setForeground(0, QColor(0x70, 0x70, 0x70));
    }
    item->setFlags(flags);
    return item;
}

/// Where a new camera / folder / label goes: in the selected folder, after a selected camera or label, else at the end.
void MainWindow::placeCameraItem(QTreeWidgetItem* item) {
    QTreeWidgetItem* at = myCameraTree->currentItem();
    if (at && !at->isSelected()) at = nullptr;
    QTreeWidgetItem* parent = at && cameraKind(at) == 1 ? at : at ? at->parent() : nullptr;
    QTreeWidgetItem* holder = item->parent() ? item->parent() : myCameraTree->invisibleRootItem();
    holder->removeChild(item);
    QTreeWidgetItem* into = parent ? parent : myCameraTree->invisibleRootItem();
    const int index = at && cameraKind(at) != 1 ? into->indexOfChild(at) + 1 : into->childCount();
    into->insertChild(index, item);
    if (parent) parent->setExpanded(true);
    myCameraTree->scrollToItem(item);
    setModified(true);
}

void MainWindow::newCameraItem(int kind) {
    auto* item = addCameraItem(nullptr, kind, kind == 1 ? "Folder" : "Label");
    placeCameraItem(item);
    myCameraTree->setCurrentItem(item);
    myCameraTree->editItem(item, 0);
}

void MainWindow::saveCamera() {
    DLOG_SLOW("MainWindow::saveCamera");
    int n = 0;  // the next number after the cameras named so
    for (QTreeWidgetItemIterator it(myCameraTree); *it; ++it)
        if (cameraKind(*it) == 0 && (*it)->text(0).startsWith("Camera_")) n = std::max(n, (*it)->text(0).mid(7).toInt());
    auto* item = addCameraItem(nullptr, 0, QString("Camera_%1").arg(n + 1), myViewer->cameraState());
    placeCameraItem(item);
}

void MainWindow::applyCamera(QTreeWidgetItem* item) {
    DLOG_SLOW("MainWindow::applyCamera");
    if (cameraKind(item) != 0) return;
    const QJsonObject camera = QJsonDocument::fromJson(item->data(0, Qt::UserRole).toString().toUtf8()).object();
    if (!camera.isEmpty()) myViewer->setCameraState(camera, true);
}

void MainWindow::deleteSelectedCameras() {
    DLOG_SLOW("MainWindow::deleteSelectedCameras");
    std::vector<QTreeWidgetItem*> items;  // (not those inside a selected folder: deleted with it)
    for (QTreeWidgetItem* it : myCameraTree->selectedItems()) {
        bool inSelected = false;
        for (QTreeWidgetItem* up = it->parent(); up; up = up->parent()) inSelected = inSelected || up->isSelected();
        if (!inSelected) items.push_back(it);
    }
    if (items.empty()) return;
    for (QTreeWidgetItem* it : items) delete it;
    setModified(true);
}

/// Saved in the study: [{name, camera}] for cameras, {name, folder: true, expanded, content: [...]}, {name, label: true}.
QJsonArray MainWindow::camerasState() const {
    std::function<QJsonArray(const QTreeWidgetItem*)> save = [&](const QTreeWidgetItem* parent) {
        QJsonArray items;
        for (int i = 0; i < parent->childCount(); ++i) {
            const QTreeWidgetItem* it = parent->child(i);
            const int kind = it->data(0, kRoleCameraKind).toInt();
            if (kind == 1)
                items.append(QJsonObject{{"name", it->text(0)}, {"folder", true}, {"expanded", it->isExpanded()}, {"content", save(it)}});
            else if (kind == 2)
                items.append(QJsonObject{{"name", it->text(0)}, {"label", true}});
            else
                items.append(QJsonObject{{"name", it->text(0)},
                                         {"camera", QJsonDocument::fromJson(it->data(0, Qt::UserRole).toString().toUtf8()).object()}});
        }
        return items;
    };
    return save(myCameraTree->invisibleRootItem());
}

void MainWindow::restoreCameras(const QJsonArray& cameras) {
    QSignalBlocker block(myCameraTree);
    myCameraTree->clear();
    std::function<void(QTreeWidgetItem*, const QJsonArray&)> load = [&](QTreeWidgetItem* parent, const QJsonArray& items) {
        for (const QJsonValue& v : items) {
            const QJsonObject o = v.toObject();
            const int kind = o["folder"].toBool() ? 1 : o["label"].toBool() ? 2 : 0;
            QTreeWidgetItem* it = addCameraItem(parent, kind, o["name"].toString(), o["camera"].toObject());
            if (kind == 1) {
                load(it, o["content"].toArray());
                it->setExpanded(o["expanded"].toBool());
            }
        }
    };
    load(nullptr, cameras);
}

bool MainWindow::inTree(const QTreeWidgetItem* item) const {
    if (!item) return false;
    for (QTreeWidgetItemIterator it(myTree); *it; ++it)
        if (*it == item) return true;
    return false;
}

QTreeWidgetItem* MainWindow::targetItem() const {
    if (myOpFolder && myOpPanel && myOpPanel->folderChosen() && inTree(myOpFolder)) return myOpFolder;
    return inTree(myActiveCollection) ? myActiveCollection : nullptr;
}

QTreeWidgetItem* MainWindow::targetCollection() const {
    QTreeWidgetItem* target = targetItem();
    if (!target) return nullptr;
    if (isCollection(target) && !isLabel(target)) return target;
    return target->parent();  // an object or a label: its folder (placed after it: placeAtTarget)
}

void MainWindow::placeAtTarget(QTreeWidgetItem* item) {
    QTreeWidgetItem* target = targetItem();
    if (!item || !target || (isCollection(target) && !isLabel(target)) || item->parent() != target->parent()) return;
    QTreeWidgetItem* parent = target->parent();
    auto indexOf = [&](const QTreeWidgetItem* it) {
        return parent ? parent->indexOfChild(const_cast<QTreeWidgetItem*>(it))
                      : myTree->indexOfTopLevelItem(const_cast<QTreeWidgetItem*>(it));
    };
    // After the target, and after what was already placed after it (in the order made).
    QTreeWidgetItem* anchor = target;
    if (myTargetLastFor == target && myTargetLast != item && indexOf(myTargetLast) > indexOf(target)) anchor = myTargetLast;
    QSignalBlocker block(myTree);
    const bool expanded = item->isExpanded();
    if (parent) parent->takeChild(indexOf(item));
    else myTree->takeTopLevelItem(indexOf(item));
    if (parent) parent->insertChild(indexOf(anchor) + 1, item);
    else myTree->insertTopLevelItem(indexOf(anchor) + 1, item);
    item->setExpanded(expanded);
    myTargetLast = item;
    myTargetLastFor = target;
    myItemIndexValid = false;
}

QTreeWidgetItem* MainWindow::addCollection(const QString& name, bool visible, bool selectable,
                                           QTreeWidgetItem* parent) {
    DLOG_SLOW("MainWindow::addCollection");
    ++myCollectionCounter;
    QSignalBlocker block(myTree);
    auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(myTree);
    item->setText(kColName, name);
    item->setIcon(kColName, icons::folder());
    item->setData(kColName, kRoleIsColl, true);
    item->setData(kColName, kRoleCollVisible, visible);
    item->setData(kColName, kRoleCollSelectable, selectable);
    // A collection is a folder: it holds objects and collections (any depth)
    // and can be dropped into another one. Hiding it hides its content. It is
    // not the target when created.
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                   Qt::ItemIsDropEnabled | Qt::ItemIsDragEnabled);
    item->setExpanded(true);
    return item;
}

QTreeWidgetItem* MainWindow::newCollection(QTreeWidgetItem* parent, QTreeWidgetItem* after) {
    DLOG_SLOW("MainWindow::newCollection");
    if (after) parent = after->parent();
    QTreeWidgetItem* c = addCollection(QString("Folder %1").arg(myCollectionCounter + 1), true, true, parent);
    if (after) {  // next to that item, at its level
        QSignalBlocker block(myTree);
        if (parent) {
            parent->takeChild(parent->indexOfChild(c));
            parent->insertChild(parent->indexOfChild(after) + 1, c);
        } else {
            myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(c));
            myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(after) + 1, c);
        }
        myItemIndexValid = false;
    }
    if (parent) parent->setExpanded(true);
    setActiveCollection(c);  // a new folder is the target (issue 111)
    myTree->setCurrentItem(c);
    myTree->scrollToItem(c);
    myTree->editItem(c, kColName);  // its name typed at once (like F2)
    return c;
}

/// At most one collection is active (shown in bold): new objects are added to
/// it, or to the root of the tree when none is active.
void MainWindow::setActiveCollection(QTreeWidgetItem* collection) {
    DLOG_SLOW("MainWindow::setActiveCollection");
    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* c : {myActiveCollection, collection}) {
        if (!c) continue;
        QFont f = c->font(kColName);
        f.setBold(c == collection);
        c->setFont(kColName, f);
    }
    myActiveCollection = collection;
    myTargetLast = nullptr;
    myTargetLastFor = nullptr;
    const bool folder = collection && isCollection(collection) && !isLabel(collection);
    statusBar()->showMessage(!collection ? QString("New objects go to the end of the tree")
                             : folder    ? "Target: new objects go to " + collection->text(kColName)
                                         : "Target: new objects go after " + collection->text(kColName),
                             4000);
}

/// Creates the presentation and the tree item of a part (display happens in
/// updateVisibility()).
QTreeWidgetItem* MainWindow::insertPart(std::unique_ptr<Part> part, QTreeWidgetItem* coll) {
    DLOG_SLOW("MainWindow::insertPart");
    if (part->id == 0) part->id = myNextPartId++;
    // Its uid (loading: given once everything is read, giveUids); a copy gets its own.
    if (!myLoading && part->uid != 0 && partByUid(part->uid)) part->uid = 0;
    if (!myLoading && part->uid == 0) part->uid = newUid();
    myNextPartId = std::max(myNextPartId, part->id + 1);
    // A new object appears in the active view only (hidden in the other views),
    // the origin of a new study too; objects loaded or restored by undo keep their looks.
    if (!myLoading && !myKeepLooks && myViews.size() > 1 && part->viewLooks.empty() && part->visible) {
        const std::vector<int> ids = viewIds();
        const int active = activeViewId();
        const Part::ViewLook look = part->lookIn(1);
        Part::ViewLook hidden = look;
        hidden.visible = false;
        for (int id : ids)
            if (id != active) part->setLookIn(id, hidden, ids);
        part->setLookIn(active, look, ids);
    }
    updatePresentation(*part);
    QTreeWidgetItem* item = createPartItem(part.get(), coll);
    myParts.push_back(std::move(part));
    return item;
}

/// Tree item of an object, at the root (collection null) or in a collection.
void applyRemakeStyle(QTreeWidgetItem* it, const Part* p);

QTreeWidgetItem* MainWindow::createPartItem(Part* part, QTreeWidgetItem* coll) {
    DLOG_SLOW("MainWindow::createPartItem");
    QSignalBlocker block(myTree);
    auto* item = coll ? new QTreeWidgetItem(coll) : new QTreeWidgetItem(myTree);
    item->setText(kColName, part->name);
    item->setIcon(kColName, treeIcon(*part));
    item->setData(kColName, kRolePart, quintptr(part));
    item->setToolTip(kColEye, "Show / hide");
    item->setToolTip(kColSel, "Selectable");
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable |
                   Qt::ItemIsDragEnabled);
    applyRemakeStyle(item, part);
    // A ghost (read with a study, or restored): its row hidden unless Show ghosts is down (issue 240).
    if (part->ghost && !(myGhostsButton && myGhostsButton->isChecked())) item->setHidden(true);
    // Never unfolds its folder: folders open only when the user opens them.
    return item;
}

/// Adds a new part created by the user to the active collection (or the root)
/// and selects it.
void MainWindow::addPart(std::unique_ptr<Part> part) {
    DLOG_SLOW("MainWindow::addPart");
    finishOperation();  // another operation starts
    part->color = defaultColor(part->kind);
    if (part->shape.IsNull()) part->setShape(part->buildShape());
    QTreeWidgetItem* item = insertPart(std::move(part), targetCollection());
    placeAtTarget(item);

    updateVisibility();
    setModified(true);
    myTree->clearSelection();
    myTree->setCurrentItem(item);  // also selects it in the 3D view
    myViewer->context()->UpdateCurrentViewer();
}

void MainWindow::addPrimitive(PrimKind kind) {
    DLOG_SLOW("MainWindow::addPrimitive");
    auto part = std::make_unique<Part>();
    part->kind = kind;
    part->name = QString("%1_%2").arg(prim::kindName(kind)).arg(++myCounters[kind]);
    const auto defs = prim::params(kind);
    for (size_t i = 0; i < defs.size(); ++i) part->params[i] = defs[i].defaultValue;
    addPart(std::move(part));
}

/// Del with sub-shapes selected: they leave their objects at once, like Remove
/// sub-shapes without its panel (one undo step). False when none is selected.
bool MainWindow::removeSelectedSubShapes() {
    DLOG_SLOW("MainWindow::removeSelectedSubShapes");
    const std::vector<SubShape> selected = selectedSubShapes();
    if (selected.empty()) return false;
    std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byPart;
    QStringList locked;
    for (const SubShape& sub : selected) {
        if (!sub.part) continue;
        if (isLocked(sub.part)) {
            if (!locked.contains(sub.part->name)) locked << sub.part->name;
            continue;
        }
        auto it = std::find_if(byPart.begin(), byPart.end(), [&](const auto& e) { return e.first == sub.part; });
        if (it == byPart.end()) byPart.push_back({sub.part, {sub.shape}});
        else it->second.push_back(sub.shape);
    }
    if (!locked.isEmpty()) showError("Locked, left as it is: " + locked.join(", "));
    if (byPart.empty()) return true;
    std::vector<std::pair<Part*, TopoDS_Shape>> results;
    for (const auto& [part, subs] : byPart) {
        QString error;
        const TopoDS_Shape r = build::removeSubShapes(part->shape, subs, &error);
        if (r.IsNull()) {
            showError("Remove sub-shapes: " + (error.isEmpty() ? QString("failed.") : error));
            return true;
        }
        results.emplace_back(part, build::simplest(r));
    }
    dlog::write("op", QString("Del: %1 sub-shape(s) removed from %2 object(s)").arg(selected.size()).arg(results.size()));
    QJsonArray items, changed;
    for (const SubShape& sub : selected)
        if (sub.part) items.append(QJsonObject{{"uid", sub.part->uid}, {"name", sub.name}});
    for (const auto& [part, shape] : results) changed.append(journalRef(part));
    clearSelectionNow();  // the selected sub-shapes are about to disappear
    myInPlace = results;
    myInPlaceDeleted.clear();
    applyInPlace();
    myInPlace.clear();
    addJournal({{"kind", "edit"},
                {"title", "Remove sub-shapes"},
                {"inputs", QJsonArray{QJsonObject{{"label", "Shapes"}, {"items", items}}}},
                {"changed", changed}});
    return true;
}

void MainWindow::deleteSelection() {
    DLOG_SLOW("MainWindow::deleteSelection");
    // Inputs selected in a list of the operation panel: Del removes them from it.
    // During an operation Del deletes nothing else (the selection is the operation's inputs).
    if (myPanel) {
        if (myOpPanel && myOpPanel->removeHighlighted() && myOpPanel->activeMirrors()) syncPanelField(true);
        return;
    }
    finishOperation();  // the panel may refer to the objects being deleted
    // Sub-shapes selected: removed from their objects at once (no confirmation:
    // Ctrl+Z gives them back).
    if (removeSelectedSubShapes()) return;
    // The sketch being edited (and a folder holding it) is not deleted.
    if (mySketching && mySketchEdited)
        for (QTreeWidgetItem* it : myTree->selectedItems()) {
            bool holds = partOf(it) == mySketchEdited;
            walk(it, [&](QTreeWidgetItem* inside) { holds = holds || partOf(inside) == mySketchEdited; });
            if (holds) {
                it->setSelected(false);
                showError(mySketchEdited->name + " is being edited: not deleted.");
            }
        }
    // Locked objects (and the folders holding one) are not deleted.
    QStringList locked;
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        bool holdsLocked = isCollection(it) && it->data(kColName, kRoleCollLocked).toBool();
        walk(it, [&](QTreeWidgetItem* inside) {
            if (const Part* p = partOf(inside); p && isLocked(p)) holdsLocked = true;
        });
        if (const Part* p = partOf(it); p && isLocked(p)) holdsLocked = true;
        if (holdsLocked) {
            locked << it->text(kColName);
            it->setSelected(false);
        }
    }
    if (!locked.isEmpty()) showError("Locked, not deleted: " + locked.join(", "));
    const auto selectedItems = myTree->selectedItems();
    if (selectedItems.isEmpty()) return;
    // No confirmation (issue 168): Ctrl+Z gives them back.
    const auto& ctx = myViewer->context();
    // Sort the selection before deleting anything: deleted items must not be
    // looked at again.
    std::vector<QTreeWidgetItem*> objects, collections, labels;
    bool ghosts = false;
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        if (it->isHidden()) continue;  // (a ghost's hidden row, taken by a Shift range: not deleted, issue 216)
        // Never a ghost: deleting makes a ghost; a ghost goes by itself once nothing is made from it.
        if (const Part* p = partOf(it); p && p->ghost) {
            ghosts = true;
            continue;
        }
        (isCollection(it) ? collections : isLabel(it) ? labels : objects).push_back(it);
    }
    // What is inside a selected collection is deleted with the collection.
    for (auto* list : {&objects, &collections, &labels})
        list->erase(std::remove_if(list->begin(), list->end(), ancestorSelected), list->end());

    if (ghosts && objects.empty() && collections.empty() && labels.empty()) {
        showError("Ghosts are not deleted: each one goes by itself once nothing is made from it.");
        return;
    }
    auto removePart = [this](QTreeWidgetItem* it) { removePartItem(it); };
    std::vector<QTreeWidgetItem*> doomed = objects;
    doomed.insert(doomed.end(), collections.begin(), collections.end());
    const QJsonArray deletedRefs = refsOf(doomed);

    QSignalBlocker block(myTree);
    {
        // The ghosts no longer needed are forgotten once, at the end: forgetting them during the loop deleted items
        // still listed (a crash, issue 216). The objects are found again by their uid (never a deleted item).
        const QScopedValueRollback deferred(myPruneDeferred, true);
        std::vector<qint64> uids;
        for (QTreeWidgetItem* it : objects)
            if (const Part* p = partOf(it)) uids.push_back(p->uid);
        for (qint64 uid : uids)
            if (Part* p = partByUid(uid))
                if (QTreeWidgetItem* it = itemFor(p)) removePart(it);
        for (QTreeWidgetItem* it : collections) removeCollectionItem(it);  // with their content
    }
    pruneGhosts();
    for (QTreeWidgetItem* it : labels) {
        if (it == myActiveCollection) myActiveCollection = nullptr;  // the target (a label) goes
        delete it;
    }
    block.unblock();
    ctx->UpdateCurrentViewer();
    refreshProperties();
    if (!deletedRefs.isEmpty()) addJournal({{"kind", "delete"}, {"title", "Delete"}, {"deleted", deletedRefs}});
    if (!objects.empty() || !collections.empty() || !labels.empty()) setModified(true);
}

/// The tree items selected, without those inside a selected folder.
static std::vector<QTreeWidgetItem*> topSelected(QTreeWidget* tree) {
    std::vector<QTreeWidgetItem*> items;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (it->isSelected()) {
            items.push_back(it);  // in tree order; its content goes with it
            return;
        }
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i) walk(tree->topLevelItem(i));
    return items;
}

void MainWindow::copySelection() {
    DLOG_SLOW("MainWindow::copySelection");
    finishOperation();
    const auto items = topSelected(myTree);
    if (items.empty()) return;
    std::function<ClipNode(QTreeWidgetItem*)> snapshot = [&](QTreeWidgetItem* it) {
        ClipNode node;
        if (isLabel(it)) {
            node.label = true;
            node.name = it->text(kColName);
            node.style = it->data(kColName, kRoleLabel).toString();
            return node;
        }
        if (Part* p = partOf(it)) {
            node.part = std::make_unique<Part>(*p);
            node.part->nullifyPresentations();
            node.part->id = 0;
            return node;
        }
        node.name = it->text(kColName);
        node.visible = it->data(kColName, kRoleCollVisible).toBool();
        node.views = collectionViews(it);
        node.selectable = it->data(kColName, kRoleCollSelectable).toBool();
        for (int i = 0; i < it->childCount(); ++i)
            if (isCollection(it->child(i)) || partOf(it->child(i)) || isLabel(it->child(i)))
                node.children.push_back(snapshot(it->child(i)));
        return node;
    };
    myClipboard.clear();
    myCutParts.clear();
    myCutFolders.clear();
    for (QTreeWidgetItem* it : items) myClipboard.push_back(snapshot(it));
    updateCutMarks();
    statusBar()->showMessage(QString("Copied: %1").arg(items.size()), 3000);
}

void MainWindow::cutSelection() {
    DLOG_SLOW("MainWindow::cutSelection");
    finishOperation();
    const auto items = topSelected(myTree);
    if (items.empty()) return;
    myClipboard.clear();
    myCutParts.clear();
    myCutFolders.clear();
    for (QTreeWidgetItem* it : items) {
        if (Part* p = partOf(it)) myCutParts.push_back(p->id);
        else if (isCollection(it) || isLabel(it)) myCutFolders.push_back(itemPath(it));  // (labels too)
    }
    updateCutMarks();
    statusBar()->showMessage(QString("Cut: %1").arg(items.size()), 3000);
}

/// The names of the objects and folders waiting to be moved by Ctrl+V (and of
/// what is inside such folders) are gray.
void MainWindow::updateCutMarks() {
    DLOG_SLOW("MainWindow::updateCutMarks");
    std::set<QTreeWidgetItem*> cutFolders;
    for (const auto& path : myCutFolders)
        if (QTreeWidgetItem* it = itemAtPath(path); isCollection(it) || isLabel(it)) cutFolders.insert(it);
    std::function<void(QTreeWidgetItem*, bool)> walk = [&](QTreeWidgetItem* it, bool inCut) {
        const Part* p = partOf(it);
        const bool cut = inCut || cutFolders.count(it) ||
                         (p && std::find(myCutParts.begin(), myCutParts.end(), p->id) != myCutParts.end());
        it->setData(kColName, kRoleCut, cut ? QVariant(true) : QVariant());
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i), cut);
    };
    QSignalBlocker block(myTree);
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) walk(myTree->topLevelItem(i), false);
}

/// Pasted below the item selected in the tree (same folder), or at the end
/// of the selected folder; nothing selected: at the end of the tree.
void MainWindow::pasteClipboard() {
    DLOG_SLOW("MainWindow::pasteClipboard");
    finishOperation();
    if (myClipboard.empty() && myCutParts.empty() && myCutFolders.empty()) return;
    QTreeWidgetItem* at = myTree->currentItem();
    if (!at || !at->isSelected()) {
        const auto selected = myTree->selectedItems();
        at = selected.isEmpty() ? nullptr : selected.last();
    }
    QTreeWidgetItem* parent = nullptr;
    int index = myTree->topLevelItemCount();
    if (at && isCollection(at)) {
        parent = at;
        index = at->childCount();
    } else if (at) {
        parent = at->parent();
        index = (parent ? parent->indexOfChild(at) : myTree->indexOfTopLevelItem(at)) + 1;
    }
    auto place = [&](QTreeWidgetItem* item) {  // at (parent, index), then index + 1
        std::vector<std::pair<QTreeWidgetItem*, bool>> expanded;  // lost when taken out
        std::function<void(QTreeWidgetItem*)> note = [&](QTreeWidgetItem* it) {
            expanded.emplace_back(it, it->isExpanded());
            for (int i = 0; i < it->childCount(); ++i) note(it->child(i));
        };
        note(item);
        if (QTreeWidgetItem* old = item->parent()) {
            if (old == parent && old->indexOfChild(item) < index) --index;
            old->takeChild(old->indexOfChild(item));
        } else if (const int i = myTree->indexOfTopLevelItem(item); i >= 0) {
            if (!parent && i < index) --index;
            myTree->takeTopLevelItem(i);
        }
        if (parent) parent->insertChild(index++, item);
        else myTree->insertTopLevelItem(index++, item);
        for (const auto& [it, open] : expanded) it->setExpanded(open);
    };
    std::vector<QTreeWidgetItem*> pasted;
    const std::set<int> before = partIds();
    {
        QSignalBlocker block(myTree);
        if (!myClipboard.empty()) {
            std::function<QTreeWidgetItem*(const ClipNode&, QTreeWidgetItem*)> make =
                [&](const ClipNode& node, QTreeWidgetItem* into) -> QTreeWidgetItem* {
                if (node.label) return addLabel(node.name, node.style, into);
                if (node.part) {
                    auto part = std::make_unique<Part>(*node.part);
                    part->parents = liveParents({node.part->uid});  // a copy: made from the original
                    part->uid = 0;
                    const auto subColors = part->subColors;
                    const auto subDisplay = part->subDisplay;
                    const auto hiddenFaces = part->hiddenFaces;
                    const auto hiddenSolids = part->hiddenSolids;
                    part->setShape(build::copy(part->geometry));  // independent sub-shapes
                    part->subColors = subColors;  // same numbering in the copy
                    part->subDisplay = subDisplay;
                    part->hiddenFaces = hiddenFaces;
                    part->hiddenSolids = hiddenSolids;
                    return insertPart(std::move(part), into);
                }
                QTreeWidgetItem* folder = addCollection(node.name, node.visible, node.selectable, into);
                setCollectionViews(folder, node.views);
                for (const ClipNode& child : node.children) make(child, folder);
                return folder;
            };
            for (const ClipNode& node : myClipboard) {
                QTreeWidgetItem* item = make(node, parent);
                place(item);
                pasted.push_back(item);
            }
            flattenFolderFlags();
        } else {
            std::vector<QTreeWidgetItem*> moving;
            for (const auto& path : myCutFolders)
                if (QTreeWidgetItem* it = itemAtPath(path); isCollection(it) || isLabel(it)) moving.push_back(it);
            for (QTreeWidgetItem* it : partItems())
                if (std::find(myCutParts.begin(), myCutParts.end(), partOf(it)->id) != myCutParts.end())
                    moving.push_back(it);
            for (QTreeWidgetItem* it : moving) {
                bool inside = false;  // a folder never goes into itself
                for (QTreeWidgetItem* p = parent; p; p = p->parent())
                    if (p == it) inside = true;
                if (inside) continue;
                place(it);
                pasted.push_back(it);
            }
            myCutParts.clear();  // moved once
            myCutFolders.clear();
            updateCutMarks();
        }
        myTree->clearSelection();
        for (QTreeWidgetItem* it : pasted) it->setSelected(true);
        if (!pasted.empty()) myTree->setCurrentItem(pasted.back(), kColName, QItemSelectionModel::NoUpdate);
    }
    if (pasted.empty()) return;
    QJsonArray sources;  // the copied objects
    std::function<void(const ClipNode&)> walk = [&](const ClipNode& node) {
        if (node.part) sources.append(journalRef(node.part.get()));
        for (const ClipNode& child : node.children) walk(child);
    };
    for (const ClipNode& node : myClipboard) walk(node);
    QJsonObject paste{{"kind", "paste"}, {"title", "Paste"}};
    if (!sources.isEmpty())
        paste["inputs"] = QJsonArray{QJsonObject{{"label", "Copy of"}, {"items", sources}}};
    journalAction(paste, before);
    updateVisibility();
    onTreeSelectionChanged();
    setModified(true);
}

void MainWindow::removePartItem(QTreeWidgetItem* it) {
    DLOG_SLOW("MainWindow::removePartItem");
    Part* p = partOf(it);
    if (!p) return;
    // Something is made from it: it becomes a ghost (hidden, in the tree with Show ghosts) instead.
    if (!myForgettingGhosts && !p->ghost && isRemakeInput(p->uid)) {
        makeGhost(p);
        return;
    }
    while (it->childCount() > 0 && partOf(it->child(0))) removePartItem(it->child(0));  // its groups
    inheritParents(p);  // its children take its parents
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& o : p->presentations())
        if (!o.IsNull()) ctx->Remove(o, Standard_False);
    if (!p->dimension.IsNull()) ctx->Remove(p->dimension, Standard_False);
    removeShadows(p->id);
    if (it == myActiveCollection) myActiveCollection = nullptr;  // the target (an object) goes
    {
        QSignalBlocker block(myTree);
        delete it;
    }
    myParts.erase(std::remove_if(myParts.begin(), myParts.end(),
                                 [p](const auto& up) { return up.get() == p; }),
                  myParts.end());
    // (It may have been the last one needing some ghosts. Never while ghosts are being forgotten or several objects
    // deleted: an item listed for deletion would be deleted twice, issue 216.)
    if (!myForgettingGhosts && !myPruneDeferred) pruneGhosts();
}

/// New collection holding the selected objects (moved into it); an empty one
/// when nothing is selected.
void MainWindow::groupIntoCollection() {
    DLOG_SLOW("MainWindow::groupIntoCollection");
    finishOperation();
    // The selected objects and collections (not those inside a selected one),
    // in tree order; the new collection takes the place of the first one.
    std::vector<QTreeWidgetItem*> objects;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (!ancestorSelected(it)) objects.push_back(it);
    std::sort(objects.begin(), objects.end(), [this](QTreeWidgetItem* a, QTreeWidgetItem* b) {
        return myTree->indexFromItem(a) < myTree->indexFromItem(b);
    });
    QTreeWidgetItem* place = objects.empty() ? nullptr : objects.front()->parent();
    QTreeWidgetItem* coll = addCollection(QString("Folder %1").arg(myCollectionCounter + 1),
                                          true, true, place);
    if (!objects.empty()) {  // at the position of the first selected item
        QTreeWidgetItem* first = objects.front();
        (place ? place->removeChild(coll) : (void)myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(coll)));
        if (place) place->insertChild(place->indexOfChild(first), coll);
        else myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(first), coll);
    }
    for (QTreeWidgetItem* it : objects) {
        if (QTreeWidgetItem* parent = it->parent())
            parent->removeChild(it);
        else
            myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(it));
        coll->addChild(it);
    }
    coll->setExpanded(true);
    myTree->setCurrentItem(coll, 0, QItemSelectionModel::ClearAndSelect);
    updateVisibility();
    setModified(true);
}

/// Each selected compound becomes a collection holding its elements (one
/// object each, same color and display mode); the compound itself is removed.
/// Sources taken away (on OK): whole objects deleted, sub-shapes removed from
/// their objects (an object left empty deleted); `keep`: an object left alone.
void MainWindow::removeSources(const std::vector<TopoDS_Shape>& sources, Part* keep) {
    std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byOwner;
    for (const TopoDS_Shape& a : sources) {
        if (Part* whole = wholePartOf(a)) {
            if (whole != keep) myInPlaceDeleted.push_back(whole);
            continue;
        }
        int index = 0;
        Part* owner = subShapeOwner(a, index);
        if (!owner || owner == keep) continue;
        auto it = std::find_if(byOwner.begin(), byOwner.end(), [&](const auto& e) { return e.first == owner; });
        if (it == byOwner.end()) byOwner.push_back({owner, {a}});
        else it->second.push_back(a);
    }
    for (const auto& [owner, subs] : byOwner) {
        QString ignored;
        const TopoDS_Shape rest = build::removeSubShapes(owner->shape, subs, &ignored);
        if (rest.IsNull()) myInPlaceDeleted.push_back(owner);
        else myInPlace.emplace_back(owner, build::simplest(rest));
    }
}

/// OK on an operation changing locked objects: refused, the operation cancelled
/// (false: the caller stops).
bool MainWindow::refuseLocked() {
    if (!myOpPanel || (myOpPanel->hasOption("copy") && myOpPanel->option("copy"))) return true;
    const QStringList locked = lockedTouched();
    if (locked.isEmpty()) return true;
    finishOperation(false);
    showError("Locked, nothing done: " + locked.join(", "));
    return false;
}

/// The locked objects an operation would change (in place, moved, deleted, recolored).
QStringList MainWindow::lockedTouched() const {
    std::vector<Part*> parts;
    for (const auto& [part, shape] : myInPlace) parts.push_back(part);
    for (Part* part : myInPlaceDeleted) parts.push_back(part);
    for (const auto& [part, start] : myTransformed) parts.push_back(part);
    for (const auto& [part, saved] : myColorOriginals) parts.push_back(part);
    return lockedAmong(parts);
}

/// The default scale factor of fillets and chamfers (panel field "OCC factor"): the shape is
/// scaled up 100 times when the model is in meters (OpenCascade often fails on small shapes).
double MainWindow::filletScale() const {
    return myUnitMeters ? 100.0 : 1.0;
}

/// Locked: itself, or a folder above it.
bool MainWindow::isLocked(const Part* part) const {
    if (!part) return false;
    if (part->locked) return true;
    QTreeWidgetItem* it = itemFor(part);
    for (QTreeWidgetItem* up = it ? it->parent() : nullptr; up; up = up->parent())
        if (up->data(kColName, kRoleCollLocked).toBool()) return true;
    return false;
}

/// The names of the locked ones.
QStringList MainWindow::lockedAmong(const std::vector<Part*>& parts) const {
    QStringList names;
    for (const Part* p : parts)
        if (isLocked(p) && !names.contains(p->name)) names << p->name;
    return names;
}

/// Selects the objects of a folder (and of its folders) themselves.
std::vector<QTreeWidgetItem*> MainWindow::selectedFolders() const {
    std::vector<QTreeWidgetItem*> folders;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (isCollection(it)) folders.push_back(it);
    return folders;
}

void MainWindow::selectFolderContent(const std::vector<QTreeWidgetItem*>& folders) {
    std::vector<QTreeWidgetItem*> items;
    for (QTreeWidgetItem* folder : folders)
        walk(folder, [&](QTreeWidgetItem* it) {
            if (partOf(it)) items.push_back(it);
        });
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
        for (QTreeWidgetItem* it : items) it->setSelected(true);
    }
    onTreeSelectionChanged();
}

void MainWindow::compoundToCollection() {
    DLOG_SLOW("MainWindow::compoundToCollection");
    finishOperation();
    std::vector<QTreeWidgetItem*> compounds;  // any shape made of others: compound, compsolid, shell, wire
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (Part* p = partOf(it); p && isAggregate(p->shape)) compounds.push_back(it);
    if (compounds.empty()) {
        showError("Select compounds, compsolids, shells or wires.");
        return;
    }
    for (QTreeWidgetItem* it : compounds) {
        const Part* compound = partOf(it);
        const std::set<int> before = partIds();
        const QJsonArray deletedRefs{journalRef(compound)};
        const qint64 compoundUid = compound->uid;
        QTreeWidgetItem* parent = it->parent();
        QTreeWidgetItem* coll = addCollection(compound->name, true, true, parent);
        if (parent) {  // next to the compound
            parent->removeChild(coll);
            parent->insertChild(parent->indexOfChild(it) + 1, coll);
        } else {
            myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(coll));
            myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(it) + 1, coll);
        }
        int index = 0;
        for (TopoDS_Iterator child(compound->shape); child.More(); child.Next()) {
            const TopoDS_Shape& s = child.Value();
            auto part = std::make_unique<Part>();
            part->kind = prim::kindOfShape(s.ShapeType());
            if (part->kind == PrimKind::Point) {  // a point object, from its coordinates
                const gp_Pnt pnt = BRep_Tool::Pnt(TopoDS::Vertex(s));
                part->base = {pnt.X(), pnt.Y(), pnt.Z()};
                part->setShape(part->buildShape());
            } else {
                part->setShape(s);
            }
            part->name = QString("%1_%2").arg(compound->name).arg(++index);
            part->color = compound->color;
            part->display = compound->display;
            insertPart(std::move(part), coll);
        }
        coll->setExpanded(true);
        journalAction({{"kind", "edit"}, {"title", "Compound to folder"}}, before, {compoundUid});  // before it goes
        removePartItem(it);
        if (!myJournal.isEmpty()) {  // the compound is gone
            QJsonObject last = myJournal.last().toObject();
            last["deleted"] = deletedRefs;
            myJournal[myJournal.size() - 1] = last;
        }
    }
    updateVisibility();
    refreshProperties();
    setModified(true);
}

/// Each selected collection becomes one compound object of the same name,
/// replacing the collection and its objects.
void MainWindow::collectionToCompound() { collectionTo(PrimKind::Compound); }

/// Folders to one object each (issue 202): a compound (sub-folders: sub-compounds), or a wire / shell / compsolid made
/// of all the objects inside (like New wire / shell / compsolid; pieces not joined: a compound of them).
void MainWindow::collectionTo(PrimKind kind) {
    DLOG_SLOW("MainWindow::collectionTo");
    finishOperation();
    std::vector<QTreeWidgetItem*> collections;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (isCollection(it) && it->childCount() > 0 && !ancestorSelected(it))
            collections.push_back(it);
    if (collections.empty()) {
        showError("Select one or more non-empty folders.");
        return;
    }
    // A sub-collection becomes a sub-compound (any depth).
    std::function<TopoDS_Shape(QTreeWidgetItem*)> compoundOf = [&](QTreeWidgetItem* coll) {
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (int j = 0; j < coll->childCount(); ++j) {
            QTreeWidgetItem* child = coll->child(j);
            if (const Part* p = partOf(child)) builder.Add(compound, p->shape);
            else if (isCollection(child) && child->childCount() > 0) builder.Add(compound, compoundOf(child));
        }
        return TopoDS_Shape(compound);
    };
    for (QTreeWidgetItem* coll : collections) {
        const std::set<int> before = partIds();
        const QJsonArray sources = refsOf({coll});
        std::vector<qint64> sourceUids;
        for (const QJsonValue& v : sources) sourceUids.push_back(v.toObject()["uid"].toInteger());
        auto part = std::make_unique<Part>();
        for (int j = 0; j < coll->childCount(); ++j) part->inputs << coll->child(j)->text(kColName);
        TopoDS_Shape shape = compoundOf(coll);
        if (kind != PrimKind::Compound) {
            std::vector<TopoDS_Shape> shapes;
            walk(coll, [&](QTreeWidgetItem* it) {
                if (const Part* p = partOf(it); p && !p->ghost && !p->shape.IsNull()) shapes.push_back(p->shape);
            });
            QString error;
            shape = build::make(kind, shapes, &error);
            if (shape.IsNull()) {
                showError(coll->text(kColName) + ": " + (error.isEmpty() ? QString("cannot be made.") : error));
                continue;
            }
        }
        part->kind = kind;
        part->name = coll->text(kColName);
        part->color = defaultColor(kind);
        part->setShape(shape);
        QTreeWidgetItem* parent = coll->parent();
        QTreeWidgetItem* item = insertPart(std::move(part), parent);
        {  // where the collection was
            QSignalBlocker block(myTree);
            if (parent) {
                parent->removeChild(item);
                parent->insertChild(parent->indexOfChild(coll), item);
            } else {
                myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(item));
                myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(coll), item);
            }
        }
        journalAction({{"kind", "edit"},
                       {"title", kind == PrimKind::Wire    ? "Folder to wire"
                                 : kind == PrimKind::Shell ? "Folder to shell"
                                 : kind == PrimKind::CompSolid ? "Folder to compsolid"
                                                              : "Folder to compound"},
                       {"deleted", sources}},
                      before, sourceUids);
        removeCollectionItem(coll);
    }
    updateVisibility();
    refreshProperties();
    setModified(true);
}

/// Removes everything from the scene (before loading or creating a study).
void MainWindow::clearScene() {
    DLOG_SLOW("MainWindow::clearScene");
    finishOperation();
    myParameters.clear();
    refreshParametersTable();
    mySubShapeMaps.clear();
    const auto& ctx = myViewer->context();
    for (const auto& p : myParts) {
        for (const Handle(AIS_Shape)& o : p->presentations())
            if (!o.IsNull()) ctx->Remove(o, Standard_False);
        if (!p->dimension.IsNull()) ctx->Remove(p->dimension, Standard_False);
        removeShadows(p->id);
    }
    {
        QSignalBlocker block(myTree);
        myTree->clear();
    }
    myParts.clear();
    myActiveCollection = nullptr;
    myCounters.clear();
    myNameCounters.clear();
    myCollectionCounter = 0;
    myNextUid = 1;
    myJournal = QJsonArray();
    myJournalFolded.clear();
    myRemovedParents.clear();
    scheduleJournal();
    ctx->UpdateCurrentViewer();
    refreshProperties();
}

/// Rebuilds the geometry of a part after its parameters changed.
void MainWindow::rebuild(Part* part) {
    DLOG_SLOW("MainWindow::rebuild");
    TopoDS_Shape shape = part->buildShape();
    if (shape.IsNull()) return;  // invalid parameters: keep the previous shape
    refreshGeometry(part, [&] { part->setShape(shape); });
    setModified(true);
}

/// Applies a change of geometry or placement (`change`) and updates the 3D view.
void MainWindow::refreshGeometry(Part* part, const std::function<void()>& change, bool updateView) {
    DLOG_SLOW("MainWindow::refreshGeometry");
    const auto& ctx = myViewer->context();

    // The selection entries of the old geometry become invalid when it is
    // recomputed (their highlight would stay stuck): deselect them first, and
    // reselect the object afterwards. Its sub-shapes are reselected if they
    // still exist (appearance changes: same geometry).
    std::vector<Handle(SelectMgr_EntityOwner)> others;
    std::vector<TopoDS_Shape> subs;
    bool wasSelected = false;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        if (owner->Selectable().get() != part->ais.get())
            others.push_back(owner);
        else if (!owner->ComesFromDecomposition())
            wasSelected = true;
        else if (const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner); !brep.IsNull() && brep->HasShape())
            subs.push_back(brep->Shape());
    }
    ctx->ClearSelected(Standard_False);

    change();
    updatePresentation(*part);
    ctx->Redisplay(part->ais, Standard_False);
    ctx->Redisplay(part->edges, Standard_False);
    ctx->Redisplay(part->vertices, Standard_False);
    ctx->Redisplay(part->junctions, Standard_False);
    ctx->Redisplay(part->wireEnds, Standard_False);
    ctx->Redisplay(part->subEdges, Standard_False);
    ctx->Redisplay(part->subShaded, Standard_False);
    if (!part->dimension.IsNull() && ctx->IsDisplayed(part->dimension))
        ctx->Redisplay(part->dimension, Standard_False);
    ctx->RecomputeSelectionOnly(part->ais);
    syncShadows(part);  // its drawings in the views

    for (const auto& owner : others) ctx->AddOrRemoveSelected(owner, Standard_False);
    if (wasSelected) ctx->AddOrRemoveSelected(part->ais, Standard_False);
    for (const TopoDS_Shape& sub : subs) {
        const int mode = AIS_Shape::SelectionMode(sub.ShapeType());
        if (!part->ais->HasSelection(mode)) continue;
        for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
            const auto owner = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
            if (owner.IsNull() || !owner->Shape().IsSame(sub)) continue;
            if (!owner->IsSelected()) ctx->AddOrRemoveSelected(owner, Standard_False);
            break;
        }
    }
    if (updateView) ctx->UpdateCurrentViewer();
}


// ---------------------------------------------------------------------------
// Translation / rotation
// ---------------------------------------------------------------------------

/// Shows an operation panel in place of the properties: the whole session is
/// one undo step (or several, see newOperation), the selection mode follows the
/// expected input, the relevant tab is chosen from what is selected.
void MainWindow::openOperationPanel(OperationPanel* panel, TopAbs_ShapeEnum selectedType) {
    DLOG_SLOW("MainWindow::openOperationPanel");
    myChannelsAtStart = myChannels;
    myChannelsAtStart[size_t(myActiveChannel)] = captureSelection();
    myActiveChannelAtStart = myAgentStart ? -1 : myActiveChannel;
    myPanel = panel;
    connect(panel, &OperationPanel::expectedInputChanged, this,
            &MainWindow::applyPanelSelectionMode);
    connect(panel, &OperationPanel::expectedInputChanged, this, [this] {
        syncPanelField();
        updateBlindSources();  // (their carriers clickable or not)
    });
    if (auto* op = qobject_cast<OpPanel*>(panel)) connect(op, &OpPanel::channelChosen, this, &MainWindow::panelChannelChosen);
    myPanelFieldKey.clear();
    connect(panel, &OperationPanel::inputsChanged, this, &MainWindow::updateInputMarker);
    if (!myQuietRemake) myOperationDock->raise();  // in front of Info (not for an Update: the tab stays)
    myPropsScroll->hide();
    myPanelBox = new QWidget;
    auto* boxLayout = new QVBoxLayout(myPanelBox);
    boxLayout->setContentsMargins(0, 0, 0, 0);
    // Scrolls rather than squeezing its fields when the window is small.
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(panel);
    boxLayout->addWidget(scroll, 1);
    // Cancel, OK & Continue (Alt+C), OK (Alt+O); none for the instant ones (color, transparency, precision:
    // applied at once, kept when the panel closes).
    if (!(qobject_cast<OpPanel*>(panel) && isInstantOp(myOp))) {
        auto* buttons = new QHBoxLayout;
        buttons->addStretch();
        auto* cancel = new QPushButton(style()->standardIcon(QStyle::SP_DialogCancelButton), "Cancel");
        cancel->setObjectName("cancel");
        cancel->setToolTip("Cancel (Esc)");
        connect(cancel, &QPushButton::clicked, this, [this] { finishOperation(false); });
        buttons->addWidget(cancel);
        if (qobject_cast<OpPanel*>(panel)) {
            auto* again = new QPushButton(style()->standardIcon(QStyle::SP_BrowserReload), "OK && Continue");
            again->setObjectName("okContinue");
            again->setToolTip(QString("OK & Continue (%1, %2)")
                                  .arg(myPanelAgainKey.toString(QKeySequence::NativeText), myPanelAgainKey2.toString(QKeySequence::NativeText)));
            connect(again, &QPushButton::clicked, this, &MainWindow::okAndContinue);
            buttons->addWidget(again);
        }
        auto* ok = new QPushButton(style()->standardIcon(QStyle::SP_DialogOkButton), "OK");
        ok->setObjectName("ok");
        ok->setToolTip(QString("OK (%1, %2)").arg(myPanelOkKey.toString(QKeySequence::NativeText), myPanelOkKey2.toString(QKeySequence::NativeText)));
        connect(ok, &QPushButton::clicked, this, [this] { finishOperation(true); });
        buttons->addWidget(ok);
        boxLayout->addLayout(buttons);
        if (auto* op = qobject_cast<OpPanel*>(panel)) {
            // Preview on top: the preview row's Above all button instead.
            if (auto* box = op->findChild<QCheckBox*>("onTop")) box->hide();
            // Hide parents: under OK (what happens once it is done), away from the options.
            if (auto* box = op->findChild<QCheckBox*>("hideParents")) {
                box->hide();
                auto* below = new QCheckBox("Hide parents");
                below->setObjectName("hideParentsBelow");
                below->setToolTip("Once done: the objects it was made from hidden");
                below->setChecked(box->isChecked());
                below->setEnabled(box->isEnabled());
                connect(below, &QCheckBox::toggled, this, [this](bool on) {
                    if (myOpPanel) myOpPanel->setOption("hideParents", on, true);
                });
                auto* row = new QHBoxLayout;
                row->addStretch();
                row->addWidget(below);
                boxLayout->addLayout(row);
                myHideParentsBox = below;
            }
        }
        // (Hide parents under OK is the margin above the tabs below; without it, a little space instead)
        if (!(qobject_cast<OpPanel*>(panel) && qobject_cast<OpPanel*>(panel)->findChild<QCheckBox*>("hideParents"))) boxLayout->addSpacing(8);
    }
    myOperationLayout->addWidget(myPanelBox);
    if (!myQuietRemake) myOperationDock->show();  // the panel must be visible (it may have been closed)
    beginUndoGroup();
    mySubShapeTypesBefore = mySubShapeTypes;
    if (myAgentStart) {  // opened by an agent: it gives the inputs itself
        if (myDescribing) return;  // only described: the view is left as it is
        applyPanelSelectionMode();
        updateInputMarker();
        return;
    }
    // Until the selection is taken, an active field must not empty it (issue 156: New point, a face
    // selected: the "On face" tab's Face field emptied the selection before taking it).
    mySyncingPanel = true;
    panel->selectTabFor(selectedType);  // takes the selected input if it changes the tab
    applyPanelSelectionMode();
    // The active channel fills the fields (issue 103); other channels clicked during the
    // operation fill the active field. All of them are emptied on OK.
    myOpChannels = {myActiveChannel};
    // New edge (issue 130): faces or shells selected -> "From face", each face given; points only
    // (vertices, compounds of points) -> Points; anything else is not taken (no spline through all
    // the vertices of a shell selected by chance).
    if (myOp == Op::Edge && myOpPanel) {
        bool faces = false, onlyPoints = true, any = false;
        for (const SubShape& sub : selectionInOrder()) {
            any = true;
            if (TopExp_Explorer(sub.shape, TopAbs_FACE).More()) faces = true;
            if (TopExp_Explorer(sub.shape, TopAbs_EDGE).More()) onlyPoints = false;
        }
        if (any && faces) {
            myOpPanel->setCurrentTab(1);
            applyPanelSelectionMode();
        } else if (any && !onlyPoints) {
            mySyncingPanel = false;
            syncPanelField(true);
            updateInputMarker();
            return;  // nothing taken
        }
    }
    // Add sub-shapes with several shapes selected (issue 199): the one with the most sub-shapes is the object, the
    // others are added to it.
    if (myOp == Op::AddSubShapes && myOpPanel) {
        auto picks = selectionInputs();
        if (picks.size() >= 2) {
            auto count = [](const TopoDS_Shape& shape) {
                TopTools_IndexedMapOfShape all;
                for (TopAbs_ShapeEnum t : {TopAbs_SOLID, TopAbs_FACE, TopAbs_EDGE, TopAbs_VERTEX}) TopExp::MapShapes(shape, t, all);
                return all.Extent();
            };
            size_t biggest = 0;
            for (size_t i = 1; i < picks.size(); ++i)
                if (count(picks[i].first) > count(picks[biggest].first)) biggest = i;
            if (Part* whole = wholePartOf(picks[biggest].first)) {
                myOpPanel->setFieldShape("object", whole->shape, whole->name);
                picks.erase(picks.begin() + long(biggest));
                QString ignored;
                myOpPanel->setFieldShapes("added", picks, &ignored);
                myOpPanel->activateField("added");
                mySyncingPanel = false;
                syncPanelField(true);
                updateOp();
                updateInputMarker();
                return;
            }
        }
    }
    // An input may already be selected (several, in order, for a list of inputs).
    const OperationPanel::Pick initial = panel->takeSelection();
    if (initial != OperationPanel::Pick::None) panel->initialSelectionTaken();  // the main field stays active
    mySyncingPanel = false;
    if (myOpPanel) syncPanelField(true);  // the selection: what the active field holds
    else if (initial != OperationPanel::Pick::None && panel->consumesSelection()) clearSelectionQuietly();
    updateInputMarker();
}

TopAbs_ShapeEnum MainWindow::selectedInputType() const {
    DLOG_SLOW("MainWindow::selectedInputType");
    for (const SubShape& s : selectedSubShapes()) return s.shape.ShapeType();
    for (Part* p : selectedParts()) return p->shape.ShapeType();
    return TopAbs_SHAPE;
}

bool MainWindow::transformInProgress() const {
    DLOG_SLOW("MainWindow::transformInProgress");
    const gp_Trsf identity;
    for (int row = 1; row <= 3; ++row)
        for (int col = 1; col <= 4; ++col)
            if (std::abs(myTransformDelta.Value(row, col) - identity.Value(row, col)) > 1e-12)
                return true;
    return false;
}

/// Live preview of the operation: the objects' presentations are moved as a
/// whole (display transformation, nothing recomputed) and the view is redrawn
/// once, so that several objects move smoothly together, even large ones.
void MainWindow::setTinted(Part* part, bool tinted) {
    DLOG_SLOW("MainWindow::setTinted");
    if (tinted == (myTinted.count(part) > 0)) return;
    tint(*part, tinted);
    myViewer->context()->Redisplay(part->ais, Standard_False);
    if (tinted)
        myTinted.insert(part);
    else
        myTinted.erase(part);
    updateDrawings(part);  // tinted (being made or moved) in the active view only
}

void MainWindow::previewTransform(const gp_Trsf& delta) {
    DLOG_SLOW("MainWindow::previewTransform");
    myTransformDelta = delta;
    const auto& ctx = myViewer->context();
    const bool identity = !transformInProgress();
    for (auto& [part, start] : myTransformed) setTinted(part, !identity);  // moving: preview color
    // The movement is a preview: seen in the active view only (the carrier, which
    // only this view picks while it is active, and this view's drawing); the
    // other views show the objects where they are until OK.
    for (auto& [part, start] : myTransformed) {
        // (While moving, the active view has a drawing of its own: tinted.)
        std::vector<Handle(AIS_Shape)> moving = part->presentations();
        if (const auto found = myDrawings.find(part->id); found != myDrawings.end())
            for (Drawing& d : found->second) {
                const bool here = d.views.count(activeViewId()) > 0;
                for (const Handle(AIS_Shape)& obj : d.shadow->presentations())
                    if (here) moving.push_back(obj);
                    else if (!obj.IsNull()) ctx->ResetLocation(obj);
            }
        for (const Handle(AIS_Shape)& obj : moving) {
            if (obj.IsNull()) continue;
            if (identity)
                ctx->ResetLocation(obj);
            else
                ctx->SetLocation(obj, TopLoc_Location(delta));
        }
    }
    ctx->UpdateCurrentViewer();
    if (!myTransformed.empty()) setModified(true);
}

/// End of an operation: the previewed transformation becomes the objects'
/// placement (their geometry is placed once), and the preview is cleared.
void MainWindow::bakeTransform() {
    DLOG_SLOW("MainWindow::bakeTransform");
    if (!transformInProgress()) return;
    const auto& ctx = myViewer->context();
    for (auto& [part, start] : myTransformed) {
        Part* p = part;
        for (const Handle(AIS_Shape)& obj : allPresentations(p))
            if (!obj.IsNull()) ctx->ResetLocation(obj);
        const gp_Trsf placement = myTransformDelta * start;
        refreshGeometry(p, [p, placement] { p->setPlacement(placement); }, false);
        start = p->placement;
    }
    myTransformDelta = gp_Trsf();
    ctx->UpdateCurrentViewer();
}

/// OK & Continue: what the operation makes is created (one undo step), and the
/// panel stays with its values for another one; its input shapes are emptied (the
/// first field active) and the name goes back to automatic.
void MainWindow::okAndContinue() {
    DLOG_SLOW("MainWindow::okAndContinue");
    OpPanel* p = myOpPanel;
    if (!p) return;
    // The selection mode the user works in (faces, edges... for Detach, Duplicate) is kept for the
    // next one (issue 110).
    const auto userTypes = mySubShapeTypes;
    auto keepUserMode = [this, userTypes] {
        if (!myPanel || myPanel->expectedInput() != OperationPanel::kUserSelectionMode) return;
        mySubShapeTypesBefore = userTypes;
        setSubShapeTypes(userTypes);
    };
    // The preview off (Detach, Duplicate...): the result computed now, like OK does.
    if (p->hasOption("preview") && !p->option("preview")) {
        myComputeOnOk = true;
        updateOp();
        myComputeOnOk = false;
    }
    // Triangulate (issue 176): the objects meshed with the panel's settings now; the panel stays as it is (other
    // settings can be tried on the same objects).
    if (myOp == Op::Triangulate) {
        std::set<int> changed;
        applyTriangulate(changed);
        return;
    }
    if (!myInPlace.empty() || !myInPlaceDeleted.empty()) {
        // The objects themselves change (Detach, Scale, Fillet...): OK, then the same
        // operation again, its tab and values kept, its fields empty.
        const Op op = myOp;
        const PrimKind prim = myPrimKind;
        const int tab = p->currentTab();
        const QJsonArray values = p->values();
        finishOperation(true);
        if (myOpPanel) return;
        clearSelectionNow();  // (OK selects the result: not an input of the next one)
        myPrimKind = prim;
        startOp(op);
        if (!myOpPanel) return;
        if (tab >= 0) myOpPanel->setCurrentTab(tab);
        myOpPanel->applyValues(values);
        keepUserMode();
        updateOp();
        tryStartMouseMode();
        return;
    }
    endGrab();
    bakeTransform();
    const OpRecord record = recordOperation();
    std::set<int> before, changed;
    for (const auto& up : myParts) before.insert(up->id);
    if (transformInProgress())
        for (const auto& [part, start] : myTransformed) changed.insert(part->id);
    for (const auto& [part, saved] : myColorOriginals) changed.insert(part->id);
    for (const auto& [part, saved] : myLookOriginals) changed.insert(part->id);
    commitOpResult();
    journalOperation(record, before, changed, {});
    mySnapRefs = QJsonArray();
    myNextUndoLabel = myOpTitle;
    endUndoGroup();
    myNextUndoLabel.clear();
    beginUndoGroup();
    // The next one: every input shape to click again, the values kept.
    for (auto& [part, start] : myTransformed) setTinted(part, false);
    myTransformed.clear();
    myTransformDelta = gp_Trsf();
    p->clearInputs();
    syncPanelField(true);  // its channel emptied with it
    p->setResultName(QString());
    myMouseModeDone = false;  // the mouse mode again once the shapes are given
    if (myOp == Op::Point) myPointLive = false;  // (live again: G)
    myColorOriginals.clear();  // the new colors stay
    myLookOriginals.clear();
    keepUserMode();
    updateOp();
    updateInputMarker();
}

std::vector<int> MainWindow::itemPath(QTreeWidgetItem* item) const {
    DLOG_SLOW("MainWindow::itemPath");
    std::vector<int> path;
    for (QTreeWidgetItem* it = item; it; it = it->parent())
        path.insert(path.begin(), it->parent() ? it->parent()->indexOfChild(it) : myTree->indexOfTopLevelItem(it));
    return path;
}

QTreeWidgetItem* MainWindow::itemAtPath(const std::vector<int>& path) const {
    DLOG_SLOW("MainWindow::itemAtPath");
    QTreeWidgetItem* it = nullptr;
    for (size_t i = 0; i < path.size(); ++i) {
        it = i == 0 ? myTree->topLevelItem(path[0]) : (it ? it->child(path[i]) : nullptr);
        if (!it) return nullptr;
    }
    return it;
}

bool MainWindow::sameChannel(const Channel& a, const Channel& b) {
    DLOG_SLOW("MainWindow::sameChannel");
    if (a.parts != b.parts || a.collections != b.collections || a.subShapes.size() != b.subShapes.size())
        return false;
    for (size_t i = 0; i < a.subShapes.size(); ++i)
        if (a.subShapes[i].partId != b.subShapes[i].partId || !a.subShapes[i].shape.IsSame(b.subShapes[i].shape))
            return false;
    return true;
}

MainWindow::Channel MainWindow::captureSelection() const {
    DLOG_SLOW("MainWindow::captureSelection");
    Channel c;
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        if (const Part* p = partOf(it)) c.parts.push_back(p->id);
        else if (isCollection(it)) c.collections.push_back(itemPath(it));
    }
    for (const SubShape& s : selectedSubShapes())
        if (s.part) c.subShapes.push_back({s.part->id, s.shape, s.name});
    return c;
}

void MainWindow::restoreSelection(const Channel& c) {
    DLOG_SLOW("MainWindow::restoreSelection");
    const auto& ctx = myViewer->context();
    mySyncing = true;
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
        for (QTreeWidgetItem* it : partItems())
            if (std::find(c.parts.begin(), c.parts.end(), partOf(it)->id) != c.parts.end()) it->setSelected(true);
        for (const auto& path : c.collections)
            if (QTreeWidgetItem* it = itemAtPath(path); isCollection(it)) it->setSelected(true);
    }
    ctx->ClearSelected(Standard_False);
    myKeptSubShapes = c.subShapes;  // shown again in the view below, hidden ones kept
    mySyncing = false;
    resyncSelection(false);  // one redraw at the end: no flicker
    reviveKeptSelection();
    ctx->UpdateCurrentViewer();
    refreshProperties();
    updateOwnerHighlight();
}

/// Another channel: the current selection goes into the channel left, the
/// channel chosen becomes the selection, in its color. Visibility and display
/// modes do not change.
void MainWindow::setActiveChannel(int channel) {
    DLOG_SLOW("MainWindow::setActiveChannel");
    if (channel == myActiveChannel || channel < 0 || channel >= kChannels) return;
    const QScopedValueRollback syncing(mySyncingPanel, true);
    switchChannel(channel);
    // During an operation: the active field showing this channel follows it (another channel: it
    // stays frozen, e.g. while objects to hide are selected there).
    if (myOpPanel && !myAgentStart && myOpPanel->activeMirrors() && myOpPanel->activeChannel() == channel) {
        myOpPanel->mirrorActive(selectionInputs());
        tryStartMouseMode();
    }
    if (myPanel) updateInputMarker();
}

void MainWindow::switchChannel(int channel) {
    DLOG_SLOW("MainWindow::switchChannel");
    if (channel == myActiveChannel || channel < 0 || channel >= kChannels) return;
    myChannels[myActiveChannel] = captureSelection();
    // The channel left: unselected first, so that it never shows the new color.
    mySyncing = true;
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
    }
    myKeptSubShapes.clear();
    myViewer->context()->ClearSelected(Standard_False);
    mySyncing = false;
    myActiveChannel = channel;
    applyTheme();  // its highlight color
    restoreSelection(myChannels[channel]);
    myChannels[channel] = Channel();  // it lives in the view and the tree now
    myChannelActs[channel]->setChecked(true);
    noteChange();
}

std::vector<std::pair<TopoDS_Shape, QString>> MainWindow::channelInputs(const Channel& c) const {
    DLOG_SLOW("MainWindow::channelInputs");
    std::vector<std::pair<TopoDS_Shape, QString>> inputs;
    std::set<int> seen;
    auto addPart = [&](const Part* p) {
        if (p && seen.insert(p->id).second) inputs.emplace_back(p->shape, p->name);
    };
    for (QTreeWidgetItem* it : partItems())
        if (std::find(c.parts.begin(), c.parts.end(), partOf(it)->id) != c.parts.end()) addPart(partOf(it));
    for (const auto& path : c.collections)
        if (QTreeWidgetItem* coll = itemAtPath(path); isCollection(coll))
            walk(coll, [&](QTreeWidgetItem* it) { addPart(partOf(it)); });
    for (const KeptSubShape& k : c.subShapes) {
        Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == k.partId) part = up.get();
        if (!part) continue;
        if (subShapeMap(part, k.shape.ShapeType()).Contains(k.shape)) inputs.emplace_back(k.shape, k.name);
    }
    return inputs;
}

std::vector<std::pair<TopoDS_Shape, QString>> MainWindow::selectionInputs() const {
    std::vector<std::pair<TopoDS_Shape, QString>> inputs;
    for (const SubShape& s : selectionInOrder()) inputs.emplace_back(s.shape, s.name);
    return inputs;
}

void MainWindow::selectShapes(const std::vector<std::pair<TopoDS_Shape, QString>>& shapes) {
    DLOG_SLOW("MainWindow::selectShapes");
    Channel c;
    for (const auto& [shape, name] : shapes) {
        if (Part* whole = wholePartOf(shape)) {
            c.parts.push_back(whole->id);
            continue;
        }
        int index = 0;
        if (Part* owner = subShapeOwner(shape, index)) c.subShapes.push_back({owner->id, shape, name});
    }
    restoreSelection(c);
}

void MainWindow::syncPanelField(bool force) {
    DLOG_SLOW("MainWindow::syncPanelField");
    if (!myOpPanel || myAgentStart || mySyncingPanel) return;
    const QString key = myOpPanel->activeFieldKey();
    if (key == myPanelFieldKey && !force) return;
    myPanelFieldKey = key;
    if (key == "folder") return;  // the folder field: a click in the tree
    if (key.isEmpty()) {  // no field active: all frozen (white / red), the selection free again
        if (!myOpPanel->visibleInputs().empty()) {
            const QScopedValueRollback syncing(mySyncingPanel, true);
            selectShapes({});
        }
        updateInputMarker();
        return;
    }
    const QScopedValueRollback syncing(mySyncingPanel, true);
    const int channel = myOpPanel->activeChannel();
    if (channel >= 0) {
        switchChannel(channel);
        myOpChannels.insert(channel);  // emptied on OK
    } else if (!myOpPanel->activeIsSingle()) {
        return;  // a field filled by buttons
    }
    selectShapes(myOpPanel->activeContent());  // the channel holds what the field holds
    updateInputMarker();
}

void MainWindow::panelChannelChosen(int channel) {
    DLOG_SLOW("MainWindow::panelChannelChosen");
    if (!myOpPanel) return;
    const QScopedValueRollback syncing(mySyncingPanel, true);
    myPanelFieldKey = myOpPanel->activeFieldKey();
    switchChannel(channel);
    myOpChannels.insert(channel);
    myOpPanel->mirrorActive(selectionInputs());  // the field shows that channel's selection
    updateInputMarker();
    tryStartMouseMode();
}

void MainWindow::setSelectMode(SelectMode mode) {
    DLOG_SLOW("MainWindow::setSelectMode");
    for (Viewer* v : myViews) v->setSelectionScheme(mode == SelectMode::Add      ? AIS_SelectionScheme_Add
                                 : mode == SelectMode::Remove ? AIS_SelectionScheme_Remove
                                                              : AIS_SelectionScheme_Replace);
    // In the tree too: a click toggles an item instead of replacing the selection.
    myTree->setSelectionMode(mode == SelectMode::Replace ? QAbstractItemView::ExtendedSelection
                                                         : QAbstractItemView::MultiSelection);
}

/// Nothing selected any more (hidden things included).
void MainWindow::emptySelection() {
    DLOG_SLOW("MainWindow::emptySelection");
    myKeptSubShapes.clear();
    clearSelectionNow();
    noteChange();
    refreshProperties();
    updateOwnerHighlight();
}

void MainWindow::keepSubShapes(const std::vector<SubShape>& subs) {
    DLOG_SLOW("MainWindow::keepSubShapes");
    for (const SubShape& s : subs) {
        if (!s.part) continue;
        const bool known = std::any_of(myKeptSubShapes.begin(), myKeptSubShapes.end(), [&](const KeptSubShape& k) {
            return k.partId == s.part->id && k.shape.IsSame(s.shape);
        });
        if (!known) myKeptSubShapes.push_back({s.part->id, s.shape, s.name});
    }
}

void MainWindow::reviveKeptSelection() {
    DLOG_SLOW("MainWindow::reviveKeptSelection");
    if (myKeptSubShapes.empty()) return;
    const auto& ctx = myViewer->context();
    bool changed = false;
    for (auto it = myKeptSubShapes.begin(); it != myKeptSubShapes.end();) {
        Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == it->partId) part = up.get();
        if (!part) {  // deleted
            it = myKeptSubShapes.erase(it);
            continue;
        }
        bool found = false;
        const int mode = AIS_Shape::SelectionMode(it->shape.ShapeType());
        if (ctx->IsDisplayed(part->ais) && part->ais->HasSelection(mode)) {
            for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
                const auto owner = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
                if (owner.IsNull() || !owner->Shape().IsSame(it->shape)) continue;
                if (!owner->IsSelected()) ctx->AddOrRemoveSelected(owner, Standard_False);
                found = changed = true;
                break;
            }
        }
        it = found ? myKeptSubShapes.erase(it) : it + 1;
    }
    if (changed) ctx->UpdateCurrentViewer();
}

/// Right click in the 3D view (what was under the cursor is selected).
void MainWindow::showContextMenu(const QPoint& globalPos) {
    DLOG_SLOW("MainWindow::showContextMenu");
    if (myPanel || myGrabbing) return;  // during an operation, clicks belong to it
    QMenu menu;
    // Shown but inactive objects under the cursor (clicks cannot pick them): they
    // can be selected (in the tree) or activated from here.
    {
        std::vector<Part*> inactive;
        for (const Handle(AIS_InteractiveObject)& obj : myViewer->inactiveAt(myViewer->contextPixel()))
            if (Part* p = partOf(itemOf(obj)); p && inactive.size() < 5) inactive.push_back(p);
        for (Part* p : inactive) {
            menu.addAction(icons::pick(), "Select " + p->name, this, [this, p] {
                if (QTreeWidgetItem* it = itemFor(p)) {
                    myTree->clearSelection();
                    it->setSelected(true);
                    myTree->scrollToItem(it);
                }
            });
            menu.addAction("Activate " + p->name, this, [this, p] {
                p->selectable = true;
                updateVisibility();
                resyncSelection();
                setModified(true);
            });
        }
        if (!inactive.empty()) menu.addSeparator();
    }
    addSelectionActions(menu);
    if (selectedObjects().empty() && selectedSubShapes().empty()) {  // nothing selected: the view's own settings
        Viewer* view = myViewer;
        menu.addAction(icons::eye(icons::EyeState::Hidden), "Hide all", this, &MainWindow::hideAll);  // (issue 191)
        menu.addSeparator();
        menu.addAction("Background color...", this, [this, view] { chooseViewBackground(view); });
        menu.addAction("View size...", this, [this, view] { chooseViewSize(view); });
        menu.addAction("Rename view...", this, [this, view] { renameView(view); });
    }
    menu.exec(globalPos);
}

/// Hide, show only, display mode, color, delete: for the objects and the
/// sub-shapes selected.
void MainWindow::addSelectionActions(QMenu& menu) {
    DLOG_SLOW("MainWindow::addSelectionActions");
    const auto parts = selectedObjects();
    const auto subs = selectedSubShapes();
    if (parts.empty() && subs.empty()) return;
    bool facesOrSolids = false, ownerHasHidden = false;
    for (const SubShape& s : subs) {
        const TopAbs_ShapeEnum t = s.shape.ShapeType();
        if (t == TopAbs_FACE || t == TopAbs_SOLID) facesOrSolids = true;
        if (s.part && s.part->hasHiddenSubShapes()) ownerHasHidden = true;
    }
    for (Part* p : parts)
        if (p->hasHiddenSubShapes()) ownerHasHidden = true;
    using ES = icons::EyeState;
    const bool oneSketch = myEditSketchAct && !mySketching && selectedSketch();
    if (oneSketch) myEditSketchAct->setEnabled(true);  // (the selection just made by this click)
    if ((myEditAct && myEditAct->isEnabled()) || oneSketch) {
        if (myEditAct && myEditAct->isEnabled()) menu.addAction(myEditAct);
        if (oneSketch) menu.addAction(myEditSketchAct);  // (a sketch: its drawing)
        menu.addSeparator();
    }
    if (!parts.empty() || facesOrSolids)
        menu.addAction(icons::eye(ES::Hidden), "Hide", this, &MainWindow::toggleSelectionVisibility)
            ->setShortcut(myHideAct->shortcut());
    if (!parts.empty())
        menu.addAction(icons::eye(ES::Visible), "Show only", this, &MainWindow::showOnlySelection)
            ->setShortcut(myShowOnlyAct->shortcut());
    if (!parts.empty()) {  // their meshes in the active view (issue 126)
        menu.addAction(icons::meshState(3), "Show mesh", this, [this] { setMeshesShown(selectedObjects(), true); });
        menu.addAction(icons::meshState(2), "Hide mesh", this, [this] { setMeshesShown(selectedObjects(), false); });
    }
    // Deactivate: the objects (those of the selected sub-shapes too) can no longer be clicked.
    menu.addAction(icons::check(ES::Hidden), "Deactivate", this, [this] {
        std::set<Part*> owners;
        for (Part* p : selectedObjects()) owners.insert(p);
        for (const SubShape& s : selectedSubShapes())
            if (s.part) owners.insert(s.part);
        clearSelectionNow();
        for (Part* p : owners) p->selectable = false;
        updateVisibility();
        resyncSelection();
        setModified(true);
    });
    if (ownerHasHidden)
        menu.addAction(icons::eye(ES::Visible), "Show all sub-shapes", this, [this] {
            // The objects of the selected sub-shapes too.
            std::set<Part*> owners;
            for (const SubShape& s : selectedSubShapes())
                if (s.part) owners.insert(s.part);
            for (Part* p : owners)
                if (p->hasHiddenSubShapes())
                    refreshGeometry(p, [p] { p->hiddenFaces.clear(); p->hiddenSolids.clear(); });
            showAllFaces();
            updateVisibility();
            setModified(true);
        });
    menu.addSeparator();
    if (!parts.empty() || facesOrSolids) {
        addDisplayMenu(menu);
    }
    menu.addAction(myChangeColorAct);
    menu.addAction(myRandomColorsAct);
    menu.addAction(myResetColorAct);
    menu.addAction(myTransparencyAct);
    menu.addAction(myDeflectionAct);
    if (!parts.empty()) {
        menu.addSeparator();
        menu.addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Delete", this,
                       &MainWindow::deleteSelection)->setShortcut(QKeySequence::Delete);
    }
}

/// The object holding a sub-shape (displayed, in its maps), and its index.
/// The sub-shapes of a type of an object, numbered (from 1), kept until its
/// shape changes: mapping a big shape at each selection change made selecting
/// slower and slower.
const TopTools_IndexedMapOfShape& MainWindow::subShapeMap(const Part* part, TopAbs_ShapeEnum type) const {
    const auto key = std::make_pair(part, int(type));
    auto it = mySubShapeMaps.find(key);
    if (it != mySubShapeMaps.end() && it->second.of.IsSame(part->shape) && it->second.of.IsEqual(part->shape))
        return it->second.map;
    if (it == mySubShapeMaps.end() && mySubShapeMaps.size() > 8 * myParts.size() + 64) mySubShapeMaps.clear();
    SubShapeMap& m = mySubShapeMaps[key];
    m.of = part->shape;
    m.map.Clear();
    TopExp::MapShapes(part->shape, type, m.map);
    return m.map;
}

Part* MainWindow::subShapeOwner(const TopoDS_Shape& sub, int& index) const {
    DLOG_SLOW("MainWindow::subShapeOwner");
    index = 0;
    if (sub.IsNull()) return nullptr;
    for (const Part* g : myRemakeOwners)  // a remake on ghosts: theirs first
        if (const int i = subShapeMap(g, sub.ShapeType()).FindIndex(sub)) {
            index = i;
            return const_cast<Part*>(g);
        }
    for (const auto& up : myParts) {
        if (isViewAid(up->kind) || up->shape.IsNull()) continue;
        if (const int i = subShapeMap(up.get(), sub.ShapeType()).FindIndex(sub)) {
            index = i;
            return up.get();
        }
    }
    return nullptr;
}

/// Change color: whole objects take the color (their sub-shapes' colors are
/// dropped: they take the object's look), sub-shapes get their own. Live.
void MainWindow::updateColorOp() {
    DLOG_SLOW("MainWindow::updateColorOp");
    OpPanel* p = myOpPanel;
    restoreColors();  // from the colors before the operation
    const QColor qc = p->color("color");
    const Quantity_Color color(qc.redF(), qc.greenF(), qc.blueF(), Quantity_TOC_sRGB);
    const quint32 rgb = qc.rgb() & 0xFFFFFF;
    std::set<Part*> changed;
    auto remember = [this](Part* part) {
        if (!myColorOriginals.count(part)) myColorOriginals[part] = {part->color, part->subColors};
    };
    for (const TopoDS_Shape& s : p->shapes("shapes")) {
        if (Part* whole = wholePartOf(s)) {
            remember(whole);
            whole->color = color;
            whole->subColors.clear();
            changed.insert(whole);
            continue;
        }
        int index = 0;
        if (Part* owner = subShapeOwner(s, index)) {
            remember(owner);
            owner->subColors[{s.ShapeType(), index}] = rgb;
            changed.insert(owner);
        }
    }
    for (Part* part : changed) refreshGeometry(part, [] {}, false);
    updateVisibility();
    p->setStatus(p->shapes("shapes").empty() ? "Click objects or sub-shapes." : QString(), false);
    if (!changed.empty()) setModified(true);
}

void MainWindow::updateInstantOp() {
    DLOG_SLOW("MainWindow::updateInstantOp");
    OpPanel* p = myOpPanel;
    QString invalid;
    if (myOp != Op::ChangeColor && p->invalidNumber(&invalid)) {  // said, nothing applied
        updateLookOp();
        return;
    }
    // Change color: its color and its material, applied apart (each when it changes).
    const QString material = myOp == Op::ChangeColor
                                 ? QString("%1 %2 %3").arg(p->number("reflection")).arg(p->number("ambient")).arg(p->number("diffuse"))
                                 : QString();
    const QString value = myOp == Op::ChangeColor ? p->color("color").name() + "|" + material
                                                  : QString::number(p->number("value"), 'g', 17);
    if (myInstantValue.isNull()) myInstantValue = value;  // the opening: nothing applied
    if (value == myInstantValue) {  // a new selection, the same value: the first one's values shown, not applied
        const auto shapes = p->shapes("shapes");
        if (!shapes.empty()) {
            QJsonObject shown;
            QString key;
            if (myOp == Op::ChangeColor) {
                int index = 0;
                Part* whole = wholePartOf(shapes.front());
                Part* owner = whole ? whole : subShapeOwner(shapes.front(), index);
                if (owner) {
                    const Part::SubKey sub{shapes.front().ShapeType(), index};
                    const QColor color = toQColor(!whole && owner->subColors.count(sub) ? fromRgb(owner->subColors.at(sub)) : owner->color);
                    for (int i = 0; i < 3; ++i)
                        shown[QStringList{"reflection", "ambient", "diffuse"}[i]] = materialValue(*owner, i);
                    key = color.name() + "|" + QString("%1 %2 %3").arg(materialValue(*owner, 0)).arg(materialValue(*owner, 1)).arg(materialValue(*owner, 2));
                    if (key != myInstantValue) {
                        myInstantValue = key;  // (set first: the values set below change nothing)
                        p->setColor("color", color);
                        QString ignored;
                        p->setValues(shown, &ignored);
                    }
                }
            } else {
                const double look = selectedLook(myOp == Op::Deflection);
                const double v = myOp == Op::Deflection ? std::round(-std::log10(look > 0 ? look : gDefaultDeflection) * 2) / 2 : look;
                key = QString::number(v, 'g', 17);
                if (key != myInstantValue) {
                    myInstantValue = key;
                    QString ignored;
                    p->setValues(QJsonObject{{"value", v}}, &ignored);
                }
            }
        }
        p->setStatus(shapes.empty() ? "Click objects or sub-shapes." : QString("A new value applies to them."), false);
        return;
    }
    const QString before = myInstantValue;
    myInstantValue = value;
    if (myOp == Op::ChangeColor) {
        if (before.section('|', 0, 0) != value.section('|', 0, 0)) updateColorOp();
        if (before.section('|', 1) != value.section('|', 1)) updateMaterialOp();
    } else {
        updateLookOp();
    }
    // Kept: what was changed is not put back afterwards.
    for (const auto& [part, saved] : myColorOriginals) myInstantChanged.insert(part->id);
    for (const auto& [part, saved] : myLookOriginals) myInstantChanged.insert(part->id);
    myColorOriginals.clear();
    myLookOriginals.clear();
}

/// Change color, its material: the values given to the objects of the field (sub-shapes: their objects).
void MainWindow::updateMaterialOp() {
    DLOG_SLOW("MainWindow::updateMaterialOp");
    OpPanel* p = myOpPanel;
    const std::array<double, 3> m{std::clamp(p->number("reflection"), 0.0, 1.0), std::clamp(p->number("ambient"), 0.0, 1.0),
                                  std::clamp(p->number("diffuse"), 0.0, 1.0)};
    std::set<Part*> parts;
    for (const TopoDS_Shape& s : p->shapes("shapes")) {
        int index = 0;
        Part* part = wholePartOf(s);
        if (!part) part = subShapeOwner(s, index);
        if (part) parts.insert(part);
    }
    for (Part* part : parts) {
        if (part->material == m) continue;
        refreshGeometry(part, [part, m] { part->material = m; }, false);
        myInstantChanged.insert(part->id);
    }
    updateVisibility();
    p->setStatus(parts.empty() ? "Click objects." : QString(), false);
    if (!parts.empty()) setModified(true);
}

/// The objects of the selection, and those owning its sub-shapes.
std::vector<Part*> MainWindow::lookTargets() const {
    DLOG_SLOW("MainWindow::lookTargets");
    std::vector<Part*> parts = selectedObjects();
    for (const SubShape& s : selectedSubShapes())
        if (s.part && std::find(parts.begin(), parts.end(), s.part) == parts.end()) parts.push_back(s.part);
    return parts;
}

/// A representative point of a sub-shape (vertex, edge middle, face middle
/// of its UV bounds, solid: center of its bounding box), for path lengths.
static gp_Pnt middleOf(const TopoDS_Shape& s) {
    try {
        switch (s.ShapeType()) {
            case TopAbs_VERTEX: return BRep_Tool::Pnt(TopoDS::Vertex(s));
            case TopAbs_EDGE: {
                BRepAdaptor_Curve c(TopoDS::Edge(s));
                return c.Value((c.FirstParameter() + c.LastParameter()) / 2);
            }
            case TopAbs_FACE: {
                double u0, u1, v0, v1;
                BRepTools::UVBounds(TopoDS::Face(s), u0, u1, v0, v1);
                return BRepAdaptor_Surface(TopoDS::Face(s)).Value((u0 + u1) / 2, (v0 + v1) / 2);
            }
            default: break;
        }
    } catch (const Standard_Failure&) {
    }
    Bnd_Box box;
    BRepBndLib::Add(s, box);
    if (box.IsVoid()) return gp::Origin();
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
}

/// Ctrl + click (Blender-like): the shortest path from the last selected
/// sub-shape of the same type and object to the clicked one is added to the
/// selection: vertices along edges, edges through shared vertices, faces
/// through shared edges, solids through shared faces (lengths between their
/// middle points). Nothing selected before: the clicked one only.
/// The neighbors of each sub-shape of a type (by index in `nodes`, from 1):
/// vertices joined by an edge; other types sharing a sub-shape of the dimension
/// below (the same one, not a duplicate at the same place).
static std::vector<std::vector<int>> subShapeNeighbors(const TopoDS_Shape& shape, TopAbs_ShapeEnum type,
                                                       const TopTools_IndexedMapOfShape& nodes) {
    std::vector<std::vector<int>> next(nodes.Extent() + 1);
    if (type == TopAbs_VERTEX) {
        TopTools_IndexedMapOfShape edges;
        TopExp::MapShapes(shape, TopAbs_EDGE, edges);
        for (int e = 1; e <= edges.Extent(); ++e) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(TopoDS::Edge(edges(e)), a, b);
            const int ia = a.IsNull() ? 0 : nodes.FindIndex(a), ib = b.IsNull() ? 0 : nodes.FindIndex(b);
            if (ia && ib && ia != ib) {
                next[ia].push_back(ib);
                next[ib].push_back(ia);
            }
        }
        return next;
    }
    const TopAbs_ShapeEnum link = type == TopAbs_EDGE ? TopAbs_VERTEX
                                  : type == TopAbs_FACE ? TopAbs_EDGE
                                  : type == TopAbs_SOLID ? TopAbs_FACE
                                  : type == TopAbs_WIRE  ? TopAbs_VERTEX
                                                         : TopAbs_EDGE;
    TopTools_IndexedDataMapOfShapeListOfShape owners;
    TopExp::MapShapesAndUniqueAncestors(shape, link, type, owners);
    for (int l = 1; l <= owners.Extent(); ++l) {
        std::vector<int> around;
        for (const TopoDS_Shape& s : owners(l))
            if (const int k = nodes.FindIndex(s)) around.push_back(k);
        for (int a : around)
            for (int b : around)
                if (a != b) next[a].push_back(b);
    }
    return next;
}

/// The colors of the fillet contours (tables and marks).
static QColor filletColor(int i) {
    static const QColor colors[] = {QColor("#E0301E"), QColor("#1E8E3E"), QColor("#1F5FD6"), QColor("#E08A00"),
                                    QColor("#9B30C8"), QColor("#00939C"), QColor("#C2185B"), QColor("#6D8B00")};
    return colors[i % 8];
}

/// Variable radius: a table per contour (its color, its edges), one point per row:
/// its position along the contour (0..1) and the radius there. Rows typed are kept
/// for the contours still there.
void MainWindow::rebuildFilletTables(const QStringList& keys, const std::vector<QString>& titles) {
    DLOG_SLOW("MainWindow::rebuildFilletTables");
    myFilletKeys = keys;
    if (!myFilletTables) return;
    QLayout* layout = myFilletTables->layout();
    while (QLayoutItem* item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const double radius = myOpPanel ? myOpPanel->number("radius") : prim::baseSize() / 10;
    for (int i = 0; i < keys.size(); ++i) {
        const QString key = keys[i];
        auto& rows = myFilletRows[key];
        if (rows.empty()) rows = {{"0", NumberEdit::format(radius)}};  // (one point: the same radius all along)
        auto* box = new QWidget;
        auto* v = new QVBoxLayout(box);
        v->setContentsMargins(0, 4, 0, 4);
        auto* title = new QLabel(QString("<span style=\"color:%1\">&#9632;</span> Contour %2 (%3)")
                                     .arg(filletColor(i).name()).arg(i + 1).arg(titles[size_t(i)]));
        v->addWidget(title);
        auto* table = new QTableWidget(int(rows.size()), 2);
        table->setHorizontalHeaderLabels({"Position (0..1)", "Radius"});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->verticalHeader()->hide();
        for (int r = 0; r < int(rows.size()); ++r) {
            table->setItem(r, 0, new QTableWidgetItem(rows[size_t(r)].first));
            table->setItem(r, 1, new QTableWidgetItem(rows[size_t(r)].second));
        }
        table->setMinimumHeight(table->verticalHeader()->defaultSectionSize() * 4);
        auto readBack = [this, key, table] {
            myFilletEdited.insert(key);
            auto& rows = myFilletRows[key];
            rows.clear();
            for (int r = 0; r < table->rowCount(); ++r)
                rows.push_back({table->item(r, 0) ? table->item(r, 0)->text() : QString(),
                                table->item(r, 1) ? table->item(r, 1)->text() : QString()});
            QTimer::singleShot(0, this, [this] {
                if (myOp == Op::Fillet && myOpPanel) updateOp();
            });
        };
        // The rows by increasing position (rows whose position is not a number last).
        auto sortRows = [table] {
            struct Row {
                QString position, radius;
                double p;
                bool ok;
            };
            std::vector<Row> rows;
            for (int r = 0; r < table->rowCount(); ++r) {
                Row row{table->item(r, 0) ? table->item(r, 0)->text() : QString(),
                        table->item(r, 1) ? table->item(r, 1)->text() : QString(), 0, false};
                row.ok = NumberEdit::evaluate(row.position, row.p);
                rows.push_back(row);
            }
            std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
                return a.ok != b.ok ? a.ok : a.ok && a.p < b.p;
            });
            QSignalBlocker block(table);
            for (int r = 0; r < int(rows.size()); ++r) {
                table->setItem(r, 0, new QTableWidgetItem(rows[size_t(r)].position));
                table->setItem(r, 1, new QTableWidgetItem(rows[size_t(r)].radius));
            }
        };
        connect(table, &QTableWidget::itemChanged, this, [sortRows, readBack](QTableWidgetItem* item) {
            if (item->column() == 0) sortRows();
            readBack();
        });
        v->addWidget(table);
        auto* buttons = new QHBoxLayout;
        auto* add = new QToolButton;  // like the integer fields' - / +
        add->setText("+");
        add->setToolTip("Add point");
        auto* remove = new QToolButton;
        remove->setText(QString::fromUtf8("\u2212"));
        remove->setToolTip("Remove point");
        // A new point in the middle of the widest gap, its radius between its neighbors'.
        connect(add, &QToolButton::clicked, this, [table, readBack, sortRows] {
            sortRows();
            std::vector<std::pair<double, double>> points;  // position, radius (the numbers only)
            for (int r = 0; r < table->rowCount(); ++r) {
                double p = 0, radius = 0;
                if (table->item(r, 0) && table->item(r, 1) && NumberEdit::evaluate(table->item(r, 0)->text(), p) &&
                    NumberEdit::evaluate(table->item(r, 1)->text(), radius))
                    points.push_back({p, radius});
            }
            double p = 0.5, radius = points.empty() ? 1.0 : points.back().second;
            double widest = -1;
            for (size_t k = 1; k < points.size(); ++k)
                if (points[k].first - points[k - 1].first > widest) {
                    widest = points[k].first - points[k - 1].first;
                    p = (points[k].first + points[k - 1].first) / 2;
                    radius = (points[k].second + points[k - 1].second) / 2;
                }
            const int r = table->rowCount();
            {
                QSignalBlocker block(table);
                table->insertRow(r);
                table->setItem(r, 0, new QTableWidgetItem(QString::number(p, 'g', 6)));
                table->setItem(r, 1, new QTableWidgetItem(QString::number(radius, 'g', 6)));
            }
            sortRows();
            readBack();
        });
        connect(remove, &QToolButton::clicked, this, [table, readBack] {
            std::set<int> chosen;
            for (QTableWidgetItem* it : table->selectedItems()) chosen.insert(it->row());
            if (chosen.empty() && table->rowCount() > 0) chosen.insert(table->rowCount() - 1);
            QSignalBlocker block(table);
            for (auto it = chosen.rbegin(); it != chosen.rend(); ++it)
                if (table->rowCount() > 1) table->removeRow(*it);
            readBack();
        });
        buttons->addStretch();
        buttons->addWidget(remove);
        buttons->addWidget(add);
        v->addLayout(buttons);
        layout->addWidget(box);
    }
    if (keys.isEmpty()) layout->addWidget(new QLabel("Click the edges to round."));
}

/// Chamfer: in each tab a one-row table per contour (its color): Distance; Distance 1,
/// Distance 2; Distance, Angle. "< >": the two distances exchanged (Two distances), the
/// distance on the other face (Distance and angle; the face taking it is tinted).
void MainWindow::rebuildChamferSides(const QStringList& keys, const std::vector<QString>& titles) {
    DLOG_SLOW("MainWindow::rebuildChamferSides");
    myFilletKeys = keys;
    for (const QString& key : keys)
        if (!myChamferValues.count(key)) myChamferValues[key] = myChamferLast;
    const QStringList headers[3] = {{"Distance"}, {"Distance 1", "Distance 2"}, {"Distance", QString::fromUtf8("Angle (\u00B0)")}};
    for (int tab = 0; tab < 3; ++tab) {
        QWidget* sides = myChamferSides[tab];
        if (!sides) continue;
        QLayout* layout = sides->layout();
        while (QLayoutItem* item = layout->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        for (int i = 0; i < keys.size(); ++i) {
            const QString key = keys[i];
            auto* box = new QWidget;
            auto* v = new QVBoxLayout(box);
            v->setContentsMargins(0, 4, 0, 4);
            v->addWidget(new QLabel(QString("<span style=\"color:%1\">&#9632;</span> Contour %2 (%3)")
                                        .arg(filletColor(i).name()).arg(i + 1).arg(titles[size_t(i)])));
            auto* row = new QHBoxLayout;
            auto* table = new QTableWidget(1, int(headers[tab].size()));
            table->setHorizontalHeaderLabels(headers[tab]);
            table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
            table->verticalHeader()->hide();
            table->setFixedHeight(table->horizontalHeader()->sizeHint().height() + table->verticalHeader()->defaultSectionSize() + 4);
            auto fill = [this, key, tab, table] {
                const ChamferValues& c = myChamferValues[key];
                const QStringList texts = tab == 0 ? QStringList{c.distance} : tab == 1 ? QStringList{c.distance1, c.distance2}
                                                                                      : QStringList{c.distanceA, c.angle};
                QSignalBlocker block(table);
                for (int col = 0; col < texts.size(); ++col) table->setItem(0, col, new QTableWidgetItem(texts[col]));
            };
            fill();
            connect(table, &QTableWidget::itemChanged, this, [this, key, tab](QTableWidgetItem* item) {
                ChamferValues& c = myChamferValues[key];
                QString* texts[3][2] = {{&c.distance, nullptr}, {&c.distance1, &c.distance2}, {&c.distanceA, &c.angle}};
                if (QString* text = texts[tab][item->column()]) *text = item->text();
                myChamferLast = c;
                myChamferLast.otherFace = false;
                QTimer::singleShot(0, this, [this] {
                    if (myOp == Op::Chamfer && myOpPanel) updateOp();
                });
            });
            row->addWidget(table, 1);
            if (tab > 0) {
                auto* swap = new QToolButton;
                swap->setText("< >");
                swap->setToolTip(tab == 1 ? "Exchange the distances" : "Distance on the other face");
                connect(swap, &QToolButton::clicked, this, [this, key, tab, fill] {
                    ChamferValues& c = myChamferValues[key];
                    if (tab == 1) std::swap(c.distance1, c.distance2);
                    else c.otherFace = !c.otherFace;
                    fill();
                    QTimer::singleShot(0, this, [this] {
                        if (myOp == Op::Chamfer && myOpPanel) updateOp();
                    });
                });
                row->addWidget(swap);
            }
            v->addLayout(row);
            layout->addWidget(box);
        }
        if (keys.isEmpty()) layout->addWidget(new QLabel("Click the edges to chamfer."));
    }
}

/// The contours in their colors in the active view and, for a variable radius,
/// each point of their law (on top of everything; never selectable).
void MainWindow::showFilletMarks(const std::vector<build::FilletContour>& contours,
                                 const std::vector<std::vector<std::pair<double, double>>>& laws, bool points) {
    DLOG_SLOW("MainWindow::showFilletMarks");
    for (size_t i = 0; i < contours.size(); ++i) {
        const Quantity_Color color = occColor(filletColor(int(i)));
        TopoDS_Compound edges;
        BRep_Builder b;
        b.MakeCompound(edges);
        for (const TopoDS_Shape& e : contours[i].edges) b.Add(edges, e);
        addOpMark(edges, color, gEdgeWidth + 2);
        if (!points || i >= laws.size()) continue;
        // Variable radius: which way the positions go (0 -> 1), arrow heads in wireframe like a vector's, one in
        // the middle of each edge of the contour (issue 213).
        {
            TopoDS_Compound heads;
            b.MakeCompound(heads);
            const build::FilletContour& c = contours[i];
            const size_t n = std::max<size_t>(1, c.edges.size());
            const double headLength = std::max(1e-9, 0.04 * c.length);
            const double headRadius = 0.35 * headLength;
            for (size_t k = 0; k < n; ++k) {
                const double pos = (k + 0.5) / double(n), d = std::min(0.01, 0.25 / double(n));
                const gp_Pnt at = build::pointOnContour(c, pos);
                const gp_Vec v(build::pointOnContour(c, pos - d), build::pointOnContour(c, pos + d));
                if (v.Magnitude() < 1e-12) continue;
                const gp_Dir dir(v);
                const gp_Pnt tip = at.Translated(gp_Vec(dir) * headLength * 0.5);
                const gp_Ax2 axis(tip.Translated(-gp_Vec(dir) * headLength), dir);
                for (int r = 0; r < 8; ++r) {
                    const double angle = 2 * M_PI * r / 8;
                    const gp_Pnt rim = axis.Location()
                                           .Translated(gp_Vec(axis.XDirection()) * headRadius * std::cos(angle))
                                           .Translated(gp_Vec(axis.YDirection()) * headRadius * std::sin(angle));
                    b.Add(heads, BRepBuilderAPI_MakeEdge(tip, rim).Shape());
                }
                b.Add(heads, BRepBuilderAPI_MakeEdge(gp_Circ(axis, headRadius)).Shape());
            }
            addOpMark(heads, color, gEdgeWidth);
        }
        TopoDS_Compound marks;
        b.MakeCompound(marks);
        for (const auto& [pos, radius] : laws[i]) b.Add(marks, BRepBuilderAPI_MakeVertex(build::pointOnContour(contours[i], pos)).Shape());
        Handle(AIS_Shape) dots = addOpMark(marks, color, 1.0);
        dots->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, color, 3.0));
        myViewer->context()->Redisplay(dots, Standard_False);
    }
}

Handle(AIS_Shape) MainWindow::addOpMark(const TopoDS_Shape& shape, const Quantity_Color& color, double width, int mode) {
    DLOG_SLOW("MainWindow::addOpMark");
    const auto& ctx = myViewer->context();
    Handle(AIS_Shape) m = new AIS_Shape(shape);
    if (unseenOperation()) return m;  // Update, agents: not drawn
    m->SetColor(color);
    m->SetWidth(width);
    ctx->Display(m, mode, -1, Standard_False);  // (-1: not selectable)
    ctx->SetZLayer(m, Graphic3d_ZLayerId_Topmost);
    myViewer->showOnlyHere(m);
    myOpMarks.push_back(m);
    return m;
}

void MainWindow::clearOpMarks() {
    DLOG_SLOW("MainWindow::clearOpMarks");
    for (const auto& m : myOpMarks) myViewer->context()->Remove(m, Standard_False);
    myOpMarks.clear();
}

/// Select all in contact: every sub-shape connected to a selected one (same
/// object, same type, through shared sub-shapes), added to the selection.
void MainWindow::selectInContact() {
    DLOG_SLOW("MainWindow::selectInContact");
    const auto& ctx = myViewer->context();
    std::map<Part*, std::map<TopAbs_ShapeEnum, std::vector<TopoDS_Shape>>> seeds;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const auto o = Handle(StdSelect_BRepOwner)::DownCast(ctx->SelectedOwner());
        if (o.IsNull() || !o->HasShape() || !o->ComesFromDecomposition()) continue;
        if (Part* part = partOf(itemOf(Handle(AIS_InteractiveObject)::DownCast(o->Selectable()))))
            seeds[part][o->Shape().ShapeType()].push_back(o->Shape());
    }
    if (seeds.empty()) {
        showError("Select sub-shapes first (vertices, edges, faces or solids).");
        return;
    }
    std::vector<Handle(SelectMgr_EntityOwner)> owners;
    for (const auto& [part, byType] : seeds)
        for (const auto& [type, shapes] : byType) {
            TopTools_IndexedMapOfShape nodes;
            TopExp::MapShapes(part->shape, type, nodes);
            const auto next = subShapeNeighbors(part->shape, type, nodes);
            std::vector<bool> reached(nodes.Extent() + 1, false);
            std::vector<int> todo;
            for (const TopoDS_Shape& s : shapes)
                if (const int k = nodes.FindIndex(s); k && !reached[k]) {
                    reached[k] = true;
                    todo.push_back(k);
                }
            while (!todo.empty()) {
                const int k = todo.back();
                todo.pop_back();
                for (int m : next[k])
                    if (!reached[m]) {
                        reached[m] = true;
                        todo.push_back(m);
                    }
            }
            const int mode = AIS_Shape::SelectionMode(type);
            if (!part->ais->HasSelection(mode)) continue;
            for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
                const auto o = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
                if (o.IsNull() || !o->HasShape()) continue;
                const int k = nodes.FindIndex(o->Shape());
                if (k && reached[k] && std::none_of(owners.begin(), owners.end(), [&](const auto& x) { return x == o; }))
                    owners.push_back(o);
            }
        }
    myViewer->addToSelection(owners);
}

void MainWindow::selectShortestPath(const Handle(SelectMgr_EntityOwner)& clicked) {
    DLOG_SLOW("MainWindow::selectShortestPath");
    const auto brep = Handle(StdSelect_BRepOwner)::DownCast(clicked);
    Part* part = partOf(itemOf(Handle(AIS_InteractiveObject)::DownCast(clicked->Selectable())));
    if (brep.IsNull() || !brep->HasShape() || !clicked->ComesFromDecomposition() || !part) {
        myViewer->addToSelection({clicked});  // a whole object: added
        return;
    }
    const TopoDS_Shape target = brep->Shape();
    const TopAbs_ShapeEnum type = target.ShapeType();
    // The last selected sub-shape of that type on that object (selection order).
    TopoDS_Shape from;
    const auto& ctx = myViewer->context();
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const auto o = Handle(StdSelect_BRepOwner)::DownCast(ctx->SelectedOwner());
        if (!o.IsNull() && o->HasShape() && o->ComesFromDecomposition() && o->Selectable() == clicked->Selectable() &&
            o->Shape().ShapeType() == type && !o->Shape().IsSame(target))
            from = o->Shape();
    }
    TopTools_IndexedMapOfShape nodes;
    TopExp::MapShapes(part->shape, type, nodes);
    const int start = from.IsNull() ? 0 : nodes.FindIndex(from), goal = nodes.FindIndex(target);
    std::vector<int> path;
    if (start == 0 || goal == 0) {
        path = {goal};
    } else {
        const int n = nodes.Extent();
        const std::vector<std::vector<int>> next = subShapeNeighbors(part->shape, type, nodes);
        std::vector<gp_Pnt> at(n + 1);
        for (int k = 1; k <= n; ++k) at[k] = middleOf(nodes(k));
        // Dijkstra.
        std::vector<double> dist(n + 1, std::numeric_limits<double>::infinity());
        std::vector<int> before(n + 1, 0);
        using Item = std::pair<double, int>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
        dist[start] = 0;
        queue.push({0, start});
        while (!queue.empty()) {
            const auto [d, k] = queue.top();
            queue.pop();
            if (d > dist[k]) continue;
            if (k == goal) break;
            for (int m : next[k]) {
                const double nd = d + at[k].Distance(at[m]) + 1e-12;  // ties: fewer steps
                if (nd < dist[m]) {
                    dist[m] = nd;
                    before[m] = k;
                    queue.push({nd, m});
                }
            }
        }
        if (!std::isfinite(dist[goal])) {
            statusBar()->showMessage("No path: they are not connected.", 3000);
            path = {goal};
        } else {
            for (int k = goal; k != 0; k = k == start ? 0 : before[k]) path.push_back(k);
        }
    }
    // Their owners in the object's selection of that type.
    std::set<int> wanted(path.begin(), path.end());
    std::vector<Handle(SelectMgr_EntityOwner)> owners;
    const int mode = AIS_Shape::SelectionMode(type);
    if (part->ais->HasSelection(mode))
        for (const Handle(SelectMgr_SensitiveEntity)& entity : part->ais->Selection(mode)->Entities()) {
            const auto o = Handle(StdSelect_BRepOwner)::DownCast(entity->BaseSensitive()->OwnerId());
            if (o.IsNull() || !o->HasShape()) continue;
            if (wanted.count(nodes.FindIndex(o->Shape())) &&
                std::none_of(owners.begin(), owners.end(), [&](const auto& x) { return x == o; }))
                owners.push_back(o);
        }
    myViewer->addToSelection(owners);
}

/// Set random colors: the selected objects, then the selected sub-shapes, in
/// tree order (sub-shapes: by type, then index), take the palette's colors one
/// after the other from the first one: the same selection always gets the same
/// colors. A whole object drops its sub-shapes' colors (like Change color).
void MainWindow::setRandomColors() {
    DLOG_SLOW("MainWindow::setRandomColors");
    finishOperation();
    randomColorsFor(selectedObjects(), selectedSubShapes());
}

void MainWindow::randomColorsFor(std::vector<Part*> parts, const std::vector<SubShape>& subShapes) {
    std::vector<Part*> order;  // tree order
    for (QTreeWidgetItem* it : partItems()) order.push_back(partOf(it));
    auto rank = [&](const Part* p) { return std::find(order.begin(), order.end(), p) - order.begin(); };
    std::sort(parts.begin(), parts.end(), [&](const Part* a, const Part* b) { return rank(a) < rank(b); });
    struct Sub { Part* part; Part::SubKey key; };
    std::vector<Sub> subs;
    for (const SubShape& s : subShapes) {
        int index = 0;
        if (Part* owner = subShapeOwner(s.shape, index))
            if (std::find(parts.begin(), parts.end(), owner) == parts.end())
                subs.push_back({owner, {s.shape.ShapeType(), index}});
    }
    std::sort(subs.begin(), subs.end(), [&](const Sub& a, const Sub& b) {
        return std::make_tuple(rank(a.part), a.key) < std::make_tuple(rank(b.part), b.key);
    });
    if (parts.empty() && subs.empty()) return;
    // Matte: the palette's colors less saturated and a little darker.
    auto pastel = [](quint32 c) {
        float h, s, v;
        QColor(QRgb(c)).getHsvF(&h, &s, &v);
        return quint32(QColor::fromHsvF(h, s * 0.6f, v * 0.82f).rgb() & 0xFFFFFF);
    };
    int next = 0;
    std::set<Part*> changed;
    for (Part* p : parts) {
        p->color = fromRgb(pastel(palette::color(next++)));
        p->subColors.clear();
        changed.insert(p);
    }
    for (const Sub& s : subs) {
        s.part->subColors[s.key] = pastel(palette::color(next++));
        changed.insert(s.part);
    }
    for (Part* p : changed) refreshGeometry(p, [] {}, false);
    updateVisibility();
    setModified(true);
}

/// Natural order: runs of digits compared by their value (2 before 10), the rest by the collator
/// (case ignored). (QCollator's numeric mode depends on ICU, missing in some Qt builds.)
static bool naturalLess(const QString& a, const QString& b, const QCollator& collator) {
    int i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].isDigit() && b[j].isDigit()) {
            int i2 = i, j2 = j;
            while (i2 < a.size() && a[i2].isDigit()) ++i2;
            while (j2 < b.size() && b[j2].isDigit()) ++j2;
            QString x = a.mid(i, i2 - i), y = b.mid(j, j2 - j);
            while (x.size() > 1 && x[0] == '0') x.remove(0, 1);
            while (y.size() > 1 && y[0] == '0') y.remove(0, 1);
            if (x.size() != y.size()) return x.size() < y.size();
            if (x != y) return x < y;
            i = i2;
            j = j2;
            continue;
        }
        int i2 = i, j2 = j;
        while (i2 < a.size() && !a[i2].isDigit()) ++i2;
        while (j2 < b.size() && !b[j2].isDigit()) ++j2;
        const int c = collator.compare(a.mid(i, i2 - i), b.mid(j, j2 - j));
        if (c != 0) return c < 0;
        i = i2;
        j = j2;
    }
    return a.size() - i < b.size() - j;
}

/// The selected tree items sorted by name (numbers in names by value) within each
/// folder, from the place of the first selected one there; the others stay in order.
void MainWindow::sortSelectionByName() {
    DLOG_SLOW("MainWindow::sortSelectionByName");
    finishOperation();
    const auto selected = myTree->selectedItems();
    std::map<QTreeWidgetItem*, std::vector<QTreeWidgetItem*>> byParent;  // null: the root
    for (QTreeWidgetItem* it : selected) byParent[it->parent()].push_back(it);
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    // Expanded folders stay expanded (taking an item out folds it).
    std::vector<QTreeWidgetItem*> expanded;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (it->isExpanded()) expanded.push_back(it);
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (QTreeWidgetItem* it : selected) walk(it);
    bool moved = false;
    {
        QSignalBlocker block(myTree);
        for (auto& [parent, items] : byParent) {
            if (items.size() < 2) continue;
            auto indexOf = [&](QTreeWidgetItem* it) {
                return parent ? parent->indexOfChild(it) : myTree->indexOfTopLevelItem(it);
            };
            int first = std::numeric_limits<int>::max();
            for (QTreeWidgetItem* it : items) first = std::min(first, indexOf(it));
            std::stable_sort(items.begin(), items.end(), [&](QTreeWidgetItem* a, QTreeWidgetItem* b) {
                return naturalLess(a->text(kColName), b->text(kColName), collator);
            });
            for (QTreeWidgetItem* it : items) {  // out, then back in name order
                if (parent) parent->takeChild(parent->indexOfChild(it));
                else myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(it));
            }
            int at = first;
            for (QTreeWidgetItem* it : items) {
                if (parent) parent->insertChild(at++, it);
                else myTree->insertTopLevelItem(at++, it);
            }
            moved = true;
        }
        for (QTreeWidgetItem* it : expanded) it->setExpanded(true);
        for (QTreeWidgetItem* it : selected) it->setSelected(true);
    }
    if (!moved) return;
    myItemIndexValid = false;
    updateCutMarks();
    setModified(true);
}

void MainWindow::resetColors() {
    DLOG_SLOW("MainWindow::resetColors");
    finishOperation();
    resetColorsFor(selectedObjects(), selectedSubShapes());
}

void MainWindow::resetColorsFor(const std::vector<Part*>& parts, const std::vector<SubShape>& subShapes) {
    std::set<Part*> changed;
    for (Part* p : parts) {
        p->color = defaultColor(p->kind);
        p->subColors.clear();
        p->material = {-1, -1, -1};  // reflection, ambient, diffuse: the defaults too
        changed.insert(p);
    }
    for (const SubShape& s : subShapes) {
        int index = 0;
        Part* owner = subShapeOwner(s.shape, index);
        if (owner && !changed.count(owner) && owner->subColors.erase({s.shape.ShapeType(), index})) changed.insert(owner);
    }
    if (changed.empty()) return;
    for (Part* p : changed) refreshGeometry(p, [] {}, false);
    updateVisibility();
    setModified(true);
}

/// Value of a face / solid (key) or of the whole object (key type 0).
static double lookOf(const Part& part, Part::SubKey key, bool precision, int view) {
    const auto& values = precision ? part.subDeflection : part.subTransparency;
    const double whole = precision ? part.deflection : part.lookIn(view).transparency;
    if (key.first == TopAbs_SOLID) {
        const auto it = values.find(key);
        return it != values.end() ? it->second : whole;
    }
    if (key.first == TopAbs_FACE) {
        const auto faces = part.faceValues(values);
        const auto it = faces.find(key.second);
        return it != faces.end() ? it->second : whole;
    }
    return whole;
}

double MainWindow::selectedLook(bool precision) {
    DLOG_SLOW("MainWindow::selectedLook");
    for (const SubShape& s : selectedSubShapes()) {
        const TopAbs_ShapeEnum t = s.shape.ShapeType();
        if (t != TopAbs_FACE && t != TopAbs_SOLID) continue;
        int index = 0;
        if (Part* owner = subShapeOwner(s.shape, index)) return lookOf(*owner, {t, index}, precision, activeViewId());
    }
    const auto parts = lookTargets();
    return parts.empty() ? 0
                         : (precision ? parts.front()->deflection : parts.front()->lookIn(activeViewId()).transparency);
}

/// Transparency / display precision: live on the objects, faces and solids of
/// Shapes (a whole object's value drops those of its faces / solids).
void MainWindow::updateLookOp() {
    DLOG_SLOW("MainWindow::updateLookOp");
    OpPanel* p = myOpPanel;
    const bool precision = myOp == Op::Deflection;
    QString invalid;
    if (p->invalidNumber(&invalid)) {
        restoreLooks();
        p->setNote("coefficient", QString());
        p->setStatus(invalid + ": not a number.", true);
        return;
    }
    const double value = p->number("value");
    if (!precision && (value < 0 || value > 1)) {
        restoreLooks();
        p->setStatus("Transparency: from 0 (opaque) to 1.", true);
        return;
    }
    // Precision level n: deviation coefficient 10^-n.
    const double v = precision ? std::pow(10.0, -value) : value;
    if (precision)  // 0.00001 rather than 1e-05
        p->setNote("coefficient",
                   QString("Deflection coefficient: %1")
                       .arg(QString::number(v, 'f', std::clamp(int(std::ceil(value)) + (value == std::round(value) ? 0 : 2), 0, 300))));
    // The wanted look of every object touched since the operation started,
    // from its look before it; only objects whose look really changes are
    // drawn again (a new precision means a new tessellation: slow).
    const int view = myLookView;  // transparency: the active view's (when the panel opened)
    auto current = [view](const Part* q) {
        return Look{q->lookIn(view).transparency, q->deflection, q->subTransparency, q->subDeflection};
    };
    auto same = [](const Look& a, const Look& b) {
        return a.transparency == b.transparency && a.deflection == b.deflection &&
               a.subTransparency == b.subTransparency && a.subDeflection == b.subDeflection;
    };
    std::map<Part*, Look> wanted;
    for (const auto& [part, look] : myLookOriginals) wanted[part] = look;
    auto lookFor = [&](Part* part) -> Look& {
        if (!myLookOriginals.count(part)) myLookOriginals[part] = current(part);
        if (!wanted.count(part)) wanted[part] = myLookOriginals[part];
        return wanted[part];
    };
    auto equal = [precision](double a, double b) {  // deflection 0 = the default (preferences)
        if (precision) {
            a = a > 0 ? a : gDefaultDeflection;
            b = b > 0 ? b : gDefaultDeflection;
        }
        return std::abs(a - b) <= 1e-12 * std::max(std::abs(a), std::abs(b));
    };
    bool any = false;
    for (const TopoDS_Shape& s : p->shapes("shapes")) {
        if (Part* whole = wholePartOf(s)) {
            Look& w = lookFor(whole);
            double& field = precision ? w.deflection : w.transparency;
            auto& subs = precision ? w.subDeflection : w.subTransparency;
            if (!equal(field, v) || !subs.empty()) {
                field = v;
                subs.clear();
            }
            any = true;
            continue;
        }
        const TopAbs_ShapeEnum t = s.ShapeType();
        if (t != TopAbs_FACE && t != TopAbs_SOLID) continue;  // no faces: nothing to show
        int index = 0;
        if (Part* owner = subShapeOwner(s, index)) {
            Look& w = lookFor(owner);
            auto& subs = precision ? w.subDeflection : w.subTransparency;
            const double whole = precision ? w.deflection : w.transparency;
            const auto own = subs.find({t, index});
            if (own != subs.end() ? !equal(own->second, v) : !equal(whole, v)) subs[{t, index}] = v;
            any = true;
        }
    }
    p->setStatus(any ? QString()
                     : p->shapes("shapes").empty() ? QString("Click objects, faces or solids.")
                                                   : QString("Faces or solids only."),
                 false);
    bool redrawn = false;
    for (const auto& [part, look] : wanted) {
        Part* q = part;
        if (same(current(q), look)) continue;
        const bool mesh = q->deflection != look.deflection || q->subDeflection != look.subDeflection;
        const Look l = look;
        refreshGeometry(q, [q, l, mesh, view, ids = viewIds()] {
            Part::ViewLook vl = q->lookIn(view);
            vl.transparency = l.transparency;
            q->setLookIn(view, vl, ids);
            q->deflection = l.deflection;
            q->subTransparency = l.subTransparency;
            q->subDeflection = l.subDeflection;
            if (mesh) {
                BRepTools::Clean(q->shape);  // tessellated again with the new precision
                q->meshDeflection = 0;
            }
        }, false);
        redrawn = true;
    }
    if (!redrawn) return;
    updateVisibility();
    setModified(true);
}

void MainWindow::restoreLooks() {
    DLOG_SLOW("MainWindow::restoreLooks");
    if (myLookOriginals.empty()) return;
    const auto originals = std::move(myLookOriginals);
    myLookOriginals.clear();
    for (const auto& [part, saved] : originals) {
        Part* p = part;
        const Look look = saved;
        const bool precision = p->deflection != look.deflection || p->subDeflection != look.subDeflection;
        const int view = myLookView;
        refreshGeometry(p, [p, look, precision, view, ids = viewIds()] {
            Part::ViewLook vl = p->lookIn(view);
            vl.transparency = look.transparency;
            p->setLookIn(view, vl, ids);
            p->deflection = look.deflection;
            p->subTransparency = look.subTransparency;
            p->subDeflection = look.subDeflection;
            if (precision) {
                BRepTools::Clean(p->shape);
                p->meshDeflection = 0;
            }
        }, false);
    }
    updateVisibility();
}

/// Alt+Up / Alt+Down: the selected objects, faces and solids 10 % more / less
/// transparent.
void MainWindow::changeTransparency(double delta) {
    DLOG_SLOW("MainWindow::changeTransparency");
    std::set<Part*> changed;
    auto step = [delta](double t) { return std::round(std::clamp(t + delta, 0.0, 1.0) * 10) / 10; };
    const int view = activeViewId();  // the look of the active view
    for (Part* p : selectedObjects()) {
        Part::ViewLook look = p->lookIn(view);
        look.transparency = step(look.transparency);
        p->setLookIn(view, look, viewIds());
        p->subTransparency.clear();
        changed.insert(p);
    }
    const std::set<Part*> wholes = changed;
    for (const SubShape& s : selectedSubShapes()) {
        const TopAbs_ShapeEnum t = s.shape.ShapeType();
        if (t != TopAbs_FACE && t != TopAbs_SOLID) continue;
        int index = 0;
        Part* owner = subShapeOwner(s.shape, index);
        if (!owner || wholes.count(owner)) continue;  // the whole object is done
        owner->subTransparency[{t, index}] = step(lookOf(*owner, {t, index}, false, activeViewId()));
        changed.insert(owner);
    }
    if (changed.empty()) return;
    for (Part* part : changed) refreshGeometry(part, [] {}, false);
    updateVisibility();
    setModified(true);
}

/// The colors before the Change color operation.
void MainWindow::restoreColors() {
    DLOG_SLOW("MainWindow::restoreColors");
    if (myColorOriginals.empty()) return;
    const auto originals = std::move(myColorOriginals);
    myColorOriginals.clear();
    for (const auto& [part, saved] : originals) {
        Part* p = part;
        const auto colors = saved;
        refreshGeometry(p, [p, colors] {
            p->color = colors.first;
            p->subColors = colors.second;
        }, false);
    }
    updateVisibility();
}

/// Closes the transformation panel; what was done is kept (Ctrl+Z undoes it).
/// The name of each operation (panel titles; the journal finds operations by it).
const std::map<MainWindow::Op, QString>& MainWindow::opTitles() {
    static const std::map<Op, QString> titles = {
        {Op::Point, "New point"},       {Op::Edge, "New edge"},       {Op::Wire, "New wire"},
        {Op::Face, "New face"},         {Op::Shell, "New shell"},     {Op::Solid, "New solid"},
        {Op::CompSolid, "New compsolid"},
        {Op::Compound, "New compound"}, {Op::Block, "New block"},     {Op::Filling, "New filling"},
        {Op::Revolution, "Revolution"}, {Op::Extrusion, "Extrusion"}, {Op::Translation, "Translation"},
        {Op::Rotation, "Rotation"},     {Op::MoveTo, "Move to"},       {Op::Duplicate, "Duplicate"}, {Op::Scale, "Scale"}, {Op::Mirror, "Mirror"},
        {Op::Split, "Split"}, {Op::Fillet, "Fillet"}, {Op::Chamfer, "Chamfer"}, {Op::Sew, "Sewing"},           {Op::Fuse, "Fuse"},           {Op::Common, "Common"},
        {Op::Cut, "Cut"}, {Op::RemoveSubShapes, "Remove sub-shapes"}, {Op::Detach, "Detach"},
        {Op::AddSubShapes, "Add sub-shapes"}, {Op::Projection, "Projection"}, {Op::Restore, "Restore"}, {Op::ReverseEdges, "Reverse"}, {Op::MergeEdges, "Merge edges"}, {Op::Boundary, "Get boundary shapes"},
        {Op::Normal, "Normal"},         {Op::Tangent, "Tangent"},     {Op::ClosestPoints, "Closest points"},
        {Op::MeasureDistance, "Distance"}, {Op::MeasureAngle, "Angle"}, {Op::MeasureRadius, "Radius"},
        {Op::Primitive, "New primitive"}, {Op::Circle, "New circle"}, {Op::Arc, "New arc"},
        {Op::Disk, "New disk"}, {Op::Rectangle, "New rectangle"}, {Op::Plane, "New plane"}, {Op::ChangeColor, "Change color"},
        {Op::Transparency, "Transparency"}, {Op::Deflection, "Display precision"}, {Op::Triangulate, "Triangulate"}, {Op::Offset, "Offset"}, {Op::Sketch, "New sketch"},
        {Op::Ellipse, "New ellipse"}, {Op::EllipseArc, "New ellipse arc"}, {Op::Sweep, "Sweep"},
        {Op::Helix, "Helical extrusion"}, {Op::CutPlane, "Cutting plane"}};
    return titles;
}

void MainWindow::finishOperation(bool accept) {
    DLOG_SLOW("MainWindow::finishOperation");
    if (accept && mySourcePreview && myOpPanel) {  // nothing done yet: its sources only
        showError(myOpPanel->statusText().isEmpty() ? QString("Nothing done yet.") : myOpPanel->statusText());
        return;
    }
    if (accept && myOp == Op::CutPlane && myOpPanel) {  // its hatching: the next cutting plane's
        auto settings = openSettings();
        const QStringList hatchings = {"Lines", "Crossed", "Plain"};
        settings->setValue("cutPlane/hatch", hatchings.value(myOpPanel->choice("hatch"), "Lines"));
        settings->setValue("cutPlane/spacing", myOpPanel->number("spacing"));
        settings->setValue("cutPlane/hatchAngle", myOpPanel->number("hatchAngle"));
    }
    scheduleKeyHints();
    clearOpMarks();
    myFilletTables = nullptr;  // deleted with the panel
    myChamferSides[0] = myChamferSides[1] = myChamferSides[2] = nullptr;
    if (!myPanel) return;
    // Instant (color, transparency, precision): closed, what was applied is kept (no Cancel).
    if (isInstantOp(myOp)) accept = !myInstantChanged.empty();
    if (accept && !isInstantOp(myOp) && !refuseLocked()) return;
    // On completion, the channel active at the start and every channel clicked during the operation
    // are emptied (the active one then takes the result).
    if (accept)
        for (int k : myOpChannels)
            if (k != myActiveChannel) myChannels[k] = Channel();
    myOpChannels.clear();
    // New sketch: OK makes no object, it starts drawing on the chosen plane.
    if (myOp == Op::Sketch) {
        if (accept && mySketchPlaneChoice) {
            mySketchInputs = recordOperation().entry["inputs"].toArray();  // journaled with the sketch
            // Where its plane comes from (a parametric sketch makes it again).
            myPendingPlaneSource = QJsonObject();
            for (const char* field : {"plane", "origin", "xdir", "ydir"}) {
                int index = 0;
                const TopoDS_Shape shape = myOpPanel ? myOpPanel->shape(field) : TopoDS_Shape();
                if (const Part* owner = shape.IsNull() ? nullptr : ownerOf(shape, index))
                    myPendingPlaneSource[field] = QJsonObject{{"uid", owner->uid}, {"type", int(shape.ShapeType())}, {"index", index}};
            }
            const gp_Ax3 plane = *mySketchPlaneChoice;
            if (const qint64 uid = mySketchPlaneEdited) {  // Edit: the sketch moves onto it (one undo step), after the panel
                const QJsonObject source = myPendingPlaneSource;
                myPendingPlaneSource = QJsonObject();
                QTimer::singleShot(0, this, [this, uid, plane, source] {
                    Part* part = partByUid(uid);
                    sketch::Sketch s;
                    if (!part || !sketch::fromJson(part->sketch, s)) return;
                    s.plane = plane;
                    s.planeSource = source;
                    QString error;
                    std::vector<int> auxiliary;
                    TopoDS_Compound empty;
                    BRep_Builder().MakeCompound(empty);
                    const TopoDS_Shape shape = s.elements.empty() ? TopoDS_Shape(empty) : sketch::build(s, &error, &auxiliary);
                    if (shape.IsNull()) {
                        showError("Sketch plane: the sketch makes no shape there: " + error);
                        return;
                    }
                    beginUndoGroup();
                    updateSketchObject(part, s, shape, auxiliary);
                    addJournal({{"kind", "edit"}, {"title", "Sketch plane"}, {"changed", QJsonArray{journalRef(part)}}});
                    setModified(true);
                    endUndoGroup();
                    statusBar()->showMessage(part->name + ": on its new plane.", 4000);
                });
            } else {
                QTimer::singleShot(0, this, [this, plane] { enterSketch(plane, nullptr); });
            }
        }
        mySketchPlaneChoice.reset();
        mySketchPlaneEdited = 0;
        accept = false;
    }
    dlog::write("operation", QString("finish (%1)").arg(accept ? "OK" : "Cancel"));
    for (Viewer* v : myViews) v->setPointProbe(false);
    if (myPointPick) {  // points made on the fly (issues 226, 227): kept as ghosts only if the result is made from them
        myPointPick = false;
        showPickPreview(std::nullopt);
        QTimer::singleShot(0, this, [this] { pruneGhosts(); });
    }
    // Edit: a source made from the object itself would be a loop: refused (the panel stays open).
    if (accept && myRemakeEdited && myOpPanel) {
        const std::set<qint64> below = descendantsOf(myRemakeEdited);
        for (qint64 uid : recordOperation().inputs)
            if (uid == myRemakeEdited || below.count(uid)) {
                const Part* p = partByUid(uid);
                showError(QString("Edit: %1 is made from this object: it cannot be one of its sources.")
                                             .arg(p ? p->name : QString("a source")));
                return;
            }
    }
    // On OK, what the operation made or changed becomes the selection (below).
    std::set<int> before;
    std::set<int> changed;
    std::set<int> reshaped;  // moved or changed in place (not only colors / looks)
    if (accept) {
        for (const auto& up : myParts) before.insert(up->id);
        for (const auto& [part, saved] : myColorOriginals) changed.insert(part->id);
        for (const auto& [part, saved] : myLookOriginals) changed.insert(part->id);
        changed.insert(myInstantChanged.begin(), myInstantChanged.end());
        if (transformInProgress())  // (a movement of nothing changes nothing)
            for (const auto& [part, start] : myTransformed) reshaped.insert(part->id);
        for (const auto& [part, shape] : myInPlace) reshaped.insert(part->id);
        changed.insert(reshaped.begin(), reshaped.end());
        if (myOp == Op::Triangulate) applyTriangulate(changed);
    }
    if (myOp == Op::ChangeColor && !accept) restoreColors();
    myColorOriginals.clear();
    if ((myOp == Op::Transparency || myOp == Op::Deflection) && !accept) restoreLooks();
    myLookOriginals.clear();
    if (!accept) previewTransform(gp_Trsf());  // the objects go back to the start
    // Parametric, in place: what each object was before (a ghost, its remake's input); moved objects first.
    std::map<int, Part> ghostsBefore;
    const bool parametricInPlace = accept && parametricMode() && !myRemakeEdited;
    if (parametricInPlace && transformInProgress())
        for (const auto& [part, start] : myTransformed) {
            Part g = *part;
            g.nullifyPresentations();
            g.placement = start;
            g.updatePlacedShape();
            ghostsBefore[part->id] = g;
        }
    if (myRemakeEdited) previewTransform(gp_Trsf());  // Edit: the sources stay where they are (the result moves)
    bakeTransform();
    if (!accept) myInPlaceDeleted.clear();
    // The preview was off: the result computed now.
    if (accept && myOpPanel && myOpPanel->hasOption("preview") && !myOpPanel->option("preview")) {
        myComputeOnOk = true;
        updateOp();
        myComputeOnOk = false;
        if (!refuseLocked()) return;
    }
    // Make a copy: the objects stay as they are, the result is a new object.
    const bool copy = accept && myOpPanel && myOpPanel->hasOption("copy") && myOpPanel->option("copy");
    if (copy) {
        for (const auto& [part, shape] : myInPlace) {
            changed.erase(part->id);
            reshaped.erase(part->id);  // (not changed: its parametric children stay up to date)
        }
        myInPlace.clear();
        myInPlaceDeleted.clear();
        myInPlaceCopies.Nullify();
    }
    // The journal: the operation as it is about to be applied (its panel still open).
    const OpRecord record = accept ? recordOperation() : OpRecord();
    if (parametricInPlace && !copy)
        for (const auto& [part, shape] : myInPlace)
            if (!ghostsBefore.count(part->id)) {
                Part g = *part;  // (not changed yet: applyInPlace comes below)
                g.nullifyPresentations();
                ghostsBefore[part->id] = g;
            }
    QJsonArray deletedRefs;
    if (accept)
        for (const Part* d : myInPlaceDeleted) deletedRefs.append(journalRef(d));
    if (accept && myRemakeEdited) {  // Edit (parametric): the object itself changes
        applyRemakeEdit(record);
        if (const Part* edited = partByUid(myRemakeEdited)) {  // (a ghost: nothing in the tree)
            changed.insert(edited->id);
            reshaped.insert(edited->id);
        }
    } else if (accept && (myOp == Op::Scale || myOp == Op::Mirror) && !myInPlaceCopies.IsNull()) {
        // The scaled copies of sub-shapes: a new object (the preview reduced to them).
        if (myOpResult) {
            myOpResult->setShape(myInPlaceCopies);
            myOpResult->kind = kindFor(myInPlaceCopies);
        }
        commitOpResult();
        if (!myInPlace.empty()) applyInPlace();
    } else if (accept && (myOp == Op::Detach || myOp == Op::Wire || myOp == Op::Shell || myOp == Op::CompSolid ||
                          myOp == Op::Compound) && (!myInPlace.empty() || !myInPlaceDeleted.empty())) {
        commitOpResult();  // the new object first (applyInPlace drops the preview)
        applyInPlace();
    } else if (accept && !myInPlace.empty())
        applyInPlace();
    else if (accept)
        commitOpResult();
    else
        clearOpResult();
    myInPlace.clear();
    myInPlaceCopies.Nullify();
    // Delete tools (Split, Cut): whole objects deleted, sub-shapes removed from their objects (one left empty:
    // deleted); not an object the operation just changed in place, not a locked one.
    if (accept && myOpPanel && myOpPanel->hasOption("deleteTools") && myOpPanel->option("deleteTools")) {
        std::vector<TopoDS_Shape> tools;
        for (const TopoDS_Shape& t : myOpPanel->shapes("tools")) {
            Part* whole = wholePartOf(t);
            if (whole && (changed.count(whole->id) || isLocked(whole))) continue;
            tools.push_back(t);
        }
        myInPlaceDeleted.clear();
        removeSources(tools, nullptr);
        myInPlace.erase(std::remove_if(myInPlace.begin(), myInPlace.end(),
                                       [this](const auto& e) { return isLocked(e.first); }),
                        myInPlace.end());
        myInPlaceDeleted.erase(std::remove_if(myInPlaceDeleted.begin(), myInPlaceDeleted.end(),
                                              [this](Part* d) { return isLocked(d); }),
                               myInPlaceDeleted.end());
        for (const Part* d : myInPlaceDeleted) deletedRefs.append(journalRef(d));
        for (const auto& [part, shape] : myInPlace) {
            changed.insert(part->id);
            reshaped.insert(part->id);
        }
        if (!myInPlace.empty() || !myInPlaceDeleted.empty()) applyInPlace();
        myInPlace.clear();
    }
    // Hide parents (issue 234): the sources that stay (a new object made) hidden in the active view.
    if (accept && !myRemakeEdited && !myQuietRemake && myOpPanel && myOpPanel->hasOption("hideParents") && myOpPanel->option("hideParents") &&
        (!myOpPanel->hasOption("copy") || myOpPanel->option("copy"))) {
        const QString field = myOpPanel->mainFieldName().isEmpty() ? QString("shapes") : myOpPanel->mainFieldName();
        for (const TopoDS_Shape& s : myOpPanel->shapes(field)) {
            int index = 0;
            Part* source = wholePartOf(s);
            if (!source) source = subShapeOwner(s, index);
            if (source && !source->ghost && !changed.count(source->id)) setPartVisible(source, false);
        }
    }
    if (myGrabbing) {
        myGrabbing = false;
        statusBar()->clearMessage();
    }
    clearGrabLines();
    for (Part* part : std::vector<Part*>(myTinted.begin(), myTinted.end())) setTinted(part, false);
    myTransformed.clear();
    myPanelBox->deleteLater();  // the panel with it
    myPanelBox = nullptr;
    myPanel = nullptr;
    myOpPanel = nullptr;
    if (!myCutPreview.IsNull()) {  // (a cutting plane's: its object made, the preview goes)
        myViewer->context()->Remove(myCutPreview, Standard_False);
        myCutPreview.Nullify();
    }
    updateInputMarker();  // removes it
    updateVisibility();
    setSubShapeTypes({});  // back to "no filter": whole objects
    logSelectionModes("end of the operation");
    if (accept && !myRemakeEdited) journalOperation(record, before, changed, deletedRefs);  // (parents of new objects too)
    // Parametric in place: each object changed takes the remake, made from its state before (a ghost).
    // In place = a new object taking the source's place (its name, folder, looks); the source becomes a ghost
    // (keeps its uid, hidden). What was made from the source follows the new object, except the operation's
    // own tools and what lies between them and the source (an edge through its corners splitting it): they
    // stay on the ghost, as they were made from it (no loop).
    for (auto& [id, g] : ghostsBefore) {
        if (!reshaped.count(id) || record.remake.isEmpty()) continue;
        Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == id) part = up.get();
        if (!part) continue;
        const qint64 old = part->uid;
        const qint64 fresh = newUid();
        // The tools' chain (made from the source, leading to a tool): stays on the ghost.
        const std::set<qint64> below = descendantsOf(old);
        std::set<qint64> chain;
        {
            std::vector<qint64> todo;
            for (qint64 t : record.inputs)
                if (t != old && below.count(t)) todo.push_back(t);
            while (!todo.empty()) {
                const qint64 u = todo.back();
                todo.pop_back();
                if (!chain.insert(u).second) continue;
                if (const Part* p = partByUid(u)) {
                    std::vector<qint64> up(p->parents.begin(), p->parents.end());
                    const QJsonObject in = p->remake["inputs"].toObject();
                    for (auto f = in.begin(); f != in.end(); ++f)
                        for (const QJsonValue& v : f.value().toArray()) up.push_back(v.toObject()["uid"].toInteger());
                    for (qint64 w : up)
                        if (below.count(w)) todo.push_back(w);
                }
            }
        }
        // The others made from the source: now made from the new object.
        for (const auto& up : myParts) {
            Part* c = up.get();
            if (c == part || chain.count(c->uid)) continue;
            // What this very operation made (Detach's piece...) is made from the state before: it stays on the
            // ghost (on the new object, a second Detach made it out of date and Update took other faces).
            if (!before.count(c->id)) continue;
            bool touched = false;
            for (qint64& u : c->parents)
                if (u == old) u = fresh, touched = true;
            QJsonObject in = c->remake["inputs"].toObject();
            for (auto f = in.begin(); f != in.end(); ++f) {
                QJsonArray refs = f.value().toArray();
                for (int k = 0; k < refs.size(); ++k) {
                    QJsonObject ref = refs[k].toObject();
                    if (ref["uid"].toInteger() == old) ref["uid"] = fresh, touched = true;
                    refs[k] = ref;
                }
                f.value() = refs;
            }
            if (touched && c->hasRemake()) c->remake["inputs"] = in;
        }
        // The new object (its recipe: the operation on the source, now the ghost).
        QJsonObject r = record.remake;
        r["inPlace"] = true;
        r["self"] = old;  // the input that is its state before: what it does to it is the result
        std::vector<qint64> parents;
        for (qint64 u : liveParents(record.inputs))
            if (u != fresh) parents.push_back(u);
        refreshGeometry(part, [part, r, fresh, parents] {
            part->uid = fresh;
            part->remake = r;
            part->parents = parents;
            part->stale = false;
            part->remakeError.clear();
        });
        // The ghost: the source as it was (its own copy of the geometry), just before it in the tree.
        auto ghost = std::make_unique<Part>(g);
        ghost->id = 0;
        ghost->uid = old;
        ghost->stale = false;
        ghost->remakeError.clear();
        try {
            BRepBuilderAPI_Copy copy(g.geometry);
            if (copy.IsDone()) {
                const PrimKind kind = ghost->kind;
                ghost->setShape(copy.Shape());
                ghost->kind = kind;
            }
        } catch (const Standard_Failure&) {
        }
        QTreeWidgetItem* place = itemFor(part);
        QTreeWidgetItem* folder = place ? place->parent() : nullptr;
        Part* made = nullptr;
        {
            const QScopedValueRollback keep(myKeepLooks, true);
            QTreeWidgetItem* it = insertPart(std::move(ghost), folder);
            made = partOf(it);
            if (place && it) {  // just before the object
                QSignalBlocker block(myTree);
                QTreeWidgetItem* host = it->parent();
                if (host) host->removeChild(it); else myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(it));
                if (folder) folder->insertChild(folder->indexOfChild(place), it);
                else myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(place), it);
            }
        }
        if (made) makeGhost(made);
        // The journal: the object changed is the new one.
        if (!myJournal.isEmpty()) {
            QJsonObject last = myJournal.last().toObject();
            QJsonArray changedRefs = last["changed"].toArray();
            for (int k = 0; k < changedRefs.size(); ++k) {
                QJsonObject ref = changedRefs[k].toObject();
                if (ref["uid"].toInteger() == old) ref["uid"] = fresh;
                changedRefs[k] = ref;
            }
            last["changed"] = changedRefs;
            myJournal[myJournal.size() - 1] = last;
        }
    }
    if (myRemakeEdited) {
        myRemakeEdited = 0;
        showParametricMode();  // (the red frame of an edit goes)
    }
    myRemakeOwners.clear();
    myInstantValue = QString();
    myInstantChanged.clear();
    if (accept) {  // changed in place or moved: their parametric descendants are stale
        std::set<qint64> moved;
        for (const auto& up : myParts)
            if (reshaped.count(up->id)) moved.insert(up->uid);
        markDescendantsStale(moved);
    }
    if (accept) {  // the new objects; none: the objects changed in place
        std::vector<QTreeWidgetItem*> made, result;
        for (QTreeWidgetItem* it : partItems())
            if (const Part* p = partOf(it)) {
                if (!before.count(p->id)) made.push_back(it);
                else if (changed.count(p->id)) result.push_back(it);
            }
        if (!made.empty()) result = made;
        if (!result.empty()) {
            {
                QSignalBlocker block(myTree);
                myTree->clearSelection();
                for (QTreeWidgetItem* it : result) it->setSelected(true);
                myTree->setCurrentItem(result.front(), kColName, QItemSelectionModel::NoUpdate);
            }
            myKeptSubShapes.clear();
            myViewer->context()->ClearSelected(Standard_False);
            resyncSelection();
            updateOwnerHighlight();
            dlog::write("selection", QString("result of the operation: %1 object(s)").arg(result.size()));
        }
    }
    // Cancel: the selection as it was before the operation, every channel (issue 166).
    if (!accept && myActiveChannelAtStart >= 0) {
        const QScopedValueRollback syncing(mySyncingPanel, true);
        const int start = myActiveChannelAtStart;
        switchChannel(start);
        myChannels = myChannelsAtStart;
        restoreSelection(myChannels[size_t(start)]);
        myChannels[size_t(start)] = Channel();  // it lives in the view and the tree
    }
    myActiveChannelAtStart = -1;
    if (!myOpHiddenParts.empty() || !myOpBlindParts.empty()) {  // the hidden tools / blind sources come back
        myOpHiddenParts.clear();
        myOpBlindParts.clear();
        updateVisibility();
    }
    mySourcePreview = false;
    showStartGhosts({});
    myPropsScroll->show();
    refreshProperties();
    if (accept) myNextUndoLabel = myOpTitle;  // "Undo Translation"...
    endUndoGroup();
    myNextUndoLabel.clear();
}

MainWindow::~MainWindow() {
    // The drawings first, then the extra 3D views, the first one (which owns
    // the scene and its OpenGL context) last.
    for (auto& [partId, drawings] : myDrawings)
        for (Drawing& d : drawings)
            for (const Handle(AIS_Shape)& o : d.shadow->presentations())
                if (!o.IsNull() && myViewer) myViewer->context()->Remove(o, Standard_False);
    myDrawings.clear();
    while (myViewDocks.size() > 1) {
        QDockWidget* dock = myViewDocks.back();
        myViewDocks.pop_back();
        myViews.pop_back();
        dock->setAttribute(Qt::WA_DeleteOnClose, false);
        disconnect(dock, nullptr, this, nullptr);
        delete dock;
    }
    myViewer = myViews.empty() ? nullptr : myViews.front();
}

bool MainWindow::operationInProgress() const {
    DLOG_SLOW("MainWindow::operationInProgress");
    return transformInProgress() || myOpResult != nullptr;
}

/// While the panel is open, its inputs (axis, vector, points) are drawn in
/// white like a selection, at the position they had when picked: the axis
/// stays visible even when the object it belongs to moves.
void MainWindow::updateInputMarker() {
    DLOG_SLOW("MainWindow::updateInputMarker");
    if (unseenOperation()) return;  // Update, agents: nothing drawn
    const auto& ctx = myViewer->context();
    if (!myInputMarker.IsNull()) {
        ctx->Remove(myInputMarker, Standard_False);
        myInputMarker.Nullify();
    }
    if (!myHighlightMarker.IsNull()) {
        ctx->Remove(myHighlightMarker, Standard_False);
        myHighlightMarker.Nullify();
    }
    if (!mySecondaryMarker.IsNull()) {
        ctx->Remove(mySecondaryMarker, Standard_False);
        mySecondaryMarker.Nullify();
    }
    auto marker = [&](const TopoDS_Shape& shape, const Quantity_Color& color) {
        Handle(AIS_Shape) m = new AIS_Shape(shape);
        m->SetColor(color);
        m->SetWidth(3.0);
        m->Attributes()->SetPointAspect(pointAspect(color));
        ctx->Display(m, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(m, Graphic3d_ZLayerId_Top);
        myViewer->showOnlyHere(m);  // in the active view only
        return m;
    };
    // Change color: the colors themselves are the feedback (no white over them);
    // the panel's "Show original" unchecked: none either.
    const bool lookOnly = myOp == Op::ChangeColor || myOp == Op::Transparency || myOp == Op::Deflection ||
                          myOp == Op::Triangulate || myOp == Op::CutPlane;
    const bool show = myOpPanel && !lookOnly && !(myOpPanel->hasOption("hideSources") && myOpPanel->option("hideSources"));
    // The main field (the shapes processed): the original, in white, always (Reverse: with its
    // orientation, the start). The other fields (axis, tools...) in red when frozen: the active one is the
    // selection itself (in its channel's color), unless its channel is not the active one.
    if (show) {
        TopoDS_Shape main = myOpPanel->markedShape(true, true);
        if (!main.IsNull() && myOp == Op::ReverseEdges) {
            TopoDS_Compound both;
            BRep_Builder b;
            b.MakeCompound(both);
            b.Add(both, main);
            b.Add(both, edgeArrows(main));
            main = both;
        }
        const bool activeShown = !myAgentStart && ((myOpPanel->activeMirrors() && myOpPanel->activeChannel() == myActiveChannel) ||
                                                   myOpPanel->activeIsSingle());
        const TopoDS_Shape secondary = myOpPanel->markedShape(false, !activeShown);
        if (!main.IsNull()) myInputMarker = marker(main, Quantity_Color(Quantity_NOC_WHITE));
        if (!secondary.IsNull()) mySecondaryMarker = marker(secondary, Quantity_Color(Quantity_NOC_RED));
    }
    // Inputs selected in the panel's lists, on top of the white ones.
    const TopoDS_Shape picked = myPanel ? myPanel->highlightedShape() : TopoDS_Shape();
    if (!picked.IsNull()) myHighlightMarker = marker(picked, previewColor());
    ctx->UpdateCurrentViewer();
}

/// The panel's current tab expects edges (axis, vector), vertices (points) or
/// nothing (typed values): the selection mode follows.
void MainWindow::applyPanelSelectionMode() {
    DLOG_SLOW("MainWindow::applyPanelSelectionMode");
    if (!myPanel) return;
    const TopAbs_ShapeEnum expected = myPanel->expectedInput();
    const QScopedValueRollback applying(myApplyingPanelMode, true);
    if (expected == OperationPanel::kUserSelectionMode)
        setSubShapeTypes(mySubShapeTypesBefore);
    else
        setSubShapeTypes(expected == TopAbs_SHAPE ? std::set<TopAbs_ShapeEnum>{}
                                                  : std::set<TopAbs_ShapeEnum>{expected});
}

/// A selection made by the user while an operation is open: an input of the
/// expected kind feeds the panel; anything else ends the operation (it is then
/// one undo step).
void MainWindow::onUserSelectionChanged() {
    DLOG_SLOW("MainWindow::onUserSelectionChanged");
    if (!myPanel || (myGrabbing && !myGrabPassClick)) return;
    // New point, Coordinates, not live: a point clicked gives its X, Y, Z (issue 164).
    if (myOp == Op::Point && myOpPanel && !myAgentStart && !mySyncingPanel && myOpPanel->currentTab() == 0 && !myPointLive) {
        for (const auto& [shape, name] : selectionInputs())
            if (!shape.IsNull() && shape.ShapeType() == TopAbs_VERTEX) {
                const gp_Pnt at = BRep_Tool::Pnt(TopoDS::Vertex(shape));
                QString ignored;
                myOpPanel->setValues(QJsonObject{{"x", at.X()}, {"y", at.Y()}, {"z", at.Z()}}, &ignored);
                updateOp();
                break;
            }
        return;
    }
    if (myOpPanel && !myAgentStart && !mySyncingPanel) {
        // The active Set / List field: a copy of its channel's selection (another channel active:
        // the field stays as it is).
        if (myOpPanel->activeMirrors()) {
            if (myOpPanel->activeChannel() == myActiveChannel) {
                const QScopedValueRollback syncing(mySyncingPanel, true);
                myOpPanel->mirrorActive(selectionInputs());
                updateInputMarker();
                tryStartMouseMode();
            }
            return;
        }
        // No field active: the selection is free (nothing goes into the fields).
        if (myOpPanel->activeFieldKey().isEmpty() && !myOpPanel->visibleInputs().empty()) return;
        // A Single field: the last thing selected that it takes; then the next empty field, if any.
        if (myOpPanel->activeIsSingle()) {
            auto picks = selectionInputs();
            if (picks.empty()) return;
            std::reverse(picks.begin(), picks.end());
            const QString key = myOpPanel->activeFieldKey();
            if (!myOpPanel->fillActive(picks))
                showError("This cannot go into the active field of the operation.");
            if (myOpPanel->activeFieldKey() == key) syncPanelField(true);  // the selection: the field's shape
            tryStartMouseMode();
            return;
        }
    }
    // Shift (or Ctrl, or the Add / Remove selection modes): the active Set / List
    // field gets more (or less); otherwise only what was clicked.
    const Qt::KeyboardModifiers keys = QGuiApplication::queryKeyboardModifiers();
    myPanel->setReplacing(!(keys & (Qt::ShiftModifier | Qt::ControlModifier)) &&
                          myViewer->selectionScheme() == AIS_SelectionScheme_Replace);
    const OperationPanel::Pick pick = myPanel->takeSelection();
    myPanel->setReplacing(false);
    if (pick != OperationPanel::Pick::None) {
        if (myPanel->consumesSelection())
            clearSelectionQuietly();  // the inputs are drawn in white; every click toggles one
        tryStartMouseMode();  // its shapes (and axis) given: the mouse mode starts
        return;
    }
    // A click never ends the operation (OK / Return, Cancel / Esc do): in the void it
    // does nothing; on something the active field cannot take (another kind of shape,
    // a display decoration such as an arrow head) it says so.
    const bool hitSomething = myViewer->context()->NbSelected() > 0 || !myTree->selectedItems().isEmpty();
    if (!hitSomething) return;
    showError("This cannot go into the active field of the operation.");
    if (myPanel->consumesSelection()) clearSelectionQuietly();
}

// ---------------------------------------------------------------------------
// Interactive translation ("grab")
// ---------------------------------------------------------------------------

static bool cutPlaneStart(const TopoDS_Shape& planeShape, const TopoDS_Shape& point, gp_Pnt& at, gp_Ax3& frame,
                          double& half);

void MainWindow::tryStartMouseMode() {
    DLOG_SLOW("MainWindow::tryStartMouseMode");
    if (!myOpPanel || myGrabbing || myMouseModeDone || !myMouseModeWanted || unseenOperation()) return;  // (never for agents)
    const Op op = myOp;
    // New edge from a face (issue 225): the iso-line goes through the cursor's point on the face.
    const bool iso = op == Op::Edge && myOpPanel->currentTab() == 1;
    if (!iso && op != Op::Translation && op != Op::Rotation && op != Op::Extrusion && op != Op::Revolution &&
        op != Op::Scale && op != Op::CutPlane)
        return;
    if (op == Op::CutPlane) {  // the shift: the plane goes where the cursor is, along its normal
        gp_Ax3 frame;
        double half = 0;
        if (!cutPlaneStart(myOpPanel->shape("plane"), myOpPanel->shape("point"), myGrabCenter, frame, half)) return;
        myGrabNormal = frame.Direction();
        myGrabAxis = -1;
        myGrabRotation = myGrabRevolve = myGrabExtrude = myGrabScale = myGrabIso = false;
        myGrabStarted = false;
        myGrabHasAngle = false;
        myGrabPassClick = false;
        myGrabStartValues = myOpPanel->values();
        myGrabbing = true;
        myViewer->context()->ClearDetected(Standard_True);
        scheduleKeyHints();
        return;
    }
    const auto shapes = myOpPanel->shapes(iso ? "faces" : "shapes");
    if (shapes.empty()) return;
    // Shapes above the preview limit: no mouse mode at all (issue 151): the values are typed.
    if (myOpPanel->hasOption("preview")) {
        TopTools_IndexedMapOfShape vertices;
        for (const TopoDS_Shape& s : shapes) TopExp::MapShapes(s, TopAbs_VERTEX, vertices);
        if (vertices.Extent() > gPreviewLimit) return;
    }
    // Revolution, rotation in its Axis tab, translation / extrusion in their Vector tab: the
    // axis / vector first (X / Y / Z: the origin's); Two points: no mouse mode.
    const int tab = myOpPanel->currentTab();
    if ((op == Op::Revolution || op == Op::Rotation) && tab == 0 && myOpPanel->shape("axis").IsNull()) return;
    if ((op == Op::Translation || op == Op::Extrusion) && tab == 1 && myOpPanel->shape("vector").IsNull()) return;
    if ((op == Op::Translation || op == Op::Extrusion) && tab == 2) return;
    if (op == Op::Translation && tab == 3) return;  // Position: typed or picked, not moved by the mouse
    if (op == Op::Extrusion && tab == 4) return;    // Along path: no mouse mode
    Bnd_Box box;
    for (const TopoDS_Shape& s : shapes) BRepBndLib::Add(s, box);
    if (box.IsVoid()) return;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    myGrabCenter = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    myGrabAxis = -1;
    myGrabRotation = op == Op::Rotation || op == Op::Revolution;
    myGrabRevolve = op == Op::Revolution;
    myGrabExtrude = op == Op::Extrusion;
    myGrabScale = op == Op::Scale;
    myGrabIso = iso;
    if (myGrabExtrude) {
        myGrabNormal = gp::DZ();
        for (const TopoDS_Shape& s : shapes) {
            gp_Pnt origin;
            if (s.ShapeType() == TopAbs_FACE && build::faceNormal(s, nullptr, origin, myGrabNormal, nullptr)) break;
        }
    }
    myGrabStarted = false;  // the start: the cursor's first move in the view
    myGrabHasAngle = false;
    myGrabPassClick = false;
    myGrabStartValues = myOpPanel->values();
    myGrabbing = true;
    myViewer->context()->ClearDetected(Standard_True);  // no hover highlight while moving
    scheduleKeyHints();
}

void MainWindow::updateScaleGrab(const QPoint& pixel, bool snap) {
    const QPoint c = myViewer->pixelOf(myGrabCenter);
    double factor = std::hypot(pixel.x() - c.x(), pixel.y() - c.y()) / myGrabScaleBase;
    if (snap) factor = std::round(factor * 10) / 10;
    myGrabScaleFactor = factor;
    const int tab = myOpPanel->currentTab();
    if (tab == 0) {
        myOpPanel->setNumber("factor", factor);
    } else if (tab == 1) {  // X, Y, Z: the axis pressed only (the others 1), or all three
        const bool one = myGrabAxis >= 0 && myGrabAxis <= 2;
        for (int k = 0; k < 3; ++k)
            myOpPanel->setNumber(QString("f") + QChar('x' + k), !one || k == myGrabAxis ? factor : 1.0);
    } else {
        myOpPanel->setNumber("axisFactor", factor);
    }
    updateOp();
}

namespace {
bool edgeVector(const TopoDS_Shape& edge, gp_Pnt& start, gp_Vec& vector);  // (below)
gp_Pnt pointOf(const TopoDS_Shape& vertex);                                // (below)
}  // namespace

/// Rotation / revolution with the mouse: the angle, around the axis, from a reference
/// direction (from the axis towards the shapes' center; the view's horizontal when the
/// axis goes through it) to the cursor's direction (the cursor brought onto the plane
/// through the center, normal to the axis). Two lines show them: aligned = 0°.
/// Followed continuously, so that it goes beyond 180° and turns several times.
void MainWindow::updateRotateGrab(const QPoint& pixel, bool snap) {
    DLOG_SLOW("MainWindow::updateRotateGrab");
    OpPanel* p = myOpPanel;
    gp_Pnt start;
    gp_Dir axis;
    const Handle(Graphic3d_Camera)& camera = myViewer->view()->Camera();
    const int tab = p->currentTab();
    const bool byEdge = tab == 0;  // the Axis tab: its edge
    if (byEdge) {
        gp_Vec v;
        if (p->shape("axis").IsNull() || !edgeVector(p->shape("axis"), start, v) || v.Magnitude() < 1e-12) return;
        axis = gp_Dir(v);
    } else {  // Point + direction: the point (empty: the shapes' center) and the panel's direction
        const gp_Vec dir(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
        if (dir.Magnitude() < 1e-12) return;
        axis = gp_Dir(dir);
        start = p->shape("point").IsNull() ? myGrabCenter : pointOf(p->shape("point"));
    }
    // The plane normal to the axis through the shapes' center; its point on the axis.
    const gp_Vec d(axis);
    const gp_Pnt at = start.Translated(d * gp_Vec(start, myGrabCenter).Dot(d));
    Bnd_Box box;
    for (const TopoDS_Shape& s : p->shapes("shapes")) BRepBndLib::Add(s, box);
    const double size = box.IsVoid() ? prim::baseSize() : std::sqrt(box.SquareExtent());
    auto flat = [&d](const gp_Vec& v) { return v - d * v.Dot(d); };
    gp_Vec reference = flat(gp_Vec(at, myGrabCenter));
    if (reference.Magnitude() < 1e-6 * std::max(size, 1e-9)) {  // the axis goes through the center
        const gp_Vec right = gp_Vec(camera->Direction()).Crossed(gp_Vec(camera->Up()));  // the view's right
        reference = flat(right);
        if (reference.Magnitude() < 1e-6) reference = flat(gp_Vec(camera->Up()));
    }
    if (reference.Magnitude() < 1e-12) return;
    reference.Normalize();
    // The cursor on that plane (seen edge-on: the ray's point nearest to the axis).
    gp_Pnt o;
    gp_Dir ray;
    if (!cursorRay(pixel, o, ray)) return;
    const gp_Vec r(ray);
    gp_Pnt cursor;
    if (std::abs(r.Dot(d)) > 0.15) {
        cursor = o.Translated(r * (gp_Vec(o, at).Dot(d) / r.Dot(d)));
    } else {
        const gp_Vec w0(o, at);  // closest points of the axis (at + s d) and the ray (o + t r)
        const double b = d.Dot(r), c = r.Dot(r), dd = d.Dot(w0), e = r.Dot(w0);
        const double denom = c - b * b;
        if (std::abs(denom) < 1e-12) return;
        cursor = o.Translated(r * ((e - b * dd) / denom));
    }
    const gp_Vec toCursor = flat(gp_Vec(at, cursor));
    if (toCursor.Magnitude() < 1e-9 * std::max(size, 1e-9)) return;
    const double raw = std::atan2(reference.Crossed(toCursor).Dot(d), reference.Dot(toCursor));
    if (!myGrabHasAngle) {
        myGrabAngle = raw;
        myGrabHasAngle = true;
    } else {
        double step = raw - myGrabLastAngle;
        while (step > M_PI) step -= 2 * M_PI;
        while (step < -M_PI) step += 2 * M_PI;
        myGrabAngle += step;
    }
    myGrabLastAngle = raw;
    double degrees = myGrabAngle * 180.0 / M_PI;
    if (snap) degrees = std::round(degrees / 5.0) * 5.0;
    if (byEdge) {
        p->setNumber("axisAngle", degrees);
    } else {  // Point + direction (an empty point: the center, shown)
        if (p->shape("point").IsNull())
            p->setFieldShape("point", BRepBuilderAPI_MakeVertex(myGrabCenter).Shape(), "center of the selection");
        p->setNumber("dirAngle", degrees);
    }
    showGrabLines(at, axis, reference, degrees,
                  1.3 * std::max(gp_Vec(at, myGrabCenter).Magnitude() + size / 2, size / 2));
    updateOp();
}

/// The two lines of a rotation / revolution with the mouse: the reference (0°, dashed)
/// and the angle reached (preview color), from the axis, in the active view only.
void MainWindow::showGrabLines(const gp_Pnt& at, const gp_Dir& axis, const gp_Vec& reference, double degrees,
                               double length) {
    DLOG_SLOW("MainWindow::showGrabLines");
    const auto& ctx = myViewer->context();
    gp_Trsf turn;
    turn.SetRotation(gp_Ax1(at, axis), degrees * M_PI / 180.0);
    const gp_Pnt refEnd = at.Translated(reference * length);
    const gp_Pnt turnEnd = refEnd.Transformed(turn);
    if (at.Distance(refEnd) < Precision::Confusion()) return;
    auto line = [&](Handle(AIS_Shape)& shape, const gp_Pnt& end, const Quantity_Color& color, bool dashed) {
        const TopoDS_Shape edge = BRepBuilderAPI_MakeEdge(at, end).Shape();
        if (shape.IsNull()) {
            shape = new AIS_Shape(edge);
            shape->SetColor(color);
            shape->SetWidth(2);
            Handle(Prs3d_LineAspect) aspect = new Prs3d_LineAspect(color, dashed ? Aspect_TOL_DASH : Aspect_TOL_SOLID, 2);
            shape->Attributes()->SetWireAspect(aspect);
            ctx->Display(shape, AIS_WireFrame, -1, Standard_False);
            ctx->SetZLayer(shape, Graphic3d_ZLayerId_Topmost);
        } else {
            shape->SetShape(edge);
            ctx->Redisplay(shape, Standard_False);
        }
        myViewer->showOnlyHere(shape);
    };
    line(myGrabRefLine, refEnd, Quantity_Color(0.25, 0.25, 0.28, Quantity_TOC_RGB), true);
    line(myGrabTurnLine, turnEnd, previewColor(), false);
}

Part* MainWindow::originAxis(int index) {
    DLOG_SLOW("MainWindow::originAxis");
    const gp_Dir wanted(index == 0, index == 1, index == 2);
    // The Origin folder (made again at the top if it is gone).
    QTreeWidgetItem* origin = nullptr;
    for (int i = 0; i < myTree->topLevelItemCount() && !origin; ++i) {
        QTreeWidgetItem* it = myTree->topLevelItem(i);
        if (isCollection(it) && !isLabel(it) && it->text(kColName) == "Origin") origin = it;
    }
    if (!origin) {
        origin = addCollection("Origin", true, true);
        --myCollectionCounter;  // not counted when naming new collections
        myTree->insertTopLevelItem(0, myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(origin)));
        myItemIndexValid = false;
    }
    // OX, else OX.org, OX.org.org...: the first one along X (its position and length do not matter).
    QString name = QString("O") + QChar('X' + index);
    for (;;) {
        Part* found = nullptr;
        for (int i = 0; i < origin->childCount() && !found; ++i)
            if (Part* p = partOf(origin->child(i)); p && p->name == name) found = p;
        if (!found) break;
        gp_Pnt start;
        gp_Vec v;
        if (found->shape.ShapeType() == TopAbs_EDGE && edgeVector(found->shape, start, v) && v.Magnitude() > 1e-12 &&
            gp_Dir(v).IsEqual(wanted, 1e-9))
            return found;
        name += ".org";
    }
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Vector;
    part->name = name;
    const double b = prim::baseSize();
    part->params = {index == 0 ? b : 0, index == 1 ? b : 0, index == 2 ? b : 0};
    Quantity_Color::ColorFromHex(index == 0 ? "#ff0000" : index == 1 ? "#00ff00" : "#0000ff", part->color);
    part->selectable = false;  // like the origin's own
    part->setShape(part->buildShape());
    Part* raw = part.get();
    insertPart(std::move(part), origin);
    updateVisibility();
    setModified(true);
    return raw;
}

void MainWindow::clearGrabLines() {
    for (Handle(AIS_Shape)* line : {&myGrabRefLine, &myGrabTurnLine})
        if (!line->IsNull()) {
            myViewer->context()->Remove(*line, Standard_False);
            line->Nullify();
        }
}

/// Ends the mouse movement; the result is kept and the panel stays open with
/// the values, which can still be edited (Ctrl+Z undoes the whole operation).
void MainWindow::endGrab() {
    DLOG_SLOW("MainWindow::endGrab");
    if (!myGrabbing) return;
    myGrabbing = false;
    myMouseModeDone = true;  // not again before OK & Continue
    clearGrabLines();
    myViewer->context()->UpdateCurrentViewer();
    statusBar()->clearMessage();
    scheduleKeyHints();
}

/// Ray going through a pixel of the view (physical pixels).
bool MainWindow::cursorRay(const QPoint& pixel, gp_Pnt& origin, gp_Dir& direction) const {
    DLOG_SLOW("MainWindow::cursorRay");
    Standard_Real x, y, z, vx, vy, vz;
    myViewer->view()->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, vx, vy, vz);
    const gp_Vec v(vx, vy, vz);
    if (v.Magnitude() < 1e-12) return false;
    origin.SetCoord(x, y, z);
    direction = gp_Dir(v);
    return true;
}

/// Position under the cursor: on the plane facing the camera through the
/// selection's center (free move), or along the constraint axis (closest
/// point between the axis and the cursor ray). Relative to the center.
bool MainWindow::grabPosition(const QPoint& pixel, gp_Vec& position, bool free) const {
    DLOG_SLOW("MainWindow::grabPosition");
    gp_Pnt o;
    gp_Dir d;
    if (!cursorRay(pixel, o, d)) return false;
    const std::optional<gp_Vec> line = free ? std::nullopt : grabConstraint();
    if (!line) {
        const gp_Dir n = myViewer->view()->Camera()->Direction();
        const double denom = gp_Vec(d).Dot(gp_Vec(n));
        if (std::abs(denom) < 1e-12) return false;
        const double t = gp_Vec(o, myGrabCenter).Dot(gp_Vec(n)) / denom;
        position = gp_Vec(myGrabCenter, o.Translated(gp_Vec(d) * t));
        return true;
    }
    const gp_Vec u = *line;
    const gp_Vec v(d);
    const gp_Vec w0(o, myGrabCenter);
    const double b = u.Dot(v), c = v.Dot(v), dd = u.Dot(w0), e = v.Dot(w0);
    const double denom = c - b * b;  // u is a unit vector
    if (std::abs(denom) < 1e-9) return false;  // axis seen end-on
    position = u * ((b * e - c * dd) / denom);
    return true;
}

std::optional<gp_Vec> MainWindow::grabConstraint() const {
    if (myOpPanel && myOp == Op::CutPlane) return gp_Vec(myGrabNormal);  // (its shift: along its normal)
    if (!myOpPanel || (myOp != Op::Translation && myOp != Op::Extrusion)) return std::nullopt;
    const int tab = myOpPanel->currentTab();
    if (tab == 0 && myGrabAxis >= 0 && myGrabAxis <= 2) return gp_Vec(myGrabAxis == 0, myGrabAxis == 1, myGrabAxis == 2);
    if (tab == 0 && myGrabAxis == 3) return gp_Vec(myGrabNormal);  // N: along the first face's normal
    if (tab == 1) {
        gp_Pnt start;
        gp_Vec v;
        if (!myOpPanel->shape("vector").IsNull() && edgeVector(myOpPanel->shape("vector"), start, v) &&
            v.Magnitude() > 1e-12)
            return v.Normalized();
    }
    if (tab == 3 && myOp == Op::Extrusion) return gp_Vec(myGrabNormal);
    return std::nullopt;
}

/// The axis keys, adapted to the operation's tab (they never change the tab; the mouse
/// mode follows the tab too):
/// - translation / extrusion: Components: X / Y / Z keep the mouse on that axis, N on the normal
///   of the first face (again: free);
///   Vector: Origin/OX, OY, OZ in its field (the mouse sets the distance along it); Two points,
///   Normal: nothing;
/// - rotation: Axis: Origin/OX... in its field; Point + direction: the direction (1, 0, 0)...,
///   V: the viewing direction; revolution: the same (same tabs);
/// - scale: X, Y, Z: that factor only (again: all three); Along an axis: Origin/OX... in its
///   field; Factor: nothing.
bool MainWindow::axisKey(int key) {
    DLOG_SLOW("MainWindow::axisKey");
    OpPanel* p = myOpPanel;
    if (!p) return false;
    const int tab = p->currentTab();
    const int index = key == Qt::Key_X ? 0 : key == Qt::Key_Y ? 1 : key == Qt::Key_Z ? 2 : -1;
    auto origin = [this, p](const QString& field, int i) {
        Part* axis = originAxis(i);
        if (axis) p->setFieldShape(field, axis->shape, "Origin/" + axis->name);
    };
    switch (myOp) {
        case Op::Revolution:
        case Op::Rotation:
            if (tab == 0) {
                if (index < 0) return false;
                origin("axis", index);
            } else if (index >= 0 || key == Qt::Key_V) {
                const gp_Dir d = index >= 0 ? gp_Dir(index == 0, index == 1, index == 2)
                                            : myViewer->view()->Camera()->Direction().Reversed();
                p->setNumber("dirX", d.X());
                p->setNumber("dirY", d.Y());
                p->setNumber("dirZ", d.Z());
            } else {
                return false;
            }
            break;
        case Op::Translation:
        case Op::Extrusion:
            if (key == Qt::Key_N && tab == 0) {
                gp_Dir normal;
                bool found = false;
                for (const TopoDS_Shape& s : p->shapes("shapes")) {
                    gp_Pnt origin;
                    if (s.ShapeType() == TopAbs_FACE && build::faceNormal(s, nullptr, origin, normal, nullptr)) {
                        found = true;
                        break;
                    }
                }
                if (!found) return false;
                myGrabNormal = normal;
                myGrabAxis = myGrabAxis == 3 ? -1 : 3;
                break;
            }
            if (index < 0 || tab >= 2) return false;  // (Two points, Normal, Position, Along path: no axis)
            if (tab == 1) origin("vector", index);
            else myGrabAxis = myGrabAxis == index ? -1 : index;
            break;
        case Op::Scale:
            if (index < 0 || tab == 0) return false;  // (Factor: the same in every direction)
            if (tab == 2) origin("axis", index);
            else myGrabAxis = myGrabAxis == index ? -1 : index;
            break;
        default:
            return false;
    }
    myGrabHasAngle = false;  // another axis: the angle read again, the reference drawn again
    updateInputMarker();
    if (myGrabbing && myGrabStarted)
        updateGrab(cursorPixel(), QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier);
    else
        updateOp();
    tryStartMouseMode();
    return true;
}

/// Cursor position in the 3D view, in physical pixels.
QPoint MainWindow::cursorPixel() const {
    DLOG_SLOW("MainWindow::cursorPixel");
    const double r = myViewer->devicePixelRatioF();
    const QPoint local = myViewer->mapFromGlobal(QCursor::pos());
    return QPoint(int(local.x() * r), int(local.y() * r));
}

double MainWindow::snapStep() const {
    DLOG_SLOW("MainWindow::snapStep");
    constexpr int kSnapPixels = 15;
    const double raw = myViewer->view()->Convert(kSnapPixels);  // model units
    if (raw <= 0) return 1.0;
    const double power = std::pow(10.0, std::floor(std::log10(raw)));
    const double m = raw / power;
    return (m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10) * power;
}

/// New edge from a face, mouse mode (issue 225): the position of the iso-line through the cursor's point on the
/// first face (where the ray meets it; off the face: its surface).
void MainWindow::updateIsoGrab(const QPoint& pixel) {
    const auto faces = myOpPanel->shapes("faces");
    if (faces.empty() || faces.front().ShapeType() != TopAbs_FACE) return;
    const TopoDS_Face& face = TopoDS::Face(faces.front());
    const gp_Lin ray = myViewer->rayAt(pixel);
    gp_Pnt point;
    bool found = false;
    try {
        IntCurvesFace_ShapeIntersector hit;
        hit.Load(face, Precision::Confusion());
        hit.Perform(ray, -Precision::Infinite(), Precision::Infinite());
        double best = Precision::Infinite();
        for (int i = 1; hit.IsDone() && i <= hit.NbPnt(); ++i)
            if (hit.WParameter(i) < best) {
                best = hit.WParameter(i);
                point = hit.Pnt(i);
                found = true;
            }
        if (!found) {  // off the face: the nearest point of its surface to the ray
            GeomAPI_ExtremaCurveSurface near(new Geom_Line(ray), BRep_Tool::Surface(face));
            if (near.NbExtrema() > 0) {
                gp_Pnt onRay;
                near.NearestPoints(onRay, point);
                found = true;
            }
        }
    } catch (const Standard_Failure&) {
        return;
    }
    if (!found) return;
    double u = 0, v = 0;
    if (!build::faceParameters(face, point, u, v, nullptr)) return;
    myOpPanel->setNumber("position", std::clamp(myOpPanel->choice("iso") == 0 ? u : v, 0.0, 1.0));
    updateOp();
}

void MainWindow::updateGrab(const QPoint& pixel, bool snap) {
    DLOG_SLOW("MainWindow::updateGrab");
    if (myGrabIso) {
        updateIsoGrab(pixel);
        return;
    }
    if (myGrabScale) {
        updateScaleGrab(pixel, snap);
        return;
    }
    if (myGrabRotation) {
        updateRotateGrab(pixel, snap);
        return;
    }
    (void)snap;
    // From the center of what moves to the point aimed at: snapped (Ctrl: a vertex,
    // Shift: an edge, Ctrl + Shift: a face; what moves is ignored), or the point
    // under the cursor (on the plane facing the camera, or on the axis).
    const Qt::KeyboardModifiers keys = QGuiApplication::queryKeyboardModifiers();
    const bool ctrl = keys & Qt::ControlModifier, shift = keys & Qt::ShiftModifier;
    gp_Vec delta;
    bool snapped = false;
    if (ctrl || shift) {
        std::vector<const AIS_InteractiveObject*> moving;
        for (const auto& [part, start] : myTransformed)
            if (!part->ais.IsNull()) moving.push_back(part->ais.get());
        myViewer->setProbeExcluded(moving);
        gp_Pnt target;
        snapped = myViewer->snapAt(pixel, gSnapPixels * myViewer->devicePixelRatioF(), target,
                                   ctrl && shift ? TopAbs_FACE : ctrl ? TopAbs_VERTEX : TopAbs_EDGE);
        myViewer->setProbeExcluded({});
        const QJsonObject ref = snapped ? snapRef(myViewer) : QJsonObject();
        mySnapRefs = ref.isEmpty() ? QJsonArray() : QJsonArray{ref};
        if (snapped) {
            delta = gp_Vec(myGrabCenter, target);
            if (const auto u = grabConstraint()) delta = *u * delta.Dot(*u);  // projected on the line
        }
    } else {
        mySnapRefs = QJsonArray();  // the free cursor
    }
    const int tab = myOpPanel->currentTab();
    if (tab == 2) return;  // Two points: clicked, not moved
    if (tab == 1 && !grabConstraint()) return;  // Vector: its edge first
    if (!snapped && !grabPosition(pixel, delta)) return;
    if (myOp == Op::CutPlane) {
        myOpPanel->setNumber("shift", delta.Dot(gp_Vec(myGrabNormal)));
        updateOp();
        return;
    }
    if (tab == 3 && myGrabExtrude) {  // along the normal: the "Normal" tab
        myOpPanel->setNumber("normalDistance", delta.Dot(gp_Vec(myGrabNormal)));
        updateOp();
        return;
    }
    if (tab == 1) {  // along the vector's edge
        myOpPanel->setNumber("distance", delta.Dot(*grabConstraint()));
        updateOp();
        return;
    }
    myOpPanel->setNumber("dx", delta.X());
    myOpPanel->setNumber("dy", delta.Y());
    myOpPanel->setNumber("dz", delta.Z());
    updateOp();
}

bool MainWindow::handleGrabEvent(QObject* watched, QEvent* event) {
    DLOG_SLOW("MainWindow::handleGrabEvent");
    if (!myOpPanel) {
        myGrabbing = false;
        clearGrabLines();
        return false;
    }
    // Typing in a field of the panel: the keys are the field's (a value typed stops the mode).
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        auto* line = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        if (line && !line->isReadOnly()) return false;
    }
    if (event->type() == QEvent::KeyRelease && (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Control ||
                                                static_cast<QKeyEvent*>(event)->key() == Qt::Key_Shift)) {
        QTimer::singleShot(0, this, [this] {  // (the keys read once released)
            if (myGrabbing && myGrabStarted) updateGrab(cursorPixel(), false);
        });
        return true;
    }
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        switch (key->key()) {
            case Qt::Key_X:
            case Qt::Key_Y:
            case Qt::Key_Z:
            case Qt::Key_V:
            case Qt::Key_N:
                return axisKey(key->key());
            case Qt::Key_B:  // E: Both sides on / off
                if (!myGrabExtrude) return false;
                myOpPanel->setOption("bothSides", !myOpPanel->option("bothSides"));
                if (myGrabStarted) updateGrab(cursorPixel(), key->modifiers() & Qt::ControlModifier);
                return true;
            case Qt::Key_Control:  // snapping on, at once (R: 5 degrees)
            case Qt::Key_Shift: {
                const bool ctrl = key->key() == Qt::Key_Control;
                QTimer::singleShot(0, this, [this, ctrl] {
                    if (myGrabbing && myGrabStarted) updateGrab(cursorPixel(), ctrl);
                });
                return true;
            }
            case Qt::Key_Return:
            case Qt::Key_Enter:
                endGrab();
                return true;
            case Qt::Key_Escape:  // leaves the mouse mode: the values back to the start, the panel stays open
                endGrab();
                myOpPanel->applyValues(myGrabStartValues);
                updateOp();
                return true;
            default:
                return false;
        }
    }
    // Mouse: only in the 3D view (the rest of the window keeps working).
    if (watched != myViewer) return false;
    switch (event->type()) {
        case QEvent::MouseMove: {
            auto* m = static_cast<QMouseEvent*>(event);
            if ((m->buttons() & Qt::MiddleButton) || ((m->buttons() & Qt::RightButton) && myGrabViewTurn))
                return false;  // the view pans / turns meanwhile
            const double r = myViewer->devicePixelRatioF();
            const QPoint pixel(int(m->position().x() * r), int(m->position().y() * r));
            if (!myGrabStarted) {  // the start of the movement: where the cursor enters / first moves
                myGrabStarted = true;
                myGrabStartPixel = pixel;
                if (myGrabScale) {
                    const QPoint c = myViewer->pixelOf(myGrabCenter);
                    myGrabScaleBase = std::max(8.0, std::hypot(pixel.x() - c.x(), pixel.y() - c.y()));
                }
            }
            updateGrab(pixel, m->modifiers() & Qt::ControlModifier);
            return true;
        }
        case QEvent::MouseButtonPress: {
            auto* m = static_cast<QMouseEvent*>(event);
            // A pan (middle) or a rotation of the view (right drag; a right click does nothing), as
            // usual; the movement goes on after it.
            const bool turns = m->button() == Qt::RightButton &&
                               (myViewer->leftDragSelects() || (m->modifiers() & Qt::ControlModifier));
            if (m->button() == Qt::MiddleButton || turns) {
                myGrabViewTurn = turns;
                myGrabPanAnchor = grabAnchor();
                return false;
            }
            // A click validates, with Shift too (Shift snaps to edges while moving: no selection
            // then, issue 121).
            if (m->button() == Qt::LeftButton) endGrab();
            return true;  // (a right click does nothing: Esc cancels)
        }
        case QEvent::Wheel: {
            // The view zooms as usual (below); the movement goes on in the new view.
            const std::optional<gp_Pnt> start = grabAnchor();
            QTimer::singleShot(0, this, [this, start] { reanchorGrab(start); });
            return false;
        }
        case QEvent::MouseButtonRelease:
            if (myGrabPassClick && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
                QTimer::singleShot(0, this, [this] { myGrabPassClick = false; });  // (after the click's selection)
                return false;
            }
            if (static_cast<QMouseEvent*>(event)->button() == Qt::MiddleButton ||
                (static_cast<QMouseEvent*>(event)->button() == Qt::RightButton && myGrabViewTurn)) {
                myGrabViewTurn = false;
                const std::optional<gp_Pnt> start = myGrabPanAnchor;
                QTimer::singleShot(0, this, [this, start] { reanchorGrab(start); });
                return false;
            }
            return true;
        case QEvent::MouseButtonDblClick:
            return true;
        default:
            return false;
    }
}

/// The movement's start as a 3D point (its pixel changes when the view zooms or
/// pans during the movement); none for a rotation.
std::optional<gp_Pnt> MainWindow::grabAnchor() {
    DLOG_SLOW("MainWindow::grabAnchor");
    if (myGrabRotation) return std::nullopt;
    gp_Vec v;
    std::optional<gp_Pnt> start;
    if (grabPosition(myGrabStartPixel, v, true)) start = myGrabCenter.Translated(v);  // (on the plane facing the camera)
    return start;
}

/// After a zoom or a pan: the movement goes on from the same start (a rotation:
/// from the cursor's new angle).
void MainWindow::reanchorGrab(const std::optional<gp_Pnt>& start) {
    DLOG_SLOW("MainWindow::reanchorGrab");
    if (!myGrabbing) return;
    if (myGrabRotation) {  // read again from the cursor (the angle is the cursor's own)
        updateGrab(cursorPixel(), QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier);
        return;
    }
    if (myGrabScale) {  // the same factor at the cursor's new distance
        const QPoint c = myViewer->pixelOf(myGrabCenter), at = cursorPixel();
        if (myGrabScaleFactor > 1e-6)
            myGrabScaleBase = std::max(1.0, std::hypot(at.x() - c.x(), at.y() - c.y()) / myGrabScaleFactor);
        return;
    }
    if (start) myGrabStartPixel = myViewer->pixelOf(*start);
    updateGrab(cursorPixel(), QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier);
}

/// Applies a new color (the geometry is unchanged).
void MainWindow::recolor(Part* part) {
    DLOG_SLOW("MainWindow::recolor");
    refreshGeometry(part, [] {});  // the overlays follow the colors too
    updateVisibility();
    setModified(true);
}

/// Origin and base vectors, created in every new study (as Salome GEOM does),
/// in their own "Origin" collection.
void MainWindow::createBaseObjects() {
    DLOG_SLOW("MainWindow::createBaseObjects");
    // Visible but not selectable: a reference that clicks should not pick by accident.
    QTreeWidgetItem* coll = addCollection("Origin", true, true);
    --myCollectionCounter;  // not counted when naming new collections
    auto make = [&](PrimKind kind, const QString& name, std::array<double, 3> params,
                    const char* hexColor) {
        auto part = std::make_unique<Part>();
        part->kind = kind;
        part->name = name;
        part->params = params;
        Quantity_Color::ColorFromHex(hexColor, part->color);
        part->selectable = false;
        part->locked = true;  // a reference: not changed by accident (issue 158)
        part->setShape(part->buildShape());
        insertPart(std::move(part), coll);
    };
    make(PrimKind::Point, "O", {0, 0, 0}, "#77767b");
    const double b = prim::baseSize();
    make(PrimKind::Vector, "OX", {b, 0, 0}, "#ff0000");
    make(PrimKind::Vector, "OY", {0, b, 0}, "#00ff00");
    make(PrimKind::Vector, "OZ", {0, 0, b}, "#0000ff");
    // The three base planes, 1 x 1 centered on O, hidden (shown with H), in wireframe.
    const std::tuple<const char*, gp_Dir> planes[] = {
        {"OXY", gp::DZ()}, {"OYZ", gp::DX()}, {"OZX", gp::DY()}};
    for (const auto& [name, normal] : planes) {
        auto part = std::make_unique<Part>();
        part->kind = PrimKind::Face;
        part->name = name;
        part->color = defaultColor(PrimKind::Face);
        part->display = kShowEdges;
        part->visible = false;
        part->selectable = false;
        part->locked = true;
        part->inputs = QStringList{"base plane"};
        part->setShape(BRepBuilderAPI_MakeFace(gp_Pln(gp::Origin(), normal), -b / 2, b / 2, -b / 2, b / 2).Shape());
        insertPart(std::move(part), coll);
    }
    updateVisibility();
}

/// H: hides the selected objects, or shows them if they are all hidden.
/// Shown again after being hidden: with all its faces (hidden faces reset).
void MainWindow::setPartVisible(Part* p, bool visible) {
    DLOG_SLOW("MainWindow::setPartVisible");
    // In the active view (each view has its own look).
    Part::ViewLook look = p->lookIn(activeViewId());
    if (visible && !look.visible && p->hasHiddenSubShapes())
        refreshGeometry(p, [p] { p->hiddenFaces.clear(); p->hiddenSolids.clear(); });
    look.visible = visible;
    p->setLookIn(activeViewId(), look, viewIds());
}

/// Hides the selected sub-faces (display only); false if none is selected.
bool MainWindow::hideSelectedFaces() {
    DLOG_SLOW("MainWindow::hideSelectedFaces");
    std::map<Part*, std::pair<std::set<int>, std::set<int>>> byPart;  // faces, solids
    for (const SubShape& s : selectedSubShapes()) {
        if (!s.part) continue;
        const TopAbs_ShapeEnum type = s.shape.ShapeType();
        if (type != TopAbs_FACE && type != TopAbs_SOLID) continue;
        if (const int index = subShapeMap(s.part, type).FindIndex(s.shape))
            (type == TopAbs_FACE ? byPart[s.part].first : byPart[s.part].second).insert(index);
    }
    if (byPart.empty()) return false;
    // Like objects: all of them already hidden (kept selected) = shown again.
    bool allHidden = true;
    for (const auto& [part, indices] : byPart) {
        for (int f : indices.first)
            if (!part->hiddenFaces.count(f)) allHidden = false;
        for (int s : indices.second)
            if (!part->hiddenSolids.count(s)) allHidden = false;
    }
    keepSubShapes(selectedSubShapes());  // hidden, they stay selected
    myViewer->context()->ClearSelected(Standard_False);
    for (auto& [part, indices] : byPart) {
        Part* p = part;
        const auto more = indices;
        refreshGeometry(p, [p, more, allHidden] {
            if (allHidden) {
                for (int f : more.first) p->hiddenFaces.erase(f);
                for (int s : more.second) p->hiddenSolids.erase(s);
            } else {
                p->hiddenFaces.insert(more.first.begin(), more.first.end());
                p->hiddenSolids.insert(more.second.begin(), more.second.end());
            }
        });
    }
    updateVisibility();  // the ones still shown are selected in the view again
    setModified(true);
    return true;
}

/// The hidden faces of the selected objects are shown again.
void MainWindow::showAllFaces() {
    DLOG_SLOW("MainWindow::showAllFaces");
    bool any = false;
    for (Part* p : selectedObjects()) {
        if (!p->hasHiddenSubShapes()) continue;
        refreshGeometry(p, [p] { p->hiddenFaces.clear(); p->hiddenSolids.clear(); });
        any = true;
    }
    if (!any) return;
    updateVisibility();
    setModified(true);
}

void MainWindow::toggleSelectionVisibility() {
    DLOG_SLOW("MainWindow::toggleSelectionVisibility");
    if (hideSelectedFaces()) return;  // H on sub-faces: hides them
    const auto parts = selectedObjects();  // a folder: what it holds
    if (parts.empty()) return;
    const bool anyVisible =
        std::any_of(parts.begin(), parts.end(), [this](const Part* p) { return p->lookIn(activeViewId()).visible; });
    for (Part* p : parts) setPartVisible(p, !anyVisible);
    updateVisibility();
    onTreeSelectionChanged();  // shown objects get their selection highlight back
    setModified(true);
}

/// Shift+H: the selected objects (a selected collection: all its objects) are
/// shown, every other object is hidden; collections are shown if they hold a
/// shown object.
void MainWindow::showOnlySelection() {
    DLOG_SLOW("MainWindow::showOnlySelection");
    const auto shown = selectedObjects();
    if (shown.empty()) return;
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        setPartVisible(p, std::find(shown.begin(), shown.end(), p) != shown.end());
    }
    updateVisibility();
    onTreeSelectionChanged();  // shown objects get their selection highlight
    setModified(true);
}

/// Highlight (issue 194): the selected tree items (objects, folders, not their content) framed, or no longer.
void MainWindow::setSelectionHighlighted(bool on) {
    for (QTreeWidgetItem* it : myTree->selectedItems()) {
        const QString color = on ? gTheme.channels[myActiveChannel].name() : QString();  // (issue 218)
        if (Part* p = partOf(it)) p->highlight = color;
        else if (isCollection(it) && !isLabel(it)) it->setData(kColName, kRoleHighlighted, on ? QVariant(color) : QVariant());
    }
    updateRemakeStyles();
    myTree->viewport()->update();
    setModified(true);
}

/// The orientation cube in the 3D views (preferences: shown, size in pixels).
void MainWindow::applyViewCube() {
    if (myViews.empty()) return;
    const auto s = openSettings();
    myViews.front()->setViewCube(s->value("view/viewCube", true).toBool(), s->value("view/viewCubeSize", 90).toInt());
}

/// The defaults (issue 220, the user's settings): every preference not set yet takes them (a new installation, or a
/// preference added since). Folders and the window's size stay the system's; the docks and toolbars' layout too
/// once one is saved. Keyboard shortcuts: kDefaultKeys (the registry's defaults).
void MainWindow::applyDefaultSettings() {
    static const std::vector<std::pair<const char*, QVariant>> defaults = {
        {"agent/enabled", true},
        {"agent/port", 8765},
        {"export/archiveEach", true},
        {"export/archiveName", "cadeos-export"},
        {"export/ascii", true},
        {"export/compression", 0},
        {"export/format", "STL"},
        {"export/lastSuffix", "brep"},
        {"export/meshSettings", "{\"level\":4,\"mesher\":\"OpenCascade\"}"},
        {"export/separator", "_"},
        {"export/units", 0},
        {"image/background", 1},
        {"image/lastSuffix", "png"},
        {"image/trihedron", false},
        {"labels/style", "{\"bold\":true,\"color\":\"#1e5aa8\",\"italic\":false,\"size\":10}"},
        {"mesh/triangleEdges", true},
        {"operations/copy", true},
        {"toolbar/labelFontSize", 7},
        {"toolbar/labelPosition", 1},
        {"view/antialiasing", true},
        {"view/centerMode", 1},
        {"view/hoverHighlight", false},
        {"view/iconSize", 24},
        {"view/isoLines", 1},
        {"view/pointSize", 5},
        {"view/precisionLevel", 4},
        {"view/previewLimit", 100},
        {"view/rotationStyle", "gravity"},
        {"view/rotationZone", 0.4},
        {"view/rotationZoneSquare", false},
        {"view/showRotationCenter", false},
        {"view/showRotationZone", true},
        {"view/snapPixels", 20},
    };
    const auto s = openSettings();
    for (const auto& [key, value] : defaults)
        if (!s->contains(key)) s->setValue(key, value);
    // The docks and toolbars (the user's layout; Journal and Cameras already placed in it).
    if (!s->contains("window/state")) {
        static const char* state =
        "000000ff00000003fd00000002000000000000011800000368fc0200000001fc0000008700000368000001490100001dfa000000000100"
        "000005fb0000001a004f007000650072006100740069006f006e0044006f0063006b0100000000ffffffff0000011800fffffffb000000"
        "100049006e0066006f0044006f0063006b0100000000ffffffff0000011800fffffffb0000001c0050006100720061006d006500740065"
        "007200730044006f0063006b0100000000ffffffff000000c800fffffffb00000016004a006f00750072006e0061006c0044006f006300"
        "6b0100000000ffffffff0000011800fffffffb0000001600430061006d00650072006100730044006f0063006b0100000000ffffffff00"
        "00007800ffffff000000010000013700000368fc0200000001fb00000012005300630065006e00650044006f0063006b01000000870000"
        "03680000007a00ffffff000005250000036800000004000000040000000800000008fc0000000200000002000000060000001600460069"
        "006c00650054006f006f006c0062006100720100000000ffffffff00000000000000000000001600560069006500770054006f006f006c"
        "00620061007201000000f9ffffffff00000000000000000000001c0044006900730070006c006100790054006f006f006c006200610072"
        "0100000130ffffffff00000000000000000000002000530065006c0065006300740069006f006e0054006f006f006c0062006100720100"
        "00037bffffffff00000000000000000000001c004d0065006100730075007200650054006f006f006c00620061007201000005b5ffffff"
        "ff000000000000000000000016004d0065007300680054006f006f006c00620061007201000006db000001200000000000000000000000"
        "020000000900000014004e006500770054006f006f006c0062006100720100000000ffffffff0000000000000000000000220050007200"
        "69006d0069007400690076006500730054006f006f006c006200610072010000023affffffff0000000000000000000000220053006b00"
        "65007400630068004d0065006e00750054006f006f006c00620061007201000002dcffffffff00000000000000000000001e0047006500"
        "6e006500720061007400650054006f006f006c0062006100720100000322ffffffff000000000000000000000020005400720061006e00"
        "730066006f0072006d0054006f006f006c00620061007201000003e6ffffffff00000000000000000000001c0042006f006f006c006500"
        "61006e0054006f006f006c00620061007201000004acffffffff00000000000000000000001a004d006f00640069006600790054006f00"
        "6f006c0062006100720100000532ffffffff0000000000000000000000220050006100720061006d006500740072006900630054006f00"
        "6f006c0062006100720100000704ffffffff00000000000000000000001a0053006b00650074006300680054006f006f006c0062006100"
        "720000000000ffffffff0000000000000000";
        s->setValue("window/state", QByteArray::fromHex(state));
        s->setValue("window/journalPlaced", true);
        s->setValue("window/camerasPlaced", true);
    }
}

/// Points made on the fly (G in a field waiting for points, issues 226, 227): the point under the cursor (Ctrl a
/// vertex, Shift an edge, else a face or the plane facing the camera), each click a point in the field.
void MainWindow::setPointPick(bool on) {
    myPointPick = on && myOpPanel;
    if (!myPointPick) showPickPreview(std::nullopt);
    for (Viewer* v : myViews) v->setPointProbe(myPointPick && v == myViewer, gSnapPixels);
    scheduleKeyHints();
}

/// Points made on the fly: the point the next click would make (preview color), and the side from the active
/// field's last point to it (an edge or a polyline being drawn); none: removed.
void MainWindow::showPickPreview(const std::optional<gp_Pnt>& at) {
    const auto& ctx = myViewer->context();
    if (!myPickPreview.IsNull()) ctx->Remove(myPickPreview, Standard_False);
    myPickPreview.Nullify();
    if (at && myOpPanel) {
        TopoDS_Compound marks;
        BRep_Builder b;
        b.MakeCompound(marks);
        b.Add(marks, BRepBuilderAPI_MakeVertex(*at).Shape());
        std::vector<TopoDS_Shape> points;  // (the active field's content)
        for (const auto& [shape, name] : myOpPanel->activeContent()) points.push_back(shape);
        if (!points.empty() && !myOpPanel->activeIsSingle()) {
            const gp_Pnt last = pointOf(points.back());
            if (last.Distance(*at) > Precision::Confusion()) b.Add(marks, BRepBuilderAPI_MakeEdge(last, *at).Shape());
        }
        myPickPreview = new AIS_Shape(marks);
        myPickPreview->SetColor(previewColor());
        myPickPreview->SetWidth(gEdgeWidth + 1);
        myPickPreview->Attributes()->SetPointAspect(pointAspect(previewColor()));
        ctx->Display(myPickPreview, AIS_WireFrame, -1, Standard_False);  // (never selectable)
        ctx->SetZLayer(myPickPreview, Graphic3d_ZLayerId_Topmost);
        myViewer->showOnlyHere(myPickPreview);
    }
    ctx->UpdateCurrentViewer();
}

/// A point made on the fly: a ghost (out of the tree's sight), what the operation's result is made from.
Part* MainWindow::createGhostPoint(const gp_Pnt& at) {
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Point;
    part->name = "Point";
    part->color = defaultColor(PrimKind::Point);
    part->base = {at.X(), at.Y(), at.Z()};
    part->setShape(part->buildShape());
    // Its parent: what it is snapped to (like New point's); its recipe: New point on it (it follows it on Update).
    if (const QJsonObject ref = snapRef(myViewer); !ref.isEmpty() && ref["uid"].toInteger() != 0) {
        part->parents = {ref["uid"].toInteger()};
        const QJsonArray values{QJsonObject{{"name", "x"}, {"value", at.X()}}, QJsonObject{{"name", "y"}, {"value", at.Y()}},
                                QJsonObject{{"name", "z"}, {"value", at.Z()}}};
        QJsonObject remake{{"op", "New point"}, {"tab", 0}, {"inputs", QJsonObject()}, {"values", values}};
        if (const QJsonObject snap = snapRecipe(ref, at); !snap.isEmpty()) remake["snap"] = snap;
        part->remake = remake;
    }
    QTreeWidgetItem* item = insertPart(std::move(part), nullptr);
    Part* p = partOf(item);
    if (p) makeGhost(p);
    updateVisibility();
    return p;
}

/// Hide all (issue 191): every object hidden in the active view.
/// A row of buttons: their text while the row has room for all of it, else their icon only (the text then their
/// tooltip). Their text never keeps the row wide. Returns the fitting (called again if a text changes).
namespace {
std::function<void()> iconsWhenNarrow(QWidget* row, const std::vector<QPushButton*>& buttons) {
    struct Narrow : QObject {
        std::function<void()> fit;
        bool eventFilter(QObject*, QEvent* e) override {
            if (e->type() == QEvent::Resize) fit();
            return false;
        }
    };
    for (QPushButton* b : buttons) {
        b->setProperty("fullText", b->text());
        b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);  // only their icon's width is a minimum
        b->setMinimumWidth(30);
    }
    auto fit = [row, buttons] {
        int needed = 0;
        for (QPushButton* b : buttons) {
            QPushButton probe(b->icon(), b->property("fullText").toString());
            needed += probe.sizeHint().width() + 6;
        }
        const bool iconsOnly = row->width() < needed;
        for (QPushButton* b : buttons) {
            const QString full = b->property("fullText").toString();
            b->setText(iconsOnly ? QString() : full);
            b->setToolTip(iconsOnly ? full : QString());
        }
    };
    auto* narrow = new Narrow;
    narrow->setParent(row);
    narrow->fit = fit;
    row->installEventFilter(narrow);
    return fit;
}
}  // namespace

void MainWindow::hideAll() {
    DLOG_SLOW("MainWindow::hideAll");
    for (QTreeWidgetItem* it : partItems())
        if (Part* p = partOf(it)) setPartVisible(p, false);
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Context menu Show / Hide / Activate / Deactivate: on the selected objects and
/// collections (setVisible: visibility; setSelectable: the check mark).
void MainWindow::setSelectionFlags(bool setVisible, bool visible, bool setSelectable, bool selectable) {
    DLOG_SLOW("MainWindow::setSelectionFlags");
    for (Part* p : selectedObjects()) {  // a folder: what it holds
        if (setVisible) setPartVisible(p, visible);
        if (setSelectable) p->selectable = selectable;
    }
    updateVisibility();
    resyncSelection();
    onTreeSelectionChanged();
    setModified(true);
}

/// Look at face (view bar): the view turns about its rotation center to face the selected face (the normal at
/// its parametric center, its orientation counted), from the side of it the view is on; no pan, no zoom.
void MainWindow::lookAtSelectedFace(Viewer* view) {
    DLOG_SLOW("MainWindow::lookAtSelectedFace");
    if (myLookAtView == view) {  // the button down: up again
        setLookAtPicking(view, false);
        return;
    }
    TopoDS_Face face;
    for (const SubShape& s : selectedSubShapes())
        if (s.shape.ShapeType() == TopAbs_FACE) {
            face = TopoDS::Face(s.shape);
            break;
        }
    if (face.IsNull())
        for (Part* p : selectedObjects())
            if (!p->shape.IsNull() && p->shape.ShapeType() == TopAbs_FACE) {
                face = TopoDS::Face(p->shape);
                break;
            }
    if (face.IsNull()) {  // nothing selected: faces clicked in the view, until the button again or Esc
        setLookAtPicking(view, true);
        return;
    }
    if (myLookAtActs.count(view)) myLookAtActs[view]->setChecked(false);
    if (!lookAtFace(view, face)) showError("Look at face: this face has no normal at its center.");
}

/// The view turned to face the face (its normal at its UV center).
bool MainWindow::lookAtFace(Viewer* view, const TopoDS_Face& face) {
    try {
        BRepAdaptor_Surface surface(face);
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        BRepLProp_SLProps props(surface, (u0 + u1) / 2, (v0 + v1) / 2, 1, 1e-9);
        if (!props.IsNormalDefined()) return false;
        gp_Dir normal = props.Normal();
        if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
        view->lookAtNearSide(normal);  // (from the side the view is on)
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

void MainWindow::setLookAtPicking(Viewer* view, bool on) {
    DLOG_SLOW("MainWindow::setLookAtPicking");
    if (myLookAtView && myLookAtActs.count(myLookAtView)) myLookAtActs[myLookAtView]->setChecked(false);
    if (myLookAtView) myLookAtView->unsetCursor();
    myLookAtView = on ? view : nullptr;
    myLookAtPress = QPoint(-1, -1);
    if (!on) {
        statusBar()->clearMessage();
        return;
    }
    if (myLookAtActs.count(view)) myLookAtActs[view]->setChecked(true);
    view->setCursor(Qt::CrossCursor);
    statusBar()->showMessage("Look at face: click a face (the button again or Esc: cancel).");
}

/// The front face under a pixel (physical pixels) among the objects shown in the view (null: none).
TopoDS_Face MainWindow::faceUnder(Viewer* view, const QPoint& pixel) const {
    DLOG_SLOW("MainWindow::faceUnder");
    Standard_Real x, y, z, vx, vy, vz;
    view->view()->ConvertWithProj(pixel.x(), pixel.y(), x, y, z, vx, vy, vz);
    const gp_Vec v(vx, vy, vz);
    if (v.Magnitude() < 1e-12) return {};
    const gp_Lin ray(gp_Pnt(x, y, z), gp_Dir(v));
    const auto& ctx = view->context();
    TopoDS_Face best;
    double nearest = Precision::Infinite();
    for (const auto& up : myParts) {
        const Part* p = up.get();
        if (p->ais.IsNull() || !ctx->IsDisplayed(p->ais) || !p->lookIn(view->id()).visible) continue;
        if (!TopExp_Explorer(p->shape, TopAbs_FACE).More()) continue;
        try {
            IntCurvesFace_ShapeIntersector hits;
            hits.Load(p->displayShape(), Precision::Confusion());
            hits.Perform(ray, -Precision::Infinite(), Precision::Infinite());
            for (int i = 1; hits.IsDone() && i <= hits.NbPnt(); ++i)
                if (hits.WParameter(i) < nearest) {
                    nearest = hits.WParameter(i);
                    best = hits.Face(i);
                }
        } catch (const Standard_Failure&) {
        }
    }
    return best;
}

/// Look at face's own clicks (true: the event is taken): a left click (no drag) on a face turns the view.
bool MainWindow::lookAtPickEvent(QEvent* event) {
    if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        setLookAtPicking(nullptr, false);
        return true;
    }
    if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonRelease) return false;
    auto* m = static_cast<QMouseEvent*>(event);
    if (m->button() != Qt::LeftButton) return false;
    const double r = myLookAtView->devicePixelRatioF();
    const QPoint pixel(int(m->position().x() * r), int(m->position().y() * r));
    if (event->type() == QEvent::MouseButtonPress) {
        myLookAtPress = pixel;
        return true;
    }
    const bool click = myLookAtPress.x() >= 0 && (pixel - myLookAtPress).manhattanLength() <= 6 * r;
    myLookAtPress = QPoint(-1, -1);
    if (!click) return true;
    const TopoDS_Face face = faceUnder(myLookAtView, pixel);
    if (face.IsNull()) {  // missed: still down
        statusBar()->showMessage("Look at face: no face there (the button again or Esc: cancel).");
        return true;
    }
    Viewer* view = myLookAtView;
    setLookAtPicking(view, false);  // one face: the button up again
    if (!lookAtFace(view, face)) showError("Look at face: this face has no normal at its center.");
    return true;
}

/// Lock / Unlock (issue 148): the selected objects, a folder's content too.
void MainWindow::setSelectionLocked(bool locked) {
    DLOG_SLOW("MainWindow::setSelectionLocked");
    for (Part* p : selectedObjects()) p->locked = locked;
    updateVisibility();
    setModified(true);
}

/// The content of a collection goes next to it (same level, same place); the
/// collection is removed.
void MainWindow::ungroupCollection(QTreeWidgetItem* collection) {
    DLOG_SLOW("MainWindow::ungroupCollection");
    finishOperation();
    QTreeWidgetItem* parent = collection->parent();
    int index = parent ? parent->indexOfChild(collection) : myTree->indexOfTopLevelItem(collection);
    {
        QSignalBlocker block(myTree);
        while (collection->childCount() > 0) {
            QTreeWidgetItem* child = collection->takeChild(0);
            if (parent) parent->insertChild(++index, child);
            else myTree->insertTopLevelItem(++index, child);
        }
    }
    removeCollectionItem(collection);
    updateVisibility();
    setModified(true);
}

/// C: deactivates the selected objects and collections (not selectable in the
/// 3D view), or activates them if they are all inactive.
void MainWindow::toggleSelectionSelectable() {
    DLOG_SLOW("MainWindow::toggleSelectionSelectable");
    const auto parts = selectedObjects();  // a folder: what it holds
    if (parts.empty()) return;
    const bool anyActive = std::any_of(parts.begin(), parts.end(), [](const Part* p) { return p->selectable; });
    for (Part* p : parts) p->selectable = !anyActive;
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Shift+C: the selected objects (a selected collection: all its objects) stay
/// selectable, every other object is deactivated; collections are active if
/// they hold an active object.
void MainWindow::selectableOnlySelection() {
    DLOG_SLOW("MainWindow::selectableOnlySelection");
    const auto active = selectedObjects();
    if (active.empty()) return;
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        p->selectable = std::find(active.begin(), active.end(), p) != active.end();
    }
    updateVisibility();
    resyncSelection();
    setModified(true);
}

/// Displays each object according to its visibility and display mode, and
/// updates the eyes in the tree.
void MainWindow::updateVisibility() {
    DLOG_SLOW("MainWindow::updateVisibility");
    syncCarrierConnections();  // (a carrier redrawn takes view 1's look: the active view's connections again)
    const auto& ctx = myViewer->context();
    const std::vector<SubShape> selectedSubs = selectedSubShapes();  // before anything is erased
    QSignalBlocker block(myTree);
    // Eyes and check marks: black (itself and every collection above it),
    // dark gray (itself, but a collection above it is not), light gray (not itself).
    auto state = [](bool own, bool above) {
        return !own ? icons::EyeState::Hidden
                    : above ? icons::EyeState::Visible : icons::EyeState::HiddenByParent;
    };
    for (QTreeWidgetItem* c : collectionItems()) {  // a folder: its icons sum up what it holds (no state of its own)
        setIconIfNew(c, kColName, icons::folder());
        if (isLabel(c)) {
            for (int column : {kColEye, kColSel, kColLock, kColMesh}) setIconIfNew(c, column, QIcon());
            continue;
        }
        const FolderStates f = folderStates(c);
        setIconIfNew(c, kColEye, icons::eye(f.eye));
        setIconIfNew(c, kColSel, icons::check(f.selectable));
        setIconIfNew(c, kColLock, icons::lock(f.locked));
        setIconIfNew(c, kColMesh, QIcon());
    }
    for (QTreeWidgetItem* it : partItems()) {
        Part* p = partOf(it);
        // Shown if the object itself and its collection are visible (the eye:
        // in the active view; each view has its own look).
        // Shown in a view: itself and every folder above it, in that view.
        auto shownIn = [&](int view) {
            // (a ghost: only while Show ghosts is down, issue 240)
            return p != mySketchEdited && !hiddenForOp(p, view) && !(blindForOp(p, view) && !myBlindPickable) &&
                   p->lookIn(view).visible && ancestorsVisibleIn(it, view) &&
                   (!p->ghost || (myGhostsButton && myGhostsButton->isChecked()));
        };
        const bool parentVisible = ancestorsVisibleIn(it, activeViewId());
        const bool visibleHere = p->lookIn(activeViewId()).visible;
        bool shownSomewhere = false;
        for (Viewer* v : myViews) shownSomewhere = shownSomewhere || shownIn(v->id());
        const bool shown = shownSomewhere;
        setIconIfNew(it, kColEye, icons::eye(!visibleHere     ? icons::EyeState::Hidden
                                        : !parentVisible ? icons::EyeState::HiddenByParent
                                        : !p->hasHiddenSubShapes() ? icons::EyeState::Visible
                                                                 : icons::EyeState::PartlyHidden));
        // Check mark: black = selectable, dark gray = selectable itself but not
        // its collection (or being built), light gray = not selectable itself.
        setIconIfNew(it, kColSel, icons::check(!p->selectable ? icons::EyeState::Hidden
                                          : isSelectableInView(p) ? icons::EyeState::Visible
                                                                  : icons::EyeState::HiddenByParent));
        // The icon: blue = shown here and active, as it is = shown, inactive, grayed
        // = hidden or empty (an empty one has its name grayed too).
        setIconIfNew(it, kColName, treeIcon(*p, !(visibleHere && parentVisible) ? 2 : isSelectableInView(p) ? 1 : 0));
        {
            const MeshState* m = freshMesh(p);
            setIconIfNew(it, kColMesh, icons::meshState(meshStateOf(p), m && m->mesh->failedFaces > 0));
        }
        setIconIfNew(it, kColLock, icons::lock(p->locked ? icons::EyeState::Visible
                                               : isLocked(p) ? icons::EyeState::HiddenByParent : icons::EyeState::Hidden));
        const bool empty = !isViewAid(p->kind) && isEmptyShape(p->shape);
        if (it->data(kColName, kRoleEmpty).toBool() != empty) it->setData(kColName, kRoleEmpty, empty);
        const bool interactive = isSelectableInView(p);
        if (p->kind == PrimKind::CutPlane) {  // nothing drawn: it cuts the views where it is shown (updateCutPlanes)
            if (ctx->IsDisplayed(p->ais)) ctx->Erase(p->ais, Standard_False);
            continue;
        }
        if (p->kind == PrimKind::Measure) {  // only its dimension is shown
            if (ctx->IsDisplayed(p->ais)) ctx->Erase(p->ais, Standard_False);
            if (p->dimension.IsNull()) continue;
            if (!shown) {
                if (ctx->IsDisplayed(p->dimension)) ctx->Erase(p->dimension, Standard_False);
            } else {
                if (!ctx->IsDisplayed(p->dimension)) ctx->Display(p->dimension, 0, interactive ? 0 : -1, Standard_False);
                if (p->dimension->ZLayer() != Graphic3d_ZLayerId_Top) ctx->SetZLayer(p->dimension, Graphic3d_ZLayerId_Top);  // like the carriers
                for (Viewer* v : myViews)  // shown or hidden view by view, like every object
                    ctx->SetViewAffinity(p->dimension, v->view(), shownIn(v->id()));
            }
            continue;
        }
        // The carrier (selection, highlight): drawing nothing, in the views where
        // the object is shown.
        if (!shown) {
            if (ctx->IsDisplayed(p->ais)) {
                // Its selected sub-shapes stay selected, hidden.
                std::vector<SubShape> own;
                for (const SubShape& sub : selectedSubs)
                    if (sub.part == p) own.push_back(sub);
                keepSubShapes(own);
                ctx->Erase(p->ais, Standard_False);
            }
        } else {
            // Inactive: displayed without any selection loaded (selection modes come
            // with applySelectionModes when it is active).
            if (!ctx->IsDisplayed(p->ais))
                ctx->Display(p->ais, PartPresentation::kEmptyMode, interactive ? 0 : -1, Standard_False);
            else if (p->ais->DisplayMode() != PartPresentation::kEmptyMode)
                ctx->SetDisplayMode(p->ais, PartPresentation::kEmptyMode, Standard_False);
            // The carrier (selection, highlight, hover) in the active view only: the
            // other views show the drawings, without selection highlight; a click in
            // another view makes it active first (application event filter).
            for (Viewer* v : myViews)
                ctx->SetViewAffinity(p->ais, v->view(), v == myViewer && shownIn(v->id()));
            // The carrier's layer is its highlight's: "Top" (over the drawings, depth
            // kept: hidden edges stay hidden), or in front with the drawing (Bring to front).
            const Graphic3d_ZLayerId layer =
                p->lookIn(activeViewId()).front ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Top;
            if (p->ais->ZLayer() != layer) ctx->SetZLayer(p->ais, layer);
        }
        for (const Handle(AIS_Shape)& o : p->presentations())  // (all but the carrier) drawn by the views' drawings
            if (!o.IsNull() && o != p->ais && ctx->IsDisplayed(o)) ctx->Erase(o, Standard_False);
        // Its drawings: one per look, in the views showing it with that look.
        if (!myDrawingsDeferred) updateDrawings(p, it);
        applySelectionModes(p);
    }
    reviveKeptSelection();
    updateCutPlanes();
    ctx->UpdateCurrentViewer();
    scheduleStatusCounts();
}

/// Where a cutting plane starts (before its shift and rotations): the point (by default the face's center, at the
/// middle of its parameters), the face's frame (its normal: its outer side), half the face's size.
static bool cutPlaneStart(const TopoDS_Shape& planeShape, const TopoDS_Shape& point, gp_Pnt& at, gp_Ax3& frame, double& half) {
    TopExp_Explorer faces(planeShape, TopAbs_FACE);
    if (!faces.More()) return false;
    const TopoDS_Face face = TopoDS::Face(faces.Current());
    const BRepAdaptor_Surface surface(face, Standard_False);
    if (surface.GetType() != GeomAbs_Plane) return false;
    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    const gp_Ax3 position = surface.Plane().Position();
    gp_Dir normal = position.Direction();
    if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
    at = point.IsNull() ? surface.Value((u0 + u1) / 2, (v0 + v1) / 2) : pointOf(point);
    frame = gp_Ax3(at, normal, position.XDirection());
    Bnd_Box box;
    BRepBndLib::Add(face, box);
    half = box.IsVoid() ? prim::baseSize() : std::max(1e-6, std::sqrt(box.SquareExtent()) / 2);
    return true;
}

/// A cutting plane's plane: through the middle of its square face, its normal the side kept.
static bool cutPlaneOf(const TopoDS_Shape& shape, gp_Pln& plane) {
    TopExp_Explorer faces(shape, TopAbs_FACE);
    if (!faces.More()) return false;
    const TopoDS_Face face = TopoDS::Face(faces.Current());
    const BRepAdaptor_Surface surface(face, Standard_False);
    if (surface.GetType() != GeomAbs_Plane) return false;
    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    gp_Dir normal = surface.Plane().Axis().Direction();
    if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
    plane = gp_Pln(surface.Value((u0 + u1) / 2, (v0 + v1) / 2), normal);
    return true;
}

/// A value of an object's recipe (its operation's options: a cutting plane's Fill).
static bool recipeOption(const Part& p, const QString& name, bool fallback) {
    for (const QJsonValue& v : p.remake["values"].toArray())
        if (v.toObject()["name"].toString() == name) return v.toObject()["value"].toBool(fallback);
    return fallback;
}
/// The same for a number (its text: a value or an expression) and a choice (its index).
static double recipeNumber(const Part& p, const QString& name, double fallback) {
    for (const QJsonValue& v : p.remake["values"].toArray())
        if (v.toObject()["name"].toString() == name) {
            double value = fallback;
            return NumberEdit::evaluate(v.toObject()["value"].toString(), value) ? value : fallback;
        }
    return fallback;
}
static int recipeChoice(const Part& p, const QString& name, int fallback) {
    for (const QJsonValue& v : p.remake["values"].toArray())
        if (v.toObject()["name"].toString() == name) return v.toObject()["index"].toInt(fallback);
    return fallback;
}
/// The hatching of the Hatching choice (Lines, Crossed, Plain) for the views.
static int hatchKind(int choice) { return choice == 0 ? 1 : choice == 1 ? 2 : 0; }

void MainWindow::updateCutPlanes() {
    std::map<int, std::vector<Viewer::Cut>> cuts;
    for (QTreeWidgetItem* it : partItems()) {
        const Part* p = partOf(it);
        if (!p || p->kind != PrimKind::CutPlane || p->ghost) continue;
        Viewer::Cut cut;
        if (!cutPlaneOf(p->shape, cut.plane)) continue;
        cut.filled = recipeOption(*p, "fill", true);
        cut.hatch = hatchKind(recipeChoice(*p, "hatch", 0));
        cut.spacing = recipeNumber(*p, "spacing", prim::baseSize() / 20);
        cut.angle = recipeNumber(*p, "hatchAngle", 45);
        for (Viewer* v : myViews)  // (being edited: its preview instead, in the active view)
            if (p->lookIn(v->id()).visible && ancestorsVisibleIn(it, v->id()) && !hiddenForOp(p, v->id()))
                cuts[v->id()].push_back(cut);
    }
    if (myOpPanel && myOp == Op::CutPlane && myOpResult && myOpResult->kind == PrimKind::CutPlane && !unseenOperation()) {
        Viewer::Cut cut;
        cut.filled = myOpPanel->option("fill");
        cut.hatch = hatchKind(myOpPanel->choice("hatch"));
        cut.spacing = myOpPanel->number("spacing");
        cut.angle = myOpPanel->number("hatchAngle");
        if (cutPlaneOf(myOpResult->shape, cut.plane)) cuts[activeViewId()].push_back(cut);
    }
    for (Viewer* v : myViews) v->setCutPlanes(cuts[v->id()]);
}

// ---------------------------------------------------------------------------
// Sub-shape selection
// ---------------------------------------------------------------------------

/// No selection button pressed: whole objects are selectable in the 3D view.
/// Otherwise only their sub-shapes of the pressed types.
void MainWindow::applySelectionModes(Part* p) {
    DLOG_SLOW("MainWindow::applySelectionModes");
    const auto& ctx = myViewer->context();
    if (!ctx->IsDisplayed(p->ais)) return;
    std::vector<int> wanted;  // none: not selectable in the view
    if (isSelectableInView(p)) {
        if (mySubShapeTypes.empty()) wanted.push_back(0);
        for (TopAbs_ShapeEnum type : mySubShapeTypes) wanted.push_back(AIS_Shape::SelectionMode(type));
    }
    TColStd_ListOfInteger active;
    ctx->ActivatedModes(p->ais, active);
    for (int mode : active)
        if (std::find(wanted.begin(), wanted.end(), mode) == wanted.end())
            ctx->Deactivate(p->ais, mode);
    // Inactive: its selections unloaded too. Loaded but deactivated, thousands of
    // objects still made the selector rebuild its search tree at the first hover
    // after each change (seconds). They are computed again when it is active.
    if (wanted.empty()) {
        if (ctx->SelectionManager()->Contains(p->ais)) ctx->SelectionManager()->Remove(p->ais);
        return;
    }
    // Active again after being unloaded: loaded back first (the context still
    // believed its modes active, nothing could pick it until hidden and shown).
    if (!ctx->SelectionManager()->Contains(p->ais)) {
        ctx->Deactivate(p->ais);
        ctx->SelectionManager()->Load(p->ais);
    }
    for (int mode : wanted) ctx->Activate(p->ais, mode);
}

/// Log: the selectable types, and the modes really active on the shown objects.
void MainWindow::logSelectionModes(const QString& why) {
    DLOG_SLOW("MainWindow::logSelectionModes");
    QStringList types, objects;
    for (TopAbs_ShapeEnum t : mySubShapeTypes)
        types << (t == TopAbs_VERTEX ? "vertices" : t == TopAbs_EDGE ? "edges" : t == TopAbs_FACE ? "faces" : "solids");
    const auto& ctx = myViewer->context();
    int n = 0;
    for (const auto& up : myParts) {
        if (up->ais.IsNull() || !ctx->IsDisplayed(up->ais) || up->name.isEmpty()) continue;
        if (++n > 8) {
            objects << "...";
            break;
        }
        TColStd_ListOfInteger modes;
        ctx->ActivatedModes(up->ais, modes);
        QStringList m;
        for (int mode : modes) m << QString::number(mode);
        objects << QString("%1 {%2}").arg(up->name, m.join(" "));
    }
    dlog::write("modes", QString("%1: types [%2] (none = whole objects); modes: %3")
                             .arg(why, types.join(", "), objects.join(", ")));
}

/// Sets the selectable sub-shape types by pressing / releasing the buttons.
void MainWindow::setSubShapeTypes(const std::set<TopAbs_ShapeEnum>& types) {
    DLOG_SLOW("MainWindow::setSubShapeTypes");
    for (auto& [type, action] : mySubShapeActions) action->setChecked(types.count(type) > 0);
}

void MainWindow::setSubShapeSelectable(TopAbs_ShapeEnum type, bool selectable) {
    DLOG_SLOW("MainWindow::setSubShapeSelectable");
    if (selectable)
        mySubShapeTypes.insert(type);
    else
        mySubShapeTypes.erase(type);
    if (myWholeObjectsAct) myWholeObjectsAct->setChecked(mySubShapeTypes.empty());
    // Chosen by the user while a field takes "what the user selects" (Detach's
    // sub-shapes...): that field keeps this mode after each click.
    if (myPanel && !myApplyingPanelMode && myPanel->expectedInput() == OperationPanel::kUserSelectionMode)
        mySubShapeTypesBefore = mySubShapeTypes;
    updateVisibility();  // overlays and selection modes
    logSelectionModes(QString("%1 %2").arg(selectable ? "+" : "-").arg(int(type)));
    resyncSelection();
    refreshProperties();
}

/// Rebuilds the 3D selection: objects selected in the tree, plus the selected
/// sub-shapes whose type is still selectable.
void MainWindow::resyncSelection(bool redraw) {
    DLOG_SLOW("MainWindow::resyncSelection");
    const auto& ctx = myViewer->context();
    std::vector<Handle(SelectMgr_EntityOwner)> kept;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (owner->ComesFromDecomposition() && !brep.IsNull() && brep->HasShape() &&
            mySubShapeTypes.count(brep->Shape().ShapeType()) &&
            isSelectableInView(partOf(itemOf(ctx->SelectedInteractive()))))
            kept.push_back(owner);
    }
    ctx->ClearSelected(Standard_False);
    for (const auto& owner : kept) ctx->AddOrRemoveSelected(owner, Standard_False);
    // The objects selected themselves (a selected folder does not select its
    // content: highlighting every object of a big folder took ages).
    for (Part* p : selectedParts())
        if (ctx->IsDisplayed(p->ais)) ctx->AddOrRemoveSelected(p->ais, Standard_False);
        else if (!p->dimension.IsNull() && ctx->IsDisplayed(p->dimension))
            ctx->AddOrRemoveSelected(p->dimension, Standard_False);
    if (redraw) ctx->UpdateCurrentViewer();
}

/// Sub-shapes selected in the 3D view (display decorations such as arrow heads
/// are ignored: they are not part of the object's geometry).
std::vector<MainWindow::SubShape> MainWindow::selectedSubShapes() const {
    DLOG_SLOW("MainWindow::selectedSubShapes");
    std::vector<SubShape> result;
    const auto& ctx = myViewer->context();
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        const Handle(SelectMgr_EntityOwner) owner = ctx->SelectedOwner();
        const auto brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
        if (!owner->ComesFromDecomposition() || brep.IsNull() || !brep->HasShape()) continue;
        Part* p = partOf(itemOf(ctx->SelectedInteractive()));
        if (!p) continue;
        TopoDS_Shape sub = brep->Shape();
        const TopTools_IndexedMapOfShape& own = subShapeMap(p, sub.ShapeType());
        int index = own.FindIndex(sub);
        if (index == 0 && sub.ShapeType() == TopAbs_VERTEX) {
            // A vertex of a display decoration (the tip of a vector's arrow head):
            // the geometry's vertex at the same place, if any (the vector's end).
            const gp_Pnt at = BRep_Tool::Pnt(TopoDS::Vertex(sub));
            for (int i = 1; i <= own.Extent() && index == 0; ++i)
                if (BRep_Tool::Pnt(TopoDS::Vertex(own(i))).Distance(at) < Precision::Confusion()) {
                    index = i;
                    sub = own(i);
                }
        }
        if (index == 0) continue;  // not part of the geometry (arrow head of a vector...)
        static const std::map<TopAbs_ShapeEnum, const char*> typeNames = {
            {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"},   {TopAbs_WIRE, "wire"},
            {TopAbs_FACE, "face"},     {TopAbs_SHELL, "shell"}, {TopAbs_SOLID, "solid"},
            {TopAbs_COMPSOLID, "compsolid"},
        };
        const auto type = typeNames.find(sub.ShapeType());
        // An object being moved (preview) is displayed with a transformation:
        // the sub-shape is taken at its displayed position.
        const TopoDS_Shape shown = owner->HasLocation() ? sub.Moved(owner->Location()) : sub;
        result.push_back({p, shown,
                          QString("%1:%2_%3")
                              .arg(p->name, type != typeNames.end() ? type->second : "shape")
                              .arg(index)});
    }
    // Selected, then hidden: still selected (if still part of their object).
    for (const KeptSubShape& k : myKeptSubShapes) {
        Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == k.partId) part = up.get();
        if (!part) continue;
        if (!subShapeMap(part, k.shape.ShapeType()).Contains(k.shape)) continue;
        if (std::none_of(result.begin(), result.end(), [&](const SubShape& r) { return r.shape.IsSame(k.shape); }))
            result.push_back({part, k.shape, k.name});
    }
    return result;
}

std::vector<MainWindow::SubShape> MainWindow::selectionInOrder() const {
    DLOG_SLOW("MainWindow::selectionInOrder");
    std::vector<SubShape> result;
    std::vector<const Part*> wholeParts;
    const auto& ctx = myViewer->context();
    std::vector<std::pair<Handle(SelectMgr_EntityOwner), Part*>> owners;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected())
        owners.emplace_back(ctx->SelectedOwner(), partOf(itemOf(ctx->SelectedInteractive())));
    const auto subs = selectedSubShapes();  // same order as the context's selection
    size_t sub = 0;
    for (const auto& [owner, part] : owners) {
        if (!part) continue;
        if (owner->ComesFromDecomposition()) {
            // Sub-shapes come in the same order; decorations were filtered out.
            if (sub < subs.size() && subs[sub].part == part) {
                SubShape s = subs[sub++];
                if (s.shape.IsSame(part->shape)) s.name = part->name;  // a point object...
                result.push_back(s);
            }
        } else {
            result.push_back({part, part->shape, part->name});
            wholeParts.push_back(part);
        }
    }
    for (; sub < subs.size(); ++sub) result.push_back(subs[sub]);
    for (Part* p : selectedObjects())  // selected in the tree only (collections...)
        if (std::find(wholeParts.begin(), wholeParts.end(), p) == wholeParts.end())
            result.push_back({p, p->shape, p->name});
    return result;
}

/// A measure's label dragged in the view: its new position is kept (undoable).
void MainWindow::moveMeasureLabel(const Handle(AIS_InteractiveObject)& dimension, const gp_Pnt& position) {
    DLOG_SLOW("MainWindow::moveMeasureLabel");
    for (const auto& up : myParts)
        if (up->dimension == dimension) {
            up->hasTextPosition = true;
            up->textPosition = position;
            setModified(true);
            return;
        }
}

Part* MainWindow::wholePartOf(const TopoDS_Shape& shape) const {
    DLOG_SLOW("MainWindow::wholePartOf");
    for (const Part* g : myRemakeOwners)  // a remake on ghosts: theirs first
        if (g->shape.IsSame(shape)) return const_cast<Part*>(g);
    for (const auto& up : myParts)
        if (up->shape.IsSame(shape)) return up.get();
    return nullptr;
}

/// End of a Modify operation: the objects take their new shape (placed as it is:
/// placement reset; a primitive becomes a plain shape of the result's kind).
void MainWindow::applyInPlace() {
    DLOG_SLOW("MainWindow::applyInPlace");
    clearOpResult();
    for (const auto& [part, shape] : myInPlace) {
        Part* p = part;
        const TopoDS_Shape result = ownGeometry(shape, p);  // (not shared with its tools)
        refreshGeometry(p, [p, result] {
            p->placement = gp_Trsf();
            p->kind = kindFor(result);
            p->sourceFile.clear();
            p->setShape(result);
        });
    }
    removeParts(myInPlaceDeleted);  // (by uid: one may go with another, issue 216)
    myInPlaceDeleted.clear();
    updateVisibility();
    setModified(true);
}

void MainWindow::clearOpResult() {
    DLOG_SLOW("MainWindow::clearOpResult");
    if (!myOpResult) return;
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& obj : myOpResult->presentations())
        if (!obj.IsNull()) ctx->Remove(obj, Standard_False);
    if (!myOpResult->dimension.IsNull()) ctx->Remove(myOpResult->dimension, Standard_False);
    const bool wasCut = myOpResult->kind == PrimKind::CutPlane;
    if (!myCutPreview.IsNull()) ctx->Remove(myCutPreview, Standard_False);
    myCutPreview.Nullify();
    myOpResult.reset();
    if (wasCut) updateCutPlanes();  // (its cut gone)
    ctx->UpdateCurrentViewer();
}

void MainWindow::setOpResult(PrimKind kind, const QString& baseName, const TopoDS_Shape& shape,
                             const QStringList& inputs) {
    DLOG_SLOW("MainWindow::setOpResult");
    auto part = std::make_unique<Part>();
    part->kind = kind;
    part->color = defaultColor(kind);
    part->inputs = inputs;
    if (kind == PrimKind::Point && shape.ShapeType() == TopAbs_VERTEX) {  // a parametric point
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(shape));
        part->base = {p.X(), p.Y(), p.Z()};
        part->setShape(part->buildShape());
    } else {
        part->setShape(shape);
    }
    setOpResult(std::move(part), baseName);
}

/// The preview: displayed, not selectable (an operation never takes its own
/// result as an input), not in the tree.
void MainWindow::setOpResult(std::unique_ptr<Part> part, const QString& baseName) {
    DLOG_SLOW("MainWindow::setOpResult");
    const auto& ctx = myViewer->context();
    if (unseenOperation()) {  // Update, agents: the result only, not drawn
        clearOpResult();
        myOpResult = std::move(part);
        myOpBaseName = baseName;
        return;
    }
    if (myOpResult) {  // reuse the presentations: no flicker
        part->restorePresentations(myOpResult->savePresentations());
        part->dimension = myOpResult->dimension;
        myOpResult.reset();
    }
    myOpResult = std::move(part);
    myOpBaseName = baseName;
    // The preview shows what the panel's Preview buttons ask (its own display
    // comes back on OK, commitOpResult).
    myOpResultDisplay = myOpResult->display;
    // (Connections: the panel's button, on by default for wire / shell / compsolid / sewing; issues 182, 214.)
    myOpResult->display = myPreviewDisplay;
    // Its level of detail (the panel's Detail; the object made gets the default).
    myOpResult->deflection = std::pow(10.0, -myPreviewLevel);
    updatePresentation(*myOpResult);
    meshForDisplay(*myOpResult);  // (OpenCascade's own meshing is off)
    if (myStopAsked) {  // stopped while meshing: not drawn (the presentations would mesh it all again, unstoppable)
        clearOpResult();
        return;
    }
    tint(*myOpResult, true);  // in the preview color until the operation is validated
    if (myOpResult->kind == PrimKind::CutPlane) {  // the cut itself (updateCutPlanes); the plane in magenta, or nothing
        for (const Handle(AIS_Shape)& o : myOpResult->presentations())
            if (!o.IsNull() && ctx->IsDisplayed(o)) ctx->Erase(o, Standard_False);
        if (!myCutPreview.IsNull()) ctx->Remove(myCutPreview, Standard_False);
        myCutPreview.Nullify();
        gp_Pln plane;
        if (myCutPlaneShown && cutPlaneOf(myOpResult->shape, plane)) {
            // As good as infinite: many times the scene's size (Fit all frames the objects only).
            Bnd_Box box;
            for (const auto& up : myParts)
                if (!up->shape.IsNull() && !isViewAid(up->kind) && !up->ghost) BRepBndLib::Add(up->shape, box);
            const double half = 50 * (box.IsVoid() ? prim::baseSize() : std::max(prim::baseSize(), std::sqrt(box.SquareExtent())));
            gp_Ax3 frame = plane.Position();
            frame.SetLocation(plane.Location());
            myCutPreview = new AIS_Shape(BRepBuilderAPI_MakeFace(gp_Pln(frame), -half, half, -half, half).Shape());
            Quantity_Color magenta;
            Quantity_Color::ColorFromHex("#e04cb8", magenta);
            myCutPreview->SetColor(magenta);
            myCutPreview->SetTransparency(0.6);
            myCutPreview->Attributes()->SetupOwnShadingAspect();
            myCutPreview->Attributes()->ShadingAspect()->Aspect()->SetShadingModel(Graphic3d_TOSM_UNLIT);  // flat: no glare
            myCutPreview->Attributes()->ShadingAspect()->SetColor(magenta);
            myCutPreview->Attributes()->ShadingAspect()->SetTransparency(0.6);
            Viewer::keepUncut(myCutPreview);  // (the plane itself never cut)
            ctx->Display(myCutPreview, AIS_Shaded, -1, Standard_False);
            myViewer->showOnlyHere(myCutPreview);
        }
        updateCutPlanes();
        ctx->UpdateCurrentViewer();
        return;
    }
    if (myOpResult->kind == PrimKind::Measure) {
        updateDimension(*myOpResult, previewColor());
        if (!myOpResult->dimension.IsNull()) {
            if (ctx->IsDisplayed(myOpResult->dimension))
                ctx->Redisplay(myOpResult->dimension, Standard_False);
            else
                ctx->Display(myOpResult->dimension, 0, -1, Standard_False);
            myViewer->showOnlyHere(myOpResult->dimension);
        }
        ctx->UpdateCurrentViewer();
        return;
    }
    const bool withEdges = subShapesOf(myOpResult->shape, TopAbs_FACE).NbChildren() > 0;
    const bool onlyPoints = !TopExp_Explorer(myOpResult->shape, TopAbs_EDGE).More();
    const int flags = myPreviewDisplay;
    const int mode = onlyPoints              ? (flags ? AIS_WireFrame : PartPresentation::kEmptyMode)
                     : withEdges && (flags & kShowFaces) ? AIS_Shaded
                     : (flags & kShowEdges)  ? AIS_WireFrame
                                             : PartPresentation::kEmptyMode;
    // Always computed again: DisplayMode() says -1 after Display(..., mode, ...), and
    // SetDisplayMode alone kept the previous shape (a second face of New shell missing).
    if (!ctx->IsDisplayed(myOpResult->ais)) {
        ctx->Display(myOpResult->ais, mode, -1, Standard_False);
    } else {
        if (myOpResult->ais->DisplayMode() != mode) ctx->SetDisplayMode(myOpResult->ais, mode, Standard_False);
        ctx->Redisplay(myOpResult->ais, Standard_False);
    }
    const bool showVertices = (flags & kShowPoints) && !onlyPoints;
    if (showVertices && ctx->IsDisplayed(myOpResult->vertices))
        ctx->Redisplay(myOpResult->vertices, Standard_False);
    else if (showVertices)
        ctx->Display(myOpResult->vertices, AIS_WireFrame, -1, Standard_False);
    else if (ctx->IsDisplayed(myOpResult->vertices))
        ctx->Erase(myOpResult->vertices, Standard_False);
    // Wires: their junctions (circles) and free ends (diamonds).
    for (const Handle(AIS_Shape)& marks : {myOpResult->junctions, myOpResult->wireEnds}) {
        if (marks.IsNull()) continue;
        const bool show = myOp == Op::Wire && TopoDS_Iterator(marks->Shape()).More();
        if (show && ctx->IsDisplayed(marks)) ctx->Redisplay(marks, Standard_False);
        else if (show) ctx->Display(marks, AIS_WireFrame, -1, Standard_False);
        else if (ctx->IsDisplayed(marks)) ctx->Erase(marks, Standard_False);
    }
    // Preview on top: by default for points and lines (no faces), unless the
    // user chose (the box clicked).
    bool onTop = false;
    if (myOpPanel) {
        if (!myOpPanel->optionTouched("onTop") && gOptions.onTop == 0) myOpPanel->setOption("onTop", !withEdges);
        onTop = myOpPanel->option("onTop");
    }
    const Graphic3d_ZLayerId layer = onTop ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Default;
    const bool overEdges = withEdges && (flags & kShowFaces) && (flags & kShowEdges);
    if (overEdges && ctx->IsDisplayed(myOpResult->edges))
        ctx->Redisplay(myOpResult->edges, Standard_False);
    else if (overEdges)
        ctx->Display(myOpResult->edges, AIS_WireFrame, -1, Standard_False);
    else if (ctx->IsDisplayed(myOpResult->edges))
        ctx->Erase(myOpResult->edges, Standard_False);
    for (const Handle(AIS_Shape)& o :
         {myOpResult->ais, myOpResult->edges, myOpResult->vertices, myOpResult->junctions, myOpResult->wireEnds})
        if (!o.IsNull() && ctx->IsDisplayed(o)) {
            ctx->SetZLayer(o, layer);
            myViewer->showOnlyHere(o);  // the preview: in the active view only
        }
    ctx->UpdateCurrentViewer();
}

/// The active view changed during an operation: what belongs to the operation
/// (preview, white inputs, moved and tinted objects) goes to that view.
void MainWindow::operationFollowsActiveView() {
    DLOG_SLOW("MainWindow::operationFollowsActiveView");
    if (!myPanel) return;
    if (myOpResult) {
        for (const Handle(AIS_Shape)& o : myOpResult->presentations())
            if (!o.IsNull() && myViewer->context()->IsDisplayed(o)) myViewer->showOnlyHere(o);
        if (!myOpResult->dimension.IsNull() && myViewer->context()->IsDisplayed(myOpResult->dimension))
            myViewer->showOnlyHere(myOpResult->dimension);
        if (!myCutPreview.IsNull() && myViewer->context()->IsDisplayed(myCutPreview)) myViewer->showOnlyHere(myCutPreview);
    }
    updateInputMarker();
    for (Part* part : std::vector<Part*>(myTinted.begin(), myTinted.end())) updateDrawings(part);
    if (transformInProgress()) previewTransform(myTransformDelta);
    updateCutPlanes();  // (a cutting plane's preview: in the active view)
    myViewer->context()->UpdateCurrentViewer();
}

TopoDS_Shape MainWindow::ownGeometry(const TopoDS_Shape& shape, const Part* except) {
    if (shape.IsNull()) return shape;
    TopTools_IndexedMapOfShape vertices;
    TopExp::MapShapes(shape, TopAbs_VERTEX, vertices);
    if (vertices.IsEmpty()) return shape;
    auto shares = [&](const Part* p) {
        if (p == except || p->shape.IsNull()) return false;
        const TopTools_IndexedMapOfShape& own = subShapeMap(p, TopAbs_VERTEX);
        const TopTools_IndexedMapOfShape& small = own.Extent() < vertices.Extent() ? own : vertices;
        const TopTools_IndexedMapOfShape& big = own.Extent() < vertices.Extent() ? vertices : own;
        for (int i = 1; i <= small.Extent(); ++i)
            if (big.Contains(small(i))) return true;
        return false;
    };
    bool shared = false;
    for (const auto& up : myParts)
        if (shares(up.get())) {
            shared = true;
            break;
        }
    if (!shared) return shape;
    try {
        BRepBuilderAPI_Copy copy(shape);
        if (copy.IsDone()) return copy.Shape();
    } catch (const Standard_Failure&) {
    }
    return shape;
}

void MainWindow::commitOpResult() {
    DLOG_SLOW("MainWindow::commitOpResult");
    if (!myOpResult) return;
    // New plane: a plane (infinite when used).
    if (myOp == Op::Plane && !myOpResult->shape.IsNull() && myOpResult->shape.ShapeType() == TopAbs_FACE)
        myOpResult->infinitePlane = true;
    // Its own geometry (not shared with the objects it was made from).
    if (myOpResult->placement.Form() == gp_Identity && !myOpResult->shape.IsNull())
        if (const TopoDS_Shape own = ownGeometry(myOpResult->shape); !own.IsSame(myOpResult->shape)) {
            const PrimKind kind = myOpResult->kind;
            myOpResult->setShape(own);
            myOpResult->kind = kind;
        }
    // A wire / face / shell / solid asked for, but several came out: a
    // collection holding them side by side (not one compound).
    // Same for an operation on several shapes (one result each).
    const bool typed = myOp == Op::Edge || myOp == Op::Wire || myOp == Op::Face || myOp == Op::Shell ||
                       myOp == Op::Solid || myOp == Op::CompSolid;
    if ((typed || myOpSeveral) && myOpResult->shape.ShapeType() == TopAbs_COMPOUND) {
        const TopoDS_Shape pieces = myOpResult->shape;
        const QStringList inputs = myOpResult->inputs;
        clearOpResult();
        const PrimKind kind = !typed              ? kindFor(TopoDS_Iterator(pieces).Value())
                              : myOp == Op::Edge    ? PrimKind::Edge
                              : myOp == Op::Wire    ? PrimKind::Wire
                              : myOp == Op::Face  ? PrimKind::Face
                              : myOp == Op::Shell ? PrimKind::Shell
                              : myOp == Op::Solid ? PrimKind::Solid
                                                  : PrimKind::CompSolid;
        const QString base = myOpSeveral && !myOpBaseName.isEmpty() ? myOpBaseName : prim::kindName(kind);
        const QString given = myOpPanel ? myOpPanel->resultName() : QString();
        QTreeWidgetItem* coll = addCollection(given.isEmpty() ? nextName(base + "s") : given, true, true,
                                              targetCollection());
        placeAtTarget(coll);
        for (TopoDS_Iterator it(pieces); it.More(); it.Next()) {
            auto part = std::make_unique<Part>();
            part->kind = kindFor(it.Value());
            part->infinitePlane = myOp == Op::Plane && it.Value().ShapeType() == TopAbs_FACE;  // (planes)
            part->color = defaultColor(part->kind);
            part->inputs = inputs;
            part->setShape(it.Value());
            part->name = myOpSeveral && !myOpBaseName.isEmpty()
                             ? nextName(myOpBaseName)
                             : QString("%1_%2").arg(prim::kindName(part->kind)).arg(++myCounters[part->kind]);
            insertPart(std::move(part), coll);
        }
        coll->setExpanded(true);
        updateVisibility();
        setModified(true);
        return;
    }
    if (myOp == Op::ClosestPoints && myOpResult->shape.ShapeType() == TopAbs_COMPOUND) {
        // Two point objects.
        const TopoDS_Shape both = myOpResult->shape;
        const QStringList inputs = myOpResult->inputs;
        // Named after the shape each point lies on.
        QStringList onShapes;
        for (const char* field : {"shape1", "shape2"}) {
            const QStringList n = myOpPanel ? myOpPanel->names(field) : QStringList();
            onShapes << (n.isEmpty() ? QString() : n.first());
        }
        const QString given = myOpPanel ? myOpPanel->resultName() : QString();
        clearOpResult();
        int index = 0;
        for (TopoDS_Iterator it(both); it.More(); it.Next(), ++index) {
            auto point = std::make_unique<Part>();
            point->kind = PrimKind::Point;
            point->color = defaultColor(PrimKind::Point);
            const gp_Pnt at = BRep_Tool::Pnt(TopoDS::Vertex(it.Value()));
            point->base = {at.X(), at.Y(), at.Z()};
            point->inputs = inputs;
            point->setShape(point->buildShape());
            const QString on = index < onShapes.size() ? onShapes[index] : QString();
            point->name = !given.isEmpty() ? QString("%1_%2").arg(given).arg(index + 1)
                          : on.isEmpty()    ? QString("Point_%1").arg(++myCounters[PrimKind::Point])
                                            : "Closest on " + on;
            placeAtTarget(insertPart(std::move(point), targetCollection()));
        }
        updateVisibility();
        setModified(true);
        return;
    }
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& obj : myOpResult->presentations())
        if (!obj.IsNull()) ctx->Remove(obj, Standard_False);
    if (!myOpResult->dimension.IsNull()) ctx->Remove(myOpResult->dimension, Standard_False);
    std::unique_ptr<Part> part = std::move(myOpResult);
    part->nullifyPresentations();  // new, selectable presentations
    part->display = myOpResultDisplay;  // its own display, not the preview's
    part->deflection = 0;               // the default precision, not the preview's
    const QString given = myOpPanel ? myOpPanel->resultName() : QString();
    part->name = !given.isEmpty()           ? given
                 : myOpBaseName.isEmpty() ? QString("%1_%2").arg(prim::kindName(part->kind)).arg(++myCounters[part->kind])
                                          : nextName(myOpBaseName);
    placeAtTarget(insertPart(std::move(part), targetCollection()));
    updateVisibility();
    setModified(true);
}

// ---------------------------------------------------------------------------
// Operations: one OpPanel each (fields, tabs, values), result computed live
// ---------------------------------------------------------------------------

SceneTree::SceneTree(DropRule rule, QWidget* parent) : QTreeWidget(parent), myRule(std::move(rule)) {}

/// The item the dragged ones would go under (null: the root), from the drop indicator.
void SceneTree::setLineage(std::function<lineage::Links()> links,
                           std::function<void(const std::vector<QTreeWidgetItem*>&)> clicked) {
    myLineage = std::move(links);
    myLineageClicked = std::move(clicked);
    viewport()->setMouseTracking(true);  // the arrow under the cursor
    auto repaint = [this] { viewport()->update(); };  // the whole height: the arrows cross rows
    connect(this, &QTreeWidget::itemSelectionChanged, this, repaint);
    connect(this, &QTreeWidget::currentItemChanged, this, repaint);
    connect(this, &QTreeWidget::itemExpanded, this, repaint);
    connect(this, &QTreeWidget::itemCollapsed, this, repaint);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, repaint);
}

void SceneTree::paintEvent(QPaintEvent* event) {
    QTreeWidget::paintEvent(event);
    if (!myLineage) return;
    QPainter painter(viewport());
    const auto arrows = lineage::arrows(this, myLineage());
    lineage::paint(painter, this, arrows, myHoveredArrow < int(arrows.size()) ? myHoveredArrow : -1);
}

void SceneTree::hoverArrow(int index) {
    if (index == myHoveredArrow) return;
    myHoveredArrow = index;
    if (index >= 0) viewport()->setCursor(Qt::PointingHandCursor);
    else viewport()->unsetCursor();
    viewport()->update();
}

void SceneTree::mouseMoveEvent(QMouseEvent* event) {
    if (myLineage && event->buttons() == Qt::NoButton)
        hoverArrow(lineage::arrowAt(this, lineage::arrows(this, myLineage()), event->position().toPoint()));
    if (myArrowPressed) return;
    QTreeWidget::mouseMoveEvent(event);
}

void SceneTree::mousePressEvent(QMouseEvent* event) {
    if (myNameScroll > 0 && shifted(event->position()) != event->position()) {  // the names column as laid out
        QMouseEvent moved(event->type(), shifted(event->position()), event->scenePosition(), event->globalPosition(),
                          event->button(), event->buttons(), event->modifiers());
        QTreeWidget::mousePressEvent(&moved);
        return;
    }
    if (myLineage && event->button() == Qt::LeftButton) {
        const auto arrows = lineage::arrows(this, myLineage());
        const int i = lineage::arrowAt(this, arrows, event->position().toPoint());
        if (i >= 0) {  // an arrow: its object, not the row under it
            myArrowPressed = true;
            hoverArrow(-1);
            // The whole group: all the parents, or all the children.
            std::vector<QTreeWidgetItem*> group;
            for (const lineage::Arrow& a : arrows)
                if (a.parent == arrows[size_t(i)].parent) group.push_back(a.target);
            if (myLineageClicked) myLineageClicked(group);
            event->accept();
            return;
        }
    }
    QTreeWidget::mousePressEvent(event);
}

void SceneTree::mouseReleaseEvent(QMouseEvent* event) {
    if (myArrowPressed) {
        myArrowPressed = false;
        event->accept();
        return;
    }
    if (myNameScroll > 0 && shifted(event->position()) != event->position()) {
        QMouseEvent moved(event->type(), shifted(event->position()), event->scenePosition(), event->globalPosition(),
                          event->button(), event->buttons(), event->modifiers());
        QTreeWidget::mouseReleaseEvent(&moved);
        return;
    }
    QTreeWidget::mouseReleaseEvent(event);
}

void SceneTree::leaveEvent(QEvent* event) {
    hoverArrow(-1);
    QTreeWidget::leaveEvent(event);
}

void SceneTree::setMenuItem(QTreeWidgetItem* item) {
    if (item == myMenuItem) return;
    myMenuItem = item;
    viewport()->update();
}

void SceneTree::drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    if (myNameScroll <= 0) {
        QTreeWidget::drawRow(painter, option, index);
    } else {
        // The names column (branches, icon, name) drawn shifted left inside its own place; the
        // other columns where they are.
        const QRect names(columnViewportPosition(0), option.rect.y(), columnWidth(0), option.rect.height());
        painter->save();
        painter->setClipRegion(QRegion(option.rect) - names);
        QTreeWidget::drawRow(painter, option, index);
        painter->restore();
        painter->save();
        painter->setClipRect(names);
        painter->translate(-myNameScroll, 0);
        myNamesOnly = true;  // the other columns' icons, shifted too, would land among the names
        QTreeWidget::drawRow(painter, option, index);
        myNamesOnly = false;
        painter->restore();
    }
    if (!myMenuItem || itemFromIndex(index) != myMenuItem) return;
    painter->save();
    painter->setPen(QPen(palette().color(QPalette::Text), 1, Qt::DotLine));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(QRect(0, option.rect.y(), viewport()->width(), option.rect.height()).adjusted(0, 0, -1, -1));
    painter->restore();
}

QTreeWidgetItem* SceneTree::dropParent(QDropEvent* e) const {
    QTreeWidgetItem* at = itemAt(e->position().toPoint());
    if (!at) return nullptr;
    switch (dropIndicatorPosition()) {
        case OnItem: return at;
        case AboveItem:
        case BelowItem: return at->parent();
        default: return nullptr;
    }
}

void SceneTree::dragMoveEvent(QDragMoveEvent* e) {
    QTreeWidget::dragMoveEvent(e);  // updates the drop indicator
    if (e->isAccepted() && !myRule(selectedItems(), dropParent(e))) e->ignore();
}

void SceneTree::scrollTo(const QModelIndex& index, ScrollHint hint) {
    QModelIndex shown = index;  // the outermost folded folder above it, else itself
    for (QModelIndex up = index.parent(); up.isValid(); up = up.parent())
        if (!isExpanded(up)) shown = up;
    QTreeWidget::scrollTo(shown, hint);
}

void SceneTree::startDrag(Qt::DropActions) {
    QModelIndexList indexes;
    for (const QModelIndex& i : selectedIndexes())
        if (i.column() == 0) indexes << i;
    if (indexes.isEmpty()) return;
    QMimeData* data = model()->mimeData(indexes);
    if (!data) return;
    QStringList paths;
    for (QTreeWidgetItem* it : selectedItems()) {
        QStringList names{it->text(0)};
        for (QTreeWidgetItem* up = it->parent(); up; up = up->parent()) names.prepend(up->text(0));
        QString text = myDragPrefix + ":" + names.join('/');  // where it comes from (issues 131, 163)
        if (const qint64 uid = myUidOf ? myUidOf(it) : 0) text += ":" + QString::number(uid);  // the object's unique id
        paths << text;
    }
    data->setText(paths.join('\n'));
    auto* drag = new QDrag(this);
    drag->setMimeData(data);
    drag->exec(Qt::MoveAction | Qt::CopyAction, Qt::MoveAction);  // inside the tree: moved (dropEvent)
}

void SceneTree::dropEvent(QDropEvent* e) {
    if (!myRule(selectedItems(), dropParent(e))) {
        e->ignore();
        return;
    }
    QTreeWidget::dropEvent(e);
}

namespace {
gp_Pnt pointOf(const TopoDS_Shape& vertex) {
    return BRep_Tool::Pnt(TopoDS::Vertex(vertex));
}

/// Straight edge as a vector (first -> last vertex, in the edge's orientation).
bool edgeVector(const TopoDS_Shape& edge, gp_Pnt& start, gp_Vec& vector) {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) return false;
    if (BRepAdaptor_Curve(TopoDS::Edge(edge)).GetType() != GeomAbs_Line) return false;
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(TopoDS::Edge(edge), v1, v2, Standard_True);
    start = BRep_Tool::Pnt(v1);
    vector = gp_Vec(start, BRep_Tool::Pnt(v2));
    return vector.Magnitude() > 1e-9;
}

/// One result, or several in a compound.
TopoDS_Shape oneOrCompound(const std::vector<TopoDS_Shape>& shapes) {
    if (shapes.size() == 1) return shapes.front();
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const TopoDS_Shape& s : shapes) builder.Add(compound, s);
    return compound;
}
}  // namespace

void MainWindow::startOp(Op op) {
    DLOG_SLOW("MainWindow::startOp");
    dlog::write("operation", QString("start %1").arg(int(op)));
    finishOperation(false);  // another operation starts: the one open is cancelled (starting never validates)
    // An operation that would change locked objects of the selection does not start.
    {
        const bool moves = op == Op::Translation || op == Op::Rotation || op == Op::MoveTo || op == Op::Scale ||
                           op == Op::Mirror;
        const bool changes = op == Op::Split || op == Op::Fillet || op == Op::Chamfer || op == Op::Sew || op == Op::RemoveSubShapes ||
                             op == Op::ReverseEdges ||
                             op == Op::AddSubShapes || op == Op::Detach || op == Op::ChangeColor;
        const bool copies = gOptions.copy && op != Op::Detach &&
                            op != Op::ChangeColor;  // "Make a copy" checked at start
        if ((moves || changes) && !copies) {
            std::vector<Part*> touched = selectedObjects();
            if (changes)
                for (const SubShape& sub : selectedSubShapes())
                    if (sub.part) touched.push_back(sub.part);
            const QStringList locked = lockedAmong(touched);
            if (!locked.isEmpty()) {
                showError("Locked: " + locked.join(", "));
                return;
            }
        }
    }
    const TopAbs_ShapeEnum selectedType = selectedInputType();
    using F = OpPanel::FieldSpec;
    using K = OpPanel::FieldKind;
    const TopAbs_ShapeEnum userMode = OperationPanel::kUserSelectionMode;
    // The shapes an operation processes (common to its tabs, kept by Ctrl+Z).
    auto shapesField = [userMode](const QString& placeholder) {
        return F{"shapes", "Shapes", placeholder, K::Set, {}, userMode, true};
    };
    const F pointsList{"points", "Points", "click points (in order)", K::List, {TopAbs_VERTEX},
                       TopAbs_VERTEX};
    const F edgesList{"edges", "Edges", "click edges", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                      TopAbs_EDGE};
    auto single = [](const QString& name, const QString& label, const QString& placeholder,
                     TopAbs_ShapeEnum type) {
        return F{name, label, placeholder, K::Single, {type}, type};
    };
    // Vector tabs shared by extrusion and translation.
    auto vectorTabs = [&](OpPanel* p) {
        const int components = p->addTab("Components");
        p->addNumber(components, "dx", "DX", 0, -1e6, 1e6, 3, 1);
        p->addNumber(components, "dy", "DY", 0, -1e6, 1e6, 3, 1);
        p->addNumber(components, "dz", "DZ", 0, -1e6, 1e6, 3, 1);
        const int vector = p->addTab("Vector");
        p->addField(vector, single("vector", "Vector", "click a straight edge", TopAbs_EDGE));
        p->addNumber(vector, "distance", "Distance (0: its length)", 0, -1e6, 1e6, 3, 1);
        const int points = p->addTab("Two points");
        p->addField(points, single("from", "From", "click a point", TopAbs_VERTEX));
        p->addField(points, single("to", "To", "click a point", TopAbs_VERTEX));
    };

    const auto& titles = opTitles();
    const QString title = op == Op::Primitive ? "New " + prim::kindName(myPrimKind).toLower() : titles.at(op);
    myOpTitle = title;
    {
        std::vector<QIcon> channelIcons;
        for (int i = 0; i < kChannels; ++i) channelIcons.push_back(icons::channel(i + 1, gTheme.channels[i]));
        OpPanel::setChannelIcons(channelIcons);
    }
    auto* p = new OpPanel(title, [this] {
        std::vector<std::pair<TopoDS_Shape, QString>> inputs;
        for (const SubShape& s : selectionInOrder()) inputs.emplace_back(s.shape, s.name);
        return inputs;
    });
    switch (op) {
        case Op::Point: {
            const int coords = p->addTab("Coordinates");
            p->addNumber(coords, "x", "X", 0, -1e6, 1e6, 3, 1);
            p->addNumber(coords, "y", "Y", 0, -1e6, 1e6, 3, 1);
            p->addNumber(coords, "z", "Z", 0, -1e6, 1e6, 3, 1);
            // Live (G only, issue 224: never by itself): the point under the cursor fills X, Y, Z until a click
            // fixes it (or a value is typed).
            myPointLive = false;
            for (const char* name : {"x", "y", "z"})
                if (auto* edit = p->findChild<NumberEdit*>(name))
                    connect(edit, &NumberEdit::edited, this, [this] {
                        if (!myPointLive || myProbeFilling) return;  // typed by the user: no longer live
                        myPointLive = false;
                        mySnapRefs = QJsonArray();
                        for (Viewer* v : myViews) v->setPointProbe(false);
                    });
            const int onEdge = p->addTab("On edge");
            p->addField(onEdge, {"edges", "Edges", "click connected edges (in order)", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                                 TopAbs_EDGE});
            p->addNumber(onEdge, "position", "Position (0..1)", 0.5, 0, 1, 4, 0.05);
            const int onFace = p->addTab("On face");
            p->addField(onFace, single("face", "Face", "click a face", TopAbs_FACE));
            p->addNumber(onFace, "u", "U (0..1)", 0.5, 0, 1, 4, 0.05);
            p->addNumber(onFace, "v", "V (0..1)", 0.5, 0, 1, 4, 0.05);
            myProbeFound = false;
            myProbePoint = gp::Origin();
            // A point selected before: its coordinates in X, Y, Z, not live (issue 120).
            {
                std::optional<gp_Pnt> start;
                for (const SubShape& sub : selectedSubShapes())
                    if (!start && sub.shape.ShapeType() == TopAbs_VERTEX) start = BRep_Tool::Pnt(TopoDS::Vertex(sub.shape));
                for (Part* q : selectedObjects())
                    if (!start && !q->shape.IsNull() && q->shape.ShapeType() == TopAbs_VERTEX)
                        start = BRep_Tool::Pnt(TopoDS::Vertex(q->shape));
                if (start) {
                    QString ignored;
                    p->setValues(QJsonObject{{"x", start->X()}, {"y", start->Y()}, {"z", start->Z()}}, &ignored);
                    myPointLive = false;
                }
            }
            break;
        }
        case Op::Edge: {
            p->addField(p->addTab("Points"), pointsList);
            const int fromFace = p->addTab("From face");
            p->addField(fromFace, {"faces", "Faces", "click faces", K::Set, {TopAbs_FACE}, TopAbs_FACE});
            p->addField(fromFace, single("through", "Through point", "optional", TopAbs_VERTEX));
            p->addChoice(fromFace, "iso", "Iso-line", {"U constant", "V constant"});
            p->addNumber(fromFace, "position", "Position (0..1)", 0.5, 0, 1, 4, 0.05);
            p->addOption(fromFace, "trim", "Trim to the face", true);
            break;
        }
        case Op::Wire: {
            const int edges = p->addTab("Edges");
            p->addField(edges, edgesList);
            p->addNumber(edges, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
            p->addNote(-1, "pieces");
            const int points = p->addTab("Points");
            p->addField(points, pointsList);
            p->addOption(points, "closed", "Closed (back to the first point)");
            break;
        }
        case Op::Face: {
            p->addField(p->addTab("Edges"), edgesList);
            p->addField(p->addTab("Points"), pointsList);
            // Tangent: on a contour of 3 or 4 edges, tangent to the faces given along the edges lying on them,
            // each edge with its strength (how far the tangency reaches into the face).
            const int tangent = p->addTab("Tangent");
            p->addField(tangent, {"contour", "Edges", "click 3 or 4 edges (a closed contour)", K::List, {TopAbs_EDGE}, TopAbs_EDGE});
            p->addField(tangent, {"supports", "Tangent to", "optional", K::Set, {TopAbs_FACE}, TopAbs_FACE});
            myTangentStrengths.clear();
            myTangentTable = new QTableWidget(0, 3);
            myTangentTable->setObjectName("strengths");
            myTangentTable->setHorizontalHeaderLabels({"Edge", "Tangent to", "Strength (0..1)"});
            myTangentTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
            myTangentTable->verticalHeader()->hide();
            myTangentTable->setMinimumHeight(myTangentTable->verticalHeader()->defaultSectionSize() * 5);
            connect(myTangentTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
                if (!item || item->column() != 2) return;
                double v = 1;
                if (!NumberEdit::evaluate(item->text(), v)) return;
                if (int(myTangentStrengths.size()) <= item->row()) myTangentStrengths.resize(size_t(item->row() + 1), 1.0);
                myTangentStrengths[size_t(item->row())] = v;
                QTimer::singleShot(0, this, [this] {
                    if (myOp == Op::Face && myOpPanel) updateOp();
                });
            });
            p->addRow(tangent, QString(), myTangentTable);
            // On a face (issue 119): its surface, bounded by new contours (edges / wires; not exactly on it: projected).
            const int onFace = p->addTab("On a face");
            p->addField(onFace, single("surfaceFace", "Face", "click the face (its surface)", TopAbs_FACE));
            p->addField(onFace, {"boundary", "Contour", "click edges or wires (closed; several: holes)", K::List,
                                 {TopAbs_EDGE, TopAbs_WIRE}, TopAbs_EDGE});
            break;
        }
        case Op::Shell:
        case Op::Solid:
            p->addField(-1, {"faces", "Faces", "click faces", K::List, {TopAbs_FACE, TopAbs_SHELL},
                             TopAbs_FACE});
            if (op == Op::Shell) {
                p->addNumber(-1, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
                p->addNote(-1, "pieces");
            }
            break;
        case Op::CompSolid:
            p->addField(-1, {"solids", "Solids", "click solids", K::List, {TopAbs_SOLID, TopAbs_COMPSOLID},
                             TopAbs_SOLID});
            p->addNumber(-1, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
            p->addNote(-1, "pieces");
            break;
        case Op::Compound:
            p->addField(-1, {"shapes", "Shapes", "click the shapes", K::List, {}, userMode, true});
            break;
        case Op::Block:
            p->addField(-1, single("bottom", "Bottom", "click a quadrangular face", TopAbs_FACE));
            p->addField(-1, single("top", "Top", "click the facing quadrangle", TopAbs_FACE));
            break;
        case Op::Filling:
            // Only edges / wires themselves: a bigger shape (a solid, a shell...) never gives all its edges (issue 170).
            p->addField(p->addTab("Edges"), {"edges", "Profiles", "click edges (in order)", K::List,
                                             {TopAbs_EDGE}, TopAbs_EDGE, false, false});
            p->addField(p->addTab("Wires"), {"wires", "Profiles", "click wires (in order)", K::List,
                                             {TopAbs_WIRE}, TopAbs_SHAPE, false, false});
            p->addOption(-1, "broken",
                         "A surface between each pair of profiles (otherwise one surface "
                         "through all of them)");
            break;
        case Op::Revolution:
            p->addField(-1, shapesField("click the shapes to revolve"));
            {  // the same two tabs as the rotation (wheel: 1°, Ctrl: 10°)
                const int axis = p->addTab("Axis");
                p->addField(axis, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
                p->addNumber(axis, "axisAngle", "Angle (°)", 0, -360, 360, 3, 1);
                const int typed = p->addTab("Point + direction");
                p->addField(typed, single("point", "Point", "click a point", TopAbs_VERTEX));
                p->addNumber(typed, "dirX", "DX", 0, -1e6, 1e6, 3, 1);
                p->addNumber(typed, "dirY", "DY", 0, -1e6, 1e6, 3, 1);
                p->addNumber(typed, "dirZ", "DZ", 1, -1e6, 1e6, 3, 1);
                p->addNumber(typed, "dirAngle", "Angle (°)", 0, -360, 360, 3, 1);
            }
            p->addOption(-1, "bothSides", "Both sides");
            // Pitch: the distance along the axis per turn (0: a plain revolution); the angle gives the
            // turns (720: two), its sign the hand (the former Helical extrusion).
            p->addNumber(-1, "pitch", "Pitch (per turn)", 0, -1e9, 1e9, 4, prim::baseSize() / 20);
            // Like the extrusion: the section scaled to this factor at the end, and turning about its own
            // center by this angle in all (both linear along the revolution).
            p->addNumber(-1, "scale", "Scale", 1, -1e6, 1e6, 4, 0.05);
            p->addNumber(-1, "turn", "Turning (°)", 0, -1e9, 1e9, 3, 5);
            break;
        case Op::Extrusion:
            p->addField(-1, shapesField("click the shapes to extrude"));
            p->addOption(-1, "bothSides", "Both sides");
            // The section scaled along the way: the factor reached at the end of the extrusion
            // (1: straight, below 1: narrowing, above 1: widening), linear in between.
            p->addNumber(-1, "scale", "Scale", 1, -1e6, 1e6, 4, 0.05);
            // Turning about the extrusion axis by this angle in all: by default the end section turned and
            // joined to the start by straight lines (issue 145); "Continuous" = at a constant rate (720: two turns).
            p->addNumberAndOption(-1, "turn", "Turning (°)", 0, 5, "continuousTurn", "Continuous");
            vectorTabs(p);
            {  // each face along its own normal (no vector to pick)
                const int normal = p->addTab("Normal");
                p->addNumber(normal, "normalDistance", "Distance", 0, -1e6, 1e6, 3, 1);
            }
            {  // along a path of edges (the former Sweep); the section turns with it unless kept
                const int path = p->addTab("Along path");
                p->addField(path, {"path", "Path", "click the path (edges, in order)", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                                   TopAbs_EDGE});
                p->addOption(path, "keepOrientation", "Keep orientation");
            }
            break;
        case Op::Fillet: {  // in place; a radius for all, or along each contour
            p->addField(-1, {"edges", "Edges", "click the edges to round", K::Set, {TopAbs_EDGE}, TopAbs_EDGE, true});
            const int uniform = p->addTab("Uniform radius");
            p->addNumber(uniform, "radius", "Radius", prim::baseSize() / 10, 1e-9, 1e9, 4, prim::baseSize() / 100);
            const int variable = p->addTab("Variable radius");
            p->addNumber(-1, "scale", "OCC factor", filletScale(), 1e-9, 1e9, 4, 10);
            myFilletTables = new QWidget;
            new QVBoxLayout(myFilletTables);
            myFilletTables->layout()->setContentsMargins(0, 0, 0, 0);
            p->addWidget(variable, myFilletTables);
            myFilletKeys.clear();
            myFilletRows.clear();
            myFilletEdited.clear();
            myContourRestore = QJsonArray();
            break;
        }
        case Op::Chamfer: {  // in place; a table per contour: one distance, two, or distance and angle
            p->addField(-1, {"edges", "Edges", "click the edges to chamfer", K::Set, {TopAbs_EDGE}, TopAbs_EDGE, true});
            const int tabs[3] = {p->addTab("Symmetric"), p->addTab("Two distances"), p->addTab("Distance and angle")};
            for (int k = 0; k < 3; ++k) {
                myChamferSides[k] = new QWidget;
                new QVBoxLayout(myChamferSides[k]);
                myChamferSides[k]->layout()->setContentsMargins(0, 0, 0, 0);
                p->addWidget(tabs[k], myChamferSides[k]);
            }
            const QString d = NumberEdit::format(prim::baseSize() / 10), half = NumberEdit::format(prim::baseSize() / 20);
            myChamferLast = {d, d, half, d, "45", false};
            p->addNumber(-1, "scale", "OCC factor", filletScale(), 1e-9, 1e9, 4, 10);
            myFilletKeys.clear();
            myChamferValues.clear();
            myContourRestore = QJsonArray();
            break;
        }
        case Op::Sew:  // one object: sewn in place (or a copy); several: a new object, the inputs kept
            p->addField(-1, {"shapes", "Shapes", "click the objects to sew", K::Set, {}, userMode, true});
            p->addNumber(-1, "tolerance", "Tolerance", prim::baseSize() * 1e-6, 0, 1e9, 6, prim::baseSize() * 1e-6);
            p->addOption(-1, "nonManifold", "Non-manifold");
            p->addNote(-1, "report");
            break;
        case Op::Split:  // whole objects, or some of their sub-shapes only
            p->addField(-1, {"shapes", "Shapes", "click the objects (or sub-shapes) to split", K::Set, {},
                             userMode, true});
            p->addField(p->addTab("With tools"), {"tools", "Tools", "click the cutting shapes", K::Set, {}, userMode});
            p->addTab("Between their parts");  // each compound: its shapes cut one another
            break;
        case Op::MergeEdges:  // edges in a chain (or a wire: its edges) made one edge (issue 204)
            p->addField(-1, {"edges", "Edges", "click the edges (or a wire)", K::Set, {TopAbs_EDGE}, TopAbs_EDGE});
            break;
        case Op::Boundary:  // each shape: its boundary (free ends, boundary wires, boundary shells)
            p->addField(-1, {"shapes", "Shapes", "click the wires / shells / compsolids", K::Set, {}, userMode, true, false});
            break;
        case Op::ReverseEdges:  // edges, or whole objects / sub-shapes for all their edges
            p->addField(-1, {"shapes", "Shapes", "click the edges / faces (or shapes: all of theirs)", K::Set, {},
                             userMode, true, false});
            break;
        case Op::Restore:  // each edge / face: its curve / surface between relative bounds
            p->addField(-1, {"shapes", "Shapes", "click the edges / faces", K::Set, {TopAbs_EDGE, TopAbs_FACE},
                             userMode, true});
            p->addNumber(-1, "uMin", "U min", 0, -1e6, 1e6, 4, 0.1);
            p->addNumber(-1, "uMax", "U max", 1, -1e6, 1e6, 4, 0.1);
            p->addNumber(-1, "vMin", "V min (faces)", 0, -1e6, 1e6, 4, 0.1);
            p->addNumber(-1, "vMax", "V max (faces)", 1, -1e6, 1e6, 4, 0.1);
            break;
        case Op::Projection: {
            p->addField(-1, {"shapes", "Shapes", "click the vertices / edges to project", K::Set,
                             {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_WIRE}, userMode, true});
            const int onFace = p->addTab("On a face");
            p->addField(onFace, single("face", "Face", "click the face", TopAbs_FACE));
            const int onEdge = p->addTab("On an edge");
            p->addField(onEdge, single("edge", "Edge", "click the edge (vertices only)", TopAbs_EDGE));
            break;
        }
        case Op::Sketch:
            p->addField(-1, single("plane", "Plane", "click a planar face", TopAbs_FACE));
            // Optional: the origin (by default the face's center, at the middle of its parameters), the directions.
            for (F f : {single("origin", "Origin", "optional: the face's center", TopAbs_VERTEX),
                        single("xdir", "X direction", "optional", TopAbs_EDGE),
                        single("ydir", "Y direction", "optional", TopAbs_EDGE)}) {
                f.secondary = true;
                p->addField(-1, f);
            }
            break;
        case Op::CutPlane: {  // (issue 173) a plane cutting the views where it is shown
            p->addField(-1, single("plane", "Plane", "click a planar face", TopAbs_FACE));
            {
                F point = single("point", "Point", "optional: the face's center", TopAbs_VERTEX);
                point.secondary = true;
                p->addField(-1, point);
            }
            p->addNumber(-1, "shift", "Shift", 0, -1e12, 1e12, 6, prim::baseSize() / 20);
            p->addNumber(-1, "angleU", "Rotation U (°)", 0, -1e6, 1e6, 4, 5);
            p->addNumber(-1, "angleV", "Rotation V (°)", 0, -1e6, 1e6, 4, 5);
            p->addOption(-1, "reversed", "Reversed", false);
            p->addOption(-1, "fill", "Fill", true);
            // The caps: hatched (lines in model units: they follow the zoom), or plain.
            p->addChoice(-1, "hatch", "Hatching", {"Lines", "Crossed", "Plain"});
            p->addNumber(-1, "spacing", "Hatch spacing", prim::baseSize() / 20, 1e-12, 1e12, 6, prim::baseSize() / 100);
            p->addNumber(-1, "hatchAngle", "Hatch angle (\u00b0)", 45, -1e6, 1e6, 4, 15);
            {  // the hatching last used (a new cutting plane starts with it; Edit gives the plane's own)
                auto settings = openSettings();
                QString ignored;
                if (settings->contains("cutPlane/hatch"))
                    p->setValues(QJsonObject{{"hatch", settings->value("cutPlane/hatch").toString()}}, &ignored);
                if (settings->contains("cutPlane/spacing")) p->setNumber("spacing", settings->value("cutPlane/spacing").toDouble());
                if (settings->contains("cutPlane/hatchAngle")) p->setNumber("hatchAngle", settings->value("cutPlane/hatchAngle").toDouble());
            }
            auto* show = new QToolButton;
            show->setObjectName("showCutPlane");
            show->setIcon(icons::cutPlane());
            show->setText("Show the plane");
            show->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            show->setCheckable(true);
            show->setChecked(myCutPlaneShown);
            connect(show, &QToolButton::toggled, this, [this](bool on) {
                myCutPlaneShown = on;
                updateOp();
            });
            p->addRow(-1, QString(), show, "showCutPlane");
            break;
        }
        case Op::Tangent: {  // (issue 205) a unit vector along an edge: at a position along it, or at a point
            p->addField(-1, single("edge", "Edge", "click an edge", TopAbs_EDGE));
            const int along = p->addTab("At a position");
            p->addNumber(along, "position", "Position (0 start, 1 end)", 0.5, -1e9, 1e9, 4, 0.1);
            const int at = p->addTab("At a point");
            p->addField(at, single("point", "Point", "click a point", TopAbs_VERTEX));
            break;
        }
        case Op::Normal: {
            p->addField(-1, single("face", "Face", "click a face", TopAbs_FACE));
            p->addTab("At the center");
            const int at = p->addTab("At a point");
            p->addField(at, single("point", "Point", "click a point",
                                   TopAbs_VERTEX));
            break;
        }
        case Op::Primitive: {
            // Tabs: one way each of placing it (typed coordinates, clicked points or an edge), its sizes
            // below them (common to the tabs); the clicked points secondary (O / OZ by default).
            const double b = prim::baseSize();
            const auto defs = prim::params(myPrimKind == PrimKind::Cone ? PrimKind::Cylinder : myPrimKind);
            auto point = [&](int tab, const QString& name, const QString& label, bool secondary) {
                OpPanel::FieldSpec f{name, label, "click a point", K::Single, {TopAbs_VERTEX}, TopAbs_VERTEX};
                f.secondary = secondary;
                p->addField(tab, f);
            };
            auto axisField = [&](int tab) {
                OpPanel::FieldSpec f{"axis", "Axis", "click a straight edge", K::Single, {TopAbs_EDGE}, TopAbs_EDGE};
                f.secondary = true;
                p->addField(tab, f);
            };
            auto coordinates = [&](int tab, const QString& what) {
                p->addNumber(tab, "x", what + " X", 0, -1e9, 1e9, 4, b / 10);
                p->addNumber(tab, "y", what + " Y", 0, -1e9, 1e9, 4, b / 10);
                p->addNumber(tab, "z", what + " Z", 0, -1e9, 1e9, 4, b / 10);
            };
            auto direction = [&](int tab) {
                p->addNumber(tab, "dirX", "Axis DX", 0, -1e9, 1e9, 4, 1);
                p->addNumber(tab, "dirY", "Axis DY", 0, -1e9, 1e9, 4, 1);
                p->addNumber(tab, "dirZ", "Axis DZ", 1, -1e9, 1e9, 4, 1);
            };
            auto param = [&](int tab, size_t i) {
                p->addNumber(tab, QString("p%1").arg(i), defs[i].label, defs[i].defaultValue, defs[i].minValue, 1e9, 4, b / 10);
            };
            if (myPrimKind == PrimKind::Box) {
                const int typed = p->addTab("Coordinates");
                coordinates(typed, "Corner");
                for (size_t i = 0; i < 3; ++i) param(typed, i);
                const int at = p->addTab("Point");
                point(at, "at", "Corner", true);
                for (size_t i = 0; i < 3; ++i) param(at, i);
                const int corners = p->addTab("Two points");
                point(corners, "corner1", "Corner", true);
                point(corners, "corner2", "Opposite corner", false);
                break;
            }
            if (myPrimKind == PrimKind::Sphere) {
                coordinates(p->addTab("Coordinates"), "Center");
                point(p->addTab("Point"), "at", "Center", true);
                param(-1, 0);
                p->setPrimary({"p0"});
                break;
            }
            if (myPrimKind == PrimKind::Torus) {
                const int typed = p->addTab("Coordinates");
                coordinates(typed, "Center");
                direction(typed);
                const int at = p->addTab("Point + axis");
                point(at, "at", "Center", true);
                axisField(at);
                param(-1, 0);
                param(-1, 1);
                p->setPrimary({"p0", "p1"});
                break;
            }
            // Cylinder (and cone: another top radius): the height in the tabs that do not give it.
            const int typed = p->addTab("Coordinates");
            coordinates(typed, "Base");
            direction(typed);
            param(typed, 1);
            const int at = p->addTab("Point + axis");
            point(at, "at", "Base center", true);
            axisField(at);
            param(at, 1);
            const int two = p->addTab("Two points");
            point(two, "from", "Base center", true);
            point(two, "to", "Top center", false);
            const int edge = p->addTab("Edge");
            p->addField(edge, {"edge", "Edge", "click a straight edge (base to top)", K::Single, {TopAbs_EDGE}, TopAbs_EDGE});
            param(-1, 0);
            // The top radius: the radius's until typed (a cylinder), another one makes a cone.
            p->addNumber(-1, "topRadius", "Top radius", defs[0].defaultValue, 0, 1e9, 4, b / 10);
            p->setPrimary({"p0", "p1"});
            {
                auto* radius = p->findChild<NumberEdit*>("p0");
                auto* top = p->findChild<NumberEdit*>("topRadius");
                auto typedTop = std::make_shared<bool>(false);
                if (radius && top) {
                    connect(top, &NumberEdit::edited, this, [typedTop] { *typedTop = true; });
                    connect(radius, &NumberEdit::textChanged, this, [radius, top, typedTop] {
                        if (*typedTop) return;
                        bool ok = false;
                        const double r = radius->value(&ok);
                        if (ok) {
                            QSignalBlocker block(top);
                            top->setValue(r);
                        }
                    });
                }
            }
            break;
        }
        case Op::Circle:
        case Op::Disk: {
            const int c = p->addTab("Center + radius");
            p->addField(c, single("center", "Center", "origin", TopAbs_VERTEX));
            p->addField(c, single("axis", "Normal", "Z", TopAbs_EDGE));
            p->addNumber(c, "radius", "Radius", prim::baseSize() / 2, 1e-9, 1e9, 4, prim::baseSize() / 10);
            const int t = p->addTab("Three points");
            p->addField(t, single("p1", "Point 1", "click a point", TopAbs_VERTEX));
            p->addField(t, single("p2", "Point 2", "click a point", TopAbs_VERTEX));
            p->addField(t, single("p3", "Point 3", "click a point", TopAbs_VERTEX));
            if (op == Op::Circle) p->addOption(-1, "filled", "Filled");  // a face (the former Disk)
            break;
        }
        case Op::Arc: {
            const int t = p->addTab("Three points");
            p->addField(t, single("start", "Start", "click a point", TopAbs_VERTEX));
            p->addField(t, single("middle", "Through", "click a point on the arc", TopAbs_VERTEX));
            p->addField(t, single("end", "End", "click a point", TopAbs_VERTEX));
            const int c = p->addTab("Center + two points");
            p->addField(c, single("center", "Center", "click the center", TopAbs_VERTEX));
            p->addField(c, single("from", "Start", "click the start point", TopAbs_VERTEX));
            p->addField(c, single("to", "Towards", "click a point giving the end direction", TopAbs_VERTEX));
            break;
        }
        case Op::Ellipse:
        case Op::EllipseArc: {
            p->addField(-1, single("center", "Center", "origin", TopAbs_VERTEX));
            p->addField(-1, single("axis", "Normal", "Z", TopAbs_EDGE));
            p->addField(-1, single("xAxis", "Major direction", "X", TopAbs_EDGE));
            p->addNumber(-1, "majorRadius", "Major radius", prim::baseSize() / 2, 0, 1e9, 4, prim::baseSize() / 10);
            p->addNumber(-1, "minorRadius", "Minor radius", prim::baseSize() / 4, 0, 1e9, 4, prim::baseSize() / 10);
            if (op == Op::EllipseArc) {
                p->addNumber(-1, "startAngle", "Start angle (°)", 0, -360, 360, 3, 1);
                p->addNumber(-1, "endAngle", "End angle (°)", 180, -360, 360, 3, 1);
            } else {
                p->addOption(-1, "filled", "Filled");  // a face
            }
            break;
        }
        case Op::Offset: {
            // Faces or shells (bigger shapes: their faces); later edges / wires too. Fill: the solid
            // between the shape and its offset (later: the face or shell between edges / wires).
            F shapes{"shapes", "Shapes", "click faces or shells", K::Set, {TopAbs_FACE, TopAbs_SHELL}, userMode, true};
            p->addField(-1, shapes);
            p->addNumber(-1, "distance", "Distance", prim::baseSize() / 10, -1e9, 1e9, 4, prim::baseSize() / 20);
            p->addOption(-1, "fill", "Fill");
            break;
        }
        case Op::Sweep:
            p->addField(-1, shapesField("click the profiles to sweep"));
            p->addField(-1, {"path", "Path", "click the path (edges, in order)", K::List, {TopAbs_EDGE, TopAbs_WIRE},
                             TopAbs_EDGE});
            break;
        case Op::Helix:
            p->addField(-1, shapesField("click the profiles"));
            p->addField(-1, single("origin", "Origin", "origin", TopAbs_VERTEX));
            p->addField(-1, single("axis", "Axis", "Z", TopAbs_EDGE));
            p->addNumber(-1, "pitch", "Pitch (per turn)", prim::baseSize() / 5, -1e9, 1e9, 4, prim::baseSize() / 20);
            p->addNumber(-1, "turns", "Turns", 3, 0, 1e6, 3, 1);
            p->addOption(-1, "leftHanded", "Left-handed");
            break;
        case Op::Plane: {
            // A square face: centered on a point, normal to a vector; or on a face
            // (its center, its normal).
            const int byNormal = p->addTab("Point + normal");
            F planePoint = single("point", "Point", "origin", TopAbs_VERTEX);
            planePoint.primary = true;  // (issue 181)
            p->addField(byNormal, planePoint);
            p->addField(byNormal, single("normal", "Normal", "click a straight edge", TopAbs_EDGE));
            const int onFace = p->addTab("On a face");
            p->addField(onFace, {"faces", "Faces", "click faces", K::Set, {TopAbs_FACE}, TopAbs_FACE});
            const int three = p->addTab("Three points");
            p->addField(three, single("point1", "Point 1", "click a point", TopAbs_VERTEX));
            p->addField(three, single("point2", "Point 2", "click a point", TopAbs_VERTEX));
            p->addField(three, single("point3", "Point 3", "click a point", TopAbs_VERTEX));
            p->addNumber(-1, "size", "Size", prim::baseSize(), 1e-9, 1e9, 4, prim::baseSize() / 10);
            break;
        }
        case Op::Rectangle: {
            const int dims = p->addTab("Dimensions");
            p->addField(dims, single("at", "Corner", "origin", TopAbs_VERTEX));
            p->addChoice(dims, "plane", "Plane", {"XY", "YZ", "ZX"});
            p->addNumber(dims, "width", "Width", prim::baseSize(), 1e-9, 1e9, 4, prim::baseSize() / 10);
            p->addNumber(dims, "height", "Height", prim::baseSize(), 1e-9, 1e9, 4, prim::baseSize() / 10);
            p->addOption(dims, "centered", "Centered on the point");
            // Two opposite corners (like the box): the rectangle in the axis plane they share (same Z: XY...).
            const int corners = p->addTab("Two points");
            p->addField(corners, single("corner1", "Corner 1", "click a point", TopAbs_VERTEX));
            p->addField(corners, single("corner2", "Corner 2", "click a point", TopAbs_VERTEX));
            p->addOption(-1, "filled", "Filled");  // a face; otherwise its outline (a wire)
            break;
        }
        case Op::MeasureDistance:
            p->addField(-1, single("from", "From", "click a point", TopAbs_VERTEX));
            p->addField(-1, single("to", "To", "click a point", TopAbs_VERTEX));
            p->addChoice(-1, "what", "Measure", {"Distance", "DX", "DY", "DZ"});
            break;
        case Op::MeasureAngle:
            p->addField(-1, single("edge1", "Edge 1", "click a straight edge", TopAbs_EDGE));
            p->addField(-1, single("edge2", "Edge 2", "click another straight edge", TopAbs_EDGE));
            break;
        case Op::MeasureRadius:
            p->addField(-1, single("arc", "Arc", "click an arc or a circle", TopAbs_EDGE));
            break;
        case Op::ClosestPoints:
            p->addField(-1, {"shape1", "Shape 1", "click a shape", K::Single, {}, userMode});
            p->addField(-1, {"shape2", "Shape 2", "click another shape", K::Single, {}, userMode});
            break;
        case Op::RemoveSubShapes:
        case Op::Detach: {
            F removed{"subShapes", "Sub-shapes", "click the sub-shapes", K::Set,
                      {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_WIRE, TopAbs_FACE, TopAbs_SHELL, TopAbs_SOLID},
                      userMode};
            removed.explode = false;
            p->addField(-1, removed);
            break;
        }
        case Op::AddSubShapes: {
            p->addField(-1, {"object", "Object", "click the object to add to", K::Single, {},
                             TopAbs_SHAPE});  // any whole object
            F added{"added", "Add", "click the shapes to add", K::Set, {}, userMode};
            added.explode = false;
            p->addField(-1, added);
            p->addOption(-1, "removeOriginals",
                         "Remove the added shapes from where they were (a moved object is deleted)",
                         true);
            break;
        }
        case Op::Fuse:
        case Op::Common:
            p->addField(-1, {"shapes", "Shapes", "click two shapes or more", K::Set, {}, userMode, true});
            break;
        case Op::Cut:
            p->addField(-1, shapesField("click the shapes to cut"));
            p->addField(-1, {"tools", "Tools", "click the shapes to remove", K::Set, {}, userMode});
            break;
        case Op::Scale: {
            // Whole objects: scaled in place; sub-shapes: scaled copies (a new object).
            p->addField(-1, {"shapes", "Shapes", "click the shapes to scale", K::Set, {}, userMode, true});
            p->addField(-1, single("center", "Center", "geometric center", TopAbs_VERTEX));
            const int uniform = p->addTab("Factor");
            p->addNumber(uniform, "factor", "Factor", 1, -1e6, 1e6, 4, 0.1);
            const int xyz = p->addTab("X, Y, Z");
            p->addNumber(xyz, "fx", "Factor X", 1, -1e6, 1e6, 4, 0.1);
            p->addNumber(xyz, "fy", "Factor Y", 1, -1e6, 1e6, 4, 0.1);
            p->addNumber(xyz, "fz", "Factor Z", 1, -1e6, 1e6, 4, 0.1);
            const int along = p->addTab("Along an axis");
            p->addField(along, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
            p->addNumber(along, "axisFactor", "Factor", 1, -1e6, 1e6, 4, 0.1);
            break;
        }
        case Op::Mirror: {
            // Whole objects: mirrored in place; sub-shapes: mirrored copies (a new object).
            p->addField(-1, {"shapes", "Shapes", "click the shapes to mirror", K::Set, {}, userMode, true});
            const int plane = p->addTab("Plane");
            p->addField(plane, single("plane", "Plane", "click a planar face", TopAbs_FACE));
            const int axis = p->addTab("Axis");
            p->addField(axis, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
            const int point = p->addTab("Point");
            p->addField(point, single("point", "Point", "click a point", TopAbs_VERTEX));
            break;
        }
        case Op::Translation: {
            p->addField(-1, shapesField("click the shapes to move"));
            vectorTabs(p);
            // Position (formerly Move to): the reference point (default: the geometric center) goes to
            // X, Y, Z (filled with the reference's position; a target point fills them).
            const double b = prim::baseSize();
            const int position = p->addTab("Position");
            p->addField(position, single("reference", "Reference", "geometric center", TopAbs_VERTEX));
            p->addField(position, single("target", "Target", "optional", TopAbs_VERTEX));
            p->addNumber(position, "x", "X", 0, -1e9, 1e9, 4, b / 10);
            p->addNumber(position, "y", "Y", 0, -1e9, 1e9, 4, b / 10);
            p->addNumber(position, "z", "Z", 0, -1e9, 1e9, 4, b / 10);
            myMoveToKey.clear();
            p->addInteger(-1, "repetitions", "Repetitions", 1);
            break;
        }
        case Op::MoveTo: {
            // The reference point (default: the geometric center) goes to X, Y, Z
            // (filled with the reference's position; a target point fills them).
            const double b = prim::baseSize();
            p->addField(-1, shapesField("click the shapes to move"));
            p->addField(-1, single("reference", "Reference", "geometric center", TopAbs_VERTEX));
            p->addField(-1, single("target", "Target", "optional", TopAbs_VERTEX));
            p->addNumber(-1, "x", "X", 0, -1e9, 1e9, 4, b / 10);
            p->addNumber(-1, "y", "Y", 0, -1e9, 1e9, 4, b / 10);
            p->addNumber(-1, "z", "Z", 0, -1e9, 1e9, 4, b / 10);
            myMoveToKey.clear();
            break;
        }
        case Op::Rotation: {
            p->addField(-1, shapesField("click the shapes to rotate"));
            const int axis = p->addTab("Axis");
            p->addField(axis, single("axis", "Axis", "click a straight edge", TopAbs_EDGE));
            p->addNumber(axis, "axisAngle", "Angle (°)", 0, -360, 360, 3, 1);
            const int typed = p->addTab("Point + direction");
            // Empty: the shapes' center (like the mouse mode).
            p->addField(typed, single("point", "Point", "geometric center", TopAbs_VERTEX));
            p->addNumber(typed, "dirX", "DX", 0, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirY", "DY", 0, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirZ", "DZ", 1, -1e6, 1e6, 3, 1);
            p->addNumber(typed, "dirAngle", "Angle (°)", 0, -360, 360, 3, 1);
            p->addInteger(-1, "repetitions", "Repetitions", 1);
            break;
        }
        case Op::Duplicate:
            p->addField(-1, shapesField("click the shapes to duplicate"));
            break;
        case Op::Transparency:
        case Op::Deflection: {
            F shapes{"shapes", "Shapes", "click objects", K::Set, {}, TopAbs_SHAPE, true};
            shapes.explode = false;
            p->addField(-1, shapes);
            const bool any = !lookTargets().empty();
            if (op == Op::Transparency) {  // from 0 (opaque) to 1 (issue 179)
                p->addNumber(-1, "value", "Transparency", any ? selectedLook(false) : 0.5, 0, 1, 2, 0.1);
            } else {  // precision level n = deviation coefficient 10^-n, by half levels
                const double coef = selectedLook(true);
                const double level = -std::log10(coef > 0 ? coef : gDefaultDeflection);
                p->addStepped(-1, "value", "Precision level", std::round(level * 2) / 2, 0.5);
                p->addNote(-1, "coefficient");
            }
            myLookOriginals.clear();
            myLookView = activeViewId();
            break;
        }
        case Op::Triangulate: {
            F shapes = shapesField("click objects or sub-shapes");
            shapes.explode = false;  // a sub-shape is meshed as itself
            p->addField(-1, shapes);
            myTriangulateShown.Nullify();
            myMeshedUnhighlighted = false;
            // Starts from the settings of the first selected object meshed before.
            meshview::Settings start;
            for (Part* q : lookTargets())
                if (!q->meshSettings.isEmpty()) {
                    start = meshview::Settings::fromJson(q->meshSettings);
                    break;
                }
            // One tab per mesher, its options (the same as the export options); a field is named
            // "mesher/option" (an option of every mesher is in each tab).
            const QJsonObject values = start.toJson();
            for (const QString& mesher : meshview::meshers()) {
                const int tab = p->addTab(mesher);
                for (const meshview::Option& o : meshview::options()) {
                    if (!o.forMesher(mesher)) continue;
                    const QString name = mesher + "/" + o.name;
                    using K = meshview::Option::Kind;
                    if (o.kind == K::Choice) p->addChoice(tab, name, o.label, o.items);
                    else if (o.kind == K::Check) p->addOption(tab, name, o.label, values[o.name].toBool());
                    else if (o.kind == K::Number) p->addNumber(tab, name, o.label, values[o.name].toDouble(), 0, 1e12, 6, 0);
                    else p->addStepped(tab, name, o.label, values[o.name].toDouble(), o.step);
                }
            }
            p->setCurrentTab(std::max(0, int(meshview::meshers().indexOf(start.mesher))));
            break;
        }
        case Op::ChangeColor: {
            F shapes = shapesField("click objects or sub-shapes");
            shapes.explode = false;  // an object is colored as a whole
            p->addField(-1, shapes);
            // Starts from the color of what is selected.
            QColor start = toQColor(defaultColor(PrimKind::Solid));
            const auto subs = selectedSubShapes();
            if (!subs.empty() && subs.front().part) {
                int index = 0;
                Part* owner = subShapeOwner(subs.front().shape, index);
                const Part::SubKey key{subs.front().shape.ShapeType(), index};
                start = owner && owner->subColors.count(key)
                            ? toQColor(fromRgb(owner->subColors.at(key)))
                            : toQColor(subs.front().part->color);
            } else if (const auto parts = selectedObjects(); !parts.empty()) {
                start = toQColor(parts.front()->color);
            }
            p->addColor(-1, "color", "Color", start);
            // The material (of the objects: their sub-shapes' objects), the first one's shown.
            const auto targets = lookTargets();
            const Part* first = targets.empty() ? nullptr : targets.front();
            auto initial = [first](int i) { return first ? materialValue(*first, i) : gDefaultMaterial[i]; };
            p->addNumber(-1, "reflection", "Reflection (0 matte, 1 mirror)", initial(0), 0, 1, 2, 0.05);
            p->addNumber(-1, "ambient", "Ambient (faces away from the light)", initial(1), 0, 1, 2, 0.05);
            p->addNumber(-1, "diffuse", "Diffuse (added facing the light)", initial(2), 0, 1, 2, 0.05);
            myColorOriginals.clear();
            break;
        }
    }
    p->finish();
    p->setChannels(myActiveChannel);  // its Set / List fields show the active channel
    myOp = op;
    // Every operation that can make a new object (or folder): its name can be
    // given (translation / rotation: copies of sub-shapes; Detach: the detached
    // object). Only those changing objects in place have none.
    // (In-place operations too: with "Make a copy" they make a new object.)
    const bool sketchPlane = op == Op::Sketch && mySketchPlaneEdited;  // (Edit: a sketch's plane, nothing made)
    const bool onlyChangesObjects =
        op == Op::ChangeColor || op == Op::Transparency || op == Op::Deflection || op == Op::Triangulate || sketchPlane;
    myOpFolder = nullptr;
    if (!onlyChangesObjects) {
        p->addNameField();
        p->addFolderField([this]() -> QString {
            const auto selected = myTree->selectedItems();
            if (selected.size() != 1) return {};  // a folder, an object or a label of the tree
            myOpFolder = selected.front();
            return myOpFolder->text(kColName);
        });
    }
    // In place by default: "Make a copy" leaves the objects as they are, the result
    // is a new object (moves: the objects stay, copies move).
    if (op == Op::Translation || op == Op::Rotation || op == Op::MoveTo || op == Op::Scale || op == Op::Mirror ||
        op == Op::Split || op == Op::Fillet || op == Op::Chamfer || op == Op::Sew || op == Op::RemoveSubShapes ||
        op == Op::AddSubShapes || op == Op::Cut || op == Op::ReverseEdges)
        // Add / Remove sub-shapes: never a copy by default (issue 104).
        p->addOption(-1, "copy", "Make a copy",
                     op == Op::AddSubShapes || op == Op::RemoveSubShapes ? false  // (Split: the default, issue 203)
                     : op == Op::Cut                                                        ? true  // as before (issue 169)
                                                                                            : gOptions.copy);
    // Split / Cut: the tools can go too (they were only there to cut), or be hidden meanwhile (issue 162).
    if (op == Op::Split || op == Op::Cut) p->addOption(-1, "deleteTools", "Delete tools", false);
    // Hide sources: the objects of Shapes hidden while the operation is open, as if hidden in the tree (the
    // white wireframe is Show original's, apart); objects moving themselves (no copy): unchecked, drawn at their start too.
    // (the sources: the first field's shapes, whatever its name: Shapes, Edges of fillets / chamfers...)
    if (!p->mainFieldName().isEmpty() && op != Op::ChangeColor && op != Op::Transparency && op != Op::Deflection &&
        op != Op::Triangulate && op != Op::CutPlane && !sketchPlane)
        // Unchecked by default: where the result lies over its sources, they are blind meanwhile (updateBlindSources).
        p->addOption(-1, "hideSources", "Hide sources", false);
    if (op == Op::Split || op == Op::Cut) p->addOption(-1, "hideTools", "Hide tools", false);  // after Hide sources
    // Hide parents (issue 234): the sources (not the tools) hidden once the result is made, when they stay (a new
    // object: Make a copy, Fuse...). Always checked where the result lies over them, else as in the Preferences.
    if (p->hasOption("hideSources"))
        p->addOption(-1, "hideParents", "Hide parents",
                     op == Op::Split || op == Op::ReverseEdges || op == Op::Restore || op == Op::Sew || op == Op::Fillet ||
                         op == Op::Chamfer || op == Op::Fuse || op == Op::Cut || op == Op::MergeEdges || gOptions.hideParents);
    // New wire / shell / compsolid / compound: their sources can go.
    if (op == Op::Wire || op == Op::Shell || op == Op::CompSolid || op == Op::Compound)
        p->addOption(-1, "deleteSources", "Delete the sources", gOptions.deleteSources);
    // The preview drawn over everything (not hidden by other objects): by
    // default for points and lines, not for surfaces and volumes (setOpResult).
    const bool lookOnly = op == Op::ChangeColor || op == Op::Transparency || op == Op::Deflection || op == Op::Triangulate ||
                          op == Op::CutPlane;  // (a cutting plane: its own preview, the cut)
    // The inputs drawn in thick white (updateInputMarker): every operation but
    // Change color (its colors are the feedback); this box hides them.
    // (not for the looks: color, transparency, precision, triangulation, issue 180; nor the primitives: nothing they are
    // made from to show)
    // (Show original is gone: the white inputs are drawn unless Hide sources is checked.)
    if (!lookOnly) {
        // Preview: off by itself when the inputs are big (Preferences: Preview limit);
        // OK computes the result anyway.
        // Duplicate, Detach, Add / Remove sub-shapes and the aggregates (wire, shell, compsolid,
        // compound): no preview by default (issue 102).
        const bool noPreview = op == Op::Duplicate || op == Op::Detach || op == Op::Wire || op == Op::Shell ||
                               op == Op::CompSolid || op == Op::Compound || op == Op::AddSubShapes ||
                               op == Op::RemoveSubShapes;
        myPreviewDefault = noPreview ? false : gOptions.preview;
        p->addOption(-1, "preview", "Preview", myPreviewDefault);
        p->addOption(-1, "onTop", "Preview on top", gOptions.onTop == 1);
        // What the preview shows: points, edges, faces (the preview only; the
        // object made gets its usual display).
        // Connections (issue 214): on by default where they are the point (wire, shell, compsolid, sewing; a wire's
        // vertices too), off otherwise.
        myPreviewDisplay = gOptions.previewDisplay & ~kShowConnections;
        if (op == Op::Wire || op == Op::Shell || op == Op::CompSolid || op == Op::Sew) myPreviewDisplay |= kShowConnections;
        if (op == Op::Wire) myPreviewDisplay |= kShowPoints;
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        const std::pair<int, const char*> flags[] = {
            {kShowPoints, "Points"}, {kShowEdges, "Edges"}, {kShowFaces, "Faces"}, {kShowConnections, "Connections"}};
        for (const auto& [flag, name] : flags) {
            auto* b = new QToolButton;
            b->setIcon(flag == kShowConnections ? icons::connections() : icons::displayFlag(flag));
            b->setToolTip(name);
            b->setObjectName(QString("preview%1").arg(name));
            b->setCheckable(true);
            b->setChecked(myPreviewDisplay & flag);
            const int f = flag;
            connect(b, &QToolButton::toggled, this, [this, f](bool on) {
                myPreviewDisplay = on ? myPreviewDisplay | f : myPreviewDisplay & ~f;
                updateOp();
            });
            h->addWidget(b);
        }
        // Above all (the former Preview on top): the preview drawn over everything else.
        {
            auto* above = new QToolButton;
            above->setObjectName("previewAboveAll");
            above->setIcon(icons::bringToFront());
            above->setToolTip("Above all: the preview drawn over everything");
            above->setCheckable(true);
            above->setChecked(p->option("onTop"));
            connect(above, &QToolButton::toggled, this, [this](bool on) {
                if (!myOpPanel || myOpPanel->option("onTop") == on) return;
                myOpPanel->setOption("onTop", on, true);
                emit myOpPanel->lookChanged("onTop");
            });
            h->addWidget(above);
            myPreviewAboveAll = above;
        }
        // Its level of detail (like Display precision: level n = coefficient
        // 10^-n, 3 = the default), for the preview only.
        myPreviewLevel = gOptions.previewLevel;
        h->addSpacing(6);
        h->addWidget(new QLabel("Detail"));
        auto* level = new NumberEdit(myPreviewLevel);
        level->setObjectName("previewLevel");
        level->setStep(0.5);
        level->setFixedWidth(level->fontMetrics().horizontalAdvance("8.8") + 12);  // (#.#: no blank)
        connect(level, &NumberEdit::edited, this, [this, level] {
            bool ok = false;
            const double v = level->value(&ok);
            if (!ok) return;  // red field: nothing changes
            myPreviewLevel = v;
            updateOp();
        });
        h->addWidget(level);
        for (int delta : {-1, 1}) {
            auto* b = new QToolButton;
            b->setText(delta < 0 ? QString::fromUtf8("\u2212") : QString("+"));
            b->setAutoRepeat(true);
            connect(b, &QToolButton::clicked, level, [level, delta] {
                bool ok = false;
                const double v = level->value(&ok);
                level->setValue(ok ? std::round(v * 2) / 2 + delta * 0.5 : 3);  // edited() follows; half levels
            });
            h->addWidget(b);
        }
        h->addStretch();
        p->addRow(-1, QString(), row, "Preview");  // (no label: the buttons right under the options, issue 214)
    }
    myOpPanel = p;
    myTransformDelta = gp_Trsf();
    myTransformed.clear();
    connect(p, &OpPanel::lookChanged, this, [this](const QString& name) {
        if (name == "showOriginal") {
            updateInputMarker();
            return;
        }
        // Preview on top checked while the preview is off: the preview on too (issue 212).
        if (myOpPanel && myOpPanel->option("onTop") && myOpPanel->hasOption("preview") && !myOpPanel->option("preview")) {
            myOpPanel->setOption("preview", true, true);
            updateOp();
        }
        // On top or not: the preview's layer only, nothing computed again.
        if (!myOpResult || !myOpPanel) return;
        const auto& ctx = myViewer->context();
        const Graphic3d_ZLayerId layer =
            myOpPanel->option("onTop") ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Default;
        for (const Handle(AIS_Shape)& o :
             {myOpResult->ais, myOpResult->edges, myOpResult->vertices, myOpResult->junctions, myOpResult->wireEnds})
            if (!o.IsNull() && ctx->IsDisplayed(o)) ctx->SetZLayer(o, layer);
        ctx->UpdateCurrentViewer();
    });
    connect(p, &OpPanel::changed, this, [this] {
        // The value typed shown first: a heavy preview then freezes with it in its field.
        if (QWidget* typed = QApplication::focusWidget()) typed->repaint();
        updateOp();
        tryStartMouseMode();  // (another tab, an axis given...)
    });
    // The main values (a distance, an angle, a radius, the dimensions...) stand out;
    // the secondary ones (scales of an extrusion, repetitions, positions...) do not.
    if (op == Op::Primitive) {  // its dimensions, not its position
        QStringList dimensions;
        for (int i = 0; i < 16; ++i) dimensions << QString("p%1").arg(i);
        p->setPrimary(dimensions);
    } else {
        QStringList primary{"dx", "dy", "dz", "distance", "normalDistance", "x", "y", "z", "position", "u", "v", "angle",
                            "radius", "factor", "fx", "fy", "fz", "axisFactor", "axisAngle", "dirAngle", "value", "width",
                            "uMin", "uMax", "vMin", "vMax",
                            "height", "majorRadius", "minorRadius", "startAngle", "endAngle", "pitch", "turns"};
        if (op == Op::Revolution) primary.removeAll("pitch");  // helical: secondary
        p->setPrimary(primary);
        if (op == Op::Sew) p->setPrimary({"tolerance"});
    }
    TopAbs_ShapeEnum tabType = selectedType;
    if (op == Op::Plane) {  // three points selected: the plane through them
        int points = 0, others = 0;
        for (const SubShape& s : selectedSubShapes()) ++(s.shape.ShapeType() == TopAbs_VERTEX ? points : others);
        for (Part* part : selectedParts()) ++(part->shape.ShapeType() == TopAbs_VERTEX ? points : others);
        if (points == 3 && others == 0) {
            p->setCurrentTab(2);
            tabType = TopAbs_SHAPE;
        }
    }
    // A value the mouse sets, typed (or stepped by the wheel), stops the mouse mode; the
    // other values (a direction...) are inputs like the shapes.
    static const QStringList mouseValues = {"dx", "dy", "dz", "distance", "normalDistance", "axisAngle", "dirAngle",
                                            "factor", "fx", "fy", "fz", "axisFactor"};
    for (NumberEdit* edit : p->findChildren<NumberEdit*>())
        if (mouseValues.contains(edit->objectName()))
            connect(edit, &NumberEdit::edited, this, [this] {
                if (myGrabbing) endGrab();
                mySnapRefs = QJsonArray();  // typed: no longer snapped
            });
    if (isInstantOp(op)) p->setValuesKeepField(true);  // (the values picked for the shapes being clicked)
    // A primitive's clicked points: O by default, its axis OZ (those of the Origin folder, if still there).
    if (op == Op::Primitive)
        for (QTreeWidgetItem* it : partItems()) {
            const Part* o = partOf(it);
            if (!o || !it->parent() || it->parent()->text(kColName) != "Origin") continue;
            if (o->name == "O")
                for (const char* field : {"at", "corner1", "from"})
                    if (p->fieldTab(field) != -2) p->setFieldShape(field, o->shape, o->name);
            if (o->name == "OZ" && p->fieldTab("axis") != -2) p->setFieldShape("axis", o->shape, o->name);
        }
    // Parametric: nothing deleting the inputs (Make a copy free: in place, the object changes, its parametric
    // children become out of date; only new objects are parametric).
    myMouseModeDone = false;
    // The mouse mode never starts by itself: G (Edit > Grab with the mouse, issue 224) asks for it.
    myMouseModeWanted = false;
    mySnapRefs = QJsonArray();
    p->updateTabOrder();  // primary fields and values, then the general ones, the secondary last
    openOperationPanel(p, tabType);
    updateOp();  // status (what to click), preview
    tryStartMouseMode();
}

/// Recomputes the result of the operation from the panel's inputs and values.
/// What Stop does to a computation (issue 116): the long OpenCascade algorithms ask it whether to go on; while one
/// runs, the window shows Stop (after a moment) and takes its clicks and Esc, nothing else.
class StopProgress : public Message_ProgressIndicator {
public:
    explicit StopProgress(MainWindow* window) : myWindow(window) {}
    Standard_Boolean UserBreak() override { return myWindow->myStopAsked; }
    void Show(const Message_ProgressScope&, const Standard_Boolean) override {
        if (QThread::currentThread() == qApp->thread()) myWindow->pollStop();  // (never from OpenCascade's threads)
    }

private:
    MainWindow* myWindow;
};

/// A computation that Stop can interrupt (the outermost one only).
struct ComputeScope {
    MainWindow* window;
    bool outer;
    explicit ComputeScope(MainWindow* w) : window(w), outer(!w->myComputing) {
        if (!outer) return;
        w->myComputing = true;
        w->myStopAsked = false;
        w->myLastStopPoll = 0;
        w->myComputeClock.start();
        build::setProgress(new StopProgress(w));
    }
    ~ComputeScope() {
        if (!outer) return;
        build::setProgress(nullptr);
        window->myComputing = false;
        if (window->myStopButton) window->myStopButton->hide();
    }
};

namespace {
/// While a computation runs: only Stop's clicks and Esc go through (Esc asks it to stop).
class StopFilter : public QObject {
public:
    StopFilter(QWidget* button, bool* stop) : myButton(button), myStop(stop) {}
    bool eventFilter(QObject* watched, QEvent* event) override {
        switch (event->type()) {
            case QEvent::KeyPress:
                if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) *myStop = true;
                return true;
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease:
            case QEvent::MouseButtonDblClick:
            case QEvent::MouseMove:
            case QEvent::Enter:
            case QEvent::Leave:
            case QEvent::HoverMove: {
                auto* w = qobject_cast<QWidget*>(watched);
                return !(w && (w == myButton || myButton->isAncestorOf(w)));
            }
            case QEvent::KeyRelease:
            case QEvent::ShortcutOverride:
            case QEvent::Shortcut:
            case QEvent::Wheel:
            case QEvent::ContextMenu:
            case QEvent::Drop:
            case QEvent::DragEnter:
            case QEvent::DragMove:
            case QEvent::Close:
                return true;
            default:
                return false;
        }
    }

private:
    QWidget* myButton;
    bool* myStop;
};
}  // namespace

void MainWindow::pollStop() {
    if (!myComputing || !myStopButton) return;
    const qint64 now = myComputeClock.elapsed();
    if (now - myLastStopPoll < 40) return;
    myLastStopPoll = now;
    if (now < 300) return;  // (short computations: nothing shown)
    if (myStopButton->isHidden()) {
        myStopButton->show();
        statusBar()->showMessage("Computing... (Stop or Esc: stop it)");
    }
    StopFilter filter(myStopButton, &myStopAsked);
    qApp->installEventFilter(&filter);
    QCoreApplication::processEvents();
    qApp->removeEventFilter(&filter);
}

void MainWindow::updateOp() {
    if (myComputing) {  // (asked again meanwhile: once it is done)
        myRecomputeWanted = true;
        return;
    }
    {
        ComputeScope scope(this);
        mySourcePreview = false;
        updateOpNow();
        // Result over the sources: no result yet (or an error), the preview is the sources themselves.
        if (!myStopAsked && myOpPanel && resultOverSources() && !myOpResult && myOpPanel->hasOption("preview") &&
            myOpPanel->option("preview")) {
            std::vector<TopoDS_Shape> sources;
            std::set<const Part*> seen;
            for (const TopoDS_Shape& s : myOpPanel->shapes(myOpPanel->mainFieldName())) {
                int index = 0;
                const Part* owner = wholePartOf(s);
                if (!owner) owner = subShapeOwner(s, index);
                if (owner && seen.insert(owner).second) sources.push_back(owner->shape);
            }
            if (!sources.empty()) {
                const QString status = myOpPanel->statusText();
                const bool isError = myOpPanel->statusIsError();
                setOpResult(PrimKind::Compound, "Preview", oneOrCompound(sources), {});
                myOpPanel->setStatus(status, isError);
                mySourcePreview = true;
            }
        }
    }
    updateBlindSources();
    if (myStopAsked) {  // stopped: no preview (it would be as slow again); OK computes the result
        myStopAsked = false;
        myRecomputeWanted = false;
        clearOpResult();
        if (myOpPanel && myOpPanel->hasOption("preview") && myOpPanel->option("preview"))
            myOpPanel->setOption("preview", false, true);
        QTimer::singleShot(0, this, [this] {  // (after the panel's own update for its Preview unchecked)
            if (myOpPanel) myOpPanel->setStatus("Stopped: the preview is off (OK computes the result).", true);
        });
        statusBar()->showMessage("Stopped.", 4000);
        dlog::write("operation", "stopped by the user");
        return;
    }
    if (myRecomputeWanted) {
        myRecomputeWanted = false;
        QTimer::singleShot(0, this, &MainWindow::updateOp);
    }
    syncPanelProxies();
}

bool MainWindow::resultOverSources() const {
    const Op op = myOp;
    return op == Op::Split || op == Op::ReverseEdges || op == Op::Restore || op == Op::Sew || op == Op::Fillet ||
           op == Op::Chamfer || op == Op::Fuse || op == Op::Cut || op == Op::MergeEdges;
}

void MainWindow::updateBlindSources() {
    std::set<int> blind;
    bool pickable = false;
    if (myOpPanel && resultOverSources() && myOpResult && !myQuietRemake &&
        !(myOpPanel->hasOption("hideSources") && myOpPanel->option("hideSources"))) {
        const QString main = myOpPanel->mainFieldName();
        for (const TopoDS_Shape& s : myOpPanel->shapes(main)) {
            int index = 0;
            const Part* owner = wholePartOf(s);
            if (!owner) owner = subShapeOwner(s, index);
            if (owner) blind.insert(owner->id);
        }
        // Clicks "blind" on them only while their sub-shapes are asked for: otherwise they let the clicks through.
        pickable = myOpPanel->activeFieldKey().startsWith(main + ":");
    }
    if (blind == myOpBlindParts && pickable == myBlindPickable) return;
    myOpBlindParts = blind;
    myBlindPickable = pickable;
    updateVisibility();
}

void MainWindow::syncPanelProxies() {
    if (!myOpPanel) return;
    if (myPreviewAboveAll) {
        QSignalBlocker block(myPreviewAboveAll);
        myPreviewAboveAll->setChecked(myOpPanel->option("onTop"));
    }
    if (myHideParentsBox)
        if (auto* box = myOpPanel->findChild<QCheckBox*>("hideParents")) {
            QSignalBlocker block(myHideParentsBox);
            myHideParentsBox->setChecked(box->isChecked());
            myHideParentsBox->setEnabled(box->isEnabled());
        }
}

void MainWindow::updateOpNow() {
    DLOG_SLOW("MainWindow::updateOp");
    if (myDescribing) return;  // (operationCatalog: no preview)
    // Planes (infinite): given to an operation that would change them, refused; elsewhere (a tool, a target...) a face
    // of their plane large enough for the other inputs.
    if (OpPanel* panel = myOpPanel) {
        auto planeOf = [this](const TopoDS_Shape& s) -> const Part* {
            for (const auto& up : myParts)
                if (!up->ghost && up->isPlane() && !up->shape.IsNull() && up->shape.IsSame(s)) return up.get();
            return nullptr;
        };
        const bool changesItsSources = myOp == Op::Split || myOp == Op::Cut || myOp == Op::Fuse || myOp == Op::Common ||
                                       myOp == Op::Fillet || myOp == Op::Chamfer || myOp == Op::Sew || myOp == Op::MergeEdges ||
                                       myOp == Op::Restore || myOp == Op::RemoveSubShapes || myOp == Op::AddSubShapes ||
                                       myOp == Op::Detach;
        if (changesItsSources)
            for (const TopoDS_Shape& s : panel->shapes(panel->mainFieldName()))
                if (const Part* plane = planeOf(s)) {
                    clearOpResult();
                    panel->setStatus(plane->name + " is a plane (infinite): " +
                                         (opTitles().count(myOp) ? opTitles().at(myOp) : QString("this operation")) +
                                         " cannot change it (make a face of it first: New face, Rectangle...).",
                                     true);
                    return;
                }
        Bnd_Box others;  // the other inputs: the plane must reach beyond them
        bool anyPlane = false;
        for (const OpPanel::FieldInputs& f : panel->visibleInputs())
            for (const TopoDS_Shape& s : panel->shapes(f.name)) {
                if (planeOf(s)) anyPlane = true;
                else if (!s.IsNull()) BRepBndLib::Add(s, others);
            }
        if (anyPlane)
            panel->setShapeFilter([planeOf, others](const TopoDS_Shape& s) -> TopoDS_Shape {
                if (!planeOf(s) || s.ShapeType() != TopAbs_FACE) return s;
                const TopoDS_Face face = TopoDS::Face(s);
                const BRepAdaptor_Surface surface(face, Standard_False);
                if (surface.GetType() != GeomAbs_Plane) return s;
                const gp_Pln pln = surface.Plane();
                Bnd_Box box = others;
                BRepBndLib::Add(face, box);
                double x0, y0, z0, x1, y1, z1;
                box.Get(x0, y0, z0, x1, y1, z1);
                const gp_Pnt middle((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
                const double half = std::max(prim::baseSize(), std::sqrt(box.SquareExtent()));
                double u = 0, v = 0;
                ElSLib::Parameters(pln, middle, u, v);
                TopoDS_Shape big = BRepBuilderAPI_MakeFace(pln, u - half, u + half, v - half, v + half).Shape();
                if (face.Orientation() == TopAbs_REVERSED) big.Reverse();
                return big;
            });
    }
    const auto noFilter = qScopeGuard([this] {
        if (myOpPanel) myOpPanel->setShapeFilter(nullptr);
    });
    myOpWarning.clear();
    scheduleKeyHints();
    // "Show original" toggled: the white inputs shown / hidden.
    // Hide sources toggled: the white inputs hidden / shown with them.
    if (myOpPanel && (myOpPanel->hasOption("hideSources") && myOpPanel->option("hideSources")) != !myShowOriginal) {
        myShowOriginal = !(myOpPanel->hasOption("hideSources") && myOpPanel->option("hideSources"));
        updateInputMarker();
    }
    OpPanel* p = myOpPanel;
    if (!p) return;
    // The marks of the last update gone; the view drawn once, whatever way this update ends.
    clearOpMarks();
    const auto redraw = qScopeGuard([this] { myViewer->context()->UpdateCurrentViewer(); });
    // Several shapes processed one by one: one result each (into a collection).
    myOpSeveral = (myOp == Op::Extrusion || myOp == Op::Revolution || myOp == Op::Duplicate || myOp == Op::Sweep ||
                   myOp == Op::Offset || myOp == Op::Boundary ||
                   myOp == Op::Helix ||
                   myOp == Op::Projection || myOp == Op::Restore || myOp == Op::Translation || myOp == Op::Rotation ||
                   myOp == Op::MoveTo) &&
                      p->shapes("shapes").size() > 1 ||
                  (myOp == Op::Plane && p->currentTab() == 1 && p->shapes("faces").size() > 1);
    myInPlace.clear();
    myInPlaceDeleted.clear();
    // Hide parents: only when the sources stay (Make a copy checked, where there is one).
    if (p->hasOption("hideParents") && p->hasOption("copy")) p->setOptionEnabled("hideParents", p->option("copy"));
    // Hide tools (issue 162) / Hide sources: their objects not drawn in the active view while the operation
    // is open (checked: hidden, nothing else). An object moving itself (translation... without copy) is the
    // preview: Hide sources unchecked, it is drawn at its start too.
    {
        std::set<int> hidden, ghosts;
        if (const Part* edited = partByUid(myRemakeEdited)) hidden.insert(edited->id);  // Edit: the preview instead
        if (const Part* edited = partByUid(mySketchPlaneEdited)) hidden.insert(edited->id);  // (a sketch's plane too)
        const bool quiet = myQuietRemake;  // Update: nothing hidden or shown
        const bool movesThemselves = (myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::MoveTo) &&
                                     !(p->hasOption("copy") && p->option("copy"));
        if (!quiet && movesThemselves && p->hasOption("hideSources") && !p->option("hideSources"))
            for (const TopoDS_Shape& t : p->shapes("shapes"))
                if (const Part* whole = wholePartOf(t)) ghosts.insert(whole->id);
        showStartGhosts(ghosts);
        const QString sourceField = p->mainFieldName().isEmpty() ? QString("shapes") : p->mainFieldName();
        for (const auto& [option, field] : {std::pair<QString, QString>{"hideTools", "tools"}, {"hideSources", sourceField}})
            if (!quiet && p->hasOption(option) && p->option(option))
                for (const TopoDS_Shape& t : p->shapes(field)) {
                    int index = 0;
                    Part* whole = wholePartOf(t);
                    if (!whole) whole = subShapeOwner(t, index);  // a sub-shape: its object
                    if (whole && !(movesThemselves && wholePartOf(t))) hidden.insert(whole->id);
                }
        if (hidden != myOpHiddenParts) {
            myOpHiddenParts = hidden;
            updateVisibility();
        }
    }
    // The preview: off by itself for big inputs (unless the box was clicked); off,
    // nothing is computed before OK (finishOperation asks for it then).
    // (While moving with the mouse, T / R / E / Scale, the preview stays: the
    // movement would be blind otherwise.)
    if (p->hasOption("preview")) {
        if (!p->optionTouched("preview")) {
            // The inputs' vertices, counted again only when the inputs change.
            const TopoDS_Shape inputs = p->inputsShape();
            QString key;
            for (TopoDS_Iterator it(inputs); it.More(); it.Next())
                key += QString::number(quintptr(it.Value().TShape().get()), 16) + ",";
            if (key != myPreviewCountKey) {
                TopTools_IndexedMapOfShape vertices;
                TopExp::MapShapes(inputs, TopAbs_VERTEX, vertices);
                myPreviewCountKey = key;
                myPreviewCount = vertices.Extent();
            }
            // An aggregating operation making new geometry (New wire from points: its edges) previews
            // like the others (issue 123); putting existing shapes together does not.
            const bool makesGeometry = myOp == Op::Wire && p->currentTab() == 1;
            const bool wanted = makesGeometry ? gOptions.preview : myPreviewDefault;
            p->setOption("preview", myGrabbing || (wanted && myPreviewCount <= gPreviewLimit));
        }
        if (!p->option("preview") && !myComputeOnOk) {
            clearOpResult();
            p->setStatus("Preview off: OK computes the result.", false);
            return;
        }
    }
    // A number field that is not a number: nothing until it is corrected.
    if (QString which; p->invalidNumber(&which)) {
        p->setStatus(which + ": not a number.", true);
        clearOpResult();
        if (myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::MoveTo) previewTransform(gp_Trsf());
        return;
    }
    if (myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::MoveTo) {
        updateTransformOp();
        return;
    }
    if (isInstantOp(myOp)) {
        updateInstantOp();
        return;
    }
    if (myOp == Op::Triangulate) {  // nothing to preview: OK meshes
        // A shape clicked: the panel shows what it is meshed with (its mesher's tab).
        const std::vector<TopoDS_Shape> clicked = p->shapes("shapes");
        // Meshed: the selection highlighted again as soon as the field changes.
        if (myMeshedUnhighlighted && (clicked.size() != myMeshedShapes.size() ||
                                      !std::equal(clicked.begin(), clicked.end(), myMeshedShapes.begin(),
                                                  [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return a.IsSame(b); }))) {
            myMeshedUnhighlighted = false;
            myViewer->context()->HilightSelected(Standard_True);
        }
        if (!clicked.empty() && !clicked.back().IsSame(myTriangulateShown)) {
            myTriangulateShown = clicked.back();
            if (const QJsonObject json = meshSettingsOf(clicked.back()); !json.isEmpty()) {
                const meshview::Settings settings = meshview::Settings::fromJson(json);
                const QJsonObject values = settings.toJson();
                for (const meshview::Option& o : meshview::options()) {
                    if (!o.forMesher(settings.mesher)) continue;
                    const QString name = settings.mesher + "/" + o.name;
                    if (o.kind == meshview::Option::Kind::Check) p->setOption(name, values[o.name].toBool());
                    else if (o.kind != meshview::Option::Kind::Choice) p->setNumber(name, values[o.name].toDouble());
                }
                p->setCurrentTab(std::max(0, int(meshview::meshers().indexOf(settings.mesher))));
            }
        }
        QString invalid;
        if (p->invalidNumber(&invalid)) p->setStatus(invalid + ": not a number.", true);
        else if (p->shapes("shapes").empty()) p->setStatus("Missing: Shapes.", false);
        else p->setStatus("OK meshes them.", false);
        return;
    }
    const int tab = p->currentTab();
    QString need, error, baseName;
    QString resultCopy;  // a measured value, every digit (the result's copy button)
    QStringList extra;
    TopoDS_Shape shape;
    PrimKind kind = PrimKind::Compound;
    std::unique_ptr<Part> custom;  // results that are not plain shapes (point, duplicate)
    auto pointsOf = [](const std::vector<TopoDS_Shape>& vertices) {
        std::vector<gp_Pnt> pts;
        for (const TopoDS_Shape& v : vertices) pts.push_back(pointOf(v));
        return pts;
    };
    // The same operation on each source shape: one result, or a compound.
    auto eachSource = [&](const std::function<TopoDS_Shape(const TopoDS_Shape&)>& make) {
        std::vector<TopoDS_Shape> results;
        for (const TopoDS_Shape& src : p->shapes("shapes")) {
            results.push_back(make(src));
            if (results.back().IsNull()) return TopoDS_Shape();
        }
        return oneOrCompound(results);
    };

    switch (myOp) {
        case Op::Point: {
            gp_Pnt point;
            bool ok = false;
            // Tabs: Coordinates (live at first: the point under the cursor), On edge, On face.
            if (tab == 0) {
                point.SetCoord(p->number("x"), p->number("y"), p->number("z"));
                ok = true;
                if (myPointLive) extra << "(hover a shape: Shift an edge, Ctrl a vertex; click to fix)";
            } else if (tab == 1) {
                if (p->shapes("edges").empty()) need = "Click an edge (or connected edges, in order).";
                else ok = build::pointOnEdges(p->shapes("edges"), p->number("position"), point, &error);
                extra << QString("(at %1)").arg(p->number("position"));
            } else {
                if (p->shape("face").IsNull()) need = "Click a face.";
                else ok = build::pointOnFace(p->shape("face"), p->number("u"), p->number("v"), point);
                extra << QString("(at u=%1 v=%2)").arg(p->number("u")).arg(p->number("v"));
            }
            for (Viewer* v : myViews) v->setPointProbe(tab == 0 && myPointLive, gSnapPixels);
            if (ok) {
                custom = std::make_unique<Part>();
                custom->kind = PrimKind::Point;
                custom->color = defaultColor(PrimKind::Point);
                custom->base = {point.X(), point.Y(), point.Z()};
                custom->setShape(custom->buildShape());
            }
            break;
        }
        case Op::Edge:
            kind = PrimKind::Edge;
            if (tab == 1) {  // iso-line of each face
                const bool uConstant = p->choice("iso") == 0;
                const auto faces = p->shapes("faces");
                if (faces.empty()) need = "Click faces.";
                BRep_Builder builder;
                TopoDS_Compound all;
                builder.MakeCompound(all);
                int count = 0;
                for (size_t i = 0; i < faces.size() && error.isEmpty(); ++i) {
                    double t = p->number("position");
                    // Through a point: the position of its projection on the face.
                    if (!p->shape("through").IsNull()) {
                        double u = 0, v = 0;
                        if (!build::faceParameters(faces[i], pointOf(p->shape("through")), u, v, &error)) break;
                        t = uConstant ? u : v;
                        if (i == 0) p->setNumber("position", t);  // shown (no change signal)
                    }
                    if (i == 0) extra << QString("(%1 = %2)").arg(uConstant ? "U" : "V").arg(t);
                    const TopoDS_Shape line = build::isoLine(faces[i], !uConstant, t, p->option("trim"), &error);
                    if (line.IsNull()) break;
                    // Several pieces (trimmed): each one an edge of the result.
                    if (line.ShapeType() == TopAbs_COMPOUND)
                        for (TopoDS_Iterator it(line); it.More(); it.Next(), ++count) builder.Add(all, it.Value());
                    else
                        builder.Add(all, line), ++count;
                }
                if (error.isEmpty() && count > 0)
                    shape = count == 1 ? TopoDS_Shape(TopoDS_Iterator(all).Value()) : TopoDS_Shape(all);
            } else if (p->shapes("points").size() < 2) {
                need = "Click two points (a segment) or more (a spline).";
            } else {
                shape = build::make(kind, p->shapes("points"), &error);
            }
            break;
        case Op::Wire:
            kind = PrimKind::Wire;
            if (tab == 0) {
                if (p->shapes("edges").empty()) need = "Click connected edges, in any order.";
                else shape = build::make(kind, p->shapes("edges"), &error, p->number("tolerance"));
            } else {
                const bool closed = p->option("closed");
                if (closed) extra << "(closed)";
                if (p->shapes("points").size() < 2) need = "Click two points or more (a polyline).";
                else shape = build::polyline(pointsOf(p->shapes("points")), closed, &error);
            }
            break;
        case Op::Face:
            kind = PrimKind::Face;
            if (tab == 2) {  // Tangent
                const auto edges = p->shapes("contour"), supports = p->shapes("supports");
                QStringList names, supportNames;
                for (const OpPanel::FieldInputs& f : p->visibleInputs()) {
                    if (f.name == "contour") names = f.names;
                    if (f.name == "supports") supportNames = f.names;
                }
                if (myTangentStrengths.size() < edges.size()) myTangentStrengths.resize(edges.size(), 1.0);
                std::vector<int> matched(edges.size(), -1);
                if (edges.size() < 3) need = "Click 3 or 4 edges forming a closed contour.";
                else shape = build::tangentFilling(edges, supports, myTangentStrengths, matched, &error);
                // The table: one row per edge, its support face (if any) and its strength.
                if (myTangentTable) {
                    QSignalBlocker block(myTangentTable);
                    myTangentTable->setRowCount(int(edges.size()));
                    for (int i = 0; i < int(edges.size()); ++i) {
                        auto* name = new QTableWidgetItem(i < names.size() ? names[i] : QString("Edge %1").arg(i + 1));
                        name->setFlags(Qt::ItemIsEnabled);
                        myTangentTable->setItem(i, 0, name);
                        const int m = size_t(i) < matched.size() ? matched[size_t(i)] : -1;
                        auto* support = new QTableWidgetItem(m >= 0 && m < supportNames.size() ? supportNames[m] : QString::fromUtf8("\u2014"));
                        support->setFlags(Qt::ItemIsEnabled);
                        myTangentTable->setItem(i, 1, support);
                        auto* strength = new QTableWidgetItem(NumberEdit::format(myTangentStrengths[size_t(i)]));
                        if (m < 0) strength->setFlags(Qt::ItemIsEnabled);  // (no support: no tangency to weigh)
                        myTangentTable->setItem(i, 2, strength);
                    }
                }
                break;
            }
            if (tab == 3) {  // on a face
                if (p->shape("surfaceFace").IsNull()) need = "Click the face (its surface).";
                else if (p->shapes("boundary").empty()) need = "Click the edges or wires of the contour.";
                else shape = build::faceOnFace(p->shape("surfaceFace"), p->shapes("boundary"), &error);
                break;
            }
            if (tab == 0 && p->shapes("edges").empty())
                need = "Click edges forming a closed planar contour.";
            else if (tab == 1 && p->shapes("points").size() < 3)
                need = "Click three points or more (in order).";
            else
                shape = build::make(kind, p->shapes(tab == 0 ? "edges" : "points"), &error);
            break;
        case Op::Shell:
        case Op::Solid:
            kind = myOp == Op::Shell ? PrimKind::Shell : PrimKind::Solid;
            if (p->shapes("faces").empty()) need = "Click faces.";
            else shape = build::make(kind, p->shapes("faces"), &error, myOp == Op::Shell ? p->number("tolerance") : 1e-6);
            break;
        case Op::CompSolid:
            kind = PrimKind::CompSolid;
            if (p->shapes("solids").empty()) need = "Click solids.";
            else shape = build::make(kind, p->shapes("solids"), &error, p->number("tolerance"));
            break;
        case Op::Compound:
            if (p->shapes("shapes").empty()) need = "Click the shapes.";
            else shape = build::make(PrimKind::Compound, p->shapes("shapes"), &error);
            break;
        case Op::Block:
            kind = PrimKind::Solid;
            baseName = "Block";
            if (p->shape("bottom").IsNull()) need = "Click the bottom face (a quadrangle).";
            else if (p->shape("top").IsNull()) need = "Click the top face (a quadrangle).";
            else shape = build::block(p->shape("bottom"), p->shape("top"), &error);
            break;
        case Op::Filling: {
            baseName = "Filling";
            const bool broken = p->option("broken");
            extra << (broken ? "(broken at each profile)" : "(smooth)");
            const auto profiles = p->shapes(tab == 0 ? "edges" : "wires");
            if (profiles.size() < 2) need = "Click two profiles or more, in order.";
            else shape = build::filling(profiles, !broken, &error);
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Revolution: {
            baseName = "Revolution";
            const double angle = p->number(tab == 0 ? "axisAngle" : "dirAngle");
            extra << QString("(%1°)").arg(angle);
            // The axis: an edge, or the point and the direction (an edge made of them).
            TopoDS_Shape axis = tab == 0 ? p->shape("axis") : TopoDS_Shape();
            if (tab == 1 && !p->shape("point").IsNull()) {
                const gp_Vec d(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
                const gp_Pnt at = pointOf(p->shape("point"));
                if (d.Magnitude() < 1e-12) error = "The direction is null.";
                else axis = BRepBuilderAPI_MakeEdge(at, at.Translated(d.Normalized() * prim::baseSize())).Shape();
            }
            if (p->shapes("shapes").empty()) need = "Click the shapes to revolve.";
            else if (!error.isEmpty()) break;
            else if (axis.IsNull()) need = tab == 0 ? "Click the axis (a straight edge)." : "Click the point of the axis.";
            else if (std::abs(angle) < 1e-9) error = "A revolution of 0° makes no shape.";
            else if ((std::abs(p->number("scale") - 1) > 0 || std::abs(p->number("turn")) > 0) &&
                     std::abs(p->number("pitch")) > 0)
                error = "A pitch with a scale or a turning: not possible yet.";
            else if (std::abs(p->number("scale") - 1) > 0 || std::abs(p->number("turn")) > 0) {
                if (std::abs(p->number("scale") - 1) > 0) extra << QString("(scale %1 at the end)").arg(p->number("scale"));
                if (std::abs(p->number("turn")) > 0) extra << QString("(turning %1°)").arg(p->number("turn"));
                shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::scaledRevolution(src, axis, angle, p->number("scale"), p->number("turn"), &error,
                                                   p->option("bothSides"));
                });
            } else if (std::abs(p->number("pitch")) > 0) {  // helical: along the axis by the pitch per turn
                const double pitch = p->number("pitch");
                extra << QString("(pitch %1)").arg(pitch);
                TopoDS_Vertex first, last;
                TopExp::Vertices(TopoDS::Edge(axis), first, last, Standard_True);  // oriented, like the revolution
                const gp_Pnt a = BRep_Tool::Pnt(first), b = BRep_Tool::Pnt(last);
                if (a.Distance(b) < 1e-12) error = "The axis has no length.";
                else {
                    const gp_Ax1 ax(a, gp_Dir(gp_Vec(a, b)));
                    double turns = std::abs(angle) / 360;
                    const bool left = angle < 0;
                    shape = eachSource([&](const TopoDS_Shape& src) {
                        TopoDS_Shape base = src;
                        double n = turns;
                        if (p->option("bothSides")) {  // from the shape screwed back, twice the turns
                            gp_Trsf turn, move;
                            turn.SetRotation(ax, -angle * M_PI / 180);
                            move.SetTranslation(gp_Vec(ax.Direction()) * (-pitch * turns));
                            base = BRepBuilderAPI_Transform(src, move * turn, Standard_True).Shape();
                            n = 2 * turns;
                        }
                        return build::helicalSweep(base, ax, pitch, n, left, &error);
                    });
                }
            } else
                shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::revolution(src, axis, angle, &error, p->option("bothSides"));
                });
            if (p->option("bothSides")) extra << "(both sides)";
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Extrusion: {
            baseName = "Extrusion";
            gp_Vec vector(0, 0, 0);
            // Scale S reached at the end: rate (S - 1) / length (build::scaledExtrusion: 1 + rate d);
            // both sides: 2 - S at the other end.
            const double endScale = p->number("scale");
            const bool scaled = std::abs(endScale - 1) > 0;
            if (scaled) extra << QString("(scale %1 at the end)").arg(endScale);
            const double turn = p->number("turn");
            if (std::abs(turn) > 0) extra << QString("(turning %1°)").arg(turn);
            auto extrude = [&](const TopoDS_Shape& src, const gp_Vec& v) {
                const double length = v.Magnitude();
                if (std::abs(turn) > 0 && length >= 1e-12 && p->option("continuousTurn"))  // an exact sweep
                    return build::twistedExtrusion(src, v, turn, endScale, &error, p->option("bothSides"));
                if ((!scaled && std::abs(turn) == 0) || length < 1e-12)
                    return build::extrusion(src, v, &error, p->option("bothSides"));
                // Linear: ruled between the start and the end section, scaled and turned (issue 145).
                const gp_XYZ rates = gp_XYZ(1, 1, 1) * ((endScale - 1) / length);
                return build::scaledExtrusion(src, v, rates, &error, p->option("bothSides"), turn);
            };
            if (tab == 0) {
                vector.SetCoord(p->number("dx"), p->number("dy"), p->number("dz"));
                if (vector.Magnitude() < 1e-9) error = "An extrusion of length 0 makes no shape.";
            } else if (tab == 1) {
                gp_Pnt start;
                if (p->shape("vector").IsNull()) need = "Click the vector (a straight edge).";
                else if (!edgeVector(p->shape("vector"), start, vector))
                    error = "The vector must be a straight edge.";
                else if (p->number("distance") != 0)
                    vector = vector.Normalized() * p->number("distance");
            } else if (tab == 2) {
                if (p->shape("from").IsNull()) need = "Click the start point.";
                else if (p->shape("to").IsNull()) need = "Click the end point.";
                else vector = gp_Vec(pointOf(p->shape("from")), pointOf(p->shape("to")));
            }
            if (tab == 4) {  // along a path (the former Sweep)
                const auto edges = p->shapes("path");
                if (p->shapes("shapes").empty()) need = "Click the profiles.";
                else if (edges.empty()) need = "Click the path.";
                if (!need.isEmpty()) break;
                TopoDS_Compound all;
                BRep_Builder builder;
                builder.MakeCompound(all);
                for (const TopoDS_Shape& e : edges) builder.Add(all, e);
                const TopoDS_Shape path = edges.size() == 1 ? edges.front() : TopoDS_Shape(all);
                const bool keep = p->option("keepOrientation");
                if (keep) extra << "(orientation kept)";
                shape = eachSource([&](const TopoDS_Shape& src) { return build::sweep(src, path, keep, &error); });
                if (!shape.IsNull()) kind = kindFor(shape);
                break;
            }
            if (tab == 3) {  // along each face's normal
                const double distance = p->number("normalDistance");
                extra << QString("(normal, %1)").arg(distance);
                if (p->shapes("shapes").empty()) need = "Click the faces to extrude.";
                else if (distance == 0) need = "Set the distance.";
                else shape = eachSource([&](const TopoDS_Shape& src) {
                    gp_Pnt origin;
                    gp_Dir normal;
                    if (src.ShapeType() != TopAbs_FACE) {
                        error = "Along the normal: faces only.";
                        return TopoDS_Shape();
                    }
                    if (!build::faceNormal(src, nullptr, origin, normal, &error)) return TopoDS_Shape();
                    return extrude(src, gp_Vec(normal) * distance);
                });
                if (!shape.IsNull()) kind = kindFor(shape);
                break;
            }
            if (p->shapes("shapes").empty()) need = "Click the shapes to extrude.";
            if (need.isEmpty() && error.isEmpty()) {
                extra << QString("(vector %1, %2, %3)").arg(vector.X()).arg(vector.Y()).arg(vector.Z());
                shape = eachSource([&](const TopoDS_Shape& src) { return extrude(src, vector); });
                if (p->option("bothSides")) extra << "(both sides)";
            }
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Scale: {
            baseName = "Scale";
            myInPlaceCopies.Nullify();
            if (p->shapes("shapes").empty()) need = "Click the shapes to scale.";
            if (!need.isEmpty()) break;
            // The point clicked, or each shape's own geometric center.
            const bool clicked = !p->shape("center").IsNull();
            const gp_Pnt given = clicked ? pointOf(p->shape("center")) : gp::Origin();
            auto centerOf = [&](const TopoDS_Shape& src) { return clicked ? given : build::centerOf({src}); };
            if (tab == 0) {
                const double f = p->number("factor");
                extra << QString("(factor %1)").arg(f);
                shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::scale(src, centerOf(src), f, f, f, &error);
                });
            } else if (tab == 1) {
                const double fx = p->number("fx"), fy = p->number("fy"), fz = p->number("fz");
                extra << QString("(factors %1, %2, %3)").arg(fx).arg(fy).arg(fz);
                shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::scale(src, centerOf(src), fx, fy, fz, &error);
                });
            } else {
                const double f = p->number("axisFactor");
                extra << QString("(factor %1 along the axis)").arg(f);
                gp_Pnt start;
                gp_Vec direction;
                if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
                else if (!edgeVector(p->shape("axis"), start, direction))
                    error = "The axis must be a straight edge.";
                else shape = eachSource([&](const TopoDS_Shape& src) {
                    return build::scaleAlong(src, centerOf(src), gp_Dir(direction), f, &error);
                });
            }
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Mirror: {
            baseName = "Mirror";
            myInPlaceCopies.Nullify();
            gp_Trsf mirror;
            if (p->shapes("shapes").empty()) need = "Click the shapes to mirror.";
            else if (tab == 0) {
                const TopoDS_Shape face = p->shape("plane");
                if (face.IsNull()) need = "Click the plane (a planar face).";
                else {
                    BRepAdaptor_Surface surface(TopoDS::Face(face));
                    if (surface.GetType() != GeomAbs_Plane) error = "The face is not planar.";
                    else mirror.SetMirror(surface.Plane().Position().Ax2());
                }
            } else if (tab == 1) {
                gp_Pnt start;
                gp_Vec direction;
                if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
                else if (!edgeVector(p->shape("axis"), start, direction)) error = "The axis must be a straight edge.";
                else mirror.SetMirror(gp_Ax1(start, gp_Dir(direction)));
            } else {
                if (p->shape("point").IsNull()) need = "Click the point.";
                else mirror.SetMirror(pointOf(p->shape("point")));
            }
            if (!need.isEmpty() || !error.isEmpty()) break;
            shape = eachSource([&](const TopoDS_Shape& src) {
                try {
                    return BRepBuilderAPI_Transform(src, mirror, Standard_True).Shape();
                } catch (const Standard_Failure& e) {
                    error = QString("OpenCascade error: %1").arg(e.GetMessageString());
                    return TopoDS_Shape();
                }
            });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Restore: {
            baseName = "Restored";
            if (p->shapes("shapes").empty()) need = "Click the edges or faces.";
            else shape = eachSource([&](const TopoDS_Shape& src) {
                return src.ShapeType() == TopAbs_FACE
                           ? build::restoreFace(src, p->number("uMin"), p->number("uMax"), p->number("vMin"),
                                                p->number("vMax"), &error)
                           : build::restoreEdge(src, p->number("uMin"), p->number("uMax"), &error);
            });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Projection: {
            baseName = "Projection";
            const TopoDS_Shape target = p->shape(tab == 0 ? "face" : "edge");
            if (p->shapes("shapes").empty()) need = "Click the vertices or edges to project.";
            else if (target.IsNull()) need = tab == 0 ? "Click the face." : "Click the edge.";
            else shape = eachSource([&](const TopoDS_Shape& src) {
                return build::projection(src, target, &error);
            });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Sketch: {
            // The sketch's plane (that of the face, on its outer side) and origin (the
            // point brought onto it); its X and Y axes shown.
            mySketchPlaneChoice.reset();
            const TopoDS_Shape face = p->shape("plane");
            const TopoDS_Shape origin = p->shape("origin");
            if (face.IsNull()) need = "Click a planar face.";
            else {
                gp_Ax3 plane;
                if (!sketchPlaneFrom(face, origin, p->shape("xdir"), p->shape("ydir"), plane, error)) break;
                const gp_Pnt onPlane = plane.Location();
                mySketchPlaneChoice = plane;
                if (const Part* edited = partByUid(mySketchPlaneEdited)) {  // Edit: the sketch itself, on the new plane
                    sketch::Sketch moved;
                    if (sketch::fromJson(edited->sketch, moved) && !moved.elements.empty()) {
                        moved.plane = plane;
                        QString why;
                        shape = sketch::build(moved, &why);
                        if (!shape.IsNull()) {
                            kind = PrimKind::Compound;
                            baseName = "Sketch";
                            break;
                        }
                    }
                }
                {
                    const double length = prim::baseSize() * 0.4;
                    TopoDS_Compound axes;
                    BRep_Builder b;
                    b.MakeCompound(axes);
                    b.Add(axes, BRepBuilderAPI_MakeEdge(onPlane, onPlane.Translated(gp_Vec(plane.XDirection()) * length)).Shape());
                    b.Add(axes, BRepBuilderAPI_MakeEdge(onPlane, onPlane.Translated(gp_Vec(plane.YDirection()) * length * 0.6)).Shape());
                    shape = axes;
                    kind = PrimKind::Compound;
                    baseName = "Sketch";
                }
            }
            break;
        }
        case Op::CutPlane: {
            // Through the point (by default the face's center, at the middle of its parameters), shifted along
            // the normal, turned about its lines U = 0.5 and V = 0.5; its normal: the side kept.
            if (p->shape("plane").IsNull()) {
                need = "Click a planar face.";
                break;
            }
            gp_Pnt at;
            gp_Ax3 frame;
            double half = 0;
            if (!cutPlaneStart(p->shape("plane"), p->shape("point"), at, frame, half)) {
                error = "The plane must be a planar face.";
                break;
            }
            const gp_Dir normal = frame.Direction();
            gp_Ax3 cut(at.Translated(gp_Vec(normal) * p->number("shift")), normal, frame.XDirection());
            const double toRad = M_PI / 180;
            cut.Rotate(gp_Ax1(cut.Location(), cut.YDirection()), p->number("angleU") * toRad);  // about U = 0.5 (along V)
            cut.Rotate(gp_Ax1(cut.Location(), cut.XDirection()), p->number("angleV") * toRad);  // about V = 0.5 (along U)
            if (p->option("reversed")) cut.ZReverse();
            const TopoDS_Shape square = BRepBuilderAPI_MakeFace(gp_Pln(cut), -half, half, -half, half).Shape();
            custom = std::make_unique<Part>();
            custom->kind = PrimKind::CutPlane;
            Quantity_Color::ColorFromHex("#e04cb8", custom->color);
            custom->setShape(square);
            baseName = "CuttingPlane";
            break;
        }
        case Op::Tangent: {
            gp_Pnt origin, at;
            gp_Dir tangent;
            const bool atPoint = tab == 1;
            if (p->shape("edge").IsNull()) need = "Click an edge.";
            else if (atPoint && p->shape("point").IsNull()) need = "Click the point.";
            else {
                if (atPoint) at = pointOf(p->shape("point"));
                if (build::edgeTangent(p->shape("edge"), atPoint ? &at : nullptr, p->number("position"), origin, tangent,
                                       &error)) {
                    custom = std::make_unique<Part>();  // a unit vector object
                    custom->kind = PrimKind::Vector;
                    custom->color = defaultColor(PrimKind::Vector);
                    custom->base = {origin.X(), origin.Y(), origin.Z()};
                    custom->params = {tangent.X(), tangent.Y(), tangent.Z()};
                    custom->setShape(custom->buildShape());
                    baseName = "Tangent";
                }
            }
            break;
        }
        case Op::Normal: {
            gp_Pnt origin, at;
            gp_Dir normal;
            const bool atPoint = tab == 1;
            if (p->shape("face").IsNull()) need = "Click a face.";
            else if (atPoint && p->shape("point").IsNull()) need = "Click the point.";
            else {
                if (atPoint) at = pointOf(p->shape("point"));
                if (build::faceNormal(p->shape("face"), atPoint ? &at : nullptr, origin, normal, &error)) {
                    custom = std::make_unique<Part>();  // a unit vector object
                    custom->kind = PrimKind::Vector;
                    custom->color = defaultColor(PrimKind::Vector);
                    custom->base = {origin.X(), origin.Y(), origin.Z()};
                    custom->params = {normal.X(), normal.Y(), normal.Z()};
                    custom->setShape(custom->buildShape());
                    baseName = "Normal";
                }
            }
            break;
        }
        case Op::Primitive: {
            custom = std::make_unique<Part>();
            custom->kind = myPrimKind == PrimKind::Cone ? PrimKind::Cylinder : myPrimKind;
            const QString tabName = p->currentTabLabel();
            const bool typed = tabName == "Coordinates";
            // Where it stands: typed, or the point clicked (O when left empty).
            gp_Pnt at = typed ? gp_Pnt(p->number("x"), p->number("y"), p->number("z"))
                              : p->shape("at").IsNull() ? gp::Origin() : pointOf(p->shape("at"));
            for (size_t i = 0; i < prim::params(custom->kind).size(); ++i)
                custom->params[i] = p->number(QString("p%1").arg(i));
            gp_Vec d(0, 0, 1);  // its axis (cylinder, cone, torus)
            if (typed) d = gp_Vec(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
            else if (!p->shape("axis").IsNull()) {
                gp_Pnt start;
                if (!edgeVector(p->shape("axis"), start, d)) error = "The axis must be a straight edge.";
            }
            if (custom->kind == PrimKind::Box && tabName == "Two points") {  // two opposite corners
                if (p->shape("corner2").IsNull()) {
                    custom.reset();
                    need = "Click the opposite corner.";
                    break;
                }
                const gp_Pnt a = p->shape("corner1").IsNull() ? gp::Origin() : pointOf(p->shape("corner1"));
                const gp_Pnt c = pointOf(p->shape("corner2"));
                at = gp_Pnt(std::min(a.X(), c.X()), std::min(a.Y(), c.Y()), std::min(a.Z(), c.Z()));
                custom->params[0] = std::abs(c.X() - a.X());
                custom->params[1] = std::abs(c.Y() - a.Y());
                custom->params[2] = std::abs(c.Z() - a.Z());
            }
            if (custom->kind == PrimKind::Cylinder) {
                // Two points / an edge: the base, the axis and the height from them.
                if (tabName == "Two points" || tabName == "Edge") {
                    gp_Pnt from, to;
                    if (tabName == "Two points") {
                        if (p->shape("to").IsNull()) need = "Click the top center.";
                        else {
                            from = p->shape("from").IsNull() ? gp::Origin() : pointOf(p->shape("from"));
                            to = pointOf(p->shape("to"));
                        }
                    } else if (p->shape("edge").IsNull()) need = "Click a straight edge (base to top).";
                    else if (gp_Vec v; !edgeVector(p->shape("edge"), from, v)) error = "The edge must be straight.";
                    else to = from.Translated(v);
                    if (!need.isEmpty() || !error.isEmpty()) {
                        custom.reset();
                        break;
                    }
                    at = from;
                    d = gp_Vec(from, to);
                    custom->params[1] = d.Magnitude();
                }
                // Another top radius: a cone.
                const double r = custom->params[0], top = p->number("topRadius"), h = custom->params[1];
                if (std::abs(top - r) > 1e-9 * std::max(1.0, r)) {
                    custom->kind = PrimKind::Cone;
                    custom->params = {r, top, h};
                }
            }
            custom->color = defaultColor(custom->kind);
            custom->base = {at.X(), at.Y(), at.Z()};
            // Cylinder, cone, torus: along their axis, a rotation of their placement about the base point.
            if (custom->kind == PrimKind::Cylinder || custom->kind == PrimKind::Cone || custom->kind == PrimKind::Torus) {
                if (error.isEmpty() && d.Magnitude() < 1e-12) error = "The axis direction is null.";
                if (!error.isEmpty()) {
                    custom.reset();
                    break;
                }
                const gp_Dir dir(d);
                gp_Trsf turn;
                if (dir.IsOpposite(gp::DZ(), 1e-12)) turn.SetRotation(gp_Ax1(at, gp::DX()), M_PI);
                else if (!dir.IsEqual(gp::DZ(), 1e-12))
                    turn.SetRotation(gp_Ax1(at, gp::DZ().Crossed(dir)), gp::DZ().Angle(dir));
                custom->placement = turn;
            }
            try {
                custom->setShape(custom->buildShape());
            } catch (const Standard_Failure&) {
                custom.reset();
            }
            if (!custom || custom->shape.IsNull()) {
                custom.reset();
                error = "These values do not make a valid shape.";
            }
            break;
        }
        case Op::Circle:
        case Op::Disk: {
            kind = myOp == Op::Circle ? PrimKind::Edge : PrimKind::Face;
            TopoDS_Shape curve;
            if (tab == 0) {
                const gp_Pnt center = p->shape("center").IsNull() ? gp::Origin() : pointOf(p->shape("center"));
                gp_Dir normal = gp::DZ();
                gp_Pnt start;
                gp_Vec along;
                if (!p->shape("axis").IsNull()) {
                    if (edgeVector(p->shape("axis"), start, along)) normal = gp_Dir(along);
                    else error = "The normal must be a straight edge.";
                }
                if (error.isEmpty()) curve = build::circle(center, normal, p->number("radius"), &error);
            } else if (p->shape("p1").IsNull() || p->shape("p2").IsNull() || p->shape("p3").IsNull()) {
                need = "Click three points.";
            } else {
                curve = build::circle3(pointOf(p->shape("p1")), pointOf(p->shape("p2")),
                                       pointOf(p->shape("p3")), &error);
            }
            const bool filled = myOp == Op::Disk || (p->hasOption("filled") && p->option("filled"));
            if (!curve.IsNull()) shape = filled ? build::faceOf(curve, &error) : curve;
            kind = filled ? PrimKind::Face : PrimKind::Edge;
            baseName = filled ? "Disk" : "Circle";
            break;
        }
        case Op::Arc: {
            kind = PrimKind::Edge;
            baseName = "Arc";
            const char* names[2][3] = {{"start", "middle", "end"}, {"center", "from", "to"}};
            std::vector<gp_Pnt> pts;
            for (const char* n : names[tab == 1 ? 1 : 0])
                if (!p->shape(n).IsNull()) pts.push_back(pointOf(p->shape(n)));
            if (pts.size() < 3) need = "Click the three points.";
            else shape = tab == 0 ? build::arc3(pts[0], pts[1], pts[2], &error)
                                  : build::arcCenter(pts[0], pts[1], pts[2], &error);
            break;
        }
        case Op::Ellipse:
        case Op::EllipseArc: {
            kind = PrimKind::Edge;
            baseName = myOp == Op::Ellipse ? "Ellipse" : "EllipseArc";
            const gp_Pnt center = p->shape("center").IsNull() ? gp::Origin() : pointOf(p->shape("center"));
            gp_Vec normal(0, 0, 1), x(1, 0, 0);
            gp_Pnt start;
            if (!p->shape("axis").IsNull() && !edgeVector(p->shape("axis"), start, normal))
                error = "The normal must be a straight edge.";
            if (!p->shape("xAxis").IsNull() && !edgeVector(p->shape("xAxis"), start, x))
                error = "The major direction must be a straight edge.";
            if (error.isEmpty())
                shape = myOp == Op::Ellipse
                            ? build::ellipse(center, gp_Dir(normal), gp_Dir(x), p->number("majorRadius"),
                                             p->number("minorRadius"), &error)
                            : build::ellipseArc(center, gp_Dir(normal), gp_Dir(x), p->number("majorRadius"),
                                                p->number("minorRadius"), p->number("startAngle"), p->number("endAngle"),
                                                &error);
            if (!shape.IsNull() && myOp == Op::Ellipse && p->hasOption("filled") && p->option("filled")) {
                shape = build::faceOf(shape, &error);  // filled: a face
                kind = PrimKind::Face;
            }
            break;
        }
        case Op::Offset: {
            baseName = "Offset";
            if (p->shapes("shapes").empty()) {
                need = "Click faces or shells.";
                break;
            }
            shape = eachSource([&](const TopoDS_Shape& src) {
                return build::offset(src, p->number("distance"), p->option("fill"), &error);
            });
            if (!shape.IsNull()) kind = kindFor(shape);
            break;
        }
        case Op::Sweep:
        case Op::Helix: {
            baseName = myOp == Op::Sweep ? "Sweep" : "Helix";
            const auto sources = p->shapes("shapes");
            if (sources.empty()) {
                need = "Click the profiles.";
                break;
            }
            TopoDS_Shape path;
            gp_Ax1 axis(gp::Origin(), gp::DZ());
            if (myOp == Op::Sweep) {
                const auto edges = p->shapes("path");
                if (edges.empty()) {
                    need = "Click the path.";
                    break;
                }
                TopoDS_Compound all;
                BRep_Builder builder;
                builder.MakeCompound(all);
                for (const TopoDS_Shape& e : edges) builder.Add(all, e);
                path = edges.size() == 1 ? edges.front() : TopoDS_Shape(all);
            } else {
                gp_Pnt origin = p->shape("origin").IsNull() ? gp::Origin() : pointOf(p->shape("origin"));
                gp_Vec direction(0, 0, 1);
                if (!p->shape("axis").IsNull()) {
                    gp_Pnt start;
                    if (!edgeVector(p->shape("axis"), start, direction)) {
                        error = "The axis must be a straight edge.";
                        break;
                    }
                    if (p->shape("origin").IsNull()) origin = start;  // on the axis
                }
                axis = gp_Ax1(origin, gp_Dir(direction));
            }
            std::vector<TopoDS_Shape> results;
            for (const TopoDS_Shape& src : sources) {
                const TopoDS_Shape r = myOp == Op::Sweep
                                           ? build::sweep(src, path, false, &error)
                                           : build::helicalSweep(src, axis, p->number("pitch"), p->number("turns"),
                                                                 p->option("leftHanded"), &error);
                if (r.IsNull()) break;
                results.push_back(r);
            }
            if (!error.isEmpty()) break;
            shape = oneOrCompound(results);
            kind = kindFor(shape);
            break;
        }
        case Op::Plane: {
            kind = PrimKind::Face;
            baseName = "Plane";
            gp_Pnt center;
            gp_Vec normal;
            if (tab == 0) {
                center = p->shape("point").IsNull() ? gp::Origin() : pointOf(p->shape("point"));
                gp_Pnt start;
                if (p->shape("normal").IsNull()) need = "Click the normal (a straight edge).";
                else if (!edgeVector(p->shape("normal"), start, normal)) error = "The normal must be a straight edge.";
            } else if (tab == 2) {
                for (const char* name : {"point1", "point2", "point3"})
                    if (need.isEmpty() && p->shape(name).IsNull())
                        need = QString("Click point %1.").arg(QString(name).back());
                if (need.isEmpty())
                    shape = build::planeThroughPoints(pointOf(p->shape("point1")), pointOf(p->shape("point2")),
                                                      pointOf(p->shape("point3")), p->number("size"), &error);
                break;
            } else if (p->shapes("faces").empty()) {
                need = "Click faces.";
            } else {  // a plane on each face (its center, its normal)
                std::vector<TopoDS_Shape> planes;
                for (const TopoDS_Shape& face : p->shapes("faces")) {
                    gp_Dir n;
                    if (!build::faceNormal(face, nullptr, center, n, &error)) break;
                    planes.push_back(build::plane(center, gp_Vec(n), p->number("size"), &error));
                    if (planes.back().IsNull()) break;
                }
                if (error.isEmpty()) shape = oneOrCompound(planes);
                break;
            }
            if (need.isEmpty() && error.isEmpty()) shape = build::plane(center, normal, p->number("size"), &error);
            break;
        }
        case Op::Rectangle: {
            kind = PrimKind::Face;
            baseName = "Rectangle";
            if (tab == 1) {  // two opposite corners: the axis plane where one coordinate is the same
                if (p->shape("corner1").IsNull()) need = "Click the first corner.";
                else if (p->shape("corner2").IsNull()) need = "Click the opposite corner.";
                if (!need.isEmpty()) break;
                const gp_Pnt a = pointOf(p->shape("corner1")), b = pointOf(p->shape("corner2"));
                const gp_XYZ d = b.XYZ() - a.XYZ();
                const double tol = 1e-9 * std::max(1.0, d.Modulus());
                const gp_Pnt low(std::min(a.X(), b.X()), std::min(a.Y(), b.Y()), std::min(a.Z(), b.Z()));
                if (std::abs(d.Z()) <= tol)
                    shape = build::rectangle(gp_Pnt(low.X(), low.Y(), a.Z()), 0, std::abs(d.X()), std::abs(d.Y()), false, &error);
                else if (std::abs(d.X()) <= tol)
                    shape = build::rectangle(gp_Pnt(a.X(), low.Y(), low.Z()), 1, std::abs(d.Y()), std::abs(d.Z()), false, &error);
                else if (std::abs(d.Y()) <= tol)
                    shape = build::rectangle(gp_Pnt(low.X(), a.Y(), low.Z()), 2, std::abs(d.Z()), std::abs(d.X()), false, &error);
                else
                    error = "The two corners must share one coordinate (a plane parallel to XY, YZ or ZX).";
            } else {
                const gp_Pnt at = p->shape("at").IsNull() ? gp::Origin() : pointOf(p->shape("at"));
                shape = build::rectangle(at, p->choice("plane"), p->number("width"), p->number("height"),
                                         p->option("centered"), &error);
            }
            if (!shape.IsNull() && !(p->hasOption("filled") && p->option("filled"))) {  // its outline only
                shape = BRepTools::OuterWire(TopoDS::Face(shape));
                kind = PrimKind::Wire;
            }
            break;
        }
        case Op::MeasureDistance:
        case Op::MeasureAngle:
        case Op::MeasureRadius: {
            using T = Part::MeasureType;
            std::vector<TopoDS_Shape> measured;
            T type = T::Radius;
            if (myOp == Op::MeasureDistance) {
                type = T(p->choice("what"));  // Distance, DX, DY, DZ
                if (p->shape("from").IsNull()) need = "Click the first point.";
                else if (p->shape("to").IsNull()) need = "Click the second point.";
                else measured = {p->shape("from"), p->shape("to")};
            } else if (myOp == Op::MeasureAngle) {
                type = T::Angle;
                if (p->shape("edge1").IsNull()) need = "Click the first edge.";
                else if (p->shape("edge2").IsNull()) need = "Click the second edge.";
                else measured = {p->shape("edge1"), p->shape("edge2")};
            } else if (p->shape("arc").IsNull()) {
                need = "Click an arc or a circle.";
            } else {
                measured = {p->shape("arc")};
            }
            if (measured.empty()) break;
            custom = std::make_unique<Part>();
            custom->kind = PrimKind::Measure;
            Quantity_Color::ColorFromHex("#1a3a8f", custom->color);
            custom->measureType = type;
            TopoDS_Compound compound;
            BRep_Builder builder;
            builder.MakeCompound(compound);
            for (const TopoDS_Shape& m : measured) builder.Add(compound, m);
            custom->setShape(compound);
            double value = 0;
            if (!measureValue(*custom, value)) {
                error = type == T::Angle ? "Two straight, non-parallel edges are needed."
                                         : "An arc or a circle is needed.";
                custom.reset();
                break;
            }
            static const char* names[] = {"Distance", "DX", "DY", "DZ", "Angle", "Radius"};
            baseName = names[int(type)];
            need = QString("%1: %2%3").arg(baseName).arg(value, 0, 'g', 8).arg(type == T::Angle ? "°" : "");
            resultCopy = QString::number(value, 'g', 15);  // (the copy button's: every digit)
            break;
        }
        case Op::ClosestPoints: {
            gp_Pnt a, b;
            double distance = 0;
            if (p->shape("shape1").IsNull()) need = "Click the first shape.";
            else if (p->shape("shape2").IsNull()) need = "Click the second shape.";
            else if (build::closestPoints(p->shape("shape1"), p->shape("shape2"), a, b, distance, &error)) {
                // Two points (split into two objects on OK).
                shape = oneOrCompound({BRepBuilderAPI_MakeVertex(a).Shape(),
                                       BRepBuilderAPI_MakeVertex(b).Shape()});
                kind = PrimKind::Compound;
                need = QString("Distance: %1").arg(distance);
                resultCopy = QString::number(distance, 'g', 15);
            }
            break;
        }
        case Op::RemoveSubShapes:
        case Op::Detach: {
            // Grouped by object: each object loses its own sub-shapes.
            const auto removed = p->shapes("subShapes");
            if (removed.empty()) {
                need = "Click the sub-shapes.";
                break;
            }
            std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byPart;
            for (const TopoDS_Shape& sub : removed) {
                int ignoredIndex = 0;
                Part* owner = subShapeOwner(sub, ignoredIndex);  // (an Update: a ghost too)
                if (!owner) continue;
                auto it = std::find_if(byPart.begin(), byPart.end(),
                                       [owner](const auto& e) { return e.first == owner; });
                if (it == byPart.end()) byPart.push_back({owner, {sub}});
                else it->second.push_back(sub);
            }
            std::vector<TopoDS_Shape> results;
            for (const auto& [part, subs] : byPart) {
                const TopoDS_Shape r = build::removeSubShapes(part->shape, subs, &error);
                if (r.IsNull()) {
                    myInPlace.clear();
                    results.clear();
                    break;
                }
                myInPlace.emplace_back(part, build::simplest(r));
                results.push_back(r);
            }
            if (!results.empty()) {
                shape = oneOrCompound(results);  // the preview
                kind = kindFor(shape);
            }
            if (myOp == Op::Detach && !myInPlace.empty()) {
                // The preview is what goes into the new object (the objects
                // lose it on OK, like Remove sub-shapes).
                const TopAbs_ShapeEnum original = byPart.front().first->shape.ShapeType();
                shape = build::detached(removed, original, &error);
                if (shape.IsNull()) myInPlace.clear();
                else kind = kindFor(shape);
                baseName = "Detached";
            }
            break;
        }
        case Op::AddSubShapes: {
            Part* part = wholePartOf(p->shape("object"));
            if (!part) need = "Click the object to add to.";
            else if (p->shapes("added").empty()) need = "Click the shapes to add.";
            else shape = build::addSubShapes(part->shape, p->shapes("added"), &error);
            if (!shape.IsNull()) {
                myInPlace.emplace_back(part, build::simplest(shape));
                kind = kindFor(shape);
                // Moved rather than copied: whole objects are deleted, sub-shapes
                // removed from their objects (an object left empty is deleted).
                if (p->option("removeOriginals")) removeSources(p->shapes("added"), part);
            }
            break;
        }
        case Op::Chamfer: {
            myInPlace.clear();
            const auto edges = p->shapes("edges");
            if (edges.empty()) {
                need = "Click the edges to chamfer.";
                rebuildChamferSides({}, {});
                break;
            }
            int index = 0;
            Part* owner = subShapeOwner(edges.front(), index);
            for (const TopoDS_Shape& e : edges) {
                int i = 0;
                if (subShapeOwner(e, i) != owner) owner = nullptr;
            }
            if (!owner) {
                error = "The edges must all belong to one object.";
                break;
            }
            const auto contours = build::filletContours(owner->shape, edges, &error);
            if (contours.empty()) break;
            QStringList keys;
            std::vector<QString> titles;
            for (const auto& c : contours) {
                keys << QString::number(subShapeMap(owner, TopAbs_EDGE).FindIndex(c.edges.front()));
                titles.push_back(QString("%1 edge%2").arg(c.edges.size()).arg(c.edges.size() > 1 ? "s" : ""));
            }
            bool rebuild = keys != myFilletKeys;
            for (int i = 0; i < keys.size() && i < myContourRestore.size(); ++i) {  // the recipe's (Edit, Update)
                const QJsonObject o = myContourRestore[i].toObject();
                myChamferValues[keys[i]] = {o["distance"].toString(), o["distance1"].toString(), o["distance2"].toString(),
                                            o["distanceA"].toString(), o["angle"].toString(), o["otherFace"].toBool()};
                rebuild = true;
            }
            myContourRestore = QJsonArray();
            if (rebuild) rebuildChamferSides(keys, titles);
            std::vector<bool> swapped;  // Distance and angle: the other face
            std::vector<std::pair<double, double>> values;
            for (int i = 0; i < keys.size() && error.isEmpty(); ++i) {
                const ChamferValues& v = myChamferValues[keys[i]];
                swapped.push_back(tab == 2 && v.otherFace);
                const QString ta = tab == 0 ? v.distance : tab == 1 ? v.distance1 : v.distanceA;
                const QString tb = tab == 1 ? v.distance2 : tab == 2 ? v.angle : QString("0");
                double a = 0, b = 0;
                if (!NumberEdit::evaluate(ta, a) || !NumberEdit::evaluate(tb, b))
                    error = QString("Contour %1: not a number.").arg(i + 1);
                values.push_back({a, b});
            }
            if (!error.isEmpty()) break;
            // The contours in their colors; the face taking the first distance tinted.
            showFilletMarks(contours, {}, false);
            if (tab > 0)
                for (size_t i = 0; i < contours.size(); ++i) {
                    const auto faces = build::contourFaces(owner->shape, contours[i]);
                    if (faces.size() != 2) continue;
                    Handle(AIS_Shape) face = addOpMark(faces[swapped[i] ? 1 : 0], occColor(filletColor(int(i))), 1.0, AIS_Shaded);
                    myViewer->context()->SetTransparency(face, 0.5, Standard_False);
                }
            if (p->number("scale") <= 0) {
                error = "The OCC factor must be positive.";
                break;
            }
            const TopoDS_Shape result = build::chamfer(owner->shape, contours, tab, values, swapped, &error, p->number("scale"));
            if (result.IsNull()) break;
            myInPlace.emplace_back(owner, build::simplest(result));
            shape = result;
            break;
        }
        case Op::Fillet: {
            myInPlace.clear();
            const auto edges = p->shapes("edges");
            if (edges.empty()) {
                need = "Click the edges to round.";
                rebuildFilletTables({}, {});
                break;
            }
            // The edges of one object.
            int index = 0;
            Part* owner = subShapeOwner(edges.front(), index);
            for (const TopoDS_Shape& e : edges) {
                int i = 0;
                if (subShapeOwner(e, i) != owner) owner = nullptr;
            }
            if (!owner) {
                error = "The edges must all belong to one object.";
                break;
            }
            const auto contours = build::filletContours(owner->shape, edges, &error);
            if (contours.empty()) break;
            QStringList keys;
            std::vector<QString> titles;
            for (const auto& c : contours) {
                keys << QString::number(subShapeMap(owner, TopAbs_EDGE).FindIndex(c.edges.front()));
                titles.push_back(QString("%1 edge%2%3").arg(c.edges.size()).arg(c.edges.size() > 1 ? "s" : "")
                                     .arg(c.closed ? ", closed" : ""));
            }
            bool rebuild = keys != myFilletKeys;
            // The recipe's tables (Edit, Update): by contour, in order.
            for (int i = 0; i < keys.size() && i < myContourRestore.size(); ++i) {
                auto& rows = myFilletRows[keys[i]];
                rows.clear();
                for (const QJsonValue& row : myContourRestore[i].toArray())
                    rows.push_back({row.toArray().at(0).toString(), row.toArray().at(1).toString()});
                myFilletEdited.insert(keys[i]);
                rebuild = true;
            }
            myContourRestore = QJsonArray();
            // A table never changed: the uniform radius (issue 231).
            const QString uniform = NumberEdit::format(p->number("radius"));
            for (const QString& key : keys)
                if (!myFilletEdited.count(key)) {
                    const std::vector<std::pair<QString, QString>> one{{"0", uniform}};
                    if (myFilletRows[key] != one) {
                        myFilletRows[key] = one;
                        rebuild = true;
                    }
                }
            if (rebuild) rebuildFilletTables(keys, titles);
            std::vector<std::vector<std::pair<double, double>>> laws;
            if (tab == 0) {
                laws = {{{0.0, p->number("radius")}}};
            } else {
                for (int i = 0; i < keys.size() && error.isEmpty(); ++i) {
                    std::vector<std::pair<double, double>> law;
                    for (const auto& [ptext, rtext] : myFilletRows[keys[i]]) {
                        double pos = 0, radius = 0;
                        if (!NumberEdit::evaluate(ptext, pos) || !NumberEdit::evaluate(rtext, radius)) {
                            error = QString("Contour %1: \"%2\" / \"%3\" is not a number.").arg(i + 1).arg(ptext, rtext);
                            break;
                        }
                        if (pos < 0 || pos > 1) {
                            error = QString("Contour %1: the positions go from 0 to 1.").arg(i + 1);
                            break;
                        }
                        law.push_back({pos, radius});
                    }
                    std::sort(law.begin(), law.end());
                    for (size_t k = 1; k < law.size() && error.isEmpty(); ++k)
                        if (law[k].first == law[k - 1].first) error = QString("Contour %1: two points at the same position.").arg(i + 1);
                    if (law.empty() && error.isEmpty()) error = QString("Contour %1: no point.").arg(i + 1);
                    laws.push_back(law);
                }
            }
            showFilletMarks(contours, laws, tab == 1 && error.isEmpty());
            if (!error.isEmpty()) break;
            if (p->number("scale") <= 0) {
                error = "The OCC factor must be positive.";
                break;
            }
            const TopoDS_Shape result = build::fillet(owner->shape, contours, laws, &error, p->number("scale"));
            if (result.IsNull()) break;
            myInPlace.emplace_back(owner, build::simplest(result));
            shape = result;
            break;
        }
        case Op::MergeEdges: {
            baseName = "Edge";
            const auto edges = p->shapes("edges");
            if (edges.size() < 2) {
                need = "Click the edges to merge (two or more, joined end to end).";
                break;
            }
            shape = build::mergeEdges(edges, &error);
            kind = kindFor(shape);
            break;
        }
        case Op::Boundary: {
            baseName = "Boundary";
            const auto sources = p->shapes("shapes");
            if (sources.empty()) {
                need = "Click the wires / shells / compsolids.";
                break;
            }
            std::vector<TopoDS_Shape> results;
            for (const TopoDS_Shape& s : sources) {
                const TopoDS_Shape b = build::boundary(s, &error);
                if (b.IsNull()) break;
                results.push_back(b);
            }
            if (!error.isEmpty()) break;
            shape = oneOrCompound(results);
            kind = kindFor(shape);
            break;
        }
        case Op::ReverseEdges: {
            myInPlace.clear();
            myInPlaceDeleted.clear();
            // Per object: the edges and faces to reverse. A face: its normal; an edge: its own direction; a whole
            // object (or a wire, shell, solid of it): all its faces and all its edges.
            struct Targets {
                Part* owner;
                std::vector<TopoDS_Shape> edges, faces;
            };
            auto addTargets = [](const TopoDS_Shape& src, std::vector<TopoDS_Shape>& edges, std::vector<TopoDS_Shape>& faces) {
                if (src.ShapeType() == TopAbs_EDGE) {
                    edges.push_back(src);
                    return;
                }
                for (TopExp_Explorer ex(src, TopAbs_FACE); ex.More(); ex.Next()) faces.push_back(ex.Current());
                if (src.ShapeType() != TopAbs_FACE)
                    for (TopExp_Explorer ex(src, TopAbs_EDGE); ex.More(); ex.Next()) edges.push_back(ex.Current());
            };
            std::vector<Targets> byOwner;
            for (const TopoDS_Shape& src : p->shapes("shapes")) {
                int index = 0;
                Part* owner = wholePartOf(src);
                if (!owner) owner = subShapeOwner(src, index);
                if (!owner) continue;
                auto it = std::find_if(byOwner.begin(), byOwner.end(), [owner](const Targets& t) { return t.owner == owner; });
                if (it == byOwner.end()) it = byOwner.insert(byOwner.end(), Targets{owner, {}, {}});
                addTargets(src, it->edges, it->faces);
            }
            if (byOwner.empty()) {
                need = "Click the edges / faces to reverse (or shapes: all of theirs).";
                break;
            }
            // Make a copy: each shape clicked reversed on its own (a face copied alone is no solid's: its side
            // can turn). In place: each object changed (on OK); the preview only what was processed: each
            // shape clicked as it became.
            int kept = 0;
            TopTools_DataMapOfShapeShape history;
            if (p->hasOption("copy") && p->option("copy")) {
                std::vector<TopoDS_Shape> pieces;
                for (const TopoDS_Shape& src : p->shapes("shapes")) {
                    std::vector<TopoDS_Shape> edges, faces;
                    addTargets(src, edges, faces);
                    int k = 0;
                    // A copy of its own (new sub-shapes: not the same as the object's, as a reversed face
                    // alone would be).
                    pieces.push_back(BRepBuilderAPI_Copy(build::reverse(src, edges, faces, &k)).Shape());
                    kept += k;
                }
                if (kept > 0) myOpWarning = QString("%1 face(s) of solids not reversed: a solid gives its faces' side.").arg(kept);
                shape = oneOrCompound(pieces);
                kind = kindFor(shape);
                addOpMark(edgeArrows(shape), previewColor(), 2.0);
                break;
            }
            for (const Targets& t : byOwner) {
                int k = 0;
                const TopoDS_Shape r = build::reverse(t.owner->shape, t.edges, t.faces, &k, &history);
                kept += k;
                if (r.IsNull()) continue;
                myInPlace.emplace_back(t.owner, r);
                history.Bind(t.owner->shape, r);
            }
            if (kept > 0) myOpWarning = QString("%1 face(s) of solids not reversed: a solid gives its faces' side.").arg(kept);
            std::vector<TopoDS_Shape> pieces;
            for (const TopoDS_Shape& src : p->shapes("shapes")) pieces.push_back(history.IsBound(src) ? history(src) : src);
            shape = oneOrCompound(pieces);
            kind = kindFor(shape);
            // The new orientation on the preview (the start's: in the original, Show original).
            addOpMark(edgeArrows(shape), previewColor(), 2.0);
            break;
        }
        case Op::Sew: {
            myInPlace.clear();
            myInPlaceDeleted.clear();
            std::vector<Part*> parts;
            for (const TopoDS_Shape& src : p->shapes("shapes")) {
                Part* part = wholePartOf(src);
                if (!part) {
                    error = "Sewing: whole objects only.";
                    break;
                }
                if (std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
            }
            if (!error.isEmpty()) break;
            if (parts.empty()) {
                need = "Click the objects to sew.";
                p->setNote("report", QString());
                break;
            }
            const double tolerance = p->number("tolerance");
            const bool nonManifold = p->option("nonManifold");
            int free = 0;
            // Several objects: sewn together into a new object, the inputs unchanged
            // ("Make a copy" grayed out: there is nothing else to do).
            p->setOptionEnabled("copy", parts.size() < 2);
            std::vector<TopoDS_Shape> all;
            for (Part* part : parts) all.push_back(part->shape);
            const TopoDS_Shape result = build::sew(all, tolerance, nonManifold, &free, &error);
            if (result.IsNull()) break;
            if (parts.size() == 1) myInPlace.emplace_back(parts.front(), build::simplest(result));
            p->setNote("report", QString("Free edges: %1").arg(free));
            shape = build::simplest(result);
            kind = kindFor(shape);  // a new object (several objects, Make a copy): named after its type
            break;
        }
        case Op::Split: {
            if (p->shapes("shapes").empty()) {
                need = "Click the objects (or sub-shapes) to split.";
                break;
            }
            myInPlace.clear();
            const auto selected = p->shapes("shapes");
            const bool anySub = std::any_of(selected.begin(), selected.end(), [this](const TopoDS_Shape& s) { return !wholePartOf(s); });
            if (tab == 1 && selected.size() > 1 && anySub) {
                // Sub-shapes (and objects): cut where they meet one another; each object split there, in place.
                std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> owners;  // no sub-shape: the whole object
                for (const TopoDS_Shape& src : selected) {
                    Part* part = wholePartOf(src);
                    int index = 0;
                    const bool whole = part != nullptr;
                    if (!part) part = subShapeOwner(src, index);
                    if (!part) continue;
                    auto it = std::find_if(owners.begin(), owners.end(), [&](const auto& o) { return o.first == part; });
                    if (it == owners.end()) it = owners.insert(owners.end(), {part, {}});
                    if (whole) it->second = {TopoDS_Shape()};
                    else if (it->second.empty() || !it->second.front().IsNull()) it->second.push_back(src);
                }
                std::vector<TopoDS_Shape> results;
                for (const auto& [part, subs] : owners) {
                    const bool whole = !subs.empty() && subs.front().IsNull();
                    std::vector<TopoDS_Shape> others;  // what cuts it: every other shape given
                    for (const auto& [other, otherSubs] : owners) {
                        if (other == part) continue;
                        if (!otherSubs.empty() && otherSubs.front().IsNull()) others.push_back(other->shape);
                        else others.insert(others.end(), otherSubs.begin(), otherSubs.end());
                    }
                    const TopoDS_Shape result = whole ? build::split(part->shape, others, &error)
                                                      : build::splitSubShapesTogether(part->shape, subs, others, &error);
                    if (result.IsNull()) break;
                    myInPlace.emplace_back(part, result);
                    results.push_back(result);
                }
                if (!error.isEmpty()) myInPlace.clear();
                else shape = oneOrCompound(results);
                break;
            }
            if (tab == 1 && p->shapes("shapes").size() > 1) {
                // Several objects: cut by one another, as the parts of one compound (issue 222); each its pieces.
                std::vector<Part*> objects;
                std::vector<TopoDS_Shape> shapes, pieces;
                for (const TopoDS_Shape& src : p->shapes("shapes")) {
                    Part* part = wholePartOf(src);
                    if (!part) {
                        error = "Between their parts: whole objects only.";
                        break;
                    }
                    objects.push_back(part);
                    shapes.push_back(part->shape);
                }
                if (!error.isEmpty() || !build::splitTogether(shapes, pieces, &error)) break;
                for (size_t i = 0; i < objects.size(); ++i) myInPlace.emplace_back(objects[i], pieces[i]);
                shape = oneOrCompound(pieces);
                break;
            }
            if (tab == 1) {  // one object: its parts cut one another
                std::vector<TopoDS_Shape> results;
                for (const TopoDS_Shape& src : p->shapes("shapes")) {
                    Part* part = wholePartOf(src);
                    if (!part) {
                        error = "Between their parts: whole objects (compounds) only.";
                        break;
                    }
                    const TopoDS_Shape result = build::splitBetweenParts(part->shape, &error);
                    if (result.IsNull()) break;
                    myInPlace.emplace_back(part, result);
                    results.push_back(result);
                }
                if (!error.isEmpty()) myInPlace.clear();
                else shape = oneOrCompound(results);
                break;
            }
            if (p->shapes("tools").empty()) {
                need = "Click the cutting shapes (tools).";
                break;
            }
            // Each object changed: split whole, or only its sub-shapes in Shapes.
            myInPlace.clear();
            std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> owners;  // no sub-shape: whole
            for (const TopoDS_Shape& src : p->shapes("shapes")) {
                Part* part = wholePartOf(src);
                int index = 0;
                const bool whole = part != nullptr;
                if (!part) part = subShapeOwner(src, index);
                if (!part) continue;
                auto it = std::find_if(owners.begin(), owners.end(), [&](const auto& o) { return o.first == part; });
                if (it == owners.end()) it = owners.insert(owners.end(), {part, {}});
                if (whole) {
                    it->second = {TopoDS_Shape()};  // a null: the whole object
                } else if (it->second.empty() || !it->second.front().IsNull()) {
                    it->second.push_back(src);
                }
            }
            std::vector<TopoDS_Shape> results;
            for (const auto& [part, subs] : owners) {
                const bool whole = !subs.empty() && subs.front().IsNull();
                // In place: the whole object (on OK); the preview (and a copy): what was clicked, split.
                TopoDS_Shape pieces;
                const TopoDS_Shape result = whole ? build::split(part->shape, p->shapes("tools"), &error)
                                                  : build::splitSubShapes(part->shape, subs, p->shapes("tools"), &error, &pieces);
                if (result.IsNull()) {
                    myInPlace.clear();
                    results.clear();
                    break;
                }
                myInPlace.emplace_back(part, build::simplest(result));
                results.push_back(whole ? result : pieces);
            }
            if (!results.empty()) shape = oneOrCompound(results);
            break;
        }
        case Op::Fuse:
        case Op::Common:
        case Op::Cut: {
            const auto op = myOp == Op::Fuse   ? build::BooleanOp::Fuse
                            : myOp == Op::Common ? build::BooleanOp::Common
                                                 : build::BooleanOp::Cut;
            baseName = myOp == Op::Fuse ? "Fuse" : myOp == Op::Common ? "Common" : "Cut";
            if (myOp != Op::Cut && p->shapes("shapes").size() < 2) need = "Click two shapes or more.";
            else if (myOp == Op::Cut && p->shapes("shapes").empty()) need = "Click the shapes to cut.";
            else if (myOp == Op::Cut && p->shapes("tools").empty()) need = "Click the tools.";
            else shape = build::boolean(op, p->shapes("shapes"), p->shapes("tools"), &error, &myOpWarning);
            if (!shape.IsNull()) kind = kindFor(shape);
            // Cut without "Make a copy" (issue 169): each object of Shapes is cut in place (sub-shapes: a new object).
            myInPlace.clear();
            if (myOp == Op::Cut && !shape.IsNull() && p->hasOption("copy") && !p->option("copy")) {
                std::vector<std::pair<Part*, TopoDS_Shape>> cut;
                for (const TopoDS_Shape& s : p->shapes("shapes")) {
                    Part* whole = wholePartOf(s);
                    if (!whole) {
                        cut.clear();
                        break;
                    }
                    QString ignored;
                    const TopoDS_Shape r = build::boolean(op, {s}, p->shapes("tools"), &ignored, nullptr);
                    if (r.IsNull()) {
                        cut.clear();
                        break;
                    }
                    cut.emplace_back(whole, build::simplest(r));
                }
                myInPlace = cut;
            }
            break;
        }
        case Op::Duplicate: {
            const auto sources = p->shapes("shapes");
            if (sources.empty()) {
                need = "Click the shapes to duplicate.";
                break;
            }
            // A single whole object keeps everything (kind, parameters, placement,
            // color); otherwise copies of the shapes, in a compound if several.
            Part* whole = nullptr;
            if (sources.size() == 1)
                for (const auto& up : myParts)
                    if (up->shape.IsSame(sources.front())) whole = up.get();
            if (whole) {
                custom = std::make_unique<Part>(*whole);
                custom->nullifyPresentations();
                custom->id = 0;
                custom->uid = 0;
                custom->parents.clear();
                custom->setShape(build::copy(whole->geometry));  // independent sub-shapes
            } else {
                // Whole objects: copies; sub-shapes: copies assembled like their object
                // (Detach without taking them away: faces of a solid -> a shell...).
                std::vector<TopoDS_Shape> copies;
                std::vector<std::pair<Part*, std::vector<TopoDS_Shape>>> byOwner;
                for (const TopoDS_Shape& s : sources) {
                    int index = 0;
                    Part* owner = wholePartOf(s) ? nullptr : subShapeOwner(s, index);
                    if (!owner) {
                        copies.push_back(build::copy(s));
                        continue;
                    }
                    auto it = std::find_if(byOwner.begin(), byOwner.end(), [&](const auto& e) { return e.first == owner; });
                    if (it == byOwner.end()) byOwner.push_back({owner, {s}});
                    else it->second.push_back(s);
                }
                for (const auto& [owner, subs] : byOwner) {
                    const TopoDS_Shape assembled = build::detached(subs, owner->shape.ShapeType(), &error);
                    if (!assembled.IsNull()) copies.push_back(assembled);
                }
                shape = oneOrCompound(copies);
                kind = kindFor(shape);
            }
            break;
        }
        case Op::Translation:
        case Op::Rotation:
        case Op::MoveTo:
            break;
    }
    // Wire / shell / compsolid: how many pieces the inputs gave.
    if ((myOp == Op::Wire && tab == 0) || myOp == Op::Shell || myOp == Op::CompSolid) {
        QString text;
        if (!shape.IsNull()) {
            int n = 0;
            if (shape.ShapeType() == TopAbs_COMPOUND)
                for (TopoDS_Iterator it(shape); it.More(); it.Next()) ++n;
            else
                n = 1;
            const char* what = myOp == Op::Wire ? "wire" : myOp == Op::Shell ? "shell" : "compsolid";
            text = QString("Result: %1 %2%3").arg(n).arg(what).arg(n == 1 ? "" : "s");
        }
        p->setNote("pieces", text);
    }
    // Modify operations: each object gets its own new shape (on OK).
    if (myOp != Op::RemoveSubShapes && myOp != Op::AddSubShapes && myOp != Op::Detach && myOp != Op::Split &&
        myOp != Op::Fillet && myOp != Op::Chamfer && myOp != Op::Sew && myOp != Op::Cut && myOp != Op::ReverseEdges)
        myInPlace.clear();
    if (shape.IsNull()) {
        myInPlace.clear();
        myInPlaceDeleted.clear();
    }
    // Delete the sources (new wire / shell / compsolid / compound): whole objects
    // deleted, sub-shapes removed from their objects (one left empty: deleted).
    if (!shape.IsNull() && p->hasOption("deleteSources")) {
        myInPlace.clear();
        myInPlaceDeleted.clear();
        if (p->option("deleteSources")) {
            std::vector<TopoDS_Shape> sources;
            const TopoDS_Shape inputs = p->inputsShape();  // (an iterator does not keep a temporary alive)
            for (TopoDS_Iterator it(inputs); it.More(); it.Next()) sources.push_back(it.Value());
            removeSources(sources, nullptr);
        }
    }
    if ((myOp == Op::Scale || myOp == Op::Mirror) && !shape.IsNull()) {
        const auto sources = p->shapes("shapes");
        std::vector<TopoDS_Shape> results;
        if (sources.size() == 1) results = {shape};
        else for (TopoDS_Iterator it(shape); it.More(); it.Next()) results.push_back(it.Value());
        std::vector<TopoDS_Shape> copies;  // scaled sub-shapes: a new object
        for (size_t i = 0; i < sources.size() && i < results.size(); ++i) {
            if (Part* part = wholePartOf(sources[i])) myInPlace.emplace_back(part, build::simplest(results[i]));
            else copies.push_back(results[i]);
        }
        myInPlaceCopies = copies.empty() ? TopoDS_Shape() : oneOrCompound(copies);
    }
    if (custom) {
        const bool report = myOp == Op::MeasureDistance || myOp == Op::MeasureAngle ||
                            myOp == Op::MeasureRadius;
        if (report) p->setResult(need, resultCopy);
        else p->setStatus(QString(), false);
        custom->inputs = p->inputNames() + extra;
        if (custom->kind == PrimKind::Measure) custom->inputs << need;  // with its value
        setOpResult(std::move(custom), baseName);
        return;
    }
    if (shape.IsNull()) {
        p->setStatus(error.isEmpty() ? need : error, !error.isEmpty());
        clearOpResult();
        return;
    }
    if (myOp != Op::ClosestPoints && !myOpWarning.isEmpty()) p->setWarning("Warning: " + myOpWarning);  // in the trouble color
    else if (myOp == Op::ClosestPoints) p->setResult(need, resultCopy);
    else p->setStatus(QString(), false);
    if (myOp != Op::Compound && myOp != Op::ClosestPoints) {  // the simplest type (an explicit New compound stays one)
        const TopoDS_Shape simple = build::simplest(shape);
        if (!simple.IsSame(shape)) kind = kindFor(simple);
        shape = simple;
    }
    setOpResult(kind, baseName, shape, p->inputNames() + extra);
}

/// Translation / rotation: whole objects in "Shapes" are moved (live preview of
/// their presentations, placement written at the end); sub-shapes are copied
/// at the new position into a new object (a compound if several).
void MainWindow::updateTransformOp() {
    DLOG_SLOW("MainWindow::updateTransformOp");
    OpPanel* p = myOpPanel;
    const int tab = p->currentTab();
    QString need, error;
    gp_Trsf trsf;
    const bool position = myOp == Op::MoveTo || (myOp == Op::Translation && tab == 3);  // to a position
    if (position) {
        // The reference: the clicked point, or the geometric center of Shapes
        // (their shapes as at the start: the preview only moves the display).
        const auto shapes = p->shapes("shapes");
        gp_Pnt reference;
        const bool clicked = !p->shape("reference").IsNull();
        if (clicked) reference = pointOf(p->shape("reference"));
        else if (!shapes.empty()) reference = build::centerOf(shapes);
        // X, Y, Z filled when the reference or the target changes (not while typing).
        QString key = QString("%1|").arg(clicked ? quintptr(p->shape("reference").TShape().get()) : 0);
        for (const TopoDS_Shape& s : shapes) key += QString::number(quintptr(s.TShape().get())) + ",";
        key += QString("|%1").arg(p->shape("target").IsNull() ? 0 : quintptr(p->shape("target").TShape().get()));
        if (key != myMoveToKey && (clicked || !shapes.empty())) {
            myMoveToKey = key;
            const gp_Pnt fill = p->shape("target").IsNull() ? reference : pointOf(p->shape("target"));
            p->setNumber("x", fill.X());
            p->setNumber("y", fill.Y());
            p->setNumber("z", fill.Z());
        }
        if (!shapes.empty())
            trsf.SetTranslation(gp_Vec(reference, gp_Pnt(p->number("x"), p->number("y"), p->number("z"))));
    } else if (myOp == Op::Translation) {
        gp_Vec vector(0, 0, 0);
        if (tab == 0) {
            vector.SetCoord(p->number("dx"), p->number("dy"), p->number("dz"));
        } else if (tab == 1) {
            gp_Pnt start;
            if (p->shape("vector").IsNull()) need = "Click the vector (a straight edge).";
            else if (!edgeVector(p->shape("vector"), start, vector))
                error = "The vector must be a straight edge.";
            else if (p->number("distance") != 0)
                vector = vector.Normalized() * p->number("distance");
        } else {
            if (p->shape("from").IsNull()) need = "Click the start point.";
            else if (p->shape("to").IsNull()) need = "Click the end point.";
            else vector = gp_Vec(pointOf(p->shape("from")), pointOf(p->shape("to")));
        }
        if (need.isEmpty() && error.isEmpty()) trsf.SetTranslation(vector);
    } else {
        gp_Pnt origin;
        gp_Vec direction;
        double angle = 0;
        if (tab == 0) {
            angle = p->number("axisAngle");
            if (p->shape("axis").IsNull()) need = "Click the axis (a straight edge).";
            else if (!edgeVector(p->shape("axis"), origin, direction))
                error = "The axis must be a straight edge.";
        } else {
            angle = p->number("dirAngle");
            direction.SetCoord(p->number("dirX"), p->number("dirY"), p->number("dirZ"));
            if (!p->shape("point").IsNull()) {
                origin = pointOf(p->shape("point"));
            } else if (myOp == Op::Rotation) {  // the shapes' center (their box's, like the mouse mode)
                Bnd_Box box;
                for (const TopoDS_Shape& s : p->shapes("shapes")) BRepBndLib::Add(s, box);
                if (box.IsVoid()) {
                    need = "Click the point of the axis.";
                } else {
                    double x0, y0, z0, x1, y1, z1;
                    box.Get(x0, y0, z0, x1, y1, z1);
                    origin = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
                }
            } else {
                need = "Click the point of the axis.";
            }
            if (direction.Magnitude() < 1e-12) error = "The direction is null.";
        }
        if (need.isEmpty() && error.isEmpty())
            trsf.SetRotation(gp_Ax1(origin, gp_Dir(direction)), angle * M_PI / 180.0);
    }
    if (p->shapes("shapes").empty())
        need = myOp == Op::Rotation ? "Click the shapes to rotate." : "Click the shapes to move.";
    // Repetitions n: the movement done 1, 2... n times; the objects go to the
    // first position, copies of them to the others (sub-shapes: copies at all).
    int repetitions = 1;
    if (!position) {
        const double r = p->number("repetitions");
        if (r < 1 || r != std::round(r)) error = "Repetitions: a whole number, 1 or more.";
        else repetitions = int(r);
    }

    // Whole objects of "Shapes" are the moved objects; the others go back. Make a
    // copy: nothing moves, everything is copied.
    std::vector<Part*> parts;
    std::vector<TopoDS_Shape> subShapes;
    const bool copy = p->hasOption("copy") && p->option("copy");
    for (const TopoDS_Shape& s : p->shapes("shapes")) {
        Part* whole = nullptr;
        if (!copy)
            for (const auto& up : myParts)
                if (up->shape.IsSame(s)) whole = up.get();
        if (whole) parts.push_back(whole);
        else subShapes.push_back(s);
    }
    const auto& ctx = myViewer->context();
    for (auto it = myTransformed.begin(); it != myTransformed.end();) {
        if (std::find(parts.begin(), parts.end(), it->first) == parts.end()) {
            setTinted(it->first, false);
            for (const Handle(AIS_Shape)& obj : allPresentations(it->first))
                ctx->ResetLocation(obj);
            it = myTransformed.erase(it);
        } else {
            ++it;
        }
    }
    for (Part* part : parts)
        if (std::none_of(myTransformed.begin(), myTransformed.end(),
                         [part](const auto& t) { return t.first == part; }))
            myTransformed.emplace_back(part, part->placement);
    previewTransform(trsf);  // identity while something is missing

    if (!need.isEmpty() || !error.isEmpty() || (subShapes.empty() && (parts.empty() || repetitions == 1))) {
        clearOpResult();
    } else {
        std::vector<TopoDS_Shape> moved;
        for (int k = 1; k <= repetitions; ++k) {
            pollStop();  // (thousands of copies: Stop)
            if (myStopAsked) {
                clearOpResult();
                return;
            }
            const gp_Trsf t = trsf.Powered(k);
            for (const TopoDS_Shape& s : subShapes) moved.push_back(BRepBuilderAPI_Transform(s, t, Standard_True).Shape());
            if (k > 1)
                for (const Part* part : parts) moved.push_back(BRepBuilderAPI_Transform(part->shape, t, Standard_True).Shape());
        }
        const TopoDS_Shape result = oneOrCompound(moved);
        setOpResult(kindFor(result),
                    myOp == Op::Translation ? "Translation" : myOp == Op::MoveTo ? "Moved" : "Rotation", result,
                    p->inputNames());
    }
    p->setStatus(error.isEmpty() ? need : error, !error.isEmpty());
}

PrimKind MainWindow::kindFor(const TopoDS_Shape& shape) {
    DLOG_SLOW("MainWindow::kindFor");
    switch (shape.ShapeType()) {
        case TopAbs_VERTEX: return PrimKind::Point;
        case TopAbs_EDGE: return PrimKind::Edge;
        case TopAbs_WIRE: return PrimKind::Wire;
        case TopAbs_FACE: return PrimKind::Face;
        case TopAbs_SHELL: return PrimKind::Shell;
        case TopAbs_SOLID: return PrimKind::Solid;
        case TopAbs_COMPSOLID: return PrimKind::CompSolid;
        default: return PrimKind::Compound;
    }
}

/// Deferred: Qt restores a tree selection changed from within its own selection
/// signal (and while the mouse button is down), so the selection is emptied once
/// the current event is over, if the same operation is still open.
void MainWindow::clearSelectionQuietly() {
    DLOG_SLOW("MainWindow::clearSelectionQuietly");
    QTimer::singleShot(0, this, [this, panel = QPointer<OperationPanel>(myPanel)] {
        if (!panel || panel != myPanel) return;
        clearSelectionNow();
    });
}

void MainWindow::clearSelectionNow() {
    DLOG_SLOW("MainWindow::clearSelectionNow");
    myKeptSubShapes.clear();
    QTimer::singleShot(0, this, &MainWindow::updateOwnerHighlight);
    mySyncing = true;
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
    }
    myViewer->context()->ClearSelected(Standard_True);
    mySyncing = false;
}

/// Selected objects, a selected collection standing for all its objects (each
/// object once, in tree order).
std::vector<Part*> MainWindow::selectedObjects() const {
    DLOG_SLOW("MainWindow::selectedObjects");
    std::vector<Part*> parts;
    for (QTreeWidgetItem* it : partItems()) {
        const bool selected = it->isSelected() || ancestorSelected(it);
        // (Never a ghost: a folder shown, hidden, deleted... leaves its ghosts as they are, issue 228.)
        if (selected && !partOf(it)->ghost) parts.push_back(partOf(it));
    }
    return parts;
}

std::vector<Part*> MainWindow::selectedParts() const {
    DLOG_SLOW("MainWindow::selectedParts");
    std::vector<Part*> parts;
    for (QTreeWidgetItem* it : myTree->selectedItems())
        if (Part* p = partOf(it); p && !p->ghost) parts.push_back(p);
    return parts;
}

/// Display flags of a face / solid (its own, its solid's, or its object's in
/// that view: `whole`).
static int subDisplayOf(const Part& p, const Part::SubKey& key, int whole) {
    if (key.first == TopAbs_SOLID) {
        const auto it = p.subDisplay.find(key);
        return it != p.subDisplay.end() ? it->second : whole;
    }
    const auto faces = p.faceModes();
    const auto it = faces.find(key.second);
    return it != faces.end() ? it->second : whole;
}

std::map<Part*, std::vector<Part::SubKey>> MainWindow::selectedDisplaySubs() const {
    DLOG_SLOW("MainWindow::selectedDisplaySubs");
    std::map<Part*, std::vector<Part::SubKey>> subs;
    for (const SubShape& s : selectedSubShapes()) {
        const TopAbs_ShapeEnum type = s.shape.ShapeType();
        if (type != TopAbs_FACE && type != TopAbs_SOLID) continue;
        int index = 0;
        if (Part* owner = subShapeOwner(s.shape, index)) subs[owner].push_back({type, index});
    }
    return subs;
}

/// Display flags of the selected faces / solids (when any) or objects:
/// change(flags) gives the new ones. A whole object's change drops its faces'
/// and solids' own flags.
void MainWindow::changeDisplay(const std::function<int(int)>& change) {
    DLOG_SLOW("MainWindow::changeDisplay");
    const auto subs = selectedDisplaySubs();
    if (!subs.empty()) {
        for (const auto& [part, keys] : subs) {
            Part* p = part;
            std::map<Part::SubKey, int> flags;
            for (const Part::SubKey& key : keys)
                flags[key] = change(subDisplayOf(*p, key, p->lookIn(activeViewId()).display));
            refreshGeometry(p, [p, flags] {
                for (const auto& [key, f] : flags) p->subDisplay[key] = f;
            }, false);
        }
    } else {
        const auto parts = selectedObjects();
        if (parts.empty()) return;
        const int view = activeViewId();  // the look of the active view
        for (Part* p : parts) {
            Part::ViewLook look = p->lookIn(view);
            const int flags = change(look.display);
            if (flags == look.display && p->subDisplay.empty()) continue;
            look.display = flags;
            refreshGeometry(p, [p, look, view, ids = viewIds()] {
                p->setLookIn(view, look, ids);
                p->subDisplay.clear();
            }, false);
        }
    }
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// Presets (W / S / Shift+E): edges and faces set, points kept.
void MainWindow::setDisplayMode(DisplayMode mode) {
    DLOG_SLOW("MainWindow::setDisplayMode");
    changeDisplay([mode](int flags) { return (flags & (kShowPoints | kShowConnections | kShowOrientation)) | edgesAndFaces(mode); });
}

/// Points / Edges / Faces: off if the first of the selection shows it, on otherwise.
void MainWindow::toggleDisplayFlag(int flag) {
    DLOG_SLOW("MainWindow::toggleDisplayFlag");
    const bool on = !(currentDisplay() & flag);
    changeDisplay([flag, on](int flags) { return on ? flags | flag : flags & ~flag; });
}

/// Flags of the first selected face / solid, or object; -1: nothing selected.
int MainWindow::currentDisplay() const {
    DLOG_SLOW("MainWindow::currentDisplay");
    const auto subs = selectedDisplaySubs();
    if (!subs.empty())
        return subDisplayOf(*subs.begin()->first, subs.begin()->second.front(),
                            subs.begin()->first->lookIn(activeViewId()).display);
    const auto parts = selectedObjects();
    return parts.empty() ? -1 : parts.front()->lookIn(activeViewId()).display;
}

/// Reset display: the selected faces / solids display like their object again
/// (their own flags dropped; a solid's faces too).
void MainWindow::resetSubDisplay() {
    DLOG_SLOW("MainWindow::resetSubDisplay");
    const auto subs = selectedDisplaySubs();
    for (const auto& [part, keys] : subs) {
        Part* p = part;
        const auto k = keys;
        refreshGeometry(p, [p, k] {
            TopTools_IndexedMapOfShape faces, solids;
            TopExp::MapShapes(p->shape, TopAbs_FACE, faces);
            TopExp::MapShapes(p->shape, TopAbs_SOLID, solids);
            for (const Part::SubKey& key : k) {
                p->subDisplay.erase(key);
                if (key.first == TopAbs_SOLID && key.second <= solids.Extent())
                    for (TopExp_Explorer ex(solids(key.second), TopAbs_FACE); ex.More(); ex.Next())
                        p->subDisplay.erase({TopAbs_FACE, faces.FindIndex(ex.Current())});
            }
        }, false);
    }
    if (subs.empty()) return;
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// Context menus: the display submenu (toggles, presets, reset).
void MainWindow::addDisplayMenu(QMenu& menu) {
    DLOG_SLOW("MainWindow::addDisplayMenu");
    QMenu* modes = menu.addMenu("Display mode");
    for (QAction* a : myDisplayFlagActs) modes->addAction(a);
    modes->addSeparator();
    for (DisplayMode m : {DisplayMode::Wireframe, DisplayMode::Shaded, DisplayMode::ShadedWithEdges})
        modes->addAction(myDisplayActions[m]);
    if (!selectedDisplaySubs().empty()) {
        modes->addSeparator();
        modes->addAction(myResetDisplayAct);
    }
    if (!selectedObjects().empty()) menu.addAction(myFrontAct);
}

/// Bring to front: on for the selected objects (off if the first one is in
/// front already), in the active view.
void MainWindow::toggleFront() {
    DLOG_SLOW("MainWindow::toggleFront");
    const auto parts = selectedObjects();
    if (parts.empty()) return;
    const int view = activeViewId();
    const bool on = !parts.front()->lookIn(view).front;
    for (Part* p : parts) {
        Part::ViewLook look = p->lookIn(view);
        if (look.front == on) continue;
        look.front = on;
        refreshGeometry(p, [p, look, view, ids = viewIds()] { p->setLookIn(view, look, ids); }, false);
    }
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// Frames the selected objects (a collection: its objects) and sub-shapes.
void MainWindow::fitSelection() {
    DLOG_SLOW("MainWindow::fitSelection");
    Bnd_Box box;
    for (const Part* p : selectedObjects())
        if (p->lookIn(activeViewId()).visible) BRepBndLib::Add(p->shape, box);
    for (const SubShape& s : selectedSubShapes()) BRepBndLib::Add(s.shape, box);
    myViewer->fitBox(box);
}

/// Pressed buttons = display modes of the selected objects. Actions working on
/// the selected objects are disabled when nothing is selected.
void MainWindow::updateDisplayActions() {
    DLOG_SLOW("MainWindow::updateDisplayActions");
    const auto parts = selectedObjects();
    // T / R / E also take selected sub-shapes (they go into the Shapes field).
    const bool anything = !parts.empty() || !selectedSubShapes().empty();
    for (QAction* a : mySelectionActions) a->setEnabled(a == myExportAct ? !parts.empty() : anything);

    // Edit: exactly one parametric object (or sketch) selected, no sub-shape; Make parametric: an ordinary one.
    if (myEditAct)
        myEditAct->setEnabled(parts.size() == 1 && selectedSubShapes().empty() &&
                              (parts.front()->hasRemake() || (parts.front()->kind == PrimKind::Sketch && !parts.front()->sketch.isEmpty())));
    if (myMakeParametricAct)
        myMakeParametricAct->setEnabled(std::any_of(parts.begin(), parts.end(), [](const Part* p) { return !p->hasRemake(); }));
    // Update: a stale parametric object selected; Update all: one in the study.
    auto stale = [](const Part* p) { return p->hasRemake() && p->stale; };
    if (myUpdateAct) myUpdateAct->setEnabled(std::any_of(parts.begin(), parts.end(), stale));
    // Dissociate: a parametric object and one of its parents selected.
    if (myDissociateAct) {
        std::set<qint64> uids;
        for (const Part* p : parts) uids.insert(p->uid);
        myDissociateAct->setEnabled(std::any_of(parts.begin(), parts.end(), [&](const Part* p) {
            return p->hasRemake() && std::any_of(p->parents.begin(), p->parents.end(), [&](qint64 u) { return uids.count(u) > 0; });
        }));
    }
    if (myUpdateAllAct)
        myUpdateAllAct->setEnabled(std::any_of(myParts.begin(), myParts.end(), [&](const auto& up) { return stale(up.get()); }));
    if (myEditSketchAct) myEditSketchAct->setEnabled(!mySketching && selectedSketch());
    if (myFitSelectionAct)  // objects or sub-shapes (edges, faces...)
        myFitSelectionAct->setEnabled(!parts.empty() || !selectedSubShapes().empty());
    bool facesOrSolids = false;  // display modes also apply to them
    for (const SubShape& s : selectedSubShapes())
        if (s.shape.ShapeType() == TopAbs_FACE || s.shape.ShapeType() == TopAbs_SOLID) facesOrSolids = true;
    for (auto& [mode, action] : myDisplayActions) action->setEnabled(!parts.empty() || facesOrSolids);
    const int current = currentDisplay();
    const int flags[] = {kShowPoints, kShowEdges, kShowFaces};
    for (int i = 0; i < 3; ++i) {
        if (!myDisplayFlagActs[i]) continue;
        myDisplayFlagActs[i]->setEnabled(current >= 0);
        myDisplayFlagActs[i]->setChecked(current >= 0 && (current & flags[i]));
    }
    if (myResetDisplayAct) myResetDisplayAct->setEnabled(facesOrSolids);
    if (myOrientationAct) {
        myOrientationAct->setEnabled(!parts.empty());
        myOrientationAct->setChecked(!parts.empty() && (parts.front()->lookIn(activeViewId()).display & kShowOrientation));
    }
    if (myConnectionsAct) {
        myConnectionsAct->setEnabled(!parts.empty());
        myConnectionsAct->setChecked(!parts.empty() && (parts.front()->lookIn(activeViewId()).display & kShowConnections));
    }
    if (myFrontAct) {
        myFrontAct->setEnabled(!parts.empty());
        myFrontAct->setChecked(!parts.empty() && parts.front()->lookIn(activeViewId()).front);
    }
}

void MainWindow::onItemChanged(QTreeWidgetItem* item, int column) {
    DLOG_SLOW("MainWindow::onItemChanged");
    if (column == kColName) {
        if (Part* p = partOf(item)) {
            if (isLocked(p) && item->text(kColName) != p->name) {  // locked: the name stays
                QSignalBlocker block(myTree);
                item->setText(kColName, p->name);
                showError(p->name + " is locked.");
                return;
            }
            if (p->name != item->text(kColName))
                addJournal({{"kind", "rename"},
                            {"title", "Rename"},
                            {"from", p->name},
                            {"changed", QJsonArray{QJsonObject{{"uid", p->uid}, {"name", item->text(kColName)}}}}});
            p->name = item->text(kColName);
            refreshProperties();
        }
    }
    setModified(true);
}

// ---------------------------------------------------------------------------
// Study files
// ---------------------------------------------------------------------------

void MainWindow::setModified(bool modified) {
    DLOG_SLOW("MainWindow::setModified");
    if (myLoading) return;
    myModified = modified;
    if (mySaveAct) mySaveAct->setEnabled(modified);
    setWindowModified(modified);
    if (modified) noteChange();  // a step for undo
}

void MainWindow::updateTitle() {
    DLOG_SLOW("MainWindow::updateTitle");
    const QString name = myStudyPath.isEmpty() ? "Untitled" : QFileInfo(myStudyPath).fileName();
    QString title = name + "[*] - Cadeos";
    if (!myDevStudyPath.isEmpty()) title += "  [development mode]";
    setWindowTitle(title);
    setWindowModified(myModified);
}

bool MainWindow::maybeSave() {
    DLOG_SLOW("MainWindow::maybeSave");
    if (!myModified) return true;
    const auto answer = QMessageBox::warning(
        this, "Cadeos", "The study has unsaved changes. Save them?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) return saveStudy();
    return answer == QMessageBox::Discard;
}

void MainWindow::newStudy() {
    DLOG_SLOW("MainWindow::newStudy");
    if (!maybeSave()) return;
    clearScene();
    closeExtraViews();  // a new study: one view, plain
    if (!myViews.empty())  // with the rotation mode last chosen (issue 125)
        myViews.front()->setCenterMode(
            Viewer::CenterMode(std::clamp(openSettings()->value("view/centerMode", 0).toInt(), 0, 2)));
    if (!myViews.empty()) setViewAntialiasing(myViews.front(), openSettings()->value("view/antialiasing", false).toBool());
    restoreCameras({});
    myExportFolder.clear();
    myViewBackgrounds.clear();
    applyBackground(myViewer);
    setViewSize(myViewer, QSize());
    createBaseObjects();
    myStudyPath.clear();
    myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
    updateTitle();
    resetUndo();
    myViewer->setStandardView(V3d_XnegYnegZpos);
}

void MainWindow::openStudy() {
    DLOG_SLOW("MainWindow::openStudy");
    if (!maybeSave()) return;
    const QString path = QFileDialog::getOpenFileName(this, "Open study", QString(),
                                                      study::kFileFilter);
    if (path.isEmpty()) return;
    openStudyFile(path);
}

/// Opens a study (File > Open, or given on the command line); a message if it cannot.
bool MainWindow::openStudyFile(const QString& path, QString* errorOut) {
    DLOG_SLOW("MainWindow::openStudyFile");
    QString error;
    if (!QFileInfo::exists(path)) error = "No such file.";
    else if (readStudy(path, nullptr, &error)) {
        myStudyPath = QFileInfo(path).absoluteFilePath();
        myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
        updateTitle();
        return true;
    }
    if (errorOut) *errorOut = error;
    else QMessageBox::warning(this, "Open study", "Could not open\n" + path + "\n\n" + error);
    return false;
}

bool MainWindow::saveStudy() {
    DLOG_SLOW("MainWindow::saveStudy");
    return myStudyPath.isEmpty() ? saveStudyAs() : saveStudyTo(myStudyPath);
}

bool MainWindow::saveStudyAs() {
    DLOG_SLOW("MainWindow::saveStudyAs");
    QString path = QFileDialog::getSaveFileName(
        this, "Save study as", myStudyPath.isEmpty() ? "untitled.cdos" : myStudyPath,
        study::kFileFilter);
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path += QString(".") + study::kSuffix;
    return saveStudyTo(path);
}

bool MainWindow::saveStudyTo(const QString& path) {
    DLOG_SLOW("MainWindow::saveStudyTo");
    // Save the final positions; Triangulate stays open (saving must not triangulate, issue 175).
    if (!(myPanel && myOp == Op::Triangulate)) finishOperation();
    QString error;
    if (!writeStudy(path, QJsonObject(), &error)) {
        QMessageBox::warning(this, "Save study", "Could not save\n" + path + "\n\n" + error);
        return false;
    }
    myStudyPath = path;
    myModified = false;
        if (mySaveAct) mySaveAct->setEnabled(false);
    // The log takes the study's name, next to it (issue 215; not the development session's).
    if (myDevStudyPath.isEmpty()) {
        const QFileInfo study(path);
        dlog::moveTo(study.absoluteDir().filePath(study.completeBaseName() + ".log"));
    }
    updateTitle();
    statusBar()->showMessage("Saved " + path, 5000);
    return true;
}

/// Writes the current scene to a study file. extraAppData is merged into the
/// application data (used by the development mode).
bool MainWindow::writeStudy(const QString& path, const QJsonObject& extraAppData, QString* error) {
    DLOG_SLOW("MainWindow::writeStudy");
    std::function<study::EntryToSave(QTreeWidgetItem*)> entryOf = [&](QTreeWidgetItem* it) {
        study::EntryToSave e;
        if (isLabel(it)) {
            e.label = true;
            e.collection = it->text(kColName);
            e.labelStyle = it->data(kColName, kRoleLabel).toString();
            return e;
        }
        if (const Part* p = partOf(it)) {
            e.part = p;
            for (int j = 0; j < it->childCount(); ++j) e.children.push_back(entryOf(it->child(j)));  // groups
            return e;
        }
        e.collection = it->text(kColName);
        e.collectionVisible = it->data(kColName, kRoleCollVisible).toBool();
        e.collectionViews = collectionViews(it);
        e.collectionSelectable = isCollectionSelectable(it);
        e.collectionLocked = it->data(kColName, kRoleCollLocked).toBool();
        e.collectionHighlight = it->data(kColName, kRoleHighlighted).toString();
        e.collectionExpanded = it->isExpanded();
        for (int j = 0; j < it->childCount(); ++j) e.children.push_back(entryOf(it->child(j)));
        return e;
    };
    std::vector<study::EntryToSave> entries;
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) entries.push_back(entryOf(myTree->topLevelItem(i)));
    // The target collection: its path of indices from the root.
    QJsonArray activePath;
    for (QTreeWidgetItem* c = myActiveCollection; c; c = c->parent())
        activePath.prepend(c->parent() ? c->parent()->indexOfChild(c) : myTree->indexOfTopLevelItem(c));

    study::Content content;
    content.view = myViewer->cameraState();
    QJsonObject counters;
    for (const auto& [kind, n] : myCounters) counters[prim::kindId(kind)] = n;
    content.app["counters"] = counters;
    QJsonObject names;
    for (const auto& [base, n] : myNameCounters) names[base] = n;
    content.app["nameCounters"] = names;
    content.app["collectionCounter"] = myCollectionCounter;
    content.app["activeCollection"] = activePath;  // indices from the root; empty: none
    content.app["views"] = viewsState();
    content.app["cameras"] = camerasState();
    content.app["nextUid"] = myNextUid;
    if (!myExportFolder.isEmpty()) content.app["exportFolder"] = myExportFolder;
    content.app["journal"] = myJournal;
    if (!myParameters.empty()) content.app["parameters"] = parametersJson();
    for (auto it = extraAppData.begin(); it != extraAppData.end(); ++it)
        content.app[it.key()] = it.value();

    if (!study::save(path, entries, content, error)) return false;
    for (const auto& up : myParts) up->meshChanged = false;  // saved with their meshes
    return true;
}

/// Replaces the current scene with the content of a study file.
/// On failure the current scene is left untouched.
bool MainWindow::readStudy(const QString& path, QJsonObject* appData, QString* error) {
    DLOG_SLOW("MainWindow::readStudy");
    std::vector<study::LoadedEntry> entries;
    study::Content content;
    if (!study::load(path, entries, content, error)) return false;

    myLoading = true;
    clearScene();
    closeExtraViews();  // the study's own views come back below
    std::function<void(study::LoadedEntry&, QTreeWidgetItem*)> add = [&](study::LoadedEntry& entry,
                                                                         QTreeWidgetItem* parent) {
        if (entry.part) {
            QTreeWidgetItem* item = insertPart(std::move(entry.part), parent);
            for (auto& child : entry.children) add(child, item);  // its groups
            return;
        }
        if (entry.label) {
            addLabel(entry.collection, entry.labelStyle, parent);
            return;
        }
        QTreeWidgetItem* item = addCollection(entry.collection, entry.collectionVisible,
                                              entry.collectionSelectable, parent);
        item->setData(kColName, kRoleCollLocked, entry.collectionLocked);
        if (!entry.collectionHighlight.isEmpty()) item->setData(kColName, kRoleHighlighted, entry.collectionHighlight);
        setCollectionViews(item, entry.collectionViews);
        for (auto& child : entry.children) add(child, item);
        item->setExpanded(entry.collectionExpanded);  // as it was saved
    };
    for (auto& entry : entries) add(entry, nullptr);
    // Target collection: a path of indices (older files: a top-level index).
    const QJsonValue active = content.app["activeCollection"];
    QJsonArray activePath = active.isArray() ? active.toArray() : QJsonArray();
    if (!active.isArray() && active.toInt(-1) >= 0) activePath.append(active.toInt());
    QTreeWidgetItem* target = nullptr;
    for (int k = 0; k < activePath.size(); ++k) {
        const int index = activePath[k].toInt();
        target = k == 0 ? myTree->topLevelItem(index) : (target ? target->child(index) : nullptr);
    }
    if (target) setActiveCollection(target);  // a folder, an object or a label
    const QJsonObject counters = content.app["counters"].toObject();
    for (auto it = counters.begin(); it != counters.end(); ++it) {
        PrimKind kind;
        if (prim::kindFromId(it.key(), kind)) myCounters[kind] = it.value().toInt();
    }
    const QJsonObject names = content.app["nameCounters"].toObject();
    for (auto it = names.begin(); it != names.end(); ++it) myNameCounters[it.key()] = it.value().toInt();
    myCollectionCounter =
        std::max(myCollectionCounter, content.app["collectionCounter"].toInt());
    restoreViews(content.app["views"].toObject());
    restoreCameras(content.app["cameras"].toArray());
    myNextUid = std::max<qint64>(1, content.app["nextUid"].toInteger(1));
    myExportFolder = content.app["exportFolder"].toString();
    giveUids();
    myJournal = content.app["journal"].toArray();
    readGhosts(content.app["ghosts"].toArray());
    readParameters(content.app["parameters"].toArray());
    for (int i = 0; i < myJournal.size(); ++i) {  // (no times kept: older journals had them)
        QJsonObject e = myJournal[i].toObject();
        if (e.remove("time"), true) myJournal[i] = e;
    }
    scheduleJournal();
    flattenFolderFlags();  // older studies: what their folders hid, deactivated or locked
    updateVisibility();
    refreshGhostTree();  // the ghosts' rows hidden (issue 240)
    myTree->clearSelection();
    myLoading = false;

    // Restore the camera once the window has its final size (older studies: the
    // active view's only; otherwise every view's, restoreViews).
    const QJsonObject view = content.view;
    if (!content.app.contains("views")) {
        if (view.isEmpty())
            QTimer::singleShot(0, myViewer, &Viewer::fitAll);
        else
            QTimer::singleShot(0, myViewer, [this, view] { myViewer->setCameraState(view); });
    }

    if (appData) *appData = content.app;
    resetUndo();
    return true;
}

// ---------------------------------------------------------------------------
// Window layout
// ---------------------------------------------------------------------------

/// The 3D views of the study: their numbers, layout, cameras, backgrounds.
QJsonObject MainWindow::viewsState() const {
    DLOG_SLOW("MainWindow::viewsState");
    QJsonObject state;
    QJsonArray ids;
    QJsonObject cameras, backgrounds;
    for (Viewer* v : myViews) {
        ids.append(v->id());
        cameras[QString::number(v->id())] = v->cameraState();
    }
    for (const auto& [id, colors] : myViewBackgrounds)
        backgrounds[QString::number(id)] = QJsonArray{colors.first.name(), colors.second.name()};
    state["ids"] = ids;
    state["active"] = myViewer->id();
    state["layout"] = QString::fromLatin1(myViewArea->saveState().toBase64());
    state["cameras"] = cameras;
    state["backgrounds"] = backgrounds;
    QJsonObject sizes;
    for (const auto& [id, size] : myViewSizes) sizes[QString::number(id)] = QJsonArray{size.width(), size.height()};
    state["sizes"] = sizes;
    QJsonObject names;  // titles given by the user (issue 129)
    for (QDockWidget* d : myViewDocks)
        for (Viewer* v : myViews)
            if (d->isAncestorOf(v) && d->windowTitle() != QString("3D view %1").arg(v->id()))
                names[QString::number(v->id())] = d->windowTitle();
    state["names"] = names;
    QJsonObject modes;  // rotation mode per view (issue 125)
    for (Viewer* v : myViews) modes[QString::number(v->id())] = int(v->centerMode());
    state["centerModes"] = modes;
    QJsonObject antialiasing;  // antialiasing per view (issue 125)
    for (Viewer* v : myViews) antialiasing[QString::number(v->id())] = v->antialiasing();
    state["antialiasing"] = antialiasing;
    QJsonArray sync;  // synchronized views
    for (const auto& [one, two] : mySyncPairs) sync.append(QJsonArray{one, two});
    state["sync"] = sync;
    return state;
}

/// A view's own size in physical pixels (also the size of its images),
/// centered in its window; an empty size: the view fills its window.
void MainWindow::setViewSize(Viewer* view, const QSize& size) {
    DLOG_SLOW("MainWindow::setViewSize");
    QWidget* border = view->parentWidget();
    auto* grid = qobject_cast<QGridLayout*>(border->parentWidget()->layout());
    if (size.isValid() && !size.isEmpty()) {
        myViewSizes[view->id()] = size;
        const double r = view->devicePixelRatioF();
        const QSize logical(int(std::lround(size.width() / r)), int(std::lround(size.height() / r)));
        view->setFixedSize(logical);
        border->setFixedSize(logical);
        if (grid) grid->setAlignment(border, Qt::AlignCenter);
    } else {
        myViewSizes.erase(view->id());
        view->setMinimumSize(0, 0);
        view->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        border->setMinimumSize(0, 0);
        border->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        if (grid) grid->setAlignment(border, Qt::Alignment());
    }
    view->resizeLater();
}

/// View size: width and height in pixels, or the whole window.
void MainWindow::chooseViewSize(Viewer* view) {
    DLOG_SLOW("MainWindow::chooseViewSize");
    QDialog dialog(this);
    dialog.setWindowTitle(QString("Size of 3D view %1").arg(view->id()));
    auto* form = new QFormLayout(&dialog);
    Standard_Integer w = 0, h = 0;
    view->view()->Window()->Size(w, h);
    auto* width = new NumberEdit(w);
    auto* height = new NumberEdit(h);
    width->setIntegerOnly(true);
    height->setIntegerOnly(true);
    form->addRow("Width (pixels)", width);
    form->addRow("Height (pixels)", height);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QPushButton* fill = box->addButton("Fill the window", QDialogButtonBox::ResetRole);
    bool filling = false;
    connect(fill, &QPushButton::clicked, &dialog, [&] {
        filling = true;
        dialog.accept();
    });
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(box);
    while (dialog.exec() == QDialog::Accepted) {
        if (filling) {
            setViewSize(view, QSize());
            return;
        }
        bool okW = false, okH = false;
        const double vw = width->value(&okW), vh = height->value(&okH);
        if (okW && okH && vw >= 1 && vh >= 1 && vw == std::round(vw) && vh == std::round(vh)) {
            setViewSize(view, QSize(int(vw), int(vh)));
            return;
        }
        QMessageBox::warning(&dialog, "View size", "Width and height: whole numbers of pixels, 1 or more.");
    }
}

/// Back to the first view only (the others deleted at once).
void MainWindow::closeExtraViews() {
    DLOG_SLOW("MainWindow::closeExtraViews");
    setActiveView(myViews.front());
    while (myViewDocks.size() > 1) delete myViewDocks.back();  // its destroyed() handler cleans up
    myViewCounter = 1;
}

/// The views of a study (older studies: those of the preferences, as before).
void MainWindow::restoreViews(const QJsonObject& state) {
    DLOG_SLOW("MainWindow::restoreViews");
    QList<int> ids;
    QByteArray layout;
    if (state.isEmpty()) {
        const auto s = openSettings();
        for (const QString& id : s->value("window/viewIds").toStringList()) ids << id.toInt();
        layout = s->value("window/viewArea").toByteArray();
    } else {
        for (const QJsonValue& v : state["ids"].toArray()) ids << v.toInt();
        layout = QByteArray::fromBase64(state["layout"].toString().toLatin1());
    }
    myViewBackgrounds.clear();
    const QJsonObject backgrounds = state["backgrounds"].toObject();
    for (auto it = backgrounds.begin(); it != backgrounds.end(); ++it) {
        const QJsonArray c = it.value().toArray();
        if (c.size() == 2 && QColor(c[0].toString()).isValid() && QColor(c[1].toString()).isValid())
            myViewBackgrounds[it.key().toInt()] = {QColor(c[0].toString()), QColor(c[1].toString())};
    }
    for (int id : ids)
        if (id > 1) addView(id);
    if (!layout.isEmpty()) myViewArea->restoreState(layout);
    for (Viewer* v : myViews) applyBackground(v);
    const QJsonObject antialiasing = state["antialiasing"].toObject();
    for (Viewer* v : myViews)
        if (antialiasing.contains(QString::number(v->id()))) setViewAntialiasing(v, antialiasing[QString::number(v->id())].toBool());
    const QJsonObject modes = state["centerModes"].toObject();
    for (Viewer* v : myViews)
        if (modes.contains(QString::number(v->id())))
            v->setCenterMode(Viewer::CenterMode(std::clamp(modes[QString::number(v->id())].toInt(), 0, 2)));
    const QJsonObject names = state["names"].toObject();
    for (QDockWidget* d : myViewDocks)
        for (Viewer* v : myViews)
            if (d->isAncestorOf(v) && names.contains(QString::number(v->id())))
                d->setWindowTitle(names[QString::number(v->id())].toString());
    const QJsonObject sizes = state["sizes"].toObject();
    for (Viewer* v : myViews) {
        const QJsonArray size = sizes[QString::number(v->id())].toArray();
        setViewSize(v, size.size() == 2 ? QSize(size[0].toInt(), size[1].toInt()) : QSize());
    }
    const QJsonObject cameras = state["cameras"].toObject();
    for (Viewer* v : myViews) {
        const QJsonObject camera = cameras[QString::number(v->id())].toObject();
        if (!camera.isEmpty()) QTimer::singleShot(0, v, [v, camera] { v->setCameraState(camera); });
    }
    // Synchronized views (after their cameras).
    std::vector<std::pair<int, int>> sync;
    for (const QJsonValue& pair : state["sync"].toArray())
        if (pair.toArray().size() == 2) sync.emplace_back(pair.toArray()[0].toInt(), pair.toArray()[1].toInt());
    QTimer::singleShot(0, this, [this, sync] {
        for (const auto& [one, two] : sync) {
            const auto has = [this](int id) {
                return std::any_of(myViews.begin(), myViews.end(), [id](Viewer* v) { return v->id() == id; });
            };
            if (has(one) && has(two)) setViewsSynchronized(one, two, true);
        }
    });
    for (Viewer* v : myViews)
        if (v->id() == state["active"].toInt()) setActiveView(v);
    // A layout leaving a view out of sight: the views side by side again. (A view in
    // tabs behind another one is out of sight on purpose.)
    QTimer::singleShot(0, this, [this] {
        const QRect area = myViewArea->rect();
        for (QDockWidget* d : myViewDocks) {
            if (!myViewArea->tabifiedDockWidgets(d).isEmpty()) continue;
            const QRect g = d->isFloating() ? QRect() : d->geometry();
            if (d->isHidden() || (!d->isFloating() && (!area.intersects(g) || g.width() < 50 || g.height() < 50))) {
                dlog::write("layout", QString("%1 out of sight (%2, %3, %4 x %5): views laid out again")
                                          .arg(d->objectName()).arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()));
                resetViewLayout();
                return;
            }
        }
    });
}

/// The Cameras panel above the tree, small.
void MainWindow::placeCamerasDock() {
    splitDockWidget(myCamerasDock, myDock, Qt::Vertical);
    myCamerasDock->show();
    resizeDocks({myCamerasDock, myDock}, {120, 600}, Qt::Vertical);
}

void MainWindow::restoreLayout() {
    DLOG_SLOW("MainWindow::restoreLayout");
    const auto s = openSettings();
    restoreGeometry(s->value("window/geometry").toByteArray());
    restoreState(s->value("window/state").toByteArray(), kLayoutVersion);
    if (mySketchDock && !mySketching) mySketchDock->hide();  // (saved while sketching: only while sketching)
    // (Restoring a dock gives it its content's minimum width: the tree can be narrow.)
    myDock->setMinimumWidth(120);
    // A layout saved before the Cameras panel existed: above the tree.
    if (!s->value("window/camerasPlaced", false).toBool()) {
        placeCamerasDock();
        s->setValue("window/camerasPlaced", true);
    }
    // A layout saved before the Journal existed: the Journal as a tab next to Info.
    if (!s->value("window/journalPlaced", false).toBool()) {
        tabifyDockWidget(myInfoDock, myJournalDock);
        myJournalDock->show();
        myOperationDock->raise();
        s->setValue("window/journalPlaced", true);
    }
    myHoverAct->setChecked(s->value("view/hoverHighlight", true).toBool());
    setIconSize(s->value("view/iconSize", myIconSize).toInt());
    for (Viewer* v : myViews) v->setRotationZoneRatio(s->value("view/rotationZone", 0.45).toDouble());
    for (Viewer* v : myViews) v->setRotationZoneShown(s->value("view/showRotationZone", true).toBool());
    for (Viewer* v : myViews) v->setRotationZoneSquare(s->value("view/rotationZoneSquare", false).toBool());
    for (Viewer* v : myViews) v->setRotationCenterShown(s->value("view/showRotationCenter", false).toBool());
    // (One mouse layout: left drag selects, right drag rotates; the other one was removed on 2026-12-12.)
    for (Viewer* v : myViews) v->setRotationStyle(s->value("view/rotationStyle", "gravity").toString() == "sceneCenter"
                                   ? Viewer::RotationStyle::SceneCenter
                                   : Viewer::RotationStyle::GravityPoint);
    setIsoLines(s->value("view/isoLines", 1).toInt());
    {  // the material of objects without their own (Material): reflection, ambient, diffuse
        const QStringList m = s->value("view/material").toString().split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < 3 && i < m.size(); ++i) gDefaultMaterial[i] = std::clamp(m[i].toDouble(), 0.0, 1.0);
    }
    gSnapPixels = s->value("view/snapPixels", 10.0).toDouble();
    gPreviewLimit = s->value("view/previewLimit", 20000.0).toDouble();
    gOptions.copy = s->value("operations/copy", false).toBool();
    gOptions.deleteSources = s->value("operations/deleteSources", false).toBool();
    gOptions.hideParents = s->value("operations/hideParents", false).toBool();
    gOptions.showOriginal = s->value("operations/showOriginal", true).toBool();
    gOptions.preview = s->value("operations/preview", true).toBool();
    gOptions.onTop = s->value("operations/onTop", 0).toInt();
    gOptions.previewDisplay = s->value("operations/previewDisplay", kShowEdges | kShowFaces).toInt();
    gOptions.previewLevel = s->value("operations/previewLevel", 3).toDouble();
    gDefaultDeflection = std::pow(10.0, -s->value("view/precisionLevel", 3.0).toDouble());
    gLabelStyle = QJsonDocument::fromJson(s->value("labels/style").toString().toUtf8()).object();
    gMeshEdgeWidth = s->value("mesh/edgeWidth", 0.5).toDouble();
    gArrowPixels = s->value("view/arrowPixels", 10.0).toDouble();
    applyViewCube();
    Viewer::setInvertZoom(s->value("view/invertZoom", false).toBool());
    myMiddleClickOk = s->value("view/middleClickOk", false).toBool();
    setLineStyle(s->value("view/pointSize", 11).toInt(), s->value("view/edgeWidth", 1.5).toDouble(),
                 s->value("view/isoWidth", 1.0).toDouble());
}

void MainWindow::loadTheme() {
    DLOG_SLOW("MainWindow::loadTheme");
    const auto s = openSettings();
    const std::pair<QColor*, const char*> colors[] = {
        {&gTheme.object, "object"}, {&gTheme.lines, "lines"}, {&gTheme.edges, "edges"},
        {&gTheme.hover, "hover"}, {&gTheme.channels[0], "channel1"}, {&gTheme.channels[1], "channel2"},
        {&gTheme.channels[2], "channel3"}, {&gTheme.channels[3], "channel4"}, {&gTheme.preview, "preview"},
        {&gTheme.backgroundTop, "backgroundTop"}, {&gTheme.backgroundBottom, "backgroundBottom"}};
    for (const auto& [color, key] : colors) {
        const QColor saved(s->value(QString("theme/") + key).toString());
        if (saved.isValid()) *color = saved;
    }
}

void MainWindow::saveTheme() {
    DLOG_SLOW("MainWindow::saveTheme");
    const auto s = openSettings();
    s->setValue("theme/object", gTheme.object.name());
    s->setValue("theme/lines", gTheme.lines.name());
    s->setValue("theme/edges", gTheme.edges.name());
    s->setValue("theme/hover", gTheme.hover.name());
    for (int i = 0; i < 4; ++i) s->setValue(QString("theme/channel%1").arg(i + 1), gTheme.channels[i].name());
    s->setValue("theme/preview", gTheme.preview.name());
    s->setValue("theme/backgroundTop", gTheme.backgroundTop.name());
    s->setValue("theme/backgroundBottom", gTheme.backgroundBottom.name());
}

/// The theme's colors on the view (highlights, edges); objects keep their own
/// color (the theme gives new objects theirs).
void MainWindow::applyTheme() {
    DLOG_SLOW("MainWindow::applyTheme");
    const QColor channel = gTheme.channels[myActiveChannel];
    myViewer->setHighlightColors(occColor(gTheme.hover), occColor(channel), occColor(channel));
    // The tree too: selected items on the channel's color (text black or white,
    // whichever reads better); objects of selected sub-shapes: a light shade.
    QPalette treePalette = myTree->palette();
    const QColor text = qGray(channel.rgb()) > 140 ? Qt::black : Qt::white;
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive}) {
        treePalette.setColor(g, QPalette::Highlight, channel);
        treePalette.setColor(g, QPalette::HighlightedText, text);
    }
    myTree->setPalette(treePalette);
    updateOwnerHighlight();
    for (int i = 0; i < kChannels; ++i)
        if (myChannelActs[i]) myChannelActs[i]->setIcon(icons::channel(i + 1, gTheme.channels[i]));
    const auto& ctx = myViewer->context();
    // The edges' color on every object: only when it changed (redrawing every
    // object made undo and channel switches slow with big shapes).
    static QColor appliedEdges;
    const bool edgesChanged = appliedEdges != gTheme.edges;
    appliedEdges = gTheme.edges;
    for (const auto& up : myParts) {
        if (up->edges.IsNull() || !edgesChanged) continue;
        up->edges->SetColor(occColor(gTheme.edges));
        up->vertices->SetColor(occColor(gTheme.edges));
        up->vertices->Attributes()->SetPointAspect(pointAspect(occColor(gTheme.edges)));
        if (ctx->IsDisplayed(up->edges)) ctx->Redisplay(up->edges, Standard_False);
        if (ctx->IsDisplayed(up->vertices)) ctx->Redisplay(up->vertices, Standard_False);
        syncShadows(up.get());  // the views' drawings
    }
    ctx->UpdateCurrentViewer();
    for (Viewer* v : myViews) applyBackground(v);
}

/// A view's background: its own colors, or the theme's.
void MainWindow::applyBackground(Viewer* view) {
    DLOG_SLOW("MainWindow::applyBackground");
    const auto own = myViewBackgrounds.find(view->id());
    const bool mine = own != myViewBackgrounds.end();
    view->setBackground(occColor(mine ? own->second.first : gTheme.backgroundTop),
                        occColor(mine ? own->second.second : gTheme.backgroundBottom));
}

/// Background colors of one view (top and bottom of its gradient), live; Default:
/// the preferences' again.
void MainWindow::chooseViewBackground(Viewer* view) {
    DLOG_SLOW("MainWindow::chooseViewBackground");
    const auto saved = myViewBackgrounds;
    std::pair<QColor, QColor> colors{gTheme.backgroundTop, gTheme.backgroundBottom};
    if (auto it = myViewBackgrounds.find(view->id()); it != myViewBackgrounds.end()) colors = it->second;
    QDialog dialog(this);
    dialog.setWindowTitle(QString("Background of 3D view %1").arg(view->id()));
    auto* form = new QFormLayout(&dialog);
    QPushButton* buttons[2] = {new QPushButton, new QPushButton};
    auto paint = [&] {
        for (int i = 0; i < 2; ++i) {
            const QColor& c = i == 0 ? colors.first : colors.second;
            buttons[i]->setText(c.name());
            buttons[i]->setStyleSheet(QString("background-color: %1; color: %2").arg(c.name(), c.lightness() > 128 ? "black" : "white"));
        }
    };
    paint();
    for (int i = 0; i < 2; ++i) {
        connect(buttons[i], &QPushButton::clicked, &dialog, [&, i] {
            QColor& c = i == 0 ? colors.first : colors.second;
            const QColor chosen = QColorDialog::getColor(c, &dialog, "Color");
            if (!chosen.isValid()) return;
            c = chosen;
            myViewBackgrounds[view->id()] = colors;
            paint();
            applyBackground(view);
        });
        form->addRow(i == 0 ? "Top" : "Bottom", buttons[i]);
    }
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QPushButton* reset = box->addButton("Default", QDialogButtonBox::ResetRole);
    connect(reset, &QPushButton::clicked, &dialog, [&] {
        myViewBackgrounds.erase(view->id());
        colors = {gTheme.backgroundTop, gTheme.backgroundBottom};
        paint();
        applyBackground(view);
    });
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(box);
    if (dialog.exec() != QDialog::Accepted) myViewBackgrounds = saved;
    applyBackground(view);  // saved with the study's views (like their cameras)
}

void MainWindow::setUnitMeters(bool meters) {
    DLOG_SLOW("MainWindow::setUnitMeters");
    myUnitMeters = meters;
    prim::setBaseSize(meters ? 1.0 : 1000.0);
    shapeio::setModelUnitMeters(meters);
}

void MainWindow::toggleOrientation() {
    DLOG_SLOW("MainWindow::toggleOrientation");
    const auto parts = selectedObjects();
    if (parts.empty()) {
        updateDisplayActions();
        return;
    }
    const int view = activeViewId();
    const bool on = !(parts.front()->lookIn(view).display & kShowOrientation);
    for (Part* p : parts) {
        if (isViewAid(p->kind) || p->ais.IsNull()) continue;
        Part::ViewLook look = p->lookIn(view);
        const int flags = on ? look.display | kShowOrientation : look.display & ~kShowOrientation;
        if (flags == look.display) continue;
        look.display = flags;
        refreshGeometry(p, [p, look, view, ids = viewIds()] { p->setLookIn(view, look, ids); }, false);
    }
    updateVisibility();
    updateOrientationSelected();
    setModified(true);
    updateDisplayActions();
}

void MainWindow::toggleConnections() {
    DLOG_SLOW("MainWindow::toggleConnections");
    const auto parts = selectedObjects();
    if (parts.empty()) {
        updateDisplayActions();
        return;
    }
    const int view = activeViewId();
    const bool on = !(parts.front()->lookIn(view).display & kShowConnections);
    for (Part* p : parts) {
        if (isViewAid(p->kind) || p->ais.IsNull()) continue;
        Part::ViewLook look = p->lookIn(view);
        const int flags = on ? look.display | kShowConnections : look.display & ~kShowConnections;
        if (flags == look.display) continue;
        look.display = flags;
        refreshGeometry(p, [p, look, view, ids = viewIds()] { p->setLookIn(view, look, ids); }, false);
    }
    syncCarrierConnections();
    myViewer->context()->UnhilightSelected(Standard_False);
    myViewer->context()->HilightSelected(Standard_True);
    updateVisibility();
    setModified(true);
    updateDisplayActions();
}

/// The selection highlight is drawn by each object's carrier, styled with view 1's look: its shared edges dashed or
/// not as Connections in the active view (issue 201: solid when selected in another view).
void MainWindow::syncCarrierConnections() {
    const int view = activeViewId();
    for (const auto& up : myParts) {
        Part* p = up.get();
        if (p->ais.IsNull() || isViewAid(p->kind)) continue;
        const bool want = p->lookIn(view).display & kShowConnections;
        const Handle(Prs3d_Drawer)& drawer = p->ais->Attributes();
        const Handle(Prs3d_LineAspect) shared = drawer->UnFreeBoundaryAspect();
        if (shared.IsNull()) continue;
        const bool dashed = shared->Aspect()->Type() != Aspect_TOL_SOLID;
        if (dashed == want) continue;
        Handle(Prs3d_LineAspect) aspect =
            new Prs3d_LineAspect(shared->Aspect()->Color(), want ? Aspect_TOL_DASH : Aspect_TOL_SOLID, shared->Aspect()->Width());
        if (want) aspect->Aspect()->SetLinePattern(kSharedEdgePattern);
        drawer->SetUnFreeBoundaryAspect(aspect);
        p->ais->SetToUpdate(PartPresentation::kHighlightMode);
    }
}

/// Preferences: point size, edge and isoline widths; every object is drawn again.
void MainWindow::setLineStyle(int pointSize, double edgeWidth, double isoWidth) {
    DLOG_SLOW("MainWindow::setLineStyle");
    gPointSize = pointSize;
    gEdgeWidth = edgeWidth;
    gIsoWidth = isoWidth;
    myViewer->setSelectedEdgeWidth(edgeWidth + 1);
    for (const auto& up : myParts)
        if (!up->ais.IsNull()) refreshGeometry(up.get(), [] {}, false);
    updateVisibility();
}

void MainWindow::setDefaultPrecision(double coefficient) {
    DLOG_SLOW("MainWindow::setDefaultPrecision");
    if (std::abs(coefficient - gDefaultDeflection) <= 1e-15) return;
    gDefaultDeflection = coefficient;
    for (const auto& up : myParts) {  // the objects without a precision of their own
        Part* p = up.get();
        if (p->deflection > 0 || p->ais.IsNull()) continue;
        refreshGeometry(p, [p] {
            BRepTools::Clean(p->shape);  // tessellated again with the new precision
            p->meshDeflection = 0;
        }, false);
    }
    updateVisibility();
}

void MainWindow::setIsoLines(int count) {
    DLOG_SLOW("MainWindow::setIsoLines");
    gIsoLines = std::clamp(count, 0, 20);
    reapplyAppearances();
}

/// Every object drawn again with the appearance preferences (isolines, default material).
void MainWindow::reapplyAppearances() {
    DLOG_SLOW("MainWindow::reapplyAppearances");
    const auto& ctx = myViewer->context();
    for (const auto& up : myParts) {
        applyAppearance(*up);
        ctx->Redisplay(up->ais, Standard_False);
        syncShadows(up.get());
    }
    ctx->UpdateCurrentViewer();
}

void MainWindow::setIconSize(int pixels) {
    DLOG_SLOW("MainWindow::setIconSize");
    myIconSize = std::clamp(pixels, 1, 512);
    for (QToolBar* bar : findChildren<QToolBar*>()) bar->setIconSize(QSize(myIconSize, myIconSize));
    scheduleLayoutSave();
}

/// Edit > Preferences: applied immediately, saved with the window layout.
void MainWindow::showPreferences(const QString& openTab) {
    DLOG_SLOW("MainWindow::showPreferences");
    QDialog dialog(this);
    dialog.setWindowTitle("Preferences");
    // Tabs, each one scrolled when the window is too small for it.
    auto* dialogLayout = new QVBoxLayout(&dialog);
    auto* tabs = new QTabWidget;
    dialogLayout->addWidget(tabs);
    auto page = [tabs](const QString& title) {
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* inner = new QWidget;
        auto* layout = new QFormLayout(inner);
        scroll->setWidget(inner);
        tabs->addTab(scroll, title);
        return layout;
    };
    QFormLayout* interfacePage = page("Interface");
    QFormLayout* mousePage = page("Mouse");
    QFormLayout* displayPage = page("Display");
    QFormLayout* colorsPage = page("Colors");
    QFormLayout* operationsPage = page("Operations");
    QFormLayout* agentsPage = page("AI agents");
    QFormLayout* form = interfacePage;
    // Return never closes the preferences: it only ends a value.
    dialog.installEventFilter(new ReturnEater(&dialog));
    // A value is applied when it is ended (Return, the focus leaving) or stepped by the wheel.
    auto onCommit = [this](NumberEdit* edit, auto apply) {
        connect(edit, &QLineEdit::editingFinished, this, apply);
        connect(edit, &NumberEdit::stepped, this, apply);
    };
    // Number fields take any text; a value that cannot be used turns them red.
    auto refuse = [](NumberEdit* edit, const QString& why) {
        edit->setStyleSheet("background-color: #ffc0c0");
        edit->setToolTip(why);
    };
    auto* iconSize = new NumberEdit(myIconSize);
    iconSize->setIntegerOnly(true);
    iconSize->setStep(2);
    onCommit(iconSize, [this, iconSize, refuse] {
        bool ok = false;
        const double v = iconSize->value(&ok);
        if (!ok) return;
        if (v < 1 || v > 512) return refuse(iconSize, "From 1 to 512 pixels");
        setIconSize(int(v));
    });
    form->addRow("Toolbar icon size (px)", iconSize);
    {
        const auto s = openSettings();
        auto* position = new QComboBox;
        position->addItems({"None", "Under the icons", "Beside the icons"});
        position->setCurrentIndex(std::clamp(s->value("toolbar/labelPosition", 0).toInt(), 0, 2));
        connect(position, &QComboBox::currentIndexChanged, this, [this](int index) {
            openSettings()->setValue("toolbar/labelPosition", index);
            applyToolbarLabels();
        });
        form->addRow("Toolbar labels", position);
        auto* fontSize = new NumberEdit(s->value("toolbar/labelFontSize", 0.0).toDouble());
        fontSize->setStep(1);
        onCommit(fontSize, [this, fontSize, refuse] {
            bool ok = false;
            const double v = fontSize->value(&ok);
            if (!ok) return;
            if (v < 0 || v > 200) return refuse(fontSize, "From 0 (the usual size) to 200 points");
            openSettings()->setValue("toolbar/labelFontSize", v);
            applyToolbarLabels();
        });
        form->addRow("Label font size (pt, 0: usual)", fontSize);
        auto* bold = new QCheckBox("Bold");
        auto* italic = new QCheckBox("Italic");
        bold->setChecked(s->value("toolbar/labelBold", false).toBool());
        italic->setChecked(s->value("toolbar/labelItalic", false).toBool());
        for (auto [box, key] : {std::pair<QCheckBox*, const char*>{bold, "toolbar/labelBold"}, {italic, "toolbar/labelItalic"}})
            connect(box, &QCheckBox::toggled, this, [this, key = QString(key)](bool on) {
                openSettings()->setValue(key, on);
                applyToolbarLabels();
            });
        auto* styleRow = new QWidget;
        auto* styleLayout = new QHBoxLayout(styleRow);
        styleLayout->setContentsMargins(0, 0, 0, 0);
        styleLayout->addWidget(bold);
        styleLayout->addWidget(italic);
        auto* editLabels = new QPushButton("Labels...");
        connect(editLabels, &QPushButton::clicked, this, [this, &dialog] { editToolbarLabels(&dialog); });
        styleLayout->addWidget(editLabels);
        styleLayout->addStretch();
        form->addRow("Label style", styleRow);
    }
    form = mousePage;
    auto* style = new QComboBox;
    style->addItems({"Around the gravity point", "Around the center of the scene"});
    style->setCurrentIndex(myViewer->rotationStyle() == Viewer::RotationStyle::SceneCenter ? 1 : 0);
    connect(style, &QComboBox::currentIndexChanged, this, [this](int index) {
        for (Viewer* v : myViews) v->setRotationStyle(index == 1 ? Viewer::RotationStyle::SceneCenter
                                              : Viewer::RotationStyle::GravityPoint);
        scheduleLayoutSave();
    });
    form->addRow("Mouse rotation", style);
    auto* showCenter = new QCheckBox("Show the rotation center (when set by a click)");
    showCenter->setChecked(myViewer->rotationCenterShown());
    connect(showCenter, &QCheckBox::toggled, this, [this](bool on) {
        for (Viewer* v : myViews) v->setRotationCenterShown(on);
        scheduleLayoutSave();
    });
    form->addRow(QString(), showCenter);
    auto* zone = new NumberEdit(myViewer->rotationZoneRatio());
    zone->setStep(0.05);
    onCommit(zone, [this, zone, refuse] {
        bool ok = false;
        const double ratio = zone->value(&ok);
        if (!ok) return;
        if (ratio <= 0) return refuse(zone, "Must be positive");
        for (Viewer* v : myViews) v->setRotationZoneRatio(ratio);
        scheduleLayoutSave();
    });
    form->addRow("Screen-plane rotation zone", zone);
    auto* shape = new QComboBox;
    shape->addItems({"Circle", "Square"});
    shape->setCurrentIndex(myViewer->rotationZoneSquare() ? 1 : 0);
    connect(shape, &QComboBox::currentIndexChanged, this, [this](int index) {
        for (Viewer* v : myViews) v->setRotationZoneSquare(index == 1);
        scheduleLayoutSave();
    });
    form->addRow("Rotation zone shape", shape);
    auto* showZone = new QCheckBox("Show the rotation zone circle during rotations");
    showZone->setChecked(myViewer->rotationZoneShown());
    connect(showZone, &QCheckBox::toggled, this, [this](bool on) {
        for (Viewer* v : myViews) v->setRotationZoneShown(on);
        scheduleLayoutSave();
    });
    form->addRow(QString(), showZone);
    form = displayPage;
    auto* isos = new NumberEdit(gIsoLines);
    isos->setIntegerOnly(true);
    onCommit(isos, [this, isos, refuse] {
        bool ok = false;
        const double n = isos->value(&ok);
        if (!ok) return;
        if (n < 0 || n > 1000) return refuse(isos, "From 0 to 1000");
        setIsoLines(int(n));
        scheduleLayoutSave();
    });
    form->addRow("Isolines (wireframe)", isos);
    // The material of objects without their own (Material): reflection, ambient, diffuse, 0 to 1.
    const char* materialLabels[3] = {"Reflection (0 matte, 1 mirror)", "Ambient (faces away from the light)",
                                     "Diffuse (added facing the light)"};
    for (int i = 0; i < 3; ++i) {
        auto* edit = new NumberEdit(gDefaultMaterial[i]);
        edit->setStep(0.05);
        onCommit(edit, [this, edit, refuse, i] {
            bool ok = false;
            const double v = edit->value(&ok);
            if (!ok) return;
            if (v < 0 || v > 1) return refuse(edit, "From 0 to 1");
            edit->setStyleSheet(QString());
            gDefaultMaterial[i] = v;
            openSettings()->setValue("view/material", QString("%1 %2 %3").arg(gDefaultMaterial[0]).arg(gDefaultMaterial[1]).arg(gDefaultMaterial[2]));
            reapplyAppearances();
        });
        form->addRow(QString("Default %1").arg(QString(materialLabels[i]).left(1).toLower() + QString(materialLabels[i]).mid(1)), edit);
    }
    // The display precision of objects without their own: level n = coefficient 10^-n.
    auto* precision = new NumberEdit(-std::log10(gDefaultDeflection));
    precision->setStep(0.5);
    onCommit(precision, [this, precision, refuse] {
        bool ok = false;
        const double level = precision->value(&ok);
        if (!ok) return;
        if (level < 0 || level > 12) return refuse(precision, "From 0 to 12");
        precision->setStyleSheet(QString());
        openSettings()->setValue("view/precisionLevel", level);
        setDefaultPrecision(std::pow(10.0, -level));
    });
    form->addRow("Display precision (level)", precision);
    // Point size (whole pixels), edge and isoline widths: positive.
    const std::tuple<const char*, const char*, double, bool> styles[] = {
        {"Point size", "view/pointSize", double(gPointSize), true},
        {"Edge width", "view/edgeWidth", gEdgeWidth, false},
        {"Isoline width", "view/isoWidth", gIsoWidth, false}};
    for (const auto& [label, key, value, whole] : styles) {
        auto* edit = new NumberEdit(value);
        edit->setIntegerOnly(whole);
        edit->setStep(whole ? 1 : 0.5);
        const QString settingsKey = key;
        onCommit(edit, [this, edit, refuse, settingsKey] {
            bool ok = false;
            const double v = edit->value(&ok);
            if (!ok) return;
            if (v <= 0) return refuse(edit, "Greater than 0");
            int point = gPointSize;
            double edgeWidth = gEdgeWidth, isoWidth = gIsoWidth;
            if (settingsKey == "view/pointSize") point = int(v);
            else if (settingsKey == "view/edgeWidth") edgeWidth = v;
            else isoWidth = v;
            setLineStyle(point, edgeWidth, isoWidth);
            openSettings()->setValue(settingsKey, v);
        });
        form->addRow(label, edit);
    }
    // The triangles' edges of the meshes (Mesh > Triangle edges): fractions of a pixel too.
    auto* meshEdge = new NumberEdit(gMeshEdgeWidth);
    meshEdge->setStep(0.1);
    onCommit(meshEdge, [this, meshEdge, refuse] {
        bool ok = false;
        const double v = meshEdge->value(&ok);
        if (!ok) return;
        if (v <= 0) return refuse(meshEdge, "Greater than 0");
        meshEdge->setStyleSheet(QString());
        gMeshEdgeWidth = v;
        openSettings()->setValue("mesh/edgeWidth", v);
        for (const auto& up : myParts) updateDrawings(up.get());  // the shown meshes follow
        for (Viewer* view : myViews) view->view()->Redraw();
    });
    form->addRow("Mesh edge width", meshEdge);
    // Arrows of the measures and of the sketch dimensions, in pixels (constant on screen).
    auto* arrow = new NumberEdit(gArrowPixels);
    arrow->setStep(1);
    onCommit(arrow, [this, arrow, refuse] {
        bool ok = false;
        const double v = arrow->value(&ok);
        if (!ok) return;
        if (v <= 0) return refuse(arrow, "Greater than 0");
        arrow->setStyleSheet(QString());
        gArrowPixels = v;
        openSettings()->setValue("view/arrowPixels", v);
        refreshMeasureArrows(true);
        if (mySketching) updateSketchDisplay();
    });
    form->addRow("Measure arrow size", arrow);
    // The orientation cube, bottom right of the 3D views: shown or not, its size.
    auto* cube = new QCheckBox("Orientation cube");
    cube->setChecked(openSettings()->value("view/viewCube", true).toBool());
    connect(cube, &QCheckBox::toggled, this, [this](bool on) {
        openSettings()->setValue("view/viewCube", on);
        applyViewCube();
    });
    form->addRow(cube);
    auto* cubeSize = new NumberEdit(openSettings()->value("view/viewCubeSize", 90).toInt());
    cubeSize->setStep(10);
    onCommit(cubeSize, [this, cubeSize, refuse] {
        bool ok = false;
        const double v = cubeSize->value(&ok);
        if (!ok) return;
        if (v < 20) return refuse(cubeSize, "20 or more");
        cubeSize->setStyleSheet(QString());
        openSettings()->setValue("view/viewCubeSize", int(std::round(v)));
        applyViewCube();
    });
    form->addRow("Orientation cube size (pixels)", cubeSize);
    auto* antialiasing = new QCheckBox("New 3D views antialiased");  // each view: its own button
    antialiasing->setChecked(openSettings()->value("view/antialiasing", false).toBool());
    connect(antialiasing, &QCheckBox::toggled, this, [](bool on) { openSettings()->setValue("view/antialiasing", on); });
    form->addRow("Antialiasing", antialiasing);
    form = mousePage;
    auto* invertZoom = new QCheckBox("Invert zoom direction");  // the wheel and the mouse drag (issue 138)
    invertZoom->setChecked(openSettings()->value("view/invertZoom", false).toBool());
    connect(invertZoom, &QCheckBox::toggled, this, [](bool on) {
        openSettings()->setValue("view/invertZoom", on);
        Viewer::setInvertZoom(on);
    });
    form->addRow("Zoom", invertZoom);
    // A middle click (no drag: a drag still pans) does OK during an operation (issue 140).
    auto* middleOk = new QCheckBox("Confirm operations with middle-click as well");
    middleOk->setChecked(openSettings()->value("view/middleClickOk", false).toBool());
    connect(middleOk, &QCheckBox::toggled, this, [this](bool on) {
        openSettings()->setValue("view/middleClickOk", on);
        myMiddleClickOk = on;
    });
    form->addRow("Operations", middleOk);
    auto* snap = new NumberEdit(gSnapPixels);
    snap->setIntegerOnly(true);  // whole pixels
    snap->setStep(1);
    onCommit(snap, [snap, refuse] {
        bool ok = false;
        const double v = snap->value(&ok);
        if (!ok) return;
        if (v < 0) return refuse(snap, "0 or more");
        gSnapPixels = v;
        openSettings()->setValue("view/snapPixels", v);
    });
    form->addRow("Snap distance (pixels)", snap);
    form = operationsPage;
    auto* previewLimit = new NumberEdit(gPreviewLimit);
    previewLimit->setIntegerOnly(true);
    previewLimit->setStep(1000);
    onCommit(previewLimit, [previewLimit, refuse] {
        bool ok = false;
        const double v = previewLimit->value(&ok);
        if (!ok) return;
        if (v < 0) return refuse(previewLimit, "0 or more");
        gPreviewLimit = v;
        openSettings()->setValue("view/previewLimit", v);
    });
    form->addRow("Preview limit (vertices)", previewLimit);
    // The options of the operation panels, as they start.
    auto optionBox = [this, form](const QString& text, bool& value, const char* key) {
        auto* box = new QCheckBox(text);
        box->setChecked(value);
        connect(box, &QCheckBox::toggled, this, [&value, key](bool on) {
            value = on;
            openSettings()->setValue(key, on);
        });
        form->addRow(QString(), box);
    };
    form->addRow(new QLabel("Operation panels start with:"));
    optionBox("Make a copy", gOptions.copy, "operations/copy");
    optionBox("Delete the sources", gOptions.deleteSources, "operations/deleteSources");
    optionBox("Hide parents (always where the result lies over them: fillet, split, fuse...)", gOptions.hideParents,
              "operations/hideParents");
    optionBox("Preview", gOptions.preview, "operations/preview");
    auto* onTop = new QComboBox;
    onTop->addItems({"Without faces only", "Always", "Never"});
    onTop->setCurrentIndex(gOptions.onTop);
    connect(onTop, &QComboBox::currentIndexChanged, this, [](int index) {
        gOptions.onTop = index;
        openSettings()->setValue("operations/onTop", index);
    });
    form->addRow("Preview on top", onTop);
    auto* previewShows = new QWidget;
    auto* previewShowsRow = new QHBoxLayout(previewShows);
    previewShowsRow->setContentsMargins(0, 0, 0, 0);
    const std::pair<int, const char*> shows[] = {{kShowPoints, "Points"}, {kShowEdges, "Edges"}, {kShowFaces, "Faces"}};
    for (const auto& [flag, name] : shows) {
        auto* box = new QCheckBox(name);
        box->setChecked(gOptions.previewDisplay & flag);
        const int f = flag;
        connect(box, &QCheckBox::toggled, this, [f](bool on) {
            gOptions.previewDisplay = on ? gOptions.previewDisplay | f : gOptions.previewDisplay & ~f;
            openSettings()->setValue("operations/previewDisplay", gOptions.previewDisplay);
        });
        previewShowsRow->addWidget(box);
    }
    previewShowsRow->addStretch();
    form->addRow("Preview shows", previewShows);
    auto* detail = new NumberEdit(gOptions.previewLevel);
    detail->setStep(0.5);
    onCommit(detail, [detail] {
        bool ok = false;
        const double v = detail->value(&ok);
        if (!ok) return;
        gOptions.previewLevel = v;
        openSettings()->setValue("operations/previewLevel", gOptions.previewLevel);
    });
    form->addRow("Preview detail", detail);
    form = interfacePage;
    auto* labelStyle = new QPushButton("Default label style...");
    connect(labelStyle, &QPushButton::clicked, this, [this] {
        QJsonObject style = gLabelStyle;
        if (!askLabelStyle(style, false)) return;
        gLabelStyle = style;
        openSettings()->setValue("labels/style", QString::fromUtf8(QJsonDocument(style).toJson(QJsonDocument::Compact)));
        myTree->doItemsLayout();
    });
    form->addRow("Labels", labelStyle);
    auto* unit = new QComboBox;
    unit->addItems({"Meters", "Millimeters"});
    unit->setCurrentIndex(myUnitMeters ? 0 : 1);
    connect(unit, &QComboBox::currentIndexChanged, this, [this](int index) {
        setUnitMeters(index == 0);
        openSettings()->setValue("model/unitMeters", myUnitMeters);
    });
    form->addRow("Length unit", unit);
    auto* shortcutsButton = new QPushButton("Keyboard shortcuts...");
    connect(shortcutsButton, &QPushButton::clicked, this, &MainWindow::showShortcuts);
    form->addRow("Keys", shortcutsButton);
    auto* pixel = new QCheckBox("Crisp (takes effect at the next start)");
    pixel->setChecked(openSettings()->value("ui/pixelIcons", true).toBool());
    connect(pixel, &QCheckBox::toggled, this, [](bool on) { openSettings()->setValue("ui/pixelIcons", on); });
    form->addRow("Icons", pixel);
    // AI agents on this computer (MCP server on 127.0.0.1).
    auto* agents = new QCheckBox("Let AI agents connect (this computer only)");
    agents->setChecked(openSettings()->value("agent/enabled", false).toBool());
    auto* agentPort = new NumberEdit(openSettings()->value("agent/port", 8765).toInt());
    agentPort->setIntegerOnly(true);
    auto applyAgents = [this, agents, agentPort, refuse] {
        bool ok = false;
        const double port = agentPort->value(&ok);
        if (!ok) return;
        if (port < 1024 || port > 65535) return refuse(agentPort, "From 1024 to 65535");
        openSettings()->setValue("agent/enabled", agents->isChecked());
        openSettings()->setValue("agent/port", int(port));
        if (!startAgentServer(agents->isChecked() ? int(port) : 0)) refuse(agentPort, "No free port from there");
        else agentPort->setStyleSheet(QString());
    };
    connect(agents, &QCheckBox::toggled, this, applyAgents);
    onCommit(agentPort, applyAgents);
    // Their own tab (issue 124): the permission, the port, and below how to connect.
    agentsPage->addRow(agents);
    agentsPage->addRow("Port", agentPort);
    agentsPage->addRow(agentHelpWidget(myAgentServer && myAgentServer->running()
                                           ? int(myAgentServer->port())
                                           : openSettings()->value("agent/port", 8765).toInt()));
    // Colors: a button per theme color.
    form = colorsPage;
    const std::pair<QColor*, const char*> colors[] = {
        {&gTheme.object, "New objects"},           {&gTheme.lines, "New points, edges, wires"},
        {&gTheme.edges, "Edges over shaded objects"}, {&gTheme.hover, "Pre-selection (hover)"},
        {&gTheme.channels[0], "Selection channel 1"}, {&gTheme.channels[1], "Selection channel 2"},
        {&gTheme.channels[2], "Selection channel 3"}, {&gTheme.channels[3], "Selection channel 4"},
        {&gTheme.preview, "Preview of operations"},
        {&gTheme.backgroundTop, "View background (top)"}, {&gTheme.backgroundBottom, "View background (bottom)"}};
    for (const auto& [color, label] : colors) {
        auto* button = new QPushButton(color->name());
        auto paint = [button, color = color] {
            button->setText(color->name());
            button->setStyleSheet(QString("background-color: %1; color: %2").arg(color->name(),
                                  color->lightness() > 128 ? "black" : "white"));
        };
        paint();
        connect(button, &QPushButton::clicked, this, [this, color = color, paint, &dialog] {
            const QColor chosen = QColorDialog::getColor(*color, &dialog, "Color");
            if (!chosen.isValid()) return;
            *color = chosen;
            paint();
            applyTheme();
            saveTheme();
        });
        form->addRow(label, button);
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
    // Every preference to a file, or from one (all of them replaced).
    QPushButton* exportButton = buttons->addButton("Export...", QDialogButtonBox::ActionRole);
    connect(exportButton, &QPushButton::clicked, this, [this, &dialog] {
        QString path = QFileDialog::getSaveFileName(&dialog, "Export the preferences", "cadeos-preferences.ini",
                                                    "Preferences (*.ini)");
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += ".ini";
        saveLayout();
        const auto from = openSettings();
        QFile::remove(path);
        QSettings to(path, QSettings::IniFormat);
        for (const QString& key : from->allKeys()) to.setValue(key, from->value(key));
        to.sync();
        if (to.status() != QSettings::NoError)
            QMessageBox::warning(&dialog, "Export the preferences", "Could not write " + path + ".");
    });
    QPushButton* importButton = buttons->addButton("Import...", QDialogButtonBox::ActionRole);
    connect(importButton, &QPushButton::clicked, this, [this, &dialog] {
        const QString path = QFileDialog::getOpenFileName(&dialog, "Import the preferences", QString(),
                                                          "Preferences (*.ini);;All files (*)");
        if (path.isEmpty()) return;
        QSettings from(path, QSettings::IniFormat);
        if (from.status() != QSettings::NoError || from.allKeys().isEmpty()) {
            QMessageBox::warning(&dialog, "Import the preferences", "No preferences in " + path + ".");
            return;
        }
        {
            const auto to = openSettings();
            to->clear();
            for (const QString& key : from.allKeys()) to->setValue(key, from.value(key));
        }
        loadTheme();
        restoreLayout();
        applyShortcuts();
        applyToolbarLabels();
        applyTheme();
        dialog.accept();
        QTimer::singleShot(0, this, [this] { showPreferences(); });  // shown again with the new values
    });
    dialogLayout->addWidget(buttons);
    dialog.resize(dialog.sizeHint().width() + 40, std::min(dialog.sizeHint().height(), 560));
    for (int t = 0; t < tabs->count(); ++t)
        if (!openTab.isEmpty() && tabs->tabText(t) == openTab) tabs->setCurrentIndex(t);
    dialog.exec();
}

void MainWindow::saveLayout() {
    DLOG_SLOW("MainWindow::saveLayout");
    if (myFullScreen) return;  // the layout as it was before the full screen is the one kept
    const auto s = openSettings();
    s->setValue("window/geometry", saveGeometry());
    s->setValue("window/state", saveState(kLayoutVersion));  // toolbars and panels
    s->setValue("window/views", int(myViews.size()));          // 3D views and their layout
    {
        QStringList ids;
        for (Viewer* v : myViews) ids << QString::number(v->id());
        s->setValue("window/viewIds", ids);
    }
    s->setValue("window/viewArea", myViewArea->saveState());
    s->setValue("view/hoverHighlight", myHoverAct->isChecked());
    s->setValue("view/iconSize", myIconSize);
    s->setValue("view/rotationZone", myViewer->rotationZoneRatio());
    s->setValue("view/showRotationZone", myViewer->rotationZoneShown());
    s->setValue("view/rotationZoneSquare", myViewer->rotationZoneSquare());
    s->setValue("view/showRotationCenter", myViewer->rotationCenterShown());
    s->setValue("view/rotationStyle", myViewer->rotationStyle() == Viewer::RotationStyle::SceneCenter
                                          ? "sceneCenter" : "gravity");
    s->setValue("view/isoLines", gIsoLines);
    s->sync();
}

/// Saves shortly after the last change (moving a toolbar emits many events).
void MainWindow::scheduleLayoutSave() {
    DLOG_SLOW("MainWindow::scheduleLayoutSave");
    if (myLayoutTimer) myLayoutTimer->start();
}

void MainWindow::watchLayoutChanges() {
    DLOG_SLOW("MainWindow::watchLayoutChanges");
    myLayoutTimer = new QTimer(this);
    myLayoutTimer->setSingleShot(true);
    myLayoutTimer->setInterval(300);
    connect(myLayoutTimer, &QTimer::timeout, this, &MainWindow::saveLayout);

    // Moving a toolbar within its area emits no signal, but moves the widget:
    // watch move/show/hide events of toolbars and panels.
    for (QToolBar* bar : findChildren<QToolBar*>()) {
        bar->installEventFilter(this);
        connect(bar, &QToolBar::topLevelChanged, this, &MainWindow::scheduleLayoutSave);
    }
    for (QDockWidget* dock : {myDock, myOperationDock}) {
        dock->installEventFilter(this);
        connect(dock, &QDockWidget::dockLocationChanged, this, &MainWindow::scheduleLayoutSave);
        connect(dock, &QDockWidget::topLevelChanged, this, &MainWindow::scheduleLayoutSave);
    }
    connect(myHoverAct, &QAction::toggled, this, &MainWindow::scheduleLayoutSave);
}

/// FPS-like navigation with the physical W A S D keys (by key code, so the same
/// keys on any layout). They take precedence over shortcuts on the same letters
/// (accepting ShortcutOverride keeps the shortcut from firing). Ignored while
/// typing in a text field, during a T movement (X / Y / Z), and with Ctrl / Alt.
bool MainWindow::handleNavigationKey(QEvent* event) {
    DLOG_SLOW("MainWindow::handleNavigationKey");
    const QEvent::Type type = event->type();
    if (type != QEvent::ShortcutOverride && type != QEvent::KeyPress && type != QEvent::KeyRelease)
        return false;
    auto* key = static_cast<QKeyEvent*>(event);
    int code = -1;  // the navigation role of the key (Shift: faster, ignored here)
    for (const auto& [role, seq] : myNavKeys)
        if (!seq.isEmpty() && seq[0].key() == Qt::Key(key->key()) &&
            seq[0].keyboardModifiers() == Qt::NoModifier)
            code = role;
    if (code < 0) return false;
    if (type == QEvent::KeyRelease) {  // always, so that no key stays "held"
        if (key->isAutoRepeat()) return true;
        if (!myNavHeld.remove(code)) return false;
        if (myNavHeld.isEmpty()) {
            myNavTimer->stop();
            myViewer->setCameraLocked(false);
        }
        if (myNavShowingZone && (!myNavHeld.contains(kKeySpace) || myNavHeld.isEmpty())) {
            myViewer->setRotationZoneVisible(false);
            myNavShowingZone = false;
        }
        return true;
    }
    if (myGrabbing || QApplication::activeWindow() != this) return false;
    if (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    QWidget* focus = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus) ||
        qobject_cast<QTextEdit*>(focus) || qobject_cast<QPlainTextEdit*>(focus))
        return false;
    if (type == QEvent::ShortcutOverride) {
        event->accept();  // the key is ours: no shortcut
        return true;
    }
    if (!key->isAutoRepeat() && !myNavHeld.contains(code)) {
        myNavHeld.insert(code);
        // The mouse must not move the camera at the same time (both would
        // fight over it).
        myViewer->setCameraLocked(true);
        if (!myNavTimer->isActive()) {
            myNavClock.start();
            myNavOrbiting = false;
            myNavZooming = false;  // a new zoom takes the cursor position again
            myNavTimer->start();
        }
    }
    return true;
}

/// Continuous movement while keys are held, proportional to the elapsed time.
void MainWindow::navigationTick() {
    DLOG_SLOW("MainWindow::navigationTick");
    const double dt = std::min(0.1, myNavClock.nsecsElapsed() * 1e-9);
    myNavClock.restart();
    const bool fast = QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier;
    const double speed = fast ? kNavFastFactor : 1.0;
    // +1: the camera goes right (D), -1: left (A).
    const int side = (myNavHeld.contains(kKeyRight) ? 1 : 0) - (myNavHeld.contains(kKeyLeft) ? 1 : 0);
    const int zoom = (myNavHeld.contains(kKeyForward) ? 1 : 0) - (myNavHeld.contains(kKeyBackward) ? 1 : 0);
    const bool orbit = myNavHeld.contains(kKeySpace);
    // The rotation zone circle is shown while turning around the focus.
    const bool turning = orbit && (side != 0 || zoom != 0);
    if (turning != myNavShowingZone) {
        myViewer->setRotationZoneVisible(turning);
        myNavShowingZone = turning;
    }
    if (side == 0 && zoom == 0) return;

    // Without Space: A / D move the camera sideways, W / S zoom. With Space:
    // A / D turn around the focus (yaw), W / S tilt around it (pitch; W: up).
    // With the cursor in the zone where a mouse rotation turns in the screen
    // plane (far from the center), A / D turn in the screen plane (roll).
    double right = 0, yaw = 0, pitch = 0, roll = 0, factor = 1.0;
    if (orbit) {
        if (!myNavOrbiting) {  // same center as the mouse rotation, fixed during the orbit
            myViewer->dropCenterOutOfView();
            myNavOrbitCenter = myViewer->rotationCenter();
            myNavOrbiting = true;
        }
        const QPoint cursor = myViewer->mapFromGlobal(QCursor::pos());
        const bool inPlane =
            myViewer->rect().contains(cursor) && myViewer->inScreenPlaneRotationZone(cursor);
        if (inPlane)
            roll = -side * kNavOrbitSpeed * speed * dt;  // D: the view turns clockwise
        else
            yaw = side * kNavOrbitSpeed * speed * dt;
        pitch = zoom * kNavOrbitSpeed * speed * dt;
    } else {
        myNavOrbiting = false;
        right = side * kNavPanSpeed * speed * dt;
        if (zoom != 0) factor = std::pow(kNavZoomSpeed, zoom * speed * dt);
    }
    // Zoom towards the cursor (like the wheel), following it continuously. If
    // the zoom started with the cursor outside the 3D view, it goes straight on
    // for its whole duration (the cursor entering the view later would make
    // the zoom jump).
    const bool zooming = factor != 1.0;
    const QPoint cursor = myViewer->mapFromGlobal(QCursor::pos());
    if (zooming && !myNavZooming) myNavZoomFollowsCursor = myViewer->rect().contains(cursor);
    myNavZooming = zooming;
    myViewer->moveCamera(right, factor, yaw, pitch, roll, myNavOrbitCenter,
                         zooming && myNavZoomFollowsCursor ? std::optional<QPoint>(cursor)
                                                           : std::nullopt);
}

bool MainWindow::handleClickKey(QEvent* event) {
    DLOG_SLOW("MainWindow::handleClickKey");
    const QEvent::Type type = event->type();
    if (type != QEvent::ShortcutOverride && type != QEvent::KeyPress && type != QEvent::KeyRelease)
        return false;
    auto* key = static_cast<QKeyEvent*>(event);
    if (myClickKey.isEmpty() || key->key() != myClickKey[0].key()) return false;
    const QPoint global = QCursor::pos();
    if (type == QEvent::KeyRelease) {
        if (!myClickTarget) return false;  // not pressed as a click (typed, or target gone)
        if (key->isAutoRepeat()) return true;
        QWidget* target = myClickTarget;
        myClickTarget = nullptr;
        QMouseEvent release(QEvent::MouseButtonRelease, target->mapFromGlobal(QPointF(global)),
                            QPointF(global), Qt::LeftButton, Qt::NoButton,
                            key->modifiers() & Qt::ShiftModifier);
        QApplication::sendEvent(target, &release);
        return true;
    }
    if (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    if (!QApplication::activeWindow()) return false;
    // Text fields where letters are typed: N is a letter there.
    QWidget* focus = QApplication::focusWidget();
    const bool inSpinBox = focus && (qobject_cast<QAbstractSpinBox*>(focus) ||
                                     qobject_cast<QAbstractSpinBox*>(focus->parentWidget()));
    if (!inSpinBox) {
        if (auto* line = qobject_cast<QLineEdit*>(focus); line && !line->isReadOnly()) return false;
        if (auto* text = qobject_cast<QTextEdit*>(focus); text && !text->isReadOnly()) return false;
        if (auto* plain = qobject_cast<QPlainTextEdit*>(focus); plain && !plain->isReadOnly())
            return false;
    }
    if (type == QEvent::ShortcutOverride) {
        event->accept();  // the key is ours: no shortcut, no typing
        return true;
    }
    if (key->isAutoRepeat() || myClickTarget) return true;  // already held
    QWidget* target = QApplication::widgetAt(global);
    if (!target) return true;
    // Two presses close in time and place: a double click (Qt's order: press,
    // release, double click, release).
    const bool doubleClick =
        myLastClickTime.isValid() &&
        myLastClickTime.elapsed() < QApplication::doubleClickInterval() &&
        myLastClickTarget == target && (global - myLastClickPos).manhattanLength() <= 4;
    myLastClickTime.start();
    myLastClickTarget = target;
    myLastClickPos = global;
    if (doubleClick) myLastClickTime.invalidate();  // a third press is a new click
    myClickTarget = target;
    // Qt only moves the focus on real clicks: like one, give it to the first
    // widget (the target or a parent) that takes the focus on a click.
    for (QWidget* w = target; w; w = w->parentWidget()) {
        if (w->isEnabled() && (w->focusPolicy() & Qt::ClickFocus)) {
            w->setFocus(Qt::MouseFocusReason);
            break;
        }
        if (w->isWindow()) break;
    }
    QMouseEvent press(doubleClick ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress,
                      target->mapFromGlobal(QPointF(global)), QPointF(global), Qt::LeftButton,
                      Qt::LeftButton, key->modifiers() & Qt::ShiftModifier);
    QApplication::sendEvent(target, &press);
    return true;
}

/// Numeric keypad: 1 / 3 / 7 / 0 = front / right / top / iso view, Ctrl = opposite
/// view. Ignored while typing in a text field (numbers can be typed on the keypad).
bool MainWindow::handleKeypadView(QKeyEvent* event) {
    DLOG_SLOW("MainWindow::handleKeypadView");
    if (!(event->modifiers() & Qt::KeypadModifier)) return false;
    if (QApplication::activeWindow() != this) return false;
    QWidget* focus = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus) ||
        qobject_cast<QTextEdit*>(focus) || qobject_cast<QPlainTextEdit*>(focus))
        return false;
    const Qt::KeyboardModifiers others =
        event->modifiers() & ~(Qt::KeypadModifier | Qt::ControlModifier);
    if (others != Qt::NoModifier) return false;
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    for (const KeypadView& v : myKeypadViews) {
        if ((event->key() == v.key || event->key() == v.keyNoLock) && ctrl == v.ctrl) {
            v.action->trigger();
            return true;
        }
    }
    return false;
}

/// A click on the eye (shown / hidden) or the check mark (active or not) of a
/// tree item: the selection does not change.
/// A folder's icons: what its objects (all levels down, labels left out) are, in the active view: all of them
/// (dark), none (light), some (half and half). Empty: the state of a new object (shown, active, free).
MainWindow::FolderStates MainWindow::folderStates(QTreeWidgetItem* folder) {
    FolderStates f;
    walk(folder, [&](QTreeWidgetItem* it) { if (Part* p = partOf(it); p && !p->ghost) f.parts.push_back(p); });
    const int view = activeViewId();
    auto sum = [&](auto full, auto none, icons::EyeState emptyState) {
        if (f.parts.empty()) return emptyState;
        bool allFull = true, allNone = true;
        for (const Part* p : f.parts) {
            allFull = allFull && full(p);
            allNone = allNone && none(p);
        }
        return allFull ? icons::EyeState::Visible : allNone ? icons::EyeState::Hidden : icons::EyeState::PartlyHidden;
    };
    using ES = icons::EyeState;
    f.eye = sum([view](const Part* p) { return p->lookIn(view).visible && !p->hasHiddenSubShapes(); },
                [view](const Part* p) { return !p->lookIn(view).visible; }, ES::Visible);
    f.selectable = sum([](const Part* p) { return p->selectable; }, [](const Part* p) { return !p->selectable; }, ES::Visible);
    f.locked = sum([](const Part* p) { return p->locked; }, [](const Part* p) { return !p->locked; }, ES::Hidden);
    return f;
}

void MainWindow::toggleTreeColumn(QTreeWidgetItem* item, int column) {
    if (isLabel(item)) return;  // labels: no eye, check mark or padlock
    if (isCollection(item)) {
        // A folder: all its objects one way. All of them shown (active, locked): all hidden (inactive, free);
        // otherwise (none, some): all shown, hidden faces too (active, locked). Empty: nothing to do.
        DLOG_SLOW("MainWindow::toggleTreeColumn");
        const FolderStates f = folderStates(item);
        if (f.parts.empty()) return;
        const bool all = (column == kColEye ? f.eye : column == kColSel ? f.selectable : f.locked) == icons::EyeState::Visible;
        if (column == kColEye)
            for (Part* p : f.parts) setPartVisible(p, !all);
        else if (column == kColSel)
            for (Part* p : f.parts) p->selectable = !all;
        else if (column == kColLock)
            for (Part* p : f.parts) p->locked = !all;
        else
            return;
        updateVisibility();
        mySyncing = true;
        resyncSelection();
        mySyncing = false;
        setModified(true);
        return;
    }
    if (column == kColMesh) {  // its mesh shown or not in the active view (none yet: Triangulate)
        if (Part* p = partOf(item)) toggleMesh(p);
        return;
    }
    if (column == kColLock) {  // padlock: locked or not (display stays free)
        if (isCollection(item)) item->setData(kColName, kRoleCollLocked, !item->data(kColName, kRoleCollLocked).toBool());
        else if (Part* p = partOf(item)) p->locked = !p->locked;
        updateVisibility();
        setModified(true);
        return;
    }
    DLOG_SLOW("MainWindow::toggleTreeColumn");
    if (column == kColSel) {  // check mark: selectable in the 3D view or not
        if (isCollection(item))
            item->setData(kColName, kRoleCollSelectable, !isCollectionSelectable(item));
        else if (Part* p = partOf(item))
            p->selectable = !p->selectable;
        updateVisibility();
        resyncSelection();
        setModified(true);
        return;
    }
    if (column != kColEye) return;
    if (isCollection(item)) {
        setCollectionVisibleIn(item, activeViewId(), !collectionVisibleIn(item, activeViewId()));
        updateVisibility();
        setModified(true);
        return;
    }
    Part* p = partOf(item);
    if (!p) return;
    setPartVisible(p, !p->lookIn(activeViewId()).visible);
    updateVisibility();
    // A shown object may need its selection highlight; nothing else (an open
    // operation must not take this for a click: it would end).
    mySyncing = true;
    resyncSelection();
    mySyncing = false;
    setModified(true);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    DLOG_SLOW("MainWindow::eventFilter");
    if (myAgentWorking && agentInputBlocked(watched, event)) return true;  // an agent at work
    if (event->type() == QEvent::Wheel) myLastWheelMs = QDateTime::currentMSecsSinceEpoch();  // (camera history)
    if (myLookAtView && (watched == myLookAtView || event->type() == QEvent::KeyPress) && lookAtPickEvent(event))
        return true;
    // The wheel over the operation panel only scrolls it: a tab, a field or a list
    // changes with the wheel only when it has the focus (clicked on purpose).
    if (event->type() == QEvent::Wheel && myPanelBox) {
        auto* w = qobject_cast<QWidget*>(watched);
        // (The tab names: the wheel scrolls them, OpPanel::eventFilter.)
        if (w && myPanelBox->isAncestorOf(w) && !qobject_cast<QScrollBar*>(w) && !qobject_cast<QTabBar*>(w) &&
            w != QApplication::focusWidget()) {
            QScrollArea* area = nullptr;
            for (QWidget* up = w; up && !area; up = up->parentWidget()) area = qobject_cast<QScrollArea*>(up);
            if (area && w != area->viewport()) {
                QCoreApplication::sendEvent(area->verticalScrollBar(), event);
                return true;
            }
        }
    }
    // A right click on a 3D view's tab: Rename view (issue 129).
    if (event->type() == QEvent::ContextMenu && myViewArea) {
        if (auto* bar = qobject_cast<QTabBar*>(watched); bar && myViewArea->isAncestorOf(bar)) {
            const int tab = bar->tabAt(static_cast<QContextMenuEvent*>(event)->pos());
            if (tab >= 0)
                for (QDockWidget* d : myViewDocks)
                    if (d->windowTitle() == bar->tabText(tab))
                        for (Viewer* v : myViews)
                            if (d->isAncestorOf(v)) {
                                QMenu menu;
                                menu.addAction("Rename view...", this, [this, v] { renameView(v); });
                                menu.exec(static_cast<QContextMenuEvent*>(event)->globalPos());
                                return true;
                            }
        }
    }
    // Middle click without drag in a 3D view during an operation: OK (preference, issue 140).
    if (myMiddleClickOk && myPanel && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease)) {
        auto* m = static_cast<QMouseEvent*>(event);
        auto* w = qobject_cast<QWidget*>(watched);
        bool inView = false;
        for (Viewer* v : myViews) inView = inView || (w && (w == v || v->isAncestorOf(w)));
        if (inView && m->button() == Qt::MiddleButton) {
            if (event->type() == QEvent::MouseButtonPress) {
                myMiddlePress = m->globalPosition().toPoint();
            } else if ((m->globalPosition().toPoint() - myMiddlePress).manhattanLength() <= 4) {
                QTimer::singleShot(0, this, [this] {
                    if (!myPanel) return;
                    if (myGrabbing) endGrab();
                    finishOperation(true);
                });
            }
        }
    }
    // A right press in the tree does not select (the context menu acts on its item).
    if (myTree && watched == myTree->viewport() &&
        (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) &&
        static_cast<QMouseEvent*>(event)->button() == Qt::RightButton)
        return true;
    // After a press on an eye / pointer / padlock, the mouse is the tree's again
    // only once released: a slight move with the button down would otherwise
    // select a range of items (from wherever the tree's last press was).
    if (myTreeIconPress && myTree && watched == myTree->viewport() &&
        (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease)) {
        if (event->type() == QEvent::MouseButtonRelease) myTreeIconPress = false;
        return true;
    }
    // The tree's eye and check mark columns: a press toggles, without selecting.
    if (myTree && watched == myTree->viewport() &&
        (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease ||
         event->type() == QEvent::MouseButtonDblClick)) {
        auto* m = static_cast<QMouseEvent*>(event);
        const QModelIndex index = myTree->indexAt(m->position().toPoint());
        if (index.isValid() && (index.column() == kColEye || index.column() == kColSel || index.column() == kColLock ||
                                index.column() == kColMesh)) {
            if (event->type() == QEvent::MouseButtonPress && m->button() == Qt::LeftButton) {
                if (QTreeWidgetItem* item = myTree->itemFromIndex(index)) toggleTreeColumn(item, index.column());
                myTreeIconPress = true;
            }
            return true;
        }
    }
    // Point probe: Ctrl / Shift change what the point goes on (no mouse move needed).
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) &&
        (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Control ||
         static_cast<QKeyEvent*>(event)->key() == Qt::Key_Shift) &&
        !static_cast<QKeyEvent*>(event)->isAutoRepeat() && myViewer && myViewer->pointProbe())
        QTimer::singleShot(0, this, [this] {
            for (Viewer* v : myViews) v->refreshProbe();
        });
    // The active 3D view: the last one clicked, scrolled or focused.
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::Wheel ||
        event->type() == QEvent::FocusIn)
        if (auto* view = qobject_cast<Viewer*>(watched)) {
            setActiveView(view);
        } else if (event->type() == QEvent::MouseButtonPress) {
            // Anywhere in a view's frame (its bar, the empty space around a view of
            // its own size): that view.
            for (auto* w = qobject_cast<QWidget*>(watched); w; w = w->parentWidget())
                if (w->objectName() == "viewFrame") {
                    if (auto* view = w->findChild<Viewer*>()) setActiveView(view);
                    break;
                }
        }
    // Undo / redo also work while a numeric field has the focus: the field must
    // not take Ctrl+Z for its own text (it is then handled by the Edit actions).
    if (event->type() == QEvent::ShortcutOverride) {
        auto* key = static_cast<QKeyEvent*>(event);
        auto* widget = qobject_cast<QWidget*>(watched);
        const bool inSpinBox = widget && (qobject_cast<QAbstractSpinBox*>(widget) ||
                                          qobject_cast<QAbstractSpinBox*>(widget->parentWidget()));
        const QKeyCombination combo = key->keyCombination();
        const bool undoRedo = combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Z) ||
                              combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Y) ||
                              combo == QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier,
                                                       Qt::Key_Z);
        if (inSpinBox && undoRedo) {
            event->ignore();
            return true;
        }
    }
    if (myGrabbing && handleGrabEvent(watched, event)) return true;  // consumed
    // Operations with a mouse mode, outside it: the axis keys too (axisKey: by tab).
    if (!myGrabbing && myOpPanel &&
        (myOp == Op::Rotation || myOp == Op::Revolution || myOp == Op::Translation || myOp == Op::Extrusion ||
         myOp == Op::Scale) &&
        (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride)) {
        auto* key = static_cast<QKeyEvent*>(event);
        auto* line = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        const bool typing = line && !line->isReadOnly();
        const int k = key->key();
        if (!typing && key->modifiers() == Qt::NoModifier &&
            (k == Qt::Key_X || k == Qt::Key_Y || k == Qt::Key_Z || k == Qt::Key_V || k == Qt::Key_N) &&
            QApplication::activeWindow() == this && !QApplication::activePopupWidget()) {
            if (event->type() == QEvent::ShortcutOverride) {
                const bool ours = k == Qt::Key_X || k == Qt::Key_Y || k == Qt::Key_Z ||
                                  (k == Qt::Key_V && (myOp == Op::Rotation || myOp == Op::Revolution)) ||
                                  (k == Qt::Key_N && (myOp == Op::Translation || myOp == Op::Extrusion) &&
                                   myOpPanel && myOpPanel->currentTab() == 0);
                if (ours) event->accept();
                return ours;
            }
            if (axisKey(k)) return true;
        }
    }
    // Sketch: Ctrl / Shift change what the cursor snaps to (no mouse move needed).
    if (mySketching && (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) &&
        (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Control || static_cast<QKeyEvent*>(event)->key() == Qt::Key_Shift) &&
        !static_cast<QKeyEvent*>(event)->isAutoRepeat())
        QTimer::singleShot(0, this, [this] {
            if (mySketching) sketchMoved(cursorPixel());
        });
    if (mySketching && handleSketchKey(event)) return true;
    // An operation open: Return = OK, Shift + Return = OK & Continue (not while
    // renaming in the tree, not in dialogs).
    if (myPanel && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        QWidget* focus = QApplication::focusWidget();
        const bool renaming = focus && focus != myTree && myTree->isAncestorOf(focus);
        // The key as a sequence (keypad Enter = Return).
        const int k = key->key() == Qt::Key_Enter ? int(Qt::Key_Return) : key->key();
        const QKeySequence pressed(QKeyCombination(key->modifiers() & ~Qt::KeypadModifier, Qt::Key(k)));
        // Typing in a field or a table of the panel: Return only ends that value.
        const bool typing = focus && myPanelBox && myPanelBox->isAncestorOf(focus) &&
                            (qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractItemView*>(focus));
        // (a key with Alt or Ctrl works while typing too; Return alone ends the value typed)
        const bool isOk = ((!myPanelOkKey.isEmpty() && pressed == myPanelOkKey) || (!myPanelOkKey2.isEmpty() && pressed == myPanelOkKey2)) &&
                          (!typing || (key->modifiers() & (Qt::AltModifier | Qt::ControlModifier)));
        const bool isAgain = (!myPanelAgainKey.isEmpty() && pressed == myPanelAgainKey) ||
                             (!myPanelAgainKey2.isEmpty() && pressed == myPanelAgainKey2);
        if ((isOk || isAgain) && !renaming && !QApplication::activeModalWidget() &&
            QApplication::activeWindow() == this && watched == (focus ? focus : static_cast<QWidget*>(this))) {
            const bool again = isAgain;
            dlog::write("operation", QString("%1: %2").arg(pressed.toString(), again ? "OK & Continue" : "OK"));
            QTimer::singleShot(0, this, [this, again] {  // not while the key event is delivered
                if (!myPanel) return;
                if (again) okAndContinue();
                else finishOperation(true);
            });
            return true;
        }
    }
    // Return / Esc in a text field of the main window: the edit is done, the
    // focus goes back to the 3D view (so that N clicks again instead of typing).
    if (event->type() == QEvent::KeyPress) {
        const int k = static_cast<QKeyEvent*>(event)->key();
        auto* line = qobject_cast<QLineEdit*>(QApplication::focusWidget());
        if ((k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Escape) && line &&
            !line->isReadOnly() && !qobject_cast<QAbstractSpinBox*>(line->parentWidget()) &&
            line->window() == this)
        {
            // A rename in the tree: back to the tree (arrows browse it again).
            QWidget* back = myTree->isAncestorOf(line) ? static_cast<QWidget*>(myTree) : myViewer;
            QTimer::singleShot(0, this, [back] { back->setFocus(Qt::OtherFocusReason); });
        }
    }
    if (handleClickKey(event)) return true;
    if (handleNavigationKey(event)) return true;
    if (event->type() == QEvent::WindowDeactivate && watched == this) {
        myNavHeld.clear();  // keys released elsewhere would stay "held"
        myNavTimer->stop();
        myViewer->setCameraLocked(false);
    }
    if (watched == myTreeFind && event->type() == QEvent::KeyPress &&  // the Find field closed
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        myTreeFind->hide();
        myTree->setFocus();
        return true;
    }
    if (myViewer->circleSelection() && event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        for (Viewer* v : myViews) v->setCircleSelection(false);  // Esc leaves the circle selection first
        return true;
    }
    if (myPanel && event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        finishOperation(false);  // Esc = Cancel
        return true;
    }
    // Del: deletes the selection (sub-shapes: removed from their objects), wherever
    // the focus is in the main window (any 3D view, the tree, a panel button), not
    // while typing, not in a dialog or a menu.
    if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Delete &&
        static_cast<QKeyEvent*>(event)->modifiers() == Qt::NoModifier && QApplication::activeWindow() == this &&
        !QApplication::activePopupWidget()) {
        QWidget* focus = QApplication::focusWidget();
        auto* line = qobject_cast<QLineEdit*>(focus);
        const bool typing = (line && !line->isReadOnly()) || qobject_cast<QTextEdit*>(focus) ||
                            qobject_cast<QPlainTextEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus);
        if (focus && focus == myCameraTree) {  // saved cameras
            QTimer::singleShot(0, this, &MainWindow::deleteSelectedCameras);
            return true;
        }
        if (focus && focus->objectName() == "resultFolder") return false;  // the panel's Folder: emptied
        if (!typing) {
            QTimer::singleShot(0, this, &MainWindow::deleteSelection);  // not inside the key event (dialogs)
            return true;
        }
    }
    // Esc leaves the full screen first.
    if (myFullScreen && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape &&
        !QApplication::activePopupWidget()) {
        setFullScreenView(false);
        return true;
    }
    // Esc outside operations: empties the selection (not while typing, not in a
    // dialog or a menu).
    if (!myPanel && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape &&
        QApplication::activeWindow() == this && !QApplication::activePopupWidget()) {
        QWidget* focus = QApplication::focusWidget();
        auto* line = qobject_cast<QLineEdit*>(focus);
        const bool typing = (line && !line->isReadOnly()) || qobject_cast<QTextEdit*>(focus) ||
                            qobject_cast<QPlainTextEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus);
        if (!typing) {
            // Nothing selected: Esc goes back to whole objects (issue 133); otherwise it empties the
            // selection.
            const bool nothing = selectedObjects().empty() && selectedSubShapes().empty() &&
                                 myTree->selectedItems().isEmpty();
            if (nothing && !mySubShapeTypes.empty()) setSubShapeTypes({});
            else emptySelection();
            return true;
        }
    }
    if (event->type() == QEvent::KeyPress && handleKeypadView(static_cast<QKeyEvent*>(event)))
        return true;  // consumed
    // Physical keys 1..5 of the top row (X11 key codes 10..14, whatever the layout):
    // vertices / edges / faces / solids only, 5 = whole objects.
    if (event->type() == QEvent::KeyPress && QApplication::activeWindow() == this) {
        auto* key = static_cast<QKeyEvent*>(event);
        const quint32 code = key->nativeScanCode();
        QWidget* focus = QApplication::focusWidget();
        const bool typing = qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus) ||
                            qobject_cast<QTextEdit*>(focus) || qobject_cast<QPlainTextEdit*>(focus);
        const Qt::KeyboardModifiers mods = key->modifiers() & ~Qt::ShiftModifier;
        if (!typing && mods == Qt::NoModifier && code >= 10 && code <= 14 && !key->isAutoRepeat()) {
            static const TopAbs_ShapeEnum types[] = {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE, TopAbs_SOLID};
            setSubShapeTypes(code == 14 ? std::set<TopAbs_ShapeEnum>{}
                                        : std::set<TopAbs_ShapeEnum>{types[code - 10]});
            return true;
        }
    }
    // Layout changes: only the toolbars and the scene panel are watched (the
    // filter is installed on the application and sees every widget).
    const bool layoutWidget =
        watched == myDock || watched == myOperationDock || (qobject_cast<QToolBar*>(watched) &&
                              static_cast<QWidget*>(watched)->parentWidget() == this);
    if (!layoutWidget) return QMainWindow::eventFilter(watched, event);
    switch (event->type()) {
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Hide:
            scheduleLayoutSave();
            break;
        default:
            break;
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::moveEvent(QMoveEvent* event) {
    DLOG_SLOW("MainWindow::moveEvent");
    QMainWindow::moveEvent(event);
    scheduleLayoutSave();
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    DLOG_SLOW("MainWindow::resizeEvent");
    QMainWindow::resizeEvent(event);
    scheduleLayoutSave();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    DLOG_SLOW("MainWindow::closeEvent");
    finishSketch(true);  // the sketch being drawn is kept
    finishOperation();
    setFullScreenView(false);  // the window and its layout as they were
    saveLayout();
    if (!myDevStudyPath.isEmpty()) {
        // Development mode: save the whole session, including the current
        // study path and its unsaved state, without asking.
        QJsonObject dev;
        dev["studyPath"] = myStudyPath;
        dev["modified"] = myModified;
        QString error;
        if (!writeStudy(myDevStudyPath, QJsonObject{{"dev", dev}}, &error))
            QMessageBox::warning(this, "Development mode",
                                 "Could not save the session to\n" + myDevStudyPath + "\n\n" +
                                     error);
        event->accept();
        return;
    }
    if (maybeSave())
        event->accept();
    else
        event->ignore();
}

// ---------------------------------------------------------------------------
// File: BREP import / export
// ---------------------------------------------------------------------------

void MainWindow::importShapes() {
    DLOG_SLOW("MainWindow::importShapes");
    const QStringList files =
        QFileDialog::getOpenFileNames(this, "Import", studyFolder(), shapeio::importFilter());
    if (files.isEmpty()) return;
    importFiles(files);
}

/// Files dropped on the window: imported (a study: opened).
void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* event) {
    QStringList files;
    for (const QUrl& url : event->mimeData()->urls())
        if (url.isLocalFile()) files << url.toLocalFile();
    if (files.isEmpty()) return;
    event->acceptProposedAction();
    // Not while the drop is delivered (the import can take long).
    QTimer::singleShot(0, this, [this, files] {
        QStringList shapes;
        for (const QString& f : files) {
            const QString suffix = QFileInfo(f).suffix().toLower();
            if (suffix == "cdos" || suffix == "cadeos") {
                if (maybeSave()) openStudyFile(f);
                return;
            }
            shapes << f;
        }
        importFiles(shapes);
    });
}

void MainWindow::importFiles(const QStringList& files, QStringList* failedOut) {
    finishOperation();

    QStringList failed;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString& file : files) {
        const std::set<int> before = partIds();
        struct Journal {  // the file's objects, once made
            MainWindow* w;
            const std::set<int>& before;
            QString file;
            ~Journal() { w->journalAction({{"kind", "import"}, {"title", "Import"}, {"file", file}}, before); }
        } journal{this, before, QFileInfo(file).fileName()};
        std::vector<shapeio::Item> items;
        bool assembly = false;
        QString error;
        if (!shapeio::readItems(file, items, assembly, &error)) {
            failed << QFileInfo(file).fileName() + ": " + error;
            continue;
        }
        const QString base = QFileInfo(file).completeBaseName();
        auto makePart = [&](const shapeio::Item& item, const QString& fallbackName) {
            auto part = std::make_unique<Part>();
            part->kind = PrimKind::Imported;
            part->name = item.name.isEmpty() ? fallbackName : item.name;
            part->color = item.hasColor ? item.color : defaultColor(PrimKind::Imported);
            part->setShape(item.shape);
            part->sourceFile = file;
            return part;
        };
        if (!assembly) {  // one object, in the active collection
            auto part = makePart(items.front(), base);
            const Quantity_Color color = part->color;
            addPart(std::move(part));
            myParts.back()->color = color;  // keep the file's color (addPart sets the default)
            recolor(myParts.back().get());
            continue;
        }
        // An assembly: a collection named after the file, one object per part,
        // one sub-collection per sub-assembly (any depth).
        QTreeWidgetItem* coll = addCollection(base);
        std::map<QString, QTreeWidgetItem*> subs;  // path of keys -> collection
        int index = 0;
        for (const shapeio::Item& item : items) {
            QTreeWidgetItem* parent = coll;
            QString key;
            for (const auto& [name, id] : item.assemblies) {
                key += "/" + id;
                auto found = subs.find(key);
                if (found == subs.end())
                    found = subs.emplace(key, addCollection(name.isEmpty() ? QString("Assembly") : name,
                                                            true, true, parent)).first;
                parent = found->second;
            }
            insertPart(makePart(item, QString("%1_%2").arg(base).arg(++index)), parent);
        }
        coll->setExpanded(true);
    }
    updateVisibility();
    setModified(true);
    QApplication::restoreOverrideCursor();
    myViewer->fitAll();
    if (failedOut) *failedOut = failed;
    else if (!failed.isEmpty())
        QMessageBox::warning(this, "Import", "Could not import:\n" + failed.join("\n"));
}

/// Assembly tree of a tree item: a collection is an assembly of its content
/// (recursively), an object is a part.
shapeio::AssemblyNode MainWindow::assemblyNode(QTreeWidgetItem* item) const {
    DLOG_SLOW("MainWindow::assemblyNode");
    shapeio::AssemblyNode node;
    node.name = item->text(kColName);
    if (const Part* p = partOf(item)) {
        node.shape = p->shape;
        node.color = p->color;
        return node;
    }
    for (int i = 0; i < item->childCount(); ++i) node.children.push_back(assemblyNode(item->child(i)));
    return node;
}

// ---------------------------------------------------------------------------
// Export (one file per selected item) and batch export
// ---------------------------------------------------------------------------

namespace {
// Mesh formats first (STL, VTK, OBJ: index <= kLastMeshFormat), then the B-Rep ones.
const QStringList kExportFormats = {"STL", "VTK", "OBJ", "BREP", "STEP", "IGES"};
const QStringList kExportSuffixes = {"stl", "vtk", "obj", "brep", "step", "iges"};
constexpr int kLastMeshFormat = 2;
constexpr int kStepFormat = 4;
/// Format index (kExportFormats) of a file name; -1 if unknown.
int exportFormatOf(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "stl") return 0;
    if (ext == "vtk") return 1;
    if (ext == "obj") return 2;
    if (ext == "brep" || ext == "brp") return 3;
    if (ext == "step" || ext == "stp") return 4;
    if (ext == "iges" || ext == "igs") return 5;
    return -1;
}
QString exportFilter() {
    return "All supported (*.stl *.vtk *.obj *.brep *.brp *.step *.stp *.iges *.igs);;STL (*.stl);;VTK (*.vtk);;OBJ (*.obj);;"
           "BREP (*.brep *.brp);;STEP (*.step *.stp);;IGES (*.iges *.igs)";
}
QString fileNameOf(QString name) {
    name.replace('/', '_');
    return name.isEmpty() ? QString("object") : name;
}
}  // namespace

/// The selected tree items, in tree order: an object, or a folder (one file
/// with all its content: it does not stand for its objects one by one).
std::vector<MainWindow::ExportItem> MainWindow::batchExportItems(const QString& separator) const {
    std::vector<ExportItem> items;
    std::function<void(QTreeWidgetItem*, QStringList)> walk = [&](QTreeWidgetItem* it, QStringList folders) {
        if (Part* p = partOf(it)) {
            if (!it->isSelected()) return;
            ExportItem e;
            e.item = it;
            e.name = p->name;
            // A "/" in the separator makes sub-folders (issue 144); a "/" in a name does not.
            folders << p->name;
            for (QString& f : folders) f.replace('/', '_');
            e.pathName = folders.join(separator);
            e.shape = p->shape;
            items.push_back(e);
            return;
        }
        if (isLabel(it)) return;
        if (it->isSelected()) folders << it->text(kColName);  // only the selected folders name the files
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i), folders);
    };
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) walk(myTree->topLevelItem(i), {});
    return items;
}

std::vector<MainWindow::ExportItem> MainWindow::exportItems() const {
    DLOG_SLOW("MainWindow::exportItems");
    std::vector<ExportItem> items;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (it->isSelected() && (isCollection(it) || partOf(it))) {
            ExportItem e;
            e.item = it;
            e.folder = isCollection(it);
            e.name = it->text(kColName);
            e.pathName = e.name;
            for (QTreeWidgetItem* c = it->parent(); c; c = c->parent()) e.pathName = c->text(kColName) + e.pathName;
            if (e.folder) {
                TopoDS_Compound compound;
                BRep_Builder builder;
                builder.MakeCompound(compound);
                bool any = false;
                for (const Part* p : partsBelow(it))
                    if (!p->shape.IsNull() && !isViewAid(p->kind)) {
                        builder.Add(compound, p->shape);
                        any = true;
                    }
                if (any) e.shape = compound;
            } else if (const Part* p = partOf(it); p && !isViewAid(p->kind)) {
                e.shape = p->shape;
            }
            items.push_back(e);
        }
        for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
    };
    for (int k = 0; k < myTree->topLevelItemCount(); ++k) walk(myTree->topLevelItem(k));
    return items;
}

/// The export options (remembered): for the batch export the folder and the
/// format too; the mesh (STL, VTK): a level or a deflection and an angle, ASCII,
/// units. `sample`: an item the level's values are shown for. False if cancelled.
/// Where Import / Export dialogs start (issue 178): the study file's folder, else (not saved yet) the current directory.
QString MainWindow::studyFolder() const {
    return myStudyPath.isEmpty() ? QDir::currentPath() : QFileInfo(myStudyPath).absolutePath();
}

bool MainWindow::exportOptionsDialog(bool batch, const ExportItem& sample, ExportChoices& c, bool meshFormat) {
    QLineEdit* separatorEdit = nullptr;  // batch export only
    DLOG_SLOW("MainWindow::exportOptionsDialog");
    const auto settings = openSettings();
    // The folder of this study's batch exports (issue 160): its own, else the study file's folder (unsaved:
    // the current directory).
    c.folder = !myExportFolder.isEmpty()       ? myExportFolder
               : !myStudyPath.isEmpty()        ? QFileInfo(myStudyPath).absolutePath()
                                               : QDir::currentPath();
    c.format = std::max<int>(0, kExportFormats.indexOf(settings->value("export/format", "STL").toString()));
    c.meshSettings = QJsonDocument::fromJson(settings->value("export/meshSettings").toString().toUtf8()).object();
    c.mesh.level = meshview::Settings::fromJson(c.meshSettings).level;
    c.ascii = settings->value("export/ascii", false).toBool();
    c.units = settings->value("export/units", 0).toInt();
    c.compression = settings->value("export/compression", 0).toInt();
    c.archiveName = settings->value("export/archiveName", "cadeos-export").toString();
    c.separator = settings->value("export/separator", "_").toString();
    c.archiveEach = settings->value("export/archiveEach", true).toBool();

    QDialog dialog(this);
    dialog.setWindowTitle(batch ? "Batch export" : "Export options");
    auto* form = new QFormLayout(&dialog);
    auto* folder = new QLineEdit(c.folder);
    auto* format = new QComboBox;
    format->addItems(kExportFormats);
    format->setCurrentIndex(c.format);
    if (batch) {
        auto* browse = new QPushButton("Browse...");
        auto* folderRow = new QHBoxLayout;
        folderRow->addWidget(folder, 1);
        folderRow->addWidget(browse);
        connect(browse, &QPushButton::clicked, &dialog, [&] {
            // The files are shown too: what the export would overwrite.
            const QString dir = QFileDialog::getExistingDirectory(&dialog, "Output folder", folder->text(),
                                                                  QFileDialog::DontUseNativeDialog);
            if (!dir.isEmpty()) folder->setText(dir);
        });
        form->addRow("Folder", folderRow);
        separatorEdit = new QLineEdit(c.separator);  // the file names: the selected folders' and the object's
        form->addRow("Name separator", separatorEdit);
        form->addRow("Format", format);
    } else {
        format->hide();
    }
    // The objects without a mesh of their own (Mesh menu) are meshed with these: Triangulate's
    // options, from the same list (meshview::options).
    const QJsonObject meshStart = meshview::Settings::fromJson(c.meshSettings).toJson();
    std::vector<std::pair<meshview::Option, QWidget*>> meshEdits;
    std::vector<std::pair<QString, QLayout*>> meshRows;
    NumberEdit* level = nullptr;  // (for the note below)
    auto* mesherCombo = new QComboBox;  // the mesher: only its options are shown
    mesherCombo->addItems(meshview::meshers());
    mesherCombo->setCurrentIndex(std::max(0, int(meshview::meshers().indexOf(meshStart["mesher"].toString()))));
    {
        auto* row = new QHBoxLayout;
        row->addWidget(mesherCombo, 1);
        meshRows.emplace_back("Mesher", row);
    }
    for (const meshview::Option& o : meshview::options()) {
        if (o.kind == meshview::Option::Kind::Check) {
            auto* box = new QCheckBox;
            box->setChecked(meshStart[o.name].toBool());
            auto* row = new QHBoxLayout;
            row->addWidget(box, 1);
            meshEdits.emplace_back(o, box);
            meshRows.emplace_back(o.label, row);
            continue;
        }
        if (o.kind == meshview::Option::Kind::Choice) {
            auto* combo = new QComboBox;
            combo->addItems(o.items);
            combo->setCurrentIndex(std::max(0, int(o.items.indexOf(meshStart[o.name].toString()))));
            auto* row = new QHBoxLayout;
            row->addWidget(combo, 1);
            meshEdits.emplace_back(o, combo);
            meshRows.emplace_back(o.label, row);
            continue;
        }
        auto* edit = new NumberEdit(meshStart[o.name].toDouble());
        edit->setStep(o.step);
        auto* row = new QHBoxLayout;
        row->addWidget(edit, 1);
        const double step = o.step;
        for (int delta : {-1, 1}) {
            if (o.kind == meshview::Option::Kind::Number) break;  // (a plain number: no - / +)
            auto* b = new QToolButton;
            b->setText(delta < 0 ? QString::fromUtf8("−") : QString("+"));
            b->setAutoRepeat(true);
            connect(b, &QToolButton::clicked, edit, [edit, delta, step] {
                bool ok = false;
                const double v = edit->value(&ok);
                if (ok) edit->setValue(std::round(v / step) * step + delta * step);
            });
            row->addWidget(b);
        }
        meshEdits.emplace_back(o, edit);
        meshRows.emplace_back(o.label, row);
        if (o.name == "level") level = edit;
    }
    auto* levelNote = new QLabel;
    auto* ascii = new QCheckBox("ASCII");
    ascii->setChecked(c.ascii);
    auto* units = new QComboBox;
    units->addItems({"Model", "Millimeters", "Meters"});
    units->setCurrentIndex(c.units);
    auto* meshBox = new QWidget;
    auto* meshForm = new QFormLayout(meshBox);
    meshForm->setContentsMargins(0, 0, 0, 0);
    for (const auto& [label, row] : meshRows) meshForm->addRow(label, row);
    // The rows of the options of the mesher chosen only.
    auto showMesherRows = [meshForm, mesherCombo, &meshEdits, &meshRows] {
        for (size_t i = 0; i < meshEdits.size(); ++i)  // (meshRows: the mesher's row first)
            meshForm->setRowVisible(meshRows[i + 1].second, meshEdits[i].first.forMesher(mesherCombo->currentText()));
    };
    showMesherRows();
    connect(mesherCombo, &QComboBox::currentIndexChanged, &dialog, showMesherRows);
    meshForm->addRow("", levelNote);
    meshForm->addRow("", ascii);
    meshForm->addRow("Units", units);
    form->addRow(meshBox);
    // Compression: each file in its own archive, or all of them in one (named here).
    auto* compression = new QComboBox;
    compression->addItems({"No", ".zip", ".tar.gz", ".gz"});
    compression->setCurrentIndex(std::clamp(c.compression, 0, 3));
    form->addRow("Compress", compression);
    auto* grouping = new QComboBox;
    grouping->addItems({"One archive per file", "One archive for all"});
    grouping->setCurrentIndex(c.archiveEach ? 0 : 1);
    form->addRow("Archives", grouping);
    auto* archiveName = new QLineEdit(c.archiveName);
    form->addRow("Archive name", archiveName);

    // What the level gives, for one of the shapes (it depends on each one's size).
    auto update = [&] {
        bool ok = false;
        const double n = level ? level->value(&ok) : 0;
        double d = 0, a = 0;
        if (ok && !sample.shape.IsNull()) meshexport::levelValues(sample.shape, n, d, a);
        levelNote->setText(ok ? QString("10^-%1 of each object's size (%2: deflection %3, angle %4%5)")
                                    .arg(n).arg(sample.name).arg(d, 0, 'g', 3).arg(a, 0, 'g', 3)
                                    .arg(QString::fromUtf8("°"))
                              : QString());
        meshBox->setEnabled(batch ? format->currentIndex() <= kLastMeshFormat : meshFormat);
        if (compression->currentIndex() == 3) grouping->setCurrentIndex(0);  // .gz: one file each
        grouping->setEnabled(compression->currentIndex() > 0 && compression->currentIndex() != 3);
        archiveName->setEnabled(compression->currentIndex() > 0 && grouping->currentIndex() == 1);
    };
    if (level) connect(level, &NumberEdit::edited, &dialog, update);
    connect(format, &QComboBox::currentIndexChanged, &dialog, update);
    connect(compression, &QComboBox::currentIndexChanged, &dialog, update);
    connect(grouping, &QComboBox::currentIndexChanged, &dialog, update);
    update();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return false;

    // The meshing options, read back by name (invalid numbers: refused below).
    bool levelOk = true;
    QJsonObject meshValues{{"mesher", mesherCombo->currentText()}};
    for (const auto& [o, w] : meshEdits) {
        if (!o.forMesher(mesherCombo->currentText())) continue;
        if (auto* box = qobject_cast<QCheckBox*>(w)) {
            meshValues[o.name] = box->isChecked();
        } else if (auto* combo = qobject_cast<QComboBox*>(w)) {
            meshValues[o.name] = combo->currentText();
        } else if (auto* edit = qobject_cast<NumberEdit*>(w)) {
            bool ok = false;
            const double v = edit->value(&ok);
            if (ok) meshValues[o.name] = v;
            else levelOk = false;
        }
    }
    c.folder = folder->text();
    c.format = format->currentIndex();
    c.mesh.absolute = false;
    if (levelOk) {
        c.meshSettings = meshValues;
        c.mesh.level = meshview::Settings::fromJson(meshValues).level;
    }
    c.ascii = ascii->isChecked();
    c.units = units->currentIndex();
    c.compression = compression->currentIndex();
    c.archiveEach = grouping->currentIndex() == 0;
    c.archiveName = archiveName->text().trimmed().isEmpty() ? QString("cadeos-export") : archiveName->text().trimmed();
    if (batch && separatorEdit) c.separator = separatorEdit->text();  // anything, several characters too (even nothing)
    // Remembered for the next time.
    if (batch) {
        if (myExportFolder != c.folder) {  // this study's (saved with it)
            myExportFolder = c.folder;
            setModified(true);
        }
        settings->setValue("export/format", kExportFormats[c.format]);
    }
    settings->setValue("export/meshSettings", QString::fromUtf8(QJsonDocument(c.meshSettings).toJson(QJsonDocument::Compact)));
    settings->setValue("export/ascii", c.ascii);
    settings->setValue("export/units", c.units);
    settings->setValue("export/compression", c.compression);
    settings->setValue("export/archiveEach", c.archiveEach);
    settings->setValue("export/archiveName", c.archiveName);
    settings->setValue("export/separator", c.separator);
    if (!levelOk && (batch ? c.format <= kLastMeshFormat : meshFormat)) {
        QMessageBox::warning(this, "Export", "The mesh values are not numbers.");
        return false;
    }
    return true;
}

/// Writes one item: STL / VTK: its faces meshed; STEP and a folder: an assembly
/// (its folders are sub-assemblies, names and colors); otherwise its shape (a
/// folder: a compound of its content). Results go into the report's lists.
void MainWindow::writeExportItem(const QString& givenPath, int format, const ExportItem& item, const ExportChoices& c,
                                 ExportReport& report) {
    DLOG_SLOW("MainWindow::writeExportItem");
    QString path = givenPath;
    // STL holds triangles only: a shape without faces (edges, points) goes to VTK instead (issue 112), its edges
    // cut into separate segments like STL's triangles (issue 238).
    bool segments = false;
    if (format == 0 && !item.shape.IsNull() && !TopExp_Explorer(item.shape, TopAbs_FACE).More() &&
        TopExp_Explorer(item.shape, TopAbs_VERTEX).More()) {
        format = 1;
        segments = true;
        const QFileInfo info(path);
        path = info.dir().filePath(info.completeBaseName() + ".vtk");
    }
    const QString label = QFileInfo(path).fileName();
    const bool mesh = format <= kLastMeshFormat;
    // STL: faces only; VTK, OBJ: faces, edges (polylines) or points.
    if (item.shape.IsNull() || (format == 0 && !TopExp_Explorer(item.shape, TopAbs_FACE).More()) ||
        ((format == 1 || format == 2) && !TopExp_Explorer(item.shape, TopAbs_VERTEX).More())) {
        report.skipped << item.name;
        return;
    }
    // Its folder is made when missing (a "/" in the batch export separator: sub-folders).
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        report.failed << QString("%1: its folder cannot be made").arg(label);
        return;
    }
    QString error;
    bool ok = false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (mesh) {
        const double modelMeters = myUnitMeters ? 1.0 : 0.001;
        const double scale = c.units == 1 ? modelMeters / 0.001 : c.units == 2 ? modelMeters : 1.0;
        meshexport::Report r;
        // The faces are meshed in other threads; this one shows the progress and
        // keeps the window alive, and Cancel stops the export.
        QProgressDialog progress(QString("Meshing %1...").arg(label), "Cancel", 0, 0, this);
        progress.setWindowModality(Qt::WindowModal);
        progress.setMinimumDuration(400);
        progress.setAutoClose(false);
        progress.setAutoReset(false);
        QApplication::restoreOverrideCursor();
        auto onProgress = [&](int done, int faces, std::size_t triangles) {
            progress.setMaximum(std::max(1, faces));
            progress.setValue(done);
            progress.setLabelText(QString("Meshing %1: %2 / %3 faces, %4 triangles")
                                      .arg(label).arg(done).arg(faces).arg(qulonglong(triangles)));
            QApplication::processEvents();
            return !progress.wasCanceled();
        };
        // Each object meshed in Cadeos (Mesh menu): its mesh as it is (what is seen is what is
        // written); the others meshed with the export's settings (like Triangulate).
        meshexport::Triangles triangles;
        const auto fileFormat = format == 0   ? meshexport::Format::Stl
                                : format == 2 ? meshexport::Format::Obj
                                : segments    ? meshexport::Format::VtkSegments
                                              : meshexport::Format::Vtk;
        meshview::Settings others = meshview::Settings::fromJson(c.meshSettings);
        QStringList failed;
        if (meshedTriangles(item.item, others, triangles, failed)) {
            ok = meshexport::writeTriangles(path, fileFormat, triangles, c.ascii, scale, r, &error);
            bool closed = false;  // open triangle edges are holes only in closed shells
            for (TopExp_Explorer e(item.shape, TopAbs_SHELL); e.More() && !closed; e.Next())
                closed = BRep_Tool::IsClosed(e.Current());
            if (!closed) r.openEdges = 0;
        } else {
            error = failed.isEmpty() ? QString("Nothing to mesh.") : failed.join("; ");
        }
        for (const QString& f : failed) r.warnings << f;
        if (ok && r.needles > 0) r.warnings << QString("%1 needle-like triangle(s) (nearly no area)").arg(r.needles);
        progress.close();
        QApplication::setOverrideCursor(Qt::WaitCursor);
        if (ok && r.openEdges > 0) report.holes << QString("%1: %2 open triangle edges").arg(label).arg(r.openEdges);
        for (const QString& w : r.warnings) report.meshWarnings << QString("%1: %2").arg(label, w);
        dlog::write("export", QString("%1: %2 triangles, %3 degenerate dropped, %4 open edges")
                                  .arg(path).arg(r.triangles).arg(r.degenerate).arg(r.openEdges));
    } else if (format == kStepFormat && item.folder) {
        ok = shapeio::writeStepAssembly(path, assemblyNode(item.item), &error);
    } else {
        ok = shapeio::write(path, item.shape, &error);
    }
    QApplication::restoreOverrideCursor();
    if (ok) {
        report.written << label;
        report.paths << path;
    } else {
        report.failed << QString("%1: %2").arg(label, error);
    }
}

/// The written files put into an archive (then removed); false with a message
/// in the report if it cannot.
/// The archive kind of the compression choice (1 .zip, 2 .tar.gz, 3 .gz).
static archive::Kind archiveKind(int compression) {
    return compression == 1 ? archive::Kind::Zip : compression == 2 ? archive::Kind::TarGz : archive::Kind::Gz;
}

/// A file's own archive: name.zip / name.tar.gz, or name.stl.gz (.gz keeps the extension).
static QString perFileArchive(const QFileInfo& info, int compression) {
    const archive::Kind kind = archiveKind(compression);
    return info.dir().filePath((kind == archive::Kind::Gz ? info.fileName() : info.completeBaseName()) +
                               archive::suffix(kind));
}

static bool compressInto(const QString& archivePath, int compression, const QStringList& files, QStringList& failed,
                         const QString& base = {}) {
    QString error;
    const archive::Kind kind = archiveKind(compression);
    if (!archive::write(archivePath, kind, files, &error, base)) {
        failed << QString("%1: %2").arg(QFileInfo(archivePath).fileName(), error);
        return false;
    }
    for (const QString& f : files) QFile::remove(f);
    return true;
}

/// The end of an export: a message when something is worth telling, otherwise
/// the status line.
void MainWindow::showExportReport(const QString& title, const QString& where, const ExportReport& r) {
    updateVisibility();  // meshes made by the export: the tree's mesh icons
    DLOG_SLOW("MainWindow::showExportReport");
    if (r.skipped.isEmpty() && r.renamed.isEmpty() && r.holes.isEmpty() && r.failed.isEmpty() && r.meshWarnings.isEmpty()) {
        statusBar()->showMessage(QString("%1 file(s) written in %2").arg(r.written.size()).arg(where), 6000);
        return;
    }
    QString text = QString("%1 file(s) written in\n%2").arg(r.written.size()).arg(where);
    auto section = [&](const QString& head, const QStringList& lines) {
        if (lines.isEmpty()) return;
        QStringList shown = lines.mid(0, 15);
        if (lines.size() > 15) shown << QString("... (%1 more)").arg(lines.size() - 15);
        text += "\n\n" + head + "\n" + shown.join("\n");
    };
    section("Not exported (nothing to write in this format):", r.skipped);
    section("Renamed (same name as another):", r.renamed);
    section("Not watertight (closed shells or solids with holes in their mesh):", r.holes);
    section("Meshed with trouble (the file is written):", r.meshWarnings);
    section("Failed:", r.failed);
    QMessageBox::information(this, title, text);
}

/// The image of a view (its size), in a file whose format is its extension
/// (PNG by default; JPEG, BMP...).
void MainWindow::saveViewImage(Viewer* view) {
    DLOG_SLOW("MainWindow::saveViewImage");
    const auto settings = openSettings();
    const QString dir = settings->value("image/lastDir", QDir::homePath()).toString();
    QString suffix = settings->value("image/lastSuffix", "png").toString();
    // The name proposed: view.png, or view-2.png, view-3.png... the first one not there yet.
    QString proposed = QDir(dir).filePath("view." + suffix);
    for (int n = 2; QFileInfo::exists(proposed); ++n) proposed = QDir(dir).filePath(QString("view-%1.%2").arg(n).arg(suffix));
    QString file = QFileDialog::getSaveFileName(this, "Save image of the view", proposed,
                                                "Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp)");
    if (file.isEmpty()) return;
    if (QFileInfo(file).suffix().isEmpty()) file += ".png";
    settings->setValue("image/lastDir", QFileInfo(file).absolutePath());
    settings->setValue("image/lastSuffix", QFileInfo(file).suffix().toLower());
    // Options: the axes trihedron, the background (remembered).
    QDialog options(this);
    options.setWindowTitle("Save image");
    auto* form = new QFormLayout(&options);
    auto* axes = new QCheckBox("Axes (lower left corner)");
    axes->setChecked(settings->value("image/trihedron", true).toBool());
    form->addRow(axes);
    auto* cube = new QCheckBox("Orientation cube (lower right corner)");
    cube->setChecked(settings->value("image/viewCube", true).toBool());
    form->addRow(cube);
    auto* background = new QComboBox;
    background->addItems({"As in the view", "White", "Transparent"});
    background->setCurrentIndex(settings->value("image/background", 0).toInt());
    form->addRow("Background", background);
    // JPEG: its quality (0 smallest file .. 100 best image), remembered.
    const bool jpeg = QFileInfo(file).suffix().toLower() == "jpg" || QFileInfo(file).suffix().toLower() == "jpeg";
    auto* quality = new QSpinBox;
    quality->setRange(0, 100);
    quality->setValue(settings->value("image/jpegQuality", 92).toInt());
    if (jpeg) form->addRow("JPEG quality (0-100)", quality);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &options, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &options, &QDialog::reject);
    form->addRow(buttons);
    if (options.exec() != QDialog::Accepted) return;
    settings->setValue("image/trihedron", axes->isChecked());
    settings->setValue("image/viewCube", cube->isChecked());
    settings->setValue("image/background", background->currentIndex());
    if (jpeg) settings->setValue("image/jpegQuality", quality->value());
    const auto suffixOf = QFileInfo(file).suffix().toLower();
    const QString noAlpha = background->currentIndex() == 2 && suffixOf != "png" && suffixOf != "webp" &&
                                    suffixOf != "tif" && suffixOf != "tiff"
                                ? QString(" This format has no transparency: PNG keeps it.")
                                : QString();
    const QImage im = view->image(axes->isChecked(), Viewer::ImageBackground(background->currentIndex()), cube->isChecked());
    if (im.isNull()) {
        QMessageBox::warning(this, "Save image", "The view could not be read.");
        return;
    }
    if (!im.save(file, nullptr, jpeg ? quality->value() : -1)) {
        QMessageBox::warning(this, "Save image", "Cannot write " + file + " (unknown format or no permission).");
        return;
    }
    statusBar()->showMessage(QString("Saved %1 (%2 x %3).").arg(file).arg(im.width()).arg(im.height()) + noAlpha, 8000);
}

/// File > Export: each selected object or folder in a file of its own, its name
/// asked (the item's name by default); the mesh options (STL, VTK) asked once.
void MainWindow::exportShapes() {
    DLOG_SLOW("MainWindow::exportShapes");
    finishOperation();  // export the final positions
    const std::vector<ExportItem> items = exportItems();
    if (items.empty()) return;  // the action is disabled without a selection
    const auto settings = openSettings();
    QString dir = studyFolder();  // (issue 178; then the folder chosen for the item before)
    QString suffix = settings->value("export/lastSuffix", "step").toString();
    ExportChoices choices;
    bool meshAsked = false;
    ExportReport report;
    for (const ExportItem& item : items) {
        QString filter;
        QString file = QFileDialog::getSaveFileName(this, "Export " + item.name,
                                                    QDir(dir).filePath(fileNameOf(item.name) + "." + suffix),
                                                    exportFilter(), &filter);
        if (file.isEmpty()) break;  // cancelled: the next ones are not exported either
        if (exportFormatOf(file) < 0) {  // no known extension: the chosen filter's
            const int fromFilter = kExportFormats.indexOf(filter.section(' ', 0, 0));
            file += "." + kExportSuffixes[fromFilter >= 0 ? fromFilter : kStepFormat];
        }
        QDir().mkpath(QFileInfo(file).absolutePath());  // a folder typed that does not exist yet: made
        const int format = exportFormatOf(file);
        if (!meshAsked) {  // once: compression, and the mesh for STL / VTK
            if (!exportOptionsDialog(false, item, choices, format <= kLastMeshFormat)) break;
            meshAsked = true;
        }
        dir = QFileInfo(file).absolutePath();
        suffix = QFileInfo(file).suffix();
        settings->setValue("export/lastSuffix", suffix);
        const int before = int(report.paths.size());
        writeExportItem(file, format, item, choices, report);
        if (choices.compression > 0 && (choices.archiveEach || choices.compression == 3) && int(report.paths.size()) > before) {  // its own archive
            const QFileInfo info(file);
            const QString archivePath = perFileArchive(info, choices.compression);
            if (compressInto(archivePath, choices.compression, {file}, report.failed))
                report.written.last() = QFileInfo(archivePath).fileName();
        }
    }
    if (choices.compression > 0 && choices.compression != 3 && !choices.archiveEach && !report.paths.isEmpty())  // all in one archive
        archiveAll(QDir(dir), choices, report);
    if (!report.written.isEmpty() || !report.failed.isEmpty() || !report.skipped.isEmpty())
        showExportReport("Export", dir, report);
}

/// All the files written in one archive (named in the options), in that folder.
void MainWindow::archiveAll(const QDir& dir, const ExportChoices& choices, ExportReport& report) {
    DLOG_SLOW("MainWindow::archiveAll");
    const QString archivePath = dir.filePath(fileNameOf(choices.archiveName) + archive::suffix(
                                    archiveKind(choices.compression)));
    if (compressInto(archivePath, choices.compression, report.paths, report.failed, dir.absolutePath())) {
        report.written = QStringList{QString("%1 (%2 files)").arg(QFileInfo(archivePath).fileName()).arg(report.paths.size())};
        // The sub-folders the files were written in, now empty, go too (rmdir leaves a folder holding anything).
        for (const QString& f : report.paths)
            for (QDir d = QFileInfo(f).dir(); d.absolutePath().startsWith(dir.absolutePath() + "/") && d.rmdir(d.absolutePath());)
                if (!d.cdUp()) break;
    }
}

/// File > Batch export: each selected object or folder in a file of its own, in
/// one folder, named by the names of its folders and its own end to end
/// ("hello-" / "there" / "-1234" -> hello-there-1234.stl); the same name again
/// gets _1, _2...
QJsonObject MainWindow::agentExport(const QJsonObject& args, QString& error) {
    const QString formatName = args["format"].toString("stl").toLower();
    const int format = kExportSuffixes.indexOf(formatName == "stp" ? "step" : formatName == "igs" ? "iges" : formatName);
    if (format < 0) {
        error = "format: stl, vtk, obj, brep, step or iges.";
        return {};
    }
    QString folderPath = args["folder"].toString().trimmed();
    if (folderPath.startsWith("~/")) folderPath = QDir::homePath() + folderPath.mid(1);
    if (folderPath.isEmpty() || (!QDir(folderPath).exists() && !QDir().mkpath(folderPath))) {
        error = "folder: an output folder (made if missing).";
        return {};
    }
    std::vector<ExportItem> items;
    for (const QJsonValue& v : args["objects"].toArray()) {
        Part* p = agentObject(v, error);
        if (!p) return {};
        ExportItem e;
        e.item = itemFor(p);
        e.name = e.pathName = p->name;
        e.shape = p->shape;
        items.push_back(e);
    }
    for (const QJsonValue& v : args["folders"].toArray()) {
        QTreeWidgetItem* f = agentFolder(v.toString(), false, error);
        if (!f) return {};
        ExportItem e;
        e.item = f;
        e.folder = true;
        e.name = e.pathName = f->text(kColName);
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
            if (const Part* p = partOf(it); p && !isViewAid(p->kind) && !p->shape.IsNull()) builder.Add(all, p->shape);
            for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
        };
        walk(f);
        e.shape = all;
        items.push_back(e);
    }
    if (items.empty()) {
        error = "Nothing to export (objects, folders).";
        return {};
    }
    ExportChoices c;
    c.folder = folderPath;
    c.format = format;
    c.mesh.level = args["level"].toDouble(4);
    c.meshSettings = QJsonObject{{"level", c.mesh.level}};
    // A level asked: objects meshed with other settings (by Triangulate or an earlier export) are meshed again
    // with it (issue 157); without one, every mesh is written as it is.
    if (args.contains("level")) {
        const QJsonObject wanted = meshview::Settings::fromJson(c.meshSettings).toJson();
        for (const ExportItem& item : items) {
            std::vector<Part*> parts;
            if (Part* p = partOf(item.item)) parts.push_back(p);
            else if (item.item && isCollection(item.item))
                walk(item.item, [&](QTreeWidgetItem* it) { if (Part* p = partOf(it)) parts.push_back(p); });
            for (Part* p : parts)
                if (meshview::Settings::fromJson(p->meshSettings).toJson() != wanted) dropMesh(p->id);
        }
    }
    c.ascii = args["ascii"].toBool(false);
    ExportReport report;
    const QDir dir(folderPath);
    for (const ExportItem& item : items)
        writeExportItem(dir.filePath(fileNameOf(item.name) + "." + kExportSuffixes[format]), format, item, c, report);
    QJsonObject result{{"folder", dir.absolutePath()}, {"written", QJsonArray::fromStringList(report.paths)}};
    for (const auto& [key, list] : {std::pair{"skipped", &report.skipped}, {"notWatertight", &report.holes},
                                    {"meshedWithTrouble", &report.meshWarnings}, {"failed", &report.failed}})
        if (!list->isEmpty()) result[key] = QJsonArray::fromStringList(*list);
    return result;
}

void MainWindow::batchExport() {
    DLOG_SLOW("MainWindow::batchExport");
    finishOperation();
    // The selected objects (a folder alone exports nothing: Export makes one file of a folder).
    std::vector<ExportItem> items = batchExportItems("_");
    if (items.empty()) {
        showError("Batch export: select objects (their selected folders name the files).");
        return;
    }
    ExportChoices choices;
    if (!exportOptionsDialog(true, items.front(), choices)) return;
    items = batchExportItems(choices.separator);
    const QDir dir(choices.folder);
    // A folder that does not exist yet is made, with its missing parents (like mkdir -p).
    if (choices.folder.isEmpty() || (!dir.exists() && !QDir().mkpath(choices.folder))) {
        QMessageBox::warning(this, "Batch export", "This folder cannot be made:\n" + choices.folder);
        return;
    }
    ExportReport report;
    QSet<QString> used;
    QProgressDialog progress("Exporting...", "Stop", 0, int(items.size()), this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    for (size_t i = 0; i < items.size(); ++i) {
        progress.setValue(int(i));
        if (progress.wasCanceled()) break;
        QString name = items[i].pathName;  // names already free of "/", the separator's make folders
        if (name.isEmpty()) name = "object";
        QString fileName = name;
        for (int k = 1; used.contains(fileName.toLower()); ++k) fileName = QString("%1_%2").arg(name).arg(k);
        if (fileName != name) report.renamed << QString("%1 -> %2").arg(name, fileName);
        used.insert(fileName.toLower());
        writeExportItem(dir.filePath(fileName + "." + kExportSuffixes[choices.format]), choices.format, items[i], choices,
                        report);
    }
    progress.setValue(int(items.size()));
    if (choices.compression > 0 && !report.paths.isEmpty()) {
        if (!choices.archiveEach && choices.compression != 3) {
            archiveAll(dir, choices, report);
        } else {  // each file in its own archive: name.zip / name.tar.gz
            for (int k = 0; k < report.paths.size(); ++k) {
                const QFileInfo info(report.paths[k]);
                const QString archivePath = perFileArchive(info, choices.compression);
                if (compressInto(archivePath, choices.compression, {report.paths[k]}, report.failed))
                    for (QString& w : report.written)
                        if (w == info.fileName()) w = QFileInfo(archivePath).fileName();
            }
        }
    }
    showExportReport("Batch export", dir.absolutePath(), report);
}

// ---------------------------------------------------------------------------
// Help
// ---------------------------------------------------------------------------

void MainWindow::showMouseControls() {
    DLOG_SLOW("MainWindow::showMouseControls");
    // In a scrolled area: the list is taller than some screens.
    const bool leftSelects = myViewer->leftDragSelects();
    const QString select = leftSelects ? "Left" : "Right", rotate = leftSelects ? "Right" : "Left";
    const QString text =
        "<table cellspacing=6>"
        "<tr><td><b>Left click</b></td><td>Select (Shift: add/remove)</td></tr>"
        "<tr><td><b>Right click</b></td><td>Context menu</td></tr>"
        "<tr><td><b>Ctrl + left click</b></td><td>Add the shortest path from the last selected "
        "sub-shape to this one (Ctrl + left drag: zoom)</td></tr>"
        "<tr><td><b>O</b></td><td>Circle selection: left button held adds what is seen under the "
        "circle, Shift + left removes, wheel: radius, right click / Esc / O: leave</td></tr>"
        "<tr><td><b>Left drag</b></td><td>Box selection: what is entirely inside the box, "
        "hidden or not (Shift: added to the selection)</td></tr>"
        "<tr><td><b>Ctrl + right button held</b></td><td>Polygon selection: move the mouse to "
        "draw a side, left click to start the next one; release the right button to close it. Selects what "
        "is inside or touches it (Shift: added to the selection). Sides cannot cross.</td></tr>"
        "<tr><td><b>Right drag</b></td><td>Rotate. Started near the center: free rotation; "
        "started far from the center: rotation in the screen plane.</td></tr>"
        "<tr><td><b>Middle drag</b></td><td>Pan</td></tr>"
        "<tr><td><b>Wheel</b></td><td>Zoom towards the cursor</td></tr>"
        "<tr><td colspan=2><br><i>Alternative mouse controls</i></td></tr>"
        "<tr><td><b>Ctrl + Left drag</b></td><td>Zoom (down: in, up: out)</td></tr>"
        "<tr><td><b>Ctrl + Middle drag</b></td><td>Pan</td></tr>"
        "<tr><td><b>Ctrl + Right drag</b></td><td>Rotate</td></tr>"
        "<tr><td colspan=2><br></td></tr>"
        "<tr><td><b>F</b></td><td>Fit all</td></tr>"
        "<tr><td><b>Shift+F</b></td><td>Fit the selection</td></tr>"
        "<tr><td><b>W A S D</b> (keys)</td><td>Keyboard navigation (keys placed like W A S D on a "
        "QWERTY keyboard, Z Q S D on AZERTY): W / S zoom in / out, A / D move the camera left / "
        "right; with Space held, A / D turn around the scene (in the screen plane when the "
        "cursor is far from the center) and W / S tilt up / down; Shift: "
        "faster. The mouse does not "
        "move the camera meanwhile. Shortcuts on these keys are disabled.</td></tr>"
        "<tr><td><b>H</b></td><td>Show / hide the selection</td></tr>"
        "<tr><td><b>Shift+H</b></td><td>Show only the selection</td></tr>"
        "<tr><td><b>M</b></td><td>Left mouse button at the cursor, everywhere (held: "
        "button held, for drags; Shift+M: Shift+click). In text fields where letters are typed, "
        "it types M.</td></tr>"
        "<tr><td><b>C</b></td><td>Activate / deactivate the selection (selectable in the 3D view "
        "or not)</td></tr>"
        "<tr><td><b>Shift+C</b></td><td>Activate only the selection</td></tr>"
        "<tr><td><b>1 / 2 / 3 / 4</b> (top row)</td><td>Select vertices / edges / faces / "
        "solids only</td></tr>"
        "<tr><td><b>5</b> (top row)</td><td>Select whole objects</td></tr>"
        "<tr><td><b>T</b></td><td>Move the selection with the mouse; then X / Y / Z: along an "
        "axis; Return or a click: validate; Esc: leave the mouse (the values back, the panel open)</td></tr>"
        "<tr><td><b>R</b></td><td>Rotate the selection with the mouse (turn around it); then "
        "X / Y / Z: around an axis; Return or a click: validate; Esc: leave the mouse (the values back, the panel open)</td></tr>"
        "<tr><td><b>Ctrl+Z</b></td><td>Undo (a whole operation at once)</td></tr>"
        "<tr><td><b>Ctrl+Y / Ctrl+Shift+Z</b></td><td>Redo</td></tr>"
        "<tr><td><b>Esc</b></td><td>Close the operation panel (nothing is undone)</td></tr>"
        "<tr><td><b>Ctrl</b> (held)</td><td>During mouse operations: snap to round values "
        "(step adapted to the zoom)</td></tr>"
        "<tr><td><b>E / S / W</b></td><td>Shading with edges / shading / wireframe "
        "(selection)</td></tr>"
        "<tr><td><b>Numpad 1 / 3 / 7 / 0</b></td><td>Front / right / top / iso view</td></tr>"
        "<tr><td><b>Ctrl + numpad 1 / 3 / 7 / 0</b></td><td>Same view from the opposite side "
        "(back / left / bottom / opposite iso)</td></tr>"
        "<tr><td><b>Del</b></td><td>Delete selection</td></tr>"
        "</table>";
    QDialog dialog(this);
    dialog.setWindowTitle("Mouse controls");
    auto* layout = new QVBoxLayout(&dialog);
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setMargin(8);
    auto* scroll = new QScrollArea;
    scroll->setWidget(label);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    const QRect screen = this->screen() ? this->screen()->availableGeometry() : QRect(0, 0, 1200, 800);
    dialog.resize(std::min(720, screen.width() * 9 / 10), std::min(label->sizeHint().height() + 80, screen.height() * 8 / 10));
    dialog.exec();
}

void MainWindow::showAbout() {
    DLOG_SLOW("MainWindow::showAbout");
    QMessageBox box(this);
    box.setWindowTitle("About Cadeos");
    box.setIconPixmap(icons::application().pixmap(96, 96));
    box.setText("<h3>Cadeos</h3>"
                "<p>Version " CADEOS_VERSION "</p>"
                "<p>A simple B-Rep CAD application.</p>"
                "<p>Built with OpenCascade " OCC_VERSION_COMPLETE " and Qt " QT_VERSION_STR ".</p>");
    box.exec();
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------

/// In the tree, the objects owning the selected sub-shapes get a light amber
/// background (the selection itself keeps the usual highlight).
void MainWindow::updateOwnerHighlight() {
    DLOG_SLOW("MainWindow::updateOwnerHighlight");
    std::set<const Part*> owners;
    for (const SubShape& s : selectedSubShapes())
        if (s.part) owners.insert(s.part);
    // A light shade of the active channel's color (the selection color).
    const QColor channel = gTheme.channels[myActiveChannel], base = myTree->palette().color(QPalette::Base);
    const QColor ownerColor((channel.red() * 35 + base.red() * 65) / 100,
                            (channel.green() * 35 + base.green() * 65) / 100,
                            (channel.blue() * 35 + base.blue() * 65) / 100);
    QSignalBlocker block(myTree);
    for (QTreeWidgetItem* it : partItems()) {
        const bool owner = owners.count(partOf(it)) > 0;
        // Changed only where it changes (or the color changed): every row repainted
        // at each click with thousands of objects.
        const QString mark = owner ? ownerColor.name() : QString();
        if (it->data(kColName, kRoleOwnerMark).toString() == mark) continue;
        it->setData(kColName, kRoleOwnerMark, mark);
        for (int column = 0; column < myTree->columnCount(); ++column)
            it->setBackground(column, owner ? QBrush(ownerColor) : QBrush());
        if (owner && !it->isSelected()) myTree->scrollToItem(it);
    }
    updateOrientationSelected();  // (the selection's other mark)
}

void MainWindow::showStartGhosts(const std::set<int>& ids) {
    DLOG_SLOW("MainWindow::showStartGhosts");
    const auto& ctx = myViewer->context();
    for (auto it = myStartGhosts.begin(); it != myStartGhosts.end();)
        if (!ids.count(it->first)) {
            ctx->Remove(it->second, Standard_False);
            it = myStartGhosts.erase(it);
        } else {
            ++it;
        }
    for (const int id : ids) {
        if (myStartGhosts.count(id)) continue;
        const Part* part = nullptr;
        for (const auto& up : myParts)
            if (up->id == id) part = up.get();
        if (!part) continue;
        Handle(AIS_Shape) ghost = new AIS_Shape(part->displayShape());  // (its mesh: the object's)
        ghost->SetColor(part->color);
        const bool faces = TopExp_Explorer(part->shape, TopAbs_FACE).More() && (part->lookIn(activeViewId()).display & kShowFaces);
        ctx->Display(ghost, faces ? AIS_Shaded : AIS_WireFrame, -1, Standard_False);  // not selectable
        myViewer->showOnlyHere(ghost);
        myStartGhosts[id] = ghost;
    }
    ctx->UpdateCurrentViewer();
}

void MainWindow::updateOrientationSelected() {
    DLOG_SLOW("MainWindow::updateOrientationSelected");
    if (!myViewer) return;
    const auto& ctx = myViewer->context();
    if (!myOrientationSelected.IsNull()) ctx->Remove(myOrientationSelected, Standard_False);
    myOrientationSelected.Nullify();
    const int view = activeViewId();
    auto showsOrientation = [view](const Part* p) {
        const Part::ViewLook look = p->lookIn(view);
        return look.visible && (look.display & kShowOrientation);
    };
    TopoDS_Compound arrows;
    BRep_Builder b;
    b.MakeCompound(arrows);
    bool any = false;
    for (const Part* p : selectedObjects())
        if (showsOrientation(p)) {
            b.Add(arrows, edgeArrows(p->displayShape()));
            any = true;
        }
    for (const SubShape& s : selectedSubShapes())
        if (s.part && showsOrientation(s.part)) {
            b.Add(arrows, edgeArrows(s.shape));
            any = true;
        }
    if (any) {
        myOrientationSelected = new AIS_Shape(arrows);
        myOrientationSelected->SetColor(occColor(gTheme.channels[myActiveChannel]));
        myOrientationSelected->SetWidth(gEdgeWidth);
        ctx->Display(myOrientationSelected, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(myOrientationSelected, Graphic3d_ZLayerId_Topmost);
        myViewer->showOnlyHere(myOrientationSelected);
    }
    ctx->UpdateCurrentViewer();
}

void MainWindow::onTreeSelectionChanged() {
    DLOG_SLOW("MainWindow::onTreeSelectionChanged");
    if (!mySyncing && !myLoading) noteChange();  // an undo step
    if (!mySyncing) {
        mySyncing = true;
        resyncSelection();
        mySyncing = false;
    }
    refreshProperties();
    updateOwnerHighlight();
    onUserSelectionChanged();
}

/// A new 3D view (a dock next to the last one), with the same settings and
/// camera as the first view.
/// The views side by side again, in their order (a broken saved layout).
void MainWindow::resetViewLayout() {
    DLOG_SLOW("MainWindow::resetViewLayout");
    for (QDockWidget* d : myViewDocks) {
        d->setFloating(false);
        myViewArea->removeDockWidget(d);
    }
    for (size_t i = 0; i < myViewDocks.size(); ++i) {
        QDockWidget* d = myViewDocks[i];
        myViewArea->addDockWidget(Qt::LeftDockWidgetArea, d);
        if (i > 0) myViewArea->splitDockWidget(myViewDocks[i - 1], d, Qt::Horizontal);
        d->show();
    }
}

Viewer* MainWindow::addView(int wantedId) {
    DLOG_SLOW("MainWindow::addView");
    Viewer* first = myViews.empty() ? nullptr : myViews.front();
    const int number = wantedId > 0 ? wantedId : myViewCounter + 1;
    myViewCounter = std::max(myViewCounter, number);
    auto* dock = new QDockWidget(QString("3D view %1").arg(number), myViewArea);
    dock->setObjectName(QString("View%1").arg(number));
    // Created in its dock: its native window (where OpenCascade draws) must not
    // be created as a top-level window first. A frame around it: colored for the
    // active view when there are several (updateActiveFrame).
    auto* frame = new QWidget(dock);
    frame->setObjectName("viewFrame");
    frame->setAttribute(Qt::WA_StyledBackground);  // its style sheet paints the border
    auto* frameLayout = new QVBoxLayout(frame);
    frameLayout->setContentsMargins(2, 2, 2, 2);
    frameLayout->setSpacing(0);  // the blue border only around the view and its bar
    // The view fills its holder, or has a size of its own, centered (View size).
    // The holder's empty space has the bar's color (the active view's blue border
    // goes around the whole frame). Made before the view: its native window is
    // created where it stays.
    auto* holder = new QWidget(frame);
    holder->setObjectName("viewHolder");
    holder->setAutoFillBackground(true);
    auto* holderLayout = new QGridLayout(holder);
    holderLayout->setContentsMargins(0, 0, 0, 0);
    auto* border = new QWidget(holder);
    border->setObjectName("viewBorder");
    border->setAttribute(Qt::WA_StyledBackground);
    auto* borderLayout = new QVBoxLayout(border);
    borderLayout->setContentsMargins(0, 0, 0, 0);
    holderLayout->addWidget(border, 0, 0);
    auto* view = new Viewer(border, first);
    view->setId(number);
    applyBackground(view);
    borderLayout->addWidget(view);
    frameLayout->addWidget(createViewBar(view, frame));
    frameLayout->addWidget(holder);
    dock->setWidget(frame);
    dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable |
                      (first ? QDockWidget::DockWidgetClosable : QDockWidget::NoDockWidgetFeatures));
    QDockWidget* activeDock = nullptr;  // the active view's
    for (QDockWidget* d : myViewDocks)
        if (myViewer && d->isAncestorOf(myViewer)) activeDock = d;
    if (wantedId == 0 && activeDock && !activeDock->isFloating()) {
        // New 3D view: a new tab over the active view, brought to the front.
        myViewArea->tabifyDockWidget(activeDock, dock);
        QTimer::singleShot(0, dock, [dock] { dock->raise(); });
    } else if (!myViewDocks.empty() && !myViewArea->tabifiedDockWidgets(myViewDocks.back()).isEmpty()) {
        // The last view in tabs: one more tab, brought to the front.
        myViewArea->tabifyDockWidget(myViewDocks.back(), dock);
        QTimer::singleShot(0, dock, [dock] { dock->raise(); });
    } else if (!myViewDocks.empty()) {
        myViewArea->addDockWidget(Qt::LeftDockWidgetArea, dock);
        myViewArea->splitDockWidget(myViewDocks.back(), dock, Qt::Horizontal);  // side by side
    } else {
        myViewArea->addDockWidget(Qt::LeftDockWidgetArea, dock);
    }
    if (first) {
        view->setHoverEnabled(first->hoverEnabled());
        view->setSelectionScheme(first->selectionScheme());
        view->setRotationStyle(first->rotationStyle());
        view->setLeftDragSelects(first->leftDragSelects());
        view->setRotationZoneRatio(first->rotationZoneRatio());
        view->setRotationZoneSquare(first->rotationZoneSquare());
        view->setRotationZoneShown(first->rotationZoneShown());
        view->setRotationCenterShown(first->rotationCenterShown());
        view->setCircleSelection(first->circleSelection());
        view->setPointProbe(first->pointProbe(), gSnapPixels);
        const QJsonObject camera = (myViewer ? myViewer : first)->cameraState();
        QTimer::singleShot(0, view, [view, camera] { view->setCameraState(camera); });
        // Closing it deletes it.
        dock->setAttribute(Qt::WA_DeleteOnClose);
        connect(dock, &QObject::destroyed, this, [this, dock, view, number] {
            myViewDocks.erase(std::remove(myViewDocks.begin(), myViewDocks.end(), dock), myViewDocks.end());
            myViews.erase(std::remove(myViews.begin(), myViews.end(), view), myViews.end());
            myViewBars.erase(view);
            myCameraHistory.erase(view);
            myViewBackgrounds.erase(number);
            myViewSizes.erase(number);
            for (auto it = mySyncPairs.begin(); it != mySyncPairs.end();)
                it = it->first == number || it->second == number ? mySyncPairs.erase(it) : std::next(it);
            mySyncKeys.erase(number);
            if (myViewer == view) myViewer = myViews.front();
            updateActiveFrame();
            // Its looks go with it (the drawings follow in updateVisibility).
            for (auto& [partId, drawings] : myDrawings)
                for (Drawing& d : drawings) d.views.erase(number);
            bool changed = false;
            for (const auto& up : myParts) changed = up->viewLooks.erase(number) > 0 || changed;
            for (QTreeWidgetItem* c : collectionItems()) {
                auto views = collectionViews(c);
                if (views.erase(number)) {
                    setCollectionViews(c, views);
                    changed = true;
                }
            }
            if (changed) setModified(true);
            updateVisibility();
        });
        // A new view (not one reopened with the window) is empty but for the
        // origin: its point and vectors shown, its planes hidden, as in a new
        // study; every folder shown in it (what they hold decides).
        if (wantedId <= 0) {
            QTreeWidgetItem* origin = nullptr;
            for (int i = 0; i < myTree->topLevelItemCount() && !origin; ++i)
                if (isCollection(myTree->topLevelItem(i)) && myTree->topLevelItem(i)->text(kColName) == "Origin")
                    origin = myTree->topLevelItem(i);
            for (QTreeWidgetItem* it : partItems()) {
                Part* p = partOf(it);
                bool inOrigin = false;
                for (QTreeWidgetItem* c = it->parent(); c; c = c->parent()) inOrigin = inOrigin || c == origin;
                Part::ViewLook look = p->lookIn(1);
                look.visible = inOrigin && !p->shape.IsNull() && p->shape.ShapeType() != TopAbs_FACE;
                p->viewLooks[number] = look;
            }
            for (QTreeWidgetItem* c : collectionItems()) {
                auto views = collectionViews(c);
                views[number] = true;
                setCollectionViews(c, views);
            }
        }
    }
    myViews.push_back(view);
    // The rotation mode last chosen (issue 125).
    view->setCenterMode(Viewer::CenterMode(std::clamp(openSettings()->value("view/centerMode", 0).toInt(), 0, 2)));
    myViewDocks.push_back(dock);
    if (!myViewer) myViewer = view;
    connectViewer(view);
    updateActiveFrame();
    return view;
}

// ---------------------------------------------------------------------------
// Looks per 3D view: each object has a "carrier" (its `ais`: selection and
// highlight, drawing nothing) and, per view, a drawing (a shadow Part with the
// view's look: visibility, display flags, transparency), shown in that view only.
// ---------------------------------------------------------------------------

/// Startup: the objects of the restored session are drawn once the window is shown.
void MainWindow::drawDeferred() {
    DLOG_SLOW("MainWindow::drawDeferred");
    if (!myDrawingsDeferred) return;
    myDrawingsDeferred = false;
    updateVisibility();
}

std::vector<int> MainWindow::viewIds() const {
    DLOG_SLOW("MainWindow::viewIds");
    std::vector<int> ids;
    for (const Viewer* v : myViews) ids.push_back(v->id());
    return ids;
}

int MainWindow::activeViewId() const {
    return myViewer ? myViewer->id() : 1;
}

/// A drawing takes the object's data with a look, and keeps its own presentations.
static void copyForLook(Part& shadow, const Part& part, const Part::ViewLook& look) {
    DLOG_SLOW("copyForLook");
    const Part::Presentations own = shadow.savePresentations();
    shadow = part;
    shadow.restorePresentations(own);
    shadow.dimension.Nullify();
    shadow.visible = look.visible;
    shadow.display = look.display;
    shadow.transparency = look.transparency;
    shadow.front = look.front;
    shadow.viewLooks.clear();
}

/// The drawings of an object follow where it is shown and with which look: the
/// views showing it with the same look share one drawing; a drawing is built the
/// first time it is needed, kept (not displayed) when no view uses it any more.
void MainWindow::updateDrawings(Part* p, QTreeWidgetItem* item) {
    DLOG_SLOW("MainWindow::updateDrawings");
    if (!item)
        for (QTreeWidgetItem* it : partItems())
            if (partOf(it) == p) item = it;
    if (!item || isViewAid(p->kind)) return;
    auto& drawings = myDrawings[p->id];
    for (Drawing& d : drawings) d.views.clear();
    MeshState* mesh = freshMesh(p);
    std::set<int> meshViews;  // its mesh drawn there instead
    for (Viewer* v : myViews) {
        const Part::ViewLook look = p->lookIn(v->id());
        if (p == mySketchEdited || hiddenForOp(p, v->id()) || blindForOp(p, v->id()) || !look.visible ||
            !ancestorsVisibleIn(item, v->id()))
            continue;
        if (mesh && mesh->views.count(v->id())) {
            meshViews.insert(v->id());
            continue;
        }
        const bool tinted = myTinted.count(p) && v == myViewer;
        auto found = std::find_if(drawings.begin(), drawings.end(),
                                  [&](const Drawing& d) { return d.look == look && d.tinted == tinted; });
        if (found == drawings.end()) {
            meshForDisplay(*p);  // on every core, before the presentations need it
            Drawing d;
            d.look = look;
            d.tinted = tinted;
            d.shadow = std::make_unique<Part>();
            copyForLook(*d.shadow, *p, look);
            updatePresentation(*d.shadow);
            if (tinted) tint(*d.shadow, true);
            drawings.push_back(std::move(d));
            found = std::prev(drawings.end());
        }
        found->views.insert(v->id());
    }
    if (mesh) displayMesh(p, meshViews);
    const bool interactive = isSelectableInView(p);
    for (auto it = drawings.begin(); it != drawings.end();) {
        displayDrawing(it->shadow.get(), it->views, interactive);
        if (it->tinted && it->views.empty()) {  // an operation's drawing, no longer used
            for (const Handle(AIS_Shape)& o : it->shadow->presentations())
                if (!o.IsNull()) myViewer->context()->Remove(o, Standard_False);
            it = drawings.erase(it);
        } else {
            ++it;
        }
    }
}

/// The object changed (geometry, colors, looks): its drawings follow; those no
/// view uses are dropped (built again if needed).
void MainWindow::syncShadows(Part* part) {
    DLOG_SLOW("MainWindow::syncShadows");
    // Its mesh: dropped if made for another geometry (the object drawn again), else its
    // color / placement followed.
    if (const auto m = myMeshes.find(part->id); m != myMeshes.end() && !m->second.views.empty())
        updateDrawings(part);
    const auto found = myDrawings.find(part->id);
    if (found == myDrawings.end()) return;
    if (std::any_of(found->second.begin(), found->second.end(), [](const Drawing& d) { return !d.views.empty(); }))
        meshForDisplay(*part);  // a new shape or precision: meshed on every core
    const auto& ctx = myViewer->context();
    auto& drawings = found->second;
    for (auto it = drawings.begin(); it != drawings.end();) {
        if (it->views.empty()) {
            for (const Handle(AIS_Shape)& o : it->shadow->presentations())
                if (!o.IsNull()) ctx->Remove(o, Standard_False);
            it = drawings.erase(it);
            continue;
        }
        copyForLook(*it->shadow, *part, it->look);
        updatePresentation(*it->shadow);
        if (it->tinted) tint(*it->shadow, true);
        for (const Handle(AIS_Shape)& o : it->shadow->presentations())
            if (!o.IsNull() && ctx->IsDisplayed(o)) ctx->Redisplay(o, Standard_False);
        ++it;
    }
}

void MainWindow::removeShadows(int partId) {
    DLOG_SLOW("MainWindow::removeShadows");
    dropMesh(partId);
    const auto found = myDrawings.find(partId);
    if (found == myDrawings.end()) return;
    const auto& ctx = myViewer->context();
    for (Drawing& d : found->second)
        for (const Handle(AIS_Shape)& o : d.shadow->presentations())
            if (!o.IsNull()) ctx->Remove(o, Standard_False);
    myDrawings.erase(found);
}

/// Everything drawn for an object: its carrier and its drawings.
std::vector<Handle(AIS_Shape)> MainWindow::allPresentations(Part* part) {
    std::vector<Handle(AIS_Shape)> all = part->presentations();
    if (const auto found = myDrawings.find(part->id); found != myDrawings.end())
        for (Drawing& d : found->second)
            for (const Handle(AIS_Shape)& o : d.shadow->presentations()) all.push_back(o);
    return all;
}

/// The drawing of an object in one view (the former display logic, on the
/// shadow): faces shaded, edges / wireframe, overlays, in that view only, never
/// selectable.
void MainWindow::displayDrawing(Part* p, const std::set<int>& views, bool interactive) {
    DLOG_SLOW("MainWindow::displayDrawing");
    const auto& ctx = myViewer->context();
    const bool shown = !views.empty();
    // What is drawn only because sub-shapes can be selected (vertices, edges) is
    // drawn in the active view only: selection happens there; a huge shape in
    // another view costs nothing when a selection mode changes.
    const int active = myViewer ? myViewer->id() : 1;
    const std::set<int> activeOnly = views.count(active) ? std::set<int>{active} : std::set<int>{};
    auto show = [&](const Handle(AIS_Shape)& o, int mode, bool on, bool forSelection = false) {
        if (o.IsNull()) return;
        const std::set<int>& in = forSelection ? activeOnly : views;
        if (on && !in.empty()) {
            if (!ctx->IsDisplayed(o)) ctx->Display(o, mode, -1, Standard_False);
            else if (o->DisplayMode() != mode) ctx->SetDisplayMode(o, mode, Standard_False);
            for (Viewer* v : myViews) ctx->SetViewAffinity(o, v->view(), in.count(v->id()) > 0);
        } else if (ctx->IsDisplayed(o)) {
            ctx->Erase(o, Standard_False);
        }
    };
    const bool edgesSelectable = interactive && mySubShapeTypes.count(TopAbs_EDGE) > 0;
    const bool verticesSelectable = interactive && mySubShapeTypes.count(TopAbs_VERTEX) > 0;
    const bool hasFaces = TopExp_Explorer(p->shape, TopAbs_FACE).More();
    const bool onlyPoints = !TopExp_Explorer(p->shape, TopAbs_EDGE).More();
    const bool faces = hasFaces && (p->display & kShowFaces);
    const bool edges = p->display & kShowEdges;
    const int mode = onlyPoints ? (p->display ? AIS_WireFrame : PartPresentation::kEmptyMode)
                     : faces    ? AIS_Shaded
                     : edges || edgesSelectable ? AIS_WireFrame
                                                : PartPresentation::kEmptyMode;
    // A wireframe drawn only for edge selection (no edges shown, no faces): active view only.
    show(p->ais, mode, shown, mode == AIS_WireFrame && !onlyPoints && !faces && !edges);
    const bool overEdges = mode != AIS_WireFrame && TopoDS_Iterator(p->edges->Shape()).More();
    show(p->edges, AIS_WireFrame, shown && overEdges);
    // Vertices: all of them (points shown, or selectable), or those of faces showing points.
    const TopoDS_Shape vertexShape =
        (p->display & kShowPoints) || verticesSelectable ? p->allVertices : p->someVertices;
    if (!vertexShape.IsNull() && !p->vertices->Shape().IsSame(vertexShape)) {
        p->vertices->SetShape(vertexShape);
        p->vertices->SetToUpdate();  // erased, it keeps its old presentation: computed again when shown
        if (ctx->IsDisplayed(p->vertices)) ctx->Redisplay(p->vertices, Standard_False);
    }
    const bool pointsShown = p->display & kShowPoints;
    for (const Handle(AIS_Shape)& marks : {p->junctions, p->wireEnds})
        show(marks, AIS_WireFrame,
             shown && (pointsShown || verticesSelectable) && (p->display & kShowConnections) &&
                 TopoDS_Iterator(marks->Shape()).More(),
             !pointsShown);
    show(p->orientation, AIS_WireFrame,
         shown && (p->display & kShowOrientation) && !p->orientation->Shape().IsNull() &&
             TopoDS_Iterator(p->orientation->Shape()).More());
    show(p->subEdges, AIS_WireFrame,
         shown && mode != AIS_WireFrame && edgesSelectable && TopoDS_Iterator(p->subEdges->Shape()).More(), true);
    show(p->subShaded, AIS_Shaded, shown && !faces && TopoDS_Iterator(p->subShaded->Shape()).More());
    const Graphic3d_ZLayerId layer = p->front ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Default;
    for (const Handle(AIS_Shape)& o : p->presentations())
        if (!o.IsNull() && ctx->IsDisplayed(o) && o->ZLayer() != layer) ctx->SetZLayer(o, layer);
    show(p->vertices, AIS_WireFrame,
         shown && !onlyPoints && (pointsShown || verticesSelectable || TopoDS_Iterator(p->someVertices).More()),
         !pointsShown && verticesSelectable);
}

void MainWindow::connectViewer(Viewer* view) {
    // The point probe: how each object looks in that view (faces shown, opaque, in front).
    view->setProbeLook([this](const Handle(AIS_InteractiveObject)& obj, int viewId) {
        QTreeWidgetItem* it = itemOf(obj);
        const Part* p = it ? partOf(it) : nullptr;
        if (!p) return Viewer::kLookFaces | Viewer::kLookOpaque;
        const Part::ViewLook look = p->lookIn(viewId);
        int flags = 0;
        if (look.display & kShowFaces) flags |= Viewer::kLookFaces;
        if (look.transparency <= 0) flags |= Viewer::kLookOpaque;
        if (look.front) flags |= Viewer::kLookFront;
        return flags;
    });
    DLOG_SLOW("MainWindow::connectViewer");
    // Fit all: the objects shown in that view and active (selectable), the
    // preview, the sketch being drawn; none of them: everything shown.
    view->setFitAllBox([this, view] {
        Bnd_Box box;
        for (QTreeWidgetItem* it : partItems()) {
            const Part* p = partOf(it);
            if (!p || p->shape.IsNull() || p == mySketchEdited) continue;
            if (!p->lookIn(view->id()).visible || !ancestorsVisibleIn(it, view->id())) continue;
            if (!p->selectable || !ancestorsSelectable(it)) continue;
            BRepBndLib::Add(p->shape, box);
        }
        if (myOpResult && !myOpResult->shape.IsNull()) BRepBndLib::Add(myOpResult->shape, box);
        if (mySketching) {
            const TopoDS_Shape drawn = sketch::build(mySketch, nullptr);
            if (!drawn.IsNull()) BRepBndLib::Add(drawn, box);
        }
        if (box.IsVoid())  // nothing active: what is shown (a new study: the Origin)
            for (QTreeWidgetItem* it : partItems()) {
                const Part* p = partOf(it);
                if (p && !p->shape.IsNull() && !isViewAid(p->kind) && p->lookIn(view->id()).visible &&
                    ancestorsVisibleIn(it, view->id()))
                    BRepBndLib::Add(p->shape, box);
            }
        return box;
    });
    connect(view, &Viewer::selectionChanged, this, &MainWindow::onViewerSelectionChanged);
    connect(view, &Viewer::labelMoved, this, &MainWindow::moveMeasureLabel);
    connect(view, &Viewer::contextMenuRequested, this, &MainWindow::showContextMenu);
    connect(view, &Viewer::pathClicked, this, &MainWindow::selectShortestPath);
    connect(view, &Viewer::sketchMoved, this, &MainWindow::sketchMoved);
    connect(view, &Viewer::sketchClicked, this, &MainWindow::sketchClicked);
    connect(view, &Viewer::sketchRightClicked, this, &MainWindow::sketchEscape);
    // A right click during an operation cancels it, like Esc (no context menu then).
    // During an operation a right click does nothing (no context menu; it never ends
    // the operation: Cancel / Esc do).
    view->setRightClickHandler([this] { return myPanel != nullptr; });
    connect(view, &Viewer::sketchReleased, this, &MainWindow::sketchReleased);
    connect(view, &Viewer::sketchDoubleClicked, this, &MainWindow::sketchDoubleClicked);
    connect(view, &Viewer::sketchRegion, this, &MainWindow::sketchRegion);
    // New point, live: the point under the cursor fills X, Y, Z; a click fixes it.
    auto fill = [this](const gp_Pnt& point) {
        myProbeFilling = true;
        myOpPanel->setNumber("x", point.X());
        myOpPanel->setNumber("y", point.Y());
        myOpPanel->setNumber("z", point.Z());
        myProbeFilling = false;
        updateOp();
    };
    auto snapOf = [this, view] {  // the face / edge / vertex the point comes from
        const QJsonObject ref = snapRef(view);
        mySnapRefs = ref.isEmpty() ? QJsonArray() : QJsonArray{ref};
    };
    connect(view, &Viewer::pointProbed, this, [this, fill, snapOf](bool found, const gp_Pnt& point) {
        if (myOp != Op::Point || !myOpPanel || !myPointLive) return;
        if (!found) return;  // in the void: nothing changes
        if (point.IsEqual(myProbePoint, 0) && myProbeFound) return;
        snapOf();
        myProbeFound = true;
        myProbePoint = point;
        dlog::write("probe", QString("under the cursor: %1, %2, %3").arg(point.X()).arg(point.Y()).arg(point.Z()));
        fill(point);
    });
    connect(view, &Viewer::pointClicked, this, [this, fill, snapOf](bool found, const gp_Pnt& point) {
        if (myOp != Op::Point || !myOpPanel || !myPointLive || !found) return;  // a click in the void: still live
        snapOf();
        myPointLive = false;  // fixed: the values can still be edited
        for (Viewer* v : myViews) v->setPointProbe(false);
        myProbePoint = point;
        fill(point);
    });
    // Points made on the fly: the point under the cursor previewed (and the side from the field's last point).
    connect(view, &Viewer::pointProbed, this, [this](bool found, const gp_Pnt& point) {
        if (myPointPick && myOpPanel && found) showPickPreview(point);
    });
    // Points made on the fly in an operation's field (issues 226, 227): a click makes a ghost point there.
    connect(view, &Viewer::pointClicked, this, [this](bool found, const gp_Pnt& point) {
        if (!myPointPick || !myOpPanel || !found) return;
        Part* ghost = createGhostPoint(point);
        if (!ghost || !myOpPanel->fillActive({{ghost->shape, ghost->name}})) return;
        updateOp();
        updateInputMarker();
        if (myOpPanel->expectedInput() != TopAbs_VERTEX) setPointPick(false);  // (the field filled: no more points)
        else showPickPreview(point);  // (the next side starts there)
    });
    connect(view, &Viewer::message, this, [this](const QString& text, bool error) {
        if (error) showError(text);
        else statusBar()->showMessage(text, 3000);
    });
    connect(view, &Viewer::rotationCenterChanged, this, [this] { updateCenterActions(); });
    // A click in the void closes the look operations (color, transparency, precision) like Esc.
    connect(view, &Viewer::voidClicked, this, [this] {
        if (!myPanel || myAgentStart || (myOp != Op::ChangeColor && myOp != Op::Transparency && myOp != Op::Deflection)) return;
        QTimer::singleShot(0, this, [this] {
            if (!myPanel || !(myOp == Op::ChangeColor || myOp == Op::Transparency || myOp == Op::Deflection)) return;
            finishOperation(false);
            // ...and the selection emptied, like a click in the void out of an operation (issue 242).
            myViewer->context()->ClearSelected(Standard_True);
            onViewerSelectionChanged();
            myTree->clearSelection();
        });
    });
    connect(view, &Viewer::circleSelectionChanged, this, [this](bool on) {
        if (myCircleAct && myCircleAct->isChecked() != on) myCircleAct->setChecked(on);
        scheduleKeyHints();
    });
    connect(view, &Viewer::polygonSelection, this, [this](bool on) {
        myPolygonSelecting = on;
        updateKeyHints();
    });
}

/// With several 3D views, the active one is framed in blue (the frame of the
/// others: the window's background).
void MainWindow::updateActiveFrame() {
    DLOG_SLOW("MainWindow::updateActiveFrame");
    for (Viewer* v : myViews) {
        QWidget* border = v->parentWidget();
        QWidget* frame = border && border->parentWidget() ? border->parentWidget()->parentWidget() : nullptr;
        if (!frame) continue;
        // A style sheet on the frame only (a palette would reach its children:
        // the separators of the view's bar turned blue). The holder has its own
        // background: the empty space around a view of its own size stays gray.
        frame->setStyleSheet(myViews.size() > 1 && v == myViewer ? "QWidget#viewFrame { background-color: #2F6FE0; }"
                                                                  : QString());
    }
}

void MainWindow::updateCenterActions() {
    DLOG_SLOW("MainWindow::updateCenterActions");
    for (auto& [view, bar] : myViewBars) {
        bar.pickCenter->setChecked(view->isPickingRotationCenter());  // pressed until the click
        bar.resetCenter->setEnabled(view->hasUserRotationCenter());
        for (size_t i = 0; i < bar.modes.size(); ++i) bar.modes[i]->setChecked(int(view->centerMode()) == int(i));
    }
    if (!myPickCenterAct) return;
    myPickCenterAct->setChecked(myViewer->isPickingRotationCenter());
    myResetCenterAct->setEnabled(myViewer->hasUserRotationCenter());
    for (size_t i = 0; i < myCenterModeActs.size(); ++i) myCenterModeActs[i]->setChecked(int(myViewer->centerMode()) == int(i));
}

/// The bar of buttons of a 3D view: what acts on that view's camera (fit,
/// standard views, rotation center, synchronization). Each button first makes
/// the view active.
QToolBar* MainWindow::createViewBar(Viewer* view, QWidget* parent) {
    DLOG_SLOW("MainWindow::createViewBar");
    auto* bar = new QToolBar(parent);
    bar->setObjectName("viewBar");
    bar->setIconSize(QSize(myIconSize, myIconSize));
    bar->setAutoFillBackground(true);
    bar->setMovable(false);
    auto add = [this, bar, view](const QIcon& icon, const QString& text, std::function<void()> f) {
        QAction* a = bar->addAction(icon, text);
        connect(a, &QAction::triggered, this, [this, view, f] {
            setActiveView(view);
            f();
        });
        return a;
    };
    // Previous / next camera of this view (issue 186): the last ones it stayed at.
    {
        CameraHistory& h = myCameraHistory[view];
        h.back = add(icons::cameraStep(false), "Previous camera", [this, view] { stepCamera(view, -1); });
        h.next = add(icons::cameraStep(true), "Next camera", [this, view] { stepCamera(view, 1); });
        h.back->setEnabled(false);
        h.next->setEnabled(false);
        if (!myCameraHistoryTimer) {
            myCameraHistoryTimer = new QTimer(this);
            myCameraHistoryTimer->setInterval(50);
            connect(myCameraHistoryTimer, &QTimer::timeout, this, &MainWindow::recordCameras);
            myCameraHistoryTimer->start();
        }
        bar->addSeparator();
    }
    // Fits and standard views: a smooth move (the turns by 90°: at once).
    add(icons::fitAll(), "Fit all", [view] { view->smoothly([view] { view->fitAll(); }); });
    add(icons::fitSelected(), "Fit selected", [this, view] { view->smoothly([this] { fitSelection(); }); });
    bar->addSeparator();
    // Iso, top, front, right only (issue 206): with Ctrl, the opposite view (opposite iso, bottom, back, left).
    for (const auto& v : kStandardViews)
        if (!v.ctrl) {
            const V3d_TypeOfOrientation o = v.orientation;
            V3d_TypeOfOrientation opposite = o;
            for (const auto& w : kStandardViews)
                if (w.ctrl && w.key == v.key) opposite = w.orientation;
            add(icons::view(o), QString(v.label) + " view", [view, o, opposite] {
                const V3d_TypeOfOrientation to = QGuiApplication::keyboardModifiers() & Qt::ControlModifier ? opposite : o;
                view->smoothly([view, to] { view->setStandardView(to); });
            });
        }
    add(icons::turnView(false), "Turn 90° counterclockwise", [view] { view->turnView(false); });
    add(icons::turnView(true), "Turn 90° clockwise", [view] { view->turnView(true); });
    add(icons::zVertical(), "Z vertical", [view] { view->makeZVertical(); });
    {  // down while faces are clicked in the view (nothing selected when pressed)
        QAction* a = add(icons::lookAt(), "Look at face", [this, view] { lookAtSelectedFace(view); });
        a->setCheckable(true);
        myLookAtActs[view] = a;
    }
    bar->addSeparator();
    // A new 3D view (issue 195), like View > New 3D view.
    add(icons::newView(), "New 3D view", [this] { setActiveView(addView()); });
    add(icons::saveView(), "Save image of the view", [this, view] { saveViewImage(view); });
    {  // antialiasing of this view (its default: Preferences)
        QAction* aa = bar->addAction(icons::antialiasing(), "Antialiasing");
        aa->setCheckable(true);
        const bool on = openSettings()->value("view/antialiasing", false).toBool();
        aa->setChecked(on);
        view->setAntialiasing(on);
        connect(aa, &QAction::toggled, this, [this, view](bool checked) {
            setActiveView(view);
            view->setAntialiasing(checked);
            openSettings()->setValue("view/antialiasing", checked);  // the default from now on (issue 125)
            setModified(true);                                       // saved in the study, view by view
        });
        aa->setObjectName("antialiasing");
    }
    bar->addSeparator();
    ViewBar vb;
    {
        using CM = Viewer::CenterMode;
        const std::tuple<CM, int, const char*> modes[] = {{CM::Auto, 0, "Automatic rotation center"},
                                                          {CM::Cursor, 1, "Rotate around the cursor"},
                                                          {CM::ViewCenter, 2, "Rotate around the view's center"}};
        for (const auto& [mode, icon, label] : modes) {
            const CM m = mode;
            QAction* a = add(icons::rotationMode(icon), label, [this, view, m] {
                view->setCenterMode(m);
                openSettings()->setValue("view/centerMode", int(m));  // the default from now on (issue 125)
                setModified(true);                                    // saved in the study, view by view
                updateCenterActions();
            });
            a->setCheckable(true);
            vb.modes.push_back(a);
        }
    }
    vb.pickCenter = add(icons::rotationCenter(false), "Set rotation center", [view] { view->startPickingRotationCenter(); });
    vb.pickCenter->setCheckable(true);
    connect(vb.pickCenter, &QAction::triggered, vb.pickCenter, [a = vb.pickCenter] { a->setChecked(true); });  // pressed while picking
    vb.resetCenter = add(icons::rotationCenter(true), "Reset rotation center", [view] { view->resetRotationCenter(); });
    vb.resetCenter->setEnabled(false);
    bar->addSeparator();
    // Synchronize: the other views, checked = moved together with this one.
    auto* sync = new QToolButton(bar);
    sync->setIcon(icons::synchronize());
    sync->setToolTip("Synchronize");
    sync->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(sync);
    sync->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu, view] {
        menu->clear();
        for (Viewer* other : myViews) {
            if (other == view) continue;
            QString title = QString("3D view %1").arg(other->id());
            for (QDockWidget* d : myViewDocks)
                if (d->isAncestorOf(other)) title = d->windowTitle();  // its own name (issue 172)
            QAction* a = menu->addAction(title);
            a->setCheckable(true);
            const int one = view->id(), two = other->id();
            a->setChecked(mySyncPairs.count({std::min(one, two), std::max(one, two)}) > 0);
            connect(a, &QAction::toggled, this, [this, one, two](bool on) { setViewsSynchronized(one, two, on); });
        }
        if (menu->isEmpty()) menu->addAction("No other 3D view")->setEnabled(false);
    });
    bar->addWidget(sync);
    myViewBars[view] = vb;
    QTimer::singleShot(0, this, &MainWindow::updateCenterActions);  // its rotation mode pressed (the menu's too)
    return bar;
}

/// Each view's camera history (issue 186): a camera remembered as soon as it stops moving (the button released after
/// a rotation or a pan, the end of a smooth move to a standard view...), the wheel's zoom 0.2 s after its last notch;
/// the last 100 before it too.
void MainWindow::recordCameras() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool held = QGuiApplication::mouseButtons() != Qt::NoButton || now - myLastWheelMs < 200;
    for (auto& [view, h] : myCameraHistory) {
        const auto key = view->cameraKey();
        if (key != h.seen) {
            h.seen = key;
            h.changedAt = now;
            h.pending = true;
            continue;
        }
        if (!h.pending || held || view->animating() || now - h.changedAt < 40) continue;  // (still since the last look: stopped)
        h.pending = false;
        if (h.index >= 0 && h.keys[size_t(h.index)] == key) continue;
        h.states.resize(size_t(h.index + 1));  // the ones after it (gone back to): forgotten
        h.keys.resize(size_t(h.index + 1));
        h.states.push_back(view->cameraState());
        h.keys.push_back(key);
        while (h.states.size() > 101) {  // this one and the 100 before
            h.states.erase(h.states.begin());
            h.keys.erase(h.keys.begin());
        }
        h.index = int(h.states.size()) - 1;
        h.back->setEnabled(h.index > 0);
        h.next->setEnabled(false);
    }
}

void MainWindow::stepCamera(Viewer* view, int step) {
    auto it = myCameraHistory.find(view);
    if (it == myCameraHistory.end()) return;
    CameraHistory& h = it->second;
    if (h.pending) recordCameras();  // (moved, not a second ago: that camera is the last one)
    const int to = h.index + step;
    if (to < 0 || to >= int(h.states.size())) return;
    h.index = to;
    h.seen = view->setCameraState(h.states[size_t(to)], true);  // (the camera reached at the end of the move)
    h.keys[size_t(to)] = h.seen;
    h.pending = false;
    h.back->setEnabled(to > 0);
    h.next->setEnabled(to + 1 < int(h.states.size()));
}

/// Views `one` and `two` move together (on: `two` takes `one`'s camera now).
void MainWindow::setViewsSynchronized(int one, int two, bool on) {
    DLOG_SLOW("MainWindow::setViewsSynchronized");
    const std::pair<int, int> pair{std::min(one, two), std::max(one, two)};
    if (on) {
        mySyncPairs.insert(pair);
        Viewer *from = nullptr, *to = nullptr;
        for (Viewer* v : myViews) {
            if (v->id() == one) from = v;
            if (v->id() == two) to = v;
        }
        if (from && to) to->copyCameraFrom(*from);
    } else {
        mySyncPairs.erase(pair);
    }
    mySyncKeys.clear();
    if (!mySyncTimer) {
        mySyncTimer = new QTimer(this);
        mySyncTimer->setInterval(15);
        connect(mySyncTimer, &QTimer::timeout, this, &MainWindow::syncViews);
    }
    if (mySyncPairs.empty()) mySyncTimer->stop();
    else mySyncTimer->start();
}

/// Synchronized views: the one whose camera moved (the active one first) gives
/// its camera to the others of its group (views linked directly or through others).
void MainWindow::syncViews() {
    DLOG_SLOW("MainWindow::syncViews");
    std::map<int, Viewer*> byId;
    for (Viewer* v : myViews) byId[v->id()] = v;
    std::map<int, int> group;  // view number -> group (union of the pairs)
    std::function<int(int)> root = [&](int id) {
        auto it = group.find(id);
        if (it == group.end() || it->second == id) return id;
        return it->second = root(it->second);
    };
    for (const auto& [a, b] : mySyncPairs) {
        if (!byId.count(a) || !byId.count(b)) continue;
        group.emplace(a, a);
        group.emplace(b, b);
        group[root(a)] = root(b);
    }
    std::map<int, std::vector<Viewer*>> groups;
    for (const auto& [id, unused] : group) groups[root(id)].push_back(byId[id]);
    for (auto& [unused, views] : groups) {
        std::stable_sort(views.begin(), views.end(), [this](Viewer* a, Viewer* b) { return a == myViewer && b != myViewer; });
        Viewer* leader = nullptr;
        for (Viewer* v : views) {
            auto it = mySyncKeys.find(v->id());
            if (it == mySyncKeys.end() || it->second != v->cameraKey()) {
                leader = v;
                break;
            }
        }
        if (leader)
            for (Viewer* v : views)
                if (v != leader) v->copyCameraFrom(*leader);
        for (Viewer* v : views) mySyncKeys[v->id()] = v->cameraKey();
    }
}

void MainWindow::setActiveView(Viewer* view) {
    DLOG_SLOW("MainWindow::setActiveView");
    if (view == myViewer || std::find(myViews.begin(), myViews.end(), view) == myViews.end()) return;
    myViewer = view;
    scheduleStatusCounts();
    updateCenterActions();
    updateActiveFrame();
    updateVisibility();      // the eyes show the active view
    updateDisplayActions();  // so do the display buttons
    updateOrientationSelected();
    syncCarrierConnections();
    // The selection highlight follows the carriers into the new active view.
    myViewer->context()->UnhilightSelected(Standard_False);
    myViewer->context()->HilightSelected(Standard_True);
    operationFollowsActiveView();
}

void MainWindow::onViewerSelectionChanged() {
    DLOG_SLOW("MainWindow::onViewerSelectionChanged");
    if (mySyncing) return;
    mySyncing = true;
    const auto& ctx = myViewer->context();
    // Collect first: changing the tree selection triggers code that iterates over
    // the 3D selection too, and the context has a single selection iterator.
    std::vector<QTreeWidgetItem*> items;
    for (ctx->InitSelected(); ctx->MoreSelected(); ctx->NextSelected()) {
        if (ctx->SelectedOwner()->ComesFromDecomposition()) continue;  // sub-shape
        if (QTreeWidgetItem* it = itemOf(ctx->SelectedInteractive())) items.push_back(it);
    }
    if (myViewer->lastClickScheme() == AIS_SelectionScheme_Replace) {
        myKeptSubShapes.clear();  // a new selection
    } else {
        // Adding / removing / toggling (Shift) in the view: what it does not
        // show stays selected (hidden sub-shapes, collections, hidden objects).
        for (QTreeWidgetItem* it : myTree->selectedItems()) {
            const Part* p = partOf(it);
            if (!p || !ctx->IsDisplayed(p->ais))
                if (std::find(items.begin(), items.end(), it) == items.end()) items.push_back(it);
        }
    }
    {
        QStringList objects, subs;
        for (QTreeWidgetItem* it : items) objects << it->text(kColName);
        mySyncing = false;
        for (const SubShape& s : selectedSubShapes()) subs << s.name;
        mySyncing = true;
        dlog::write("selection", QString("view: scheme %1, objects [%2], sub-shapes [%3], kept hidden %4")
                                     .arg(int(myViewer->lastClickScheme()))
                                     .arg(objects.join(", "), subs.join(", "))
                                     .arg(myKeptSubShapes.size()));
    }
    QTreeWidgetItem* first = items.empty() ? nullptr : items.front();
    {
        QSignalBlocker block(myTree);
        myTree->clearSelection();
        for (QTreeWidgetItem* it : items) it->setSelected(true);
    }
    if (first) {
        myTree->setCurrentItem(first, kColName, QItemSelectionModel::NoUpdate);
        myTree->scrollToItem(first);
    }
    mySyncing = false;
    refreshProperties();
    updateOwnerHighlight();
    onUserSelectionChanged();
    noteChange();  // an undo step (the study is not modified)
}

// ---------------------------------------------------------------------------
// Properties
// ---------------------------------------------------------------------------

/// The side panel shows only operations: nothing for a mere selection (names
/// are in the tree; colors and display modes: context menus and operations;
/// a primitive, once created, is a plain shape for the user).
/// Info panel: what the selection holds (objects, and sub-shapes of each type,
/// each counted once). Only while the panel can be seen.
void MainWindow::updateInfo() {
    DLOG_SLOW("MainWindow::updateInfo");
    if (!myInfoDock || !myInfoDock->isVisible() || myInfoDock->visibleRegion().isEmpty()) return;
    // The objects selected themselves: a selected folder says nothing about its content (issue 193).
    const auto parts = selectedParts();
    TopoDS_Compound all;
    BRep_Builder builder;
    builder.MakeCompound(all);
    for (const Part* p : parts)
        if (!p->shape.IsNull()) builder.Add(all, p->shape);
    for (const SubShape& s : selectedSubShapes()) builder.Add(all, s.shape);
    const bool any = !parts.empty() || TopoDS_Iterator(all).More();
    const TopAbs_ShapeEnum types[] = {TopAbs_COMPOUND, TopAbs_COMPSOLID, TopAbs_SHELL, TopAbs_WIRE,
                                      TopAbs_SOLID, TopAbs_FACE, TopAbs_EDGE, TopAbs_VERTEX};
    myInfoValues[0]->setText(any ? QString::number(parts.size()) : QString());
    for (int i = 0; i < 8; ++i) {
        TopTools_IndexedMapOfShape map;
        if (any) TopExp::MapShapes(all, types[i], map);
        int n = map.Extent();
        if (types[i] == TopAbs_COMPOUND && n > 0) --n;  // not the one made here
        myInfoValues[i + 1]->setText(any ? QString::number(n) : QString());
    }
    // Points (objects or vertices) and vectors: coordinates; at most 20 lines.
    auto num = [](double v) {
        if (std::abs(v) < 1e-12) v = 0;
        return QString::number(v, 'g', 10);
    };
    auto xyz = [&](const gp_XYZ& c) { return QString("%1, %2, %3").arg(num(c.X()), num(c.Y()), num(c.Z())); };
    // A vector's components one per line ("X 1", "Y 0"...; `prefix`: "D" for DX, DY, DZ).
    auto lines3 = [&](const gp_XYZ& c, const QString& prefix) {
        return QString("<span class='g'>%1X</span> %2<br><span class='g'>%1Y</span> %3<br><span class='g'>%1Z</span> %4")
            .arg(prefix, num(c.X()), num(c.Y()), num(c.Z()));
    };
    // The details in sections (issue 142): a title, then rows "name | value" (at most 20 per section).
    struct Section {
        QString title;
        std::vector<std::pair<QString, QString>> rows;
    };
    std::vector<std::pair<QString, gp_XYZ>> pointList;  // the points selected: name, coordinates
    Section measures{"Measures", {}}, points{"Points", {}}, vectors{"Vectors", {}}, meshes{"Meshes", {}},
        files{"Imported from", {}};
    // Volume of the solids, area of the faces, length of the edges (each counted once; issue 127), only when asked
    // (issue 192: the link computes them for this selection), each with a copy button (issue 189).
    static const QString copyIcon = icons::copyImageHtml();
    // The copy button before the value, as in the Journal (issue 219).
    auto copyable = [](const QString& value) {
        return QString("<a href='copy:%1'>%2</a> %3").arg(QString(value).toHtmlEscaped(), copyIcon, value.toHtmlEscaped());
    };
    // Computed once per selection and geometry (issue 219): kept while they stay the same; otherwise Compute again.
    const QString selectionKey = any ? infoSelectionKey() : QString();
    const bool measured = any && myInfoMeasureKey == selectionKey;
    if (any && !measured) measures.rows.emplace_back("<a href='measure'>Compute</a>", "<span class='g'>volume, area, length</span>");
    if (measured && myInfoMeasureRowsKey == selectionKey) {
        measures.rows = myInfoMeasureRows;
    } else if (measured) {
        auto total = [&](TopAbs_ShapeEnum type, const QString& label, auto measure) {
            TopTools_IndexedMapOfShape map;
            TopExp::MapShapes(all, type, map);
            if (map.IsEmpty()) return;
            double sum = 0;
            for (int i = 1; i <= map.Extent(); ++i) {
                GProp_GProps props;
                measure(map(i), props);
                sum += std::abs(props.Mass());
            }
            measures.rows.emplace_back(label, copyable(num(sum)));
        };
        total(TopAbs_SOLID, "Volume", [](const TopoDS_Shape& s, GProp_GProps& g) { BRepGProp::VolumeProperties(s, g); });
        total(TopAbs_FACE, "Area", [](const TopoDS_Shape& s, GProp_GProps& g) { BRepGProp::SurfaceProperties(s, g); });
        total(TopAbs_EDGE, "Length", [](const TopoDS_Shape& s, GProp_GProps& g) { BRepGProp::LinearProperties(s, g); });
        myInfoMeasureRows = measures.rows;
        myInfoMeasureRowsKey = selectionKey;
    }
    // Measures (distance, angle, radius): their value at once, nothing to compute (issue 223).
    for (const Part* p : parts) {
        double value = 0;
        if (p->kind != PrimKind::Measure || !measureOf(*p, value)) continue;
        const QString unit = p->measureType == Part::MeasureType::Angle ? QString::fromUtf8("°") : QString();
        measures.rows.emplace_back(p->name.toHtmlEscaped(), copyable(num(value)) + unit);
    }
    for (const Part* p : parts) {
        if (p->shape.IsNull()) continue;
        if (p->kind == PrimKind::Vector) {
            TopoDS_Vertex a, b;
            TopExp::Vertices(TopoDS::Edge(TopExp_Explorer(p->shape, TopAbs_EDGE).Current()), a, b, Standard_True);
            if (a.IsNull() || b.IsNull()) continue;
            const gp_XYZ d = BRep_Tool::Pnt(b).XYZ() - BRep_Tool::Pnt(a).XYZ();
            vectors.rows.emplace_back(p->name.toHtmlEscaped(),
                                      lines3(d, "D") + "<br><span class='g'>from</span><br>" +
                                          lines3(BRep_Tool::Pnt(a).XYZ(), "") +
                                          QString("<br><span class='g'>length</span> %1").arg(num(d.Modulus())));
        } else if (p->shape.ShapeType() == TopAbs_VERTEX) {
            pointList.emplace_back(p->name, BRep_Tool::Pnt(TopoDS::Vertex(p->shape)).XYZ());
        }
        // Imported: the file it came from ("Path", once each, copyable; issue 219).
        if (!p->sourceFile.isEmpty() &&
            std::none_of(files.rows.begin(), files.rows.end(), [&](const auto& r) { return r.second == copyable(p->sourceFile); }))
            files.rows.emplace_back("Path", copyable(p->sourceFile));
        // Its mesh (Mesh menu): size, the largest deviation from the faces, faces without triangles.
        if (MeshState* m = freshMesh(const_cast<Part*>(p))) {
            QString value = QString("%1 nodes, %2 triangles").arg(m->mesh->nodes).arg(m->mesh->triangles);
            if (m->mesh->triangles > 0) value += QString("<br><span class='g'>deviation</span> %1").arg(num(m->mesh->maxDeviation));
            if (m->mesh->failedFaces > 0)
                value += QString("<br><span style='color:#c00000'>%1 / %2 faces not meshed</span>")
                             .arg(m->mesh->failedFaces).arg(m->mesh->faceCount);
            meshes.rows.emplace_back(p->name.toHtmlEscaped(), value);
        }
    }
    for (const SubShape& s : selectedSubShapes())
        if (s.shape.ShapeType() == TopAbs_VERTEX)
            pointList.emplace_back(s.name, BRep_Tool::Pnt(TopoDS::Vertex(s.shape)).XYZ());
    // Points: X, Y, Z each with its copy button; several points: each one's name first.
    for (const auto& [name, at] : pointList) {
        if (pointList.size() > 1) points.rows.emplace_back(name.toHtmlEscaped(), QString());
        points.rows.emplace_back("X", copyable(num(at.X())));
        points.rows.emplace_back("Y", copyable(num(at.Y())));
        points.rows.emplace_back("Z", copyable(num(at.Z())));
    }
    // A selected folder: only the file it was imported from (all its objects come from that one file).
    for (QTreeWidgetItem* folder : selectedFolders()) {
        if (isLabel(folder)) continue;
        QSet<QString> sources;
        walk(folder, [&](QTreeWidgetItem* it) {
            if (const Part* p = partOf(it)) sources.insert(p->sourceFile);
        });
        if (sources.size() == 1 && !sources.begin()->isEmpty() &&
            std::none_of(files.rows.begin(), files.rows.end(), [&](const auto& r) { return r.second == copyable(*sources.begin()); }))
            files.rows.emplace_back("Path", copyable(*sources.begin()));
    }
    QString html = "<style>td.k{color:#2f5f9e; font-weight:bold; padding-right:8px; vertical-align:top} "
                   "td.t{font-weight:bold; padding-top:6px} span.g{color:#808080}</style><table cellspacing='0' cellpadding='1'>";
    bool anyRow = false;
    for (const Section* section : {&measures, &points, &vectors, &meshes, &files}) {
        if (section->rows.empty()) continue;
        anyRow = true;
        html += QString("<tr><td class='t' colspan='2'>%1</td></tr>").arg(section->title);
        const size_t shown = std::min<size_t>(section->rows.size(), 20);
        for (size_t i = 0; i < shown; ++i)
            html += QString("<tr><td class='k'>%1</td><td>%2</td></tr>").arg(section->rows[i].first, section->rows[i].second);
        if (section->rows.size() > shown)
            html += QString("<tr><td colspan='2'><span class='g'>(%1 more)</span></td></tr>").arg(section->rows.size() - shown);
    }
    html += "</table>";
    myInfoDetails->setText(anyRow ? html : QString());
}

/// What Info's measures were computed for (issue 192): the selected objects and sub-shapes.
QString MainWindow::infoSelectionKey() {
    QStringList key;
    for (const Part* p : selectedParts()) key << QString("%1:%2").arg(p->id).arg(p->geomKey);
    for (const SubShape& s : selectedSubShapes()) key << s.name;
    return key.join("|");
}

void MainWindow::scheduleKeyHints() {
    if (myKeyHintsQueued) return;
    myKeyHintsQueued = true;
    QTimer::singleShot(0, this, [this] {
        myKeyHintsQueued = false;
        updateKeyHints();
    });
}

/// The keys and modifiers that do something now and that nothing on screen shows:
/// as few words as possible.
void MainWindow::updateKeyHints() {
    if (!myKeyHints) return;
    QStringList h;
    if (myAgentWorking) {  // the keys wait
        myKeyHints->clear();
        return;
    }
    using T = SketchTool;
    const int tab = myOpPanel ? myOpPanel->currentTab() : -1;
    const bool left = !myViewer || myViewer->leftDragSelects();  // left drag selects (else right drag)
    if (myPolygonSelecting) {
        h << (mySketching ? "Right click: vertex" : "Click: vertex") << (mySketching ? "Release: close" : "Release right: close");
    } else if (mySketching) {
        if (mySketchTool >= T::Point && mySketchTool <= T::Bezier) h << "Ctrl: point" << "Shift: curve";
        if (mySketchTool == T::Bezier) h << "Drag: smooth node";
        if (mySketchTool == T::Spline || mySketchTool == T::BSpline || mySketchTool == T::Bezier) h << "Return: end";
        if (mySketchTool == T::None) h << "Shift: add" << "Double click a spline: a point";
        if (mySketchTool == T::None &&
            std::any_of(mySketchSelection.begin(), mySketchSelection.end(), [this](const sketch::Ref& r) {
                return r.element >= 0 && r.part != sketch::Ref::Part::Curve &&
                       sketch::bezierNode(mySketch.elements[size_t(r.element)], sketch::splinePointIndex(mySketch, r)) >= 0;
            }))
            h << "Shift+C: corner" << "Shift+S: smooth" << "Shift+Y: symmetric";
    } else if (myOpPanel) {
        if (myOp == Op::Point && myPointLive && tab == 0) h << "Shift: edge" << "Ctrl: vertex" << "Click: fix";
        if (myPointPick) h << "Click: point" << "Ctrl: vertex" << "Shift: edge";
        // The mouse mode: asked for by its key (issue 224).
        const bool takesPoints = myOpPanel->expectedInput() == TopAbs_VERTEX && !myPointPick;
        if (!myGrabbing && (myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::Extrusion ||
                            myOp == Op::Revolution || myOp == Op::Scale || (myOp == Op::Edge && tab == 1) ||
                            (myOp == Op::Point && tab == 0 && !myPointLive) || takesPoints)) {
            const QString key = myGrabAct ? myGrabAct->shortcut().toString(QKeySequence::NativeText) : QString();
            if (!key.isEmpty()) h << key + ": grab";
        }
        switch (myOp) {
            case Op::Translation:
            case Op::Extrusion:
                if (tab == 0) h << "X / Y / Z: axis" << "N: normal";
                if (tab == 1) h << "X / Y / Z: axis";
                if (myGrabbing) {
                    h << "Ctrl: vertex" << "Shift: edge" << "Ctrl + Shift: face";
                    if (myOp == Op::Extrusion) h << "B: both sides";
                }
                break;
            case Op::Rotation:
            case Op::Revolution:
                if (tab == 0) h << "X / Y / Z: axis";
                if (tab == 1) h << "X / Y / Z / V: direction";
                if (myGrabbing) h << "Ctrl: 5\u00b0";
                break;
            case Op::Scale:
                if (tab == 1) h << "X / Y / Z: one factor";
                if (tab == 2) h << "X / Y / Z: axis";
                if (myGrabbing) h << "Ctrl: 0.1";
                break;
            default:
                break;
        }
        if (myGrabbing) h << "Shift + click: add / remove";
    } else if (myViewer && myViewer->circleSelection()) {
        h << "Wheel: radius" << "Shift: remove" << "O: leave";
    } else {  // selecting
        const bool selected = !myTree->selectedItems().isEmpty() || (myViewer && myViewer->context()->NbSelected() > 0);
        if (selected) h << "Shift + click: more" << "Ctrl + click: path";
        h << "Drag: box" << "Ctrl + right: polygon";
    }
    myKeyHints->setText(h.join("  \u00b7  "));
}

void MainWindow::scheduleStatusCounts() {
    if (myStatusTimer) myStatusTimer->start();
    scheduleKeyHints();
    scheduleJournal();  // the history of the selection
}

/// The status bar's counts: the selection (objects, sub-shapes by type), then the
/// objects shown in the active view and their solids, faces, edges and vertices.
void MainWindow::updateStatusCounts() {
    DLOG_SLOW("MainWindow::updateStatusCounts");
    if (!myStatusCounts) return;
    auto count = [](int n, const char* one, const char* many) {
        return QString("%1 %2").arg(n).arg(n == 1 ? one : many);
    };
    QStringList selection;
    if (const size_t n = selectedObjects().size()) selection << count(int(n), "object", "objects");
    int subs[4] = {0, 0, 0, 0};  // solids, faces, edges, vertices
    for (const SubShape& s : selectedSubShapes())
        switch (s.shape.ShapeType()) {
            case TopAbs_SOLID: ++subs[0]; break;
            case TopAbs_FACE: ++subs[1]; break;
            case TopAbs_EDGE: ++subs[2]; break;
            case TopAbs_VERTEX: ++subs[3]; break;
            default: break;
        }
    const char* names[4][2] = {{"solid", "solids"}, {"face", "faces"}, {"edge", "edges"}, {"vertex", "vertices"}};
    for (int i = 0; i < 4; ++i)
        if (subs[i]) selection << count(subs[i], names[i][0], names[i][1]);
    int shown = 0;
    long long totals[4] = {0, 0, 0, 0};
    const TopAbs_ShapeEnum types[4] = {TopAbs_SOLID, TopAbs_FACE, TopAbs_EDGE, TopAbs_VERTEX};
    const int view = activeViewId();
    for (QTreeWidgetItem* it : partItems()) {
        const Part* p = partOf(it);
        if (!p || isViewAid(p->kind) || p->shape.IsNull()) continue;
        if (!p->lookIn(view).visible || !ancestorsVisibleIn(it, view)) continue;
        ++shown;
        for (int i = 0; i < 4; ++i) totals[i] += subShapeMap(p, types[i]).Extent();
    }
    QStringList what;
    for (int i = 0; i < 4; ++i) what << count(int(totals[i]), names[i][0], names[i][1]);
    // Published: the objects of the tree; ghosts: what they are made from, out of the tree (issue 209).
    int published = 0, ghosts = 0;
    for (const auto& up : myParts) (up->ghost ? ghosts : published) += !isViewAid(up->kind) || up->ghost;
    myStatusCounts->setText(QString("Selected: %1  |  Shown: %2 (%3)  |  Published: %4  |  Ghosts: %5")
                                .arg(selection.isEmpty() ? QString("nothing") : selection.join(", "),
                                     count(shown, "object", "objects"), what.join(", "))
                                .arg(published)
                                .arg(ghosts));
}

void MainWindow::refreshProperties() {
    DLOG_SLOW("MainWindow::refreshProperties");
    scheduleStatusCounts();
    updateInfo();
    updateDisplayActions();
    while (QLayoutItem* li = myPropsLayout->takeAt(0)) {
        if (li->widget()) li->widget()->deleteLater();
        delete li;
    }
}

// ---------------------------------------------------------------------------
// Sketches: elements and geometric constraints
// ---------------------------------------------------------------------------

namespace {
const Quantity_Color kSketchFixedColor(0.0, 0.5, 0.1, Quantity_TOC_RGB);         // fully constrained elements
const Quantity_Color kSketchConstraintColor(0.0, 0.33, 0.1, Quantity_TOC_RGB);   // symbols, driving dimensions
const Quantity_Color kSketchMeasureColor(0.25, 0.3, 0.6, Quantity_TOC_RGB);      // measuring dimensions
/// The symbol shown next to a constrained element.
QString constraintSymbol(sketch::Constraint::Type type) {
    using C = sketch::Constraint::Type;
    switch (type) {
        case C::Coincident: return QString::fromUtf8("⊙");     // ⊙ a point on a curve
        case C::Horizontal: return "H";
        case C::Vertical: return "V";
        case C::Parallel: return QString::fromUtf8("∥");       // ∥
        case C::Perpendicular: return QString::fromUtf8("⊥");  // ⊥
        case C::Tangent: return "T";
        case C::Equal: return "=";
        case C::Anchor: return QString::fromUtf8("\u2693");  // ⚓
        default: return {};  // dimensions are drawn as dimensions
    }
    return {};
}
/// How many references a constraint takes.
int constraintArity(sketch::Constraint::Type type) {
    return sketch::arity(type);
}
QString constraintName(sketch::Constraint::Type type) {
    using C = sketch::Constraint::Type;
    switch (type) {
        case C::Coincident: return "Coincident";
        case C::Horizontal: return "Horizontal";
        case C::Vertical: return "Vertical";
        case C::Parallel: return "Parallel";
        case C::Perpendicular: return "Perpendicular";
        case C::Tangent: return "Tangent";
        case C::Equal: return "Equal";
        case C::Distance: return "Distance";
        case C::HorizontalDistance: return "Horizontal distance";
        case C::VerticalDistance: return "Vertical distance";
        case C::Radius: return "Radius";
        case C::Angle: return "Angle";
        case C::Anchor: return "Anchor";
    }
    return {};
}
QString constraintHint(sketch::Constraint::Type type) {
    using C = sketch::Constraint::Type;
    switch (type) {
        case C::Coincident: return "two points, or a point and a curve";
        case C::Horizontal:
        case C::Vertical: return "a segment";
        case C::Parallel: return "two segments";
        case C::Perpendicular: return "two segments, or a segment and a projected curve";
        case C::Tangent: return "a segment and an arc or circle, two arcs or circles, or one of them and a projected curve";
        case C::Equal: return "two segments, or two arcs or circles";
        case C::Distance: return "a segment, two points, or a point and a segment";
        case C::HorizontalDistance:
        case C::VerticalDistance: return "a segment, or two points";
        case C::Radius: return "an arc or a circle";
        case C::Angle: return "two segments";
        case C::Anchor: return "a point";
    }
    return {};
}
}  // namespace

/// The sketch mode's bar of buttons (it replaces the toolbars while sketching).
void MainWindow::createSketchBar() {
    DLOG_SLOW("MainWindow::createSketchBar");
    mySketchBar = new QToolBar("Sketch", this);
    mySketchBar->setObjectName("SketchToolbar");
    mySketchBar->setIconSize(QSize(myIconSize, myIconSize));
    mySketchBar->setFloatable(false);  // (moved from edge to edge, never a window of its own)
    addToolBar(mySketchBar);
    auto* tools = new QActionGroup(this);
    tools->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);  // none = select and drag
    auto addTool = [&](SketchTool t, const QIcon& icon, const QString& label) {
        QAction* a = mySketchBar->addAction(icon, label);
        a->setCheckable(true);
        tools->addAction(a);
        mySketchToolActs[t] = a;
        connect(a, &QAction::triggered, this, [this, t, a](bool on) { setSketchTool(on ? t : SketchTool::None); });
    };
    addTool(SketchTool::Point, icons::primitive(PrimKind::Point), "Point");
    addTool(SketchTool::Segment, icons::primitive(PrimKind::Edge), "Segment");
    addTool(SketchTool::Arc, icons::arc(), "Arc");
    addTool(SketchTool::Circle, icons::circle(), "Circle");
    addTool(SketchTool::Rectangle, icons::sketchTool(0), "Rectangle");
    addTool(SketchTool::Ellipse, icons::sketchTool(1), "Ellipse");
    addTool(SketchTool::Spline, icons::sketchTool(2), "Spline (through points)");
    addTool(SketchTool::BSpline, icons::sketchTool(3), "B-spline (poles)");
    addTool(SketchTool::Bezier, icons::bezierPath(), "Path (B\u00e9zier: a click makes a corner node, a drag a smooth one)");
    addTool(SketchTool::Project, icons::sketchProject(), "Project an edge");
    addTool(SketchTool::Node, icons::newNode(), "New node (click a spline or a path; on an end: extended)");
    mySketchBar->addSeparator();  // (Auxiliary apart from the drawing tools)
    // Auxiliary: like the constraint tools, it takes the selection (all become
    // references "---- - ----", or all plain again if they all were), then each
    // clicked element changes.
    addTool(SketchTool::Auxiliary, icons::sketchAuxiliary(), "Auxiliary");
    mySketchBar->addSeparator();
    using C = sketch::Constraint::Type;
    for (C c : {C::Coincident, C::Horizontal, C::Vertical, C::Parallel, C::Perpendicular, C::Tangent, C::Equal})
        addTool(SketchTool(int(SketchTool::Coincident) + int(c)), icons::sketchConstraint(int(c)), constraintName(c));
    mySketchBar->addSeparator();
    for (C c : {C::Distance, C::HorizontalDistance, C::VerticalDistance, C::Radius, C::Angle})
        addTool(SketchTool(int(SketchTool::Coincident) + int(c)), icons::sketchConstraint(int(c)), constraintName(c));
    mySketchMeasureAct = mySketchBar->addAction(icons::sketchMeasure(), "Measure only");
    mySketchMeasureAct->setCheckable(true);
    // The dimension tools' icons say what they make: green constraints, gray-blue measures.
    connect(mySketchMeasureAct, &QAction::toggled, this, [this](bool measure) {
        for (C c : {C::Distance, C::HorizontalDistance, C::VerticalDistance, C::Radius, C::Angle})
            mySketchToolActs[SketchTool(int(SketchTool::Coincident) + int(c))]->setIcon(icons::sketchConstraint(int(c), measure));
    });
    addTool(SketchTool::Anchor, icons::sketchConstraint(int(C::Anchor)), constraintName(C::Anchor));
    mySketchBar->addSeparator();
    mySketchBar->addAction(icons::sketchFace(), "Face the sketch", this, [this] { faceSketchPlane(); });
    mySketchBar->addSeparator();
    mySketchBar->addAction(icons::accept(), "Finish sketch", this, [this] { finishSketch(true); });
    mySketchBar->addAction(icons::reject(), "Cancel sketch", this, [this] { finishSketch(false); });
    // Short labels by default (the toolbars' label rule: a reminder only); the user's own win (Toolbar labels).
    static const std::map<QString, QString> shortLabels = {
        {"Point", "Point"}, {"Segment", "Seg."}, {"Arc", "Arc"}, {"Circle", "Circle"}, {"Rectangle", "Rect."},
        {"Ellipse", "Ellipse"}, {"Spline (through points)", "Spline"}, {"B-spline (poles)", "B-spl."},
        {"Path (B\u00e9zier: a click makes a corner node, a drag a smooth one)", "Path"},
        {"Project an edge", "Proj."}, {"New node (click a spline or a path; on an end: extended)", "Node"}, {"Auxiliary", "Aux."}, {"Coincident", "Coinc."}, {"Horizontal", "Horiz."},
        {"Vertical", "Vert."}, {"Parallel", "Para."}, {"Perpendicular", "Perp."}, {"Tangent", "Tang."},
        {"Equal", "Equal"}, {"Distance", "Dist."}, {"Horizontal distance", "H dist."},
        {"Vertical distance", "V dist."}, {"Radius", "Radius"}, {"Angle", "Angle"}, {"Measure only", "Meas."},
        {"Anchor", "Anchor"}, {"Face the sketch", "Face"}, {"Finish sketch", "Finish"}, {"Cancel sketch", "Cancel"}};
    for (QAction* a : mySketchBar->actions())
        if (const auto it = shortLabels.find(a->text()); it != shortLabels.end()) a->setProperty("shortLabel", it->second);
    mySketchBar->hide();
}

/// New sketch: its plane chosen first, an origin if wanted (an operation panel: by default the plane OXY of
/// the Origin folder, no origin: the plane's center; a planar face selected before is taken); OK starts drawing.
void MainWindow::startSketch() {
    DLOG_SLOW("MainWindow::startSketch");
    if (mySketching) return;
    startOp(Op::Sketch);
    if (!myOpPanel) return;
    // The default plane: OXY of the Origin folder, if it is still there (no origin: the plane's center).
    for (QTreeWidgetItem* it : partItems()) {
        const Part* part = partOf(it);
        if (!part || !it->parent() || it->parent()->text(kColName) != "Origin") continue;
        if (part->name == "OXY" && myOpPanel->shape("plane").IsNull())
            myOpPanel->setFieldShape("plane", part->shape, part->name);
    }
    myOpPanel->activateField("plane");  // the plane first, even given (not the optional directions)
    applyPanelSelectionMode();
    updateOp();
    updateInputMarker();
}

/// The one selected object if it is a sketch (to edit it again).
Part* MainWindow::selectedSketch() const {
    DLOG_SLOW("MainWindow::selectedSketch");
    const auto parts = selectedObjects();
    if (parts.size() != 1 || parts.front()->kind != PrimKind::Sketch || parts.front()->sketch.isEmpty()) return nullptr;
    return parts.front();
}

/// Edit sketch: the sketch mode on its elements and constraints; the object is
/// hidden meanwhile and changed on Finish (one undo step).
void MainWindow::editSelectedSketch() {
    DLOG_SLOW("MainWindow::editSelectedSketch");
    Part* part = selectedSketch();
    if (!part || mySketching) return;
    finishOperation(false);  // like starting an operation: the one open is cancelled
    sketch::Sketch loaded;
    if (!sketch::fromJson(part->sketch, loaded)) {
        showError("This sketch cannot be read.");
        return;
    }
    // Placed (moved) since: its plane moves with it.
    if (part->placement.Form() != gp_Identity) loaded.plane.Transform(part->placement);
    enterSketch(loaded.plane, part);
    mySketch = loaded;
    sketchChanged();
}

/// The sketch mode, on a plane: the toolbars give way to the sketch's; the
/// active view faces the plane; the left button draws.
void MainWindow::enterSketch(const gp_Ax3& plane, Part* edited) {
    DLOG_SLOW("MainWindow::enterSketch");
    scheduleKeyHints();
    if (mySketching) return;
    finishOperation();
    mySketchEdited = edited;
    if (edited) mySketchInputs = QJsonArray();
    mySketchSnapRefs = QJsonArray();
    clearSelectionNow();
    mySketch = sketch::Sketch();
    mySketch.plane = plane;
    if (!edited) mySketch.planeSource = myPendingPlaneSource;  // (New sketch: where its plane comes from)
    myPendingPlaneSource = QJsonObject();
    mySketchUndo.clear();
    mySketchUndoOrder.clear();
    mySketchRedo.clear();
    mySketchRedoOrder.clear();
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchCursor.reset();
    mySketching = true;
    if (!mySketchBar) createSketchBar();
    mySketchHiddenBars.clear();
    for (QToolBar* bar : findChildren<QToolBar*>())
        if (bar->parentWidget() == this && bar != mySketchBar && bar->isVisible()) {
            mySketchHiddenBars.push_back(bar);
            bar->hide();
        }
    // Always at the top, whatever the saved layout made of it (floating, squeezed into a row of hidden bars).
    removeToolBar(mySketchBar);
    addToolBar(Qt::TopToolBarArea, mySketchBar);
    mySketchBar->show();
    // Only the camera stays available: the other commands (and their keys) and
    // the tree wait for the end of the sketch.
    mySketchDisabledActs.clear();
    const std::set<QAction*> kept(mySketchKeptActs.begin(), mySketchKeptActs.end());
    for (QAction* a : findChildren<QAction*>()) {
        if (!a->isEnabled() || a->menu() || a->isSeparator() || kept.count(a)) continue;
        bool own = false;  // the sketch's bar, the 3D views' own bars
        for (QObject* o = a->parent(); o; o = o->parent())
            if (o == mySketchBar || o == myViewArea) own = true;
        if (own) continue;
        a->setEnabled(false);
        mySketchDisabledActs.push_back(a);
    }
    {  // the edited sketch: blue in the tree (it can be selected and moved, not deleted nor edited meanwhile)
        QSignalBlocker block(myTree);
        if (QTreeWidgetItem* it = edited ? itemFor(edited) : nullptr) {
            it->setData(0, Qt::UserRole + 41, true);
            applyRemakeStyle(it, edited);
        }
    }
    mySketchTreeKey.clear();
    mySketchTree->setPalette(myTree->palette());  // the selection in the active channel's color
    mySketchTree->show();
    if (!tabifiedDockWidgets(myDock).contains(mySketchDock)) tabifyDockWidget(myDock, mySketchDock);
    mySketchDock->show();  // over the tree's panel (their tabs), in front
    mySketchDock->raise();
    for (Viewer* v : myViews) {
        v->setSketchMode(true);
        v->setHoverEnabled(false);
    }
    setSketchTool(SketchTool::None);  // no tool at first: the user picks one
    faceSketchPlane();  // new or edited: the view turns to face it
    if (edited) updateVisibility();  // the object hidden while it is edited
    dlog::write("sketch", edited ? "edit " + edited->name : QString("start"));
    sketchChanged();
}

/// Edit on a sketch: New sketch's panel, filled from where its plane comes from; OK puts the sketch on the plane given
/// (its elements keep their coordinates in it).
void MainWindow::editSketchPlane(Part* part) {
    DLOG_SLOW("MainWindow::editSketchPlane");
    sketch::Sketch s;
    if (!part || mySketching || !sketch::fromJson(part->sketch, s)) return;
    clearSelectionNow();  // (the sketch itself is no plane)
    mySketchPlaneEdited = part->uid;
    startOp(Op::Sketch);
    if (!myOpPanel) {
        mySketchPlaneEdited = 0;
        return;
    }
    for (const char* key : {"plane", "origin", "xdir", "ydir"}) {
        if (!s.planeSource.contains(key)) continue;
        const QJsonObject ref = s.planeSource[key].toObject();
        QString error;
        const TopoDS_Shape shape = shapeOfRef(ref, error);
        const Part* owner = partByUid(ref["uid"].toInteger());
        if (shape.IsNull() || !owner) continue;
        const int index = ref["index"].toInt(0);
        const QString name = index > 0 ? QString("%1:%2_%3").arg(owner->name, typeName(TopAbs_ShapeEnum(ref["type"].toInt()))).arg(index)
                                       : owner->name;
        myOpPanel->setFieldShape(key, shape, name);
    }
    if (auto* heading = myOpPanel->findChild<QLabel*>("opTitle")) heading->setText("<b>Sketch plane: " + part->name.toHtmlEscaped() + "</b>");
    myOpPanel->activateField("plane");
    applyPanelSelectionMode();
    updateOp();
    statusBar()->showMessage("Edit " + part->name + ": its plane, origin and directions; OK moves it there.");
}

void MainWindow::setSketchTool(SketchTool tool) {
    scheduleKeyHints();
    DLOG_SLOW("MainWindow::setSketchTool");
    // Projecting: the other objects' edges can be picked meanwhile, within the
    // snap distance (not the 3 pixels of ordinary clicks), highlighted under the cursor.
    if (tool == SketchTool::Project && projectSelectionIntoSketch()) {  // objects selected in the tree: projected at once
        for (const auto& [t, a] : mySketchToolActs) a->setChecked(t == mySketchTool);
        return;
    }
    if (tool == SketchTool::Project) {
        setSubShapeTypes({TopAbs_EDGE, TopAbs_FACE});  // (a face: where it meets the sketch's plane)
        myViewer->context()->SetPixelTolerance(int(gSnapPixels * myViewer->devicePixelRatioF()));
    } else if (mySketchTool == SketchTool::Project) {
        setSubShapeTypes({});
        myViewer->context()->SetPixelTolerance(3);
        myViewer->context()->ClearDetected(Standard_True);
    }
    mySketchTool = tool;
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchChainStart.reset();
    for (const auto& [t, a] : mySketchToolActs) a->setChecked(t == tool);
    // Auxiliary and the constraint tools take what is selected first.
    if (tool == SketchTool::Auxiliary) {
        std::vector<int> chosen;
        for (const sketch::Ref& r : mySketchSelection)
            if (r.part == sketch::Ref::Part::Curve && r.element >= 0) chosen.push_back(r.element);
        mySketchPicks.clear();
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        setSketchAuxiliary(chosen);
    } else if (tool >= SketchTool::Coincident) {
        mySketchPicks = mySketchSelection;
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        tryConstraint();
    } else {
        mySketchPicks.clear();
    }
    updateSketchStatus();
    updateSketchDisplay();
}

/// The active view faces the sketch's plane (its Y direction up).
void MainWindow::faceSketchPlane() {
    DLOG_SLOW("MainWindow::faceSketchPlane");
    if (!mySketching) return;
    // Like Look at face: the shortest smooth turn about the rotation center, no pan, no zoom (the view's up is not
    // imposed), from the side of the plane the view is on now (seen from below: it stays below).
    myViewer->lookAtNearSide(mySketch.plane.Direction());
    updateSketchDisplay();
}

/// Elements become auxiliary (references), or plain again if they all were.
void MainWindow::setSketchAuxiliary(const std::vector<int>& elements) {
    DLOG_SLOW("MainWindow::setSketchAuxiliary");
    std::vector<int> chosen;
    for (int i : elements)
        if (i >= 0 && i < int(mySketch.elements.size()) && mySketch.elements[i].type != sketch::Element::Type::Point)
            chosen.push_back(i);
    if (chosen.empty()) return;
    bool all = true;
    for (int i : chosen) all = all && mySketch.elements[i].auxiliary;
    pushSketchUndo();
    for (int i : chosen) mySketch.elements[i].auxiliary = !all;
    sketchChanged();
}

/// The point of the sketch's plane under a pixel (false: the plane is seen edge on).
bool MainWindow::sketchPlanePoint(const QPoint& pixel, gp_Pnt2d& point) const {
    DLOG_SLOW("MainWindow::sketchPlanePoint");
    const gp_Lin ray = myViewer->rayAt(pixel);
    const gp_Ax3& a = mySketch.plane;
    const double along = gp_Vec(ray.Direction()).Dot(gp_Vec(a.Direction()));
    if (std::abs(along) < 1e-9) return false;
    const double t = gp_Vec(ray.Location(), a.Location()).Dot(gp_Vec(a.Direction())) / along;
    point = sketch::toPlane(mySketch, ray.Location().Translated(gp_Vec(ray.Direction()) * t));
    return true;
}

double MainWindow::sketchPixelDistance(const gp_Pnt2d& p, const QPoint& pixel) const {
    DLOG_SLOW("MainWindow::sketchPixelDistance");
    const QPoint at = myViewer->pixelOf(sketch::toSpace(mySketch, p));
    return std::hypot(at.x() - pixel.x(), at.y() - pixel.y());
}

/// The point of the sketch's plane under a pixel, snapped like the New point
/// probe: nothing by default; Ctrl = the nearest point (an element's end or
/// center, the origin, or a visible vertex of another object), Shift = the
/// nearest curve point (an element, or a visible edge of another object),
/// within the snap distance; the sketch's own wins over the others. What is
/// found outside the sketch is projected onto its plane (`external`).
bool MainWindow::sketchPointAt(const QPoint& pixel, gp_Pnt2d& point, std::optional<sketch::Ref>* snapped, bool* external) {
    DLOG_SLOW("MainWindow::sketchPointAt");
    if (snapped) snapped->reset();
    if (external) *external = false;
    if (!sketchPlanePoint(pixel, point)) return false;
    const Qt::KeyboardModifiers keys = QGuiApplication::queryKeyboardModifiers();
    const bool ctrl = keys & Qt::ControlModifier, shift = keys & Qt::ShiftModifier;
    if (!ctrl && !shift) return true;  // no snapping
    const double reach = gSnapPixels * myViewer->devicePixelRatioF();
    double best = reach;
    bool found = false;
    if (ctrl) {
        for (const auto& [ref, p] : sketch::snapPoints(mySketch)) {
            const double d = sketchPixelDistance(p, pixel);
            if (d <= best) {
                best = d;
                point = p;
                found = true;
                if (snapped) *snapped = ref;
            }
        }
        for (const gp_Pnt2d& p : mySketchClicks) {  // the element being drawn
            const double d = sketchPixelDistance(p, pixel);
            if (d < best) {
                best = d;
                point = p;
                found = true;
                if (snapped) snapped->reset();
            }
        }
    } else {  // Shift: the nearest point of an element's curve
        const gp_Pnt2d cursor = point;
        for (int i = 0; i < int(mySketch.elements.size()); ++i) {
            const sketch::Element& e = mySketch.elements[i];
            gp_Pnt2d on;
            if (e.type == sketch::Element::Type::Segment) {
                const gp_Vec2d d(e.a, e.b);
                if (d.SquareMagnitude() < 1e-30) continue;
                const double t = std::clamp(gp_Vec2d(e.a, cursor).Dot(d) / d.SquareMagnitude(), 0.0, 1.0);
                on = e.a.Translated(d * t);
            } else if (e.type == sketch::Element::Type::Point) {
                continue;
            } else if (e.type == sketch::Element::Type::Curve || e.type == sketch::Element::Type::Ellipse ||
                       e.type == sketch::Element::Type::Spline) {
                double nearest = 1e300;
                for (int k = 0; k <= 200; ++k) {
                    const gp_Pnt2d q = sketch::pointOn(e, k / 200.0);
                    if (q.Distance(cursor) < nearest) {
                        nearest = q.Distance(cursor);
                        on = q;
                    }
                }
            } else {
                const double r = sketch::radiusOf(e);
                gp_Vec2d d(e.c, cursor);
                if (d.Magnitude() < 1e-15 || r < 1e-15) continue;
                on = e.c.Translated(d.Normalized() * r);
                if (e.type == sketch::Element::Type::Arc) {  // within the arc, else its nearer end
                    const double from = std::atan2(e.a.Y() - e.c.Y(), e.a.X() - e.c.X());
                    double to = std::atan2(e.b.Y() - e.c.Y(), e.b.X() - e.c.X()), u = std::atan2(d.Y(), d.X());
                    while (to <= from) to += 2 * M_PI;
                    while (u < from) u += 2 * M_PI;
                    if (u > to) on = cursor.Distance(e.a) < cursor.Distance(e.b) ? e.a : e.b;
                }
            }
            const double dist = sketchPixelDistance(on, pixel);
            if (dist <= best) {
                best = dist;
                point = on;
                found = true;
                if (snapped) *snapped = sketch::Ref{i, sketch::Ref::Part::Curve};
            }
        }
    }
    if (found) return true;
    // Another object: a visible vertex (Ctrl) or edge (Shift), projected.
    gp_Pnt hit;
    if (myViewer->snapAt(pixel, gSnapPixels * myViewer->devicePixelRatioF(), hit)) {
        point = sketch::toPlane(mySketch, hit);
        if (external) *external = true;
    }
    return true;
}

/// What is under a pixel: a constraint's symbol or a dimension's value first,
/// else a point (ends, centers, the origin), else a curve, within the snap distance.
MainWindow::SketchPick MainWindow::sketchPick(const QPoint& pixel) const {
    DLOG_SLOW("MainWindow::sketchPick");
    SketchPick pick;
    const double ratio = myViewer->devicePixelRatioF(), reach = gSnapPixels * ratio;
    // A dimension's value first, anywhere on its text (the nearest center if several).
    double nearest = std::numeric_limits<double>::max();
    for (const auto& [index, box] : mySketchDimensionBoxes)
        if (box.contains(QPointF(pixel))) {
            const double d = QLineF(box.center(), QPointF(pixel)).length();
            if (d < nearest) {
                nearest = d;
                pick.constraint = index;
            }
        }
    if (pick.constraint >= 0) return pick;
    // Otherwise the nearest thing under the cursor wins: a constraint's symbol only when the cursor is on it (it lies
    // next to its curve: it must not take the curve's place), a point within the snap distance (counted half the snap
    // distance nearer: close to it, it wins over the curves through it), a curve within the snap distance.
    double best = std::numeric_limits<double>::max();
    for (const auto& [index, at] : mySketchLabelPixels) {
        const double d = std::hypot(at.x() - pixel.x(), at.y() - pixel.y());
        if (d <= 10 * ratio && d < best) {
            best = d;
            pick.constraint = index;
        }
    }
    for (const auto& [ref, p] : sketch::snapPoints(mySketch)) {
        const double d = sketchPixelDistance(p, pixel);
        if (d <= reach && d - 0.5 * reach < best) {  // (within half the reach: before any curve)
            best = d - 0.5 * reach;
            pick.ref = ref;
            pick.constraint = -1;
        }
    }
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        const sketch::Element& e = mySketch.elements[i];
        if (e.type == sketch::Element::Type::Point) continue;  // picked as a point
        const int samples = e.type == sketch::Element::Type::Segment ? 1 : 96;
        QPointF previous = myViewer->pixelOf(sketch::toSpace(mySketch, sketch::pointOn(e, 0)));
        for (int k = 1; k <= samples; ++k) {
            const QPointF next = myViewer->pixelOf(sketch::toSpace(mySketch, sketch::pointOn(e, double(k) / samples)));
            // Distance from the pixel to the screen segment previous -> next.
            const QPointF d = next - previous, v = QPointF(pixel) - previous;
            const double length2 = QPointF::dotProduct(d, d);
            const double t = length2 > 0 ? std::clamp(QPointF::dotProduct(v, d) / length2, 0.0, 1.0) : 0.0;
            const QPointF closest = previous + d * t;
            const double dist = std::hypot(closest.x() - pixel.x(), closest.y() - pixel.y());
            if (dist <= reach && dist < best) {
                best = dist;
                pick.ref = sketch::Ref{i, sketch::Ref::Part::Curve};
                pick.constraint = -1;
            }
            previous = next;
        }
    }
    return pick;
}

void MainWindow::pushSketchUndo() {
    DLOG_SLOW("MainWindow::pushSketchUndo");
    mySketchUndo.push_back(mySketch);
    mySketchUndoOrder.push_back('S');
    mySketchRedo.clear();  // (a new change: nothing to redo)
    mySketchRedoOrder.clear();
}

/// After a change of the sketch: the degrees of freedom in the status line.
void MainWindow::sketchChanged() {
    DLOG_SLOW("MainWindow::sketchChanged");
    mySketchFreedom = sketch::freedom(mySketch);
    mySketchFixed = sketch::fixedness(mySketch);
    updateSketchStatus();
    updateSketchDisplay();
}

void MainWindow::updateSketchStatus() {
    DLOG_SLOW("MainWindow::updateSketchStatus");
    if (!mySketching) return;
    QString text = mySketch.elements.empty() ? QString("Sketch")
                   : mySketchFreedom == 0    ? QString("Fully constrained")
                                             : QString("Degrees of freedom: %1").arg(mySketchFreedom);
    if (mySketchTool >= SketchTool::Coincident) {
        const auto type = sketch::Constraint::Type(int(mySketchTool) - int(SketchTool::Coincident));
        text += QString(" | %1: %2").arg(constraintName(type), constraintHint(type));
    }
    if (mySketchTool == SketchTool::Node) text += " | New node: click a spline or a path where the node goes (on an end: one more piece)";
    statusBar()->showMessage(text);
}

/// The constraint tool's picks, once there are enough: the constraint added and
/// solved (refused if it does not fit or conflicts). The tool stays.
void MainWindow::tryConstraint() {
    DLOG_SLOW("MainWindow::tryConstraint");
    if (mySketchTool < SketchTool::Coincident) return;
    using C = sketch::Constraint::Type;
    sketch::Constraint c;
    c.type = sketch::Constraint::Type(int(mySketchTool) - int(SketchTool::Coincident));
    const int arity = constraintArity(c.type);
    // A distance of a segment alone: between its ends.
    const bool lengthOfSegment = (c.type == C::Distance || c.type == C::HorizontalDistance || c.type == C::VerticalDistance) &&
                                 !mySketchPicks.empty() && mySketchPicks[0].part == sketch::Ref::Part::Curve &&
                                 mySketchPicks[0].element >= 0 &&
                                 mySketch.elements[mySketchPicks[0].element].type == sketch::Element::Type::Segment;
    if (lengthOfSegment) {
        const int i = mySketchPicks[0].element;
        c.first = sketch::Ref{i, sketch::Ref::Part::Start};
        c.second = sketch::Ref{i, sketch::Ref::Part::End};
    } else {
        if (int(mySketchPicks.size()) < arity) return;
        c.first = mySketchPicks[0];
        if (arity == 2) c.second = mySketchPicks[1];
    }
    mySketchPicks.clear();
    if (!sketch::fits(mySketch, c)) {
        showError(QString("%1: %2.").arg(constraintName(c.type), constraintHint(c.type)));
        return;
    }
    // Its value: asked (the current one proposed), unless it only measures.
    if (sketch::isDimension(c.type)) {
        c.value = sketch::measured(mySketch, c);
        if (mySketchMeasureAct->isChecked()) {
            c.measure = true;
        } else {
            std::vector<std::pair<QString, double>> values{{c.type == C::Angle ? "Angle (degrees)" : "Value", c.value}};
            std::vector<QString> expressions{c.expression};
            if (!askSketchValues(constraintName(c.type), values, nullptr, &expressions)) {
                updateSketchDisplay();
                return;
            }
            c.value = values[0].second;
            c.expression = expressions[0];
        }
    } else if (c.type == C::Anchor) {
        const gp_Pnt at = sketch::toSpace(mySketch, sketch::pointOf(mySketch, c.first));
        std::vector<std::pair<QString, double>> values{{"X", at.X()}, {"Y", at.Y()}, {"Z", at.Z()}};
        if (!askSketchValues(constraintName(c.type), values, nullptr)) {
            updateSketchDisplay();
            return;
        }
        const gp_Pnt target(values[0].second, values[1].second, values[2].second);
        if (gp_Pln(mySketch.plane).Distance(target) > 1e-7 * std::max(1.0, target.Distance(gp::Origin()))) {
            showError("Anchor: this position is not on the sketch's plane.");
            updateSketchDisplay();
            return;
        }
        c.target = sketch::toPlane(mySketch, target);
    }
    const sketch::Sketch before = mySketch;
    mySketch.constraints.push_back(c);
    if (!sketch::solve(mySketch)) {
        mySketch = before;
        showError(QString("%1: not added, it conflicts with the other constraints.").arg(constraintName(c.type)));
        return;
    }
    mySketchUndo.push_back(before);
    dlog::write("sketch", QString("constraint %1").arg(constraintName(c.type)));
    sketchChanged();
}

void MainWindow::sketchMoved(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchMoved");
    if (!mySketching) return;
    if (mySketchPress && (QGuiApplication::mouseButtons() & Qt::LeftButton)) {
        const int pressed = mySketchPress->pick.constraint;
        const bool movable = mySketchPress->pick.ref ||
                             (pressed >= 0 && pressed < int(mySketch.constraints.size()) &&
                              sketch::isDimension(mySketch.constraints[pressed].type));
        if (!mySketchDragging && (pixel - mySketchPress->pixel).manhattanLength() > 4 && movable) mySketchDragging = true;
        // Dragged from the void (no tool): a box, or a polygon with Shift.
        if (!movable && mySketchTool == SketchTool::None && (pixel - mySketchPress->pixel).manhattanLength() > 4) {
            const QPoint from = mySketchPress->pixel;
            mySketchPress.reset();
            myViewer->startRegionSelection(from);
            return;
        }
        if (mySketchDragging) {
            dragSketch(pixel);
            return;
        }
    }
    gp_Pnt2d p;
    if (mySketchTool == SketchTool::Project) {
        mySketchCursor.reset();
        mySketchHover.reset();
        myViewer->context()->MoveTo(pixel.x(), pixel.y(), myViewer->view(), Standard_True);  // the edge highlighted
        return;
    } else if (mySketchTool != SketchTool::None && mySketchTool < SketchTool::Project) {  // drawing
        if (sketchPointAt(pixel, p, nullptr)) mySketchCursor = p;
        else mySketchCursor.reset();
        mySketchHover.reset();
    } else {
        mySketchCursor.reset();
        mySketchHover = sketchPick(pixel);
    }
    updateSketchDisplay();
}

/// Dragging a point (it follows the cursor), a segment or an arc (moved), a
/// circle (its radius): the constraints are solved at each move.
void MainWindow::dragSketch(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::dragSketch");
    gp_Pnt2d p;
    if (!sketchPlanePoint(pixel, p)) return;
    const SketchPress& press = *mySketchPress;
    if (!press.pick.ref) {  // a dimension's value: placed there
        sketch::Constraint& c = mySketch.constraints[press.pick.constraint];
        c.hasText = true;
        c.textAt = p;
        updateSketchDisplay();
        return;
    }
    const sketch::Ref ref = *press.pick.ref;
    using P = sketch::Ref::Part;
    if (ref.element < 0) return;  // the origin does not move
    if (mySketch.elements[ref.element].type == sketch::Element::Type::Curve) return;  // nor a fixed curve
    // From the last solved position (smooth), with the dragged thing at the cursor.
    sketch::Sketch start = mySketch;
    sketch::Element& e = start.elements[ref.element];
    const sketch::Element& before = press.before.elements[ref.element];
    const gp_Vec2d delta(press.point, p);
    const bool spline = e.type == sketch::Element::Type::Spline;
    switch (ref.part) {
        case P::Start: (spline ? e.points.front() : e.a) = p; break;
        case P::End: (spline ? e.points.back() : e.b) = p; break;
        case P::Center: e.c = p; break;
        case P::Pole:
            if (ref.index >= 0 && ref.index < int(e.points.size())) e.points[ref.index] = p;
            break;
        case P::Curve:
            if (e.type == sketch::Element::Type::Circle) {
                e.r = e.c.Distance(p);
            } else {
                e.a = before.a.Translated(delta);
                e.b = before.b.Translated(delta);
                e.c = before.c.Translated(delta);
                for (size_t k = 0; k < e.points.size() && k < before.points.size(); ++k)
                    e.points[k] = before.points[k].Translated(delta);
            }
            break;
    }
    // A path: a node carries its handles; a handle of a smooth node turns the other one (kept as long), of a
    // symmetric node mirrors it.
    if (spline && e.bezier && ref.part != P::Curve) {
        const int n = int(e.points.size());
        const int at = sketch::splinePointIndex(start, ref);
        if (at >= 0 && at % 3 == 0) {
            const gp_Vec2d moved(before.points[size_t(at)], e.points[size_t(at)]);
            for (int h : {at - 1, at + 1})
                if (h >= 0 && h < n && h < int(before.points.size())) e.points[size_t(h)] = before.points[size_t(h)].Translated(moved);
        } else if (at > 0 && at < n - 1) {
            const int node = at % 3 == 1 ? at - 1 : at + 1, other = at % 3 == 1 ? at - 2 : at + 2;
            const int j = node / 3;
            if (other >= 0 && other < n && j < int(e.nodes.size()) && e.nodes[size_t(j)] != sketch::Element::Node::Corner) {
                const gp_Vec2d mine(e.points[size_t(node)], e.points[size_t(at)]);
                if (mine.Magnitude() > 1e-12) {
                    const double length = e.nodes[size_t(j)] == sketch::Element::Node::Symmetric
                                              ? mine.Magnitude()
                                              : e.points[size_t(node)].Distance(e.points[size_t(other)]);
                    e.points[size_t(other)] = e.points[size_t(node)].Translated(-mine.Normalized() * length);
                }
            }
        }
    }
    if (sketch::solve(start, {ref})) {
        mySketch = start;
        updateSketchDisplay();
    }
}

void MainWindow::sketchClicked(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchClicked");
    if (!mySketching) return;
    const size_t elementsBefore = mySketch.elements.size();
    // An element made with a one-click tool: the tool is left (a constraint or another element comes next).
    const auto releaseIfMade = qScopeGuard([this, elementsBefore] {
        const SketchTool t = mySketchTool;
        if ((t == SketchTool::Point || t == SketchTool::Arc || t == SketchTool::Circle || t == SketchTool::Rectangle ||
             t == SketchTool::Ellipse) &&
            mySketch.elements.size() > elementsBefore && mySketchClicks.empty())
            QTimer::singleShot(0, this, [this] { setSketchTool(SketchTool::None); });
    });
    mySketchDragging = false;
    mySketchPress.reset();
    gp_Pnt2d p;
    if (mySketchTool == SketchTool::Project) {
        projectIntoSketch(pixel);
        return;
    }
    if (mySketchTool == SketchTool::Node) {  // a node where the spline / path is clicked (then the tool is left)
        if (!addSplineNode(pixel)) statusBar()->showMessage("New node: click a spline or a path (on it, or on an end to extend it).", 4000);
        else setSketchTool(SketchTool::None);
        return;
    }
    // Select / drag, or a constraint's picks: what is under the cursor.
    if (mySketchTool == SketchTool::None || mySketchTool >= SketchTool::Auxiliary) {
        const SketchPick pick = sketchPick(pixel);
        if (mySketchTool == SketchTool::Auxiliary) {
            if (pick.ref && pick.ref->part == sketch::Ref::Part::Curve && pick.ref->element >= 0)
                setSketchAuxiliary({pick.ref->element});
            updateSketchDisplay();
            return;
        }
        if (mySketchTool >= SketchTool::Coincident) {
            if (pick.ref) {
                auto it = std::find(mySketchPicks.begin(), mySketchPicks.end(), *pick.ref);
                if (it != mySketchPicks.end()) mySketchPicks.erase(it);  // clicked again: dropped
                else mySketchPicks.push_back(*pick.ref);
                updateSketchStatus();
                tryConstraint();  // its refusal stays in the status line
            } else if (pick.constraint >= 0) {
                // A constraint or a dimension clicked (highlighted under the cursor):
                // the tool is left and it is selected.
                setSketchTool(SketchTool::None);
                mySketchSelection.clear();
                mySketchSelectedConstraints = {pick.constraint};
            }
            updateSketchDisplay();
            return;
        }
        if (!sketchPlanePoint(pixel, p)) return;
        mySketchPress = SketchPress{pixel, p, pick, mySketch};
        return;  // a click (selection) or a drag: decided on release
    }
    std::optional<sketch::Ref> snapped;
    bool external = false;
    if (!sketchPointAt(pixel, p, &snapped, &external)) return;
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    // A new element, coincident with the points it was snapped to.
    auto add = [this](const E& e, const std::vector<std::pair<P, std::optional<sketch::Ref>>>& joins,
                      const std::vector<std::tuple<P, gp_Pnt2d, QJsonObject>>& anchors = {}) {
        if (e.type != E::Type::Point && sketch::edgeOf(mySketch, e).IsNull()) {
            showError("Not drawn: degenerate (zero length, aligned points...).");
            return false;
        }
        pushSketchUndo();
        mySketch.elements.push_back(e);
        const int index = int(mySketch.elements.size()) - 1;
        for (const auto& [part, ref] : joins) {
            if (!ref) continue;
            sketch::Constraint c;
            c.type = sketch::Constraint::Type::Coincident;
            c.first = sketch::Ref{index, part};
            c.second = *ref;
            if (sketch::fits(mySketch, c)) {
                mySketch.constraints.push_back(c);
            } else if (ref->part == sketch::Ref::Part::Curve && ref->element >= 0 &&
                       mySketch.elements[ref->element].type == sketch::Element::Type::Curve) {
                // On a fixed curve (no "point on curve" for it): anchored where it is.
                c.type = sketch::Constraint::Type::Anchor;
                c.target = sketch::pointOf(mySketch, c.first);
                mySketch.constraints.push_back(c);
            }
        }
        // Points snapped outside the sketch: anchored where they are.
        for (const auto& [part, at, source] : anchors) {
            sketch::Constraint c;
            c.type = sketch::Constraint::Type::Anchor;
            c.first = sketch::Ref{index, part};
            c.target = at;
            c.source = source;  // (made again from it on Update: a parametric sketch)
            if (sketch::fits(mySketch, c)) mySketch.constraints.push_back(c);
        }
        sketch::solve(mySketch);
        sketchChanged();
        return true;
    };
    mySketchClicks.push_back(p);
    mySketchClickRefs.push_back(snapped);
    mySketchClickExternal.push_back(external);
    mySketchClickSources.push_back(QJsonObject());
    if (external) {  // snapped to another object: journaled with the sketch, a parent of it; its anchor's source
        const QJsonObject ref = snapRef(myViewer);
        if (!ref.isEmpty() && !mySketchSnapRefs.contains(ref)) mySketchSnapRefs.append(ref);
        if (!ref.isEmpty()) mySketchClickSources.back() = QJsonObject{{"uid", ref["uid"]}, {"type", ref["type"]}, {"index", ref["index"]}};
    }
    // The anchors of the element's points that were snapped outside the sketch.
    auto anchorsOf = [this](const std::vector<std::pair<P, int>>& points) {
        std::vector<std::tuple<P, gp_Pnt2d, QJsonObject>> anchors;
        for (const auto& [part, click] : points)
            if (click < int(mySketchClickExternal.size()) && mySketchClickExternal[click])
                anchors.push_back({part, mySketchClicks[click], click < int(mySketchClickSources.size()) ? mySketchClickSources[click] : QJsonObject()});
        return anchors;
    };
    switch (mySketchTool) {
        case SketchTool::Segment: {
            if (mySketchClicks.size() == 1) {
                if (!mySketchChainStart) mySketchChainStart = mySketchClicks[0];
                break;
            }
            E e;
            e.type = E::Type::Segment;
            e.a = mySketchClicks[0];
            e.b = mySketchClicks[1];
            const bool closing = mySketchChainStart && p.Distance(*mySketchChainStart) < 1e-12;
            if (!add(e, {{P::Start, mySketchClickRefs[0]}, {P::End, mySketchClickRefs[1]}},
                     anchorsOf({{P::Start, 0}, {P::End, 1}}))) {
                mySketchClicks.pop_back();
                mySketchClickRefs.pop_back();
                mySketchClickExternal.pop_back();
                mySketchClickSources.pop_back();
                break;
            }
            // The line goes on from the new end, unless it came back to its start.
            if (closing) {
                mySketchClicks.clear();
                mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
                mySketchClickExternal.clear();
    mySketchClickSources.clear();
                mySketchChainStart.reset();
            } else {
                const int index = int(mySketch.elements.size()) - 1;
                mySketchClicks = {mySketch.elements[index].b};
                mySketchClickRefs = {sketch::Ref{index, P::End}};
                mySketchClickExternal = {false};
                mySketchClickSources = {QJsonObject()};
            }
            break;
        }
        case SketchTool::Arc:
            if (mySketchClicks.size() == 3) {
                E e;
                if (sketch::arcThrough(mySketchClicks[0], mySketchClicks[1], mySketchClicks[2], e)) {
                    const bool same = e.a.Distance(mySketchClicks[0]) < 1e-12;  // not swapped to run counterclockwise
                    add(e, {{same ? P::Start : P::End, mySketchClickRefs[0]}, {same ? P::End : P::Start, mySketchClickRefs[1]}},
                        anchorsOf({{same ? P::Start : P::End, 0}, {same ? P::End : P::Start, 1}}));
                } else {
                    showError("Not drawn: the three points are aligned.");
                }
                mySketchClicks.clear();
                mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
            }
            break;
        case SketchTool::Circle:
            if (mySketchClicks.size() == 2) {
                E e;
                e.type = E::Type::Circle;
                e.c = mySketchClicks[0];
                e.r = mySketchClicks[0].Distance(mySketchClicks[1]);
                // The center joins its snap point; a point clicked on the circle lies on it.
                std::vector<std::pair<P, std::optional<sketch::Ref>>> joins{{P::Center, mySketchClickRefs[0]}};
                const bool onIt = mySketchClickRefs[1] && mySketchClickRefs[1]->isPoint();
                const sketch::Ref through = mySketchClickRefs[1].value_or(sketch::Ref{});
                if (add(e, joins, anchorsOf({{P::Center, 0}})) && onIt) {
                    sketch::Constraint c;
                    c.type = sketch::Constraint::Type::Coincident;
                    c.first = through;
                    c.second = sketch::Ref{int(mySketch.elements.size()) - 1, P::Curve};
                    if (sketch::fits(mySketch, c)) {
                        mySketch.constraints.push_back(c);
                        sketch::solve(mySketch);
                        sketchChanged();
                    }
                }
                mySketchClicks.clear();
                mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
            }
            break;
        case SketchTool::Point: {
            E e;
            e.type = E::Type::Point;
            e.a = mySketchClicks[0];
            add(e, {{P::Start, mySketchClickRefs[0]}}, anchorsOf({{P::Start, 0}}));
            mySketchClicks.clear();
            mySketchClickRefs.clear();
            mySketchClickExternal.clear();
    mySketchClickSources.clear();
            break;
        }
        case SketchTool::Rectangle: {
            if (mySketchClicks.size() == 1) {
                mySketchFirstPixel = pixel;
                break;
            }
            // Four segments, corners joined, two horizontal and two vertical.
            const gp_Pnt2d p0 = mySketchClicks[0], p2 = mySketchClicks[1];
            const auto refs = mySketchClickRefs;
            const auto anchors = anchorsOf({{P::Start, 0}, {P::End, 1}});
            mySketchClicks.clear();
            mySketchClickRefs.clear();
            mySketchClickExternal.clear();
    mySketchClickSources.clear();
            if (std::abs(p2.X() - p0.X()) < 1e-12 || std::abs(p2.Y() - p0.Y()) < 1e-12) {
                showError("Not drawn: the two corners must differ in both directions.");
                break;
            }
            pushSketchUndo();
            const gp_Pnt2d corners[4] = {p0, gp_Pnt2d(p2.X(), p0.Y()), p2, gp_Pnt2d(p0.X(), p2.Y())};
            const int first = int(mySketch.elements.size());
            for (int k = 0; k < 4; ++k) {
                E side;
                side.a = corners[k];
                side.b = corners[(k + 1) % 4];
                mySketch.elements.push_back(side);
            }
            using C = sketch::Constraint::Type;
            auto constrain = [this](C type, sketch::Ref a, sketch::Ref b = {}) {
                sketch::Constraint c;
                c.type = type;
                c.first = a;
                c.second = b;
                if (sketch::fits(mySketch, c)) mySketch.constraints.push_back(c);
            };
            for (int k = 0; k < 4; ++k)
                constrain(C::Coincident, sketch::Ref{first + k, P::End}, sketch::Ref{first + (k + 1) % 4, P::Start});
            constrain(C::Horizontal, sketch::Ref{first, P::Curve});
            constrain(C::Horizontal, sketch::Ref{first + 2, P::Curve});
            constrain(C::Vertical, sketch::Ref{first + 1, P::Curve});
            constrain(C::Vertical, sketch::Ref{first + 3, P::Curve});
            // The clicked corners: joined to what they were snapped to, or anchored.
            const sketch::Ref clicked[2] = {sketch::Ref{first, P::Start}, sketch::Ref{first + 1, P::End}};
            for (int k = 0; k < 2; ++k)
                if (refs[k]) constrain(C::Coincident, clicked[k], *refs[k]);
            for (const auto& [part, at, source] : anchors) {
                sketch::Constraint c;
                c.type = C::Anchor;
                c.first = part == P::Start ? clicked[0] : clicked[1];
                c.target = at;
                c.source = source;
                mySketch.constraints.push_back(c);
            }
            sketch::solve(mySketch);
            sketchChanged();
            break;
        }
        case SketchTool::Ellipse:
            if (mySketchClicks.size() == 3) {
                // Center, a vertex of one axis, then the other half axis: the third
                // point's distance to the first axis.
                E e;
                e.type = E::Type::Ellipse;
                e.c = mySketchClicks[0];
                e.a = mySketchClicks[1];
                const gp_Vec2d axis(e.c, e.a);
                if (axis.Magnitude() > 1e-12) e.r = std::abs(axis.Normalized().Crossed(gp_Vec2d(e.c, mySketchClicks[2])));
                add(e, {{P::Center, mySketchClickRefs[0]}, {P::Start, mySketchClickRefs[1]}},
                    anchorsOf({{P::Center, 0}, {P::Start, 1}}));
                mySketchClicks.clear();
                mySketchClickRefs.clear();
                mySketchClickExternal.clear();
    mySketchClickSources.clear();
            }
            break;
        case SketchTool::Spline:
        case SketchTool::BSpline:
        case SketchTool::Bezier:
            // Points until Esc, a right click or Return: then the spline is made. A path: each node's handle
            // given by dragging from it (sketchReleased).
            if (mySketchTool == SketchTool::Bezier) {
                if (mySketchClicks.size() == 1) mySketchHandles.clear();
                mySketchHandles.resize(mySketchClicks.size(), gp_Vec2d(0, 0));
                mySketchFirstPixel = pixel;
            }
            if (mySketchClicks.size() >= 2 && mySketchClicks.back().Distance(mySketchClicks[mySketchClicks.size() - 2]) < 1e-12) {
                mySketchClicks.pop_back();  // the same point again (a double click)
                mySketchClickRefs.pop_back();
                mySketchClickExternal.pop_back();
                mySketchClickSources.pop_back();
                if (mySketchTool == SketchTool::Bezier) mySketchHandles.resize(mySketchClicks.size());
            }
            break;
        default: break;
    }
    updateSketchDisplay();
}

sketch::Element MainWindow::bezierPath(const std::vector<gp_Pnt2d>& nodes, const std::vector<gp_Vec2d>& handles) {
    using E = sketch::Element;
    E e;
    e.type = E::Type::Spline;
    e.interpolate = false;
    e.bezier = true;
    auto handle = [&](size_t k) { return k < handles.size() ? handles[k] : gp_Vec2d(0, 0); };
    for (size_t k = 0; k < nodes.size(); ++k) {
        e.nodes.push_back(handle(k).Magnitude() > 1e-12 ? E::Node::Smooth : E::Node::Corner);
        if (k > 0) {  // the piece from the node before: its handles (dragged, or at the thirds of a straight piece)
            const gp_Vec2d third(nodes[k - 1], nodes[k]);
            const gp_Vec2d out = handle(k - 1).Magnitude() > 1e-12 ? handle(k - 1) : third / 3;
            const gp_Vec2d in = handle(k).Magnitude() > 1e-12 ? handle(k) : third / 3;
            e.points.push_back(nodes[k - 1].Translated(out));
            e.points.push_back(nodes[k].Translated(-in));
        }
        e.points.push_back(nodes[k]);
    }
    return e;
}

/// The spline being drawn (its points clicked so far) becomes an element.
void MainWindow::finishSketchSpline() {
    DLOG_SLOW("MainWindow::finishSketchSpline");
    if ((mySketchTool != SketchTool::Spline && mySketchTool != SketchTool::BSpline && mySketchTool != SketchTool::Bezier) ||
        mySketchClicks.size() < 2)
        return;
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    const bool path = mySketchTool == SketchTool::Bezier;
    E e;
    if (path) {
        mySketchHandles.resize(mySketchClicks.size(), gp_Vec2d(0, 0));
        e = bezierPath(mySketchClicks, mySketchHandles);
    } else {
        e.type = E::Type::Spline;
        e.interpolate = mySketchTool == SketchTool::Spline;
        e.points = mySketchClicks;
    }
    if (sketch::curve2dOf(e).IsNull()) {
        showError("Not drawn: the spline cannot be made through these points.");
        return;
    }
    pushSketchUndo();
    mySketch.elements.push_back(e);
    const int index = int(mySketch.elements.size()) - 1;
    const int n = int(e.points.size());
    for (int click = 0; click < int(mySketchClicks.size()); ++click) {
        const int k = path ? 3 * click : click;  // (a path's nodes: every third point)
        const sketch::Ref here = k == 0 ? sketch::Ref{index, P::Start} : k == n - 1 ? sketch::Ref{index, P::End}
                                                                           : sketch::Ref{index, P::Pole, k};
        sketch::Constraint c;
        if (mySketchClickRefs[click]) {
            c.type = sketch::Constraint::Type::Coincident;
            c.first = here;
            c.second = *mySketchClickRefs[click];
            if (sketch::fits(mySketch, c)) mySketch.constraints.push_back(c);
        } else if (mySketchClickExternal[click]) {
            c.type = sketch::Constraint::Type::Anchor;
            c.first = here;
            c.target = e.points[k];
            if (click < int(mySketchClickSources.size())) c.source = mySketchClickSources[click];
            mySketch.constraints.push_back(c);
        }
    }
    sketch::solve(mySketch);
    sketchChanged();
}

/// Left button released: after a drag, one undo step; otherwise a click selects
/// what is under the cursor (again: unselects it; in the void: nothing selected).
void MainWindow::sketchReleased(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchReleased");
    if (!mySketching) return;
    // Rectangle by a drag: released elsewhere = the opposite corner.
    if (mySketchTool == SketchTool::Rectangle && mySketchClicks.size() == 1 &&
        (pixel - mySketchFirstPixel).manhattanLength() > 8) {
        sketchClicked(pixel);
        return;
    }
    // Path: dragged from the node just clicked = its handle (a smooth node).
    if (mySketchTool == SketchTool::Bezier && !mySketchClicks.empty() && (pixel - mySketchFirstPixel).manhattanLength() > 8) {
        gp_Pnt2d to;
        if (sketchPlanePoint(pixel, to)) {
            mySketchHandles.resize(mySketchClicks.size(), gp_Vec2d(0, 0));
            mySketchHandles.back() = gp_Vec2d(mySketchClicks.back(), to);
        }
        updateSketchDisplay();
        return;
    }
    if (!mySketchPress) return;
    const SketchPress press = *mySketchPress;
    mySketchPress.reset();
    if (mySketchDragging) {
        mySketchDragging = false;
        mySketchUndo.push_back(press.before);
        sketchChanged();
        return;
    }
    // Shift: added to (or removed from) the selection; otherwise it is the selection.
    const bool adding = QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier;
    if ((press.pick.ref || press.pick.constraint >= 0) && !adding) {
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
    }
    if (press.pick.ref) {
        auto it = std::find(mySketchSelection.begin(), mySketchSelection.end(), *press.pick.ref);
        if (it != mySketchSelection.end()) mySketchSelection.erase(it);
        else mySketchSelection.push_back(*press.pick.ref);
    } else if (press.pick.constraint >= 0) {
        if (!mySketchSelectedConstraints.erase(press.pick.constraint))
            mySketchSelectedConstraints.insert(press.pick.constraint);
    } else {
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
    }
    updateSketchDisplay();
}

/// A box (points and elements entirely inside) or a polygon (inside or
/// touching) drawn in the sketch: the new selection.
void MainWindow::sketchRegion(const std::vector<QPoint>& corners, bool box) {
    DLOG_SLOW("MainWindow::sketchRegion");
    if (!mySketching) return;
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    QPolygonF polygon;
    for (const QPoint& c : corners) polygon << QPointF(c);
    auto pixel = [this](const gp_Pnt2d& p) { return QPointF(myViewer->pixelOf(sketch::toSpace(mySketch, p))); };
    auto inside = [&](const QPointF& q) { return polygon.containsPoint(q, Qt::OddEvenFill); };
    auto add = [this](const sketch::Ref& r) {
        if (std::find(mySketchSelection.begin(), mySketchSelection.end(), r) == mySketchSelection.end())
            mySketchSelection.push_back(r);
    };
    for (const auto& [ref, at] : sketch::snapPoints(mySketch))
        if (ref.element >= 0 && inside(pixel(at))) add(ref);
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        if (mySketch.elements[i].type == sketch::Element::Type::Point) continue;  // its point: above
        constexpr int kSamples = 64;
        std::vector<QPointF> samples;
        for (int k = 0; k <= kSamples; ++k) samples.push_back(pixel(sketch::pointOn(mySketch.elements[i], double(k) / kSamples)));
        bool all = true, some = false;
        for (const QPointF& q : samples) {
            if (inside(q)) some = true;
            else all = false;
        }
        if (!box && !some)  // a side of the polygon crossing the curve
            for (int k = 0; k < kSamples && !some; ++k)
                for (int j = 0; j < polygon.size() && !some; ++j)
                    some = QLineF(samples[k], samples[k + 1]).intersects(QLineF(polygon[j], polygon[(j + 1) % polygon.size()]),
                                                                       nullptr) == QLineF::BoundedIntersection;
        if (box ? all : some) add(sketch::Ref{i, sketch::Ref::Part::Curve});
    }
    updateSketchDisplay();
}

bool MainWindow::addSplineNode(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::addSplineNode");
    const SketchPick pick = sketchPick(pixel);
    if (pick.constraint < 0 && pick.ref && pick.ref->element >= 0 &&
        mySketch.elements[pick.ref->element].type == sketch::Element::Type::Spline) {
        const int element = pick.ref->element;
        const sketch::Element& e = mySketch.elements[element];
        const int n = int(e.points.size()), at = sketch::splinePointIndex(mySketch, *pick.ref);
        if (e.bezier) {  // a path: a node where the curve is double-clicked (its shape kept), or a piece out of an end
            gp_Pnt2d point;
            int atEnd = -1;
            if (pick.ref->part == sketch::Ref::Part::Curve) {
                if (!sketchPlanePoint(pixel, point)) return false;
            } else if (at == 0 || at == n - 1) {
                const gp_Pnt2d end = e.points[size_t(at)], handle = e.points[size_t(at == 0 ? 1 : n - 2)];
                const gp_Pnt2d next = e.points[size_t(at == 0 ? 3 : n - 4)];
                gp_Vec2d away(handle, end);
                if (away.Magnitude() < 1e-12) away = gp_Vec2d(next, end);
                if (away.Magnitude() < 1e-12) return false;
                point = end.Translated(away.Normalized() * end.Distance(next) * 0.5);
                atEnd = at == 0 ? 0 : 1;
            } else {
                return false;
            }
            pushSketchUndo();
            const int index = sketch::insertBezierNode(mySketch, element, point, atEnd);
            if (index < 0) return false;
            sketch::solve(mySketch);
            const int count = int(mySketch.elements[element].points.size());
            sketch::Ref added{element, index == 0 ? sketch::Ref::Part::Start : index == count - 1 ? sketch::Ref::Part::End
                                                                                                  : sketch::Ref::Part::Pole};
            if (added.part == sketch::Ref::Part::Pole) added.index = index;
            mySketchSelection = {added};
            mySketchSelectedConstraints.clear();
            dlog::write("sketch", QString("path node added at %1").arg(index));
            sketchChanged();
            return true;
        }
        int index = -1;
        gp_Pnt2d point;
        if (pick.ref->part == sketch::Ref::Part::Curve) {
            if (!sketchPlanePoint(pixel, point)) return false;
            if (const Handle(Geom2d_Curve) c = sketch::curve2dOf(e); !c.IsNull()) {  // on the curve itself
                Geom2dAPI_ProjectPointOnCurve foot(point, c);
                if (foot.NbPoints() > 0) point = foot.NearestPoint();
            }
            index = sketch::splineInsertIndex(mySketch, element, point);
        } else if (at == 0 || at == n - 1) {  // an end: one more point beyond it
            const gp_Pnt2d end = e.points[size_t(at)], next = e.points[size_t(at == 0 ? 1 : n - 2)];
            point = end.Translated(gp_Vec2d(next, end) * 0.5);
            index = at == 0 ? 0 : n;
        }
        if (index < 0) return false;
        pushSketchUndo();
        sketch::insertSplinePoint(mySketch, element, index, point);
        sketch::solve(mySketch);
        mySketchSelection = {sketch::Ref{element, index == 0 ? sketch::Ref::Part::Start
                                                  : index == n ? sketch::Ref::Part::End
                                                               : sketch::Ref::Part::Pole}};
        if (index != 0 && index != n) mySketchSelection.front().index = index;
        mySketchSelectedConstraints.clear();
        dlog::write("sketch", QString("spline point added at %1").arg(index));
        sketchChanged();
        return true;
    }
    return false;
}

/// Double click (no tool) on a dimension's value or an anchor's symbol: edited.
void MainWindow::sketchDoubleClicked(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::sketchDoubleClicked");
    if (mySketchTool == SketchTool::Node) return;  // (its press added the node already)
    if (!mySketching || mySketchTool != SketchTool::None) {
        sketchClicked(pixel);  // a click like the others for the tools
        return;
    }
    mySketchPress.reset();
    const SketchPick pick = sketchPick(pixel);
    // A spline: a point added where the curve is double-clicked, or after the end double-clicked (then selected,
    // to be dragged).
    if (addSplineNode(pixel)) return;
    if (pick.constraint < 0) return;
    mySketchSelectedConstraints.clear();
    dlog::write("sketch", QString("double click on constraint %1").arg(pick.constraint));
    editSketchConstraint(pick.constraint);
}

/// Del: the selected elements go (with their constraints), and the selected
/// constraints; a selected point loses its coincidences.
/// A sketch element's name: its type and its number among those of its type.
QString MainWindow::sketchElementName(int element) const {
    if (element < 0) return "Origin";
    if (element >= int(mySketch.elements.size())) return QString();
    using T = sketch::Element::Type;
    const T type = mySketch.elements[element].type;
    int number = 0;
    for (int i = 0; i <= element; ++i)
        if (mySketch.elements[i].type == type) ++number;
    QString name;
    switch (type) {
        case T::Segment: name = "Segment"; break;
        case T::Arc: name = "Arc"; break;
        case T::Circle: name = "Circle"; break;
        case T::Curve: name = "Projected curve"; break;
        case T::Point: name = "Point"; break;
        case T::Ellipse: name = "Ellipse"; break;
        case T::Spline:
            name = mySketch.elements[element].bezier ? "Path" : mySketch.elements[element].interpolate ? "Spline" : "B-spline";
            break;
    }
    return QString("%1 %2").arg(name).arg(number);
}

/// A point's or a curve's name ("Segment 1 end").
QString MainWindow::sketchRefName(const sketch::Ref& ref) const {
    if (ref.element < 0) return "Origin";
    const QString element = sketchElementName(ref.element);
    const bool point = ref.element < int(mySketch.elements.size()) &&
                       mySketch.elements[ref.element].type == sketch::Element::Type::Point;
    switch (ref.part) {
        case sketch::Ref::Part::Curve: return element;
        case sketch::Ref::Part::Start: return point ? element : element + (mySketch.elements[ref.element].type ==
                                                                          sketch::Element::Type::Ellipse ? " vertex" : " start");
        case sketch::Ref::Part::End: return element + " end";
        case sketch::Ref::Part::Center: return element + " center";
        case sketch::Ref::Part::Pole:
            if (mySketch.elements[ref.element].bezier)  // a path: its nodes, and their handles
                return ref.index % 3 == 0 ? element + QString(" node %1").arg(ref.index / 3 + 1)
                                          : element + QString(" handle of node %1").arg((ref.index % 3 == 1 ? ref.index - 1 : ref.index + 1) / 3 + 1);
            return element + QString(" point %1").arg(ref.index + 1);
    }
    return element;
}

sketch::Ref MainWindow::sketchTreeRef(QTreeWidgetItem* item) const {
    sketch::Ref ref;
    ref.element = item->data(0, kSkElement).toInt();
    ref.part = sketch::Ref::Part(item->data(0, kSkPart).toInt());
    ref.index = item->data(0, kSkIndex).toInt();
    return ref;
}

/// The sketch's tree: rebuilt when the sketch's elements or constraints change,
/// its selection following the sketch's (or the constraint tool's picks).
void MainWindow::syncSketchTree() {
    if (!mySketchTree || !mySketching) return;
    using C = sketch::Constraint::Type;
    using T = sketch::Element::Type;
    using P = sketch::Ref::Part;
    auto constraintText = [this](int i) {
        const sketch::Constraint& c = mySketch.constraints[i];
        QStringList refs{sketchRefName(c.first)};
        if (constraintArity(c.type) > 1) refs << sketchRefName(c.second);
        QString text = constraintName(c.type);
        if (c.type >= C::Distance && c.type <= C::Angle)
            text += " " + NumberEdit::format(c.value) + (c.type == C::Angle ? QString("°") : QString());
        if (c.type == C::Anchor)
            text += QString(" (%1, %2)").arg(NumberEdit::format(c.target.X()), NumberEdit::format(c.target.Y()));
        text += ": " + refs.join(", ");
        if (c.measure) text += " (measure)";
        return text;
    };
    // Rebuilt only when what it shows changes.
    QString key;
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        const auto& e = mySketch.elements[i];
        key += QString("e%1,%2,%3,%4;").arg(int(e.type)).arg(e.auxiliary).arg(e.points.size()).arg(e.interpolate);
    }
    for (int i = 0; i < int(mySketch.constraints.size()); ++i) key += constraintText(i) + ";";
    const QSignalBlocker block(mySketchTree);
    if (key != mySketchTreeKey) {
        mySketchTreeKey = key;
        std::set<int> expanded;  // elements whose points are shown
        for (int i = 0; i < mySketchTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* group = mySketchTree->topLevelItem(i);
            for (int j = 0; j < group->childCount(); ++j)
                if (group->child(j)->isExpanded()) expanded.insert(group->child(j)->data(0, kSkElement).toInt());
        }
        mySketchTree->clear();
        auto refItem = [this](QTreeWidgetItem* parent, const sketch::Ref& ref, const QString& text) {
            auto* item = new QTreeWidgetItem(parent, {text});
            item->setData(0, kSkKind, 0);
            item->setData(0, kSkElement, ref.element);
            item->setData(0, kSkPart, int(ref.part));
            item->setData(0, kSkIndex, ref.index);
            return item;
        };
        auto group = [this](const QString& text) {
            auto* item = new QTreeWidgetItem(mySketchTree, {text});
            item->setData(0, kSkKind, 2);
            item->setFlags(Qt::ItemIsEnabled);
            QFont f = item->font(0);
            f.setBold(true);
            item->setFont(0, f);
            item->setExpanded(true);
            return item;
        };
        QTreeWidgetItem* elements = group("Elements");
        refItem(elements, sketch::Ref{-1, P::Start, 0}, "Origin")->setIcon(0, icons::shapeType(PrimKind::Point));
        for (int i = 0; i < int(mySketch.elements.size()); ++i) {
            const auto& e = mySketch.elements[i];
            const bool point = e.type == T::Point;
            QTreeWidgetItem* item = refItem(elements, sketch::Ref{i, point ? P::Start : P::Curve, 0},
                                            sketchElementName(i) + (e.auxiliary ? " (auxiliary)" : ""));
            item->setIcon(0, icons::shapeType(point ? PrimKind::Point : PrimKind::Edge));
            std::vector<sketch::Ref> points;
            switch (e.type) {
                case T::Segment:
                case T::Curve: points = {{i, P::Start, 0}, {i, P::End, 0}}; break;
                case T::Arc: points = {{i, P::Center, 0}, {i, P::Start, 0}, {i, P::End, 0}}; break;
                case T::Circle: points = {{i, P::Center, 0}}; break;
                case T::Ellipse: points = {{i, P::Center, 0}, {i, P::Start, 0}}; break;
                case T::Spline:
                    for (int k = 0; k < int(e.points.size()); ++k)
                        points.push_back(k == 0 ? sketch::Ref{i, P::Start, 0}
                                         : k + 1 == int(e.points.size()) ? sketch::Ref{i, P::End, 0}
                                                                         : sketch::Ref{i, P::Pole, k});
                    break;
                case T::Point: break;
            }
            for (const sketch::Ref& r : points) {
                QString name = sketchRefName(r);
                name = name.mid(sketchElementName(i).size() + 1);  // "end", "center"...
                refItem(item, r, name.isEmpty() ? sketchRefName(r) : name)->setIcon(0, icons::shapeType(PrimKind::Point));
            }
            item->setExpanded(expanded.count(i) > 0);
        }
        QTreeWidgetItem* constraints = group("Constraints");
        QTreeWidgetItem* dimensions = group("Dimensions");
        for (int i = 0; i < int(mySketch.constraints.size()); ++i) {
            const C type = mySketch.constraints[i].type;
            const bool dimension = type >= C::Distance && type <= C::Angle;
            auto* item = new QTreeWidgetItem(dimension ? dimensions : constraints, {constraintText(i)});
            item->setData(0, kSkKind, 1);
            item->setData(0, kSkConstraint, i);
            item->setForeground(0, mySketch.constraints[i].measure ? QColor(90, 110, 140) : QColor(20, 110, 40));
        }
        constraints->setHidden(constraints->childCount() == 0);
        dimensions->setHidden(dimensions->childCount() == 0);
    }
    // The selection: the sketch's, or the constraint tool's picks.
    const bool picking = mySketchTool >= SketchTool::Coincident;
    const std::vector<sketch::Ref>& refs = picking ? mySketchPicks : mySketchSelection;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        const int kind = it->data(0, kSkKind).toInt();
        bool selected = false;
        if (kind == 0) selected = std::find(refs.begin(), refs.end(), sketchTreeRef(it)) != refs.end();
        else if (kind == 1) selected = !picking && mySketchSelectedConstraints.count(it->data(0, kSkConstraint).toInt());
        if (it->isSelected() != selected) it->setSelected(selected);
        for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
    };
    for (int i = 0; i < mySketchTree->topLevelItemCount(); ++i) walk(mySketchTree->topLevelItem(i));
}

/// Selected in the sketch's tree (no tool): the sketch's selection.
void MainWindow::sketchTreeSelectionChanged() {
    if (!mySketching || mySketchTool != SketchTool::None) return;  // tools: sketchTreeClicked
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    for (QTreeWidgetItem* it : mySketchTree->selectedItems()) {
        const int kind = it->data(0, kSkKind).toInt();
        if (kind == 0) {
            const sketch::Ref ref = sketchTreeRef(it);
            if (std::find(mySketchSelection.begin(), mySketchSelection.end(), ref) == mySketchSelection.end())
                mySketchSelection.push_back(ref);
        } else if (kind == 1) {
            mySketchSelectedConstraints.insert(it->data(0, kSkConstraint).toInt());
        }
    }
    updateSketchDisplay();
}

/// A click in the sketch's tree with a tool: like a click on that point or curve
/// in the view (a constraint's pick, auxiliary).
void MainWindow::sketchTreeClicked(QTreeWidgetItem* item) {
    if (!mySketching || mySketchTool == SketchTool::None) return;
    if (item->data(0, kSkKind).toInt() != 0) {
        updateSketchDisplay();
        return;
    }
    const sketch::Ref ref = sketchTreeRef(item);
    if (mySketchTool == SketchTool::Auxiliary) {
        if (ref.part == sketch::Ref::Part::Curve && ref.element >= 0) setSketchAuxiliary({ref.element});
    } else if (mySketchTool >= SketchTool::Coincident) {
        auto it = std::find(mySketchPicks.begin(), mySketchPicks.end(), ref);
        if (it != mySketchPicks.end()) mySketchPicks.erase(it);
        else mySketchPicks.push_back(ref);
        updateSketchStatus();
        tryConstraint();
    }
    updateSketchDisplay();
}

void MainWindow::deleteSketchSelection() {
    DLOG_SLOW("MainWindow::deleteSketchSelection");
    if (mySketchSelection.empty() && mySketchSelectedConstraints.empty()) return;
    pushSketchUndo();
    // A spline's selected points (and nothing else selected on it): removed from it, the last ones first (two at
    // least are left).
    {
        std::vector<std::pair<int, int>> splinePoints;  // element, point number
        for (const sketch::Ref& r : mySketchSelection)
            if (r.part != sketch::Ref::Part::Curve)
                if (const int at = sketch::splinePointIndex(mySketch, r); at >= 0) splinePoints.emplace_back(r.element, at);
        std::sort(splinePoints.rbegin(), splinePoints.rend());
        bool any = false;
        for (const auto& [element, at] : splinePoints)
            if (mySketch.elements[size_t(element)].bezier) any = sketch::removeBezierNode(mySketch, element, at) || any;  // (a handle: not)
            else any = sketch::removeSplinePoint(mySketch, element, at) || any;
        if (any) {
            sketch::solve(mySketch);
            mySketchSelection.clear();
            mySketchSelectedConstraints.clear();
            mySketchHover.reset();
            sketchChanged();
            return;
        }
    }
    std::set<int> constraints = mySketchSelectedConstraints, elements;
    for (const sketch::Ref& r : mySketchSelection) {
        // A curve, or a point element (the Point tool's: its point is all of it): deleted.
        if (r.part == sketch::Ref::Part::Curve ||
            (r.element >= 0 && r.element < int(mySketch.elements.size()) &&
             mySketch.elements[size_t(r.element)].type == sketch::Element::Type::Point)) {
            elements.insert(r.element);
            continue;
        }
        for (int i = 0; i < int(mySketch.constraints.size()); ++i) {
            const sketch::Constraint& c = mySketch.constraints[i];
            if (c.type == sketch::Constraint::Type::Coincident && (c.first == r || c.second == r)) constraints.insert(i);
        }
    }
    for (auto it = constraints.rbegin(); it != constraints.rend(); ++it)
        if (*it < int(mySketch.constraints.size())) mySketch.constraints.erase(mySketch.constraints.begin() + *it);
    for (auto it = elements.rbegin(); it != elements.rend(); ++it) sketch::removeElement(mySketch, *it);
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    mySketchHover.reset();
    sketchChanged();
}

/// Keys while sketching: Esc stops what is being drawn (or picked), then leaves
/// the tool, then empties the selection; Return finishes the sketch; Ctrl+Z
/// undoes the last change of the sketch; Del deletes the sketch's selection.
/// Other shortcuts are off (their actions are disabled).
bool MainWindow::handleSketchKey(QEvent* event) {
    DLOG_SLOW("MainWindow::handleSketchKey");
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::ShortcutOverride) return false;
    auto* key = static_cast<QKeyEvent*>(event);
    if (QApplication::activeModalWidget() || QApplication::activeWindow() != this) return false;
    const QKeyCombination combo = key->keyCombination();
    const int k = key->key();
    const bool undo = combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Z);
    const bool redo = combo == QKeyCombination(Qt::ControlModifier, Qt::Key_Y) ||
                      combo == QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier, Qt::Key_Z);
    // Shift+C / Shift+S / Shift+Y (as in Inkscape): the selected path nodes made corner / smooth / symmetric.
    const bool nodeKind = key->modifiers() == Qt::ShiftModifier && (k == Qt::Key_C || k == Qt::Key_S || k == Qt::Key_Y) &&
                          std::any_of(mySketchSelection.begin(), mySketchSelection.end(), [this](const sketch::Ref& r) {
                              return r.element >= 0 && r.part != sketch::Ref::Part::Curve &&
                                     sketch::bezierNode(mySketch.elements[size_t(r.element)], sketch::splinePointIndex(mySketch, r)) >= 0;
                          });
    if (nodeKind) {
        if (event->type() == QEvent::ShortcutOverride) {
            event->accept();
            return true;
        }
        using N = sketch::Element::Node;
        const N kind = k == Qt::Key_C ? N::Corner : k == Qt::Key_S ? N::Smooth : N::Symmetric;
        pushSketchUndo();
        for (const sketch::Ref& r : mySketchSelection) {
            if (r.element < 0 || r.part == sketch::Ref::Part::Curve) continue;
            sketch::Element& e = mySketch.elements[size_t(r.element)];
            const int at = sketch::splinePointIndex(mySketch, r), node = sketch::bezierNode(e, at);
            if (node < 0) continue;
            e.nodes.resize((e.points.size() - 1) / 3 + 1, N::Corner);
            e.nodes[size_t(node)] = kind;
            // Its handles aligned at once (through the node, each its own length; symmetric: their mean).
            const int n = int(e.points.size());
            if (kind != N::Corner && at > 0 && at < n - 1) {
                const gp_Pnt2d p = e.points[size_t(at)];
                gp_Vec2d in(e.points[size_t(at - 1)], p), out(p, e.points[size_t(at + 1)]);
                gp_Vec2d dir = in.Magnitude() > 1e-12 ? in.Normalized() : gp_Vec2d(0, 0);
                if (out.Magnitude() > 1e-12) dir += out.Normalized();
                if (dir.Magnitude() > 1e-12) {
                    dir.Normalize();
                    double a = in.Magnitude(), b = out.Magnitude();
                    if (kind == N::Symmetric) a = b = (a + b) / 2;
                    e.points[size_t(at - 1)] = p.Translated(-dir * a);
                    e.points[size_t(at + 1)] = p.Translated(dir * b);
                }
            }
        }
        sketch::solve(mySketch);
        dlog::write("sketch", QString("path nodes made %1").arg(k == Qt::Key_C ? "corner" : k == Qt::Key_S ? "smooth" : "symmetric"));
        sketchChanged();
        return true;
    }
    const bool ours = k == Qt::Key_Escape || k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Delete || undo || redo;
    if (!ours) return false;
    if (event->type() == QEvent::ShortcutOverride) {  // the key comes as a key press
        event->accept();
        return true;
    }
    if (k == Qt::Key_Escape) {
        sketchEscape();
    } else if (k == Qt::Key_Return || k == Qt::Key_Enter) {
        // Ends what is being drawn (a spline is made, a chain of segments stops), never the sketch
        // (Finish does).
        if ((mySketchTool == SketchTool::Spline || mySketchTool == SketchTool::BSpline || mySketchTool == SketchTool::Bezier) &&
            !mySketchClicks.empty()) {
            // The point under the cursor is the last one (Esc / a right click: without it); then made, and a new
            // one can start.
            if (mySketchCursor && myViewer->rect().contains(myViewer->mapFromGlobal(QCursor::pos()))) {
                sketchClicked(cursorPixel());
                sketchReleased(cursorPixel());
            }
            finishSketchSpline();
            sketchEndChain();
            setSketchTool(SketchTool::None);  // (made: the tool is left)
        }
        else if (!mySketchClicks.empty() || !mySketchPicks.empty())
            sketchEscape();
    } else if (k == Qt::Key_Delete) {
        // In the study's tree: its selected objects (not the sketch being edited); elsewhere the sketch's selection.
        QWidget* focus = QApplication::focusWidget();
        if (focus && (focus == myTree || myTree->isAncestorOf(focus)) && !myTree->visibleRegion().isEmpty()) deleteSelection();
        else deleteSketchSelection();
    } else if (undo && [this] {
                   if (myCommitPending) commitUndoStep();  // (an eye just clicked: its step first)
                   return !mySketchUndoOrder.empty() && mySketchUndoOrder.back() == 'T';
               }()) {
        // The study's last change (made while sketching): undone; the sketch as it is.
        mySketchUndoOrder.pop_back();
        mySketchRedoOrder.push_back('T');
        const qint64 edited = mySketchEdited ? mySketchEdited->uid : 0;
        do {  // (the selections made since: undone with it)
            myLastUndoChangedContent = false;
            MainWindow::undo();
        } while (!myLastUndoChangedContent && !myUndoSteps.empty());
        mySketchEdited = edited ? partByUid(edited) : nullptr;
        if (QTreeWidgetItem* it = mySketchEdited ? itemFor(mySketchEdited) : nullptr) {  // (the tree was made again)
            it->setData(0, Qt::UserRole + 41, true);
            applyRemakeStyle(it, mySketchEdited);
        }
        updateVisibility();
        updateSketchDisplay();
    } else if (redo) {  // what Ctrl+Z undid, in its order
        if (myCommitPending) commitUndoStep();
        if (mySketchRedoOrder.empty()) return true;
        const char kind = mySketchRedoOrder.back();
        mySketchRedoOrder.pop_back();
        if (kind == 'T') {
            const qint64 edited = mySketchEdited ? mySketchEdited->uid : 0;
            do {
                myLastRedoChangedContent = false;
                MainWindow::redo();
            } while (!myLastRedoChangedContent && !myRedoSteps.empty());
            mySketchUndoOrder.push_back('T');
            mySketchEdited = edited ? partByUid(edited) : nullptr;
            if (QTreeWidgetItem* it = mySketchEdited ? itemFor(mySketchEdited) : nullptr) {
                it->setData(0, Qt::UserRole + 41, true);
                applyRemakeStyle(it, mySketchEdited);
            }
            updateVisibility();
            updateSketchDisplay();
        } else if (!mySketchRedo.empty()) {
            mySketchUndo.push_back(mySketch);
            mySketchUndoOrder.push_back('S');
            mySketch = mySketchRedo.back();
            mySketchRedo.pop_back();
            mySketchClicks.clear();
            mySketchSelection.clear();
            mySketchSelectedConstraints.clear();
            mySketchHover.reset();
            sketchChanged();
        }
    } else if (undo && !mySketchUndo.empty()) {
        if (!mySketchUndoOrder.empty()) mySketchUndoOrder.pop_back();
        mySketchRedo.push_back(mySketch);
        mySketchRedoOrder.push_back('S');
        mySketch = mySketchUndo.back();
        mySketchUndo.pop_back();
        mySketchClicks.clear();
        mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
        mySketchChainStart.reset();
        mySketchPicks.clear();
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        mySketchHover.reset();
        sketchChanged();
    }
    return true;
}

/// Esc or a right click: stops what is being drawn (or picked), else leaves the
/// tool, else empties the selection.
void MainWindow::sketchEscape() {
    DLOG_SLOW("MainWindow::sketchEscape");
    if (!mySketching) return;
    if (!mySketchClicks.empty() || !mySketchPicks.empty()) {
        finishSketchSpline();  // a spline: made with its points so far
        sketchEndChain();
        // Something drawn ends (a chain of segments, a spline): the tool is left.
        if (mySketchTool >= SketchTool::Point && mySketchTool <= SketchTool::Bezier) setSketchTool(SketchTool::None);
    }
    else if (mySketchTool != SketchTool::None) setSketchTool(SketchTool::None);
    else {
        mySketchSelection.clear();
        mySketchSelectedConstraints.clear();
        updateSketchDisplay();
    }
}

/// The element being drawn (or the line, or the picks) stops.
void MainWindow::sketchEndChain() {
    DLOG_SLOW("MainWindow::sketchEndChain");
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchChainStart.reset();
    mySketchPicks.clear();
    updateSketchDisplay();
}

/// The sketch while editing, in the active view: its elements (in the lines'
/// color, their ends as points), the constraints' symbols, the element being
/// drawn and the cursor (magenta), what is selected or picked (the selection's
/// color), what is under the cursor (hover color).
void MainWindow::updateSketchDisplay() {
    DLOG_SLOW("MainWindow::updateSketchDisplay");
    syncSketchTree();
    const auto& ctx = myViewer->context();
    for (Handle(AIS_InteractiveObject)& o : mySketchShown) ctx->Remove(o, Standard_False);
    mySketchShown.clear();
    mySketchLabelPixels.clear();
    mySketchDimensionBoxes.clear();
    if (!mySketching) {
        ctx->UpdateCurrentViewer();
        return;
    }
    auto show = [&](const TopoDS_Shape& shape, const Quantity_Color& color, double extraWidth, bool dashed = false) {
        Handle(AIS_Shape) ais = new AIS_Shape(shape);
        ais->SetColor(color);
        ais->SetWidth(gEdgeWidth + extraWidth);
        if (dashed) {
            Handle(Prs3d_LineAspect) line = new Prs3d_LineAspect(color, Aspect_TOL_DASH, gEdgeWidth + extraWidth);
            line->Aspect()->SetLinePattern(kAuxiliaryPattern);
            ais->Attributes()->SetWireAspect(line);
        }
        ais->Attributes()->SetPointAspect(pointAspect(color));
        ctx->Display(ais, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(ais, Graphic3d_ZLayerId_Topmost);
        myViewer->showOnlyHere(ais);
        mySketchShown.push_back(ais);
    };
    BRep_Builder builder;
    auto compound = [&] {
        TopoDS_Compound c;
        builder.MakeCompound(c);
        return c;
    };
    auto shapeOf = [&](const sketch::Ref& r) -> TopoDS_Shape {
        if (r.part == sketch::Ref::Part::Curve) return sketch::edgeOf(mySketch, mySketch.elements[r.element]);
        return BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, sketch::pointOf(mySketch, r))).Shape();
    };
    // The elements and their points: green once the constraints fix them
    // completely, in the lines' color while they can still move.
    TopoDS_Compound drawing = compound(), fixed = compound(), drawingAux = compound(), fixedAux = compound();
    const bool known = mySketchFixed.elements.size() == mySketch.elements.size();
    for (int i = 0; i < int(mySketch.elements.size()); ++i) {
        const TopoDS_Shape edge = sketch::edgeOf(mySketch, mySketch.elements[i]);
        const bool aux = mySketch.elements[i].auxiliary, isFixed = known && mySketchFixed.elements[i];
        if (!edge.IsNull()) builder.Add(isFixed ? (aux ? fixedAux : fixed) : (aux ? drawingAux : drawing), edge);
    }
    for (const auto& [ref, p] : sketch::snapPoints(mySketch)) {
        if (ref.element >= 0 && ref.part == sketch::Ref::Part::Pole && mySketch.elements[size_t(ref.element)].bezier &&
            ref.index % 3 != 0)
            continue;  // a path's handle: a ring at the end of its line (below)
        builder.Add(known && mySketchFixed.point(ref) ? fixed : drawing,
                    BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, p)).Shape());
    }
    // Paths: each node's handles, a gray line from the node ending in a ring.
    {
        TopoDS_Compound handles = compound(), knobs = compound();
        for (const sketch::Element& e : mySketch.elements) {
            if (e.type != sketch::Element::Type::Spline || !e.bezier) continue;
            for (int k = 0; k < int(e.points.size()); ++k) {
                if (k % 3 == 0) continue;
                const int node = k % 3 == 1 ? k - 1 : k + 1;
                if (node >= int(e.points.size()) || e.points[size_t(k)].Distance(e.points[size_t(node)]) < 1e-12) continue;
                builder.Add(handles, BRepBuilderAPI_MakeEdge(sketch::toSpace(mySketch, e.points[size_t(node)]),
                                                             sketch::toSpace(mySketch, e.points[size_t(k)])).Shape());
                builder.Add(knobs, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, e.points[size_t(k)])).Shape());
            }
        }
        const Quantity_Color gray(0.36, 0.39, 0.46, Quantity_TOC_RGB);
        show(handles, gray, 0);
        if (TopoDS_Iterator(knobs).More()) {
            Handle(AIS_Shape) rings = new AIS_Shape(knobs);
            rings->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O, gray, 2.5));
            ctx->Display(rings, AIS_WireFrame, -1, Standard_False);
            ctx->SetZLayer(rings, Graphic3d_ZLayerId_Topmost);
            myViewer->showOnlyHere(rings);
            mySketchShown.push_back(rings);
        }
    }
    show(drawing, occColor(gTheme.lines), 0.5);
    show(fixed, kSketchFixedColor, 0.5);
    show(drawingAux, occColor(gTheme.lines), 0.5, true);
    show(fixedAux, kSketchFixedColor, 0.5, true);
    // Hover, then the selection / picks over it.
    // (auxiliary curves stay dashed).
    auto showRefs = [&](const std::vector<sketch::Ref>& refs, const Quantity_Color& color) {
        TopoDS_Compound plain = compound(), dashed = compound();
        for (const sketch::Ref& r : refs) {
            const bool aux = r.part == sketch::Ref::Part::Curve && r.element >= 0 && mySketch.elements[r.element].auxiliary;
            const TopoDS_Shape shape = shapeOf(r);
            if (!shape.IsNull()) builder.Add(aux ? dashed : plain, shape);
        }
        show(plain, color, 1.5);
        show(dashed, color, 1.5, true);
    };
    if (mySketchHover && mySketchHover->ref) showRefs({*mySketchHover->ref}, occColor(gTheme.hover));
    const std::vector<sketch::Ref>& chosen = mySketchTool >= SketchTool::Coincident ? mySketchPicks : mySketchSelection;
    if (!chosen.empty()) showRefs(chosen, occColor(gTheme.channels[myActiveChannel]));
    // The constraints' symbols, next to their curves (a point on a curve: at the point).
    const double step = myViewer->view()->Convert(int(18 * myViewer->devicePixelRatioF()));
    std::map<int, int> count;  // symbols already next to each element
    auto label = [&](int constraint, const gp_Pnt2d& at, const QString& text, bool selected) {
        Handle(AIS_TextLabel) l = new AIS_TextLabel();
        l->SetText(TCollection_ExtendedString(text.toUtf8().constData(), Standard_True));
        l->SetPosition(sketch::toSpace(mySketch, at));
        l->SetFont("DejaVu Sans");
        l->SetHeight(17 * myViewer->devicePixelRatioF());
        l->SetFontAspect(Font_FA_Bold);
        l->SetHJustification(Graphic3d_HTA_CENTER);
        l->SetVJustification(Graphic3d_VTA_CENTER);
        l->SetColor(selected ? occColor(gTheme.channels[myActiveChannel])
                    : mySketchHover && mySketchHover->constraint == constraint ? occColor(gTheme.hover)
                                                                               : kSketchConstraintColor);
        ctx->Display(l, 0, -1, Standard_False);
        ctx->SetZLayer(l, Graphic3d_ZLayerId_Topmost);
        myViewer->showOnlyHere(l);
        mySketchShown.push_back(l);
        mySketchLabelPixels.push_back({constraint, myViewer->pixelOf(sketch::toSpace(mySketch, at))});
    };
    for (int i = 0; i < int(mySketch.constraints.size()); ++i) {
        const sketch::Constraint& c = mySketch.constraints[i];
        const bool selected = mySketchSelectedConstraints.count(i) > 0;
        const QString symbol = constraintSymbol(c.type);
        if (sketch::isDimension(c.type)) {
            const Quantity_Color color = selected ? occColor(gTheme.channels[myActiveChannel])
                                         : mySketchHover && mySketchHover->constraint == i ? occColor(gTheme.hover)
                                         : c.measure ? kSketchMeasureColor
                                                     : kSketchConstraintColor;
            const Handle(PrsDim_Dimension) dim = sketchDimension(c, color);
            if (dim.IsNull()) continue;
            ctx->Display(dim, 0, -1, Standard_False);
            ctx->SetZLayer(dim, Graphic3d_ZLayerId_Topmost);
            myViewer->showOnlyHere(dim);
            mySketchShown.push_back(dim);
            mySketchLabelPixels.push_back({i, myViewer->pixelOf(dim->GetTextPosition())});
            // Its value's box (screen text, 16 px high): a click anywhere on it picks
            // the dimension, before anything else.
            {
                const double ratio = myViewer->devicePixelRatioF();
                const double shown = c.measure ? sketch::measured(mySketch, c) : c.value;
                const int chars = QString::asprintf("%.6g", shown).size();
                const QPointF center = myViewer->pixelOf(dim->GetTextPosition());
                const double w = (chars * 10 + 16) * ratio, h = 26 * ratio;
                mySketchDimensionBoxes.push_back({i, QRectF(center.x() - w / 2, center.y() - h / 2, w, h)});
            }
            continue;
        }
        if (c.type == sketch::Constraint::Type::Anchor) {
            const gp_Pnt2d p = sketch::pointOf(mySketch, c.first);
            label(i, gp_Pnt2d(p.X() - step * 0.7, p.Y() - step * 0.7), symbol, selected);
            continue;
        }
        if (c.type == sketch::Constraint::Type::Coincident) {
            if (c.second.isPoint()) continue;  // two points: they are one
            const gp_Pnt2d p = sketch::pointOf(mySketch, c.first);
            label(i, gp_Pnt2d(p.X() + step * 0.7, p.Y() + step * 0.7), symbol, selected);
            continue;
        }
        std::vector<int> elements{c.first.element};
        if (constraintArity(c.type) == 2) elements.push_back(c.second.element);
        for (int index : elements) {
            if (index < 0 || index >= int(mySketch.elements.size())) continue;
            const sketch::Element& e = mySketch.elements[index];
            const double t = e.type == sketch::Element::Type::Circle ? 0.125 : 0.5;
            const gp_Pnt2d at = sketch::pointOn(e, t);
            // Off the curve (to its left, or outside a circle), then along it.
            const gp_Pnt2d ahead = sketch::pointOn(e, std::min(1.0, t + 0.01));
            const gp_Pnt2d behind = sketch::pointOn(e, std::max(0.0, t - 0.01));
            gp_Vec2d tangent(behind, ahead);
            if (tangent.Magnitude() < 1e-15) continue;
            tangent.Normalize();
            gp_Vec2d normal(-tangent.Y(), tangent.X());
            if (e.type != sketch::Element::Type::Segment) normal = gp_Vec2d(e.c, at).Normalized();
            const int k = count[index]++;
            const gp_Pnt2d place = at.Translated(normal * step + tangent * (1.5 * step * k));
            label(i, place, symbol, selected);
        }
    }
    // The element being drawn, up to the cursor.
    if (mySketchCursor) {
        using E = sketch::Element;
        const gp_Pnt2d c = *mySketchCursor;
        TopoDS_Compound rubber = compound();
        E e;
        bool element = false;
        if ((mySketchTool == SketchTool::Segment || mySketchTool == SketchTool::Arc) && mySketchClicks.size() == 1) {
            e.type = E::Type::Segment;  // an arc: start to end, before its third point
            e.a = mySketchClicks[0];
            e.b = c;
            element = true;
        } else if (mySketchTool == SketchTool::Arc && mySketchClicks.size() == 2) {
            element = sketch::arcThrough(mySketchClicks[0], mySketchClicks[1], c, e);
        } else if (mySketchTool == SketchTool::Circle && mySketchClicks.size() == 1) {
            e.type = E::Type::Circle;
            e.c = mySketchClicks[0];
            e.r = mySketchClicks[0].Distance(c);
            element = true;
        } else if (mySketchTool == SketchTool::Rectangle && mySketchClicks.size() == 1) {
            const gp_Pnt2d p0 = mySketchClicks[0];
            const gp_Pnt2d corners[4] = {p0, gp_Pnt2d(c.X(), p0.Y()), c, gp_Pnt2d(p0.X(), c.Y())};
            for (int k = 0; k < 4; ++k) {
                E side;
                side.a = corners[k];
                side.b = corners[(k + 1) % 4];
                const TopoDS_Shape edge = sketch::edgeOf(mySketch, side);
                if (!edge.IsNull()) builder.Add(rubber, edge);
            }
        } else if (mySketchTool == SketchTool::Ellipse && mySketchClicks.size() == 1) {
            e.type = E::Type::Segment;  // the first axis
            e.a = mySketchClicks[0];
            e.b = c;
            element = true;
        } else if (mySketchTool == SketchTool::Ellipse && mySketchClicks.size() == 2) {
            e.type = E::Type::Ellipse;
            e.c = mySketchClicks[0];
            e.a = mySketchClicks[1];
            const gp_Vec2d axis(e.c, e.a);
            if (axis.Magnitude() > 1e-12) e.r = std::abs(axis.Normalized().Crossed(gp_Vec2d(e.c, c)));
            element = true;
        } else if (mySketchTool == SketchTool::Bezier && !mySketchClicks.empty()) {
            // The path so far; dragging from the last node: its handle (both sides shown), else a piece to the cursor.
            std::vector<gp_Pnt2d> nodes = mySketchClicks;
            std::vector<gp_Vec2d> handles = mySketchHandles;
            handles.resize(nodes.size(), gp_Vec2d(0, 0));
            const bool dragging = (QGuiApplication::mouseButtons() & Qt::LeftButton) &&
                                  (cursorPixel() - mySketchFirstPixel).manhattanLength() > 8;
            if (dragging) handles.back() = gp_Vec2d(nodes.back(), c);
            else if (c.Distance(nodes.back()) > 1e-12) {
                nodes.push_back(c);
                handles.push_back(gp_Vec2d(0, 0));
            }
            if (nodes.size() >= 2) {
                e = bezierPath(nodes, handles);
                element = true;
            }
            for (size_t k = 0; k < mySketchClicks.size(); ++k) {
                const gp_Pnt2d q = mySketchClicks[k];
                builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, q)).Shape());
                if (handles[k].Magnitude() > 1e-12)
                    for (double side : {1.0, -1.0}) {
                        E line;
                        line.a = q;
                        line.b = q.Translated(handles[k] * side);
                        const TopoDS_Shape edge = sketch::edgeOf(mySketch, line);
                        if (!edge.IsNull()) builder.Add(rubber, edge);
                        builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, line.b)).Shape());
                    }
            }
        } else if ((mySketchTool == SketchTool::Spline || mySketchTool == SketchTool::BSpline) && !mySketchClicks.empty()) {
            e.type = E::Type::Spline;
            e.interpolate = mySketchTool == SketchTool::Spline;
            e.points = mySketchClicks;
            if (c.Distance(e.points.back()) > 1e-12) e.points.push_back(c);
            element = e.points.size() >= 2;
            for (const gp_Pnt2d& q : mySketchClicks) builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, q)).Shape());
            if (!e.interpolate)  // the control polygon
                for (size_t k = 1; k < e.points.size(); ++k) {
                    E side;
                    side.a = e.points[k - 1];
                    side.b = e.points[k];
                    const TopoDS_Shape edge = sketch::edgeOf(mySketch, side);
                    if (!edge.IsNull()) builder.Add(rubber, edge);
                }
        }
        if (element) {
            const TopoDS_Shape edge = sketch::edgeOf(mySketch, e);
            if (!edge.IsNull()) builder.Add(rubber, edge);
        }
        builder.Add(rubber, BRepBuilderAPI_MakeVertex(sketch::toSpace(mySketch, c)).Shape());
        show(rubber, previewColor(), 0.5);
    }
    ctx->UpdateCurrentViewer();
}

/// Leaves the sketch mode: on accept, the sketch becomes an object (one undo
/// step; nothing if it is empty); the toolbars come back.
void MainWindow::finishSketch(bool accept) {
    DLOG_SLOW("MainWindow::finishSketch");
    scheduleKeyHints();
    if (!mySketching) return;
    if (accept) finishSketchSpline();  // a spline being drawn is kept
    if (mySketchTool == SketchTool::Project) {
        setSubShapeTypes({});
        myViewer->context()->SetPixelTolerance(3);
        myViewer->context()->ClearDetected(Standard_False);
    }
    mySketchTool = SketchTool::None;
    mySketching = false;
    mySketchClicks.clear();
    mySketchClickRefs.clear();
    mySketchClickExternal.clear();
    mySketchClickSources.clear();
    mySketchChainStart.reset();
    mySketchCursor.reset();
    mySketchHover.reset();
    mySketchPress.reset();
    mySketchPicks.clear();
    mySketchSelection.clear();
    mySketchSelectedConstraints.clear();
    mySketchUndo.clear();
    updateSketchDisplay();  // removes the sketch's drawing
    for (Viewer* v : myViews) {
        v->setSketchMode(false);
        v->setHoverEnabled(myHoverAct->isChecked());
    }
    mySketchBar->hide();
    for (QToolBar* bar : mySketchHiddenBars) bar->show();
    mySketchHiddenBars.clear();
    for (QAction* a : mySketchDisabledActs) a->setEnabled(true);
    mySketchDisabledActs.clear();
    mySketchDock->hide();
    myDock->raise();  // the Tree in front again (not another panel tabbed with it)
    // (the sketch's tree stays in its panel, hidden with it)
    mySketchTree->clear();
    myTreePage->show();
    if (QTreeWidgetItem* it = mySketchEdited ? itemFor(mySketchEdited) : nullptr) {
        it->setData(0, Qt::UserRole + 41, QVariant());  // (its own look again)
        applyRemakeStyle(it, mySketchEdited);
    }
    updateDisplayActions();
    statusBar()->clearMessage();
    dlog::write("sketch", QString("finish (%1, %2 elements, %3 constraints)")
                              .arg(accept ? "OK" : "Cancel")
                              .arg(mySketch.elements.size())
                              .arg(mySketch.constraints.size()));
    Part* edited = mySketchEdited;
    mySketchEdited = nullptr;
    if (edited) updateVisibility();  // shown again
    if (!accept) return;
    QString error;
    std::vector<int> auxiliary;
    // Empty: an empty shape (a plane prepared for later), like any empty object.
    TopoDS_Compound empty;
    BRep_Builder().MakeCompound(empty);
    const TopoDS_Shape shape = mySketch.elements.empty() ? TopoDS_Shape(empty) : sketch::build(mySketch, &error, &auxiliary);
    if (shape.IsNull()) {
        QMessageBox::warning(this, "Sketch", "The sketch makes no shape: " + error);
        return;
    }
    if (edited) {  // the same object, its new lines (where it was placed: none now)
        updateSketchObject(edited, mySketch, shape, auxiliary);
        QJsonObject entry{{"kind", "sketch"}, {"title", "Edit sketch"}, {"changed", QJsonArray{journalRef(edited)}}};
        if (!mySketchSnapRefs.isEmpty()) {
            entry["inputs"] = QJsonArray{QJsonObject{{"label", "Snapped to"}, {"items", mySketchSnapRefs}}};
            for (const QJsonValue& v : mySketchSnapRefs)
                if (const qint64 uid = v.toObject()["uid"].toInteger(); uid != edited->uid)
                    if (std::find(edited->parents.begin(), edited->parents.end(), uid) == edited->parents.end())
                        edited->parents.push_back(uid);
        }
        addJournal(entry);
        setModified(true);
        return;
    }
    const std::set<int> before = partIds();
    makeSketchObject(mySketch, shape, auxiliary, QString());
    // Its plane / origin and what it was snapped to: the sketch's inputs and parents.
    QJsonArray inputs = mySketchInputs;
    if (!mySketchSnapRefs.isEmpty()) inputs.append(QJsonObject{{"label", "Snapped to"}, {"items", mySketchSnapRefs}});
    std::vector<qint64> parents;
    for (const QJsonValue& f : inputs)
        for (const QJsonValue& v : f.toObject()["items"].toArray())
            if (const qint64 uid = v.toObject()["uid"].toInteger()) parents.push_back(uid);
    QJsonObject entry{{"kind", "sketch"}, {"title", "New sketch"}};
    if (!inputs.isEmpty()) entry["inputs"] = inputs;
    journalAction(entry, before, parents);
    mySketchInputs = QJsonArray();
}

Part* MainWindow::makeSketchObject(const sketch::Sketch& s, const TopoDS_Shape& shape, const std::vector<int>& auxiliary,
                                   const QString& name) {
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Sketch;
    ++myCounters[PrimKind::Sketch];
    part->name = name.isEmpty() ? QString("Sketch_%1").arg(myCounters[PrimKind::Sketch]) : name;
    part->color = occColor(gTheme.lines);  // lines, like new edges and wires
    part->display = kShowPoints | kShowEdges;  // its points (ends, centers) shown too
    part->sketch = sketch::toJson(s);
    part->setShape(shape);
    part->dashedEdges = auxiliary;
    if (parametricMode()) part->remake = QJsonObject{{"op", "Sketch"}};  // made again from its sources
    addPart(std::move(part));
    return myParts.back().get();
}

void MainWindow::updateSketchObject(Part* part, const sketch::Sketch& s, const TopoDS_Shape& shape,
                                    const std::vector<int>& auxiliary) {
    refreshGeometry(part, [&] {
        part->placement = gp_Trsf();  // (the plane was moved with it)
        part->sketch = sketch::toJson(s);
        part->setShape(shape);
        part->dashedEdges = auxiliary;
    });
    markDescendantsStale({part->uid});
    updateVisibility();
}

std::set<qint64> MainWindow::descendantsOf(qint64 uid) const {
    auto madeFrom = [](const Part& child, qint64 from) {
        if (std::find(child.parents.begin(), child.parents.end(), from) != child.parents.end()) return true;
        const QJsonObject inputs = child.remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (v.toObject()["uid"].toInteger() == from) return true;
        return false;
    };
    std::set<qint64> found;
    std::vector<qint64> todo{uid};
    while (!todo.empty()) {
        const qint64 u = todo.back();
        todo.pop_back();
        for (const auto& up : myParts)
            if (up->uid != uid && !found.count(up->uid) && madeFrom(*up, u)) {
                found.insert(up->uid);
                todo.push_back(up->uid);
            }
    }
    return found;
}

void MainWindow::markDescendantsStale(const std::set<qint64>& changedUids) {
    DLOG_SLOW("MainWindow::markDescendantsStale");
    std::set<qint64> reached = changedUids;
    std::vector<qint64> todo(changedUids.begin(), changedUids.end());
    bool any = false;
    // Made from it: a parent, or an input of its recipe (an object changed in place is made from its ghost).
    auto madeFrom = [](const Part* child, qint64 uid) {
        if (std::find(child->parents.begin(), child->parents.end(), uid) != child->parents.end()) return true;
        const QJsonObject inputs = child->remake["inputs"].toObject();
        for (auto it = inputs.begin(); it != inputs.end(); ++it)
            for (const QJsonValue& v : it.value().toArray())
                if (v.toObject()["uid"].toInteger() == uid) return true;
        return false;
    };
    while (!todo.empty()) {
        const qint64 uid = todo.back();
        todo.pop_back();
        for (const auto& up : myParts) {
            Part* child = up.get();
            if (!child->hasRemake() || reached.count(child->uid)) continue;
            if (!madeFrom(child, uid)) continue;
            reached.insert(child->uid);
            todo.push_back(child->uid);
            if (!child->stale) {
                child->stale = true;
                refreshGeometry(child, [] {});  // in red (applyAppearance)
                any = true;
            }
        }
    }
    if (any) {
        updateRemakeStyles();
        updateVisibility();  // the tree icons in red
    }
}

/// A refusal or an error: in a window, non-modal (it may come from a click: the mouse is never held by it), one at a
/// time (a new one replaces its text). While an agent works: the status bar (the agent gets its own answer).
void MainWindow::showError(const QString& text) {
    dlog::write("error", text);
    if (unseenOperation()) {
        statusBar()->showMessage(text, 8000);
        return;
    }
    if (!myErrorBox) {
        myErrorBox = new QMessageBox(QMessageBox::Warning, "Cadeos", text, QMessageBox::Ok, this);
        myErrorBox->setWindowModality(Qt::NonModal);
    }
    myErrorBox->setText(text);
    QTimer::singleShot(0, myErrorBox, [box = myErrorBox] {
        box->show();
        box->raise();
        box->activateWindow();
    });
}

/// A ghost: hidden in every view, its row hidden unless Show ghosts is down, out of the selection.
void MainWindow::makeGhost(Part* p) {
    p->ghost = true;
    for (int view : viewIds()) {
        Part::ViewLook look = p->lookIn(view);
        look.visible = false;
        p->setLookIn(view, look, viewIds());
    }
    if (QTreeWidgetItem* it = itemFor(p)) {
        if (it == myActiveCollection) myActiveCollection = nullptr;
        QSignalBlocker block(myTree);
        it->setSelected(false);
    }
    refreshGhostTree();
    updateRemakeStyles();
    setModified(true);
}

/// The ghosts' rows: shown while Show ghosts is down (gray, bold, named after their operation), hidden otherwise.
void MainWindow::refreshGhostTree() {
    if (myStatusTimer) myStatusTimer->start();  // (the number of ghosts: in the status bar, issue 209; never the
                                                // Journal again: a hovered link's marks would go at once)
    if (!myTree) return;
    const bool show = myGhostsButton && myGhostsButton->isChecked();
    QSignalBlocker block(myTree);
    for (const auto& up : myParts) {
        QTreeWidgetItem* it = itemFor(up.get());
        if (!it) continue;
        if (it->isHidden() != (up->ghost && !show)) it->setHidden(up->ghost && !show);
        applyRemakeStyle(it, up.get());
    }
}

void MainWindow::updateRemakeStyles() {
    DLOG_SLOW("MainWindow::updateRemakeStyles");
    refreshGhostTree();
    {
        QSignalBlocker block(myTree);
        for (QTreeWidgetItem* it : partItems())
            if (const Part* p = partOf(it)) applyRemakeStyle(it, p);
    }
    updateDisplayActions();  // (Update, Update all: something stale or not)
}

/// A parametric object's row: stale in red, a failed Update in red and underlined (its tooltip says why).
void applyRemakeStyle(QTreeWidgetItem* it, const Part* p) {
    if (it->data(kColName, kRoleHighlighted).toString() != p->highlight)
        it->setData(kColName, kRoleHighlighted, p->highlight.isEmpty() ? QVariant() : QVariant(p->highlight));
    // Out of date: the name in red; a failed Update: in red, underlined (bold is the target's).
    QFont f = it->font(kColName);
    const bool failed = p->hasRemake() && !p->remakeError.isEmpty();
    const bool stale = p->hasRemake() && p->stale;
    if (f.underline() || f.italic()) {
        f.setUnderline(false);
        f.setItalic(false);
        it->setFont(kColName, f);
    }
    // (a ghost: gray; the sketch being edited: blue)
    const QBrush brush = it->data(0, Qt::UserRole + 41).toBool() ? QBrush(QColor(0x2F, 0x5F, 0xD0))
                         : p->ghost                              ? QBrush(QColor(0x90, 0x90, 0x90))
                                                                 : QBrush();
    if (f.bold() != p->ghost) {
        f.setBold(p->ghost);
        it->setFont(kColName, f);
    }
    // A ghost is named after its operation (New box, Split...): what it is in the history.
    QString title = p->name;
    if (p->ghost && p->hasRemake()) {
        title = p->remake["op"].toString();
        if (title == "New primitive") title = "New " + p->remake["prim"].toString();
    }
    if (it->text(kColName) != title) it->setText(kColName, title);
    if (it->foreground(kColName) != brush && !it->data(0, Qt::UserRole + 40).toBool())  // (marked: white on #ff0055)
        it->setForeground(kColName, brush);
    it->setToolTip(kColName, failed  ? "Update failed: " + p->remakeError
                             : stale ? "Out of date: what it is made from changed (Update)"
                                     : QString());
}

/// A small dialog asking numbers (and, for a dimension, whether it only
/// measures); false if cancelled or a field is not a number.
bool MainWindow::askSketchValues(const QString& title, std::vector<std::pair<QString, double>>& values, bool* measure,
                                 std::vector<QString>* expressions) {
    DLOG_SLOW("MainWindow::askSketchValues");
    // Sketches are parametric by nature: a parameter typed stays a reference ("h=10").
    const QScopedValueRollback keep(myKeepReferences, expressions != nullptr);
    QDialog dialog(this);
    dialog.setWindowTitle(title);
    auto* form = new QFormLayout(&dialog);
    std::vector<NumberEdit*> edits;
    for (size_t i = 0; i < values.size(); ++i) {
        auto* edit = new NumberEdit(values[i].second, &dialog);
        if (expressions && i < expressions->size() && !(*expressions)[i].isEmpty()) {
            const QString& e = (*expressions)[i];
            edit->setText(expr::isName(e) ? e + "=" + NumberEdit::format(values[i].second) : e);
        }
        form->addRow(values[i].first, edit);
        edits.push_back(edit);
    }
    QCheckBox* measureBox = nullptr;
    if (measure) {
        measureBox = new QCheckBox("Measure only", &dialog);
        measureBox->setChecked(*measure);
        form->addRow(measureBox);
        auto enable = [&edits, measureBox] {
            for (NumberEdit* e : edits) e->setEnabled(!measureBox->isChecked());
        };
        connect(measureBox, &QCheckBox::toggled, &dialog, enable);
        enable();
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!edits.empty()) {
        edits[0]->setFocus();
        edits[0]->selectAll();
    }
    // Placed near the cursor.
    dialog.adjustSize();
    dialog.move(QCursor::pos() + QPoint(16, 16));
    while (true) {
        if (dialog.exec() != QDialog::Accepted) return false;
        bool ok = true;
        for (size_t i = 0; i < edits.size() && ok; ++i) {
            emit edits[i]->editingFinished();  // ("h = 10": h set before it is read)
            values[i].second = edits[i]->value(&ok);
            if (expressions) {
                if (expressions->size() <= i) expressions->resize(i + 1);
                double plain = 0;
                const QString text = edits[i]->text().trimmed();
                const QString reference = NumberEdit::referenceIn(text);
                (*expressions)[i] = NumberEdit::parse(text, plain) ? QString() : reference.isEmpty() ? text : reference;
            }
        }
        if (measure) *measure = measureBox->isChecked();
        if (ok || (measure && *measure)) return true;
        showError(title + ": not a number.");
    }
}

/// Double click on a dimension (its value, or measure only) or an anchor (its
/// position): changed and solved, refused if the constraints cannot hold.
void MainWindow::editSketchConstraint(int index) {
    DLOG_SLOW("MainWindow::editSketchConstraint");
    if (index < 0 || index >= int(mySketch.constraints.size())) return;
    using C = sketch::Constraint::Type;
    const sketch::Sketch before = mySketch;
    sketch::Constraint& c = mySketch.constraints[index];
    if (sketch::isDimension(c.type)) {
        bool measure = c.measure;
        std::vector<std::pair<QString, double>> values{
            {c.type == C::Angle ? "Angle (degrees)" : "Value", c.measure ? sketch::measured(mySketch, c) : c.value}};
        std::vector<QString> expressions{c.expression};
        if (!askSketchValues(constraintName(c.type), values, &measure, &expressions)) return;
        c.measure = measure;
        if (!measure) {
            c.value = values[0].second;
            c.expression = expressions[0];
        }
    } else if (c.type == C::Anchor) {
        const gp_Pnt at = sketch::toSpace(mySketch, c.target);
        std::vector<std::pair<QString, double>> values{{"X", at.X()}, {"Y", at.Y()}, {"Z", at.Z()}};
        if (!askSketchValues(constraintName(c.type), values, nullptr)) return;
        const gp_Pnt target(values[0].second, values[1].second, values[2].second);
        if (gp_Pln(mySketch.plane).Distance(target) > 1e-7 * std::max(1.0, target.Distance(gp::Origin()))) {
            showError("Anchor: this position is not on the sketch's plane.");
            return;
        }
        c.target = sketch::toPlane(mySketch, target);
    } else {
        return;
    }
    const C type = c.type;
    if (!sketch::solve(mySketch)) {
        mySketch = before;
        showError(QString("%1: not changed, it conflicts with the other constraints.").arg(constraintName(type)));
        updateSketchDisplay();
        return;
    }
    mySketchUndo.push_back(before);
    sketchChanged();
}

/// The dimension showing a sketch's distance, radius or angle (lines and arrows
/// on the sketch's plane, its value as screen text), null if it cannot be drawn.
Handle(PrsDim_Dimension) MainWindow::sketchDimension(const sketch::Constraint& c, const Quantity_Color& color) {
    using C = sketch::Constraint::Type;
    const double pixel = myViewer->view()->Convert(int(myViewer->devicePixelRatioF()));  // model units per pixel
    const gp_Pln plane(mySketch.plane);
    auto space = [this](const gp_Pnt2d& p) { return sketch::toSpace(mySketch, p); };
    Handle(PrsDim_Dimension) dim;
    try {
        switch (c.type) {
            case C::Distance:
            case C::HorizontalDistance:
            case C::VerticalDistance: {
                const gp_Pnt2d p = sketch::pointOf(mySketch, c.first);
                gp_Pnt2d q;
                if (c.second.isPoint()) {
                    q = sketch::pointOf(mySketch, c.second);
                } else {  // the foot of the point on the segment's line
                    const sketch::Element& l = mySketch.elements[c.second.element];
                    const gp_Vec2d d(l.a, l.b);
                    if (d.Magnitude() < 1e-15) return dim;
                    const double t = gp_Vec2d(l.a, p).Dot(d) / d.SquareMagnitude();
                    q = l.a.Translated(d * t);
                }
                if (sketch::measured(mySketch, c) < 1e-12) return dim;
                Handle(PrsDim_LengthDimension) length = new PrsDim_LengthDimension(space(p), space(q), plane);
                if (c.type == C::HorizontalDistance) length->SetDirection(mySketch.plane.XDirection());
                if (c.type == C::VerticalDistance) length->SetDirection(mySketch.plane.YDirection());
                length->SetFlyout(-28 * pixel);  // on the other side than the constraints' symbols
                dim = length;
                break;
            }
            case C::Radius: {
                const sketch::Element& e = mySketch.elements[c.first.element];
                const double r = sketch::radiusOf(e);
                if (r < 1e-12) return dim;
                const gp_Circ circle(gp_Ax2(space(e.c), mySketch.plane.Direction(), mySketch.plane.XDirection()), r);
                const gp_Pnt anchor = space(sketch::pointOn(e, e.type == sketch::Element::Type::Circle ? 0.125 : 0.5));
                dim = new PrsDim_RadiusDimension(circle, anchor);
                break;
            }
            case C::Angle: {
                const sketch::Element& e1 = mySketch.elements[c.first.element];
                const sketch::Element& e2 = mySketch.elements[c.second.element];
                const gp_Vec2d d1(e1.a, e1.b), d2(e2.a, e2.b);
                const double den = d1.Crossed(d2);
                if (std::abs(den) < 1e-12 * d1.Magnitude() * d2.Magnitude()) return dim;  // parallel
                const double t = gp_Vec2d(e1.a, e2.a).Crossed(d2) / den;
                const gp_Pnt2d corner = e1.a.Translated(d1 * t);
                // The first segment's far end; the second's direction as the
                // constraint takes it (the angle shown is the one constrained).
                const bool firstFromB = corner.Distance(e1.b) >= corner.Distance(e1.a);
                const gp_Pnt2d f1 = firstFromB ? e1.b : e1.a;
                gp_Vec2d u2 = c.reversed ? d2.Reversed() : d2;
                if (!firstFromB) u2.Reverse();  // the first taken backwards: the second too
                const double reach = std::max(corner.Distance(e2.a), corner.Distance(e2.b));
                const gp_Pnt2d f2 = corner.Translated(u2.Normalized() * reach);
                if (corner.Distance(f1) < 1e-12 || corner.Distance(f2) < 1e-12) return dim;
                dim = new PrsDim_AngleDimension(space(f1), space(corner), space(f2));
                break;
            }
            default: return dim;
        }
        Handle(Prs3d_DimensionAspect) aspect = new Prs3d_DimensionAspect();
        aspect->MakeText3d(false);  // screen text: same size at any zoom
        aspect->MakeUnitsDisplayed(false);
        aspect->SetValueStringFormat("%.6g");
        aspect->TextAspect()->SetHeight(16);
        aspect->SetCommonColor(color);
        aspect->ArrowAspect()->SetLength(gArrowPixels * pixel);
        aspect->SetExtensionSize(12 * pixel);  // the defaults are model units (6), far too long here
        aspect->SetArrowTailSize(12 * pixel);
        aspect->SetTextHorizontalPosition(Prs3d_DTHP_Center);
        aspect->SetArrowOrientation(Prs3d_DAO_Fit);
        dim->SetDimensionAspect(aspect);
        if (c.hasText) dim->SetTextPosition(space(c.textAt));
        dim->SetInfiniteState(true);
    } catch (const Standard_Failure&) {
        dim.Nullify();
    }
    return dim;
}

/// Project an edge: the edge of another object under the cursor, projected
/// onto the sketch's plane, becomes an element, its points anchored (its
/// radius fixed for a circle). Straight edges, and circles / arcs parallel to
/// the plane.
/// A sketch's plane: the planar face's (upright: Y up, X to the right), through the origin brought onto it; X /
/// Y given by straight edges in the plane (one: the other follows; both: perpendicular, their order sets the side).
bool MainWindow::sketchPlaneFrom(const TopoDS_Shape& face, const TopoDS_Shape& origin, const TopoDS_Shape& xEdge,
                                 const TopoDS_Shape& yEdge, gp_Ax3& plane, QString& error) {
    if (face.IsNull() || face.ShapeType() != TopAbs_FACE) {
        error = "Click a planar face.";
        return false;
    }
    BRepAdaptor_Surface surface(TopoDS::Face(face));
    if (surface.GetType() != GeomAbs_Plane) {
        error = "The face is not planar.";
        return false;
    }
    const gp_Ax3 position = surface.Plane().Position();
    const gp_Dir normal = face.Orientation() == TopAbs_REVERSED ? -position.Direction() : position.Direction();
    // The origin gives the plane's position, the face only its orientation (issue 183); no origin: the face's
    // center (at the middle of its parameters).
    gp_Pnt onPlane;
    if (origin.IsNull()) {
        double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
        BRepTools::UVBounds(TopoDS::Face(face), u0, u1, v0, v1);
        onPlane = surface.Value((u0 + u1) / 2, (v0 + v1) / 2);
    } else {
        onPlane = pointOf(origin);
    }
    gp_Vec xdir, ydir;
    gp_Pnt start;
    const bool hasX = !xEdge.IsNull(), hasY = !yEdge.IsNull();
    if (hasX && !edgeVector(xEdge, start, xdir)) error = "The X direction must be a straight edge.";
    else if (hasY && !edgeVector(yEdge, start, ydir)) error = "The Y direction must be a straight edge.";
    auto inPlane = [&](const gp_Vec& v) { return std::abs(v.Normalized().Dot(gp_Vec(normal))) < 1e-6; };
    if (error.isEmpty() && hasX && !inPlane(xdir)) error = "The X direction is not in the plane.";
    if (error.isEmpty() && hasY && !inPlane(ydir)) error = "The Y direction is not in the plane.";
    if (error.isEmpty() && hasX && hasY && std::abs(xdir.Normalized().Dot(ydir.Normalized())) > 1e-6)
        error = "The X and Y directions are not perpendicular.";
    if (!error.isEmpty()) return false;
    plane = sketch::uprightPlane(onPlane, normal);
    if (hasX && hasY) plane = gp_Ax3(onPlane, gp_Dir(xdir.Crossed(ydir)), gp_Dir(xdir));
    else if (hasX) plane = gp_Ax3(onPlane, normal, gp_Dir(xdir));
    else if (hasY) plane = gp_Ax3(onPlane, normal, gp_Dir(ydir.Crossed(gp_Vec(normal))));
    return true;
}

/// An edge brought onto a sketch's plane: a segment, a circle / arc parallel to the plane, else its exact projection
/// (a fixed curve); the parts to anchor where they are, and whether its radius is to be held.
bool edgeToSketchElement(const sketch::Sketch& s, const TopoDS_Edge& edge, sketch::Element& e,
                         std::vector<sketch::Ref::Part>& anchored, bool& radius, QString& error) {
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    BRepAdaptor_Curve curve(edge);
    const gp_Dir normal = s.plane.Direction();
    auto flat = [&s](const gp_Pnt& p) { return sketch::toPlane(s, p); };
    anchored.clear();
    radius = false;
    // What the curve really is: a B-spline (often so in STEP files) may be a
    // straight line or a circle; recognized from points along it.
    GeomAbs_CurveType type = curve.GetType();
    gp_Circ fitted;
    if (type != GeomAbs_Line && type != GeomAbs_Circle) {
        const double t0 = curve.FirstParameter(), t1 = curve.LastParameter();
        std::vector<gp_Pnt> samples;
        for (int k = 0; k <= 24; ++k) samples.push_back(curve.Value(t0 + (t1 - t0) * k / 24));
        const gp_Pnt first = samples.front(), middle = samples[12], last = samples.back();
        double size = 0;
        for (const gp_Pnt& q : samples) size = std::max(size, q.Distance(first));
        const double tolerance = std::max(1e-7, 1e-6 * size);
        bool straight = first.Distance(last) > tolerance;
        for (const gp_Pnt& q : samples)
            if (straight && gp_Lin(first, gp_Dir(gp_Vec(first, last))).Distance(q) > tolerance) straight = false;
        if (straight) {
            type = GeomAbs_Line;
        } else {
            // A circle through three of its points (a quarter apart when it is closed).
            const gp_Pnt a = samples[0], b = samples[first.Distance(last) < tolerance ? 8 : 12],
                         c = samples[first.Distance(last) < tolerance ? 16 : 24];
            GC_MakeCircle circle(a, b, c);
            if (circle.IsDone()) {
                const gp_Circ candidate = circle.Value()->Circ();
                bool round = true;
                for (const gp_Pnt& q : samples)
                    if (std::abs(q.Distance(candidate.Location()) - candidate.Radius()) > tolerance ||
                        std::abs(gp_Vec(candidate.Location(), q).Dot(gp_Vec(candidate.Axis().Direction()))) > tolerance)
                        round = false;
                if (round) {
                    type = GeomAbs_Circle;
                    fitted = candidate;
                    // Its turning sense: that of the curve (the axis follows it).
                    const gp_Vec turn = gp_Vec(candidate.Location(), samples[0]).Crossed(gp_Vec(candidate.Location(), samples[1]));
                    if (turn.Dot(gp_Vec(fitted.Axis().Direction())) < 0) fitted.SetAxis(fitted.Axis().Reversed());
                }
            }
        }
    } else if (type == GeomAbs_Circle) {
        fitted = curve.Circle();
    }
    if (type == GeomAbs_Line) {
        e.type = E::Type::Segment;
        e.a = flat(curve.Value(curve.FirstParameter()));
        e.b = flat(curve.Value(curve.LastParameter()));
        anchored = {P::Start, P::End};
    } else if (type == GeomAbs_Circle && fitted.Axis().Direction().IsParallel(normal, 1e-6)) {
        const gp_Pnt start = curve.Value(curve.FirstParameter()), end = curve.Value(curve.LastParameter());
        const bool full = start.Distance(end) < 1e-7 * std::max(1.0, fitted.Radius());
        if (full) {
            e.type = E::Type::Circle;
            e.c = flat(fitted.Location());
            e.r = fitted.Radius();
            anchored = {P::Center};
            radius = true;
        } else {
            e.type = E::Type::Arc;
            e.c = flat(fitted.Location());
            // The curve turns counterclockwise around its axis from start to end: the
            // same on the sketch's plane if the axis points the same way, else reversed.
            const bool same = fitted.Axis().Direction().Dot(normal) > 0;
            e.a = flat(same ? start : end);
            e.b = flat(same ? end : start);
            anchored = {P::Center, P::Start, P::End};
        }
    } else {
        // Any other curve (a free B-spline, a tilted circle...): its exact projection,
        // a fixed curve of the sketch.
        try {
            double first = 0, last = 0;
            const Handle(Geom_Curve) c3d = BRep_Tool::Curve(edge, first, last);
            if (c3d.IsNull()) throw Standard_Failure("no 3D curve");
            const gp_Pln pln(s.plane);
            const Handle(Geom_Curve) projected = GeomProjLib::ProjectOnPlane(new Geom_TrimmedCurve(c3d, first, last),
                                                                             new Geom_Plane(pln), normal, Standard_True);
            const Handle(Geom2d_Curve) flat2d = GeomAPI::To2d(projected, pln);
            const Handle(Geom2d_BSplineCurve) spline = Geom2dConvert::CurveToBSplineCurve(flat2d);
            if (spline.IsNull()) throw Standard_Failure("no B-spline");
            e = sketch::curveElement(spline);
        } catch (const Standard_Failure& failure) {
            dlog::write("sketch", QString("project: failed (%1)").arg(failure.GetMessageString()));
            error = "its projection could not be made";
            return false;
        }
        anchored.clear();  // a fixed curve: nothing to anchor
    }
    if (sketch::edgeOf(s, e).IsNull()) {
        error = "its projection is a point";
        return false;
    }
    return true;
}

void MainWindow::projectIntoSketch(const QPoint& pixel) {
    DLOG_SLOW("MainWindow::projectIntoSketch");
    const auto& ctx = myViewer->context();
    ctx->MoveTo(pixel.x(), pixel.y(), myViewer->view(), Standard_False);
    TopoDS_Shape picked;
    if (ctx->HasDetected())
        if (const auto brep = Handle(StdSelect_BRepOwner)::DownCast(ctx->DetectedOwner()); !brep.IsNull() && brep->HasShape())
            picked = brep->Shape();
    dlog::write("sketch", QString("project at %1,%2: %3").arg(pixel.x()).arg(pixel.y())
                              .arg(picked.IsNull() ? QString("nothing") : QString("shape type %1").arg(int(picked.ShapeType()))));
    if (picked.IsNull() || (picked.ShapeType() != TopAbs_EDGE && picked.ShapeType() != TopAbs_FACE)) {
        showError("Project: click an edge or a face of another object.");
        return;
    }
    QString why;
    const sketch::Sketch before = mySketch;
    const Part* owner = partOf(itemOf(ctx->DetectedInteractive()));
    if (picked.ShapeType() == TopAbs_FACE) {  // a face: its intersection with the sketch's plane
        TopoDS_Shape section;
        try {
            BRepAlgoAPI_Section cut(picked, gp_Pln(mySketch.plane));
            if (cut.IsDone()) section = cut.Shape();
        } catch (const Standard_Failure&) {
        }
        int made = 0;
        for (TopExp_Explorer e(section, TopAbs_EDGE); e.More(); e.Next())
            if (projectEdgeIntoSketch(TopoDS::Edge(e.Current()), owner, why)) ++made;
        if (made == 0) {
            showError("Project: this face does not meet the sketch's plane.");
            mySketch = before;
            return;
        }
    } else if (!projectEdgeIntoSketch(TopoDS::Edge(picked), owner, why)) {
        showError("Project an edge: " + why + ".");
        return;
    }
    mySketchUndo.push_back(before);
    mySketchUndoOrder.push_back('S');
    sketch::solve(mySketch);
    dlog::write("sketch", "edge projected");
    sketchChanged();
    setSketchTool(SketchTool::None);  // (projected: the tool is left)
}

/// Every edge of the objects selected in the study's tree projected into the sketch (one undo step); false: nothing
/// selected.
bool MainWindow::projectSelectionIntoSketch() {
    DLOG_SLOW("MainWindow::projectSelectionIntoSketch");
    std::vector<Part*> parts;
    for (Part* p : selectedObjects())
        if (p != mySketchEdited && !isViewAid(p->kind) && !p->shape.IsNull()) parts.push_back(p);
    if (parts.empty()) return false;
    const sketch::Sketch before = mySketch;
    int made = 0, refused = 0;
    QString why;
    for (Part* p : parts) {
        const TopTools_IndexedMapOfShape& edges = subShapeMap(p, TopAbs_EDGE);
        for (int i = 1; i <= edges.Extent(); ++i) {
            if (BRep_Tool::Degenerated(TopoDS::Edge(edges(i)))) continue;
            if (projectEdgeIntoSketch(TopoDS::Edge(edges(i)), p, why)) ++made;
            else ++refused;
        }
    }
    if (made == 0) {
        showError("Project: none of their edges can be projected (" + why + ").");
        return true;
    }
    mySketchUndo.push_back(before);
    mySketchUndoOrder.push_back('S');
    sketch::solve(mySketch);
    {  // projected: the selection has been used (emptied without an undo step of its own)
        const QScopedValueRollback quiet(myLoading, true);
        myTree->clearSelection();
    }
    dlog::write("sketch", QString("selection projected: %1 edge(s), %2 not").arg(made).arg(refused));
    sketchChanged();
    statusBar()->showMessage(QString("Projected: %1 edge(s)%2.").arg(made).arg(refused ? QString(", %1 seen end on (points)").arg(refused) : QString()), 4000);
    return true;
}

/// An edge of another object becomes a fixed curve of the sketch (its exact projection), anchored; false with `why`.
bool MainWindow::projectEdgeIntoSketch(const TopoDS_Edge& edge, const Part* owner, QString& why) {
    {  // the projected edge: journaled with the sketch, its object a parent of it
        const QJsonObject ref = shapeRef(owner, edge);
        if (!ref.isEmpty() && !mySketchSnapRefs.contains(ref)) mySketchSnapRefs.append(ref);
    }
    using E = sketch::Element;
    using P = sketch::Ref::Part;
    E e;
    std::vector<P> anchored;
    bool radius = false;
    if (!edgeToSketchElement(mySketch, edge, e, anchored, radius, why)) return false;
    // Where it comes from: made again from it on Update (a parametric sketch).
    if (const QJsonObject ref = shapeRef(owner, edge); !ref.isEmpty())
        e.source = QJsonObject{{"uid", ref["uid"]}, {"type", ref["type"]}, {"index", ref["index"]}};
    mySketch.elements.push_back(e);
    const int index = int(mySketch.elements.size()) - 1;
    for (P part : anchored) {
        sketch::Constraint c;
        c.type = sketch::Constraint::Type::Anchor;
        c.first = sketch::Ref{index, part};
        c.target = sketch::pointOf(mySketch, c.first);
        mySketch.constraints.push_back(c);
    }
    if (radius) {
        sketch::Constraint c;
        c.type = sketch::Constraint::Type::Radius;
        c.first = sketch::Ref{index, P::Curve};
        c.value = e.r;
        mySketch.constraints.push_back(c);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Meshes (Mesh menu): computed on demand, kept in memory, drawn instead of the
// object in the views where they are shown; only their settings are saved.
// ---------------------------------------------------------------------------

MainWindow::MeshState* MainWindow::freshMesh(Part* part) {
    const auto found = myMeshes.find(part->id);
    if (found == myMeshes.end()) return nullptr;
    if (found->second.mesh && found->second.mesh->geomKey == part->geomKey) return &found->second;
    dropMesh(part->id);  // made for another geometry
    return nullptr;
}

void MainWindow::dropMesh(int partId) {
    const auto found = myMeshes.find(partId);
    if (found == myMeshes.end()) return;
    if (!found->second.prs.IsNull()) myViewer->context()->Remove(found->second.prs, Standard_False);
    myMeshes.erase(found);
}

bool MainWindow::computeMesh(Part* part, QString* error, const std::vector<meshview::Local>* added) {
    DLOG_SLOW("MainWindow::computeMesh");
    QApplication::setOverrideCursor(Qt::WaitCursor);
    // The whole shape with its settings (if any), its sub-shapes meshed on their own over it; only
    // the sub-shapes added when it has a mesh (the rest of it kept).
    const meshview::Settings global = meshview::Settings::fromJson(part->meshSettings);
    const MeshState* present = added ? freshMesh(part) : nullptr;
    auto mesh = present ? meshview::compute(part->geometry, nullptr, *added, error, nullptr, present->mesh.get())
                        : meshview::compute(part->geometry, part->meshSettings.isEmpty() ? nullptr : &global, meshLocals(part), error);
    QApplication::restoreOverrideCursor();
    if (!mesh) return false;
    std::const_pointer_cast<meshview::Mesh>(mesh)->geomKey = part->geomKey;
    const std::set<int> views = myMeshes.count(part->id) ? myMeshes[part->id].views : std::set<int>{};
    dropMesh(part->id);
    MeshState& state = myMeshes[part->id];
    state.mesh = mesh;
    state.views = views;
    return true;
}

void MainWindow::displayMesh(Part* part, const std::set<int>& views) {
    MeshState* m = freshMesh(part);
    if (!m) return;
    const auto& ctx = myViewer->context();
    if (views.empty()) {
        if (!m->prs.IsNull() && ctx->IsDisplayed(m->prs)) ctx->Erase(m->prs, Standard_False);
        return;
    }
    auto prs = Handle(meshview::Presentation)::DownCast(m->prs);
    if (prs.IsNull()) {
        prs = new meshview::Presentation(m->mesh, part->color, myMeshEdges, gMeshEdgeWidth);
        m->prs = prs;
    } else if (!prs->color().IsEqual(part->color) || prs->triangleEdges() != myMeshEdges ||
               prs->edgeWidth() != gMeshEdgeWidth) {
        prs->setLook(part->color, myMeshEdges, gMeshEdgeWidth);
        if (ctx->IsDisplayed(prs)) ctx->Redisplay(prs, Standard_False);
    }
    prs->SetLocalTransformation(part->placement);  // computed on the unplaced geometry
    if (!ctx->IsDisplayed(prs)) ctx->Display(prs, 0, -1, Standard_False);  // never selectable
    for (Viewer* v : myViews) ctx->SetViewAffinity(prs, v->view(), views.count(v->id()) > 0);
}

int MainWindow::meshStateOf(Part* part) {
    if (MeshState* m = freshMesh(part)) return m->views.count(activeViewId()) ? 3 : 2;
    return hasMeshSettings(part) ? 1 : 0;
}

void MainWindow::toggleMesh(Part* part) {
    DLOG_SLOW("MainWindow::toggleMesh");
    const int view = activeViewId();
    if (MeshState* m = freshMesh(part)) {
        if (!m->views.erase(view)) m->views.insert(view);
    } else if (!hasMeshSettings(part)) {  // never meshed: its settings first
        if (QTreeWidgetItem* item = itemFor(part)) {
            myTree->clearSelection();
            item->setSelected(true);
        }
        startOp(Op::Triangulate);
        return;
    } else {  // meshed before (another session, another geometry): made again
        QString error;
        if (!computeMesh(part, &error)) {
            showError(part->name + ": " + error);
            return;
        }
        myMeshes[part->id].views.insert(view);
    }
    updateDrawings(part);
    updateVisibility();
    updateInfo();
    for (Viewer* v : myViews) v->view()->Redraw();
}

namespace {
/// "face", "edge"... (the local meshes' entries).
const std::vector<std::pair<TopAbs_ShapeEnum, QString>>& subShapeTypeNames() {
    static const std::vector<std::pair<TopAbs_ShapeEnum, QString>> names{
        {TopAbs_VERTEX, "vertex"}, {TopAbs_EDGE, "edge"},   {TopAbs_WIRE, "wire"},           {TopAbs_FACE, "face"},
        {TopAbs_SHELL, "shell"},   {TopAbs_SOLID, "solid"}, {TopAbs_COMPSOLID, "compsolid"}, {TopAbs_COMPOUND, "compound"}};
    return names;
}
}  // namespace

QString MainWindow::subShapeTypeName(TopAbs_ShapeEnum type) {
    for (const auto& [t, name] : subShapeTypeNames())
        if (t == type) return name;
    return "shape";
}

std::vector<meshview::Local> MainWindow::meshLocals(const Part* part) const {
    std::vector<meshview::Local> locals;
    std::map<TopAbs_ShapeEnum, TopTools_IndexedMapOfShape> maps;  // of the geometry (the mesh is not placed)
    for (const QJsonValue& v : part->meshLocal) {
        const QJsonObject e = v.toObject();
        const auto found = std::find_if(subShapeTypeNames().begin(), subShapeTypeNames().end(),
                                        [&e](const auto& t) { return t.second == e["type"].toString(); });
        if (found == subShapeTypeNames().end()) continue;
        if (!maps.count(found->first)) TopExp::MapShapes(part->geometry, found->first, maps[found->first]);
        const TopTools_IndexedMapOfShape& map = maps[found->first];
        const int index = e["index"].toInt();
        if (index < 1 || index > map.Extent()) continue;  // (another geometry since)
        locals.push_back({map(index), meshview::Settings::fromJson(e["settings"].toObject())});
    }
    return locals;
}

QJsonObject MainWindow::meshSettingsOf(const TopoDS_Shape& shape) const {
    if (Part* whole = wholePartOf(shape)) return whole->meshSettings;
    int index = 0;
    Part* owner = subShapeOwner(shape, index);
    if (!owner || index == 0) return {};
    const QString type = subShapeTypeName(shape.ShapeType());
    for (int k = int(owner->meshLocal.size()) - 1; k >= 0; --k) {
        const QJsonObject e = owner->meshLocal[k].toObject();
        if (e["type"].toString() == type && e["index"].toInt() == index) return e["settings"].toObject();
    }
    return owner->meshSettings;
}

void MainWindow::clearMeshes() {
    DLOG_SLOW("MainWindow::clearMeshes");
    std::vector<TopoDS_Shape> shapes;
    if (myOpPanel && myOp == Op::Triangulate) {
        shapes = myOpPanel->shapes("shapes");
    } else {
        for (Part* p : selectedObjects()) shapes.push_back(p->shape);
        for (const SubShape& sub : selectedSubShapes()) shapes.push_back(sub.shape);
    }
    std::vector<Part*> parts;
    for (const TopoDS_Shape& s : shapes) {
        Part* part = wholePartOf(s);
        if (part) {
            part->meshSettings = {};
            part->meshLocal = {};
        } else {
            int index = 0;
            part = subShapeOwner(s, index);
            if (!part || index == 0) continue;
            // Its entry and those of the sub-shapes inside it.
            QJsonArray kept;
            for (const QJsonValue& v : part->meshLocal) {
                const QJsonObject e = v.toObject();
                bool inside = false;
                const int index2 = e["index"].toInt();
                const auto found = std::find_if(subShapeTypeNames().begin(), subShapeTypeNames().end(),
                                                [&e](const auto& t) { return t.second == e["type"].toString(); });
                if (found != subShapeTypeNames().end()) {  // (s and the map: the placed shape's)
                    const TopTools_IndexedMapOfShape& map = subShapeMap(part, found->first);
                    if (index2 >= 1 && index2 <= map.Extent()) {
                        TopTools_IndexedMapOfShape in;
                        TopExp::MapShapes(s, found->first, in);
                        inside = in.Contains(map(index2));
                    }
                }
                if (!inside) kept.append(e);
            }
            part->meshLocal = kept;
        }
        if (std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
    }
    // Meshed again with what is left (shown where it was); nothing left: no mesh.
    QStringList failed;
    for (Part* part : parts) {
        if (!hasMeshSettings(part)) dropMesh(part->id);
        else if (freshMesh(part)) {
            QString error;
            if (!computeMesh(part, &error)) {
                failed << part->name + ": " + error;
                dropMesh(part->id);
            }
        }
        updateDrawings(part);
    }
    myTriangulateShown.Nullify();  // (its settings shown again)
    if (!parts.empty()) setModified(true);
    updateVisibility();
    updateInfo();
    for (Viewer* v : myViews) v->view()->Redraw();
    if (!failed.isEmpty()) showError(failed.join("\n"));
    const QString said = parts.empty() ? QString("Nothing to clear: select objects or sub-shapes.") : QString("Mesh cleared.");
    if (myOpPanel && myOp == Op::Triangulate) myOpPanel->setStatus(said, false);
    else statusBar()->showMessage(said, 4000);
}

/// Triangulate's OK: the objects of Shapes take the settings, are meshed and shown in
/// the active view; sub-shapes take their own settings, meshed over their object's mesh.
void MainWindow::applyTriangulate(std::set<int>& changed) {
    DLOG_SLOW("MainWindow::applyTriangulate");
    if (!myOpPanel) return;
    // The current tab's mesher, with its options.
    const QString mesher = meshview::meshers().value(std::max(0, myOpPanel->currentTab()));
    QJsonObject values{{"mesher", mesher}};
    for (const meshview::Option& o : meshview::options()) {
        if (!o.forMesher(mesher)) continue;
        const QString name = mesher + "/" + o.name;
        using K = meshview::Option::Kind;
        values[o.name] = o.kind == K::Choice  ? QJsonValue(o.items.value(myOpPanel->choice(name)))
                         : o.kind == K::Check ? QJsonValue(myOpPanel->option(name))
                                              : QJsonValue(myOpPanel->number(name));
    }
    const meshview::Settings settings = meshview::Settings::fromJson(values);
    const QJsonObject json = settings.toJson();
    // Objects: their settings (their sub-shapes meshed on their own keep theirs); sub-shapes: their
    // own settings, over the object's mesh. Each object meshed once.
    std::vector<Part*> parts;
    std::set<Part*> touched;  // settings changed: meshed again
    std::set<Part*> wholeTouched;  // its own settings changed: all meshed again
    std::map<Part*, int> added;    // sub-shapes added (the last entries): only they are meshed
    QStringList failed;
    auto add = [&parts](Part* part) {
        if (std::find(parts.begin(), parts.end(), part) == parts.end()) parts.push_back(part);
    };
    for (const TopoDS_Shape& s : myOpPanel->shapes("shapes")) {
        if (Part* whole = wholePartOf(s)) {
            if (whole->meshSettings != json) {
                touched.insert(whole);
                wholeTouched.insert(whole);
            }
            whole->meshSettings = json;
            add(whole);
            continue;
        }
        int index = 0;
        Part* owner = subShapeOwner(s, index);
        if (!owner || index == 0) continue;
        const QString type = subShapeTypeName(s.ShapeType());
        const QString name = QString("%1:%2_%3").arg(owner->name, type).arg(index);
        if (s.ShapeType() == TopAbs_VERTEX) {
            failed << name + ": a vertex, nothing to mesh.";
            continue;
        }
        if (s.ShapeType() == TopAbs_EDGE) {  // an edge of faces: meshed with them
            TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
            TopExp::MapShapesAndAncestors(owner->shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
            if (edgeFaces.Contains(s) && !edgeFaces.FindFromKey(s).IsEmpty()) {
                failed << name + ": an edge of faces, meshed with them (mesh the faces).";
                continue;
            }
        }
        // Its entry, the last one (meshed again: over the others).
        QJsonArray local;
        bool same = false;
        for (const QJsonValue& v : owner->meshLocal) {
            const QJsonObject e = v.toObject();
            if (e["type"].toString() == type && e["index"].toInt() == index) same = e["settings"].toObject() == json;
            else local.append(e);
        }
        local.append(QJsonObject{{"type", type}, {"index", index}, {"settings", json}});
        if (!same || local != owner->meshLocal) {
            touched.insert(owner);
            ++added[owner];
        }
        owner->meshLocal = local;
        add(owner);
    }
    for (Part* part : parts) {
        // Meshed already with exactly these settings, for this geometry: nothing computed again.
        const bool same = freshMesh(part) && !touched.count(part);
        if (!same) {
            changed.insert(part->id);
            QString error;
            // Sub-shapes only (its mesh kept): those meshed, not the whole.
            std::vector<meshview::Local> fresh;
            if (!wholeTouched.count(part) && added.count(part)) {
                const std::vector<meshview::Local> all = meshLocals(part);
                fresh.assign(all.end() - std::min<std::ptrdiff_t>(added[part], std::ptrdiff_t(all.size())), all.end());
            }
            if (!computeMesh(part, &error, fresh.empty() ? nullptr : &fresh)) {
                failed << part->name + ": " + error;
                continue;
            }
        }
        myMeshes[part->id].views.insert(activeViewId());
        updateDrawings(part);
    }
    setModified(true);
    updateVisibility();
    updateInfo();
    if (!failed.isEmpty()) showError(failed.join("\n"));
    // Faces left unmeshed (new mesh or not): said in a window, which can publish them.
    std::vector<qint64> troubled;
    for (Part* part : parts)
        if (MeshState* m = freshMesh(part); m && m->mesh->failedFaces > 0) troubled.push_back(part->uid);
    if (!troubled.empty()) QTimer::singleShot(0, this, [this, troubled] { showMeshingProblems(troubled); });
    // The mesh seen: the selection (the field, kept to change the settings and mesh again) not
    // highlighted until it changes.
    myMeshedShapes = myOpPanel->shapes("shapes");
    myMeshedUnhighlighted = true;
    myViewer->context()->UnhilightSelected(Standard_False);
    for (Viewer* v : myViews) v->view()->Redraw();
}

/// After Triangulate: the objects with faces left unmeshed, their counts in red, and a button
/// publishing those faces (one compound of copies per object) at the target. Not modal: the
/// target can still be chosen in the tree before the button.
void MainWindow::showMeshingProblems(const std::vector<qint64>& uids) {
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Meshing problems");
    dialog->setModal(false);
    auto* layout = new QVBoxLayout(dialog);
    layout->addWidget(new QLabel("Meshing problems encountered:"));
    for (qint64 uid : uids) {
        Part* part = partByUid(uid);
        MeshState* m = part ? freshMesh(part) : nullptr;
        if (!m) continue;
        auto* line = new QLabel(QString("%1: <span style='color:#d00000; font-weight:bold'>%2 / %3 faces not meshed</span>")
                                    .arg(part->name.toHtmlEscaped())
                                    .arg(m->mesh->failedFaces)
                                    .arg(m->mesh->faceCount));
        layout->addWidget(line);
    }
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* publish = new QPushButton("Publish the faces in the tree");
    connect(publish, &QPushButton::clicked, dialog, [this, uids, dialog] {
        publishUnmeshedFaces(uids);
        dialog->close();
    });
    buttons->addWidget(publish);
    auto* close = new QPushButton("Close");
    connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    dialog->show();
}

void MainWindow::publishUnmeshedFaces(const std::vector<qint64>& uids) {
    DLOG_SLOW("MainWindow::publishUnmeshedFaces");
    if (myPanel) {  // (never OK an operation behind the user's back)
        showError("Finish the operation first, then publish the faces.");
        return;
    }
    const std::set<int> before = partIds();
    std::vector<qint64> parents;
    for (qint64 uid : uids) {
        Part* part = partByUid(uid);
        MeshState* m = part ? freshMesh(part) : nullptr;
        if (!m || m->mesh->failedFaceIndices.empty()) continue;
        const TopTools_IndexedMapOfShape& faces = subShapeMap(part, TopAbs_FACE);
        TopoDS_Compound compound;
        BRep_Builder builder;
        builder.MakeCompound(compound);
        for (int i : m->mesh->failedFaceIndices)
            if (i >= 1 && i <= faces.Extent()) builder.Add(compound, BRepBuilderAPI_Copy(faces(i)).Shape());
        auto made = std::make_unique<Part>();
        made->kind = PrimKind::Compound;
        made->name = part->name + "_unmeshed";
        made->color = defaultColor(PrimKind::Compound);
        made->setShape(compound);
        made->parents = {part->uid};
        parents.push_back(part->uid);
        placeAtTarget(insertPart(std::move(made), targetCollection()));
    }
    if (parents.empty()) {
        showError("Nothing to publish (the objects or their meshes changed).");
        return;
    }
    journalAction({{"kind", "edit"}, {"title", "Unmeshed faces"}}, before, parents);
    updateVisibility();
    setModified(true);
}

bool MainWindow::meshedTriangles(QTreeWidgetItem* item, const meshview::Settings& others,
                                 meshexport::Triangles& out, QStringList& failed) {
    std::vector<Part*> parts;
    if (Part* p = partOf(item)) parts.push_back(p);
    else if (isCollection(item)) walk(item, [&](QTreeWidgetItem* it) { if (Part* p = partOf(it)) parts.push_back(p); });
    bool any = false;
    for (Part* p : parts) {
        if (isViewAid(p->kind) || isEmptyShape(p->shape)) continue;
        std::shared_ptr<const meshview::Mesh> mesh;
        if (MeshState* m = freshMesh(p)) {
            mesh = m->mesh;
        } else {
            QString error;
            mesh = meshview::compute(p->geometry, &others, meshLocals(p), &error);
            if (!mesh) {
                failed << p->name + ": " + error;
                continue;
            }
            // The mesh made for the export becomes the object's (issue 136), with those settings.
            std::const_pointer_cast<meshview::Mesh>(mesh)->geomKey = p->geomKey;
            p->meshSettings = others.toJson();
            myMeshes[p->id].mesh = mesh;
            setModified(true);
        }
        if (mesh->failedFaces > 0) failed << QString("%1: %2 / %3 faces not meshed").arg(p->name).arg(mesh->failedFaces).arg(mesh->faceCount);
        any = true;
        const meshview::Mesh* m = mesh.get();
        for (const meshview::Mesh::Face& f : m->faces) {
            const gp_Trsf trsf = p->placement * f.location.Transformation();
            const int offset = int(out.nodes.size());
            const Handle(Poly_Triangulation)& t = f.triangulation;
            for (int k = 1; k <= t->NbNodes(); ++k) out.nodes.push_back(t->Node(k).Transformed(trsf));
            for (int k = 1; k <= t->NbTriangles(); ++k) {
                int a, b, c;
                t->Triangle(k).Get(a, b, c);
                out.triangles.push_back({offset + a - 1, offset + b - 1, offset + c - 1});
            }
        }
        for (const auto& e : m->edges) {
            std::vector<int> line;
            for (const gp_Pnt& q : e) {
                line.push_back(int(out.nodes.size()));
                out.nodes.push_back(q.Transformed(p->placement));
            }
            out.lines.push_back(std::move(line));
        }
    }
    return any;
}

/// The measures' arrows keep gArrowPixels on screen: their length follows the active view's
/// zoom (checked by a timer; `force`: the size changed).
void MainWindow::refreshMeasureArrows(bool force) {
    if (!myViewer || myViewer->view().IsNull()) return;
    const double pixel = myViewer->view()->Convert(int(myViewer->devicePixelRatioF()));  // model units per pixel
    const double length = gArrowPixels * pixel;
    if (!force && gMeasureArrowLength > 0 && std::abs(length - gMeasureArrowLength) <= 0.02 * gMeasureArrowLength) return;
    gMeasureArrowLength = length;
    bool any = false;
    for (const auto& up : myParts) {
        auto dim = Handle(PrsDim_Dimension)::DownCast(up->dimension);
        if (dim.IsNull()) continue;
        dim->DimensionAspect()->ArrowAspect()->SetLength(length);
        dim->SetToUpdate();
        if (myViewer->context()->IsDisplayed(dim)) myViewer->context()->Redisplay(dim, Standard_False);
        any = true;
    }
    if (any)
        for (Viewer* v : myViews) v->view()->Redraw();
}

/// A point cloud from a CSV file: the separator asked; lines whose fields are not all numbers
/// (headers, text) are skipped; two columns = X Y (Z 0), three = X Y Z (in the model's unit).
/// One object: a compound of the points.
void MainWindow::importPointCloud() {
    DLOG_SLOW("MainWindow::importPointCloud");
    finishOperation();
    const auto settings = openSettings();
    const QString file = QFileDialog::getOpenFileName(this, "Import point cloud",
                                                      settings->value("import/lastDir").toString(),
                                                      "CSV and text (*.csv *.txt *.xyz);;All files (*)");
    if (file.isEmpty()) return;
    settings->setValue("import/lastDir", QFileInfo(file).absolutePath());
    bool ok = false;
    const QStringList choices{"Comma ,", "Semicolon ;", "Tab", "Spaces", "Other..."};
    const QString choice = QInputDialog::getItem(this, "Import point cloud", "Separator", choices,
                                                 settings->value("import/csvSeparator", 0).toInt(), false, &ok);
    if (!ok) return;
    const int which = int(choices.indexOf(choice));
    settings->setValue("import/csvSeparator", which);
    QString separator = which == 0 ? "," : which == 1 ? ";" : which == 2 ? "\t" : QString();
    if (which == 4) {
        separator = QInputDialog::getText(this, "Import point cloud", "Separator", QLineEdit::Normal, "|", &ok);
        if (!ok || separator.isEmpty()) return;
    }
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Import point cloud", "Cannot read " + file + ": " + f.errorString());
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::vector<std::array<double, 3>> points;
    int skipped = 0, twoColumns = 0, threeColumns = 0;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty()) continue;
        QStringList fields = separator.isEmpty() ? line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)
                                                 : line.split(separator);
        std::vector<double> values;
        for (QString field : fields) {
            field = field.trimmed();
            if (field.isEmpty()) continue;
            if (separator != ",") field.replace(',', '.');  // a decimal comma
            bool number = false;
            const double v = QLocale::c().toDouble(field, &number);
            if (!number) {
                values.clear();
                break;
            }
            values.push_back(v);
        }
        if (values.size() == 2) ++twoColumns;
        else if (values.size() == 3) ++threeColumns;
        else {
            ++skipped;
            continue;
        }
        points.push_back({values[0], values[1], values.size() == 3 ? values[2] : 0.0});
    }
    QApplication::restoreOverrideCursor();
    if (points.empty()) {
        QMessageBox::warning(this, "Import point cloud", "No line of 2 or 3 numbers in " + QFileInfo(file).fileName() + ".");
        return;
    }
    TopoDS_Compound cloud;
    BRep_Builder builder;
    builder.MakeCompound(cloud);
    for (const auto& p : points) builder.Add(cloud, BRepBuilderAPI_MakeVertex(gp_Pnt(p[0], p[1], p[2])).Vertex());
    const std::set<int> before = partIds();
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Imported;
    part->name = QFileInfo(file).completeBaseName();
    part->setShape(cloud);
    part->sourceFile = file;
    addPart(std::move(part));
    journalAction({{"kind", "import"}, {"title", "Import point cloud"}, {"file", QFileInfo(file).fileName()}}, before);
    statusBar()->showMessage(QString("%1 points (%2)%3").arg(points.size())
                                 .arg(threeColumns >= twoColumns ? "X Y Z" : "X Y")
                                 .arg(skipped ? QString(", %1 lines skipped").arg(skipped) : QString()),
                             6000);
}

void MainWindow::setMeshesShown(const std::vector<Part*>& parts, bool shown) {
    DLOG_SLOW("MainWindow::setMeshesShown");
    const int view = activeViewId();
    QStringList never, failed;
    for (Part* part : parts) {
        MeshState* m = freshMesh(part);
        if (!shown) {
            if (m) m->views.erase(view);
        } else if (m) {
            m->views.insert(view);
        } else if (!hasMeshSettings(part)) {
            never << part->name;
            continue;
        } else {
            QString error;
            if (!computeMesh(part, &error)) {
                failed << part->name + ": " + error;
                continue;
            }
            myMeshes[part->id].views.insert(view);
        }
        updateDrawings(part);
    }
    updateVisibility();
    updateInfo();
    for (Viewer* v : myViews) v->view()->Redraw();
    QStringList message;
    if (!never.isEmpty()) message << "Never meshed (Triangulate first): " + never.join(", ");
    if (!failed.isEmpty()) message << failed.join("  ");
    if (!message.isEmpty()) showError(message.join("\n"));
}

/// A 3D view's title (its window or tab), saved in the study.
void MainWindow::renameView(Viewer* view) {
    for (QDockWidget* d : myViewDocks) {
        if (!d->isAncestorOf(view)) continue;
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Rename view", "Name", QLineEdit::Normal, d->windowTitle(), &ok).trimmed();
        if (!ok) return;
        d->setWindowTitle(name.isEmpty() ? QString("3D view %1").arg(view->id()) : name);
        setModified(true);
        return;
    }
}

/// The active 3D view alone on the whole screen: no menu bar, toolbars, docks, status bar, other
/// views or view bar; Esc (or F11 again) brings everything back as it was.
void MainWindow::setFullScreenView(bool on) {
    if (on == myFullScreen) {
        if (on) setFullScreenView(false);  // F11 again: back
        return;
    }
    QDockWidget* activeDock = nullptr;
    for (QDockWidget* d : myViewDocks)
        if (myViewer && d->isAncestorOf(myViewer)) activeDock = d;
    if (on) {
        myFullScreenState = saveState();
        myFullScreenViewArea = myViewArea->saveState();
        myFullScreenWasMaximized = isMaximized();
        myFullScreen = true;
        menuBar()->hide();
        statusBar()->hide();
        for (QToolBar* bar : findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly)) bar->hide();
        for (QDockWidget* d : findChildren<QDockWidget*>(QString(), Qt::FindDirectChildrenOnly)) d->hide();
        for (QDockWidget* d : myViewDocks)
            if (d != activeDock) d->hide();
        if (activeDock) {
            activeDock->setTitleBarWidget(new QWidget(activeDock));  // no title
            if (auto* bar = activeDock->findChild<QToolBar*>("viewBar")) bar->hide();
        }
        showFullScreen();
    } else {
        myFullScreen = false;
        menuBar()->show();
        statusBar()->show();
        for (QDockWidget* d : myViewDocks) {
            if (QWidget* title = d->titleBarWidget()) {
                d->setTitleBarWidget(nullptr);
                title->deleteLater();
            }
            if (auto* bar = d->findChild<QToolBar*>("viewBar")) bar->show();
            d->show();
        }
        if (myFullScreenWasMaximized) showMaximized();
        else showNormal();
        restoreState(myFullScreenState);
        myViewArea->restoreState(myFullScreenViewArea);
    }
}

void MainWindow::setViewAntialiasing(Viewer* view, bool on) {
    view->setAntialiasing(on);
    for (QDockWidget* d : myViewDocks)
        if (d->isAncestorOf(view))
            if (auto* a = d->findChild<QAction*>("antialiasing")) {
                QSignalBlocker block(a);
                a->setChecked(on);
            }
}

void SceneTree::setNameScroll(int pixels) {
    const int value = std::clamp(pixels, 0, maxNameScroll());
    if (value == myNameScroll) return;
    myNameScroll = value;
    viewport()->update();
}

int SceneTree::maxNameScroll() const {
    // Every row shown when scrolled vertically (all its folders unfolded), its whole width.
    int widest = 0;
    const int indent = indentation();
    const int icon = iconSize().isValid() ? iconSize().width() : 16;
    for (QTreeWidgetItemIterator it(const_cast<SceneTree*>(this)); *it; ++it) {
        QTreeWidgetItem* item = *it;
        int depth = 0;
        bool shown = !item->isHidden();
        for (QTreeWidgetItem* up = item->parent(); up && shown; up = up->parent()) {
            shown = up->isExpanded() && !up->isHidden();
            ++depth;
        }
        if (!shown) continue;
        QFont f = item->font(0);
        f.setBold(true);  // (targets and labels are bold: the widest case)
        const int text = QFontMetrics(f).horizontalAdvance(item->text(0));
        widest = std::max(widest, indent * (depth + (rootIsDecorated() ? 1 : 0)) + icon + text + 16);
    }
    return std::max(0, widest - columnWidth(0));
}

void SceneTree::wheelEvent(QWheelEvent* event) {
    // Shift + wheel (or a sideways wheel): the names column sideways.
    const QPoint delta = event->angleDelta();
    const int sideways = (event->modifiers() & Qt::ShiftModifier) ? (delta.y() != 0 ? delta.y() : delta.x()) : delta.x();
    if (sideways != 0 && ((event->modifiers() & Qt::ShiftModifier) || delta.y() == 0)) {
        setNameScroll(myNameScroll - sideways / 3);
        event->accept();
        return;
    }
    QTreeWidget::wheelEvent(event);
}

QPointF SceneTree::shifted(const QPointF& pos) const {
    const int x0 = columnViewportPosition(0), w0 = columnWidth(0);
    if (myNameScroll <= 0 || pos.x() < x0 || pos.x() >= x0 + w0) return pos;
    return QPointF(std::min(pos.x() + myNameScroll, double(x0 + w0 - 1)), pos.y());
}

void SceneTree::mouseDoubleClickEvent(QMouseEvent* event) {
    QMouseEvent moved(event->type(), shifted(event->position()), event->scenePosition(), event->globalPosition(),
                      event->button(), event->buttons(), event->modifiers());
    QTreeWidget::mouseDoubleClickEvent(&moved);
}

bool SceneTree::edit(const QModelIndex& index, EditTrigger trigger, QEvent* event) {
    // Renaming: the names column scrolled to the item's start (its folders' indentation hidden).
    if (index.isValid() && index.column() == 0 && (trigger == AllEditTriggers || trigger == EditKeyPressed)) {
        int depth = 0;
        for (QModelIndex up = index.parent(); up.isValid(); up = up.parent()) ++depth;
        const int start = indentation() * depth;
        if (myNameScroll > start || myNameScroll + columnWidth(0) < start + 60) setNameScroll(start);
    }
    return QTreeWidget::edit(index, trigger, event);
}
