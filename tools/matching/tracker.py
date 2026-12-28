"""Export the Steam PC matching report without shipping executable bytes."""
import csv
import json
import re
import sys
from pathlib import Path

import mtool

DATA = Path(mtool.MDIR)
OUT = DATA / "tracker"
REPORT = DATA / "PROGRESS.md"
INDEX = OUT / "functions.csv"


def add_categories(report):
    labels = {"game": "Game", "demonware": "Demonware", "crt": "CRT",
              "dxerr": "DXErr", "vorbis": "Vorbis", "zlib": "zlib"}
    categories = []
    for unit in report["units"]:
        region = unit["name"]
        unit.setdefault("metadata", {})["progress_categories"] = [region]
        categories.append(dict(id=region, name=labels.get(region, region),
                               measures=unit["measures"]))
    report["categories"] = categories


def totals():
    rows = {}
    for name, a, b, c, d in re.findall(
            r"^\| ([\w*]+) \| (\d+) / (\d+) .*?\| (\d+) / (\d+) ", REPORT.read_text(), re.M):
        rows[name.strip("*")] = tuple(map(int, (a, b, c, d)))
    total = rows.pop("Total")
    if total != tuple(map(sum, zip(*rows.values()))) or any(
            a > b or c > d for a, b, c, d in rows.values()):
        raise ValueError("Invalid matching totals")
    return rows, total


def measures(values, count=1):
    a, b, c, d = values
    return dict(total_functions=b, matched_functions=a, matched_functions_percent=100*a/b,
                total_code=str(d), matched_code=str(c), matched_code_percent=100*c/d,
                fuzzy_match_percent=100*c/d, total_units=count)


def check(previous, current):
    for region, (a, _, c, _) in previous.items():
        if region not in current or current[region][0] < a or current[region][2] < c:
            raise ValueError("Match regression in " + region)


def draw(rows, total):
    lines = ['<svg xmlns="http://www.w3.org/2000/svg" width="900" height="360" viewBox="0 0 900 360">',
             '<rect width="900" height="360" rx="14" fill="#101b2b"/>',
             '<g font-family="monospace" fill="#eef6ff" font-size="16">']
    def label(x, y, value, color="#eef6ff"):
        lines.append(f'<text x="{x}" y="{y}" fill="{color}">{value}</text>')
    label(24, 34, "OR2-MOD  /  STEAM PC     •     DECOMP    /    LAST MEASURED")
    label(24, 73, "REGION", "#99b2ca")
    label(180, 73, "MATCHED CODE BYTES", "#56e0c3")
    label(630, 73, "MATCHED FUNCTIONS", "#ffc56a")
    for i, key in enumerate(["Total"] + sorted(rows, key=lambda k: -rows[k][3])):
        a,b,c,d = total if not i else rows[key]
        y = 106 + i*37
        label(24,y,key.upper())
        for x,w,p,color in [(180,160,c/d,"#56e0c3"),(630,70,a/b,"#ffc56a")]:
            for width,fill in [(w,"#304257"),(w*p,color)]:
                lines.append(f'<rect x="{x}" y="{y-12}" width="{width:.2f}" height="12" rx="3" fill="{fill}"/>')
        label(354,y,f"{100*c/d:.2f}%  {c:,}/{d:,}")
        label(710,y,f"{100*a/b:.2f}%  {a:,}/{b:,}")
    return "\n".join(lines + ["</g></svg>\n"])


def main(mode):
    OUT.mkdir(exist_ok=True)
    previous, _ = totals()
    old = {}
    if INDEX.exists():
        with INDEX.open() as f:
            old = {r["va"]: r for r in csv.DictReader(f)}
    funcs = mtool.load_functions()
    results = {}
    if mode == "verify":
        mtool.cmd_report(None)
        funcs, results = mtool.coverage()
    else:
        with (DATA / "lib_matches.csv").open() as f:
            libs = {int(r["va"],16): int(r["size"]) for r in csv.DictReader(f)}
    rows, total = totals()
    check(previous, rows)
    entries = {}
    for va, (size, region) in sorted(funcs.items()):
        if va in mtool.PROTECTION:
            continue
        key = f"{va:x}"
        if region not in rows or size <= 0:
            raise ValueError(key)
        if mode == "verify":
            status = "matched" if results.get(key, {}).get("ok") else "unmatched"
        elif key in old and int(old[key]["size"]) == size:
            status = old[key]["status"]
        else:
            status = "matched" if libs.get(va) == size else "unknown"
        entries[key] = dict(va=key, size=size, region=region, status=status)
    for key, r in old.items():
        if r["status"] == "matched":
            new = entries.get(key)
            if not new or new["status"] != "matched" or new["size"] != int(r["size"]):
                raise ValueError("Lost byte match at 0x" + key)
    marker = "## Function inventory"
    source = ("Comparison results" if mode == "verify" else
              "Saved measurements. This run did not recompile the game.")
    lines = [REPORT.read_text().split(marker)[0].rstrip(), "", marker, "", source, "",
             "[All addresses](tracker/functions.csv) · [Unmatched and unknown](tracker/remaining.csv)", "",
             "Regional totals can include matches without individual address records.", ""]
    units = []
    for region, counts in rows.items():
        group = [r for r in entries.values() if r["region"] == region]
        if sum(r["size"] for r in group) != counts[3]:
            raise ValueError("Refresh report for changed byte ranges in " + region)
        if len(group) != counts[1]:
            lines.extend([f"**{region}** has {len(group)} addresses but the saved report counts "
                          f"{counts[1]} functions. Recheck the totals with the compiler runner.", ""])
        statuses = [r["status"] for r in group]
        summary = ", ".join(f"{statuses.count(s)} {s}" for s in ("matched", "unmatched", "unknown"))
        lines.extend([f"<details><summary>{region} ({summary})</summary>", "",
                      "| Address | Bytes | Status |", "|---|---:|---|"])
        lines.extend(f"| 0x{r['va']} | {r['size']} | {r['status']} |" for r in group)
        lines.extend(["", "</details>", ""])
        unit = dict(name=region, measures=measures(counts))
        if all(r["status"] != "unknown" for r in group):
            matched = [r for r in group if r["status"] == "matched"]
            if (len(matched),len(group),sum(r["size"] for r in matched)) != counts[:3]:
                raise ValueError("Address totals disagree in " + region)
            unit["functions"] = [dict(name="FUN_"+r["va"], address=str(int(r["va"],16)),
                                     size=str(r["size"]), fuzzy_match_percent=100 if r["status"]=="matched" else 0)
                                 for r in group]
        units.append(unit)
    for path, records in [(INDEX, entries.values()), (OUT/"remaining.csv",
            sorted((r for r in entries.values() if r["status"]!="matched"),
                   key=lambda r: (r["region"]!="game", -r["size"], r["va"])))]:
        with path.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=["va","size","region","status"], lineterminator="\n")
            writer.writeheader()
            writer.writerows(records)
    REPORT.write_text("\n".join(lines), encoding="utf-8")
    (OUT/"map.svg").write_text(draw(rows,total), encoding="utf-8")
    report = dict(version=2, measures=measures(total,len(rows)), units=units)
    add_categories(report)
    (OUT/"report.json").write_text(json.dumps(report,indent=2)+"\n")
    print(len(entries), "addresses,", sum(r["status"]=="unknown" for r in entries.values()), "unverified")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv)>1 else "snapshot")
