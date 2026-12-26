"""Check the files produced by a client job before upload."""
import hashlib
from pathlib import Path
import sys
import tarfile
import zipfile


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify(path):
    if path.name == "OR2-Mod-Linux.tar.gz":
        with tarfile.open(path, "r:gz") as archive:
            entry = archive.getmember("OR2-Mod")
            require(entry.isfile() and entry.mode & 0o111, "missing executable mode")
            require(archive.extractfile(entry).read(4) == b"\x7fELF", "invalid executable")
    else:
        with zipfile.ZipFile(path) as archive:
            require(archive.testzip() is None, "ZIP integrity check failed")
            if path.name == "OR2-Mod-debug.apk":
                for lib in ("main", "SDL2", "c++_shared"):
                    name = f"lib/arm64-v8a/lib{lib}.so"
                    with archive.open(name) as stream:
                        header = stream.read(20)
                    require(header[:6] == b"\x7fELF\x02\x01" and header[18:20] == b"\xb7\0",
                            f"{name} is not an AArch64 ELF")
            elif path.name == "OR2-Mod.vpk":
                for name in ("eboot.bin", "sce_sys/param.sfo", "sce_sys/icon0.png",
                             "sce_sys/livearea/contents/bg.png", "sce_sys/livearea/contents/startup.png",
                             "sce_sys/livearea/contents/template.xml"):
                    require(archive.getinfo(name).file_size, f"empty {name}")
                require(archive.read("sce_sys/param.sfo").startswith(b"\x00PSF"), "invalid SFO")
                with archive.open("eboot.bin") as stream:
                    require(stream.read(4) == b"SCE\x00", "invalid Vita SELF")
            elif path.name == "OutRun2006-PS5-vulkan-native.zip":
                for name in ("eboot.bin", "sce_module/libc.prx", "sce_sys/param.json",
                             "sce_sys/icon0.png", "sce_sys/pic0.dds", "sce_sys/pic1.dds"):
                    require(archive.getinfo("PPSA99106/" + name).file_size, f"empty {name}")
            else:
                raise ValueError(f"unexpected package {path.name}")
    with path.open("rb") as stream:
        print(hashlib.file_digest(stream, "sha256").hexdigest(), path.name)


if __name__ == "__main__":
    verify(Path(sys.argv[1]))
