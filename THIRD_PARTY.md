# Other people's work used here

| What | Used for | Licence |
|---|---|---|
| [Re:Integral](https://github.com/Drommedhar/mgs-reintegral) by Drommedhar | The PC port this builds on. `port/quest/image/{start,transport,threads}.c` follow its start-up order, presentation messages and fibre rules. | MIT for its own code. The recovered game code it works with is not covered. |
| [FoxdieTeam's mgs_reversing](https://github.com/FoxdieTeam/mgs_reversing) | The decompiled game. Fetched when building, never stored here. | No licence. It is not redistributed here. |
| [PsyZ](https://github.com/Xeeynamo/psyz) | PlayStation library replacement. `port/quest/vr/gpu2d.cpp` follows the pixel rules in its shader, so that one file is under the MPL 2.0. | MPL 2.0 |
| [picolibc](https://github.com/picolibc/picolibc) | C library inside the game image | BSD-style |
| [SDL](https://github.com/libsdl-org/SDL) | Headers only | zlib |
| [OpenXR loader](https://github.com/KhronosGroup/OpenXR-SDK) | Headset access | Apache 2.0 |
| [DejaVu Sans Mono](https://dejavu-fonts.github.io) | Letters in the app's own menus (`port/quest/vr/font.inc`) | Bitstream Vera / DejaVu licence |

Metal Gear Solid is © Konami. No game code or data is stored in this repository or in its releases. You need your own copy of the game.

Controller models: `port/quest/app/src/main/assets/controllers` from [WebXR Input Profiles](https://github.com/immersive-web/webxr-input-profiles) (MIT, licence beside the files).

Fetched while the app is built, not stored here: [cgltf](https://github.com/jkuhlmann/cgltf) (MIT) and [stb_image](https://github.com/nothings/stb) (MIT or public domain), which read those models.
