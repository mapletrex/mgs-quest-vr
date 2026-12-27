# mgs-quest-vr

Early work toward a native VR build on Quest 3. Nothing here is playable yet.

- `app/`: hand-tracking test app
- `port/`, `tools/`: work to compile the decompiled game code for 64-bit ARM

`tools/fetch.sh` downloads the decompiled source at build time and `tools/check_arm64.sh` reports how much of it compiles.
The decompiled code is not copied here (its repository has no licence file), and no game data is included.
Never commit disc images, `third_party/` or `build/`.
