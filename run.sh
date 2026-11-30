#!/usr/bin/env bash
# Starts Cadeos from build/ (built first if needed, by build.sh, with its checks).
# Arguments are passed to Cadeos: a study to open, options (./run.sh --help).
#
# Usage:
#   ./run.sh [study.cdos]
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
"$SOURCE_DIR/build.sh" >/dev/null
exec "$SOURCE_DIR/build/cadeos" "$@"
