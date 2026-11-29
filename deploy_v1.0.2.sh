#!/bin/bash
set -euo pipefail

# Configuration
TARGET_HOST="${1:-192.168.1.92}"
TARGET_USER="${2:-cdplayer}"
DEB_FILE="interface-lcd_1.0.2_arm64.deb"
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEB_PATH="$PROJECT_ROOT/$DEB_FILE"

if [ ! -f "$DEB_PATH" ]; then
    echo "Error: Debian package not found: $DEB_PATH"
    exit 1
fi

echo "Deploying to $TARGET_HOST as $TARGET_USER..."
echo ""

# Transfer package
echo "[1/3] Transferring package..."
scp -v "$DEB_PATH" "${TARGET_USER}@${TARGET_HOST}:/tmp/$DEB_FILE"

# Install package
echo "[2/3] Installing package on target..."
ssh "${TARGET_USER}@${TARGET_HOST}" "sudo dpkg -i /tmp/$DEB_FILE && rm /tmp/$DEB_FILE"

# Verify installation
echo "[3/3] Verifying installation..."
ssh "${TARGET_USER}@${TARGET_HOST}" "dpkg -l | grep interface-lcd && ls -lh /usr/local/bin/cdplayer /usr/local/lib/interface_lcd/plugins/player_champagne.so"

echo ""
echo "Deployment completed successfully!"
echo ""
echo "Launch options:"
echo "  Default (framebuffer):  cdplayer"
echo "  SDL2 mode:              cdplayer --interface sdl2"
echo "  SDL2 fullscreen:        cdplayer --interface sdl2 --fullscreen"
echo "  SDL2 with FPS debug:    cdplayer --interface sdl2 --debug-fps"
echo ""
echo "Or use the launcher script:"
echo "  Default (framebuffer):  ./lanceur.sh"
echo "  SDL2 mode:              ./lanceur.sh --interface sdl2"
echo "  SDL2 fullscreen:        ./lanceur.sh --interface sdl2 --fullscreen"
echo "  SDL2 with FPS debug:    ./lanceur.sh --interface sdl2 --debug-fps"
