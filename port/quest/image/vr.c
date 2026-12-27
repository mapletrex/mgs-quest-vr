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
#include "../vr_shared.h"
#include "transport.h"
#include "chara/snake/sna_init.h"
#undef printf
#include "include/linkvar.h"
extern int DG_CurrentGroupID;
extern short linkvarbuf[];
#define MAX_PARTS 3000
#define MAX_QUADS 24000
#define MAX_EFFECTS 6000
static VrScene scene; static VrInput input;
static VrPart *parts; static VrQuad *quads; static VrEffect *effects;
static int hooked_step[2], before_step[2], stick_step[2], used_room;

/* Keep every model in the current area lit and ready, not only those the original camera can see. */
int MgsGodotSceneEnabled(void) { return 0; }
int MgsGodotRetainObjects(const struct _DG_OBJS *o) {
    return (scene.flags & VR_FIRST_PERSON) && !(o->flag & DG_FLAG_INVISIBLE) && (!o->group_id || (o->group_id & DG_CurrentGroupID)); }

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

#define X0 ((int)offsetof(POLY_GT4, x0))
static void CaptureObjs(DG_OBJS *o, int which, int cinematic) {
    int held = HeldBy(o->root), flags = o == PlayerObjs() ? PART_PLAYER : held == 4 ? PART_RIGHT_HAND : held >= 0 ? PART_OTHER_HELD : 0;
    int first = scene.n_parts;
    if (first + o->n_models > MAX_PARTS) return;
    for (int i = 0; i < o->n_models; i++) {
        VrPart *p = &parts[first + i]; p->object = (uint32_t)o; p->piece = i; p->raise = o->objs[i].raise; p->flags = flags;
        PartMatrix(&o->objs[i], cinematic, p->m); }
    scene.n_parts += o->n_models;
    for (int i = 0; i < o->n_models; i++) {
        DG_OBJ *obj = &o->objs[i]; POLY_GT4 *k = obj->packs[which]; int extra = 0;
        if (!k) continue;
        for (DG_OBJ *e = obj; e; e = e->extend, extra++) {
            DG_MDL *mdl = e->model; const u_char *vi = mdl->vindices; const u_short *tex = mdl->texids;
            for (int f = 0; f < e->n_packs; f++, k++, vi += 4) {
                static const u_char order[4] = {0, 1, 3, 2};     /* corner order used by the packets */
                if (scene.n_quads >= MAX_QUADS) return;
                if (tex && !tex[f] && (k->code & 4)) continue;   /* textures named 0 are deliberate holes */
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
                q->tpage = k->tpage; q->clut = k->clut; q->code = k->code; q->flags = mdl->flag & DG_MODEL_BOTHFACE ? PART_BOTH_FACES : 0; q->pad = 0;
                scene.n_quads++; } } } }

static void Apply(const float *m, float x, float y, float z, float *o) { for (int r = 0; r < 3; r++) o[r] = m[r * 4] * x + m[r * 4 + 1] * y + m[r * 4 + 2] * z + m[r * 4 + 3]; }

static void CapturePrim(DG_PRIM *p, int which) {
    int type = p->type & 0x1f; const u_char *k = p->packs[which]; float m[12]; SVECTOR *pos = p->pos;
    if (!k || (p->type & DG_PRIM_INVISIBLE) || (p->group_id && !(p->group_id & DG_CurrentGroupID)) || type >= DG_PRIM_MAX) return;
    if (HeldBy(p->root) >= 0 && HeldBy(p->root) != 4) return;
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
                *x = keep; memcpy(x->p[0], keep.p[c], 12); memcpy(x->p[1], keep.p[c + 1], 12); x->half_width = 2; }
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
/* First person only while the player really has control of Snake in the normal game world. */
static int drawing;                                                          /* the game is drawing its 3D world this tick */
static int FirstPersonAllowed(void) {
    int s = GM_GameStatus;
    if (!GM_PlayerBody || !GM_PlayerBody->objs || !GM_PlayerControl || !GM_PlayerControl->map) return 0;
    if (!OrdinarySnake()) return 0;
    if (MgsVideoReferenceRequired() || (s & (STATE_DEMO | STATE_PADDEMO | STATE_GAME_OVER | STATE_TAKING_PHOTO)) || (GM_PlayerStatus & (PLAYER_NOT_PLAYABLE | PLAYER_GAME_OVER))) return 0;
    if (!drawing || DG_UnDrawFrameCount > 0 || (GV_PauseLevel & (GV_PAUSE_STOP | GV_PAUSE_READERROR))) return 0;       /* STOP: Codec, movies, forced messages, game over */
    /* Through-the-scope views are drawn by the game on the big screen. */
    if ((GM_Weapon == WP_Rifle || GM_Weapon == WP_Stinger || GM_Weapon == WP_Nikita) && (GM_PlayerStatus & PLAYER_ATTACK)) return 0;
    if (GM_Item == IT_Scope || GM_Item == IT_Camera) return 0;
    return 1; }

static int radar_flags;
static void Capture(int which) {
    DG_CHANL *ch = &DG_Chanls[1]; CONTROL *c = GM_PlayerControl; static int was;
    if (!parts) { parts = malloc(MAX_PARTS * sizeof *parts); quads = malloc(MAX_QUADS * sizeof *quads); effects = malloc((MAX_EFFECTS + 1) * sizeof *effects);
        if (!parts || !quads || !effects) { fputs("vr: out of memory\n", stderr); abort(); } }
    int fp = input.enabled && FirstPersonAllowed();
    scene.magic = 0x5652534e; scene.tick++; scene.flags = 0; scene.n_parts = scene.n_quads = scene.n_effects = 0;
    scene.parts = (uint32_t)parts; scene.quads = (uint32_t)quads; scene.effects = (uint32_t)effects;
    ToFloat(&ch->eye, eye); memcpy(scene.camera, eye, sizeof eye); scene.screen = ch->screen;
    if (GM_PlayerBody && GM_PlayerBody->objs && c) {
        int st = GM_PlayerStatus, stance = GM_PlayerStance;
        scene.flags |= VR_PLAYER | (fp ? VR_FIRST_PERSON : 0) | (GM_AlertMode >= ALERT_ACTIVE ? VR_ALERT : 0) | (st & PLAYER_ATTACK ? VR_AIMING : 0) | (st & PLAYER_INTRUDE ? VR_INTRUDE : 0)
            | ((st & PLAYER_PAD_OFF) || (GM_GameStatus & STATE_PADRELEASE) ? VR_PAD_OFF : 0) | (st & PLAYER_CB_BOX ? VR_BOX : 0) | (st & PLAYER_CAUTION ? VR_ON_WALL : 0)
            | (GM_GameStatus & STATE_NVG ? VR_NVG : 0) | (GM_GameStatus & STATE_THERMG ? VR_THERMAL : 0) | (GV_PauseLevel ? VR_MENU : 0)
            | (GM_Weapon == WP_Socom ? VR_RELEASE_FIRE : 0) | radar_flags;
        radar_flags = 0;
        scene.player[0] = c->mov.vx; scene.player[1] = c->mov.vy; scene.player[2] = c->mov.vz; scene.foot = c->mov.vy - GM_PlayerBody->height; scene.facing = c->rot.vy & 4095;
        scene.stance = stance; scene.weapon = GM_Weapon; scene.item = GM_Item; scene.ammo = GM_Weapon >= 0 ? GM_Weapons[GM_Weapon] : 0; scene.magazine = GM_Magazine;
        scene.life = GM_Vitality; scene.life_max = GM_VitalityMax;
    }
    if (fp && GM_PlayerBody->objs->n_models > 4) ToFloat(&GM_PlayerBody->objs->objs[4].world, scene.hand);
    memset(scene.stage, 0, sizeof scene.stage); { const char *n = GM_GetArea(0); if (n) strncpy(scene.stage, n, 11); }
    if (fp) {
        for (int i = 0; i < ch->objs_index; i++) { DG_OBJS *o = ch->queue[i];
            if (o && !(o->flag & DG_FLAG_INVISIBLE) && (!o->group_id || (o->group_id & DG_CurrentGroupID))) CaptureObjs(o, which, 0); }
        for (int i = ch->prim_index; i < ch->queue_size; i++) if (ch->queue[i]) CapturePrim((DG_PRIM *)ch->queue[i], which); }
    if (DG_UnDrawFrameCount > 0) scene.flags |= VR_LOADING;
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
    MATRIX *e = &c->eye, *v = &c->eye_inv; FromFloat(input.head, e); c->screen = 320;
    for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) v->m[r][k] = e->m[k][r];
    for (int r = 0; r < 3; r++) { float t = 0; for (int k = 0; k < 3; k++) t -= input.head[k * 4 + r] * input.head[k * 4 + 3]; v->t[r] = (long)t; } }

/* Distance fog: the game fades its models by distance from its own camera. In first person the app does that per pixel instead. */
extern void FogTransChanl_800D63B0(DG_CHANL *, int); extern short *s12c_800DAA4C, *s12c_800DAA44; extern int s12c_800DA428, s12c_800DA434;
static int FogActive(void) { DG_CHANLFUNC f = DG_SetChanlSystemUnits(DG_TRANS_CHANL, NULL); DG_SetChanlSystemUnits(DG_TRANS_CHANL, f); return f == FogTransChanl_800D63B0; }
static void OwnFog(void) {
    static short none[1024]; scene.fog_start = scene.fog_range = 0; if (!FogActive()) return;
    if (Active()) s12c_800DAA4C = none + 256; else if (s12c_800DAA4C == none + 256) s12c_800DAA4C = s12c_800DAA44 - s12c_800DA428;
    scene.fog_start = s12c_800DA428 * 0.256f; scene.fog_range = s12c_800DA434 * 0.256f; if (scene.fog_range < 0.256f) scene.fog_range = 0.256f; }

/* What the radar shows, so the app can turn its map to match where you look. */
void __real_MgsRadarPresent(MgsRadarFrame f);
void __wrap_MgsRadarPresent(MgsRadarFrame f) { __real_MgsRadarPresent(f); if (f.active && !f.y) radar_flags = VR_RADAR_ON | (f.mode == MGS_RADAR_MAP && f.recovery_counter <= 0 ? VR_RADAR_MAP : 0); }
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
static int captured;
void __wrap_DG_PrimChanl(DG_CHANL *c, int i) { __real_DG_PrimChanl(c, i); drawing = captured = 1; Capture(i); }
/* The Codec, movies and the game-over screen switch 3D drawing off altogether. The app must still hear about every tick. */
void __real_DG_SortChanlSystem(int which);
void __wrap_DG_SortChanlSystem(int which) { captured = 0; __real_DG_SortChanlSystem(which); if (!captured) { drawing = 0; Capture(which); } }

/* Through a scope the view is the game's own; turning your hand turns it. */
static int Steering(void) { return input.enabled && input.steer && (GM_Weapon == WP_Rifle || GM_Weapon == WP_Stinger) && (GM_PlayerStatus & PLAYER_ATTACK) && !(GM_PlayerStatus & PLAYER_PAD_OFF); }
static int (*other_control)(GV_ACT *);                            /* a boss fight's own movement code (the tank) */
static int Usual(GV_ACT *a) { return other_control ? other_control(a) : 0; }
static int WithRoomStep(GV_ACT *a) {
    CONTROL *c = GM_PlayerControl; used_room = 0; scene.granted[0] = scene.granted[1] = 0;
    if (c && Steering()) { c->turn.vy = (c->turn.vy + input.steer_yaw) & 4095; int x = c->turn.vx + input.steer_pitch; c->turn.vx = x < -512 ? -512 : x > 512 ? 512 : x; return Usual(a); }
    if (!Active() || !c || (GM_PlayerStatus & (PLAYER_PAD_OFF | PLAYER_CB_BOX | PLAYER_DAMAGED | PLAYER_DOWNED)) || c->r_sphere < 0) return Usual(a);
    if (input.body >= 0 && input.move < 0 && !(GM_PlayerStatus & (PLAYER_CAUTION | PLAYER_INTRUDE | PLAYER_GROUND | PLAYER_MOVE))) c->turn.vy = input.body;
    if (!input.room[0] && !input.room[1] && !input.glide[0] && !input.glide[1]) return Usual(a);
    /* Walk Snake by your real steps through the game's own collision checks. */
    stick_step[0] = c->step.vx; stick_step[1] = c->step.vz; before_step[0] = c->mov.vx; before_step[1] = c->mov.vz;
    hooked_step[0] = input.room[0]; hooked_step[1] = input.room[1];
    c->step.vx += input.room[0] + input.glide[0]; c->step.vz += input.room[1] + input.glide[1];
    if (!Usual(a)) GM_ActControl(c);
    used_room = 1;
    for (int k = 0; k < 2; k++) { int moved = (k ? c->mov.vz : c->mov.vx) - before_step[k] - stick_step[k] - input.glide[k], want = hooked_step[k];
        scene.granted[k] = want > 0 ? (moved < 0 ? 0 : moved > want ? want : moved) : (moved > 0 ? 0 : moved < want ? want : moved); }
    c->step.vx = stick_step[0]; c->step.vz = stick_step[1];
    return 1; }
void __wrap_GV_UpdatePadSystem(void) {
    host_vr_input(&input);
    VrTest();
    __real_GV_UpdatePadSystem();
    /* The Socom, PSG1 and Stinger fire when the button is let go. Lowering them must not.
     * Button state reaches the game a frame or two after the app decides it, so the permission waits for the release. */
    static int may_fire; if (input.fire) may_fire = 5; else if (may_fire) may_fire--;
    if (input.enabled && (GM_Weapon == WP_Socom || GM_Weapon == WP_Rifle || GM_Weapon == WP_Stinger) && (GV_PadData[0].release | GV_PadData[2].release) & PAD_SQUARE) {
        if (may_fire) may_fire = 0; else for (int i = 0; i < 4; i++) GV_PadData[i].release &= ~PAD_SQUARE; }
    /* The throwing animation holds on to the grenade for 7 ticks. In your own hand that feels like a delay, so skip to the release. */
    if (Active() && OrdinarySnake() && sna_800ABBA0 && GM_PlayerBody == &sna_800ABBA0->body && sna_800ABBA0->field_90C_pWeaponFn == (void *)sna_anim_grenade_80058470 && sna_800ABBA0->field_924 == 2 && sna_800ABBA0->m_ctrl.info2.frame < 6) sna_800ABBA0->m_ctrl.info2.frame = 6;
    if (GM_lpfnPlayerActControl != WithRoomStep) other_control = GM_lpfnPlayerActControl;
    GM_lpfnPlayerActControl = Active() || Steering() ? WithRoomStep : other_control;
    if (Active() && !(GM_GameStatus & (STATE_PADRELEASE | STATE_PADDEMO | STATE_DEMO)) && (GM_PlayerStatus & PLAYER_INTRUDE) && GM_PlayerControl) {
        /* In a vent he only crawls forward or back and turns slowly. Turn him to where you push the stick, or let him back up. */
        int dir = input.move, back = dir >= 0 && abs(((dir - input.head_dir + 2048) & 4095) - 2048) > 1100, bits = PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT;
        for (int i = 0; i < 4; i++) { GV_PadData[i].status &= ~bits; GV_PadData[i].press &= ~bits; if (dir >= 0) GV_PadData[i].status |= back ? PAD_DOWN : PAD_UP; }
        if (dir >= 0) { int want = back ? dir + 2048 : dir, off = ((want - GM_PlayerControl->turn.vy + 2048) & 4095) - 2048; GM_PlayerControl->turn.vy += off > 96 ? 96 : off < -96 ? -96 : off; } }
    else if (Active() && !(GM_GameStatus & (STATE_PADRELEASE | STATE_PADDEMO | STATE_DEMO))) {
        /* Stick movement follows where you look, not the overhead camera. */
        for (int i = 0; i < 4; i += 2) if (GV_PadData[i].dir >= 0) GV_PadData[i].dir = input.move >= 0 ? input.move : GV_PadData[i].dir; } }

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
    uint32_t mode = w[0] & 0xffffff; Draw_FlushBuffer(); MgsGodotQueue(100, &mode, 4, 0, 0); return 1; }
void VrStart(void) { if (Psyz_GpuRegisterCommandHandler(0xf5, LayerCommand, NULL) != 0) { fputs("vr: cannot register layers\n", stderr); abort(); } throwing = 1; }
void __wrap_MgsVideoTagChannel(void *env, int mode) {
    DR_ENV *p = env; unsigned n = getlen(p); __real_MgsVideoTagChannel(env, mode); n = getlen(p);
    if (n >= sizeof p->code / sizeof p->code[0]) return;
    memmove(p->code + 1, p->code, n * sizeof p->code[0]); p->code[0] = (u_long)0xf5 << 24 | (unsigned)mode; setlen(p, n + 1); }
