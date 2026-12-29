// MainWindow: the study tree: objects' and folders' items, labels, inserting and grouping.
#include "MainWindowIncludes.h"
#include "MainWindowShared.h"
#include "MainWindowSetup.h"
#include <QLockFile>

using namespace setup;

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
        // The hovered row (here or in the 3D view): a light wash of the hover color behind its name.
        if (tree && index.column() == 0 && tree->hoverMark() && tree->itemAtIndex(index) == tree->hoverMark()) {
            QColor wash = treeHoverColor();
            wash.setAlpha(70);
            painter->fillRect(option.rect, wash);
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


void MainWindow::createSidePanel() {
    DLOG_SLOW("MainWindow::createSidePanel");
    // --- Object tree (collections / objects, Blender-like) ---
    myTree = new SceneTree([this](const QList<QTreeWidgetItem*>& moved, QTreeWidgetItem* parent) {
        return canDrop(moved, parent);
    });
    myTree->setExpandsOnDoubleClick(false);  // a double click sets the target folder, never folds / unfolds it
    static_cast<SceneTree*>(myTree)->setHovered([this](QTreeWidgetItem* item) { treeHovered(item); });
    // Files dropped on the tree (the library, a file manager): imported, into the folder they fell in.
    static_cast<SceneTree*>(myTree)->setUrlDrop([this](const QStringList& files, QTreeWidgetItem* parent) {
        const qint64 parentUid = parent && isCollection(parent) ? itemUid(parent) : 0;
        if (files.size() == 1 && QFileInfo(files.front()).suffix().toLower() == "cdos") {  // a study: a Part, in that folder
            QTimer::singleShot(0, this, [this, files, parentUid] {
                QTreeWidgetItem* folder = nullptr;
                std::function<void(QTreeWidgetItem*)> find = [&](QTreeWidgetItem* it) {
                    if (parentUid && itemUid(it) == parentUid && isCollection(it)) folder = it;
                    for (int i = 0; i < it->childCount(); ++i) find(it->child(i));
                };
                for (int i = 0; i < myTree->topLevelItemCount(); ++i) find(myTree->topLevelItem(i));
                startLibraryImport(files.front(), folder);
            });
            return;
        }
        QTimer::singleShot(0, this, [this, files, parentUid] {
            QSet<QTreeWidgetItem*> old;
            std::function<void(QTreeWidgetItem*)> note = [&](QTreeWidgetItem* it) {
                old.insert(it);
                for (int i = 0; i < it->childCount(); ++i) note(it->child(i));
            };
            for (int i = 0; i < myTree->topLevelItemCount(); ++i) note(myTree->topLevelItem(i));
            importFiles(files);
            QTreeWidgetItem* folder = nullptr;  // (found again: the import may change the tree)
            std::vector<QTreeWidgetItem*> made;   // the new items whose parent is not new
            std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
                if (parentUid && itemUid(it) == parentUid && isCollection(it)) folder = it;
                if (!old.contains(it) && (!it->parent() || old.contains(it->parent()))) made.push_back(it);
                for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
            };
            for (int i = 0; i < myTree->topLevelItemCount(); ++i) walk(myTree->topLevelItem(i));
            if (folder && !made.empty()) agentMoveItems(made, folder);
        });
    });
    static_cast<SceneTree*>(myTree)->setVoidDoubleClicked([this] {
        if (myActiveCollection) setActiveCollection(nullptr);
    });
    static_cast<SceneTree*>(myTree)->setUidOf([this](QTreeWidgetItem* it) -> qint64 {
        const Part* p = partOf(it);
        return p ? p->uid : itemUid(it);  // (a folder, a label: theirs)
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
            if (Part* g = partOf(it); g && g->ghost && !it->isHidden()) {
                QString why;  // (read without its shape: made again, it may be used like an object)
                if (g->shape.IsNull() && !ensureShape(g, why)) continue;
                if (!g->shape.IsNull()) shapes.push_back(g->shape);
            }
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
        // Filter lineage: the right-clicked object's (or the selected objects', ghosts too) ancestors and descendants
        // only, in the tree (a filter of one Lineage rule, Edit filter adds others).
        auto addFilterLineage = [this, &menu, it] {
            std::vector<qint64> uids;
            if (it && it->isSelected())
                for (QTreeWidgetItem* s : myTree->selectedItems()) {
                    if (const Part* p = partOf(s)) uids.push_back(p->uid);
                }
            else if (const Part* p = partOf(it))
                uids.push_back(p->uid);
            if (uids.empty()) return;
            menu.addAction(icons::treeFilter(0), "Filter lineage", this, [this, uids] { filterLineage(uids); });
        };
        // First: Edit (its operation, a sketch's lines; it becomes the selection), then Update (a parametric object, its
        // stale ancestors first).
        if (const Part* p = partOf(it); p && (p->hasRemake() || (p->kind == PrimKind::Sketch && !p->sketch.isEmpty()))) {
            menu.addAction(icons::editParametric(), "Edit", this, [this, it] {
                myTree->clearSelection();
                it->setSelected(true);
                myEditAct->trigger();
            });
            if (p->kind == PrimKind::Sketch && !p->sketch.isEmpty() && !mySketching && !p->ghost)  // its drawing (Edit: its plane)
                menu.addAction(icons::editSketch(), "Edit sketch", this, [this, it] {
                    myTree->clearSelection();
                    it->setSelected(true);
                    editSelectedSketch();
                });
            if (p->hasRemake() && !p->ghost) {
                const qint64 uid = p->uid;
                menu.addAction(icons::updateParametric(), "Update", this, [this, uid] { updateParametric(partByUid(uid)); });
                // Live: made again while parts are dragged or played (the selected ones, or this one).
                QAction* live = menu.addAction("Live", this, [this, it](bool on) {
                    if (!it->isSelected()) {
                        myTree->clearSelection();
                        it->setSelected(true);
                    }
                    setSelectionLive(on);
                });
                live->setCheckable(true);
                live->setChecked(p->live);
                live->setToolTip("Made again while parts are dragged or played (Drag, Play assembly)");
            }
            if (p->kind == PrimKind::PartFile) {  // its public parameters (made again where it is)
                const qint64 uid = p->uid;
                menu.addAction(icons::parameters(), "Parameters", this, [this, uid] { editPartParameters(partByUid(uid)); });
            }
            menu.addSeparator();
        }
        if (Part* g = partOf(it); g && g->ghost) {  // ghosts: back among the objects (the selected ones, or this one)
            std::vector<qint64> uids{g->uid};
            if (it->isSelected()) {
                uids.clear();
                for (QTreeWidgetItem* s : myTree->selectedItems())
                    if (const Part* q = partOf(s); q && q->ghost && !s->isHidden()) uids.push_back(q->uid);
            }
            menu.addAction(icons::resetColor(), "Restore", this, [this, uids] {
                QStringList failed;
                for (qint64 uid : uids) {
                    QString why;
                    if (Part* p = partByUid(uid); p && !restoreGhost(p, why) && !why.isEmpty()) failed << p->name + ": " + why;
                }
                refreshGhostTree();
                updateRemakeStyles();
                updateVisibility();
                setModified(true);
                if (!failed.isEmpty()) showError("Restore: " + failed.join("; "));
            });
        }
        if (partOf(it)) {
            addFilterLineage();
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
        // Released: the ghosts shown in the views meanwhile (out of the tree now) are hidden again.
        const bool any = !on && hideGhostsOutOfTree();
        refreshGhostTree();
        updateVisibility();  // (ghosts are shown only while it is down)
        if (any) setModified(true);
    });
    treeButtons->addWidget(myGhostsButton);
    pageLayout->addWidget(myTreeButtons);
    // A narrow tree: the buttons show their icon only (their name stays the tooltip).
    myFitTreeButtons = iconsWhenNarrow(myTreeButtons, {newColl, newLabelButton, myGhostsButton});
    // The filter (the whole width): Filter; once applied, Edit filter, Refresh filter, Reset filter.
    {
        myFilterOffRow = new QWidget;
        auto* off = new QHBoxLayout(myFilterOffRow);
        off->setContentsMargins(0, 0, 0, 0);
        auto* filter = new QPushButton(icons::treeFilter(0), "Filter");
        connect(filter, &QPushButton::clicked, this, &MainWindow::editTreeFilter);
        off->addWidget(filter);
        myFilterOnRow = new QWidget;
        auto* on = new QHBoxLayout(myFilterOnRow);
        on->setContentsMargins(0, 0, 0, 0);
        auto* edit = new QPushButton(icons::treeFilter(1), "Edit filter");
        connect(edit, &QPushButton::clicked, this, &MainWindow::editTreeFilter);
        auto* refresh = new QPushButton(icons::treeFilter(2), "Refresh filter");
        connect(refresh, &QPushButton::clicked, this, &MainWindow::applyTreeFilter);
        auto* reset = new QPushButton(icons::treeFilter(3), "Reset filter");
        connect(reset, &QPushButton::clicked, this, &MainWindow::resetTreeFilter);
        for (QPushButton* b : {edit, refresh, reset}) on->addWidget(b);
        iconsWhenNarrow(myFilterOnRow, {edit, refresh, reset});
        myFilterOnRow->setVisible(false);
        pageLayout->addWidget(myFilterOffRow);
        pageLayout->addWidget(myFilterOnRow);
    }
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
        } else if (link.startsWith("select:")) {
            selectByName(link.mid(7));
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
    expr::setEmptyNames([this](const QString& name) {  // (an empty parameter: "psi is empty")
        return std::any_of(myParameters.begin(), myParameters.end(), [&](const Parameter& p) { return p.name == name && p.empty; });
    });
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
    createLibraryPanel(features);  // a fourth: the shapes kept for every study
    tabifyDockWidget(myInfoDock, myLibraryDock);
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
qint64 MainWindow::itemUid(const QTreeWidgetItem* it) {
    return it ? it->data(kColName, kRoleItemUid).toLongLong() : 0;
}

void MainWindow::setItemUid(QTreeWidgetItem* it, qint64 uid) {
    if (it) it->setData(kColName, kRoleItemUid, uid ? QVariant(qlonglong(uid)) : QVariant());
}

void MainWindow::giveItemUids() {
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if ((isCollection(it) || isLabel(it)) && !itemUid(it)) setItemUid(it, newUid());
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (int i = 0; i < myTree->topLevelItemCount(); ++i) walk(myTree->topLevelItem(i));
}

QTreeWidgetItem* MainWindow::folderByUid(qint64 uid) const {
    if (uid <= 0) return nullptr;
    QTreeWidgetItem* found = nullptr;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (found) return;
        if (isCollection(it) && !isLabel(it) && itemUid(it) == uid) found = it;
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (int i = 0; i < myTree->topLevelItemCount() && !found; ++i) walk(myTree->topLevelItem(i));
    return found;
}

QTreeWidgetItem* MainWindow::addLabel(const QString& text, const QString& style, QTreeWidgetItem* parent, int index) {
    QSignalBlocker block(myTree);
    auto* item = new QTreeWidgetItem;
    if (!myLoading) setItemUid(item, newUid());  // (loading, undo: the saved one, set by the caller)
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
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent()) {
        if (isCollection(c) && !collectionVisibleIn(c, view)) return false;
        if (const Part* up = partOf(c); up && up->kind == PrimKind::PartFile && (up->ghost || !up->lookIn(view).visible))
            return false;  // (a Part: its pieces shown with it)
    }
    return true;
}

bool MainWindow::ancestorsSelectable(QTreeWidgetItem* item) {
    for (QTreeWidgetItem* c = item->parent(); c; c = c->parent()) {
        if (isCollection(c) && !isCollectionSelectable(c)) return false;
        if (const Part* up = partOf(c); up && up->kind == PrimKind::PartFile && !up->selectable) return false;
    }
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
        else if (Part* p = partOf(child)) {
            if (!(p->ghost && isRemakeInput(p->uid))) removePartItem(child);  // (a ghost still needed stays: below)
        }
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
    if (!myLoading) setItemUid(item, newUid());  // (loading, undo: the saved one, set by the caller)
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
    if (treeRowHidden(part)) item->setHidden(true);
    else if (myTreeFilterOn)  // (made under a filter: in sight, its folders too)
        for (QTreeWidgetItem* f = item->parent(); f; f = f->parent()) f->setHidden(false);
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

void MainWindow::removePartItem(QTreeWidgetItem* it) {
    DLOG_SLOW("MainWindow::removePartItem");
    Part* p = partOf(it);
    if (!p) return;
    // Something is made from it: it becomes a ghost (hidden, in the tree with Show ghosts) instead.
    if (!myForgettingGhosts && !p->ghost && (isRemakeInput(p->uid) || myInputsKept.count(p->uid))) {
        makeGhost(p);
        return;
    }
    while (it->childCount() > 0 && partOf(it->child(0))) removePartItem(it->child(0));  // its groups
    inheritParents(p);  // its children take its parents
    const auto& ctx = myViewer->context();
    for (const Handle(AIS_Shape)& o : p->presentations())
        if (!o.IsNull()) ctx->Remove(o, Standard_False);
    if (!p->dimension.IsNull()) ctx->Remove(p->dimension, Standard_False);
    for (const auto& m : p->marks)
        if (!m.IsNull()) ctx->Remove(m, Standard_False);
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
    {
        std::vector<Part*> chosen;
        for (QTreeWidgetItem* it : compounds) chosen.push_back(partOf(it));
        if (const QString sealed = sealedRefusal(chosen); !sealed.isEmpty()) {
            showError(sealed);
            return;
        }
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
        std::vector<Part*> pieces;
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
            // A parametric compound: each piece made again with it (its piece of the result), so that it goes out of
            // date with it and Update makes it again.
            if (compound->hasRemake() && compound->remake["piece"].toInt(-1) < 0) {
                part->remake = compound->remake;
                part->remake["piece"] = index - 1;
                part->stale = compound->stale;
            }
            pieces.push_back(part.get());
            insertPart(std::move(part), coll);
        }
        coll->setExpanded(true);
        // In an assembly: its mates go onto the pieces, and the pieces are held together (a Rigid joint in the folder).
        if (repointMates(compound, pieces) && pieces.size() >= 2) {
            const QScopedValueRollback agent(myAgentStart, true);  // (the panel takes no selection)
            startOp(Op::JointRigid);
            if (myOpPanel) {
                QString why;
                std::vector<std::pair<TopoDS_Shape, QString>> held;
                for (Part* piece : pieces) held.push_back({piece->shape, piece->name});
                myOpPanel->setFieldShapes("second", held, &why);
                myOpFolder = coll;
                myOpPanel->setFolderName(coll->text(kColName));
                updateOpNow();
                finishOperation(true);
            }
        }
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
    // The operation itself (New compound / wire / shell / compsolid) on the folder's objects, its sources deleted
    // (kept as ghosts: parents of the result): the result is parametric like any other, journaled as that operation.
    const Op op = kind == PrimKind::Wire ? Op::Wire : kind == PrimKind::Shell ? Op::Shell
                  : kind == PrimKind::CompSolid ? Op::CompSolid : Op::Compound;
    const QString field = op == Op::Wire ? "edges" : op == Op::Shell ? "faces" : op == Op::CompSolid ? "solids" : "shapes";
    std::function<bool(QTreeWidgetItem*)> convert = [&](QTreeWidgetItem* coll) -> bool {
        // A compound: its sub-folders first (sub-compounds); the others: every object inside, at any depth.
        if (op == Op::Compound) {
            std::vector<QTreeWidgetItem*> subs;
            for (int j = 0; j < coll->childCount(); ++j)
                if (isCollection(coll->child(j)) && !isLabel(coll->child(j)) && coll->child(j)->childCount() > 0)
                    subs.push_back(coll->child(j));
            for (QTreeWidgetItem* sub : subs) convert(sub);
        }
        std::vector<std::pair<TopoDS_Shape, QString>> inputs;
        auto take = [&](QTreeWidgetItem* it) {
            if (const Part* p = partOf(it); p && !p->ghost && !p->shape.IsNull()) inputs.push_back({p->shape, p->name});
        };
        if (op == Op::Compound)
            for (int j = 0; j < coll->childCount(); ++j) take(coll->child(j));
        else
            walk(coll, take);
        const QString name = coll->text(kColName);
        if (inputs.empty()) return false;
        {
            const QScopedValueRollback quiet(myAgentStart, true);  // (the panel takes these inputs only)
            startOp(op);
        }
        if (!myOpPanel) return false;
        QString error;
        myOpPanel->setFieldShapes(field, inputs, &error);
        myOpPanel->setOption("deleteSources", true);
        myOpPanel->setResultName(name);
        {  // (the preview off for these: the result computed now, as OK does)
            const QScopedValueRollback computed(myComputeOnOk, myOpPanel->hasOption("preview") && !myOpPanel->option("preview"));
            updateOpNow();
        }
        if (myOpPanel->statusIsError() || myOpResult == nullptr || myOpResult->shape.IsNull()) {
            const QString why = myOpPanel->statusText();
            finishOperation(false);
            showError(name + ": " + (why.isEmpty() ? QString("cannot be made.") : why));
            return false;
        }
        const std::set<int> before = partIds();
        finishOperation(true);
        QTreeWidgetItem* made = nullptr;
        for (QTreeWidgetItem* it : partItems())
            if (const Part* p = partOf(it); p && !p->ghost && !before.count(p->id)) made = it;
        if (made) {  // where the folder was
            QSignalBlocker block(myTree);
            QTreeWidgetItem* parent = coll->parent();
            if (QTreeWidgetItem* from = made->parent()) from->removeChild(made);
            else myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(made));
            if (parent) parent->insertChild(parent->indexOfChild(coll), made);
            else myTree->insertTopLevelItem(myTree->indexOfTopLevelItem(coll), made);
            myItemIndexValid = false;
        }
        removeCollectionItem(coll);  // (its ghosts stay where it was)
        return made != nullptr;
    };
    for (QTreeWidgetItem* coll : collections) convert(coll);
    updateVisibility();
    refreshProperties();
    setModified(true);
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
        else if (column == kColLock) {
            bool origin = false;
            for (Part* p : f.parts) {
                if (all && isOriginPart(p)) {
                    origin = true;
                    continue;
                }
                p->locked = !all;
            }
            if (origin) showError("The origin's objects (O, its axes and planes) stay locked.");
        } else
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
        else if (Part* p = partOf(item)) {
            if (p->locked && isOriginPart(p)) {
                showError("The origin's objects (O, its axes and planes) stay locked.");
                return;
            }
            p->locked = !p->locked;
        }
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

void MainWindow::treeHovered(QTreeWidgetItem* item) {
    auto* tree = static_cast<SceneTree*>(myTree);
    const auto& ctx = myViewer->context();
    const bool had = !myTreeHoverMarker.IsNull();
    if (had) {
        ctx->Remove(myTreeHoverMarker, Standard_False);
        myTreeHoverMarker.Nullify();
    }
    const bool on = item && myHoverAct && myHoverAct->isChecked() && !mySketching;
    {  // a mate under the cursor: what it holds, like when it is selected
        const Part* hovered = on ? partOf(item) : nullptr;
        const qint64 mate = hovered && hovered->kind == PrimKind::Mate ? hovered->uid : 0;
        if (mate != myHoveredMate) {
            myHoveredMate = mate;
            scheduleMateMarker();
        }
    }
    tree->setHoverMark(on ? item : nullptr);
    if (!on) {
        if (had) ctx->UpdateCurrentViewer();
        return;
    }
    // The object hovered (hidden too: where it is); a folder: nothing (it may hold dozens).
    TopoDS_Shape shown;
    if (const Part* p = partOf(item); p && !p->shape.IsNull()) shown = p->shape;
    if (!shown.IsNull()) {
        myTreeHoverMarker = new AIS_Shape(shown);
        myTreeHoverMarker->SetColor(Quantity_Color(gTheme.hover.redF(), gTheme.hover.greenF(), gTheme.hover.blueF(), Quantity_TOC_RGB));
        myTreeHoverMarker->SetWidth(gEdgeWidth + 1);
        myTreeHoverMarker->Attributes()->SetPointAspect(pointAspect(myTreeHoverMarker->Attributes()->Color()));
        ctx->Display(myTreeHoverMarker, AIS_WireFrame, -1, Standard_False);  // not selectable
        ctx->SetZLayer(myTreeHoverMarker, Graphic3d_ZLayerId_Top);
        myViewer->showOnlyHere(myTreeHoverMarker);
    }
    ctx->UpdateCurrentViewer();
}

/// A refusal or an error: in a window, non-modal (it may come from a click: the mouse is never held by it), one at a
/// time (a new one replaces its text). While an agent works: the status bar (the agent gets its own answer).
void MainWindow::selectByName(const QString& name) {
    // A shape named in a result (Box_1:edge_3, an object): selected (during an operation: shown, the panel's selection
    // is its own, so the status says it).
    std::pair<TopoDS_Shape, QString> shape;
    QString error;
    if (!agentRef(QJsonValue(name), shape, error)) {
        showError(error);
        return;
    }
    if (myPanel) {
        statusBar()->showMessage(name + ": close the operation to select it.", 5000);
        return;
    }
    int index = 0;
    Part* owner = ownerOf(shape.first, index);
    if (!owner) return;
    Channel c;
    if (index == 0) c.parts.push_back(owner->id);
    else c.subShapes.push_back({owner->id, shape.first, shape.second});
    restoreSelection(c);
    noteChange();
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
    QSignalBlocker block(myTree);
    for (const auto& up : myParts) {
        QTreeWidgetItem* it = itemFor(up.get());
        if (!it) continue;
        const bool hide = treeRowHidden(up.get());
        if (it->isHidden() != hide) it->setHidden(hide);
        applyRemakeStyle(it, up.get());
    }
    refreshTreeFolders();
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
