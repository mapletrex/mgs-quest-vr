#!/bin/bash
# Check which game sources compile for 64-bit ARM. Results go to build/check/.
# This checks syntax and types only. It does not link or run the game.
set -uo pipefail
cd "$(dirname "$0")/.."; export ROOT=$PWD; export OUT=$ROOT/build/check
export G=$ROOT/third_party/mgs_reversing P=$ROOT/third_party/PsyCross/include
rm -rf "$OUT"; mkdir -p "$OUT/inc" "$OUT/log"
python3 -I tools/gte_asm2c.py "$OUT/inc/gte_portable.h" "$G/source/include/inline_n.h" "$G/source/include/inline_x.h" || exit 1
for h in inline_n inline_x; do echo '#include "gte_portable.h"' > "$OUT/inc/$h.h"; done
for h in gtemac gtereg kernel libapi libcd libetc libgpu libgte libpad libpress libsn libspu; do
  echo "#include \"psx/$h.h\"" > "$OUT/inc/$h.h"; done
cd "$G/source"
one() { n=${1#./}; n=${n#../}; l="$OUT/log/${n//\//__}.log"
  clang --target=aarch64-linux-gnu -std=gnu89 -fsyntax-only -ferror-limit=0 -funsigned-char -fms-extensions \
    -D_GNU_SOURCE -DPSX -DNTSC -DINTEGRAL -D_LANGUAGE_C -DUSE_EXTENDED_PRIM_POINTERS=0 -DUSE_PGXP=0 \
    -include "$ROOT/port/include/port_prefix.h" -I"$OUT/inc" -I"$P" -I. -Iinclude -Ilibgv -Ilibdg -Ilibfs -Ilibhzd -Ilibgcl -Igame -I../module/include \
    -Wno-everything -Wpointer-to-int-cast -Wint-to-pointer-cast -Wimplicit-function-declaration "$1" 2>"$l"
  r=$?; grep -q "function 'gte_" "$l" && r=2   # an untranslated GTE macro is a failure
  echo "$r $n"; }
export -f one
find . ../module -name '*.c' -not -path './contrib/*' | sort | xargs -P"$(nproc)" -I{} bash -c 'one {}' | sort -k2 > "$OUT/result.txt"
awk '{n++; if($1==0)ok++} END{printf "%d of %d files compile for arm64\n",ok,n}' "$OUT/result.txt"
echo "Files using 32-bit pointer casts: $(grep -lE 'pointer-to-int-cast|int-to-pointer-cast' "$OUT"/log/*.log | wc -l)"
sed -n '/OVERLAY == "s00a"/,/elif/p' ../build/linker_command_file.txt | grep -oE '\{\{OBJ_DIR\}\}[^,]*\.obj' | sed 's/{{OBJ_DIR}}.//; s#\\#/#g; s/obj$/c/' | sort -u > "$OUT/dock.txt"
awk 'NR==FNR{s["source/"$2]=$1; s[$2]=$1; next}{n++; if(($1 in s)&&s[$1]==0)ok++; else bad=bad" "$1} END{printf "Dock level: %d of %d files%s\n",ok,n,bad?" (not yet:"bad")":""}' "$OUT/result.txt" "$OUT/dock.txt"
echo "Not compiling:"; awk '$1!=0{print "  "$2}' "$OUT/result.txt"
