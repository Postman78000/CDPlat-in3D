#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build}"
TOOLCHAIN_FILE="$ROOT_DIR/cmake/toolchains/debian-armhf.cmake"

# Signature officielle du pack d'interface (EF-SIG-08) : clé publique commitée, clé privée chez
# l'auteur (CDPLAT_IN3D_PACK_KEY). Son chemin n'est jamais affiché
if [ ! -f "$ROOT_DIR/keys/interface_pack_officielle.pub" ]; then
	echo "Error: keys/interface_pack_officielle.pub absente (cdpack keygen -o <prefixe>, puis commiter la clé publique)." >&2
	exit 1
fi
if [ -z "${CDPLAT_IN3D_PACK_KEY:-}" ] || [ ! -f "$CDPLAT_IN3D_PACK_KEY" ]; then
	echo "Error: CDPLAT_IN3D_PACK_KEY doit désigner la clé privée officielle de signature du pack d'interface." >&2
	exit 1
fi

TARGET_ARCH="armhf"

detect_deb_arch() {
	local elf_desc="$1"
	case "$elf_desc" in
		*"ARM,"*|*" ARM "*) echo "armhf" ;;
		*"ARM aarch64"*) echo "arm64" ;;
		*"x86-64"*) echo "amd64" ;;
		*"Intel 80386"*) echo "i386" ;;
		*) return 1 ;;
	esac
}

if [ ! -f "$TOOLCHAIN_FILE" ]; then
	echo "Error: toolchain not found: $TOOLCHAIN_FILE" >&2
	exit 1
fi

# If build cache was created with another toolchain, wipe cache to avoid mixed targets.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] && ! grep -q "debian-armhf.cmake" "$BUILD_DIR/CMakeCache.txt"; then
	rm -f "$BUILD_DIR/CMakeCache.txt"
	rm -rf "$BUILD_DIR/CMakeFiles"
fi

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCDP_UI_PACK_KEY=officielle -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN_FILE"
cmake --build "$BUILD_DIR"

BIN="$BUILD_DIR/cdplayer"
if [ ! -f "$BIN" ]; then
	echo "Error: binary not found after build: $BIN" >&2
	exit 1
fi

BIN_DESC="$(LC_ALL=C file -b "$BIN")"
if ! BIN_ARCH="$(detect_deb_arch "$BIN_DESC")"; then
	echo "Error: unsupported binary architecture: $BIN_DESC" >&2
	exit 1
fi

if [ "$BIN_ARCH" != "$TARGET_ARCH" ]; then
	echo "Error: build output is $BIN_ARCH, expected $TARGET_ARCH" >&2
	echo "       Binary: $BIN_DESC" >&2
	exit 1
fi

"$ROOT_DIR/build_deb.sh"
