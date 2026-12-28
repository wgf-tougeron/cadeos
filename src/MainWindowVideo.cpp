// Videos of the 3D view: the assembly played (its motors) from one time to another, filmed frame by frame, written by
// ffmpeg (mp4, webm, gif).
#include "MainWindow.h"
#include "NumberEdit.h"
#include "Viewer.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>

#include <cmath>

/// The assembly at each frame's time (from + k x speed / fps), the active view's image written to ffmpeg; the
/// parts back where they were after. `progress(done, total)` false: cancelled.
bool MainWindow::saveVideo(const VideoSettings& v, QString* error, const std::function<bool(int, int)>& progress) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return false;
    };
    const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return fail("ffmpeg is needed to write videos (sudo apt install ffmpeg).");
    if (v.fps <= 0 || v.speed <= 0) return fail("Frames per second and speed: above 0.");
    if (v.to < v.from) return fail("The end time comes before the start time.");
    const QString suffix = QFileInfo(v.path).suffix().toLower();
    if (suffix != "mp4" && suffix != "webm" && suffix != "gif") return fail("The video: .mp4, .webm or .gif.");
    finishOperation(false);  // (an open operation cancelled: the parts where they are)
    const int frames = 1 + int(std::lround((v.to - v.from) / v.speed * v.fps));
    // The first frame gives the size (even numbers: the encoders want them).
    QString why;
    myDragNow.clear();
    if (!solveMatesAt(v.from, &why) && !why.startsWith("No active motor")) return fail(why);
    QImage first = myViewer->image(v.width > 0 ? v.width : myViewer->width());
    if (first.isNull()) return fail("The view could not be captured.");
    const int w = first.width() & ~1, h = first.height() & ~1;
    QStringList args{"-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", QString("%1x%2").arg(w).arg(h),
                     "-r", QString::number(v.fps), "-i", "-"};
    if (suffix == "mp4") args << "-c:v" << "libx264" << "-pix_fmt" << "yuv420p" << "-crf" << "20";
    else if (suffix == "webm") args << "-c:v" << "libvpx-vp9" << "-b:v" << "0" << "-crf" << "32";
    else args << "-vf" << "split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer";
    args << v.path;
    QProcess encoder;
    encoder.start(ffmpeg, args);
    if (!encoder.waitForStarted(10000)) return fail("ffmpeg could not be started.");
    bool cancelled = false;
    for (int k = 0; k < frames; ++k) {
        if (k > 0) solveMatesAt(v.from + k * v.speed / v.fps, &why);
        const QImage im = (k == 0 ? first : myViewer->image(v.width > 0 ? v.width : myViewer->width()))
                              .convertToFormat(QImage::Format_RGB888);
        for (int y = 0; y < h; ++y) encoder.write(reinterpret_cast<const char*>(im.constScanLine(y)), qint64(w) * 3);
        encoder.waitForBytesWritten(-1);
        if (progress && !progress(k + 1, frames)) {
            cancelled = true;
            break;
        }
    }
    encoder.closeWriteChannel();
    encoder.waitForFinished(-1);
    // The parts back where they were.
    for (auto& [id, now] : myDragNow)
        for (const auto& up : myParts)
            if (up->id == id) now = up->placement;
    showDragPlacements();
    myDragNow.clear();
    if (cancelled) {
        QFile::remove(v.path);
        return fail("Cancelled.");
    }
    if (encoder.exitStatus() != QProcess::NormalExit || encoder.exitCode() != 0)
        return fail("ffmpeg: " + QString::fromUtf8(encoder.readAllStandardError()).trimmed().right(300));
    return true;
}

/// View > Save video: the times, the speed, the frames per second, the width, then the file.
void MainWindow::showVideoDialog() {
    const auto settings = openSettings();
    QDialog dialog(this);
    dialog.setWindowTitle("Save video");
    auto* form = new QFormLayout(&dialog);
    auto number = [&](const char* key, double value) {
        auto* e = new NumberEdit;
        e->setValue(settings->value(QString("video/") + key, value).toDouble());
        return e;
    };
    NumberEdit* from = number("from", 0);
    NumberEdit* to = number("to", 6);
    NumberEdit* speed = number("speed", 1);
    NumberEdit* fps = number("fps", 25);
    NumberEdit* width = number("width", 960);
    form->addRow("From (s)", from);
    form->addRow("To (s)", to);
    form->addRow("Speed (x)", speed);
    form->addRow("Frames per second", fps);
    form->addRow("Width (pixels)", width);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    VideoSettings v;
    v.from = from->value();
    v.to = to->value();
    v.speed = speed->value();
    v.fps = fps->value();
    v.width = int(std::lround(width->value()));
    for (const auto& [key, value] : std::initializer_list<std::pair<const char*, double>>{
             {"from", v.from}, {"to", v.to}, {"speed", v.speed}, {"fps", v.fps}, {"width", double(v.width)}})
        settings->setValue(QString("video/") + key, value);
    const QString dir = settings->value("video/lastDir", QDir::homePath()).toString();
    v.path = QFileDialog::getSaveFileName(this, "Save video", QDir(dir).filePath("animation.mp4"),
                                          "Videos (*.mp4 *.webm *.gif)");
    if (v.path.isEmpty()) return;
    if (QFileInfo(v.path).suffix().isEmpty()) v.path += ".mp4";
    settings->setValue("video/lastDir", QFileInfo(v.path).absolutePath());
    QProgressDialog bar("Filming...", "Cancel", 0, 100, this);
    bar.setWindowModality(Qt::WindowModal);
    bar.setMinimumDuration(300);
    QString error;
    const bool ok = saveVideo(v, &error, [&](int done, int total) {
        bar.setMaximum(total);
        bar.setValue(done);
        QApplication::processEvents();
        return !bar.wasCanceled();
    });
    if (!ok) {
        if (error != "Cancelled.") showError("Save video: " + error);
        return;
    }
    statusBar()->showMessage("Saved " + v.path, 8000);
}
