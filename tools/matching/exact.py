"""Strict Steam ranges. No imports, substitutions or previous measurements."""
import bisect
import csv
import hashlib
import json
import os
import re
import sys
from collections import defaultdict
from pathlib import Path

import mtool
import tracker


def compare(ref, image, symbols, stubs, funcs, names, diagnostics=None, *, show_layout=False):
    _, lo, vs, _, raw = next(s for s in image.sections if s[0] == '.text')
    end = lo + min(vs, raw)
    boundaries = sorted({a for a, _, _ in symbols if lo <= a < end} | {end})
    locations = defaultdict(set)
    owners = defaultdict(set)
    candidates = defaultdict(set)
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
            if diagnostics is not None and va in diagnostics:
                candidates[va].add((addr, name))

    for va, (size, region) in sorted(funcs.items()):
        if va in mtool.PROTECTION:
            continue
        if size <= 0 or not any(s <= va and va + size <= s + n for _, s, _, _, n in ref.sections):
            raise ValueError('Invalid reference range')
        addresses = locations[va]
        status = 'unknown'
        detail = 'missing symbol' if not addresses else 'multiple locations'
        comparisons = {}
        all_matched = True
        for addr in sorted(addresses):
            status = 'unknown'
            limit = boundaries[bisect.bisect_right(boundaries, addr)]
            if len(owners[addr]) != 1:
                detail = 'shared location'
            elif addr + size > limit:
                detail = f'only {limit - addr} bytes to next boundary'
            else:
                built, original = image.read(addr, size), ref.read(va, size)
                if len(built) != size or len(original) != size:
                    raise ValueError('Incomplete range read')
                status = 'matched' if built == original else 'different'
                detail = 'identical'
                if diagnostics is not None and va in diagnostics and built != original:
                    offsets = [i for i in range(size) if built[i] != original[i]]
                    detail = f'{len(offsets)} differing bytes, first +0x{offsets[0]:X}'
            if (show_layout and diagnostics is not None and va in diagnostics
                    and len(addresses) == 1 and len(owners[addr]) == 1 and status != 'matched'):
                # Never read into a neighbouring symbol or credit a partial match.
                span = min(size, limit - addr)
                code = image.read(addr, span)
                reference = ref.read(va, span)
                if len(code) != span or len(reference) != span:
                    raise ValueError('Incomplete diagnostic range')
                if span < size:
                    prefix = next((i for i in range(span) if code[i] != reference[i]), span)
                    detail += f', common prefix {prefix}/{span}'
                if span >= 16:
                    detail += f', VC71 entry `{code[:16].hex()}`'
            all_matched &= status == 'matched'
            comparisons[addr] = detail
        if len(addresses) > 1:
            # Count one Steam range only if every linked copy passes independently.
            status = 'matched' if all_matched else 'unknown'
            detail = 'multiple locations'
        if diagnostics is not None and va in diagnostics:
            if len(addresses) > 1:
                detail += ' — ' + ', '.join(
                    f'`{name}` at `{addr:08X}` ({comparisons[addr]})' for addr, name in sorted(candidates[va]))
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
    keys = ['Total'] + sorted(rows, key=lambda k: -rows[k][3])
    height = 120 + 50 * len(keys)
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="{height}" viewBox="0 0 1000 {height}">',
           '<title>OR2-Mod · Strict Steam matching and historical coverage</title>',
           '<rect width="100%" height="100%" rx="14" fill="#101b2b"/>',
           '<g font-family="monospace" font-size="16" fill="#eef6ff">']

    def label(x, y, value, color="#eef6ff"):
        svg.append(f'<text x="{x}" y="{y}" fill="{color}">{value}</text>')

    label(20, 34, 'OR2-MOD')
    label(150, 34, 'STRICT STEAM BUILD  ' + commit[:8], '#56e0c3')
    label(715, 34, 'HISTORICAL BASELINE', '#ffc56a')
    for x, title in [(20, 'REGION'), (150, 'FUNCTIONS'), (395, 'CODE BYTES'),
                     (715, 'FUNCTIONS'), (860, 'BYTES')]:
        label(x, 70, title, '#99b2ca')
    for i, key in enumerate(keys):
        y = 106 + 50*i
        label(20, y, key.upper())
        a, b, c, d = rows[key] if i else total
        for x, n, count, width in [(150, a, b, 208), (395, c, d, 278)]:
            label(x, y, f'{n:,}/{count:,}  ({100*n/count:.2f}%)')
            for length, color in [(width, '#304257'), (width*n/count, '#56e0c3')]:
                svg.append(f'<rect x="{x}" y="{y+9}" width="{length:.2f}" height="6" rx="3" fill="{color}"/>')
        old = saved.get(key) if i else baseline
        for x, j in [(715, 0), (860, 2)]:
            value = f'{100*old[j]/old[j+1]:.2f}%' if old and old[j+1] else 'N/A'
            label(x, y, value, '#ffc56a')
    return '\n'.join(svg + ['</g></svg>'])


def update_readme(path, report, commit):
    start, end = '<!-- steam-progress -->', '<!-- /steam-progress -->'
    text = path.read_text(encoding='utf-8')
    if text.count(start) != 1 or text.count(end) != 1 or text.index(start) > text.index(end):
        raise ValueError('Expected one Steam progress block')
    m = report['measures']
    image = f'tools/matching/data/exact/map.svg?v={commit[:12]}'
    block = [
        start, '',
        f"**{m['matched_functions']:,} / {m['total_functions']:,} functions** "
        f"({m['matched_functions_percent']:.2f}%) · "
        f"**{int(m['matched_code']):,} / {int(m['total_code']):,} bytes** "
        f"({m['matched_code_percent']:.2f}%)", '',
        f'[![Steam matching progress]({image})](tools/matching/data/exact/map.svg)', '',
        f'VC71 build [`{commit[:8]}`](https://github.com/Gh4zi/or2-mod/commit/{commit}) '
        '· [Strict results](tools/matching/data/exact/README.md) '
        '· [Function inventory](tools/matching/data/exact/functions.csv) '
        '· [ByteMatch](https://bytematch.dev/Gh4zi/or2-mod)', '', end]
    path.write_text(text.split(start)[0] + '\n'.join(block) + text.split(end)[1], encoding='utf-8')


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
             'Multiple locations count once only when every copy matches the full range. Historical library matches are excluded.', '',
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
    tracker.add_categories(report)
    (out/'report.json').write_text(json.dumps(report,indent=2), encoding='utf-8')
    svg = progress_map(rows, total, commit)
    (out/'map.svg').write_text(svg, encoding='utf-8')
    lines += ['', *saved_progress(out.parent / 'PROGRESS.md')]
    if diagnostics:
        lines.extend(['', '## Documented PC routines', '',
                      'Offsets are relative to each entry point. Short, shared or conflicting ranges stay unknown.',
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
    if sys.argv[1:] == ['--refresh-readme']:
        data = Path(mtool.MDIR) / 'exact' / 'report.json'
        update_readme(Path(__file__).resolve().parents[2] / 'README.md',
                      json.loads(data.read_text(encoding='utf-8')), os.environ['GITHUB_SHA'])
        sys.exit(0)
    ref = mtool.PE(os.environ['OR2_EXE'])
    if hashlib.sha256(ref.data).hexdigest() != '8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51':
        raise SystemExit('Wrong Steam reference')
    docs = Path(__file__).resolve().parents[2] / 'docs' / 'decomp'
    diagnostics = documented_ranges(docs / 'FUNCTION_MAP.md')
    dll, linkmap, stubs = mtool.build(steam_layout=True)
    symbols = mtool.parse_map(linkmap)
    names = mtool.load_symbols()
    # Compare spacing across the complete destructor and its secondary thunk.
    for addr, name, function in symbols:
        if function and name not in stubs:
            va = mtool.sym_to_va(name, names) if name.startswith('?') else None
            if va is not None and 0x4380d0 <= va <= 0x438d10:
                print(f'task layout {va:06x} at {addr:08x}')
    records = list(compare(ref, mtool.PE(dll), symbols, stubs,
                           mtool.load_functions(), names, diagnostics, show_layout=True))
    publish(records, Path(mtool.MDIR)/'exact', os.environ['GITHUB_SHA'], diagnostics)
