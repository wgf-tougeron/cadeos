#!/usr/bin/env bash
# Launches Cadeos normally (no development session): builds it first if needed
# (Release build in build-release/, like install.sh), then starts it. Other
# arguments are passed to Cadeos (a study to open, options: ./run.sh --help).
#
# Usage:
#   ./run.sh [study.cdos]    build if needed, then launch (and open that study)
#   ./run.sh --build-only    build without launching
#
# Development mode (session restored from ../dev.cdos): ./dev.sh
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
BUILD_DIR="$SOURCE_DIR/build-release"

launch=1
if [ "${1:-}" = "--build-only" ]; then
    launch=0
    shift
fi

# A build directory created at another path (project moved) cannot be reused.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] &&
   ! grep -q "^CMAKE_HOME_DIRECTORY:INTERNAL=$SOURCE_DIR\$" "$BUILD_DIR/CMakeCache.txt"; then
    rm -rf "$BUILD_DIR"
fi
if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
    cmake -S "$SOURCE_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -Wno-dev
fi
cmake --build "$BUILD_DIR" -j"$(nproc)"

if [ "$launch" = 1 ]; then
    exec "$BUILD_DIR/cadeos" "$@"
fi
