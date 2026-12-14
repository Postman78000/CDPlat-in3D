#!/usr/bin/env bash
# Paquet Debian à partir d'un build CMake.
# Usage : ./build_deb.sh [version] [dossier_de_build]
#   amd64 : cmake --preset linux-release && cmake --build --preset linux-release
#           ./build_deb.sh 2.0.0 build/linux-release
#   arm64 : ./build_deb_arm64.sh 2.0.0
#   armhf : cmake --preset linux-armhf-release && cmake --build --preset linux-armhf-release
#           ./build_deb.sh 2.0.0 build/linux-armhf-release
# L'architecture du paquet est déduite du binaire.
#
# Paquet d'essai : CDP_DEB_DEV=1 ./build_deb.sh [version] [dossier_de_build]
#   accepte un build signé avec la clé de développement et sans interface web (3D seule).
#   Le paquet est nommé cdplat-in3d-dev_<version>~dev_<arch>.deb : il ne se publie pas.
set -euo pipefail
DEV="${CDP_DEB_DEV:-0}"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VERSION="${1:-$(sed -nE 's/^project\([^ ]+ VERSION ([0-9.]+).*/\1/p' "$ROOT_DIR/CMakeLists.txt")}"
BUILD_DIR="${2:-$ROOT_DIR/build/linux-release}"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"
PKG_NAME=cdplat-in3d
if [ "$DEV" = 1 ]; then
    PKG_NAME=cdplat-in3d-dev
    VERSION="${VERSION}~dev"
fi

[ -x "$BUILD_DIR/cdplayer" ] || { echo "Erreur : $BUILD_DIR/cdplayer introuvable" >&2; exit 1; }
if [ "$DEV" != 1 ] && [ ! -f "$BUILD_DIR/plugins/player_champagne_web.so" ]; then
    echo "Erreur : interface web absente de $BUILD_DIR." >&2
    echo "Installez libgtk-3-dev et libwebkit2gtk-4.1-dev (architecture cible), puis reconstruisez." >&2
    exit 1
fi

cached() { grep -qE "^$1:BOOL=(ON|TRUE|1)$" "$BUILD_DIR/CMakeCache.txt"; }
if cached CDP_BUILD_GLES_PLUGIN && [ ! -f "$BUILD_DIR/plugins/player_champagne_gles.so" ]; then
    echo "Erreur : interface 3D absente de $BUILD_DIR." >&2
    exit 1
fi

case "$(LC_ALL=C file -b "$BUILD_DIR/cdplayer")" in
    *"ARM aarch64"*) ARCH=arm64 ;;
    *"x86-64"*) ARCH=amd64 ;;
    *"ELF 32-bit"*"ARM"*) ARCH=armhf ;;
    *) echo "Erreur : architecture non prise en charge" >&2; exit 1 ;;
esac

STAGE_DIR="$(mktemp -d /tmp/cdplat-in3d-deb.XXXXXX)"
trap 'rm -rf "$STAGE_DIR"' EXIT
chmod 755 "$STAGE_DIR"

# Le paquet publié embarque un pack signé par la clé officielle (EF-SIG-08)
if [ "$DEV" != 1 ] && ! grep -qE '^CDP_UI_PACK_KEY:STRING=officielle$' "$BUILD_DIR/CMakeCache.txt"; then
    echo "Erreur : build non signé avec la clé officielle ; configurez avec -DCDP_UI_PACK_KEY=officielle" >&2
    echo "(clé publique keys/interface_pack_officielle.pub, clé privée désignée par CDPLAT_IN3D_PACK_KEY)." >&2
    exit 1
fi
[ -f "$BUILD_DIR/interface.cdpack" ] || { echo "Erreur : $BUILD_DIR/interface.cdpack introuvable" >&2; exit 1; }

DESTDIR="$STAGE_DIR" cmake --install "$BUILD_DIR" --prefix /usr/local >/dev/null

# Contrôle de la signature quand l'outil tourne ici (pas en compilation croisée)
if [ "$DEV" != 1 ] && { "$BUILD_DIR/cdpack" --help >/dev/null 2>&1 || [ $? -eq 2 ]; }; then
    "$BUILD_DIR/cdpack" check "$STAGE_DIR/usr/local/share/cdplat-in3d/interface.cdpack"         --pub "$ROOT_DIR/keys/interface_pack_officielle.pub" --version "$VERSION" >/dev/null         || { echo "Erreur : pack d'interface non conforme (signature officielle ou version)" >&2; exit 1; }
fi

# Dépendances d'exécution, d'après les bibliothèques liées par le build
DEPS="libc6, libstdc++6, debconf (>= 0.5) | debconf-2.0"
if [ -f "$BUILD_DIR/plugins/player_champagne_web.so" ]; then
    DEPS="$DEPS, libwebkit2gtk-4.1-0, libgtk-3-0 | libgtk-3-0t64"
fi
DEPS="$DEPS, libcurl4 | libcurl4t64, libfftw3-double3, libasound2 | libasound2t64"
DEPS="$DEPS, libwebp7"
DEPS="$DEPS, libcdio19 | libcdio19t64, libcdio-cdda2 | libcdio-cdda2t64"
DEPS="$DEPS, libcdio-paranoia2 | libcdio-paranoia2t64, libssl3 | libssl3t64"
# Base de données unique de l'utilisateur (CD, bibliothèque USB, web radios)
DEPS="$DEPS, libsqlite3-0"
# SDL3 : paquet du système, sauf si elle a été compilée avec le projet.
# Aucune dépendance à libegl1 ni libgles2 : SDL les charge à l'exécution, et le
# pilote propriétaire de l'Orange Pi 4 Pro ne doit pas être masqué (§8.2).
if cached CDP_BUILD_GLES_PLUGIN && [ ! -f "$STAGE_DIR/usr/local/lib/cdplat-in3d/libSDL3.so.0" ]; then
    DEPS="$DEPS, libsdl3-0"
fi
# FFmpeg de la distribution : les versions majeures sont celles que lie le tuner.
# Le paquet n'embarque aucune bibliothèque FFmpeg, donc aucun décodeur AAC
RECOMMENDS="bluez"
# Lecteur USB : étiquettes (TagLib 2) et détection des clés (udev)
if cached CDP_BUILD_USB; then
    DEPS="$DEPS, libtag2, libudev1"
fi
if cached CDP_BUILD_RADIO || cached CDP_BUILD_USB; then
    # Bibliothèques liées par l'interface web ; en essai sans elle, par l'exécutable et les modules
    plugin="$BUILD_DIR/plugins/player_champagne_web.so"
    [ -f "$plugin" ] || plugin="$BUILD_DIR/cdplayer $(ls "$BUILD_DIR"/plugins/*.so)"
    OBJDUMP=objdump
    [ "$ARCH" = arm64 ] && command -v aarch64-linux-gnu-objdump >/dev/null && OBJDUMP=aarch64-linux-gnu-objdump
    for soname in $(for f in $plugin; do "$OBJDUMP" -p "$f"; done | awk '/NEEDED/ && $2 ~ /^lib(avformat|avcodec|avutil|swresample)\.so\./ {print $2}' | sort -u); do
        # libavformat.so.61 -> libavformat61
        package=$(printf '%s' "$soname" | sed -E 's/\.so\.([0-9]+)$/\1/')
        DEPS="$DEPS, $package"
    done
    case "$DEPS" in
        *libavformat*) ;;
        *) echo "Erreur : bibliothèques FFmpeg introuvables dans $plugin" >&2; exit 1 ;;
    esac
    RECOMMENDS="$RECOMMENDS, gstreamer1.0-libav"
fi
if cached CDP_WITH_LIBDISCID; then DEPS="$DEPS, libdiscid0"; fi
if cached CDP_WITH_BLUETOOTH; then DEPS="$DEPS, libbluetooth3"; fi
if cached CDP_WITH_IR_GPIO; then DEPS="$DEPS, libgpiod3"; fi

mkdir -p "$STAGE_DIR/DEBIAN"
cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: $PKG_NAME
Version: $VERSION
Section: sound
Priority: optional
Architecture: $ARCH
Depends: $DEPS
Recommends: $RECOMMENDS
Maintainer: CDPlat-in3D <noreply@example.invalid>
Description: Lecteur de CD audio et tuner de web radios, en 3D ou en 2D
 Lecture de CD audio, métadonnées MusicBrainz, pochettes, analyseur de
 spectre, Bluetooth et télécommande infrarouge ; tuner de web radios.
EOF

# Choix de la finition de la façade à l'installation (debconf)
cat "$ROOT_DIR/installer/debian/templates" > "$STAGE_DIR/DEBIAN/templates"
printf '\n' >> "$STAGE_DIR/DEBIAN/templates"
cat "$ROOT_DIR/installer/debian/templates.pays" >> "$STAGE_DIR/DEBIAN/templates"
chmod 644 "$STAGE_DIR/DEBIAN/templates"
for script in config postinst postrm; do
    install -m 755 "$ROOT_DIR/installer/debian/$script" "$STAGE_DIR/DEBIAN/$script"
done

OUT_DEB="$ROOT_DIR/${PKG_NAME}_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$STAGE_DIR" "$OUT_DEB"
sha256sum "$OUT_DEB" > "$OUT_DEB.sha256"
echo "Paquet créé : $OUT_DEB"
