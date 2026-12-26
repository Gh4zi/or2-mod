#!/usr/bin/env python3
"""Unicorn oracle for the reconstructed PC stream-job helpers.

Compares the original PC bytes of
  0x423400  file-cache slot reservation
  0x423F90  read request cancel
  0x424080  clear cached disc path
  0x424430  pool init
  0x4244F0  pool alloc
  0x424580  pool free
(see tools/matching/data/src/m4/stream_jobs.cpp) against the native runner
(tools/matching/unicorn/stream_jobs_runner.cpp) over deterministic scenarios.

Usage:
  python compare_stream_jobs.py --image unpacked_image.bin --runner stream_jobs_runner.exe
Exit code 0 only when every output line matches.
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
STACK = 0x10000000
STACK_TOP = 0x100f0000
RET = 0x30003000
IAT_BASE = 0x70000000
HEAP = 0x31000000
TABLE = 0x31100000
OUT = 0x31101000
POOL = 0x31102000
EXT = 0x31103000
JOBREG = 0x31110000
OBJREG = 0x31120000
OPSREG = 0x31130000
QNODES = 0x31140000
STUBS = 0x20400000
CANCEL_STUB = STUBS + 0x100

V_423400, V_423F90, V_424430 = 0x423400, 0x423f90, 0x424430
V_4244F0, V_424580 = 0x4244f0, 0x424580
V_MALLOC = 0x580253

G_955AA0, G_955A98, G_955A9C = 0x955aa0, 0x955a98, 0x955a9c
G_955AAC, G_955AA4, G_955A90, G_955A88, G_955A5C = (
    0x955aac, 0x955aa4, 0x955a90, 0x955a88, 0x955a5c)


def u32(b, o=0):
    return struct.unpack_from("<I", b, o)[0]


class Pc:
    def __init__(self, image):
        self.image = image
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        mu = self.mu
        mu.mem_map(BASE, (len(image) + 0xfff) & ~0xfff)
        mu.mem_write(BASE, image)
        for base, size in ((STACK, 0x100000), (RET & ~0xfff, 0x1000),
                           (IAT_BASE, 0x10000), (STUBS, 0x10000),
                           (HEAP, 0x100000), (TABLE, 0x1000), (OUT, 0x1000),
                           (POOL, 0x1000), (EXT, 0x1000), (JOBREG, 0x1000),
                           (OBJREG, 0x1000), (OPSREG, 0x1000), (QNODES, 0x1000)):
            mu.mem_map(base, size)
        wait_t = u32(image, 0x596114 - BASE)
        create_t = u32(image, 0x596118 - BASE)
        release_t = u32(image, 0x59611c - BASE)
        resume_t = u32(image, 0x596124 - BASE)
        for name, t in (("WaitForSingleObject", wait_t),
                        ("CreateSemaphoreA", create_t),
                        ("ReleaseSemaphore", release_t),
                        ("ResumeThread", resume_t)):
            if not (IAT_BASE <= t < IAT_BASE + 0x10000):
                raise RuntimeError("unexpected %s IAT target %08x" % (name, t))
        self.hooks = {
            wait_t: self.h_wait, create_t: self.h_createsem,
            release_t: self.h_release, resume_t: self.h_resume,
            V_MALLOC: self.h_malloc, CANCEL_STUB: self.h_cancel,
        }
        for addr in self.hooks:
            mu.hook_add(UC_HOOK_CODE, self.hook, begin=addr, end=addr)
        mu.mem_write(STACK_TOP - 4, struct.pack("<I", RET))
        mu.reg_write(UC_X86_REG_ESP, STACK_TOP - 4)
        self.out = []

    # ---- memory helpers
    def rd(self, addr, n):
        return bytes(self.mu.mem_read(addr, n))

    def p32(self, addr, v):
        self.mu.mem_write(addr, struct.pack("<I", v & 0xffffffff))

    def g32(self, addr):
        return u32(self.rd(addr, 4))

    def emit(self, s):
        self.out.append(s.rstrip("\n"))

    # ---- return helpers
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

    # ---- hooks
    def hook(self, mu, addr, size, ud):
        fn = self.hooks.get(addr)
        if fn:
            fn(mu)

    def h_wait(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        h = self.g32(esp + 4)
        ms = self.g32(esp + 8)
        if h == 0xA1:
            r = 1 if self.fail_a else 0
        elif h == 0xB2:
            r = 1 if self.fail_b else 0
        else:
            r = 0
        self.emit("wait h=%x ms=%x -> %d" % (h, ms, r))
        self._ret_stdcall(mu, r, 2)

    def h_createsem(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        init = self.g32(esp + 8)
        mx = self.g32(esp + 0xc)
        h = 0x50000001 + self.sem_count
        self.sem_count += 1
        self.emit("createsem init=%d max=%d -> %x" % (init, mx, h))
        self._ret_stdcall(mu, h, 4)

    def h_release(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        h = self.g32(esp + 4)
        cnt = self.g32(esp + 8)
        prev = self.g32(esp + 0xc)
        if prev:
            self.p32(prev, 0)
        self.emit("release h=%x cnt=%d -> 1" % (h, cnt))
        self._ret_stdcall(mu, 1, 3)

    def h_resume(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        h = self.g32(esp + 4)
        self.emit("resume h=%x" % h)
        self._ret_stdcall(mu, 0, 1)

    def h_malloc(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        size = self.g32(esp + 4)
        off = (self.heap_cursor + 15) & ~15
        self.heap_cursor = off + size
        if off + size <= 0x100000:
            self.mu.mem_write(HEAP + off, b"\0" * size)
        self.emit("malloc size=%x -> a%x" % (size, off))
        self._ret_cdecl(mu, HEAP + off)

    def h_cancel(self, mu):
        esp = mu.reg_read(UC_X86_REG_ESP)
        obj = self.g32(esp + 4)
        idx = -1
        for i in range(6):
            if OBJREG + i * 0x40 == obj:
                idx = i
        self.emit("cancel obj=%d" % idx)
        self._ret_cdecl(mu, 0)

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

    # ---- reference formatting
    @staticmethod
    def ref_alloc(p, base):
        return "0" if not p else "a%x" % ((p - base) & 0xffffffff)

    @staticmethod
    def ref_node(p, alloc):
        if not p:
            return "0"
        if alloc and alloc <= p < alloc + 0x4000:
            return "a%x" % (p - alloc)
        if EXT <= p < EXT + 8 * 0xc and (p - EXT) % 0xc == 0:
            return "e%d" % ((p - EXT) // 0xc)
        return "?%x" % p

    # ---- 0x423400
    def scn_423400(self, tag, count, cursor, init, key, subkey):
        self.mu.mem_write(TABLE, b"\0" * 0x100)
        for i, e in enumerate(init):
            self.p32(TABLE + i * 0x10, e[0])
            self.p32(TABLE + i * 0x10 + 8, e[2])
            self.p32(TABLE + i * 0x10 + 0xc, e[3])
        self.p32(G_955AA0, count)
        self.p32(G_955A9C, cursor)
        self.p32(G_955A98, TABLE)
        self.p32(OUT, 0xdeadbeef)
        r = self.call(V_423400, regs={UC_X86_REG_EBX: key, UC_X86_REG_EDI: subkey},
                      args=[OUT]) & 0xffffffff
        out = self.g32(OUT)
        cur = self.g32(G_955A9C)
        parts = []
        for i in range(count):
            k = self.g32(TABLE + i * 0x10)
            s = self.g32(TABLE + i * 0x10 + 8)
            u = self.g32(TABLE + i * 0x10 + 0xc)
            parts.append("%x/%x/%u" % (k, s, u))
        self.emit("423400 %s key=%x sub=%x ret=%d out=%x cursor=%u tbl=[%s]"
                  % (tag, key, subkey, r, out, cur, ",".join(parts)))

    def run_423400(self):
        t1 = [(1, 0, 0, 1), (2, 0, 0, 0), (3, 0, 0, 2), (4, 0, 0, 0)]
        t3 = [(1, 0, 0, 1), (2, 0, 0, 1), (3, 0, 0, 0), (4, 0, 0, 1)]
        t4 = [(1, 0, 0, 0), (2, 0, 0, 1), (3, 0, 0, 1)]
        t5 = [(0, 0, 0, 0)]
        t6 = [(7, 0, 8, 1), (7, 0, 9, 2)]
        t8 = [(5, 0, 6, 0), (1, 0, 2, 1)]
        self.scn_423400("c1", 4, 0, t1, 3, 0)
        self.scn_423400("c2", 4, 0, t1, 5, 6)
        self.scn_423400("c3", 4, 3, t3, 9, 9)
        self.scn_423400("c4", 3, 2, t4, 9, 9)
        self.scn_423400("c5", 1, 0, t5, 7, 8)
        self.scn_423400("c6", 2, 0, t6, 7, 9)
        self.scn_423400("c7", 2, 0, t6, 7, 8)
        self.scn_423400("c8", 2, 0, t8, 5, 6)
        duplicate = [(7, 0, 8, 0xffffffff), (7, 0, 8, 2)]
        self.scn_423400("first-hit", 2, 1, duplicate, 7, 8)
        self.scn_423400("last-free", 4, 3, t1, 9, 1)
        self.scn_423400("skip-busy", 4, 0, t1, 9, 1)

    # ---- 0x424430
    def scn_424430(self, tag, count, stride, create_sem):
        self.heap_cursor = 0
        self.mu.mem_write(POOL, b"\0" * 0x20)
        ret = self.call(V_424430, regs={UC_X86_REG_EAX: count,
                                        UC_X86_REG_EBX: POOL,
                                        UC_X86_REG_EDI: stride},
                        args=[create_sem]) & 0xffffffff
        head = self.g32(POOL)
        tail = self.g32(POOL + 4)
        sem = self.g32(POOL + 8)
        alloc = self.g32(POOL + 0xc)
        if alloc:
            ret_s = self.ref_alloc(ret, alloc)
            head_s = self.ref_alloc(head, alloc)
            tail_s = self.ref_alloc(tail, alloc)
        else:
            ret_s = head_s = tail_s = "0"
        self.emit("424430 %s count=%d stride=%x sem=%d ret=%s head=%s tail=%s semh=%x"
                  % (tag, count, stride, create_sem, ret_s, head_s, tail_s, sem))
        for i in range(count):
            n = alloc + count * stride + i * 0xc
            data = self.g32(n)
            nxt = self.g32(n + 4)
            prv = self.g32(n + 8)
            self.emit("424430 %s n%d data=%x next=%s prev=%s"
                      % (tag, i, (data - alloc) & 0xffffffff,
                         self.ref_alloc(nxt, alloc), self.ref_alloc(prv, alloc)))

    def run_424430(self):
        self.scn_424430("p1", 0, 8, 0)
        self.scn_424430("p2", 0, 8, 1)
        self.scn_424430("p3", 3, 0x10, 0)
        self.scn_424430("p4", 1, 0x20, 1)
        self.scn_424430("p5", 2, 0x18, 0)

    # ---- pool helpers
    def ext_reset(self):
        self.mu.mem_write(EXT, b"\0" * (8 * 0xc))
        for i in range(8):
            self.p32(EXT + i * 0xc, 0x1000 + i * 0x10)

    def manual_pool(self, count, sem):
        for i in range(count):
            nxt = EXT + (i + 1) * 0xc if i + 1 < count else 0
            prv = EXT + (i - 1) * 0xc if i > 0 else 0
            self.p32(EXT + i * 0xc + 4, nxt)
            self.p32(EXT + i * 0xc + 8, prv)
        self.p32(POOL, EXT if count else 0)
        self.p32(POOL + 4, EXT + (count - 1) * 0xc if count else 0)
        self.p32(POOL + 8, sem)
        self.p32(POOL + 0xc, 0)

    def dump_pool(self, tag, n_ext, n_arena, stride):
        alloc = self.g32(POOL + 0xc)
        head = self.g32(POOL)
        tail = self.g32(POOL + 4)
        sem = self.g32(POOL + 8)
        self.emit("%s head=%s tail=%s sem=%x"
                  % (tag, self.ref_node(head, alloc), self.ref_node(tail, alloc), sem))
        for i in range(n_ext):
            n = EXT + i * 0xc
            self.emit("%s e%d next=%s prev=%s"
                      % (tag, i, self.ref_node(self.g32(n + 4), alloc),
                         self.ref_node(self.g32(n + 8), alloc)))
        if n_arena > 0 and alloc:
            for i in range(n_arena):
                off = n_arena * stride + i * 0xc
                n = alloc + off
                self.emit("%s a%x next=%s prev=%s"
                          % (tag, off, self.ref_node(self.g32(n + 4), alloc),
                             self.ref_node(self.g32(n + 8), alloc)))

    # ---- 0x4244F0
    def scn_4244f0(self, tag, count, sem, fail, calls):
        self.ext_reset()
        self.manual_pool(count, sem)
        self.fail_a = fail
        for c in range(1, calls + 1):
            r = self.call(V_4244F0, regs={UC_X86_REG_EAX: POOL}) & 0xffffffff
            alloc = self.g32(POOL + 0xc)
            self.emit("4244f0 %s call%d sem=%x ret=%s"
                      % (tag, c, self.g32(POOL + 8), self.ref_node(r, alloc)))
            self.dump_pool("4244f0 %s call%d" % (tag, c), count, 0, 0)

    def run_4244f0(self):
        self.scn_4244f0("a1", 0, 0, 0, 1)
        self.scn_4244f0("a2", 3, 0, 0, 4)
        self.scn_4244f0("a3", 2, 0xA1, 1, 1)
        self.scn_4244f0("a4", 2, 0xA1, 0, 1)
        self.scn_4244f0("a5", 0, 0xA1, 0, 1)

    # ---- 0x424580
    def scn_424580(self, tag, count, sem, fail):
        self.ext_reset()
        self.manual_pool(count, sem)
        node = EXT + 5 * 0xc
        self.p32(node + 4, 0)
        self.p32(node + 8, 0)
        self.p32(node, 0x5555)
        self.fail_a = fail
        self.call(V_424580, regs={UC_X86_REG_EAX: POOL, UC_X86_REG_ESI: node})
        alloc = self.g32(POOL + 0xc)
        self.emit("424580 %s sem=%x node=%s"
                  % (tag, self.g32(POOL + 8), self.ref_node(node, alloc)))
        self.dump_pool(tag, 6, 0, 0)

    def run_424580(self):
        self.scn_424580("f1", 0, 0, 0)
        self.scn_424580("f2", 2, 0, 0)
        self.scn_424580("f3", 1, 0, 0)
        self.scn_424580("f4", 2, 0xA1, 1)
        self.scn_424580("f5", 2, 0xA1, 0)

    # ---- pool integration
    def run_pool_integration(self):
        self.heap_cursor = 0
        self.mu.mem_write(POOL, b"\0" * 0x20)
        ret = self.call(V_424430, regs={UC_X86_REG_EAX: 2, UC_X86_REG_EBX: POOL,
                                        UC_X86_REG_EDI: 0x10}, args=[1]) & 0xffffffff
        alloc = self.g32(POOL + 0xc)
        if alloc:
            ret_s = self.ref_alloc(ret, alloc)
            head_s = self.ref_alloc(self.g32(POOL), alloc)
            tail_s = self.ref_alloc(self.g32(POOL + 4), alloc)
        else:
            ret_s = head_s = tail_s = "0"
        self.emit("integ 424430 ret=%s head=%s tail=%s semh=%x"
                  % (ret_s, head_s, tail_s, self.g32(POOL + 8)))
        self.dump_pool("integ init", 0, 2, 0x10)
        self.fail_a = 0
        a = self.call(V_4244F0, regs={UC_X86_REG_EAX: POOL}) & 0xffffffff
        self.emit("integ alloc1 ret=%s" % self.ref_node(a, self.g32(POOL + 0xc)))
        self.dump_pool("integ after1", 0, 2, 0x10)
        b = self.call(V_4244F0, regs={UC_X86_REG_EAX: POOL}) & 0xffffffff
        self.emit("integ alloc2 ret=%s" % self.ref_node(b, self.g32(POOL + 0xc)))
        self.dump_pool("integ after2", 0, 2, 0x10)
        self.call(V_424580, regs={UC_X86_REG_EAX: POOL, UC_X86_REG_ESI: a})
        self.emit("integ free1 node=%s" % self.ref_node(a, self.g32(POOL + 0xc)))
        self.dump_pool("integ afterfree", 0, 2, 0x10)

    # ---- 0x423F90
    def scn_cancel(self, tag, jid, fail_a, fail_b, a, b):
        self.mu.mem_write(JOBREG, b"\0" * 0x200)
        self.mu.mem_write(OBJREG, b"\0" * 0x200)
        self.mu.mem_write(OPSREG, b"\0" * 0x100)
        self.mu.mem_write(QNODES, b"\0" * 0x100)
        ids = [0x11, 0x22, 0x33, 0x44, 0x55, 0x66]
        for i in range(6):
            job = JOBREG + i * 0x20
            obj = OBJREG + i * 0x40
            self.p32(job + 0x0c, ids[i])
            self.p32(job + 0x10, 0)
            self.p32(job + 0x14, obj)
            self.p32(obj + 0x2c, OPSREG)
        self.p32(OPSREG + 0x14, CANCEL_STUB)
        na, nb = len(a), len(b)
        for i, ji in enumerate(a):
            node = QNODES + i * 8
            self.p32(node, JOBREG + ji * 0x20)
            self.p32(node + 4, QNODES + (i + 1) * 8 if i + 1 < na else 0)
        for i, ji in enumerate(b):
            node = QNODES + 0x40 + i * 8
            self.p32(node, JOBREG + ji * 0x20)
            self.p32(node + 4, QNODES + 0x40 + (i + 1) * 8 if i + 1 < nb else 0)
        self.p32(G_955AAC, 0xA1)
        self.p32(G_955AA4, QNODES if na else 0)
        self.p32(G_955A90, 0xB2)
        self.p32(G_955A88, QNODES + 0x40 if nb else 0)
        self.p32(G_955A5C, 0x77)
        self.fail_a = fail_a
        self.fail_b = fail_b
        self.call(V_423F90, regs={UC_X86_REG_ESI: jid})
        act = "".join(str(self.g32(JOBREG + i * 0x20 + 0x10)) for i in range(6))
        self.emit("423F90 %s id=%x active=%s" % (tag, jid & 0xffffffff, act))

    def run_423f90(self):
        self.scn_cancel("k1", 0x80000000, 0, 0, [], [])
        self.scn_cancel("k2", 0x22, 0, 0, [0, 1], [2])
        self.scn_cancel("k3", 0x11, 0, 0, [0, 1], [3, 0])
        self.scn_cancel("k4", 0x99, 0, 0, [0, 1], [3, 4])
        self.scn_cancel("k5", 0x11, 0, 0, [], [])
        self.scn_cancel("k6", 0x33, 1, 0, [2], [2])
        self.scn_cancel("k7", 0x11, 0, 1, [0], [0])
        self.scn_cancel("k8", 0x11, 1, 1, [0], [0])
        self.scn_cancel("k9", 0x66, 0, 0, [0, 1, 2, 3, 4, 5], [])
        self.scn_cancel("k10", 0x66, 0, 0, [0, 1], [0, 1, 2, 3, 4, 5])

    def run(self):
        self.out = []
        self.sem_count = 0
        self.heap_cursor = 0
        self.fail_a = 0
        self.fail_b = 0
        self.run_423400()
        self.run_424430()
        self.run_4244f0()
        self.run_424580()
        self.run_pool_integration()
        self.run_423f90()
        self.p32(0x95b008, 0x44434241)
        self.call(0x424080)
        self.emit("424080 path=%08x" % self.g32(0x95b008))
        return self.out


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--image", required=True, help="unpacked memory image (0x590000 bytes)")
    ap.add_argument("--runner", required=True, help="native stream_jobs_runner executable")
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
            if mismatches <= 40:
                print("line %d differs:\n  pc: %s\n  c++: %s" % (i + 1, e, g))
    if mismatches:
        print("FAIL: %d mismatching lines" % mismatches, file=sys.stderr)
        return 1
    print("stream jobs: %d lines, 0 mismatches (6 functions)" % len(expected))
    return 0


if __name__ == "__main__":
    sys.exit(main())
