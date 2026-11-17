#include "KeyboardLayout.h"

#include <QGuiApplication>
// X11 headers last: their macros (None, Bool...) clash with Qt's.
#include <X11/XKBlib.h>

namespace keyboard {

QSet<int> lettersOf(const std::vector<int>& keyCodes) {
    QSet<int> letters;
    auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11) return letters;
    Display* display = x11->display();
    XkbStateRec state;
    const int group = XkbGetState(display, XkbUseCoreKbd, &state) == Success ? state.group : 0;
    // Fresh keyboard description: Xlib's cached keymap is not updated when the
    // layout changes (setxkbmap...).
    XkbDescPtr xkb = XkbGetMap(display, XkbAllClientInfoMask, XkbUseCoreKbd);
    if (!xkb) return letters;
    for (int code : keyCodes) {
        const int groups = XkbKeyNumGroups(xkb, code);
        if (groups == 0) continue;
        const KeySym sym = XkbKeySymEntry(xkb, code, 0, group < groups ? group : 0);
        if (sym >= 'a' && sym <= 'z') letters.insert(Qt::Key_A + int(sym - 'a'));
    }
    XkbFreeKeyboard(xkb, 0, True);
    return letters;
}

}  // namespace keyboard
