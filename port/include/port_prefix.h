/* Included before every game source file when building for 64-bit ARM. */
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/types.h>
#ifndef static_assert
#define static_assert _Static_assert
#endif
#define _LIBGPU_H_               /* stops kojo/define.h redefining RECT */
#define RECT RECT16              /* PsyCross's name for the PS1 RECT */
#define printf mts_printf        /* the game ships its own versions */
#define fprintf mts_fprintf
#define O_NOWAIT O_NONBLOCK
