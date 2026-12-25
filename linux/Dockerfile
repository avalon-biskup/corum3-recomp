# Build machine for the Linux version: Ubuntu 22.04 (glibc 2.35), so the result runs on that and anything newer.
FROM ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends ca-certificates curl gcc g++ make cmake nasm \
    pkg-config xz-utils patchelf squashfs-tools libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxfixes-dev \
    libwayland-dev wayland-protocols libwayland-bin libxkbcommon-dev libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev \
    libpulse-dev libpipewire-0.3-dev libasound2-dev libdbus-1-dev libudev-dev
COPY build-libs.sh /
RUN sh -e /build-libs.sh
