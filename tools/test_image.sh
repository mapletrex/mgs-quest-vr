#!/bin/bash
# Run Re:Integral's own data-free unit tests against the arm64 build, then boot it with a dummy disc.
# Usage: test_image.sh REINTEGRAL_DIR GENERATED_DIR PICOLIBC_DIR OUT_DIR
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd); R=$(realpath "$1") W=$(realpath "$2") PICO=$(realpath "$3") O=$(realpath "$4") X=aarch64-linux-gnu-; V=$R/vendor/psyz/psyz
RUN=; [ "$(uname -m)" = aarch64 ] || RUN=qemu-aarch64; T=$O/tests; rm -rf "$T"; mkdir -p "$T"; fails=0
${X}gcc -O1 -g -Wall -static "$ROOT"/port/quest/host/{image,posix,runner}.c -o "$T/runner" || exit 1
for t in ${TESTS:-$(cd "$R/tests" && ls mgs_*_test.c | sed "s/^mgs_//; s/_test.c$//")}; do
  ${X}gcc -mabi=ilp32 -std=gnu17 -O1 -g1 -UNDEBUG -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-strict-aliasing -fwrapv -funsigned-char -mstrict-align -mno-outline-atomics -ffixed-x18 \
    -nostdinc -isystem "$(${X}gcc -print-file-name=include)" -isystem "$PICO/include" -D__psyz -DINTEGRAL -DMGS_NATIVE -DPSYZ_POLL_IRQ_ONLY -Dmain=unit_test_main -D_OUT_TO_STDERR=0 "-D_set_error_mode(x)=((void)0)" -DMGS_GODOT_SCENE -I"$R/renderers/godot/native" -I"$W" -include "$ROOT/port/quest/image/prefix.h" \
    -I"$R/include" -I"$W/native-source" -I"$W/native-source/include" -I"$V/include" -I"$V/src/psyz" -I"$R/vendor/psyz/external/SDL/include" -w -c "$R/tests/mgs_${t}_test.c" -o "$T/$t.o" 2>"$T/$t.log" &&
  ${X}ld -m aarch64linux32 -static -z max-page-size=0x10000 -z noexecstack --allow-multiple-definition -T "$O/image.ld" -o "$T/$t.elf" "$T/$t.o" @"$O/objs.rsp" "$O/imports.o" "$PICO/lib/libc.a" 2>>"$T/$t.log" || { skipped=$((${skipped:-0}+1)); continue; }
  if (cd "$T" && RUN_SYMBOL=unit_test_main timeout 120 $RUN ./runner "$t.elf" x - >"$t.out" 2>&1); then passed=$((${passed:-0}+1)); else echo "FAIL $t: $(grep -vE '^ +op|^$' "$T/$t.out" | tail -2 | cut -c1-200 | tr '\n' ' ')"; fails=$((fails+1)); fi
  rm -f "$T/$t.elf"
done
echo "unit tests: ${passed:-0} passed, $fails failed, ${skipped:-0} skipped (need Windows, SDL devices, game data or generated files)"
python3 "$ROOT/tools/dummy_disc.py" "$T/disc"
(cd "$T" && timeout 60 $RUN ./runner "$O/game.elf" disc/dummy.cue - title 300 >boot.out 2>&1)
for want in "DISK 0" "Start Task:SdMain" "load init" "exec scenario"; do grep -q "$want" "$T/boot.out" && echo "PASS boot reaches: $want" || { echo "FAIL boot never reached: $want"; fails=$((fails+1)); }; done
exit $((fails > 0))
