#!/usr/bin/env python3
"""Minimal GNU-objdump replacement for mtool.py when GNU binutils is absent.

mtool.py calls `objdump -D -b binary -m i386 -M intel --adjust-vma=VA FILE`
and parses lines of the form `ADDR: BYTES TEXT`. This shim reproduces that
subset with capstone (pip install capstone) for 32-bit x86 code.

Usage: point OBJDUMP at a wrapper that runs this script, e.g. on Windows
`tools/matching/objdump_shim.bat`; on POSIX make this file executable with a
`#!/usr/bin/env python3` shebang.
"""
import sys

import capstone


def main(argv):
    va = 0
    path = None
    i = 1
    while i < len(argv):
        a = argv[i]
        if a.startswith('--adjust-vma='):
            va = int(a.split('=', 1)[1], 0)
        elif a in ('-b', '-m', '-M'):
            i += 1
        elif not a.startswith('-'):
            path = a
        i += 1
    if not path:
        return 2
    with open(path, 'rb') as f:
        data = f.read()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    for ins in md.disasm(data, va):
        bs = ' '.join('%02x' % b for b in ins.bytes) + ' '
        txt = ins.mnemonic + (' ' + ins.op_str if ins.op_str else '')
        sys.stdout.write('%08x: %s%s\n' % (ins.address, bs, txt))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
