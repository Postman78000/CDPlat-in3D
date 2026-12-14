#!/usr/bin/env bash
# Compilation croisée aarch64 (Debian x86_64, par exemple sous WSL) avec la clé de développement.
# Pour le paquet officiel signé, utiliser tools/build_debian_arm64.sh (clé privée requise).
#
# Étapes (chacune est sautée si déjà faite) :
#   1. paquets Debian arm64 (apt, root ou sudo requis seulement s'il en manque)
#   2. vcpkg (miniz, libsodium, json-schema-validator) pour arm64 et x64
#   3. cdpack hôte x64, exigé par la compilation croisée (CDP_HOST_CDPACK)
#   4. configuration et compilation du preset linux-arm64-release, sans les tests
#
# Usage : tools/build_arm64_dev.sh [--no-install]
#   --no-install : ne rien installer, échouer si une dépendance manque
# Variables : VCPKG_ROOT (défaut ~/vcpkg), HOST_BUILD_DIR (défaut ~/build-host)
# Résultat : build/linux-arm64-release/ (cdplayer, plugins/*.so, interface.cdpack)
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VCPKG_ROOT="${VCPKG_ROOT:-$HOME/vcpkg}"
HOST_BUILD_DIR="${HOST_BUILD_DIR:-$HOME/build-host}"
INSTALL=1
[ "${1:-}" = "--no-install" ] && INSTALL=0

if [ "$(uname -s)" != "Linux" ] || [ "$(uname -m)" != "x86_64" ]; then
	echo "Error: ce script attend un hôte Linux x86_64 (Debian ou WSL)." >&2
	exit 1
fi

# --- 1. Paquets Debian ---------------------------------------------------------------
HOST_PKGS=(build-essential cmake ninja-build pkg-config git curl zip unzip tar
	gcc-aarch64-linux-gnu g++-aarch64-linux-gnu autoconf autoconf-archive automake libtool
	nlohmann-json3-dev libglm-dev)
ARM64_PKGS=(libasound2-dev libssl-dev libcurl4-openssl-dev libfftw3-dev libdiscid-dev
	libbluetooth-dev libpng-dev libjpeg-dev zlib1g-dev libsqlite3-dev libwebp-dev libtag-dev
	libsdl3-dev libavformat-dev libavcodec-dev libswresample-dev libavutil-dev
	libcdio-dev libcdio-cdda-dev libcdio-paranoia-dev libgpiod-dev libudev-dev)

missing=()
for p in "${HOST_PKGS[@]}"; do
	dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
done
for p in "${ARM64_PKGS[@]}"; do
	# Un paquet « all » (indépendant de l'architecture) n'a pas de variante :arm64
	dpkg -s "$p:arm64" >/dev/null 2>&1 || dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p:arm64")
done

if [ ${#missing[@]} -gt 0 ]; then
	if [ "$INSTALL" -eq 0 ]; then
		echo "Error: paquets manquants : ${missing[*]}" >&2
		exit 1
	fi
	SUDO=""
	[ "$(id -u)" -ne 0 ] && SUDO="sudo"
	if ! dpkg --print-foreign-architectures | grep -qx arm64; then
		$SUDO dpkg --add-architecture arm64
	fi
	$SUDO apt-get update
	$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y "${missing[@]}"
fi

# --- 2. vcpkg ------------------------------------------------------------------------
if [ ! -x "$VCPKG_ROOT/vcpkg" ]; then
	if [ "$INSTALL" -eq 0 ]; then
		echo "Error: vcpkg introuvable dans $VCPKG_ROOT" >&2
		exit 1
	fi
	[ -d "$VCPKG_ROOT" ] || git clone --depth 1 https://github.com/microsoft/vcpkg "$VCPKG_ROOT"
	"$VCPKG_ROOT/bootstrap-vcpkg.sh" -disableMetrics
fi
for triplet in arm64-linux x64-linux; do
	if [ ! -f "$VCPKG_ROOT/installed/$triplet/lib/libsodium.a" ] \
		|| [ ! -f "$VCPKG_ROOT/installed/$triplet/lib/libminiz.a" ] \
		|| [ ! -f "$VCPKG_ROOT/installed/$triplet/lib/libnlohmann_json_schema_validator.a" ]; then
		if [ "$INSTALL" -eq 0 ]; then
			echo "Error: dépendances vcpkg manquantes pour $triplet" >&2
			exit 1
		fi
		"$VCPKG_ROOT/vcpkg" install miniz libsodium json-schema-validator \
			--triplet "$triplet" --disable-metrics
	fi
done

# --- 3. cdpack hôte ------------------------------------------------------------------
if [ ! -f "$HOST_BUILD_DIR/CMakeCache.txt" ]; then
	cmake -S "$ROOT_DIR" -B "$HOST_BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
		-D_VCPKG_INSTALLED_DIR="$VCPKG_ROOT/installed" -DVCPKG_TARGET_TRIPLET=x64-linux \
		-DCMAKE_PREFIX_PATH="$VCPKG_ROOT/installed/x64-linux" \
		-DCDP_BUILD_CD=OFF -DCDP_BUILD_TESTS=OFF -DCDP_BUILD_TOOLS=OFF -DCDP_BUILD_GLES_PLUGIN=OFF \
		-DCDP_BUILD_WEB_PLUGIN=OFF -DCDP_BUILD_RADIO=OFF -DCDP_BUILD_USB=OFF
fi
cmake --build "$HOST_BUILD_DIR" --target cdpack

# --- 4. Compilation aarch64 ----------------------------------------------------------
cd "$ROOT_DIR"
cmake --preset linux-arm64-release -DCDP_BUILD_TESTS=OFF \
	-D_VCPKG_INSTALLED_DIR="$VCPKG_ROOT/installed" -DVCPKG_TARGET_TRIPLET=arm64-linux \
	-DCMAKE_PREFIX_PATH="$VCPKG_ROOT/installed/arm64-linux" \
	-DCDP_HOST_CDPACK="$HOST_BUILD_DIR/cdpack"
cmake --build --preset linux-arm64-release -j"$(nproc)"

echo "Terminé : $ROOT_DIR/build/linux-arm64-release/"
file build/linux-arm64-release/cdplayer
