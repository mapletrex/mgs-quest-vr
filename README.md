# mgs-quest-vr

A native, standalone Quest 3 VR version of *Metal Gear Solid: Integral* for people who own the discs: first person, full
head and hand tracking, no emulator. The game's own code runs as arm64; this repository replaces its camera, controls,
drawing, sound output and disc access.

**State:** up to version 0.6 the player was thrown into the air as soon as the first level began. The cause was found with a real disc:
the game reads past the ends of its tables, and the arm64 build had put them in another order (`tools/check_layout.py`). Version 0.7 was
played by a scripted player on the real first level. For 0.8 that player started 130 points of the story, from the dock to the credits, with the
story set as it is at that point, and walked, fought and used the gear there. For 0.8.1 the second half was repeated with the second disc in
(some of its scenes are only there), and the same player fought every boss with the VR weapons or his fists until their life went down.
For 0.8.2, after first word from a real headset, taking weapons and magazines asks for far less precision, the pistol's laser is always on and visible at any distance, and the Codec lists everybody. For 0.8.3 the radar moved from the arm to the corner of the view, and picking gear happens in slow motion. For 0.9 time stretches when a guard spots you, and the two fist fights can be fought with bare hands.

No game code or data is stored here or in the releases. The app shell published by CI cannot play anything by itself.

## In the headset
You move, and the character moves with you: at once, in any direction, at the headset's full rate. The game's animations no
longer steer. Its walls, guards' hearing and running speed still count.

| | Right-handed (swap sides for left-handed) |
|---|---|
| Left stick | Walk. A soft push is silent, all the way is a run |
| Right stick | Turn. Down (or press it in): crouch, down again: lie down. Up: get up |
| Right trigger | Shoot, throw, place, punch. Resting a finger on it raises the pistol |
| A | Use what is in front of you, climb, knock, set off charges |
| B / Y | Tap: open weapons / items, pick with either stick, tap again to take. Hold: put away and back |
| X | Codec (or hand to ear and trigger) |
| Grips | Grab a guard who is within reach; squeeze again to choke |
| Menu | Tap: pause. Hold: options |

- **Reload by hand:** grab the magazine under the gun, pull it out, take a new one from your hip, push it in. Roughly will do: the hand only has to be near, and a new magazine finds the well by itself. Or press A when it is empty, or switch it to automatic.
- **Gear on your body:** pistol at the hip, long gun over the shoulder, grenades and mines on the chest strap, items on the other side; bring a ration to your mouth, goggles to your eyes, a box over your head. Everything is the game's own model.
- **Laser:** on whenever the pistol is in your hand, equally bright at any distance, with a dot where it ends. Bullets of the pistol and the FAMAS fly 60 m instead of 10 and hit where it points.
- **Spotted:** the moment a guard sees you the world slows to a fraction of its speed for about four seconds while your hands and head stay at full speed. Colour drains from everything but him, you feel and see on which side he is, and if you shoot him, knock him down or grab him before the time is up, nobody ever hears about it. Shots and blows cost some of that time. An option raises the alarm at once instead.
- **Bare hands:** at the start of the fight with the Ninja and of the last fight you can lay the controllers down. Fists up and you go for him (far away: where you look), punch as hard and fast as you like, hands before your face block, a step or a lean moves you, hands down and the fight waits. Lose sight of your hands and the game holds until they are back; pick a controller up and it goes on with that. Needs hand tracking allowed in the headset's settings. An option turns the offer off.
- **Hands** open and close with yours: the fingers of the game's own model follow grip and trigger, or your real fingers.
- **Codec:** pull the stick down for the list. It shows every frequency there is; the game itself only writes people in once you have talked to them (an option brings that back).
- **Scopes:** hold the PSG1's scope to your eye, other hand on the barrel. The Stinger's marks lie on what you really see.
- **Rappel, jeep, torture and the last fight** are first person too, with controls of their own. Lift buttons are pressed with a finger.
- **By hand:** crouch, lie down, lean and step for real; punch (the third in a row knocks him down); rap on walls; swing to throw. The FAMAS steadies with your second hand.
- **Your arms are the game's own model**, read from your disc, with each palm on the middle of yours and the elbows worked out from there. The body is under you too (optional).
- **Labels** beside each controller say what every button does at that moment, a prompt says what you can do where you stand, and a short walkthrough teaches the basics. All of it can be switched off.
- **Radar** in the top right corner of your view, as a round dial that turns with you: up is where you look. Left corner, wrist, the floating display and its size are in the options.
- **Slow motion:** while the weapon or item list is open the world crawls on at a tenth of its speed, smoothly, instead of standing still, and sounds as if from the next room. The radar stays. An option brings the full stop back.
- **Big screen** for movies, cutscenes, Codec, the Nikita's missile, binoculars and camera (they follow your head).
- **Controllers** on the menu screens look like yours, with the name of every button on it.
- **Walking: Original** in the options lets the old game move him instead. **Problem report** shows what went wrong lately.
- **Unstick me** in the options goes back to where you stood a few seconds ago.
- Files live in `/sdcard/MGSVR`: `saves/`, `settings.txt`, `log.txt`.

Discs: put `Disc 1 .bin` and `Disc 2 .bin` (SLPM-86247 and SLPM-86248), unpacked or zipped, in the headset's Download folder.

## Where things are
| Path | What |
|---|---|
| `port/quest/image/` | Runs inside the game: start-up, system calls, scene capture and VR hooks (`vr.c`), gear (`gear.c`, `props.c`), lift buttons (`panel.c`), sky (`sky.c`) |
| `port/quest/host/` | Loads the game part anywhere below 4 GB; test runner |
| `port/quest/vr/` | Drawing (`world`, `gpu2d`, `view`), movement and controls (`rig`), tracked hands without controllers (`bare`), magazines and holsters (`hands`), arms and body (`body`), button hints (`guide`), options, disc finder |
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
- `PLAY=tour TOUR=file.txt build/runner build/image/game.elf disc1.cue disc2.cue s00a FRAMES` walks a list of steps (`go x z`, `stance 2`, `weapon 0`,
  `goal s01a`) through a real level with your own discs. `VR_TRACE=1` prints a line per tick, `VR_BOUNDS=1` names every read past the end of a table.
- `tools/fake_headset.sh` builds the unmodified app against a pretend OpenXR headset.
- `tools/run_unit_tests.py` runs Re:Integral's tests on arm64, with `GPU_ROOT` against this 2D renderer.
- `port/quest/test/unit.cpp` checks movement, controls, arms, hints, options and the disc finder.

Never commit disc images, `third_party/`, `build/`, or a packaged app. Credits: [THIRD_PARTY.md](THIRD_PARTY.md).
