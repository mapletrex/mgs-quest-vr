#!/usr/bin/env python3
"""Check that tables which sat next to each other on the PS1 still do.

The game reads past the ends of some tables into the next one: carrying no weapon is entry -1 of the list of weapon animations. Many variables in
the recovered source are named after their original address, so the original neighbours are known. A compiler that reorders or pads variables turns
such a read into garbage (up to version 0.6 this threw Snake 30 m into the air). What is still listed as apart is padding between byte tables and
variables the game does not read across. Usage: check_layout.py IMAGE_DIR
"""
import concurrent.futures, os, re, subprocess, sys
out = sys.argv[1]

def symbols(path):
    text = subprocess.run(["aarch64-linux-gnu-objdump", "-t", path], capture_output=True, text=True).stdout; found = []
    for line in text.splitlines():
        m = re.match(r"([0-9a-f]{8,16}) .{5}.O (\S+)\s+([0-9a-f]+) (\S+)", line); a = m and re.search(r"_(8[0-9A-Fa-f]{7})$", m.group(4))
        if a: found.append((int(a.group(1), 16), m.group(2), int(m.group(1), 16), int(m.group(3), 16), m.group(4)))
    return sorted(found)

def check(line):
    ok, kind, src, obj = line.split(); good, bad = 0, []
    if kind != "game": return src, 0, []
    s = symbols(obj)
    for (pa, sa, va, na, a), (pb, sb, vb, nb, b) in zip(s, s[1:]):
        if not (na and na <= pb - pa <= na + 3) or sa.startswith(".rodata") or sb.startswith(".rodata"): continue      # not neighbours, or constant text
        if sa == sb and vb - va == pb - pa: good += 1
        else: bad.append(f"{a} -> {b}: {vb - va if sa == sb else sa + '/' + sb}, was {pb - pa}")
    return src, good, bad

with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool: results = list(pool.map(check, open(f"{out}/result.txt")))
for src, good, bad in results:
    if bad: print(src.split("native-source/")[-1], "|", "; ".join(bad))
print(f"{sum(r[1] for r in results)} neighbours still side by side, {sum(len(r[2]) for r in results)} apart"); sys.exit(sum(len(r[2]) for r in results) > 120)
