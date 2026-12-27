# mgs-quest-vr

Early work toward a native VR build on Quest 3. Nothing here is playable yet.

- `app/`: hand-tracking test app
- `tools/fetch.sh`: downloads the decompiled source (pinned version)
- `tools/build_game.sh`: compiles all game code for arm64
- `tools/link_game.sh s00a`: links the main program with one level (`s00a` is the Dock)
- `tools/selftest.sh`: runs pieces of the game code and checks the results
- `port/host/`: the 64-bit side: loads the game and will supply graphics, sound, disc and input
- `port/runtime/`: small C library that lives inside the game image

## How it works
PS1 code and data assume 32-bit pointers. The game is compiled as arm64 instructions with 32-bit pointers (ILP32),
linked at a fixed address below 4 GB, and loaded by a normal 64-bit app. PS1 system calls become stubs that jump to the app.
Loading at that address is tested under emulation only, not yet on a Quest.

The decompiled code is not copied here (its repository has no licence file), and no game data is included.
Never commit disc images, `third_party/` or `build/`, and do not publish builds that contain game code.
