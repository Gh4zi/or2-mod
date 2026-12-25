#!/bin/sh
# Package the macOS app with the pinned ARM64 media dependencies.
set -eu
cd "$(dirname "$0")/../.."
prefix="$PWD/work/build-mac/dependencies"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig"
cmake -S . -B work/build-macos -G "Unix Makefiles" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DOR2_X87_FAST=ON \
    -DCMAKE_PREFIX_PATH="$prefix" -DPKG_CONFIG_EXECUTABLE="$prefix/bin/pkgconf" \
    -DOR2_MAC_SDL=ON -DOR2_MAC_MEDIA=ON
cmake --build work/build-macos --target OutRunMacGame --parallel "${OR2_BUILD_JOBS:-4}"
