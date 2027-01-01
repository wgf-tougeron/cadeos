#!/bin/bash
# Resets Cadeos's buttons (the tabs of buttons, the pinned row, the buttons' labels and their style) to the defaults
# of the Cadeos you run next, keeping every other setting (keyboard shortcuts, colors, preferences, windows...).
# Close Cadeos first. A copy of the settings is kept next to them (cadeos.ini.before-reset).
set -e
ini="${XDG_CONFIG_HOME:-$HOME/.config}/cadeos/cadeos.ini"
if [ ! -f "$ini" ]; then
    echo "No settings found ($ini): nothing to reset."
    exit 0
fi
if pgrep -x cadeos >/dev/null; then
    echo "Cadeos is running: close it first (it would write its buttons back when closing)."
    exit 1
fi
cp "$ini" "$ini.before-reset"
# The sections [toolTabs], [toolbar] and [toolbarLabels] dropped; Cadeos fills them again from its defaults.
awk '
    /^\[/ { skip = ($0 == "[toolTabs]" || $0 == "[toolbar]" || $0 == "[toolbarLabels]") }
    !skip
' "$ini.before-reset" > "$ini"
echo "Buttons reset: start Cadeos. (The settings before: $ini.before-reset)"
