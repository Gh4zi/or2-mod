"""Unicorn oracle helpers for collision-response routines (Batch 3).

Imports the base Oracle (image mapping, x87 control word, D3DX hooks) from
pc_oracle.py and adds runners for:

  0x4A47F0  set_collision_timer
  0x503380  calc_rebound_heading
  0x5033F0  calc_rebound_heading_float
  0x487790  pc_direction_xz
  0x4A63C0  contact_matrix
  0x4A65C0  maximum_velocity_check
  0x5034C0  calc_wall_impact_angle

Address convention: VA = RVA + 0x400000 (same as pc_oracle.py).
"""
import math
import struct
import sys

from pc_oracle import (
    Oracle, EVENT, WORK, STACK_TOP, TRAMP, STUB_DATA, RET, f32,
)
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import *

ARENA = 0x20010000
G_MAT_CUR = 0x89B564
G_MAT_DEPTH = 0x89B568
G_MAT_CAP = 0x89B56C
G_LEVEL = 0x7DE418
STOP = 0x30004000
OUT_A = WORK + 0x800
OUT_B = WORK + 0x804


def _r24(x):
    """Round a Python float to 24-bit mantissa (x87 0x007F precision)."""
    if not math.isfinite(x) or x == 0.0:
        return x
    m, e = math.frexp(x)
    q = round(m * (1 << 24))
    if q == (1 << 24):
        q >>= 1
        e += 1
    return math.ldexp(q / float(1 << 24), e)


class CollisionOracle(Oracle):
    def __init__(self, image=None, image_path=None, skip_hash_check=False):
        super().__init__(image=image, image_path=image_path,
                         skip_hash_check=skip_hash_check)
        self.mu.hook_add(UC_HOOK_CODE, self._normalize_hook,
                         begin=0x4393E8, end=0x4393E8)

    def _normalize_hook(self, mu, addr, size, user):
        # D3DXVec3Normalize(out, v), stdcall 2 args, generic x87 path.
        esp = mu.reg_read(UC_X86_REG_ESP)
        out, vin = struct.unpack("<II", mu.mem_read(esp + 4, 8))
        x, y, z = struct.unpack("<3f", mu.mem_read(vin, 12))
        sq = _r24(_r24(_r24(x * x) + _r24(y * y)) + _r24(z * z))
        try:
            sqf = f32(sq)
        except OverflowError:
            sqf = math.copysign(math.inf, sq)
        eps = 1.1920928955078125e-7
        if math.isfinite(sqf) and abs(f32(sqf - 1.0)) <= eps:
            r = (x, y, z)
        elif not (sqf > 1.1754943508222875e-38):
            r = (0.0, 0.0, 0.0)
        else:
            inv = f32(1.0 / f32(_r24(math.sqrt(sqf))))
            r = (f32(inv * x), f32(inv * y), f32(inv * z))
        mu.mem_write(out, struct.pack("<3f", *r))
        mu.reg_write(UC_X86_REG_EAX, out)
        ret = struct.unpack("<I", mu.mem_read(esp, 4))[0]
        mu.reg_write(UC_X86_REG_ESP, esp + 12)
        mu.reg_write(UC_X86_REG_EIP, ret)

    def _set_matrix_globals(self, current, depth=0, capacity=32):
        mu = self.mu
        mu.mem_write(G_MAT_CUR, struct.pack("<I", current))
        mu.mem_write(G_MAT_DEPTH, struct.pack("<i", depth))
        mu.mem_write(G_MAT_CAP, struct.pack("<i", capacity))

    def _write_ev(self, event):
        ev = bytearray(0x1000)
        ev[:len(event)] = event
        self.mu.mem_write(EVENT, bytes(ev))

    def _write_wk(self, work):
        wk = bytearray(0x1000)
        wk[:len(work)] = work
        self.mu.mem_write(WORK, bytes(wk))

    def run_timer(self, event, mode, level):
        mu = self.mu
        self._write_ev(event)
        mu.mem_write(G_LEVEL, struct.pack("<B", level & 0xFF))
        mu.mem_write(STACK_TOP, struct.pack("<IIII", RET, EVENT,
                                            mode & 0xFFFFFFFF, level & 0xFF))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.emu_start(0x4A47F0, RET, count=200000)
        return bytes(mu.mem_read(EVENT, 0x1000))

    def run_rebound_heading(self, event, difference):
        mu = self.mu
        self._write_ev(event)
        mu.mem_write(STACK_TOP, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_ESI, EVENT)
        mu.reg_write(UC_X86_REG_EAX, difference & 0xFFFFFFFF)
        mu.emu_start(0x503380, RET, count=200000)
        return bytes(mu.mem_read(EVENT, 0x1000))

    def run_rebound_heading_float(self, event, difference):
        mu = self.mu
        self._write_ev(event)
        mu.mem_write(STACK_TOP, struct.pack("<II", RET, difference & 0xFFFFFFFF))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_ESI, EVENT)
        mu.reg_write(UC_X86_REG_EAX, difference & 0xFFFFFFFF)
        mu.emu_start(0x5033F0, RET, count=200000)
        return bytes(mu.mem_read(EVENT, 0x1000))

    def run_direction_xz(self, ax, az, bx, bz):
        mu = self.mu
        bits = lambda v: struct.unpack("<I", struct.pack("<f", v))[0]
        mu.mem_write(OUT_A, b"\x00" * 8)
        mu.mem_write(STACK_TOP, struct.pack(
            "<IIIIIII", RET, bits(ax), bits(az), bits(bx), bits(bz), OUT_A, OUT_B))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.emu_start(0x487790, RET, count=200000)
        x = struct.unpack("<f", mu.mem_read(OUT_A, 4))[0]
        z = struct.unpack("<f", mu.mem_read(OUT_B, 4))[0]
        return x, z

    def run_contact_matrix(self, work):
        mu = self.mu
        self._write_wk(work)
        mu.mem_write(ARENA, b"\x00" * 0x1000)
        self._set_matrix_globals(ARENA, 0, 32)
        mu.mem_write(STACK_TOP, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_EBX, WORK)
        mu.emu_start(0x4A63C0, RET, count=2000000)
        out = bytes(mu.mem_read(WORK, 0x1000))
        cur, depth, cap = struct.unpack("<Iii", mu.mem_read(G_MAT_CUR, 12))
        return out, (depth, cap, cur), bytes(mu.mem_read(ARENA, 128))

    def run_max_velocity(self, work):
        mu = self.mu
        self._write_wk(work)
        mu.mem_write(ARENA, b"\x00" * 0x2000)
        self._set_matrix_globals(ARENA, 0, 32)
        mu.mem_write(STACK_TOP, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_EAX, WORK)
        mu.emu_start(0x4A65C0, RET, count=4000000)
        out = bytes(mu.mem_read(WORK, 0x1000))
        eax = mu.reg_read(UC_X86_REG_EAX)
        cur, depth, cap = struct.unpack("<Iii", mu.mem_read(G_MAT_CUR, 12))
        return out, eax, (depth, cap, cur), bytes(mu.mem_read(ARENA, 128))

    def run_wall_impact(self, motion, wall, matrix):
        mu = self.mu
        mu.mem_write(ARENA, b"\x00" * 0x100)
        mu.mem_write(ARENA, struct.pack("<16f", *matrix))
        self._set_matrix_globals(ARENA, 0, 32)
        mot = WORK + 0x100
        wal = WORK + 0x120
        mu.mem_write(mot, struct.pack("<3f", *motion))
        mu.mem_write(wal, struct.pack("<3f", *wall))
        mu.mem_write(STACK_TOP, struct.pack("<II", RET, wal))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        mu.reg_write(UC_X86_REG_ESI, mot)
        mu.emu_start(0x5034C0, RET, count=4000000)
        # ST0 -> double via a fstp qword ptr [abs32] snippet (dd 1d disp32).
        mu.mem_write(STUB_DATA + 0x300, b"\x00" * 16)
        snippet = TRAMP + 0x200
        mu.mem_write(snippet, b"\xdd\x1d" + struct.pack("<I", STUB_DATA + 0x300) + b"\xc3")
        mu.mem_write(STACK_TOP + 4, struct.pack("<I", STOP))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP + 4)
        mu.emu_start(snippet, STOP, count=100)
        return struct.unpack("<d", mu.mem_read(STUB_DATA + 0x300, 8))[0]


if __name__ == "__main__":
    print("import CollisionOracle from compare_collision.py", file=sys.stderr)
    sys.exit(2)
