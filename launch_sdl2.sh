#!/bin/bash

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "Launching SDL2 interface from repository build..."
echo "Command: bash $SCRIPT_DIR/lanceur.sh --interface sdl2 --debug-fps $*"
echo ""

exec bash "$SCRIPT_DIR/lanceur.sh" --interface sdl2 --debug-fps "$@"
