#!/usr/bin/env python3
"""Unicorn oracle for the reconstructed PC image draw 0x42A0A0.

Compares the original PC bytes of 0x42A0A0 (see
tools/matching/data/src/m4/sprite_image.cpp) against the native runner
(tools/matching/unicorn/sprite_image_runner.cpp) over deterministic
scenarios: missing sprite, direct texture, token/bank resolution (state and
bounds failures), default/partial rects, right-edge crop, mirror flags,
centre modes, screen scale, zero scale and negative extents.

Usage:
  python compare_sprite_image.py --image unpacked_image.bin --runner sprite_image_runner.exe
Exit code 0 only when every output line matches.
"""
import argparse
import hashlib
import math
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

KNOWN_IMAGE_SHA256 = "9c44ba7d7bb370bf1b0cbeb5c69c51f9aa147598f589ab1150ce852f6f934d3b"
BASE = 0x400000
STACK = 0x10000000
STACK_TOP = 0x100f0000
TRAMP = 0x30000000
STUB_DATA = 0x30002000
RET = 0x30003000
STUBS = 0x20400000
OBJ = 0x32000000

REC = OBJ + 0x1000
TEX = [OBJ + 0x2000 + i * 0x100 for i in range(4)]
TEXVT = OBJ + 0x3000
SPR = OBJ + 0x4000
SVT = OBJ + 0x4100
BANKTEX = OBJ + 0x5000
STUB_GETDESC = STUBS + 0x100
STUB_SETTRANSFORM = STUBS + 0x110
STUB_DRAW = STUBS + 0x120

V_42A0A0 = 0x42a0a0
THUNK_D3DX = 0x439400
G_SPRITE = 0x95b218
G_BANKS = 0x956d88
G_K94 = 0x740c94
G_K98 = 0x740c98


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def fbits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


# name, sprite, token_mode, tex_sel, token, bank_state, bank_tex, texW, texH,
# left, top, right, bottom, sx, sy, cx, cy, x, y, color, angle, flags, k94, k98
SCENARIOS = [
    ("null-sprite", 0, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000),
    ("direct-default", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0x41200000, 0x41a00000, 0xffffffff, 0, 0,
     0x3f800000, 0x3f800000),
    ("direct-flags1", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
     0x40000000, 0x3f000000, 0, 0, 0x40a00000, 0x40e00000, 0x11223344, 0x3f000000, 1,
     0x3f800000, 0x3f800000),
    ("flags2", 1, 0, 0, 0, 0, 0, 64, 32, 4, 2, 20, 12,
     0x3f400000, 0x3fc00000, 0x3fc00000, 0x40200000, 0x40400000, 0x40800000, 0x55667788,
     0xbfa00000, 2, 0x3f800000, 0x3f800000),
    ("flags3", 1, 0, 0, 0, 0, 0, 64, 32, 1, 3, 17, 9,
     0x3fa00000, 0x40000000, 0x3f000000, 0xbf800000, 0x41200000, 0xc0800000, 0x01020304,
     0, 3, 0x3f800000, 0x3f800000),
    ("flags4-zero-center", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
     0x3fc00000, 0x3f400000, 0x3f800000, 0x3f800000, 0x40e00000, 0x41000000, 0x00ff00ff,
     0x3f800000, 4, 0x3f800000, 0x3f800000),
    ("flags8-half-center", 1, 0, 0, 0, 0, 0, 64, 32, 2, 4, 14, 10,
     0x40000000, 0x3f800000, 0, 0, 0x3e800000, 0x3f000000, 0x0f0f0f0f, 0,
     8, 0x3f800000, 0x3f800000),
    ("flags12-zero-wins", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 2, 2,
     0x3f800000, 0x3f800000, 0x40000000, 0x40000000, 0x3f800000, 0x40000000, 0x80000001,
     0, 12, 0x3f800000, 0x3f800000),
    ("width1", 1, 0, 0, 0, 0, 0, 64, 32, 5, 1, 6, 31,
     0x3f000000, 0x3e800000, 0, 0, 0x40000000, 0x40400000, 0x7fffffff, 0, 0,
     0x3f800000, 0x3f800000),
    ("top-only", 1, 0, 0, 0, 0, 0, 64, 32, 0, 3, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0xdeadbeef, 0, 2,
     0x3f800000, 0x3f800000),
    ("bottom-only", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 5,
     0x3fc00000, 0x3f000000, 0x3f800000, 0x40000000, 0x40800000, 0x40c00000, 0x12345678,
     0, 0, 0x3f800000, 0x3f800000),
    ("token-ok", 1, 1, 1, (5 << 16) | 2, 2, 1, 128, 64, 0, 0, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0xaabbccdd, 0, 0,
     0x3f800000, 0x3f800000),
    ("token-state-not2", 1, 1, 1, (5 << 16) | 2, 1, 1, 128, 64, 0, 0, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000),
    ("token-bank-high", 1, 1, 1, (75 << 16) | 2, 2, 1, 128, 64, 0, 0, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000),
    ("token-null-tex", 1, 1, 1, (7 << 16) | 1, 2, 0, 128, 64, 0, 0, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000),
    ("token-max-bank", 1, 1, 2, (74 << 16) | 0, 2, 1, 16, 16, 0, 0, 0, 0,
     0x3f800000, 0x3f800000, 0, 0, 0x41000000, 0x41000000, 0xcafebabe, 0, 8,
     0x3f800000, 0x3f800000),
    ("screen-scale", 1, 0, 0, 0, 0, 0, 64, 32, 3, 5, 20, 15,
     0x40000000, 0x40400000, 0x3f800000, 0x40000000, 0x41200000, 0x41a00000, 0x0badf00d,
     0x3e800000, 3, 0x3fc00000, 0x3f400000),
    ("zero-scale", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
     0, 0, 0, 0, 0x3f800000, 0x40000000, 0x11111111, 0, 0,
     0x3f800000, 0x3f800000),
    ("wrap-crop", 1, 0, 0, 0, 0, 0, 64, 32, 2147483645, 2147483647, -2147483648, -2147483647,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0x12345678, 0, 8,
     0x3f800000, 0x3f800000),
    ("wrap-width", 1, 0, 0, 0, 0, 0, 64, 32, -2147483648, 0, 1, -2147483648,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0x12345678, 0, 8,
     0x3f800000, 0x3f800000),
    ("big-rect", 1, 0, 0, 0, 0, 0, 64, 32, -5, -3, 70, 40,
     0x3f800000, 0x3f800000, 0, 0, 0, 0, 0x22222222, 0, 8,
     0x3f800000, 0x3f800000),
]


class Oracle:
    def __init__(self, image):
        self.image = image
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        mu = self.mu
        mu.mem_map(BASE, (len(image) + 0xfff) & ~0xfff)
        mu.mem_write(BASE, image)
        mu.mem_map(STACK, 0x100000)
        mu.mem_map(TRAMP, 0x10000)
        mu.mem_map(STUBS, 0x10000)
        mu.mem_map(OBJ, 0x10000)
        for a in (STUB_GETDESC, STUB_SETTRANSFORM, STUB_DRAW):
            mu.mem_write(a, b"\xc3")
        # Fake vtables and texture objects (W/H written per scenario).
        for i, t in enumerate(TEX):
            mu.mem_write(t, struct.pack("<I", TEXVT))
        mu.mem_write(TEXVT + 0x44, struct.pack("<I", STUB_GETDESC))
        mu.mem_write(SPR, struct.pack("<I", SVT))
        mu.mem_write(SVT + 0x14, struct.pack("<I", STUB_SETTRANSFORM))
        mu.mem_write(SVT + 0x24, struct.pack("<I", STUB_DRAW))
        # x87 control word 0x007F (24-bit precision, exceptions masked).
        mu.mem_write(STUB_DATA + 0x100, struct.pack("<H", 0x007F))
        mu.mem_write(TRAMP + 0x100,
                     b"\xd9\x2d" + struct.pack("<I", STUB_DATA + 0x100) + b"\xc3")
        mu.mem_write(STACK_TOP - 4, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP - 4)
        mu.emu_start(TRAMP + 0x100, RET, count=100)
        self.out = []
        self.hooks = {
            STUB_GETDESC: self.h_getdesc,
            THUNK_D3DX: self.h_d3dx,
            STUB_SETTRANSFORM: self.h_settransform,
            STUB_DRAW: self.h_draw,
        }
        for a in self.hooks:
            mu.hook_add(UC_HOOK_CODE, self.hook, begin=a, end=a)

    def rd(self, addr, n):
        return bytes(self.mu.mem_read(addr, n))

    def g32(self, addr):
        return struct.unpack("<I", self.rd(addr, 4))[0]

    def p32(self, addr, v):
        self.mu.mem_write(addr, struct.pack("<I", v & 0xffffffff))

    def emit(self, s):
        self.out.append(s)

    def _ret_stdcall(self, mu, eax, nargs):
        esp = mu.reg_read(UC_X86_REG_ESP)
        ret = self.g32(esp)
        mu.reg_write(UC_X86_REG_EAX, eax & 0xffffffff)
        mu.reg_write(UC_X86_REG_ESP, esp + 4 + 4 * nargs)
        mu.reg_write(UC_X86_REG_EIP, ret)

    def tex_name(self, addr):
        for i, t in enumerate(TEX):
            if t == addr:
                return "t%d" % i
        raise RuntimeError("unknown texture %08x" % addr)

    def hook(self, mu, addr, size, ud):
        self.hooks[addr](mu)

    def h_getdesc(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        this, level, desc = struct.unpack("<III", self.rd(esp + 4, 12))
        self.emit("getdesc %s level=%d" % (self.tex_name(this), level))
        w = self.g32(this + 4)
        h = self.g32(this + 8)
        mu.mem_write(desc, b"\0" * 0x20)
        mu.mem_write(desc + 0x18, struct.pack("<II", w, h))
        self._ret_stdcall(mu, 0, 3)

    def h_d3dx(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        out, sc, sr, scaling, rc, rot, trans = struct.unpack("<7I", self.rd(esp + 4, 28))
        s0 = self.g32(scaling)
        s1 = self.g32(scaling + 4)
        t0 = self.g32(trans)
        t1 = self.g32(trans + 4)
        self.emit("d3dx sc=%d sr=%08x scaling=%08x,%08x rc=%d rot=%08x trans=%08x,%08x" % (
            1 if sc else 0, sr, s0, s1, 1 if rc else 0, rot, t0, t1))
        fs0 = struct.unpack("<f", struct.pack("<I", s0))[0]
        fs1 = struct.unpack("<f", struct.pack("<I", s1))[0]
        ft0 = struct.unpack("<f", struct.pack("<I", t0))[0]
        ft1 = struct.unpack("<f", struct.pack("<I", t1))[0]
        frot = struct.unpack("<f", struct.pack("<I", rot))[0]
        m = [0.0] * 16
        m[0] = fs0
        m[5] = fs1
        m[10] = 1.0
        m[15] = 1.0
        if not (frot == 0.0):
            sn = f32(math.sin(frot))
            cs = f32(math.cos(frot))
            m[0] = f32(fs0 * cs)
            m[1] = f32(fs0 * sn)
            m[4] = f32(-fs1 * sn)
            m[5] = f32(fs1 * cs)
        m[12] = f32(ft0 + m[12])
        m[13] = f32(ft1 + m[13])
        mu.mem_write(out, struct.pack("<16f", *m))
        self._ret_stdcall(mu, 0, 7)

    def h_settransform(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        this, mptr = struct.unpack("<II", self.rd(esp + 4, 8))
        bits = struct.unpack("<16I", self.rd(mptr, 64))
        self.emit("settransform m=" + ",".join("%08x" % b for b in bits))
        self._ret_stdcall(mu, 0, 2)

    def h_draw(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        this, tex, rect, a, b, color = struct.unpack("<6I", self.rd(esp + 4, 24))
        r = struct.unpack("<4i", self.rd(rect, 16))
        self.emit("draw tex=%s rect=%d,%d,%d,%d color=%08x" % (
            self.tex_name(tex), r[0], r[1], r[2], r[3], color))
        self._ret_stdcall(mu, 0, 6)

    def run_scenario(self, s):
        (name, sprite, token_mode, tex_sel, token, bank_state, bank_tex, texW, texH,
         left, top, right, bottom, sx, sy, cx, cy, x, y, color, angle, flags,
         k94, k98) = s
        mu = self.mu
        mu.mem_write(REC, b"\0" * 0x40)
        mu.mem_write(G_BANKS, b"\0" * (75 * 0x2c))
        mu.mem_write(BANKTEX, b"\0" * 0x20)
        self.p32(G_SPRITE, SPR if sprite else 0)
        self.p32(G_K94, k94)
        self.p32(G_K98, k98)
        for i, t in enumerate(TEX):
            self.p32(t + 4, texW)
            self.p32(t + 8, texH)
        mu.mem_write(REC + 0x04, struct.pack("<4i", left, top, right, bottom))
        # 0x14..0x34 = sx, sy, cx, cy, x, y, color, angle, flags (9 dwords)
        mu.mem_write(REC + 0x14, struct.pack("<9I", sx, sy, cx, cy, x, y, color, angle, flags))
        if token_mode:
            self.p32(REC, token)
            bank = (token >> 16) & 0xffff
            if bank < 75:
                self.p32(G_BANKS + bank * 0x2c, bank_state)
                self.p32(G_BANKS + bank * 0x2c + 8, BANKTEX)
                if bank_tex:
                    self.p32(BANKTEX + (token & 0xffff) * 4, TEX[tex_sel])
            self.p32(REC + 0x38, 0)
        else:
            self.p32(REC + 0x38, TEX[tex_sel])
        self.emit("case %s" % name)
        mu.reg_write(UC_X86_REG_ESI, REC)
        mu.reg_write(UC_X86_REG_EAX, 0)
        mu.reg_write(UC_X86_REG_EBX, 0)
        mu.reg_write(UC_X86_REG_ECX, 0)
        mu.reg_write(UC_X86_REG_EDX, 0)
        mu.reg_write(UC_X86_REG_EBP, 0)
        mu.reg_write(UC_X86_REG_EDI, 0)
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP - 4)
        mu.mem_write(STACK_TOP - 4, struct.pack("<I", RET))
        mu.emu_start(V_42A0A0, RET)

    def run(self):
        for s in SCENARIOS:
            self.run_scenario(s)
        return self.out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", required=True)
    ap.add_argument("--runner", required=True)
    ap.add_argument("--skip-hash-check", action="store_true")
    args = ap.parse_args()
    image = open(args.image, "rb").read()
    if not args.skip_hash_check:
        h = hashlib.sha256(image).hexdigest()
        if h != KNOWN_IMAGE_SHA256:
            print("image hash mismatch: %s" % h)
            return 2
    oracle = Oracle(image).run()
    res = subprocess.run([args.runner], capture_output=True, text=True)
    if res.returncode != 0:
        print("runner failed: %d\n%s" % (res.returncode, res.stderr))
        return 2
    native = res.stdout.splitlines()
    mismatches = 0
    n = max(len(oracle), len(native))
    for i in range(n):
        o = oracle[i] if i < len(oracle) else "<missing>"
        c = native[i] if i < len(native) else "<missing>"
        if o != c:
            mismatches += 1
            if mismatches <= 20:
                print("line %d:\n  pc:     %s\n  native: %s" % (i + 1, o, c))
    print("sprite image: %d lines, %d mismatches (%d scenarios)" % (
        len(oracle), mismatches, len(SCENARIOS)))
    return 0 if mismatches == 0 and len(oracle) == len(native) else 1


if __name__ == "__main__":
    sys.exit(main())
