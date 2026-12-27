#!/usr/bin/env python3
"""Link the game image at a fixed low address. Each level's variables get their own range so they can be reset."""
import re, subprocess, sys
O, W, PICO = sys.argv[1:4]; X = "aarch64-linux-gnu-"
rows = [l.split() for l in open(f"{O}/result.txt")]
objs = [r[3] for r in rows]
regions = re.findall(r'\{"([^"]+)", &(MgsOverlay_\w+)_begin', open(f"{W}/mgs_overlay_regions.inc").read())
by_src = {r[2].split("native-source/")[-1]: r[3] for r in rows if r[1] == "game"}
over = [(by_src[p], s) for p, s in regions]
excl = " ".join(f"*{o.rsplit('/', 1)[1]}" for o, _ in over)
D = "*(.data .data.* .sdata .sdata.*)"
ld = ["ENTRY(quest_main)", "SECTIONS {", ". = 0x20000000;",
      ".text : { *(.text .text.*) }", ".rodata : ALIGN(16) { *(.rodata .rodata.*) *(.ARM.*) }", ". = ALIGN(0x10000);", ".level : {"]
for o, s in over:
    ld.append(f" . = ALIGN(16); {s}_begin = .; {o}(.data .data.* .sdata .sdata.*) . = ALIGN(16); {o}(.bss .bss.* .sbss .sbss.* COMMON) . = ALIGN(16); BYTE(0) {s}_end = .;")
ld += ["}", ".data : ALIGN(16) { *(.data .data.* .sdata .sdata.*) . = ALIGN(4); __init_array_start = .; __preinit_array_start = .; __preinit_array_end = .; *(.init_array .init_array.*) __init_array_end = .; __fini_array_start = .; *(.fini_array .fini_array.*) __fini_array_end = .; }",
       ".bss : ALIGN(16) { *(.bss .bss.* .sbss .sbss.* COMMON) }",
       ". = 0x30000000;", ".heap (NOLOAD) : { image_heap = .; . += 0xC000000; }",
       "/DISCARD/ : { *(.comment .note.*) }", "}"]
open(f"{O}/image.ld", "w").write("\n".join(ld))
def run(*a, **k): return subprocess.run(a, capture_output=True, text=True, **k)
open(f"{O}/objs.rsp", "w").write("\n".join(objs))
WRAP = [f"--wrap={n}" for n in "DG_ScreenChanl DG_PrimChanl GV_UpdatePadSystem MgsVideoTagChannel NewTenage GM_SeSet GM_SeSetMode GM_SeSetPan GM_SeSetSize DG_MakeCameraMatrix MgsRadarPresent".split()]
r = run(X + "ld", "-m", "aarch64linux32", *WRAP, "-r", "-o", f"{O}/probe.o", f"@{O}/objs.rsp", f"{PICO}/lib/libc.a")
dup = [l for l in r.stderr.splitlines() if "multiple definition" in l]
if r.returncode: print("\n".join((dup or r.stderr.splitlines())[:25])); print(len(dup), "duplicate symbols"); sys.exit(1)
und = sorted({l.split()[-1] for l in run(X + "nm", "-u", f"{O}/probe.o").stdout.splitlines()} - {f"{s}_{e}" for _, s in over for e in ("begin", "end")} - {"image_heap"} - {f"__{k}_array_{e}" for k in ("init", "fini", "preinit") for e in ("start", "end")})
if any(n.startswith("__") for n in und): print("runtime helpers:", [n for n in und if n.startswith("__")])
s = [".text"]
for i, n in enumerate(und): s.append(f".global {n}\n.type {n},%function\n{n}:\n movz w17, #{i}\n adrp x16, host_import_table\n add x16, x16, :lo12:host_import_table\n ldr x16, [x16, w17, uxtw #3]\n br x16")
s.append(f".section .rodata\n.align 2\n.global host_import_count\nhost_import_count: .word {len(und)}\n.global host_import_names\nhost_import_names:")
s += [f" .word .Ln{i}" for i in range(len(und))] + [f'.Ln{i}: .asciz "{n}"' for i, n in enumerate(und)]
s.append(f".bss\n.align 3\n.global host_import_table\nhost_import_table: .skip {8 * len(und)}\n")
open(f"{O}/imports.s", "w").write("\n".join(s))
subprocess.run([X + "gcc", "-mabi=ilp32", "-c", f"{O}/imports.s", "-o", f"{O}/imports.o"], check=True)
lib = run(X + "gcc", "-mabi=ilp32", "-print-libgcc-file-name").stdout.strip()
r = run(X + "ld", "-m", "aarch64linux32", *WRAP, "-static", "-z", "max-page-size=0x10000", "-z", "noexecstack", "-T", f"{O}/image.ld", "-Map", f"{O}/image.map", "-o", f"{O}/game.elf", f"@{O}/objs.rsp", f"{O}/imports.o", f"{PICO}/lib/libc.a")
if r.returncode: print(r.stderr[:3000]); sys.exit(1)
print(f"game.elf linked. {len(und)} functions come from the app:", " ".join(und))
