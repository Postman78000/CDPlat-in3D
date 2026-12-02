#!/usr/bin/env bash
# Dépendances de compilation natives (Debian 13, Raspberry Pi OS 64 bits)
set -euo pipefail

sudo apt-get update
sudo apt-get install -y \
    build-essential cmake ninja-build pkg-config git file \
    libgtk-3-dev libwebkit2gtk-4.1-dev \
    libcurl4-openssl-dev nlohmann-json3-dev libfftw3-dev \
    libasound2-dev libcdio-dev libcdio-paranoia-dev libdiscid-dev libssl-dev \
    libbluetooth-dev libgpiod-dev \
    libavformat-dev libavcodec-dev libavutil-dev libswresample-dev \
    libtag1-dev libsqlite3-dev libudev-dev \
    xvfb xauth

echo
echo "Construire : cmake --preset linux-release && cmake --build --preset linux-release"
echo "Tester     : cmake --preset linux-debug && cmake --build --preset linux-debug && ctest --preset linux-debug"
echo "Voir docs/README_BUILD.md"
