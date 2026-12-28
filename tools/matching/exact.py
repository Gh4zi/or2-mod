"""Strict Steam ranges. No imports, substitutions or previous measurements."""
import bisect
import csv
import hashlib
import json
import os
import re
from collections import defaultdict
from pathlib import Path

import mtool
import tracker


def compare(ref, image, symbols, stubs, funcs, names, diagnostics=None):
    _, lo, vs, _, raw = next(s for s in image.sections if s[0] == '.text')
    end = lo + min(vs, raw)
    boundaries = sorted({a for a, _, _ in symbols if lo <= a < end} | {end})
    locations = defaultdict(set)
    owners = defaultdict(set)
    for addr, name, function in symbols:
        if not function or name in stubs or not lo <= addr < end:
            continue
        plain = mtool.plain_name(name)
        match = mtool.AUTO_NAME.fullmatch(plain)
        va = names.get(name)
        if match and plain.startswith('FUN_'):
            inferred = int(match[1], 16)
            if va is not None and inferred != va:
                raise ValueError('Conflicting symbol addresses')
            va = inferred
        if va in funcs:
            locations[va].add(addr)
            owners[addr].add(va)

    for va, (size, region) in sorted(funcs.items()):
        if va in mtool.PROTECTION:
            continue
        if size <= 0 or not any(s <= va and va + size <= s + n for _, s, _, _, n in ref.sections):
            raise ValueError('Invalid reference range')
        addresses = locations[va]
        status = 'unknown'
        detail = 'missing symbol' if not addresses else 'multiple locations'
        if len(addresses) == 1:
            addr, = addresses
            limit = boundaries[bisect.bisect_right(boundaries, addr)]
            if len(owners[addr]) != 1:
                detail = 'shared location'
            elif addr + size > limit:
                detail = f'only {limit - addr} bytes to next boundary'
            else:
                built, original = image.read(addr, size), ref.read(va, size)
                status = 'matched' if built == original else 'different'
                detail = 'identical'
                if diagnostics is not None and va in diagnostics and built != original:
                    offsets = [i for i in range(size) if built[i] != original[i]]
                    detail = f'{len(offsets)} differing bytes, first +0x{offsets[0]:X}'
        if diagnostics is not None and va in diagnostics:
            diagnostics[va] = (size, status, detail)
        yield (f'{va:x}', size, region, status)


def saved_progress(path):
    if not path.is_file():
        return ['## Saved progress unavailable', '']
    table = path.read_text(encoding='utf-8').split('## Function inventory', 1)[0]
    rows = [line for line in table.splitlines() if line.startswith('|')]
    if not any('**Total**' in row for row in rows):
        return ['## Saved progress unavailable', '']
    return ['## Saved matching progress', '',
            'Historical totals include resolved relocations and library matches. '
            'Game and Demonware lack individual historical address records. '
            'The strict results below may overlap and use a different inventory. '
            'Do not add these counts.', '', *rows, '']


def progress_map(rows, total, commit):
    saved, baseline = tracker.totals()
    keys = ['Total'] + sorted(saved, key=lambda k: -saved[k][3])
    height = 108 + 46 * len(keys)
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="960" height="{height}" viewBox="0 0 960 {height}">',
           '<title>OR2-Mod Steam PC matching progress</title>',
           '<rect width="100%" height="100%" rx="14" fill="#101b2b"/>',
           '<g font-family="monospace" font-size="16" fill="#eef6ff">']

    def label(x, y, value, color="#eef6ff"):
        svg.append(f'<text x="{x}" y="{y}" fill="{color}">{value}</text>')

    label(20, 32, 'OR2-MOD')
    label(150, 32, 'SAVED MATCHES', '#56e0c3')
    label(700, 32, 'STRICT BUILD  ' + commit[:8], '#ffc56a')
    for x, title in [(20, 'REGION'), (150, 'FUNCTIONS'), (405, 'CODE BYTES'),
                     (700, 'FUNCTIONS'), (838, 'BYTES')]:
        label(x, 68, title, '#99b2ca')
    for i, key in enumerate(keys):
        y = 103 + 46*i
        label(20, y, key.upper())
        a, b, c, d = saved[key] if i else baseline
        for x, n, count in [(150, a, b), (405, c, d)]:
            label(x, y, f'{100*n/count:.2f}%  {n:,}/{count:,}')
            for width, color in [(215, '#304257'), (215*n/count, '#56e0c3')]:
                svg.append(f'<rect x="{x}" y="{y+9}" width="{width:.2f}" height="5" rx="2" fill="{color}"/>')
        strict = rows.get(key) if i else total
        for x, j in [(700, 0), (838, 2)]:
            value = f'{100*strict[j]/strict[j+1]:.2f}%' if strict and strict[j+1] else 'N/A'
            label(x, y, value, '#ffc56a')
    return '\n'.join(svg + ['</g></svg>'])


def documented_ranges(path):
    rows = re.findall(r'^\| `0x([0-9a-fA-F]+)` \|', path.read_text(encoding='utf-8'), re.M)
    return dict.fromkeys(int(va, 16) for va in rows)


def publish(records, out, commit, diagnostics=None):
    groups = defaultdict(list)
    for row in records:
        groups[row[2]].append(row)
    if not any(r[3] != 'unknown' and r[2] == 'game' for r in records):
        raise ValueError('No comparable game functions')
    out.mkdir(parents=True, exist_ok=True)
    rows, units = {}, []
    lines = ['# Strict Steam byte comparison', '', f'Built from `{commit}` with VC71.', '',
             'The comparison DLL requests Steam function order and binds verified external data to Steam addresses. '
             'It is for measurement only. No reference code is linked into it.', '',
             'Each match covers every byte in the recorded range. Address differences count. '
             'Unknown includes missing, ambiguous and short ranges. Historical library matches are excluded.', '',
             '[Function inventory](functions.csv)', '',
             '| Region | Exact | Different | Unknown | Exact bytes / total |', '|---|---:|---:|---:|---:|']
    for region, group in sorted(groups.items()):
        hits = [r for r in group if r[3] == 'matched']
        diff = sum(r[3] == 'different' for r in group)
        a,b,c,d = len(hits),len(group),sum(r[1] for r in hits),sum(r[1] for r in group)
        rows[region] = a,b,c,d
        lines.append(f'| {region} | {a} | {diff} | {b-a-diff} | {c} / {d} |')
        units.append(dict(name=region, measures=tracker.measures(rows[region]),
                          functions=[dict(name='FUN_'+va, address=str(int(va,16)), size=str(size),
                                          fuzzy_match_percent=100 if state == 'matched' else 0)
                                     for va,size,_,state in group if state != 'unknown']))
    total = tuple(map(sum, zip(*rows.values())))
    report = dict(version=2, measures=tracker.measures(total,len(rows)), units=units)
    (out/'report.json').write_text(json.dumps(report,indent=2), encoding='utf-8')
    svg = progress_map(rows, total, commit)
    (out/'map.svg').write_text(svg, encoding='utf-8')
    lines = saved_progress(out.parent / 'PROGRESS.md') + lines
    if diagnostics:
        lines.extend(['', '## Documented PC routines', '',
                      'Offsets are relative to each entry point. Short or ambiguous ranges stay unknown.',
                      '', '| PC address | Bytes | Strict status | Comparison |', '|---|---:|---|---|'])
        for va, result in diagnostics.items():
            size, state, detail = result or ('—', 'unknown', 'absent from inventory')
            lines.append(f'| `0x{va:06X}` | {size} | {state} | {detail} |')
    (out/'README.md').write_text('\n'.join(lines)+'\n', encoding='utf-8')
    with (out/'functions.csv').open('w',newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['va','size','region','status'])
        writer.writerows(records)


if __name__ == '__main__':
    ref = mtool.PE(os.environ['OR2_EXE'])
    if hashlib.sha256(ref.data).hexdigest() != '8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51':
        raise SystemExit('Wrong Steam reference')
    docs = Path(__file__).resolve().parents[2] / 'docs' / 'decomp'
    diagnostics = documented_ranges(docs / 'FUNCTION_MAP.md')
    dll, linkmap, stubs = mtool.build(steam_layout=True)
    symbols = mtool.parse_map(linkmap)
    names = mtool.load_symbols()
    image = mtool.PE(dll)
    boundaries = sorted({addr for addr, _, _ in symbols})
    # Compare spacing across the complete destructor and its secondary thunk.
    for addr, name, function in symbols:
        if function and name not in stubs:
            va = mtool.sym_to_va(name, names) if name.startswith('?') else None
            if va is not None and 0x4380d0 <= va <= 0x438d10:
                print(f'task layout {va:06x} at {addr:08x}')
            if va in (0x438c60, 0x423400, 0x423f90):
                boundary = boundaries[bisect.bisect_right(boundaries, addr)]
                size = min(256, boundary - addr)
                print(f'VC71 codegen {va:06x} {addr:08x} {image.read(addr, size).hex()}')
    records = list(compare(ref, image, symbols, stubs,
                           mtool.load_functions(), names, diagnostics))
    publish(records, Path(mtool.MDIR)/'exact', os.environ['GITHUB_SHA'], diagnostics)
