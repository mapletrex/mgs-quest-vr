#!/usr/bin/env python3
"""Emit C test vectors from the hash values recorded in the game's strcode.h comments."""
import re, sys
t = open(sys.argv[1], encoding="utf-8").read()
seen = {}
for v, s in re.findall(r'(0x[0-9a-fA-F]+)\s*//\s*GV_StrCode\(\s*"([^"]+)"\s*\)', t): seen[s] = int(v, 16)
print("static const struct { const char *text; unsigned want; } HASHES[] = {")
for s, v in seen.items(): print('  {"%s", 0x%x},' % ("".join("\\x%02x" % b for b in s.encode("euc_jp")), v))
print("};")
