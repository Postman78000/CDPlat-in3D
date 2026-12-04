#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build-arm64}"
TOOLCHAIN_FILE="$ROOT_DIR/cmake/toolchains/debian-arm64.cmake"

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


if [ ! -f "$TOOLCHAIN_FILE" ]; then
	echo "Error: toolchain not found: $TOOLCHAIN_FILE" >&2
	exit 1
fi

# If cache was generated with another generator/toolchain, wipe it to avoid configure conflicts.
if [ -f "$BUILD_DIR/CMakeCache.txt" ]; then
	CACHE_OK=true
	if ! grep -q "CMAKE_GENERATOR:INTERNAL=Ninja" "$BUILD_DIR/CMakeCache.txt"; then
		CACHE_OK=false
	fi
	if ! grep -q "debian-arm64.cmake" "$BUILD_DIR/CMakeCache.txt"; then
		CACHE_OK=false
	fi
	if [ "$CACHE_OK" != "true" ]; then
		rm -f "$BUILD_DIR/CMakeCache.txt"
		rm -rf "$BUILD_DIR/CMakeFiles"
	fi
fi

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCDP_UI_PACK_KEY=officielle -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN_FILE"
cmake --build "$BUILD_DIR"

"$ROOT_DIR/build_deb_arm64.sh"