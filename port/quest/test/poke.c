/* Test builds only: starts a level as the story would have left things. The runner fills the table (POKE in port/quest/host/runner.c). */
#include <stdio.h>
struct poke { unsigned at, size, value; } vr_poke[64]; int vr_poke_done;
void __real_MgsNativeReloadOverlay(void);
void __wrap_MgsNativeReloadOverlay(void) {
    __real_MgsNativeReloadOverlay(); if (vr_poke_done || !vr_poke[0].at) return; vr_poke_done = 1;
    for (int i = 0; i < 64 && vr_poke[i].at; i++) { if (vr_poke[i].size == 1) *(unsigned char *)vr_poke[i].at = vr_poke[i].value; else *(unsigned short *)vr_poke[i].at = vr_poke[i].value; }
    printf("[poke] story set\n"); }
