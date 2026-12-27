#pragma once
#include <stddef.h>
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#ifndef EOF
#define EOF (-1)
#endif
int printf(); int sprintf(char *, const char *, ...);
