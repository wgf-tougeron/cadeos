#!/usr/bin/env bash
# Optional: installs the Cadeos built by build.sh for the current user, with its
# icon and an entry in the applications menu. Builds nothing: run ./build.sh first.
#
# Usage:
#   ./install.sh               into ~/.local (bin/cadeos, the icon, the menu entry)
#   ./install.sh --prefix DIR  the program into DIR/bin instead
#   ./install.sh --uninstall   remove what was installed
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
BUILD_DIR="$SOURCE_DIR/build"
PREFIX="$HOME/.local"
ICONS="$HOME/.local/share/icons/hicolor"
ENTRY="$HOME/.local/share/applications/cadeos.desktop"
uninstall=0

while [ $# -gt 0 ]; do
    case "$1" in
        --prefix) PREFIX="$(readlink -m "${2:?--prefix needs a directory}")"; shift ;;
        --uninstall) uninstall=1 ;;
        -h|--help) sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "Unknown option: $1 (see --help)" >&2; exit 1 ;;
    esac
    shift
done

if [ "$uninstall" = 1 ]; then
    rm -f "$PREFIX/bin/cadeos" "$ENTRY"
    find "$ICONS" -path "*/apps/cadeos.png" -delete 2>/dev/null || true
    update-desktop-database -q "$(dirname "$ENTRY")" 2>/dev/null || true
    echo "Cadeos removed."
    exit 0
fi

if [ ! -x "$BUILD_DIR/cadeos" ]; then
    echo "Cadeos is not built yet: run ./build.sh first." >&2
    exit 1
fi

cmake --install "$BUILD_DIR" --prefix "$PREFIX"
"$PREFIX/bin/cadeos" --write-icons "$ICONS"
mkdir -p "$(dirname "$ENTRY")"
cat > "$ENTRY" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Cadeos
Comment=B-Rep CAD application
Exec=$PREFIX/bin/cadeos
Icon=cadeos
Terminal=false
Categories=Graphics;Engineering;3DGraphics;
StartupWMClass=Cadeos
DESKTOP
gtk-update-icon-cache -q -t "$ICONS" 2>/dev/null || true
update-desktop-database -q "$(dirname "$ENTRY")" 2>/dev/null || true
echo "Cadeos is installed: $PREFIX/bin/cadeos (and in the applications menu)."
case ":$PATH:" in
    *":$PREFIX/bin:"*) ;;
    *) echo "Note: $PREFIX/bin is not in your PATH; start it from the menu or with $PREFIX/bin/cadeos." ;;
esac
