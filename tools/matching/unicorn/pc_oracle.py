"""Unicorn oracle for the PC drift-transition routines.

Executes the original function bytes from the unpacked Steam memory image
(image base 0x400000) against synthetic event/work/params buffers, stubbing
only the two platform calls made by SlipAngleCtrl.  The x87 control word is
installed as 0x007F (24-bit precision, all exceptions masked), matching the
game's Direct3D 9 FPU mode; without it the rear-grip curve helper differs by
1 ulp.

Address convention: VA = RVA + 0x400000, as in tools/matching/data/functions.csv.

Routines covered:
  0x4A3260  rear-grip curve helper
  0x4A2FA0  RearGripCtrl
  0x4A3310  SlipAngleCtrl
  0x4A3950  CorneringCtrl
"""
import hashlib
import struct
import sys
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE, UcError
from unicorn.x86_const import *

# SHA-256 of the memory image reconstructed by unpack_image.py from the
# Steam build OR2006C2C.EXE (sha256 4876712f...fec1).  Not committed.
KNOWN_IMAGE_SHA256 = "9c44ba7d7bb370bf1b0cbeb5c69c51f9aa147598f589ab1150ce852f6f934d3b"
BASE = 0x400000
EVENT = 0x20000000
WORK = 0x20002000
PARAMS = 0x20004000
STACK = 0x10000000
STACK_TOP = 0x100f0000
TRAMP = 0x30000000
STUB_DATA = 0x30002000
RET = 0x30003000
PAGE = 0x1000

import math

def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]

MULT_ORDER = [
    [(3,12),(0,0),(2,8),(1,4)],
    [(1,5),(3,13),(2,9),(0,1)],
    [(3,14),(0,2),(2,10),(1,6)],
    [(3,15),(2,11),(0,3),(1,7)],
    [(7,12),(4,0),(5,4),(6,8)],
    [(6,9),(7,13),(5,5),(4,1)],
    [(5,6),(7,14),(4,2),(6,10)],
    [(5,7),(7,15),(6,11),(4,3)],
    [(11,12),(8,0),(9,4),(10,8)],
    [(11,13),(10,9),(9,5),(8,1)],
    [(9,6),(8,2),(11,14),(10,10)],
    [(11,15),(10,11),(9,7),(8,3)],
    [(15,12),(14,8),(12,0),(13,4)],
    [(15,13),(13,5),(14,9),(12,1)],
    [(14,10),(13,6),(12,2),(15,14)],
    [(15,15),(13,7),(12,3),(14,11)],
]

def align(n):
    return (n + PAGE - 1) & ~(PAGE - 1)

def load_image(path, expected_sha256=KNOWN_IMAGE_SHA256):
    data = open(path, "rb").read()
    digest = hashlib.sha256(data).hexdigest()
    if expected_sha256 and digest != expected_sha256:
        raise SystemExit(
            "image %s has sha256 %s, expected %s (pass --skip-hash-check to override)"
            % (path, digest, expected_sha256))
    return data


class Oracle:
    def __init__(self, image=None, image_path=None, skip_hash_check=False):
        if image is None:
            if image_path is None:
                raise ValueError("Oracle needs image bytes or image_path")
            image = load_image(image_path, None if skip_hash_check else KNOWN_IMAGE_SHA256)
        self.image = image
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        mu = self.mu
        mu.mem_map(BASE, align(len(image)))
        mu.mem_write(BASE, image)
        mu.mem_map(EVENT, 0x10000)
        mu.mem_map(STACK, 0x100000)
        mu.mem_map(TRAMP, 0x10000)
        # Trampoline A: mov eax, [STUB_DATA]; ret
        mu.mem_write(TRAMP, b"\xa1" + struct.pack("<I", STUB_DATA) + b"\xc3")
        # Trampoline B: fld dword ptr [STUB_DATA+4]; ret
        mu.mem_write(TRAMP + 0x10, b"\xd9\x05" + struct.pack("<I", STUB_DATA + 4) + b"\xc3")
        # Patch call 0x4a3544 -> 0x55a930 and 0x4a354d -> 0x46c470
        self._patch_call(0x4a3544, TRAMP)
        self._patch_call(0x4a354d, TRAMP + 0x10)
        # RearGripCtrl volume readers: 4 trampolines returning ints from
        # STUB_DATA+0x20, +0x24, +0x28, +0x2c.
        for k, site in enumerate((0x4a2fa5, 0x4a2fae, 0x4a2fb7, 0x4a2fc0)):
            tramp = TRAMP + 0x20 + 0x10 * k
            self.mu.mem_write(tramp, b"\xa1" + struct.pack("<I", STUB_DATA + 0x20 + 4 * k) + b"\xc3")
            self._patch_call(site, tramp)
        # x87 control word: the game runs with 0x007F (24-bit precision, all
        # exceptions masked). Install it through a fldcw snippet.
        mu.mem_write(STUB_DATA + 0x100, struct.pack("<H", 0x007F))
        mu.mem_write(TRAMP + 0x100, b"\xd9\x2d" + struct.pack("<I", STUB_DATA + 0x100) + b"\xc3")
        mu.mem_write(STACK_TOP, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.emu_start(TRAMP + 0x100, RET, count=100)
        self.matrix_base = 0x20010000
        mu.mem_map(self.matrix_base, 0x10000)
        self._install_d3dx_hooks()

    # --- D3DX9 imports used by the matrix stack (stdcall, 3 args) ---
    def _install_d3dx_hooks(self):
        for thunk in (0x439394, 0x4393d6, 0x4393e2):
            self.mu.hook_add(UC_HOOK_CODE, self._d3dx_hook, begin=thunk, end=thunk)

    def _d3dx_hook(self, mu, addr, size, user):
        esp = mu.reg_read(UC_X86_REG_ESP)
        a0, a1, a2 = struct.unpack("<III", mu.mem_read(esp + 4, 12))
        if addr == 0x439394:      # D3DXMatrixMultiply(out, a, b)
            fa = struct.unpack("<16f", mu.mem_read(a1, 64))
            fb = struct.unpack("<16f", mu.mem_read(a2, 64))
            r = []
            for e in range(16):
                o = MULT_ORDER[e]
                p0 = f32(fa[o[0][0]] * fb[o[0][1]])
                p1 = f32(fa[o[1][0]] * fb[o[1][1]])
                p2 = f32(fa[o[2][0]] * fb[o[2][1]])
                p3 = f32(fa[o[3][0]] * fb[o[3][1]])
                r.append(f32(f32(f32(p0 + p1) + p2) + p3))
            mu.mem_write(a0, struct.pack("<16f", *r))
        elif addr == 0x4393d6:    # D3DXMatrixRotationAxis(out, pV, angle)
            x, y, z = struct.unpack("<3f", mu.mem_read(a1, 12))
            angle = struct.unpack("<f", struct.pack("<I", a2))[0]
            sq = f32(f32(f32(x * x) + f32(y * y)) + f32(z * z))
            eps = 1.1920928955078125e-7
            if not (math.isfinite(sq) and abs(f32(sq - 1.0)) <= eps):
                if not (sq > 1.1754943508222875e-38):
                    x = y = z = 0.0
                else:
                    inv = f32(1.0 / f32(math.sqrt(sq)))
                    x = f32(inv * x); y = f32(inv * y); z = f32(inv * z)
            sn = f32(math.sin(angle)); cs = f32(math.cos(angle))
            tf = f32(1.0 - cs)
            txy = f32(f32(y * x) * tf)
            yzT = f32(f32(y * z) * tf); zxT = f32(f32(z * x) * tf)
            zs = f32(z * sn); ys = f32(y * sn); ys_sp = f32(ys); xs = f32(x * sn)
            r = [0.0] * 16
            r[0] = f32(f32(f32(x * x) * tf) + cs)
            r[1] = f32(txy + zs)
            r[2] = f32(zxT - ys)
            r[4] = f32(txy - zs)
            r[5] = f32(f32(f32(y * y) * tf) + cs)
            r[6] = f32(yzT + xs)
            r[8] = f32(ys_sp + zxT)
            r[9] = f32(yzT - xs)
            r[10] = f32(f32(f32(z * z) * tf) + cs)
            r[15] = 1.0
            mu.mem_write(a0, struct.pack("<16f", *r))
        elif addr == 0x4393e2:    # D3DXVec3TransformNormal(out, pV, pM)
            px, py, pz = struct.unpack("<3f", mu.mem_read(a1, 12))
            m = struct.unpack("<16f", mu.mem_read(a2, 64))
            ox = f32(f32(f32(pz * m[8]) + f32(py * m[4])) + f32(px * m[0]))
            oy = f32(f32(f32(pz * m[9]) + f32(py * m[5])) + f32(px * m[1]))
            oz = f32(f32(f32(pz * m[10]) + f32(py * m[6])) + f32(px * m[2]))
            mu.mem_write(a0, struct.pack("<3f", ox, oy, oz))
        mu.reg_write(UC_X86_REG_EAX, a0)
        ret = struct.unpack("<I", mu.mem_read(esp, 4))[0]
        mu.reg_write(UC_X86_REG_ESP, esp + 16)
        mu.reg_write(UC_X86_REG_EIP, ret)

    def run_cornering(self, event, work, params, matrix=None, depth=0, capacity=32):
        mu = self.mu
        ev = bytearray(0x1000); ev[:len(event)] = event
        wk = bytearray(0x1000); wk[:len(work)] = work
        pa = bytearray(0x4000); pa[:len(params)] = params
        struct.pack_into("<I", ev, 0x2b4, PARAMS)
        mu.mem_write(EVENT, bytes(ev))
        mu.mem_write(WORK, bytes(wk))
        mu.mem_write(PARAMS, bytes(pa))
        if matrix is not None:
            mu.mem_write(self.matrix_base, matrix)
        else:
            mu.mem_write(self.matrix_base, struct.pack("<16f", *([0.0] * 16)))
        mu.mem_write(self.matrix_base + 64, b"\x00" * 64)
        mu.mem_write(0x89b564, struct.pack("<I", self.matrix_base))
        mu.mem_write(0x89b568, struct.pack("<i", depth))
        mu.mem_write(0x89b56c, struct.pack("<i", capacity))
        mu.mem_write(STACK_TOP, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_ECX, EVENT)
        mu.reg_write(UC_X86_REG_EAX, WORK)
        mu.emu_start(0x4a3950, RET, count=2000000)
        out_e = bytes(mu.mem_read(EVENT, len(ev)))
        out_w = bytes(mu.mem_read(WORK, len(wk)))
        cur, depth, cap = struct.unpack("<Iii", mu.mem_read(0x89b564, 12))
        st = (depth, cap, cur)
        arena = bytes(mu.mem_read(self.matrix_base, 64 * 2))
        return out_e, out_w, st, arena

    def _patch_call(self, site, target):
        rel = (target - (site + 5)) & 0xffffffff
        self.mu.mem_write(site, b"\xe8" + struct.pack("<I", rel))

    def run_slip(self, event, work, params, gate=0, assist=0.0):
        mu = self.mu
        ev = bytearray(0x1000); ev[:len(event)] = event
        wk = bytearray(0x1000); wk[:len(work)] = work
        pa = bytearray(0x4000); pa[:len(params)] = params
        struct.pack_into("<I", ev, 0x2b4, PARAMS)
        mu.mem_write(EVENT, bytes(ev))
        mu.mem_write(WORK, bytes(wk))
        mu.mem_write(PARAMS, bytes(pa))
        mu.mem_write(STUB_DATA, struct.pack("<I", gate) + struct.pack("<f", assist))
        # stack: return address
        mu.mem_write(STACK_TOP, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_ESI, EVENT)
        mu.reg_write(UC_X86_REG_ECX, WORK)
        mu.emu_start(0x4a3310, RET, count=2000000)
        out_e = mu.mem_read(EVENT, len(ev))
        out_w = mu.mem_read(WORK, len(wk))
        return bytes(out_e), bytes(out_w)

    def run_rear_grip_ctrl(self, event, work, params, v1, v2, o1, o2):
        mu = self.mu
        ev = bytearray(0x1000); ev[:len(event)] = event
        wk = bytearray(0x1000); wk[:len(work)] = work
        pa = bytearray(0x4000); pa[:len(params)] = params
        struct.pack_into("<I", ev, 0x2b4, PARAMS)
        mu.mem_write(EVENT, bytes(ev))
        mu.mem_write(WORK, bytes(wk))
        mu.mem_write(PARAMS, bytes(pa))
        # 720(1)=v1, 720(2)=v2, 750(1)=o1, 750(2)=o2
        mu.mem_write(STUB_DATA + 0x20, struct.pack("<4i", v1, v2, o1, o2))
        mu.mem_write(STACK_TOP, struct.pack("<II", RET, WORK))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_ESI, EVENT)
        mu.emu_start(0x4a2fa0, RET, count=2000000)
        return bytes(mu.mem_read(EVENT, len(ev))), bytes(mu.mem_read(WORK, len(wk)))

    def run_rear_grip_curve(self, event, params, index):
        mu = self.mu
        ev = bytearray(0x1000); ev[:len(event)] = event
        pa = bytearray(0x4000); pa[:len(params)] = params
        struct.pack_into("<I", ev, 0x2b4, PARAMS)
        mu.mem_write(EVENT, bytes(ev))
        mu.mem_write(PARAMS, bytes(pa))
        mu.mem_write(STACK_TOP, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_EAX, EVENT)
        mu.reg_write(UC_X86_REG_EDX, index & 0xffffffff)
        mu.emu_start(0x4a3260, RET, count=2000000)
        bits = mu.reg_read(UC_X86_REG_XMM0) & 0xffffffff
        return struct.unpack("<f", struct.pack("<I", bits))[0]

