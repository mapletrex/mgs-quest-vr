/* Test runner: boots the game image without a headset and logs what it asks the app to draw. */
#include "image.h"
#include "../host_api.h"
#include "../vr_shared.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>
static FILE *dump; static void Dump(uint32_t kind, const void *a, uint32_t n) { if (dump) { uint32_t h[2] = {kind, n}; fwrite(h, 8, 1, dump); if (a) fwrite(a, n, 1, dump); } }
static unsigned layer_count, scene_count; static VrScene last;
/* A pretend player (test/script.cpp) moves the headset and controllers; without it the pad is idle. */
__attribute__((weak)) void script_input(VrInput *o) { memset(o, 0, sizeof *o); o->enabled = 1; o->push = -1; }
__attribute__((weak)) void script_scene(const VrScene *s) {}
__attribute__((weak)) void script_pad(HostPad *o) {}
__attribute__((weak)) const void *script_tracked(uint32_t *n) { return 0; }
void host_vr_input(VrInput *o) {
    script_input(o); uint32_t n; const void *t = script_tracked(&n); if (t) Dump(3, t, n); }
void host_vr_scene(const VrScene *s) { scene_count++; last = *s; script_scene(s);
    int full = 1; const char *l = getenv("SHOTS"); if (dump && l) for (full = 0; *l; l++) { unsigned at = strtoul(l, (char **)&l, 10); if (scene_count + 8 >= at && scene_count <= at) full = 1; if (!*l) break; }      /* only the moments asked for keep their 3D world: small files */
    if (dump && !full) { VrScene e = *s; e.n_parts = e.n_quads = e.n_effects = 0; Dump(2, &e, sizeof e); return; }
    if (dump) { uint32_t a = s->n_parts * sizeof(VrPart), b = s->n_quads * sizeof(VrQuad), c = s->n_effects * sizeof(VrEffect), h[2] = {2, sizeof *s + a + b + c}; fwrite(h, 8, 1, dump); fwrite(s, sizeof *s, 1, dump); fwrite(GP(char, s->parts), 1, a, dump); fwrite(GP(char, s->quads), 1, b, dump); fwrite(GP(char, s->effects), 1, c, dump); } }
/* The game keeps copies of its palettes in video memory and reads them back (white flashes, night vision). So there is some here: uploads, copies, reads. */
static uint32_t vram[512][1024]; static uint8_t *back; static size_t back_n;
static void Memory(uint32_t op, const unsigned char *p, uint32_t n) {
    int32_t r[6] = {0}; memcpy(r, p, n < 24 ? n : 24); int x = r[0], y = r[1], w = r[2], h = r[3]; if (w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > 1024 || y + h > 512) return;
    if (op == 3 && n >= 16u + (unsigned)w * h * 4) for (int j = 0; j < h; j++) memcpy(&vram[y + j][x], p + 16 + (size_t)j * w * 4, w * 4);
    if (op == 4 && r[4] >= 0 && r[5] >= 0 && r[4] + w <= 1024 && r[5] + h <= 512) for (int j = 0; j < h; j++) memmove(&vram[r[5] + j][r[4]], &vram[y + j][x], w * 4);
    if (op == 5) { back = realloc(back, back_n + (size_t)w * h * 4); for (int j = 0; j < h; j++) { memcpy(back + back_n, &vram[y + j][x], w * 4); back_n += w * 4; } } }
static unsigned op_count[40], frames, frame_limit = 300; static uint64_t bytes_total, audio_bytes, start_ns;
static void Summary(const char *why) {
    printf("\n== %s after %.1fs: %u frames, %llu KB of drawing commands, %llu KB of audio, %d missing calls\n", why,
           (host_now_ns() - start_ns) / 1e9, frames, (unsigned long long)bytes_total / 1024, (unsigned long long)audio_bytes / 1024, image_missing_calls);
    for (int i = 0; i < 40; i++) if (op_count[i]) printf("   op %d x%u\n", i, op_count[i]);
    printf("   layers %u, scenes %u (last: flags %x, %u parts, %u quads, %u effects, stage %s)\n", layer_count, scene_count, last.flags, last.n_parts, last.n_quads, last.n_effects, last.stage);
    fflush(stdout); }
int host_write(int fd, const void *b, unsigned n) { return (int)write(fd, b, n); }
void host_exit(int c) { Summary("game exited"); _exit(c); }
void gpu_present(const void *p, unsigned n);
void host_present(const void *p, unsigned n) {
    gpu_present(p, n);
    const unsigned char *c = p, *end = c + n; bytes_total += n; Dump(1, p, n);
    while (c + 8 <= end) {
        uint32_t size, op; memcpy(&size, c, 4); memcpy(&op, c + 4, 4);
        if (op == 100 || op == 101) { layer_count++; c += 8 + size; continue; }
        if (op >= 40 || c + 8 + size > end) { printf("bad command %u size %u\n", op, size); host_exit(9); }
        if (op == 3 || op == 4 || op == 5) Memory(op, c + 8, size);
        op_count[op]++; if (op == 7 && ++frames >= frame_limit) { Summary("reached frame limit"); if (dump) fclose(dump); _exit(0); }
        c += 8 + size; } }
/* With test/gpu_link.cpp linked in, the app's real 2D renderer answers instead. */
__attribute__((weak)) void gpu_present(const void *p, unsigned n) {}
__attribute__((weak)) int gpu_reply(unsigned op, void *r, unsigned n) { return 0; }
unsigned host_reply(unsigned op, void *r, unsigned n) {
    if (gpu_reply(op, r, n)) return 0;
    if (r) memset(r, 0, n);
    if (op == 1) { uint32_t v[7] = {15, 35, 0x1fffffff, 1, 2, 3, 4}; memcpy(r, v, sizeof v); }
    if (op == 5) { memcpy(r, back, n < back_n ? n : back_n); back_n = 0; }
    if (op >= 26 && op <= 31) ((uint32_t *)r)[0] = 1;      /* "no menu action" */
    return 0; }
void host_audio_put(const void *s, unsigned n) { audio_bytes += n; }
int host_audio_queued(void) { return 0; }
void host_audio_pause(int p) {}
void host_audio_clear(void) {}
void host_audio_ratio(unsigned r) {}
void host_pad(unsigned port, HostPad *o) { memset(o, 0, sizeof *o); o->connected = port == 0; if (port == 0) script_pad(o); }
void host_rumble(unsigned p, unsigned a, unsigned b) {}
static void Crash(int s, siginfo_t *i, void *u) { if (s != SIGILL && image_low_access(u)) { if (image_note[0]) printf("%s\n", image_note); return; } if (image_recover(u)) { printf("[caught] in %s\n", image_where(*GP(uint32_t, image_symbol("vr_shield") + 8))); return; }
    ucontext_t *c = u; uint32_t pc = (uint32_t)c->uc_mcontext.pc, lr = (uint32_t)c->uc_mcontext.regs[30];
    printf("\nCRASH signal %d, address %p\n  at   %08x %s\n", s, i->si_addr, pc, image_where(pc)); printf("  from %08x %s\n", lr, image_where(lr));
    uint32_t fp = (uint32_t)c->uc_mcontext.regs[29];
    for (int k = 0; k < 10 && fp >= image_base() - 0x800000u && fp < image_base(); k++) { uint64_t *f = GP(uint64_t, fp); printf("       %08x %s\n", (uint32_t)f[1], image_where((uint32_t)f[1])); if ((uint32_t)f[0] <= fp) break; fp = (uint32_t)f[0]; }
    Summary("crashed"); _exit(3); }
int main(int argc, char **argv) {
    if (argc < 4) { puts("usage: runner game.elf disc1.cue disc2.cue|- [stage] [frames]"); return 2; }
    static char alt[65536]; stack_t st = {.ss_sp = alt, .ss_size = sizeof alt}; sigaltstack(&st, 0);
    struct sigaction sa = {.sa_sigaction = Crash, .sa_flags = SA_SIGINFO | SA_ONSTACK}; sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGILL, &sa, 0);
    if (getenv("VR_DUMP")) dump = fopen(getenv("VR_DUMP"), "wb");
    if (argc > 5) frame_limit = atoi(argv[5]);
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); void *d = malloc(n); if (fread(d, 1, n, f) != (size_t)n) return 1;
    fclose(f);
    if (image_load(d, n)) { printf("load failed: %s\n", image_error); return 1; }
    if (getenv("POKE") && image_symbol("vr_poke")) {      /* "va=1b,l10=fd62,V3ad=1": v = script variables, l = linked variables; capitals are single bytes; all hex */
        struct { uint32_t at, size, value; } *t = GP(void, image_symbol("vr_poke")); int k = 0; uint32_t link = image_symbol("linkvarbuf"); char *l = strdup(getenv("POKE")), *q = strtok(l, ",");
        for (; q && k < 63; q = strtok(0, ","), k++) { char *e; uint32_t off = strtoul(q + 1, &e, 16); t[k].at = link + ((*q | 32) == 'v' ? (uint32_t)atoi(getenv("VARS")) : 0) + off; t[k].size = *q < 'a' ? 1 : 2; t[k].value = strtoul(e + 1, 0, 16); } }
    char *s = image_scratch(); const char *arg[3] = {argv[2], argv[3][0] == '-' ? "" : argv[3], argc > 4 ? argv[4] : ""}; uint32_t at[3];
    for (int i = 0; i < 3; i++) { strcpy(s, arg[i]); at[i] = LOW(s); s += strlen(s) + 1; }
    if (getenv("TEST_MODE") && image_symbol("vr_test_mode")) *GP(int, image_symbol("vr_test_mode")) = atoi(getenv("TEST_MODE"));
    if (getenv("OLD") && image_symbol("vr_test_old")) *GP(int, image_symbol("vr_test_old")) = 1;
    if (getenv("WEAK") && image_symbol("vr_test_weak")) *GP(int, image_symbol("vr_test_weak")) = atoi(getenv("WEAK"));      /* nobody has more life than this: to see what comes after a fight */
    if (getenv("TEST_WEAPON")) *GP(int, image_symbol("vr_test_weapon")) = atoi(getenv("TEST_WEAPON"));
    start_ns = host_now_ns();
    const char *entry = getenv("RUN_SYMBOL"); int r = image_call(image_symbol(entry ? entry : "quest_main"), at[0], at[1], at[2], 0);
    if (entry) return r;
    Summary("game returned"); return r; }
