#!/bin/bash
# Usage : ./make-config.sh <carte> [chemin_buildroot]
#   carte : rpi0w | rpi02w | rpi3 | rpi4 | rpi5
# Cree output-<carte>/ avec une configuration Buildroot prete a compiler.
set -euo pipefail

BOARD="${1:-}"
BR="$(realpath "${2:-../buildroot}")"
EXT="$(dirname "$(realpath "$0")")"
# Hors du depot : le paquet copie toute la racine du depot comme source
OUT="${CDPLAT_BUILD_DIR:-$HOME/cdplat-rpi-build}/output-${BOARD}"

case "$BOARD" in
  rpi0w)  CANDIDATES="raspberrypi0w_defconfig" ;;
  rpi02w) CANDIDATES="raspberrypizero2w_64_defconfig raspberrypizero2w_defconfig" ;;
  rpi3)   CANDIDATES="raspberrypi3_64_defconfig raspberrypi3_defconfig" ;;
  rpi4)   CANDIDATES="raspberrypi4_64_defconfig raspberrypi4_defconfig" ;;
  rpi5)   CANDIDATES="raspberrypi5_defconfig" ;;
  *) echo "Usage : $0 rpi0w|rpi02w|rpi3|rpi4|rpi5 [chemin_buildroot]"; exit 1 ;;
esac

BASE=""
for c in $CANDIDATES; do
  [ -f "${BR}/configs/${c}" ] && { BASE="$c"; break; }
done
[ -n "$BASE" ] || { echo "Aucune config de base trouvee dans ${BR}/configs ($CANDIDATES)"; exit 1; }
echo ">> Base Buildroot : $BASE"

make -C "$BR" O="$OUT" BR2_EXTERNAL="$EXT" "$BASE"

# Recupere les scripts Raspberry Pi d'origine pour les chainer aux notres
get() { sed -n "s/^$1=\"\(.*\)\"/\1/p" "$OUT/.config"; }
UP_BUILD="$(get BR2_ROOTFS_POST_BUILD_SCRIPT)"
UP_IMAGE="$(get BR2_ROOTFS_POST_IMAGE_SCRIPT)"

SCRIPTS="$(mktemp)"
cat > "$SCRIPTS" <<EOS
BR2_ROOTFS_POST_BUILD_SCRIPT="${UP_BUILD} \$(BR2_EXTERNAL_CDPLAT_PATH)/board/common/post-build.sh"
BR2_ROOTFS_POST_IMAGE_SCRIPT="\$(BR2_EXTERNAL_CDPLAT_PATH)/board/common/post-image.sh ${UP_IMAGE}"
EOS

"$BR/support/kconfig/merge_config.sh" -m -O "$OUT" "$OUT/.config" \
  "$EXT/configs/common.fragment" "$EXT/board/$BOARD/buildroot.fragment" "$SCRIPTS"
rm -f "$SCRIPTS"

make -C "$BR" O="$OUT" BR2_EXTERNAL="$EXT" olddefconfig

echo
echo ">> Configuration prete dans $OUT"
echo "   Verifier :  make -C $OUT menuconfig"
echo "   Compiler :  make -C $OUT"
echo "   Image    :  $OUT/images/sdcard.img"
