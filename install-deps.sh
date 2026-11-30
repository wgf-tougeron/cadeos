#!/usr/bin/env bash
# Installs the packages needed to build Cadeos (dependencies.txt) on Ubuntu 24.04
# or later and Linux Mint 22 or later. The only script that needs administrator
# rights: run it with sudo (or as an administrator), then build with ./build.sh.
set -euo pipefail

SOURCE_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"

if [ "$(id -u)" -ne 0 ]; then
    echo "install-deps.sh installs system packages: run it as an administrator:" >&2
    echo "    sudo $0" >&2
    exit 1
fi

. /etc/os-release
base="${UBUNTU_CODENAME:-${VERSION_CODENAME:-}}"
case " ${ID:-} ${ID_LIKE:-} " in
    *" ubuntu "*) ;;
    *) echo "This script is for Ubuntu and Linux Mint (found: ${PRETTY_NAME:-unknown})." >&2
       echo "Install the equivalent of the packages listed in dependencies.txt yourself." >&2
       exit 1 ;;
esac
case "$base" in
    bionic|focal|jammy)
        echo "Cadeos needs Ubuntu 24.04 or later (Linux Mint 22 or later): OpenCascade 7.6 and Qt 6;" >&2
        echo "found ${PRETTY_NAME:-$base}." >&2
        exit 1 ;;
esac

mapfile -t packages < <(grep -v '^\s*\(#\|$\)' "$SOURCE_DIR/dependencies.txt")
apt-get update
apt-get install -y "${packages[@]}"
echo
echo "Dependencies installed. Cadeos can now be built (without administrator rights): ./build.sh"
