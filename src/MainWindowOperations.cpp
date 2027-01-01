// MainWindow: the operations: their panel, preview, result, OK and Cancel (each operation's own: MainWindowCompute*.cpp, MainWindowSetup*.cpp).
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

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

/// A press on a widget: a callback (the table's Tangent to fields: clicked, they pick).
class PressFilter : public QObject {
public:
    PressFilter(QObject* parent, std::function<void()> f) : QObject(parent), myF(std::move(f)) {}
    bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::MouseButtonPress) myF();
        return false;
    }
private:
    std::function<void()> myF;
};


QColor toQColor(const Quantity_Color& c) {
    Standard_Real r, g, b;
    c.Values(r, g, b, Quantity_TOC_sRGB);
    return QColor::fromRgbF(float(r), float(g), float(b));
}

/// The default scale factor of fillets and chamfers (panel field "OCC factor"): the shape is
/// scaled up 100 times when the model is in meters (OpenCascade often fails on small shapes).
double MainWindow::filletScale() const {
    return myUnitMeters ? 100.0 : 1.0;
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
                if (auto* del = op->findChild<QCheckBox*>("deleteParents")) {  // Delete parents beside it
                    auto* besideBox = new QCheckBox("Delete parents");
                    besideBox->setObjectName("deleteParentsBelow");
                    besideBox->setToolTip("Once done: the objects it was made from deleted");
                    besideBox->setChecked(del->isChecked());
                    besideBox->setEnabled(del->isEnabled());
                    connect(besideBox, &QCheckBox::toggled, this, [this](bool on) {
                        if (myOpPanel) myOpPanel->setOption("deleteParents", on, true);
                    });
                    row->addWidget(besideBox);
                    myDeleteParentsBox = besideBox;
                }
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
    // Fillet, Chamfer, Taper faces: the object first ("Shape"), then its edges / faces: what is selected gives both
    // (edges / faces selected: their object and them; the object: it, its edges / faces to click).
    if ((myOp == Op::Fillet || myOp == Op::Chamfer || myOp == Op::Taper) && myOpPanel) {
        const auto picks = selectionInputs();
        if (!picks.empty()) {
            Part* owner = nullptr;
            bool several = false;
            std::vector<std::pair<TopoDS_Shape, QString>> subs;
            for (const auto& [shape, name] : picks) {
                int index = 0;
                Part* whole = wholePartOf(shape);
                Part* o = whole ? whole : subShapeOwner(shape, index);
                if (!o) continue;
                if (owner && o != owner) several = true;
                owner = o;
                if (!whole) subs.push_back({shape, name});
            }
            if (several) {
                showError("The selection holds several objects: one at a time (its " +
                          QString(myOp == Op::Taper ? "faces" : "edges") + ").");
            } else if (owner) {
                myOpPanel->setFieldShape("shape", owner->shape, owner->name);
                const QString list = myOp == Op::Taper ? "faces" : "edges";
                QString ignored;
                if (!subs.empty()) myOpPanel->setFieldShapes(list, subs, &ignored);
                myOpPanel->activateField(myOp == Op::Taper ? "neutral" : list);
            }
            mySyncingPanel = false;
            syncPanelField(true);
            updateOp();
            updateInputMarker();
            return;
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

/// The colors of the fillet contours (tables and marks).
QColor filletColor(int i) {
    static const QColor colors[] = {QColor("#E0301E"), QColor("#1E8E3E"), QColor("#1F5FD6"), QColor("#E08A00"),
                                    QColor("#9B30C8"), QColor("#00939C"), QColor("#C2185B"), QColor("#6D8B00")};
    return colors[i % 8];
}

/// Variable radius: a table per contour (its color, its edges), one point per row:
/// its position along the contour (0..1) and the radius there. Rows typed are kept
/// for the contours still there.
/// 2D fillets, Variable radius: one table, a row per point (its name, its radius).
void MainWindow::rebuildPointRadii(const QStringList& keys, const std::vector<QString>& titles) {
    myFilletKeys = keys;
    if (!myFilletTables) return;
    QLayout* layout = myFilletTables->layout();
    while (QLayoutItem* item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    auto* table = new QTableWidget(int(keys.size()), 2);
    table->setObjectName("pointRadii");
    table->setHorizontalHeaderLabels({"Point", "Radius"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    for (int r = 0; r < keys.size(); ++r) {
        auto* name = new QTableWidgetItem(titles[size_t(r)]);
        name->setFlags(Qt::ItemIsEnabled);
        table->setItem(r, 0, name);
        const auto& rows = myFilletRows[keys[r]];
        table->setItem(r, 1, new QTableWidgetItem(rows.empty() ? QString() : rows.front().second));
    }
    table->setMinimumHeight(table->verticalHeader()->defaultSectionSize() * std::min<int>(8, int(keys.size()) + 2));
    connect(table, &QTableWidget::itemChanged, this, [this, keys](QTableWidgetItem* item) {
        if (!item || item->column() != 1 || item->row() >= keys.size()) return;
        myFilletEdited.insert(keys[item->row()]);
        myFilletRows[keys[item->row()]] = {{"0", item->text()}};
        QTimer::singleShot(0, this, [this] {
            if (myOp == Op::Fillet && myOpPanel) updateOp();
        });
    });
    layout->addWidget(table);
}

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
/// An operation by its title, or by one it had before (studies and agents still give it): "Merge edges", "Insert part".
std::optional<MainWindow::Op> MainWindow::opOfTitle(const QString& title) {
    static const std::map<QString, Op> former{{"merge edges", Op::MergeEdges}, {"insert part", Op::LibraryImport}};
    for (const auto& [op, t] : opTitles())
        if (t.compare(title, Qt::CaseInsensitive) == 0) return op;
    if (const auto it = former.find(title.toLower()); it != former.end()) return it->second;
    return std::nullopt;
}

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
        {Op::AddSubShapes, "Add sub-shapes"}, {Op::Projection, "Projection"}, {Op::Restore, "Restore"}, {Op::ReverseEdges, "Reverse"}, {Op::MergeEdges, "Merge"}, {Op::Path, "New path"}, {Op::Curvature, "Curvature"}, {Op::Continuity, "Continuity"}, {Op::Ruled, "Ruled surface"}, {Op::LoftOutlines, "Loft from outlines"}, {Op::Blend, "Blend"}, {Op::Deform, "Deform face"}, {Op::Draft, "Draft analysis"}, {Op::FitSurface, "Fit surface"}, {Op::Extend, "Extend face"}, {Op::Mate, "Mate"}, {Op::MateCoincident, "Coincident mate"}, {Op::MateParallel, "Parallel mate"}, {Op::MatePerpendicular, "Perpendicular mate"}, {Op::MateConcentric, "Concentric mate"}, {Op::MateDistance, "Distance mate"}, {Op::MateAngle, "Angle mate"}, {Op::MateFix, "Fix part"}, {Op::MateGear, "Gear mate"}, {Op::MateRack, "Rack mate"}, {Op::MateBelt, "Belt"}, {Op::JointRigid, "Rigid joint"}, {Op::JointRevolute, "Revolute joint"}, {Op::JointSlider, "Slider joint"}, {Op::JointCylindrical, "Cylindrical joint"}, {Op::JointPlanar, "Planar joint"}, {Op::JointBall, "Ball joint"}, {Op::JointHelical, "Helical joint"}, {Op::JointPoint, "Point contact"}, {Op::JointSphereCylinder, "Sphere-cylinder joint"}, {Op::JointLine, "Line contact"}, {Op::JointPin, "Pin-in-sphere joint"}, {Op::AssemblyDrag, "Drag assembly"}, {Op::MotorRotation, "Rotation motor"}, {Op::MotorTranslation, "Translation motor"}, {Op::AssemblyPlay, "Play assembly"}, {Op::Touch, "Touch"}, {Op::Flange, "Flange"}, {Op::Unfold, "Unfold"}, {Op::Bend, "Bend"}, {Op::Hollow, "Hollow"}, {Op::Thread, "Thread"}, {Op::Gear, "Gear teeth"}, {Op::Taper, "Taper faces"}, {Op::Text, "New text"}, {Op::Hole, "Holes"}, {Op::MassProps, "Mass properties"}, {Op::Explode, "Exploded view"}, {Op::Interference, "Interferences"}, {Op::Boundary, "Get boundary shapes"}, {Op::Rebuild, "Rebuild"}, {Op::Match, "Match surface"}, {Op::TrimSurfaces, "Trim surfaces"}, {Op::FaceFillet, "Rolling fillet"}, {Op::Wrap, "Wrap"}, {Op::Flatten, "Flatten"}, {Op::Flow, "Flow along curve"}, {Op::Deviation, "Deviation"}, {Op::Patch, "Patch"},
        {Op::Normal, "Normal"},         {Op::Tangent, "Tangent"},     {Op::ClosestPoints, "Closest points"},
        {Op::MeasureDistance, "Distance"}, {Op::MeasureAngle, "Angle"}, {Op::MeasureRadius, "Radius"},
        {Op::Primitive, "New primitive"}, {Op::Circle, "New circle"}, {Op::Arc, "New arc"},
        {Op::Disk, "New disk"}, {Op::Rectangle, "New rectangle"}, {Op::Plane, "New plane"}, {Op::ChangeColor, "Change color"},
        {Op::Transparency, "Transparency"}, {Op::Deflection, "Display precision"}, {Op::Triangulate, "Triangulate"}, {Op::Offset, "Offset"}, {Op::Sketch, "New sketch"},
        {Op::Ellipse, "New ellipse"}, {Op::Curve, "New curve"}, {Op::LibraryImport, "Insert"}, {Op::EllipseArc, "New ellipse arc"}, {Op::Sweep, "Sweep"},
        {Op::Helix, "Helical extrusion"}, {Op::CutPlane, "Cutting plane"}};
    return titles;
}

/// The default name of what an operation makes (Merged_1): after the operation, not the result's type. Empty: the
/// type's (the New ... operations and the primitives, whose operation is that type).
QString MainWindow::opBaseName(Op op) {
    static const std::map<Op, QString> names = {
        {Op::Block, "Block"},         {Op::Filling, "Filling"},       {Op::Revolution, "Revolution"},
        {Op::Extrusion, "Extrusion"}, {Op::Translation, "Translated"}, {Op::Rotation, "Rotated"},
        {Op::MoveTo, "Moved"},        {Op::Scale, "Scaled"},          {Op::Mirror, "Mirrored"},
        {Op::Split, "Split"},         {Op::Fillet, "Filleted"},       {Op::Chamfer, "Chamfered"},
        {Op::Sew, "Sewn"},            {Op::Fuse, "Fused"},            {Op::Common, "Common"},
        {Op::Cut, "Cut"},             {Op::RemoveSubShapes, "Removed"}, {Op::AddSubShapes, "Added"},
        {Op::Detach, "Detached"},     {Op::Projection, "Projected"},  {Op::Restore, "Restored"},
        {Op::ReverseEdges, "Reversed"}, {Op::MergeEdges, "Merged"},   {Op::Ruled, "Ruled"},
        {Op::LoftOutlines, "Loft"},   {Op::Blend, "Blend"},           {Op::Deform, "Deformed"},
        {Op::FitSurface, "Fitted"},   {Op::Extend, "Extended"},       {Op::Flange, "Flange"},
        {Op::Unfold, "Unfolded"},     {Op::Bend, "Bent"},             {Op::Hollow, "Hollowed"},
        {Op::Thread, "Threaded"},     {Op::Gear, "Gear"},             {Op::Taper, "Tapered"},
        {Op::Hole, "Holed"},          {Op::Offset, "Offset"},         {Op::Sweep, "Sweep"},
        {Op::Helix, "Helix"},         {Op::Rebuild, "Rebuilt"},       {Op::Match, "Matched"},
        {Op::TrimSurfaces, "Trimmed"}, {Op::FaceFillet, "Fillet"},  {Op::Wrap, "Wrapped"},
        {Op::Flatten, "Flat"},        {Op::Flow, "Flowed"},           {Op::Patch, "Patched"}};
    const auto it = names.find(op);
    return it == names.end() ? QString() : it->second;
}

void MainWindow::finishOperation(bool accept) {
    DLOG_SLOW("MainWindow::finishOperation");
    // OK while the panel says an error: the error in the popup (now it counts), the panel kept open.
    if (accept && myOpPanel && myOpPanel->statusIsError() && !myOpPanel->statusText().isEmpty()) {
        showError(myOpPanel->statusText());
        return;
    }
    if ((myOp == Op::AssemblyDrag || myOp == Op::AssemblyPlay || myOp == Op::Touch) && myOpPanel && !myClosingDrag) {  // OK: the parts stay where they were dragged; Esc: back
        finishAssemblyDrag(accept);
        return;
    }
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
    if (accept && myOp == Op::Draft && !myDraftFaceColors.empty()) applyDraftColors();
    myDraftFaceColors.clear();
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
    // Edit with Make a copy changed (a copy made by mistake, or the other way): the result made as it was (a copy, or
    // in place), then turned into the other kind (changeCopyKind, below): as if it had been made so at first.
    int copyChange = 0;  // 1: a copy becomes the object changed in place; -1: the other way
    if (accept && myRemakeEdited && myOpPanel && myOpPanel->hasOption("copy"))
        if (const Part* edited = partByUid(myRemakeEdited); edited && !edited->ghost) {
            const bool wasInPlace = edited->remake["inPlace"].toBool(), nowCopy = myOpPanel->option("copy");
            copyChange = !wasInPlace && !nowCopy ? 1 : wasInPlace && nowCopy ? -1 : 0;
            if (copyChange) {
                myOpPanel->setOption("copy", copyChange > 0, false);
                updateOpNow();
            }
        }
    // Insert part with other parameters: made now if it is still being made (OK takes those values, never nothing).
    if (accept && myOp == Op::LibraryImport && myOpPanel) {
        const QScopedValueRollback now(myLibrarySync, true);
        updateOp();
    }
    // The preview was off: the result computed now (a move too: what it moves counts as changed, and it is baked below).
    if (accept && myOpPanel && myOpPanel->hasOption("preview") && !myOpPanel->option("preview")) {
        myComputeOnOk = true;
        updateOp();
        myComputeOnOk = false;
        if (!refuseLocked()) return;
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
    // Its inputs deleted by it (Delete the sources / tools / parents): kept as ghosts when it is parametric (its
    // remake reads them again); its recipe is given only once it is journaled, after they go.
    const QScopedValueRollback keep(myInputsKept, std::set<qint64>());
    if (accept && !record.remake.isEmpty()) {
        myInputsKept.insert(record.inputs.begin(), record.inputs.end());
        myInputsKept.insert(record.tools.begin(), record.tools.end());
    }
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
        for (const Part* t : applyRemakeEdit(record)) {  // (all the operation made: their descendants stale)
            changed.insert(t->id);
            reshaped.insert(t->id);
        }
        if (copyChange) changeCopyKind(partByUid(myRemakeEdited), copyChange > 0, record);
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
                          myOp == Op::Compound || myOp == Op::Translation || myOp == Op::Rotation) &&
               (!myInPlace.empty() || !myInPlaceDeleted.empty())) {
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
    if (accept) {  // its options: Delete tools, Hide parents, Delete parents
        deleteOperationTools(changed, reshaped, deletedRefs);
        hideOrDeleteParents(changed, deletedRefs);
    }
    if (myGrabbing) {
        myGrabbing = false;
        statusBar()->clearMessage();
    }
    clearGrabLines();
    for (Part* part : std::vector<Part*>(myTinted.begin(), myTinted.end())) setTinted(part, false);
    myTransformed.clear();
    myPanelBox->hide();  // (out of the dock's layout at once: deleted later, operations run in a row must not pile up)
    myPanelBox->deleteLater();  // the panel with it
    myPanelBox = nullptr;
    myPanel = nullptr;
    myOpPanel = nullptr;
    myLibraryParams = nullptr;  // (gone with the panel)
    QTimer::singleShot(0, this, [this] { updateUndoActions(); });  // (Undo button: no operation open any more)
    myPartPreview.reset();
    myTangentPickRow = -1;  // (a row's glow gone with the panel)
    myTangentGlow.Nullify();
    if (!myCutPreview.IsNull()) {  // (a cutting plane's: its object made, the preview goes)
        myViewer->context()->Remove(myCutPreview, Standard_False);
        myCutPreview.Nullify();
    }
    updateInputMarker();  // removes it
    if (!myQuietRemake) {  // (an object made again: nothing shown or hidden, the selection modes untouched)
        updateVisibility();
        setSubShapeTypes({});  // back to "no filter": whole objects
    }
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
        if (!part || isPartPiece(part) || part->kind == PrimKind::PartFile) continue;  // (a Part only moves)
        takeRemakeInPlace(part, g, record, before);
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
            if (const Part* p = partOf(it); p && !isPartPiece(p)) {  // (a Part's pieces: the Part stands for them)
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
    // A joint with values typed: the assembly takes them (its parts where they say).
    if (accept && !myQuietRemake && isMateOp(myOp) && anyDrivenJoint()) solveMates(nullptr);
    if (accept) myNextUndoLabel = myOpTitle;  // "Undo Translation"...
    endUndoGroup();
    myNextUndoLabel.clear();
}

namespace {
/// A recipe's value set (an option, a number...).
void setRemakeValue(QJsonObject& remake, const QString& name, const QJsonValue& value) {
    QJsonArray values = remake["values"].toArray();
    for (int i = 0; i < values.size(); ++i) {
        QJsonObject v = values[i].toObject();
        if (v["name"].toString() != name) continue;
        v["value"] = value;
        values[i] = v;
    }
    remake["values"] = values;
}
}  // namespace

/// What is made from `from` (its parents, its recipe's inputs) made from `to` instead; not the objects `skip`, nor those
/// whose uid is in `keep`.
void MainWindow::repointChildren(qint64 from, qint64 to, const std::set<const Part*>& skip, const std::set<qint64>& keep) {
    for (const auto& up : myParts) {
        Part* c = up.get();
        if (skip.count(c) || keep.count(c->uid)) continue;
        bool touched = false;
        for (qint64& u : c->parents)
            if (u == from) u = to, touched = true;
        QJsonObject in = c->remake["inputs"].toObject();
        for (auto f = in.begin(); f != in.end(); ++f) {
            QJsonArray refs = f.value().toArray();
            for (int k = 0; k < refs.size(); ++k) {
                QJsonObject ref = refs[k].toObject();
                if (ref["uid"].toInteger() == from) ref["uid"] = to, touched = true;
                refs[k] = ref;
            }
            f.value() = refs;
        }
        if (touched && c->hasRemake()) c->remake["inputs"] = in;
    }
}

/// Edit, Make a copy changed: `p`, made as before, becomes the other kind. toInPlace: the copy takes its source's place
/// (its name, its place in the tree; what was made from the source now made from it), the source a ghost (its state
/// before). Otherwise: the source as it was comes back (an object again), `p` a copy beside it, named anew.
void MainWindow::changeCopyKind(Part* p, bool toInPlace, const OpRecord& record) {
    if (!p) return;
    if (toInPlace) {
        Part* source = record.inputs.empty() ? nullptr : partByUid(record.inputs.front());
        if (!source || source->ghost || source == p) return;
        const qint64 old = source->uid;
        setRemakeValue(p->remake, "copy", false);
        p->remake["inPlace"] = true;
        p->remake["self"] = old;
        // What was made from the source (not this operation's other inputs, its tools): made from it now.
        const std::set<qint64> tools(record.inputs.begin() + 1, record.inputs.end());
        repointChildren(old, p->uid, {p, source}, tools);
        // Its name and place: the source's.
        QTreeWidgetItem* place = itemFor(source);
        QTreeWidgetItem* it = itemFor(p);
        if (place && it && place != it) {
            QSignalBlocker block(myTree);
            QTreeWidgetItem* host = it->parent();
            if (host) host->removeChild(it); else myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(it));
            if (QTreeWidgetItem* folder = place->parent()) folder->insertChild(folder->indexOfChild(place) + 1, it);
            else myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(place) + 1, it);
        }
        const QString name = source->name;
        makeGhost(source);  // (its state before: what p is made from)
        if (it) it->setText(kColName, name);
        markDescendantsStale({p->uid});
    } else {
        Part* source = partByUid(p->remake["self"].toInteger());
        QString why;
        if (!source || !restoreGhost(source, why)) return;
        p->remake.remove("inPlace");
        p->remake.remove("self");
        setRemakeValue(p->remake, "copy", true);
        p->parents.clear();
        for (qint64 uid : liveParents(record.inputs))
            if (uid != p->uid) p->parents.push_back(uid);
        p->stale = true;  // (made again as a copy: applyRemakeEdit's Update, just after)
        // What was made from the object: from the source again (the copy is made from it, beside it).
        repointChildren(p->uid, source->uid, {p, source}, {});
        markDescendantsStale({source->uid});
        if (QTreeWidgetItem* it = itemFor(p)) it->setText(kColName, QString("%1_%2").arg(prim::kindName(p->kind)).arg(++myCounters[p->kind]));
    }
    updateVisibility();
    refreshGhostTree();
}

/// Delete tools (Split, Cut), on OK: whole objects deleted, sub-shapes removed from their objects (one left empty:
/// deleted); not an object the operation just changed in place, not a locked one.
void MainWindow::deleteOperationTools(std::set<int>& changed, std::set<int>& reshaped, QJsonArray& deletedRefs) {
    if (!myOpPanel || !myOpPanel->hasOption("deleteTools") || !myOpPanel->option("deleteTools")) return;
    std::vector<TopoDS_Shape> tools;
    for (const TopoDS_Shape& t : myOpPanel->shapes("tools")) {
        Part* whole = wholePartOf(t);
        if (whole && (changed.count(whole->id) || isLocked(whole))) continue;
        tools.push_back(t);
    }
    myInPlaceDeleted.clear();
    removeSources(tools, nullptr);
    myInPlace.erase(std::remove_if(myInPlace.begin(), myInPlace.end(), [this](const auto& e) { return isLocked(e.first); }),
                    myInPlace.end());
    myInPlaceDeleted.erase(std::remove_if(myInPlaceDeleted.begin(), myInPlaceDeleted.end(), [this](Part* d) { return isLocked(d); }),
                           myInPlaceDeleted.end());
    for (const Part* d : myInPlaceDeleted) deletedRefs.append(journalRef(d));
    for (const auto& [part, shape] : myInPlace) {
        changed.insert(part->id);
        reshaped.insert(part->id);
    }
    if (!myInPlace.empty() || !myInPlaceDeleted.empty()) applyInPlace();
    myInPlace.clear();
}

/// The objects the operation's main inputs come from (whole, also when only sub-shapes of them were given), once
/// each, ghosts left out.
std::vector<Part*> MainWindow::operationSources() {
    std::vector<Part*> sources;
    const QString field = myOpPanel->mainFieldName().isEmpty() ? QString("shapes") : myOpPanel->mainFieldName();
    for (const TopoDS_Shape& s : myOpPanel->shapes(field)) {
        int index = 0;
        Part* source = wholePartOf(s);
        if (!source) source = subShapeOwner(s, index);
        if (source && !source->ghost && std::find(sources.begin(), sources.end(), source) == sources.end()) sources.push_back(source);
    }
    return sources;
}

/// Hide parents (issue 234) / Delete parents, on OK: the sources that stay (a new object made: Make a copy, where it
/// is an option) hidden in the active view, or deleted; not one changed in place, nor deleted when locked.
void MainWindow::hideOrDeleteParents(const std::set<int>& changed, QJsonArray& deletedRefs) {
    if (myRemakeEdited || myQuietRemake || !myOpPanel || (myOpPanel->hasOption("copy") && !myOpPanel->option("copy"))) return;
    const auto checked = [this](const char* option) { return myOpPanel->hasOption(option) && myOpPanel->option(option); };
    const bool hide = checked("hideParents"), remove = checked("deleteParents");
    if (!hide && !remove) return;
    std::vector<TopoDS_Shape> parents;
    for (Part* source : operationSources()) {
        if (changed.count(source->id)) continue;
        if (hide) setPartVisible(source, false);
        if (remove && !isLocked(source)) parents.push_back(source->shape);
    }
    if (parents.empty()) return;
    myInPlace.clear();
    myInPlaceDeleted.clear();
    removeSources(parents, nullptr);
    for (const Part* d : myInPlaceDeleted) deletedRefs.append(journalRef(d));
    if (!myInPlace.empty() || !myInPlaceDeleted.empty()) applyInPlace();
    myInPlace.clear();
    myInPlaceDeleted.clear();
}

/// Parametric, in place: `part` becomes a new object (a new uid) taking the source's place (its name, folder, looks),
/// its recipe the operation on the source; the source as it was (`was`) becomes a ghost keeping its uid, just before
/// it in the tree. What was made from the source follows the new object, except the operation's own tools and what
/// lies between them and the source (an edge through its corners splitting it): they stay on the ghost, made from it
/// (no loop); and what this operation made (`existing`: the objects there before it).
void MainWindow::takeRemakeInPlace(Part* part, const Part& was, const OpRecord& record, const std::set<int>& existing) {
    const Part& g = was;
    const std::set<int>& before = existing;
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
    TopoDS_Shape picked = myPanel ? myPanel->highlightedShape() : TopoDS_Shape();
    if (!myTangentGlow.IsNull() && myOp == Op::Face && myOpPanel) picked = myTangentGlow;  // (its tangency being picked)
    if (!picked.IsNull()) {
        // Fluorescent yellow (not the white inputs, the magenta preview, the cyan pre-selection, the red tools nor a
        // channel's color), wider than the white wireframe, above everything (the preview too): never lost.
        const Quantity_Color fluo(0.85, 1.0, 0.0, Quantity_TOC_sRGB);
        myHighlightMarker = marker(picked, fluo);
        myHighlightMarker->SetWidth(6.0);
        myHighlightMarker->Attributes()->SetPointAspect(pointAspect(fluo, int(gPointSize) + 4));
        ctx->SetZLayer(myHighlightMarker, Graphic3d_ZLayerId_Topmost);
        ctx->SetDisplayPriority(myHighlightMarker, 10);  // (the highest)
        ctx->Redisplay(myHighlightMarker, Standard_False);
    }
    ctx->UpdateCurrentViewer();
}

/// The panel's current tab expects edges (axis, vector), vertices (points) or
/// nothing (typed values): the selection mode follows.
void MainWindow::applyPanelSelectionMode() {
    DLOG_SLOW("MainWindow::applyPanelSelectionMode");
    if (!myPanel || myQuietRemake) return;  // (an object made again: nothing is clicked, the modes stay as they are)
    const TopAbs_ShapeEnum expected = myPanel->expectedInput();
    const QScopedValueRollback applying(myApplyingPanelMode, true);
    if (expected == OperationPanel::kUserSelectionMode)
        setSubShapeTypes(mySubShapeTypesBefore);
    else if (myOp == Op::Face && myOpPanel && myOpPanel->activeField() == "tangentPick")
        setSubShapeTypes({TopAbs_FACE, TopAbs_EDGE});  // (a row's tangency: a face, or an edge to leave along)
    else if ((myOp == Op::Fillet || myOp == Op::Chamfer) && expected == TopAbs_EDGE)
        setSubShapeTypes({TopAbs_EDGE, TopAbs_VERTEX});  // (their points too: 2D fillets / chamfers)
    else
        setSubShapeTypes(expected == TopAbs_SHAPE ? std::set<TopAbs_ShapeEnum>{}
                                                  : std::set<TopAbs_ShapeEnum>{expected});
}

/// Applies a new color (the geometry is unchanged).
/// Draft analysis' OK: each face of the objects analyzed colored by its draft (red undercut, yellow too little, green),
/// on the objects themselves or (Make a copy) on copies of them.
void MainWindow::applyDraftColors() {
    const bool copy = myOpPanel && myOpPanel->hasOption("copy") && myOpPanel->option("copy");
    for (const auto& [part, faces] : myDraftFaceColors) {
        Part* target = part;
        if (copy) {
            auto c = std::make_unique<Part>();
            const TopoDS_Shape shape = BRepBuilderAPI_Copy(part->shape).Shape();  // (the same face numbering)
            c->kind = kindFor(shape);
            c->color = part->color;
            c->setShape(shape);
            c->name = nextName(part->name + "_draft");
            for (const auto& [index, rgb] : faces) c->subColors[{int(TopAbs_FACE), index}] = rgb;
            placeAtTarget(insertPart(std::move(c), targetCollection()));
            continue;
        }
        if (isLocked(target)) continue;
        for (const auto& [index, rgb] : faces) target->subColors[{int(TopAbs_FACE), index}] = rgb;
        recolor(target);
    }
    updateVisibility();
    setModified(true);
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

/// The recipe of a point at `at`: New point with its coordinates.
QJsonObject MainWindow::pointRemake(const gp_Pnt& at) {
    const QJsonArray values{QJsonObject{{"name", "x"}, {"value", at.X()}}, QJsonObject{{"name", "y"}, {"value", at.Y()}},
                            QJsonObject{{"name", "z"}, {"value", at.Z()}}};
    return QJsonObject{{"op", "New point"}, {"tab", 0}, {"inputs", QJsonObject()}, {"values", values}};
}

/// A point made on the fly: a ghost (out of the tree's sight), what the operation's result is made from.
Part* MainWindow::createGhostPoint(const gp_Pnt& at) {
    auto part = std::make_unique<Part>();
    part->kind = PrimKind::Point;
    part->name = "Point";
    part->color = defaultColor(PrimKind::Point);
    part->base = {at.X(), at.Y(), at.Z()};
    part->setShape(part->buildShape());
    // Its recipe: New point there (Edit moves it); snapped, its parent is what it is snapped to and it follows it on
    // Update.
    part->remake = pointRemake(at);
    if (const QJsonObject ref = snapRef(myViewer); !ref.isEmpty() && ref["uid"].toInteger() != 0) {
        part->parents = {ref["uid"].toInteger()};
        if (const QJsonObject snap = snapRecipe(ref, at); !snap.isEmpty()) part->remake["snap"] = snap;
    }
    QTreeWidgetItem* item = insertPart(std::move(part), nullptr);
    Part* p = partOf(item);
    if (p) makeGhost(p);
    updateVisibility();
    return p;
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

std::vector<Handle(AIS_InteractiveObject)> MainWindow::analysisMarks(Part& part, const Quantity_Color& color,
                                                                    QList<QPair<QString, QString>>* lines, QString* why) {
    std::vector<Handle(AIS_InteractiveObject)> marks;
    for (const auto& m : part.marks)  // (the old ones go)
        if (!m.IsNull() && m->HasInteractiveContext()) m->GetContext()->Remove(m, Standard_False);
    part.marks.clear();
    const QJsonObject s = part.analysis;
    if (part.shape.IsNull()) return marks;
    auto keepLines = [&](const QList<QPair<QString, QString>>& values) {  // (Info shows them once published)
        QJsonArray rows;
        for (const auto& [label, value] : values) rows.append(QJsonArray{label, value});
        part.analysis["lines"] = rows;
        if (lines) *lines = values;
    };
    if (s["op"].toString() == "Continuity") {
        // Each object analyzed (a child of the shape): its edges given (indices; none: all shared by two faces).
        const QJsonArray edgeLists = s["edges"].toArray(), names = s["names"].toArray();
        const double gapTol = s["gapTolerance"].toDouble(), angleTol = s["angleTolerance"].toDouble(),
                     curvatureTol = s["curvatureTolerance"].toDouble() / 100;
        const int measure = s["measure"].toInt(), map = s["colormap"].toInt();
        struct Dot {
            gp_Pnt at;
            double value;
        };
        std::vector<Dot> dots;
        int edges = 0, bad0 = 0, bad1 = 0, bad2 = 0, child = 0;
        double worstGap = 0, worstAngle = 0, worstJump = 0;
        QString worstName;
        for (TopoDS_Iterator it(part.shape); it.More(); it.Next(), ++child) {
            TopTools_IndexedMapOfShape all;
            TopExp::MapShapes(it.Value(), TopAbs_EDGE, all);
            std::vector<TopoDS_Shape> given;
            for (const QJsonValue& v : edgeLists.at(child).toArray())
                if (v.toInt() >= 1 && v.toInt() <= all.Extent()) given.push_back(all(v.toInt()));
            const QString owner = names.at(child).toString();
            for (const build::EdgeContinuity& ec : build::continuity(it.Value(), given, int(std::lround(s["samples"].toDouble(20))))) {
                ++edges;
                if (ec.gap > gapTol) ++bad0;
                else if (ec.angle > angleTol) ++bad1;
                else if (ec.curvatureJump > curvatureTol) ++bad2;
                if (ec.angle > worstAngle) worstName = QString("%1:edge_%2").arg(owner).arg(ec.edge);
                worstGap = std::max(worstGap, ec.gap);
                worstAngle = std::max(worstAngle, ec.angle);
                worstJump = std::max(worstJump, ec.curvatureJump);
                for (const build::ContinuitySample& sample : ec.samples)
                    dots.push_back({sample.at, measure == 1 ? sample.curvatureJump * 100 : measure == 2 ? sample.gap : sample.angle});
            }
        }
        if (edges == 0) {
            if (why) *why = "No edge shared by two faces there.";
            return marks;
        }
        // The samples as filled disks in the color map's colors (by tenths of the range), its legend.
        double high = 0;
        for (const Dot& d : dots) high = std::max(high, d.value);
        if (high <= 0) high = 1e-12;
        const int buckets = 10;
        std::vector<TopoDS_Compound> groups(static_cast<size_t>(buckets));
        BRep_Builder b2;
        for (TopoDS_Compound& c : groups) b2.MakeCompound(c);
        for (const Dot& d : dots) {
            const int k = std::clamp(int(d.value / high * buckets), 0, buckets - 1);
            b2.Add(groups[size_t(k)], BRepBuilderAPI_MakeVertex(d.at).Vertex());
        }
        for (int k = 0; k < buckets; ++k) {
            if (!TopoDS_Iterator(groups[size_t(k)]).More()) continue;
            const QColor qc = colormapColor(map, (k + 0.5) / buckets);
            const Quantity_Color c(qc.redF(), qc.greenF(), qc.blueF(), Quantity_TOC_sRGB);
            Handle(AIS_Shape) prs = new AIS_Shape(groups[size_t(k)]);
            prs->Attributes()->SetPointAspect(pointAspect(c));
            prs->SetZLayer(Graphic3d_ZLayerId_Topmost);
            marks.push_back(prs);
        }
        static const char* titles[] = {"Angle (deg)", "Curvature jump (%)", "Gap"};  // (ASCII: the legend's font)
        marks.push_back(colorLegend(QString::fromUtf8(titles[std::clamp(measure, 0, 2)]), 0, high, map));
        QList<QPair<QString, QString>> values{{"Edges", QString::number(edges)},
                                              {"Not joined (G0)", QString::number(bad0)},
                                              {"Not tangent (G1)", QString::number(bad1)},
                                              {"Curvature jumps (G2)", QString::number(bad2)},
                                              {"Largest gap", OpPanel::number4(worstGap)},
                                              {QString::fromUtf8("Largest angle (\u00b0)"), OpPanel::number4(worstAngle)},
                                              {"Largest jump (%)", OpPanel::number4(worstJump * 100)}};
        if (!worstName.isEmpty() && worstAngle > 0) values.append({"Worst edge", "@" + worstName});
        keepLines(values);
        part.marks = marks;
        return marks;
    }
    if (s["op"].toString() == "Deviation") {
        // The shape analyzed (first child) and the reference points (second child): each point colored by its
        // distance to the shape.
        TopoDS_Shape analyzed, reference;
        int child = 0;
        for (TopoDS_Iterator it(part.shape); it.More(); it.Next(), ++child) (child == 0 ? analyzed : reference) = it.Value();
        std::vector<gp_Pnt> points;
        for (TopExp_Explorer vx(reference, TopAbs_VERTEX); vx.More(); vx.Next()) points.push_back(BRep_Tool::Pnt(TopoDS::Vertex(vx.Current())));
        if (analyzed.IsNull() || points.empty()) {
            if (why) *why = "Nothing to compare.";
            return marks;
        }
        const std::vector<double> d = surf::distancesTo(analyzed, points);
        const double tolerance = s["tolerance"].toDouble();
        const int map = s["colormap"].toInt();
        double high = 0, sum = 0, sum2 = 0;
        int above = 0;
        for (double v : d) high = std::max(high, v), sum += v, sum2 += v * v, above += tolerance > 0 && v > tolerance;
        const double top = high > 1e-15 ? high : 1;
        const int buckets = 16;
        std::vector<TopoDS_Compound> groups(buckets);
        BRep_Builder b2;
        for (auto& g : groups) b2.MakeCompound(g);
        for (size_t i = 0; i < points.size(); ++i)
            b2.Add(groups[size_t(std::clamp(int(d[i] / top * buckets), 0, buckets - 1))], BRepBuilderAPI_MakeVertex(points[i]).Vertex());
        for (int k = 0; k < buckets; ++k) {
            if (!TopoDS_Iterator(groups[size_t(k)]).More()) continue;
            const QColor qc = colormapColor(map, (k + 0.5) / buckets);
            const Quantity_Color c(qc.redF(), qc.greenF(), qc.blueF(), Quantity_TOC_sRGB);
            Handle(AIS_Shape) prs = new AIS_Shape(groups[size_t(k)]);
            prs->Attributes()->SetPointAspect(pointAspect(c));
            prs->SetZLayer(Graphic3d_ZLayerId_Topmost);
            marks.push_back(prs);
        }
        marks.push_back(colorLegend("Deviation", 0, high, map));
        QList<QPair<QString, QString>> values{{"Points", QString::number(points.size())},
                                              {"Largest", OpPanel::number4(high)},
                                              {"Mean", OpPanel::number4(sum / double(points.size()))},
                                              {"RMS", OpPanel::number4(std::sqrt(sum2 / double(points.size())))}};
        if (tolerance > 0) values.append({"Above the tolerance", QString::number(above)});
        keepLines(values);
        part.marks = marks;
        return marks;
    }
    if (s["op"].toString() == "Mass properties") {
        GProp_GProps volume, surface, line;
        for (TopoDS_Iterator it(part.shape); it.More(); it.Next()) {
            GProp_GProps v, a, l;
            BRepGProp::VolumeProperties(it.Value(), v);
            BRepGProp::SurfaceProperties(it.Value(), a);
            BRepGProp::LinearProperties(it.Value(), l);
            if (v.Mass() > 1e-15) volume.Add(v);
            if (a.Mass() > 1e-15) surface.Add(a);
            if (l.Mass() > 1e-15) line.Add(l);
        }
        const GProp_GProps& g = volume.Mass() > 1e-15 ? volume : surface.Mass() > 1e-15 ? surface : line;
        const QString what = volume.Mass() > 1e-15 ? "Volume" : surface.Mass() > 1e-15 ? "Area" : "Length";
        const double density = s["density"].toDouble(1);
        const gp_Pnt c = g.CentreOfMass();
        const GProp_PrincipalProps pp = g.PrincipalProperties();
        double i1, i2, i3;
        pp.Moments(i1, i2, i3);
        Bnd_Box box;
        BRepBndLib::Add(part.shape, box);
        const double half = box.IsVoid() ? 1 : std::sqrt(box.SquareExtent()) / 3;
        const gp_Vec axes[3] = {pp.FirstAxisOfInertia(), pp.SecondAxisOfInertia(), pp.ThirdAxisOfInertia()};
        const Quantity_Color colors[3] = {Quantity_NOC_RED, Quantity_NOC_GREEN, Quantity_NOC_BLUE1};
        for (int k = 0; k < 3; ++k) {
            if (axes[k].Magnitude() < 1e-12) continue;
            const gp_Vec d = axes[k].Normalized() * half;
            Handle(AIS_Shape) prs = new AIS_Shape(BRepBuilderAPI_MakeEdge(c.Translated(-d), c.Translated(d)).Edge());
            prs->SetColor(colors[k]);
            prs->SetWidth(3.0);
            prs->SetZLayer(Graphic3d_ZLayerId_Topmost);
            marks.push_back(prs);
        }
        Handle(AIS_Shape) center = new AIS_Shape(BRepBuilderAPI_MakeVertex(c).Vertex());
        center->Attributes()->SetPointAspect(pointAspect(color));
        center->SetZLayer(Graphic3d_ZLayerId_Topmost);
        marks.push_back(center);
        keepLines({{what, OpPanel::number4(g.Mass())},
                   {"Mass", OpPanel::number4(g.Mass() * density)},
                   {"Center X", OpPanel::number4(c.X())},
                   {"Center Y", OpPanel::number4(c.Y())},
                   {"Center Z", OpPanel::number4(c.Z())},
                   {"Moment 1 (red)", OpPanel::number4(i1 * density)},
                   {"Moment 2 (green)", OpPanel::number4(i2 * density)},
                   {"Moment 3 (blue)", OpPanel::number4(i3 * density)}});
        part.marks = marks;
        return marks;
    }
    if (s["op"].toString() != "Curvature") return marks;
    TopoDS_Compound all;
    BRep_Builder builder;
    builder.MakeCompound(all);
    for (TopoDS_Iterator it(part.shape); it.More(); it.Next()) builder.Add(all, it.Value());
    Bnd_Box box;
    BRepBndLib::Add(all, box);
    const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent());
    auto lineMark = [&](const TopoDS_Shape& shape) {
        Handle(AIS_Shape) prs = new AIS_Shape(shape);
        prs->SetColor(color);
        prs->SetWidth(1.0);
        marks.push_back(prs);
    };
    const int tab = s["tab"].toInt();
    if (tab == 0) {
        double largest = 0;
        // Faces: combs on isolines too (Nb. U at constant u, Nb. V at constant v, evenly inside).
        const int nu = std::max(0, int(std::lround(s["isoU"].toDouble()))), nv = std::max(0, int(std::lround(s["isoV"].toDouble())));
        if (nu + nv > 0)
            for (TopExp_Explorer ex(part.shape, TopAbs_FACE); ex.More(); ex.Next())
                for (int dir = 0; dir < 2; ++dir)
                    for (int k = 1; k <= (dir == 0 ? nu : nv); ++k) {
                        QString e;
                        const TopoDS_Shape iso = build::isoLine(ex.Current(), dir == 1, double(k) / ((dir == 0 ? nu : nv) + 1), true, &e);
                        if (!iso.IsNull()) builder.Add(all, iso);
                    }
        // Scaled so that the longest tooth is a fifth of the size (times Size).
        build::curvatureCombs(all, 2, 1, &largest);
        const double scale = largest > 1e-12 ? 0.2 * size / largest * s["combScale"].toDouble(1) : 0;
        lineMark(build::curvatureCombs(all, int(std::lround(s["teeth"].toDouble(40))), scale, &largest));
        if (largest <= 1e-12) keepLines({{"Largest curvature", "0"}});
        else keepLines({{"Largest curvature", OpPanel::number4(largest)}, {"Smallest radius", OpPanel::number4(1 / largest)}});
    } else if (tab == 1) {
        lineMark(build::faceNormals(all, int(std::lround(s["normalCount"].toDouble(8))), s["normalLength"].toDouble(0.05) * size));
    } else {
        const int measure = s["measure"].toInt();
        const int map = s["colormap"].toInt();
        const build::CurvatureMap cm = build::curvatureMap(all, measure, 0.002 * size);
        if (cm.triangles.empty()) {
            if (why) *why = "No face to color (the map is of faces).";
            return marks;
        }
        // The mean / Gaussian curvature centered on 0 (flat: the middle color).
        double low = cm.low, high = cm.high;
        if (measure <= 1 && low < 0 && high > 0) high = std::max(-low, high), low = -high;
        const double span = high - low > 1e-15 ? high - low : 1;
        Handle(Poly_Triangulation) t = new Poly_Triangulation(int(cm.nodes.size()), int(cm.triangles.size()), Standard_False);
        t->AddNormals();
        for (int i = 0; i < int(cm.normals.size()); ++i) t->SetNormal(i + 1, cm.normals[size_t(i)]);
        Handle(TColStd_HArray1OfInteger) colors = new TColStd_HArray1OfInteger(1, int(cm.nodes.size()));
        for (int i = 0; i < int(cm.nodes.size()); ++i) {
            t->SetNode(i + 1, cm.nodes[size_t(i)]);
            QColor c = colormapColor(map, (cm.values[size_t(i)] - low) / span);
            if (i < int(cm.normals.size())) c = shadedColor(c, cm.normals[size_t(i)]);
            colors->SetValue(i + 1, (c.alpha() << 24) | (c.blue() << 16) | (c.green() << 8) | c.red());
        }
        for (int i = 0; i < int(cm.triangles.size()); ++i)
            t->SetTriangle(i + 1, Poly_Triangle(cm.triangles[size_t(i)][0] + 1, cm.triangles[size_t(i)][1] + 1,
                                                cm.triangles[size_t(i)][2] + 1));
        Handle(AIS_Triangulation) prs = new AIS_Triangulation(t);
        prs->SetColors(colors);
        prs->Attributes()->SetShadingAspect(colorMapShading());  // (unlit: the shading is in the colors)
        prs->SetZLayer(Graphic3d_ZLayerId_Topmost);  // (over the faces and their selection highlight)
        marks.push_back(prs);
        static const char* names[] = {"Mean curvature", "Gaussian curvature", "Largest curvature", "Smallest radius"};
        marks.push_back(colorLegend(names[std::clamp(measure, 0, 3)], low, high, map));
        keepLines({{"Min", OpPanel::number4(low)}, {"Max", OpPanel::number4(high)}});
    }
    part.marks = marks;
    return marks;
}

/// Color maps' shading: lit (the faces' relief seen), matte, a soft ambient so that the colors stay readable without
/// glowing (unlit, they hurt the eyes).
Handle(Prs3d_ShadingAspect) MainWindow::colorMapShading() {
    // (OpenCascade's lighting with per-vertex colors came out far too dark: drawn unlit, the shading baked into the
    // colors by shadedColor.)
    Handle(Prs3d_ShadingAspect) aspect = new Prs3d_ShadingAspect;
    aspect->Aspect()->SetShadingModel(Graphic3d_TypeOfShadingModel_Unlit);
    return aspect;
}

/// A color map's color shaded by the face's slope to a fixed light from above and in front (the relief seen,
/// 45 % at the darkest): no glow.
QColor MainWindow::shadedColor(const QColor& c, const gp_Dir& normal) {
    static const gp_Dir light(-0.35, -0.45, 0.82);
    const double lit = 0.45 + 0.55 * std::abs(normal.Dot(light));  // (either side of a face: the same)
    return QColor::fromRgbF(float(c.redF() * lit), float(c.greenF() * lit), float(c.blueF() * lit));
}

QColor MainWindow::colormapColor(int map, double f) {
    f = std::clamp(f, 0.0, 1.0);
    // Control points (ParaView's "Cool to Warm", a rainbow, matplotlib's viridis), linear in between.
    static const std::vector<std::array<double, 3>> maps[3] = {
        {{0.230, 0.299, 0.754}, {0.552, 0.690, 0.996}, {0.865, 0.865, 0.865}, {0.958, 0.604, 0.482}, {0.706, 0.016, 0.150}},
        {{0.0, 0.0, 1.0}, {0.0, 1.0, 1.0}, {0.0, 1.0, 0.0}, {1.0, 1.0, 0.0}, {1.0, 0.0, 0.0}},
        {{0.267, 0.005, 0.329}, {0.229, 0.322, 0.546}, {0.128, 0.567, 0.551}, {0.369, 0.789, 0.383}, {0.993, 0.906, 0.144}}};
    const auto& points = maps[std::clamp(map, 0, 2)];
    const double x = f * double(points.size() - 1);
    const size_t i = std::min(size_t(x), points.size() - 2);
    const double t = x - double(i);
    auto mix = [&](int k) { return points[i][size_t(k)] * (1 - t) + points[i + 1][size_t(k)] * t; };
    return QColor::fromRgbF(float(mix(0)), float(mix(1)), float(mix(2)));
}

Handle(AIS_InteractiveObject) MainWindow::colorLegend(const QString& title, double low, double high, int map) {
    Handle(AIS_ColorScale) scale = new AIS_ColorScale;
    const int intervals = 10;
    Aspect_SequenceOfColor colors;
    for (int i = 0; i < intervals; ++i) {
        const QColor c = colormapColor(map, (i + 0.5) / intervals);
        colors.Append(Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB));
    }
    scale->SetColorType(Aspect_TOCSD_USER);
    scale->SetColors(colors);
    scale->SetSmoothTransition(true);
    scale->SetNumberOfIntervals(intervals);
    scale->SetRange(low, high < low + 1e-15 ? low + 1e-15 : high);
    scale->SetFormat("%.4g");
    scale->SetTitle(TCollection_ExtendedString(title.toUtf8().constData(), true));
    scale->SetTextHeight(14);
    scale->SetSize(80, 260);
    scale->SetBreadth(24);
    scale->SetPosition(12, 110);  // (above the trihedron)
    scale->SetColor(Quantity_NOC_BLACK);
    scale->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_LEFT_LOWER));
    scale->SetZLayer(Graphic3d_ZLayerId_TopOSD);
    return scale;
}

void MainWindow::clearOpResult() {
    DLOG_SLOW("MainWindow::clearOpResult");
    if (!myOpResult) return;
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& obj : myOpResult->presentations())
        if (!obj.IsNull()) ctx->Remove(obj, Standard_False);
    if (!myOpResult->dimension.IsNull()) ctx->Remove(myOpResult->dimension, Standard_False);
    for (const auto& m : myOpResult->marks)
        if (!m.IsNull()) ctx->Remove(m, Standard_False);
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
        myOpBaseName = baseName.isEmpty() ? opBaseName(myOp) : baseName;
        return;
    }
    if (myOpResult) {  // reuse the presentations: no flicker
        part->restorePresentations(myOpResult->savePresentations());
        part->dimension = myOpResult->dimension;
        for (const auto& m : myOpResult->marks)  // (an analysis: its new drawings are the part's own)
            if (!m.IsNull()) ctx->Remove(m, Standard_False);
        myOpResult.reset();
    }
    myOpResult = std::move(part);
    myOpBaseName = baseName.isEmpty() ? opBaseName(myOp) : baseName;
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
    if (myOpResult->kind == PrimKind::Analysis) {  // only its drawings (combs, normals, a color map), in the active view
        if (myOpResult->ais && ctx->IsDisplayed(myOpResult->ais)) ctx->Erase(myOpResult->ais, Standard_False);
        for (const auto& m : myOpResult->marks) {
            if (m.IsNull()) continue;
            if (myViewsPaused > 0 && !Handle(AIS_ColorScale)::DownCast(m).IsNull()) continue;  // (it needs a view)
            ctx->Display(m, 0, -1, Standard_False);
            myViewer->showOnlyHere(m);
        }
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

void MainWindow::commitOpResult() {
    DLOG_SLOW("MainWindow::commitOpResult");
    if (!myOpResult) return;
    // New plane: a plane (infinite when used).
    if (myOp == Op::Plane && !myOpResult->shape.IsNull() && myOpResult->shape.ShapeType() == TopAbs_FACE)
        myOpResult->infinitePlane = true;
    // Made of one image (or one plane) and still one face (a copy moved, turned, scaled, mirrored...): an image (a
    // plane) too.
    if (myOpPanel && !myOpResult->shape.IsNull() && myOpResult->shape.ShapeType() == TopAbs_FACE) {
        const auto sources = myOpPanel->shapes(myOpPanel->mainFieldName());
        if (sources.size() == 1)
            if (const Part* source = wholePartOf(sources.front())) {
                if (myOpResult->image.isEmpty()) myOpResult->image = source->image;
                if (source->isPlane()) myOpResult->infinitePlane = true;
            }
    }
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
        const QString base = !myOpBaseName.isEmpty() ? myOpBaseName : prim::kindName(kind);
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
            part->name = !myOpBaseName.isEmpty()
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
    if (myOp == Op::LibraryImport && myPartPreview) {  // Insert part: the Part, its pieces and joints under it
        const std::shared_ptr<PartContent> content = myPartPreview;
        clearOpResult();
        const QJsonObject params = QJsonDocument::fromJson(myOpPanel->text("params").toUtf8()).object();
        if (Part* part = partByUid(myOpPanel->text("part").toLongLong())) {  // its parameters changed: made again there
            QString error;
            QJsonObject link = part->link;
            if (params.isEmpty()) link.remove("params");
            else link["params"] = params;
            part->link = link;
            if (!updatePartFile(part, error, content)) showError(part->name + ": " + error);
            updateRemakeStyles();
            updateVisibility();
            setModified(true);
            return;
        }
        QString error;
        const gp_Trsf frame = libraryImportFrame(error);
        const QString file = myOpPanel->text("entry");
        const QString given = myOpPanel->resultName();
        const QString name = !given.isEmpty() ? given : nextName(myOpBaseName.isEmpty() ? QString("Part") : myOpBaseName);
        Part* made = insertPartFile(*content, file, params, frame, name, targetCollection());
        placeAtTarget(itemFor(made));
        updateVisibility();
        setModified(true);
        return;
    }
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& obj : myOpResult->presentations())
        if (!obj.IsNull()) ctx->Remove(obj, Standard_False);
    if (!myOpResult->dimension.IsNull()) ctx->Remove(myOpResult->dimension, Standard_False);
    for (const auto& m : myOpResult->marks)  // (an analysis: drawn again in its own color)
        if (!m.IsNull()) ctx->Remove(m, Standard_False);
    std::unique_ptr<Part> part = std::move(myOpResult);
    part->nullifyPresentations();  // new, selectable presentations
    part->display = myOpResultDisplay;  // its own display, not the preview's
    part->deflection = 0;               // the default precision, not the preview's
    if (!myOpResultLines.isEmpty() && part->analysis.isEmpty()) part->analysis = QJsonObject{{"lines", myOpResultLines}};
    const QString given = myOpPanel ? myOpPanel->resultName() : QString();
    part->name = !given.isEmpty()           ? given
                 : myOpBaseName.isEmpty() ? QString("%1_%2").arg(prim::kindName(part->kind)).arg(++myCounters[part->kind])
                                          : nextName(myOpBaseName);
    placeAtTarget(insertPart(std::move(part), targetCollection()));
    updateVisibility();
    setModified(true);
    if (isMateOp(myOp)) {  // a new mate: the assembly solved with it (the parts moved), in the same step
        QString report;
        solveMates(&report);
        statusBar()->showMessage(report, 8000);
    }
}


void MainWindow::startOp(Op op) {
    DLOG_SLOW("MainWindow::startOp");
    QTimer::singleShot(0, this, [this] { updateUndoActions(); });  // (Undo button: an operation open resets it)
    dlog::write("operation", QString("start %1").arg(int(op)));
    finishOperation(false);  // another operation starts: the one open is cancelled (starting never validates)
    // An operation that would change locked objects of the selection does not start.
    {
        const bool moves = op == Op::Translation || op == Op::Rotation || op == Op::MoveTo || op == Op::Scale ||
                           op == Op::Mirror;
        const bool changes = op == Op::Split || op == Op::Fillet || reshapesInPlace(op) || op == Op::Chamfer || op == Op::Sew || op == Op::RemoveSubShapes ||
                             op == Op::ReverseEdges ||
                             op == Op::AddSubShapes || op == Op::Detach || op == Op::ChangeColor;
        if (moves || changes) {
            std::vector<Part*> touched = selectedObjects();
            if (changes)
                for (const SubShape& sub : selectedSubShapes())
                    if (sub.part) touched.push_back(sub.part);
            const QStringList locked = lockedAmong(touched);
            if (!locked.isEmpty()) {
                showError("Locked: " + locked.join(", "));
                return;
            }
            if (const QString sealed = sealedRefusal(touched, !changes); !sealed.isEmpty()) {
                showError(sealed);
                return;
            }
        }
    }
    const TopAbs_ShapeEnum selectedType = selectedInputType();
    using namespace setup;  // (the common fields and tabs: MainWindowSetup.h)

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
    // Each operation's tabs, fields and options (MainWindowSetup*.cpp).
    OpSetup os{p, op, selectedType, title};
    switch (op) {
        case Op::Point:
            setupOpPoint(os);
            break;
        case Op::Edge:
            setupOpEdge(os);
            break;
        case Op::Wire:
            setupOpWire(os);
            break;
        case Op::Path:
            setupOpPath(os);
            break;
        case Op::Face:
            setupOpFace(os);
            break;
        case Op::Shell:
        case Op::Solid:
            setupOpShell(os);
            break;
        case Op::CompSolid:
            setupOpCompSolid(os);
            break;
        case Op::Compound:
            setupOpCompound(os);
            break;
        case Op::Block:
            setupOpBlock(os);
            break;
        case Op::Filling:
            setupOpFilling(os);
            break;
        case Op::Revolution:
            setupOpRevolution(os);
            break;
        case Op::Extrusion:
            setupOpExtrusion(os);
            break;
        case Op::Fillet:
            setupOpFillet(os);
            break;
        case Op::Chamfer:
            setupOpChamfer(os);
            break;
        case Op::Curvature:
            setupOpCurvature(os);
            break;
        case Op::Flange:
            setupOpFlange(os);
            break;
        case Op::Hole:
            setupOpHole(os);
            break;
        case Op::Text:
            setupOpText(os);
            break;
        case Op::Taper:
            setupOpTaper(os);
            break;
        case Op::Rebuild:
            setupOpRebuild(os);
            break;
        case Op::Match:
            setupOpMatch(os);
            break;
        case Op::TrimSurfaces:
            setupOpTrimSurfaces(os);
            break;
        case Op::FaceFillet:
            setupOpFaceFillet(os);
            break;
        case Op::Wrap:
            setupOpWrap(os);
            break;
        case Op::Flatten:
            setupOpFlatten(os);
            break;
        case Op::Flow:
            setupOpFlow(os);
            break;
        case Op::Deviation:
            setupOpDeviation(os);
            break;
        case Op::Patch:
            setupOpPatch(os);
            break;
        case Op::Thread:
            setupOpThread(os);
            break;
        case Op::Gear:
            setupOpGear(os);
            break;
        case Op::Hollow:
            setupOpHollow(os);
            break;
        case Op::Bend:
            setupOpBend(os);
            break;
        case Op::Unfold:
            setupOpUnfold(os);
            break;
        case Op::Mate:
            setupOpMate(os);
            break;
        case Op::MateCoincident:
        case Op::MateParallel:
        case Op::MatePerpendicular:
        case Op::MateConcentric:
        case Op::MateDistance:
        case Op::MateAngle:
            setupOpMateCoincident(os);
            break;
        case Op::MateFix:
            setupOpMateFix(os);
            break;
        case Op::JointRigid:
            setupOpJointRigid(os);
            break;
        case Op::JointRevolute:
        case Op::JointCylindrical:
            setupOpJointRevolute(os);
            break;
        case Op::JointSlider:
            setupOpJointSlider(os);
            break;
        case Op::JointPlanar:
            setupOpJointPlanar(os);
            break;
        case Op::JointBall:
        case Op::JointPin:
            setupOpJointBall(os);
            break;
        case Op::JointHelical:
            setupOpJointHelical(os);
            break;
        case Op::JointPoint:
        case Op::JointLine:
            setupOpJointPoint(os);
            break;
        case Op::JointSphereCylinder:
            setupOpJointSphereCylinder(os);
            break;
        case Op::MateGear:
            setupOpMateGear(os);
            break;
        case Op::MateRack:
            setupOpMateRack(os);
            break;
        case Op::Touch:
            setupOpTouch(os);
            break;
        case Op::MateBelt:
            setupOpMateBelt(os);
            break;
        case Op::AssemblyDrag:
            setupOpAssemblyDrag(os);
            break;
        case Op::MotorRotation:
        case Op::MotorTranslation:
            setupOpMotorRotation(os);
            break;
        case Op::AssemblyPlay:
            setupOpAssemblyPlay(os);
            break;
        case Op::Extend:
            setupOpExtend(os);
            break;
        case Op::FitSurface:
            setupOpFitSurface(os);
            break;
        case Op::Deform:
            setupOpDeform(os);
            break;
        case Op::Blend:
            setupOpBlend(os);
            break;
        case Op::Ruled:
            setupOpRuled(os);
            break;
        case Op::LoftOutlines:
            setupOpLoftOutlines(os);
            break;
        case Op::Draft:
            setupOpDraft(os);
            break;
        case Op::Explode:
            setupOpExplode(os);
            break;
        case Op::MassProps:
            setupOpMassProps(os);
            break;
        case Op::Interference:
            setupOpInterference(os);
            break;
        case Op::Continuity:
            setupOpContinuity(os);
            break;
        case Op::MergeFaces:
            setupOpMergeFaces(os);
            break;
        case Op::Sew:
            setupOpSew(os);
            break;
        case Op::Split:
            setupOpSplit(os);
            break;
        case Op::MergeEdges:
            setupOpMergeEdges(os);
            break;
        case Op::Boundary:
            setupOpBoundary(os);
            break;
        case Op::ReverseEdges:
            setupOpReverseEdges(os);
            break;
        case Op::Restore:
            setupOpRestore(os);
            break;
        case Op::Projection:
            setupOpProjection(os);
            break;
        case Op::Sketch:
            setupOpSketch(os);
            break;
        case Op::CutPlane:
            setupOpCutPlane(os);
            break;
        case Op::Tangent:
            setupOpTangent(os);
            break;
        case Op::Normal:
            setupOpNormal(os);
            break;
        case Op::Primitive:
            setupOpPrimitive(os);
            break;
        case Op::Circle:
        case Op::Disk:
            setupOpCircle(os);
            break;
        case Op::Arc:
            setupOpArc(os);
            break;
        case Op::LibraryImport:
            setupOpLibraryImport(os);
            break;
        case Op::Curve:
            setupOpCurve(os);
            break;
        case Op::Ellipse:
        case Op::EllipseArc:
            setupOpEllipse(os);
            break;
        case Op::Offset:
            setupOpOffset(os);
            break;
        case Op::Sweep:
            setupOpSweep(os);
            break;
        case Op::Helix:
            setupOpHelix(os);
            break;
        case Op::Plane:
            setupOpPlane(os);
            break;
        case Op::Rectangle:
            setupOpRectangle(os);
            break;
        case Op::MeasureDistance:
            setupOpMeasureDistance(os);
            break;
        case Op::MeasureAngle:
            setupOpMeasureAngle(os);
            break;
        case Op::MeasureRadius:
            setupOpMeasureRadius(os);
            break;
        case Op::ClosestPoints:
            setupOpClosestPoints(os);
            break;
        case Op::RemoveSubShapes:
        case Op::Detach:
            setupOpRemoveSubShapes(os);
            break;
        case Op::AddSubShapes:
            setupOpAddSubShapes(os);
            break;
        case Op::Fuse:
        case Op::Common:
            setupOpFuse(os);
            break;
        case Op::Cut:
            setupOpCut(os);
            break;
        case Op::Scale:
            setupOpScale(os);
            break;
        case Op::Mirror:
            setupOpMirror(os);
            break;
        case Op::Translation:
            setupOpTranslation(os);
            break;
        case Op::MoveTo:
            setupOpMoveTo(os);
            break;
        case Op::Rotation:
            setupOpRotation(os);
            break;
        case Op::Duplicate:
            setupOpDuplicate(os);
            break;
        case Op::Transparency:
        case Op::Deflection:
            setupOpTransparency(os);
            break;
        case Op::Triangulate:
            setupOpTriangulate(os);
            break;
        case Op::ChangeColor:
            setupOpChangeColor(os);
            break;
    }
    p->finish();
    applyHelpTooltips(p, myOpTitle);
    p->setChannels(myActiveChannel);  // its Set / List fields show the active channel
    myOp = op;
    // Every operation that can make a new object (or folder): its name can be
    // given (translation / rotation: copies of sub-shapes; Detach: the detached
    // object). Only those changing objects in place have none.
    // (In-place operations too: with "Make a copy" they make a new object.)
    const bool sketchPlane = op == Op::Sketch && mySketchPlaneEdited;  // (Edit: a sketch's plane, nothing made)
    const bool onlyChangesObjects =
        op == Op::ChangeColor || op == Op::Transparency || op == Op::Deflection || op == Op::Triangulate || sketchPlane ||
        op == Op::Draft || op == Op::Interference || op == Op::AssemblyDrag || op == Op::AssemblyPlay || op == Op::Touch;  // (an analysis, parts moved: nothing made)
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
        op == Op::AddSubShapes || op == Op::Cut || op == Op::ReverseEdges || op == Op::MergeFaces || reshapesInPlace(op) || op == Op::Draft)
        // Add / Remove sub-shapes: never a copy by default (issue 104).
        p->addOption(-1, "copy", "Make a copy",
                     op == Op::AddSubShapes || op == Op::RemoveSubShapes ? false  // (Split: the default, issue 203)
                     : op == Op::Cut                                                        ? true  // as before (issue 169)
                                                                                            : false);
    // Split / Cut: the tools can go too (they were only there to cut), or be hidden meanwhile (issue 162).
    if (op == Op::Split || op == Op::Cut) p->addOption(-1, "deleteTools", "Delete tools", false);
    // Hide sources: the objects of Shapes hidden while the operation is open, as if hidden in the tree (the
    // white wireframe is Show original's, apart); objects moving themselves (no copy): unchecked, drawn at their start too.
    // (the sources: the first field's shapes, whatever its name: Shapes, Edges of fillets / chamfers...)
    if (!p->mainFieldName().isEmpty() && op != Op::ChangeColor && op != Op::Transparency && op != Op::Deflection &&
        op != Op::Triangulate && op != Op::CutPlane && !sketchPlane && !isMateOp(op))
        // Unchecked by default: where the result lies over its sources, they are blind meanwhile (updateBlindSources).
        p->addOption(-1, "hideSources", "Hide sources", false);
    if (op == Op::Split || op == Op::Cut) p->addOption(-1, "hideTools", "Hide tools", false);  // after Hide sources
    // Hide parents (issue 234): the sources (not the tools) hidden once the result is made, when they stay (a new
    // object: Make a copy, Fuse...). Always checked where the result lies over them, else as in the Preferences.
    if (p->hasOption("hideSources"))
        p->addOption(-1, "hideParents", "Hide parents",
                     op == Op::Split || op == Op::ReverseEdges || op == Op::Restore || op == Op::Sew || op == Op::Fillet ||
                         op == Op::Chamfer || op == Op::Fuse || op == Op::Cut || op == Op::MergeEdges || gOptions.hideParents);
    // Delete parents: the same objects deleted once the result is made (never by default).
    if (p->hasOption("hideParents")) p->addOption(-1, "deleteParents", "Delete parents", false);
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
    connect(p, &OpPanel::helpRequested, this, [this](int tab) { showOperationHelp(tab); });
    // (An error while the inputs are being given is often temporary, "the contour is not closed" until the last
    // edge: said in the status only. OK with an error: the error popup, finishOperation.)
    connect(p, &OpPanel::selectRequested, this, [this](const QString& name) { selectByName(name); });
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
           op == Op::Chamfer || op == Op::Fuse || op == Op::Cut || op == Op::MergeEdges || op == Op::MergeFaces ||
           op == Op::Unfold || reshapesInPlace(op) || op == Op::TrimSurfaces || op == Op::FaceFillet;
}

void MainWindow::updateBlindSources() {
    std::set<int> blind;
    bool pickable = false;
    if (myOpPanel && resultOverSources() && myOpResult && !myQuietRemake &&
        !(myOpPanel->hasOption("hideSources") && myOpPanel->option("hideSources"))) {
        const QString main = myOpPanel->mainFieldName();
        QStringList fields{main};
        if (myOp == Op::TrimSurfaces || myOp == Op::FaceFillet) fields << "second";  // (both surfaces under it)
        for (const QString& field : fields)
            for (const TopoDS_Shape& s : myOpPanel->shapes(field)) {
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
    if (myDeleteParentsBox)
        if (auto* box = myOpPanel->findChild<QCheckBox*>("deleteParents")) {
            QSignalBlocker block(myDeleteParentsBox);
            myDeleteParentsBox->setChecked(box->isChecked());
            myDeleteParentsBox->setEnabled(box->isEnabled());
        }
}

TopoDS_Shape MainWindow::OpCompute::eachSource(const std::function<TopoDS_Shape(const TopoDS_Shape&)>& make) const {
    std::vector<TopoDS_Shape> results;
    for (const TopoDS_Shape& src : p->shapes("shapes")) {
        results.push_back(make(src));
        if (results.back().IsNull()) return TopoDS_Shape();
    }
    return oneOrCompound(results);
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
                                       myOp == Op::Detach || myOp == Op::MergeFaces || reshapesInPlace(myOp);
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
        if (anyPlane && !isMateOp(myOp))  // (a mate holds the plane itself: its reference, its geometry)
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
    myOpNote.clear();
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
    myOpSeveral = ((myOp == Op::Extrusion || myOp == Op::Revolution || myOp == Op::Duplicate || myOp == Op::Flow ||
                    myOp == Op::Offset || myOp == Op::Boundary || myOp == Op::Helix || myOp == Op::Projection ||
                    myOp == Op::Restore || myOp == Op::Translation || myOp == Op::Rotation || myOp == Op::MoveTo ||
                    myOp == Op::Explode) &&
                   p->shapes("shapes").size() > 1) ||
                  ((myOp == Op::Translation || myOp == Op::Rotation) && p->hasOption("series") && p->option("series")) ||
                  (myOp == Op::Plane && p->currentTab() == 1 && p->shapes("faces").size() > 1);
    myInPlace.clear();
    myInPlaceDeleted.clear();
    // Hide parents: only when the sources stay (Make a copy checked, where there is one).
    if (p->hasOption("hideParents") && p->hasOption("copy")) p->setOptionEnabled("hideParents", p->option("copy"));
    if (p->hasOption("deleteParents") && p->hasOption("copy")) p->setOptionEnabled("deleteParents", p->option("copy"));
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
        else p->setStatus(QString(), false);  // (OK meshes them: nothing missing)
        return;
    }
    myOpResultLines = QJsonArray();
    // Each operation computes its result (MainWindowCompute*.cpp), then it is shown (below).
    OpCompute oc;
    oc.p = p;
    oc.tab = p->currentTab();
    const int tab = oc.tab;
    QString& need = oc.need;
    QString& error = oc.error;
    QString& baseName = oc.baseName;
    QString& analysis = oc.analysis;
    QString& analysisNote = oc.analysisNote;
    auto& analysisLines = oc.analysisLines;
    bool& analysisQuiet = oc.analysisQuiet;
    QString& resultCopy = oc.resultCopy;
    QStringList& extra = oc.extra;
    TopoDS_Shape& shape = oc.shape;
    PrimKind& kind = oc.kind;
    std::unique_ptr<Part>& custom = oc.custom;

    switch (myOp) {
        case Op::Point:
            if (!computeOpPoint(oc)) return;
            break;
        case Op::Edge:
            if (!computeOpEdge(oc)) return;
            break;
        case Op::Wire:
            if (!computeOpWire(oc)) return;
            break;
        case Op::Path:
            if (!computeOpPath(oc)) return;
            break;
        case Op::Face:
            if (!computeOpFace(oc)) return;
            break;
        case Op::Shell:
        case Op::Solid:
            if (!computeOpShell(oc)) return;
            break;
        case Op::CompSolid:
            if (!computeOpCompSolid(oc)) return;
            break;
        case Op::Compound:
            if (!computeOpCompound(oc)) return;
            break;
        case Op::Block:
            if (!computeOpBlock(oc)) return;
            break;
        case Op::Filling:
            if (!computeOpFilling(oc)) return;
            break;
        case Op::Revolution:
            if (!computeOpRevolution(oc)) return;
            break;
        case Op::Extrusion:
            if (!computeOpExtrusion(oc)) return;
            break;
        case Op::Scale:
            if (!computeOpScale(oc)) return;
            break;
        case Op::Mirror:
            if (!computeOpMirror(oc)) return;
            break;
        case Op::Restore:
            if (!computeOpRestore(oc)) return;
            break;
        case Op::Projection:
            if (!computeOpProjection(oc)) return;
            break;
        case Op::Sketch:
            if (!computeOpSketch(oc)) return;
            break;
        case Op::CutPlane:
            if (!computeOpCutPlane(oc)) return;
            break;
        case Op::Flange:
            if (!computeOpFlange(oc)) return;
            break;
        case Op::Hole:
            if (!computeOpHole(oc)) return;
            break;
        case Op::Text:
            if (!computeOpText(oc)) return;
            break;
        case Op::Taper:
            if (!computeOpTaper(oc)) return;
            break;
        case Op::Rebuild:
            if (!computeOpRebuild(oc)) return;
            break;
        case Op::Match:
            if (!computeOpMatch(oc)) return;
            break;
        case Op::TrimSurfaces:
            if (!computeOpTrimSurfaces(oc)) return;
            break;
        case Op::FaceFillet:
            if (!computeOpFaceFillet(oc)) return;
            break;
        case Op::Wrap:
            if (!computeOpWrap(oc)) return;
            break;
        case Op::Flatten:
            if (!computeOpFlatten(oc)) return;
            break;
        case Op::Flow:
            if (!computeOpFlow(oc)) return;
            break;
        case Op::Deviation:
            if (!computeOpDeviation(oc)) return;
            break;
        case Op::Patch:
            if (!computeOpPatch(oc)) return;
            break;
        case Op::Thread:
            if (!computeOpThread(oc)) return;
            break;
        case Op::Gear:
            if (!computeOpGear(oc)) return;
            break;
        case Op::Hollow:
            if (!computeOpHollow(oc)) return;
            break;
        case Op::Bend:
            if (!computeOpBend(oc)) return;
            break;
        case Op::Unfold:
            if (!computeOpUnfold(oc)) return;
            break;
        case Op::Mate:
        case Op::MateCoincident:
        case Op::MateParallel:
        case Op::MatePerpendicular:
        case Op::MateConcentric:
        case Op::MateDistance:
        case Op::MateAngle:
        case Op::MateFix:
        case Op::MateGear:
        case Op::MateRack:
        case Op::JointRigid:
        case Op::JointRevolute:
        case Op::JointSlider:
        case Op::JointCylindrical:
        case Op::JointPlanar:
        case Op::JointBall:
        case Op::JointHelical:
        case Op::JointPoint:
        case Op::JointSphereCylinder:
        case Op::JointLine:
        case Op::JointPin:
            if (!computeOpMate(oc)) return;
            break;
        case Op::Extend:
            if (!computeOpExtend(oc)) return;
            break;
        case Op::FitSurface:
            if (!computeOpFitSurface(oc)) return;
            break;
        case Op::Deform:
            if (!computeOpDeform(oc)) return;
            break;
        case Op::Blend:
            if (!computeOpBlend(oc)) return;
            break;
        case Op::Ruled:
            if (!computeOpRuled(oc)) return;
            break;
        case Op::LoftOutlines:
            if (!computeOpLoftOutlines(oc)) return;
            break;
        case Op::Draft:
            if (!computeOpDraft(oc)) return;
            break;
        case Op::Explode:
            if (!computeOpExplode(oc)) return;
            break;
        case Op::MassProps:
            if (!computeOpMassProps(oc)) return;
            break;
        case Op::Interference:
            if (!computeOpInterference(oc)) return;
            break;
        case Op::Continuity:
            if (!computeOpContinuity(oc)) return;
            break;
        case Op::Curvature:
            if (!computeOpCurvature(oc)) return;
            break;
        case Op::Tangent:
            if (!computeOpTangent(oc)) return;
            break;
        case Op::Normal:
            if (!computeOpNormal(oc)) return;
            break;
        case Op::Primitive:
            if (!computeOpPrimitive(oc)) return;
            break;
        case Op::Circle:
        case Op::Disk:
            if (!computeOpCircle(oc)) return;
            break;
        case Op::Arc:
            if (!computeOpArc(oc)) return;
            break;
        case Op::LibraryImport:
            if (!computeOpLibraryImport(oc)) return;
            break;
        case Op::AssemblyDrag:
            if (!computeOpAssemblyDrag(oc)) return;
            break;
        case Op::MateBelt:
            if (!computeOpMateBelt(oc)) return;
            break;
        case Op::Touch:
            if (!computeOpTouch(oc)) return;
            break;
        case Op::AssemblyPlay:
            if (!computeOpAssemblyPlay(oc)) return;
            break;
        case Op::MotorRotation:
        case Op::MotorTranslation:
            if (!computeOpMotorRotation(oc)) return;
            break;
        case Op::Curve:
            if (!computeOpCurve(oc)) return;
            break;
        case Op::Ellipse:
        case Op::EllipseArc:
            if (!computeOpEllipse(oc)) return;
            break;
        case Op::Offset:
            if (!computeOpOffset(oc)) return;
            break;
        case Op::Sweep:
        case Op::Helix:
            if (!computeOpSweep(oc)) return;
            break;
        case Op::Plane:
            if (!computeOpPlane(oc)) return;
            break;
        case Op::Rectangle:
            if (!computeOpRectangle(oc)) return;
            break;
        case Op::MeasureDistance:
        case Op::MeasureAngle:
        case Op::MeasureRadius:
            if (!computeOpMeasureDistance(oc)) return;
            break;
        case Op::ClosestPoints:
            if (!computeOpClosestPoints(oc)) return;
            break;
        case Op::RemoveSubShapes:
        case Op::Detach:
            if (!computeOpRemoveSubShapes(oc)) return;
            break;
        case Op::AddSubShapes:
            if (!computeOpAddSubShapes(oc)) return;
            break;
        case Op::Chamfer:
            if (!computeOpChamfer(oc)) return;
            break;
        case Op::Fillet:
            if (!computeOpFillet(oc)) return;
            break;
        case Op::MergeEdges:
            if (!computeOpMergeEdges(oc)) return;
            break;
        case Op::Boundary:
            if (!computeOpBoundary(oc)) return;
            break;
        case Op::ReverseEdges:
            if (!computeOpReverseEdges(oc)) return;
            break;
        case Op::MergeFaces:
            if (!computeOpMergeFaces(oc)) return;
            break;
        case Op::Sew:
            if (!computeOpSew(oc)) return;
            break;
        case Op::Split:
            if (!computeOpSplit(oc)) return;
            break;
        case Op::Fuse:
        case Op::Common:
        case Op::Cut:
            if (!computeOpFuse(oc)) return;
            break;
        case Op::Duplicate:
            if (!computeOpDuplicate(oc)) return;
            break;
        case Op::Translation:
        case Op::Rotation:
        case Op::MoveTo:
            if (!computeOpTranslation(oc)) return;
            break;
        default:  // (instant operations, Triangulate: handled above)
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
        myOp != Op::Fillet && myOp != Op::Chamfer && myOp != Op::Sew && myOp != Op::Cut && myOp != Op::ReverseEdges &&
        myOp != Op::MergeFaces && myOp != Op::MergeEdges && !reshapesInPlace(myOp))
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
        else if (!myOpWarning.isEmpty()) p->setWarning("Warning: " + myOpWarning);
        else if (!myOpNote.isEmpty()) p->setInProgress(myOpNote);
        else if (!analysisLines.isEmpty()) p->setResultLines(analysisLines);
        else if (!analysisNote.isEmpty()) p->setResult(analysisNote);
        else p->setStatus(QString(), false);
        custom->inputs = p->inputNames() + extra;
        if (custom->kind == PrimKind::Measure) custom->inputs << need;  // with its value
        setOpResult(std::move(custom), baseName);
        return;
    }
    if (shape.IsNull()) {
        if (!analysisLines.isEmpty() && error.isEmpty() && need.isEmpty()) p->setResultLines(analysisLines);
        else if (analysisQuiet && error.isEmpty() && need.isEmpty()) p->setStatus(QString(), false);
        else if (!analysis.isEmpty() && error.isEmpty() && need.isEmpty()) p->setResult(analysis);
        else p->setStatus(error.isEmpty() ? need : error, !error.isEmpty());
        clearOpResult();
        return;
    }
    if (myOp != Op::ClosestPoints && !myOpWarning.isEmpty()) p->setWarning("Warning: " + myOpWarning);  // in the trouble color
    else if (!myOpNote.isEmpty()) p->setInProgress(myOpNote);
    else if (myOp == Op::ClosestPoints) p->setResult(need, resultCopy);
    else if (!analysisLines.isEmpty()) p->setResultLines(analysisLines);  // (its output values: the gear's module...)
    else if (!analysisNote.isEmpty()) p->setResult(analysisNote);
    else p->setStatus(QString(), false);
    myOpResultLines = QJsonArray();  // kept with the object made / changed (Info shows them)
    for (const auto& [label, value] : analysisLines) myOpResultLines.append(QJsonArray{label, value});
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
    // Series of Nb. shapes: copies of the shapes moved 0 (in place), 1... Nb. - 1 times; the originals go (ghosts).
    const bool series = !position && p->hasOption("series") && p->option("series");
    int count = 1;
    if (series) {
        const double n = p->number("count");
        if (n < 2 || n != std::round(n)) error = "Nb.: a whole number, 2 or more.";
        else count = int(n);
    }

    // Whole objects of "Shapes" are the moved objects; the others go back. A series (or Make a copy, older
    // recipes): nothing moves, everything is copied.
    std::vector<Part*> parts;
    std::vector<TopoDS_Shape> subShapes;
    const bool copy = series || (p->hasOption("copy") && p->option("copy"));
    for (const TopoDS_Shape& s : p->shapes("shapes")) {
        Part* whole = nullptr;
        if (!copy)
            for (const auto& up : myParts)
                if (up->shape.IsSame(s)) whole = up.get();
        if (whole) parts.push_back(whole);
        else subShapes.push_back(s);
    }
    {  // A Part (or one of its pieces) moves as a whole: its pieces move (its shape follows them).
        std::vector<Part*> moved;
        auto add = [&](Part* q) {
            if (std::find(moved.begin(), moved.end(), q) == moved.end()) moved.push_back(q);
        };
        for (Part* w : parts) {
            Part* owner = w->kind == PrimKind::PartFile ? w : partFileOf(w);
            if (!owner) add(w);
            else
                for (Part* piece : partFilePieces(owner, false)) add(piece);
        }
        parts = moved;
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

    if (!need.isEmpty() || !error.isEmpty() || subShapes.empty()) {
        clearOpResult();
    } else {
        std::vector<TopoDS_Shape> moved;
        for (int k = series ? 0 : 1; k <= (series ? count - 1 : 1); ++k) {
            pollStop();  // (thousands of copies: Stop)
            if (myStopAsked) {
                clearOpResult();
                return;
            }
            const gp_Trsf t = trsf.Powered(k);
            for (const TopoDS_Shape& s : subShapes) moved.push_back(BRepBuilderAPI_Transform(s, t, Standard_True).Shape());
        }
        const TopoDS_Shape result = oneOrCompound(moved);
        setOpResult(kindFor(result),
                    myOp == Op::Translation ? "Translation" : myOp == Op::MoveTo ? "Moved" : "Rotation", result,
                    p->inputNames());
        if (series) {  // the originals go on OK (their shapes: ghosts, what the series is made from)
            myInPlace.clear();
            myInPlaceDeleted.clear();
            removeSources(p->shapes("shapes"), nullptr);
        }
    }
    p->setStatus(error.isEmpty() ? need : error, !error.isEmpty());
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

std::vector<TopoDS_Shape> MainWindow::tangentSupports(const std::vector<TopoDS_Shape>& edges, QString* error,
                                                      std::vector<double>* strengths) {
    std::vector<TopoDS_Shape> result(edges.size());
    if (strengths) strengths->assign(edges.size(), 1.0);
    OpPanel* p = myOpPanel;
    if (!p || edges.empty()) return result;
    const std::vector<TopoDS_Shape> given = p->shapes("supports");
    QStringList givenNames;
    for (const OpPanel::FieldInputs& f : p->visibleInputs())
        if (f.name == "supports") givenNames = f.names;
    // The rows given (journal, Update, agents): "support index:strength" per contour edge (-1: none); the table's own
    // (not given: the supports alone were) are not read: the faces given go then to the edges they hold.
    std::vector<std::pair<int, double>> givenRows;
    const QString rowsText = p->text("tangentRows") == myTangentRowsWritten ? QString() : p->text("tangentRows");
    for (const QString& row : rowsText.split(',', Qt::SkipEmptyParts)) {
        const QStringList parts = row.split(':');
        givenRows.push_back({parts.value(0).trimmed().toInt(), parts.size() > 1 ? parts[1].trimmed().toDouble() : 1.0});
    }
    Bnd_Box all;
    for (const TopoDS_Shape& e : edges) BRepBndLib::Add(e, all);
    const double tol = std::max(1e-7, 1e-5 * (all.IsVoid() ? 1.0 : std::sqrt(all.SquareExtent())));
    auto edgeOf = [&](size_t i) {
        TopExp_Explorer ex(edges[i], TopAbs_EDGE);
        return ex.More() ? TopoDS::Edge(ex.Current()) : TopoDS_Edge();
    };
    // Rows or supports given from outside (Edit, Try it, Update, agents: not what the table wrote): read again.
    if (p->text("tangentRows") != myTangentRowsWritten || given.size() != myTangentSupportsWritten.size() ||
        !std::equal(given.begin(), given.end(), myTangentSupportsWritten.begin(),
                    [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return a.IsSame(b); }))
        myTangentChoices.clear();
    // A face or an edge just picked for a row: that edge's tangency (a face must hold the edge).
    if (const TopoDS_Shape picked = p->shape("tangentPick"); !picked.IsNull()) {
        QString pickedName;
        for (const OpPanel::FieldInputs& f : p->visibleInputs())
            if (f.name == "tangentPick" && !f.names.isEmpty()) pickedName = f.names.front();
        const int row = myTangentPickRow;
        myTangentPickRow = -1;
        myTangentGlow.Nullify();
        {
            QSignalBlocker block(p);
            QString ignored;
            p->setFieldShapes("tangentPick", {}, &ignored);
        }
        if (row >= 0 && row < int(edges.size())) {
            const TopoDS_Edge edge = edgeOf(size_t(row));
            const bool face = picked.ShapeType() == TopAbs_FACE;
            const bool ok = !edge.IsNull() && (face ? build::liesOn(edge, TopoDS::Face(picked), 1e2 * tol)
                                                    : picked.ShapeType() == TopAbs_EDGE && !picked.IsSame(edge));
            if (ok) {
                TangentChoice& c = myTangentChoices[edge.TShape().get()];
                c.faces = {{picked, pickedName}};
                c.chosen = 0;
            } else {
                myTangentPickError = face ? QString("%1 does not hold edge %2: no tangency there.")
                                                .arg(pickedName.isEmpty() ? "That face" : pickedName).arg(row + 1)
                                          : QString("Edge %1 cannot leave along itself.").arg(row + 1);
            }
        }
    }
    // The row's pick left (another field made active): no glow any more.
    if (myTangentPickRow >= 0 && p->activeField() != "tangentPick") {
        myTangentPickRow = -1;
        myTangentGlow.Nullify();
    }
    if (error) *error = myTangentPickError;  // (said until the next pick)
    for (size_t i = 0; i < edges.size(); ++i) {
        const TopoDS_Edge edge = edgeOf(i);
        if (edge.IsNull()) continue;
        const void* key = edge.TShape().get();
        auto found = myTangentChoices.find(key);
        if (found == myTangentChoices.end()) {
            // None by default; the rows given (Edit, Update, agents), else the faces given the edge lies on.
            TangentChoice choice;
            if (i < givenRows.size()) {
                const auto [k, w] = givenRows[i];
                if (k >= 0 && k < int(given.size())) {
                    choice.faces.push_back({given[size_t(k)], k < givenNames.size() ? givenNames[k] : QString()});
                    choice.chosen = 0;
                }
                choice.strength = std::clamp(w, 0.01, 100.0);
            } else {
                for (size_t k = 0; k < given.size() && choice.chosen < 0; ++k)
                    if (given[k].ShapeType() == TopAbs_FACE && build::liesOn(edge, TopoDS::Face(given[k]), 1e2 * tol)) {
                        choice.faces.push_back({given[k], k < size_t(givenNames.size()) ? givenNames[int(k)] : QString()});
                        choice.chosen = 0;
                    }
            }
            found = myTangentChoices.emplace(key, std::move(choice)).first;
        }
        const TangentChoice& c = found->second;
        if (c.chosen >= 0 && c.chosen < int(c.faces.size())) result[i] = c.faces[size_t(c.chosen)].first;
        if (strengths) (*strengths)[i] = c.strength;
    }
    // The choices into the hidden fields (journal, Update): only when they differ.
    std::vector<std::pair<TopoDS_Shape, QString>> chosen;
    QStringList rows;
    for (size_t i = 0; i < edges.size(); ++i) {
        const TopoDS_Edge edge = edgeOf(i);
        const TangentChoice* c = edge.IsNull() ? nullptr : &myTangentChoices[edge.TShape().get()];
        int index = -1;
        if (!result[i].IsNull()) {
            for (size_t k = 0; k < chosen.size() && index < 0; ++k)
                if (chosen[k].first.IsSame(result[i])) index = int(k);
            if (index < 0) {
                index = int(chosen.size());
                chosen.push_back({result[i], c->faces[size_t(c->chosen)].second});
            }
        }
        rows << QString("%1:%2").arg(index).arg(c ? c->strength : 1.0);
    }
    bool same = chosen.size() == given.size();
    for (size_t k = 0; same && k < chosen.size(); ++k) same = chosen[k].first.IsSame(given[k]);
    if (!same) {
        QSignalBlocker block(p);
        QString ignored;
        p->setFieldShapes("supports", chosen, &ignored);
    }
    if (p->text("tangentRows") != rows.join(',')) p->setText("tangentRows", rows.join(','));
    myTangentRowsWritten = rows.join(',');
    myTangentSupportsWritten.clear();
    for (const auto& [f, n] : chosen) myTangentSupportsWritten.push_back(f);
    return result;
}

void MainWindow::updateTangentTable(const std::vector<TopoDS_Shape>& edges, const QStringList& names) {
    Q_UNUSED(names);  // (the rows say 1, 2...: short)
    if (!myTangentTable) return;
    QSignalBlocker block(myTangentTable);
    const int count = int(edges.size());
    myTangentRowKeys.assign(size_t(count), nullptr);
    if (myTangentTable->rowCount() != count) myTangentTable->setRowCount(count);
    auto rowChoice = [this](int row) -> TangentChoice* {
        if (row < 0 || row >= int(myTangentRowKeys.size())) return nullptr;
        auto it = myTangentChoices.find(myTangentRowKeys[size_t(row)]);
        return it == myTangentChoices.end() ? nullptr : &it->second;
    };
    auto later = [this] {
        QTimer::singleShot(0, this, [this] {
            if (myOp == Op::Face && myOpPanel) {
                updateInputMarker();
                updateOp();
            }
        });
    };
    for (int i = 0; i < count; ++i) {
        TopExp_Explorer ex(edges[size_t(i)], TopAbs_EDGE);
        const void* key = ex.More() ? ex.Current().TShape().get() : nullptr;
        myTangentRowKeys[size_t(i)] = key;
        if (!myTangentTable->item(i, 0)) {
            auto* number = new QTableWidgetItem(QString::number(i + 1));
            number->setFlags(Qt::ItemIsEnabled);
            number->setTextAlignment(Qt::AlignCenter);
            myTangentTable->setItem(i, 0, number);
        }
        // Tangent to: a pick field (a face, or an edge to leave along); clicked: the next one clicked is this row's.
        auto* cell = myTangentTable->cellWidget(i, 1);
        if (!cell) {
            cell = new QWidget;
            auto* row = new QHBoxLayout(cell);
            row->setContentsMargins(0, 0, 0, 0);
            row->setSpacing(2);
            auto* pick = new QToolButton;
            pick->setIcon(icons::pick());
            pick->setToolTip("Pick a face or an edge (Del: none)");
            auto* line = new QLineEdit;
            line->setReadOnly(true);
            line->setObjectName("tangentTo");
            row->addWidget(pick);
            row->addWidget(line, 1);
            auto start = [this, i, later] {
                if (!myOpPanel || i >= int(myTangentRowKeys.size())) return;
                myTangentPickRow = i;
                myTangentPickError.clear();
                // (the row's edge glows while its tangency is picked)
                myTangentGlow.Nullify();
                const auto edges2 = myOpPanel->shapes("contour");
                if (i < int(edges2.size())) myTangentGlow = edges2[size_t(i)];
                myOpPanel->activateField("tangentPick");  // the next face or edge clicked
                applyPanelSelectionMode();
                later();
            };
            connect(pick, &QToolButton::clicked, this, start);
            line->installEventFilter(new PressFilter(line, start));
            myTangentTable->setCellWidget(i, 1, cell);
        }
        // Strength: how far the tangency pulls (1: natural; more: fuller; less: flatter).
        auto* strength = qobject_cast<QDoubleSpinBox*>(myTangentTable->cellWidget(i, 2));
        if (!strength) {
            strength = new QDoubleSpinBox;
            strength->setRange(0.01, 100);
            strength->setButtonSymbols(QAbstractSpinBox::NoButtons);  // (typed: + and - were in the way)
            strength->setDecimals(2);
            strength->setSingleStep(0.1);
            strength->setValue(1);
            strength->setFrame(false);
            connect(strength, &QDoubleSpinBox::valueChanged, this, [rowChoice, i, later](double value) {
                if (TangentChoice* c = rowChoice(i)) {
                    c->strength = value;
                    later();
                }
            });
            myTangentTable->setCellWidget(i, 2, strength);
        }
        const TangentChoice* c = rowChoice(i);
        const bool has = c && c->chosen >= 0 && c->chosen < int(c->faces.size());
        auto* line = cell->findChild<QLineEdit*>("tangentTo");
        const bool picking = i == myTangentPickRow;
        QString text = has ? c->faces[size_t(c->chosen)].second : QString();
        if (has && text.isEmpty()) text = c->faces[size_t(c->chosen)].first.ShapeType() == TopAbs_EDGE ? "Edge" : "Face";
        if (line->text() != text) line->setText(text);
        line->setPlaceholderText(picking ? "click a face or an edge" : QString::fromUtf8("\u2014"));
        line->setStyleSheet(picking ? "QLineEdit { background: #f4ff80; }" : QString());  // (as its glowing edge)
        {
            QSignalBlocker b2(strength);
            strength->setValue(c ? c->strength : 1.0);
        }
        strength->setEnabled(has);
    }
}

/// New path: a handle pressed in the active view is dragged (like a sketch's), on the plane facing the screen through
/// it; no mode needed (G only makes nodes).
bool MainWindow::pathHandleEvent(QObject* watched, QEvent* event) {
    auto* view = qobject_cast<Viewer*>(watched);
    if (!view || view != myViewer || myPointPick || myGrabbing) return false;
    const auto type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseMove && type != QEvent::MouseButtonRelease) return false;
    auto* e = static_cast<QMouseEvent*>(event);
    const double dpr = view->devicePixelRatioF();
    const QPoint pixel = (e->position() * dpr).toPoint();
    const auto points = myOpPanel->shapes("points");
    if (type == QEvent::MouseButtonPress) {
        if (e->button() != Qt::LeftButton || e->modifiers() != Qt::NoModifier) return false;
        int best = -1;
        bool bestIn = false;
        double bestDistance = 9 * dpr;
        for (size_t i = 0; i < myPathHandles.size() && i < points.size(); ++i) {
            const gp_Pnt node = BRep_Tool::Pnt(TopoDS::Vertex(points[i]));
            for (const auto& [end, in] : {std::pair{myPathHandles[i].first, true}, std::pair{myPathHandles[i].second, false}}) {
                if (end.Distance(node) < 1e-12) continue;  // (no handle on that side)
                const QPoint at = view->pixelOf(end);
                const double d = std::hypot(at.x() - pixel.x(), at.y() - pixel.y());
                if (d < bestDistance) bestDistance = d, best = int(i), bestIn = in;
            }
        }
        if (best < 0) return false;
        myPathDragRow = best;
        myPathDragIn = bestIn;
        myPathDragFrom = bestIn ? myPathHandles[size_t(best)].first : myPathHandles[size_t(best)].second;
        return true;
    }
    if (myPathDragRow < 0) return false;
    if (type == QEvent::MouseButtonRelease) {
        myPathDragRow = -1;
        return true;
    }
    if (myPathDragRow >= int(points.size()) || myPathDragRow >= int(myPathNodes.size())) return true;
    // The cursor on the plane facing the screen through the handle.
    const gp_Lin ray = view->rayAt(pixel);
    const gp_Vec normal(ray.Direction());
    const double along = gp_Vec(ray.Location(), myPathDragFrom).Dot(normal) / normal.Dot(normal);
    const gp_Pnt at = ray.Location().Translated(normal * along);
    const gp_Pnt node = BRep_Tool::Pnt(TopoDS::Vertex(points[size_t(myPathDragRow)]));
    const gp_Vec handle(node, at);
    if (handle.Magnitude() < 1e-12) return true;
    PathNodeChoice& c = myPathNodes[size_t(myPathDragRow)];
    if (myPathDragIn) {
        c.customIn = true;
        c.inHandle = handle;
        if (c.custom) c.handle = -handle.Normalized() * c.handle.Magnitude();  // (the out one turns with it)
    } else {
        c.custom = true;
        c.handle = handle;
        if (c.customIn) c.inHandle = -handle.Normalized() * c.inHandle.Magnitude();
    }
    updateOp();
    return true;
}

bool MainWindow::ghostPointDragEvent(QObject* watched, QEvent* event) {
    auto* view = qobject_cast<Viewer*>(watched);
    if (!view || view != myViewer || !myOpPanel || myPointPick || myGrabbing) return false;
    const auto type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseMove && type != QEvent::MouseButtonRelease) return false;
    auto* e = static_cast<QMouseEvent*>(event);
    const double dpr = view->devicePixelRatioF();
    const QPoint pixel = (e->position() * dpr).toPoint();
    if (type == QEvent::MouseButtonPress) {
        if (e->button() != Qt::LeftButton || e->modifiers() != Qt::NoModifier) return false;
        Part* best = nullptr;
        double bestDistance = 9 * dpr;
        for (const OpPanel::FieldInputs& f : myOpPanel->visibleInputs())
            for (const TopoDS_Shape& s : f.shapes) {
                if (s.ShapeType() != TopAbs_VERTEX) continue;
                Part* owner = wholePartOf(s);
                if (!owner || !owner->ghost || owner->kind != PrimKind::Point) continue;  // (made on the fly only)
                const QPoint at = view->pixelOf(BRep_Tool::Pnt(TopoDS::Vertex(s)));
                const double d = std::hypot(at.x() - pixel.x(), at.y() - pixel.y());
                if (d < bestDistance) bestDistance = d, best = owner;
            }
        if (!best) return false;
        myGhostDragUid = best->uid;
        myGhostDragFrom = BRep_Tool::Pnt(TopoDS::Vertex(best->shape));
        std::vector<const AIS_InteractiveObject*> moving;  // (never snapped to itself)
        for (const Handle(AIS_Shape)& o : allPresentations(best))
            if (!o.IsNull()) moving.push_back(o.get());
        view->setProbeExcluded(moving);
        return true;
    }
    if (myGhostDragUid == 0) return false;
    Part* ghost = partByUid(myGhostDragUid);
    if (type == QEvent::MouseButtonRelease) {
        view->setProbeExcluded({});
        if (ghost) markDescendantsStale({ghost->uid});  // (made from it before: out of date)
        myGhostDragUid = 0;
        return true;
    }
    if (!ghost) return true;
    // Like when it was made: on a face (none), an edge (Shift), a vertex (Ctrl); in the void, on the plane facing
    // the screen through where it was.
    gp_Pnt at;
    QJsonObject ref;
    if (view->snapAt(pixel, gSnapPixels * dpr, at)) {
        ref = snapRef(view);
    } else {
        const gp_Lin ray = view->rayAt(pixel);
        const gp_Vec normal(ray.Direction());
        at = ray.Location().Translated(normal * gp_Vec(ray.Location(), myGhostDragFrom).Dot(normal));
    }
    moveGhostPoint(ghost, at, ref);
    return true;
}

/// A point made on the fly put at `at`: its recipe (and parent) follow what it is snapped to now.
void MainWindow::moveGhostPoint(Part* ghost, const gp_Pnt& at, const QJsonObject& ref) {
    const TopoDS_Shape before = ghost->shape;
    QJsonObject remake = pointRemake(at);
    std::vector<qint64> parents;
    if (!ref.isEmpty() && ref["uid"].toInteger() != 0) {
        parents = {ref["uid"].toInteger()};
        if (const QJsonObject snap = snapRecipe(ref, at); !snap.isEmpty()) remake["snap"] = snap;
    }
    refreshGeometry(ghost, [ghost, at, remake, parents] {
        ghost->base = {at.X(), at.Y(), at.Z()};
        ghost->setShape(ghost->buildShape());
        ghost->remake = remake;
        ghost->parents = parents;
    });
    myOpPanel->replaceShape(before, ghost->shape);
    updateOp();
    updateInputMarker();
}

void MainWindow::updatePathTable(const QStringList& nodeNames, const QStringList& tangentNames) {
    if (!myPathTable) return;
    // Rebuilt only when what it shows changes.
    QStringList key = nodeNames;
    for (const PathNodeChoice& c : myPathNodes) key << QString("%1/%2").arg(c.type).arg(c.tangent);
    key << tangentNames << QString::number(myPathPickRow);
    const QString joined = key.join('|');
    if (joined == myPathTableKey) return;
    myPathTableKey = joined;
    QSignalBlocker block(myPathTable);
    myPathTable->setRowCount(int(myPathNodes.size()));
    auto later = [this] {
        QTimer::singleShot(0, this, [this] {
            if (myOp == Op::Path && myOpPanel) updateOp();
        });
    };
    for (int i = 0; i < int(myPathNodes.size()); ++i) {
        const PathNodeChoice& c = myPathNodes[size_t(i)];
        auto* name = new QTableWidgetItem(i < nodeNames.size() ? nodeNames[i] : QString("Node %1").arg(i + 1));
        name->setFlags(Qt::ItemIsEnabled);
        myPathTable->setItem(i, 0, name);
        // Symmetric: both handles as long (dragging one moves the other); otherwise each its own length.
        auto* cell = new QWidget;
        auto* centered = new QHBoxLayout(cell);
        centered->setContentsMargins(0, 0, 0, 0);
        centered->setAlignment(Qt::AlignCenter);
        auto* symmetric = new QCheckBox;
        symmetric->setChecked(c.type == 2);
        centered->addWidget(symmetric);
        connect(symmetric, &QCheckBox::toggled, this, [this, i, later](bool on) {
            if (i < int(myPathNodes.size())) myPathNodes[size_t(i)].type = on ? 2 : 1;
            later();
        });
        myPathTable->setCellWidget(i, 1, cell);
        // Tangent to: an edge or a face (then the handles only lengthen along it), picked; or none.
        auto* tangentCell = new QWidget;
        auto* row = new QHBoxLayout(tangentCell);
        row->setContentsMargins(2, 0, 2, 0);
        row->setSpacing(2);
        const bool has = c.tangent >= 0 && c.tangent < tangentNames.size();
        auto* label = new QLabel(i == myPathPickRow ? QString("click...") : has ? tangentNames[c.tangent] : QString::fromUtf8("\u2014"));
        row->addWidget(label, 1);
        for (const auto& [text, field] : {std::pair<const char*, const char*>{"Edge", "edgePick"}, {"Face", "facePick"}}) {
            auto* pick = new QToolButton;
            pick->setText(text);
            pick->setToolTip(QString("Tangent to an %1: click it").arg(QString(text).toLower()));
            const QString f = field;
            connect(pick, &QToolButton::clicked, this, [this, i, f] {
                if (!myOpPanel) return;
                myPathPickRow = i;
                myPathPickNormal = false;
                myOpPanel->activateField(f);  // the next click: its tangency
                myPathTableKey.clear();
                updateOp();
            });
            row->addWidget(pick);
        }
        auto* none = new QToolButton;
        none->setText(QString::fromUtf8("\u2715"));
        none->setToolTip("No tangency");
        none->setEnabled(has);
        connect(none, &QToolButton::clicked, this, [this, i, later] {
            if (i < int(myPathNodes.size())) myPathNodes[size_t(i)].tangent = -1;
            later();
        });
        row->addWidget(none);
        myPathTable->setCellWidget(i, 2, tangentCell);
    }
}

void MainWindow::mergeSelectedSplines() {
    std::vector<int> splines;
    for (const sketch::Ref& r : mySketchSelection)
        if (r.part == sketch::Ref::Part::Curve && r.element >= 0 && r.element < int(mySketch.elements.size()) &&
            mySketch.elements[size_t(r.element)].type == sketch::Element::Type::Spline &&
            std::find(splines.begin(), splines.end(), r.element) == splines.end())
            splines.push_back(r.element);
    if (splines.size() != 2) {
        showError("Merge splines: select two splines joined end to end.");
        return;
    }
    const sketch::Sketch before = mySketch;
    QString error;
    if (!sketch::mergeSplines(mySketch, splines[0], splines[1], &error)) {
        mySketch = before;
        showError("Merge splines: " + error);
        return;
    }
    sketch::solve(mySketch);
    mySketchUndo.push_back(before);
    mySketchSelection.clear();
    dlog::write("sketch", "splines merged");
    sketchChanged();
}
