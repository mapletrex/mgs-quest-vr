#!/usr/bin/env python3
"""Make a tiny PS1-format disc image with NO game data, laid out the way the game expects.
It lets the disc reader, scheduler and frame loop be tested without a real disc. Usage: dummy_disc.py OUT_DIR"""
import os, struct, sys
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
S = 2048
both16 = lambda v: struct.pack("<H", v) + struct.pack(">H", v)
both32 = lambda v: struct.pack("<I", v) + struct.pack(">I", v)
def record(name, lba, size, folder=False, xa=True):
    n = name.encode("latin-1"); body = bytes([0]) + both32(lba) + both32(size) + bytes([99, 5, 7, 0, 0, 0, 0]) + bytes([2 if folder else 0, 0, 0]) + both16(1) + bytes([len(n)]) + n
    if len(n) % 2 == 0: body += b"\0"
    if xa: body += struct.pack(">HHH2sB5x", 0, 0, 0x8D55 if folder else 0x0D55, b"XA", 0)
    return bytes([len(body) + 1]) + body
SCRIPT = struct.pack(">I", 4) + bytes(4) + struct.pack(">I", 4) + b"\x40\0\0\0" + struct.pack(">I", 0) + bytes(16)   # an empty level script
def stage():                                              # one header sector (file list), then the script
    tags = struct.pack("<HBBi", 0xEA54, ord("c"), ord("g"), 0) + struct.pack("<HBBi", 0, ord("c"), 255, len(SCRIPT)) + struct.pack("<HBBi", 0, 0, 0, 0)
    return (struct.pack("<BBh", 1, 0, 2) + tags).ljust(S, b"\0") + SCRIPT.ljust(S, b"\0")
names = [b"init", b"title", b"s00a"]
table = b"".join(n.ljust(8, b"\0") + struct.pack("<I", 1 + 2 * i) for i, n in enumerate(names))
exe = b"PS-X EXE" + bytes(20) + struct.pack("<I", S)
files = {"BRF.DAT;1": b"", "DEMO.DAT;1": b"", "FACE.DAT;1": b"", "RADIO.DAT;1": b"", "SLPM_862.47;1": exe.ljust(2 * S, b"\0"),
         "STAGE.DIR;1": (struct.pack("<I", len(table)) + table).ljust(S, b"\0") + b"".join(stage() for _ in names), "VOX.DAT;1": b"", "ZMOVIE.STR;1": bytes(S)}
cnf = b"BOOT = cdrom:\\MGS\\SLPM_862.47;1\r\nTCB = 4\r\nEVENT = 16\r\nSTACK = 801FFFF0\r\n"
sectors = {}; at = 24
place = {}
for n, d in files.items():
    d = d or bytes(S); place[n] = (at, len(d))
    for i in range(0, len(d), S): sectors[at] = d[i:i + S]; at += 1
root, mgs, sysc = 22, 23, 21
sectors[sysc] = cnf
sectors[root] = record("\0", root, S, True) + record("\1", root, S, True) + record("MGS", mgs, S, True) + record("SYSTEM.CNF;1", sysc, len(cnf))
sectors[mgs] = record("\0", mgs, S, True) + record("\1", root, S, True) + b"".join(record(n, *place[n]) for n in sorted(files))
total = at + 150
pvd = bytearray(S); pvd[0:8] = b"\1CD001\1\0"; pvd[8:40] = b"PLAYSTATION".ljust(32); pvd[40:72] = b"DUMMY".ljust(32); pvd[80:88] = both32(total)
pvd[120:124] = both16(1); pvd[124:128] = both16(1); pvd[128:132] = both16(S); pvd[132:140] = both32(22); pvd[140:144] = struct.pack("<I", 18); pvd[148:152] = struct.pack(">I", 19)
r = record("\0", root, S, True, False); pvd[156:156 + len(r)] = r; pvd[881] = 1; pvd[1024:1032] = b"CD-XA001"; sectors[16] = bytes(pvd)
sectors[17] = b"\xffCD001\1"
pt = lambda e: bytes([1, 0]) + struct.pack(e + "IH", root, 1) + b"\0\0" + bytes([3, 0]) + struct.pack(e + "IH", mgs, 1) + b"MGS\0"
sectors[18], sectors[19] = pt("<"), pt(">")
bcd = lambda v: v // 10 * 16 + v % 10
with open(f"{out}/dummy.bin", "wb") as f:
    for i in range(total):
        p = i + 150; sub = bytes([0, 0, 8, 0])
        f.write(b"\0" + b"\xff" * 10 + b"\0" + bytes([bcd(p // 4500), bcd(p // 75 % 60), bcd(p % 75), 2]) + sub * 2 + sectors.get(i, b"").ljust(S, b"\0") + bytes(280))
open(f"{out}/dummy.cue", "w").write('FILE "dummy.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n')
