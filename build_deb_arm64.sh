#!/usr/bin/env bash
# Script pour créer un package Debian ARM64 à partir des binaires WSL
# Usage: bash build_deb_arm64.sh [version]

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PKG_NAME="interface-lcd"
PLUGIN_NAME="player_champagne"
VERSION="${1:-1.0.0}"
ARCH="arm64"

detect_deb_arch() {
    local elf_desc="$1"
    case "$elf_desc" in
        *"ARM aarch64"*) echo "arm64" ;;
        *"x86-64"*) echo "amd64" ;;
        *"Intel 80386"*) echo "i386" ;;
        *) return 1 ;;
    esac
}

# Utiliser les binaires compilés en ARM64 via WSL
BUILD_DIR="${ROOT_DIR}/build-arm64"
STAGE_DIR="$(mktemp -d /tmp/interface-lcd-deb-arm64.XXXXXX)"
OUT_DEB="$ROOT_DIR/${PKG_NAME}_${VERSION}_${ARCH}.deb"

INSTALL_PREFIX="/usr/local"
BIN_DIR="$INSTALL_PREFIX/bin"
LIB_DIR="$INSTALL_PREFIX/lib/interface_lcd"
PLUGIN_DIR="$LIB_DIR/plugins"
ETC_DIR="/etc/interface_lcd"

CDPLAYER_BIN="$BUILD_DIR/cdplayer"
PLUGIN_SO="$BUILD_DIR/plugins/${PLUGIN_NAME}.so"
PLUGIN_RESOURCES="$ROOT_DIR/plugins/${PLUGIN_NAME}/ressources"
PLUGIN_BUNDLE="$ROOT_DIR/plugins/${PLUGIN_NAME}/ressources.bin"
LAUNCHER_SRC="$ROOT_DIR/lanceur-package.sh"
CONFIG_SRC="$ROOT_DIR/config/plugins.conf"

cleanup_stage() {
    rm -rf "$STAGE_DIR"
}

trap cleanup_stage EXIT

echo "═══════════════════════════════════════════════════════════"
echo "Building Debian package: $PKG_NAME $VERSION (ARM64)"
echo "═══════════════════════════════════════════════════════════"
echo ""

# Vérifications
echo "Checking prerequisites..."
if [ ! -f "$CDPLAYER_BIN" ]; then
    echo "❌ Error: cdplayer binary not found: $CDPLAYER_BIN"
    echo "   Run: cmake -S . -B build-arm64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/debian-arm64.cmake"
    echo "   Then: cmake --build build-arm64"
    exit 1
fi

if [ ! -f "$PLUGIN_SO" ]; then
    echo "❌ Error: plugin not found: $PLUGIN_SO"
    exit 1
fi

if [ ! -d "$PLUGIN_RESOURCES" ]; then
    echo "❌ Error: resources not found: $PLUGIN_RESOURCES"
    exit 1
fi

if [ ! -f "$LAUNCHER_SRC" ]; then
    echo "❌ Error: launcher script not found: $LAUNCHER_SRC"
    exit 1
fi

CDPLAYER_DESC="$(LC_ALL=C file -b "$CDPLAYER_BIN")"
if ! BIN_ARCH="$(detect_deb_arch "$CDPLAYER_DESC")"; then
    echo "❌ Error: unsupported binary architecture: $CDPLAYER_DESC"
    exit 1
fi

PLUGIN_DESC="$(LC_ALL=C file -b "$PLUGIN_SO")"
if ! PLUGIN_ARCH="$(detect_deb_arch "$PLUGIN_DESC")"; then
    echo "❌ Error: unsupported plugin architecture: $PLUGIN_DESC"
    exit 1
fi

if [ "$BIN_ARCH" != "$ARCH" ]; then
    echo "❌ Error: cdplayer is $BIN_ARCH, expected $ARCH (from $BUILD_DIR)"
    exit 1
fi

if [ "$PLUGIN_ARCH" != "$ARCH" ]; then
    echo "❌ Error: plugin is $PLUGIN_ARCH, expected $ARCH (from $BUILD_DIR)"
    exit 1
fi

if [ "$PLUGIN_ARCH" != "$BIN_ARCH" ]; then
    echo "❌ Error: binary/plugin architecture mismatch"
    echo "   cdplayer: $BIN_ARCH ($CDPLAYER_DESC)"
    echo "   plugin  : $PLUGIN_ARCH ($PLUGIN_DESC)"
    exit 1
fi

if [ ! -f "$CONFIG_SRC" ]; then
    echo "⚠️  Warning: config file not found: $CONFIG_SRC"
fi

echo "✓ All prerequisites found"
echo ""

# Créer la structure du package
echo "Creating package structure..."
mkdir -p "$STAGE_DIR/DEBIAN" \
         "$STAGE_DIR$BIN_DIR" \
         "$STAGE_DIR$PLUGIN_DIR/$PLUGIN_NAME/ressources" \
         "$STAGE_DIR$ETC_DIR"

# Installer les fichiers
echo "Installing files..."
install -m 0755 "$CDPLAYER_BIN" "$STAGE_DIR$BIN_DIR/cdplayer"
echo "  ✓ Installed cdplayer"

install -m 0755 "$PLUGIN_SO" "$STAGE_DIR$PLUGIN_DIR/${PLUGIN_NAME}.so"
echo "  ✓ Installed plugin"

# Installer le script de lancement
cp "$LAUNCHER_SRC" "$STAGE_DIR$BIN_DIR/cdplayer-launch"
chmod 755 "$STAGE_DIR$BIN_DIR/cdplayer-launch"
echo "  ✓ Installed launcher script"

# Installer le fichier de configuration
if [ -f "$CONFIG_SRC" ]; then
    install -m 0644 "$CONFIG_SRC" "$STAGE_DIR$ETC_DIR/plugins.conf"
    echo "  ✓ Installed config"
fi

# Installer le bundle de ressources si disponible
if [ -f "$PLUGIN_BUNDLE" ]; then
    install -m 0644 "$PLUGIN_BUNDLE" "$STAGE_DIR$PLUGIN_DIR/$PLUGIN_NAME/ressources.bin"
    echo "  ✓ Installed resource bundle"
fi

# Copier les ressources
rsync -a "$PLUGIN_RESOURCES/" "$STAGE_DIR$PLUGIN_DIR/$PLUGIN_NAME/ressources/"
echo "  ✓ Installed resources"

# Dépendances runtime du package
DEPS="libasound2 | libasound2t64, libcdio19 | libcdio19t64, libcdio-cdda2 | libcdio-cdda2t64, libcdio-paranoia2 | libcdio-paranoia2t64, libfftw3-double3, libssl3 | libssl3t64, libmusicbrainz5-2, libdiscid0, libstdc++6, libcurl4 | libcurl4t64, libpng16-16 | libpng16-16t64, libjpeg62-turbo, libbluetooth3, libgpiod3, zlib1g"

# Créer le fichier control
echo ""
echo "Creating control file..."
cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: $PKG_NAME
Version: $VERSION
Section: sound
Priority: optional
Architecture: $ARCH
Depends: $DEPS
Maintainer: Frederic <frederic@example.com>
Description: CD player interface with LCD plugin system
 Application CD avec architecture de plugins et ressources intégrées.
 Compilée pour ARM64 (Raspberry Pi, Rock5, etc.)
 .
 Features:
  - Parser JSON natif (nlohmann/json)
  - Support écrans > 1024x600 avec centrage automatique
  - Configuration flexible via JSON
  - Positionnement absolu des widgets
  - Support Bluetooth AVRCP
  - Spectromètre audio
  - Client MusicBrainz
EOF

echo "✓ Control file created"

# Créer le fichier postinst pour créer les répertoires de cache
echo ""
echo "Creating postinst script..."
cat > "$STAGE_DIR/DEBIAN/postinst" <<'POSTINST_EOF'
#!/bin/bash
set -e

# Create cache directories
mkdir -p ~/.cache/interface-lcd
mkdir -p ~/.cache/cdplayer

# Fix permissions if needed
if [ -d /usr/local/lib/interface_lcd/plugins ]; then
    chmod 755 /usr/local/lib/interface_lcd/plugins/*
fi

echo "interface-lcd package installed successfully"
exit 0
POSTINST_EOF

chmod 755 "$STAGE_DIR/DEBIAN/postinst"
echo "✓ Postinst script created"

# Créer le package
echo ""
echo "Building Debian package..."
dpkg-deb --build "$STAGE_DIR" "$OUT_DEB"

if [ -f "$OUT_DEB" ]; then
    SIZE=$(du -h "$OUT_DEB" | cut -f1)
    echo ""
    echo "═══════════════════════════════════════════════════════════"
    echo "✅ Package created successfully!"
    echo "═══════════════════════════════════════════════════════════"
    echo ""
    echo "Package details:"
    echo "  Name:     $(basename $OUT_DEB)"
    echo "  Size:     $SIZE"
    echo "  Path:     $OUT_DEB"
    echo "  Arch:     $ARCH"
    echo "  Version:  $VERSION"
    echo ""
    echo "To install on ARM64 system:"
    echo "  scp $OUT_DEB user@target:/tmp/"
    echo "  ssh user@target 'sudo dpkg -i /tmp/$(basename $OUT_DEB)'"
    echo ""
else
    echo "❌ Failed to create package"
    exit 1
fi
