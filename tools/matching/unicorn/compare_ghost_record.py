#!/usr/bin/env python3
"""Behaviour comparison for the reconstructed ghost-record functions.

Runs the original PC bytes of 0x4664B0, 0x4665E0, 0x466DD0 and 0x467A50 in
Unicorn (unpacked Steam image, image base 0x400000) and compares the resulting
record state, globals and call log with the native build of the reconstructed
matching sources (ghost_record.cpp) over the same deterministic scenarios.

This is a behaviour oracle only: it does not establish a `byte matched`
status.  The PC functions 0x466DD0 and 0x467A50 contain 14-byte protection
junk blocks (`eb 0e "Ma0WyG1km" ...`) inside their recorded ranges; the
compiler output cannot reproduce those bytes.

Usage:
  python compare_ghost_record.py --image unpacked_image.bin --runner ghost_runner.exe
"""
import argparse
import hashlib
import os
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

KNOWN_IMAGE_SHA256 = "9c44ba7d7bb370bf1b0cbeb5c69c51f9aa147598f589ab1150ce852f6f934d3b"
BASE = 0x400000
GHOST = 0x20000000
SRC = 0x20010000
HEAP = 0x20030000
STACK = 0x10000000
STACK_TOP = 0x100f0000
RET = 0x30003000

V_4664B0, V_4665E0, V_466DD0, V_467A50 = 0x4664b0, 0x4665e0, 0x466dd0, 0x467a50
V_4505D0, V_450320, V_451180, V_450610 = 0x4505d0, 0x450320, 0x451180, 0x450610
V_449A60, V_449A80 = 0x449a60, 0x449a80
V_465EC0, V_48B320, V_4675F0, V_4962A0 = 0x465ec0, 0x48b320, 0x4675f0, 0x4962a0
V_MALLOC, V_FREE = 0x580253, 0x580bc2

G_GHOST = 0x7f9228
G_SRC = 0x7f9224
G_COUNT = 0x7f8ef4
G_PENDING = 0x7f92b8
G_FLAG = 0x7f92c4
G_NAME = 0x830c10


def u32(b, o=0):
    return struct.unpack_from("<I", b, o)[0]


class Pc:
    def __init__(self, image):
        self.image = image
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        mu = self.mu
        mu.mem_map(BASE, (len(image) + 0xfff) & ~0xfff)
        mu.mem_write(BASE, image)
        for base, size in ((GHOST, 0x10000), (SRC, 0x20000), (HEAP, 0x10000),
                           (STACK, 0x100000), (RET & ~0xfff, 0x1000)):
            mu.mem_map(base, size)
        self.stubs = {
            V_4505D0: self.h_4505d0, V_450320: self.h_450320,
            V_451180: self.h_451180, V_450610: self.h_450610,
            V_449A60: self.h_449a60, V_449A80: self.h_449a80,
            V_465EC0: self.h_465ec0, V_48B320: self.h_48b320,
            V_4675F0: self.h_4675f0, V_4962A0: self.h_4962a0,
            V_MALLOC: self.h_malloc, V_FREE: self.h_free,
        }
        for addr in self.stubs:
            mu.hook_add(UC_HOOK_CODE, self.hook, begin=addr, end=addr)
        mu.mem_write(STACK_TOP - 4, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP - 4)
        self.reset()

    # ---- memory helpers
    def rd(self, addr, n):
        return bytes(self.mu.mem_read(addr, n))

    def p32(self, addr, v):
        self.mu.mem_write(addr, struct.pack("<I", v & 0xffffffff))

    def g32(self, addr):
        return u32(self.rd(addr, 4))

    def hook(self, mu, address, size, user_data):
        self.stubs[address](mu)

    def _ret(self, mu, eax):
        esp = mu.reg_read(UC_X86_REG_ESP)
        ret = u32(self.rd(esp, 4))
        mu.reg_write(UC_X86_REG_EAX, eax & 0xffffffff)
        mu.reg_write(UC_X86_REG_ESP, esp + 4)
        mu.reg_write(UC_X86_REG_EIP, ret)

    # ---- stubbed callees
    def h_4505d0(self, mu):
        self.n["4505d0"] += 1
        self._ret(mu, self.s["4505d0"])

    def h_450320(self, mu):
        self.n["450320"] += 1
        self._ret(mu, self.s["450320"])

    def h_451180(self, mu):
        self.n["451180"] += 1
        self._ret(mu, self.s["451180"])

    def h_450610(self, mu):
        self.n["450610"] += 1
        esp = mu.reg_read(UC_X86_REG_ESP)
        a = u32(self.rd(esp + 4, 4))
        b = u32(self.rd(esp + 8, 4))
        self._ret(mu, a * 100 + b)

    def h_449a60(self, mu):
        self.n["449a60"] += 1
        esp = mu.reg_read(UC_X86_REG_ESP)
        dst, src, n = struct.unpack("<III", self.rd(esp + 4, 12))
        self.last["dst"] = dst
        self.last["src"] = src
        self.last["n"] = n
        mu.mem_write(dst, self.rd(src, n))
        self._ret(mu, 0)

    def h_449a80(self, mu):
        self.n["449a80"] += 1
        esp = mu.reg_read(UC_X86_REG_ESP)
        p, n = struct.unpack("<II", self.rd(esp + 4, 8))
        self.last["crc_before"] = self.g32(p + 0xfc)
        self.last["a80n"] = n
        self._ret(mu, sum(self.rd(p, n)) & 0xffff)

    def h_465ec0(self, mu):
        self.n["465ec0"] += 1
        self._ret(mu, self.s["465ec0"])

    def h_48b320(self, mu):
        self.n["48b320"] += 1
        self._ret(mu, self.s["48b320"] & 0xffff)

    def h_4675f0(self, mu):
        self.n["4675f0"] += 1
        eax = mu.reg_read(UC_X86_REG_EAX)
        esp = mu.reg_read(UC_X86_REG_ESP)
        name = u32(self.rd(esp + 4, 4))
        raw = bytearray()
        while True:
            c = self.rd(name + len(raw), 1)[0]
            if not c:
                break
            raw.append(c)
        self.last["id"] = struct.unpack("<h", struct.pack("<H", eax & 0xffff))[0]
        self.last["name"] = raw.decode("latin1")[:63]
        self._ret(mu, 0)

    def h_4962a0(self, mu):
        self.n["4962a0"] += 1
        self._ret(mu, self.s["4962a0"])

    def h_malloc(self, mu):
        self._ret(mu, HEAP)

    def h_free(self, mu):
        self._ret(mu, 0)

    # ---- scenarios
    def reset(self):
        self.mu.mem_write(GHOST, b"\0" * 0x9cac)
        self.mu.mem_write(SRC, b"\0" * 0x20000)
        self.p32(G_GHOST, GHOST)
        self.p32(G_SRC, SRC)
        self.p32(G_COUNT, 0)
        self.p32(G_PENDING, 0)
        self.p32(G_FLAG, 0x1234)
        self.s = {"4505d0": 601, "450320": 7, "465ec0": 1, "48b320": 3,
                  "4962a0": 0, "451180": 1234}
        self.n = {k: 0 for k in ("4505d0", "450320", "451180", "450610", "449a60",
                                 "449a80", "465ec0", "48b320", "4675f0", "4962a0")}
        self.last = {"dst": -1, "src": -1, "n": -1, "a80n": -1, "crc_before": -1,
                     "id": -1, "name": ""}

    def call(self, va, colour=None):
        mu = self.mu
        for r in (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
                  UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP):
            mu.reg_write(r, 0)
        if colour is not None:
            mu.reg_write(UC_X86_REG_EAX, colour & 0xffff)
        mu.mem_write(STACK_TOP - 4, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP - 4)
        mu.emu_start(va, RET, count=200000)
        return mu.reg_read(UC_X86_REG_EAX)

    def dump_ghost(self, tag):
        g = self.rd(GHOST, 0x120)
        magic, time, times, count, crc, size, name, car = self.fields(g)
        return ("%s magic=%08x time=%d count=%u crc=%04x size=%d car=%u name=%s times=%d,%d,%d"
                % (tag, magic, time, count, crc, size, car, name,
                   times[0][0], times[14][3], times[7][2]))

    @staticmethod
    def fields(g):
        magic = u32(g, 0)
        time = u32(g, 4)
        times = [[u32(g, 8 + (r * 4 + c) * 4) for c in range(4)] for r in range(15)]
        count = u32(g, 0xf8)
        crc = u32(g, 0xfc) & 0xffff
        size = u32(g, 0x100)
        name = g[0x104:0x11d].split(b"\0")[0].decode("latin1")
        car = g[0x11d]
        return magic, time, times, count, crc, size, name, car

    def dump_calls(self, tag):
        return ("%s calls 4505d0=%d 450320=%d 451180=%d 450610=%d 449a60=%d 449a80=%d "
                "465ec0=%d 48b320=%d 4675f0=%d 4962a0=%d"
                % (tag, self.n["4505d0"], self.n["450320"], self.n["451180"],
                   self.n["450610"], self.n["449a60"], self.n["449a80"],
                   self.n["465ec0"], self.n["48b320"], self.n["4675f0"], self.n["4962a0"]))

    def run(self):
        out = []
        # 1) 4664B0 early return: no samples
        self.reset()
        self.p32(GHOST, 0x11111111)
        self.call(V_4664B0, 5)
        out += [self.dump_ghost("4664b0-nosamples"), self.dump_calls("4664b0-nosamples")]

        # 2) 4664B0 early return: timer <= 600
        self.reset()
        self.p32(GHOST + 0xf8, 3)
        self.s["4505d0"] = 600
        self.call(V_4664B0, 5)
        out += [self.dump_ghost("4664b0-timer600"), self.dump_calls("4664b0-timer600")]

        # 3) 4664B0 full path, colour >= 0
        self.reset()
        self.p32(GHOST + 0xf8, 2)
        self.p32(G_COUNT, 9)
        self.mu.mem_write(G_NAME, b"ACE\0")
        self.call(V_4664B0, 0x2a)
        out += [self.dump_ghost("4664b0-full"), self.dump_calls("4664b0-full")]
        out.append("4664b0-full 449a60=%d,%d,%d 449a80=%d crcBefore=%04x"
                   % (int(self.last["dst"] != GHOST), int(self.last["src"] == GHOST),
                      self.last["n"], self.last["a80n"], self.last["crc_before"] & 0xffff))

        # 4) 4664B0 negative colour -> 450320
        self.reset()
        self.p32(GHOST + 0xf8, 1)
        self.s["450320"] = 99
        self.call(V_4664B0, 0xffff)
        out += [self.dump_ghost("4664b0-negcolour"), self.dump_calls("4664b0-negcolour")]

        # 5) 4665E0 with positive and negative colour
        self.reset()
        self.mu.mem_write(G_NAME, b"BOB\0")
        self.call(V_4665E0, 0x11)
        out += [self.dump_ghost("4665e0-pos"), self.dump_calls("4665e0-pos")]
        self.reset()
        self.s["450320"] = 0x77
        self.call(V_4665E0, 0xfffe)
        out += [self.dump_ghost("4665e0-neg"), self.dump_calls("4665e0-neg")]

        # Inject a pointer change at the size helper's entry. The helper still
        # measures its original EDX argument, as in the native test double.
        def rebind(mu, address, size, data):
            self.p32(G_GHOST, SRC)

        hook = self.mu.hook_add(UC_HOOK_CODE, rebind, begin=0x4662f0, end=0x4662f0)
        try:
            for full, va in enumerate((V_4665E0, V_4664B0)):
                self.reset()
                self.p32(GHOST + 0xf8, 1)
                self.p32(G_COUNT, 1)
                self.call(va, 1)
                out.append("rebind full=%d size=%d copyOriginal=%d crcMoved=%d"
                           % (full, self.g32(GHOST + 0x100), self.last["src"] == GHOST,
                              not self.g32(GHOST + 0xfc) and self.g32(SRC + 0xfc) != 0))
        finally:
            self.mu.hook_del(hook)

        # 6) 466DD0 paths
        self.reset()
        out.append("466dd0-nopending ret=%d" % (self.call(V_466DD0) & 0xff))
        out += [self.dump_ghost("466dd0-nopending"), self.dump_calls("466dd0-nopending")]

        self.reset()
        self.p32(G_PENDING, 1)
        self.p32(G_SRC, 0)
        out.append("466dd0-nosrc ret=%d" % (self.call(V_466DD0) & 0xff))
        out += [self.dump_ghost("466dd0-nosrc"), self.dump_calls("466dd0-nosrc")]

        self.reset()
        self.p32(G_PENDING, 1)
        self.p32(SRC + 0x13958, 0x12345678)
        out.append("466dd0-badtag ret=%d" % (self.call(V_466DD0) & 0xff))
        out += [self.dump_ghost("466dd0-badtag"), self.dump_calls("466dd0-badtag")]

        self.reset()
        self.p32(G_PENDING, 1)
        self.p32(SRC + 0x13958, 0x544f484e)
        self.s["465ec0"] = 0
        out.append("466dd0-deny ret=%d" % (self.call(V_466DD0) & 0xff))
        out += [self.dump_ghost("466dd0-deny"), self.dump_calls("466dd0-deny")]

        self.reset()
        self.p32(G_PENDING, 1)
        self.p32(SRC + 0x13958, 0x544f484e)
        self.s["465ec0"] = 1
        self.s["48b320"] = 0x21
        self.mu.mem_write(SRC + 0x13958 + 0x104, b"\0")
        self.call(V_466DD0)
        out += [self.dump_ghost("466dd0-copy"), self.dump_calls("466dd0-copy")]
        out.append("466dd0-copy srcword=%08x 7f92c4=%d"
                   % (self.g32(SRC + 0x13958), self.g32(G_FLAG)))

        # 7) 467A50 paths
        self.reset()
        self.p32(G_PENDING, 1)
        r = self.call(V_467A50) & 0xff
        out.append("467a50-pending ret=%d 7f92c4=%d" % (r, self.g32(G_FLAG)))

        self.reset()
        self.s["4962a0"] = 1
        r = self.call(V_467A50) & 0xff
        out.append("467a50-4962a0 ret=%d 7f92c4=%d n4962a0=%d"
                   % (r, self.g32(G_FLAG), self.n["4962a0"]))

        self.reset()
        self.s["465ec0"] = 0
        r = self.call(V_467A50) & 0xff
        out.append("467a50-deny ret=%d 7f92c4=%d n465ec0=%d n4675f0=%d"
                   % (r, self.g32(G_FLAG), self.n["465ec0"], self.n["4675f0"]))

        self.reset()
        self.p32(G_COUNT, 4)
        self.s["48b320"] = 0x33
        self.mu.mem_write(G_NAME, b"JOE\0")
        r = self.call(V_467A50) & 0xff
        out.append("467a50-save ret=%d 7f92c4=%d n48b320=%d n4675f0=%d id=%d name=%s"
                   % (r, self.g32(G_FLAG), self.n["48b320"], self.n["4675f0"],
                      self.last["id"], self.last["name"]))
        out += [self.dump_ghost("467a50-save"), self.dump_calls("467a50-save")]
        return out


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--image", required=True, help="unpacked memory image (0x590000 bytes)")
    ap.add_argument("--runner", required=True, help="native ghost_runner executable")
    ap.add_argument("--skip-hash-check", action="store_true")
    a = ap.parse_args()
    raw = open(a.image, "rb").read()
    if not a.skip_hash_check and hashlib.sha256(raw).hexdigest() != KNOWN_IMAGE_SHA256:
        print("image hash mismatch", file=sys.stderr)
        return 1
    pc = Pc(raw)
    expected = pc.run()
    r = subprocess.run([a.runner], capture_output=True, text=True)
    if r.returncode != 0:
        print("runner failed: %d\n%s%s" % (r.returncode, r.stdout, r.stderr), file=sys.stderr)
        return 1
    actual = [x for x in r.stdout.splitlines() if x.strip()]
    mismatches = 0
    for i in range(max(len(expected), len(actual))):
        e = expected[i] if i < len(expected) else "<missing>"
        g = actual[i] if i < len(actual) else "<missing>"
        if e != g:
            mismatches += 1
            print("line %d differs:\n  pc: %s\n  c++: %s" % (i + 1, e, g))
    if mismatches:
        print("FAIL: %d mismatching lines" % mismatches, file=sys.stderr)
        return 1
    print("ghost record: %d lines, 0 mismatches (16 scenarios)" % len(expected))
    return 0


if __name__ == "__main__":
    sys.exit(main())
