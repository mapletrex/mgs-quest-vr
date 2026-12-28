#include "image.h"
#include "../host_api.h"
#include "../vr_shared.h"
#include <elf.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <signal.h>
#include <ucontext.h>
#include <asm/sigcontext.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#define PAGE 0x10000u
#define STACK_SIZE 0x00800000u
#define LINKED_AT 0x20000000u
char image_error[256]; int image_missing_calls;
static char *file; static Elf32_Sym *syms; static int nsyms; static const char *strs; static const char **names;
static uint32_t stack_top, slide;                      /* slide: how far from its linked address the image was loaded */
/* Android keeps its own things in the low 4 GB too, so look for a free range instead of insisting on one. Below 2 GB is preferred. */
static uint32_t reserve(uint32_t size) {
    static uint64_t used[4096][2]; int n = 0; unsigned long long lo, hi; char line[512]; FILE *f = fopen("/proc/self/maps", "r");
    if (f) { while (n < 4096 && fgets(line, sizeof line, f)) if (sscanf(line, "%llx-%llx", &lo, &hi) == 2 && lo < 0x100000000ull) { used[n][0] = lo; used[n++][1] = hi; } fclose(f); }
    uint32_t first = getenv("IMAGE_BASE") ? strtoul(getenv("IMAGE_BASE"), 0, 0) : 0x20000000u;
    for (int pass = 0; pass < 2; pass++) for (uint64_t at = pass ? 0x10000000u : first; at + size < 0xF0000000ull;) {
        uint64_t next = 0;
        for (int i = 0; i < n; i++) if (used[i][0] < at + size && used[i][1] > at && used[i][1] > next) next = used[i][1];
        if (!next) {
            void *want = (void *)(uintptr_t)at, *p = mmap(want, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
            if (p == want) return (uint32_t)at;
            if (p != MAP_FAILED) munmap(p, size);
            next = at + 0x100000; }
        at = (next + PAGE - 1) & ~(uint64_t)(PAGE - 1); }
    snprintf(image_error, sizeof image_error, "no free %u MB range of memory below 4 GB", size >> 20); return 0; }
uint32_t image_symbol(const char *n) {
    for (int i = 0; i < nsyms; i++) if (syms[i].st_shndx && ELF32_ST_BIND(syms[i].st_info) == STB_GLOBAL && !strcmp(strs + syms[i].st_name, n)) return syms[i].st_value + (syms[i].st_shndx == SHN_ABS ? 0 : slide);
    return 0; }
const char *image_where(uint32_t a) {
    static char text[128]; Elf32_Sym *best = 0; a -= slide;
    for (int i = 0; i < nsyms; i++) if (ELF32_ST_TYPE(syms[i].st_info) == STT_FUNC && syms[i].st_value <= a && (!best || syms[i].st_value > best->st_value)) best = &syms[i];
    if (!best || a - best->st_value > 0x20000) return "?";
    snprintf(text, sizeof text, "%s+0x%x", strs + best->st_name, a - best->st_value); return text; }
uint64_t image_missing(uint64_t id) {
    if (image_missing_calls++ < 50) { char b[128]; host_write(2, b, (unsigned)snprintf(b, sizeof b, "[missing] %s\n", names[id])); }
    return 0; }
__asm__(".text\n.global image_missing_entry\nimage_missing_entry:\n mov w0, w17\n b image_missing\n"
        /* uint32_t image_enter(fn, a, b, c, d, stack_top) */
        ".global image_enter\nimage_enter:\n stp x29, x30, [sp, #-32]!\n str x19, [sp, #16]\n mov x29, sp\n mov x19, sp\n mov x9, x0\n"
        " mov w0, w1\n mov w1, w2\n mov w2, w3\n mov w3, w4\n mov w5, w5\n mov sp, x5\n blr x9\n mov sp, x19\n ldr x19, [sp, #16]\n ldp x29, x30, [sp], #32\n ret\n");
extern void image_missing_entry(void);
extern uint32_t image_enter(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
#define FN(x) {#x, (void *)x}
static const struct { const char *name; void *fn; } host[] = {
    FN(host_open), FN(host_close), FN(host_read), FN(host_write), FN(host_seek), FN(host_stat), FN(host_list), FN(host_mkdir), FN(host_remove),
    FN(host_now_ns), FN(host_sleep_us), FN(host_exit), FN(host_present), FN(host_reply), FN(host_audio_put), FN(host_audio_queued),
    FN(host_audio_pause), FN(host_audio_clear), FN(host_audio_ratio), FN(host_pad), FN(host_rumble), FN(host_vr_input), FN(host_vr_scene)};
int image_load(const void *elf, long n) {
    if (!(file = malloc(n))) return -1;
    memcpy(file, elf, n);
    Elf32_Ehdr *eh = (Elf32_Ehdr *)file;
    if (n < (long)sizeof *eh || memcmp(eh->e_ident, ELFMAG, SELFMAG) || eh->e_ident[EI_CLASS] != ELFCLASS32 || eh->e_machine != EM_AARCH64) {
        snprintf(image_error, sizeof image_error, "not a game image"); return -1; }
    uint32_t tail[2]; memcpy(tail, file + n - 8, 8); if (tail[1] != 0x45564F4D || tail[0] > (unsigned long)n / 4) { snprintf(image_error, sizeof image_error, "game image is incomplete"); return -1; }
    Elf32_Shdr *sh = (Elf32_Shdr *)(file + eh->e_shoff);
    for (int i = 0; i < eh->e_shnum; i++) if (sh[i].sh_type == SHT_SYMTAB) {
        syms = (Elf32_Sym *)(file + sh[i].sh_offset); nsyms = sh[i].sh_size / sizeof *syms; strs = file + sh[sh[i].sh_link].sh_offset; }
    Elf32_Phdr *ph = (Elf32_Phdr *)(file + eh->e_phoff); uint32_t size = image_symbol("image_end") - LINKED_AT, base = reserve(STACK_SIZE + size); if (!base) return -1;
    slide = base + STACK_SIZE - LINKED_AT; stack_top = base + STACK_SIZE - PAGE;       /* the last page of the stack is image_scratch() */
    for (int i = 0; i < eh->e_phnum; i++) if (ph[i].p_type == PT_LOAD && ph[i].p_filesz) memcpy(GP(char, ph[i].p_vaddr + slide), file + ph[i].p_offset, ph[i].p_filesz);
    const char *moves = file + n - 8 - tail[0] * 4;
    for (uint32_t i = 0; slide && i < tail[0]; i++) { uint32_t at, v; memcpy(&at, moves + i * 4, 4); memcpy(&v, GP(char, at + slide), 4); v += slide; memcpy(GP(char, at + slide), &v, 4); }
    uint32_t count = *GP(uint32_t, image_symbol("host_import_count")), nm = image_symbol("host_import_names");
    uint64_t *table = GP(uint64_t, image_symbol("host_import_table")); names = calloc(count, sizeof *names);
    for (uint32_t i = 0; i < count; i++) {
        names[i] = GP(char, GP(uint32_t, nm)[i]); table[i] = (uint64_t)(uintptr_t)image_missing_entry;
        for (unsigned k = 0; k < sizeof host / sizeof *host; k++) if (!strcmp(host[k].name, names[i])) table[i] = (uint64_t)(uintptr_t)host[k].fn;
    }
    for (int i = 0; i < eh->e_phnum; i++) if (ph[i].p_type == PT_LOAD && ph[i].p_flags & PF_X) {
        uint32_t lo = (ph[i].p_vaddr + slide) & ~(PAGE - 1), hi = (ph[i].p_vaddr + slide + ph[i].p_memsz + PAGE - 1) & ~(PAGE - 1);
        __builtin___clear_cache(GP(char, lo), GP(char, hi));
        if (mprotect(GP(char, lo), hi - lo, PROT_READ | PROT_EXEC)) { snprintf(image_error, sizeof image_error, "cannot make code executable: %s", strerror(errno)); return -1; } }
    return 0;
}
typedef struct { uint32_t armed, caught, pc, address; uint64_t x[12], sp, d[8]; } Shield;        /* the same as in image/shield.c */
int image_recover(void *u) {
    ucontext_t *c = u; uint32_t at = image_symbol("vr_shield"); if (!at) return 0; Shield *s = GP(Shield, at); uint64_t sp = c->uc_mcontext.sp;
    if (!s->armed || c->uc_mcontext.pc >> 32 || sp > s->sp || s->sp - sp > 0x400000) return 0;        /* only the game's own code, on the stack the shield is on */
    s->armed = 0; s->caught++; s->pc = (uint32_t)c->uc_mcontext.pc; s->address = (uint32_t)c->uc_mcontext.fault_address;
    for (int i = 0; i < 12; i++) c->uc_mcontext.regs[19 + i] = s->x[i];
    c->uc_mcontext.regs[0] = 1; c->uc_mcontext.sp = s->sp; c->uc_mcontext.pc = s->x[11];
    struct _aarch64_ctx *r = (void *)c->uc_mcontext.__reserved; if (r->magic == FPSIMD_MAGIC) { struct fpsimd_context *f = (void *)r; for (int i = 0; i < 8; i++) f->vregs[8 + i] = s->d[i]; }
    return 1; }
/* The PS1 has ordinary memory at address 0, and here and there the game reads through a pointer that is not set yet. There that did nothing; here
 * it would be a crash. So a load or store in the first 64 KB is carried out on a private block instead, and the game goes on with the next instruction. */
static uint8_t low[0x10000 + 32]; char image_note[128];                                    /* image_note: the place, the first time it does that; else empty */
int image_low_access(void *u) {
    ucontext_t *c = u; mcontext_t *m = &c->uc_mcontext; image_note[0] = 0; if (m->fault_address >= 0x10000 || m->pc >> 32 || m->pc < image_base()) return 0;
    uint32_t i = *GP(uint32_t, m->pc), rn = i >> 5 & 31, rt = i & 31, rt2 = 0, n = 1, bytes, sign = 0, wide = 1, load, fp = i >> 26 & 1; if ((i & 0x0A000000) != 0x08000000) return 0;
    uint64_t base = rn == 31 ? m->sp : m->regs[rn], at = base, after = base; int kind = i >> 28 & 3;
    if (kind == 2) { int opc = i >> 30, index = i >> 23 & 3, imm = (int)(i << 10) >> 25; n = 2; rt2 = i >> 10 & 31; load = i >> 22 & 1; bytes = fp ? 4u << opc : opc == 2 ? 8 : 4; if (!fp && opc == 1) sign = 1; if (opc == 3) return 0; after = base + (int64_t)imm * bytes; if (index != 1) at = after; if (index == 0 || index == 2) after = base; }
    else if (kind == 3) { int size = i >> 30, opc = i >> 22 & 3, scale = size; if (fp) { if (opc & 2) { if (size) return 0; scale = 4; } load = opc & 1; } else { if (size == 3 && opc == 2) { m->pc += 4; return 1; } load = opc != 0; sign = opc >= 2; wide = opc != 3; } bytes = 1u << scale;
        if (i >> 24 & 1) at = base + ((uint64_t)(i >> 10 & 4095) << scale);
        else if (!(i >> 21 & 1)) { int imm = (int)(i << 11) >> 23, index = i >> 10 & 3; if (index != 1) at = base + (int64_t)imm; if (index & 1) after = base + (int64_t)imm; }
        else if ((i >> 10 & 3) == 2) { int rm = i >> 16 & 31, option = i >> 13 & 7; uint64_t x = rm == 31 ? 0 : m->regs[rm]; if (option == 2) x = (uint32_t)x; else if (option == 6) x = (uint64_t)(int64_t)(int32_t)x; at = base + (i >> 12 & 1 ? x << scale : x); }
        else return 0; }
    else return 0;
    if (at + bytes * n > 0x10000) return 0;
    struct _aarch64_ctx *r = (void *)m->__reserved; struct fpsimd_context *f = r->magic == FPSIMD_MAGIC ? (void *)r : 0; if (fp && !f) return 0;
    for (uint32_t k = 0; k < n; k++) { uint32_t t = k ? rt2 : rt; uint8_t *p = low + at + k * bytes;
        if (fp) { if (load) { f->vregs[t] = 0; memcpy(&f->vregs[t], p, bytes); } else memcpy(p, &f->vregs[t], bytes); }
        else if (!load) { uint64_t v = t == 31 ? 0 : m->regs[t]; memcpy(p, &v, bytes); }
        else { uint64_t v = 0; memcpy(&v, p, bytes); if (sign) { int s = 64 - 8 * bytes; v = (uint64_t)((int64_t)(v << s) >> s); if (!wide) v = (uint32_t)v; } if (t != 31) m->regs[t] = v; } }
    if (after != base) { if (rn == 31) m->sp = after; else m->regs[rn] = after; }
    static uint32_t seen[256]; static int n_seen; uint32_t pc = (uint32_t)m->pc; int old = 0; for (int k = 0; k < n_seen; k++) if (seen[k] == pc) old = 1;
    if (!old && n_seen < 256) { seen[n_seen++] = pc; snprintf(image_note, sizeof image_note, "[low] %s %s %x", image_where(pc), load ? "reads" : "writes", (unsigned)at); }
    m->pc += 4; return 1; }
char *image_scratch(void) { return GP(char, stack_top); }
uint32_t image_base(void) { return LINKED_AT + slide; }
uint32_t image_call(uint32_t fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return image_enter(fn, a, b, c, d, stack_top); }
