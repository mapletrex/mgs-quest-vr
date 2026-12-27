/* Runs pieces of the real game code outside the PS1 and checks the results. */
#include "game_image.h"
#include <stdio.h>
#include <string.h>
#include "hash_tests.h"
static uint64_t host_print(uint64_t s, uint64_t n, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    fwrite(GP(char, s), 1, (uint32_t)n, stdout); return 0; }
static const HostBinding BIND[] = {{"host_print", host_print}, {0, 0}};
static int fails;
#define EXPECT(c, ...) do { if (!(c)) { fails++; printf("FAIL " __VA_ARGS__); puts(""); } } while (0)
#define CALL(name, a, b, c, d) game_call(game_symbol(name), a, b, c, d)
int main(int argc, char **argv) {
    if (argc < 2 || game_load(argv[1], BIND)) { puts("load failed"); return 1; }
    uint32_t spad = 0x1F800000; int n = sizeof HASHES / sizeof *HASHES, ok = 0;
    for (int i = 0; i < n; i++) {
        strcpy(GP(char, spad), HASHES[i].text);
        uint32_t got = CALL("GV_StrCode", spad, 0, 0, 0);
        if (got == HASHES[i].want) ok++; else printf("  hash %d: got %04x want %04x\n", i, got, HASHES[i].want);
    }
    printf("name hashing: %d of %d match the original game\n", ok, n); fails += n - ok;

    /* the game's own memory manager */
    CALL("GV_InitMemorySystemAll", 0, 0, 0, 0);
    uint32_t heap = game_symbol("test_heap"), size = 0x10000;
    CALL("GV_InitMemorySystem", 2, 0, heap, size);
    uint32_t p[32]; int bad = 0;
    for (int i = 0; i < 32; i++) {
        p[i] = CALL("GV_AllocMemory", 2, 100 + i * 20, 0, 0);
        if (p[i] < heap || p[i] + 100 + i * 20 > heap + size || p[i] % 4) bad++; else memset(GP(char, p[i]), i, 100 + i * 20);
    }
    for (int i = 0; i < 32 && !bad; i++) for (int k = 0; k < 100 + i * 20; k++) if (*GP(unsigned char, p[i] + k) != i) { bad++; break; }
    EXPECT(!bad, "memory manager: %d bad blocks", bad);
    for (int i = 0; i < 32; i++) CALL("GV_FreeMemory", 2, p[i], 0, 0);
    uint32_t big = CALL("GV_AllocMemory", 2, size - 64, 0, 0);
    EXPECT(big, "memory not reusable after free");
    if (!bad && big) puts("memory manager: allocate, fill, free and reuse all work");
    EXPECT(!game_missing_calls, "%d calls to missing functions", game_missing_calls);
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
