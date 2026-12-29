/* Runs inside the game: copies its live 3D scene out for stereo rendering, and lets tracked hands and
 * the real head drive Snake. Hooks are attached at link time (ld --wrap), so game sources stay untouched. */
#include <sys/types.h>
#include <stddef.h>
#include <libgte.h>
#include <libgpu.h>
#include "mgstype.h"
#include "game/game.h"
#include "game/camera.h"
#include "libdg/libdg.h"
#include "libgv/libgv.h"
#include "mgs_video.h"
#include "mgs_radar.h"
#include "libhzd/libhzd.h"
#include "menu/menuman.h"
#include "okajima/bullet.h"
#include "strcode.h"
#include "../vr_shared.h"
#include "transport.h"
#include "chara/snake/sna_init.h"
#include "props.h"
#include "gear.h"
#include "panel.h"
#include "sky.h"
#include "enemy/enemy.h"
#undef printf
#include "include/linkvar.h"
extern int DG_CurrentGroupID;
extern short linkvarbuf[];
#define MAX_PARTS 3000
#define MAX_QUADS 24000
#define MAX_EFFECTS 6000
static VrScene scene; static VrInput input;
static VrPart *parts; static VrQuad *quads; static VrEffect *effects;

/* Keep every model in the current area lit and ready, not only those the original camera can see. */
static int OwnScope(const struct _DG_OBJS *o);
int MgsGodotSceneEnabled(void) { return 0; }
int MgsGodotRetainObjects(const struct _DG_OBJS *o) {
    return (scene.flags & VR_FIRST_PERSON) && (!(o->flag & DG_FLAG_INVISIBLE) || (GM_PlayerBody && o == GM_PlayerBody->objs) || OwnScope(o)) && (!o->group_id || (o->group_id & DG_CurrentGroupID)); }

/* The fog areas' own copy of the drawing code asks these too; nothing here is drawn by an outside renderer. */
int MgsGodotLegacyShadowPacket(const void *packet, int type) { return 0; }
int MgsGodotOwnsEffect(const struct _DG_PRIM *p, int face, const void *packet) { return 0; }
void MgsGodotSortWorld(struct _DG_CHANL *c, int i) {}

static void ToFloat(const MATRIX *m, float *o) {
    for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) o[r * 4 + c] = m->m[r][c] / 4096.0f; o[r * 4 + 3] = m->t[r]; } }
static void Mul(const float *a, const float *b, float *o) {
    float t[12];
    for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) t[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + (c == 3 ? a[r * 4 + 3] : 0);
    memcpy(o, t, sizeof t); }
static float eye[12];
/* A model's place in the world. Cutscenes move models relative to the camera, so there the final view matrix is authoritative. */
static void PartMatrix(const DG_OBJ *o, int cinematic, float *m) {
    if (!cinematic) { ToFloat(&o->world, m); return; }
    float s[12]; ToFloat(&o->screen, s);
    for (int c = 0; c < 4; c++) s[4 + c] *= 64.0f / 58.0f;       /* undo the game's vertical overscan */
    Mul(eye, s, m); }

static DG_OBJS *PlayerObjs(void) { return GM_PlayerBody ? GM_PlayerBody->objs : NULL; }
static int HeldBy(const MATRIX *root) {                          /* which of Snake's bones carries this, or -1 */
    DG_OBJS *p = PlayerObjs(); if (!p || !root) return -1;
    for (int i = 0; i < p->n_models; i++) if (root == &p->objs[i].world) return i;
    return -1; }

static int OwnScope(const struct _DG_OBJS *o) { return scene.scope && HeldBy(o->root) == 4; }      /* the game hides the weapon while it shows the view through it */
#define X0 ((int)offsetof(POLY_GT4, x0))
static void CaptureObjs(DG_OBJS *o, int which, int cinematic) {
    int held = HeldBy(o->root), flags = o == PlayerObjs() ? PART_PLAYER : held == 4 ? PART_RIGHT_HAND : held >= 0 ? PART_OTHER_HELD : 0;
    int first = scene.n_parts; if (o->n_models <= 0 || o->n_models > 200) return;
    if (first + o->n_models > MAX_PARTS) return;
    for (int i = 0; i < o->n_models; i++) {
        VrPart *p = &parts[first + i]; p->object = (uint32_t)o; p->piece = i; p->raise = o->objs[i].raise; p->flags = flags;
        PartMatrix(&o->objs[i], cinematic, p->m); }
    scene.n_parts += o->n_models;
    for (int i = 0; i < o->n_models; i++) {
        DG_OBJ *obj = &o->objs[i]; POLY_GT4 *k = obj->packs[which]; int extra = 0;
        if (!k || !obj->model) continue;
        for (DG_OBJ *e = obj; e; e = e->extend, extra++) {
            DG_MDL *mdl = e->model; const u_char *vi = mdl->vindices; const u_short *tex = mdl->texids; int bare = held == 4 && input.mag_gone && scene.gun > VR_SEAT_SOCOM;
            for (int f = 0; f < e->n_packs; f++, k++, vi += 4) {
                static const u_char order[4] = {0, 1, 3, 2};     /* corner order used by the packets */
                if (scene.n_quads >= MAX_QUADS) return;
                if (tex && !tex[f] && (k->code & 4)) continue;   /* textures named 0 are deliberate holes */
                if (bare && !((vi[0] | vi[1] | vi[2] | vi[3]) & 0x80)) { const SVECTOR *at[4] = {&mdl->verts[vi[0]], &mdl->verts[vi[1]], &mdl->verts[vi[2]], &mdl->verts[vi[3]]}; if (VrMagazineFace(at, scene.gun)) continue; }      /* the magazine is out: it is drawn where it really is */
                VrQuad *q = &quads[scene.n_quads]; const u_char *uv = &k->u0; int ok = 1;
                for (int c = 0; c < 4; c++) {
                    /* Joints share corners with their parent: follow the reference up the skeleton. */
                    DG_OBJ *own = obj; DG_MDL *om = mdl; int idx = vi[order[c]], part = i, guard = 0;
                    while ((idx & 0x80) && guard++ < 8) {
                        int at = om->verts[idx & 0x7f].pad - X0, face = at / (int)sizeof(POLY_GT4), corner = at % (int)sizeof(POLY_GT4) / 12;
                        part = own->model->parent; if (part < 0 || part >= o->n_models || at < 0) { ok = 0; break; }
                        own = &o->objs[part]; DG_OBJ *pe = own;
                        while (pe && face >= pe->n_packs) { face -= pe->n_packs; pe = pe->extend; }
                        if (!pe || corner > 3) { ok = 0; break; }
                        om = pe->model; idx = om->vindices[face * 4 + order[corner]]; }
                    if (!ok || (idx & 0x80) || idx >= om->n_verts) { ok = 0; break; }
                    const SVECTOR *s = &om->verts[idx]; VrVertex *v = &q->v[c]; const u_char *rgb = &k->r0 + c * 12;
                    v->x = s->vx; v->y = s->vy; v->z = s->vz; v->part = first + part; v->u = uv[c * 12]; v->v = uv[c * 12 + 1];
                    v->r = rgb[0]; v->g = rgb[1]; v->b = rgb[2]; v->pad = 0; }
                if (!ok) continue;
                q->tpage = k->tpage; q->clut = k->clut; q->code = k->code; q->flags = mdl->flag & DG_MODEL_BOTHFACE ? PART_BOTH_FACES : 0; q->owner = first + i;
                scene.n_quads++; }
            if (bare && scene.n_quads < MAX_QUADS) {             /* the empty well */
                const VrSeat *g = &VR_SEATS[scene.gun]; VrQuad *q = &quads[scene.n_quads++]; memset(q, 0, sizeof *q); q->code = 0x28; q->flags = PART_BOTH_FACES; q->owner = first + i;
                for (int c = 0; c < 4; c++) { VrVertex *v = &q->v[c]; float along = c & 2 ? 31 : -31; v->x = c & 1 ? 16 : -16; v->y = (short)(g->mouth_y - g->axis_z * along); v->z = (short)(g->mouth_z + g->axis_y * along + 1); v->part = first + i; v->r = v->g = v->b = 14; } } } } }

static void Apply(const float *m, float x, float y, float z, float *o) { for (int r = 0; r < 3; r++) o[r] = m[r * 4] * x + m[r * 4 + 1] * y + m[r * 4 + 2] * z + m[r * 4 + 3]; }

static void CapturePrim(DG_PRIM *p, int which) {
    int type = p->type & 0x1f; const u_char *k = p->packs[which]; float m[12]; SVECTOR *pos = p->pos;
    if (!k || (p->type & DG_PRIM_INVISIBLE) || (p->group_id && !(p->group_id & DG_CurrentGroupID)) || type >= DG_PRIM_MAX) return;
    if (!pos && !(p->type & (DG_PRIM_FREEPACKS | DG_PRIM_SORTONLY))) return;
    if (SkyIs(p)) { if (scene.n_effects < MAX_EFFECTS) scene.n_effects += Sky(effects + scene.n_effects, MAX_EFFECTS - scene.n_effects, input.head); return; }
    if (HeldBy(p->root) >= 0 && HeldBy(p->root) != 4) return;
    if (HeldBy(p->root) == 4 && GM_Weapon == WP_Socom && (type == DG_PRIM_LINE_FT2 || type == DG_PRIM_TILE)) return;      /* the pistol's laser: the app draws a brighter one, all the time and as far as it goes */
    if (p->root) p->world = *p->root;
    ToFloat(&p->world, m);
    if (p->type & DG_PRIM_ON_CAMERA) Mul(eye, m, m);
    for (int i = 0; i < p->prim_count; i++, k += p->psize) {
        if (scene.n_effects >= MAX_EFFECTS) return;
        VrEffect *e = &effects[scene.n_effects]; memset(e, 0, sizeof *e);
        int n = p->verts, tri = 0; e->raise = p->raise; e->object = (uint32_t)p + i; e->on_hand = p->root && HeldBy(p->root) == 4; e->code = k[offsetof(POLY_FT4, code)];
        if ((e->code & 0xe0) != 0x20 && (e->code & 0xe0) != 0x40 && (e->code & 0xe0) != 0x60) { pos += n; continue; }
        if (p->type & (DG_PRIM_FREEPACKS | DG_PRIM_SORTONLY)) {
            /* Drawn by its own code in screen space: put it back at the depth it was sorted with. */
            if (type != DG_PRIM_POLY_FT4 && type != DG_PRIM_POLY_GT4 && type != DG_PRIM_POLY_F4 && type != DG_PRIM_POLY_G4) continue;
            float z = *(const u_short *)k; if (z < 32 || scene.screen <= 0) continue;
            for (int c = 0; c < 4; c++) { const short *xy = (const short *)(k + p->voffset + c * p->vstep);
                Apply(eye, xy[0] * z / scene.screen, xy[1] * z / scene.screen * (64.0f / 58.0f), z, e->p[c]); }
        } else if (p->type & DG_PRIM_RECTANGLE) {
            Apply(m, pos->vx, pos->vy, pos->vz, e->p[0]); pos++;
            RECT *r = p->rect; if (!r) continue;
            if (type >= DG_PRIM_SPRT && type <= DG_PRIM_TILE_16) {       /* fixed size on screen: use its size at this distance */
                float d = 0; for (int a = 0; a < 3; a++) d += (e->p[0][a] - eye[a * 4 + 3]) * eye[a * 4 + 2];
                float s = scene.screen > 0 && d > 0 ? d / scene.screen : 1; if (s > 12) s = 12;
                const TILE *t = (const TILE *)k; const SPRT *sp = (const SPRT *)k;
                int w = type == DG_PRIM_TILE ? t->w : type == DG_PRIM_SPRT ? sp->w : type == DG_PRIM_TILE_1 ? 1 : type == DG_PRIM_TILE_8 || type == DG_PRIM_SPRT_8 ? 8 : 16;
                int h = type == DG_PRIM_TILE ? t->h : type == DG_PRIM_SPRT ? sp->h : w;
                e->size[0] = w * s; e->size[1] = h * s; e->offset[0] = -r->x * s; e->offset[1] = -r->y * s;
            } else { e->size[0] = r->w; e->size[1] = r->h; e->offset[0] = -r->x; e->offset[1] = -r->y; }
        } else { for (int c = 0; c < n; c++) Apply(m, pos[c].vx, pos[c].vy, pos[c].vz, e->p[c]); pos += n; }
#define RGB(c, q) (e->rgb[c][0] = (q)->r0, e->rgb[c][1] = (q)->g0, e->rgb[c][2] = (q)->b0)
        const POLY_FT4 *f = (const void *)k; const POLY_GT4 *g = (const void *)k; const POLY_G4 *g4 = (const void *)k; const POLY_GT3 *g3 = (const void *)k;
        for (int c = 0; c < 4; c++) RGB(c, f);
        switch (type) {
        case DG_PRIM_LINE_F2: e->half_width = 2; break;
        case DG_PRIM_LINE_G2: { const LINE_G2 *l = (const void *)k; e->rgb[1][0] = l->r1; e->rgb[1][1] = l->g1; e->rgb[1][2] = l->b1; e->half_width = 2; break; }
        case DG_PRIM_LINE_F3: case DG_PRIM_LINE_F4: case DG_PRIM_LINE_G3: case DG_PRIM_LINE_G4:
            for (int c = 0; c + 1 < n && scene.n_effects < MAX_EFFECTS; c++) { VrEffect *x = &effects[scene.n_effects++], keep = *e;
                if (c == 0) effects[MAX_EFFECTS] = keep; else keep = effects[MAX_EFFECTS];
                *x = keep; x->object ^= (uint32_t)(c + 1) << 28; memcpy(x->p[0], keep.p[c], 12); memcpy(x->p[1], keep.p[c + 1], 12); x->half_width = 2; }
            continue;
        case DG_PRIM_LINE_FT2: case DG_PRIM_LINE_GT2: case DG_PRIM_POLY_FT4: case DG_PRIM_POLY_GT4: {
            const u_char *uv = type == DG_PRIM_POLY_GT4 || type == DG_PRIM_LINE_GT2 ? &g->u0 : &f->u0; int st = uv == &g->u0 && (type == DG_PRIM_POLY_GT4 || type == DG_PRIM_LINE_GT2) ? 12 : 8;
            for (int c = 0; c < 4; c++) { e->uv[c][0] = uv[c * st]; e->uv[c][1] = uv[c * st + 1]; if (st == 12) memcpy(e->rgb[c], &g->r0 + c * 12, 3); }
            e->tpage = st == 12 ? g->tpage : f->tpage; e->clut = st == 12 ? g->clut : f->clut; e->textured = 1;
            if (type >= DG_PRIM_LINE_FT2 && type <= DG_PRIM_LINE_GT2) e->half_width = 4;
            break; }
        case DG_PRIM_POLY_G4: case DG_PRIM_POLY_G3: for (int c = 0; c < n; c++) memcpy(e->rgb[c], &g4->r0 + c * 8, 3); tri = n == 3; break;
        case DG_PRIM_POLY_FT3: { const POLY_FT3 *t = (const void *)k; for (int c = 0; c < 3; c++) { e->uv[c][0] = (&t->u0)[c * 8]; e->uv[c][1] = (&t->v0)[c * 8]; } e->tpage = t->tpage; e->clut = t->clut; e->textured = 1; tri = 1; break; }
        case DG_PRIM_POLY_GT3: for (int c = 0; c < 3; c++) { e->uv[c][0] = (&g3->u0)[c * 12]; e->uv[c][1] = (&g3->v0)[c * 12]; memcpy(e->rgb[c], &g3->r0 + c * 12, 3); } e->tpage = g3->tpage; e->clut = g3->clut; e->textured = 1; tri = 1; break;
        case DG_PRIM_POLY_F3: tri = 1; break;
        case DG_PRIM_SPRT: case DG_PRIM_SPRT_8: case DG_PRIM_SPRT_16: continue;   /* no texture page of their own */
        default: break; }
        if (tri) { memcpy(e->p[3], e->p[2], 12); memcpy(e->uv[3], e->uv[2], 2); memcpy(e->rgb[3], e->rgb[2], 3); }
        if (!e->textured) e->code &= ~4;
        scene.n_effects++; } }

/* The rappel, the jeep chase, the torture room and the last fistfight have a player character and controls of their own.
 * They play on the big screen, the way they were made. */
extern SnaInitWork *sna_800ABBA0;
#ifdef VR_TEST_SCENE                                                        /* test images have a stand-in body */
int VrTestPlayer(void); void VrTest(void);
#else
#define VrTestPlayer() 0
#define VrTest() ((void)0)
#endif
static int OrdinarySnake(void) { return (sna_800ABBA0 && GM_PlayerBody == &sna_800ABBA0->body) || VrTestPlayer(); }
/* The rope, the jeep's gun and the last fight have a body and controls of their own. You can still look out of his eyes: the game moves him, you look
 * around, aim and strike. */
extern struct { void *a; CONTROL *control; } Takabe_JeepSystem;
static int Ride(void) {
    static const struct { char stage[6]; int kind; } where[] = {{"s11d", RIDE_ROPE}, {"s19b", RIDE_JEEP}, {"s18a", RIDE_FIGHT}, {"d18a", RIDE_FIGHT}, {"s03b", RIDE_TABLE}}; const char *n = GM_GetArea(0);
    if (!input.ride || !n || !GM_PlayerBody || !GM_PlayerBody->objs || !GM_PlayerControl || GM_PlayerBody->objs->n_models < 7 || OrdinarySnake()) return RIDE_NONE;
    for (int i = 0; i < 5; i++) if (!strncmp(n, where[i].stage, 4)) return where[i].kind; return RIDE_NONE; }
/* Black bars across the picture: the game is telling something and picks its own camera. */
static int bars; static GV_ACTFUNC bars_end; void *__real_NewCinemaScreen(int time, int type); void *__real_NewCinemaScreenSet(int name, int where, int argc, char **argv);
static void BarsEnd(GV_ACT *a) { if (bars > 0) bars--; bars_end(a); }
static void *Bars(void *made) { GV_ACT *a = made; if (a && a->die && a->die != BarsEnd) { bars_end = a->die; a->die = BarsEnd; bars++; } return made; }
void *__wrap_NewCinemaScreen(int time, int type) { return Bars(__real_NewCinemaScreen(time, type)); }
void *__wrap_NewCinemaScreenSet(int name, int where, int argc, char **argv) { return Bars(__real_NewCinemaScreenSet(name, where, argc, argv)); }
/* First person only while the player really has control of Snake in the normal game world. */
/* The game walks or climbs him somewhere by itself: out of the water at the very start, into a lift, through a door. That is a scene to watch, from its
 * own camera. You become Snake when he is really yours, on his feet; a short nudge in the middle of play does not take the view away. */
static int Entering(void);
/* Hit hard, the tank rolling over him: for a second the pad is dead, but that is no scene. You lie there and see it. */
static int Bowled(void) { return OrdinarySnake() && GM_PlayerStatus & (PLAYER_DAMAGED | PLAYER_DOWNED) && GM_Vitality > 0 && !GM_GameOverTimer; }
static int Scripted(void) { if (PanelState() != PANEL_NONE || Entering()) return 0; return (bars && !OrdinarySnake()) || (GM_PlayerControl->r_sphere < 0 && (GM_PlayerStatus & PLAYER_ACT_ONLY)) || (GM_GameStatus & STATE_PADRELEASE) || ((GM_PlayerStatus & PLAYER_PAD_OFF) && !Bowled()); }
static int Watching(void) {
    static CONTROL *whose; static char where[12]; static int busy, calm = 0; const char *n = GM_GetArea(0); if (!n) n = "";
    if (VrTestPlayer()) return 0;
    if (whose != GM_PlayerControl || strncmp(where, n, 11)) { whose = GM_PlayerControl; strncpy(where, n, 11); busy = 1000; calm = 0; }      /* arrived somewhere new */
    if (Scripted() || (busy >= 1000 && (GM_PlayerStatus & (PLAYER_PAD_OFF | PLAYER_ACT_ONLY)))) { calm = 0; if (busy < 1000) busy += GM_GameStatus & STATE_PADRELEASE ? 4 : 1; } else if (++calm >= 3) busy = 0;
    return busy > 15; }
/* Looking through a scope: the sniper rifle and the Stinger from the moment they are taken out, the Nikita while its missile flies. */
static int Scoped(void) { return ((GM_Weapon == WP_Rifle || GM_Weapon == WP_Stinger) && (GM_PlayerStatus & (PLAYER_ATTACK | PLAYER_WATCH))) || (GM_Weapon == WP_Nikita && (GM_PlayerStatus & PLAYER_ATTACK)); }
/* With the scope in your own hands: you stay in his place, the rifle is a rifle, and what it is pointed at is what it hits. */
static int HandScope(void) { return !input.scope_by_hand || !Scoped() || !OrdinarySnake() ? SCOPE_NONE : GM_Weapon == WP_Rifle ? SCOPE_RIFLE : GM_Weapon == WP_Stinger ? SCOPE_LAUNCHER : SCOPE_NONE; }
static int drawing;                                                          /* the game is drawing its 3D world this tick */
static int FirstPersonAllowed(void) {
    int s = GM_GameStatus;
    if (!GM_PlayerBody || !GM_PlayerBody->objs || !GM_PlayerControl || !GM_PlayerControl->map) return 0;
    if (!OrdinarySnake() && !Ride()) return 0;
    if (MgsVideoReferenceRequired() || (s & (STATE_DEMO | STATE_PADDEMO | STATE_GAME_OVER | STATE_TAKING_PHOTO)) || (GM_PlayerStatus & (PLAYER_NOT_PLAYABLE | PLAYER_GAME_OVER))) return 0;
    if ((s & STATE_CUT_IN) && (GM_PlayerStatus & PLAYER_NOT_SIGHT)) return 0;              /* the game cuts to another camera (a guard in the lift...): show its picture */
    if (!drawing || DG_UnDrawFrameCount > 0 || (GV_PauseLevel & (GV_PAUSE_STOP | GV_PAUSE_READERROR))) return 0;       /* STOP: Codec, movies, forced messages, game over */
    /* Through-the-scope views are drawn by the game on the big screen. */
    if (Scoped() && !HandScope()) return 0;
    if (GM_Item == IT_Scope || GM_Item == IT_Camera) return 0;
    return !Watching(); }

/* The floor he stands on. While he goes down on one knee his middle sinks slower than his legs bend, so go by the floor itself unless he really falls. */
static int Foot(CONTROL *c) {
    int own = c->mov.vy - (sna_800ABBA0 ? c->height : GM_PlayerBody->height); if (!OrdinarySnake() || !sna_800ABBA0 || c->r_sphere <= 0 || c->levels[0] < -30000) return own;
    return (c->grounded & 1) || (own - c->levels[0] < 350 && own - c->levels[0] > -350) ? c->levels[0] : own; }
/* Picking a weapon or an item. The game stops dead for that; here the world crawls on at a tenth of its speed. While its list is open it still stands still in most
 * ticks, but every so often one passes as if there were no list, and the app stretches that one step over the time until the next. The gap is a prime number,
 * so that things the game does every second, fourth or thirtieth tick keep their share. */
static MenuWork *menus; static int crawling, passes, to_go, gaps_done, reeling;
static int ListOpen(void) { return menus && (menus->field_2A_state == MENU_LEFT_OPEN || menus->field_2A_state == MENU_RIGHT_OPEN); }
void __real_menu_jimaku_act(MenuWork *work, u_long *ot); void __wrap_menu_jimaku_act(MenuWork *work, u_long *ot) { menus = work; __real_menu_jimaku_act(work, ot); }
static int Active(void);
/* Something happened that the game never expected with a list open: a door to the next area, a scene, he goes down. Take what is picked and close it at once. */
extern void menu_item_close(MenuWork *); extern void menu_weapon_update_helper2_helper2_8003E3B0(MenuWork *);
static int Interrupted(void) {
    return GM_LoadRequest || GM_LoadComplete <= 0 || GM_GameStatus & (STATE_DEMO | STATE_PADDEMO | STATE_PADRELEASE | STATE_GAME_OVER | STATE_MENU_DISABLE | STATE_TAKING_PHOTO) || GM_PlayerStatus & (PLAYER_PAD_OFF | PLAYER_MENU_DISABLE) || reeling > 60 || GM_Vitality <= 0 || GM_GameOverTimer || GV_PauseLevel & ~GV_PAUSE_MENU || !GM_PlayerBody; }
/* Hit while he picks: he cannot change what he holds until he has his balance back. The list waits for that, and time runs on meanwhile. */
static unsigned Reeling(unsigned b) { int right = menus->field_2A_state == MENU_RIGHT_OPEN; unsigned key = right ? PAD_R2 : PAD_L2; if (b & key || !(GM_PlayerStatus & (right ? PLAYER_WEAPON_DISABLE : PLAYER_ITEM_DISABLE))) { reeling = 0; return b; } reeling++; return b | key; }
/* The list is closing on another weapon than the one in his hand: what was held for the old one must not set off the new one. */
static int Another(void) { Menu_Inventory *m = &menus->field_1F0_menu_weapon; Menu_Item_Unknown *l = m->field_C_alloc; return menus->field_2A_state == MENU_RIGHT_OPEN && m->field_10_state == 3 && l && l->field_20_array[l->field_0_main.field_4_selected_idx].field_0_id != GM_Weapon; }
/* ---- the moment a guard sees you ----
 * He starts, the "!" stands over his head, and for two thirds of a second nobody else knows. Then he calls it in, whatever has happened to him meanwhile. Here
 * that moment is stretched: the world crawls while you turn and deal with him, and whoever is down before it is over tells nobody. What your own hands do
 * keeps its pace: the world hurries along for exactly as long as a shot or a punch needs it to. */
enum { MOMENT = 125, SPOTTERS = 8 };
static struct { WatcherWork *who; int down; } spot[SPOTTERS]; static int spots, moment, moment_all, after, to_pass, passing, rush, stopped, paces;
extern void s00a_command_800CB3F0(WatcherWork *); static int Punching(void);
static int Here(WatcherWork *w) { for (int i = 1; i < 96; i++) if (GM_WhereList[i] == &w->control) return w->target != NULL && !w->faseout; return 0; }
static int Beaten(WatcherWork *w) { int a = w->unknown.last_set; return w->target->vital <= 0 || w->target->captured || (a >= ACTION27 && a <= ACTION41) || a >= ACTION46; }      /* held, falling, on the floor, blinded. Staggering from a hit is not enough */
static int Broken(void) {
    return GM_LoadRequest || GM_LoadComplete <= 0 || GM_GameStatus & (STATE_DEMO | STATE_PADDEMO | STATE_PADRELEASE | STATE_GAME_OVER | STATE_TAKING_PHOTO) || GM_PlayerStatus & PLAYER_PAD_OFF || GM_Vitality <= 0 || GM_GameOverTimer || GV_PauseLevel & ~GV_PAUSE_MENU || !GM_PlayerBody; }
static void MomentOver(void) { moment = after = spots = rush = 0; }
static void Spotted(WatcherWork *w) {
    if (!input.enabled || !input.moment || !Active() || scene.ride || GM_AlertMode != ALERT_OFF || w->think2 != 7 || w->think3 != 14 || Broken() || !Here(w)) return;
    int i = 0; while (i < spots && spot[i].who != w) i++; if (i == SPOTTERS) return; if (i == spots) spots++; spot[i].who = w; spot[i].down = 0;
    if (!moment) { moment = moment_all = MOMENT; if (!after) { to_pass = 5; paces = 0; } } else if (moment < 80) { moment = 80; if (moment_all < 80) moment_all = 80; } after = 0;
    printf("[moment] %d seen by %x, %d of them\n", GV_Time, w->control.name, spots); }
void __real_ENE_PutMark(WatcherWork *w, int mark); void __wrap_ENE_PutMark(WatcherWork *w, int mark) { __real_ENE_PutMark(w, mark); if (mark == 0) Spotted(w); }
/* Once a tick, when it is known what your hands do and before anything else moves. */
static void Moment(int edge) {
    if (!moment && !after) return;
    if (!Active() || scene.ride || !input.moment || GM_AlertMode != ALERT_OFF || Broken()) { printf("[moment] %d broken off: alert %d status %x game %x\n", GV_Time, GM_AlertMode, GM_PlayerStatus, GM_GameStatus); MomentOver(); return; }
    if (ListOpen()) return;                                                 /* its own slow motion; the clock waits */
    int up = 0; for (int i = 0; i < spots; i++) { WatcherWork *w = spot[i].who; if (!Here(w)) { spot[i--] = spot[--spots]; continue; }
        if (Beaten(w)) { if (!spot[i].down) { spot[i].down = 1; printf("[moment] %d %x is out of it: %d life %d\n", GV_Time, w->control.name, w->unknown.last_set, w->target->vital); } if (w->think2 == 7) { w->think1 = 0; s00a_command_800CB3F0(w); } w->alert_level = 0; continue; }
        if (spot[i].down) continue;
        if (w->think2 == 7 && w->think3 == 14) { if (moment > 1) { if (w->count3 > 17) w->count3 = 17; } else w->count3 = 20; if (w->alert_level > 100) w->alert_level = 100; } up++; }
    if (moment && !up) { printf("[moment] %d nobody was told, %d ticks to spare\n", GV_Time, moment); moment = 0; after = 30; }      /* and then the world picks up speed again */
    else if (moment && !--moment) { printf("[moment] %d too late\n", GV_Time); MomentOver(); return; }
    else if (after && !--after) { MomentOver(); return; }
    if (input.set_weapon != -2 || input.hurry == 1 || Punching()) { if (rush < 3) rush = 3; } else if (edge && rush < 2) rush = 2;
    int gap = after ? after > 15 ? 4 : 2 : paces & 1 ? 7 : 5; if (input.hurry == 2) { gap = 2; if (to_pass > 2) to_pass = 2; }
    if (rush) { rush--; passing = 1; to_pass = rush ? 1 : gap; } else if (--to_pass <= 0) { passing = 1; paces++; to_pass = gap; } else { passing = 0; stopped = 1; GV_PauseLevel |= GV_PAUSE_MENU; } }
void __real_GV_ExecActorSystem(void);
void __wrap_GV_ExecActorSystem(void) {
    passing = 1;
    static const unsigned char gap[] = {2, 3, 5, 8, 11}; crawling = ListOpen() && input.enabled && input.slow && Active() && GV_PauseLevel == GV_PAUSE_MENU; passes = 0;
    if (crawling) { int closing = (menus->field_2A_state == MENU_RIGHT_OPEN ? menus->field_1F0_menu_weapon : menus->field_1DC_menu_item).field_10_state == 3; if (reeling) closing = 1; if (closing && to_go > 2) to_go = 2;
        if (--to_go <= 0) { passes = 1; to_go = closing ? 1 : gap[gaps_done]; if (gaps_done < 4) gaps_done++; GV_PauseLevel = 0; } }
    else to_go = gaps_done = reeling = 0;
    __real_GV_ExecActorSystem();
    if (stopped) { stopped = 0; if (!ListOpen()) GV_PauseLevel &= ~GV_PAUSE_MENU; }
    if (passes && ListOpen()) GV_PauseLevel |= GV_PAUSE_MENU;
    if (crawling && ListOpen() && Interrupted()) { int right = menus->field_2A_state == MENU_RIGHT_OPEN; printf("[vr] list closed: status %x game %x\n", GM_PlayerStatus, GM_GameStatus); menus->field_2A_state = MENU_CLOSED; GV_PauseLevel &= ~GV_PAUSE_MENU; if (right) menu_weapon_update_helper2_helper2_8003E3B0(menus); else menu_item_close(menus); }
#ifdef VR_TRACE
    { static int was = -1; int now = GV_PauseLevel | (menus ? menus->field_2A_state : 0) << 8 | (GM_GameStatus & STATE_GAME_OVER ? 1 << 16 : 0); if (now != was) printf("[pause] %d level %d menu %d status %x game %x load %x active %d\n", GV_Time, GV_PauseLevel, menus ? menus->field_2A_state : -1, GM_PlayerStatus, GM_GameStatus, GM_LoadRequest, Active()); was = now; }
#endif
    passes = 0; }
static unsigned touched; static int radar_flags, codec_open, card_open, list_open; static void Situation(void); static void Skeleton(void);
extern int VrGuarded(void (*)(int), int, const char *);
/* Walls you cannot see (panes, the far side of rooms no camera ever showed) stop bullets too, so the beam has to know about them. */
static void Beam(void) {
    const float *h = scene.hand; float o[3], d[3]; MAP *map = GM_PlayerControl->map; if (!map) return; for (int k = 0; k < 3; k++) { o[k] = h[k * 4 + 1] * 30 + h[k * 4 + 2] * 32 + h[k * 4 + 3]; d[k] = -h[k * 4 + 1]; }
    for (int at = 0; at < 60000; at += 10000) { SVECTOR a, b, n; float A[3], B[3], part = 1; for (int k = 0; k < 3; k++) { A[k] = o[k] + d[k] * at; B[k] = A[k] + d[k] * 10000; if (A[k] > 32000 || A[k] < -32000) return; float end = B[k] > 32000 ? 32000 : B[k] < -32000 ? -32000 : B[k]; if (end != B[k] && (end - A[k]) / (B[k] - A[k]) < part) part = (end - A[k]) / (B[k] - A[k]); }
        setVector(&a, A[0], A[1], A[2]); setVector(&b, A[0] + (B[0] - A[0]) * part, A[1] + (B[1] - A[1]) * part, A[2] + (B[2] - A[2]) * part);
        if (HZD_OnlineHazardCheck(map->hzd, &a, &b, HZD_CHK_ALL, HZD_SEG_NO_PLAYER)) { HZD_GetOnlinePoint(&b); void *w = HZD_GetOnlineHazard(); if (HZD_HAZARD_IS_WALL(w)) HZD_NormalVector(w, &n); else { HZD_FLR *f = HZD_HAZARD_POINTER(w); setVector(&n, f->p1.h, f->p3.h, f->p2.h); }
            scene.beam = 1; scene.beam_at[0] = b.vx; scene.beam_at[1] = b.vy; scene.beam_at[2] = b.vz; scene.beam_normal[0] = n.vx; scene.beam_normal[1] = n.vy; scene.beam_normal[2] = n.vz; return; }
        if (part < 1) return; } }
static void Capture(int which) {
    DG_CHANL *ch = &DG_Chanls[1]; CONTROL *c = GM_PlayerControl; static int was;
    if (!parts) { parts = malloc(MAX_PARTS * sizeof *parts); quads = malloc(MAX_QUADS * sizeof *quads); effects = malloc((MAX_EFFECTS + 1) * sizeof *effects);
        if (!parts || !quads || !effects) { fputs("vr: out of memory\n", stderr); abort(); } }
    static int away; int fp = input.enabled && FirstPersonAllowed();      /* a scene that cuts twice must not flash your own view in between */
    if (!fp) away = 6; else if (away && !VrTestPlayer() && away--) fp = 0;
    scene.magic = 0x5652534e; scene.tick++; scene.flags = 0; scene.n_parts = scene.n_quads = scene.n_effects = 0;
    scene.parts = (uint32_t)parts; scene.quads = (uint32_t)quads; scene.effects = (uint32_t)effects;
    ToFloat(&ch->eye, eye); memcpy(scene.camera, eye, sizeof eye); scene.screen = ch->screen;
    if (GM_PlayerBody && GM_PlayerBody->objs && c) {
        int st = GM_PlayerStatus, stance = GM_PlayerStance;
        scene.flags |= VR_PLAYER | (fp ? VR_FIRST_PERSON : 0) | (GM_AlertMode >= ALERT_ACTIVE ? VR_ALERT : 0) | (st & PLAYER_ATTACK || Scoped() ? VR_AIMING : 0) | (st & PLAYER_INTRUDE ? VR_INTRUDE : 0)
            | ((st & PLAYER_PAD_OFF) || (GM_GameStatus & STATE_PADRELEASE) ? VR_PAD_OFF : 0) | (st & PLAYER_CB_BOX ? VR_BOX : 0) | (st & PLAYER_CAUTION ? VR_ON_WALL : 0)
            | (GM_GameStatus & STATE_NVG ? VR_NVG : 0) | (GM_GameStatus & STATE_THERMG ? VR_THERMAL : 0) | ((stopped ? GV_PauseLevel & ~GV_PAUSE_MENU : GV_PauseLevel) || crawling ? VR_MENU : 0)
            | (GM_Weapon == WP_Socom ? VR_RELEASE_FIRE : 0) | radar_flags;
        radar_flags = 0;
        scene.player[0] = c->mov.vx; scene.player[1] = c->mov.vy; scene.player[2] = c->mov.vz; scene.foot = Foot(c); scene.facing = c->rot.vy & 4095;
        scene.ceiling = c->levels[1];
        scene.stance = stance; scene.weapon = GM_Weapon; scene.item = GM_Item; scene.ammo = GM_Weapon >= 0 ? GM_Weapons[GM_Weapon] : 0; scene.magazine = GM_Magazine;
        scene.life = GM_Vitality; scene.life_max = GM_VitalityMax;
    }
    scene.scope = fp ? HandScope() : SCOPE_NONE; scene.zoom = GM_Camera.zoom; if (!scene.scope) scene.sway[0] = scene.sway[1] = 0;
    GearScene(&scene); if (crawling) scene.flags &= ~(VR_WEAPONS | VR_ITEMS);
    scene.ride = fp ? Ride() : RIDE_NONE; if (scene.ride) { const MATRIX *head = &GM_PlayerBody->objs->objs[6].world; scene.flags |= VR_RIDE; scene.stance = 0; scene.ceiling = 32000; scene.weapon = scene.item = -1; scene.gun = -1; scene.flags &= ~(VR_INTRUDE | VR_AIMING);
        scene.carrier = scene.ride == RIDE_JEEP && Takabe_JeepSystem.control ? Takabe_JeepSystem.control->rot.vy & 4095 : 0;
        if (scene.ride != RIDE_FIGHT) { static float still[3]; static int since; int fresh = !since || GV_Time != since + 1; since = GV_Time;      /* on the table he is shaken: his body jerks, your eyes must not */
            for (int k = 0; k < 3; k++) { int at = head->t[k] + (head->m[k][1] * 70 + head->m[k][2] * 70) / 4096; if (fresh || scene.ride != RIDE_TABLE) still[k] = at; else still[k] += (at - still[k]) * 0.06f; scene.player[k] = (int)still[k]; } scene.foot = scene.player[1] - 1650; } }
    if (fp && GM_PlayerBody->objs->n_models > 4) ToFloat(&GM_PlayerBody->objs->objs[4].world, scene.hand);
    memset(scene.stage, 0, sizeof scene.stage); { const char *n = GM_GetArea(0); if (n) strncpy(scene.stage, n, 11); }
    if (fp) {
        for (int i = 0; i < ch->objs_index; i++) { DG_OBJS *o = ch->queue[i];
            if (o && (!(o->flag & DG_FLAG_INVISIBLE) || (o == PlayerObjs() && !(GM_PlayerStatus & PLAYER_CB_BOX)) || OwnScope(o)) && (!o->group_id || (o->group_id & DG_CurrentGroupID))) CaptureObjs(o, which, 0); }
        PropsLight(parts, quads, scene.n_quads, scene.arm[1].fore); Props(&scene, &input, parts, quads, MAX_PARTS, MAX_QUADS);
        for (int i = ch->prim_index; i < ch->queue_size; i++) if (ch->queue[i]) CapturePrim((DG_PRIM *)ch->queue[i], which); }
    scene.beam = 0; if (fp && GM_Weapon == WP_Socom && input.hand_valid) Beam();
    if (DG_UnDrawFrameCount > 0) scene.flags |= VR_LOADING;
    if (codec_open) scene.flags |= VR_CODEC | (list_open ? VR_CONTACTS : 0); if (card_open) { card_open--; scene.flags |= VR_CARD; }
    if (GM_GameStatus & (STATE_DEMO | STATE_PADDEMO)) scene.flags |= VR_SCENE;
    if (GM_GameStatus & STATE_GAME_OVER) scene.flags |= VR_GAME_OVER;
    if (fp && PanelState() == PANEL_CHOOSING) scene.flags |= VR_PANEL;
    scene.ahead = 1; scene.still = 0; if (fp && ListOpen() && input.slow) { if (!crawling && to_go <= 0) to_go = 1; scene.flags |= VR_SLOW; scene.ahead = to_go > 0 ? to_go : 1; scene.still = !passes; }
    scene.moment = 0; scene.spotters = 0; if (fp && (moment || after)) { scene.flags |= VR_MOMENT; scene.moment = moment ? (float)moment / moment_all : 0; if (!ListOpen()) { scene.ahead = to_pass > 0 ? to_pass : 1; scene.still = !passing; }
        for (int i = 0; i < spots && scene.spotters < 4; i++) { WatcherWork *w = spot[i].who; if (!Here(w) || !w->body.objs || w->body.objs->n_models < 7) continue; VrSpotter *v = &scene.spotter[scene.spotters++]; v->body = (uint32_t)w->body.objs; v->gun = (uint32_t)w->weapon.objs; v->down = spot[i].down; for (int k = 0; k < 3; k++) v->at[k] = w->body.objs->objs[6].world.t[k]; } }
    scene.ask = 0; scene.duel = DUEL_NONE; if (fp) { if (!scene.ride) Situation(); Skeleton(); Foe(); }
    if (fp && was && c) {                                                                    /* write down anything that should not happen, for the problem report */
        static SVECTOR p; static int tick, told, steps; int dx = c->mov.vx - p.vx, dy = c->mov.vy - p.vy, dz = c->mov.vz - p.vz, d = SquareRoot0(dx * dx + dz * dz); steps++;
        if (GV_Time == tick + 1 && (d > (moment || after ? 420 : 260) || dy > 450 || dy < -450) && told < 40) { told++; printf("[odd] jump %d,%d,%d to %d,%d,%d floor %d/%d on %d r %d flags %x status %x map %x step %d,%d\n", p.vx, p.vy, p.vz, c->mov.vx, c->mov.vy, c->mov.vz, c->levels[0], c->levels[1], c->grounded, c->r_sphere, c->skip_flag, GM_PlayerStatus, c->map ? c->map->index : 0, (int)input.step[0], (int)input.step[1]); }
        if (bars && (GV_Time & 127) == 1) printf("[bars] first person under black bars\n");
        if (steps == 1 || steps == 60 || steps == 300) printf("[spot] %s %d,%d,%d floor %d/%d on %d r %d height %d status %x run %d\n", scene.stage, c->mov.vx, c->mov.vy, c->mov.vz, c->levels[0], c->levels[1], c->grounded, c->r_sphere, c->height, GM_PlayerStatus, (int)scene.run_speed);
        p = c->mov; tick = GV_Time; }
    if (fp != was) printf("[vr] %s\n", fp ? "first person" : "big screen");
    was = fp; host_vr_scene(&scene); }

/* --- hooks --- */
void __real_DG_ScreenChanl(DG_CHANL *c, int i); void __real_DG_PrimChanl(DG_CHANL *c, int i); void __real_GV_UpdatePadSystem(void); void __real_MgsVideoTagChannel(void *env, int mode);
void *__real_NewTenage(SVECTOR *pos, SVECTOR *step, int fuse, int type, int model);
static int Active(void) { return input.enabled && (scene.flags & VR_FIRST_PERSON); }
static void FromFloat(const float *a, MATRIX *m) {
    for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) { float v = a[r * 4 + c] * 4096; m->m[r][c] = v > 4096 ? 4096 : v < -4096 ? -4096 : (short)v; } m->t[r] = (long)a[r * 4 + 3]; } }

/* While you are Snake, the game's camera is your head: weather, water, lens flares, sprites and item names follow it. */
void __real_DG_MakeCameraMatrix(DG_CHANL *c, SVECTOR *from, SVECTOR *to, int screen);
void __wrap_DG_MakeCameraMatrix(DG_CHANL *c, SVECTOR *from, SVECTOR *to, int screen) {
    __real_DG_MakeCameraMatrix(c, from, to, screen);
    if (c != DG_Chanl(0) || !Active()) return;
    MATRIX *e = &c->eye, *v = &c->eye_inv; FromFloat(input.head, e); c->screen = 320; float at[12]; memcpy(at, input.head, sizeof at);
    if (scene.scope == SCOPE_LAUNCHER && input.hand_valid) {      /* its sight looks where the launcher points: marks and lock-on belong there */
        for (int r = 0; r < 3; r++) { at[r * 4] = -input.hand[r * 4]; at[r * 4 + 1] = -input.hand[r * 4 + 2]; at[r * 4 + 2] = -input.hand[r * 4 + 1]; } FromFloat(at, e); }
    for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) v->m[r][k] = e->m[k][r];
    for (int r = 0; r < 3; r++) { float t = 0; for (int k = 0; k < 3; k++) t -= at[k * 4 + r] * at[k * 4 + 3]; v->t[r] = (long)t; } }

/* Distance fog: the game fades its models by distance from its own camera. In first person the app does that per pixel instead. */
extern void FogTransChanl_800D63B0(DG_CHANL *, int); extern short *s12c_800DAA4C, *s12c_800DAA44; extern int s12c_800DA428, s12c_800DA434;
static int FogActive(void) { DG_CHANLFUNC f = DG_SetChanlSystemUnits(DG_TRANS_CHANL, NULL); DG_SetChanlSystemUnits(DG_TRANS_CHANL, f); return f == FogTransChanl_800D63B0; }
static void OwnFog(void) {
    static short none[1024]; scene.fog_start = scene.fog_range = 0; if (!FogActive()) return;
    if (Active()) s12c_800DAA4C = none + 256; else if (s12c_800DAA4C == none + 256) s12c_800DAA4C = s12c_800DAA44 - s12c_800DA428;
    scene.fog_start = s12c_800DA428 * 0.256f; scene.fog_range = s12c_800DA434 * 0.256f; if (scene.fog_range < 0.256f) scene.fog_range = 0.256f; }

/* What the radar shows, so the app can turn its map to match where you look. */
void __real_MgsRadarPresent(MgsRadarFrame f);
static int radar_round;
void __wrap_MgsRadarPresent(MgsRadarFrame f) { __real_MgsRadarPresent(f); if (f.active && !f.y) { radar_flags = VR_RADAR_ON | (f.mode == MGS_RADAR_MAP && f.recovery_counter <= 0 ? VR_RADAR_MAP : 0); radar_round = radar_round && radar_flags & VR_RADAR_MAP; } else radar_round = 0; }
/* The map was a little window, wider than high. On a round dial that turns with you it has to reach as far up and down as to the sides, and needs no black frame. */
extern int MENU_RadarRangeH, MENU_RadarRangeV; TILE *__real_menu_render_rect_8003DB2C(MenuPrim *prim, int x, int y, int w, int h, int rgb);
TILE *__wrap_menu_render_rect_8003DB2C(MenuPrim *prim, int x, int y, int w, int h, int rgb) { static TILE none; if (radar_round && !rgb && (w == 1 || h == 1)) return &none; return __real_menu_render_rect_8003DB2C(prim, x, y, w, h, rgb); }
/* The game puts the radar away while a list is open, for its list needs the room and nothing moves anyway. Now that things do move it stays. Marks before and
 * after its drawing commands let the app draw it on a picture of its own, so nothing is in its way. Later commands are drawn first. */
static void (*radar_was)(MenuWork *, u_long *);
static void Mark(MenuWork *work, u_long *ot, unsigned what) { DR_TPAGE *t; _NEW_PRIM(t, work->prim); setlen(t, 1); t->code[0] = 0xf5000080u | what; addPrim(ot, t); }
static void Radar(MenuWork *work, u_long *ot) {
    const int state = work->field_2A_state, own = Active() && input.round_radar, stay = own && input.slow && ListOpen() && !(GV_PauseLevel & ~GV_PAUSE_MENU), high = MENU_RadarRangeV, time = GV_Time; radar_flags = 0; if (!own) { radar_was(work, ot); return; }
    Mark(work, ot, 0x20); radar_round = 1; MENU_RadarRangeV = MENU_RadarRangeH; if ((time & 7) < 2) GV_Time = time + 2;      /* its dots blink, four times a second: not in the corner of your eye */
    if (stay) work->field_2A_state = MENU_CLOSED; radar_was(work, ot); if (stay) work->field_2A_state = state; GV_Time = time; MENU_RadarRangeV = high;
    if (radar_round && radar_flags) { DRAWENV e; int left = GV_Clock ? 320 : 0; DG_SetDefDrawEnv(&e, left + 235, 8, 69, 69); e.ofs[0] = left + 269; e.ofs[1] = 42; e.isbg = 0; SetDrawEnv(&work->radar.dr_env[GV_Clock], &e); }
    radar_round = 0; if (radar_flags) Mark(work, ot, radar_flags & VR_RADAR_MAP ? 0x40 : 0); }
void __real_menu_radar_init_8003B474(MenuWork *work); void __wrap_menu_radar_init_8003B474(MenuWork *work) { __real_menu_radar_init_8003B474(work); radar_was = work->field_2C_modules[MENU_RADAR]; work->field_2C_modules[MENU_RADAR] = Radar; }
void __wrap_DG_ScreenChanl(DG_CHANL *c, int i) {
    __real_DG_ScreenChanl(c, i);
    DG_OBJS *p = PlayerObjs();
    OwnFog();
    if (!Active() || !input.hand_valid || !p || p->n_models <= 4) return;
    /* Snake's right hand is your right hand. Held weapons, their lasers, muzzle flashes and bullets all start from this matrix. */
    MATRIX *hand = &p->objs[4].world, held; FromFloat(input.hand, hand);
    held = *hand; MATRIX view = c->eye_inv; DG_AdjustOverscan(&view);
    for (int k = 0; k < c->objs_index; k++) { DG_OBJS *o = c->queue[k]; if (!o || o->root != hand) continue;
        o->world = held; for (int n = 0; n < o->n_models; n++) { o->objs[n].world = held; gte_CompMatrix(&view, &held, &o->objs[n].screen); } } }
/* His breath in the cold hangs in front of his face, and that is where your eyes are. The game leaves it out in its own first-person view as well. */
void __real_AN_Breath(MATRIX *head); void __wrap_AN_Breath(MATRIX *head) { DG_OBJS *p = PlayerObjs(); if (!(Active() && p && p->n_models > 6 && head == &p->objs[6].world)) __real_AN_Breath(head); }
static int captured;
void __wrap_DG_PrimChanl(DG_CHANL *c, int i) { __real_DG_PrimChanl(c, i); drawing = captured = 1; if (!VrGuarded(Capture, i, "vr")) { scene.n_parts = scene.n_quads = scene.n_effects = 0; scene.flags &= ~VR_FIRST_PERSON; host_vr_scene(&scene); } }
/* The Codec, movies and the game-over screen switch 3D drawing off altogether. The app must still hear about every tick. */
void __real_DG_SortChanlSystem(int which);
void __wrap_DG_SortChanlSystem(int which) { captured = 0; __real_DG_SortChanlSystem(which); if (!captured) { drawing = 0; Capture(which); } }

static int (*other_control)(GV_ACT *);                            /* a boss fight's own movement code (the tank) */
static int Usual(GV_ACT *a) { return other_control ? other_control(a) : 0; }

/* ---- direct control ----
 * On the PS1 a button started an animation and the animation moved Snake: a late start, a wide turn, sticking to walls.
 * Here you move, at once and in any direction, and he goes with you through the game's own collision checks. His
 * animations still run where the game needs them (footsteps guards can hear, crawling, vents), but they no longer steer. */
#define SNA(f) extern void f(SnaInitWork *, int)
SNA(sna_anim_idle_8005275C); SNA(sna_anim_crouch_800527DC); SNA(sna_anim_prone_idle_800528BC); SNA(sna_anim_prone_move_800529C0); SNA(sna_anim_run_begin_80053B88); SNA(sna_anim_run_8005292C); SNA(sna_anim_duct_move_80054424); SNA(sna_anim_duct_idle_80054488);
SNA(sna_anim_box_idle_800553EC); SNA(sna_anim_box_move_8005544C); SNA(sna_anim_box_stop_800554B4); SNA(sna_anim_shoot_weapon_80056B88); SNA(sna_anim_rungun_80056C3C); SNA(sna_anim_rungun_begin_80056BDC); SNA(sna_anim_punch_80058C10);
SNA(sna_anim_wall_idle_and_c4_80052A5C); SNA(sna_anim_wall_move_80052BA8); SNA(sna_anim_wall_crouch_80052CCC); SNA(sna_anim_claymore_80057474);
SNA(sna_anim_prone_begin_80053BE8); SNA(sna_anim_prone_standup_80053D74); SNA(sna_anim_choke_80058E88); SNA(sna_anim_choke_drag_80059054); SNA(sna_anim_choke_rechoke_80058EF4);
static SnaInitWork *Sna(void) { return sna_800ABBA0 && GM_PlayerBody == &sna_800ABBA0->body ? sna_800ABBA0 : NULL; }
static int In(const void *const *l) { SnaInitWork *w = Sna(); if (w) for (; *l; l++) if ((void *)w->field_9B8_fn_anim == *l) return 1; return 0; }
static int Holding(void) { static const void *const l[] = {sna_anim_choke_80058E88, sna_anim_choke_drag_80059054, sna_anim_choke_rechoke_80058EF4, 0}; return In(l); }
static int Settled(void) { static const void *const l[] = {sna_anim_idle_8005275C, sna_anim_crouch_800527DC, sna_anim_prone_idle_800528BC, sna_anim_prone_move_800529C0, sna_anim_run_begin_80053B88, sna_anim_run_8005292C, 0}; return In(l); }
/* On the pad he punches, punches and kicks if the button comes again within a fifth of a second. No fist is that quick, so here every punch of yours
 * lands by itself, one that comes a little early waits its turn, and the third in a row has the force of the kick. */
static int row, row_at, heavy, queued; static int Punching(void) { static const void *const l[] = {sna_anim_punch_80058C10, 0}; return In(l); }
#ifdef VR_TRACE
int vr_test_weak; static void Weaken(void) { int n; TARGET *t; if (!vr_test_weak) return; GM_GetTargets(&n, &t); if (vr_test_weak == -2 && n > 2 && t[2].side == ENEMY_SIDE && t[2].vital > 0 && t[2].vital <= 32) t[2].vital = 448; if (vr_test_weak < 0) { static int was[64][3]; for (int i = 0; i < n && i < 64; i++) if (t[i].side == ENEMY_SIDE && (was[i][0] != t[i].class || was[i][1] != t[i].vital || t[i].damaged)) { was[i][0] = t[i].class; was[i][1] = t[i].vital; printf("[aim] %d target %d class %x vital %d damaged %x by %d how %d at %d %d %d size %d %d %d\n", GV_Time, i, t[i].class, t[i].vital, t[i].damaged, t[i].damage, t[i].a_mode, t[i].center.vx, t[i].center.vy, t[i].center.vz, t[i].size.vx, t[i].size.vy, t[i].size.vz); } return; } for (int i = 0; i < n; i++) if (t[i].class && t[i].side == ENEMY_SIDE && t[i].vital > vr_test_weak && t[i].vital < 9000) { printf("[weak] target %d had %d\n", i, t[i].vital); t[i].vital = vr_test_weak; } }
#endif
static int blow_at, blow_way; void Foe(void);
/* A blow goes at whoever stands about where you look, not a hand's breadth past him. */
static void Take(void) { int yaw = -1, pitch = 0, h = input.heading, d; blow_at = -99; if (!GM_PlayerBody || GM_PlayerBody->objs->n_models < 7 || !GM_PlayerControl->map) return; GM_GetHomingTarget2(&GM_PlayerBody->objs->objs[6].world, h, &yaw, &pitch, GM_PlayerControl->map->index, 2000, 640); if (yaw < 0) return; d = ((yaw - h + 2048) & 4095) - 2048; if (d < 640 && d > -640) blow_at = GV_Time, blow_way = yaw & 4095; }
static unsigned Fist(void) { if (!scene.ride) Take(); row = GV_Time - row_at < 40 ? row + 1 : 1; row_at = GV_Time; heavy = row >= 3 || moment ? 10 : 0; if (heavy) row = 0; return PAD_CIRCLE; }      /* a guard still staring at you goes down with the first one */
void __real_GM_SetPowerTarget(TARGET *t, int mode, int how, int life, int faint, SVECTOR *force);
void __wrap_GM_SetPowerTarget(TARGET *t, int mode, int how, int life, int faint, SVECTOR *force) {
    char *me = (char *)GM_PlayerControl; int mine = me && (char *)t > me && (char *)t < me + 4096; SVECTOR far_; if (heavy && how == 3 && mine && (Punching() || scene.ride == RIDE_FIGHT)) { heavy = 0; how = 4; faint = 3; far_ = *force; far_.vx *= 2; far_.vz *= 2; force = &far_; }
    __real_GM_SetPowerTarget(t, mode, how, life, faint, force); }
static int Tilting(void) { static const void *const l[] = {sna_anim_prone_begin_80053BE8, sna_anim_prone_standup_80053D74, 0}; return In(l); }
SNA(sna_anim_enter_duct_80053E9C); static int Entering(void) { static const void *const l[] = {sna_anim_enter_duct_80053E9C, 0}; return OrdinarySnake() && In(l); }      /* he crawls into a vent by himself: you go in with him */
static int Free(void) {
    static const void *const l[] = {sna_anim_duct_move_80054424, sna_anim_duct_idle_80054488, sna_anim_box_idle_800553EC, sna_anim_box_move_8005544C, sna_anim_box_stop_800554B4, sna_anim_shoot_weapon_80056B88, sna_anim_rungun_80056C3C, sna_anim_rungun_begin_80056BDC,
        sna_anim_punch_80058C10, sna_anim_wall_idle_and_c4_80052A5C, sna_anim_wall_move_80052BA8, sna_anim_wall_crouch_80052CCC, sna_anim_claymore_80057474, 0};
    return !(GM_PlayerStatus & (PLAYER_PAD_OFF | PLAYER_DAMAGED | PLAYER_DOWNED)) && !(GM_GameStatus & STATE_PADRELEASE) && (Settled() || In(l)); }

/* Through a scope the view is the game's own; turning your hand turns it. */
/* The rifle goes where the barrel goes. What the game itself adds, his shaking hands and the kick of a shot, stays: only Diazepam helps against the first. */
static void Barrel(CONTROL *c) {
    static float sway[2]; static int since, set[2]; int d[2] = {((c->turn.vy - set[0] + 2048) & 4095) - 2048, c->turn.vx - set[1]};
    if (GV_Time != since + 1) sway[0] = sway[1] = 0; else for (int k = 0; k < 2; k++) if (d[k] > -300 && d[k] < 300) sway[k] = sway[k] * 0.96f + d[k];
    since = GV_Time; scene.sway[0] = sway[0]; scene.sway[1] = sway[1]; int x = (int)(input.barrel[1] + sway[1] + 8192.5f) - 8192;
    c->turn.vy = c->rot.vy = (int)(input.barrel[0] + sway[0] + 8192.5f) & 4095; c->turn.vx = c->rot.vx = x < -1000 ? -1000 : x > 1000 ? 1000 : x; set[0] = c->turn.vy; set[1] = c->turn.vx; }
static int Steering(void) { return input.enabled && input.steer && !HandScope() && GM_Weapon != WP_Nikita && Scoped() && !(GM_PlayerStatus & PLAYER_PAD_OFF); }
/* ---- walking ----
 * The game pushes Snake out of walls after each step, and assumes the small steps of his own run. Next to two crates that do not quite line up,
 * a larger step can throw him up to 1.8 m, straight through one of them. So the way is worked out here first, a few centimetres at a time:
 * never through a wall, never off the floor. The game then only has to accept the result. */
static int Room(CONTROL *c, SVECTOR *p, SVECTOR *v) {                                       /* distance to the nearest wall at this spot (v: toward it), at most 500 */
    SVECTOR at = *p, near[2]; if (HZD_NearHazardCheck(c->map->hzd, &at, 500, HZD_CHK_SEGMENT, c->seg_flag) <= 0) return 500;
    HZD_GetNearVector(near); *v = near[0]; v->vy = 0; return SquareRoot0(near[0].vx * near[0].vx + near[0].vz * near[0].vz); }
static int Ground(CONTROL *c, int x, int y, int z, int *level) { SVECTOR p = {x, y, z}; int l[2]; if (!(HZD_LevelHazardCheck(c->map->hzd, &p, HZD_CHK_FLOOR) & 1)) return 0; HZD_GetLevelHeight(l); *level = l[0]; return 1; }
static int Fits(CONTROL *c, SVECTOR *from, SVECTOR *to, int radius, int had) {                 /* may he stand there, coming from here? He steps onto anything up to 75 cm high, as in the game: that is the way out of the harbour water */
    SVECTOR v; int room = Room(c, to, &v), level; if (room < radius - 25 && room < had) return 0;      /* already squeezed in: only ways out */
    if ((from->vx != to->vx || from->vz != to->vz) && HZD_OnlineHazardCheck(c->map->hzd, from, to, HZD_CHK_SEGMENT, c->seg_flag)) return 0;
    if (!Ground(c, to->vx, c->mov.vy, to->vz, &level)) return 0;
    return level < c->levels[0] + 760 || c->levels[0] < -30000; }
static void Walk(CONTROL *c, const int *want, SVECTOR *end) {
    SVECTOR p = c->mov; int radius = c->r_sphere > 450 ? 450 : c->r_sphere, far_ = SquareRoot0(want[0] * want[0] + want[1] * want[1]), n = far_ / 40 + 1, level, spare = 90; if (c->hzd_height != -0x7fff) p.vy = c->hzd_height;
    int known = Ground(c, p.vx, c->mov.vy, p.vz, &level); if (c->levels[0] < -30000) p.vy = c->mov.vy - c->height + 750;
    for (int i = 0; i < n; i++) {
        int dx = want[0] * (i + 1) / n - want[0] * i / n, dz = want[1] * (i + 1) / n - want[1] * i / n; SVECTOR v = {0}, best = p; int had = Room(c, &p, &v), done = 0;
        for (int way = 0; way < 3 && !done; way++) {                                         /* straight on; else along x; else along z */
            SVECTOR q = p; if (way != 2) q.vx += dx; if (way != 1) q.vz += dz; if (way && (way == 1 ? !dx : !dz)) continue;
            for (int k = 0; k < 6; k++) { int room = Room(c, &q, &v); if (room >= radius || room == 0) break; int out = radius - room; if (out > 60) out = 60; if (had < radius - 40) { if (out > spare) out = spare; if (out <= 0) break; spare -= out; } q.vx -= v.vx * out / room; q.vz -= v.vz * out / room; }      /* slide: out of the nearest wall, by no more than he is in it, and gently after stepping off an edge */
            if (known ? Fits(c, &p, &q, radius, had) : !HZD_OnlineHazardCheck(c->map->hzd, &p, &q, HZD_CHK_SEGMENT, c->seg_flag)) best = q, done = 1; }
        if (!done) break;
        p = best; }
    end->vx = p.vx; end->vz = p.vz; }
static SVECTOR good; static MAP *good_map; static CONTROL *good_for; static char good_stage[12];
static SVECTOR trail[8]; static int trail_n;
static int Same(CONTROL *c) { const char *n = GM_GetArea(0); return good_for == c && good_map == c->map && n && !strncmp(good_stage, n, 11); }      /* still the same visit to the same place */
static void Remember(CONTROL *c) {
    if (!Same(c)) { const char *n = GM_GetArea(0); good_for = c; good_map = c->map; strncpy(good_stage, n ? n : "", 11); trail_n = 0; }
    good = c->mov; if (!trail_n || !(GV_Time & 63)) trail[trail_n++ & 7] = good; }
static void Settle(CONTROL *c) { int r = c->r_sphere, t = c->skip_flag; c->step.vx = c->step.vy = c->step.vz = 0; c->r_sphere = 1; c->skip_flag |= CTRL_SKIP_TRAP; c->levels[0] = -32000; GM_ActControl(c); c->r_sphere = r; c->skip_flag = t; }      /* let the game work out height and floor here */
static void Unstick(CONTROL *c) { if (!trail_n || !Same(c)) return; c->mov = trail[trail_n > 7 ? trail_n & 7 : 0]; trail[0] = c->mov; trail_n = 1; Settle(c); printf("[vr] unstick: to %d %d %d\n", c->mov.vx, c->mov.vy, c->mov.vz); }      /* asked for in the options: some seconds back in time */
static int touching, touch_dir;                                       /* the wall you are standing against */
static int Drive(GV_ACT *a) {
    CONTROL *c = GM_PlayerControl; scene.granted[0] = scene.granted[1] = 0;
    if (c && input.unstick && c->map) Unstick(c);
    if (c && Steering()) { int y, p; GearTurn(&input, &y, &p); c->turn.vy = (c->turn.vy + y) & 4095; int x = c->turn.vx + p; c->turn.vx = x < -512 ? -512 : x > 512 ? 512 : x; return Usual(a); }
    if (c && Active() && scene.scope && input.hand_valid && !(GM_PlayerStatus & PLAYER_PAD_OFF)) { Barrel(c); return Usual(a); }
    if (!Active() || !c || c->r_sphere < 0 || !c->map) return Usual(a);
    if (Tilting() && !input.original) { c->step.vx = c->step.vz = 0; if (!Usual(a)) GM_ActControl(c); return 1; }      /* lying down slides his middle forward, getting up slides it back; you stay where you are */
    if (!Free()) return Usual(a);
    if (input.original) { if (!Usual(a)) GM_ActControl(c); if (c->grounded & 1 && c->levels[0] > -30000) Remember(c); return 1; }
    int own = c->step.vx * c->step.vx + c->step.vz * c->step.vz;                            /* learn how fast he runs, so guards and timers stay fair */
    if ((GM_PlayerStatus & PLAYER_MOVE) && GM_PlayerStance == 0 && own > 25 * 25 && own < 250 * 250) { float v = (float)SquareRoot0(own); scene.run_speed = scene.run_speed ? scene.run_speed + (v - scene.run_speed) * 0.1f : v; }
    if (!(GM_PlayerStatus & PLAYER_CAUTION)) c->rot.vy = c->turn.vy = GV_Time - blow_at < 7 && GV_Time >= blow_at ? blow_way : input.heading;
    { SnaInitWork *w = Sna(); if (w && Punching() && w->field_9BC_anim_frame == 1) w->field_9BC_anim_frame = 4; }      /* his arm swings back first; yours has done that already */
    static float left[2]; int want[2], before[2] = {c->mov.vx, c->mov.vz};                  /* carry fractions of a millimetre over */
    for (int k = 0; k < 2; k++) { float w = input.step[k] + left[k]; w = w > 330 ? 330 : w < -330 ? -330 : w; want[k] = (int)w; left[k] = w - want[k]; }
#ifdef VR_TEST_SCENE
    extern int vr_test_old; if (vr_test_old) { c->step.vx = want[0]; c->step.vz = want[1]; GM_ActControl(c); goto moved; }
#endif
    { int far_ = SquareRoot0(want[0] * want[0] + want[1] * want[1]), r = c->r_sphere, level; if (far_ > (moment || after ? 320 : 210)) { const int most = moment || after ? 320 : 210; want[0] = want[0] * most / far_; want[1] = want[1] * most / far_; }      /* while time is stretched one of its steps covers several of yours */
        SVECTOR to = c->mov; if (want[0] || want[1] || r < 450) Walk(c, want, &to); int dx = to.vx - c->mov.vx, dz = to.vz - c->mov.vz;
        c->mov.vx = to.vx; c->mov.vz = to.vz; c->step.vx = c->step.vz = 0; c->r_sphere = 1; if (!Usual(a)) GM_ActControl(c);      /* height, turning, messages, trigger zones: the game's own */
        c->r_sphere = r; c->step.vx = dx; c->step.vz = dz;
        if (Ground(c, c->mov.vx, c->mov.vy, c->mov.vz, &level)) { if (c->grounded & 1) Remember(c); }
        else if (Same(c)) { printf("[vr] rescue: no ground at %d %d %d, back to %d %d %d\n", c->mov.vx, c->mov.vy, c->mov.vz, good.vx, good.vy, good.vz); c->mov = good; Settle(c); } }
#ifdef VR_TEST_SCENE
moved:
#endif
    touching = c->n_touches > 0; if (touching) touch_dir = GV_VecDir2(&c->vecs[0]);
    if (GM_Weapon != WP_C4) c->n_touches = 0;                                                /* no pressing yourself flat by accident; only charges need a wall at your back */
    for (int k = 0; k < 2; k++) { int moved = (k ? c->mov.vz : c->mov.vx) - before[k], w = want[k]; scene.granted[k] = w > 0 ? (moved < 0 ? 0 : moved > w ? w : moved) : (moved > 0 ? 0 : moved < w ? w : moved); }
    return 1; }

extern int GM_GetNoiseSound(int, int); extern void *NewAfterSe(short, short);
static int Knock(const float *at, const float *dir, int reach) {                            /* a tap on a wall: guards come and look */
    SVECTOR from = {(short)(at[0] - dir[0] * 250), (short)(at[1] - dir[1] * 250), (short)(at[2] - dir[2] * 250)}, to = {(short)(at[0] + dir[0] * reach), (short)(at[1] + dir[1] * reach), (short)(at[2] + dir[2] * reach)};
    static int cool; if (GV_Time - cool < 6 && GV_Time >= cool) return 1;
    if (!HZD_OnlineHazardCheck(GM_PlayerControl->map->hzd, &from, &to, HZD_CHK_D_SEGMENT | HZD_CHK_F_SEGMENT, HZD_SEG_NO_PLAYER)) return 0;
    int atr = HZD_GetOnlineHazardAtr(); if (((atr >> 8) & 7) < 4) NewAfterSe((short)GM_GetNoiseSound(atr, 0), 1);
    cool = GV_Time;
#ifdef VR_TEST_SCENE
    printf("[snake] t%d knock\n", GV_Time);
#endif
    return 1; }

/* Man to man: the Ninja in the laboratory, and the last fight. Who he is and where he stands. */
void Foe(void) {
    scene.duel = DUEL_NONE; int n; TARGET *t; if (scene.ride == RIDE_FIGHT) scene.duel = DUEL_LAST; else if (!scene.ride && !strncmp(scene.stage, "s08b", 4)) for (int i = 1; i < 96; i++) { CONTROL *c = GM_WhereList[i]; if (c && c->name == 0x30ba) { scene.duel = DUEL_NINJA; scene.foe[0] = c->mov.vx; scene.foe[1] = c->mov.vy; scene.foe[2] = c->mov.vz; } }
    if (scene.duel != DUEL_LAST) return; float best = 1e12f; GM_GetTargets(&n, &t); for (int i = 0; i < n; i++) if (t[i].class && t[i].side == ENEMY_SIDE) { float x = t[i].center.vx - scene.player[0], z = t[i].center.vz - scene.player[2], d = x * x + z * z; if (d < best) best = d, scene.foe[0] = t[i].center.vx, scene.foe[1] = t[i].center.vy, scene.foe[2] = t[i].center.vz; }
    if (best > 1e11f) scene.duel = DUEL_NONE; }
/* With both fists up before his face a blow does a third of its harm and does not throw him down. */
int __real_GM_PowerTarget(TARGET *by); int __wrap_GM_PowerTarget(TARGET *by) {
    TARGET *me = NULL, *t; int n, vital = 0, damage = 0; if (input.guard && scene.duel && Active() && by->side != PLAYER_SIDE && GM_PlayerControl) { GM_GetTargets(&n, &t); for (int i = 0; i < n; i++) if (t[i].side == PLAYER_SIDE && t[i].class & TARGET_POWER && !(t[i].damaged & TARGET_POWER) && &t[i] != by) { int x = t[i].center.vx - GM_PlayerControl->mov.vx, z = t[i].center.vz - GM_PlayerControl->mov.vz; if (x * x + z * z < 500 * 500) me = &t[i], vital = me->vital, damage = me->damage; } }
    int r = __real_GM_PowerTarget(by);
    if (me && me->damaged & TARGET_POWER) { int lost = me->damage - damage, spared = lost * 2 / 3; me->damage -= spared; me->vital += spared; if (me->a_mode == 2 || me->a_mode == 4) me->a_mode = 3; me->force.vx /= 3; me->force.vz /= 3; printf("[duel] %d guarded: %d of %d, life %d to %d\n", GV_Time, lost - spared, lost, vital, me->vital); }
    return r; }

extern int HZD_BindCount(void); extern int N_Binds; extern HZD_BND *Bind; extern int bakudan_count_8009F42C; extern void GM_GetHomingTarget2(MATRIX *, int, int *, int *, int, int, int);
typedef struct { short field_0, field_2_timer; int field_4; int field_8; } Call; extern Call gRadioIncomingCall_8009E708;
static int Hash(unsigned short v, unsigned h) { return !v || v == (unsigned short)h; }
/* What could you do right here, right now? The app turns this into the pop-up hints. */
static void Situation(void) {
    CONTROL *c = GM_PlayerControl; unsigned ask = 0; int st = GM_PlayerStatus, facing = c->rot.vy & 4095;
    if (gRadioIncomingCall_8009E708.field_0 > 0 && gRadioIncomingCall_8009E708.field_2_timer > 0) ask |= ASK_CALL;
    if (Free()) scene.flags |= VR_FREE;
    if (Holding()) { scene.flags |= VR_HOLDING; scene.ask = ask; return; }
    if (c->map && c->map->hzd && !(st & PLAYER_NOT_PLAYABLE)) {
        for (int i = 0; i < N_Binds; i++) { HZD_BND *b = &Bind[i]; int in = 0; if (!(b->field_B_param_e & 4) || !(b->map & c->map->hzd->map) || !Hash(b->field_0, c->evt.name)) continue;
            for (int k = 0; k < c->evt.n_inside && k < 6; k++) if (Hash(b->field_4, c->evt.inside[k])) in = 1;
            if (!in) continue;
            if (b->field_B_param_e & 1) { int d = (facing - b->field_C_param_d) & 4095; if (d > 2048) d = 4096 - d; if (d > b->field_E_param_d_or_512) continue; }
            ask |= ASK_ACTION; }
        if (GM_PlayerStance < 2 && !(st & PLAYER_INTRUDE)) { HZD_GRP *g = c->map->hzd->grp; HZD_TRG *t = g->triggers; for (int i = g->n_triggers; i > 0; i--, t++) if (t->trap.id2 != 255 && t->trap.name_id == 0x73D2) {      /* a vent opening close by */
                int dx = c->mov.vx < t->trap.b1.x ? t->trap.b1.x - c->mov.vx : c->mov.vx > t->trap.b2.x ? c->mov.vx - t->trap.b2.x : 0, dz = c->mov.vz < t->trap.b1.z ? t->trap.b1.z - c->mov.vz : c->mov.vz > t->trap.b2.z ? c->mov.vz - t->trap.b2.z : 0; if (dx + dz < 1300 && t->trap.b1.y < c->mov.vy + 200 && t->trap.b2.y > c->mov.vy - 1500) ask |= ASK_VENT; } } }
    if (touching && Settled()) { int d = (touch_dir - facing) & 4095; if (d > 2048) d = 4096 - d; if (d < 500) ask |= ASK_KNOCK; }
    if (GM_Weapon < 0 && Settled() && GM_PlayerBody->objs->n_models > 6) { int yaw, pitch; GM_GetHomingTarget2(&GM_PlayerBody->objs->objs[6].world, facing, &yaw, &pitch, c->map->index, 1100, 700); if (yaw >= 0) ask |= ASK_GRAB; }
    if (GM_Weapon >= 0 && GM_Weapons[GM_Weapon] <= 0) ask |= ASK_EMPTY;
    if (GM_Weapon == WP_C4 && bakudan_count_8009F42C > 0) ask |= ASK_DETONATE;
    if (GM_Vitality * 4 < GM_VitalityMax && GM_Items[IT_Ration] > 0) ask |= ASK_HEAL;
    { static int alone; if (GM_PlayerStatus & PLAYER_SECOND_AVAILABLE && !input.second_port) { if (++alone > 1800 && alone % 2700 < 330) ask |= ASK_PORT; } else alone = 0; }      /* he reads what comes in on port 1 */
    if (GM_O2 < 700 && GM_Items[IT_GasMask] > 0 && GM_Item != IT_GasMask) ask |= ASK_GAS;
    scene.ask = ask | touched; touched = 0; }
int __real_menu_radio_do_file_mode(void *work, void *pad), __real_menu_radio_8004D334(void *pad);      /* the list of saved games, by Codec and from the title */
int __wrap_menu_radio_do_file_mode(void *work, void *pad) { card_open = 3; return __real_menu_radio_do_file_mode(work, pad); }
int __wrap_menu_radio_8004D334(void *pad) { card_open = 3; return __real_menu_radio_8004D334(pad); }
/* The list of frequencies in the Codec. The game writes somebody in once you have talked to them, so for a long time it is nearly empty. Here it can show every
 * one there is; what the game itself remembers, and saves, stays as it is. Whoever has nothing to say to you yet does not answer, as always. */
extern RadioMemory radio_memory[]; extern int current_call, codec_freq_800AB638;
void __real_menu_radio_codec_helper_helper4_8004DE20(MenuWork *work); void __wrap_menu_radio_codec_helper_helper4_8004DE20(MenuWork *work) {
    static const RadioMemory all[] = {{14085, "CAMPBELL"}, {14096, "MEI LING"}, {14180, "MASTER"}, {14152, "NASTASHA"}, {14015, "MERYL"}, {14112, "OTACON"}, {14048, "DEEPTHROAT"}, {14007, "STAFF"}, {14066, "MUSIC"}};
    static RadioMemory own[RADIO_MEMORY_COUNT]; int n = sizeof all / sizeof *all; memcpy(own, radio_memory, sizeof own); list_open = 1;
    if (input.enabled && input.all_contacts) { memset(radio_memory, 0, sizeof own); memcpy(radio_memory, all, sizeof all); for (int i = 0; i < RADIO_MEMORY_COUNT && n < RADIO_MEMORY_COUNT; i++) { int k = 0; if (!own[i].freq) continue; while (k < n && radio_memory[k].freq != own[i].freq) k++; if (k == n) radio_memory[n++] = own[i]; } }
    int at = 0; for (int i = 0; i < RADIO_MEMORY_COUNT; i++) if (radio_memory[i].freq == codec_freq_800AB638) at = i; if (input.enabled && (input.all_contacts || current_call < 0 || current_call >= RADIO_MEMORY_COUNT || !radio_memory[current_call].freq)) current_call = at;
    __real_menu_radio_codec_helper_helper4_8004DE20(work); memcpy(radio_memory, own, sizeof own); }
void __real_menu_radio_codec_helper__helper3_sub_8004DF44(MenuWork *work); void __wrap_menu_radio_codec_helper__helper3_sub_8004DF44(MenuWork *work) { list_open = 0; __real_menu_radio_codec_helper__helper3_sub_8004DF44(work); }
void __real_MgsVideoCodec(int on); void __wrap_MgsVideoCodec(int on) { codec_open = on; if (!on) list_open = 0; __real_MgsVideoCodec(on); }

/* Which pieces of his model are the arms? The right hand is always piece 4; the rest follows from how the pieces hang together. */
static void Vec(const DG_MDL *m, float *o) { o[0] = m->tx; o[1] = m->ty; o[2] = m->tz; }
static int Up(const DG_OBJS *o, int i) { int p = o->objs[i].model->parent; return p < 0 || p == i || p >= o->n_models ? -1 : p; }
static float Near(float v, float m) { return v > m ? m : v < -m ? -m : v; }
static void Extent(const DG_MDL *m, int *lo, int *hi) {
    for (int k = 0; k < 3; k++) lo[k] = 32000, hi[k] = -32000;
    for (int i = 0; i < m->n_verts; i++) { const SVECTOR *v = &m->verts[i]; int p[3] = {v->vx, v->vy, v->vz}; for (int k = 0; k < 3; k++) { if (p[k] < lo[k]) lo[k] = p[k]; if (p[k] > hi[k]) hi[k] = p[k]; } }
    if (m->n_verts <= 0) for (int k = 0; k < 3; k++) lo[k] = -40, hi[k] = 40; }
static void Arm(const DG_OBJS *o, VrArm *a, int hand) {
    a->hand = hand; a->fore = Up(o, hand); a->upper = a->fore < 0 ? -1 : Up(o, a->fore); if (a->upper < 0) { a->hand = -1; return; }
    const DG_MDL *h = o->objs[hand].model; Vec(o->objs[a->upper].model, a->shoulder); Vec(o->objs[a->fore].model, a->elbow); Vec(h, a->wrist);
    int lo[3], hi[3]; Extent(h, lo, hi); float len = -(float)lo[1]; if (len < 60) len = 60; if (len > 260) len = 260;      /* measured from the corners themselves */
    a->palm[0] = Near((lo[0] + hi[0]) * 0.5f, 35); a->palm[1] = -(20 + 0.36f * len); a->palm[2] = Near((lo[2] + hi[2]) * 0.5f, 35);
    { Extent(o->objs[a->fore].model, lo, hi); float x = hi[0] > -lo[0] ? hi[0] : -lo[0], z = hi[2] > -lo[2] ? hi[2] : -lo[2]; a->thick = x > z ? x : z; } }
static void Skeleton(void) {
    DG_OBJS *o = PlayerObjs(); static DG_DEF *known; scene.player_object = (uint32_t)o; scene.root_turn = GM_PlayerControl->rot.vy & 4095; if (o->def == known) return;
    known = o->def; scene.arm[0].hand = scene.arm[1].hand = scene.leg[0].hand = scene.leg[1].hand = scene.torso = scene.neck = scene.head_piece = -1; if (o->n_models < 7) return;
    Arm(o, &scene.arm[1], 4); if (scene.arm[1].hand < 0) return;
    scene.torso = Up(o, scene.arm[1].upper); int best = 0;
    for (int j = 0; j < o->n_models; j++) { int f = Up(o, j), u = f < 0 ? -1 : Up(o, f), leaf = 1; for (int k = 0; k < o->n_models; k++) if (k != j && Up(o, k) == j) leaf = 0;
        if (j == 4 || !leaf || u < 0 || u == scene.torso || Up(o, u) != scene.torso) continue;
        int side = scene.arm[1].shoulder[0] < 0 ? o->objs[u].model->tx : -o->objs[u].model->tx; if (side > best) { best = side; Arm(o, &scene.arm[0], j); } }       /* the mirror image on the other side */
    for (int j = 0; j < o->n_models; j++) { int f = Up(o, j), u = f < 0 ? -1 : Up(o, f), h = u < 0 ? -1 : Up(o, u), leaf = 1; for (int k = 0; k < o->n_models; k++) if (k != j && Up(o, k) == j) leaf = 0;
        if (leaf && u >= 0 && u != scene.torso && h != scene.torso && f != scene.torso && o->objs[u].model->ty <= 0 && j != 6) Arm(o, &scene.leg[(o->objs[u].model->tx < 0) == (scene.arm[1].shoulder[0] < 0)], j); }       /* legs: thigh, shin, foot, hanging from the hips */
    if (Up(o, 6) >= 0) { scene.head_piece = 6; scene.neck = Up(o, 6); Vec(o->objs[6].model, scene.head_at); Vec(o->objs[scene.neck].model, scene.neck_at); }
    printf("[vr] body: %d pieces, torso %d neck %d head %d, hands %d %d, feet %d %d\n", o->n_models, scene.torso, scene.neck, scene.head_piece, scene.arm[0].hand, scene.arm[1].hand, scene.leg[0].hand, scene.leg[1].hand);
    for (int i = 0; i < o->n_models; i++) { DG_MDL *m = o->objs[i].model; printf("[vr] piece %d on %d at %d %d %d box %d %d %d to %d %d %d\n", i, m->parent, m->tx, m->ty, m->tz, m->lx, m->ly, m->lz, m->ux, m->uy, m->uz); } }

/* Crouching and lying down take the game's own steps (one button press, or a push while crouched). */
static int Lowering(void) { int s = GM_PlayerStance; return !HandScope() && s <= 2 && (int)input.stance != s && !(GM_PlayerStatus & (PLAYER_INTRUDE | PLAYER_CB_BOX)) && !input.fire && GM_Weapon != WP_Grenade && GM_Weapon != WP_StunGrenade && GM_Weapon != WP_ChaffGrenade; }      /* he has to lower the weapon first; it comes back up by itself */
static int StanceButton(int *crawl) {
    static int cool; int s = GM_PlayerStance, w = (int)input.stance; *crawl = 0; if (cool) cool--;
    if (!Settled() || s > 2 || w == s || (GM_PlayerStatus & (PLAYER_INTRUDE | PLAYER_CB_BOX | PLAYER_ATTACK))) return 0;
    if (s == 1 && w == 2) { *crawl = 1; return 0; }
    if (cool) return 0;
    cool = s == 2 ? 24 : 9; return PAD_CROSS; }
void __wrap_GV_UpdatePadSystem(void) {
    scene.granted[0] = scene.granted[1] = 0; host_vr_input(&input);
    VrTest();
    __real_GV_UpdatePadSystem(); GearTick(&input, Active());
    { const char *n = GM_GetArea(0); if (n && !strncmp(n, "change", 6) && GV_Time % 45 == 44) for (int i = 0; i < 4; i += 2) GV_PadData[i].press |= PAD_START, GV_PadData[i].status |= PAD_START; }      /* the second disc puts itself in; nobody has to find out which button says so */
    if (Active() && scene.ride && GM_PlayerControl && !(GM_GameStatus & (STATE_PADDEMO | STATE_DEMO))) {
        static unsigned before; static int turn, sent; unsigned b = input.buttons; int dir = scene.ride == RIDE_FIGHT ? input.push : -1, h = 0;
        if (scene.ride == RIDE_FIGHT && !(GM_PlayerStatus & (PLAYER_DAMAGED | PLAYER_DOWNED))) { if (GM_PlayerStatus & PLAYER_ATTACK || before & PAD_CIRCLE) queued = input.strike == 2 ? 10 : queued ? queued - 1 : 0; else if (input.strike == 2 || queued) { queued = 0; b |= Fist(); } } else queued = 0;
        if (scene.ride == RIDE_FIGHT) {      /* he gets up like the ordinary Snake below, and hits where you look instead of where he last walked: from there the game's own pull towards the other man takes over */
            static int down; if (GM_PlayerStatus & PLAYER_DOWNED && GM_Vitality > 0 && !GV_PauseLevel) { down++; b = ((down > 10 && (b || input.push >= 0)) || down > 60) && down & 1 ? PAD_UP : 0; } else down = 0;
            if (b & ~before & PAD_CIRCLE && !(GM_PlayerStatus & (PLAYER_DAMAGED | PLAYER_DOWNED | PLAYER_ATTACK | PLAYER_GROUND | PLAYER_PAD_OFF))) GM_PlayerControl->rot.vy = GM_PlayerControl->turn.vy = input.head_dir & 4095; }
        if (GM_GameStatus & STATE_PADRELEASE) b = scene.ride == RIDE_TABLE ? b & PAD_CROSS : 0, dir = -1;      /* skipping what is being said */
        if (scene.ride == RIDE_JEEP) {                            /* the gun follows a stick, slowly: push it until it points where you point */
            int now_ = GM_PlayerControl->rot.vy & 4095, off = ((now_ - turn + 2048) & 4095) - 2048; if (off > 500 || off < -500 || GV_Time - sent > 5) turn = now_; sent = GV_Time;
            int want = ((input.heading - turn + 2048) & 4095) - 2048; h = -4 * want; h = h > 124 ? 124 : h < -128 ? -128 : h; if (h > -4 && h < 4) h = 0; turn = (turn - h / 4) & 4095; }
        for (int i = 0; i < 4; i++) { GV_PAD *p = &GV_PadData[i]; int on = !(i & 1); p->status = on ? b : 0; p->press = on ? b & ~before : 0; p->release = on ? before & ~b : 0; p->quick = 0; p->dir = on ? dir : -1;
            if (scene.ride == RIDE_JEEP && on) { p->analog = 2; p->left_dx = h < 0 ? 64 + h / 2 : h > 0 ? 192 + h / 2 : 128; p->left_dy = 128; } }
#ifdef VR_TRACE
        if (scene.ride == RIDE_FIGHT && (b || GV_Time % 30 == 0)) printf("[fight] %d pad %x press %x strike %d status %x pause %d turn %d head %d\n", GV_Time, b, GV_PadData[0].press, input.strike, GM_PlayerStatus, GV_PauseLevel, GM_PlayerControl->rot.vy, input.head_dir);
#endif
        before = b; }
    else if (Active() && !(GM_GameStatus & (STATE_PADDEMO | STATE_DEMO)) && GM_PlayerControl) {
        static unsigned before, body_before, kept; static int listed; unsigned b = input.buttons; int crawl, dir = -1, pushing = input.step[0] * input.step[0] + input.step[1] * input.step[1] > 9;
        int menu = GV_PauseLevel != 0 || crawling;
        if (!menu) {
            if (Lowering()) b &= ~PAD_SQUARE;
            b |= StanceButton(&crawl);
            if (Holding() || input.original) dir = input.push;                                                 /* dragging a guard: his own animation leads */
            else if (GM_PlayerStatus & PLAYER_INTRUDE) { if (pushing) b |= PAD_UP; }
            else if (GM_PlayerStatus & PLAYER_CAUTION) dir = -1;                             /* come away from the wall */
            else if (crawl || (GM_PlayerStance == 2 && pushing) || ((GM_PlayerStatus & PLAYER_CB_BOX) && pushing) || (GM_PlayerStance == 0 && input.stance == 0 && input.running && !(GM_PlayerStatus & PLAYER_ATTACK))) { dir = input.heading; GM_PlayerControl->n_touches = 0; }      /* and never stick to it. Going down starts from standing still: at a run he would dive flat on his face */
            if (input.strike == 2 && scene.duel && GM_Weapon < 0 && Settled()) b |= Fist(); else if (input.strike && Settled()) { if (scene.ask & ASK_ACTION) b |= PAD_CIRCLE; else if (Knock(input.strike_at, input.strike_dir, 160)) {} else if (input.strike == 2 && GM_Weapon < 0) b |= Fist(); }
            else if (Punching() && (input.strike == 2 || queued)) queued = input.strike == 2 ? 10 : queued - 1; else if (queued && Settled() && GM_Weapon < 0) { queued = 0; b |= Fist(); } else if (queued) queued--;
            if ((b & ~before & PAD_CIRCLE) && (scene.ask & ASK_KNOCK) && !(scene.ask & (ASK_ACTION | ASK_GRAB)) && GM_Weapon != WP_C4) { float at[3] = {GM_PlayerControl->mov.vx, GM_PlayerControl->mov.vy, GM_PlayerControl->mov.vz}, d[3] = {rsin(input.heading) / 4096.f, 0, rcos(input.heading) / 4096.f}; if (Knock(at, d, 750)) b &= ~PAD_CIRCLE; } }
        b = PanelTick(&input, b, &touched);
        /* Knocked to the floor he waits for a fresh press of anything on the old pad. Pushing a stick or any button gets you up here, and so does waiting a moment. */
        static int floored; if ((GM_PlayerStatus & PLAYER_DOWNED) && !menu && GM_Vitality > 0) { floored++; if ((floored > 10 && (b || input.push >= 0 || input.stance == 0)) || floored > 60) b = floored & 1 ? PAD_UP : 0; } else floored = 0;
        { static int pulling; if (GM_Weapon == WP_Famas && GearEmpty() && b & PAD_SQUARE) { if (++pulling > 9) b &= ~PAD_SQUARE; } else pulling = 0; }      /* one dry click per pull, not a drum roll */
        if (GM_GameStatus & STATE_PADRELEASE) b = 0, dir = -1;
        if (GM_GameStatus & STATE_PADMASK) { b &= GV_PadMask; if (!(GV_PadMask & PAD_UDLR)) dir = -1; }
        int port = input.second_port && (GM_PlayerStatus & PLAYER_SECOND_AVAILABLE) ? 1 : 0;
        /* The first two pads move Snake, the other two the lists. While one is open he only keeps up the weapon he had raised. */
        unsigned body = b; if (crawling) { if (!listed) kept = body_before & PAD_SQUARE; body = Another() ? 0 : kept; dir = -1; b = Reeling(b & ~(PAD_START | PAD_SELECT)); } listed = crawling;
        for (int i = 0; i < 4; i++) { GV_PAD *p = &GV_PadData[i]; int on = (i & 1) == port; unsigned is = i < 2 ? body : b, had = i < 2 ? body_before : before; p->status = on ? is : 0; p->press = on ? is & ~had : 0; p->release = on ? had & ~is : 0; p->quick = 0; p->dir = on ? dir : -1; }
        Moment((b ^ before) != 0); before = b; body_before = body; }
    else if (input.second_port && GM_PlayerStatus & PLAYER_SECOND_AVAILABLE) for (int i = 0; i < 4; i += 2) { GV_PAD p = GV_PadData[i]; GV_PadData[i] = GV_PadData[i + 1]; GV_PadData[i + 1] = p; }      /* the same on the big screen */
    if ((moment || after) && (!Active() || GM_GameStatus & (STATE_PADDEMO | STATE_DEMO))) MomentOver();
    /* The Socom, PSG1 and Stinger fire when the button is let go. Lowering them must not.
     * On the big screen the button state arrives a frame or two after the app decides it, so the permission waits for the release. */
    static int may_fire; if (input.fire) may_fire = 5; else if (may_fire) may_fire--;
    if (input.enabled && (GM_Weapon == WP_Socom || GM_Weapon == WP_Rifle || GM_Weapon == WP_Stinger) && (GV_PadData[0].release | GV_PadData[1].release | GV_PadData[2].release | GV_PadData[3].release) & PAD_SQUARE) {
        if (may_fire) may_fire = 0; else for (int i = 0; i < 4; i++) GV_PadData[i].release &= ~PAD_SQUARE; }
    /* The throwing animation holds on to the grenade for 7 ticks. In your own hand that feels like a delay, so skip to the release. */
    if (Active() && Sna() && Sna()->field_90C_pWeaponFn == (void *)sna_anim_grenade_80058470 && Sna()->field_924 == 2 && Sna()->m_ctrl.info2.frame < 6) Sna()->m_ctrl.info2.frame = 6;
#ifdef VR_ARMS                                                              /* test builds: everything in his pockets */
    { static int gave; if (Active() && !gave++) { for (int i = 0; i < WP_Max; i++) GM_WeaponsMax[i] = GM_Weapons[i] = 40; for (int i = 0; i < IT_Max; i++) if (i < IT_PalKey) GM_Items[i] = 1; } }
#endif
#ifdef VR_TRACE                                                             /* test builds: one line per tick, and he cannot die */
    if (GM_PlayerControl && GM_Vitality > 0) GM_Vitality = GM_VitalityMax; Weaken();
    if (Active() && GM_Weapon == WP_Socom && input.hand_valid && GM_PlayerControl && GM_PlayerControl->map) {      /* where a bullet would stop, to compare with where the beam ends */
        const float *h = input.hand; float o[3], d[3]; int hit = 0, person = 0; float far_ = 60000; for (int k = 0; k < 3; k++) { o[k] = h[k * 4 + 1] * -60 + h[k * 4 + 2] * 32 + h[k * 4 + 3]; d[k] = -h[k * 4 + 1]; }
        for (float at = 0; at < 60000 && !hit; at += 5000) { SVECTOR a, b, x; float A[3], B[3]; int out = 0; for (int k = 0; k < 3; k++) { A[k] = o[k] + d[k] * at; B[k] = A[k] + d[k] * 5000; if (B[k] > 32000 || B[k] < -32000) out = 1; } if (out) break; setVector(&a, A[0], A[1], A[2]); setVector(&b, B[0], B[1], B[2]);
            if (HZD_OnlineHazardCheck(GM_PlayerControl->map->hzd, &a, &b, HZD_CHK_ALL, HZD_SEG_NO_PLAYER)) { HZD_GetOnlinePoint(&b); hit = 1; } if (GM_OnlineTargetCheck(&a, &b, GM_PlayerControl->map->index, &x, PLAYER_SIDE)) { b = x; hit = person = 1; }
            if (hit) { float s = 0; short v[3] = {b.vx, b.vy, b.vz}; for (int k = 0; k < 3; k++) s += (v[k] - o[k]) * d[k]; far_ = s; } }
        printf("[beam] %u bullet %d person %d\n", (unsigned)scene.tick + 1, hit ? (int)far_ : -1, person); }
    if (GM_PlayerControl) { extern CONTROL *GM_WhereList[96]; int best = 1 << 30; scene.other[3] = 0; for (int i = 1; i < 96; i++) { CONTROL *o = GM_WhereList[i]; if (!o || o == GM_PlayerControl || !o->map || !o->name || o->height < 400 || o->name == 0x95f2) continue; int x = o->mov.vx - GM_PlayerControl->mov.vx, z = o->mov.vz - GM_PlayerControl->mov.vz, d = x * x / 64 + z * z / 64; if (scene.scope && d < 6000 / 8 * (6000 / 8)) continue; if (d < best) best = d, scene.other[0] = o->mov.vx, scene.other[1] = o->mov.vy, scene.other[2] = o->mov.vz, scene.other[3] = o->name; } }
    if (Active() && GM_PlayerControl && GM_PlayerControl->map) { static MAP *seen; if (seen != GM_PlayerControl->map) { seen = GM_PlayerControl->map; HZD_GRP *g = seen->hzd->grp; for (int i = 0; i < g->n_floors; i++) { HZD_FLR *f = &g->floors[i]; printf("[floor] %d x %d..%d z %d..%d corners %d,%d,%d %d,%d,%d %d,%d,%d %d,%d,%d\n", i, f->b1.x, f->b2.x, f->b1.z, f->b2.z, f->p1.x, f->p1.z, f->p1.y, f->p2.x, f->p2.z, f->p2.y, f->p3.x, f->p3.z, f->p3.y, f->p4.x, f->p4.z, f->p4.y); } for (int i = 0; i < g->n_walls; i++) { HZD_SEG *q = &g->walls[i]; printf("[wall] %d from %d %d to %d %d low %d %d high %d %d\n", i, q->p1.x, q->p1.z, q->p2.x, q->p2.z, q->p1.y, q->p2.y, q->p1.h, q->p2.h); } HZD_TRG *t = g->triggers; for (int i = 0; i < g->n_triggers; i++, t++) printf("[zone] %d name %x id %d from %d %d %d to %d %d %d\n", i, t->trap.name_id, t->trap.id2, t->trap.b1.x, t->trap.b1.y, t->trap.b1.z, t->trap.b2.x, t->trap.b2.y, t->trap.b2.z); } }
    if (Active() && Sna() && GM_PlayerControl) { SnaInitWork *w = Sna(); CONTROL *c = GM_PlayerControl; printf("[k] %d at %d %d %d turn %d r %d floor %d/%d on %d h %d stance %d ask %d status %x btn %x dir %d fn %x act %d/%d left %d step %d,%d want %d,%d touch %d\n", GV_Time, c->mov.vx, c->mov.vy, c->mov.vz, c->turn.vy, c->r_sphere, c->levels[0], c->levels[1], c->grounded, c->height, GM_PlayerStance, (int)input.stance, GM_PlayerStatus, GV_PadData[0].status, GV_PadData[0].dir, (unsigned)w->field_9B8_fn_anim, w->m_ctrl.info1.action, w->m_ctrl.info1.frame, w->m_ctrl.info1.frames_left, c->step.vx, c->step.vz, (int)input.step[0], (int)input.step[1], c->n_touches); }
#endif
    if (GM_lpfnPlayerActControl != Drive) other_control = GM_lpfnPlayerActControl;
    GM_lpfnPlayerActControl = Active() || Steering() ? Drive : other_control; }

/* Bullets of the pistol and the rifle stopped existing after ten metres, a distance that suited a camera on the ceiling. You see much further and so does the laser:
 * out of your own hands they fly on, and the pistol's go exactly where its beam points. */
void *__real_NewBullet(MATRIX *world, int side, int color, int type);
void *__wrap_NewBullet(MATRIX *w, int side, int color, int type) {
#ifdef VR_TRACE                                                             /* test builds: how close does a shot pass the nearest person, and is anything in the way? */
    { float d[3], o[3], l = 0, near_ = 0; for (int k = 0; k < 3; k++) { d[k] = w->m[k][1] / 4096.0f; o[k] = (scene.other[3] ? scene.other[k] : w->t[k]) - (float)w->t[k]; l += d[k] * o[k]; } int way = l < 0 ? -1 : 1; for (int k = 0; k < 3; k++) { float v = o[k] - d[k] * l; near_ += v * v; }
    SVECTOR a = {w->t[0], w->t[1], w->t[2]}, b = scene.other[3] ? (SVECTOR){scene.other[0], scene.other[1], scene.other[2]} : a; int wall = GM_PlayerControl && GM_PlayerControl->map ? HZD_OnlineHazardCheck(GM_PlayerControl->map->hzd, &a, &b, HZD_CHK_ALL, HZD_SEG_NO_PLAYER) : 0;
    printf("[bullet] %d side %d type %d from %d %d %d axis %.3f %.3f %.3f: passes %x at %.0f mm, %.1f m on (%d), wall %d\n", GV_Time, side, type, (int)w->t[0], (int)w->t[1], (int)w->t[2], d[0], d[1], d[2], scene.other[3], (double)SquareRoot0((int)near_), l / 1000, way, wall);
    int n; TARGET *t; GM_GetTargets(&n, &t); extern int GM_PlayerMap; for (int i = 0; i < n; i++) if (t[i].class && t[i].side != PLAYER_SIDE) printf("[target] %d class %x side %d map %x (you %x, shown %x) at %d %d %d size %d %d %d vital %d damaged %x\n", i, t[i].class, t[i].side, t[i].map, GM_PlayerMap, DG_CurrentGroupID, t[i].center.vx, t[i].center.vy, t[i].center.vz, t[i].size.vx, t[i].size.vy, t[i].size.vz, t[i].vital, t[i].damaged); }
#endif
    int gun = GM_Weapon; if (!Active() || scene.ride || !input.hand_valid || side != PLAYER_SIDE || type == 2 || (gun != WP_Socom && gun != WP_Famas)) return __real_NewBullet(w, side, color, type);
    MATRIX m = *w; if (gun == WP_Socom) { const float *h = input.hand; for (int r = 0; r < 3; r++) m.t[r] = (long)(h[r * 4] * 0 + h[r * 4 + 1] * -370 + h[r * 4 + 2] * 32 + h[r * 4 + 3]); }
    return NewBullet2(&m, side, color, type, 20, 64, 60000, type == 1 ? 5000 : 1500); }
/* Grenades leave your hand with the speed and direction you really threw them. */
static int throwing;
void *__wrap_NewTenage(SVECTOR *pos, SVECTOR *step, int fuse, int type, int model) {
    if (Active() && input.hand_valid && (GM_PlayerStatus & (PLAYER_ATTACK | PLAYER_NORMAL)) == PLAYER_ATTACK && throwing) {
        float *v = input.throw_velocity, s = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
        /* The tank fight picks its own arc into the hatch: keep it when you threw roughly that way. */
        float along = v[0] * step->vx + v[2] * step->vz, a = v[0] * v[0] + v[2] * v[2], b = (float)step->vx * step->vx + (float)step->vz * step->vz;
        int assist = GM_uTenageMotion >= 0 && along > 0 && along * along > 0.88f * a * b;
        if (s > 25 * 25) { pos->vx = (short)input.throw_from[0]; pos->vy = (short)input.throw_from[1]; pos->vz = (short)input.throw_from[2]; }
        else { pos->vx = (short)input.hand[3]; pos->vy = (short)input.hand[7]; pos->vz = (short)input.hand[11]; }                 /* no swing: the game's own gentle lob */
        if (s > 25 * 25 && !assist) { step->vx = (short)v[0]; step->vy = (short)v[1]; step->vz = (short)v[2]; } }
#ifdef VR_TEST_SCENE
    printf("[throw] from %d %d %d speed %d %d %d fuse %d\n", pos->vx, pos->vy, pos->vz, step->vx, step->vy, step->vz, fuse);
#endif
    return __real_NewTenage(pos, step, fuse, type, model); }

/* Sound comes from where things are around your head. The game can already do this for its own first-person view. */
static void Ears(int on) {
    static MATRIX keep; static short was; static int deep; MATRIX *eye_at = &DG_Chanl(0)->eye;
    if (on) { if (deep++) return; keep = *eye_at; was = GM_Camera.first_person; if (!Active()) return;
        GM_Camera.first_person = 1; for (int k = 0; k < 3; k++) eye_at->t[k] = (long)input.head[k * 4 + 3];
        eye_at->m[0][2] = rsin(input.head_dir); eye_at->m[2][2] = rcos(input.head_dir); }
    else if (!--deep) { *eye_at = keep; GM_Camera.first_person = was; } }
void __real_GM_SeSet(SVECTOR *pos, int id); void __real_GM_SeSetMode(SVECTOR *pos, int id, int mode); void __real_GM_SeSetPan(SVECTOR *pos, int id, int vol); void __real_GM_SeSetSize(SVECTOR *pos, int id, int size);
void __wrap_GM_SeSet(SVECTOR *pos, int id) { Ears(1); __real_GM_SeSet(pos, id); Ears(0); }
void __wrap_GM_SeSetMode(SVECTOR *pos, int id, int mode) { Ears(1); __real_GM_SeSetMode(pos, id, mode); Ears(0); }
void __wrap_GM_SeSetPan(SVECTOR *pos, int id, int vol) { Ears(1); __real_GM_SeSetPan(pos, id, vol); Ears(0); }
void __wrap_GM_SeSetSize(SVECTOR *pos, int id, int size) { Ears(1); __real_GM_SeSetSize(pos, id, size); Ears(0); }

/* Label the background, world and overlay layers so the app can lift the overlay out as a panel. */
static int LayerCommand(const u_long *w, int n, void *u) { extern void Draw_FlushBuffer(void); if (n < 1) return -1;
    uint32_t mode = w[0] & 0xffffff; Draw_FlushBuffer(); MgsGodotQueue(mode & 0x80 ? 101 : 100, &mode, 4, 0, 0); return 1; }
void VrStart(void) { if (Psyz_GpuRegisterCommandHandler(0xf5, LayerCommand, NULL) != 0) { fputs("vr: cannot register layers\n", stderr); abort(); } throwing = 1; }
void __wrap_MgsVideoTagChannel(void *env, int mode) {
    DR_ENV *p = env; unsigned n = getlen(p); __real_MgsVideoTagChannel(env, mode); n = getlen(p);
    if (n >= sizeof p->code / sizeof p->code[0]) return;
    memmove(p->code + 1, p->code, n * sizeof p->code[0]); p->code[0] = (u_long)0xf5 << 24 | (unsigned)mode; setlen(p, n + 1); }
