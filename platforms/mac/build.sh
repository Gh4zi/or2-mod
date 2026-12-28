#!/bin/sh
# Package the macOS app with the pinned ARM64 media dependencies.
set -eu
cd "$(dirname "$0")/../.."
prefix="$PWD/work/build-mac/dependencies"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig"
export MACOSX_DEPLOYMENT_TARGET=14.0
export PATH="$prefix/bin:$PATH"
export PKG_CONFIG="$prefix/bin/pkgconf"
test -x "$PKG_CONFIG" || { echo "Run sh platforms/mac/tools/build-dependencies.sh first" >&2; exit 1; }
premake5 --port=mac gmake2
make -C build/mac config=release -j"${OR2_BUILD_JOBS:-4}" CXX=clang++ CC=clang
app="$PWD/work/deliver/mac/OutRunMacGame.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp build/mac/bin/Release/OR2-Mod "$app/Contents/MacOS/OR2-Mod"
cp platforms/mac/OutRun.icns "$app/Contents/Resources/"
sed 's/${MACOSX_BUNDLE_EXECUTABLE_NAME}/OR2-Mod/g' platforms/mac/GameInfo.plist.in > "$app/Contents/Info.plist"
plutil -lint "$app/Contents/Info.plist"
codesign --force --sign - "$app"
