# mgs-quest-vr

A native, standalone Quest 3 VR version of *Metal Gear Solid: Integral* for people who own the discs: first person, full
head and hand tracking, no emulator. The game's own code runs as arm64; this repository replaces its camera, controls,
drawing, sound output and disc access.

**State:** the whole app runs from start to play in tests with a pretend headset and a made-up level (see *Tests*).
It has not yet been run on a real Quest or with a real disc.

No game code or data is stored here or in the releases. The app shell published by CI cannot play anything by itself.

## In the headset
- **First person** whenever you control Snake. Your real steps move him through the game's own collision checks.
- **Weapons follow your hand.** Rest a finger on the trigger to raise the pistol and its laser, pull to shoot. Grenades fly as you throw them. The FAMAS steadies with your second hand.
- **Real gestures:** crouch, punch, hand to ear for the Codec. The radar is a dial on your wrist and lines up with the world.
- **Big screen** for movies, cutscenes, Codec, scopes, and the scenes with controls of their own (rappel, jeep, torture, last fight).
- Hold **Menu** for options and the list of controls. Files live in `/sdcard/MGSVR`: `saves/`, `settings.txt`, `log.txt`.

Discs: put `Disc 1 .bin` and `Disc 2 .bin` (SLPM-86247 and SLPM-86248), unpacked or zipped, in the headset's Download folder.

## Where things are
| Path | What |
|---|---|
| `port/quest/image/` | Runs inside the game: start-up, system calls, scene capture and VR hooks (`vr.c`) |
| `port/quest/host/` | Loads the game part anywhere below 4 GB; test runner |
| `port/quest/vr/` | Drawing (`world`, `gpu2d`, `view`), head and hand control (`rig`), options, disc finder |
| `port/quest/app/` | The Android/OpenXR app |
| `port/quest/test/` | Made-up levels, scripted player, pretend headset, unit checks |
| `app/`, `port/host`, `port/runtime`, `tools/build_game.sh` | Earlier experiments: hand-tracking test and first arm64 build |

## Building the game part (private)
Needs a [Re:Integral](https://github.com/Drommedhar/mgs-reintegral) checkout with its vendored sources, the output of its
`generate_sources.py`, a 32-bit-pointer build of picolibc, and `gcc-aarch64-linux-gnu`.

    tools/build_image.sh REINTEGRAL GENERATED PICOLIBC build/image
    tools/package.py shell.apk build/image/game.elf my.jks "Snake VR.apk"     # contains game code: keep it to yourself

## How it works
PS1 code and data assume 32-bit pointers, so the game is compiled as arm64 with 32-bit pointers (ILP32) and loaded into a
normal 64-bit app. It runs on its own thread and graphics context 30 times a second and hands over its live 3D scene. The
headset side draws that scene at 90 pictures a second, blending between ticks, with your hands at full speed. Its 2D output goes
through a pixel-exact PS1 video chip replacement and becomes the status display or the big screen.

## Tests
- `VR_TEST_SCENE=1 tools/build_image.sh ...` adds levels with no game data that run the real Snake, weapon and collision code.
- `port/quest/test/script.cpp` plays them (walk, shoot, crouch, throw...); `replay.cpp` draws the result to pictures.
- `tools/fake_headset.sh` builds the unmodified app against a pretend OpenXR headset.
- `tools/run_unit_tests.py` runs Re:Integral's tests on arm64, with `GPU_ROOT` against this 2D renderer.
- `port/quest/test/unit.cpp` checks movement math, options and the disc finder.

Never commit disc images, `third_party/`, `build/`, or a packaged app. Credits: [THIRD_PARTY.md](THIRD_PARTY.md).
