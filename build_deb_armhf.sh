#!/usr/bin/env bash
# Paquet armhf pour Raspberry Pi OS 32 bits, y compris Raspberry Pi Zero W (BCM2835, ARMv6 + VFP).
# Un armhf Debian standard est ARMv7 : il ne s'exécute pas sur ce processeur. La compilation se
# fait donc dans le système de l'image officielle Raspberry Pi OS Lite 32 bits (chroot exécuté par
# QEMU), voir tools/pios_armhf.sh et docs/README_BUILD.md.
#
# Depuis un Debian x86_64 ou WSL (root ou sudo), la première fois :  tools/pios_armhf.sh setup
# Usage : CDPLAT_IN3D_PACK_KEY=<clé privée officielle> ./build_deb_armhf.sh [version]
# Résultat : cdplat-in3d_<version>_armhf.deb à la racine du dépôt
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VERSION="${1:-}"

if [ "${CDP_PIOS_CHROOT:-}" != "1" ]; then
    # Côté hôte : même exigence de signature que build_deb_arm64.sh, puis entrée dans le chroot
    if [ ! -f "$ROOT_DIR/keys/interface_pack_officielle.pub" ]; then
        echo "Erreur : keys/interface_pack_officielle.pub absente." >&2
        exit 1
    fi
    if [ -z "${CDPLAT_IN3D_PACK_KEY:-}" ] || [ ! -f "$CDPLAT_IN3D_PACK_KEY" ]; then
        echo "Erreur : CDPLAT_IN3D_PACK_KEY doit désigner la clé privée officielle de signature du pack d'interface." >&2
        exit 1
    fi
    if [ ! -x "${PIOS_ROOTFS:-/srv/pios-armhf-rootfs}/usr/bin/gcc" ]; then
        echo "Erreur : environnement Raspberry Pi OS absent ; lancer d'abord tools/pios_armhf.sh setup" >&2
        exit 1
    fi
    exec "$ROOT_DIR/tools/pios_armhf.sh" run env CDP_PIOS_CHROOT=1 /work/build_deb_armhf.sh ${VERSION:+"$VERSION"}
fi

# --- Dans le chroot (dépôt monté en /work, vcpkg ARMv6 dans /opt/vcpkg) -------------------------
cd /work
VERSION="${VERSION:-$(sed -nE 's/^project\([^ ]+ VERSION ([0-9.]+).*/\1/p' CMakeLists.txt)}"
VCPKG_ROOT="${PIOS_VCPKG:-/opt/vcpkg}"
VCPKG_INSTALLED="$VCPKG_ROOT/installed/armv6-linux"
[ -f "$VCPKG_INSTALLED/lib/libsodium.a" ] || { echo "Erreur : vcpkg armv6-linux absent (tools/pios_armhf.sh setup)" >&2; exit 1; }
BUILD_DIR=build/linux-armv6-release

cmake --preset linux-armv6-release -DCDP_BUILD_TESTS=OFF -DCDP_UI_PACK_KEY=officielle \
    -D_VCPKG_INSTALLED_DIR="$VCPKG_ROOT/installed" -DVCPKG_TARGET_TRIPLET=armv6-linux \
    -DCMAKE_PREFIX_PATH="$VCPKG_INSTALLED"
cmake --build --preset linux-armv6-release -j"$(nproc)"

# Contrôle : aucun objet ARMv7 ne doit s'être glissé dans les binaires (un seul suffit pour que le
# Pi Zero lève « Instruction illégale »). Les attributs ELF résument tout ce qui a été lié.
bad=0
while IFS= read -r -d '' f; do
    [ "$(head -c4 "$f" | od -An -c | tr -d ' ')" = '177ELF' ] || continue
    arch="$(readelf -A "$f" 2>/dev/null | sed -n 's/^ *Tag_CPU_arch: //p')"
    case "$arch" in
        v6|v5TEJ|v5TE|v4T|v4) echo "ARMv6 ok : $f ($arch)" ;;
        "") ;;
        *) echo "Erreur : $f est $arch, pas ARMv6" >&2; bad=1 ;;
    esac
done < <(find "$BUILD_DIR" -type f \( -name cdplayer -o -name '*.so' -o -name '*.so.*' -o -name 'cd_probe' -o -name '*_probe' \) -print0)
[ "$bad" -eq 0 ] || exit 1
readelf -A "$BUILD_DIR/cdplayer" | grep -q 'Tag_CPU_arch: v6' || { echo "Erreur : cdplayer n'est pas ARMv6" >&2; exit 1; }

./build_deb.sh "$VERSION" "$BUILD_DIR"
