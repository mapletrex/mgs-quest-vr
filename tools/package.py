#!/usr/bin/env python3
"""Put a privately built game part into the app shell and sign it: package.py SHELL.apk game.elf KEYSTORE OUT.apk
The result contains game code. It is for the owner of the discs only: never upload or share it."""
import os, subprocess, sys, tempfile, zipfile
shell, game, key, out = sys.argv[1:5]; tmp = tempfile.mkdtemp(); raw = tmp + "/raw.apk"; al = tmp + "/aligned.apk"
elf = open(game, "rb").read(); assert elf[:4] == b"\x7fELF" and elf[-4:] == b"MOVE", "not a finished game image"
with zipfile.ZipFile(shell) as i, zipfile.ZipFile(raw, "w") as o:
    for e in i.infolist():
        if e.filename.startswith("META-INF/") and e.filename.endswith((".SF", ".RSA", ".MF")) or e.filename == "assets/game.elf": continue
        o.writestr(e, i.read(e), e.compress_type)
    o.writestr("assets/game.elf", elf, zipfile.ZIP_DEFLATED)
if not os.path.exists(key):
    os.makedirs(os.path.dirname(os.path.abspath(key)), exist_ok=True)
    subprocess.run(["keytool", "-genkeypair", "-keystore", key, "-storepass", "android", "-keypass", "android", "-alias", "snakevr", "-dname", "CN=Snake VR private build", "-keyalg", "RSA", "-keysize", "2048", "-validity", "20000"], check=True, capture_output=True)
subprocess.run(["zipalign", "-f", "-p", "4", raw, al], check=True)
subprocess.run(["apksigner", "sign", "--ks", key, "--ks-pass", "pass:android", "--ks-key-alias", "snakevr", "--v2-signing-enabled", "true", "--v3-signing-enabled", "true", "--min-sdk-version", "28", "--out", out, al], check=True)
print(subprocess.run(["apksigner", "verify", "--verbose", "--min-sdk-version", "28", out], capture_output=True, text=True).stdout.splitlines()[:4], os.path.getsize(out))
