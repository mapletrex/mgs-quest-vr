/* Loads the game image (32-bit pointers, so it needs addresses below 4 GB) into this 64-bit process. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int image_load(const void *elf, long size);                 /* 0 on success; error text in image_error */
uint32_t image_symbol(const char *name);
/* Runs game code on a stack below 4 GB, because the game keeps 32-bit pointers to local variables. */
uint32_t image_call(uint32_t fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d);
uint32_t image_base(void);
char *image_scratch(void);                                  /* 64 KB of low memory for passing strings */
int image_low_access(void *ucontext); extern char image_note[128];      /* carries out a load or store near address 0, which the PS1 allowed; 1: done, go on */
int image_recover(void *ucontext);                         /* in a signal handler: 1 if the game can carry on after this crash */
const char *image_where(uint32_t address);                  /* nearest function name, for crash reports */
extern char image_error[256];
extern int image_missing_calls;
#define GP(T, a) ((T *)(uintptr_t)(uint32_t)(a))
#define LOW(p) ((uint32_t)(uintptr_t)(p))
#ifdef __cplusplus
}
#endif
