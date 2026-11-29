#!/bin/bash
# Script pour déployer le package Debian ARM64 vers la machine distante
# Usage: bash deploy_arm64.sh <password>

set -euo pipefail

if [ $# -lt 1 ]; then
    echo "Usage: $0 <ssh_password> [user@host] [version]"
    echo "Example: $0 mypassword frederic@192.168.1.92 1.0.0"
    exit 1
fi

SSH_PASSWORD="$1"
TARGET_HOST="${2:-frederic@192.168.1.92}"
VERSION="${3:-1.0.0}"
PROJECT_DIR="/mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD"
DEB_FILE="interface-lcd_${VERSION}_arm64.deb"
DEB_PATH="$PROJECT_DIR/$DEB_FILE"

if [ ! -f "$DEB_PATH" ]; then
    echo "❌ Error: Package not found: $DEB_PATH"
    echo "   Run: bash build_deb_arm64.sh $VERSION"
    exit 1
fi

echo "════════════════════════════════════════════════════════════"
echo "Deploying interface-lcd $VERSION to $TARGET_HOST"
echo "════════════════════════════════════════════════════════════"
echo ""

# Ensure sshpass is available
if ! command -v sshpass &> /dev/null; then
    echo "⚠️  sshpass not found, installing..."
    apt-get update > /dev/null
    apt-get install -y sshpass > /dev/null
fi

export SSHPASS="$SSH_PASSWORD"

# Transfer the package
echo "📦 Transferring package to $TARGET_HOST:/tmp/..."
if sshpass -e scp "$DEB_PATH" "$TARGET_HOST:/tmp/" 2>&1 | grep -v "^$"; then
    echo "✓ Transfer complete"
else
    echo "❌ Transfer failed"
    exit 1
fi

echo ""
echo "📥 Installing package on remote system (auto-resolve dependencies)..."

# Install with apt to resolve dependencies automatically
INSTALL_CMD="sudo apt-get update && sudo apt-get install -y /tmp/$DEB_FILE"
if sshpass -e ssh "$TARGET_HOST" "$INSTALL_CMD" 2>&1 | tail -20; then
    echo ""
    echo "════════════════════════════════════════════════════════════"
    echo "✅ Package deployed and installed successfully!"
    echo "════════════════════════════════════════════════════════════"
    echo ""
    echo "Next steps:"
    echo "1. SSH into the remote system:"
    echo "   ssh $TARGET_HOST"
    echo ""
    echo "2. Run the application:"
    echo "   /usr/local/bin/cdplayer --plugin player_champagne.so"
    echo ""
    echo "   Or with launcher:"
    echo "   /usr/local/bin/cdplayer-launch"
    echo ""
    echo "3. To uninstall:"
    echo "   sudo dpkg -r interface-lcd"
else
    echo "❌ Installation failed"
    exit 1
fi
