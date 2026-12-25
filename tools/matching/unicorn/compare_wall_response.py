#!/usr/bin/env python3
"""Deterministic bit-exact comparison of the PC wall-response chain (Batch 4).

Runs the original PC function bytes (Unicorn, unpacked Steam image) and the
native C++ implementations (collision_runner.exe) on identical synthetic
event/work/context buffers:

  pc_find_stage_record            0x44C8D0   100 cases
  pc_stage_number                 0x44DC50   100 cases
  pc_stage_property               0x44C940   100 cases
  check_crush_entrapment_length   0x5036C0   150 cases
  check_friction_entrapment_length 0x503720  150 cases
  pc_pack_route                   0x4503D0   100 cases
  pc_unpack_route                 0x450490   100 cases
  pc_save_route_progress          0x456820   150 cases
  pc_set_route_choice             0x451140   200 cases
  pc_get_route_choice             0x451350   250 cases
  pc_enqueue_sound                0x424940   150 cases
  calc_friction_status            0x503BF0   200 cases
  cw_rebound_status               0x503A20   250 cases
                                          -----
                                           1900 cases

Seeds are fixed per routine, so the run is reproducible.  Any differing byte
or return value is a mismatch and makes the command exit non-zero.

Usage:
  python compare_wall_response.py --image unpacked_image.bin --runner collision_runner.exe
"""
import argparse
import math
import os
import random
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from collision_oracle import (  # noqa: E402
    CollisionOracle, CTX_SIZE, CTX_RECORDS, CTX_DESCRIPTORS, CTX_FALLBACK,
    CTX_CRUSH, CTX_FRICTION, CTX_CHOICES, CTX_SELECTION, CTX_SAVE,
    CTX_SOUND_ENTRIES, CTX_SOUND_STATE, CTX_STAGE_CACHE, CTX_SCALARS,
    S_LEVEL, S_SLOT, S_SOUND_CONTROL, S_ENABLED, S_ROTATION_ODD, S_ROTATION_EVEN,
    S_MODE, S_CLOCK, S_COUNT, S_ANGLE, S_NORMAL, S_PACKED, S_INDEX, S_VALUE,
    S_COMMAND, S_STAGE_ID, CTX_STACK, CTX_MATRIX,
)

CASES = [
    ("stagefind", 100, 8000),
    ("stagenum", 100, 8100),
    ("stageprop", 100, 8200),
    ("crush", 150, 8300),
    ("frictioncheck", 150, 8400),
    ("pack", 100, 8500),
    ("unpack", 100, 8600),
    ("saveroute", 150, 8700),
    ("setchoice", 200, 8800),
    ("getchoice", 250, 8900),
    ("enqueue", 150, 9000),
    ("frictionstatus", 200, 9100),
    ("reboundstatus", 250, 9200),
]

POSITIONS = [0, 1, 10, 99, 100, 101, 150, 199, 200, 201, 300, 500, 1000, 32767, 65535]


class Runner:
    def __init__(self, path, tmp):
        self.path = os.path.abspath(path)
        self.tmp = tmp

    def __call__(self, args):
        r = subprocess.run([self.path] + args, cwd=self.tmp,
                           capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError("collision_runner failed: %s\n%s%s"
                               % (args, r.stdout, r.stderr))
        return r.stdout.strip()

    def put(self, name, data):
        p = os.path.join(self.tmp, name)
        with open(p, "wb") as f:
            f.write(data)
        return p

    def out(self, name):
        with open(os.path.join(self.tmp, name), "rb") as f:
            return f.read()


def rand_f(rng, scale=5.0):
    r = rng.random()
    if r < 0.05:
        return 0.0
    if r < 0.08:
        return rng.choice([1e-5, -1e-5, 1e-4, 1.0000001e-4, 1e-30, -1e-30])
    if r < 0.11:
        return rng.choice([1.0, -1.0, 0.5, 2.0, 30.0, 1e10, -1e10])
    return rng.uniform(-scale, scale)


def fill_matrix(rng, c, off, affine=False):
    if rng.random() < 0.25:
        vals = [1.0 if k % 5 == 0 else 0.0 for k in range(16)]
    else:
        ang = rng.uniform(-3.2, 3.2)
        ca, sa = math.cos(ang), math.sin(ang)
        eps = rng.choice([0.0, 0.0, 0.1])
        vals = [
            ca + rng.uniform(-eps, eps), -sa + rng.uniform(-eps, eps), rng.uniform(-eps, eps), 0.0,
            sa + rng.uniform(-eps, eps), ca + rng.uniform(-eps, eps), rng.uniform(-eps, eps), 0.0,
            rng.uniform(-eps, eps), rng.uniform(-eps, eps), 1.0 + rng.uniform(-eps, eps), 0.0,
            rng.uniform(-100, 100), rng.uniform(-100, 100), rng.uniform(-100, 100), 1.0,
        ]
        if not affine:
            vals[3] = rng.uniform(-1, 1)
            vals[7] = rng.uniform(-1, 1)
            vals[11] = rng.uniform(-1, 1)
            vals[15] = rng.uniform(0.5, 1.5)
    for k, v in enumerate(vals):
        struct.pack_into("<f", c, off + 4 * k, v)


def make_ctx(rng):
    c = bytearray(CTX_SIZE)
    # Stage records: key at +4, property at +8, guest descriptor pointer at +0x14
    # (patched by the oracle; native ignores it).
    for k in range(4):
        o = CTX_RECORDS + k * 0x78
        for j in range(0, 0x78, 4):
            struct.pack_into("<I", c, o + j, rng.getrandbits(32))
        struct.pack_into("<I", c, o + 4, 100 + k)
        struct.pack_into("<I", c, o + 8, rng.randrange(16))
        struct.pack_into("<I", c, o + 0x14, 0)
    if rng.random() < 0.3:
        struct.pack_into("<I", c, CTX_RECORDS + 0x78 + 4, 100)  # duplicate key
    for k in range(4):
        struct.pack_into("<i", c, CTX_DESCRIPTORS + 4 * k, rng.randrange(64))
    struct.pack_into("<i", c, CTX_FALLBACK, rng.randrange(64))
    # Entrapment tables (64 stages * 16 signed i16 pairs).
    for base in (CTX_CRUSH, CTX_FRICTION):
        for row in range(64):
            ro = base + row * 0x40
            for n in range(16):
                struct.pack_into("<hh", c, ro + n * 4, 10, 9)  # reversed: never matches
            r = rng.random()
            if r < 0.12:
                struct.pack_into("<hh", c, ro, -1, 5)  # negative sentinel stops the scan
            elif r < 0.75:
                slot = rng.randrange(16)
                lo = 100 + row * 4
                hi = lo + rng.choice([0, 50, 100, 32767 - lo if lo < 32767 else 0])
                if rng.random() < 0.15:
                    lo, hi = 32767, 32767
                struct.pack_into("<hh", c, ro + slot * 4, lo, hi)
    for n in range(14):
        struct.pack_into("<I", c, CTX_CHOICES + 4 * n, rng.choice([0, 1, 2, 3]))
    for k in range(14 * 4, 0x100, 4):
        struct.pack_into("<I", c, CTX_CHOICES + k, rng.getrandbits(32))
    for k in range(0, 0x100, 4):
        struct.pack_into("<I", c, CTX_SELECTION + k, rng.getrandbits(32))
    struct.pack_into("<i", c, CTX_SELECTION + 0x2c, rng.choice([-1, 0, 1, 2, 3]))
    struct.pack_into("<i", c, CTX_SELECTION + 0x30, rng.choice([-1, 0, 1, 2, 3]))
    for k in range(0, 0x1000, 4):
        struct.pack_into("<I", c, CTX_SAVE + k, rng.getrandbits(32))
    for k in range(8):
        struct.pack_into("<I", c, CTX_SAVE + k * 0x6c + 0x38, rng.randrange(17))
    for k in range(32):
        struct.pack_into("<I", c, CTX_SOUND_ENTRIES + 4 * k,
                         rng.choice([75, 1000 + k, rng.getrandbits(32)]))
    read = rng.randrange(32)
    write = rng.choice([read, rng.randrange(32)])
    struct.pack_into("<II", c, CTX_SOUND_STATE, read, write)
    struct.pack_into("<II", c, CTX_STAGE_CACHE,
                     rng.choice([100, 101, 102, 103, 999, rng.getrandbits(32)]),
                     rng.randrange(16))
    level = rng.choice([0, 1, 2, 3, 255])
    struct.pack_into("<B", c, S_LEVEL, level)
    struct.pack_into("<B", c, CTX_SAVE, level)
    struct.pack_into("<B", c, S_SLOT, rng.randrange(8))
    struct.pack_into("<B", c, S_SOUND_CONTROL, rng.choice([0, 1, 2, 3, 0x12, 0x82, 0xf2]))
    for k in range(3):
        struct.pack_into("<B", c, S_ENABLED + k, rng.choice([0, 0, 1]))
    struct.pack_into("<f", c, S_ROTATION_ODD, rng.choice([2608.0, 4096.0, -2608.0, 0.5]))
    struct.pack_into("<f", c, S_ROTATION_EVEN, rng.choice([-2608.0, -4096.0, 2608.0, 0.25]))
    struct.pack_into("<I", c, S_MODE, rng.choice([0, 1, 2, 3, 4, 4, 7]))
    struct.pack_into("<I", c, S_CLOCK, rng.getrandbits(32))
    struct.pack_into("<i", c, S_COUNT, rng.choice([4, 4, 4, 4, 1, 2, 3, 0, -1]))
    struct.pack_into("<f", c, S_ANGLE, rng.choice([
        rand_f(rng, 3.0), 0.0, -0.0, 1.0 / 2608.0, -1.0 / 2608.0,
        3.141592741012573242, -3.141592741012573242, 32.0, -32.0]))
    for k in range(3):
        struct.pack_into("<f", c, S_NORMAL + 4 * k, rand_f(rng, 2.0))
    if rng.random() < 0.4:
        axes = [(1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (-1.0, 0.0, 0.0), (0.0, 0.0, -1.0),
                (0.0, 0.0, 0.0), (-0.0, 0.0, -0.0), (0.6, 0.0, 0.8), (0.8, 0.0, -0.6)]
        a = rng.choice(axes)
        for k in range(3):
            struct.pack_into("<f", c, S_NORMAL + 4 * k, a[k])
    struct.pack_into("<I", c, S_PACKED, rng.getrandbits(32))
    struct.pack_into("<i", c, S_INDEX, rng.choice([0, 1, 5, 13, 14, 15, rng.randrange(16)]))
    struct.pack_into("<I", c, S_VALUE, rng.choice([0, 1, 2, 3, rng.getrandbits(32)]))
    struct.pack_into("<I", c, S_COMMAND, rng.choice([75, 1000, rng.getrandbits(32)]))
    struct.pack_into("<I", c, S_STAGE_ID, rng.choice([100, 101, 102, 103, 104, 999, 0, 0xffffffff]))
    struct.pack_into("<iii", c, CTX_STACK,
                     rng.choice([0, 0x40, 0x80, 0x100, 0x180]), rng.randrange(4),
                     rng.choice([8, 15, 16]))
    for off in range(0, 0x400, 64):
        fill_matrix(rng, c, CTX_MATRIX + off, affine=True)
    return c


def make_ev(rng, stage_key):
    ev = bytearray(0x1000)
    struct.pack_into("<I", ev, 8, rng.getrandbits(32))
    struct.pack_into("<H", ev, 0x160, rng.getrandbits(16))
    struct.pack_into("<H", ev, 0x2e, rng.getrandbits(16))
    struct.pack_into("<h", ev, 0xd4c, rng.randint(-32768, 32767))
    struct.pack_into("<h", ev, 0xd4e, rng.randint(-32768, 32767))
    struct.pack_into("<I", ev, 0x5c, rng.choice([0, 0, 1]))
    struct.pack_into("<H", ev, 0x64, rng.choice(POSITIONS))
    struct.pack_into("<I", ev, 0x68, stage_key & 0xFFFFFFFF)
    struct.pack_into("<I", ev, 0x1f4, rng.choice([0, 1, 99, 100, 101, 0xffffffff]))
    struct.pack_into("<B", ev, 0x281, rng.choice([0, 1, 2, 3, 255]))
    struct.pack_into("<B", ev, 0x282, rng.choice([0, 5, 100, 255]))
    struct.pack_into("<B", ev, 0x284, rng.choice([0, 0, 0, 1]))
    struct.pack_into("<i", ev, 0x290, rng.randint(-2, 3))
    struct.pack_into("<I", ev, 0x2a8, rng.choice([0, 0x10f0020, 0x400, rng.getrandbits(32)]))
    struct.pack_into("<B", ev, 0xd23, rng.choice([0, 0, 1, 60, 127, 128, 255]))
    struct.pack_into("<f", ev, 0xdb4, rng.choice([
        rng.uniform(0.0, 1.0), 0.0, 0.25, 0.5, 1.0, -0.25, 1.5]))
    struct.pack_into("<I", ev, 0xdf8, rng.choice([0, 0, 1]))
    struct.pack_into("<f", ev, 0x1c4, rand_f(rng, 3.0))
    struct.pack_into("<f", ev, 0xdbc, rand_f(rng, 3.0))
    struct.pack_into("<f", ev, 0x26c, rand_f(rng, 5.0))
    return ev


def make_wk(rng):
    wk = bytearray(0x1000)
    fill_matrix(rng, wk, 0x10, affine=True)
    for off in (0x50, 0x5c, 0x64c):
        for k in range(3):
            struct.pack_into("<f", wk, off + 4 * k, rand_f(rng, 10.0))
    if rng.random() < 0.15:
        for k in range(3):
            struct.pack_into("<f", wk, 0x5c + 4 * k, 0.0)
    if rng.random() < 0.15:
        for k in range(3):
            struct.pack_into("<f", wk, 0x64c + 4 * k, 0.0)
    struct.pack_into("<I", wk, 0x244, rng.getrandbits(32))
    struct.pack_into("<f", wk, 0x60, rand_f(rng, 30.0))
    struct.pack_into("<f", wk, 0x44, rand_f(rng, 50.0))
    struct.pack_into("<f", wk, 0x644, rand_f(rng, 50.0))
    return wk


def diff_bytes(a, b, limit=8):
    out = []
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            out.append((hex(i), x, y))
            if len(out) >= limit:
                break
    return out


def report(name, i, bad, detail):
    if bad <= 5:
        print("%s mismatch %d: %s" % (name.upper(), i, detail))


def test_stagefind(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        sid = struct.unpack_from("<I", ctx, S_STAGE_ID)[0]
        p = run.put("in_ctx.bin", ctx)
        exp = int(run(["stagefind", p]))
        pidx, pctx = o.run_stage_find(ctx, sid)
        if exp != pidx or run.out("out_ctx.bin") != pctx:
            bad += 1
            report("stagefind", i, bad, "ret %s vs %s ctx %s" % (exp, pidx, diff_bytes(run.out("out_ctx.bin"), pctx)))
    print("stagefind: %d cases, %d mismatches" % (n, bad))
    return bad


def test_stagenum(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        sid = struct.unpack_from("<I", ctx, S_STAGE_ID)[0]
        p = run.put("in_ctx.bin", ctx)
        exp = int(run(["stagenum", p]), 16)
        peax, pctx = o.run_stage_number(ctx, sid)
        if exp != peax or run.out("out_ctx.bin") != pctx:
            bad += 1
            report("stagenum", i, bad, "ret %08x vs %08x" % (exp, peax))
    print("stagenum: %d cases, %d mismatches" % (n, bad))
    return bad


def test_stageprop(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        sid = struct.unpack_from("<I", ctx, S_STAGE_ID)[0]
        p = run.put("in_ctx.bin", ctx)
        exp = int(run(["stageprop", p]), 16)
        peax, pctx = o.run_stage_property(ctx, sid)
        if exp != peax or run.out("out_ctx.bin") != pctx:
            bad += 1
            report("stageprop", i, bad, "ret %08x vs %08x ctx %s" % (exp, peax, diff_bytes(run.out("out_ctx.bin"), pctx)))
    print("stageprop: %d cases, %d mismatches" % (n, bad))
    return bad


def test_entrapment(name, mode, o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        sid = struct.unpack_from("<I", ctx, S_STAGE_ID)[0]
        ev = make_ev(rng, sid)
        pos = struct.unpack_from("<H", ev, 0x64)[0]
        p = run.put("in_ctx.bin", ctx)
        pe = run.put("in_ev.bin", ev)
        exp = int(run([mode, pe, p, str(pos)]))
        if mode == "crush":
            pr, pctx = o.run_crush(ctx, bytes(ev), pos)
        else:
            pr, pctx = o.run_friction_check(ctx, bytes(ev), pos)
        if exp != pr or run.out("out_ctx.bin") != pctx or run.out("out_ev.bin") != bytes(ev):
            bad += 1
            report(name, i, bad, "ret %s vs %s ctx %s" % (exp, pr, diff_bytes(run.out("out_ctx.bin"), pctx)))
    print("%s: %d cases, %d mismatches" % (name, n, bad))
    return bad


def test_pack(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        p = run.put("in_ctx.bin", ctx)
        exp = int(run(["pack", p]), 16)
        peax, pctx = o.run_pack_route(ctx)
        if exp != peax or run.out("out_ctx.bin") != pctx:
            bad += 1
            report("pack", i, bad, "ret %08x vs %08x" % (exp, peax))
    print("pack: %d cases, %d mismatches" % (n, bad))
    return bad


def test_unpack(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        packed = struct.unpack_from("<I", ctx, S_PACKED)[0]
        p = run.put("in_ctx.bin", ctx)
        run(["unpack", p])
        pctx = o.run_unpack_route(ctx, packed)
        if run.out("out_ctx.bin") != pctx:
            bad += 1
            report("unpack", i, bad, diff_bytes(run.out("out_ctx.bin"), pctx))
    print("unpack: %d cases, %d mismatches" % (n, bad))
    return bad


def test_saveroute(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        packed = struct.unpack_from("<I", ctx, S_PACKED)[0]
        clock = struct.unpack_from("<I", ctx, S_CLOCK)[0]
        p = run.put("in_ctx.bin", ctx)
        run(["saveroute", p])
        pctx = o.run_save_route(ctx, packed, clock)
        if run.out("out_ctx.bin") != pctx:
            bad += 1
            report("saveroute", i, bad, diff_bytes(run.out("out_ctx.bin"), pctx))
    print("saveroute: %d cases, %d mismatches" % (n, bad))
    return bad


def test_setchoice(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        index = struct.unpack_from("<i", ctx, S_INDEX)[0]
        value = struct.unpack_from("<I", ctx, S_VALUE)[0]
        p = run.put("in_ctx.bin", ctx)
        run(["setchoice", p])
        pctx = o.run_set_choice(ctx, index, value)
        if run.out("out_ctx.bin") != pctx:
            bad += 1
            report("setchoice", i, bad, "idx %d val %d ctx %s" % (index, value, diff_bytes(run.out("out_ctx.bin"), pctx)))
    print("setchoice: %d cases, %d mismatches" % (n, bad))
    return bad


def test_getchoice(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        index = struct.unpack_from("<i", ctx, S_INDEX)[0]
        p = run.put("in_ctx.bin", ctx)
        exp = int(run(["getchoice", p]), 16)
        peax, pctx = o.run_get_choice(ctx, index)
        if exp != peax or run.out("out_ctx.bin") != pctx:
            bad += 1
            report("getchoice", i, bad, "idx %d ret %08x vs %08x ctx %s" % (index, exp, peax, diff_bytes(run.out("out_ctx.bin"), pctx)))
    print("getchoice: %d cases, %d mismatches" % (n, bad))
    return bad


def test_enqueue(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        cmd = struct.unpack_from("<I", ctx, S_COMMAND)[0]
        p = run.put("in_ctx.bin", ctx)
        run(["enqueue", p])
        pctx = o.run_enqueue_sound(ctx, cmd)
        if run.out("out_ctx.bin") != pctx:
            bad += 1
            report("enqueue", i, bad, diff_bytes(run.out("out_ctx.bin"), pctx))
    print("enqueue: %d cases, %d mismatches" % (n, bad))
    return bad


def test_frictionstatus(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        sid = struct.unpack_from("<I", ctx, S_STAGE_ID)[0]
        ev = make_ev(rng, sid)
        wk = make_wk(rng)
        angle = struct.unpack_from("<f", ctx, S_ANGLE)[0]
        abits = struct.unpack_from("<I", ctx, S_ANGLE)[0]
        pc = run.put("in_ctx.bin", ctx)
        pe = run.put("in_ev.bin", ev)
        pw = run.put("in_wk.bin", wk)
        run(["frictionstatus", pe, pw, pc])
        oe, ow, oc = o.run_friction_status(ctx, bytes(ev), bytes(wk), abits)
        ne, nw, nc = run.out("out_ev.bin"), run.out("out_wk.bin"), run.out("out_ctx.bin")
        if ne != oe or nw != ow or nc != oc:
            bad += 1
            report("frictionstatus", i, bad,
                   "ev %s wk %s ctx %s (angle %r)" % (diff_bytes(ne, oe), diff_bytes(nw, ow), diff_bytes(nc, oc), angle))
    print("frictionstatus: %d cases, %d mismatches" % (n, bad))
    return bad


def test_reboundstatus(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        ctx = make_ctx(rng)
        sid = struct.unpack_from("<I", ctx, S_STAGE_ID)[0]
        ev = make_ev(rng, sid)
        wk = make_wk(rng)
        pc = run.put("in_ctx.bin", ctx)
        pe = run.put("in_ev.bin", ev)
        pw = run.put("in_wk.bin", wk)
        run(["reboundstatus", pe, pw, pc])
        oe, ow, oc = o.run_rebound_status(ctx, bytes(ev), bytes(wk))
        ne, nw, nc = run.out("out_ev.bin"), run.out("out_wk.bin"), run.out("out_ctx.bin")
        if ne != oe or nw != ow or nc != oc:
            bad += 1
            report("reboundstatus", i, bad,
                   "ev %s wk %s ctx %s" % (diff_bytes(ne, oe), diff_bytes(nw, ow), diff_bytes(nc, oc)))
    print("reboundstatus: %d cases, %d mismatches" % (n, bad))
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--image", required=True, help="unpacked memory image (see unpack_image.py)")
    ap.add_argument("--runner", required=True, help="native collision_runner executable")
    ap.add_argument("--skip-hash-check", action="store_true",
                    help="accept an image whose SHA-256 differs from the known Steam build")
    ap.add_argument("--scale", type=int, default=1, help="multiply each case count (default 1)")
    a = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="or2wall_") as tmp:
        o = CollisionOracle(image_path=a.image, skip_hash_check=a.skip_hash_check)
        run = Runner(a.runner, tmp)
        total = 0
        cases = 0
        for name, count, seed in CASES:
            n = count * a.scale
            cases += n
            rng = random.Random(seed)
            if name == "stagefind":
                total += test_stagefind(o, run, rng, n, seed)
            elif name == "stagenum":
                total += test_stagenum(o, run, rng, n, seed)
            elif name == "stageprop":
                total += test_stageprop(o, run, rng, n, seed)
            elif name in ("crush", "frictioncheck"):
                total += test_entrapment(name, name, o, run, rng, n, seed)
            elif name == "pack":
                total += test_pack(o, run, rng, n, seed)
            elif name == "unpack":
                total += test_unpack(o, run, rng, n, seed)
            elif name == "saveroute":
                total += test_saveroute(o, run, rng, n, seed)
            elif name == "setchoice":
                total += test_setchoice(o, run, rng, n, seed)
            elif name == "getchoice":
                total += test_getchoice(o, run, rng, n, seed)
            elif name == "enqueue":
                total += test_enqueue(o, run, rng, n, seed)
            elif name == "frictionstatus":
                total += test_frictionstatus(o, run, rng, n, seed)
            elif name == "reboundstatus":
                total += test_reboundstatus(o, run, rng, n, seed)
        print("total: %d cases, %d mismatches" % (cases, total))
    return 1 if total else 0


if __name__ == "__main__":
    sys.exit(main())
