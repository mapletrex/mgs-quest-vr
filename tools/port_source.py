#!/usr/bin/env python3
"""Copy the fetched game source into build/src and make it compile without PS1 assembly.

Usage: port_source.py THIRD_PARTY_DIR OUT_DIR
Edits are applied to the build copy only. Each fix must match, so upstream changes fail loudly.
"""
import os, re, shutil, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gte_asm2c as gte

DEFINE = re.compile(r"^#[ \t]*define[ \t]+(\w+)[ \t]*(\([^)]*\))?((?:[^\n]*\\[ \t]*\n)*[^\n]*)", re.M)

# The PS1 moves its stack into fast on-chip memory for speed. That is not needed here.
STACK = {"SetSpadStack": "(addr) ((void)0)", "ResetSpadStack": "() ((void)0)",
         "GetStackAddr": "(addr) (*(int *)(addr) = 0)"}

def fix_macros(text, path, stats):
    def sub(m):
        name, params, body = m[1], m[2] or "", m[3]
        if "__asm__" not in body:
            return m[0]
        lines = m[0].count("\n")
        if name in STACK:
            new = "#define %s%s" % (name, STACK[name])
        else:
            flat = re.sub(r"\\[ \t]*\n", " ", body).strip()
            try:
                new = "#define %s%s %s" % (name, params, gte.translate(params, flat))
            except gte.Unsupported as e:
                sys.exit("%s: cannot translate %s: %s" % (path, name, e))
        stats["macros"] += 1
        return new + "\n" * lines          # keep line numbers
    return DEFINE.sub(sub, text)

REG = (r"\bregister\s+(int|long)\s+(\w+)\s+asm\(\"[^\"]*\"\)", r"\1 \2")
EMPTY_ASM = (r"\basm\(\"\"[^;]*\);", ";")
# file -> [(regex, replacement)]
FIXES = {
    "source/memcard/memcard.c": [REG, EMPTY_ASM],
    "source/onoda/s04b/revolver.c": [REG],
    "source/onoda/open/open.c": [REG, EMPTY_ASM],
    "source/okajima/blur.c": [EMPTY_ASM],
    "source/enemy/mlthink.c": [EMPTY_ASM],
    "source/chara/rope/rope.c": [EMPTY_ASM],
    "source/takabe/libdg2.c": [REG],
    "source/takabe/thing.c": [(r"\(int\)find \|= 0x80000000;", "find = (HZD_FLR *)((int)find | 0x80000000);")],
    "source/libhzd/online.c": [(r"asm volatile \(\" lw %0, 0\(%1\) \"[^;]*;", "p1_from = *(int *)P1_FROM;")],
    "source/libfs/cdstage.c": [(r"extern FS_STAGE_INFO \*fs_stage_info;", ""), (r"extern int gLoaderStartTime_800B528C;", "")],
    "source/animal/ninja/think.c": [(r"(int s08b_bunsin2_800CF95[08])\(void\)", r"\1(Work *work)")],
    "source/menu/radioanim.c": [
        (r"\(\(int\)\(offset\) = \(int\)\(ptr\) \+ \(int\)\(offset\)\)", "(*(int *)&(offset) = (int)(ptr) + (int)(offset))")],
    "module/mts/private.h": [(r"printf\( ##args \)", "printf( args )")],
    # Placement hints only matter for matching the original binary, and they stop shared variables merging.
    "source/include/mgstype.h": [(r"__attribute__\(\(section\(x\)\)\)", "")],
    # The release build prints nothing. Route the game's own messages to our printf instead.
    "module/mts/mts_new.c": [(r"int printf\(\)\n\{", "static int unused_printf()\n{"), (r"int cprintf\(\)\n\{", "static int unused_cprintf()\n{"),
                             (r"int fprintf\(\)\n\{", "static int unused_fprintf()\n{")],
    "module/mts/mask.c": [(r"__asm__\(\"break 1030\"\);", ";")],
}

def main():
    src, out = sys.argv[1], sys.argv[2]
    shutil.rmtree(out, ignore_errors=True)
    stats = {"macros": 0, "fixes": 0}
    for top in ("source", "module"):
        shutil.copytree(os.path.join(src, "mgs_reversing", top), os.path.join(out, top))
    for d, _, files in os.walk(out):
        for f in files:
            if not f.endswith((".c", ".h")):
                continue
            path = os.path.join(d, f); rel = os.path.relpath(path, out)
            with open(path, encoding="latin-1", newline="") as h: old = h.read()
            text = fix_macros(old.replace("\r\n", "\n"), rel, stats)
            for pat, rep in FIXES.get(rel, []):
                text, n = re.subn(pat, rep, text)
                if not n: sys.exit("fix no longer matches in %s: %s" % (rel, pat))
                stats["fixes"] += n
            if text != old:
                with open(path, "w", encoding="latin-1", newline="") as h: h.write(text)
    # PsyCross headers: restore the PS1 colour bytes in P_TAG
    shutil.copytree(os.path.join(src, "PsyCross/include"), os.path.join(out, "psycross"))
    p = os.path.join(out, "psycross/psx/libgpu.h"); t = open(p, encoding="latin-1").read()
    t, n = re.subn(r"u_char\s+pad0, pad1, pad2, code;", "u_char r0, g0, b0, code;", t)
    if not n: sys.exit("P_TAG not found")
    open(p, "w", encoding="latin-1").write(t)
    left = []
    for d, _, files in os.walk(out):
        for f in files:
            if f.endswith((".c", ".h")) and "psycross" not in d and "contrib" not in d:
                t = re.sub(r"//[^\n]*|/\*.*?\*/", "", open(os.path.join(d, f), encoding="latin-1").read(), flags=re.S)
                if re.search(r"__asm|\basm\b(?!/)", t): left.append(os.path.relpath(os.path.join(d, f), out))
    print("translated %(macros)d assembly macros, applied %(fixes)d fixes" % stats)
    if left: print("assembly still present in:", *left)

main()
