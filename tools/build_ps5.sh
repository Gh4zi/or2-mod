#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
sdk=${PS5_PAYLOAD_SDK:-"${OR2_PS5_TOOL_ROOT:-$HOME/.local/share/outrun-ps5}/ps5-payload-sdk"}
test -x "$sdk/bin/prospero-clang++" || { printf 'Install the SDK with tools/setup_ps5_sdk.sh\n' >&2;exit 1; }
export PS5_PAYLOAD_SDK="$sdk"
build="${OR2_PS5_BUILD_ROOT:-$root/work/ps5}/build-ps5-payload"
mkdir -p "$build"
export OR2_MEDIA_ROOT="$sdk/target/user/homebrew"
(cd "$root" && premake5 --port=ps5 --software gmake2)
make -C "$root/build/ps5-software" config=release -j"${OR2_BUILD_JOBS:-4}" \
    CXX="$sdk/bin/prospero-clang++" AR=llvm-ar
lib="$root/build/ps5-software/bin/Release"
"$sdk/bin/prospero-clang++" -o "$build/OutRun2006-PS5.elf" -L"$OR2_MEDIA_ROOT/lib" \
    -Wl,-u,main -Wl,--start-group "$lib/libOutRun2006-PS5.a" "$lib/liboutrun_ps5_engine.a" \
    -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lvorbisfile -lvorbis -logg \
    -lz -lbz2 -llzma -liconv -lx264 -lssl -lcrypto -lsamplerate -Wl,--end-group \
    -lm -lpthread -lSceHttp2 -lSceSsl -lSceNet \
    -lSceUserService -lScePad -lSceAudioOut -lSceSystemService -lSceKeyboard -lSceVideoOut -lSceImeDialog
out=${OR2_PS5_OUTPUT_ROOT:-"$root/work/deliver/ps5"}
mkdir -p "$out"
cp "$build/OutRun2006-PS5.elf" "$out/OutRun2006-PS5.elf"
# Strip debug info only. The payload loader still needs its dynamic metadata.
llvm-strip --strip-debug "$out/OutRun2006-PS5.elf"
cp "$root/platforms/ps5/README.md" "$out/README.md"
cp "$root/platforms/ps5/third_party/README.md" "$out/THIRD_PARTY.md"
(cd "$out" && sha256sum OutRun2006-PS5.elf > SHA256SUMS)
printf 'PS5 ELF: %s\n' "$out/OutRun2006-PS5.elf"
