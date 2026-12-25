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
    repo = Path(__file__).resolve().parents[1]
    os.chdir(root)
    for url, digest in SOURCES.items():
        archive = Path(url.split("/")[-1])
        if not archive.exists():
            urllib.request.urlretrieve(url, archive)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
            raise ValueError(f"SHA-256 mismatch for {archive}")
        run("tar", "-xf", archive)
    os.environ["OR2_MSVC_DEPS"] = str(root)
    subprocess.run(["premake5", "--msvc-deps", "vs2022"], cwd=repo, check=True)
    run("msbuild", "projects/OR2-Codecs.sln", "/m", "/p:Configuration=Release")
    Path("zlib/include").mkdir(parents=True, exist_ok=True)
    for header in ("zlib.h", "zconf.h"):
        shutil.copy(Path("zlib-1.3.1") / header, "zlib/include")
    for source, name in (("libogg-1.3.5", "ogg"), ("libvorbis-1.3.7", "vorbis")):
        dest = Path("vorbis/include") / name
        dest.mkdir(parents=True, exist_ok=True)
        for header in (Path(source) / "include" / name).glob("*.h"):
            shutil.copy(header, dest)
    os.environ["MSYS2_PATH_TYPE"] = "inherit"
    os.environ["PATH"] = os.pathsep.join([str(vs / "VC/Tools/Llvm/x64/bin"),
                                         os.environ["PATH"], str(bash.parent)])
    prefix = (root / "ffmpeg").as_posix()
    run(bash, "-lc", f"cd {shlex.quote((root/'ffmpeg-7.1.1').as_posix())} && "
        "./configure --toolchain=msvc --cc=clang-cl --cxx=clang-cl --ld=lld-link "
        f"--prefix={shlex.quote(prefix)} {FLAGS} && make -j8 && make install")
    print(f'Set OR2_MSVC_DEPS={root} when generating the client solution.')


if __name__ == "__main__":
    main()
