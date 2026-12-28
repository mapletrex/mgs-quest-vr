/* One broken object must not end the game. Each object's turn runs behind a shield: if it crashes, the app's signal handler
 * returns here, the object loses that turn, and one that keeps crashing is taken out of the game. */
#include <sys/types.h>
#include <stdint.h>
#include "mgstype.h"
#include "libgv/libgv.h"
#undef printf
extern int printf(const char *, ...); extern int strcmp(const char *, const char *);
extern void *sna_800ABBA0; extern short GM_MagazineMax; extern int GearEmpty(void);
typedef struct { uint32_t armed, caught, pc, address; uint64_t x[12], sp, d[8]; } Shield; Shield vr_shield;
int VrRaise(Shield *);                                       /* 0 now; 1 when it comes back after a crash */
__asm__(".text\n.global VrRaise\n.type VrRaise,%function\nVrRaise:\n mov w0, w0\n add x1, x0, #16\n stp x19, x20, [x1]\n stp x21, x22, [x1, #16]\n stp x23, x24, [x1, #32]\n stp x25, x26, [x1, #48]\n stp x27, x28, [x1, #64]\n stp x29, x30, [x1, #80]\n mov x2, sp\n str x2, [x1, #96]\n"
        " stp d8, d9, [x1, #104]\n stp d10, d11, [x1, #120]\n stp d12, d13, [x1, #136]\n stp d14, d15, [x1, #152]\n mov w2, #1\n str w2, [x0]\n mov w0, #0\n ret\n");
static struct { GV_ACT *who; int count, when; } seen[16]; static int total;
int VrGuarded(void (*work)(int), int arg, const char *name) {              /* for our own code */
    Shield keep = vr_shield; int bad = VrRaise(&vr_shield); if (!bad) work(arg); else printf("[caught] %s\n", name);
    { uint32_t n = vr_shield.caught; vr_shield = keep; vr_shield.caught = n; } return !bad; }
static int Core(const char *n) { static const char *const l[] = {"gvd.c", "dgd.c", "gamed.c", "menuman.c", "sna_init.c", "camera.c", "fs.c", "pad.c", "over.c", 0}; if (!n) return 0; for (int i = 0; l[i]; i++) if (!strcmp(l[i], n)) return 1; return 0; }
void VrShield(void (*act)(GV_ACT *), GV_ACT *who) {
    Shield keep = vr_shield; const char *name = who->filename; GV_ACT *volatile self = who;
    /* He reloads by himself as soon as a gun is empty. When you do that by hand he must not notice: for his turn it is a gun without magazines. */
    volatile int hide = who == (GV_ACT *)sna_800ABBA0 && GearEmpty() ? GM_MagazineMax : 0; if (hide) GM_MagazineMax = 0;
    if (total > 400 || !VrRaise(&vr_shield)) act(who);
    else { int i = 0, k = -1; for (; i < 16; i++) { if (seen[i].who == self) { k = i; break; } if (k < 0 && (!seen[i].who || GV_Time - seen[i].when > 300)) k = i; }
        if (k < 0) k = 0;
        if (seen[k].who != self || GV_Time - seen[k].when > 300) seen[k].count = 0;
        seen[k].who = self; seen[k].when = GV_Time; seen[k].count++; total++;
        if (seen[k].count <= 3) printf("[caught] %s, turn %d\n", name ? name : "an object", GV_Time);
        if (seen[k].count == 3 && !Core(name)) { self->act = NULL; self->die = NULL; printf("[caught] %s taken out\n", name ? name : "an object"); } }
    if (hide && GM_MagazineMax == 0) GM_MagazineMax = hide;
    { uint32_t n = vr_shield.caught; vr_shield = keep; vr_shield.caught = n; } }
