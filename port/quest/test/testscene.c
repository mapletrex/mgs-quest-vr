/* An original little test level, drawn through the game's real graphics code. Only linked into test images.
 * It contains no game data: a tiled room, crates, a jointed figure, a held item, effects and an overlay. */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include "mgstype.h"
#include "game/game.h"
#include "include/linkvar.h"
#include "libdg/libdg.h"
#include "libgv/libgv.h"
#include "libhzd/libhzd.h"
#include "libgcl/libgcl.h"
#include "strcode.h"
#include "fmt_mot.h"
#include "mgs_video.h"
#include "mgs_radar.h"
extern int DG_LoadInitKmd(void *, int);
extern int DG_CurrentGroupID;
static OBJECT body; static CONTROL ctrl; static MAP map; static SVECTOR rots[24]; static int started, tick;
static MATRIX light[2] = {{{{2400, -2800, 1200}, {0, 0, 0}, {0, 0, 0}}, {90, 90, 110}}, {{{3000, 0, 0}, {2900, 0, 0}, {2600, 0, 0}}, {0, 0, 0}}};
/* 4- and 8-bit textures with palettes */
static void Texture(int id, int x, int y, int depth8, int r, int g, int b, int kind) {
    static u_short px[64 * 64], pal[256]; RECT t = {x, y, depth8 ? 32 : 16, 64}, c = {0, 480 + (id & 15), depth8 ? 256 : 16, 1}; int n = depth8 ? 256 : 16;
    for (int i = 0; i < n; i++) { int l = 6 + i * 25 / n; pal[i] = (r * l / 31) | (g * l / 31) << 5 | (b * l / 31) << 10; if (!pal[i] || kind == 2) pal[i] |= 0x8000; }
    if (kind == 2) pal[0] = 0;
    memset(px, 0, sizeof px);
    for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) {
        int edge = u < 2 || v < 2 || u > 61 || v > 61, i = kind == 0 ? (((u >> 4) ^ (v >> 4)) & 1 ? n - 3 : n / 2) - (edge ? n / 3 : 0) : kind == 1 ? n / 2 + ((u * 7 + v * 13) % 5) - (edge || abs(u - v) < 4 ? n / 3 : 0)
            : ((u - 32) * (u - 32) + (v - 32) * (v - 32) < 900 ? n - 1 - ((u - 32) * (u - 32) + (v - 32) * (v - 32)) * (n - 2) / 900 : 0);
        if (depth8) px[v * 32 + u / 2] |= i << (u & 1) * 8; else px[v * 16 + u / 4] |= i << (u & 3) * 4; }
    LoadImage(&t, (u_long *)px); DrawSync(0); LoadImage(&c, (u_long *)pal); DrawSync(0);
    DG_SetTexture(id, depth8, kind == 2 ? 1 : 0, &t, &c, n); }
typedef struct { DG_DEF def; DG_MDL more[18]; } Def;
static char pool[3000000]; static int used; static void *Take(int n) { void *p = pool + used; used += (n + 7) & ~7; if (used > (int)sizeof pool) abort(); return p; }
static void Box(DG_DEF *d, DG_MDL *m, int x0, int y0, int z0, int x1, int y1, int z1, int tex, int inward) {
    static const u_char face[6][4] = {{0, 1, 3, 2}, {5, 4, 6, 7}, {4, 0, 2, 6}, {1, 5, 7, 3}, {4, 5, 1, 0}, {2, 3, 7, 6}};
    SVECTOR *v = Take(8 * sizeof *v); u_char *vi = Take(24), *ni = Take(24), *uv = Take(48); u_short *t = Take(12); SVECTOR *n = Take(8 * sizeof *n);
    for (int i = 0; i < 8; i++) { v[i].vx = i & 1 ? x1 : x0; v[i].vy = i & 2 ? y0 : y1; v[i].vz = i & 4 ? z1 : z0; v[i].pad = -1; n[i].vx = (i & 1 ? 1 : -1) * 2365; n[i].vy = (i & 2 ? -1 : 1) * 2365; n[i].vz = (i & 4 ? 1 : -1) * 2365; n[i].pad = 0; }
    for (int f = 0; f < 6; f++) { t[f] = tex; for (int c = 0; c < 4; c++) { int s = inward ? c : c ^ 1; vi[f * 4 + c] = ni[f * 4 + c] = face[f][s]; uv[f * 8 + c * 2] = c == 1 || c == 2 ? 255 : 0; uv[f * 8 + c * 2 + 1] = c >= 2 ? 255 : 0; } }
    memset(m, 0, sizeof *m); m->n_faces = 6; m->n_verts = 8; m->n_norms = 8; m->parent = -1; m->extend = -1;
    m->lx = x0; m->ly = y0; m->lz = z0; m->ux = x1; m->uy = y1; m->uz = z1;
    m->verts = (void *)((char *)v - (int)d); m->vindices = (void *)((char *)vi - (int)d); m->norms = (void *)((char *)n - (int)d); m->nindices = (void *)((char *)ni - (int)d); m->uvs = (void *)((char *)uv - (int)d); m->texids = (void *)((char *)t - (int)d); }
static DG_DEF *Begin(int n) { Def *d = Take(sizeof *d); memset(d, 0, sizeof *d); d->def.n_models = d->def.n_x_models = n; d->def.lx = d->def.ly = d->def.lz = -9000; d->def.ux = d->def.uy = d->def.uz = 9000; return &d->def; }
static DG_OBJS *Add(DG_DEF *d, int one) { DG_LoadInitKmd(d, 0); DG_OBJS *o = DG_MakeObjs(d, DG_FLAG_TEXT | DG_FLAG_TRANS | DG_FLAG_SHADE | DG_FLAG_BOUND | DG_FLAG_AMBIENT | (one ? DG_FLAG_ONEPIECE : 0), 0);
    if (!o) abort(); o->light = light; DG_QueueObjs(o); return o; }
static SVECTOR quad_pos[4] = {{1200, 1500, 2600}, {1800, 1500, 2600}, {1200, 900, 2600}, {1800, 900, 2600}}, beam_pos[2] = {{0, -215, 32}, {0, -3000, 32}}, glow_pos[1] = {{-1500, 1600, 2800}}; static RECT glow_rect = {200, 200, 400, 400};
static DG_PRIM *Prim(int type, SVECTOR *pos, RECT *r, int tex, int code, int cr, int cg, int cb) {
    DG_PRIM *p = DG_MakePrim(type, 1, 0, pos, r); if (!p) abort(); DG_TEX *t = DG_GetTexture(tex);
    for (int i = 0; i < 2; i++) { POLY_FT4 *k = p->packs[i]; setPolyFT4(k); setSemiTrans(k, code); setRGB0(k, cr, cg, cb); setUVWH(k, t->off_x, t->off_y, 63, 63); k->tpage = t->tpage; k->clut = t->clut; }
    DG_QueuePrim(p); return p; }
static void Overlay(void) {
    static TILE bar[2][2]; TILE *b = bar[GV_Clock]; OT_TYPE *ot = DG_Chanl(1)->ot[GV_Clock];
    setTile(&b[0]); setXY0(&b[0], 16, 16); setWH(&b[0], 120, 8); setRGB0(&b[0], 40, 200, 120); setTile(&b[1]); setXY0(&b[1], 14, 14); setWH(&b[1], 124, 12); setRGB0(&b[1], 20, 30, 28);
    addPrim(ot, &b[0]); addPrim(ot, &b[1]); }
static void Radar(void) {                                  /* background, a mark at -Z (up, red) and at +X (right, blue) */
    static TILE t[2][4]; TILE *b = t[GV_Clock]; OT_TYPE *ot = DG_Chanl(1)->ot[GV_Clock]; static const short r[4][7] = {{267, 40, 4, 4, 240, 240, 240}, {266, 18, 6, 10, 230, 40, 40}, {290, 40, 10, 5, 60, 90, 240}, {235, 16, 69, 52, 0, 40, 30}};
    for (int i = 0; i < 4; i++) { setTile(&b[i]); setXY0(&b[i], r[i][0], r[i][1]); setWH(&b[i], r[i][2], r[i][3]); setRGB0(&b[i], r[i][4], r[i][5], r[i][6]); }
    for (int i = 0; i < 4; i++) addPrim(ot, &b[i]);
    MgsRadarPresent((MgsRadarFrame){.active = 1, .mode = MGS_RADAR_MAP}); }
static DG_OBJS *gun;
extern void s12c_800D497C(int, int), FogSortChanl_800D4E98(DG_CHANL *, int), FogBoundChanl_800D5500(DG_CHANL *, int), FogTransChanl_800D63B0(DG_CHANL *, int), FogShadeChanl_800D6A04(DG_CHANL *, int);
static void Fog(void) { s12c_800D497C(4, 22); DG_SetChanlSystemUnits(DG_BOUND_CHANL, FogBoundChanl_800D5500); DG_SetChanlSystemUnits(DG_TRANS_CHANL, FogTransChanl_800D63B0); DG_SetChanlSystemUnits(DG_SHADE_CHANL, FogShadeChanl_800D6A04); DG_SetChanlSystemUnits(DG_SORT_CHANL, FogSortChanl_800D4E98); }
int VrTestPlayer(void) { return GM_PlayerBody == &body; }
/* Second test: the game's real Snake, weapon and collision code in a made-up room, with a made-up body and motions. */
int vr_test_old; int vr_test_mode, vr_test_weapon = WP_Socom;
extern void GM_SetMap(int, int), GCL_SetCommandLine(char *), HZD_StartDaemon(void); extern void *NewSnake(int, int, int, char **); extern int HZD_LoadInitHzd(void *, int);
static struct { HZD_DEF def; HZD_GRP grp; HZD_SEG wall[14]; HZD_FLR floor[36]; u_char flags[32]; } hazard;
static struct { DG_OAR oar; MOTION_ARCHIVE data[64]; MOTION_TABLE table[400 * 18]; } motions;
static void Cache(const char *name, int kind, void *p) { if (GV_SetCache(GV_CacheID(GV_StrCode(name), kind), p)) printf("[test] cache %s failed\n", name); }
static void Wall(int i, int x0, int z0, int x1, int z1, int h) { HZD_VEC a = {.x = x0, .z = z0, .y = 0, .h = h}, b = {.x = x1, .z = z1, .y = 0, .h = h}; int swap = x0 > x1; hazard.wall[i].p1 = swap ? b : a; hazard.wall[i].p2 = swap ? a : b; }
#define OFF(m) (void *)((char *)(m) - (char *)&hazard)
static void Broken(GV_ACT *a); static void Shaky(GV_ACT *a);
static void SnakeScene(void) {
    if (!started) { started = 1; MgsVideoStage("s00a"); GV_PauseLevel = 0; static char end[8]; GCL_SetCommandLine(end); GM_GameStatus = 0;
        Texture(101, 640, 0, 0, 24, 26, 28, 0); Texture(102, 704, 0, 1, 30, 22, 10, 1); Texture(103, 768, 0, 0, 14, 20, 26, 1); Texture(GV_StrCode("lsight"), 832, 0, 0, 31, 6, 6, 2); Texture(GV_StrCode("empty2"), 896, 0, 0, 31, 31, 31, 2); Texture(GV_StrCode("shadow"), 960, 0, 0, 4, 4, 4, 2);
        DG_DEF *d = Begin(1); Box(d, d->models, -4000, 0, -4000, 4000, 3000, 4000, 101, 1); d->models[0].parent = -1; DG_LoadInitKmd(d, 0); Cache("vrtest", 'k', d);
        /* one flat floor, four outer walls and a crate */
        hazard.def = (HZD_DEF){.version = 2, .min_x = -4000, .min_y = -4000, .max_x = 4000, .max_y = 4000, .n_groups = 1, .groups = OFF(&hazard.grp), .zones = OFF(&hazard.def), .routes = OFF(&hazard.def)};
        hazard.grp = (HZD_GRP){.n_walls = 14, .n_floors = 1, .walls = OFF(hazard.wall), .floors = OFF(hazard.floor), .triggers = OFF(&hazard.grp), .wallsFlags = OFF(hazard.flags)};
        Wall(0, -4000, -4000, 4000, -4000, 3000); Wall(1, 4000, -4000, 4000, 4000, 3000); Wall(2, 4000, 4000, -4000, 4000, 3000); Wall(3, -4000, 4000, -4000, -4000, 3000);
        Wall(4, 1000, 1500, 1000, 2300, 800); Wall(5, 1000, 2300, 1800, 2300, 800); Wall(6, 1800, 2300, 1800, 1500, 800); Wall(7, 1800, 1500, 1000, 1500, 800);
        Wall(8, -4000, 2600, -2200, 3600, 2000); Wall(9, -4000, 3900, -2200, 3600, 2000); Wall(10, -3000, -1000, -1500, -2600, 2000); Wall(11, -3000, -1000, -1200, -1500, 2000); Wall(12, 2600, -1000, 2600, -4000, 2000); Wall(13, 3300, -1000, 3300, -4000, 2000);      /* sharp corners and a narrow gap */
        hazard.floor[0] = (HZD_FLR){.b1 = {.x = -4000, .z = -4000, .y = 0, .h = 3}, .b2 = {.x = 4000, .z = 4000, .y = 0, .h = 0}, .p1 = {.x = -4000, .z = -4000}, .p2 = {.x = 4000, .z = -4000}, .p3 = {.x = 4000, .z = 4000}, .p4 = {.x = -4000, .z = 4000}};
        if (vr_test_mode == 8) {      /* like a real area: many floor pieces, not at height 0, some of them slopes, walls sorted flat first */
            hazard.grp.n_floors = 36; hazard.grp.n_flat_walls = 10; for (int i = 0; i < 14; i++) hazard.wall[i].p1.y = hazard.wall[i].p2.y = -3000;
            for (int i = 0; i < 36; i++) { int x = -4000 + i % 6 * 1334, z = -4000 + i / 6 * 1334, x2 = i % 6 == 5 ? 4000 : x + 1334, z2 = i / 6 == 5 ? 4000 : z + 1334, slope = i % 7 == 3, y = -3000; HZD_FLR *f = &hazard.floor[i];
                *f = (HZD_FLR){.b1 = {.x = x, .z = z, .y = y, .h = i % 3 ? 3 : 2}, .b2 = {.x = x2, .z = z2, .y = y + (slope ? 200 : 0), .h = 0}, .p1 = {.x = x, .z = z, .y = y}, .p2 = {.x = x2, .z = z, .y = y}, .p3 = {.x = x2, .z = z2, .y = y + (slope ? 200 : 0)}, .p4 = {.x = x, .z = z2, .y = y + (slope ? 200 : 0)}};
                if (slope) { f->b1.h = 1; f->p1.h = 0; f->p2.h = -38; f->p3.h = 253; } } }
        if (vr_test_mode == 9) { hazard.grp.n_walls = 14; hazard.grp.n_flat_walls = 0; for (int i = 4; i < 14; i++) hazard.wall[i] = (HZD_SEG){0};
            Wall(4, -1300, 700, -20, 702, 1500); Wall(5, -20, 702, -20, 2000, 1500); Wall(6, 15, 706, 1300, 690, 1500); Wall(7, 15, 706, 15, 2000, 1500); Wall(8, 1300, 690, 1300, 2000, 1500); Wall(9, -1300, 700, -1300, 2000, 1500); Wall(10, -1300, 2000, -20, 2000, 1500); Wall(11, 15, 2000, 1300, 2000, 1500); Wall(12, 1340, 640, 2600, 980, 1500); Wall(13, 1340, 640, 1500, 2000, 1500);
            hazard.floor[0] = (HZD_FLR){.b1 = {.x = -3900, .z = -1300, .y = 0, .h = 3}, .b2 = {.x = 3900, .z = 3900, .y = 0}, .p1 = {.x = -3900, .z = -1300}, .p2 = {.x = 3900, .z = -1300}, .p3 = {.x = 3900, .z = 3900}, .p4 = {.x = -3900, .z = 3900}}; }
        HZD_LoadInitHzd(&hazard, 0); Cache("vrtest", 'h', &hazard); GM_SetMap(1, GV_StrCode("vrtest")); GM_AddMap(1); GM_UpdateMap();
        /* a 16-joint body and one motion used for everything: stand still for 30 ticks */
        static const signed char parent[16] = {0, 0, 1, 2, 3, 1, 5, 1, 7, 8, 0, 10, 11, 0, 13, 14};
        static const short at[16][3] = {{0, 0, 0}, {0, 100, 0}, {-190, 400, 0}, {0, -260, 0}, {0, -260, 0}, {0, 460, 0}, {0, 80, 0}, {190, 400, 0}, {0, -260, 0}, {0, -260, 0}, {-90, -50, 0}, {0, -400, 0}, {0, -400, 0}, {90, -50, 0}, {0, -400, 0}, {0, -400, 0}},
            size[16][6] = {{-150, -60, -90, 150, 100, 90}, {-190, 0, -110, 190, 460, 110}, {-60, -260, -60, 60, 0, 60}, {-50, -260, -50, 50, 0, 50}, {-40, -160, -30, 40, 0, 30}, {-50, 0, -50, 50, 80, 50}, {-90, 0, -100, 90, 220, 100}, {-60, -260, -60, 60, 0, 60}, {-50, -260, -50, 50, 0, 50}, {-40, -160, -30, 40, 0, 30}, {-80, -400, -80, 80, 0, 80}, {-60, -400, -60, 60, 0, 60}, {-50, -60, -60, 50, 0, 180}, {-80, -400, -80, 80, 0, 80}, {-60, -400, -60, 60, 0, 60}, {-50, -60, -60, 50, 0, 180}};
        d = Begin(16); for (int i = 0; i < 16; i++) { Box(d, &d->models[i], size[i][0], size[i][1], size[i][2], size[i][3], size[i][4], size[i][5], 103, 0); d->models[i].parent = parent[i]; d->models[i].tx = at[i][0]; d->models[i].ty = at[i][1]; d->models[i].tz = at[i][2]; }
        DG_LoadInitKmd(d, 0); Cache("snake", 'k', d);
        d = Begin(1); Box(d, d->models, -15, -215, 0, 15, 60, 90, 102, 0); DG_LoadInitKmd(d, 0); Cache("socom", 'k', d); Cache("socom2", 'k', d); for (const char *const *n = (const char *const[]){"famas", "grenade", "grenade2", "stun", "chaff", "gre_body", "gre_pin", "grenadep", "chaff_gr", "stun_gr", "goggles", 0}; *n; n++) Cache(*n, 'k', d);
        d = Begin(1); Box(d, d->models, -200, 0, -200, 200, 4, 200, 103, 0); DG_LoadInitKmd(d, 0); Cache("kage", 'k', d);
        motions.oar = (DG_OAR){.archive = motions.data, .n_joint = 16, .n_motion = 400, .table = motions.table};
        motions.data[0] = 850; motions.data[1] = motions.data[2] = 0;                       /* height, no travel */
        { u_short *w = &motions.data[8]; int bit = 12; w[0] = 0x111; for (int i = 0; i < 14; i++, bit += 11) w[bit / 16] |= 15 << (bit % 16), w[bit / 16 + 1] |= (15 << (bit % 16)) >> 16; }
        for (int m = 0; m < 400; m++) { u_short *t = &motions.table[m * 18]; t[0] = 30; t[1] = 0; for (int j = 0; j < 16; j++) t[2 + j] = 8; }
        motions.data[40] = 850; motions.data[41] = 0x0800; motions.data[42] = 0; { u_char *b = (u_char *)&motions.data[42]; for (int i = 0; i < 32; i++) b[i] = vr_test_mode == 8 ? 127 : 100; }      /* running: this many mm forward a tick */
        motions.table[8 * 18 + 1] = motions.table[10 * 18 + 1] = motions.table[36 * 18 + 1] = 40;
        Cache("snake", 'o', &motions.oar);
        GM_Vitality = 800; GM_VitalityMax = 1024; GM_Weapon = vr_test_weapon; GM_Weapons[WP_Socom] = 24; for (int i = 1; i < 10; i++) { GM_Weapons[i] = 40; GM_WeaponsMax[i] = 50; } GM_WeaponsMax[WP_Socom] = 25; GM_Magazine = 12; GM_MagazineMax = 12; GM_Item = IT_None; GM_SilencerFlag = -1; GM_WeaponChanged = 1;
        for (int i = 0; i < 6; i++) { d = Begin(1); Box(d, d->models, -400, 0, -400, 400, 800, 400, 102, 0); DG_OBJS *o = Add(d, 1); o->world.t[0] = i * 1400 - 3400; o->world.t[2] = 700 + (i & 1) * 1200; }    /* crates all the way round, also far outside the PS1 view */
        if (vr_test_mode == 5) for (int i = 0; i < 60; i++) { d = Begin(18); for (int k = 0; k < 18; k++) { Box(d, &d->models[k], -60 + k * 130 - 1100, 0, -60, 60 + k * 130 - 1100, 120, 60, 102, 0); d->models[k].parent = k ? 0 : -1; } DG_OBJS *o = Add(d, 1); o->world.t[0] = i % 8 * 900 - 3400; o->world.t[1] = 2100 + i / 8 * 90; o->world.t[2] = i / 8 * 900 - 3400; }
        void *w = NewSnake(1, 1, 0, 0); printf("[test] snake %s\n", w ? "ready" : "failed"); if (!w) abort(); GM_PlayerControl->mov.vy = vr_test_mode == 8 ? -2150 : 0; }
    Overlay(); Radar();
    GV_PauseLevel = 0; GM_GameStatus &= ~(STATE_DEMO | STATE_PADDEMO | STATE_PADRELEASE); GM_PlayerStatus &= ~PLAYER_PAD_OFF;
    CONTROL *c = GM_PlayerControl; if (!c) return;
    if (vr_test_mode == 5 && tick > 100 && tick % 40 == 0) { int full = 0; for (int i = 0; i < DG_Chanls[1].objs_index; i++) { DG_OBJS *o = DG_Chanls[1].queue[i]; for (int k = 0; k < o->n_models; k++) full += o->objs[k].packs[GV_Clock] == NULL; }
        void *m = GV_AllocMemory(GV_PACKET_MEMORY0, 24000); printf("[memory] t%d models without a picture: %d, room for the Codec: %s\n", tick, full, m ? "yes" : "NO"); if (m) GV_FreeMemory(GV_PACKET_MEMORY0, m); }
    if (vr_test_mode == 6 && tick == 130) { GV_SetNamedActor(GV_NewActor(GV_ACTOR_USER, sizeof(GV_ACT)), Broken, NULL, "broken.c"); GV_SetNamedActor(GV_NewActor(GV_ACTOR_USER, sizeof(GV_ACT)), Shaky, NULL, "shaky.c"); puts("[test] two broken objects"); }
    if (vr_test_mode == 7) { if (tick >= 140 && tick < 200) { GM_GameStatus |= STATE_CUT_IN; GM_PlayerStatus |= PLAYER_NOT_SIGHT; } if (tick == 200) { GM_GameStatus &= ~STATE_CUT_IN; GM_PlayerStatus &= ~PLAYER_NOT_SIGHT; } }
    if (vr_test_mode == 4 && (tick == 200 || tick == 300)) { c->mov.vx = tick == 200 ? 9000 : -7000; c->mov.vy = 5000; puts("[launch] thrown out on purpose"); }
    { static int py, high; if (vr_test_mode == 8 && tick > 80 && (c->mov.vy > -1500 || c->mov.vy < -3000 || abs(c->mov.vy - py) > 400) && high++ < 12) printf("[launch] height t%d: %d -> %d at %d %d, floor %d grounded %d step %d %d %d\n", tick, py, c->mov.vy, c->mov.vx, c->mov.vz, c->levels[0], c->grounded, c->step.vx, c->step.vy, c->step.vz); py = c->mov.vy; }
    { static int px, pz, on, far_; int d = abs(c->mov.vx - px) + abs(c->mov.vz - pz); { static int worst, off; if (on && d > worst) { worst = d; if (d > 230) printf("[launch] biggest jump %d mm at t%d: %d %d -> %d %d\n", d, tick, px, pz, c->mov.vx, c->mov.vz); } int lv = c->mov.vz < -1310; if (vr_test_mode == 9 && lv && !off) { off = 1; printf("[launch] OFF THE DOCK at t%d: %d %d\n", tick, c->mov.vx, c->mov.vz); } int in = vr_test_mode == 9 && c->mov.vz > 760 && c->mov.vz < 1950 && c->mov.vx > -1250 && c->mov.vx < 1250; static int was; if (in && !was) { was = 1; printf("[launch] INSIDE A CRATE at t%d: %d %d\n", tick, c->mov.vx, c->mov.vz); } }
      if (on && d > 400) printf("[launch] t%d %d mm: %d %d -> %d %d\n", tick, d, px, pz, c->mov.vx, c->mov.vz); if ((abs(c->mov.vx) > 4000 || abs(c->mov.vz) > 4000) && !far_) { far_ = 1; printf("[launch] OUTSIDE at t%d: %d %d %d\n", tick, c->mov.vx, c->mov.vy, c->mov.vz); } on = 1; px = c->mov.vx; pz = c->mov.vz; }
    static int seen = -1, mag = -1, st = -1, lx, lz, act = -1; int action = GM_PlayerBody->m_ctrl->info1.action; int now = GM_PlayerStatus & (PLAYER_ATTACK | PLAYER_MOVE | PLAYER_SQUAT | PLAYER_GROUND | PLAYER_NORMAL);
    if (now != seen || action != act || mag != GM_Magazine || st != GM_PlayerStance || abs(c->mov.vx - lx) + abs(c->mov.vz - lz) > 150 || tick % 60 == 0) {
        printf("[snake] t%d pos %d %d %d facing %d stance %d status %x magazine %d action %d ammo %d\n", tick, c->mov.vx, c->mov.vy, c->mov.vz, c->rot.vy, GM_PlayerStance, GM_PlayerStatus, GM_Magazine, action, GM_Weapon >= 0 ? GM_Weapons[GM_Weapon] : 0); act = action; lx = c->mov.vx; lz = c->mov.vz; }
    seen = now; mag = GM_Magazine; st = GM_PlayerStance; }
static void Broken(GV_ACT *a) { *(volatile int *)0x10 = tick; }
static void Shaky(GV_ACT *a) { if (tick % 97 == 0) { void (*f)(void) = 0; f(); } }
void VrTest(void) {
    if (!tick) { FILE *f = fopen("snake-test.txt", "r"); if (f) { vr_test_mode = 1; fclose(f); } }        /* for the pretend headset, which cannot pass options */
    if (tick++ < 60) return;
    if (vr_test_mode) { int first = !started; SnakeScene(); if (first && vr_test_mode == 2) Fog();
        if (vr_test_mode == 3) { extern void DG_StopMainChanlSystem(void), DG_RestartMainChanlSystem(void); if (tick == 140) DG_StopMainChanlSystem(); if (tick >= 140 && tick < 180) GV_PauseLevel |= GV_PAUSE_STOP; if (tick == 180) DG_RestartMainChanlSystem(); }      /* what opening the Codec does */
        return; }
    if (!started) { started = 1; MgsVideoStage("s00a"); DG_SetCurrentGroup(1); GV_PauseLevel = 0;
        Texture(101, 640, 0, 0, 24, 26, 28, 0); Texture(102, 704, 0, 1, 30, 22, 10, 1); Texture(103, 768, 0, 0, 14, 20, 26, 1); Texture(104, 832, 0, 0, 10, 31, 16, 2);
        DG_DEF *d = Begin(1); Box(d, d->models, -4000, 0, -4000, 4000, 3000, 4000, 101, 1); Add(d, 1);
        for (int i = 0; i < 4; i++) { d = Begin(1); Box(d, d->models, -400, 0, -400, 400, 800, 400, 102, 0); DG_OBJS *o = Add(d, 1); o->world.t[0] = i * 1300 - 2200; o->world.t[2] = 2900 - (i & 1) * 500; }
        static const signed char parent[7] = {-1, 0, 1, 1, 3, 0, 0};
        static const short at[7][3] = {{0, 900, 0}, {0, 100, 0}, {0, 500, 0}, {-250, 420, 0}, {0, -520, 0}, {120, -50, 0}, {-120, -50, 0}}, size[7][6] = {{-150, -60, -90, 150, 140, 90}, {-190, 0, -110, 190, 460, 110}, {-100, 0, -110, 100, 260, 110}, {-60, -520, -60, 60, 0, 60}, {-40, -160, -40, 40, 0, 40}, {-70, -850, -80, 70, 0, 80}, {-70, -850, -80, 70, 0, 80}};
        d = Begin(7); for (int i = 0; i < 7; i++) { Box(d, &d->models[i], size[i][0], size[i][1], size[i][2], size[i][3], size[i][4], size[i][5], 103, 0); d->models[i].parent = parent[i]; d->models[i].tx = at[i][0]; d->models[i].ty = at[i][1]; d->models[i].tz = at[i][2]; }
        d->models[0].parent = 0; { SVECTOR *v = (void *)((int)d->models[4].verts + (int)d); for (int i = 0; i < 8; i++) if (!(i & 2)) v[i].pad = i | 2; }   /* wrist corners shared with the arm */
        body.objs = Add(d, 0); body.objs->rots = rots; body.height = 0; ctrl.mov.vy = 0; ctrl.map = &map; map.index = 1; map.used = 1; GM_PlayerBody = &body; GM_PlayerControl = &ctrl;
        d = Begin(1); Box(d, d->models, -20, -230, 0, 20, 60, 90, 102, 0); gun = Add(d, 1); gun->root = &body.objs->objs[4].world;
        Prim(DG_PRIM_POLY_FT4, quad_pos, NULL, 104, 1, 128, 128, 128); Prim(DG_PRIM_RECTANGLE | DG_PRIM_POLY_FT4, glow_pos, &glow_rect, 104, 1, 128, 160, 128);
        Prim(DG_PRIM_LINE_FT2, beam_pos, NULL, 104, 1, 128, 40, 40)->root = &body.objs->objs[4].world;
        GM_Weapon = WP_Socom; GM_Vitality = 800; GM_VitalityMax = 1024; puts("[test] level ready"); }
    GM_GameStatus &= ~(STATE_DEMO | STATE_PADDEMO); GM_PlayerStatus = PLAYER_ATTACK; DG_CurrentGroupID = 1;
    if (tick == 100) printf("[test] undraw %d pause %d status %x game %x objs %d..%d group %x video %d\n", DG_UnDrawFrameCount, GV_PauseLevel, GM_PlayerStatus, GM_GameStatus, DG_Chanls[1].objs_index, DG_Chanls[1].prim_index, DG_CurrentGroupID, MgsVideoReferenceRequired());
    rots[3].vx = -900; rots[1].vy = tick * 8 % 4096;
    { DG_OBJS *o = DG_Chanl(0)->queue[4]; POLY_GT4 *k = o->objs[0].packs[GV_Clock]; if (o != body.objs && k) for (int i = 0; i < 6; i++) k[i].tpage = getTPage(2, 0, 0, 0); }   /* one crate in stealth camouflage */
    SVECTOR from = {0, 2600, -3600}, to = {0, 900, 800}; DG_MakeCameraMatrix(DG_Chanl(0), &from, &to, 320); Overlay(); }
