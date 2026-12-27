/* Force-included before every source compiled into the game image. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#undef getchar
#define __int8 char
#define __int16 short
#define __int32 int
#define __int64 long long
#define random game_random            /* the game has its own */
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _fseeki64(f, o, w) fseek(f, (long)(o), w)     /* discs are under 2 GB */
#define _ftelli64(f) ((long long)ftell(f))
static inline int fopen_s(FILE **f, const char *n, const char *m) { *f = fopen(n, m); return *f ? 0 : 1; }
/* Windows file-status names used by mgs_mods.c */
#include <sys/stat.h>
#define _stat64 stat
#define _fstat64 fstat
#define _fileno fileno
#define _S_IFMT S_IFMT
#define _S_IFDIR S_IFDIR
#define _S_IFREG S_IFREG
char *_fullpath(char *out, const char *in, size_t n);
