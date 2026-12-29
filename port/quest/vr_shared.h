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
    VR_FREE = 131072, VR_HOLDING = 262144, VR_CODEC = 524288, VR_SCENE = 1048576, VR_WEAPONS = 2097152, VR_ITEMS = 4194304, VR_PANEL = 8388608, VR_RIDE = 16777216, VR_CARD = 33554432, VR_CONTACTS = 67108864, VR_SLOW = 134217728, VR_MOMENT = 268435456 };     /* you move him directly / he holds a guard / Codec open / cutscene / he may change weapons, items now / choosing a floor at an elevator panel / the game moves him: see ride / saving or loading / the list of Codec contacts / slow motion behind a list / a guard has just seen you */
enum { RIDE_NONE, RIDE_ROPE, RIDE_JEEP, RIDE_FIGHT, RIDE_TABLE };         /* VrScene.ride: down the tower on a rope, at the gun of the jeep, the last fight, strapped to the table. He has other controls there. */
enum { DUEL_NONE, DUEL_NINJA, DUEL_LAST };                                   /* VrScene.duel */
enum { SCOPE_NONE, SCOPE_RIFLE, SCOPE_LAUNCHER };                             /* VrScene.scope: aiming with the sniper rifle or the Stinger, from his own eyes */
enum { ASK_ACTION = 1, ASK_KNOCK = 2, ASK_GRAB = 4, ASK_CALL = 8, ASK_VENT = 16, ASK_EMPTY = 32, ASK_DETONATE = 64, ASK_HEAL = 128, ASK_GAS = 256, ASK_LADDER = 512, ASK_RELOADING = 1024, ASK_TOUCH_LEFT = 2048, ASK_TOUCH_RIGHT = 4096, ASK_PORT = 8192 };   /* VrScene.ask: what can be done right now */
enum { PART_PLAYER = 1, PART_RIGHT_HAND = 2, PART_OTHER_HELD = 4, PART_BOTH_FACES = 8, PART_PROP = 16, PART_FINGERS = 32 };   /* VrPart.flags */
/* Things the app places itself, drawn with the game's own models. Slots: where they are used; models: what they show. */
enum { PROP_MAG_HAND, PROP_MAG_GUN, PROP_MAG_POUCH, PROP_MAG_FALL, PROP_HIP, PROP_BACK, PROP_BELT, PROP_ITEM, PROP_HELD, PROPS };
enum { MODEL_NONE, MODEL_MAGAZINE, MODEL_MAGAZINE_LONG, MODEL_SOCOM, MODEL_FAMAS, MODEL_RIFLE, MODEL_NIKITA, MODEL_STINGER, MODEL_GRENADE, MODEL_CANISTER, MODEL_CLAYMORE, MODEL_C4, MODEL_GOGGLES, MODEL_MASK, MODEL_CIGAR, MODEL_PACK, MODEL_CRATE, MODEL_SILENCER, MODEL_BANDANA, MODELS };
enum { MAG_NOTHING, MAG_OUT, MAG_IN_NEW, MAG_IN_SAME };                                      /* VrInput.mag: what your hands did with the magazine */
/* Where a magazine sits, in the space of the hand that holds the gun (mm; -Y along the barrel, Z up). y0..z1: the faces of the rifle's model that are its magazine. */
typedef struct { float mouth_y, mouth_z, axis_y, axis_z, length, rail; short y0, y1, z0, z1; } VrSeat;
enum { VR_SEAT_SOCOM, VR_SEAT_FAMAS, VR_SEAT_MP5 };
static const VrSeat VR_SEATS[3] = {{-81.1f, 30.6f, 0.347f, -0.938f, 78, 62, 0, 0, 0, 0}, {64, 35, 0.042f, -0.999f, 96, 70, 30, 98, -66, 38}, {-196.5f, 64, -0.390f, -0.921f, 150, 85, -273, -182, -85, 81}};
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
typedef struct { uint32_t body, gun; float at[3]; int32_t down; } VrSpotter;      /* a guard who has seen you and told nobody yet: his models, his head (mm), and whether he is out of it */
typedef struct {
    uint32_t magic, tick, flags;
    uint32_t n_parts, n_quads, n_effects, parts, quads, effects;   /* low addresses */
    float camera[12]; int32_t screen;                     /* native camera: local (x right, y down, z forward) to world */
    int32_t player[3], foot, facing, stance, weapon, item, ammo, magazine, life, life_max;
    int32_t ahead, still;                                 /* slow motion: ticks until the world moves again (1: every tick), and whether it stood still in this one */
    float moment; int32_t spotters; VrSpotter spotter[4]; /* while VR_MOMENT: how much of the time is left, 1..0, and who saw you */
    float granted[2];                                     /* how much of the step you asked for the game allowed */
    float run_speed;                                      /* mm per tick his own running covers; 0 until seen */
    uint32_t ask, player_object; VrArm arm[2], leg[2]; int32_t torso, neck, head_piece; float neck_at[3], head_at[3]; int32_t root_turn;      /* arms and legs: left, right; root_turn: his heading this tick */
    int32_t ride, carrier;                                /* carrier: heading of what carries you (the jeep), turns you with it */
    int32_t ceiling;                                      /* height of what is overhead, 32000 if nothing */
    int32_t other[4];                                     /* nearest person, filled in by test builds only */
    int16_t weapons[10], items[24];                       /* rounds or pieces left; weapons -1, items 0: not yours; -2: cannot be used right now */
    int32_t gun, mag_size, mag_out, spare;                /* gun: which VR_SEATS, -1 none; mag_out: no magazine in it; spare: rounds left beside those in the gun */
    int32_t prop_model[PROPS]; int16_t prop_lo[PROPS][3], prop_hi[PROPS][3];      /* what was drawn and how big it is */
    float hand[12];                                       /* where the held item was this tick */
    int32_t beam; float beam_at[3], beam_normal[3];       /* pistol in hand: where its bullet would be stopped by a wall or floor, 0 if by nothing */
    float fog_start, fog_range;                           /* metres; range 0: no fog */
    int32_t duel; float foe[3];                           /* a fight man to man: 0 none, DUEL_*; where he stands (mm) */
    int32_t scope; float zoom, sway[2];                   /* zoom: 320 is the plain view; sway: how his unsteady hands turn the aim (yaw, pitch, 4096 units) */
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
    int16_t prop[PROPS];                                  /* models wanted this tick */
    uint32_t finger_on[2]; float finger[2][3];            /* both index fingertips, world */
    uint32_t ride;                                        /* rope, jeep and last fight from his own eyes too */
    float barrel[2];                                      /* where a scoped weapon points: heading, and down; 4096 a turn */
    uint32_t scope_by_hand;                               /* sniper rifle and Stinger are aimed like the real thing, not on the big screen */
    uint32_t all_contacts;                                /* the list of Codec frequencies shows every one there is */
    uint32_t round_radar;                                 /* the radar has a dial of its own */
    uint32_t slow;                                        /* the world crawls on while a weapon or item is picked, instead of standing still */
    uint32_t moment;                                      /* being seen by a guard stretches time until he calls it in */
    uint32_t guard;                                       /* both fists up before your face: blows do less */
    uint32_t hurry;                                       /* your hands are at something the world must not be late for: 1 now, 2 at half speed */
    uint32_t by_hand, mag, mag_gone;                      /* reloading is done by hand; what just happened to the magazine; do not draw the one that is part of the rifle */
    int32_t set_weapon, set_item, use_item;               /* taken from or put back on the body: -2 no change, -1 nothing; use_item: eaten or swallowed, -1 none */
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
