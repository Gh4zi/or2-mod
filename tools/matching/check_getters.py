"""Check isolated x86 codegen with GCC and GNU binutils on Linux.

Run python check_getters.py <Steam reference.exe>. The linker places each
function and external at its original VA. This deliberately tests codegen
without testing whole-program layout. Never writes ByteMatch results.
"""
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import tempfile

import mtool


def check(ref, sizes, source, work, selected=None):
    def run(*args):
        return subprocess.check_output(args, cwd=work, text=True)

    data = Path(mtool.MDIR)
    run('g++', '-m32', '-Os', '-fno-pic', '-fno-pie', '-ffunction-sections',
        '-fno-asynchronous-unwind-tables', '-DSTREAM_JOBS_RUNNER', '-D__cdecl=',
        '-D__stdcall=__attribute__((stdcall))', '-I', data / 'include',
        '-c', data / 'src' / source, '-o', 'unit.o')
    definitions = []
    functions = {}
    for line in run('nm', 'unit.o').splitlines():
        kind, name = line.split()[-2:]
        match = re.fullmatch(r'(?:_Z10FUN_([a-f0-9]{6})v|g_([a-f0-9]{6}))', name)
        if not match:
            continue
        va = int(match[1] or match[2], 16)
        if kind == 'U':
            definitions.append(f'{name} = 0x{va:x};')
        elif kind == 'T' and (selected is None or va in selected):
            functions[va] = name

    if selected is None:
        # Ignore placeholder aliases. Every named getter must have a body.
        source_text = (data / 'src' / source).read_text(encoding='utf-8')
        selected = {int(x, 16) for x in re.findall(
            r'\bFUN_([0-9a-f]{6})\(\)\s*\{', source_text)}
    if not selected or set(functions) != selected:
        raise ValueError(f'Unexpected function inventory for {source}')

    sections = [f'.f{va:x} 0x{va:x} : {{ *(.text.{name}) }}'
                for va, name in sorted(functions.items())]
    script = definitions + ['SECTIONS {'] + sections + ['/DISCARD/ : { *(*) }', '}']
    (work / 'layout.ld').write_text('\n'.join(script), encoding='ascii')
    run('ld', '-m', 'elf_i386', '-T', 'layout.ld', 'unit.o', '-o', 'linked')
    errors = 0
    for va in sorted(functions):
        run('objcopy', '-O', 'binary', '-j', f'.f{va:x}', 'linked', 'body')
        code = (work / 'body').read_bytes()
        size = sizes[va][0]
        if len(code) != size or code != ref.read(va, size):
            print(f'{va:x} differs')
            errors += 1
    print(f'{source}  {len(functions) - errors}/{len(functions)} at original addresses')
    return errors


def main(path):
    ref = mtool.PE(path)
    if hashlib.sha256(ref.data).hexdigest() != '8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51':
        raise SystemExit('Wrong Steam reference')
    sizes = mtool.load_functions()
    with tempfile.TemporaryDirectory() as root:
        errors = check(ref, sizes, 'game/getters.cpp', Path(root))
        errors += check(ref, sizes, 'm4/stream_jobs.cpp', Path(root), {0x424080})
    return int(errors != 0)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1]))
