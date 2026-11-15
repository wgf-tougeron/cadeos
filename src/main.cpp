#include "MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QLocale>
#include <clocale>

int main(int argc, char** argv) {
    // The OpenCascade view renders into a native X11 window.
    qputenv("QT_QPA_PLATFORM", "xcb");
    QApplication app(argc, argv);
    QApplication::setApplicationName("Cadeos");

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
    parser.process(app);

    MainWindow w(parser.value(devStudy));
    w.show();
    return app.exec();
}
