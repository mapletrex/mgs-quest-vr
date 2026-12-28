/* Operating-system services for the game image, forwarded to the app. */
#undef random
#include "../host_api.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#define HEAP_BYTES (192u * 1024 * 1024)
extern char image_heap[];                              /* linker script; mapped lazily */
static unsigned heap_used;
void *sbrk(ptrdiff_t n) {
    if (n < 0 ? (unsigned)-n > heap_used : (unsigned)n > HEAP_BYTES - heap_used) { errno = ENOMEM; return (void *)-1; }
    void *p = image_heap + heap_used; heap_used += n; return p;
}
int open(const char *path, int flags, ...) {
    int fd = host_open(path, (flags & O_ACCMODE) != O_RDONLY, !!(flags & O_CREAT), !!(flags & O_TRUNC));
    if (fd < 0) errno = ENOENT;
    return fd;
}
/* The memory card: the only files the game opens by itself. Flags: 1 read, 2 write, 0x200 (0x40 in the C library this is built with) create, with so
 * many blocks of 8 KB in the upper half. As on the PlayStation, creating a file that exists fails and leaves it alone; the game then writes over it. A
 * card also answers slowly, 128 bytes at a time, and the game waits for that answer. */
void Psyz_AdjustPath(char *dst, const char *src, int max); int Psyz_CardFileComplete(long channel, unsigned bytes, int success);
static int card_file = -1; static long card_slot;
int __wrap_psyz_open(const char *name, int flag) {
    char path[256]; HostStat s; int fd; Psyz_AdjustPath(path, name, sizeof path); if (!path[0]) return -1; host_stat(path, &s);
    if (flag & 0x240 && flag >> 16) { static const char none[1024]; int blocks = flag >> 16 & 15; if (s.mode || (fd = host_open(path, 1, 1, 0)) < 0) return -1; for (int i = 0; i < blocks * 8; i++) if (host_write(fd, none, sizeof none) != sizeof none) { host_close(fd); host_remove(path); return -1; } return fd; }
    if (s.mode != 1 || (fd = host_open(path, flag & 2, 0, 0)) < 0) return -1; if (!strncmp(name, "bu", 2)) { card_file = fd; card_slot = name[2] == '1' ? 16 : 0; } return fd; }
int __wrap_psyz_close(int fd) { if (fd < 0) return -1; if (fd == card_file) card_file = -1; return host_close(fd); }
static int Answer(int fd, unsigned n, int done) { return fd != card_file || !n ? done : Psyz_CardFileComplete(card_slot, n, done == (int)n) ? 0 : -1; }
int __wrap_psyz_write(int fd, char *b, int n) { return Answer(fd, n, host_write(fd, b, n)); }
long __wrap_psyz_read(long fd, void *b, long n) { return Answer((int)fd, n, host_read((int)fd, b, n)); }
/* Both discs are at hand, so asking for one is enough. */
int Psyz_CdShellOpen(int open), Psyz_CdSetDiskPath(const char *path), MgsSafetyConfigure(const char *path); int __real_MgsDiscConfigure(const char *one, const char *two); static const char *discs[2];
int __wrap_MgsDiscConfigure(const char *one, const char *two) { discs[0] = one; discs[1] = two; return __real_MgsDiscConfigure(one, two); }
void VrDiscOpen(void) { if (discs[0] && discs[1]) Psyz_CdShellOpen(1); }
void VrDiscClose(int n) { const char *d = discs[n == 2]; if (d && !MgsSafetyConfigure(d) && !Psyz_CdSetDiskPath(d)) { Psyz_CdShellOpen(0); printf("[vr] disc %d goes in\n", n); } }
/* What is on the card, in alphabetical order. Names take all 20 characters, without an end mark. */
struct CardEntry { char name[20]; int attr, size; struct CardEntry *next; char system[8]; };
static struct { char name[20]; int size; } card_list[64]; static int card_n, card_at;
struct CardEntry *__wrap_my_nextfile(struct CardEntry *e) {
    if (!e || card_at >= card_n) return 0; memcpy(e->name, card_list[card_at].name, 20); e->attr = 0x50; e->size = card_list[card_at].size; e->next = 0; e->system[0] = 0; card_at++; return e; }
struct CardEntry *__wrap_my_firstfile(char *name, struct CardEntry *e) {
    static char all[8192]; char path[300]; Psyz_AdjustPath(path, name, 256); int l = strlen(path), n = path[0] ? host_list(path, all, sizeof all) : 0; if (l && path[l - 1] != '/') path[l++] = '/'; card_n = card_at = 0;
    for (char *p = all; n-- > 0 && card_n < 64; p += strlen(p) + 1) { HostStat s; int k = strlen(p); if (*p == '.' || k > 20) continue; strcpy(path + l, p); host_stat(path, &s); if (s.mode != 1) continue;
        int i = card_n++; while (i > 0 && strncmp(card_list[i - 1].name, p, 20) > 0) { card_list[i] = card_list[i - 1]; i--; } strncpy(card_list[i].name, p, 20); card_list[i].size = s.size; }
    return __wrap_my_nextfile(e); }
int close(int fd) { return host_close(fd); }
ssize_t read(int fd, void *b, size_t n) { return host_read(fd, b, n); }
ssize_t write(int fd, const void *b, size_t n) { return host_write(fd, b, n); }
off_t lseek(int fd, off_t o, int w) { return (off_t)host_seek(fd, (int)o, w); }
int unlink(const char *p) { return host_remove(p); }
int remove(const char *p) { return host_remove(p); }
int mkdir(const char *p, mode_t m) { return host_mkdir(p); }
int ioctl(int fd, int c, ...) { return -1; }
int stat(const char *path, struct stat *out) {
    HostStat s; host_stat(path, &s);
    if (!s.mode) { errno = ENOENT; return -1; }
    memset(out, 0, sizeof *out);
    out->st_mode = s.mode == 2 ? S_IFDIR | 0755 : S_IFREG | 0644; out->st_size = s.size;
    return 0;
}
char *_fullpath(char *out, const char *in, size_t n) { if (strlen(in) >= n) return 0; return strcpy(out, in); }
/* directory listing (saves) */
struct QuestDir { char names[8192]; int left; char *next; struct dirent entry; };
DIR *opendir(const char *path) {
    struct QuestDir *d = malloc(sizeof *d); if (!d) return 0;
    d->left = host_list(path, d->names, sizeof d->names); d->next = d->names;
    if (d->left < 0) { free(d); errno = ENOENT; return 0; }
    return (DIR *)d;
}
struct dirent *readdir(DIR *dir) {
    struct QuestDir *d = (struct QuestDir *)dir; if (!d->left) return 0;
    d->left--; memset(&d->entry, 0, sizeof d->entry); strncpy(d->entry.d_name, d->next, sizeof d->entry.d_name - 1);
    d->next += strlen(d->next) + 1; return &d->entry;
}
int closedir(DIR *d) { free(d); return 0; }
int alphasort(const struct dirent **a, const struct dirent **b) { return strcmp((*a)->d_name, (*b)->d_name); }
int scandir(const char *path, struct dirent ***out, int (*keep)(const struct dirent *), int (*cmp)(const struct dirent **, const struct dirent **)) {
    DIR *d = opendir(path); struct dirent **v = 0, *e; int n = 0; if (!d) return -1;
    while ((e = readdir(d))) {
        if (keep && !keep(e)) continue;
        v = realloc(v, (n + 1) * sizeof *v); v[n] = malloc(sizeof *e); *v[n++] = *e;
    }
    closedir(d);
    if (cmp && n > 1) qsort(v, n, sizeof *v, (int (*)(const void *, const void *))cmp);
    *out = v; return n;
}
void _exit(int code) { host_exit(code); for (;;); }
void abort(void) { fputs("abort() called by game code\n", stderr); fflush(stderr); fflush(stdout); host_exit(134); for (;;); }
int fstat(int fd, struct stat *out) {
    memset(out, 0, sizeof *out); int64_t here = host_seek(fd, 0, SEEK_CUR), end = host_seek(fd, 0, SEEK_END);
    if (here < 0) return -1;
    host_seek(fd, (int)here, SEEK_SET); out->st_mode = S_IFREG | 0644; out->st_size = end; return 0;
}
/* 128-bit shifts normally supplied by libgcc, which has no 32-bit-pointer build here */
typedef int TI __attribute__((mode(TI)));
typedef union { TI all; struct { uint64_t lo, hi; } w; } TIParts;
TI __ashlti3(TI v, int n) { TIParts a = {v}, r; if (!n) return v;
    if (n >= 64) { r.w.lo = 0; r.w.hi = a.w.lo << (n - 64); } else { r.w.lo = a.w.lo << n; r.w.hi = a.w.hi << n | a.w.lo >> (64 - n); } return r.all; }
TI __lshrti3(TI v, int n) { TIParts a = {v}, r; if (!n) return v;
    if (n >= 64) { r.w.hi = 0; r.w.lo = a.w.hi >> (n - 64); } else { r.w.hi = a.w.hi >> n; r.w.lo = a.w.lo >> n | a.w.hi << (64 - n); } return r.all; }
#undef stdin
FILE *const stdin = 0;
char *_user_strerror(int e, int internal, int *p) { return 0; }
