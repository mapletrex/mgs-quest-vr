#include "game_image.h"
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#define PAGE 0x10000u
static char *file; static Elf32_Sym *syms; static int nsyms; static const char *strs;
static const char **names; int game_missing_calls;

static int map_at(uint32_t addr, uint32_t size) {
    void *want = (void *)(uintptr_t)addr;
    void *p = mmap(want, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == want) return 0;
    if (p != MAP_FAILED) munmap(p, size);
    fprintf(stderr, "cannot map 0x%x\n", addr);
    return -1;
}
uint32_t game_symbol(const char *name) {
    for (int i = 0; i < nsyms; i++)
        if (syms[i].st_shndx != SHN_UNDEF && ELF32_ST_BIND(syms[i].st_info) == STB_GLOBAL && !strcmp(strs + syms[i].st_name, name)) return syms[i].st_value;
    return 0;
}
uint64_t game_unimplemented(uint64_t id) {           /* reached from the stub below */
    game_missing_calls++;
    fprintf(stderr, "[missing] %s\n", names[id]);
    return 0;
}
/* The import stubs put their number in w17 before jumping here. */
__asm__(".text\n.global game_missing_entry\ngame_missing_entry:\n mov w0, w17\n b game_unimplemented\n");
extern void game_missing_entry(void);

int game_load(const char *path, const HostBinding *bind) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); return -1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    file = malloc(n); if (!file || fread(file, 1, n, f) != (size_t)n) { fclose(f); return -1; }
    fclose(f);
    Elf32_Ehdr *eh = (Elf32_Ehdr *)file;
    if (n < (long)sizeof *eh || memcmp(eh->e_ident, ELFMAG, SELFMAG) || eh->e_ident[EI_CLASS] != ELFCLASS32 || eh->e_machine != EM_AARCH64) return -1;
    Elf32_Phdr *ph = (Elf32_Phdr *)(file + eh->e_phoff);
    if (map_at(0x1F800000, PAGE)) return -1;          /* PS1 scratchpad (1 KB) */
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD) continue;
        uint32_t lo = ph[i].p_vaddr & ~(PAGE - 1), hi = (ph[i].p_vaddr + ph[i].p_memsz + PAGE - 1) & ~(PAGE - 1);
        if (map_at(lo, hi - lo)) return -1;
        memcpy(GP(char, ph[i].p_vaddr), file + ph[i].p_offset, ph[i].p_filesz);
        if (ph[i].p_flags & PF_X) {
            __builtin___clear_cache(GP(char, lo), GP(char, hi));
            if (mprotect(GP(char, lo), hi - lo, PROT_READ | PROT_EXEC)) { perror("mprotect"); return -1; }
        }
    }
    Elf32_Shdr *sh = (Elf32_Shdr *)(file + eh->e_shoff);
    for (int i = 0; i < eh->e_shnum; i++) if (sh[i].sh_type == SHT_SYMTAB) {
        syms = (Elf32_Sym *)(file + sh[i].sh_offset); nsyms = sh[i].sh_size / sizeof *syms; strs = file + sh[sh[i].sh_link].sh_offset; }
    uint32_t count = *GP(uint32_t, game_symbol("host_import_count")), nm = game_symbol("host_import_names");
    uint64_t *table = GP(uint64_t, game_symbol("host_import_table"));
    names = calloc(count, sizeof *names);
    for (uint32_t i = 0; i < count; i++) {
        names[i] = GP(char, GP(uint32_t, nm)[i]);
        table[i] = (uint64_t)(uintptr_t)game_missing_entry;
        for (const HostBinding *b = bind; b->name; b++) if (!strcmp(b->name, names[i])) table[i] = (uint64_t)(uintptr_t)b->fn;
    }
    return 0;
}
uint32_t game_call(uint32_t fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return ((uint32_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))(uintptr_t)fn)(a, b, c, d);
}
