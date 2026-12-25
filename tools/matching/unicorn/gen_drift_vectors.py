#!/usr/bin/env python3
"""Generate the C++ expectation tables used by tools/tests/test_drift_transitions.cpp
from the Unicorn oracle (original PC bytes).

Usage:
  python gen_drift_vectors.py --image unpacked_image.bin [--skip-hash-check]
"""
import argparse, os, random, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from pc_oracle import Oracle
ap = argparse.ArgumentParser()
ap.add_argument("--image", required=True, help="unpacked memory image (see unpack_image.py)")
ap.add_argument("--skip-hash-check", action="store_true")
ARGS = ap.parse_args()

def fbits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]

def h32(x):
    return "0x%08xu" % (x & 0xffffffff)

def h16(x):
    return "0x%04xu" % (x & 0xffff)

o = Oracle(image_path=ARGS.image, skip_hash_check=ARGS.skip_hash_check)

# ---------------- curve vectors ----------------
print("// ---- rear_grip_curve_4a3260 ----")
curve_cases = [
    ("base index 0", 0, 0, 0, 0, 1.5, 5.0),
    ("base index 1", 0, 0, 0, 1, 2.0, 6.0),
    ("base index 2", 0, 0, 0, 2, 0.5, 4.0),
    ("blend sin=1 timer 0", 10, 0, 0x4000, 0, 1.5, 5.0),
    ("blend sin=1/2", 10, 0, 0x2000, 0, 1.5, 5.0),
    ("blend negative sin", 10, 0, -0x4000, 1, 2.0, 6.0),
    ("timer clamp high", 10, 1000, 0x4000, 0, 1.5, 5.0),
    ("timer clamp low", 10, -50, 0x4000, 0, 1.5, 5.0),
    ("timer fractional", 1, 90, 0x1000, 1, 2.0, 6.0),
    ("timer one", 1, 1, 0x4000, 0, 1.5, 5.0),
]
for name, timer, d94, d46, idx, base, target in curve_cases:
    ev = bytearray(0x1000); pa = bytearray(0x4000)
    ev[0xd36] = timer
    struct.pack_into("<i", ev, 0xd94, d94)
    struct.pack_into("<h", ev, 0xd46, d46)
    struct.pack_into("<f", pa, (idx + 0x32) * 0x4c, base - 2.0)
    struct.pack_into("<f", pa, (idx + 0x36) * 0x4c, target)
    got = o.run_rear_grip_curve(ev, pa, idx)
    print(f'    {{"{name}", {timer}, {d94}, {d46}, {idx}, {base!r}f, {target!r}f, {h32(fbits(got))}}},')

# ---------------- rear grip ctrl vectors ----------------
print("// ---- rear_grip_ctrl ----")
rgc_cases = [
    # name, timer, gear, c1,c2,c3, running, steer, prod, p202, side, wf, low, high, a_neg, a_zero, a_pos, v1,v2,o1,o2
    ("timer decrement", 5, 0, 0,0,0, 0, 0,0,0, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("timer floor", 0, 0, 0,0,0, 0, 0,0,0, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("volume2 rising edge", 0, 0, 0,0,0, 0, 0,0,0, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,11,100,10),
    ("volume2 edge blocked v1", 0, 0, 0,0,0, 0, 0,0,0, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 250,11,100,10),
    ("volume1 falling edge", 0, 0, 0,0,0, 0, 0,0,0, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,11,250,11),
    ("manual counters", 0, 1, 3,0,1, 0, 0,0,0, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("stationary", 0, 0, 0,0,0, 0, 0,0,0, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("assist negative product", 2, 0, 0,0,0, 100, 0x400, -1, 0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("assist zero product", 2, 0, 0,0,0, 100, 0x400, 0, 0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("assist positive product", 2, 0, 0,0,0, 100, 0x400, 1, 0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("assist steer clamp 0x600", 2, 0, 0,0,0, 100, 0x700, 1, 0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("assist x one", 2, 0, 0,0,0, 100, 0x400, 1, 0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("assist x zero", 2, 0, 0,0,0, 100, 0x400, 1, 0x4000, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("assist negative steer", 2, 0, 0,0,0, 100, -0x400, 1, -0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("work bit3 blend", 2, 0, 0,0,0, 100, 0x4000, 1, 0x7f00, 0.0, 8, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("high steer side", 2, 0, 0,0,0, 100, 0x3900, 0, 0, 1.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("high steer side mismatch", 2, 0, 0,0,0, 100, 0x3900, 0, 0, -1.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("high steer negative", 2, 0, 0,0,0, 100, -0x3900, 0, 0, -1.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("clamp upper", 2, 0, 0,0,0, 100, 0x400, 0, 0x7f00, 0.0, 0, 5.0,-3.0, 5.0,5.0,5.0, 100,5,100,5),
    ("clamp lower", 2, 0, 0,0,0, 100, 0x400, 0, 0x7f00, 0.0, 0, 0.25,0.5, -5.0,-5.0,-5.0, 100,5,100,5),
    ("steer below threshold", 2, 0, 0,0,0, 100, 0x2ff, 1, 0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
    ("steer threshold", 2, 0, 0,0,0, 100, 0x300, 1, 0x7f00, 0.0, 0, 0.25,0.5, 0.1,0.2,0.3, 100,5,100,5),
]
for (name, timer, gear, c1, c2, c3, running, steer, prod, p202, side, wf,
     low, high, a_neg, a_zero, a_pos, v1, v2, o1, o2) in rgc_cases:
    ev = bytearray(0x1000); wk = bytearray(0x1000); pa = bytearray(0x4000)
    ev[0xd36] = timer; ev[0x13] = gear
    struct.pack_into("<iii", ev, 0xd94, c1, c2, c3)
    struct.pack_into("<I", ev, 0x1f4, running)
    struct.pack_into("<h", ev, 0x4e, steer)
    struct.pack_into("<h", ev, 0x16a, prod)
    struct.pack_into("<h", ev, 0x202, p202)
    struct.pack_into("<f", ev, 0x26c, side)
    wk[0x244] = wf
    struct.pack_into("<f", pa, 0x1d18, low)
    struct.pack_into("<f", pa, 0x1d64, high)
    struct.pack_into("<f", pa, 0x1c34, a_neg)
    struct.pack_into("<f", pa, 0x1c80, a_zero)
    struct.pack_into("<f", pa, 0x1ccc, a_pos)
    oe, ow = o.run_rear_grip_ctrl(ev, wk, pa, v1, v2, o1, o2)
    d36 = oe[0xd36]
    c1o, c2o, c3o = struct.unpack_from("<iii", oe, 0xd94)
    d38 = struct.unpack_from("<I", oe, 0xd38)[0]
    print(f'    {{"{name}", {timer}, {gear}, {{{c1},{c2},{c3}}}, {h32(running)}, {steer}, {prod}, {p202}, {side!r}f, {wf}, '
          f'{{{low!r}f,{high!r}f,{a_neg!r}f,{a_zero!r}f,{a_pos!r}f}}, {{{v1},{v2},{o1},{o2}}}, '
          f'{d36}, {{{c1o},{c2o},{c3o}}}, {h32(d38)}}},')

# ---------------- slip angle vectors ----------------
print("// ---- slip_angle_ctrl ----")
slip_cases = []
base_params = dict(
    p0=1.0, p130=1.0, p214=1.0, p2010=1.0, max_delta=100,
    p2308=1.0, p22bc=0.1, p2354=0.2, p23a0=1.0, p23ec=0.05,
    base0=0.0, base1=0.0, table0=2.0, table1=4.0,
    # table A (timer>=12): a0=0x1db0 b0=0x1e48 a1=0x1dfc b1=0x1e94
    A=(0.1, 0.7, 0.2, 1.4), B=(0.3, 0.9, 0.4, 1.8),
)
# (name, timer, d46, d48, d4a, d32, d202, d3c, speed, grip, steer, 2f0, disabled, gate, assist, work dot)
slip_cases = [
    ("timer 0 straight", 0, 0, 0, 0, 0, 0, 0.0, 1.0, 0.0, 0, 0, 0, 0, 0.0, 0.0),
    ("timer 11 table B", 11, 0, 0, 0, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("timer 12 table A", 12, 0, 0, 0, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("speed low clamp", 12, 0, 0, 0, 0x400, 0x2000, 0.0, 0.5, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("speed high clamp", 12, 0, 0, 0, 0x400, 0x2000, 0.0, 2.5, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("d4a negative d46 below", 12, -0x1000, 10, -0x800, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("d4a negative d46 positive", 12, 0x500, 10, -0x800, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("d4a negative d46 zero", 12, 0, 10, -0x800, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("d4a positive d46 above", 12, 0x2000, 10, 0x800, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("d4a positive d46 negative", 12, -0x500, 10, 0x800, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("opposite flag active", 12, 0x600, 10, 0, 0x400, 0x4000, 0.2, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("opposite flag inactive", 12, 0x600, 10, 0, 0x400, 0, 0.2, 1.0, 0.5, 0x400, 0, 0, 0, 0.0, 0.0),
    ("disabled resets", 12, 0x400, 10, 0, 0x400, 0x2000, 0.0, 1.0, 0.5, 0x400, 0, 1, 0, 0.0, 0.0),
    ("assist gate on", 12, 0x100, 0, 0, 0x400, 0x2000, 0.0, 1.0, 1.0, 0x400, 0, 0, 1, 0.5, 0.0, 4.0),
    ("assist gate off state high", 12, 0x100, 0, 0, 0x400, 0x2000, 0.0, 1.0, 1.0, 0x400, 0, 0, 1, 1.0, 0.0, 4.0),
    ("assist blocked flag", 12, 0x100, 0, 0, 0x400, 0x2000, 0.0, 1.0, 1.0, 0x400, 2, 0, 1, 0.5, 0.0, 4.0),
    ("assist steer clamp", 12, 0x100, 0, 0, 0x400, 0x2000, 0.0, 1.0, 1.0, 0x7fff, 0, 0, 1, 0.5, 0.0, 4.0),
    ("work dot drives cos", 12, 0x1000, 20, 0, 0x400, 0x2000, 0.0, 1.5, 0.8, 0x100, 0, 0, 0, 0.0, 0.75),
    ("max delta clamp", 12, 0, 0, 0, 0x4000, 0x7f00, 0.0, 1.5, 1.0, 0x100, 0, 0, 0, 0.0, 0.0),
    ("angle upper saturation", 12, 0x33f0, 0, 0, 0x7fff, 0x7f00, 0.0, 1.5, 1.0, 0x100, 0, 0, 0, 0.0, 0.0),
    ("angle lower saturation", 12, -0x33f0, 0, 0, -0x7fff, -0x7f00, 0.0, 1.5, 1.0, 0x100, 0, 0, 0, 0.0, 0.0),
    ("grip clamp negative", 12, 0x300, 50, 0, 0x400, 0x2000, 0.0, 1.0, -1.0, 0x400, 0, 0, 0, 0.0, 0.0),
    ("grip clamp high", 12, 0x300, 50, 0, 0x400, 0x2000, 0.0, 1.0, 2.0, 0x400, 0, 0, 0, 0.0, 0.0),
]
for case in slip_cases:
    name, timer, d46, d48, d4a, d32, d202, d3c, speed, grip, steer, f2f0, disabled, gate, assist, dot = case[:16]
    p0 = case[16] if len(case) > 16 else 1.0
    ev = bytearray(0x1000); wk = bytearray(0x1000); pa = bytearray(0x4000)
    ev[0xd36] = timer
    struct.pack_into("<h", ev, 0xd46, d46)
    struct.pack_into("<h", ev, 0xd48, d48)
    struct.pack_into("<h", ev, 0xd4a, d4a)
    struct.pack_into("<h", ev, 0x32, d32)
    struct.pack_into("<h", ev, 0x202, d202)
    struct.pack_into("<f", ev, 0xd3c, d3c)
    struct.pack_into("<f", ev, 0x1c4, speed)
    struct.pack_into("<f", ev, 0xd38, grip)
    struct.pack_into("<h", ev, 0x4e, steer)
    ev[0x2f0] = f2f0
    ev[0x283] = disabled
    struct.pack_into("<f", pa, 0, p0)
    struct.pack_into("<f", pa, 0x130, base_params["p130"])
    struct.pack_into("<f", pa, 0x214, base_params["p214"])
    struct.pack_into("<f", pa, 0x2010, base_params["p2010"])
    struct.pack_into("<f", pa, 0x205c, float(base_params["max_delta"]))
    struct.pack_into("<f", pa, 0x2308, base_params["p2308"])
    struct.pack_into("<f", pa, 0x22bc, base_params["p22bc"])
    struct.pack_into("<f", pa, 0x2354, base_params["p2354"])
    struct.pack_into("<f", pa, 0x23a0, base_params["p23a0"])
    struct.pack_into("<f", pa, 0x23ec, base_params["p23ec"])
    struct.pack_into("<f", pa, 0xed8, base_params["base0"])
    struct.pack_into("<f", pa, 0xf24, base_params["base1"])
    struct.pack_into("<f", pa, 0x1008, base_params["table0"])
    struct.pack_into("<f", pa, 0x1054, base_params["table1"])
    for base, vals in ((0x1db0, (base_params["A"][0], base_params["A"][2])),):
        pass
    struct.pack_into("<f", pa, 0x1db0, base_params["A"][0])
    struct.pack_into("<f", pa, 0x1e48, base_params["A"][1])
    struct.pack_into("<f", pa, 0x1dfc, base_params["A"][2])
    struct.pack_into("<f", pa, 0x1e94, base_params["A"][3])
    struct.pack_into("<f", pa, 0x1ee0, base_params["B"][0])
    struct.pack_into("<f", pa, 0x1f78, base_params["B"][1])
    struct.pack_into("<f", pa, 0x1f2c, base_params["B"][2])
    struct.pack_into("<f", pa, 0x1fc4, base_params["B"][3])
    # work vectors: 0x50.. = (dot, 0, 0); 0x628.. = (1,0,0) so dot product = dot
    struct.pack_into("<f", wk, 0x50, dot)
    struct.pack_into("<f", wk, 0x628, 1.0)
    oe, ow = o.run_slip(ev, wk, pa, gate, assist)
    d44, d46o, d48o = struct.unpack_from("<HHH", oe, 0xd44)
    d3co = struct.unpack_from("<I", oe, 0xd3c)[0]
    print(f'    {{"{name}", {timer}, {d46}, {d48}, {d4a}, {d32}, {d202}, {d3c!r}f, {speed!r}f, {grip!r}f, {steer}, {f2f0}, {disabled}, {gate}, {assist!r}f, {dot!r}f, '
          f'{{0x{d44:04x}, 0x{d46o:04x}, 0x{d48o:04x}}}, {h32(d3co)}}},')

# ---------------- cornering vectors ----------------
print("// ---- cornering_ctrl ----")
corner_cases = [
    # name, steer, d44, d32, d46, running, d40, vx,vy,vz, yaw, ax,ay,az, p130, p214
    ("steer above range", 0x4001, 0x100, 0x200, 0x300, 100, 0.1, 1.0, 2.0, 3.0, 0.05, 0.0, 1.0, 0.0, 1.0, 1.0),
    ("steer below range", -0x4001, 0x100, 0x200, 0x300, 100, 0.1, 1.0, 2.0, 3.0, 0.05, 0.0, 1.0, 0.0, 1.0, 1.0),
    ("steer min allowed", -0x4000, 0x100, 0x200, 0x300, 100, 0.1, 1.0, 2.0, 3.0, 0.05, 0.0, 1.0, 0.0, 1.0, 1.0),
    ("steer max allowed", 0x4000, 0x100, 0x200, 0x300, 100, 0.1, 1.0, 2.0, 3.0, 0.05, 0.0, 1.0, 0.0, 1.0, 1.0),
    ("not running", 0, 0x100, 0x200, 0x300, 0, 0.1, 1.0, 2.0, 3.0, 0.05, 0.0, 1.0, 0.0, 1.0, 1.0),
    ("equal angles", 0x100, 0, 0x100, 0x100, 100, 0.0245, 1.0, 2.0, 3.0, 0.25, 0.0, 1.0, 0.0, 1.0, 1.0),
    ("equal angles nonzero yaw", 0x100, 0, 0x100, 0x100, 100, 0.0, 1.0, 2.0, 3.0, 0.25, 0.0, 1.0, 0.0, 1.0, 1.0),
    ("general small steer", 0x200, 0x100, 0x80, 0x180, 100, 0.0, 3.0, 1.0, -2.0, 0.1, 0.0, 1.0, 0.0, 1.2, 2.0),
    ("general large theta1", 0x400, 0x200, 0x300, 0x5000, 100, 0.2, -5.0, 2.0, 4.0, -0.3, 0.2, 0.9, -0.1, 0.8, 1.5),
    ("general theta0 gt theta1", 0x300, 0x300, 0x400, 0x100, 100, -0.5, 2.0, -2.0, 1.0, 0.4, 0.0, 0.0, 1.0, 1.5, 0.7),
    ("general negative theta1", -0x200, -0x100, -0x80, -0x180, 100, 0.3, 1.0, 0.0, 0.0, -0.2, 0.0, 1.0, 0.0, 2.0, 1.0),
    ("general negative steer", -0x100, 0x80, -0x40, 0x60, 100, 0.0, 0.5, 0.5, 0.5, 0.0, 0.3, 0.4, 0.5, 1.0, 3.0),
]
for (name, steer, d44, d32, d46, running, d40, vx, vy, vz, yaw, ax, ay, az, p130, p214) in corner_cases:
    ev = bytearray(0x1000); wk = bytearray(0x1000); pa = bytearray(0x4000)
    struct.pack_into("<h", ev, 0x4e, steer)
    struct.pack_into("<h", ev, 0xd44, d44)
    struct.pack_into("<h", ev, 0x32, d32)
    struct.pack_into("<h", ev, 0xd46, d46)
    struct.pack_into("<I", ev, 0x1f4, running)
    struct.pack_into("<f", ev, 0xd40, d40)
    struct.pack_into("<3f", wk, 0x14c, vx, vy, vz)
    struct.pack_into("<f", wk, 0x144, yaw)
    struct.pack_into("<3f", wk, 0x628, ax, ay, az)
    for base in (0x100, 0x1e0):
        for k in range(16):
            struct.pack_into("<f", wk, base + 4 * k, 0.25 * (k + 1))
    struct.pack_into("<f", pa, 0x130, p130)
    struct.pack_into("<f", pa, 0x214, p214)
    mat = struct.pack("<16f", *[0.1 * (k + 1) for k in range(16)])
    oe, ow, st, arena = o.run_cornering(ev, wk, pa, mat)
    d40o = struct.unpack_from("<I", oe, 0xd40)[0]
    cc, d0, d4 = struct.unpack_from("<3f", ow, 0xcc)
    c0, c4, c8 = struct.unpack_from("<3I", ow, 0xc0)
    print(f'    {{"{name}", {steer}, {d44}, {d32}, {d46}, {h32(running)}, {d40!r}f, {{{vx!r}f,{vy!r}f,{vz!r}f}}, {yaw!r}f, {{{ax!r}f,{ay!r}f,{az!r}f}}, {p130!r}f, {p214!r}f, '
          f'{h32(d40o)}, {h32(fbits(cc))}, {h32(fbits(d0))}, {h32(fbits(d4))}, {h32(c0)}, {h32(c4)}, {h32(c8)}}},')

# one full matrix expectation for a general case
ev = bytearray(0x1000); wk = bytearray(0x1000); pa = bytearray(0x4000)
struct.pack_into("<h", ev, 0x4e, 0x200)
struct.pack_into("<h", ev, 0xd44, 0x100)
struct.pack_into("<h", ev, 0x32, 0x80)
struct.pack_into("<h", ev, 0xd46, 0x180)
struct.pack_into("<I", ev, 0x1f4, 100)
struct.pack_into("<f", ev, 0xd40, 0.0)
struct.pack_into("<3f", wk, 0x14c, 3.0, 1.0, -2.0)
struct.pack_into("<f", wk, 0x144, 0.1)
struct.pack_into("<3f", wk, 0x628, 0.0, 1.0, 0.0)
for base in (0x100, 0x1e0):
    for k in range(16):
        struct.pack_into("<f", wk, base + 4 * k, 0.25 * (k + 1))
struct.pack_into("<f", pa, 0x130, 1.2)
struct.pack_into("<f", pa, 0x214, 2.0)
mat = struct.pack("<16f", *[0.1 * (k + 1) for k in range(16)])
oe, ow, st, arena = o.run_cornering(ev, wk, pa, mat)
print("// matrix slot after general small steer (k=0..15):")
print("    static const std::uint32_t kCornerMatrix[16] = {")
for k in range(0, 16, 4):
    print("        " + ", ".join(h32(w) for w in struct.unpack_from("<4I", arena, 4 * k)) + ",")
print("    };")
print("// slot 1 (pushed matrix after rotate/multiply) k=0..15:")
print("    static const std::uint32_t kCornerSlot1[16] = {")
for k in range(0, 16, 4):
    print("        " + ", ".join(h32(w) for w in struct.unpack_from("<4I", arena, 64 + 4 * k)) + ",")
print("    };")
