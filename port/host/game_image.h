/* Loads the game image (32-bit pointers, linked at a fixed low address) into this 64-bit process. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef uint64_t (*HostFn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef struct { const char *name; HostFn fn; } HostBinding;
int game_load(const char *path, const HostBinding *bindings);   /* 0 on success */
uint32_t game_symbol(const char *name);                         /* 0 if missing */
uint32_t game_call(uint32_t fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d);
extern int game_missing_calls;
#define GP(T, addr) ((T *)(uintptr_t)(uint32_t)(addr))          /* game address -> host pointer */
#ifdef __cplusplus
}
#endif
