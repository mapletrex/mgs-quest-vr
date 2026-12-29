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
  [ -z "${VR_TRACE:-}" ] || echo "quest $ROOT/port/quest/test/poke.c"
  [ -z "${VR_BOUNDS:-}" ] || echo "quest $ROOT/port/quest/test/bounds.c"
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
        esac; case $f in      # light every face, not only those in front of the original camera: you can look anywhere
        */libdg/shade.c|*/takabe/libdg2.c) sed -i -E 's/!\( ?packs->tag & 0xFFFF ?\) && !\( ?\*[a-z_]+ & [a-z0-9]+ ?\)/0/; s/if ?\( ?packs->tag & 0xFFFF ?\)/if (1)/' "$src"; ! grep -q 'packs->tag & 0xFFFF' "$src" || exit 1;;
        */menu/datasave.c) sed -i 's/pUnk->field_4 = dword_8009EBBC\[idx2\];/pUnk->field_4 = idx2 < 0 ? save_prompt_msg_en_8009EBB4[1] : dword_8009EBBC[idx2];/' "$src"; grep -q 'idx2 < 0 ? save' "$src" || exit 1;;      # what sat before that table on the PS1
        */enemy/enemy.c) [ -z "${VR_BLIND:-}" ] || sed -i 's/if ( !( work->control.map->index & GM_PlayerMap )/if ( 1 || !( work->control.map->index \& GM_PlayerMap )/' "$src";;      # test builds: guards who look the other way
        # a saved game from the other disc, or a new one while disc 2 is in: the right disc goes in by itself
        */onoda/abst/ab_ch.c|*/onoda/open/open.c) w=1; case $f in */ab_ch.c) w='work->disc_no';; esac
          W_=$w perl -0pi -e 's/(case 2:\s*\n)(\s*param\[ ?0 ?\] = 0;\s*\n\s*CdControlB\( ?CdlNop)/$1 VrDiscOpen();\n$2/; s/(case 3:\s*\n)(\s*param\[ ?0 ?\] = 0;\s*\n\s*CdControlB\( ?CdlNop)/$1 VrDiscClose($ENV{W_});\n$2/; s/!= 0 && \( ?press & PAD_START ?\)/!= 0/; s/^/void VrDiscOpen(void); void VrDiscClose(int);\n/' "$src"; [ "$(grep -c 'VrDisc' "$src")" = 3 ] || exit 1;;
        */libgv/actor.c) sed -i 's/^\( *\)act( this );/\1{ extern void VrShield( void ( * )( GV_ACT * ), GV_ACT * ); VrShield( act, this ); }/' "$src"; grep -q VrShield "$src" || exit 1;;
        # A spoken line that is over counted for one tick only. Without the seconds a CD drive took to find it, a short one can be over before anybody looks, and the
        # fight with Mantis waited for it forever. Now it counts until somebody has looked or the line is spoken again.
        */game/vox.c) sed -i 's/if ( vox_end == 1 && last_voxcode == code )/if ( code != -1 \&\& last_voxcode == code )/; s/^\( *\)vox_queue\[ num_queued \] = code;/\1if ( last_voxcode == code ) last_voxcode = -1;\n&/; s/^\( *\)GM_VoxStream( voxcode, 0 );/\1if ( last_voxcode == voxcode ) last_voxcode = -1;\n&/' "$src"; [ "$(grep -c 'code != -1 && last_voxcode == code\|if ( last_voxcode == ' "$src")" = 3 ] || exit 1;;
        */zako14/override.c) sed -i 's/^static void s14e_/void s14e_/' "$src";; esac;;
    psyz) D="-Urandom -I$R/vendor/psyz/decomp/include";;
    plat) D="-DPSYZ_GODOT_REMOTE -D_FILE_OFFSET_BITS=64 -iquote $P/platform -I$P";;
    host) D="-DINTEGRAL -DMGS_NATIVE -I$W -I$O/src";;
    quest) D="-DINTEGRAL -DMGS_NATIVE -fcommon -I$O/src ${VR_TEST_SCENE:+-DVR_TEST_SCENE=1} ${VR_TRACE:+-DVR_TRACE=1} ${VR_ARMS:+-DVR_ARMS=1}";;
  esac
  # The game reads past the ends of its tables on purpose (no weapon is entry -1 of the weapon list), so they must sit in memory in written order
  # without gaps, as on the PS1. GCC only does that with -Os; layout.h puts the code itself back to -O2. tools/check_layout.py compares with the original.
  L="-O2"; [ $kind = quest ] || L="-Os -fno-toplevel-reorder -fno-zero-initialized-in-bss -include $ROOT/port/quest/image/layout.h"
  [ -z "${VR_BOUNDS:-}" ] || [ $kind != game ] || L="$L -fsanitize=bounds"
  ${X}gcc -mabi=ilp32 -std=gnu17 $L -g1 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -fno-strict-aliasing -fwrapv -fno-common \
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
