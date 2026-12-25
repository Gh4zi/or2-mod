"""Cross-compile the x87 portability check and execute it under user-mode QEMU."""
from pathlib import Path
import shutil
import subprocess

root = Path(__file__).resolve().parents[2]
compiler = shutil.which("aarch64-linux-gnu-g++")
qemu = shutil.which("qemu-aarch64")
if not compiler or not qemu:
    print("Requires g++-aarch64-linux-gnu and qemu-user")
    raise SystemExit(77)

includes = ["src", "src/client/game", "src/client/loader", "src/client/component",
            "src/common", "tools/tests"]
binary = Path.cwd() / "x87_platform_aarch64"
subprocess.run([compiler, "-std=c++20", "-O2", "-static", *("-I" + x for x in includes),
                "tools/tests/x87_platform_selftest.cpp", "src/client/game/driving/pc_x87.cpp",
                "src/client/game/driving/pc_x87_golden.cpp", "-o", binary], cwd=root, check=True)
subprocess.run([qemu, binary], check=True)
