/* Test runner: boots the game image without a headset and logs what it asks the app to draw. */
#include "image.h"
#include "../host_api.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>
static unsigned op_count[40], frames, frame_limit = 300; static uint64_t bytes_total, audio_bytes, start_ns;
static void Summary(const char *why) {
    printf("\n== %s after %.1fs: %u frames, %llu KB of drawing commands, %llu KB of audio, %d missing calls\n", why,
           (host_now_ns() - start_ns) / 1e9, frames, (unsigned long long)bytes_total / 1024, (unsigned long long)audio_bytes / 1024, image_missing_calls);
    for (int i = 0; i < 40; i++) if (op_count[i]) printf("   op %d x%u\n", i, op_count[i]);
    fflush(stdout); }
int host_write(int fd, const void *b, unsigned n) { return (int)write(fd, b, n); }
void host_exit(int c) { Summary("game exited"); _exit(c); }
void host_present(const void *p, unsigned n) {
    const unsigned char *c = p, *end = c + n; bytes_total += n;
    while (c + 8 <= end) {
        uint32_t size, op; memcpy(&size, c, 4); memcpy(&op, c + 4, 4);
        if (op >= 40 || c + 8 + size > end) { printf("bad command %u size %u\n", op, size); host_exit(9); }
        op_count[op]++; if (op == 7 && ++frames >= frame_limit) { Summary("reached frame limit"); _exit(0); }
        c += 8 + size; } }
unsigned host_reply(unsigned op, void *r, unsigned n) {
    if (r) memset(r, 0, n);
    if (op == 1) { uint32_t v[7] = {15, 35, 0x1fffffff, 1, 2, 3, 4}; memcpy(r, v, sizeof v); }
    if (op >= 26 && op <= 31) ((uint32_t *)r)[0] = 1;      /* "no menu action" */
    return 0; }
void host_audio_put(const void *s, unsigned n) { audio_bytes += n; }
int host_audio_queued(void) { return 0; }
void host_audio_pause(int p) {}
void host_audio_clear(void) {}
void host_pad(unsigned port, HostPad *o) { memset(o, 0, sizeof *o); o->connected = port == 0; }
void host_rumble(unsigned p, unsigned a, unsigned b) {}
static void Crash(int s, siginfo_t *i, void *u) {
    ucontext_t *c = u; uint32_t pc = (uint32_t)c->uc_mcontext.pc, lr = (uint32_t)c->uc_mcontext.regs[30];
    printf("\nCRASH signal %d, address %p\n  at   %08x %s\n", s, i->si_addr, pc, image_where(pc)); printf("  from %08x %s\n", lr, image_where(lr));
    uint32_t fp = (uint32_t)c->uc_mcontext.regs[29];
    for (int k = 0; k < 10 && fp >= 0x1F000000u && fp < 0x3C000000u; k++) { uint64_t *f = GP(uint64_t, fp); printf("       %08x %s\n", (uint32_t)f[1], image_where((uint32_t)f[1])); if ((uint32_t)f[0] <= fp) break; fp = (uint32_t)f[0]; }
    Summary("crashed"); _exit(3); }
int main(int argc, char **argv) {
    if (argc < 4) { puts("usage: runner game.elf disc1.cue disc2.cue|- [stage] [frames]"); return 2; }
    static char alt[65536]; stack_t st = {.ss_sp = alt, .ss_size = sizeof alt}; sigaltstack(&st, 0);
    struct sigaction sa = {.sa_sigaction = Crash, .sa_flags = SA_SIGINFO | SA_ONSTACK}; sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGILL, &sa, 0);
    if (argc > 5) frame_limit = atoi(argv[5]);
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); void *d = malloc(n); if (fread(d, 1, n, f) != (size_t)n) return 1;
    fclose(f);
    if (image_load(d, n)) { printf("load failed: %s\n", image_error); return 1; }
    char *s = image_scratch(); const char *arg[3] = {argv[2], argv[3][0] == '-' ? "" : argv[3], argc > 4 ? argv[4] : ""}; uint32_t at[3];
    for (int i = 0; i < 3; i++) { strcpy(s, arg[i]); at[i] = LOW(s); s += strlen(s) + 1; }
    start_ns = host_now_ns();
    const char *entry = getenv("RUN_SYMBOL"); int r = image_call(image_symbol(entry ? entry : "quest_main"), at[0], at[1], at[2], 0);
    if (entry) return r;
    Summary("game returned"); return r; }
