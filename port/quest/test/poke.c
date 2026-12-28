/* Test builds only: starts a level as the story would have left things. The runner fills the table (POKE in port/quest/host/runner.c). */
#include <stdio.h>
struct poke { unsigned at, size, value; } vr_poke[64]; int vr_poke_done;
void __real_MgsNativeReloadOverlay(void);
void __wrap_MgsNativeReloadOverlay(void) {
    __real_MgsNativeReloadOverlay(); if (vr_poke_done || !vr_poke[0].at) return; vr_poke_done = 1;
    for (int i = 0; i < 64 && vr_poke[i].at; i++) { if (vr_poke[i].size == 1) *(unsigned char *)vr_poke[i].at = vr_poke[i].value; else *(unsigned short *)vr_poke[i].at = vr_poke[i].value; }
    printf("[poke] story set\n"); }
/* How much life an opponent has left, whenever it changes. */
struct bar { const char *name; };
void __real_MENU_DrawBar(int x, int y, int rest, int now, struct bar *b); void __real_MENU_DrawBar2(int y, int rest, int now, int max, struct bar *b);
static void Told(struct bar *b, int now) { static struct { const char *name; int now; } was[8]; int i = 0; while (i < 7 && was[i].name && was[i].name != b->name) i++; if (was[i].name == b->name && was[i].now == now) return; was[i].name = b->name; was[i].now = now; printf("[bar] %s %d\n", b->name ? b->name : "?", now); }
void __wrap_MENU_DrawBar(int x, int y, int rest, int now, struct bar *b) { Told(b, now); __real_MENU_DrawBar(x, y, rest, now, b); }
void __wrap_MENU_DrawBar2(int y, int rest, int now, int max, struct bar *b) { Told(b, now); __real_MENU_DrawBar2(y, rest, now, max, b); }
