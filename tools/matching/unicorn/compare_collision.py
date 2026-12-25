#!/usr/bin/env python3
"""Deterministic bit-exact comparison of the PC collision-response routines.

Runs the original PC function bytes (Unicorn, unpacked Steam image) and the
native C++ implementations (collision_runner.exe) on the same synthetic inputs:

  set_collision_timer        0x4A47F0   120 cases
  calc_rebound_heading       0x503380   160 cases
  calc_rebound_heading_float 0x5033F0   300 cases
  pc_direction_xz            0x487790   400 cases
  contact_matrix             0x4A63C0   200 cases
  maximum_velocity_check     0x4A65C0   200 cases
  calc_wall_impact_angle     0x5034C0   200 cases
                                       -----
                                        1580 cases

Seeds are fixed per routine, so the run is reproducible.  Any differing byte
is a mismatch and makes the command exit non-zero.

Usage:
  python compare_collision.py --image unpacked_image.bin --runner collision_runner.exe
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
from collision_oracle import CollisionOracle, ARENA  # noqa: E402

# (routine, count, seed)
CASES = [
    ("timer", 120, 1000),
    ("rebound", 160, 2000),
    ("reboundf", 300, 3000),
    ("dir", 400, 4000),
    ("contact", 200, 5000),
    ("maxvel", 200, 6000),
    ("impact", 200, 7000),
]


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

    def out(self, name):
        with open(os.path.join(self.tmp, name), "rb") as f:
            return f.read()

    def put(self, name, data):
        p = os.path.join(self.tmp, name)
        with open(p, "wb") as f:
            f.write(data)
        return p


def fbits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


def frombits(u):
    return struct.unpack("<f", struct.pack("<I", u))[0]


def diff_bytes(a, b, limit=8):
    out = []
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            out.append((hex(i), x, y))
            if len(out) >= limit:
                break
    return out


def rand_f(rng, scale=5.0):
    r = rng.random()
    if r < 0.05:
        return 0.0
    if r < 0.08:
        return rng.choice([1e-5, -1e-5, 1e-7, 0.0001, 0.00010001, 1e-30, -1e-30])
    if r < 0.11:
        return rng.choice([1.0, -1.0, 0.5, 2.0, 30.0, -2608.0, 2608.0, 1e10, -1e10])
    return rng.uniform(-scale, scale)


def rand_affine(rng):
    m = [0.0] * 16
    ang = rng.uniform(-3.2, 3.2)
    ca, sa = math.cos(ang), math.sin(ang)
    eps = rng.choice([0.0, 0.0, 0.1])
    m[0] = ca + rng.uniform(-eps, eps)
    m[1] = -sa + rng.uniform(-eps, eps)
    m[2] = rng.uniform(-eps, eps)
    m[4] = sa + rng.uniform(-eps, eps)
    m[5] = ca + rng.uniform(-eps, eps)
    m[6] = rng.uniform(-eps, eps)
    m[8] = rng.uniform(-eps, eps)
    m[9] = rng.uniform(-eps, eps)
    m[10] = 1.0 + rng.uniform(-eps, eps)
    m[12] = rng.uniform(-100, 100)
    m[13] = rng.uniform(-100, 100)
    m[14] = rng.uniform(-100, 100)
    m[15] = 1.0
    return m


def rand_ortho_affine(rng):
    ax, ay, az = rng.uniform(-3.2, 3.2), rng.uniform(-3.2, 3.2), rng.uniform(-3.2, 3.2)
    cx, sx = math.cos(ax), math.sin(ax)
    cy, sy = math.cos(ay), math.sin(ay)
    cz, sz = math.cos(az), math.sin(az)
    rx = [[1, 0, 0], [0, cx, -sx], [0, sx, cx]]
    ry = [[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]
    rz = [[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]

    def mm(a, b):
        return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]

    r = mm(rz, mm(ry, rx))
    m = [0.0] * 16
    for i in range(3):
        for j in range(3):
            m[i * 4 + j] = struct.unpack("<f", struct.pack("<f", r[i][j]))[0]
    m[12] = rng.uniform(-100, 100)
    m[13] = rng.uniform(-100, 100)
    m[14] = rng.uniform(-100, 100)
    m[15] = 1.0
    return m


def test_timer(o, run, rng, n, base):
    bad = 0
    modes = [-2147483648, -1, 0, 1, 2, 3, 7, 2147483647]
    for i in range(n):
        ev = bytearray(0x1000)
        rng.seed(base + i)
        struct.pack_into("<i", ev, 0xdec,
                         rng.choice([-100, -1, 0, 1, 119, 120, 121, 179, 180, 181, 1000]))
        if i < len(modes):
            mode = modes[i]
            level = i & 0xFF
        else:
            mode = rng.randint(-3, 5)
            level = rng.randint(0, 255)
        p = run.put("in_ev.bin", ev)
        run(["timer", p, str(mode), str(level)])
        nat = run.out("out_ev.bin")
        pc = o.run_timer(bytes(ev), mode, level)
        if nat != pc:
            bad += 1
            if bad < 5:
                print("TIMER mismatch", i, mode, level, diff_bytes(nat, pc))
    print("timer: %d cases, %d mismatches" % (n, bad))
    return bad


def test_rebound(o, run, rng, n, base):
    bad = 0
    specials = [-32768, -32767, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 32767]
    for i in range(n):
        rng.seed(base + i)
        ev = bytearray(0x1000)
        struct.pack_into("<h", ev, 0xd4c, rng.randint(-32768, 32767))
        struct.pack_into("<h", ev, 0xd4e, rng.randint(-32768, 32767))
        struct.pack_into("<H", ev, 0x160, rng.randint(0, 65535))
        struct.pack_into("<i", ev, 0x290, rng.randint(-2, 3))
        diff = specials[i] if i < len(specials) else rng.randint(-32768, 32767)
        p = run.put("in_ev.bin", ev)
        run(["rebound", p, str(diff)])
        nat = run.out("out_ev.bin")
        pc = o.run_rebound_heading(bytes(ev), diff)
        if nat != pc:
            bad += 1
            if bad < 5:
                print("REBOUND mismatch", i, diff, diff_bytes(nat, pc))
    print("rebound: %d cases, %d mismatches" % (n, bad))
    return bad


def test_reboundf(o, run, rng, n, base):
    bad = 0
    specials = [-32768, -32767, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 32767]
    for i in range(n):
        rng.seed(base + i)
        ev = bytearray(0x1000)
        # magnitude = dbc * 1c4 * 30, lateral = 26c
        mode = i % 6
        if mode == 0:
            dbc = rand_f(rng, 3.0)
            spd = rand_f(rng, 3.0)
            lat = rand_f(rng, 5.0)
        elif mode == 1:
            dbc = 1.0
            spd = 1.0
            lat = rng.uniform(-31, 31)
        elif mode == 2:
            dbc = rng.uniform(0.5, 2.0)
            spd = 1.0
            lim = dbc * 30.0
            lat = rng.choice([lim, -lim, lim * (1 - 1e-6), lim * (1 + 1e-6), 0.0])
        elif mode == 3:
            dbc = rng.choice([0.0, -1.0, 1e-20])
            spd = rng.uniform(-2, 2)
            lat = rng.uniform(-3, 3)
        elif mode == 4:
            dbc = rng.uniform(-2, 2)
            spd = rng.uniform(-2, 2)
            lat = rng.uniform(-1e-3, 1e-3)
        else:
            dbc = rng.uniform(-2, 2)
            spd = rng.uniform(-2, 2)
            lat = rng.uniform(-1e8, 1e8)
        struct.pack_into("<f", ev, 0xdbc, dbc)
        struct.pack_into("<f", ev, 0x1c4, spd)
        struct.pack_into("<f", ev, 0x26c, lat)
        struct.pack_into("<H", ev, 0xd4c, rng.randint(0, 65535))
        struct.pack_into("<H", ev, 0x160, rng.randint(0, 65535))
        struct.pack_into("<B", ev, 0x282, rng.randint(0, 255))
        struct.pack_into("<i", ev, 0x290, rng.randint(-2, 3))
        diff = specials[i] if i < len(specials) else rng.randint(-32768, 32767)
        p = run.put("in_ev.bin", ev)
        run(["reboundf", p, str(diff)])
        nat = run.out("out_ev.bin")
        pc = o.run_rebound_heading_float(bytes(ev), diff)
        if nat != pc:
            bad += 1
            if bad < 8:
                print("REBOUNDF mismatch", i, mode, dbc, spd, lat, diff,
                      diff_bytes(nat, pc))
    print("reboundf: %d cases, %d mismatches" % (n, bad))
    return bad


def test_dir(o, run, rng, n, base):
    bad = 0
    specials = [
        (1.0, 2.0, 1.0, 2.0), (3.0, 4.0, 0.0, 0.0), (0.0, 0.0, 0.0, 0.0),
        (0.0, 1e-5, 0.0, 0.0), (0.0, 1e-4, 0.0, 0.0), (0.0, 1.0000001e-4, 0.0, 0.0),
        (1e-30, 0.0, 0.0, 0.0), (-3.0, -4.0, 0.0, 0.0), (0.0, -5.0, 0.0, 0.0),
        (-5.0, 0.0, 0.0, 0.0), (1e20, 1e20, 0.0, 0.0), (1e-20, 1e-20, 0.0, 0.0),
    ]
    for i in range(n):
        rng.seed(base + i)
        if i < len(specials):
            ax, az, bx, bz = specials[i]
        elif i % 4 == 0:
            ax = rng.uniform(-5, 5)
            az = rng.uniform(-5, 5)
            bx = ax
            bz = az
        else:
            ax = rand_f(rng, 10.0)
            az = rand_f(rng, 10.0)
            bx = rand_f(rng, 10.0)
            bz = rand_f(rng, 10.0)
        nat_out = run(["dir", repr(ax), repr(az), repr(bx), repr(bz)])
        nx, nz = [int(v, 16) for v in nat_out.split()]
        px, pz = o.run_direction_xz(ax, az, bx, bz)
        if fbits(px) != nx or fbits(pz) != nz:
            bad += 1
            if bad < 8:
                print("DIR mismatch", i, (ax, az, bx, bz), hex(nx), hex(nz),
                      hex(fbits(px)), hex(fbits(pz)))
    print("dir: %d cases, %d mismatches" % (n, bad))
    return bad


def make_work(rng, contact_only=True):
    wk = bytearray(0x1000)
    m = rand_ortho_affine(rng) if not contact_only else rand_affine(rng)
    for k, v in enumerate(m):
        struct.pack_into("<f", wk, 0x10 + 4 * k, v)
    r = rng.random()
    if r < 0.1:
        nx, ny, nz = 0.0, 0.0, 0.0
    elif r < 0.2:
        nx, ny, nz = 0.0, 1.0, 0.0
    else:
        nx, ny, nz = rand_f(rng, 2.0), rand_f(rng, 2.0), rand_f(rng, 2.0)
    if not contact_only:
        ln = (nx * nx + ny * ny + nz * nz) ** 0.5
        if ln > 0:
            nx, ny, nz = nx / ln, ny / ln, nz / ln
    struct.pack_into("<3f", wk, 0x628, nx, ny, nz)
    r = rng.random()
    if r < 0.1:
        px, py, pz = m[12], m[13], m[14]
    else:
        px, py, pz = rand_f(rng, 100.0), rand_f(rng, 100.0), rand_f(rng, 100.0)
    struct.pack_into("<3f", wk, 0x640, px, py, pz)
    if not contact_only:
        struct.pack_into("<3f", wk, 0x5c, rand_f(rng, 300.0), rand_f(rng, 300.0), rand_f(rng, 300.0))
        struct.pack_into("<3f", wk, 0x50, rand_f(rng, 100.0), rand_f(rng, 100.0), rand_f(rng, 100.0))
        struct.pack_into("<f", wk, 0x644, rand_f(rng, 50.0))
        struct.pack_into("<f", wk, 0x44, rand_f(rng, 50.0))
        struct.pack_into("<f", wk, 0x60, rand_f(rng, 30.0))
    return bytes(wk)


def test_contact(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        wk = make_work(rng)
        p = run.put("in_wk.bin", wk)
        run(["contact", p])
        nat = run.out("out_wk.bin")
        pc, st, arena = o.run_contact_matrix(wk)
        if nat != pc:
            bad += 1
            if bad < 6:
                print("CONTACT mismatch", i, diff_bytes(nat, pc, 12))
                for off in (0x210, 0x214, 0x218, 0x1e0, 0x1e4, 0x1e8, 0x1f0, 0x1f4, 0x1f8):
                    print("  ", hex(off), frombits(struct.unpack_from("<I", nat, off)[0]),
                          frombits(struct.unpack_from("<I", pc, off)[0]))
        if st[0] != 0 or st[2] != ARENA:
            bad += 1
            if bad < 6:
                print("CONTACT stack state", i, st)
    print("contact: %d cases, %d mismatches" % (n, bad))
    return bad


def test_maxvel(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        wk = make_work(rng, contact_only=False)
        p = run.put("in_wk.bin", wk)
        nat_res = run(["maxvel", p])
        nat = run.out("out_wk.bin")
        pc, eax, st, arena = o.run_max_velocity(wk)
        if nat != pc or int(nat_res) != (eax & 1):
            bad += 1
            if bad < 6:
                print("MAXVEL mismatch", i, nat_res, eax, diff_bytes(nat, pc, 12))
                for off in (0x5c, 0x60, 0x64, 0x50, 0x54, 0x58, 0x44, 0x210):
                    print("  ", hex(off), frombits(struct.unpack_from("<I", nat, off)[0]),
                          frombits(struct.unpack_from("<I", pc, off)[0]))
        if st[0] != 0 or st[2] != ARENA:
            bad += 1
            if bad < 6:
                print("MAXVEL stack state", i, st)
    print("maxvel: %d cases, %d mismatches" % (n, bad))
    return bad


def test_impact(o, run, rng, n, base):
    bad = 0
    for i in range(n):
        rng.seed(base + i)
        m = rand_affine(rng)
        mode = i % 5
        if mode == 0:
            motion = (0.0, 0.0, 0.0)
        elif mode == 1:
            motion = (rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1))
        else:
            motion = (rand_f(rng, 10.0), rand_f(rng, 10.0), rand_f(rng, 10.0))
        if i % 7 == 0:
            wall = (0.0, 0.0, 0.0)
        else:
            wx, wy, wz = rand_f(rng, 2.0), rand_f(rng, 2.0), rand_f(rng, 2.0)
            lw = (wx * wx + wy * wy + wz * wz) ** 0.5
            wall = (wx / lw, wy / lw, wz / lw) if lw > 0 else (0.0, 0.0, 0.0)
            # Keep |dot| strictly inside the CRT acos domain: the PC error
            # path calls the runtime's matherr machinery, which the oracle
            # does not map (native returns the same indefinite NaN).
            lm = (motion[0] ** 2 + motion[1] ** 2 + motion[2] ** 2) ** 0.5
            if lm > 0:
                dot = sum(a * b for a, b in zip(motion, wall)) / lm
                if abs(dot) >= 0.999:
                    wall = (0.0, 0.0, 0.0) if i % 2 else (0.0, 1.0, 0.0)
                    if abs(sum(a * b for a, b in zip(motion, wall)) / lm) >= 0.999:
                        wall = (1.0, 0.0, 0.0) if abs(motion[0]) / lm < 0.9 else (0.0, 0.0, 1.0)
                        if abs(sum(a * b for a, b in zip(motion, wall)) / lm) >= 0.999:
                            wall = (0.0, 0.0, 0.0)
        pm = run.put("in_m.bin", struct.pack("<3f", *motion))
        pw = run.put("in_w.bin", struct.pack("<3f", *wall))
        pmx = run.put("in_mx.bin", struct.pack("<16f", *m))
        nat = run(["impact", pm, pw, pmx])
        nb = int(nat, 16)
        pb = struct.unpack("<Q", struct.pack("<d", o.run_wall_impact(motion, wall, m)))[0]
        if nb != pb:
            bad += 1
            if bad < 8:
                print("IMPACT mismatch", i, mode, motion, wall, hex(nb), hex(pb))
    print("impact: %d cases, %d mismatches" % (n, bad))
    return bad


TESTS = {
    "timer": test_timer,
    "rebound": test_rebound,
    "reboundf": test_reboundf,
    "dir": test_dir,
    "contact": test_contact,
    "maxvel": test_maxvel,
    "impact": test_impact,
}


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--image", required=True, help="unpacked memory image (see unpack_image.py)")
    ap.add_argument("--runner", required=True, help="native collision_runner executable")
    ap.add_argument("--skip-hash-check", action="store_true",
                    help="accept an image whose SHA-256 differs from the known Steam build")
    ap.add_argument("--scale", type=int, default=1, help="multiply each case count (default 1)")
    a = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="or2col_") as tmp:
        o = CollisionOracle(image_path=a.image, skip_hash_check=a.skip_hash_check)
        run = Runner(a.runner, tmp)
        total = 0
        cases = 0
        for name, count, seed in CASES:
            n = count * a.scale
            cases += n
            total += TESTS[name](o, run, random.Random(seed), n, seed)
        print("total: %d cases, %d mismatches" % (cases, total))
    return 1 if total else 0


if __name__ == "__main__":
    sys.exit(main())
