#!/bin/bash
# Builds the whole app for desktop arm64 against the pretend headset. usage: fake_headset.sh OPENXR_INCLUDE ARM64_ROOT OUT
set -e; cd "$(dirname "$0")/.."; X="$1"; R="$2"; O="$3"; Q=port/quest; L=$R/usr/lib/aarch64-linux-gnu; mkdir -p "$O"
D="${DEPS:-/tmp/dep}"      # checkouts of cgltf and basis_universal
F="-O1 -I$D/cgltf -I$D/basis_universal/transcoder -g -DHOST_APP=1 -I$Q/test/fake -I$X -idirafter $R/usr/include -idirafter $R/usr/include/aarch64-linux-gnu"
for f in $Q/host/image.c $Q/host/posix.c $D/basis_universal/zstd/zstddeclib.c; do aarch64-linux-gnu-gcc $F -c $f -o $O/$(basename $f .c).o; done
for f in $Q/app/src/main/cpp/{main,game}.cpp $Q/vr/{gpu2d,world,rig,view,text,menu,guide,body,controller,discs}.cpp $D/basis_universal/transcoder/basisu_transcoder.cpp $Q/test/fake/headset.cpp; do echo $f; done | xargs -P 2 -I{} sh -c 'aarch64-linux-gnu-g++ -std=c++17 -Wall -Wno-misleading-indentation '"$F"' -c {} -o '"$O"'/$(basename {} .cpp).o'
aarch64-linux-gnu-g++ $O/*.o -o $O/app $L/libEGL.so.1 $L/libGLESv2.so.2 $L/libz.so.1 -Wl,-rpath-link,$L -lpthread
