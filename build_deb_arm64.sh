#!/usr/bin/env bash
# Paquet arm64. Construire d'abord :
#   cmake --preset linux-arm64-release && cmake --build --preset linux-arm64-release
# Usage : ./build_deb_arm64.sh [version]
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec "$ROOT_DIR/build_deb.sh" "${1:-2.0.0}" "$ROOT_DIR/build/linux-arm64-release"
