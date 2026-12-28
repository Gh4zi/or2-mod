#!/usr/bin/env python3
"""Matching-decompilation pipeline for OutRun 2006: Coast 2 Coast.

The game code was built with Visual C++ .NET 2003 (13.10.3077) using whole
program optimisation (/GL + /LTCG), so a single function cannot be judged in
isolation: callees decide calling conventions and inlining. This tool builds
every source under tools/matching/data/src together, exactly like the original link,
into a throw-away DLL, then compares each function of that DLL with the
original EXE, instruction by instruction, with relocations resolved through
the symbol map instead of being blindly masked.

Commands:
  build                  compile + LTCG link everything
  diff [names...]        build, then compare (all mapped functions by default)
  show NAME              side-by-side listing of one function
  report                 progress counts (functions and bytes matched)
  import-functions CSV   refresh tools/matching/data/functions.csv from a function table

Environment:
  OR2_EXE      path of the unpacked Steam EXE (reference bytes, never copied)
  OR2_VC71     Visual C++ 2003 directory (bin/include/lib)
  OBJDUMP      GNU objdump able to read i386 code
"""
import argparse, bisect, csv, difflib, glob, json, os, re, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import coff  # noqa: E402

MDIR = os.path.join(HERE, 'data')
WORK = os.path.join(ROOT, 'work', 'matching')
BUILD = os.path.join(WORK, 'build')

DEFAULT_FLAGS = ['/O2', '/Ob1', '/GL', '/Gy', '/arch:SSE']

# Copy protection entry points: excluded from every count, never compared.
PROTECTION = {0x407930, 0x40E400, 0x447DC0, 0x4480B0, 0x465EC0, 0x447F60}

# FUN_412880, g_7de418, g_7de418_raceEntries: the address may carry a readable suffix
AUTO_NAME = re.compile(r'^(?:FUN|g)_0*([0-9a-f]{6})(?:_[A-Za-z]\w*)?$')


def local_config():
    p = os.path.join(WORK, 'config.json')
    if os.path.exists(p):
        with open(p) as f:
            return json.load(f)
    return {}


def cfg(key, env, default=None):
    v = os.environ.get(env) or local_config().get(key) or default
    return v


def vc_dir():
    return cfg('vc', 'OR2_VC71', os.path.join(WORK, 'toolchain', 'vc'))


def objdump():
    return cfg('objdump', 'OBJDUMP', r'C:\devkitPro\msys2\usr\bin\objdump.exe')


def tool_env():
    vc = vc_dir()
    env = dict(os.environ)
    env['PATH'] = os.path.join(vc, 'bin') + os.pathsep + env.get('PATH', '')
    inc = [os.path.join(vc, 'include')] + local_config().get('extra_include', [])
    env['INCLUDE'] = os.pathsep.join(inc)
    env['LIB'] = os.path.join(vc, 'lib')
    return env


# ---------------------------------------------------------------- PE images

class PE:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.data = f.read()
        d = self.data
        e = struct.unpack_from('<I', d, 0x3c)[0]
        nsec = struct.unpack_from('<H', d, e + 6)[0]
        optsz = struct.unpack_from('<H', d, e + 20)[0]
        opt = e + 24
        self.base = struct.unpack_from('<I', d, opt + 28)[0]
        self.reloc_dir = struct.unpack_from('<II', d, opt + 96 + 5 * 8)
        self.iat_dir = struct.unpack_from('<II', d, opt + 96 + 12 * 8)
        self.sections = []
        sh = opt + optsz
        for _ in range(nsec):
            name = d[sh:sh + 8].rstrip(b'\0').decode('latin1')
            vs, va, rs, ra = struct.unpack_from('<IIII', d, sh + 8)
            self.sections.append((name, self.base + va, vs, ra, rs))
            sh += 40

    def read(self, va, n):
        for name, sva, vs, ra, rs in self.sections:
            if sva <= va < sva + max(vs, rs):
                off = va - sva
                chunk = self.data[ra + off:ra + min(off + n, rs)] if off < rs else b''
                return chunk + b'\0' * (n - len(chunk))
        raise KeyError('va %x outside image' % va)

    def import_slots(self):
        """{import address table slot: imported name}."""
        d = self.data
        e = struct.unpack_from('<I', d, 0x3c)[0]
        rva = struct.unpack_from('<I', d, e + 24 + 96 + 8)[0]
        slots = {}
        p = self.base + rva
        while True:
            desc = self.read(p, 20)
            first = struct.unpack_from('<I', desc, 16)[0]
            if not first:
                break
            names = self.base + (struct.unpack_from('<I', desc, 0)[0] or first)
            k = 0
            while True:
                ent = struct.unpack_from('<I', self.read(names + 4 * k, 4))[0]
                if not ent:
                    break
                if ent & 0x80000000:
                    name = '#%d' % (ent & 0xffff)
                else:
                    raw = self.read(self.base + ent + 2, 128)
                    name = raw[:raw.index(b'\0')].decode('latin1')
                slots[self.base + first + 4 * k] = name
                k += 1
            p += 20
        return slots

    def section_of(self, va):
        for s in self.sections:
            if s[1] <= va < s[1] + max(s[2], s[4]):
                return s[0]
        return None

    def relocs(self):
        """Absolute (HIGHLOW) relocation sites, as virtual addresses."""
        rva, size = self.reloc_dir
        out = set()
        if not rva:
            return out
        blob = self.read(self.base + rva, size)
        p = 0
        while p + 8 <= len(blob):
            page, bsz = struct.unpack_from('<II', blob, p)
            if bsz < 8:
                break
            for k in range(p + 8, p + bsz, 2):
                ent = struct.unpack_from('<H', blob, k)[0]
                if ent >> 12 == 3:
                    out.add(self.base + page + (ent & 0xfff))
            p += bsz
        return out


# ------------------------------------------------------------ symbol tables

def load_symbols():
    """tools/matching/data/symbols*.csv: va,name (decorated names as they appear in objs)."""
    m = {}
    for p in sorted(glob.glob(os.path.join(MDIR, 'symbols*.csv'))):
        with open(p, newline='') as f:
            for row in csv.reader(f):
                if not row or row[0].startswith('#') or row[0] == 'va':
                    continue
                m[row[1]] = int(row[0], 16)
    lp = os.path.join(MDIR, 'lib_matches.csv')
    if os.path.exists(lp):
        with open(lp, newline='') as f:
            for row in csv.DictReader(f):
                if row['symbol'].startswith(('_', '?')):
                    m.setdefault(row['symbol'], int(row['va'], 16))
    return m


def plain_name(sym):
    """Identifier part of a decorated or C symbol."""
    if sym.startswith('?'):
        return sym[1:].split('@')[0]
    s = sym.lstrip('_')
    return s.split('@')[0]


_imports = None


def import_va(name):
    global _imports
    if _imports is None:
        _imports = {n: va for va, n in PE(cfg('exe', 'OR2_EXE')).import_slots().items()}
    return _imports.get(name)


_thunks = None


def thunk_va(name):
    """Address of the linker's `jmp [__imp_name]` thunk for an import."""
    global _thunks
    if _thunks is None:
        import_va('')
        slot_name = {va: n for n, va in _imports.items()}
        exe = PE(cfg('exe', 'OR2_EXE'))
        _thunks = {}
        for va, (size, region) in load_functions().items():
            if size == 6:
                b = exe.read(va, 6)
                if b[:2] == b'\xff\x25':
                    n = slot_name.get(struct.unpack_from('<I', b, 2)[0])
                    if n:
                        _thunks.setdefault(n, va)
    return _thunks.get(name)


def sym_to_va(sym, symmap):
    if sym in symmap:
        return symmap[sym]
    if sym.startswith('__imp_'):
        # decorated imports (Bink: _BinkSetSoundSystem@8) keep their decoration
        return import_va(sym[6:]) or import_va(sym[7:].split('@')[0])
    if sym.startswith('_') and '@' in sym and not sym.startswith('__'):
        t = thunk_va(sym[1:].split('@')[0])
        if t:
            return t
    m = AUTO_NAME.search(plain_name(sym))
    if m:
        return int(m.group(1), 16)
    return None


def load_functions():
    p = os.path.join(MDIR, 'functions.csv')
    funcs = {}
    with open(p, newline='') as f:
        for row in csv.DictReader(f):
            funcs[int(row['va'], 16)] = (int(row['size']), row['region'])
    return funcs


# ------------------------------------------------------------------- build

def sources():
    out = []
    for dp, dn, fn in os.walk(os.path.join(MDIR, 'src')):
        for n in sorted(fn):
            if n.endswith(('.c', '.cpp')):
                out.append(os.path.join(dp, n))
    return sorted(out)


def file_flags(src):
    flags = list(DEFAULT_FLAGS)
    with open(src, encoding='latin1') as f:
        for line in f.readlines()[:5]:
            m = re.match(r'\s*//\s*flags:(.*)', line)
            if m:
                flags = m.group(1).split()
    # experiment builds: extra options appended last (cl lets a later /O, /Ob, /G option win)
    return flags + os.environ.get('OR2_FLAGS_ADD', '').split()


NO_WINDOW = getattr(subprocess, 'CREATE_NO_WINDOW', 0)


def run(cmd, env, cwd=None):
    if cmd[0] in ('cl', 'link'):
        cmd = [os.path.join(vc_dir(), 'bin', cmd[0] + '.exe')] + cmd[1:]
    r = subprocess.run(cmd, env=env, cwd=cwd, capture_output=True, text=True, errors='replace',
                       creationflags=NO_WINDOW)
    return r.returncode, r.stdout + r.stderr


# External storage verified in the 32-bit Steam image. Numbers in comments
# identify instructions using these globals. Bind data references only in
# the comparison link, leaving generated storage intact in other builds.
# Multiple translation units use typed aliases for the same external storage.
# Only bind data symbols at reviewed PC addresses in the comparison DLL.
COURSE_AND_SESSION_DATA = {
    # Course streaming and section roots (43D4A0, 43D4C0, 43DBA0).
    0x780100, 0x780110, 0x780120, 0x780130, 0x780140, 0x780150, 0x780154,
    0x780160, 0x780170, 0x780180, 0x780190, 0x780194, 0x7801E8, 0x7801F8,
    0x780208, 0x78020C, 0x780210, 0x780214, 0x780218, 0x780228, 0x780238,
    # Course selection, branch and loading state (44C080..44FE70).
    0x7D2D8C, 0x7D2DE0, 0x7D2DF4, 0x7D2E64, 0x7D2E68, 0x7D2E70, 0x7D2E74,
    0x7D2E90, 0x7D306C, 0x7D3070, 0x7D30A8, 0x7D30AC, 0x7D30BC, 0x7D3184,
    0x7D3188, 0x7D31D0, 0x7D31D4, 0x7D31E4, 0x7D33BC, 0x7D33C0, 0x7D33C4,
    0x7D34A8, 0x7D34C0, 0x7D34C4, 0x7D34D0, 0x7D3884, 0x7D38EC, 0x7D394C,
    0x7D39F0, 0x6A54E0, 0x79FCCE,
    # Session setup (515EC0, 515EE0) and race state (456CE0..457A40).
    0x65A7A4, 0x77FF90, 0x7D68AC, 0x98A650, 0x7F1938, 0x7DE418, 0x7DE425,
    0x7DE427, 0x7DE438, 0x7DE43C, 0x7DE454, 0x7DE458, 0x7DE478, 0x7DE47C,
    0x7DE77C, 0x7DE784,
    # Player table (457615).
    0x7DE420,
    # LAN search and session list (430000..430FFF).
    0x659930, 0x7D6898, 0x7D689C, 0x7DBDD8, 0x988DC8, 0x988E90, 0x988EA0,
    0x988EA4, 0x988EA8, 0x988EB4, 0x988ED0, 0x98ABDC,
    # Stage slots and course selection (44B000..44FFFF).
    0x635F2C, 0x635F30, 0x635F40, 0x6A4E2C, 0x799D18, 0x7D2D80, 0x7D2D88,
    0x7D2DA0, 0x7D2E80, 0x7D2E88, 0x7D3064, 0x7D3068, 0x7D30D4, 0x7D30D8,
    0x7D3124, 0x7D3130, 0x7D3178, 0x7D3190, 0x7D31DC, 0x7D33AC, 0x7D33D0,
    0x7D3650, 0x7D3950, 0x7D3990, 0x7F9460, 0x7F95A8,
    # Stage resources and object lists (450000..452BFF).
    0x638E9C, 0x78024C, 0x780258, 0x799B38, 0x7D3748, 0x7D3838, 0x7D3874,
    0x7D387C, 0x7D3880, 0x7D3888, 0x7D388C, 0x7D38AC, 0x7D38E8, 0x7D38F0,
    0x7D38F4, 0x7D3930, 0x7D3934, 0x7D393C, 0x7D3944, 0x7D3954, 0x7D3994,
    0x7D3998, 0x7D39A0, 0x7D39DC, 0x7D39F4, 0x7D3A00, 0x7D3A10, 0x7D3A2C,
    0x7D3A48, 0x7D3A68, 0x7D3A6C, 0x7D3A70, 0x7D3A80, 0x7D3A88,
    # Lobby state (452C00..454FFF).
    0x63960C, 0x63D9C8, 0x7C24CA, 0x7D6720, 0x7D6724, 0x7D6728, 0x7D672C,
    0x7D6734, 0x7D6738, 0x7D673C, 0x7D6744, 0x7D6748, 0x7D674C, 0x7D675C,
    0x7D6760, 0x7D6764, 0x7D6768, 0x7D676C, 0x7D6770, 0x7D6780, 0x7D6790,
    0x7D6810, 0x7D68BE, 0x7D68BF, 0x7D68D1, 0x7D68D4, 0x830BEC, 0x830BF0,
    0x830C00, 0x83612C, 0x988E74, 0x98AAE0,
    # Race configuration and player records (455000..457FFF).
    0x63E0BC, 0x63E0C0, 0x7DD138, 0x7DE426, 0x7DE480, 0x7DF108, 0x7DF10A,
    0x7DF10B, 0x7DF10E, 0x7DF110, 0x7DF1A0, 0x7DF1A4, 0x7DF1AC, 0x7DF1B8,
    0x7DF34C, 0x7E16FC, 0x7EE070, 0x7EE1F0, 0x7EE1F4, 0x7EE1F8, 0x7EE204,
    0x7EE230, 0x7F1884, 0x7F1888, 0x7F1930,
    # Network services (491000..495FFF).
    0x67E6A4, 0x67E6A8, 0x67E6B4, 0x67E6B8, 0x67E710, 0x7C25B7, 0x7D68C7,
    0x7D68C8, 0x7D68C9, 0x7D68CA, 0x7D68D8, 0x830C08, 0x836154, 0x836164,
    0x836168, 0x83616C, 0x836174, 0x836178, 0x8361B4, 0x836370, 0x836374,
    0x836378, 0x83637C, 0x836388, 0x836398, 0x8363A4, 0x988F44, 0x98A5F0,
    0x98A708, 0x98AAA0,
    # Session messages (515000..516FFF).
    0x63AA78, 0x63AA7C, 0x63AA84, 0x7D68A4, 0x850B24,
}

STEAM_DATA = {
    # Shutdown registry, shared by the accessor and cleanup (438c60, 438cf0).
    'g_85deb0_r', 'g_85deb0',
    # Ghost save, download and ranking (4664b4, 466565, 466de0, 466de9, 466e30).
    'g_7f9228_s', 'g_7f8ef4', 'g_7f92b8', 'g_7f9224_g', 'g_7f92c4',
    # Cache, job queues, allocator and disc path (423400, 423f9c, 424452, 424080).
    'g_955a98', 'g_955a9c', 'g_955aa0', 'g_753d2c',
    'g_955a5c', 'g_955a88', 'g_955a90', 'g_955aa4', 'g_955aac', 'g_95b008',
    # Sprite state and scales (42a0a0, 42a1c0, 42a1d7, 42a226, 42a23c).
    'g_95b218', 'g_619a34', 'g_628064', 'g_740c94', 'g_740c98',
    # PMT tables, device and cursors (42e4ba, 42e5ba, 42e88e, 42eada).
    'g_89bd60_device', 'g_95b230', 'g_95b234', 'g_95b22c', 'g_957be0', 'g_8a89f4',
    # Streamed banks, requests and diagnostics (42fe3f, 42fe76, 42feae,
    # 42febb, 42ff45, 42ff9b, 4300b9, 430104, 43018f).
    'g_956d88', 'g_95b254', 'g_95b258', 'g_95a540', 'g_95a548', 'g_95b25c',
    'g_772464', 'g_772468', 'g_6255d5', 'g_6268e0', 'g_6270ec',
}


# Stream worker IAT slots confirmed by the x86 runner. Bind the pointers,
# not the imported functions or any executable instructions.
STREAM_IAT = {
    '__imp__WaitForSingleObject@8': 0x596114,
    '__imp__CreateSemaphoreA@16': 0x596118,
    '__imp__ReleaseSemaphore@12': 0x59611c,
    '__imp__ResumeThread@4': 0x596124,
}


def steam_data_address(name):
    if name in STREAM_IAT:
        return STREAM_IAT[name]
    if re.match(r'^\?\w+@@3', name):
        symbol = plain_name(name)
        if symbol.startswith('g_') and AUTO_NAME.fullmatch(symbol):
            address = sym_to_va(name, {})
            if symbol in STEAM_DATA or address in COURSE_AND_SESSION_DATA:
                return address
    return None


def game_order(symbols, stubs, funcs, names):
    """VC71 /ORDER uses decorated public COMDAT names, not addresses."""
    ordered = {}
    for _, name, is_function in symbols:
        if not is_function or name in stubs or not name.startswith('?'):
            continue
        va = sym_to_va(name, names)
        if va in funcs and funcs[va][1] == 'game' and va not in PROTECTION:
            ordered[name] = va
    return sorted(ordered, key=lambda name: (ordered[name], name))


def build(verbose=False, defines=(), bdir=None, steam_layout=False):
    bdir = bdir or BUILD
    env = tool_env()
    os.makedirs(os.path.join(bdir, 'obj'), exist_ok=True)
    objs = []
    for src in sources():
        rel = os.path.relpath(src, os.path.join(MDIR, 'src'))
        obj = os.path.join(bdir, 'obj', rel.replace(os.sep, '__') + '.obj')
        dep = obj + '.flags'
        flags = file_flags(src) + ['/D' + d for d in defines]
        key = ' '.join(flags)
        stale = (not os.path.exists(obj) or os.path.getmtime(obj) < os.path.getmtime(src)
                 or not os.path.exists(dep) or open(dep).read() != key
                 or os.path.getmtime(obj) < newest_header())
        if stale:
            cmd = ['cl', '/nologo', '/c'] + flags + ['/I', os.path.join(MDIR, 'include'), '/Fo' + obj, src]
            rc, out = run(cmd, env)
            if rc:
                sys.stdout.write(out)
                raise SystemExit('compile failed: ' + rel)
            with open(dep, 'w') as f:
                f.write(key)
        objs.append(obj)
    dll = os.path.join(bdir, 'game.dll')
    mapf = os.path.join(bdir, 'game.map')
    stub = os.path.join(bdir, 'stubs.obj')
    names = []
    gen_src = os.path.join(bdir, 'globals_gen.cpp')
    gen_obj = os.path.join(bdir, 'globals_gen.obj')
    absolute = {}
    generated = set()
    extra = []
    for attempt in range(6):
        coff.write_stub_obj(stub, names, absolute)
        # the object list goes through a response file: long build paths overflow the command line
        with open(os.path.join(bdir, 'link.rsp'), 'w') as f:
            f.write('\n'.join('"%s"' % os.path.relpath(o, bdir) for o in objs + extra + [stub]) + '\n')
        cmd = ['link', '/nologo', '/LTCG', '/DLL', '/NOENTRY', '/NODEFAULTLIB', '/OPT:NOREF', '/OPT:NOICF',
               '/MAP:' + mapf, '/OUT:' + dll, '@link.rsp']
        rc, out = run(cmd, env, cwd=bdir)
        missing = sorted(set(re.findall(r'unresolved external symbol (?:"[^"]*" \()?([^\s)]+)\)?', out)))
        if rc == 0:
            break
        old_count = len(absolute)
        for name in missing:
            address = steam_data_address(name) if steam_layout else None
            if address is not None:
                absolute[name] = address
        missing = [name for name in missing if name not in absolute]
        # undefined globals become address-taken /GL definitions (see globals.py)
        import globals as gmod
        data = [m for m in missing if m.startswith('?g_') and '@@3' in m and m not in generated]
        arrays = gmod.array_names(sources())
        unaliased = unaliased_globals()

        def definable(m):
            d = gmod.definition(m, set())
            if not d or d[2] or sym_to_va(m, {}) in unaliased:
                return False
            return d[0] not in arrays or '*' not in d[1] or gmod.as_array(d[1], d[0]) is not None
        data = [m for m in data if definable(m)]
        if data:
            generated |= set(data)
            extra = []
            for src_path in gmod.write(os.path.join(bdir, 'globals_gen%d.cpp'), generated, arrays):
                obj_path = src_path[:-4] + '.obj'
                flags = [f for f in DEFAULT_FLAGS if f != '/GL'] if '_nogl' in src_path else DEFAULT_FLAGS
                rc2, out2 = run(['cl', '/nologo', '/c'] + flags + ['/Fo' + obj_path, src_path], env)
                if rc2:
                    sys.stdout.write(out2)
                    raise SystemExit('generated globals failed')
                extra.append(obj_path)
        new = [m for m in missing if m not in names and m not in generated]
        if not new and not data and len(absolute) == old_count:
            sys.stdout.write(out)
            raise SystemExit('link failed')
        names = sorted(set(names) | set(new))
    if steam_layout:
        # The first map identifies the actual decorated symbols retained by
        # LTCG. Re-link those functions in Steam order so relative branches
        # reflect the reconstructed code sizes. No padding or byte rewriting.
        order = game_order(parse_map(mapf), set(names), load_functions(), load_symbols())
        if not order:
            raise RuntimeError('No mapped game functions to order')
        with open(os.path.join(bdir, 'game.order'), 'w', encoding='ascii') as f:
            f.write('\n'.join(order) + '\n')
        rc, out = run(cmd + ['/ORDER:@game.order'], env, cwd=bdir)
        if rc:
            sys.stdout.write(out)
            raise SystemExit('ordered link failed')
        print('Requested Steam link order for %d game symbols' % len(order))
        if 'warning' in out.lower():
            print(out[:800])
    if verbose:
        print('linked %d objects, %d stub symbols' % (len(objs), len(names)))
    return dll, mapf, set(names)


def unaliased_globals():
    """tools/matching/data/globals_unaliased.txt: globals the original optimiser treated as never
    address-taken (it keeps them in registers across calls and stores). All other
    globals get address-taken definitions."""
    # OR2_UNALIASED_FILE: experiment with another list without touching the shared one
    p = os.environ.get('OR2_UNALIASED_FILE') or os.path.join(MDIR, 'globals_unaliased.txt')
    out = set()
    if os.path.exists(p):
        for line in open(p):
            line = line.split('#')[0].strip()
            if line:
                out.add(int(line, 16))
    return out


_hdr_cache = None


def newest_header():
    global _hdr_cache
    if _hdr_cache is None:
        t = 0.0
        for dp, dn, fn in os.walk(os.path.join(MDIR, 'include')):
            for n in fn:
                t = max(t, os.path.getmtime(os.path.join(dp, n)))
        _hdr_cache = t
    return _hdr_cache


def parse_map(mapf):
    """[(addr, name, is_function)] for every public and static symbol."""
    out = []
    with open(mapf, encoding='latin1') as f:
        for line in f:
            m = re.match(r'\s*[0-9a-fA-F]{4}:[0-9a-fA-F]{8}\s+(\S+)\s+([0-9a-fA-F]{8})\s+(f?)', line)
            if m:
                out.append((int(m.group(2), 16), m.group(1), m.group(3) == 'f'))
    out.sort()
    return out


# -------------------------------------------------------------- disassembly

INSN = re.compile(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$')


def disasm(blob, va):
    if not blob:
        return []
    fd, path = tempfile.mkstemp(suffix='.bin')
    with os.fdopen(fd, 'wb') as f:
        f.write(blob)
    try:
        r = subprocess.run([objdump(), '-D', '-b', 'binary', '-m', 'i386', '-M', 'intel',
                            '--adjust-vma=0x%x' % va, path], capture_output=True, text=True,
                           creationflags=NO_WINDOW)
    finally:
        os.unlink(path)
    out = []
    for line in r.stdout.splitlines():
        m = INSN.match(line)
        if not m:
            continue
        addr = int(m.group(1), 16)
        bs = bytes.fromhex(m.group(2).replace(' ', ''))
        if out and not m.group(3) and out[-1][0] + len(out[-1][1]) == addr:
            # objdump wraps long encodings over two lines
            a, b, t = out[-1]
            out[-1] = (a, b + bs, t)
            continue
        out.append((addr, bs, m.group(3).strip()))
    return out


_exe_cache = None


def exe_disasm(exe, va, size):
    """EXE instructions of [va, va+size), from a whole-image listing cached in work/."""
    global _exe_cache
    if _exe_cache is None:
        import pickle
        path = os.path.join(WORK, 'exe_text.pkl')
        if os.path.exists(path):
            with open(path, 'rb') as f:
                _exe_cache = pickle.load(f)
        else:
            lo, hi = 0x401000, 0x596000
            ins = disasm(exe.read(lo, hi - lo), lo)
            _exe_cache = ([x[0] for x in ins], ins)
            with open(path, 'wb') as f:
                pickle.dump(_exe_cache, f)
    addrs, ins = _exe_cache
    i = bisect.bisect_left(addrs, va)
    if i < len(addrs) and addrs[i] == va:
        out = []
        while i < len(addrs) and addrs[i] < va + size:
            out.append(ins[i])
            i += 1
        if not out or out[-1][0] + len(out[-1][1]) == va + size:
            return out
    return disasm(exe.read(va, size), va)


BRANCH = re.compile(r'^(call|jmp|j[a-z]+|loop[a-z]*)\s+0x([0-9a-f]+)$')


def norm(text):
    return re.sub(r'0x[0-9a-f]{5,}', 'ADDR', text)


# ------------------------------------------------------------------ compare

class Matcher:
    def __init__(self):
        self.exe = PE(cfg('exe', 'OR2_EXE'))
        self.symmap = load_symbols()
        self.funcs = load_functions()
        self.learned = {}

    def load_build(self, dll, mapf, stubs):
        self.dll = PE(dll)
        self.dll_relocs = self.dll.relocs()
        self.syms = [s for s in parse_map(mapf) if not s[1].startswith('?matching_pad_')]
        self.addrs = [s[0] for s in self.syms]
        self.sym_addr = {n: a for a, n, _ in self.syms}
        self.stubs = stubs
        text = [s for s in self.dll.sections if s[0] == '.text'][0]
        self.text_lo, self.text_hi = text[1], text[1] + text[2]
        self.ours = {}
        tsyms = [s for s in self.syms if self.text_lo <= s[0] < self.text_hi]
        for i, (a, n, isf) in enumerate(tsyms):
            end = tsyms[i + 1][0] if i + 1 < len(tsyms) else self.text_hi
            blob = self.dll.read(a, end - a)
            while blob.endswith(b'\xcc'):
                blob = blob[:-1]
            self.ours[n] = (a, blob)

    def resolve(self, addr):
        i = bisect.bisect_right(self.addrs, addr) - 1
        if i < 0:
            return None, 0
        a, n, _ = self.syms[i]
        return n, addr - a

    def expected(self, sym, off, actual):
        """Expected EXE address for sym+off; learns unmapped symbols."""
        if (sym or '').lstrip('?').startswith(('matching_', 'keep_')):
            # no name of ours covers this address: LTCG drops the map names of
            # function-local statics, which then appear inside our generated tables.
            # Each such address is learned on its own.
            key = '%s+%x' % (sym, off)
            prev = self.learned.get(key)
            if prev is None:
                self.learned[key] = actual
                return actual, False
            return prev, False
        va = sym_to_va(sym, self.symmap)
        if va is not None:
            return va + off, True
        base = actual - off
        m = re.match(r'__real@([0-9a-f]{8}|[0-9a-f]{16})$', sym or '')
        if m:
            # the EXE may hold the same constant at several addresses: any copy
            # holding the value is a match
            want = bytes.fromhex(m.group(1))[::-1]
            try:
                ok = self.exe.read(base, len(want)) == want
            except KeyError:
                ok = False
            if not ok:
                return -1, False
            self.learned.setdefault(sym, base)
            return actual, False
        prev = self.learned.get(sym)
        if prev is None:
            m = re.match(r'__real@([0-9a-f]{8}|[0-9a-f]{16})$', sym or '')
            if m:
                # a literal constant must hold the same value in the EXE
                want = bytes.fromhex(m.group(1))[::-1]
                try:
                    ok = self.exe.read(base, len(want)) == want
                except KeyError:
                    ok = False
                if not ok:
                    return -1, False
            if (sym or '').startswith('??_C@') and sym in self.sym_addr:
                # string literal: same characters up to the terminator
                ours = self.dll.read(self.sym_addr[sym], 512)
                ours = ours[:ours.find(b'\0') + 1] if b'\0' in ours else ours
                try:
                    if self.exe.read(base, len(ours)) != ours:
                        return -1, False
                except KeyError:
                    return -1, False
            self.learned[sym] = base
            return actual, False
        return prev + off, False

    def compare(self, name):
        a, ours = self.ours[name]
        va = sym_to_va(name, self.symmap)
        size = self.funcs.get(va, (len(ours), ''))[0]
        exe = self.exe.read(va, size)
        if len(ours) < size and exe[len(ours):] == b'\xcc' * (size - len(ours)):
            # the function table counted alignment padding after a jump table
            size = len(ours)
            exe = exe[:size]
        res = {'name': name, 'va': va, 'size': size, 'ours': len(ours), 'diffs': [], 'unmapped': set()}
        if len(ours) != size:
            res['diffs'].append('size %d != %d' % (len(ours), size))
        ia = disasm(ours, a)
        ib = exe_disasm(self.exe, va, size)
        rel = [p - a for p in self.dll_relocs if a <= p < a + len(ours)]
        relset = set()
        for p in rel:
            relset.update(range(p, p + 4))
            if p + 4 > len(exe):
                continue
            v = struct.unpack_from('<I', ours, p)[0]
            actual = struct.unpack_from('<I', exe, p)[0]
            if a <= v < a + len(ours):
                exp, known = va + (v - a), True
            else:
                sym, off = self.resolve(v)
                exp, known = self.expected(sym, off, actual)
                if not known:
                    res['unmapped'].add(sym)
                elif exp != actual and (sym in self.stubs or off >= 0x8000):
                    # (generated globals are spaced the same way: a far offset is a neighbour's a[-1])
                    # stub globals are STUB_SPACING apart: a negative offset (a[i - 5])
                    # or an offset past a big array lands in a neighbouring stub
                    i = bisect.bisect_right(self.addrs, v) - 1
                    for j in (i + 1, i - 1, i - 2, i - 3):
                        if 0 <= j < len(self.syms) and (self.syms[j][1] in self.stubs or sym not in self.stubs):
                            base = sym_to_va(self.syms[j][1], self.symmap)
                            if base is not None and base + v - self.syms[j][0] == actual:
                                exp = actual
                                break
            if exp != actual:
                res['diffs'].append('+%x abs %x != %x' % (p, actual, exp))
        bmap = {x[0] - va: x for x in ib}
        for addr, bs, text in ia:
            o = addr - a
            span = set(range(o, o + len(bs)))
            m = BRANCH.match(text)
            if m and not (span & relset):
                tgt = int(m.group(2), 16)
                other = bmap.get(o)
                if other is None:
                    res['diffs'].append('+%x boundary' % o)
                    continue
                mb = BRANCH.match(other[2])
                if not mb or mb.group(1) != m.group(1) or len(other[1]) != len(bs):
                    res['diffs'].append('+%x %s | %s' % (o, text, other[2]))
                    continue
                actual = int(mb.group(2), 16)
                if a <= tgt < a + len(ours):
                    exp = va + (tgt - a)
                else:
                    sym, off = self.resolve(tgt)
                    exp, known = self.expected(sym, off, actual)
                    if not known:
                        res['unmapped'].add(sym)
                if exp != actual:
                    res['diffs'].append('+%x %s -> %x != %x' % (o, m.group(1), actual, exp))
                continue
            for k in range(o, min(o + len(bs), len(exe))):
                if k not in relset and ours[k] != exe[k]:
                    other = bmap.get(o)
                    res['diffs'].append('+%x %s | %s' % (o, text, other[2] if other else '?'))
                    break
        sa = [norm(x[2]) for x in ia]
        sb = [norm(x[2]) for x in ib]
        res['score'] = difflib.SequenceMatcher(None, sa, sb, autojunk=False).ratio()
        res['ok'] = not res['diffs']
        res['listing'] = (ia, ib, a, va)
        return res

    def mapped_functions(self):
        out = []
        for n in self.ours:
            va = sym_to_va(n, self.symmap)
            if va is not None and va in self.funcs and n not in self.stubs:
                out.append(n)
        return out


def show(res, only_diff=False):
    ia, ib, a, va = res['listing']
    sa = ['%-28s %s' % (bs.hex(), t) for _, bs, t in ia]
    sb = ['%-28s %s' % (bs.hex(), t) for _, bs, t in ib]
    na = [norm(x[2]) for x in ia]
    nb = [norm(x[2]) for x in ib]
    sm = difflib.SequenceMatcher(None, na, nb, autojunk=False)
    print('%-70s | %s' % ('ours @%x' % a, 'exe @%x' % va))
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        for k in range(max(i2 - i1, j2 - j1)):
            l = sa[i1 + k] if i1 + k < i2 else ''
            r = sb[j1 + k] if j1 + k < j2 else ''
            mark = ' ' if tag == 'equal' else '*'
            if only_diff and tag == 'equal':
                continue
            print('%s %-68s | %s' % (mark, l[:68], r))


def write_learned(m):
    if not m.learned:
        return
    p = os.path.join(BUILD, 'learned.csv')
    with open(p, 'w', newline='\n') as f:
        for s, v in sorted(m.learned.items(), key=lambda x: x[1]):
            f.write('%x,%s\n' % (v, s))
    print('%d unmapped symbols resolved from the EXE -> %s' % (len(m.learned), os.path.relpath(p, ROOT)))


def save_results(results):
    p = os.path.join(BUILD, 'results.json')
    with open(p, 'w') as f:
        json.dump({'%x' % r['va']: {'name': r['name'], 'ok': r['ok'], 'score': r['score'],
                                     'unmapped': sorted(r['unmapped'])} for r in results}, f, indent=1)


def nonmatching():
    """Functions marked `// NONMATCHING` in the sources (known, parked mismatches)."""
    out = set()
    for src in sources():
        text = open(src, encoding='latin1').read()
        for m in re.finditer(r'// NONMATCHING[^\n]*\n(?:[^\n]*\n){0,3}?[^\n]*FUN_([0-9a-f]{6})\(', text):
            out.add(int(m.group(1), 16))
    return out


def cmd_diff(args):
    dll, mapf, stubs = build(verbose=True)
    m = Matcher()
    m.load_build(dll, mapf, stubs)
    names = args.names or m.mapped_functions()
    known_bad = nonmatching()
    results = []
    for n in names:
        if n not in m.ours:
            hits = [k for k in m.ours if plain_name(k) == n]
            if not hits:
                print('?? %s not built' % n)
                continue
            n = hits[0]
        r = m.compare(n)
        results.append(r)
        flag = 'MATCH' if r['ok'] else 'DIFF '
        extra = '' if r['ok'] else ' score=%.3f %s' % (r['score'], r['diffs'][0])
        if r['ok'] and r['unmapped']:
            flag = 'MATCH'
            extra = ' (learned: %s)' % ', '.join(sorted(r['unmapped']))
        print('%s %06x %5d %s%s' % (flag, r['va'], r['size'], plain_name(n), extra))
        if args.verbose and not r['ok']:
            show(r)
        elif args.fails and not r['ok'] and r['va'] not in known_bad:
            show(r, only_diff=True)
    if not args.names:
        save_results(results)
    write_learned(m)
    ok = sum(1 for r in results if r['ok'])
    print('%d/%d functions match' % (ok, len(results)))


def cmd_show(args):
    dll, mapf, stubs = build()
    m = Matcher()
    m.load_build(dll, mapf, stubs)
    n = args.name
    if n not in m.ours:
        n = [k for k in m.ours if plain_name(k) == n][0]
    r = m.compare(n)
    show(r)
    for d in r['diffs']:
        print('  ' + d)
    print('MATCH' if r['ok'] else 'DIFF score=%.3f' % r['score'])


def compact(ins, va, size, funcs):
    """Short listing: offsets from the function start, symbolic addresses."""
    out = []
    def sub(m):
        v = int(m.group(1), 16)
        if va <= v < va + size:
            return 'L%x' % (v - va)
        if v in funcs:
            return 'FUN_%06x' % v
        import_va('')
        imp = {a: n for n, a in _imports.items()}.get(v)
        if imp:
            return '__imp_' + imp
        if 0x400000 <= v < 0x1000000:
            return 'g_%06x' % v
        return m.group(0)
    for addr, bs, text in ins:
        text = re.sub(r'\s+', ' ', text)
        text = re.sub(r'ds:(0x[0-9a-f]+)', r'[\1]', text)
        text = re.sub(r'0x([0-9a-f]{6,8})\b', sub, text)
        text = text.replace('DWORD PTR ', 'd:').replace('WORD PTR ', 'w:').replace('BYTE PTR ', 'b:')
        text = text.replace('QWORD PTR ', 'q:').replace('ds:', '')
        out.append('%3x %s' % (addr - va, text))
    return out


def cmd_asm(args):
    exe = PE(cfg('exe', 'OR2_EXE'))
    funcs = load_functions()
    cg = {}
    cgp = os.path.join(WORK, 'callgraph.json')
    if os.path.exists(cgp):
        for k, v in json.load(open(cgp)).items():
            for c in v:
                cg.setdefault(c, []).append(k)
    for v in args.va:
        va = int(v, 16)
        size = funcs[va][0] if va in funcs else 64
        callers = cg.get('%x' % va, [])
        print('; %06x size %d callers %s' % (va, size, ' '.join(callers[:6]) + (' ...' if len(callers) > 6 else '')))
        ins = exe_disasm(exe, va, size)
        if args.raw:
            for addr, bs, text in ins:
                print('%06x: %-24s %s' % (addr, bs.hex(), text))
        else:
            print('\n'.join(compact(ins, va, size, funcs)))


REGS = {'eax': 'eax', 'ax': 'eax', 'al': 'eax', 'ah': 'eax', 'ebx': 'ebx', 'bx': 'ebx', 'bl': 'ebx', 'bh': 'ebx',
        'edx': 'edx', 'dx': 'edx', 'dl': 'edx', 'dh': 'edx', 'esi': 'esi', 'si': 'esi', 'edi': 'edi', 'di': 'edi',
        'ebp': 'ebp', 'bp': 'ebp'}
WRITE_ONLY = {'mov', 'lea', 'movzx', 'movsx', 'pop', 'setne', 'sete', 'cvttss2si', 'cvtss2si', 'movd'}


def register_inputs(ins):
    """Registers (other than ecx/esp) read before being written, in the straight-line entry block.
    A non-empty result means the function takes arguments in registers (LTCG custom convention)."""
    written = set()
    inputs = set()
    for addr, bs, text in ins:
        parts = text.split(None, 1)
        op = parts[0] if parts else ''
        if op.startswith(('j', 'call', 'ret', 'loop')):
            break
        ops = parts[1].split(',') if len(parts) > 1 else []
        if op == 'push' and ops and ops[0].strip() in ('ebx', 'esi', 'edi', 'ebp'):
            continue
        if op in ('xor', 'sub') and len(ops) == 2 and ops[0].strip() == ops[1].strip():
            r = REGS.get(ops[0].strip())
            if r:
                written.add(r)
            continue
        srcs = ops[1:] if ops else []
        dst = ops[0].strip() if ops else ''
        reads = list(srcs)
        if '[' in dst or op not in WRITE_ONLY:
            reads.append(dst)
        if op in ('cdq',):
            reads.append('eax')
        for operand in reads:
            for tok in re.findall(r'[a-z]+', operand):
                r = REGS.get(tok)
                if r and r not in written:
                    inputs.add(r)
        if op == 'cdq':
            written.add('edx')
        r = REGS.get(dst)
        if r and '[' not in dst and op not in ('cmp', 'test', 'push'):
            written.add(r)
    return inputs


def conventions(funcs, exe):
    path = os.path.join(WORK, 'conventions.json')
    if os.path.exists(path):
        return {int(k, 16): v for k, v in json.load(open(path)).items()}
    out = {}
    for va, (size, region) in funcs.items():
        if region not in ('game', 'demonware'):
            continue
        ins = exe_disasm(exe, va, size)[:40]
        out[va] = sorted(register_inputs(ins))
    with open(path, 'w') as f:
        json.dump({'%x' % k: v for k, v in out.items()}, f)
    return out


def cmd_todo(args):
    funcs = load_functions()
    cg = json.load(open(os.path.join(WORK, 'callgraph.json')))
    p = os.path.join(BUILD, 'results.json')
    res = json.load(open(p)) if os.path.exists(p) else {}
    done = {int(k, 16) for k, v in res.items() if v["ok"]}
    attempted = {int(k, 16) for k in res}
    conv = conventions(funcs, PE(cfg('exe', 'OR2_EXE')))
    rows = []
    for va, (size, region) in funcs.items():
        if region != args.region or va in done or va in attempted or va in PROTECTION:
            continue
        callees = [int(c, 16) for c in cg.get('%x' % va, [])]
        # only callees with a register convention must be decompiled first;
        # standard-convention callees can stay stubs
        pending = [c for c in callees if c in funcs and funcs[c][1] == 'game' and c not in done and c != va
                   and (conv.get(c) or args.strict)]
        if len(pending) <= args.pending:
            rows.append((len(pending), size, va, pending))
    rows.sort()
    for n, size, va, pending in rows[:args.limit]:
        print('%06x %5d  pending=%s' % (va, size, ' '.join('%x' % c for c in pending)))
    print('%d candidates' % len(rows))


def cmd_try(args):
    """Build every #if VARIANT == n alternative and score one function."""
    best = None
    for n in range(args.variants):
        bdir = os.path.join(WORK, 'try', str(n))
        dll, mapf, stubs = build(defines=['VARIANT=%d' % n], bdir=bdir)
        m = Matcher()
        m.load_build(dll, mapf, stubs)
        name = args.name if args.name in m.ours else [k for k in m.ours if plain_name(k) == args.name][0]
        r = m.compare(name)
        print('variant %2d: %s score=%.3f %s' % (n, 'MATCH' if r['ok'] else 'DIFF ', r['score'],
                                                r['diffs'][0] if r['diffs'] else ''))
        if args.verbose:
            show(r)


def cmd_build(args):
    build(verbose=True)


def coverage():
    funcs = load_functions()
    p = os.path.join(BUILD, 'results.json')
    res = json.load(open(p)) if os.path.exists(p) else {}
    lp = os.path.join(MDIR, 'lib_matches.csv')
    if os.path.exists(lp):
        with open(lp, newline='') as f:
            for row in csv.DictReader(f):
                res.setdefault(row['va'], {'ok': True, 'lib': row['library']})
    # jmp [IAT] import thunks are generated by the linker from import libraries
    exe = PE(cfg('exe', 'OR2_EXE'))
    slots = exe.import_slots()
    for va, (size, region) in funcs.items():
        if size == 6:
            b = exe.read(va, 6)
            if b[:2] == b'\xff\x25' and struct.unpack_from('<I', b, 2)[0] in slots:
                res.setdefault('%x' % va, {'ok': True, 'lib': 'import'})
    return funcs, res


def cmd_report(args):
    funcs, res = coverage()
    regions = {}
    for va, (size, region) in funcs.items():
        if va in PROTECTION:
            continue
        r = regions.setdefault(region, [0, 0, 0, 0])
        r[0] += 1
        r[1] += size
        e = res.get('%x' % va)
        if e and e['ok']:
            r[2] += 1
            r[3] += size
    lines = ['# Matching progress', '',
             'Functions whose recompiled bytes equal the EXE (relocations resolved through the symbol map),',
             'plus library functions found byte-identical in the original static libraries (lib_matches.csv).',
             'The copy protection entry points are excluded from every count.', '',
             '| Region | Functions matched | Bytes matched |', '|---|---|---|']
    tot = [0, 0, 0, 0]
    for region in sorted(regions):
        r = regions[region]
        tot = [x + y for x, y in zip(tot, r)]
        lines.append('| %s | %d / %d (%.2f %%) | %d / %d (%.2f %%) |' % (
            region, r[2], r[0], 100.0 * r[2] / r[0], r[3], r[1], 100.0 * r[3] / max(1, r[1])))
    lines.append('| **Total** | %d / %d (%.2f %%) | %d / %d (%.2f %%) |' % (
        tot[2], tot[0], 100.0 * tot[2] / tot[0], tot[3], tot[1], 100.0 * tot[3] / tot[1]))
    text = '\n'.join(lines) + '\n'
    with open(os.path.join(MDIR, 'PROGRESS.md'), 'w', newline='\n') as f:
        f.write(text)
    print(text)


def cmd_import(args):
    rows = []
    with open(args.csv, newline='') as f:
        for row in csv.DictReader(f):
            region = row['region'].split(' (')[0]
            region = {'CRT Microsoft': 'crt', 'Demonware network': 'demonware', 'Ogg Vorbis': 'vorbis',
                      'DXERR': 'dxerr', 'zlib 1.2.1 inflate': 'zlib'}.get(region, region)
            rows.append((int(row['address'], 16), int(row['bytes']), region))
    with open(os.path.join(MDIR, 'functions.csv'), 'w', newline='\n') as f:
        f.write('va,size,region\n')
        for va, size, region in sorted(rows):
            f.write('%06x,%d,%s\n' % (va, size, region))
    print('%d functions' % len(rows))


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest='cmd', required=True)
    sub.add_parser('build').set_defaults(fn=cmd_build)
    d = sub.add_parser('diff')
    d.add_argument('names', nargs='*')
    d.add_argument('-v', '--verbose', action='store_true')
    d.add_argument('-f', '--fails', action='store_true', help='show differing lines of new failures')
    d.set_defaults(fn=cmd_diff)
    s = sub.add_parser('show')
    s.add_argument('name')
    s.set_defaults(fn=cmd_show)
    sub.add_parser('report').set_defaults(fn=cmd_report)
    t = sub.add_parser('try')
    t.add_argument('name')
    t.add_argument('variants', type=int)
    t.add_argument('-v', '--verbose', action='store_true')
    t.set_defaults(fn=cmd_try)
    t = sub.add_parser('todo')
    t.add_argument('--region', default='game')
    t.add_argument('--pending', type=int, default=0)
    t.add_argument('--strict', action='store_true')
    t.add_argument('--limit', type=int, default=40)
    t.set_defaults(fn=cmd_todo)
    s = sub.add_parser('asm')
    s.add_argument('va', nargs='+')
    s.add_argument('--raw', action='store_true')
    s.set_defaults(fn=cmd_asm)
    i = sub.add_parser('import-functions')
    i.add_argument('csv')
    i.set_defaults(fn=cmd_import)
    a = ap.parse_args()
    a.fn(a)


if __name__ == '__main__':
    main()
