#!/usr/bin/env bash
# Builds Cadeos (Release) in build/, next to this script. Installs nothing: run it
# with ./run.sh (or build/cadeos); ./install.sh can install it for the current user.
# No administrator rights needed; the dependencies must be installed first
# (sudo ./install-deps.sh, by an administrator).
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
BUILD_DIR="$SOURCE_DIR/build"

# --- Dependencies (Debian-based systems: checked with dpkg) -------------------------
if command -v dpkg-query >/dev/null; then
    missing=()
    while read -r pkg; do
        status="$(dpkg-query -W -f='${Status}' "$pkg" 2>/dev/null || true)"
        [ "$status" = "install ok installed" ] || missing+=("$pkg")
    done < <(grep -v '^\s*\(#\|$\)' "$SOURCE_DIR/dependencies.txt")
    if [ ${#missing[@]} -gt 0 ]; then
        echo "Missing packages: ${missing[*]}" >&2
        echo "An administrator must install them first:" >&2
        echo "    sudo $SOURCE_DIR/install-deps.sh" >&2
        exit 1
    fi
fi

# --- Write permissions ----------------------------------------------------------------
# build/ is created next to this script: the folder (or an existing build/, made
# for instance by an earlier run with sudo) must be writable by you.
not_writable=""
if [ -d "$BUILD_DIR" ]; then
    not_writable="$(find "$BUILD_DIR" ! -writable -print -quit 2>/dev/null || true)"
    [ -w "$BUILD_DIR" ] || not_writable="$BUILD_DIR"
elif [ ! -w "$SOURCE_DIR" ]; then
    not_writable="$SOURCE_DIR"
fi
if [ -n "$not_writable" ]; then
    echo "Cannot build: $not_writable is not writable by $(id -un)." >&2
    echo "Either give the sources to yourself:" >&2
    echo "    sudo chown -R $(id -un) $SOURCE_DIR" >&2
    echo "or copy them into a folder of yours and build there." >&2
    exit 1
fi

# --- Build -------------------------------------------------------------------------------
# A build/ made at another path (the sources moved) cannot be reused.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] &&
   ! grep -q "^CMAKE_HOME_DIRECTORY:INTERNAL=$SOURCE_DIR\$" "$BUILD_DIR/CMakeCache.txt"; then
    rm -rf "$BUILD_DIR"
fi
if [ ! -f "$BUILD_DIR/CMakeCache.txt" ] ||
   ! grep -q "^CMAKE_BUILD_TYPE:STRING=Release\$" "$BUILD_DIR/CMakeCache.txt"; then
    cmake -S "$SOURCE_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -Wno-dev
fi
cmake --build "$BUILD_DIR" -j"$(nproc)"
echo
echo "Cadeos is built: $BUILD_DIR/cadeos (start it with ./run.sh)."
