#!/usr/bin/env python3
"""List the object files that make up the main program plus one level overlay.
Usage: link_list.py THIRD_PARTY_DIR OBJ_DIR [OVERLAY]"""
import os, re, sys
import jinja2
tp, obj, overlay = sys.argv[1], sys.argv[2], (sys.argv[3:] or [None])[0]
src = open(os.path.join(tp, "mgs_reversing/build/linker_command_file.txt"), encoding="utf-8").read()
def names(ov):
    t = jinja2.Environment(undefined=jinja2.ChainableUndefined).from_string(src).render(OBJ_DIR="@", PSYQ_LIB="#", OVERLAY=ov, INTEGRAL=True, NTSC=True, PSX=True)
    t = re.sub(r"(?m);.*$", "", t)
    return [n.replace("\\", "/") for n in re.findall(r'include\s+"@\\([^"\n]+?)\.obj', t)]
seen = []
for n in names(None) + (names(overlay) if overlay else []):
    if n not in seen: seen.append(n)
missing = 0
for n in seen:
    for c in (n, "module/" + n):
        p = os.path.join(obj, c.replace("/", "__") + ".o")
        if os.path.exists(p): print(p); break
    else:
        print("no object for", n, file=sys.stderr); missing += 1
sys.exit(1 if missing else 0)
