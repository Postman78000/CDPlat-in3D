#!/bin/sh
# Ajoute les reglages de demarrage rapide au config.txt du firmware,
# avant que le script Raspberry Pi d'origine ne fabrique sdcard.img.
set -e
BINARIES_DIR="$1"
CFG="${BINARIES_DIR}/rpi-firmware/config.txt"
EXTRA="${BR2_EXTERNAL_CDPLAT_PATH}/board/common/config-extra.txt"

[ -f "$CFG" ] || exit 0
# Supprime un overlay graphique deja present et un ancien bloc CDPlat
sed -i '/^dtoverlay=vc4-/d; /^disable_splash=/d; /^boot_delay=/d; /# --- CDPlat-in3D/,$d' "$CFG"
cat "$EXTRA" >> "$CFG"
