#!/usr/bin/env bash
# Environnement de compilation « Raspberry Pi OS 32 bits » (armhf, ARMv6) sur un Debian x86_64
# ou WSL. Le système de fichiers de l'image officielle Raspberry Pi OS Lite 32 bits est extrait
# dans un dossier ; on y entre par chroot, exécuté par QEMU (mode utilisateur). Le compilateur,
# la libc, libgcc et toutes les bibliothèques sont donc ceux de la cible (ARMv6, VFP, hard-float),
# ce que ne donnent ni le compilateur croisé Debian ni ses bibliothèques (ARMv7, Thumb-2).
#
# Usage :
#   tools/pios_armhf.sh setup            prépare l'environnement (relançable, root ou sudo)
#   tools/pios_armhf.sh run <commande>   exécute la commande dans le chroot, dépôt monté en /work
# Variables :
#   PIOS_ROOTFS   dossier du système extrait (défaut /srv/pios-armhf-rootfs)
#   PIOS_IMAGE_URL image .img.xz (défaut : image figée ci-dessous) ; son .sha256 est vérifié
#   PIOS_VCPKG    dossier de vcpkg dans le chroot (défaut /opt/vcpkg)
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PIOS_ROOTFS="${PIOS_ROOTFS:-/srv/pios-armhf-rootfs}"
PIOS_IMAGE_URL="${PIOS_IMAGE_URL:-https://downloads.raspberrypi.com/raspios_lite_armhf/images/raspios_lite_armhf-2026-12-17/2026-12-17-raspios-trixie-armhf-lite.img.xz}"
PIOS_VCPKG="${PIOS_VCPKG:-/opt/vcpkg}"

SUDO=""
[ "$(id -u)" -ne 0 ] && SUDO="sudo"

# Bibliothèques de développement de la cible (mêmes que install_dependencies.sh, sans xvfb)
PIOS_PACKAGES=(build-essential cmake ninja-build pkg-config git curl zip unzip tar file rsync
	ca-certificates dpkg-dev autoconf autoconf-archive automake libtool
	nlohmann-json3-dev libcurl4-openssl-dev libfftw3-dev libasound2-dev libcdio-dev
	libcdio-paranoia-dev libdiscid-dev libssl-dev libsdl3-dev libgles-dev libegl-dev
	libwebp-dev libbluetooth-dev libgpiod-dev libavformat-dev libavcodec-dev libavutil-dev
	libswresample-dev libtag1-dev libsqlite3-dev libudev-dev)

register_qemu_arm() {
	# Sous WSL (sans systemd), binfmt_misc n'a aucune entrée au démarrage
	if [ ! -e /proc/sys/fs/binfmt_misc/qemu-arm ]; then
		local conf=/usr/lib/binfmt.d/qemu-arm.conf
		[ -r "$conf" ] || { echo "Erreur : paquet qemu-user-binfmt absent" >&2; exit 1; }
		mountpoint -q /proc/sys/fs/binfmt_misc || $SUDO mount -t binfmt_misc binfmt_misc /proc/sys/fs/binfmt_misc
		grep -v '^#' "$conf" | head -1 | $SUDO tee /proc/sys/fs/binfmt_misc/register >/dev/null
	fi
}

# Exécute « $@ » dans le chroot, dans un espace de montages privé (rien ne reste monté ensuite)
chroot_run() {
	$SUDO cp /etc/resolv.conf "$PIOS_ROOTFS/etc/resolv.conf"
	$SUDO mkdir -p "$PIOS_ROOTFS/work"
	$SUDO unshare --mount --propagation private bash -c '
		set -e
		r="$1"; src="$2"; key="$3"; shift 3
		mount -t proc proc "$r/proc"
		mount --rbind /dev "$r/dev"
		mount -t sysfs sys "$r/sys"
		mount --bind "$src" "$r/work"
		# Clé privée de signature : montée en lecture seule le temps de la commande, jamais copiée
		keyenv=CDPLAT_IN3D_PACK_KEY_ABSENTE=1
		if [ -n "$key" ]; then
			touch "$r/run/cdplat-pack-key"
			mount --bind "$key" "$r/run/cdplat-pack-key"
			mount -o remount,bind,ro "$r/run/cdplat-pack-key"
			keyenv=CDPLAT_IN3D_PACK_KEY=/run/cdplat-pack-key
		fi
		exec chroot "$r" /usr/bin/env -i HOME=/root LANG=C.UTF-8 TERM=dumb "$keyenv" \
			PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin \
			DEBIAN_FRONTEND=noninteractive "$@"
	' _ "$PIOS_ROOTFS" "$ROOT_DIR" "${CDPLAT_IN3D_PACK_KEY:-}" "$@"
	$SUDO rm -f "$PIOS_ROOTFS/run/cdplat-pack-key"
}

setup() {
	command -v qemu-arm-static >/dev/null || { echo "Erreur : installer qemu-user-static qemu-user-binfmt xz-utils rsync" >&2; exit 1; }
	register_qemu_arm

	if [ ! -x "$PIOS_ROOTFS/usr/bin/gcc" ]; then
		local work; work="$(mktemp -d /tmp/pios-image.XXXXXX)"
		local img="$work/$(basename "$PIOS_IMAGE_URL")"
		echo "Téléchargement de l'image Raspberry Pi OS Lite 32 bits..."
		curl -fsS -o "$img" "$PIOS_IMAGE_URL"
		curl -fsS -o "$img.sha256" "$PIOS_IMAGE_URL.sha256"
		(cd "$work" && sha256sum -c "$(basename "$img").sha256")
		xz -d "$img"
		local raw="${img%.xz}"
		# Deuxième partition : système de fichiers racine
		local start; start=$(LC_ALL=C fdisk -l "$raw" | awk '/Linux$/ {print $2}' | head -1)
		[ -n "$start" ] || { echo "Erreur : partition racine introuvable" >&2; exit 1; }
		$SUDO mkdir -p "$work/mnt" "$PIOS_ROOTFS"
		$SUDO mount -o loop,ro,offset=$((start * 512)) "$raw" "$work/mnt"
		$SUDO rsync -aHAX "$work/mnt/" "$PIOS_ROOTFS/"
		$SUDO umount "$work/mnt"
		$SUDO rm -rf "$work"
	fi

	echo "Installation des paquets de compilation dans le chroot..."
	chroot_run apt-get update
	chroot_run apt-get install -y --no-install-recommends "${PIOS_PACKAGES[@]}"

	# Le compilateur de Raspberry Pi OS vise ARMv6 : on contrôle plutôt que de le croire
	chroot_run bash -c 'echo "int main(){return 0;}" > /tmp/t.c && gcc -march=armv6 -mfpu=vfp -mfloat-abi=hard /tmp/t.c -o /tmp/t && readelf -A /tmp/t | grep -q "Tag_CPU_arch: v6"' \
		|| { echo "Erreur : le compilateur du chroot ne produit pas d'ARMv6" >&2; exit 1; }

	# vcpkg (miniz, libsodium, json-schema-validator) : triplet dédié ARMv6
	chroot_run bash -c "
		set -e
		[ -d '$PIOS_VCPKG/.git' ] || git clone --depth 1 https://github.com/microsoft/vcpkg '$PIOS_VCPKG'
		export VCPKG_FORCE_SYSTEM_BINARIES=1
		[ -x '$PIOS_VCPKG/vcpkg' ] || '$PIOS_VCPKG/bootstrap-vcpkg.sh' -disableMetrics
		if [ ! -f '$PIOS_VCPKG/installed/armv6-linux/lib/libsodium.a' ] \
			|| [ ! -f '$PIOS_VCPKG/installed/armv6-linux/lib/libminiz.a' ] \
			|| [ ! -f '$PIOS_VCPKG/installed/armv6-linux/lib/libnlohmann_json_schema_validator.a' ]; then
			'$PIOS_VCPKG/vcpkg' install miniz libsodium json-schema-validator --triplet armv6-linux \
				--overlay-triplets=/work/vcpkg-triplets --disable-metrics
		fi"
	echo "Environnement prêt : $PIOS_ROOTFS"
}

case "${1:-}" in
	setup) setup ;;
	run) shift; register_qemu_arm; chroot_run "$@" ;;
	*) echo "Usage : $0 setup | run <commande>" >&2; exit 2 ;;
esac
