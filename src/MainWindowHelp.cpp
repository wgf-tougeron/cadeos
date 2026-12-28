// The operations' help: "?" in the panel (what for, the fields, an example in an image, Try it), and the doc images.

#include "MainWindow.h"
#include "OpPanel.h"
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
QString MainWindow::demoPartFile(const QString& name) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/demo-parts";
    QDir().mkpath(dir);
    const QString path = dir + "/" + name + ".cdos";
    QFile bundled(":/docs/demos/" + name + ".cdos"), copy(path);
    const QByteArray bytes = bundled.open(QIODevice::ReadOnly) ? bundled.readAll() : QByteArray();
    if (bytes.isEmpty()) return {};
    if (copy.open(QIODevice::ReadOnly) && copy.readAll() == bytes) return path;
    copy.close();
    if (!copy.open(QIODevice::WriteOnly | QIODevice::Truncate) || copy.write(bytes) != bytes.size()) return {};
    return path;
}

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

bool MainWindow::tryExample(const QString& title, const QString& tab, QString& error, bool open, bool withoutLast) {
    const QJsonObject entry = operationHelp()[title].toObject()["tabs"].toObject()[tab].toObject();
    const QJsonArray steps = entry["example"].toArray();
    if (steps.isEmpty()) {
        error = "No example for " + title + (tab.isEmpty() ? QString() : ", " + tab) + " yet.";
        return false;
    }
    finishOperation(false);
    // A folder of its own: Examples/<title> (a second one: "<title> 2"...).
    QString name = title + (tab.isEmpty() ? QString() : " - " + tab);
    QString path = "Examples/" + name;
    QString why;
    for (int n = 2; agentFolder(path, false, why); ++n) path = QString("Examples/%1 %2").arg(name).arg(n);
    beginUndoGroup();
    pauseViews();  // (each step would redraw the views: drawn once, at the end)
    std::vector<qint64> made;
    bool ok = true;
    const int count = withoutLast ? int(steps.size()) - 1 : int(steps.size());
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
    }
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

void MainWindow::showOperationHelp(int current) {
    if (!myOpPanel) return;
    const QString title = myOpTitle;
    const QJsonObject described = myOpPanel->describe();
    const QJsonArray tabs = described["tabs"].toArray();
    const QJsonObject help = operationHelp()[title].toObject();
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Help: " + title);
    dialog->resize(560, 640);
    auto* layout = new QVBoxLayout(dialog);
    if (const QString about = help["about"].toString(); !about.isEmpty()) {
        auto* label = new QLabel(about);
        label->setWordWrap(true);
        label->setTextFormat(Qt::RichText);
        layout->addWidget(label);
    }
    // One page per tab (one without tabs): what it is for, its fields and values, the example's image, Try it.
    // A field's / value's description: its tab's, else the operation's, else the common one ("_common").
    const QJsonObject common = operationHelp()["_common"].toObject();
    auto describedAs = [&](const QJsonObject& entry, const char* kind, const QString& name) {
        for (const QJsonObject& from : {entry, help, common})
            if (const QString text = from[kind].toObject()[name].toString(); !text.isEmpty()) return text;
        return QString();
    };
    auto page = [&](const QString& tab, int index) {
        const QJsonObject entry = help["tabs"].toObject()[tab].toObject();
        auto* content = new QWidget;
        auto* v = new QVBoxLayout(content);
        QString html;
        const QString text = entry["text"].toString();
        html += text.isEmpty() ? QString("<p><i>No description yet.</i></p>") : "<p>" + text + "</p>";
        QString rows;
        for (const QJsonValue& f : described["fields"].toArray()) {
            const QJsonObject o = f.toObject();
            if (o["tab"].toInt() != -1 && o["tab"].toInt() != index) continue;
            const QString more = describedAs(entry, "fields", o["name"].toString());
            rows += QString("<tr><td><b>%1</b></td><td>%2%3</td></tr>").arg(o["label"].toString().toHtmlEscaped(),
                     o["hint"].toString().toHtmlEscaped(), more.isEmpty() ? QString() : "<br>" + more);
        }
        for (const QJsonValue& f : described["values"].toArray()) {
            const QJsonObject o = f.toObject();
            if (o["tab"].toInt() != -1 && o["tab"].toInt() != index) continue;
            const QString more = describedAs(entry, "values", o["name"].toString());
            if (more.isEmpty() && o["tab"].toInt() == -1) continue;  // (the common options: only when explained)
            rows += QString("<tr><td><b>%1</b></td><td>%2</td></tr>").arg(o["label"].toString().toHtmlEscaped(), more);
        }
        if (!rows.isEmpty()) html += "<table cellspacing=4>" + rows + "</table>";
        auto* label = new QLabel(html);
        label->setWordWrap(true);
        label->setTextFormat(Qt::RichText);
        v->addWidget(label);
        QPixmap inputs(":/docs/images/" + helpSlug(title, tab) + "-inputs.png");
        if (!inputs.isNull()) {  // the inputs alone first (the result may hide them), "Before:" above them
            auto* c = new QLabel("<i>Before:</i>");
            c->setAlignment(Qt::AlignCenter);
            v->addWidget(c);
            auto* picture = new QLabel;
            picture->setPixmap(inputs.scaledToWidth(std::min(inputs.width(), 520), Qt::SmoothTransformation));
            picture->setAlignment(Qt::AlignCenter);
            v->addWidget(picture);
        }
        QPixmap image(":/docs/images/" + helpSlug(title, tab) + ".png");
        if (!image.isNull()) {
            if (!inputs.isNull()) {
                auto* c = new QLabel("<i>After:</i>");
                c->setAlignment(Qt::AlignCenter);
                v->addWidget(c);
            }
            auto* picture = new QLabel;
            picture->setPixmap(image.scaledToWidth(std::min(image.width(), 520), Qt::SmoothTransformation));
            picture->setAlignment(Qt::AlignCenter);
            v->addWidget(picture);
            if (const QString caption = entry["caption"].toString(); !caption.isEmpty()) {
                auto* c = new QLabel("<i>" + caption + "</i>");
                c->setWordWrap(true);
                c->setAlignment(Qt::AlignCenter);
                v->addWidget(c);
            }
        }
        if (!entry["example"].toArray().isEmpty()) {
            auto* row = new QHBoxLayout;
            row->addStretch();
            auto* tryIt = new QPushButton("Try it");
            tryIt->setToolTip("Make this example in a folder of its own, the operation left open: then OK");
            connect(tryIt, &QPushButton::clicked, dialog, [this, dialog, title, tab] {
                QString error;
                if (!tryExample(title, tab, error)) showError(error);
                else dialog->close();
            });
            row->addWidget(tryIt);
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
    dialog->show();
}

void MainWindow::makeDocImages(const QString& dir) {
    QDir().mkpath(dir);
    const QJsonObject help = operationHelp();
    int made = 0, failed = 0;
    // CADEOS_DOC_ONLY="Op" or "Op/Tab": only those images made again (the others kept).
    const QString only = qEnvironmentVariable("CADEOS_DOC_ONLY");
    for (auto op = help.begin(); op != help.end(); ++op) {
        const QJsonObject tabs = op.value().toObject()["tabs"].toObject();
        for (auto tab = tabs.begin(); tab != tabs.end(); ++tab) {
            if (tab.value().toObject()["example"].toArray().isEmpty()) continue;
            if (!only.isEmpty() && only != op.key() && only != op.key() + "/" + tab.key()) continue;
            myModified = false;
            newStudy();
            setViewSize(myViewer, QSize(900, 560));  // (every image the same size and shape)
            QApplication::processEvents();
            // The origin's planes and vectors out of the picture (the example only).
            for (const auto& up : myParts)
                if (isViewAid(up->kind) || up->name.startsWith("O")) setPartVisible(up.get(), false);
            updateVisibility();
            QString error;
            myViewer->setStandardView(V3d_XnegYnegZpos);
            if (!tryExample(op.key(), tab.key(), error)) {
                std::fprintf(stderr, "doc image %s / %s: %s\n", qPrintable(op.key()), qPrintable(tab.key()), qPrintable(error));
                ++failed;
                finishOperation(false);
                continue;
            }
            QApplication::processEvents();
            // The result alone: the inputs' highlight off, the objects changed in place hidden (the preview is them).
            myViewer->context()->ClearSelected(Standard_False);
            for (const auto& [part, ignored] : myInPlace) setPartVisible(part, false);
            if (!myInPlace.empty()) updateVisibility();
            myViewer->view()->Redraw();
            QApplication::processEvents();
            // No axes, no orientation cube, a transparent background (the user's choice for the doc).
            const QString slug = helpSlug(op.key(), tab.key());
            myViewer->image(false, Viewer::ImageBackground::Transparent, false).save(QDir(dir).filePath(slug + ".png"));
            ++made;
            finishOperation(false);
            // The inputs alone (every step but the last), framed the same: seen before the result hides them.
            if (tab.value().toObject()["example"].toArray().size() > 1) {
                Handle(Graphic3d_Camera) camera = new Graphic3d_Camera();
                camera->Copy(myViewer->view()->Camera());
                myModified = false;
                newStudy();
                setViewSize(myViewer, QSize(900, 560));
                QApplication::processEvents();
                for (const auto& up : myParts)
                    if (isViewAid(up->kind) || up->name.startsWith("O")) setPartVisible(up.get(), false);
                updateVisibility();
                if (tryExample(op.key(), tab.key(), error, true, true)) {
                    myViewer->view()->Camera()->Copy(camera);
                    myViewer->view()->Redraw();
                    QApplication::processEvents();
                    myViewer->image(false, Viewer::ImageBackground::Transparent, false).save(QDir(dir).filePath(slug + "-inputs.png"));
                }
                finishOperation(false);
            }
            continue;
            finishOperation(false);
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
    myModified = false;
}
