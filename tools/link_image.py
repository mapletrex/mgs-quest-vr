#!/usr/bin/env python3
"""Link the game image. Each level's variables get their own range so they can be reset.
The image is linked at 0x20000000 and carries a list of every address stored in it, so the app can load it wherever there is room."""
import os, re, struct, subprocess, sys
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
       ". = ALIGN(0x10000);", ".heap (NOLOAD) : { image_heap = .; . += 0xC000000; image_end = .; }",
       "/DISCARD/ : { *(.comment .note.*) }", "}"]
open(f"{O}/image.ld", "w").write("\n".join(ld))
def run(*a, **k): return subprocess.run(a, capture_output=True, text=True, **k)
open(f"{O}/objs.rsp", "w").write("\n".join(objs))
WRAP = [f"--wrap={n}" for n in "DG_ScreenChanl DG_PrimChanl GV_UpdatePadSystem MgsVideoTagChannel menu_radio_do_file_mode menu_radio_8004D334 NewTenage GM_SeSet GM_SeSetMode GM_SeSetPan GM_SeSetSize DG_MakeCameraMatrix MgsRadarPresent DG_SortChanlSystem MgsVideoCodec AN_Breath MgsLanguageDescription NewSOCOM NewFAMAS NewElevatorPanel NewScope NewJpegcam GM_SetPowerTarget NewCinemaScreen NewCinemaScreenSet NewSphere psyz_open psyz_close psyz_read psyz_write my_firstfile my_nextfile MgsDiscConfigure NewBullet ENE_PutMark GM_PowerTarget GV_ExecActorSystem menu_jimaku_act menu_radar_init_8003B474 menu_render_rect_8003DB2C menu_radio_codec_helper_helper4_8004DE20 menu_radio_codec_helper__helper3_sub_8004DF44".split() + (["MgsNativeReloadOverlay", "MENU_DrawBar", "MENU_DrawBar2"] if os.environ.get("VR_TRACE") else [])]
r = run(X + "ld", "-m", "aarch64linux32", *WRAP, "-r", "-o", f"{O}/probe.o", f"@{O}/objs.rsp", f"{PICO}/lib/libc.a")
dup = [l for l in r.stderr.splitlines() if "multiple definition" in l]
if r.returncode: print("\n".join((dup or r.stderr.splitlines())[:25])); print(len(dup), "duplicate symbols"); sys.exit(1)
und = sorted({l.split()[-1] for l in run(X + "nm", "-u", f"{O}/probe.o").stdout.splitlines()} - {f"{s}_{e}" for _, s in over for e in ("begin", "end")} - {"image_heap", "image_end"} - {f"__{k}_array_{e}" for k in ("init", "fini", "preinit") for e in ("start", "end")})
if any(n.startswith("__") for n in und): print("runtime helpers:", [n for n in und if n.startswith("__")])
s = [".text"]
for i, n in enumerate(und): s.append(f".global {n}\n.type {n},%function\n{n}:\n movz w17, #{i}\n adrp x16, host_import_table\n add x16, x16, :lo12:host_import_table\n ldr x16, [x16, w17, uxtw #3]\n br x16")
s.append(f".section .rodata\n.align 2\n.global host_import_count\nhost_import_count: .word {len(und)}\n.global host_import_names\nhost_import_names:")
s += [f" .word .Ln{i}" for i in range(len(und))] + [f'.Ln{i}: .asciz "{n}"' for i, n in enumerate(und)]
s.append(f".bss\n.align 3\n.global host_import_table\nhost_import_table: .skip {8 * len(und)}\n")
open(f"{O}/imports.s", "w").write("\n".join(s))
subprocess.run([X + "gcc", "-mabi=ilp32", "-c", f"{O}/imports.s", "-o", f"{O}/imports.o"], check=True)
lib = run(X + "gcc", "-mabi=ilp32", "-print-libgcc-file-name").stdout.strip()
link = [X + "ld", "-m", "aarch64linux32", *WRAP, "-static", "-z", "max-page-size=0x10000", "-z", "noexecstack", "-T", f"{O}/image.ld", f"@{O}/objs.rsp", f"{O}/imports.o", f"{PICO}/lib/libc.a"]
r = run(*link, "-Map", f"{O}/image.map", "-o", f"{O}/game.elf")
if r.returncode: print(r.stderr[:3000]); sys.exit(1)
r = run(*link, "-q", "-o", f"{O}/relocs.elf")
if r.returncode: print(r.stderr[:3000]); sys.exit(1)
# Collect the places that hold absolute addresses. Code itself only uses distances, which survive moving by whole 64 KB steps.
e = open(f"{O}/relocs.elf", "rb").read(); shoff, = struct.unpack_from("<I", e, 32); shnum, = struct.unpack_from("<H", e, 48)
sec = [struct.unpack_from("<10I", e, shoff + i * 40) for i in range(shnum)]; moves = set(); odd = {}
symtab = next(x for x in sec if x[1] == 2)
for x in sec:
    if x[1] != 4 or not sec[x[7]][2] & 2: continue                    # relocation tables of loaded sections
    for off, info, add in struct.iter_unpack("<IIi", e[x[4]:x[4] + x[5]]):
        kind = info & 255; value, shndx = struct.unpack_from("<I6xH", e, symtab[4] + (info >> 8) * 16 + 4)
        if kind == 1:
            if shndx != 0xfff1: moves.add(off)                         # 32-bit address of something inside the image
        elif kind in (0, 3, 4) or 9 <= kind <= 27: pass              # distances and low 12 bits; the few table entries are added below
        else: odd[kind] = odd.get(kind, 0) + 1
names = sec[struct.unpack_from("<H", e, 50)[0]][4]; end = max(x[3] + x[5] for x in sec if x[2] & 2)
for x in sec:
    if e[names + x[0]:].startswith(b".got"): moves |= {x[3] + i for i in range(0, x[5], 4) if 0x20000000 <= struct.unpack_from("<I", e, x[4] + i)[0] < end}
if odd: print("addresses that cannot be moved:", odd); sys.exit(1)
if any(m & 3 for m in moves): print("note:", sum(m & 3 != 0 for m in moves), "unaligned addresses")
subprocess.run([X + "strip", "--strip-debug", f"{O}/game.elf"], check=True)       # keep names for crash reports, drop line tables
m = sorted(moves); open(f"{O}/game.elf", "ab").write(struct.pack(f"<{len(m)}I", *m) + struct.pack("<II", len(m), 0x45564F4D))
print(f"game.elf linked, {len(m)} addresses can be moved. {len(und)} functions come from the app:", " ".join(und))
