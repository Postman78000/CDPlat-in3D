#!/usr/bin/env bash
set -euo pipefail

readonly COMMON_PACKAGES=(
    build-essential
    cmake
    ninja-build
    pkg-config
    git
    rsync
    curl
    ca-certificates
    file
    zip
    unzip
    dpkg-dev
    fakeroot
    nlohmann-json3-dev
    crossbuild-essential-arm64
    gcc-aarch64-linux-gnu
    g++-aarch64-linux-gnu
    binutils-aarch64-linux-gnu
)

readonly ARM64_DEV_PACKAGES=(
    zlib1g-dev:arm64
    libpng-dev:arm64
    libjpeg-dev:arm64
    libasound2-dev:arm64
    libssl-dev:arm64
    libcurl4-openssl-dev:arm64
    libfftw3-dev:arm64
    libcdio-dev:arm64
    libcdio-cdda-dev:arm64
    libcdio-paranoia-dev:arm64
    libmusicbrainz5-dev:arm64
    libdiscid-dev:arm64
    libcoverart-dev:arm64
    libneon27-gnutls-dev:arm64
    libbluetooth-dev:arm64
    libgpiod-dev:arm64
    libsdl2-dev:arm64
    libgles2-mesa-dev:arm64
)

if command -v sudo >/dev/null 2>&1; then
    SUDO="sudo"
else
    SUDO=""
fi

install_if_available() {
    local package="$1"

    if apt-cache show "$package" >/dev/null 2>&1; then
        $SUDO apt-get install -y "$package"
    else
        echo "Skipping unavailable package: $package"
    fi
}

echo "Adding ARM64 architecture..."
$SUDO dpkg --add-architecture arm64

echo "Updating package metadata..."
$SUDO apt-get update

echo "Installing common cross-compilation packages..."
$SUDO apt-get install -y "${COMMON_PACKAGES[@]}"

echo "Installing ARM64 target development packages..."
for package in "${ARM64_DEV_PACKAGES[@]}"; do
    install_if_available "$package"
done

echo
echo "WSL Debian ARM64 cross-compilation environment is ready!"
echo "Configure and build with: cmake -S . -B build-arm64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/debian-arm64.cmake"
echo "Then run: cmake --build build-arm64"