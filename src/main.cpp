#include "MainWindow.h"

#include <QApplication>
#include <QLocale>
#include <clocale>

int main(int argc, char** argv) {
    // The OpenCascade view renders into a native X11 window.
    qputenv("QT_QPA_PLATFORM", "xcb");
    QApplication app(argc, argv);
    QApplication::setApplicationName("Mini CAD");

    // No localization: always US number format ("." as decimal separator),
    // whatever the system language.
    // - Qt widgets (spin boxes...) use the "C" locale.
    // - The C runtime too: QApplication sets it from the environment, and
    //   OpenCascade relies on it when reading/writing numbers in files.
    QLocale::setDefault(QLocale::c());
    std::setlocale(LC_NUMERIC, "C");

    MainWindow w;
    w.show();
    return app.exec();
}
