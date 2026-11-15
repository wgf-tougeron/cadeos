#!/usr/bin/env python3
"""Send real X11 key events (XTEST) to a display, for testing keyboard handling.

Usage: sendkeys.py DISPLAY KEY [KEY...]
  KEY is an X keysym name (f, KP_1, KP_End, Num_Lock...); prefix with "C-" for Ctrl.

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
        ctrl = name.startswith("C-")
        keysym = XK.string_to_keysym(name[2:] if ctrl else name)
        code = d.keysym_to_keycode(keysym)
        if ctrl:
            xtest.fake_input(d, X.KeyPress, ctrl_code)
        xtest.fake_input(d, X.KeyPress, code)
        xtest.fake_input(d, X.KeyRelease, code)
        if ctrl:
            xtest.fake_input(d, X.KeyRelease, ctrl_code)
        d.sync()
        time.sleep(0.4)


if __name__ == "__main__":
    main()
