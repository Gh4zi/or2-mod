"""Build from an x64 Visual Studio developer prompt with the UWP workload."""
import os
from pathlib import Path
import subprocess


def main():
    root = Path(__file__).resolve().parents[2]
    os.chdir(root)
    deps = Path(os.environ.get('OR2_MSVC_DEPS', 'work/deps/xbox')).resolve()
    if not (deps / 'zlib/lib/zlibstatic.lib').exists():
        raise SystemExit('Run python deps/msvc.py xbox before packaging.')
    default = Path(os.environ['VSINSTALLDIR']) / 'VC/Tools/Llvm/x64'
    clang = Path(os.environ.get('LLVMInstallDir', default)) / 'lib/clang'
    libs = list(clang.glob('*/lib/windows/clang_rt.builtins-x86_64.lib'))
    if not libs:
        raise SystemExit('Install Visual Studio C++ Clang tools.')
    builtins = max(libs, key=lambda p: p.stat().st_mtime)
    subprocess.run(['premake5', '--port=xbox', '--uwp', 'vs2022'], check=True)
    args = ['/m', '/p:Configuration=Release', '/p:Platform=x64']
    subprocess.run(['msbuild', 'build/xbox/OR2-Mod.vcxproj', *args], check=True)
    subprocess.run(['msbuild', 'platforms/xbox/OutRunXbox.vcxproj', *args,
                    f'/p:MediaRoot={deps}', f'/p:ClangBuiltins={builtins}'], check=True)


if __name__ == '__main__':
    main()
