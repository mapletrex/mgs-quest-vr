/* Things you wear and handle that the game itself never shows there: the pistol at your hip, the magazine in your hand, goggles on their way to
 * your face. Every one of them is the game's own model or picture, read from the disc and lit like Snake's sleeves. The app says what goes where. */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include "mgstype.h"
#include "game/game.h"
#include "libdg/libdg.h"
#include "libgv/libgv.h"
#include "strcode.h"
#include "../vr_shared.h"
#undef printf
#include "include/linkvar.h"
#include "props.h"
#define KMD_MPFIVE 0x945a
static const unsigned short names[MODELS] = {[MODEL_SOCOM] = KMD_SOCOM, [MODEL_FAMAS] = KMD_FAMAS, [MODEL_RIFLE] = KMD_RIFLE, [MODEL_NIKITA] = KMD_NIKITA, [MODEL_STINGER] = KMD_STINGER, [MODEL_GRENADE] = KMD_GRENADE, [MODEL_CANISTER] = KMD_CAN_GREN,
    [MODEL_CLAYMORE] = KMD_CLAYMORE, [MODEL_C4] = KMD_C4_BOMB, [MODEL_GOGGLES] = KMD_GOGGLES, [MODEL_MASK] = KMD_GAS_MASK, [MODEL_CIGAR] = KMD_CIGAR, [MODEL_CRATE] = KMD_CB_BOX, [MODEL_SILENCER] = KMD_SOCOM2, [MODEL_BANDANA] = KMD_BANDANA};
static float bright[3] = {96, 96, 96};
void PropsLight(const VrPart *parts, const VrQuad *quads, int n, int fore) {                 /* the light on your sleeve is the light on what you hold */
    float sum[3] = {0}; int c = 0; for (int i = 0; i < n; i++) { const VrPart *p = &parts[quads[i].owner]; if (!(p->flags & PART_PLAYER) || (int)p->piece != fore) continue; for (int k = 0; k < 4; k++) { sum[0] += quads[i].v[k].r; sum[1] += quads[i].v[k].g; sum[2] += quads[i].v[k].b; c++; } }
    if (c) for (int k = 0; k < 3; k++) { float want = sum[k] / c * 1.25f; if (want < 40) want = 40; if (want > 150) want = 150; bright[k] += (want - bright[k]) * 0.2f; } }
static void Shade(VrVertex *v, float up) { float s = 0.8f + 0.35f * up; for (int k = 0; k < 3; k++) { float c = bright[k] * s; (&v->r)[k] = c > 255 ? 255 : c < 0 ? 0 : (u_char)c; } }
static DG_DEF *Kmd(int name) { return name ? GV_GetCache(GV_CacheID(name, 'k')) : NULL; }
static DG_DEF *Find(int model) {
    if (model == MODEL_SOCOM && GM_SilencerFlag >= 0) return Kmd(KMD_SOCOM2);
    if (model == MODEL_FAMAS && GM_GameLevel == GM_LEVEL_VERYEASY) return Kmd(KMD_MPFIVE);
    if (model == MODEL_PACK) { static const u_char box[] = {4, 2, 3, 0, 1}; for (int i = 0; i < 5; i++) { DG_DEF *d = Kmd(KMD_BOX_01 + box[i]); if (d) return d; } return NULL; }      /* the crates supplies lie in; which ones a level has varies */
    return Kmd(names[model]); }
/* Rifles carry their magazine as part of the model. These are its faces, so the very same one can come out. */
int VrMagazineFace(const SVECTOR *const *p, int gun) { const VrSeat *s = &VR_SEATS[gun]; if (s->y1 <= s->y0) return 0; for (int c = 0; c < 4; c++) if (p[c]->vy < s->y0 || p[c]->vy > s->y1 || p[c]->vz < s->z0 || p[c]->vz > s->z1) return 0; return 1; }
static int Rifle(void) { return GM_GameLevel == GM_LEVEL_VERYEASY ? VR_SEAT_MP5 : VR_SEAT_FAMAS; }
static int Mesh(DG_DEF *def, VrScene *s, VrQuad *quads, int max, int part, int model) {
    static const u_char order[4] = {0, 1, 3, 2}; int n0 = s->n_quads, gun = Rifle(); const VrSeat *seat = &VR_SEATS[gun];
    for (int m = 0; m < def->n_models + def->n_x_models; m++) { DG_MDL *mdl = &def->models[m]; const u_char *vi = mdl->vindices, *ni = mdl->nindices, *uv = mdl->uvs; int id = -1; DG_TEX *tex = NULL; int tx = 0, ty = 0, tz = 0;
        for (int p = m < def->n_models ? m : -1, g = 0; p >= 0 && p < def->n_models && g < 8; g++) { tx += def->models[p].tx; ty += def->models[p].ty; tz += def->models[p].tz; if (p == 0 || def->models[p].parent == p) break; p = def->models[p].parent; }
        for (int f = 0; f < mdl->n_faces; f++, vi += 4, ni += 4, uv += 8) {
            if ((int)s->n_quads >= max) return s->n_quads - n0;
            if (mdl->texids && mdl->texids[f] != id) { id = mdl->texids[f]; tex = DG_GetTexture(id); }
            if (!tex || !id || ((vi[0] | vi[1] | vi[2] | vi[3]) & 0x80)) continue;
            const SVECTOR *corner[4] = {&mdl->verts[vi[0]], &mdl->verts[vi[1]], &mdl->verts[vi[2]], &mdl->verts[vi[3]]}; if (model == MODEL_MAGAZINE_LONG && !VrMagazineFace(corner, gun)) continue;
            if (model == MODEL_SILENCER && (corner[0]->vy > -217 || corner[1]->vy > -217 || corner[2]->vy > -217 || corner[3]->vy > -217 || corner[0]->vz < 45 || corner[2]->vz < 45)) continue;
            VrQuad *q = &quads[s->n_quads++]; for (int c = 0; c < 4; c++) { int k = order[c]; const SVECTOR *p = &mdl->verts[vi[k]]; VrVertex *v = &q->v[c]; v->x = p->vx + tx; v->y = p->vy + ty; v->z = p->vz + tz; v->part = part; v->pad = 0;
                if (model == MODEL_MAGAZINE_LONG) { float y = p->vy - seat->mouth_y, z = p->vz - seat->mouth_z, down = y * seat->axis_y + z * seat->axis_z, front = y * seat->axis_z - z * seat->axis_y; v->y = (short)-front; v->z = (short)-down; }      /* its mouth at the origin, hanging straight down */
                if (model == MODEL_SILENCER) { v->y += 217; v->z -= 63; }
                v->u = uv[k * 2] * (tex->w + 1) / 256 + tex->off_x; v->v = uv[k * 2 + 1] * (tex->h + 1) / 256 + tex->off_y; Shade(v, mdl->norms && !(ni[k] & 0x80) ? mdl->norms[ni[k]].vy / -4096.0f : 0); }
            q->tpage = tex->tpage; q->clut = tex->clut; q->code = mdl->flag & DG_MODEL_TRANS ? 0x3e : 0x3c; q->flags = PART_BOTH_FACES; q->owner = part; } }
    return s->n_quads - n0; }
/* The game throws out an empty magazine as a small tumbling picture. The same picture on both sides of a thin box makes one you can hold.
 * Its mouth is at the origin; -Y is the front of the weapon, Z up. */
static void Face(VrQuad *q, int part, const short (*p)[3], int u0, int v0, int u1, int v1, DG_TEX *t, float up) {
    for (int c = 0; c < 4; c++) { VrVertex *v = &q->v[c]; v->x = p[c][0]; v->y = p[c][1]; v->z = p[c][2]; v->part = part; v->pad = 0; v->u = t->off_x + (c & 1 ? u1 : u0); v->v = t->off_y + (c & 2 ? v1 : v0); Shade(v, up); }
    q->tpage = t->tpage; q->clut = t->clut; q->code = 0x3c; q->flags = PART_BOTH_FACES; q->owner = part; }
static int Magazine(VrScene *s, VrQuad *quads, int max, int part) {
    DG_TEX *t = DG_GetTexture(PCX_MAGAZIN); if (!t || t->id != PCX_MAGAZIN || (int)s->n_quads + 6 > max) return 0;
    const VrSeat *g = &VR_SEATS[VR_SEAT_SOCOM]; short x = 9, y = 17, z = (short)g->length; VrQuad *q = &quads[s->n_quads];
    const short a[4][3] = {{x, -y, 0}, {x, y, 0}, {x, -y, -z}, {x, y, -z}}, b[4][3] = {{-x, -y, 0}, {-x, y, 0}, {-x, -y, -z}, {-x, y, -z}}, c[4][3] = {{-x, -y, 0}, {x, -y, 0}, {-x, -y, -z}, {x, -y, -z}}, d[4][3] = {{-x, y, 0}, {x, y, 0}, {-x, y, -z}, {x, y, -z}}, e[4][3] = {{-x, -y, 0}, {-x, y, 0}, {x, -y, 0}, {x, y, 0}}, f[4][3] = {{-x, -y, -z}, {-x, y, -z}, {x, -y, -z}, {x, y, -z}};
    Face(q, part, a, 9, 1, 23, 31, t, 0.1f); Face(q + 1, part, b, 9, 1, 23, 31, t, 0.1f); Face(q + 2, part, c, 10, 3, 13, 30, t, 0); Face(q + 3, part, d, 19, 3, 22, 30, t, 0); Face(q + 4, part, e, 9, 1, 23, 4, t, 0.8f); Face(q + 5, part, f, 9, 27, 23, 31, t, -0.6f); s->n_quads += 6; return 6; }
void Props(VrScene *s, const VrInput *in, VrPart *parts, VrQuad *quads, int max_parts, int max_quads) {
    for (int i = 0; i < PROPS; i++) { int model = in->prop[i]; s->prop_model[i] = MODEL_NONE; if (model <= MODEL_NONE || model >= MODELS || (int)s->n_parts >= max_parts) continue;
        int part = s->n_parts, first = s->n_quads, n = 0; if (model == MODEL_MAGAZINE) n = Magazine(s, quads, max_quads, part); else { DG_DEF *def = Find(model == MODEL_MAGAZINE_LONG ? MODEL_FAMAS : model); if (def) n = Mesh(def, s, quads, max_quads, part, model); }
        if (n <= 0) { s->n_quads = first; continue; }
        VrPart *p = &parts[s->n_parts++]; p->object = 0x50000000u + i; p->piece = i; p->raise = 0; p->flags = PART_PROP; for (int k = 0; k < 12; k++) p->m[k] = 0;
        short lo[3] = {32000, 32000, 32000}, hi[3] = {-32000, -32000, -32000}; for (int q = first; q < (int)s->n_quads; q++) for (int c = 0; c < 4; c++) { const short *v = &quads[q].v[c].x; for (int k = 0; k < 3; k++) { if (v[k] < lo[k]) lo[k] = v[k]; if (v[k] > hi[k]) hi[k] = v[k]; } }
        for (int k = 0; k < 3; k++) { s->prop_lo[i][k] = lo[k]; s->prop_hi[i][k] = hi[k]; } s->prop_model[i] = model; } }
