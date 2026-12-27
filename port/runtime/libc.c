/* Small C library that lives inside the 32-bit-pointer game image. */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
extern void host_print(const char *s, unsigned int len);
void *memcpy(void *d, const void *s, size_t n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n) {
    char *a = d; const char *b = s;
    if (a < b) while (n--) *a++ = *b++; else while (n--) a[n] = b[n];
    return d; }
void *memset(void *d, int c, size_t n) { char *a = d; while (n--) *a++ = c; return d; }
int memcmp(const void *x, const void *y, size_t n) { const unsigned char *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a - *b; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)); return r; }
char *strncpy(char *d, const char *s, size_t n) { char *r = d; while (n && (*d = *s)) d++, s++, n--; while (n--) *d++ = 0; return r; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n) { for (; n--; a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) break; } return 0; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
int abs(int x) { return x < 0 ? -x : x; }
static unsigned int rand_state = 1;                 /* same generator as the PS1 BIOS */
void srand(unsigned int s) { rand_state = s; }
int rand(void) { rand_state = rand_state * 0x41C64E6D + 12345; return (rand_state >> 16) & 0x7fff; }
int vsnprintf(char *out, size_t cap, const char *f, va_list ap) {
    size_t n = 0;
#define PUT(ch) do { if (n + 1 < cap) out[n] = (ch); n++; } while (0)
    for (; *f; f++) {
        char buf[16], pad = ' '; const char *s; int width = 0, prec = -1, left = 0, neg = 0, len; unsigned int u, base = 10;
        if (*f != '%') { PUT(*f); continue; }
        for (f++; *f == '-' || *f == '0'; f++) { if (*f == '-') left = 1; else pad = '0'; }
        if (*f == '*') { width = va_arg(ap, int); f++; } else while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
        if (*f == '.') { prec = 0; f++; while (*f >= '0' && *f <= '9') prec = prec * 10 + *f++ - '0'; }
        while (*f == 'l' || *f == 'h') f++;
        switch (*f) {
        case 0: f--; continue;
        case '%': PUT('%'); continue;
        case 'c': buf[0] = va_arg(ap, int); s = buf; len = 1; break;
        case 's': s = va_arg(ap, const char *); if (!s) s = "(null)"; len = 0; while ((prec < 0 || len < prec) && s[len]) len++; break;
        default:
            u = va_arg(ap, unsigned int);
            if (*f == 'd' || *f == 'i') { if ((int)u < 0) { neg = 1; u = -u; } } else if (*f != 'u') base = 16;
            len = 0; do { buf[15 - len++] = (*f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[u % base]; u /= base; } while (u);
            if (neg && pad == '0') { PUT('-'); width--; } else if (neg) buf[15 - len++] = '-';
            s = buf + 16 - len;
        }
        if (!left) for (; width > len; width--) PUT(pad);
        for (int i = 0; i < len; i++) PUT(s[i]);
        if (left) for (; width > len; width--) PUT(' ');
    }
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return n;
}
int sprintf(char *o, const char *f, ...) { va_list ap; va_start(ap, f); int n = vsnprintf(o, 0x7fffffff, f, ap); va_end(ap); return n; }
int printf(const char *f, ...) { char b[512]; va_list ap; va_start(ap, f); int n = vsnprintf(b, sizeof b, f, ap); va_end(ap); host_print(b, n < 511 ? n : 511); return n; }
int cprintf(const char *f, ...) { char b[512]; va_list ap; va_start(ap, f); int n = vsnprintf(b, sizeof b, f, ap); va_end(ap); host_print(b, n < 511 ? n : 511); return n; }
int fprintf(int stream, const char *f, ...) { char b[512]; va_list ap; va_start(ap, f); int n = vsnprintf(b, sizeof b, f, ap); va_end(ap); host_print(b, n < 511 ? n : 511); return n; }
char _bss_orgend[4];
char *_scratchData = (char *)0x1F800000;            /* PS1 on-chip memory, mapped at its real address */
char test_heap[0x10000] __attribute__((aligned(16)));  /* used by selftest only */
