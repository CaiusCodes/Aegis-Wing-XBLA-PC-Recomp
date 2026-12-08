#!/bin/bash
# Aegis Wing Linux build container on the Deck: aw-build (Ubuntu 24.04, clang-20), home
# ~/aw-build-home. Once; rebuild.sh runs it as the user unit aw-setup when the container is
# missing. Log: ~/aw-build-home/setup.log.
set -x
export XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
mkdir -p ~/aw-build-home ~/aw-test
if ! podman container exists aw-build; then
  distrobox create --name aw-build --image docker.io/library/ubuntu:24.04 --home "$HOME/aw-build-home" --yes || exit 1
fi
distrobox enter aw-build -- bash -c '
set -x
sudo apt-get update
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
  clang-20 lld-20 llvm-20 clang-tools-20 cmake ninja-build git python3 pkg-config patchelf ca-certificates \
  build-essential file unzip xz-utils zstd gdb curl \
  libvulkan-dev libx11-dev libx11-xcb-dev libxcb1-dev libxcb-randr0-dev libxcb-xkb-dev libxcb-shm0-dev \
  libxkbcommon-dev libxkbcommon-x11-dev libwayland-dev wayland-protocols libdecor-0-dev \
  libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev \
  libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxinerama-dev libxss-dev libxtst-dev \
  libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev libgtk-3-dev libibus-1.0-dev libusb-1.0-0-dev \
  libssl-dev libcurl4-openssl-dev libfribidi-dev libthai-dev
clang-20 --version | head -1; cmake --version | head -1; ninja --version
' < /dev/null
echo "== aw-setup done $(date)"
