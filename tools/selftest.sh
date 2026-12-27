#!/bin/bash
# Run game code under an arm64 emulator (or natively on arm64) and check it.
set -euo pipefail
cd "$(dirname "$0")/.."; T=build/selftest; mkdir -p $T
python3 tools/gen_hash_tests.py third_party/mgs_reversing/source/include/strcode.h > $T/hash_tests.h
aarch64-linux-gnu-gcc -O1 -g -Wall -static -I$T port/host/game_image.c port/host/selftest.c -o $T/selftest
RUN=; [ "$(uname -m)" = aarch64 ] || RUN=qemu-aarch64
$RUN $T/selftest "${1:-build/game_s00a.elf}"
