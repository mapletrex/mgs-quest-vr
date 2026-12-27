/* The PS1 kernel threads the game's scheduler expects, as cooperative fibers.
 * Behaviour follows Re:Integral's src/mgs_threads.c (MIT, see THIRD_PARTY.md); the Windows fiber
 * calls are replaced with a small arm64 stack switch. */
#undef OpenEvent
#include <kernel.h>
#include <libapi.h>
#include <libetc.h>
#include "mgs_threads.h"
enum { COUNT = 16, STACK = 1024 * 1024, REG_GP = 28, REG_SP = 29 };
typedef struct { void *stack; unsigned sp; unsigned long (*entry)(void); struct TCB tcb; int critical, peak, used; int live; } Thread;
static Thread threads[COUNT];
static unsigned long current, limit = COUNT, config_stack;
static unsigned host_top;
/* Saves callee-saved registers on this stack, stores sp through from, loads sp from to. */
void fiber_switch(unsigned *from, unsigned to);
__asm__(".text\n.align 4\n.global fiber_switch\n.type fiber_switch,%function\nfiber_switch:\n"
        " stp x29, x30, [sp, #-160]!\n stp x19, x20, [sp, #16]\n stp x21, x22, [sp, #32]\n stp x23, x24, [sp, #48]\n"
        " stp x25, x26, [sp, #64]\n stp x27, x28, [sp, #80]\n stp d8, d9, [sp, #96]\n stp d10, d11, [sp, #112]\n"
        " stp d12, d13, [sp, #128]\n stp d14, d15, [sp, #144]\n mov x2, sp\n str w2, [x0]\n mov w1, w1\n mov sp, x1\n"
        " ldp x19, x20, [sp, #16]\n ldp x21, x22, [sp, #32]\n ldp x23, x24, [sp, #48]\n ldp x25, x26, [sp, #64]\n"
        " ldp x27, x28, [sp, #80]\n ldp d8, d9, [sp, #96]\n ldp d10, d11, [sp, #112]\n ldp d12, d13, [sp, #128]\n"
        " ldp d14, d15, [sp, #144]\n ldp x29, x30, [sp], #160\n ret\n");
void MgsThreadsFail(const char *m) { fprintf(stderr, "MGS scheduler: %s\n", m); abort(); }
static Thread *Get(unsigned long t) {
    threads[0].live = 1;
    if (t >= limit || !threads[t].live) MgsThreadsFail("invalid or closed thread descriptor");
    return &threads[t];
}
static void Record(void) {
    Thread *t = &threads[current]; unsigned sp = (unsigned)__builtin_frame_address(0);
    unsigned top = current ? (unsigned)t->stack + STACK : host_top ? host_top : (host_top = sp);
    if (current && (sp < (unsigned)t->stack + 4096 || sp > top)) MgsThreadsFail("game thread ran out of stack");
    t->tcb.reg[REG_SP] = sp; t->used = (int)(top - sp); if (t->used > t->peak) t->peak = t->used;
}
static void Entry(void) { Record(); threads[current].entry(); MgsThreadsFail("a game thread returned"); }
unsigned long OpenTh(unsigned long (*f)(), unsigned long sp, unsigned long gp) {
    unsigned long i; Get(0);
    if (!f) MgsThreadsFail("thread has no entry point");
    for (i = 1; i < limit && threads[i].live; i++);
    if (i == limit) MgsThreadsFail("thread table is full");
    Thread *t = &threads[i]; memset(t, 0, sizeof *t);
    if (!(t->stack = memalign(16, STACK))) MgsThreadsFail("cannot allocate a stack");
    t->live = t->critical = 1; t->entry = f; t->tcb.status = TcbStACTIVE; t->tcb.reg[REG_SP] = sp; t->tcb.reg[REG_GP] = gp;
    uint64_t *frame = (uint64_t *)((char *)t->stack + STACK - 160); memset(frame, 0, 160);
    frame[1] = (unsigned)Entry; t->sp = (unsigned)frame;
    return i;
}
long ChangeTh(unsigned long n) {
    Thread *to = Get(n), *from = &threads[current];
    if (CheckCallback()) MgsThreadsFail("thread switch inside an interrupt callback");
    if (n == current) return 1;
    Record();
    if (from->critical) PS1_ExitCriticalSection();
    current = n;
    if (to->critical) PS1_EnterCriticalSection();
    fiber_switch(&from->sp, to->sp);
    return 1;
}
long CloseTh(unsigned long n) {
    Thread *t = Get(n); if (!n || n == current) MgsThreadsFail("cannot close the running thread");
    free(t->stack); memset(t, 0, sizeof *t); return 1;
}
void SwEnterCriticalSection(void) { if (!CheckCallback()) { threads[current].critical = 1; PS1_EnterCriticalSection(); } }
void SwExitCriticalSection(void) { if (!CheckCallback()) { threads[current].critical = 0; PS1_ExitCriticalSection(); } }
unsigned long GetGp(void) { return threads[current].tcb.reg[REG_GP]; }
unsigned long GetSp(void) { Record(); return threads[current].tcb.reg[REG_SP]; }
struct TCB *MgsThreadsGetTcb(unsigned long n) { return &Get(n)->tcb; }
void MgsThreadsStackUsage(unsigned long n, int *peak, int *used, int *lim) {
    Thread *t = Get(n); if (n == current) Record(); *peak = t->peak; *used = t->used; *lim = STACK; }
long SetConf(unsigned long ev, unsigned long tcb, unsigned long sp) {
    if (ev != 16 || !tcb || tcb >= COUNT) MgsThreadsFail("unsupported kernel table size");
    for (int i = 1; i < COUNT; i++) if (threads[i].live) MgsThreadsFail("reconfigured with threads open");
    limit = tcb + 1; config_stack = sp; return 1; }
void GetConf(unsigned long *ev, unsigned long *tcb, unsigned long *sp) { *ev = 16; *tcb = limit - 1; *sp = config_stack; }
void MgsThreadsShutdown(void) {
    if (current || CheckCallback()) MgsThreadsFail("shutdown needs the main thread");
    for (int i = 1; i < COUNT; i++) if (threads[i].live) CloseTh(i);
    PS1_ExitCriticalSection(); memset(threads, 0, sizeof threads); limit = COUNT; }
