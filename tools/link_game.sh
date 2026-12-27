#!/bin/bash
# Link the main program plus one level into build/game_LEVEL.elf at a fixed low address.
# Functions the game expects from the PS1 become numbered stubs that jump into the host app.
set -euo pipefail
cd "$(dirname "$0")/.."; LV=${1:-s00a}; B=build/link_$LV; mkdir -p $B
X=aarch64-linux-gnu-; CF="-mabi=ilp32 -O2 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -mstrict-align -mno-outline-atomics -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns"
python3 tools/link_list.py third_party build/obj $LV > $B/objs.txt
${X}gcc $CF -c port/runtime/libc.c -o $B/libc.o
${X}ld -m aarch64linux32 -r -o $B/all.o @$B/objs.txt $B/libc.o
${X}nm -u $B/all.o | awk '{print $2}' | sort > $B/imports.txt
python3 - $B/imports.txt > $B/imports.s <<'P'
import sys
n = open(sys.argv[1]).read().split()
print(".text")
for i, s in enumerate(n):
    print(f".global {s}\n.type {s},%function\n{s}:\n movz w17, #{i}\n adrp x16, host_import_table\n add x16, x16, :lo12:host_import_table\n ldr x16, [x16, w17, uxtw #3]\n br x16")
print(".section .rodata\n.align 2\n.global host_import_count\nhost_import_count: .word %d\n.global host_import_names\nhost_import_names:" % len(n))
for i in range(len(n)): print(f" .word .Ln{i}")
for i, s in enumerate(n): print(f'.Ln{i}: .asciz "{s}"')
print(f".bss\n.align 3\n.global host_import_table\nhost_import_table: .skip {8*len(n)}")
P
${X}gcc -mabi=ilp32 -c $B/imports.s -o $B/imports.o
${X}ld -m aarch64linux32 -static -Ttext-segment=0x20000000 -z max-page-size=0x10000 -z noexecstack -e main -o build/game_$LV.elf $B/all.o $B/imports.o
echo "build/game_$LV.elf linked, $(wc -l < $B/imports.txt) functions left for the host app"
