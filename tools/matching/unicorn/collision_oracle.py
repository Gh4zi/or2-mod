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

Batch 4 (wall response chain) adds runners that share a single 0x4000-byte
context buffer (see CTX_* offsets below):

  0x44C8D0  pc_find_stage_record
  0x44C940  pc_stage_property
  0x44DC50  pc_stage_number
  0x4503D0  pc_pack_route
  0x450490  pc_unpack_route
  0x456820  pc_save_route_progress
  0x451140  pc_set_route_choice
  0x451350  pc_get_route_choice
  0x424940  pc_enqueue_sound
  0x5036C0  check_crush_entrapment_length
  0x503720  check_friction_entrapment_length
  0x503A20  cw_rebound_status
  0x503BF0  calc_friction_status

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

# Batch 4: extra mapped memory for guest-visible stage/save buffers.
RECORDS = 0x20020000
DESCS = 0x20021000
FALLBACK = 0x20021100
NORMAL = 0x20021200
SEL = 0x20021300

# Shared context buffer layout (native collision_runner.cpp uses the same).
CTX_SIZE = 0x4000
CTX_RECORDS = 0x0000      # 4 records * 0x78
CTX_DESCRIPTORS = 0x0200  # 4 * 4-byte descriptor values
CTX_FALLBACK = 0x0210     # 4 bytes
CTX_CRUSH = 0x0220        # 64 rows * 0x40 (PC 0x5E0F20)
CTX_FRICTION = 0x1220     # 64 rows * 0x40 (PC 0x5E1FA0)
CTX_CHOICES = 0x2220      # 0x100 bytes (PC 0x7D39A0)
CTX_SELECTION = 0x2320    # 0x100 bytes (PC [0x7D3188] pointee)
CTX_SAVE = 0x2420         # 0x1000 bytes (PC 0x7DE418; byte 0 = level)
CTX_SOUND_ENTRIES = 0x3420  # 32 * u32 (PC 0x9563E8)
CTX_SOUND_STATE = 0x34a0  # read, write cursors (PC 0x9560C0/0x956124)
CTX_STAGE_CACHE = 0x34a8  # key, value (PC 0x635F2C/0x635F30)
CTX_SCALARS = 0x34b0
S_LEVEL = CTX_SCALARS + 0x00
S_SLOT = CTX_SCALARS + 0x01
S_SOUND_CONTROL = CTX_SCALARS + 0x02
S_ENABLED = CTX_SCALARS + 0x03
S_ROTATION_ODD = CTX_SCALARS + 0x08
S_ROTATION_EVEN = CTX_SCALARS + 0x0c
S_MODE = CTX_SCALARS + 0x10
S_CLOCK = CTX_SCALARS + 0x14
S_COUNT = CTX_SCALARS + 0x18
S_ANGLE = CTX_SCALARS + 0x1c
S_NORMAL = CTX_SCALARS + 0x20
S_PACKED = CTX_SCALARS + 0x2c
S_INDEX = CTX_SCALARS + 0x30
S_VALUE = CTX_SCALARS + 0x34
S_COMMAND = CTX_SCALARS + 0x38
S_STAGE_ID = CTX_SCALARS + 0x3c
CTX_STACK = 0x3500        # current offset, depth, capacity (i32 each)
CTX_MATRIX = 0x3600       # 0x400 bytes matrix arena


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
        self.mu.hook_add(UC_HOOK_CODE, self._rotate_y_hook,
                         begin=0x4393DC, end=0x4393DC)
        self.mu.mem_map(0x20020000, 0x20000)

    def _rotate_y_hook(self, mu, addr, size, user):
        # D3DXMatrixRotationY(out, angle), stdcall 2 args (d3dx9_29 4393DC).
        esp = mu.reg_read(UC_X86_REG_ESP)
        out, angle_bits = struct.unpack("<II", mu.mem_read(esp + 4, 8))
        angle = struct.unpack("<f", struct.pack("<I", angle_bits))[0]
        sn = f32(math.sin(angle))
        cs = f32(math.cos(angle))
        r = (cs, 0.0, -sn, 0.0,
             0.0, 1.0, 0.0, 0.0,
             sn, 0.0, cs, 0.0,
             0.0, 0.0, 0.0, 1.0)
        mu.mem_write(out, struct.pack("<16f", *r))
        mu.reg_write(UC_X86_REG_EAX, out)
        ret = struct.unpack("<I", mu.mem_read(esp, 4))[0]
        mu.reg_write(UC_X86_REG_ESP, esp + 12)
        mu.reg_write(UC_X86_REG_EIP, ret)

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

    # --- Batch 4: shared wall-response context (0x4000 bytes) ---

    def _write_ctx(self, ctx):
        mu = self.mu
        ctx = bytes(ctx)
        if len(ctx) != CTX_SIZE:
            raise ValueError("ctx must be 0x4000 bytes")
        rec = bytearray(ctx[CTX_RECORDS:CTX_RECORDS + 0x1e0])
        for k in range(4):
            struct.pack_into("<I", rec, k * 0x78 + 0x14, DESCS + 4 * k)
        mu.mem_write(RECORDS, bytes(rec))
        mu.mem_write(DESCS, ctx[CTX_DESCRIPTORS:CTX_DESCRIPTORS + 0x10])
        mu.mem_write(FALLBACK, ctx[CTX_FALLBACK:CTX_FALLBACK + 4])
        mu.mem_write(NORMAL, ctx[S_NORMAL:S_NORMAL + 12])
        mu.mem_write(SEL, ctx[CTX_SELECTION:CTX_SELECTION + 0x100])
        mu.mem_write(0x5E0F20, ctx[CTX_CRUSH:CTX_CRUSH + 0x1000])
        mu.mem_write(0x5E1FA0, ctx[CTX_FRICTION:CTX_FRICTION + 0x1000])
        mu.mem_write(0x7D39A0, ctx[CTX_CHOICES:CTX_CHOICES + 0x100])
        mu.mem_write(0x7DE418, ctx[CTX_SAVE:CTX_SAVE + 0x1000])
        mu.mem_write(0x9563E8, ctx[CTX_SOUND_ENTRIES:CTX_SOUND_ENTRIES + 0x80])
        mu.mem_write(0x9560C0, ctx[CTX_SOUND_STATE:CTX_SOUND_STATE + 4])
        mu.mem_write(0x956124, ctx[CTX_SOUND_STATE + 4:CTX_SOUND_STATE + 8])
        mu.mem_write(0x635F2C, ctx[CTX_STAGE_CACHE:CTX_STAGE_CACHE + 8])
        mu.mem_write(0x5E302C, ctx[S_ROTATION_ODD:S_ROTATION_ODD + 4])
        mu.mem_write(0x5E3030, ctx[S_ROTATION_EVEN:S_ROTATION_EVEN + 4])
        mu.mem_write(0x7DD138, ctx[S_SLOT:S_SLOT + 1])
        mu.mem_write(0x79FCC7, ctx[S_SOUND_CONTROL:S_SOUND_CONTROL + 1])
        mu.mem_write(0x836374, ctx[S_ENABLED:S_ENABLED + 1])
        mu.mem_write(0x830394, ctx[S_ENABLED + 1:S_ENABLED + 2])
        mu.mem_write(0x8361B4, ctx[S_ENABLED + 2:S_ENABLED + 3])
        mu.mem_write(0x780258, ctx[S_MODE:S_MODE + 4])
        mu.mem_write(0x7F1938, ctx[S_CLOCK:S_CLOCK + 4])
        mu.mem_write(0x7D33BC, struct.pack("<I", RECORDS))
        mu.mem_write(0x7D33C4, ctx[S_COUNT:S_COUNT + 4])
        mu.mem_write(0x7D2DF4, struct.pack("<I", FALLBACK))
        mu.mem_write(0x7D3188, struct.pack("<I", SEL))
        mu.mem_write(ARENA, ctx[CTX_MATRIX:CTX_MATRIX + 0x400])
        cur_off, depth, cap = struct.unpack_from("<iii", ctx, CTX_STACK)
        mu.mem_write(G_MAT_CUR, struct.pack("<I", ARENA + cur_off))
        mu.mem_write(G_MAT_DEPTH, struct.pack("<i", depth))
        mu.mem_write(G_MAT_CAP, struct.pack("<i", cap))

    def _read_ctx(self, ctx):
        mu = self.mu
        out = bytearray(ctx)
        out[CTX_CHOICES:CTX_CHOICES + 0x100] = mu.mem_read(0x7D39A0, 0x100)
        out[CTX_SAVE:CTX_SAVE + 0x1000] = mu.mem_read(0x7DE418, 0x1000)
        out[CTX_SOUND_ENTRIES:CTX_SOUND_ENTRIES + 0x80] = mu.mem_read(0x9563E8, 0x80)
        out[CTX_SOUND_STATE:CTX_SOUND_STATE + 4] = mu.mem_read(0x9560C0, 4)
        out[CTX_SOUND_STATE + 4:CTX_SOUND_STATE + 8] = mu.mem_read(0x956124, 4)
        out[CTX_STAGE_CACHE:CTX_STAGE_CACHE + 8] = mu.mem_read(0x635F2C, 8)
        out[CTX_MATRIX:CTX_MATRIX + 0x400] = mu.mem_read(ARENA, 0x400)
        cur, depth, cap = struct.unpack("<Iii", mu.mem_read(G_MAT_CUR, 12))
        out[CTX_STACK:CTX_STACK + 12] = struct.pack("<iii", cur - ARENA, depth, cap)
        return bytes(out)

    def _call(self, va, stack_words, regs=None, count=4000000):
        mu = self.mu
        mu.mem_write(STACK_TOP, struct.pack("<%dI" % len(stack_words), *stack_words))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP)
        for reg, val in (regs or {}).items():
            mu.reg_write(reg, val)
        mu.emu_start(va, RET, count=count)
        return mu.reg_read(UC_X86_REG_EAX)

    def run_stage_find(self, ctx, stage_id):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        eax = self._call(0x44C8D0, [RET, stage_id & 0xFFFFFFFF])
        idx = 0xFFFFFFFF if eax == 0 else (eax - RECORDS) // 0x78
        return idx, self._read_ctx(ctx)

    def run_stage_number(self, ctx, stage_id):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        eax = self._call(0x44DC50, [RET, stage_id & 0xFFFFFFFF])
        return eax & 0xFFFFFFFF, self._read_ctx(ctx)

    def run_stage_property(self, ctx, stage_id):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        eax = self._call(0x44C940, [RET, stage_id & 0xFFFFFFFF])
        return eax & 0xFFFFFFFF, self._read_ctx(ctx)

    def run_crush(self, ctx, ev, pos):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._write_ev(ev)
        eax = self._call(0x5036C0, [RET],
                         {UC_X86_REG_EAX: EVENT, UC_X86_REG_EBX: pos & 0xFFFF})
        return eax & 0xFFFFFFFF, self._read_ctx(ctx)

    def run_friction_check(self, ctx, ev, pos):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._write_ev(ev)
        eax = self._call(0x503720, [RET],
                         {UC_X86_REG_EAX: EVENT, UC_X86_REG_EBX: pos & 0xFFFF})
        return eax & 0xFFFFFFFF, self._read_ctx(ctx)

    def run_pack_route(self, ctx):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        eax = self._call(0x4503D0, [RET])
        return eax & 0xFFFFFFFF, self._read_ctx(ctx)

    def run_unpack_route(self, ctx, packed):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._call(0x450490, [RET, packed & 0xFFFFFFFF])
        return self._read_ctx(ctx)

    def run_save_route(self, ctx, packed, clock):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._call(0x456820, [RET, packed & 0xFFFFFFFF, clock & 0xFFFFFFFF],
                   {UC_X86_REG_ECX: 0x7DE418})
        return self._read_ctx(ctx)

    def run_set_choice(self, ctx, index, value):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._call(0x451140, [RET, index & 0xFFFFFFFF, value & 0xFFFFFFFF])
        return self._read_ctx(ctx)

    def run_get_choice(self, ctx, index):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        eax = self._call(0x451350, [RET, index & 0xFFFFFFFF])
        return eax & 0xFFFFFFFF, self._read_ctx(ctx)

    def run_enqueue_sound(self, ctx, command):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._call(0x424940, [RET, command & 0xFFFFFFFF])
        return self._read_ctx(ctx)

    def run_friction_status(self, ctx, ev, wk, angle_bits):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._write_ev(ev)
        self._write_wk(wk)
        self._call(0x503BF0, [RET, angle_bits & 0xFFFFFFFF],
                   {UC_X86_REG_ESI: EVENT, UC_X86_REG_EAX: WORK}, count=8000000)
        return (bytes(self.mu.mem_read(EVENT, 0x1000)),
                bytes(self.mu.mem_read(WORK, 0x1000)),
                self._read_ctx(ctx))

    def run_rebound_status(self, ctx, ev, wk):
        ctx = bytes(ctx)
        self._write_ctx(ctx)
        self._write_ev(ev)
        self._write_wk(wk)
        self._call(0x503A20, [RET, WORK],
                   {UC_X86_REG_ECX: EVENT, UC_X86_REG_EAX: NORMAL}, count=8000000)
        return (bytes(self.mu.mem_read(EVENT, 0x1000)),
                bytes(self.mu.mem_read(WORK, 0x1000)),
                self._read_ctx(ctx))


if __name__ == "__main__":
    print("import CollisionOracle from compare_collision.py", file=sys.stderr)
    sys.exit(2)
