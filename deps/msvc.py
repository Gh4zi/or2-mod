"""Build the pinned x64 libraries from an x64 Visual Studio developer prompt."""
import argparse
import hashlib
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import urllib.request

SOURCES = {
    "https://zlib.net/fossils/zlib-1.3.1.tar.gz": "9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23",
    "https://downloads.xiph.org/releases/ogg/libogg-1.3.5.tar.gz": "0eb4b4b9420a0f51db142ba3f9c64b333f826532dc0f48c6410ae51f4799b664",
    "https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.gz": "0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab",
    "https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz": "733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1",
}
FLAGS = """--disable-everything --disable-programs --disable-doc --disable-network --disable-x86asm --disable-avdevice --disable-avfilter --disable-postproc --disable-debug --enable-static --disable-shared --enable-demuxer=bink --enable-decoder=bink,binkaudio_rdft,binkaudio_dct --enable-protocol=file --enable-swscale --enable-swresample --extra-cflags=-MD --disable-dxva2 --disable-d3d11va --disable-d3d12va --disable-hwaccels --disable-mediafoundation"""


def run(*args):
    subprocess.run(args, check=True)


def build(source, name, target="INSTALL", *options):
    run("cmake", "-S", source, "-B", name, "-G", "Visual Studio 18 2026",
        "-A", "x64", "-T", "ClangCL", *options)
    run("cmake", "--build", name, "--config", "Release", "--target", target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=["windows", "xbox"])
    parser.add_argument("--out", type=Path)
    parser.add_argument("--bash", type=Path, default=Path("C:/msys64/usr/bin/bash.exe"))
    args = parser.parse_args()
    root = (args.out or Path("work/deps") / args.platform).resolve()
    bash = args.bash.resolve()
    vs = Path(os.environ["VSINSTALLDIR"])
    root.mkdir(parents=True, exist_ok=True)
    os.chdir(root)
    for url, digest in SOURCES.items():
        archive = Path(url.split("/")[-1])
        if not archive.exists():
            urllib.request.urlretrieve(url, archive)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
            raise ValueError(f"SHA-256 mismatch for {archive}")
        run("tar", "-xf", archive)
    build("zlib-1.3.1", "zlib-build", "zlibstatic")
    for directory in ("zlib/include", "zlib/lib"):
        Path(directory).mkdir(parents=True, exist_ok=True)
    shutil.copy("zlib-1.3.1/zlib.h", "zlib/include")
    shutil.copy("zlib-build/zconf.h", "zlib/include")
    shutil.copy("zlib-build/Release/zlibstatic.lib", "zlib/lib")
    vorbis = (root / "vorbis").as_posix()
    options = ["-DBUILD_SHARED_LIBS=OFF", "-DCMAKE_POLICY_VERSION_MINIMUM=3.5",
               f"-DCMAKE_INSTALL_PREFIX={vorbis}"]
    build("libogg-1.3.5", "ogg-build", "INSTALL", *options)
    build("libvorbis-1.3.7", "vorbis-build", "INSTALL", *options,
          f"-DOGG_INCLUDE_DIR={vorbis}/include", f"-DOGG_LIBRARY={vorbis}/lib/ogg.lib")
    os.environ["MSYS2_PATH_TYPE"] = "inherit"
    os.environ["PATH"] = os.pathsep.join([str(vs / "VC/Tools/Llvm/x64/bin"),
                                         os.environ["PATH"], str(bash.parent)])
    prefix = (root / "ffmpeg").as_posix()
    run(bash, "-lc", f"cd {shlex.quote((root/'ffmpeg-7.1.1').as_posix())} && "
        "./configure --toolchain=msvc --cc=clang-cl --cxx=clang-cl --ld=lld-link "
        f"--prefix={shlex.quote(prefix)} {FLAGS} && make -j8 && make install")
    key = "OR2_" + args.platform.upper()
    print(f'-DZLIB_INCLUDE_DIR="{root}/zlib/include" -DZLIB_LIBRARY="{root}/zlib/lib/zlibstatic.lib" '
          f'-D{key}_VORBIS_ROOT="{vorbis}" -D{key}_FFMPEG_ROOT="{prefix}"')


if __name__ == "__main__":
    main()
