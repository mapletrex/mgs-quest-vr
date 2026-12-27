#!/bin/bash
# Compile the game code for arm64 (ILP32) into build/obj. Really generates code, unlike a syntax check.
set -uo pipefail
cd "$(dirname "$0")/.."; export ROOT=$PWD S=$PWD/build/src O=$PWD/build/obj
python3 tools/port_source.py third_party build/src || exit 1
rm -rf "$O"; mkdir -p "$O"; cd "$S/source"
one() { n=${1#./}; n=${n#../}; b="$O/${n//\//__}"; b=${b%.c}
  aarch64-linux-gnu-gcc -mabi=ilp32 -std=gnu89 -O2 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector \
    -fno-strict-aliasing -fwrapv -fcommon -funsigned-char -mstrict-align -mno-outline-atomics -fno-asynchronous-unwind-tables -nostdinc \
    -isystem "$(aarch64-linux-gnu-gcc -print-file-name=include)" \
    -DPSX -DNTSC -DINTEGRAL -D_LANGUAGE_C -DUSE_EXTENDED_PRIM_POINTERS=0 -DUSE_PGXP=0 -include "$ROOT/port/include/port_prefix.h" \
    -I"$ROOT/port/sysinc" -I"$S/psycross" -I. -Iinclude -Ilibgv -Ilibdg -Ilibfs -Ilibhzd -Ilibgcl -Igame -I../module/include \
    -w -Wimplicit-function-declaration -c "$1" -o "$b.o" 2>"$b.log"
  echo "$? $n"; }
export -f one
find . ../module -name '*.c' -not -path './contrib/*' | sort | xargs -P"$(nproc)" -I{} bash -c 'one {}' | sort -k2 > "$O/result.txt"
awk '{n++; if($1==0)ok++} END{printf "%d of %d files built for arm64\n",ok,n}' "$O/result.txt"
awk '$1!=0{print "  failed: "$2}' "$O/result.txt"
