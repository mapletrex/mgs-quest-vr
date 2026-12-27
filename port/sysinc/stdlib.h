#pragma once
#include <stddef.h>
#define RAND_MAX 32767
int rand(void); void srand(unsigned int); int abs(int); int atoi(const char *); void exit(int);
void *malloc(size_t); void free(void *); void qsort();
