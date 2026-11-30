#!/usr/bin/env bash
# Paquet Debian à partir d'un build CMake.
# Usage : ./build_deb.sh [version] [dossier_de_build]
#   amd64 : cmake --preset linux-release && cmake --build --preset linux-release
#           ./build_deb.sh 2.0.0 build/linux-release
#   arm64 : ./build_deb_arm64.sh 2.0.0
# L'architecture du paquet est déduite du binaire.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VERSION="${1:-$(sed -nE 's/^project\([^ ]+ VERSION ([0-9.]+).*/\1/p' "$ROOT_DIR/CMakeLists.txt")}"
BUILD_DIR="${2:-$ROOT_DIR/build/linux-release}"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"

[ -x "$BUILD_DIR/cdplayer" ] || { echo "Erreur : $BUILD_DIR/cdplayer introuvable" >&2; exit 1; }
if [ ! -f "$BUILD_DIR/plugins/player_champagne_web.so" ]; then
    echo "Erreur : interface web absente de $BUILD_DIR." >&2
    echo "Installez libgtk-3-dev et libwebkit2gtk-4.1-dev (architecture cible), puis reconstruisez." >&2
    exit 1
fi

case "$(LC_ALL=C file -b "$BUILD_DIR/cdplayer")" in
    *"ARM aarch64"*) ARCH=arm64 ;;
    *"x86-64"*) ARCH=amd64 ;;
    *) echo "Erreur : architecture non prise en charge" >&2; exit 1 ;;
esac

STAGE_DIR="$(mktemp -d /tmp/cdplat-in3d-deb.XXXXXX)"
trap 'rm -rf "$STAGE_DIR"' EXIT
chmod 755 "$STAGE_DIR"

DESTDIR="$STAGE_DIR" cmake --install "$BUILD_DIR" --prefix /usr/local >/dev/null

# Dépendances d'exécution, d'après les bibliothèques liées par le build
DEPS="libc6, libstdc++6"
DEPS="$DEPS, libwebkit2gtk-4.1-0, libgtk-3-0 | libgtk-3-0t64"
DEPS="$DEPS, libcurl4 | libcurl4t64, libfftw3-double3, libasound2 | libasound2t64"
DEPS="$DEPS, libcdio19 | libcdio19t64, libcdio-cdda2 | libcdio-cdda2t64"
DEPS="$DEPS, libcdio-paranoia2 | libcdio-paranoia2t64, libssl3 | libssl3t64"
cached() { grep -qE "^$1:BOOL=(ON|TRUE|1)$" "$BUILD_DIR/CMakeCache.txt"; }
if cached CDP_WITH_LIBDISCID; then DEPS="$DEPS, libdiscid0"; fi
if cached CDP_WITH_BLUETOOTH; then DEPS="$DEPS, libbluetooth3"; fi
if cached CDP_WITH_IR_GPIO; then DEPS="$DEPS, libgpiod3"; fi

mkdir -p "$STAGE_DIR/DEBIAN"
cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: cdplat-in3d
Version: $VERSION
Section: sound
Priority: optional
Architecture: $ARCH
Depends: $DEPS
Recommends: bluez
Maintainer: CDPlat-in3D <noreply@example.invalid>
Description: Lecteur de CD audio avec interface WebView
 Lecture de CD audio, métadonnées MusicBrainz, pochettes, analyseur de
 spectre, Bluetooth et télécommande infrarouge.
EOF

OUT_DEB="$ROOT_DIR/cdplat-in3d_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$STAGE_DIR" "$OUT_DEB"
sha256sum "$OUT_DEB" > "$OUT_DEB.sha256"
echo "Paquet créé : $OUT_DEB"
