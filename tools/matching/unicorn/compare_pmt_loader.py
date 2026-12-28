#!/usr/bin/env python3
"""Behaviour comparison for the reconstructed PC PMT loader functions.

Runs the original PC bytes of 0x42E490, 0x42E4F0 (objects), 0x42E850,
0x42E8C0 (textures), 0x42E9C0, 0x42EAC0 (release) and 0x42FE20 / 0x430090 /
0x430120 (streamed bank load) in Unicorn (unpacked Steam image, base 0x400000)
and compares globals, bank/object/texture/stream state and the call trace with
the native build of tools/matching/data/src/game/pmt_loader.cpp.

This is a behaviour oracle only: it does not establish a `byte matched` status.
Usage:
  python compare_pmt_loader.py --image unpacked_image.bin --runner pmt_loader_runner.exe
"""
import argparse
import hashlib
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

KNOWN_IMAGE_SHA256 = "9c44ba7d7bb370bf1b0cbeb5c69c51f9aa147598f589ab1150ce852f6f934d3b"
BASE = 0x400000
BANK = 0x20000000
SYSTEM = 0x20100000
VIDEO = 0x20200000
DEVICE = 0x20300000
STUBS = 0x20400000
HANDLES = 0x20500000
DATA = 0x20600000
HEAP = 0x20c00000
STRBUF = 0x20800000
SLOTDATA = 0x20900000
MOCK = 0x20a00000
NAME = 0x20b00000
STACK = 0x10000000
STACK_TOP = 0x100f0000
RET = 0x30003000
IAT_BASE = 0x70000000

DEV_VT = DEVICE + 0x100
VB_VT = DEVICE + 0x300
TEX_VT = DEVICE + 0x400

S_CVB = STUBS + 0x00
S_CIB = STUBS + 0x10
S_REL = STUBS + 0x20
S_LOCK = STUBS + 0x30
S_UNLOCK = STUBS + 0x40
S_TEXMEM = STUBS + 0x50
S_TEXEX = STUBS + 0x60
S_CUBEEX = STUBS + 0x70
S_RESUME = STUBS + 0x80

V_42E490, V_42E4F0, V_42E850, V_42E8C0 = 0x42e490, 0x42e4f0, 0x42e850, 0x42e8c0
V_42E9C0, V_42EAC0, V_42FE20 = 0x42e9c0, 0x42eac0, 0x42fe20
V_40FD70, V_440D50, V_440D90, V_440D70 = 0x40fd70, 0x440d50, 0x440d90, 0x440d70
V_440D10, V_440D30 = 0x440d10, 0x440d30
V_4239C0, V_423CF0, V_423E30, V_423BD0 = 0x4239c0, 0x423cf0, 0x423e30, 0x423bd0
V_411940, V_411A50, V_49A650 = 0x411940, 0x411a50, 0x49a650
V_MALLOC, V_536D82, V_4021B0 = 0x580253, 0x536d82, 0x4021b0
V_TEXEX, V_CUBEEX, V_TEXMEM = 0x439406, 0x43940c, 0x439412

G_B230, G_B234, G_B22C = 0x95b230, 0x95b234, 0x95b22c
G_R957BE0, G_A540, G_A544, G_A548 = 0x957be0, 0x95a540, 0x95a544, 0x95a548
G_B254, G_B258, G_772464, G_772468 = 0x95b254, 0x95b258, 0x772464, 0x772468
G_B25C, G_955A5C, G_8A89F4, G_DEV = 0x95b25c, 0x955a5c, 0x8a89f4, 0x89bd60
G_SLOTS = 0x956d88
G_SLOT2 = G_SLOTS + 2 * 0x2c


def u32(b, o=0):
    return struct.unpack_from("<I", b, o)[0]


def s32(v):
    v &= 0xffffffff
    return v - 0x100000000 if v & 0x80000000 else v


def fnv(b):
    h = 0x811c9dc5
    for x in b:
        h = ((h ^ x) * 0x01000193) & 0xffffffff
    return h


def escape_nl(s):
    return s.replace("\n", "\\n")


class Pc:
    def __init__(self, image):
        self.image = image
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        mu = self.mu
        mu.mem_map(BASE, (len(image) + 0xfff) & ~0xfff)
        mu.mem_write(BASE, image)
        for base, size in ((BANK, 0x1000), (SYSTEM, 0x20000), (VIDEO, 0x20000),
                           (DEVICE, 0x1000), (STUBS, 0x10000), (HANDLES, 0x10000),
                           (DATA, 0x200000), (HEAP, 0x100000), (STRBUF, 0x1000),
                           (SLOTDATA, 0x10000), (MOCK, 0x1000), (NAME, 0x1000),
                           (STACK, 0x100000), (RET & ~0xfff, 0x1000),
                           (IAT_BASE, 0x10000)):
            mu.mem_map(base, size)
        # device + vtables
        self.p32(DEVICE, DEV_VT)
        self.p32(DEV_VT + 0x68, S_CVB)
        self.p32(DEV_VT + 0x6c, S_CIB)
        self.p32(VB_VT + 8, S_REL)
        self.p32(VB_VT + 0x2c, S_LOCK)
        self.p32(VB_VT + 0x30, S_UNLOCK)
        self.p32(TEX_VT + 8, S_REL)
        self.hooks = {
            S_CVB: self.h_create_vb, S_CIB: self.h_create_ib,
            S_REL: self.h_release, S_LOCK: self.h_lock, S_UNLOCK: self.h_unlock,
            S_TEXMEM: self.h_texmem, S_TEXEX: self.h_texex, S_CUBEEX: self.h_cubeex,
            S_RESUME: self.h_resume,
            V_40FD70: self.h_40fd70, V_440D50: self.h_440d50,
            V_440D90: self.h_440d90, V_440D70: self.h_440d70,
            V_440D10: self.h_440d10, V_440D30: self.h_440d30,
            V_4239C0: self.h_4239c0, V_423CF0: self.h_423cf0,
            V_423E30: self.h_423e30, V_423BD0: self.h_423bd0,
            V_411940: self.h_411940, V_411A50: self.h_411a50,
            V_49A650: self.h_49a650, V_MALLOC: self.h_malloc,
            V_536D82: self.h_536d82, V_4021B0: self.h_4021b0,
            V_TEXEX: self.h_texex, V_CUBEEX: self.h_cubeex, V_TEXMEM: self.h_texmem,
        }
        iat = u32(image, 0x596124 - BASE)
        if not (IAT_BASE <= iat < IAT_BASE + 0x10000):
            raise RuntimeError("unexpected ResumeThread IAT target %08x" % iat)
        self.hooks[iat] = self.h_resume
        for addr in self.hooks:
            mu.hook_add(UC_HOOK_CODE, self.hook, begin=addr, end=addr)
        mu.mem_write(STACK_TOP - 4, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP - 4)
        self.out = []
        self.reset()

    # ---- memory helpers
    def rd(self, addr, n):
        return bytes(self.mu.mem_read(addr, n))

    def p32(self, addr, v):
        self.mu.mem_write(addr, struct.pack("<I", v & 0xffffffff))

    def g32(self, addr):
        return u32(self.rd(addr, 4))

    def cstr(self, addr):
        if not addr:
            return "null"
        out = bytearray()
        while len(out) < 256:
            c = self.rd(addr + len(out), 1)[0]
            if not c:
                break
            out.append(c)
        return out.decode("latin1")

    def hook(self, mu, address, size, user_data):
        self.hooks[address](mu)

    def _ret_cdecl(self, mu, eax):
        esp = mu.reg_read(UC_X86_REG_ESP)
        ret = self.g32(esp)
        mu.reg_write(UC_X86_REG_EAX, eax & 0xffffffff)
        mu.reg_write(UC_X86_REG_ESP, esp + 4)
        mu.reg_write(UC_X86_REG_EIP, ret)

    def _ret_stdcall(self, mu, eax, nargs):
        esp = mu.reg_read(UC_X86_REG_ESP)
        ret = self.g32(esp)
        mu.reg_write(UC_X86_REG_EAX, eax & 0xffffffff)
        mu.reg_write(UC_X86_REG_ESP, esp + 4 + 4 * nargs)
        mu.reg_write(UC_X86_REG_EIP, ret)

    # ---- handles
    def make_handle(self, kind, size):
        hid = len(self.kinds) + 1
        self.kinds.append((kind, size))
        ptr = HANDLES + hid * 0x100
        self.p32(ptr, TEX_VT if kind == 3 else VB_VT)
        self.mu.mem_write(DATA + hid * 0x8000, b"\0" * 0x4000)
        return ptr

    def handle_id(self, ptr):
        if not ptr:
            return 0
        return (ptr - HANDLES) // 0x100

    def handle_str(self, ptr):
        return "h%d" % self.handle_id(ptr) if ptr else "0"

    # ---- device / buffer stubs
    def h_create_vb(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        a = struct.unpack("<7I", self.rd(esp + 4, 28))
        ln, usage, fvf, pool, pp, shared = a[1], a[2], a[3], a[4], a[5], a[6]
        self.vb_calls += 1
        fail = self.fail_vb_at and self.vb_calls == self.fail_vb_at
        if fail:
            if pp:
                self.p32(pp, 0)
        else:
            h = self.make_handle(1, ln)
            if pp:
                self.p32(pp, h)
        hb = self.handle_str(0 if fail else self.g32(pp))
        self.tr("CreateVB len=%u usage=%u fvf=%u pool=%d shared=%d -> %s"
                % (ln, usage, fvf, s32(pool), 1 if shared else 0, "fail" if fail else hb))
        self._ret_stdcall(mu, 0x8007000E if fail else 0, 7)

    def h_create_ib(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        a = struct.unpack("<7I", self.rd(esp + 4, 28))
        ln, usage, fmt, pool, pp, shared = a[1], a[2], a[3], a[4], a[5], a[6]
        self.ib_calls += 1
        fail = self.fail_ib_at and self.ib_calls == self.fail_ib_at
        if fail:
            if pp:
                self.p32(pp, 0)
        else:
            h = self.make_handle(2, ln)
            if pp:
                self.p32(pp, h)
        hb = self.handle_str(0 if fail else self.g32(pp))
        self.tr("CreateIB len=%u usage=%u fmt=%d pool=%d shared=%d -> %s"
                % (ln, usage, s32(fmt), s32(pool), 1 if shared else 0, "fail" if fail else hb))
        self._ret_stdcall(mu, 0x8007000E if fail else 0, 7)

    def h_release(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        this = self.g32(esp + 4)
        hid = (this - HANDLES) // 0x100
        kind = self.kinds[hid - 1][0]
        if self.move_slots_on_release:
            dest = 0x1000 if kind == 1 else 0x1040
            self.w(0x20 if kind == 1 else 0x1c, SYSTEM + dest)
            self.w(dest, this)
            self.w(0x500, 1)
            self.w(0x424, 1)
        if self.sentinel_on_release:
            self.p32(G_8A89F4, self.sentinel_on_release)
        self.tr("Release h%d kind=%d" % (hid, kind))
        self._ret_stdcall(mu, 0, 1)

    def h_lock(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        this, off, size, ppb, flags = struct.unpack("<5I", self.rd(esp + 4, 20))
        hid = (this - HANDLES) // 0x100
        if ppb:
            self.p32(ppb, DATA + hid * 0x8000)
        self.tr("Lock h%d off=%u size=%u flags=%u" % (hid, off, size, flags))
        self._ret_stdcall(mu, 0, 5)

    def h_unlock(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        this = self.g32(esp + 4)
        hid = (this - HANDLES) // 0x100
        size = self.kinds[hid - 1][1]
        h = fnv(self.rd(DATA + hid * 0x8000, size))
        if self.move_slots_on_unlock and hid == 1:
            self.mu.mem_write(SYSTEM + 0x1000, bytes(self.rd(SYSTEM + 0x240, 0x20)))
            self.mu.mem_write(SYSTEM + 0x1040, bytes(self.rd(SYSTEM + 0x200, 8)))
            self.w(0x20, SYSTEM + 0x1000)
            self.w(0x1c, SYSTEM + 0x1040)
            self.w(0x500, 1)
        self.tr("Unlock h%d size=%u hash=%08x" % (hid, size, h))
        self._ret_stdcall(mu, 0, 1)

    # ---- D3DX stubs
    def _d3dx_result(self, size, pp):
        self.tex_calls += 1
        fail = self.fail_tex_at and self.tex_calls == self.fail_tex_at
        if fail:
            if pp:
                self.p32(pp, 0)
        else:
            h = self.make_handle(3, size)
            if pp:
                self.p32(pp, h)
        hb = self.handle_str(0 if fail else self.g32(pp))
        return fail, ("fail" if fail else hb)

    def h_texmem(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        dev, data, size, pp = struct.unpack("<4I", self.rd(esp + 4, 16))
        pp0 = 1 if (pp and self.g32(pp)) else 0
        h = fnv(self.rd(data, size))
        fail, res = self._d3dx_result(size, pp)
        if self.advance_on_create:
            self.p32(G_A548, self.g32(G_A548) + 0x14)
        self.tr("TexMem data=%08x size=%u pp0=%u -> %s" % (h, size, pp0, res))
        self._ret_stdcall(mu, 0x88760B59 if fail else 0, 4)

    def h_texex(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        a = struct.unpack("<15I", self.rd(esp + 4, 60))
        data, size = a[1], a[2]
        width, height, mips, usage, fmt, pool = a[3], a[4], a[5], a[6], a[7], a[8]
        filt, mipf, key, si, pal, pp = a[9], a[10], a[11], a[12], a[13], a[14]
        h = fnv(self.rd(data, size))
        fail, res = self._d3dx_result(size, pp)
        if self.advance_on_create:
            self.p32(G_B22C, self.g32(G_B22C) + 1)
            self.p32(G_R957BE0, self.g32(G_R957BE0) + 0x14)
        self.tr("TexEx data=%08x size=%u wh=%u,%u mips=%u usage=%u fmt=%d pool=%d "
                "filter=%u mipf=%u key=%u si=%d pal=%d -> %s"
                % (h, size, width, height, mips, usage, s32(fmt), s32(pool),
                   filt, mipf, key, 1 if si else 0, 1 if pal else 0, res))
        self._ret_stdcall(mu, 0x88760B59 if fail else 0, 15)

    def h_cubeex(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        a = struct.unpack("<14I", self.rd(esp + 4, 56))
        data, size, sz, mips, usage, fmt, pool = a[1], a[2], a[3], a[4], a[5], a[6], a[7]
        filt, mipf, key, si, pal, pp = a[8], a[9], a[10], a[11], a[12], a[13]
        h = fnv(self.rd(data, size))
        fail, res = self._d3dx_result(size, pp)
        self.tr("CubeEx data=%08x size=%u sz=%u mips=%u usage=%u fmt=%d pool=%d "
                "filter=%u mipf=%u key=%u si=%d pal=%d -> %s"
                % (h, size, sz, mips, usage, s32(fmt), s32(pool),
                   filt, mipf, key, 1 if si else 0, 1 if pal else 0, res))
        self._ret_stdcall(mu, 0x88760B59 if fail else 0, 14)

    def h_resume(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        thread = self.g32(esp + 4)
        self.tr("ResumeThread %x" % thread)
        self._ret_stdcall(mu, 0, 1)

    # ---- direct callee stubs
    def off_sys(self, p):
        return (p - SYSTEM) & 0xffffffff if p else 0

    def h_40fd70(self, mu):
        # LTCG register calling convention: record in eax, material in ecx,
        # group in edx (no stack arguments).
        rec = mu.reg_read(UC_X86_REG_EAX)
        mat = mu.reg_read(UC_X86_REG_ECX)
        grp = mu.reg_read(UC_X86_REG_EDX)
        self.tr("40fd70 rec=%x mat=%x group=%x"
                % (self.off_sys(rec), self.off_sys(mat), self.off_sys(grp)))
        self._ret_cdecl(mu, 0)

    def h_440d50(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        v = s32(self.g32(esp + 4))
        self.tr("440d50 %d" % v)
        self._ret_cdecl(mu, 0)

    def h_440d90(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        p = self.g32(esp + 4)
        if not p:
            self.tr("440d90 null")
        else:
            self.tr("440d90 str=%s" % self.cstr(p))
        self._ret_cdecl(mu, 0)

    def h_440d70(self, mu):
        self.tr("440d70")
        self._ret_cdecl(mu, 0)

    def h_440d10(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        v = s32(self.g32(esp + 4))
        self.tr("440d10 %d" % v)
        self._ret_cdecl(mu, 0)

    def h_440d30(self, mu):
        self.tr("440d30")
        self._ret_cdecl(mu, 0)

    def h_4239c0(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        name, mode = struct.unpack("<2I", self.rd(esp + 4, 8))
        res = "0" if self.s_fail_open else "1111"
        self.tr("4239c0 name=%s mode=%s -> %s"
                % (self.cstr(name), self.cstr(mode), res))
        self._ret_cdecl(mu, 0 if self.s_fail_open else 0x1111)

    def classify_dst(self, p):
        if p == G_A540:
            return "hdr"
        trailer = self.g32(G_SLOT2 + 0x18)
        if trailer:
            if p == self.g32(trailer):
                return "block"
        data = self.g32(G_SLOT2 + 0x10)
        if data and p == data:
            return "data"
        return "other"

    def h_423cf0(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        dst, size, a3, handle, a5 = struct.unpack("<5I", self.rd(esp + 4, 20))
        ret = 0x2200 + self.req_counter
        self.req_counter += 1
        self.tr("423cf0 dst=%s size=%u a3=%u handle=%x a5=%u -> %x"
                % (self.classify_dst(dst), size, a3, handle, a5, ret))
        if self.mock_pos + size <= self.mock_len:
            self.mu.mem_write(dst, self.rd(MOCK + self.mock_pos, size))
            self.mock_pos += size
        self._ret_cdecl(mu, ret)

    def h_423e30(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        handle, request = struct.unpack("<2I", self.rd(esp + 4, 8))
        self.tr("423e30 handle=%x req=%x -> 1" % (handle, request))
        self._ret_cdecl(mu, 1)

    def h_423bd0(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        handle = self.g32(esp + 4)
        self.tr("423bd0 handle=%x" % handle)
        self._ret_cdecl(mu, 0)

    def h_411940(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        a, out, b, c, d = struct.unpack("<5I", self.rd(esp + 4, 20))
        self.tr("411940 size=%u b=%s c=%u d=%s"
                % (a, self.cstr(b), c, self.cstr(d)))
        self.p32(out, SLOTDATA)
        self._ret_cdecl(mu, 0)

    def h_411a50(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        p = self.g32(esp + 4)
        data = self.g32(G_SLOT2 + 0x10)
        cls = "data" if (data and p == data) else "other"
        self.tr("411a50 ptr=%s -> %d" % (cls, self.s_411a50))
        self._ret_cdecl(mu, self.s_411a50)

    def h_49a650(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        p = self.g32(esp + 4)
        trailer = self.g32(G_SLOT2 + 0x18)
        hdr = self.g32(G_SLOT2 + 4)
        if trailer and p == trailer:
            cls = "trailer"
        elif hdr and p == hdr:
            cls = "header"
        else:
            cls = "other"
        self.tr("49a650 ptr=%s" % cls)
        self._ret_cdecl(mu, 0)

    def h_malloc(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        size = self.g32(esp + 4)
        p = HEAP + self.heap_cursor
        self.heap_cursor += (size + 0xf) & ~0xf
        self._ret_cdecl(mu, p)

    def h_536d82(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        hr = self.g32(esp + 4)
        self.tr("536d82 hr=%08x" % hr)
        self.mu.mem_write(STRBUF + 0x100, b"HRESULT\0")
        self._ret_stdcall(mu, STRBUF + 0x100, 1)

    def h_4021b0(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        fmt, arg = struct.unpack("<2I", self.rd(esp + 4, 8))
        self.tr("4021b0 fmt=%s arg=%s"
                % (escape_nl(self.cstr(fmt)), self.cstr(arg)))
        self._ret_cdecl(mu, 0)

    # ---- trace / emit
    def tr(self, s):
        self.trace.append(s)

    def emit(self, s):
        self.out.append(s)

    def flush_trace(self, tag):
        for s in self.trace:
            self.out.append("%s tr %s" % (tag, s))
        self.trace = []

    # ---- reset / setup
    def reset(self):
        for base, size in ((BANK, 0x1000), (SYSTEM, 0x20000), (VIDEO, 0x20000),
                           (HANDLES, 0x10000), (DATA, 0x200000), (HEAP, 0x100000),
                           (STRBUF, 0x1000), (SLOTDATA, 0x10000), (MOCK, 0x1000),
                           (NAME, 0x1000)):
            self.mu.mem_write(base, b"\0" * size)
        self.mu.mem_write(G_SLOTS, b"\0" * (75 * 0x2c))
        self.p32(G_DEV, DEVICE)
        self.p32(G_B230, 0)
        self.p32(G_B234, 0)
        self.p32(G_B22C, 0)
        self.p32(G_R957BE0, 0)
        self.p32(G_A540, 0)
        self.p32(G_A544, 0)
        self.p32(G_A548, 0)
        self.p32(G_B254, 0)
        self.p32(G_B258, 0)
        self.p32(G_772464, 0)
        self.p32(G_772468, 0)
        self.p32(G_B25C, 0)
        self.p32(G_955A5C, 0)
        self.p32(G_8A89F4, 0)
        self.sentinel_on_release = 0
        self.move_slots_on_release = False
        self.move_slots_on_unlock = False
        self.advance_on_create = False
        self.kinds = []
        self.vb_calls = self.ib_calls = self.tex_calls = 0
        self.fail_vb_at = self.fail_ib_at = self.fail_tex_at = 0
        self.s_411a50 = self.s_fail_open = 0
        self.req_counter = 0
        self.mock_len = self.mock_pos = 0
        self.heap_cursor = 0
        self.trace = []
        self.p32(BANK + 0x08, VIDEO)
        self.p32(BANK + 0x28, BANK + 0x100)
        self.p32(BANK + 0x100, SYSTEM)

    def call(self, va, regs=None, args=()):
        mu = self.mu
        for r in (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
                  UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP):
            mu.reg_write(r, 0)
        if regs:
            for r, v in regs.items():
                mu.reg_write(r, v & 0xffffffff)
        sp = STACK_TOP - 4 - 4 * len(args)
        self.p32(sp, RET)
        for i, a in enumerate(args):
            self.p32(sp + 4 + 4 * i, a)
        mu.reg_write(UC_X86_REG_ESP, sp)
        mu.emu_start(va, RET, count=500000)
        return mu.reg_read(UC_X86_REG_EAX)

    # ---- object scenarios
    def w(self, off, v):
        self.p32(SYSTEM + off, v)

    def setup_objects(self, count):
        self.mu.mem_write(SYSTEM, b"\0" * 0x20000)
        self.mu.mem_write(VIDEO, bytes((i * 7 + 3) & 0xff for i in range(0x20000)))
        self.w(4, count)
        o = 0x18
        self.w(o + 4, 0x200)
        self.w(o + 8, 0x240)
        self.w(o + 0xc, 0x300)
        self.w(o + 0x10, 0x110)
        self.w(o + 0x14, 0x120)
        self.w(o + 0x18, 0x400)
        self.w(o + 0x1c, 0x130)
        self.w(o + 0x20, 0x140)
        self.w(o + 0x24, 0x150)
        self.w(o + 0x28, 0x160)
        self.w(o + 0x2c, 0x170)
        self.w(o + 0x30, 0x500)
        self.w(o + 0x34, 0x700)
        self.w(o + 0x38, 0x100)
        self.w(0x400 + 0x24, 2)
        self.w(0x400 + 0x2c, 2)
        self.w(0x500, 2)
        self.w(0x500 + 0x18, 0x10)
        self.w(0x500 + 0x1c, 0x20)
        self.w(0x52c, 1)
        self.w(0x52c + 0x18, 8)
        self.w(0x52c + 0x1c, 0x10)
        self.w(0x240, 0x600)
        self.w(0x240 + 4, 0x620)
        self.w(0x240 + 16, 0x640)
        self.w(0x600 + 4, 0x40)
        self.w(0x620 + 4, 0x60)
        self.w(0x640 + 4, 0x80)
        self.w(0x200, 0x660)
        self.w(0x200 + 4, 0x680)
        self.w(0x660 + 4, 0x100)
        self.w(0x680 + 4, 0x120)
        if count > 1:
            o1 = 0x18 + 0x3c
            self.w(o1 + 4, 0x2c0)
            self.w(o1 + 8, 0x280)
            self.w(o1 + 0xc, 0x380)
            self.w(o1 + 0x10, 0x180)
            self.w(o1 + 0x14, 0x190)
            self.w(o1 + 0x18, 0x430)
            self.w(o1 + 0x30, 0x580)
            self.w(o1 + 0x34, 0x800)
            self.w(o1 + 0x38, 0x1a0)
            self.w(0x430 + 0x24, 1)
            self.w(0x430 + 0x2c, 1)
            self.w(0x580, 1)
            self.w(0x580 + 0x18, 8)
            self.w(0x580 + 0x1c, 0x10)
            self.w(0x280, 0x6a0)
            self.w(0x6a0 + 4, 0x90)
            self.w(0x2c0, 0x6c0)
            self.w(0x6c0 + 4, 0x140)

    def slot_handle(self, obj, field, idx):
        table = self.g32(obj + field)
        entry = self.g32(table + idx * 4)
        return self.handle_id(entry)

    def dump_obj_slots(self, tag, count):
        o0 = SYSTEM + 0x18
        o1 = o0 + 0x3c
        if count > 1:
            self.emit("%s slots o0v=%d,%d,%d o0i=%d,%d o1v=%d o1i=%d" % (
                tag, self.slot_handle(o0, 8, 0), self.slot_handle(o0, 8, 1),
                self.slot_handle(o0, 8, 4), self.slot_handle(o0, 4, 0),
                self.slot_handle(o0, 4, 1), self.slot_handle(o1, 8, 0),
                self.slot_handle(o1, 4, 0)))
        else:
            self.emit("%s slots o0v=%d,%d,%d o0i=%d,%d" % (
                tag, self.slot_handle(o0, 8, 0), self.slot_handle(o0, 8, 1),
                self.slot_handle(o0, 8, 4), self.slot_handle(o0, 4, 0),
                self.slot_handle(o0, 4, 1)))

    def dump_reloc(self, tag, idx, objoff):
        vals = []
        for i in range(14):
            v = self.g32(SYSTEM + objoff + 4 + i * 4)
            vals.append("%x" % self.off_sys(v))
        self.emit("%s reloc o%d=%s" % (tag, idx, ",".join(vals)))

    def scenario_obj_basic(self):
        self.reset()
        self.setup_objects(2)
        self.p32(G_B230, 0xdead)
        self.p32(G_B234, 0xbeef)
        self.call(V_42E490, regs={UC_X86_REG_EAX: BANK})
        self.emit("obj-basic 42e490 b230=%u b234=%u count=%u tbl=%x hdr=%x sys=%d tr=%d" % (
            self.g32(G_B230), self.g32(G_B234), self.g32(BANK + 0xc),
            self.off_sys(self.g32(BANK + 0x20)), self.off_sys(self.g32(SYSTEM + 0x14)),
            1 if self.g32(BANK) == SYSTEM else 0,
            1 if self.g32(BANK + 0x24) == 0 else 0))
        for i in range(5):
            r = self.call(V_42E4F0, args=[BANK]) & 0xff
            self.emit("obj-basic 42e4f0[%d] ret=%d b230=%u b234=%u"
                      % (i + 1, r, self.g32(G_B230), self.g32(G_B234)))
            self.flush_trace("obj-basic")
            if r:
                break
        self.dump_obj_slots("obj-basic", 2)
        self.dump_reloc("obj-basic", 0, 0x18)
        self.dump_reloc("obj-basic", 1, 0x18 + 0x3c)
        self.call(V_42E9C0, regs={UC_X86_REG_ECX: 2}, args=[BANK])
        self.flush_trace("obj-basic")
        self.dump_obj_slots("obj-basic after-release", 2)
        self.emit("obj-basic after-release tbl=%d" % (1 if self.g32(BANK + 0x20) == 0 else 0))
        self.p32(G_B230, 2)
        self.p32(G_B234, 0x500)
        r = self.call(V_42E4F0, args=[BANK]) & 0xff
        self.emit("obj-basic early ret=%d b230=%u b234=%u"
                  % (r, self.g32(G_B230), self.g32(G_B234)))

    def scenario_obj_unlock(self):
        self.reset()
        self.setup_objects(1)
        self.call(V_42E490, regs={UC_X86_REG_EAX: BANK})
        self.move_slots_on_unlock = True
        self.call(V_42E4F0, args=[BANK])
        self.flush_trace("obj-unlock")
        self.emit("obj-unlock old=%d new=%d" % (
            self.g32(SYSTEM + 0x240) == 0x600, self.g32(SYSTEM + 0x1000) != 0x600))

    def scenario_obj_move(self):
        self.reset()
        self.setup_objects(1)
        self.call(V_42E490, regs={UC_X86_REG_EAX: BANK})
        self.call(V_42E4F0, args=[BANK])
        self.flush_trace("obj-move")
        self.move_slots_on_release = True
        self.call(V_42E9C0, regs={UC_X86_REG_ECX: 1}, args=[BANK])
        self.flush_trace("obj-move")
        self.emit("obj-move old=%d,%d new=%d,%d" % tuple(
            self.g32(SYSTEM + off) != 0 for off in (0x240, 0x200, 0x1000, 0x1040)))

    def scenario_obj_fail(self):
        self.reset()
        self.fail_vb_at = 2
        self.fail_ib_at = 2
        self.setup_objects(2)
        self.call(V_42E490, regs={UC_X86_REG_EAX: BANK})
        for i in range(5):
            r = self.call(V_42E4F0, args=[BANK]) & 0xff
            self.emit("obj-fail 42e4f0[%d] ret=%d b230=%u b234=%u"
                      % (i + 1, r, self.g32(G_B230), self.g32(G_B234)))
            self.flush_trace("obj-fail")
            if r:
                break
        self.dump_obj_slots("obj-fail", 2)
        self.call(V_42E9C0, regs={UC_X86_REG_ECX: 1}, args=[BANK])
        self.flush_trace("obj-fail")
        self.dump_obj_slots("obj-fail after-release1", 2)
        self.emit("obj-fail after-release1 tbl=%d"
                  % (1 if self.g32(BANK + 0x20) == 0 else 0))

    # ---- texture scenarios
    def setup_textures(self, count, cube0):
        self.mu.mem_write(SYSTEM, b"\0" * 0x20000)
        self.mu.mem_write(VIDEO, bytes((i * 11 + 5) & 0xff for i in range(0x20000)))
        self.w(8, count)
        self.p32(G_B234, 0x900)
        self.p32(G_B22C, 0xcccc)
        self.p32(G_R957BE0, 0)
        self.p32(BANK, SYSTEM)
        self.p32(BANK + 8, VIDEO)
        self.p32(BANK + 0x24, 0)
        self.p32(BANK + 4, 0)
        rec = 0x900 + count * 4 + 4 + 0xc
        self.w(rec + 4, 0x100)
        self.w(rec + 0x10, 0x40)
        self.p32(VIDEO + 0x100 + 0x70, 1 if cube0 else 0)
        self.p32(VIDEO + 0x200 + 0x70, 0)
        self.p32(VIDEO + 0x300 + 0x70, 0)
        if count > 1:
            self.w(rec + 0x14 + 4, 0x200)
            self.w(rec + 0x14 + 0x10, 0x30)
        if count > 2:
            self.w(rec + 0x28 + 4, 0x300)
            self.w(rec + 0x28 + 0x10, 0x20)

    def dump_tex_entries(self, tag, entries, count):
        vals = [self.handle_id(self.g32(entries + i * 4)) for i in range(count)]
        self.emit("%s entries=%s" % (tag, ",".join(str(v) for v in vals)))

    def scenario_tex_cursor(self):
        self.reset()
        self.setup_textures(3, 0)
        self.p32(BANK, SYSTEM + 0x1000)
        self.w(0x1008, 2)
        self.call(V_42E850, regs={UC_X86_REG_EAX: BANK})
        self.emit("tex-cursor start=%x" % self.off_sys(self.g32(G_R957BE0)))
        self.p32(BANK, SYSTEM)
        self.p32(G_B234, 0x900)
        self.call(V_42E850, regs={UC_X86_REG_EAX: BANK})
        self.advance_on_create = True
        result = self.call(V_42E8C0, regs={UC_X86_REG_EDI: BANK}) & 0xff
        self.flush_trace("tex-cursor")
        self.emit("tex-cursor ret=%d index=%u record=%x" % (
            result, self.g32(G_B22C), self.off_sys(self.g32(G_R957BE0))))
        self.dump_tex_entries("tex-cursor", self.g32(self.g32(BANK + 0x24)), 3)

    def scenario_tex_basic(self):
        self.reset()
        self.setup_textures(3, 1)
        self.call(V_42E850, regs={UC_X86_REG_EAX: BANK})
        tbl = self.g32(BANK + 0x24)
        self.emit("tex-basic 42e850 tbl=%x first=%x b234=%u rec=%x r957=%x b22c=%u" % (
            self.off_sys(tbl), self.off_sys(self.g32(tbl)), self.g32(G_B234),
            self.off_sys(self.g32(BANK + 4)), self.off_sys(self.g32(G_R957BE0)),
            self.g32(G_B22C)))
        for i in range(5):
            r = self.call(V_42E8C0, regs={UC_X86_REG_EDI: BANK}) & 0xff
            self.emit("tex-basic 42e8c0[%d] ret=%d b22c=%u r957=%x"
                      % (i + 1, r, self.g32(G_B22C), self.off_sys(self.g32(G_R957BE0))))
            self.flush_trace("tex-basic")
            if r:
                break
        entries = self.g32(tbl)
        self.dump_tex_entries("tex-basic", entries, 3)
        self.call(V_42EAC0, regs={UC_X86_REG_EBX: 3}, args=[BANK])
        self.flush_trace("tex-basic")
        self.dump_tex_entries("tex-basic after-release", entries, 3)
        self.emit("tex-basic after-release tbl=%d"
                  % (1 if self.g32(BANK + 0x24) == 0 else 0))

    def scenario_tex_fail(self):
        self.reset()
        self.fail_tex_at = 1
        self.setup_textures(1, 0)
        self.call(V_42E850, regs={UC_X86_REG_EAX: BANK})
        for i in range(3):
            r = self.call(V_42E8C0, regs={UC_X86_REG_EDI: BANK}) & 0xff
            self.emit("tex-fail 42e8c0[%d] ret=%d b22c=%u r957=%x"
                      % (i + 1, r, self.g32(G_B22C), self.off_sys(self.g32(G_R957BE0))))
            self.flush_trace("tex-fail")
            if r:
                break
        tbl = self.g32(BANK + 0x24)
        self.dump_tex_entries("tex-fail", self.g32(tbl), 1)

    def scenario_tex_sentinel(self, tag, change):
        self.reset()
        self.setup_textures(3, 1)
        self.call(V_42E850, regs={UC_X86_REG_EAX: BANK})
        for i in range(5):
            r = self.call(V_42E8C0, regs={UC_X86_REG_EDI: BANK}) & 0xff
            self.flush_trace(tag)
            if r:
                break
        tbl = self.g32(BANK + 0x24)
        entries = self.g32(tbl)
        self.p32(G_8A89F4, 0x7777)
        self.p32(entries + 4, 0 if change else 0x7777)
        if change:
            self.sentinel_on_release = self.g32(entries + 8)
        self.call(V_42EAC0, regs={UC_X86_REG_EBX: 3}, args=[BANK])
        self.flush_trace(tag)
        e1 = -1 if self.g32(entries + 4) == 0x7777 else self.handle_id(self.g32(entries + 4))
        self.emit(tag + " e0=%d e1=%d e2=%d" % (
            self.handle_id(self.g32(entries)), e1,
            self.handle_id(self.g32(entries + 8))))

    # ---- stream scenarios
    def build_mock_file(self):
        self.mu.mem_write(MOCK, b"\0" * 0x1000)
        S, T = 0x100, 0x40
        self.p32(MOCK, S)
        self.p32(MOCK + 4, T)
        blk = MOCK + 8
        self.p32(blk + 0x04, 0x20)
        self.p32(blk + 0x08, 2)
        self.p32(blk + 0x10, 1)
        self.p32(blk + 0x14, 0x80)
        self.p32(blk + 0x1c, 0x90)
        self.p32(blk + 0x84, 0x50)
        rec = blk + 0x2c
        self.p32(rec + 0x04, 0x10)
        self.mu.mem_write(rec + 0x0d, b"\x0c")
        self.p32(rec + 0x10, 0x20)
        rec1 = rec + 0x14
        self.p32(rec1 + 0x04, 0x20)
        self.mu.mem_write(rec1 + 0x0d, b"\0")
        self.p32(rec1 + 0x10, 0x10)
        dat = MOCK + 8 + S
        self.mu.mem_write(dat, bytes((i * 13 + 7) & 0xff for i in range(T)))
        self.mock_len = 8 + S + T
        self.mock_pos = 0

    def setup_stream(self):
        self.mu.mem_write(SLOTDATA, b"\0" * 0x10000)
        self.mu.mem_write(G_SLOTS, b"\0" * (75 * 0x2c))
        self.p32(G_SLOT2 + 0x28, 5)
        self.p32(G_B254, 1)
        self.p32(G_B258, 0)
        self.p32(G_772464, 0)
        self.p32(G_772468, 0)
        self.p32(G_B25C, 0)
        self.p32(G_A548, 0)
        self.p32(G_A540, 0)
        self.p32(G_A544, 0)
        self.p32(G_955A5C, 0x1234)
        self.mu.mem_write(NAME, b"bank2\0")
        self.build_mock_file()

    def stream_dump(self, tag, call, ret):
        state = self.g32(G_B254)
        b258 = self.g32(G_B258)
        r464 = self.g32(G_772464)
        r468 = self.g32(G_772468)
        status = self.g32(G_SLOT2)
        sstate = s32(self.g32(G_SLOT2 + 0x14))
        trailer = self.g32(G_SLOT2 + 0x18)
        block = self.g32(trailer) if trailer else 0
        hdr = self.g32(G_SLOT2 + 4)
        data = self.g32(G_SLOT2 + 0x10)
        tbl = self.g32(G_SLOT2 + 8)
        line = ("%s call%d ret=%d state=%u b258=%x r464=%x r468=%x status=%u "
                "sstate=%d blk=%d hdr=%d data=%d tbl=%d" % (
                    tag, call, ret, state, b258, r464, r468, status, sstate,
                    1 if trailer else 0, 1 if hdr else 0,
                    1 if data else 0, 1 if tbl else 0))
        if block and hdr:
            rec = self.g32(G_SLOT2 + 0xc)
            cur = self.g32(G_A548)
            line += " rel hdr=%x rec=%x tbl=%x cur=%x" % (
                (hdr - block) & 0xffffffff, (rec - block) & 0xffffffff,
                (tbl - block) & 0xffffffff, (cur - block) & 0xffffffff)
        self.emit(line)

    def stream_block_dump(self, tag, call):
        trailer = self.g32(G_SLOT2 + 0x18)
        block = self.g32(trailer) if trailer else 0
        tbl = self.g32(G_SLOT2 + 8)
        if not block or not tbl:
            return
        b4 = self.g32(block + 4)
        b8 = self.g32(block + 8)
        b10 = self.g32(block + 0x10)
        b14 = self.g32(block + 0x14)
        b1c = self.g32(block + 0x1c)
        ent = self.g32(block + 0x84)
        s0 = self.g32(tbl)
        s1 = self.g32(tbl + 4)
        self.emit("%s call%d blk b4=%x b8=%u b10=%u b14=%x b1c=%x ent=%x slots=%d,%d" % (
            tag, call, b4, b8, b10, (b14 - block) & 0xffffffff,
            (b1c - block) & 0xffffffff, (ent - block) & 0xffffffff,
            self.handle_id(s0), self.handle_id(s1)))

    def run_stream(self, tag, failtex, s411a50, advance=False):
        self.reset()
        self.setup_stream()
        self.advance_on_create = advance
        self.fail_tex_at = failtex
        self.s_411a50 = s411a50
        for c in range(1, 7):
            r = s32(self.call(V_42FE20, regs={UC_X86_REG_EAX: 2, UC_X86_REG_ECX: NAME}))
            self.stream_dump(tag, c, r)
            self.flush_trace(tag)
            if c >= 4:
                self.stream_block_dump(tag, c)

    def run(self):
        self.out = []
        self.scenario_obj_basic()
        self.scenario_obj_fail()
        self.scenario_obj_move()
        self.scenario_obj_unlock()
        self.scenario_tex_basic()
        self.scenario_tex_cursor()
        self.scenario_tex_fail()
        self.scenario_tex_sentinel("tex-sentinel", False)
        self.scenario_tex_sentinel("tex-change", True)
        self.run_stream("stream-basic", 0, 0)
        self.run_stream("stream-advance", 0, 0, True)
        self.run_stream("stream-failtex", 1, 0)
        self.run_stream("stream-clear", 0, 1)
        return self.out


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--image", required=True, help="unpacked memory image (0x590000 bytes)")
    ap.add_argument("--runner", required=True, help="native pmt_loader_runner executable")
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
    print("pmt loader: %d lines, 0 mismatches (13 scenarios)" % len(expected))
    return 0


if __name__ == "__main__":
    sys.exit(main())
