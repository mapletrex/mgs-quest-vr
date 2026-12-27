/* Files and time, shared by the Quest app and the emulated test runner. */
#include "../host_api.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
int host_open(const char *p, int w, int c, int t) { return open(p, (w ? O_RDWR : O_RDONLY) | (c ? O_CREAT : 0) | (t ? O_TRUNC : 0) | O_CLOEXEC, 0644); }
int host_close(int fd) { return close(fd); }
int host_read(int fd, void *b, unsigned n) { return (int)read(fd, b, n); }
int64_t host_seek(int fd, int o, int w) { return lseek(fd, o, w); }
int host_stat(const char *p, HostStat *o) {
    struct stat s; memset(o, 0, sizeof *o); if (stat(p, &s)) return -1;
    o->mode = S_ISDIR(s.st_mode) ? 2 : 1; o->size = s.st_size; return 0; }
int host_list(const char *p, char *out, unsigned cap) {
    DIR *d = opendir(p); struct dirent *e; int n = 0; unsigned used = 0; if (!d) return -1;
    while ((e = readdir(d))) { unsigned l = strlen(e->d_name) + 1; if (used + l > cap) break; memcpy(out + used, e->d_name, l); used += l; n++; }
    closedir(d); return n; }
int host_mkdir(const char *p) { return mkdir(p, 0755); }
int host_remove(const char *p) { return remove(p); }
#ifndef HOST_APP                                                        /* the app has its own clock, which stops while paused */
uint64_t host_now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
void host_sleep_us(unsigned us) { struct timespec t = {us / 1000000, us % 1000000 * 1000}; nanosleep(&t, 0); }
#endif
