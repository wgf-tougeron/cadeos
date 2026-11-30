#!/usr/bin/env bash
# Development: configure (if needed), build ("Dev" build, fast to compile) and
# launch Cadeos in development mode.
#
# Usage:
#   ./dev.sh                 build, then launch
#   ./dev.sh --build-only    build without launching
#   ./dev.sh --clean         rebuild from scratch, then launch
#
# Development mode: the session is saved to ../dev.cdos (outside the git
# repository) on close and restored on startup.
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
BUILD_DIR="$SOURCE_DIR/build"
cd "$SOURCE_DIR"

launch=1
case "${1:-}" in
    --build-only) launch=0 ;;
    --clean) rm -rf "$BUILD_DIR" ;;
    "") ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
esac

BUILD_TYPE=Dev  # fast to compile, see CMakeLists.txt

# A build directory created at another path (project moved) cannot be reused.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] &&
   ! grep -q "^CMAKE_HOME_DIRECTORY:INTERNAL=$SOURCE_DIR\$" "$BUILD_DIR/CMakeCache.txt"; then
    echo "Build directory belongs to another location, recreating it."
    rm -rf "$BUILD_DIR"
fi

if [ ! -f "$BUILD_DIR/CMakeCache.txt" ] ||
   ! grep -q "^CMAKE_BUILD_TYPE:STRING=$BUILD_TYPE\$" "$BUILD_DIR/CMakeCache.txt"; then
    cmake -S "$SOURCE_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=$BUILD_TYPE -Wno-dev
fi
cmake --build "$BUILD_DIR" -j"$(nproc)"

if [ "$launch" = 1 ]; then
    exec "$BUILD_DIR/cadeos" --dev-study "$(dirname "$SOURCE_DIR")/dev.cdos"
fi
