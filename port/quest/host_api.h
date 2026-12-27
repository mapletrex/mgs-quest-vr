/* Calls the 32-bit-pointer game image makes into the 64-bit app. Pointers are low addresses. */
#ifndef HOST_API_H
#define HOST_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t mode, reserved; uint64_t size; } HostStat;      /* mode: 0 missing, 1 file, 2 directory */
typedef struct { uint32_t connected, buttons; int16_t axis[6]; } HostPad;  /* SDL gamepad button numbers and axis order */
int host_open(const char *path, int write, int create, int truncate);
int host_close(int fd);
int host_read(int fd, void *data, unsigned size);
int host_write(int fd, const void *data, unsigned size);
int64_t host_seek(int fd, int offset, int whence);
int host_stat(const char *path, HostStat *out);
int host_list(const char *path, char *names, unsigned capacity);          /* NUL-separated, returns count or -1 */
int host_mkdir(const char *path);
int host_remove(const char *path);
uint64_t host_now_ns(void);
void host_sleep_us(unsigned us);
void host_exit(int code);
/* Presentation: a batch of framed commands, then replies in command order. */
void host_present(const void *commands, unsigned size);
unsigned host_reply(unsigned operation, void *result, unsigned size);     /* returns the button word */
void host_audio_put(const void *samples, unsigned bytes);                 /* 44.1 kHz stereo s16 */
int host_audio_queued(void);
void host_audio_pause(int paused);
void host_audio_clear(void);
void host_audio_ratio(unsigned r);                                        /* playback speed, 65536 = normal */
void host_pad(unsigned port, HostPad *out);
void host_rumble(unsigned port, unsigned low, unsigned high);
#ifdef __cplusplus
}
#endif
#endif
