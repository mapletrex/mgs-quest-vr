/* Elevator panels. The game zooms in on them with its own camera; here you stay where you are and press the floor button with a finger, or pick it
 * with the stick. Everything after that, doors, ride and arrival, is the game's own. */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include "mgstype.h"
#include "game/game.h"
#include "libdg/libdg.h"
#include "libgv/libgv.h"
#include "../vr_shared.h"
#undef printf
#include "panel.h"
typedef struct { GV_ACT actor; DG_PRIM *buttons, *sign; u_short a, b, name; short state, count, at; char here; } Panel;      /* the beginning of the game's own record */
static struct { Panel *p; const char *file; } known[8]; static int n_known, want = -1, waiting; static Panel *busy;
void *__real_NewElevatorPanel(int name, int where, int argc, char **argv);
void *__wrap_NewElevatorPanel(int name, int where, int argc, char **argv) { Panel *p = __real_NewElevatorPanel(name, where, argc, argv); if (p) { int i = n_known++ & 7; known[i].p = p; known[i].file = p->actor.filename; } return p; }
static int Alive(int i) { DG_CHANL *ch = &DG_Chanls[1]; Panel *p = known[i].p; if (!p || p->actor.filename != known[i].file || !p->buttons || p->count < 1 || p->count > 12) return 0; for (int k = ch->prim_index; k < ch->queue_size; k++) if (ch->queue[k] == (DG_OBJS *)p->buttons) return 1; return 0; }
int PanelState(void) { return !busy ? PANEL_NONE : busy->state == 5 || busy->state == 6 ? PANEL_CHOOSING : busy->state == 7 || busy->state == 8 || busy->state == 11 ? PANEL_GOING : PANEL_NONE; }
/* How far is a point in front of a button (mm)? 32000 when it is beside it. */
static int Over(Panel *p, int button, const float *at) {
    MATRIX *m = &p->buttons->world; SVECTOR *v = &p->buttons->pos[button * 4]; float d[3] = {at[0] - m->t[0], at[1] - m->t[1], at[2] - m->t[2]}, q[3]; for (int c = 0; c < 3; c++) q[c] = (d[0] * m->m[0][c] + d[1] * m->m[1][c] + d[2] * m->m[2][c]) / 4096;
    if (q[0] < v[0].vx - 12 || q[0] > v[1].vx + 12 || q[1] > v[0].vy + 4 || q[1] < v[2].vy - 4) return 32000; return (int)(q[2] < 0 ? -q[2] : q[2]); }
unsigned PanelTick(const VrInput *in, unsigned buttons, unsigned *ask) {
    static int far_[2] = {1, 1}; busy = NULL; Panel *near_ = NULL; for (int i = 0; i < 8; i++) if (Alive(i)) { int s = known[i].p->state; if (s >= 5 && s <= 11) busy = known[i].p; if (s == 3 && !(known[i].p->buttons->type & DG_PRIM_INVISIBLE)) near_ = known[i].p; }
    Panel *p = busy && PanelState() == PANEL_CHOOSING ? busy : near_; if (!p) { want = -1; far_[0] = far_[1] = 1; return buttons; }
    for (int h = 0; h < 2; h++) { if (!in->finger_on[h]) { far_[h] = 1; continue; } int hit = -1, best = 32000; for (int b = 0; b < p->count; b++) { int d = Over(p, b, in->finger[h]); if (d < best) best = d, hit = b; }
        if (best > 75) far_[h] = 1; else if (best < 40 && far_[h] && want < 0) { far_[h] = 0; want = hit; waiting = 0; *ask |= h ? ASK_TOUCH_RIGHT : ASK_TOUCH_LEFT; printf("[panel] button %d of %d pressed by hand %d\n", hit, p->count, h); } }
    if (want >= 0) {                                              /* the same presses the pad would send: open the panel, pick, confirm */
        static int beat; beat++; buttons &= ~(PAD_CIRCLE | PAD_CROSS | PAD_UP | PAD_DOWN); if (++waiting > 90) want = -1;
        else if (p->state == 3) { if (beat & 1) buttons |= PAD_CIRCLE; } else if (p->state == 6) { static int down; if (p->at != want) { if (!(beat & 1)) buttons |= PAD_DOWN; down = 0; } else if (down++ < 2) buttons |= PAD_CIRCLE; else { want = -1; down = 0; } } }
    return buttons; }
