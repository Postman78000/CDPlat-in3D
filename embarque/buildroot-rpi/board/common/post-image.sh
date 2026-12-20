#!/bin/bash
# Fabrique sdcard.img avec 3 partitions (boot, rootfs en lecture seule, data).
# Remplace le post-image.sh Raspberry Pi de Buildroot, dont il reprend la logique.
set -e

BINARIES_DIR="$1"
COMMON="${BR2_EXTERNAL_CDPLAT_PATH}/board/common"
CFG="${BINARIES_DIR}/rpi-firmware/config.txt"
GENIMAGE_CFG="${BINARIES_DIR}/genimage-cdplat.cfg"
GENIMAGE_TMP="${BUILD_DIR}/genimage.tmp"

# 1. Reglages de demarrage rapide dans config.txt (idempotent)
sed -i '/^dtoverlay=vc4-/d; /^disable_splash=/d; /^boot_delay=/d; /# --- CDPlat-in3D/,$d' "$CFG"
cat "${COMMON}/config-extra.txt" >> "$CFG"

# Variante de l'overlay du X400 et de l'IQaudIO DAC+ avec « unmute_amp » (GPIO22) : chargee par
# cdplat-son, qui ne peut pas passer de parametre a un overlay
OVERLAYS="${BINARIES_DIR}/rpi-firmware/overlays"
"${HOST_DIR}/bin/dtc" -q -I dtb -O dts "${OVERLAYS}/iqaudio-dacplus.dtbo" |
	sed 's/^\([[:space:]]*\)compatible = "iqaudio,iqaudio-dac";/&\n\1iqaudio-dac,unmute-amp;/' \
		>"${BINARIES_DIR}/iqaudio-unmute.dts"
grep -q 'iqaudio-dac,unmute-amp;' "${BINARIES_DIR}/iqaudio-unmute.dts"
"${HOST_DIR}/bin/dtc" -q -I dts -O dtb -o "${OVERLAYS}/iqaudio-dacplus-unmute.dtbo" \
	"${BINARIES_DIR}/iqaudio-unmute.dts"

# 2. Liste des fichiers de la partition de demarrage, avec le fichier de reglage du Wi-Fi a remplir
cp "${COMMON}/wpa_supplicant.conf.exemple" "${BINARIES_DIR}/wpa_supplicant.conf"
# Date de l'image, pour savoir depuis un PC laquelle est sur la carte
date '+image du %d/%m/%Y %H:%M' >"${BINARIES_DIR}/version.txt"
FILES=( wpa_supplicant.conf version.txt )
for i in "${BINARIES_DIR}"/*.dtb "${BINARIES_DIR}"/rpi-firmware/*; do
	[ -e "$i" ] || continue
	FILES+=( "${i#${BINARIES_DIR}/}" )
done
FILES+=( "$(sed -n 's/^kernel=//p' "$CFG")" )
BOOT_FILES=$(printf '\\t\\t\\t"%s",\\n' "${FILES[@]}")
sed "s|#BOOT_FILES#|${BOOT_FILES}|" "${COMMON}/genimage.cfg.in" > "$GENIMAGE_CFG"

# 3. Image (racine vide : rootfs.ext4 est deja construit, data.ext4 doit etre vide)
trap 'rm -rf "${ROOTPATH_TMP}"' EXIT
ROOTPATH_TMP="$(mktemp -d)"
rm -rf "${GENIMAGE_TMP}"
genimage \
	--rootpath "${ROOTPATH_TMP}" \
	--tmppath "${GENIMAGE_TMP}" \
	--inputpath "${BINARIES_DIR}" \
	--outputpath "${BINARIES_DIR}" \
	--config "${GENIMAGE_CFG}"
