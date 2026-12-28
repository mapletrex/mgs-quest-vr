#include <math.h>
#include <string.h>
#include "libdg/libdg.h"
#include "libgcl/libgcl.h"
#include "libgv/libgv.h"
#include "fmt_img.h"
#include "sky.h"
/* The start of the game's own record for it: where the picture is and how fast it drifts. */
typedef struct { GV_ACT actor; DG_PRIM *prim; DG_IMG *img; DG_TEX *tex[16]; short speed; } Record;
static Record *sky; static GV_ACTFUNC ending; static int elevation, born;
static void End(GV_ACT *a) { GV_ACTFUNC e = ending; if ((GV_ACT *)sky == a) sky = NULL; if (e) e(a); }
void *__real_NewSphere(int name, int where, int argc, char **argv);
void *__wrap_NewSphere(int name, int where, int argc, char **argv) {
    char *o = GCL_GetOption('y'); int up = o ? GCL_StrToInt(o) : 0; Record *w = __real_NewSphere(name, where, argc, argv);
    if (w && w->prim && w->img && w->actor.die != End) { sky = w; elevation = up; born = GV_Time; ending = w->actor.die; w->actor.die = End; } return w; }
int SkyIs(const void *prim) { return sky && prim && sky->prim == prim; }
int Sky(VrEffect *out, int most, const float *eye) {
    const DG_IMG *g = sky->img; int w = g->image_width, h = g->image_height, tw = g->tile_width, th = g->tile_height, n = 0; if (w <= 0 || h <= 0 || tw <= 0 || th <= 0 || g->textures[0] > 16) return 0;
    int nx = w / tw, ny = h / th, t = GV_Time - born, drift = sky->speed > 0 ? (t & 0xffff) / sky->speed & (w - 1) : sky->speed < 0 ? (t & 0xffff) * -sky->speed & (w - 1) : 0; const float FAR = 100000; const POLY_FT4 *like = (const POLY_FT4 *)sky->prim->packs[0] + 1;
    static float s[260], c[260]; if (nx > 256) return 0; for (int i = 0; i <= nx; i++) { float a = (w - 1 - i * tw + drift) * 6.2831853f / w; s[i] = sinf(a) * FAR; c[i] = cosf(a) * FAR; }
    for (int y = 0; y < ny; y++) { float top = -(y * th - h / 2 + elevation) / 285.0f * FAR, low = top - th / 285.0f * FAR;
        for (int x = 0; x < nx && n < most; x++) { const DG_IMG_ATTRIB *a = &g->attribs[g->tilemap[y * nx + x]]; const DG_TEX *p = sky->tex[a->texid & 15]; if (!p) continue; VrEffect *e = &out[n++]; memset(e, 0, sizeof *e);
            for (int k = 0; k < 4; k++) { int i = x + (k & 1), u = a->xoff + p->off_x + (k & 1 ? tw - 1 : 0), v = a->yoff + p->off_y + (k & 2 ? th - 1 : 0); e->p[k][0] = eye[3] + s[i]; e->p[k][1] = eye[7] + (k & 2 ? low : top); e->p[k][2] = eye[11] + c[i]; e->uv[k][0] = u > 255 ? 255 : u; e->uv[k][1] = v > 255 ? 255 : v; e->rgb[k][0] = like->r0; e->rgb[k][1] = like->g0; e->rgb[k][2] = like->b0; }
            e->tpage = p->tpage; e->clut = p->clut; e->code = 0x2c; e->textured = 1; e->object = 0x53000000u + y * 256 + x; } }
    return n; }
