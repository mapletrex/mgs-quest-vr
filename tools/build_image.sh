#!/bin/bash
# Build Re:Integral's game code (92 levels) as one arm64 image with 32-bit pointers.
# Usage: build_image.sh REINTEGRAL_DIR GENERATED_DIR PICOLIBC_DIR OUT_DIR
set -uo pipefail
export ROOT=$(cd "$(dirname "$0")/.." && pwd) R=$(realpath "$1") W=$(realpath "$2") PICO=$(realpath "$3"); mkdir -p "$4"; export O=$(realpath "$4") X=aarch64-linux-gnu-
export P=$R/vendor/psyz/psyz/src; export V=$R/vendor/psyz/psyz; mkdir -p "$O/obj" "$O/src"; [ -n "${KEEP:-}" ] || rm -f "$O"/obj/*
{
  sed -n 's/^    "\(.*\.c\)"$/game \1/p' "$W/mgs_sources.cmake" | sort -u | grep -v '/src/mgs_safety\.c$'
  grep -oE '\.\./decomp/src/[^ )]+\.c|src/psyz/[^ )]+\.c' "$V/CMakeLists.txt" | grep -vE 'libsnd|hw_sqrt|dbgserver' | sort -u | sed "s#^\.\./#$R/vendor/psyz/#; s#^src/#$P/#; s#^#psyz #"
  printf 'psyz %s\n' "$P/psyz/"{vlc,mdec_decode}.c
  printf 'plat %s\n' "$P/platform/"{plat_unix,sdl3_log,sdl3_audio,sdl3_os,sdl3_gpu,psyz}.c "$R/renderers/godot/native/input_capture.c"
  ls "$R"/src/*.c | grep -vE '/(main|mgs_threads|mgs_crash_win32|mgs_godot_[a-z_]*)\.c' | sed 's/^/host /'
  ls "$ROOT"/port/quest/image/*.c | sed 's/^/quest /'
  [ -z "${VR_TEST_SCENE:-}" ] || echo "quest $ROOT/port/quest/test/testscene.c"
} | sort -u > "$O/sources.txt"
printf '#define MGS_RELEASE_VERSION "0.3.1-quest"\n#define MGS_BUILD_COMMIT "quest"\n' > "$O/src/mgs_build.h"
# The PS1 kept only what its camera saw ready to draw, in 188 KB and 512 pieces. In VR you can look anywhere, so everything stays ready.
mkdir -p "$O/patched/libgv"; sed -e 's/^#define PACK_SIZE .*/#define PACK_SIZE (6 * 1024 * 1024)/' -e 's/^#define MEM_SIZE .*/#define MEM_SIZE (2 * 1024 * 1024)/' -e 's/^#define MAX_MEMUNIT .*/#define MAX_MEMUNIT 16384/' "$W/native-source/libgv/libgv.h" > "$O/patched/libgv/libgv.h.new"
[ "$(grep -cE '^#define (PACK_SIZE \(6|MEM_SIZE \(2|MAX_MEMUNIT 16384)' "$O/patched/libgv/libgv.h.new")" = 3 ] || { echo "cannot enlarge the game's memory"; exit 1; }
cmp -s "$O/patched/libgv/libgv.h.new" "$O/patched/libgv/libgv.h" || { rm -f "$O"/obj/game* "$O"/obj/host*; mv "$O/patched/libgv/libgv.h.new" "$O/patched/libgv/libgv.h"; }
one() { kind=$1 f=$2; b=$(echo "$kind/${f#/}" | sed "s#$W/##; s#${R#/}/##; s#${ROOT#/}/##; s#${W#/}/##; s#[/.]#_#g"); src=$f; D=
  if [ -n "${KEEP:-}" ] && [ -f "$O/obj/$b.o" ] && [ "$O/obj/$b.o" -nt "$f" ] && [ $kind != quest ]; then echo "0 $kind $f $O/obj/$b.o"; return; fi
  case $kind in
    game) src=$O/src/$b.c; grep -vE '^(#pragma (section|data_seg|bss_seg)|__declspec\(allocate)' "$f" > "$src"
      D="-DINTEGRAL -DMGS_NATIVE -include $R/include/mgs_native.h"; case $f in */libgv/*.c) D="$D -iquote $O/patched/libgv";; esac; D="$D -iquote $(dirname "$f")"
      case $f in */main/main.c) D="$D -Dmain=mgs_main";; */libsio/dummy.c) D="$D -Dgetchar=mgs_sio_getchar";;
        */stage/*.c) D="$D -D_StageCharacterEntries=MgsStageEntries_$(basename "$f" .c)";;
        */libdg/bound.c|*/libdg/trans.c|*/libdg/shade.c|*/takabe/libdg2.c) D="$D -DMGS_GODOT_SCENE";;   # off-camera models stay lit
        */libgv/actor.c) sed -i 's/^\( *\)act( this );/\1{ extern void VrShield( void ( * )( GV_ACT * ), GV_ACT * ); VrShield( act, this ); }/' "$src"; grep -q VrShield "$src" || exit 1;;
        */zako14/override.c) sed -i 's/^static void s14e_/void s14e_/' "$src";; esac;;
    psyz) D="-Urandom -I$R/vendor/psyz/decomp/include";;
    plat) D="-DPSYZ_GODOT_REMOTE -D_FILE_OFFSET_BITS=64 -iquote $P/platform -I$P";;
    host) D="-DINTEGRAL -DMGS_NATIVE -I$W -I$O/src";;
    quest) D="-DINTEGRAL -DMGS_NATIVE -fcommon -I$O/src ${VR_TEST_SCENE:+-DVR_TEST_SCENE=1}";;
  esac
  ${X}gcc -mabi=ilp32 -std=gnu17 -O2 -g1 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -fno-strict-aliasing -fwrapv -fno-common \
    -funsigned-char -mstrict-align -mno-outline-atomics -ffixed-x18 -fno-asynchronous-unwind-tables -fno-omit-frame-pointer -nostdinc \
    -isystem "$(${X}gcc -print-file-name=include)" -isystem "$PICO/include" -D__psyz -DPSYZ_POLL_IRQ_ONLY -D_GNU_SOURCE \
    -include "$ROOT/port/quest/image/prefix.h" -I"$O/patched" -I"$R/renderers/godot/native" -I"$R/include" -I"$W/native-source" -I"$W/native-source/include" \
    -I"$V/include" -I"$R/vendor/psyz/external/SDL/include" -I"$R/vendor/psyz/external/SDL/src/video/khronos" -w -Wimplicit-function-declaration $D -c "$src" -o "$O/obj/$b.o" 2>"$O/obj/$b.log"
  echo "$? $kind $f $O/obj/$b.o"; }
export -f one
xargs -P"$(nproc)" -L1 bash -c 'one $0 $1' < "$O/sources.txt" | sort -k3 > "$O/result.txt"
awk '{n++; if($1==0)ok++} END{printf "%d of %d files built\n",ok,n}' "$O/result.txt"
awk '$1!=0{if(++n<=12)print "  failed: "$3} END{exit n>0}' "$O/result.txt" || { cat "$O"/obj/*.log | grep -oE '(fatal )?error: .*' | sort | uniq -c | sort -rn | head -12; exit 1; }
python3 -I "$ROOT/tools/link_image.py" "$O" "$W" "$PICO"
