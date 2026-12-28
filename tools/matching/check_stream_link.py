"""Run VC71 cache and cancel code against the original Steam routines in Unicorn.

After exact.py, run python check_stream_link.py reference.exe game.dll game.map.
This is a behavior check only. It never writes coverage data.
"""
import argparse
import hashlib
import sys
from pathlib import Path
from random import Random

from unicorn.x86_const import UC_X86_REG_EIP

import mtool

sys.path.insert(0, str(Path(__file__).resolve().parent / "unicorn"))
from compare_stream_jobs import Pc, RET, V_423400, V_423F90


class StreamCheck(Pc):
    def __init__(self, image, bodies):
        super().__init__(image)
        self.entries = {}
        # Neither function has external relative calls. Use separate pages
        # outside the oracle stack, which overlaps the DLL's usual image base.
        for i, (va, code) in enumerate(bodies.items()):
            addr = 0x20000000 + i * 0x1000
            self.mu.mem_map(addr, 0x1000)
            self.mu.mem_write(addr, code)
            self.entries[va] = addr

    def call(self, va, regs=None, args=()):
        entry = self.entries[va] if self.entries else va
        result = super().call(entry, regs, args)
        if self.mu.reg_read(UC_X86_REG_EIP) != RET:
            raise RuntimeError(f'{va:06x} did not return')
        return result

    def exercise(self):
        self.run_423400()
        self.run_423f90()
        rng = Random(423400)
        for n in range(300):
            count = rng.randrange(1, 16)
            slots = [(rng.randrange(12), 0, rng.randrange(3), rng.randrange(1, 8))
                     for _ in range(count)]
            # A miss needs at least one free slot.
            i = rng.randrange(count)
            slots[i] = (*slots[i][:3], 0)
            self.scn_423400(str(n), count, rng.randrange(count), slots,
                            rng.randrange(12), rng.randrange(3))
        return self.out


def linked_bodies(dll, symbols):
    bodies = {}
    for va in (V_423400, V_423F90):
        matches = {addr for addr, name, fn in symbols
                   if fn and mtool.plain_name(name).lower() == f'fun_{va:x}'}
        if len(matches) != 1:
            raise ValueError(f'Expected one linked symbol for {va:06x}')
        start, = matches
        end = min(addr for addr, _, _ in symbols if addr > start)
        if end - start > 4096:
            raise ValueError(f'Unexpected symbol extent for {va:06x}')
        bodies[va] = dll.read(start, end - start)
    return bodies


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('reference', 'dll', 'map'):
        parser.add_argument(name)
    args = parser.parse_args()
    ref = mtool.PE(args.reference)
    if hashlib.sha256(ref.data).hexdigest() != '8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51':
        raise SystemExit('Wrong Steam reference')
    image = bytes(0x1000) + ref.read(0x401000, 0x58d000)
    bodies = linked_bodies(mtool.PE(args.dll), mtool.parse_map(args.map))
    expected = StreamCheck(image, {}).exercise()
    actual = StreamCheck(image, bodies).exercise()
    if expected != actual:
        for a, b in zip(expected, actual):
            if a != b:
                raise SystemExit(f'Steam {a}\\nVC71 {b}')
        raise SystemExit(f'Trace lengths differ {len(expected)} vs {len(actual)}')
    print(f'VC71 stream routines agree on {len(actual)} trace lines')


if __name__ == '__main__':
    main()
