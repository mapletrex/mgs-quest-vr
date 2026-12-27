#!/usr/bin/env python3
"""Pretend disc images (no game data) for the disc finder checks: make_discs.py dummy.bin OUT_DIR"""
import os, shutil, sys, zipfile
b = open(sys.argv[1], "rb").read(); d = sys.argv[2]; shutil.rmtree(d, ignore_errors=True)
for s in "plain/sub zipped cut nothing broken".split(): os.makedirs(f"{d}/{s}")
def pad(data, mb): return data + bytes((mb << 20) // 2352 * 2352 - len(data))
def save(name, data): open(f"{d}/{name}", "wb").write(data)
one = pad(b, 101); save("plain/Game (Disc 1) (1).bin", one); save("plain/sub/d2.BIN", pad(b.replace(b"SLPM_862.47", b"SLPM_862.48"), 101)); save("plain/vr.bin", pad(b.replace(b"SLPM_862.47", b"SLPM_862.49"), 101)); save("plain/other.bin", bytes(60 << 20))
with zipfile.ZipFile(f"{d}/zipped/discs.zip", "w", zipfile.ZIP_DEFLATED) as z: z.writestr("folder/disc1.bin", one[:40 << 20] + os.urandom(len(one) - (40 << 20))); z.writestr("readme.txt", "hi")
z = open(f"{d}/zipped/discs.zip", "rb").read(); save("cut/half.bin", one[:-100]); save("broken/no-end.zip", z[:-3000]); q = bytearray(z); q[len(q) // 2] ^= 255; save("broken/flipped.zip", q)
