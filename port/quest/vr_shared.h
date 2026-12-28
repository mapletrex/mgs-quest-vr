/* Data passed between the game image (32-bit pointers) and the app each game tick.
 * World units are the game's own: 1 unit = 1 mm, Y up, right-handed. Angles: 4096 = full turn, 0 = +Z, 1024 = +X. */
#ifndef VR_SHARED_H
#define VR_SHARED_H
#include <stdint.h>
enum { VR_STAND, VR_SQUAT, VR_GROUND };
enum {                                                   /* VrScene.flags */
    VR_PLAYER = 1, VR_FIRST_PERSON = 2, VR_ALERT = 4, VR_AIMING = 8, VR_INTRUDE = 16, VR_PAD_OFF = 32,
    VR_BOX = 64, VR_CLIMB = 128, VR_ON_WALL = 256, VR_NVG = 512, VR_THERMAL = 1024, VR_MENU = 2048, VR_GAME_OVER = 4096, VR_RELEASE_FIRE = 8192,
    VR_RADAR_MAP = 16384, VR_RADAR_ON = 32768, VR_LOADING = 65536,
    VR_FREE = 131072, VR_HOLDING = 262144, VR_CODEC = 524288, VR_SCENE = 1048576 };     /* you move him directly / he holds a guard / Codec open / cutscene */
enum { ASK_ACTION = 1, ASK_KNOCK = 2, ASK_GRAB = 4, ASK_CALL = 8, ASK_VENT = 16, ASK_EMPTY = 32, ASK_DETONATE = 64, ASK_HEAL = 128, ASK_GAS = 256, ASK_LADDER = 512, ASK_RELOADING = 1024 };   /* VrScene.ask: what can be done right now */
enum { PART_PLAYER = 1, PART_RIGHT_HAND = 2, PART_OTHER_HELD = 4, PART_BOTH_FACES = 8 };   /* VrPart.flags */
typedef struct {                                          /* one of Snake's arms, as pieces of his model; -1: unknown */
    int32_t upper, fore, hand; float shoulder[3], elbow[3], wrist[3], palm[3], thick;     /* where each joint sits in the piece above it (mm); palm in the hand piece; thick: half the forearm's width */
} VrArm;
typedef struct {                                          /* one rigid piece of a model */
    uint32_t object, piece;                               /* stable identity for smoothing between ticks */
    float m[12];                                          /* row-major 3x4: local to world */
    int32_t raise; uint32_t flags;
} VrPart;
typedef struct { int16_t x, y, z; uint16_t part; uint8_t u, v, r, g, b, pad; } VrVertex;   /* 14 bytes */
typedef struct { VrVertex v[4]; uint16_t tpage, clut; uint8_t code, flags; uint16_t owner; } VrQuad;   /* v order: 0 1 / 2 3; owner: the part this face belongs to */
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
    float granted[2];                                     /* how much of the step you asked for the game allowed */
    float run_speed;                                      /* mm per tick his own running covers; 0 until seen */
    uint32_t ask, player_object; VrArm arm[2], leg[2]; int32_t torso, neck, head_piece; float neck_at[3], head_at[3]; int32_t root_turn; int32_t ceiling; int32_t other[4];      /* other: nearest person, filled in by test builds only */   /* ceiling: height of what is overhead, 32000 if nothing */   /* arms and legs: left, right; root_turn: his heading this tick */
    float hand[12];                                       /* where the held item was this tick */
    float fog_start, fog_range;                           /* metres; range 0: no fog */
    int32_t background[3]; char stage[12];
} VrScene;
typedef struct {                                          /* app to game, sampled at the start of a tick */
    uint32_t enabled;
    uint32_t buttons;                                     /* PlayStation button bits, first person only */
    int32_t heading;                                      /* where his body faces: 0..4095 */
    int32_t push;                                         /* -1 or the way the stick is pushed, in world angle */
    float step[2];                                        /* the step you want this tick (stick and real walking), mm */
    uint32_t running;                                     /* fast enough for footsteps */
    uint32_t stance;                                      /* wanted: 0 stand, 1 crouch, 2 lie */
    uint32_t fire;                                        /* letting go of the button now is a shot, not just lowering the weapon */
    uint32_t hand_valid; float hand[12];                  /* the weapon hand in the game's hand-bone convention */
    float head[12]; int32_t head_dir;                     /* your eyes: local (x right, y down, z forward) to world */
    float throw_velocity[3], throw_from[3];               /* the hand at the moment it let go: world units per tick, and where */
    uint32_t strike; float strike_at[3], strike_dir[3];   /* a real tap (1) or punch (2) with either fist */
    uint32_t original;                                    /* let the game's own running move him */
    uint32_t unstick;                                     /* put him back on the last good ground */
    uint32_t second_port;                                 /* controller in port 2 */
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
