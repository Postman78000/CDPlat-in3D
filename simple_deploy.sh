#!/bin/bash
# Script de déploiement simplifié pour ARM64
# Prérequis: sshpass installé dans WSL

PASSWORD="${1:-}"
TARGET="${2:-frederic@192.168.1.92}"
VERSION="${3:-1.0.0}"
PROJECT_DIR="/mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD"
DEB_FILE="interface-lcd_${VERSION}_arm64.deb"
DEB_PATH="$PROJECT_DIR/$DEB_FILE"

if [ -z "$PASSWORD" ]; then
    echo "Usage: $0 <password> [user@host] [version]"
    echo "Example: $0 mypassword frederic@192.168.1.92 1.0.0"
    exit 1
fi

if [ ! -f "$DEB_PATH" ]; then
    echo "❌ Package not found: $DEB_PATH"
    exit 1
fi

echo "════════════════════════════════════════════════════════════"
echo "Deploying $DEB_FILE to $TARGET"
echo "════════════════════════════════════════════════════════════"

# Test connection first
echo ""
echo "Testing SSH connection..."
if ! sshpass -p "$PASSWORD" ssh -o ConnectTimeout=5 -o BatchMode=no -o StrictHostKeyChecking=accept-new "$TARGET" "echo 'SSH connection successful'" 2>&1; then
    echo "❌ SSH connection failed"
    echo ""
    echo "Please verify:"
    echo "  - Host is reachable: ping ${TARGET%@*}"
    echo "  - SSH is running on target"
    echo "  - Password is correct"
    exit 1
fi

echo "✓ SSH connection OK"
echo ""

# Transfer file
echo "📦 Transferring package..."
if ! sshpass -p "$PASSWORD" scp -o StrictHostKeyChecking=accept-new "$DEB_PATH" "$TARGET:/tmp/" 2>&1 | grep -v "^$"; then
    echo "❌ Transfer failed"
    exit 1
fi

echo "✓ Transfer complete"
echo ""

# Verify transfer
echo "Verifying file on remote..."
if ! sshpass -p "$PASSWORD" ssh "$TARGET" "ls -lh /tmp/$DEB_FILE" 2>&1 | grep -q "$DEB_FILE"; then
    echo "❌ File verification failed"
    exit 1
fi

echo "✓ File verified"
echo ""

# Install package
echo "📥 Installing package..."
if sshpass -p "$PASSWORD" ssh "$TARGET" "sudo dpkg -i /tmp/$DEB_FILE" 2>&1 | tee /tmp/dpkg_install.log; then
    echo ""
    echo "════════════════════════════════════════════════════════════"
    echo "✅ Installation complete!"
    echo "════════════════════════════════════════════════════════════"
    echo ""
    echo "To run the application:"
    echo "  ssh $TARGET '/usr/local/bin/cdplayer-launch'"
else
    echo "❌ Installation failed"
    exit 1
fi
