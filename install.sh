#!/usr/bin/env bash
# Installs Cadeos on Ubuntu (24.04 or later) and Linux Mint (22 or later):
#   1. the build dependencies (apt; asks for your password),
#   2. a Release build of this source tree,
#   3. the application for the current user: ~/.local/bin/cadeos, its icon and
#      a menu entry.
#
# Usage:
#   ./install.sh               everything
#   ./install.sh --no-deps     skip the dependencies (already installed)
#   ./install.sh --prefix DIR  install into DIR/bin instead of ~/.local/bin
#   ./install.sh --uninstall   remove the installed application (not the dependencies)
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
BUILD_DIR="$SOURCE_DIR/build-release"
PREFIX="$HOME/.local"
ICONS="$HOME/.local/share/icons/hicolor"
ENTRY="$HOME/.local/share/applications/cadeos.desktop"
deps=1
uninstall=0

while [ $# -gt 0 ]; do
    case "$1" in
        --no-deps) deps=0 ;;
        --prefix) PREFIX="$(readlink -m "${2:?--prefix needs a directory}")"; shift ;;
        --uninstall) uninstall=1 ;;
        -h|--help) sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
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

# --- 1. Dependencies ------------------------------------------------------------
if [ "$deps" = 1 ]; then
    # Ubuntu 24.04 (noble) or later, or a distribution based on it (Linux Mint 22...):
    # OpenCascade 7.6 and Qt 6 are needed.
    . /etc/os-release
    base="${UBUNTU_CODENAME:-${VERSION_CODENAME:-}}"
    case " ${ID:-} ${ID_LIKE:-} " in
        *" ubuntu "*) ;;
        *) echo "This script is for Ubuntu and Linux Mint (found: ${PRETTY_NAME:-unknown})." >&2
           echo "Install the dependencies yourself, then run: $0 --no-deps" >&2
           exit 1 ;;
    esac
    case "$base" in
        bionic|focal|jammy)
            echo "Cadeos needs Ubuntu 24.04 or later (Linux Mint 22 or later); found ${PRETTY_NAME:-$base}." >&2
            exit 1 ;;
    esac
    packages=(
        build-essential cmake
        qt6-base-dev libqt6sql6-sqlite libgl-dev libx11-dev fonts-ubuntu
        libocct-foundation-dev libocct-modeling-data-dev libocct-modeling-algorithms-dev
        libocct-ocaf-dev libocct-visualization-dev libocct-data-exchange-dev
    )
    echo "Installing the build dependencies (sudo apt-get install)..."
    sudo apt-get update
    sudo apt-get install -y "${packages[@]}"
fi

# --- 2. Build ---------------------------------------------------------------------
cmake -S "$SOURCE_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -Wno-dev
cmake --build "$BUILD_DIR" -j"$(nproc)"

# --- 3. Installation for the current user ----------------------------------------------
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

echo
echo "Cadeos is installed: $PREFIX/bin/cadeos (and in the applications menu)."
case ":$PATH:" in
    *":$PREFIX/bin:"*) ;;
    *) echo "Note: $PREFIX/bin is not in your PATH; start it from the menu or with $PREFIX/bin/cadeos." ;;
esac
