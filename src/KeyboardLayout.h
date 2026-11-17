// Keyboard layout queries (X11): which letters physical keys type.
#pragma once

#include <QSet>
#include <vector>

namespace keyboard {

/// Qt::Key values of the letters typed (without modifier, in the current
/// layout) by the given physical keys (X11 key codes). Non-letters are left out.
QSet<int> lettersOf(const std::vector<int>& keyCodes);

}  // namespace keyboard
