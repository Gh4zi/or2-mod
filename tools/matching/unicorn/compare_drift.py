#!/usr/bin/env python3
"""Deterministic bit-exact comparison of the PC drift-transition routines.

Runs the original PC function bytes (Unicorn, unpacked Steam image) and the
native C++ implementations (drift_runner.exe) on the same synthetic inputs:

  rear_grip_curve_4a3260  0x4A3260   300 cases
  rear_grip_ctrl          0x4A2FA0   400 cases
  slip_angle_ctrl         0x4A3310   580 cases
  cornering_ctrl          0x4A3950   160 cases
                                   -----
                                    1440 cases

Seeds are fixed per routine, so the run is reproducible.  Any differing byte
is a mismatch and makes the command exit non-zero.

Usage:
  python compare_drift.py --image unpacked_image.bin --runner drift_runner.exe
"""
import argparse
import os
import random
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from pc_oracle import Oracle, KNOWN_IMAGE_SHA256  # noqa: E402

# (routine, count, seed)
CASES = [("curve", 300, 7), ("rgc", 400, 8), ("slip", 580, 1), ("corner", 160, 5)]


class Runner:
    def __init__(self, path, tmp):
        self.path = os.path.abspath(path)
        self.tmp = tmp

    def __call__(self, args, ev=None, wk=None, pa=None, mat=None):
        files = {}
        for name, data in (("ev.bin", ev), ("wk.bin", wk), ("pa.bin", pa), ("mat.bin", mat)):
            if data is not None:
                p = os.path.join(self.tmp, name)
                with open(p, "wb") as f:
                    f.write(data)
                files[name] = p
        cmd = [self.path] + [files.get(a, a) for a in args]
        r = subprocess.run(cmd, cwd=self.tmp, capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError("drift_runner failed: %s\n%s%s" % (cmd, r.stdout, r.stderr))
        return r.stdout.strip()

    def out(self, name):
        with open(os.path.join(self.tmp, name), "rb") as f:
            return f.read()


def test_curve(o, run, rng, n):
    bad = 0
    for i in range(n):
        ev = bytearray(0x1000)
        pa = bytearray(0x4000)
        struct.pack_into("<I", ev, 0x2b4, 0)
        ev[0xd36] = rng.choice([0, 0, 1, 5, 40, 127, 200])
        struct.pack_into("<i", ev, 0xd94, rng.choice([-50, 0, 1, 100, 180, 1000, 50000]))
        struct.pack_into("<h", ev, 0xd46, rng.randint(-0x8000, 0x7fff))
        for off in (0xed8, 0xf24, 0x1008, 0x1054, 0x1024, 0x10a0, 0xfe4, 0x1060):
            struct.pack_into("<f", pa, off, rng.uniform(-5, 5))
        idx = rng.choice([0, 1, 2])
        got = o.run_rear_grip_curve(ev, pa, idx)
        gb = struct.unpack("<I", struct.pack("<f", got))[0]
        exp = run(["curve", "ev.bin", "pa.bin", str(idx)], ev=bytes(ev),
                  wk=bytes(0x1000), pa=bytes(pa))
        if "%08x" % gb != exp:
            bad += 1
            if bad < 5:
                print("curve mismatch", i, hex(gb), exp, "idx", idx, "timer", ev[0xd36])
    print("curve: %d cases, %d mismatches" % (n, bad))
    return bad


def test_rgc(o, run, rng, n):
    bad = 0
    for i in range(n):
        ev = bytearray(0x1000)
        wk = bytearray(0x1000)
        pa = bytearray(0x4000)
        ev[0xd36] = rng.choice([0, 1, 5, 12, 40, 200])
        ev[0x13] = rng.choice([0, 1, 1, 2])
        for off in (0xd94, 0xd98, 0xd9c):
            struct.pack_into("<i", ev, off, rng.choice([-1, 0, 1, 5, 100]))
        struct.pack_into("<I", ev, 0x1f4, rng.choice([0, 0, 1, 100, 0xffffffff]))
        struct.pack_into("<h", ev, 0x4e, rng.randint(-0x4000, 0x4000))
        struct.pack_into("<h", ev, 0x16a, rng.randint(-2, 2))
        struct.pack_into("<h", ev, 0x202, rng.randint(-0x7fff, 0x7fff))
        struct.pack_into("<f", ev, 0x26c, rng.uniform(-2, 2))
        wk[0x244] = rng.choice([0, 8, 1, 0xff])
        for off in (0x1c34, 0x1c80, 0x1ccc, 0x1d18, 0x1d64, 0x1d1c):
            struct.pack_into("<f", pa, off, rng.uniform(-1, 1.5))
        v1 = rng.choice([0, 5, 100, 249, 250, 255])
        v2 = rng.choice([0, 5, 10, 11, 100, 255])
        o1 = rng.choice([0, 5, 100, 249, 250, 255])
        o2 = rng.choice([0, 5, 10, 11, 100, 255])
        oe, ow = o.run_rear_grip_ctrl(ev, wk, pa, v1, v2, o1, o2)
        run(["rgc", "ev.bin", "wk.bin", "pa.bin", str(v1), str(v2), str(o1), str(o2)],
            ev=bytes(ev), wk=bytes(wk), pa=bytes(pa))
        ce = run.out("out_ev.bin")
        cw = run.out("out_wk.bin")
        diffs = []
        for off in range(0x10, 0x18):
            if oe[off] != ce[off]:
                diffs.append(hex(off))
        for off in range(0xd36, 0xda0):
            if oe[off] != ce[off]:
                diffs.append(hex(off))
        if diffs:
            bad += 1
            if bad < 5:
                print("rgc mismatch", i, diffs[:8], "timer", ev[0xd36], "v", v1, v2, o1, o2)
                print("  d38", oe[0xd38:0xd3c].hex(), ce[0xd38:0xd3c].hex())
    print("rgc: %d cases, %d mismatches" % (n, bad))
    return bad


def make_slip_case(rng):
    ev = bytearray(0x1000)
    wk = bytearray(0x1000)
    pa = bytearray(0x4000)

    def pf(off, lo, hi):
        struct.pack_into("<f", pa, off, rng.uniform(lo, hi))

    pf(0, 0.2, 2.0)
    pf(0x130, 0.2, 2.0)
    pf(0x214, 0.2, 4.0)
    pf(0x2010, -2.0, 2.0)
    struct.pack_into("<i", pa, 0x205c, rng.randint(20, 500))
    pf(0x2308, -1.0, 1.0)
    pf(0x22bc, -0.5, 0.5)
    pf(0x2354, -0.5, 0.5)
    pf(0x23a0, -1.0, 1.0)
    pf(0x23ec, -0.2, 0.2)
    for off in (0xed8, 0xf24, 0x1008, 0x1054):
        pf(off, -1.0, 3.0)
    for base in (0x1db0, 0x1e48, 0x1dfc, 0x1e94, 0x1ee0, 0x1f78, 0x1f2c, 0x1fc4):
        pf(base, -0.5, 1.5)

    def ef(off, lo, hi):
        struct.pack_into("<f", ev, off, rng.uniform(lo, hi))

    ef(0x1c4, 0.5, 2.5)
    ef(0xd38, 0.0, 1.0)
    ev[0xd36] = rng.choice([0, 3, 11, 12, 25, 40])
    struct.pack_into("<h", ev, 0xd46, rng.randint(-0x3400, 0x3400))
    struct.pack_into("<h", ev, 0xd48, rng.randint(-200, 200))
    struct.pack_into("<h", ev, 0xd4a, rng.choice([-0x3000, -0x1000, 0, 0x1000, 0x3000]))
    struct.pack_into("<h", ev, 0x32, rng.randint(-0x4000, 0x4000))
    struct.pack_into("<h", ev, 0x202, rng.randint(-0x7fff, 0x7fff))
    ef(0xd3c, 0.0, 1.0)
    ev[0x283] = 1 if rng.random() < 0.1 else 0
    struct.pack_into("<h", ev, 0x4e, rng.randint(-0x4000, 0x4000))
    ev[0x2f0] = rng.choice([0, 0, 2])
    for off in (0x50, 0x54, 0x58, 0x628, 0x62c, 0x630):
        struct.pack_into("<f", wk, off, rng.uniform(-1.0, 1.0))
    return bytes(ev), bytes(wk), bytes(pa)


def test_slip(o, run, rng, n):
    mismatches = 0
    for i in range(n):
        ev, wk, pa = make_slip_case(rng)
        gate = 1 if rng.random() < 0.3 else 0
        assist = rng.uniform(0.0, 1.2)
        oe, ow = o.run_slip(ev, wk, pa, gate, assist)
        run(["slip", "ev.bin", "wk.bin", "pa.bin", str(gate), repr(assist)],
            ev=ev, wk=wk, pa=pa)
        ce = run.out("out_ev.bin")
        cw = run.out("out_wk.bin")
        diffs = []
        for off in range(0xd36, 0xd4c):
            if oe[off] != ce[off]:
                diffs.append(("ev", hex(off), oe[off], ce[off]))
        for off in range(0x40, 0x70):
            if ow[off] != cw[off]:
                diffs.append(("wk", hex(off), ow[off], cw[off]))
        for off in range(0x628, 0x634):
            if ow[off] != cw[off]:
                diffs.append(("wk", hex(off), ow[off], cw[off]))
        if diffs:
            mismatches += 1
            if mismatches <= 8:
                print("slip case", i, "gate", gate, "assist", assist, "diffs", diffs[:12])
    print("slip: %d cases, %d mismatches" % (n, mismatches))
    return mismatches


def make_corner_case(rng, edge=False):
    ev = bytearray(0x1000)
    wk = bytearray(0x1000)
    pa = bytearray(0x4000)
    if edge:
        struct.pack_into("<h", ev, 0x4e, rng.choice([-0x4000, 0x4000, 0x4001, -0x4001]))
        struct.pack_into("<I", ev, 0x1f4, rng.choice([0, 0xffffffff]))
    else:
        struct.pack_into("<h", ev, 0x4e, rng.randint(-0x4000, 0x4000))
        struct.pack_into("<I", ev, 0x1f4, rng.choice([1, 100, 600]))
    struct.pack_into("<h", ev, 0xd44, rng.randint(-0x3400, 0x3400))
    struct.pack_into("<h", ev, 0x32, rng.randint(-0x4000, 0x4000))
    struct.pack_into("<h", ev, 0xd46, rng.randint(-0x3400, 0x3400))
    struct.pack_into("<f", ev, 0xd40, rng.uniform(-2.0, 2.0))
    for off in (0x14c, 0x150, 0x154):
        struct.pack_into("<f", wk, off, rng.uniform(-30, 30))
    struct.pack_into("<f", wk, 0x144, rng.uniform(-2.0, 2.0))
    for off in (0x628, 0x62c, 0x630):
        struct.pack_into("<f", wk, off, rng.uniform(-1, 1))
    for base in (0x100, 0x1e0):
        for k in range(16):
            struct.pack_into("<f", wk, base + 4 * k, rng.uniform(-1, 1))
    struct.pack_into("<f", pa, 0x130, rng.uniform(0.5, 2.0))
    struct.pack_into("<f", pa, 0x214, rng.uniform(0.5, 3.0))
    mat = struct.pack("<16f", *[rng.uniform(-1, 1) for _ in range(16)])
    return bytes(ev), bytes(wk), bytes(pa), mat


def test_corner(o, run, rng, n):
    bad = 0
    for i in range(n):
        edge = i % 5 == 0
        ev, wk, pa, mat = make_corner_case(rng, edge)
        oe, ow, st, arena = o.run_cornering(ev, wk, pa, mat)
        r = run(["corner", "ev.bin", "wk.bin", "pa.bin", "mat.bin"],
                ev=ev, wk=wk, pa=pa, mat=mat)
        depth, off, cap = map(int, r.split())
        ce = run.out("out_ev.bin")
        cw = run.out("out_wk.bin")
        cm = run.out("out_ms.bin")
        diffs = []
        for off2 in range(0xd40, 0xd44):
            if oe[off2] != ce[off2]:
                diffs.append(("ev", hex(off2)))
        for off2 in range(0xc0, 0xd8):
            if ow[off2] != cw[off2]:
                diffs.append(("wk", hex(off2)))
        if depth != st[0] or cap != st[1] or st[2] != 0x20010000:
            diffs.append(("stack", depth, off, cap, st))
        if arena[:64] != cm[:64]:
            for k in range(16):
                if arena[4 * k:4 * k + 4] != cm[4 * k:4 * k + 4]:
                    diffs.append(("mat", k))
        if diffs:
            bad += 1
            if bad <= 5:
                print("corner case", i, "edge", edge, "diffs", diffs[:10])
    print("corner: %d cases, %d mismatches" % (n, bad))
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--image", required=True, help="unpacked memory image (see unpack_image.py)")
    ap.add_argument("--runner", required=True, help="native drift_runner executable")
    ap.add_argument("--skip-hash-check", action="store_true",
                    help="accept an image whose SHA-256 differs from the known Steam build")
    a = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="or2drift_") as tmp:
        o = Oracle(image_path=a.image, skip_hash_check=a.skip_hash_check)
        run = Runner(a.runner, tmp)
        total = 0
        for name, count, seed in CASES:
            rng = random.Random(seed)
            if name == "curve":
                total += test_curve(o, run, rng, count)
            elif name == "rgc":
                total += test_rgc(o, run, rng, count)
            elif name == "slip":
                total += test_slip(o, run, rng, count)
            elif name == "corner":
                total += test_corner(o, run, rng, count)
        print("total: %d cases, %d mismatches" % (sum(c for _, c, _ in CASES), total))
    return 1 if total else 0


if __name__ == "__main__":
    sys.exit(main())
