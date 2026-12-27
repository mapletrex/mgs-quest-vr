/* Included before every game source file. Game code is built ILP32: arm64 instructions
 * with 32-bit pointers and longs, so PS1 struct and data layouts stay valid. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
_Static_assert(sizeof(void *) == 4 && sizeof(long) == 4, "game code must be built with -mabi=ilp32");
#ifndef static_assert
#define static_assert _Static_assert
#endif
#define _LIBGPU_H_              /* stops kojo/define.h redefining RECT */
#define RECT RECT16             /* PsyCross's name for the PS1 RECT */
/* PS1 thread register slots, used by the game's task scheduler */
#define R_SP 29
#define R_SR 35
/* software GTE (PS1 3D math unit) */
typedef unsigned int gte_u32; typedef int gte_s32; typedef unsigned short gte_u16;
typedef short gte_s16; typedef unsigned char gte_u8; typedef signed char gte_s8;
extern void MTC2(unsigned int value, int reg); extern unsigned int MFC2(int reg);
extern void CTC2(unsigned int value, int reg); extern unsigned int CFC2(int reg); extern int doCOP2(int op);
