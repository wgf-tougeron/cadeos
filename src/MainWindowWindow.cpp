// MainWindow: the window: 3D views, layout, theme, preferences, keys, information panels.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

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


/// The orientation cube in the 3D views (preferences: shown, size in pixels).
void MainWindow::applyViewCube() {
    if (myViews.empty()) return;
    const auto s = openSettings();
    myViews.front()->setViewCube(s->value("view/viewCube", true).toBool(), s->value("view/viewCubeSize", 90).toInt());
    myViews.front()->setCornerAxes(true);  // (shortcuts to the origin's objects)
}

/// The defaults (issue 220): every preference not set yet takes its value from src/defaults.ini (a new installation,
/// or a preference added since). That file is written by fresh.sh from a fresh session's settings. Folders and the
/// window's size stay the system's. Keyboard shortcuts: kDefaultKeys (the registry's defaults), unless set there.
void MainWindow::applyDefaultSettings() {
    const QSettings defaults(":/defaults.ini", QSettings::IniFormat);
    const auto s = openSettings();
    for (const QString& key : defaults.allKeys())
        if (!s->contains(key)) s->setValue(key, defaults.value(key));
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
    state["partView"] = partViewId();  // what this study shows as a Part elsewhere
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
    myLoadedPartView = state["partView"].toInt(1);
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
void MainWindow::placeCamerasDock() {  // (a tab next to the tree, the tree in front)
    tabifyDockWidget(myDock, myCamerasDock);
    myCamerasDock->show();
    myDock->raise();
}

void MainWindow::restoreLayout() {
    DLOG_SLOW("MainWindow::restoreLayout");
    const auto s = openSettings();
    if (s->contains("window/geometry")) restoreGeometry(s->value("window/geometry").toByteArray());
    else resize(1400, 900);  // (a first start, a study file worked on from the command line)
    restoreState(s->value("window/state").toByteArray(), kLayoutVersion);
    // (A state saved before the tabs brings the former toolbars back: they are the palette's categories only.)
    for (QToolBar* bar : myCatalogBars) {
        removeToolBar(bar);
        bar->hide();
    }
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

void MainWindow::setIconSize(int pixels) {
    DLOG_SLOW("MainWindow::setIconSize");
    myIconSize = std::clamp(pixels, 1, 512);
    for (QToolBar* bar : findChildren<QToolBar*>()) bar->setIconSize(QSize(myIconSize, myIconSize));
    if (myToolTabs) applyToolbarLabels();  // (the tabs' buttons: their icon size)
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
    connect(shortcutsButton, &QPushButton::clicked, this, [this] { showShortcuts(); });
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

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (myOp == Op::Path && myOpPanel && pathHandleEvent(watched, event)) return true;  // (its handles dragged)
    if (myOpPanel && ghostPointDragEvent(watched, event)) return true;  // (its points made on the fly dragged)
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
        event->type() == QEvent::FocusIn) {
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
    }
    // Undo / redo also work while a numeric field has the focus: the field must
    // not take Ctrl+Z for its own text (it is then handled by the Edit actions).
    // Tab in a table of values (not editing): the next cell that can be edited, edited (Shift: the one before).
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        auto* table = qobject_cast<QTableWidget*>(watched);
        if (table && (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab)) {  // (editing: the editor gets the keys)
            const int columns = table->columnCount(), cells = table->rowCount() * columns;
            const int step = key->key() == Qt::Key_Backtab || (key->modifiers() & Qt::ShiftModifier) ? -1 : 1;
            int at = table->currentRow() * columns + table->currentColumn();
            for (int k = 0; k < cells && cells > 0; ++k) {
                at = ((at + step) % cells + cells) % cells;
                QTableWidgetItem* it = table->item(at / columns, at % columns);
                if (it && (it->flags() & Qt::ItemIsEditable)) {
                    table->setCurrentItem(it);
                    table->editItem(it);
                    return true;
                }
            }
        }
    }
    // F2 in a table of values (Parameters, an operation's): edits its cell, not Rename (the tree's object).
    if (event->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent*>(event)->key() == Qt::Key_F2 &&
        static_cast<QKeyEvent*>(event)->modifiers() == Qt::NoModifier) {
        for (auto* w = qobject_cast<QWidget*>(watched); w; w = w->parentWidget())
            if (auto* table = qobject_cast<QTableWidget*>(w)) {
                if (table->currentItem() && (table->currentItem()->flags() & Qt::ItemIsEditable)) {
                    event->accept();  // (the table's own F2: its current cell edited)
                    return false;
                }
                break;
            }
    }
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
    if (myOp == Op::AssemblyDrag && myOpPanel && handleAssemblyDrag(watched, event)) return true;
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
            // A rename in the tree, a cell of a table: back to it (arrows browse it again, F2 edits again).
            QWidget* back = myViewer;
            for (QWidget* w = line->parentWidget(); w; w = w->parentWidget())
                if (auto* view = qobject_cast<QAbstractItemView*>(w)) {
                    back = view;
                    break;
                }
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
    if (myPointPick && event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        setPointPick(false);  // Esc leaves the points made on the fly first (the operation stays open)
        scheduleKeyHints();
        return true;
    }
    // Esc = Cancel, once confirmed (Return: cancelled; Esc again or No: it stays open).
    if (myPanel && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape &&
        !QApplication::activeModalWidget() && QApplication::activeWindow() == this) {
        QMessageBox box(QMessageBox::Question, "Cancel", "Cancel " + myOpTitle + "?", QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::Yes);
        box.setEscapeButton(QMessageBox::No);
        if (box.exec() == QMessageBox::Yes && myPanel) finishOperation(false);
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

std::vector<int> MainWindow::viewIds() const {
    DLOG_SLOW("MainWindow::viewIds");
    std::vector<int> ids;
    for (const Viewer* v : myViews) ids.push_back(v->id());
    return ids;
}

int MainWindow::activeViewId() const {
    return myViewer ? myViewer->id() : 1;
}

void MainWindow::connectViewer(Viewer* view) {
    // The object under the cursor in the active view: its row washed in the hover color in the tree.
    connect(view, &Viewer::hoveredChanged, this, [this, view](const Handle(AIS_InteractiveObject)& object) {
        if (view != myViewer || mySketching) return;
        static_cast<SceneTree*>(myTree)->setHoverMark(object.IsNull() ? nullptr : itemOf(object));
    });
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
            addToBox(p, box);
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
                    addToBox(p, box);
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
    view->setRightClickHandler([this] {
        if (myPointPick) {  // like Esc: the points made on the fly left, the operation stays open
            setPointPick(false);
            scheduleKeyHints();
            return true;
        }
        return myPanel != nullptr;
    });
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
    connect(view, &Viewer::originClicked, this, [this](const QString& name, bool add) {
        // The corner axes: a shortcut to the origin's object of that name.
        Part* found = nullptr;
        for (const auto& up : myParts)
            if (up->name == name && isOriginPart(up.get())) found = up.get();
        if (!found) {
            showError("The origin's " + name + " is not in the tree any more.");
            return;
        }
        if (myOpPanel) {  // an operation open: into its active field
            if (!myOpPanel->fillActive({{found->shape, found->name}})) statusBar()->showMessage("The active field does not take " + name + ".", 5000);
            updateOp();
            return;
        }
        Channel c = add ? captureSelection() : Channel();
        if (std::find(c.parts.begin(), c.parts.end(), found->id) == c.parts.end()) c.parts.push_back(found->id);
        restoreSelection(c);
        noteChange();
        if (mySketching && mySketchTool == SketchTool::Project && projectSelectionIntoSketch())  // (sketch: projected,
            setSketchTool(SketchTool::None);                                                    // the tool left)
    });
    connect(view, &Viewer::voidClicked, this, [this] {
        // A click in the void empties the active field of one shape (as Del), a tangent row's too.
        if (myPanel && myOpPanel && !myAgentStart && myOp != Op::ChangeColor && myOp != Op::Transparency &&
            myOp != Op::Deflection) {
            if (myOp == Op::Face && myTangentPickRow >= 0) {
                if (myTangentPickRow < int(myTangentRowKeys.size()))
                    if (auto it = myTangentChoices.find(myTangentRowKeys[size_t(myTangentPickRow)]); it != myTangentChoices.end())
                        it->second.chosen = -1;
                myTangentPickRow = -1;
                myTangentGlow.Nullify();
                myTangentPickError.clear();
                updateInputMarker();
                updateOp();
            } else if (myOpPanel->clearActiveSingle()) {
                syncPanelField(true);
                updateInputMarker();
                updateOp();
            }
            return;
        }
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
    {  // zebra stripes in this view (surface continuity at a glance)
        QAction* zebra = bar->addAction(icons::zebra(), "Zebra stripes");
        zebra->setCheckable(true);
        zebra->setObjectName("zebra");
        connect(zebra, &QAction::toggled, this, [this, view](bool checked) {
            setActiveView(view);
            view->setZebra(checked);
            statusBar()->showMessage(checked ? "Zebra stripes: a band broken at a seam: not joined (G0); bent: not "
                                               "tangent (G1); its width jumping: not curvature-continuous (G2)."
                                             : QString(), 8000);
        });
    }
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
        files{"Imported from", {}}, analyses{"Analyses", {}};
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
    // Analyses kept (Curvature, Continuity, Mass properties): their values, as the panel gave them.
    for (const Part* p : parts) {  // (and any object's output values: a gear's module...)
        const QJsonArray rows = p->analysis["lines"].toArray();
        if (rows.isEmpty()) continue;
        analyses.rows.emplace_back(p->name.toHtmlEscaped(), QString());
        for (const QJsonValue& r : rows) {
            const QString label = r.toArray().at(0).toString(), value = r.toArray().at(1).toString();
            analyses.rows.emplace_back(label.toHtmlEscaped(),
                                       value.startsWith('@') ? QString("<a href='select:%1'>%1</a> ").arg(value.mid(1).toHtmlEscaped()) +
                                                                   copyable(value.mid(1)).section(' ', 0, -2)
                                                             : copyable(value));
        }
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
    for (const Section* section : {&analyses, &measures, &points, &vectors, &meshes, &files}) {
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
        myMenuBar->hide();
        myToolTabs->hide();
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
        myMenuBar->show();
        myToolTabs->show();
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
