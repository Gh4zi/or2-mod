#!/usr/bin/env python3
"""Reconstruct the in-memory game image from the retail Steam-packed EXE.

The retail OR2006C2C.EXE is packed with a Steam stub (entry 0x401000 is
`mov eax, 0x98F8BC; jmp eax`; the aPLib stage-1 and stage-2 loader live in
.rsrc, not in a .bind section). Steamless 3.x does not recognise it. This
script maps the PE image, emulates the stub with Unicorn, services the four
kernel32 imports the stub uses (LoadLibraryA, GetProcAddress, VirtualAlloc,
VirtualFree) and any imports resolved through GetProcAddress, and writes the
resulting 0x590000-byte memory image (image base 0x400000).

The image is game code: it is an input for local verification only and must
never be committed.

Usage:
  python unpack_image.py --exe OR2006C2C.EXE --out unpacked_image.bin

Dependencies: pefile 2024.8.26, unicorn 2.1.4.
"""
import argparse
import hashlib
import struct
import sys

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE, UC_HOOK_MEM_INVALID, UcError
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP,
)

BASE = 0x400000
STACK = 0x100000
HEAP = 0x2000000
HEAP_SIZE = 0x1000000
API = 0x70000000
STUB_IMAGE = 0x401000


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def unpack(exe_path):
    pe = pefile.PE(exe_path)
    img = bytearray(pe.OPTIONAL_HEADER.SizeOfImage)
    hdr = pe.__data__[:pe.OPTIONAL_HEADER.SizeOfHeaders]
    img[:len(hdr)] = hdr
    for s in pe.sections:
        d = s.get_data()
        img[s.VirtualAddress:s.VirtualAddress + len(d)] = d

    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    uc.mem_map(BASE, (len(img) + 0xfff) & ~0xfff)
    uc.mem_write(BASE, bytes(img))
    uc.mem_map(STACK, 0x100000)
    uc.reg_write(UC_X86_REG_ESP, STACK + 0x80000)
    uc.mem_map(HEAP, HEAP_SIZE)
    heap_ptr = [HEAP + 0x10000]

    uc.mem_map(API, 0x10000)
    imports = [b'LoadLibraryA', b'GetProcAddress', b'VirtualAlloc', b'VirtualFree']
    stub_by_addr = {}
    for i, name in enumerate(imports):
        addr = API + i * 0x10
        uc.mem_write(addr, b'\xc3')
        stub_by_addr[addr] = name.decode()
        uc.mem_write(0x98e9d0 + i * 4, struct.pack('<I', addr))

    next_stub = [API + 0x100]

    def make_stub(name):
        a = next_stub[0]
        next_stub[0] += 0x10
        uc.mem_write(a, b'\xc3')
        stub_by_addr[a] = name
        return a

    def read_cstr(addr):
        b = bytearray()
        while True:
            c = uc.mem_read(addr, 1)[0]
            if c == 0:
                break
            b.append(c)
            addr += 1
        return b.decode('latin1')

    stop = [False]

    def hook_api(uc, address, size, user_data):
        name = stub_by_addr.get(address)
        if not name:
            return
        esp = uc.reg_read(UC_X86_REG_ESP)
        ret = struct.unpack('<I', uc.mem_read(esp, 4))[0]
        args = struct.unpack('<4I', uc.mem_read(esp + 4, 16))
        if name == 'VirtualAlloc':
            p = heap_ptr[0]
            heap_ptr[0] = (p + args[1] + 0xfff) & ~0xfff
            rv = p
            nargs = 4
        elif name == 'VirtualFree':
            rv = 1
            nargs = 3
        elif name == 'LoadLibraryA':
            read_cstr(args[0])
            rv = 0x60000000
            nargs = 1
        elif name == 'GetProcAddress':
            s = read_cstr(args[1]) if args[1] > 0x10000 else 'ord%d' % args[1]
            rv = make_stub(s)
            nargs = 2
        elif name == 'VirtualProtect':
            rv = 1
            nargs = 4
        elif name == 'GetModuleHandleA':
            s = read_cstr(args[0]) if args[0] else ''
            rv = BASE if not s else 0x60000000
            nargs = 1
        elif name == 'ExitProcess':
            stop[0] = True
            uc.emu_stop()
            return
        elif name in ('CloseHandle', 'FreeLibrary'):
            rv = 1
            nargs = 1
        elif name == 'OpenProcess':
            rv = 0x1234
            nargs = 3
        elif name == 'MessageBoxA':
            rv = 1
            nargs = 4
        else:
            print('unhandled API call:', name, 'ret', hex(ret), [hex(a) for a in args],
                  file=sys.stderr)
            stop[0] = True
            uc.emu_stop()
            return
        uc.reg_write(UC_X86_REG_EAX, rv)
        uc.reg_write(UC_X86_REG_ESP, esp + 4 + 4 * nargs)
        uc.reg_write(UC_X86_REG_EIP, ret)

    uc.hook_add(UC_HOOK_CODE, hook_api, begin=API, end=API + 0x10000)

    def hook_invalid(uc, access, address, size, value, user_data):
        eip = uc.reg_read(UC_X86_REG_EIP)
        print('invalid memory access %d addr=%#x size=%d eip=%#x' % (access, address, size, eip),
              file=sys.stderr)
        return False

    uc.hook_add(UC_HOOK_MEM_INVALID, hook_invalid)

    try:
        uc.emu_start(STUB_IMAGE, 0, timeout=0, count=0)
    except UcError as e:
        # The stub hands control to unpacked code whose imports are unresolved;
        # the unpacked image in memory is complete at this point.
        print('emulation stopped: %s at eip %#x' % (e, uc.reg_read(UC_X86_REG_EIP)),
              file=sys.stderr)

    out = bytes(uc.mem_read(BASE, len(img)))
    return out, stop[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--exe', required=True, help='retail OR2006C2C.EXE')
    ap.add_argument('--out', required=True, help='output memory image path')
    ap.add_argument('--sha256', help='expected output SHA-256 (fails on mismatch)')
    a = ap.parse_args()
    raw = open(a.exe, 'rb').read()
    print('exe   %d bytes  sha256 %s' % (len(raw), sha256(raw)))
    out, stopped = unpack(a.exe)
    digest = sha256(out)
    print('image %d bytes  sha256 %s' % (len(out), digest))
    if a.sha256 and digest != a.sha256.lower():
        print('image SHA-256 mismatch: expected %s' % a.sha256, file=sys.stderr)
        return 1
    with open(a.out, 'wb') as f:
        f.write(out)
    return 0


if __name__ == '__main__':
    sys.exit(main())
