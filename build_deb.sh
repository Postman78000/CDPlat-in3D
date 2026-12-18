#!/usr/bin/env bash
# Paquet Debian à partir d'un build CMake.
# Usage : ./build_deb.sh [version] [dossier_de_build]
#   amd64 : cmake --preset linux-release && cmake --build --preset linux-release
#           ./build_deb.sh 2.0.0 build/linux-release
#   arm64 : ./build_deb_arm64.sh 2.0.0
#   armhf : Raspberry Pi OS 32 bits (ARMv6, Pi Zero) : ./build_deb_armhf.sh 2.0.0
#           autre armhf (ARMv7) : cmake --preset linux-armhf-release, puis
#           ./build_deb.sh 2.0.0 build/linux-armhf-release
# L'architecture du paquet est déduite du binaire.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VERSION="${1:-$(sed -nE 's/^project\([^ ]+ VERSION ([0-9.]+).*/\1/p' "$ROOT_DIR/CMakeLists.txt")}"
BUILD_DIR="${2:-$ROOT_DIR/build/linux-release}"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"

[ -x "$BUILD_DIR/cdplayer" ] || { echo "Erreur : $BUILD_DIR/cdplayer introuvable" >&2; exit 1; }
if [ ! -f "$BUILD_DIR/plugins/interface_unifiee.so" ] || [ ! -d "$BUILD_DIR/styles" ]; then
    echo "Erreur : interface unifiée ou styles absents de $BUILD_DIR." >&2
    exit 1
fi

cached() { grep -qE "^$1:BOOL=(ON|TRUE|1)$" "$BUILD_DIR/CMakeCache.txt"; }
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
if ! grep -qE '^CDP_UI_PACK_KEY:STRING=officielle$' "$BUILD_DIR/CMakeCache.txt"; then
    echo "Erreur : build non signé avec la clé officielle ; configurez avec -DCDP_UI_PACK_KEY=officielle" >&2
    echo "(clé publique keys/interface_pack_officielle.pub, clé privée désignée par CDPLAT_IN3D_PACK_KEY)." >&2
    exit 1
fi
[ -f "$BUILD_DIR/interface.cdpack" ] || { echo "Erreur : $BUILD_DIR/interface.cdpack introuvable" >&2; exit 1; }

DESTDIR="$STAGE_DIR" cmake --install "$BUILD_DIR" --prefix /usr/local >/dev/null

# Contrôle de la signature quand l'outil tourne ici (pas en compilation croisée)
if "$BUILD_DIR/cdpack" --help >/dev/null 2>&1 || [ $? -eq 2 ]; then
    "$BUILD_DIR/cdpack" check "$STAGE_DIR/usr/local/share/cdplat-in3d/interface.cdpack"         --pub "$ROOT_DIR/keys/interface_pack_officielle.pub" --version "$VERSION" >/dev/null         || { echo "Erreur : pack d'interface non conforme (signature officielle ou version)" >&2; exit 1; }
fi

# Dépendances d'exécution : calculées par dpkg-shlibdeps d'après les bibliothèques réellement liées
# (NEEDED) par cdplayer, les sondes, l'interface unifiée et les bibliothèques embarquées. Le paquet
# de chaque bibliothèque et sa version minimale viennent de la machine de compilation : celle-ci
# doit donc porter les bibliothèques de la cible (paquets -dev de l'architecture visée, ou chroot
# Raspberry Pi OS pour armhf). Rien n'est écrit à la main, sauf debconf et les recommandations.
# SDL3 : paquet du système, sauf si elle a été compilée avec le projet (alors embarquée, donc
# absente de la liste). Aucune dépendance à libegl1 ni libgles2 : SDL les charge à l'exécution, et
# le pilote propriétaire de l'Orange Pi 4 Pro ne doit pas être masqué (§8.2).
command -v dpkg-shlibdeps >/dev/null || { echo "Erreur : dpkg-shlibdeps absent (paquet dpkg-dev)" >&2; exit 1; }
SHLIBS_DIR="$(mktemp -d /tmp/cdplat-in3d-shlibs.XXXXXX)"
trap 'rm -rf "$STAGE_DIR" "$SHLIBS_DIR"' EXIT
mkdir -p "$SHLIBS_DIR/debian"
printf 'Source: cdplat-in3d\n\nPackage: cdplat-in3d\nArchitecture: any\n' > "$SHLIBS_DIR/debian/control"
SHLIBS_ARGS=()
while IFS= read -r -d '' file; do
    if [ "$(head -c4 "$file" | od -An -c | tr -d ' ')" = '177ELF' ]; then SHLIBS_ARGS+=("-e$file"); fi
done < <(find "$STAGE_DIR/usr/local" -type f -print0)
[ "${#SHLIBS_ARGS[@]}" -gt 0 ] || { echo "Erreur : aucun binaire ELF dans le paquet" >&2; exit 1; }
# Compilation croisée : l'architecture de la cible, pour les bibliothèques et objdump
if [ "$ARCH" != "$(dpkg --print-architecture)" ]; then export DEB_HOST_ARCH="$ARCH"; fi
SHLIBS_OUT="$(cd "$SHLIBS_DIR" && dpkg-shlibdeps -O -l"$STAGE_DIR/usr/local/lib/cdplat-in3d" "${SHLIBS_ARGS[@]}")" \
    || { echo "Erreur : dpkg-shlibdeps a échoué" >&2; exit 1; }
SHLIBS_DEPS="$(printf '%s\n' "$SHLIBS_OUT" | sed -n 's/^shlibs:Depends=//p')"
[ -n "$SHLIBS_DEPS" ] || { echo "Erreur : dpkg-shlibdeps n'a trouvé aucune dépendance" >&2; exit 1; }
# Versions minimales : celles de la machine de compilation, souvent plus récentes que le système
# de l'utilisateur (mises à jour de sécurité de la machine de compilation absentes de l'image).
# Seules sont conservées celles de la libc et de la bibliothèque C++, dont les symboles fixent un
# vrai minimum ; pour les autres, le nom du paquet (version majeure de la bibliothèque) suffit.
SHLIBS_DEPS="$(printf '%s' "$SHLIBS_DEPS" | tr ',' '\n' | sed 's/^ *//' \
    | sed -E '/^(libc6|libstdc\+\+6|libgcc-s1) /!s/ *\(.*$//' | paste -sd, | sed 's/,/, /g')"
DEPS="debconf (>= 0.5) | debconf-2.0, $SHLIBS_DEPS"
RECOMMENDS="bluez"
if cached CDP_BUILD_RADIO || cached CDP_BUILD_USB; then
    case "$DEPS" in
        *libavformat*) ;;
        *) echo "Erreur : bibliothèques FFmpeg absentes des dépendances" >&2; exit 1 ;;
    esac
    RECOMMENDS="$RECOMMENDS, gstreamer1.0-libav"
fi
echo "Depends: $DEPS"

# Première installation silencieuse des bibliothèques manquantes (dpkg -i, image système)
install -D -m 755 "$ROOT_DIR/installer/debian/premiere-installation" \
    "$STAGE_DIR/usr/lib/cdplat-in3d/premiere-installation"
install -D -m 644 "$ROOT_DIR/installer/debian/cdplat-in3d-premiere-installation.service" \
    "$STAGE_DIR/usr/lib/systemd/system/cdplat-in3d-premiere-installation.service"
mkdir -p "$STAGE_DIR/usr/lib/systemd/system/multi-user.target.wants"
ln -s ../cdplat-in3d-premiere-installation.service \
    "$STAGE_DIR/usr/lib/systemd/system/multi-user.target.wants/cdplat-in3d-premiere-installation.service"

mkdir -p "$STAGE_DIR/DEBIAN"
cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: cdplat-in3d
Version: $VERSION
Section: sound
Priority: optional
Architecture: $ARCH
Depends: $DEPS
Recommends: $RECOMMENDS
Maintainer: CDPlat-in3D <noreply@example.invalid>
Description: Lecteur de CD audio, tuner de web radios et lecteur USB
 Lecture de CD audio, métadonnées MusicBrainz, pochettes, analyseur de
 spectre, Bluetooth et télécommande infrarouge ; tuner de web radios.
EOF

# Questions posées à l'installation (debconf)
cat "$ROOT_DIR/installer/debian/templates" > "$STAGE_DIR/DEBIAN/templates"
printf '\n' >> "$STAGE_DIR/DEBIAN/templates"
cat "$ROOT_DIR/installer/debian/templates.pays" >> "$STAGE_DIR/DEBIAN/templates"
chmod 644 "$STAGE_DIR/DEBIAN/templates"
for script in config postinst postrm; do
    install -m 755 "$ROOT_DIR/installer/debian/$script" "$STAGE_DIR/DEBIAN/$script"
done

OUT_DEB="$ROOT_DIR/cdplat-in3d_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$STAGE_DIR" "$OUT_DEB"
sha256sum "$OUT_DEB" > "$OUT_DEB.sha256"
echo "Paquet créé : $OUT_DEB"
