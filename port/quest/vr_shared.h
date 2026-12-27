/* Data passed between the game image (32-bit pointers) and the app each game tick.
 * World units are the game's own: 1 unit = 1 mm, Y up, right-handed. Angles: 4096 = full turn, 0 = +Z, 1024 = +X. */
#ifndef VR_SHARED_H
#define VR_SHARED_H
#include <stdint.h>
enum { VR_STAND, VR_SQUAT, VR_GROUND };
enum {                                                   /* VrScene.flags */
    VR_PLAYER = 1, VR_FIRST_PERSON = 2, VR_ALERT = 4, VR_AIMING = 8, VR_INTRUDE = 16, VR_PAD_OFF = 32,
    VR_BOX = 64, VR_CLIMB = 128, VR_ON_WALL = 256, VR_NVG = 512, VR_THERMAL = 1024, VR_MENU = 2048, VR_GAME_OVER = 4096, VR_RELEASE_FIRE = 8192,
    VR_RADAR_MAP = 16384, VR_RADAR_ON = 32768, VR_LOADING = 65536 };               /* the radar shows its map (not an alert or jamming) / anything at all */
enum { PART_PLAYER = 1, PART_RIGHT_HAND = 2, PART_OTHER_HELD = 4, PART_BOTH_FACES = 8 };   /* VrPart.flags */
typedef struct {                                          /* one rigid piece of a model */
    uint32_t object, piece;                               /* stable identity for smoothing between ticks */
    float m[12];                                          /* row-major 3x4: local to world */
    int32_t raise; uint32_t flags;
} VrPart;
typedef struct { int16_t x, y, z; uint16_t part; uint8_t u, v, r, g, b, pad; } VrVertex;   /* 14 bytes */
typedef struct { VrVertex v[4]; uint16_t tpage, clut; uint8_t code, flags; uint16_t pad; } VrQuad;   /* v order: 0 1 / 2 3 */
typedef struct {                                          /* effects: already in world space */
    float p[4][3]; uint8_t uv[4][2], rgb[4][3]; uint16_t tpage, clut; uint8_t code, textured; int16_t raise;
    float half_width;                                     /* > 0: beam from p[0] to p[1], mm */
    float size[2], offset[2];                             /* billboard at p[0], mm, when size is nonzero */
    uint32_t object, on_hand;                             /* on_hand: moves with the item in the right hand */
} VrEffect;
typedef struct {
    uint32_t magic, tick, flags;
    uint32_t n_parts, n_quads, n_effects, parts, quads, effects;   /* low addresses */
    float camera[12]; int32_t screen;                     /* native camera: local (x right, y down, z forward) to world */
    int32_t player[3], foot, facing, stance, weapon, item, ammo, magazine, life, life_max;
    int32_t granted[2];                                   /* how much of the last room-scale step the game allowed */
    float hand[12];                                       /* where the held item was this tick */
    float fog_start, fog_range;                           /* metres; range 0: no fog */
    int32_t background[3]; char stage[12];
} VrScene;
typedef struct {                                          /* app to game, sampled at the start of a tick */
    uint32_t enabled;
    int32_t move;                                         /* -1 or heading of the stick in world angle */
    int32_t body;                                         /* -1 or heading the body should face when standing still */
    int32_t room[2];                                      /* requested physical step, world units */
    int32_t glide[2];                                     /* stick step while the weapon is raised */
    uint32_t fire;                                        /* letting go of the button now is a shot, not just lowering the weapon */
    uint32_t hand_valid; float hand[12];                  /* held-item matrix in the game's hand-bone convention */
    float head[12]; int32_t head_dir;                     /* your eyes: local (x right, y down, z forward) to world */
    float throw_velocity[3], throw_from[3];                /* the hand at the moment it let go: world units per tick, and where */
    uint32_t steer;                                       /* scope and launcher views follow the hand */
    int32_t steer_yaw, steer_pitch;
} VrInput;
#ifdef __cplusplus
extern "C" {
#endif
void host_vr_input(VrInput *out);
void host_vr_scene(const VrScene *scene);
#ifdef __cplusplus
}
#endif
#endif
