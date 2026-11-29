#!/usr/bin/env bash
# Installs a desktop entry for Cadeos (application launcher, task bar icon)
# for the current user: the icon in ~/.local/share/icons/hicolor and
# ~/.local/share/applications/cadeos.desktop, launching ./run.sh (development
# mode). No sudo needed. To remove: tools/install_desktop.sh --remove
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
ICONS="$HOME/.local/share/icons/hicolor"
ENTRY="$HOME/.local/share/applications/cadeos.desktop"

if [ "${1:-}" = "--remove" ]; then
    rm -f "$ENTRY"
    find "$ICONS" -path "*/apps/cadeos.png" -delete 2>/dev/null || true
    echo "Cadeos desktop entry removed."
    exit 0
fi

"$SOURCE_DIR/run.sh" --build-only >/dev/null
"$SOURCE_DIR/build/cadeos" --write-icons "$ICONS"
mkdir -p "$(dirname "$ENTRY")"
cat > "$ENTRY" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Cadeos
Comment=B-Rep CAD application
Exec=$SOURCE_DIR/run.sh
Path=$SOURCE_DIR
Icon=cadeos
Terminal=false
Categories=Graphics;Engineering;3DGraphics;
StartupWMClass=Cadeos
DESKTOP
gtk-update-icon-cache -q -t "$ICONS" 2>/dev/null || true
update-desktop-database -q "$(dirname "$ENTRY")" 2>/dev/null || true
echo "Cadeos desktop entry installed: $ENTRY"
