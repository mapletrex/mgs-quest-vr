#include "image.h"
#include "../host_api.h"
#include "../vr_shared.h"
#include <elf.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#define PAGE 0x10000u
#define STACK_BASE 0x1F000000u
#define STACK_SIZE 0x00800000u
char image_error[256]; int image_missing_calls;
static char *file; static Elf32_Sym *syms; static int nsyms; static const char *strs; static const char **names;
static uint32_t stack_top;
static int map_at(uint32_t at, uint32_t size) {
    void *want = (void *)(uintptr_t)at, *p = mmap(want, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == want) return 0;
    snprintf(image_error, sizeof image_error, "cannot map 0x%x+0x%x: %s", at, size, p == MAP_FAILED ? strerror(errno) : "address in use");
    if (p != MAP_FAILED) munmap(p, size);
    return -1;
}
uint32_t image_symbol(const char *n) {
    for (int i = 0; i < nsyms; i++) if (syms[i].st_shndx && ELF32_ST_BIND(syms[i].st_info) == STB_GLOBAL && !strcmp(strs + syms[i].st_name, n)) return syms[i].st_value;
    return 0; }
const char *image_where(uint32_t a) {
    static char text[128]; Elf32_Sym *best = 0;
    for (int i = 0; i < nsyms; i++) if (ELF32_ST_TYPE(syms[i].st_info) == STT_FUNC && syms[i].st_value <= a && (!best || syms[i].st_value > best->st_value)) best = &syms[i];
    if (!best || a - best->st_value > 0x20000) return "?";
    snprintf(text, sizeof text, "%s+0x%x", strs + best->st_name, a - best->st_value); return text; }
uint64_t image_missing(uint64_t id) {
    if (image_missing_calls++ < 50) fprintf(stderr, "[missing] %s\n", names[id]);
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
    FN(host_audio_pause), FN(host_audio_clear), FN(host_pad), FN(host_rumble), FN(host_vr_input), FN(host_vr_scene)};
int image_load(const void *elf, long n) {
    if (!(file = malloc(n))) return -1;
    memcpy(file, elf, n);
    Elf32_Ehdr *eh = (Elf32_Ehdr *)file;
    if (n < (long)sizeof *eh || memcmp(eh->e_ident, ELFMAG, SELFMAG) || eh->e_ident[EI_CLASS] != ELFCLASS32 || eh->e_machine != EM_AARCH64) {
        snprintf(image_error, sizeof image_error, "not a game image"); return -1; }
    if (map_at(STACK_BASE, STACK_SIZE)) return -1;
    stack_top = STACK_BASE + STACK_SIZE - PAGE;       /* the last page is image_scratch() */
    Elf32_Phdr *ph = (Elf32_Phdr *)(file + eh->e_phoff); uint32_t mapped = 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD || !ph[i].p_memsz) continue;
        uint32_t lo = ph[i].p_vaddr & ~(PAGE - 1), hi = (ph[i].p_vaddr + ph[i].p_memsz + PAGE - 1) & ~(PAGE - 1);
        if (lo < mapped) lo = mapped;
        if (hi > lo && map_at(lo, hi - lo)) return -1;
        if (hi > mapped) mapped = hi;
        memcpy(GP(char, ph[i].p_vaddr), file + ph[i].p_offset, ph[i].p_filesz);
    }
    Elf32_Shdr *sh = (Elf32_Shdr *)(file + eh->e_shoff);
    for (int i = 0; i < eh->e_shnum; i++) if (sh[i].sh_type == SHT_SYMTAB) {
        syms = (Elf32_Sym *)(file + sh[i].sh_offset); nsyms = sh[i].sh_size / sizeof *syms; strs = file + sh[sh[i].sh_link].sh_offset; }
    uint32_t count = *GP(uint32_t, image_symbol("host_import_count")), nm = image_symbol("host_import_names");
    uint64_t *table = GP(uint64_t, image_symbol("host_import_table")); names = calloc(count, sizeof *names);
    for (uint32_t i = 0; i < count; i++) {
        names[i] = GP(char, GP(uint32_t, nm)[i]); table[i] = (uint64_t)(uintptr_t)image_missing_entry;
        for (unsigned k = 0; k < sizeof host / sizeof *host; k++) if (!strcmp(host[k].name, names[i])) table[i] = (uint64_t)(uintptr_t)host[k].fn;
    }
    for (int i = 0; i < eh->e_phnum; i++) if (ph[i].p_type == PT_LOAD && ph[i].p_flags & PF_X) {
        uint32_t lo = ph[i].p_vaddr & ~(PAGE - 1), hi = (ph[i].p_vaddr + ph[i].p_memsz + PAGE - 1) & ~(PAGE - 1);
        __builtin___clear_cache(GP(char, lo), GP(char, hi));
        if (mprotect(GP(char, lo), hi - lo, PROT_READ | PROT_EXEC)) { snprintf(image_error, sizeof image_error, "cannot make code executable: %s", strerror(errno)); return -1; } }
    return 0;
}
char *image_scratch(void) { return GP(char, stack_top); }
uint32_t image_call(uint32_t fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return image_enter(fn, a, b, c, d, stack_top); }
