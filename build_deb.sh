#!/bin/bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PKG_NAME="interface-lcd"
PLUGIN_NAME="player_champagne"
VERSION="${VERSION:-1.0.0}"
TARGET_ARCH="armhf"

detect_deb_arch() {
	local elf_desc="$1"
	case "$elf_desc" in
		*"ARM aarch64"*) echo "arm64" ;;
		*"ARM,"*|*" ARM "*) echo "armhf" ;;
		*"x86-64"*) echo "amd64" ;;
		*"Intel 80386"*) echo "i386" ;;
		*) return 1 ;;
	esac
}

BUILD_DIR="$ROOT_DIR/build"
STAGE_DIR="$ROOT_DIR/.deb_stage"

INSTALL_PREFIX="/usr/local"
BIN_DIR="$INSTALL_PREFIX/bin"
LIB_DIR="$INSTALL_PREFIX/lib/interface_lcd"
PLUGIN_DIR="$LIB_DIR/plugins"
ETC_DIR="/etc/interface_lcd"

CDPLAYER_BIN="$BUILD_DIR/cdplayer"
PLUGIN_SO="$BUILD_DIR/plugins/${PLUGIN_NAME}.so"
PLUGIN_RESOURCES="$ROOT_DIR/plugins/${PLUGIN_NAME}/ressources"
PLUGIN_BUNDLE="$ROOT_DIR/plugins/${PLUGIN_NAME}/ressources.bin"
LAUNCHER_SRC="$ROOT_DIR/cdplayer.sh"
LAUNCHER_PKG_TMP=""
CONFIG_SRC="$ROOT_DIR/config/plugins.conf"

if [ ! -f "$CDPLAYER_BIN" ]; then
	echo "Erreur: binaire introuvable: $CDPLAYER_BIN" >&2
	exit 1
fi

if [ ! -f "$PLUGIN_SO" ]; then
	echo "Erreur: plugin introuvable: $PLUGIN_SO" >&2
	exit 1
fi

if [ ! -d "$PLUGIN_RESOURCES" ]; then
	echo "Erreur: ressources introuvables: $PLUGIN_RESOURCES" >&2
	exit 1
fi

if [ ! -f "$LAUNCHER_SRC" ]; then
	echo "Erreur: script de lancement introuvable: $LAUNCHER_SRC" >&2
	exit 1
fi

CDPLAYER_DESC="$(LC_ALL=C file -b "$CDPLAYER_BIN")"
if ! BIN_ARCH="$(detect_deb_arch "$CDPLAYER_DESC")"; then
	echo "Erreur: architecture non supportee pour $CDPLAYER_BIN" >&2
	echo "        Description ELF: $CDPLAYER_DESC" >&2
	exit 1
fi

PLUGIN_DESC="$(LC_ALL=C file -b "$PLUGIN_SO")"
if ! PLUGIN_ARCH="$(detect_deb_arch "$PLUGIN_DESC")"; then
	echo "Erreur: architecture non supportee pour $PLUGIN_SO" >&2
	echo "        Description ELF: $PLUGIN_DESC" >&2
	exit 1
fi

if [ "$BIN_ARCH" != "$TARGET_ARCH" ]; then
	echo "Erreur: $CDPLAYER_BIN n'est pas en $TARGET_ARCH" >&2
	echo "        Detecte: $BIN_ARCH ($CDPLAYER_DESC)" >&2
	echo "        Ce script fabrique uniquement un package 32 bits depuis $BUILD_DIR" >&2
	echo "        Recompilez avec: ./tools/build_debian_armhf.sh" >&2
	exit 1
fi

if [ "$PLUGIN_ARCH" != "$TARGET_ARCH" ]; then
	echo "Erreur: $PLUGIN_SO n'est pas en $TARGET_ARCH" >&2
	echo "        Detecte: $PLUGIN_ARCH ($PLUGIN_DESC)" >&2
	echo "        Ce script fabrique uniquement un package 32 bits depuis $BUILD_DIR" >&2
	exit 1
fi

if [ "$PLUGIN_ARCH" != "$BIN_ARCH" ]; then
	echo "Erreur: architecture incoherente entre binaire et plugin" >&2
	echo "        cdplayer: $BIN_ARCH ($CDPLAYER_DESC)" >&2
	echo "        plugin  : $PLUGIN_ARCH ($PLUGIN_DESC)" >&2
	exit 1
fi

ARCH="$TARGET_ARCH"

OUT_DEB="$ROOT_DIR/${PKG_NAME}_${VERSION}_${ARCH}.deb"

rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR/DEBIAN" \
		 "$STAGE_DIR$BIN_DIR" \
		 "$STAGE_DIR$PLUGIN_DIR/$PLUGIN_NAME/ressources" \
		 "$STAGE_DIR$ETC_DIR"

install -m 0755 "$CDPLAYER_BIN" "$STAGE_DIR$BIN_DIR/cdplayer"
install -m 0755 "$PLUGIN_SO" "$STAGE_DIR$PLUGIN_DIR/${PLUGIN_NAME}.so"
LAUNCHER_PKG_TMP="$(mktemp)"
cp "$LAUNCHER_SRC" "$LAUNCHER_PKG_TMP"
sed -i '1a\
# Generated for Debian package (do not edit)\
PACKAGED_LAUNCHER=true\
' "$LAUNCHER_PKG_TMP"
install -m 0755 "$LAUNCHER_PKG_TMP" "$STAGE_DIR$BIN_DIR/cdplayer-launch"
rm -f "$LAUNCHER_PKG_TMP"
install -m 0644 "$CONFIG_SRC" "$STAGE_DIR$ETC_DIR/plugins.conf"

if [ -f "$PLUGIN_BUNDLE" ]; then
	install -m 0644 "$PLUGIN_BUNDLE" "$STAGE_DIR$PLUGIN_DIR/$PLUGIN_NAME/ressources.bin"
fi

rsync -a "$PLUGIN_RESOURCES/" "$STAGE_DIR$PLUGIN_DIR/$PLUGIN_NAME/ressources/"

DEPS="libasound2, libcdio19, libcdio-cdda2, libfftw3-double3, libssl3, libmusicbrainz5-2, libmusicbrainz5cc2v5, libdiscid0, libstdc++6, libcurl4, libpng16-16, libjpeg62-turbo"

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
 Version 1.0.0 inclut:
  - Parser JSON natif (nlohmann/json)
  - Support écrans > 1024x600 avec centrage automatique
  - Configuration flexible via JSON (ordre des champs libre)
  - Positionnement absolu des widgets (msg1_top_left, msg2_top_left)
  - Configuration égaliseur via JSON (eq_top_left, eq_display_width, eq_display_height)
EOF

chmod 0755 "$STAGE_DIR/DEBIAN"

rm -f "$OUT_DEB"
dpkg-deb --build --root-owner-group -Zgzip "$STAGE_DIR" "$OUT_DEB"

# Write checksum for transfer verification (relative path)
(cd "$ROOT_DIR" && sha256sum "$(basename "$OUT_DEB")" > "$(basename "$OUT_DEB").sha256")

echo "Debian package created: $OUT_DEB"
