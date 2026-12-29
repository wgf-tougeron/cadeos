#include "CadeosVersion.h"
#include "Cli.h"
#include "Icons.h"
#include "MainWindow.h"
#include "Splash.h"

#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QSplashScreen>
#include <QTimer>
#include <QCommandLineParser>
#include <QLocale>
#include <clocale>
#include <QProxyStyle>
#include <QStyleFactory>
#include <memory>

namespace {
/// Every message's text can be selected and copied (an error to quote, to pass on).
class SelectableMessages : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* answer) const override {
        if (hint == SH_MessageBox_TextInteractionFlags) return Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse;
        return QProxyStyle::styleHint(hint, option, widget, answer);
    }
};
}  // namespace

int main(int argc, char** argv) {
    // Help and the agents' commands: no window (no screen needed).
    if (int exitCode = 0; runCommandLine(argc, argv, exitCode)) return exitCode;
    // The OpenCascade view renders into a native X11 window.
    qputenv("QT_QPA_PLATFORM", "xcb");
    QApplication app(argc, argv);
    QApplication::setStyle(new SelectableMessages(QStyleFactory::create(QApplication::style()->name())));
    // Built-in fonts (labels): the same on every machine.
    for (const QString& file : QDir(":/fonts").entryList({"*.ttf"}))
        QFontDatabase::addApplicationFont(":/fonts/" + file);
    QApplication::setApplicationName("Cadeos");
    QApplication::setApplicationVersion(CADEOS_VERSION);
    QApplication::setDesktopFileName("cadeos");  // the desktop entry (icon in the launcher, the task bar)

    // No localization: always US number format ("." as decimal separator),
    // whatever the system language.
    // - Qt widgets (spin boxes...) use the "C" locale.
    // - The C runtime too: QApplication sets it from the environment, and
    //   OpenCascade relies on it when reading/writing numbers in files.
    QLocale::setDefault(QLocale::c());
    std::setlocale(LC_NUMERIC, "C");

    QCommandLineParser parser;
    parser.setApplicationDescription("Cadeos - B-Rep CAD application");
    parser.addHelpOption();
    QCommandLineOption devStudy(
        "dev-study",
        "Development mode: save the session to <file> on close and restore it on startup.",
        "file");
    parser.addOption(devStudy);
    QCommandLineOption writeIcons("write-icons",
                                  "Write the application icon as PNG files into <dir>/<size>x<size>/apps/cadeos.png "
                                  "(a hicolor icon theme tree) and quit.",
                                  "dir");
    parser.addOption(writeIcons);
    QCommandLineOption noSplash("no-splash", "Start without the splash screen.");
    parser.addOption(noSplash);
    QCommandLineOption agentPort("agent-port",
                                 "Let AI agents connect (MCP server on 127.0.0.1:<port>), for this run.", "port");
    parser.addOption(agentPort);
    QCommandLineOption docImages("make-doc-images",
                                 "Development: every example of the operations' help made, its view saved into "
                                 "<dir> (docs/images), the resource list written next to it; then quits.", "dir");
    parser.addOption(docImages);
    QCommandLineOption libraryBuild("library-build",
                                    "Internal: an entry of the library (a copy) made again with --set name=value, its "
                                    "object written to --out; no window.", "entry");
    parser.addOption(libraryBuild);
    QCommandLineOption librarySet("set", "Internal (--library-build): a parameter's value.", "name=value");
    parser.addOption(librarySet);
    QCommandLineOption libraryOut("out", "Internal (--library-build): where the object is written.", "file");
    parser.addOption(libraryOut);
    QCommandLineOption libraryWorker("library-worker", "Internal: library entries made as asked on the standard input.");
    parser.addOption(libraryWorker);
    parser.addVersionOption();
    parser.addPositionalArgument("study", "A study to open (*.cdos).", "[study]");
    parser.process(app);

    QApplication::setWindowIcon(icons::application());
    if (parser.isSet(writeIcons)) {
        const QDir root(parser.value(writeIcons));
        for (int size : {16, 22, 24, 32, 48, 64, 128, 256, 512}) {
            const QString dir = root.filePath(QString("%1x%1/apps").arg(size));
            QDir().mkpath(dir);
            icons::application().pixmap(size, size).save(dir + "/cadeos.png");
        }
        return 0;
    }

    if (parser.isSet(libraryWorker)) {  // (another Cadeos asks for entries: no window shown, kept open)
        MainWindow w{QString()};
        return w.libraryWorker();
    }
    if (parser.isSet(libraryBuild)) {  // (another Cadeos asked for it: no window shown)
        MainWindow w{QString()};
        return w.buildLibraryEntry(parser.value(libraryBuild), parser.values(librarySet), parser.value(libraryOut));
    }
    // The splash screen while the window is built, shown for at least 1.5 s.
    std::unique_ptr<QSplashScreen> splashScreen;
    if (!parser.isSet(noSplash)) {
        splashScreen = std::make_unique<QSplashScreen>(splash::pixmap(CADEOS_VERSION, app.devicePixelRatio()));
        splashScreen->show();
        app.processEvents();
    }
    MainWindow w(parser.value(devStudy));
    w.show();
    if (parser.isSet(agentPort)) w.startAgentServer(parser.value(agentPort).toInt());
    // The objects drawn once the window is there (after the splash screen: drawing
    // blocks the event loop).
    QTimer::singleShot(splashScreen ? 1600 : 0, &w, [&w] { w.drawDeferred(); });
    if (parser.isSet(docImages)) {
        const QString dir = parser.value(docImages);
        QTimer::singleShot(500, &w, [&w, dir] {
            w.makeDocImages(dir);
            QApplication::quit();
        });
    }
    // A study given on the command line: opened once the window is shown.
    if (!parser.positionalArguments().isEmpty()) {
        const QString study = parser.positionalArguments().first();
        QTimer::singleShot(0, &w, [&w, study] { w.openStudyFile(study); });
    }
    if (splashScreen) QTimer::singleShot(1500, splashScreen.get(), [&] { splashScreen->finish(&w); });
    return app.exec();
}
