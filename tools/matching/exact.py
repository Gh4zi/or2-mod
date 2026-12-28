"""Strict Steam ranges. No imports, substitutions or previous measurements."""
import bisect
import csv
import hashlib
import json
import os
from collections import defaultdict
from pathlib import Path

import mtool
import tracker


def compare(ref, image, symbols, stubs, funcs, names):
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
        if len(addresses) == 1:
            addr, = addresses
            limit = boundaries[bisect.bisect_right(boundaries, addr)]
            if len(owners[addr]) == 1 and addr + size <= limit:
                status = 'matched' if image.read(addr, size) == ref.read(va, size) else 'different'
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


def publish(records, out, commit):
    groups = defaultdict(list)
    for row in records:
        groups[row[2]].append(row)
    if not any(r[3] != 'unknown' and r[2] == 'game' for r in records):
        raise ValueError('No comparable game functions')
    out.mkdir(parents=True, exist_ok=True)
    rows, units = {}, []
    lines = ['# Strict Steam byte comparison', '', f'Built from `{commit}` with VC71.', '',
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
    svg = tracker.draw(rows,total).replace('LAST MEASURED','RAW BYTES  '+commit[:8])
    (out/'map.svg').write_text(svg, encoding='utf-8')
    lines = saved_progress(out.parent / 'PROGRESS.md') + lines
    (out/'README.md').write_text('\n'.join(lines)+'\n', encoding='utf-8')
    with (out/'functions.csv').open('w',newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['va','size','region','status'])
        writer.writerows(records)


if __name__ == '__main__':
    ref = mtool.PE(os.environ['OR2_EXE'])
    if hashlib.sha256(ref.data).hexdigest() != '8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51':
        raise SystemExit('Wrong Steam reference')
    dll, linkmap, stubs = mtool.build()
    records = list(compare(ref, mtool.PE(dll), mtool.parse_map(linkmap), stubs,
                           mtool.load_functions(), mtool.load_symbols()))
    publish(records, Path(mtool.MDIR)/'exact', os.environ['GITHUB_SHA'])
