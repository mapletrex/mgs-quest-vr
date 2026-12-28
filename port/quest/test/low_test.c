/* Checks the stand-in for the PS1's memory at address 0 (image_low_access) with every kind of load and store the compiler uses.
 * Build for arm64: gcc -static -no-pie -Wl,-Ttext-segment=0x30000000 low_test.c ../host/image.c */
#include "../host/image.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int host_open(){return 0;} int host_close(){return 0;} int host_read(){return 0;} int host_write(){return 0;} long host_seek(){return 0;} int host_stat(){return 0;} int host_list(){return 0;} int host_mkdir(){return 0;} int host_remove(){return 0;} long host_now_ns(){return 0;} void host_sleep_us(){} void host_exit(){} void host_present(){} int host_reply(){return 0;} void host_audio_put(){} int host_audio_queued(){return 0;} void host_audio_pause(){} void host_audio_clear(){} void host_audio_ratio(){} void host_pad(){} void host_rumble(){} void host_vr_input(){} void host_vr_scene(){}
static int hits, bad;
static void H(int s, siginfo_t *i, void *u) { if (image_low_access(u)) { hits++; if (image_note[0]) image_note[0] = 0; return; } printf("not handled: %p\n", i->si_addr); exit(1); }
#define IS(a, b) do { if ((unsigned long long)(a) != (unsigned long long)(b)) { bad++; printf("line %d: %llx, should be %llx\n", __LINE__, (unsigned long long)(a), (unsigned long long)(b)); } } while (0)
int main(void) {
    struct sigaction sa = {.sa_sigaction = H, .sa_flags = SA_SIGINFO}; sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); unsigned long b, x, y; unsigned w, v; float f, g; double d; unsigned char q[16], z[16]; for (int i = 0; i < 16; i++) q[i] = i * 17;
    b = 0x100; __asm__("str %1, [%0]" :: "r"(b), "r"(0x8877665544332211ul)); __asm__("ldr %0, [%1]" : "=r"(x) : "r"(b)); IS(x, 0x8877665544332211ul);
    __asm__("ldr %w0, [%1, #4]" : "=r"(w) : "r"(b)); IS(w, 0x88776655); __asm__("ldrb %w0, [%1, #7]" : "=r"(w) : "r"(b)); IS(w, 0x88); __asm__("ldrsb %w0, [%1, #7]" : "=r"(w) : "r"(b)); IS(w, 0xffffff88); __asm__("ldrsb %0, [%1, #7]" : "=r"(x) : "r"(b)); IS(x, 0xffffffffffffff88ul);
    __asm__("ldrh %w0, [%1, #6]" : "=r"(w) : "r"(b)); IS(w, 0x8877); __asm__("ldrsh %w0, [%1, #6]" : "=r"(w) : "r"(b)); IS(w, 0xffff8877); __asm__("ldrsw %0, [%1, #4]" : "=r"(x) : "r"(b)); IS(x, 0xffffffff88776655ul);
    y = b; __asm__("ldr %w0, [%1], #4" : "=r"(w), "+r"(y)); IS(w, 0x44332211); IS(y, 0x104); __asm__("ldrb %w0, [%1, #-3]!" : "=r"(w), "+r"(y)); IS(w, 0x22); IS(y, 0x101); __asm__("ldur %w0, [%1, #-1]" : "=r"(w) : "r"(y)); IS(w, 0x44332211);
    __asm__("ldr %w0, [%1, %2, lsl #2]" : "=r"(w) : "r"(b), "r"(1ul)); IS(w, 0x88776655); __asm__("ldrh %w0, [%1, %w2, sxtw #1]" : "=r"(w) : "r"(b + 8), "r"(-1)); IS(w, 0x8877); __asm__("ldrb %w0, [%1, %w2, uxtw]" : "=r"(w) : "r"(b), "r"(2)); IS(w, 0x33);
    y = 0x200; __asm__("stp %w1, %w2, [%0, #-8]!" : "+r"(y) : "r"(0x11111111), "r"(0x99999999)); IS(y, 0x1f8); __asm__("ldp %w0, %w1, [%2]" : "=&r"(w), "=&r"(v) : "r"(y)); IS(w, 0x11111111); IS(v, 0x99999999); __asm__("ldpsw %0, %1, [%2]" : "=&r"(x), "=&r"(b) : "r"(y)); IS(x, 0x11111111); IS(b, 0xffffffff99999999ul);
    __asm__("stp %1, %2, [%0], #16" : "+r"(y) : "r"(1ul), "r"(2ul)); IS(y, 0x208); __asm__("ldp %0, %1, [%2, #-16]" : "=&r"(x), "=&r"(b) : "r"(y)); IS(x, 1); IS(b, 2);
    y = 0x300; __asm__("ldr q1, [%1]\n str q1, [%0, #16]\n ldr q2, [%0, #16]\n str q2, [%2]" :: "r"(y), "r"(q), "r"(z) : "v1", "v2", "memory"); IS(memcmp(q, z, 16), 0);
    __asm__("str %s1, [%0, #4]\n str %d2, [%0, #40]" :: "r"(y), "w"(1.5f), "w"(2.25)); __asm__("ldr %s0, [%1, #4]" : "=w"(f) : "r"(y)); IS(f * 4, 6); __asm__("ldr %d0, [%1, #40]" : "=w"(d) : "r"(y)); IS(d * 4, 9); __asm__("stp %s1, %s2, [%0]\n ldp %s3, %s4, [%0]" :: "r"(y), "w"(3.f), "w"(5.f), "w"(0.f), "w"(0.f)); __asm__("ldp %s0, %s1, [%2]" : "=&w"(f), "=&w"(g) : "r"(y)); IS(f, 3); IS(g, 5);
    __asm__("str wzr, [%0]\n ldr wzr, [%0]\n ldr %w1, [%0]" :: "r"(y), "r"(0)); __asm__("ldr %w0, [%1]" : "=r"(w) : "r"(y)); IS(w, 0); __asm__("prfm pldl1keep, [%0]" :: "r"(y));
    printf("%d accesses carried out, %d wrong\n", hits, bad); return bad != 0; }
