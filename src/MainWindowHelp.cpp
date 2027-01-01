// The operations' help: "?" in the panel (what for, the fields, an example in an image, Try it), and the doc images.

#include "MainWindow.h"
#include "OpPanel.h"
#include "MainWindowShared.h"
#include <AIS_Shape.hxx>
#include <AIS_InteractiveContext.hxx>
#include "Viewer.h"

#include <Graphic3d_Camera.hxx>
#include <V3d_View.hxx>

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <array>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QProcess>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QToolButton>
#include <QFrame>
#include <QImage>
#include <QElapsedTimer>
#include <QVBoxLayout>

const QJsonObject& MainWindow::operationHelp() {
    static const QJsonObject help = [] {
        QFile f(":/docs/operations.json");
        if (!f.open(QIODevice::ReadOnly)) return QJsonObject();
        return QJsonDocument::fromJson(f.readAll()).object();
    }();
    return help;
}

QString MainWindow::helpSlug(const QString& title, const QString& tab) {
    QString s = (tab.isEmpty() ? title : title + " " + tab).toLower();
    for (QChar& c : s)
        if (!c.isLetterOrNumber()) c = '-';
    while (s.contains("--")) s.replace("--", "-");
    return s;
}

namespace {
/// "$2" (the second step's first object), "$2:edge_3" (one of its sub-shapes): uids of the objects made.
QJsonValue substitute(const QJsonValue& v, const std::vector<qint64>& made) {
    if (v.isArray()) {
        QJsonArray a;
        for (const QJsonValue& x : v.toArray()) a.append(substitute(x, made));
        return a;
    }
    if (v.isObject()) {
        QJsonObject o = v.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) it.value() = substitute(it.value(), made);
        return o;
    }
    if (!v.isString() || !v.toString().startsWith('$')) return v;
    const QString s = v.toString();
    const int colon = s.indexOf(':');
    bool ok = false;
    const int step = s.mid(1, colon < 0 ? -1 : colon - 1).toInt(&ok);
    if (!ok || step < 1 || step > int(made.size()) || made[size_t(step - 1)] <= 0) return v;
    const qint64 uid = made[size_t(step - 1)];
    if (colon < 0) return uid;
    QString sub = s.mid(colon + 1);  // "edge_3" -> "12:edge:3"
    sub.replace('_', ':');
    return QString("%1:%2").arg(uid).arg(sub);
}
}  // namespace

/// What a step gave the steps after it ("$k"): the object it made, else the new version of what it changed.
qint64 MainWindow::stepResult(const QJsonObject& result) const {
    const QJsonArray objects = result["made"].toArray();
    if (!objects.isEmpty()) return objects[0].toObject()["uid"].toInteger();
    const QJsonArray changed = result["journal"].toObject()["changed"].toArray();
    return changed.isEmpty() ? 0 : changed[0].toObject()["uid"].toInteger();
}

/// The demos: name (docs/demos/<name>.cdos, .png, .json), title, what it shows.
const std::vector<std::array<QString, 3>>& MainWindow::demoList() {
    static const std::vector<std::array<QString, 3>> list = {
        {"assembly", "Assembly",
         "A mechanism with joints: a driving gear turned by a motor on its revolute joint, a gear of half its teeth (Gear "
         "mate, ratio 2) carrying a crank pin, a rod and a piston on a slider joint, a rack driven by the first gear (Rack "
         "mate). Assembly > Play assembly plays it; Drag assembly moves it by hand."},
        {"surfaces", "Surfaces",
         "An airplane from curves and fillings: a fuselage lofted through elliptic sections (New curve: x = a cos t, "
         "y = b sin t), wings, tail and fin filled between NACA 0012 profiles (New curve with the airfoil's formula), "
         "the wings and the tail mirrored."},
        {"bicycle", "Bicycle",
         "A bicycle to play with: Assembly > Drag assembly, then pull a pedal (the chain runs on the chainring and the "
         "sprocket, the rear wheel turns), the handlebar (the fork and the front wheel steer) or a brake lever (its "
         "caliper closes on the rim). Play assembly pedals. The chain: 47 links carried along its path by the chainring "
         "(Belt), the rear wheel coupled to the crankset (Gear mate, 40 / 16 teeth), the brakes coupled to their levers."}};
    return list;
}

/// A demo's study as a Part comes from: a copy of its own (written again when Cadeos brings another version: the
/// Parts made from it are then out of date).
/// A demo (docs/demos/<name>.json: title, text, steps): its operations played in a folder Demos/<title> of the
/// study (its steps' own folders inside), like Try it; one undo step.
bool MainWindow::playDemo(const QString& name, QString& error) {
    QFile f(":/docs/demos/" + name + ".json");
    if (!f.open(QIODevice::ReadOnly)) {
        error = "No demo " + name + ".";
        return false;
    }
    const QJsonObject demo = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonArray steps = demo["steps"].toArray();
    finishOperation(false);
    QString root = "Demos/" + demo["title"].toString(name), why;
    for (int n = 2; agentFolder(root, false, why); ++n) root = QString("Demos/%1 %2").arg(demo["title"].toString(name)).arg(n);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    beginUndoGroup();
    pauseViews();
    std::vector<qint64> made;
    bool ok = true;
    for (int i = 0; i < steps.size() && ok; ++i) {
        QJsonObject args = substitute(steps[i], made).toObject();
        args["folder"] = args.contains("folder") ? root + "/" + args["folder"].toString() : root;
        args["help"] = true;  // (every operation, the hidden ones too)
        const QJsonObject result = runAgentOperation(args, error);
        if (result.isEmpty()) {
            error = QString("Step %1 (%2): %3").arg(i + 1).arg(args["op"].toString(), error);
            ok = false;
            break;
        }
        made.push_back(stepResult(result));
        statusBar()->showMessage(QString("Demo %1: step %2 / %3").arg(demo["title"].toString()).arg(i + 1).arg(steps.size()));
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    }
    endUndoGroup();
    resumeViews();
    QApplication::restoreOverrideCursor();
    if (!ok) return false;
    if (QTreeWidgetItem* folder = agentFolder(root, false, why)) {  // seen: framed on it
        Bnd_Box box;
        std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
            if (const Part* p = partOf(it); p && !p->shape.IsNull() && !p->ghost && p->lookIn(activeViewId()).visible) addToBox(p, box);
            for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
        };
        walk(folder);
        if (!box.IsVoid()) myViewer->fitBox(box);
    }
    statusBar()->showMessage("Demo " + demo["title"].toString() + ": in " + root + ".", 6000);
    return true;
}

/// Help > Demos: one tab per demo (its picture, what it shows, Try it).
void MainWindow::showDemos() {
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Demos");
    auto* layout = new QVBoxLayout(dialog);
    auto* tabs = new QTabWidget;
    // The demos: their study (Open), their steps if recorded (Try it: played in this study).
    const std::vector<std::array<QString, 3>>& demos = demoList();
    for (const auto& [name, title, about] : demos) {
        QJsonObject demo{{"title", title}, {"text", about}};
        const bool recorded = QFile::exists(":/docs/demos/" + name + ".json");
        auto* page = new QWidget;
        auto* v = new QVBoxLayout(page);
        auto* picture = new QLabel;
        picture->setPixmap(QPixmap(":/docs/demos/" + name + ".png"));
        picture->setAlignment(Qt::AlignCenter);
        v->addWidget(picture);
        auto* text = new QLabel(demo["text"].toString());
        text->setWordWrap(true);
        v->addWidget(text);
        auto* row = new QHBoxLayout;
        row->addStretch();
        // Open: the demo's study in another Cadeos window (this study stays as it is).
        auto* open = new QPushButton("Open");
        open->setToolTip("The demo's study, in another Cadeos window");
        connect(open, &QPushButton::clicked, this, [this, name] {
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/demos";
            QDir().mkpath(dir);
            const QString path = dir + "/" + name + ".cdos";
            QFile::remove(path);
            if (!QFile::copy(":/docs/demos/" + name + ".cdos", path)) {
                showError("Demo: " + path + " could not be written.");
                return;
            }
            QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
            if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {path}))
                showError("Demo: another Cadeos could not be started.");
        });
        row->addWidget(open);
        auto* tryIt = new QPushButton("Try it");
        tryIt->setVisible(recorded);
        tryIt->setToolTip("Made in this study, in a folder Demos/" + demo["title"].toString() + " (Ctrl+Z: gone)");
        connect(tryIt, &QPushButton::clicked, this, [this, dialog, name] {
            dialog->close();
            QString error;
            if (!playDemo(name, error)) showError("Demo: " + error);
        });
        row->addWidget(tryIt);
        v->addLayout(row);
        tabs->addTab(page, demo["title"].toString(name));
    }
    layout->addWidget(tabs);
    dialog->resize(700, 620);
    dialog->show();
}

QJsonArray MainWindow::helpExamples(const QJsonObject& entry) {
    if (entry.contains("examples")) return entry["examples"].toArray();
    if (entry["example"].toArray().isEmpty()) return QJsonArray();
    return QJsonArray{QJsonObject{{"steps", entry["example"]}, {"caption", entry["caption"]}}};  // (one example, the old way)
}

QString MainWindow::exampleSlug(const QString& title, const QString& tab, int which) {
    return helpSlug(title, tab) + (which > 0 ? QString("-%1").arg(which + 1) : QString());
}

bool MainWindow::tryExample(const QString& title, const QString& tab, QString& error, bool open, bool withoutLast, int which) {
    const QJsonObject entry = operationHelp()[title].toObject()["tabs"].toObject()[tab].toObject();
    const QJsonArray steps = helpExamples(entry)[which].toObject()["steps"].toArray();
    if (steps.isEmpty()) {
        error = "No example for " + title + (tab.isEmpty() ? QString() : ", " + tab) + " yet.";
        return false;
    }
    finishOperation(false);
    // A folder of its own: Examples/<title> (a second one: "<title> 2"...).
    QString name = title + (tab.isEmpty() ? QString() : " - " + tab) + (which > 0 ? QString(" %1").arg(which + 1) : QString());
    QString path = "Examples/" + name;
    QString why;
    for (int n = 2; agentFolder(path, false, why); ++n) path = QString("Examples/%1 %2").arg(name).arg(n);
    beginUndoGroup();
    pauseViews();  // (each step would redraw the views: drawn once, at the end)
    std::vector<qint64> made;
    bool ok = true;
    const int count = withoutLast ? int(steps.size()) - 1 : int(steps.size());
    myLastExampleStep = QJsonObject();
    myLastExampleResult = QJsonObject();
    for (int i = 0; i < count && ok; ++i) {
        QJsonObject args = substitute(steps[i], made).toObject();
        args["folder"] = path;
        args["help"] = true;
        const bool last = !withoutLast && i + 1 == steps.size();
        // The last step: published, then opened again by Edit (Cancel keeps it); an analysis (nothing made): left
        // open as it is.
        static const QStringList analyses{"Draft analysis", "Interferences"};
        const bool editAfter = last && open && !analyses.contains(args["op"].toString());
        if (last && open && !editAfter) args["open"] = true;
        if (editAfter) args.remove("open");
        const QJsonObject result = runAgentOperation(args, error);
        if (editAfter && !result.isEmpty()) {
            qint64 uid = 0;
            const QJsonArray objects = result["made"].toArray();
            if (!objects.isEmpty()) uid = objects[0].toObject()["uid"].toInteger();
            else
                for (const QJsonValue& v : result["journal"].toObject()["changed"].toArray())
                    if (!uid) uid = v.toObject()["uid"].toInteger();
            myExampleEdit = uid;
        }
        if (result.isEmpty()) {
            error = QString("Step %1 (%2): %3").arg(i + 1).arg(args["op"].toString(), error);
            ok = false;
            break;
        }
        made.push_back(stepResult(result));
        if (i + 1 == int(steps.size())) myLastExampleStep = args, myLastExampleResult = result;
    }
    if (withoutLast && !steps.isEmpty()) myLastExampleStep = substitute(steps.last(), made).toObject();  // (its inputs known)
    endUndoGroup();
    resumeViews();
    if (!ok) return false;
    if (myExampleEdit) {  // the result published: its Edit opened (Cancel keeps it as it is)
        Part* part = partByUid(myExampleEdit);
        myExampleEdit = 0;
        if (part && part->hasRemake()) editOperation(part);
    }
    // Seen: framed on the example (the folder's content and the preview).
    if (QTreeWidgetItem* folder = agentFolder(path, false, why)) {
        folder->setExpanded(true);
        Bnd_Box box;
        std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
            if (const Part* p = partOf(it); p && !p->shape.IsNull()) addToBox(p, box);
            for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
        };
        walk(folder);
        if (myOpResult && !myOpResult->shape.IsNull()) addToBox(myOpResult.get(), box);
        if (!box.IsVoid()) myViewer->fitBox(box);
    }
    return true;
}

/// The options every operation has (shown nowhere in the help: it is about the operation itself).
static bool generalOption(const QString& name) {
    static const QStringList names{"showOriginal", "preview", "onTop", "copy", "deleteSources", "hideSources",
                                   "hideParents", "deleteParents", "hideTools", "deleteTools", "previewLevel", "name", "folder", "copyEdges"};
    return names.contains(name);
}

QString MainWindow::helpText(const QString& title, const QString& tab, const QString& kind, const QString& name) {
    const QJsonObject help = operationHelp()[title].toObject();
    QList<QJsonObject> from;
    if (!tab.isEmpty()) from << help["tabs"].toObject()[tab].toObject();
    const QJsonObject tabs = help["tabs"].toObject();
    for (auto it = tabs.begin(); it != tabs.end(); ++it) from << it.value().toObject();  // (a common field: any tab's)
    from << help << operationHelp()["_common"].toObject();
    for (const QJsonObject& o : from)
        if (const QString text = o[kind].toObject()[name].toString(); !text.isEmpty()) return text;
    return QString();
}

void MainWindow::applyHelpTooltips(OpPanel* p, const QString& title) {
    const QJsonObject d = p->describe();
    const QJsonArray tabs = d["tabs"].toArray();
    for (const char* kind : {"fields", "values"})
        for (const QJsonValue& v : d[kind].toArray()) {
            const QJsonObject o = v.toObject();
            const int tab = o["tab"].toInt();
            if (generalOption(o["name"].toString())) continue;
            const QString text = helpText(title, tab >= 0 && tab < tabs.size() ? tabs[tab].toString() : QString(), kind,
                                          o["name"].toString());
            if (!text.isEmpty()) p->setHelp(o["name"].toString(), text);
        }
}

std::map<QString, QColor> MainWindow::helpFieldColors(const QJsonObject& described, int tab) {
    // Clear, distinct, never the result's magenta.
    static const QColor colors[] = {QColor("#1f6fd1"), QColor("#2a9d3a"), QColor("#e67e00"), QColor("#0fa3b1"),
                                    QColor("#7b4bd6"), QColor("#8c5a2b")};
    std::map<QString, QColor> result;
    int next = 0;
    for (const QJsonValue& f : described["fields"].toArray()) {
        const QJsonObject o = f.toObject();
        if (o["tab"].toInt() != -1 && o["tab"].toInt() != tab) continue;
        result[o["name"].toString()] = colors[next++ % 6];
    }
    return result;
}

void MainWindow::hideOtherPoints() {
    // The points an example is built from are scaffolding: only those its last step takes stay seen.
    std::set<Part*> inputs;
    for (const QJsonValue& field : myLastExampleStep["inputs"].toObject())
        for (const QJsonValue& ref : field.isArray() ? field.toArray() : QJsonArray{field}) {
            std::pair<TopoDS_Shape, QString> found;
            QString ignored;
            if (agentRef(ref, found, ignored))
                if (Part* whole = wholePartOf(found.first)) inputs.insert(whole);
        }
    for (const QJsonValue& m : myLastExampleResult["made"].toArray())
        if (Part* made = partByUid(m.toObject()["uid"].toInteger())) inputs.insert(made);
    for (const auto& up : myParts)
        if (up->kind == PrimKind::Point && !inputs.count(up.get()) && !isOriginPart(up.get())) setPartVisible(up.get(), false);
}

void MainWindow::colorExampleInputs(const std::map<QString, QColor>& colors) {
    const QJsonObject inputs = myLastExampleStep["inputs"].toObject();
    std::set<Part*> changed;
    for (auto it = inputs.begin(); it != inputs.end(); ++it) {
        const auto color = colors.find(it.key());
        if (color == colors.end()) continue;
        const QJsonArray refs = it.value().isArray() ? it.value().toArray() : QJsonArray{it.value()};
        for (const QJsonValue& ref : refs) {
            std::pair<TopoDS_Shape, QString> found;
            QString ignored;
            if (!agentRef(ref, found, ignored)) continue;
            if (Part* whole = wholePartOf(found.first)) {
                whole->color = fromRgb(color->second.rgb() & 0xFFFFFF);
                whole->subColors.clear();
                if (!whole->ghost) setPartVisible(whole, true);  // (inputs hidden after the operation: seen here)
                changed.insert(whole);
                continue;
            }
            int index = 0;
            if (Part* owner = subShapeOwner(found.first, index)) {
                owner->subColors[{found.first.ShapeType(), index}] = color->second.rgb() & 0xFFFFFF;
                if (!owner->ghost) setPartVisible(owner, true);
                changed.insert(owner);
            }
        }
    }
    for (Part* p : changed) refreshGeometry(p, [] {}, false);
    updateVisibility();
}

void MainWindow::showOperationHelp(int current) {
    if (!myOpPanel) return;
    const QString title = myOpTitle;
    const QJsonObject described = myOpPanel->describe();
    const QJsonArray tabs = described["tabs"].toArray();
    const QJsonObject help = operationHelp()[title].toObject();
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);
    auto* layout = new QVBoxLayout(dialog);
    if (const QString about = help["about"].toString(); !about.isEmpty()) {
        auto* label = new QLabel(about);
        label->setWordWrap(true);
        label->setTextFormat(Qt::RichText);
        layout->addWidget(label);
    }
    // One page per tab: its few words, "More" (the details: every field and value), its examples (before / after,
    // what it shows, Try it).
    auto page = [&](const QString& tab, int index) {
        const QJsonObject entry = help["tabs"].toObject()[tab].toObject();
        auto* content = new QWidget;
        auto* v = new QVBoxLayout(content);
        auto* top = new QHBoxLayout;
        const QString brief = entry.contains("brief") ? entry["brief"].toString() : entry["text"].toString();
        auto* briefLabel = new QLabel("<b>" + brief + "</b>");
        briefLabel->setWordWrap(true);
        briefLabel->setTextFormat(Qt::RichText);
        top->addWidget(briefLabel, 1);
        // The details: the text (when there is a brief), each field and value of this tab (not the general options).
        QString details = entry.contains("brief") ? "<p>" + entry["text"].toString() + "</p>" : QString();
        QString rows;
        const auto colors = helpFieldColors(described, index);  // (the inputs' colors in the pictures)
        for (const char* kind : {"fields", "values"})
            for (const QJsonValue& f : described[kind].toArray()) {
                const QJsonObject o = f.toObject();
                if (o["tab"].toInt() != -1 && o["tab"].toInt() != index) continue;
                if (generalOption(o["name"].toString())) continue;
                const QString text = helpText(title, tab, kind, o["name"].toString());
                if (text.isEmpty()) continue;
                const auto color = colors.find(o["name"].toString());
                const QString name = o["label"].toString().remove('&').toHtmlEscaped();
                rows += QString("<tr><td valign=top><b>%1</b></td><td>%2</td></tr>")
                            .arg(color == colors.end() ? name : QString("<span style=\"color:%1\">%2</span>").arg(color->second.name(), name), text);
            }
        if (!rows.isEmpty()) details += "<table cellspacing=4>" + rows + "</table>";
        auto* detailsLabel = new QLabel(details);
        detailsLabel->setWordWrap(true);
        detailsLabel->setTextFormat(Qt::RichText);
        detailsLabel->hide();
        if (details.trimmed() != "<p></p>" && !details.isEmpty()) {
            auto* more = new QToolButton;
            more->setText("More");
            more->setCheckable(true);
            connect(more, &QToolButton::toggled, detailsLabel, &QWidget::setVisible);
            top->addWidget(more, 0, Qt::AlignTop);
        }
        v->addLayout(top);
        v->addWidget(detailsLabel);
        const QJsonArray examples = helpExamples(entry);
        for (int k = 0; k < examples.size(); ++k) {
            const QJsonObject ex = examples[k].toObject();
            if (k > 0) {
                auto* line = new QFrame;
                line->setFrameShape(QFrame::HLine);
                line->setFrameShadow(QFrame::Sunken);
                v->addWidget(line);
            }
            const QString slug = exampleSlug(title, tab, k);
            const QPixmap before(":/docs/images/" + slug + "-inputs.png"), after(":/docs/images/" + slug + ".png");
            auto* pictures = new QHBoxLayout;
            pictures->addStretch();
            const int width = before.isNull() ? 520 : 250;
            auto picture = [&](const QPixmap& pm) {
                auto* l = new QLabel;
                l->setPixmap(pm.width() > width ? pm.scaledToWidth(width, Qt::SmoothTransformation) : pm);
                l->setAlignment(Qt::AlignCenter);
                pictures->addWidget(l);
            };
            if (!before.isNull()) {
                picture(before);
                auto* arrow = new QLabel(QString::fromUtf8("\u2192"));
                arrow->setStyleSheet("font-size: 20pt; color: gray;");
                pictures->addWidget(arrow);
            }
            if (!after.isNull()) picture(after);
            pictures->addStretch();
            v->addLayout(pictures);
            auto* row = new QHBoxLayout;
            auto* caption = new QLabel("<i>" + ex["caption"].toString() + "</i>");
            caption->setWordWrap(true);
            row->addWidget(caption, 1);
            auto* tryIt = new QPushButton("Try it");
            tryIt->setToolTip("This example made in a folder of its own, the operation left open");
            connect(tryIt, &QPushButton::clicked, dialog, [this, dialog, title, tab, k] {
                QString error;
                if (!tryExample(title, tab, error, true, false, k)) showError(error);
                else dialog->close();
            });
            row->addWidget(tryIt, 0, Qt::AlignTop);
            v->addLayout(row);
        }
        v->addStretch();
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(content);
        return scroll;
    };
    if (tabs.isEmpty()) {
        layout->addWidget(page(QString(), -1), 1);
    } else {
        auto* pages = new QTabWidget;
        for (int i = 0; i < tabs.size(); ++i) pages->addTab(page(tabs[i].toString(), i), tabs[i].toString());
        pages->setCurrentIndex(std::clamp(current, 0, int(tabs.size()) - 1));
        layout->addWidget(pages, 1);
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    layout->addWidget(buttons);
    dialog->resize(600, 700);
    dialog->show();
}

/// The part of a picture that is not transparent (the union over several pictures of the same size), with a margin.
static QRect usefulArea(const std::vector<QImage>& images, int margin) {
    QRect area;
    for (const QImage& im : images) {
        int x0 = im.width(), y0 = im.height(), x1 = -1, y1 = -1;
        for (int y = 0; y < im.height(); ++y) {
            const QRgb* line = reinterpret_cast<const QRgb*>(im.constScanLine(y));
            for (int x = 0; x < im.width(); ++x)
                if (qAlpha(line[x]) > 8) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
        if (x1 >= 0) area = area.united(QRect(QPoint(x0, y0), QPoint(x1, y1)));
    }
    if (area.isEmpty() || images.empty()) return images.empty() ? QRect() : images.front().rect();
    return area.adjusted(-margin, -margin, margin, margin).intersected(images.front().rect());
}

void MainWindow::makeDocImages(const QString& dir) {
    QDir().mkpath(dir);
    const QJsonObject help = operationHelp();
    int made = 0, failed = 0;
    // CADEOS_DOC_ONLY="Op" or "Op/Tab", several separated by ";": only those images made again (the others kept).
    const QString only = qEnvironmentVariable("CADEOS_DOC_ONLY");
    const QJsonArray catalog = operationCatalog();  // (the panels: their fields' order, for the colors)
    const double edgeWidth = gEdgeWidth, deflection = gDefaultDeflection;
    const int pointSize = gPointSize;
    setLineStyle(15, 2.5, gIsoWidth);  // (the colored edges and the points seen)
    setDefaultPrecision(1e-5);         // (curves drawn smooth)
    // What the examples of these operations show: a result lying over its inputs (they are hidden), or the objects'
    // own looks (nothing colored).
    static const QStringList overInputs{"New shell", "New solid", "New compound", "New compsolid", "Fuse", "Cut",
                                        "Common", "Sewing", "Merge", "Duplicate"};
    static const QStringList ownLooks{"Change color", "Transparency", "Display precision", "Draft analysis", "Triangulate",
                                      "Cutting plane"};
    auto freshStudy = [this] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // (the panels closed by the last example)
        myModified = false;
        newStudy();
        resize(1400, 900);  // (a panel grown tall must not make the window, and the view, taller)
        setViewSize(myViewer, QSize(900, 560));  // (every picture the same size and shape, cropped afterwards)
        QApplication::processEvents();
        // The origin's planes and vectors out of the picture (the example only).
        for (const auto& up : myParts)
            if (isViewAid(up->kind) || up->name.startsWith("O")) setPartVisible(up.get(), false);
        updateVisibility();
    };
    auto picture = [this] { return myViewer->image(false, Viewer::ImageBackground::Transparent, false).convertToFormat(QImage::Format_ARGB32); };
    for (auto op = help.begin(); op != help.end(); ++op) {
        const QJsonObject tabs = op.value().toObject()["tabs"].toObject();
        for (auto tab = tabs.begin(); tab != tabs.end(); ++tab) {
            if (!only.isEmpty() && !only.split(';').contains(op.key()) && !only.split(';').contains(op.key() + "/" + tab.key()))
                continue;
            const QJsonArray examples = helpExamples(tab.value().toObject());
            for (int k = 0; k < examples.size(); ++k) {
                const QJsonObject ex = examples[k].toObject();
                freshStudy();
                QString error;
                // A view of its own (default: iso): "view" = front / back / left / right / top / bottom / iso.
                static const std::map<QString, V3d_TypeOfOrientation> views{
                    {"front", V3d_Xneg}, {"back", V3d_Xpos}, {"left", V3d_Ypos}, {"right", V3d_Yneg},
                    {"top", V3d_Zpos},   {"bottom", V3d_Zneg}, {"iso", V3d_XnegYnegZpos}, {"iso2", V3d_XposYnegZpos}};
                const auto view = views.find(ex["view"].toString("iso"));
                myViewer->setStandardView(view != views.end() ? view->second : V3d_XnegYnegZpos);
                // The fields' colors: this operation's panel, this tab.
                std::map<QString, QColor> colors;
                const QString lastOp = ex["steps"].toArray().last().toObject()["op"].toString();
                for (const QJsonValue& c : catalog)
                    if (c.toObject()["op"].toString() == lastOp) {
                        const QJsonArray labels = c.toObject()["tabs"].toArray();
                        int index = -1;
                        for (int i = 0; i < labels.size(); ++i)
                            if (labels[i].toString() == tab.key()) index = i;
                        colors = helpFieldColors(c.toObject(), index);
                    }
                for (const QJsonValue& plain : ex["plainInputs"].toArray()) colors.erase(plain.toString());  // (their own colors)
                const bool ownLook = ownLooks.contains(lastOp);
                if (ownLook) colors.clear();
                // The result: the example made (its last step done, not a preview), in magenta; its inputs still there in
                // their fields' colors.
                QElapsedTimer clock;
                clock.start();
                auto stage = [&](const char* what) {
                    if (qEnvironmentVariableIsSet("CADEOS_DOC_TIMING"))
                        std::fprintf(stderr, "doc timing %s / %s %d: %s %lld ms\n", qPrintable(op.key()), qPrintable(tab.key()), k + 1, what, clock.restart());
                };
                static const QStringList openAnalyses{"Draft analysis", "Interferences"};  // (their colors: while open)
                if (!tryExample(op.key(), tab.key(), error, openAnalyses.contains(lastOp), false, k)) {
                    std::fprintf(stderr, "doc image %s / %s %d: %s\n", qPrintable(op.key()), qPrintable(tab.key()), k + 1, qPrintable(error));
                    ++failed;
                    finishOperation(false);
                    continue;
                }
                stage("example made");
                colorExampleInputs(colors);
                stage("colored");
                // The inputs stay seen, unless the result lies over them ("hideInputs": a split, a trimmed fillet...).
                // ("hideInputs": true, all of them; or the fields' names: those only.)
                const QJsonValue hide = ex.contains("hideInputs") ? ex["hideInputs"] : QJsonValue(overInputs.contains(lastOp));
                if (hide.toBool() || hide.isArray()) {
                    const QJsonObject inputs = myLastExampleStep["inputs"].toObject();
                    for (auto it = inputs.begin(); it != inputs.end(); ++it) {
                        if (hide.isArray() && !hide.toArray().contains(it.key())) continue;
                        const QJsonValue field = it.value();
                        for (const QJsonValue& ref : field.isArray() ? field.toArray() : QJsonArray{field}) {
                            std::pair<TopoDS_Shape, QString> found;
                            QString ignored;
                            if (!agentRef(ref, found, ignored)) continue;
                            int index = 0;
                            Part* owner = wholePartOf(found.first);
                            if (!owner) owner = subShapeOwner(found.first, index);
                            if (owner) setPartVisible(owner, false);
                        }
                    }
                }
                std::set<qint64> results;
                for (const QJsonValue& m : myLastExampleResult["made"].toArray()) results.insert(m.toObject()["uid"].toInteger());
                for (const QJsonValue& m : myLastExampleResult["journal"].toObject()["changed"].toArray())
                    results.insert(m.toObject()["uid"].toInteger());
                for (qint64 uid : results)
                    if (Part* part = partByUid(uid)) {
                        setPartVisible(part, true);
                        if (ownLook) continue;
                        part->color = previewColor();
                        part->subColors.clear();
                        refreshGeometry(part, [] {}, false);
                    }
                hideOtherPoints();
                updateVisibility();
                myViewer->context()->ClearSelected(Standard_False);
                clearSelectionNow();
                clearOpMarks();  // (a fillet's contours and arrows)
                for (Handle(AIS_Shape)* m : {&myInputMarker, &myHighlightMarker, &mySecondaryMarker})  // (the panel's marks)
                    if (!m->IsNull()) {
                        myViewer->context()->Remove(*m, Standard_False);
                        m->Nullify();
                    }
                myViewer->view()->Redraw();
                QApplication::processEvents();
                stage("shown");
                const QImage result = picture();  // (no axes, no cube, a transparent background)
                stage("picture");
                finishOperation(false);
                // The inputs alone (every step but the last), framed the same, in their fields' colors.
                QImage inputs;
                if (ex["steps"].toArray().size() > 1) {
                    Handle(Graphic3d_Camera) camera = new Graphic3d_Camera();
                    camera->Copy(myViewer->view()->Camera());
                    freshStudy();
                    if (tryExample(op.key(), tab.key(), error, true, true, k)) {
                        colorExampleInputs(colors);
                        hideOtherPoints();
                        updateVisibility();
                        myViewer->context()->ClearSelected(Standard_False);  // (the last object made: not highlighted)
                        clearSelectionNow();
                        myViewer->view()->Camera()->Copy(camera);
                        myViewer->view()->Redraw();
                        QApplication::processEvents();
                        inputs = picture();
                    }
                    finishOperation(false);
                    stage("inputs picture");
                }
                // Both cropped the same way to what they show (with a small margin).
                std::vector<QImage> both{result};
                if (!inputs.isNull()) both.push_back(inputs);
                const QRect area = usefulArea(both, 12);
                const QString slug = exampleSlug(op.key(), tab.key(), k);
                result.copy(area).save(QDir(dir).filePath(slug + ".png"));
                if (!inputs.isNull()) inputs.copy(area).save(QDir(dir).filePath(slug + "-inputs.png"));
                else QFile::remove(QDir(dir).filePath(slug + "-inputs.png"));
                ++made;
            }
        }
    }
    // The resources: the texts and every image there (docs/docs.qrc, next to the images' folder).
    QDir images(dir);
    QString qrc = "<RCC>\n  <qresource prefix=\"/docs\">\n    <file>operations.json</file>\n";
    for (const QString& png : images.entryList({"*.png"}, QDir::Files, QDir::Name))
        qrc += "    <file>" + images.dirName() + "/" + png + "</file>\n";
    qrc += "  </qresource>\n</RCC>\n";
    QFile list(QFileInfo(images.absolutePath()).dir().filePath("docs.qrc"));
    if (list.open(QIODevice::WriteOnly | QIODevice::Truncate)) list.write(qrc.toUtf8());
    std::fprintf(stderr, "doc images: %d made, %d failed, in %s\n", made, failed, qPrintable(dir));
    setLineStyle(pointSize, edgeWidth, gIsoWidth);
    setDefaultPrecision(deflection);
    myModified = false;
}
