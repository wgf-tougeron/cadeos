#!/usr/bin/env python3
"""Send real X11 key events (XTEST) to a display, for testing keyboard handling.

Usage: sendkeys.py DISPLAY ACTION [ACTION...]
  ACTION is an X keysym name (f, KP_1, KP_End, Num_Lock...), prefixed with "C-" for Ctrl, "A-" for Alt, "S-" for Shift,
  or move:X,Y (pointer to absolute screen coordinates), click:N (mouse button N),
  bdown:N / bup:N (hold / release mouse button N, e.g. a right drag: bdown:3 move:... bup:3),
  down:KEY / up:KEY (hold / release a key, e.g. down:Control_L), sleep:SECONDS.
  A KEY can also be a physical key code: #25 (the key labelled W on QWERTY).

Run Cadeos on a nested X server so that keys never reach the user's windows:
  Xephyr :99 -screen 1400x900 -ac &
  DISPLAY=:99 XDG_CONFIG_HOME=/tmp/xdg ./build/cadeos &
  python3 tools/sendkeys.py :99 Num_Lock KP_1 C-KP_7
Without a window manager the Cadeos window must be activated (activateWindow())
for Qt shortcuts to fire.
"""
import sys
import time

from Xlib import X, XK, display
from Xlib.ext import xtest


def main():
    d = display.Display(sys.argv[1])
    ctrl_code = d.keysym_to_keycode(XK.XK_Control_L)
    for name in sys.argv[2:]:
        if name.startswith("move:"):
            x, y = (int(v) for v in name[5:].split(","))
            xtest.fake_input(d, X.MotionNotify, x=x, y=y)
            d.sync()
            time.sleep(0.15)
            continue
        if name.startswith("click:"):
            button = int(name[6:])
            xtest.fake_input(d, X.ButtonPress, button)
            xtest.fake_input(d, X.ButtonRelease, button)
            d.sync()
            time.sleep(0.4)
            continue
        if name.startswith("bdown:") or name.startswith("bup:"):
            button = int(name.split(":", 1)[1])
            event = X.ButtonPress if name.startswith("bdown:") else X.ButtonRelease
            xtest.fake_input(d, event, button)
            d.sync()
            time.sleep(0.2)
            continue
        if name.startswith("down:") or name.startswith("up:"):
            press = name.startswith("down:")
            key = name.split(":", 1)[1]
            code = int(key[1:]) if key.startswith("#") else d.keysym_to_keycode(XK.string_to_keysym(key))
            xtest.fake_input(d, X.KeyPress if press else X.KeyRelease, code)
            d.sync()
            time.sleep(0.3)
            continue
        if name.startswith("sleep:"):
            time.sleep(float(name[6:]))
            continue
        # Modifiers: C- (Ctrl), A- (Alt), S- (Shift), combinable (C-S-x).
        mods = []
        while len(name) > 2 and name[1] == "-" and name[0] in "CAS":
            mods.append({"C": ctrl_code,
                         "A": d.keysym_to_keycode(XK.string_to_keysym("Alt_L")),
                         "S": d.keysym_to_keycode(XK.string_to_keysym("Shift_L"))}[name[0]])
            name = name[2:]
        code = int(name[1:]) if name.startswith("#") else d.keysym_to_keycode(XK.string_to_keysym(name))
        for m in mods:
            xtest.fake_input(d, X.KeyPress, m)
        xtest.fake_input(d, X.KeyPress, code)
        xtest.fake_input(d, X.KeyRelease, code)
        for m in reversed(mods):
            xtest.fake_input(d, X.KeyRelease, m)
        d.sync()
        time.sleep(0.4)


if __name__ == "__main__":
    main()
