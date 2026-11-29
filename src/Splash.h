// The splash screen: abstract waves (blues and greens), the application's cube,
// "Cadeos" and the version.
#pragma once

#include <QPixmap>

namespace splash {
/// The picture (800 x 500 logical pixels, sharp at this device pixel ratio).
QPixmap pixmap(const QString& version, double devicePixelRatio = 1.0);
}  // namespace splash
