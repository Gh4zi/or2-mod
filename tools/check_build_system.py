"""Reject project-owned CMake recipes and build invocations."""
from pathlib import Path
import re
import subprocess


def check(path):
    if path.resolve() == Path(__file__).resolve():
        return
    if re.fullmatch(r"CMakeLists\.txt|.*\.cmake|CMake(User)?Presets\.json", path.name, re.I):
        yield str(path)
    if path.suffix.lower() in {".py", ".sh", ".lua", ".bat", ".cmd", ".ps1", ".yml",
                               ".yaml", ".mk", ".gradle", ".kts"} or path.name == "Makefile":
        for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            if path.as_posix() == "tools/build_ps4.sh":
                line = line.replace("$compat/cmake/orbis-tls.ld", "")
            if re.search(r"\bcmake\b|cmake_command|externalNativeBuild.*cmake", line, re.I):
                yield f"{path}:{n}"


if __name__ == "__main__":
    files = subprocess.check_output(["git", "ls-files", "-z"], text=True).split("\0")
    errors = [error for name in files if name for error in check(Path(name))]
    if errors:
        raise SystemExit("Unexpected build dependency:\n" + "\n".join(errors))
