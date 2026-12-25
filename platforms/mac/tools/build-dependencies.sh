#!/bin/sh
# Local, pinned ARM64 dependencies. No administrator rights or global install.
set -eu
task_root=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
export MACOSX_DEPLOYMENT_TARGET=14.0
if [ "$(uname -m)" != arm64 ]; then
    echo "Use a native arm64 shell on Apple Silicon" >&2
    exit 1
fi
task_prefix="$task_root/work/build-mac/dependencies"
task_sources="$task_root/work/build-mac/dependency-sources"
task_archives="$task_root/work/build-mac/downloads"
mkdir -p "$task_archives" "$task_sources"
while IFS='|' read -r task_name task_url task_sha; do
    if [ ! -f "$task_archives/$task_name" ]; then
        curl --fail --location "$task_url" -o "$task_archives/$task_name"
    fi
    printf '%s  %s\n' "$task_sha" "$task_archives/$task_name" | shasum -a 256 -c -
    tar -xf "$task_archives/$task_name" -C "$task_sources"
done < "$task_root/platforms/mac/tools/dependencies.lock"
# Use the release tarballs' own configure scripts for the pinned static packages.
export PKG_CONFIG_PATH="$task_prefix/lib/pkgconfig"
export PATH="$task_prefix/bin:$PATH"
export CPPFLAGS="-I$task_prefix/include ${CPPFLAGS:-}"
export LDFLAGS="-L$task_prefix/lib ${LDFLAGS:-}"
build_static() (
    source_dir=$1
    shift
    cd "$task_sources/$source_dir"
    ./configure --prefix="$task_prefix" --disable-shared --enable-static "$@"
    make -j 6
    make install
)
build_static pkgconf-2.3.0
export PKG_CONFIG="$task_prefix/bin/pkgconf"
build_static SDL2-2.32.10
build_static libogg-1.3.5
build_static libvorbis-1.3.7 --with-ogg="$task_prefix"
(
    cd "$task_sources/ffmpeg-8.0"
    ./configure --prefix="$task_prefix" --disable-shared --enable-static \
        --disable-programs --disable-doc --disable-everything --disable-autodetect \
        --enable-decoder=bink,binkaudio_dct,binkaudio_rdft,pcm_s16le,vorbis \
        --enable-demuxer=bink,ogg --enable-protocol=file --enable-swscale --enable-swresample \
        --extra-cflags=-mmacosx-version-min=14.0 --extra-ldflags=-mmacosx-version-min=14.0
    make -j 6
    make install
)
printf 'Dependencies installed in %s\n' "$task_prefix"
