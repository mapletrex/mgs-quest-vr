/* Sends Re:Integral's presentation protocol to the app directly instead of over a socket.
 * Message layout and negotiation follow renderers/godot/native/transport.c (MIT, see THIRD_PARTY.md). */
#include "transport.h"
#include "../host_api.h"
#include <SDL3/SDL.h>
#define LIMIT (16u * 1024 * 1024)
static unsigned char *commands; static uint32_t used; static unsigned buttons, caps, minor_version; static bool connected;
static unsigned char session[16]; static Uint64 spent;
static struct { uint32_t op, bytes; void (*done)(const void *); } pending[16]; static unsigned pending_count;
static void Fail(const char *m) { fprintf(stderr, "presentation: %s\n", m); abort(); }
static void Send(void) { if (used) host_present(commands, used); used = 0; }
static void Reply(uint32_t op, void *result, uint32_t bytes) {
    buttons = host_reply(op, result, bytes);
    if (buttons & 0x10000u) { SDL_Event e = {0}; e.type = SDL_EVENT_KEY_DOWN; e.key.scancode = SDL_SCANCODE_F2; e.key.down = true; SDL_PushEvent(&e); }
}
void MgsGodotQueue(uint32_t op, const void *h, uint32_t hn, const void *d, uint32_t dn) {
    if (!commands) Fail("command before connection");
    if (hn > LIMIT - 8 || dn > LIMIT - 8 - hn) Fail("oversized command");
    uint32_t prefix[] = {hn + dn, op};
    if (used > LIMIT - (8 + hn + dn)) Send();
    memcpy(commands + used, prefix, 8); used += 8;
    if (hn) memcpy(commands + used, h, hn);
    used += hn;
    if (dn) memcpy(commands + used, d, dn);
    used += dn;
}
void MgsGodotExchange(uint32_t op, const void *h, uint32_t hn, void *result, uint32_t bytes) {
    Uint64 start = SDL_GetTicksNS();
    MgsGodotQueue(op, h, hn, 0, 0); Send();
    for (unsigned i = 0; i < pending_count; i++) { uint32_t r[16]; Reply(pending[i].op, r, pending[i].bytes); pending[i].done(r); }
    pending_count = 0; Reply(op, result, bytes); spent += SDL_GetTicksNS() - start;
}
void MgsGodotRequest(uint32_t op, const void *h, uint32_t hn, uint32_t bytes, void (*done)(const void *)) {
    if (bytes > 64 || !done || pending_count == 16) Fail("too many deferred replies");
    MgsGodotQueue(op, h, hn, 0, 0); pending[pending_count].op = op; pending[pending_count].bytes = bytes; pending[pending_count++].done = done;
}
bool MgsGodotConnect(void) {
    if (connected) return true;
    if (!(commands = malloc(LIMIT))) Fail("cannot allocate command buffer");
    const uint32_t need = 29u | 536870882u;                    /* full 3D scene, not the flat picture */
    uint32_t hello[10] = {0x3152474d, 15, 35, 20, UINT32_MAX, need, 1, 2, 3, 4}, got[7];
    MgsGodotExchange(MGS_GODOT_HELLO, hello, sizeof hello, got, sizeof got);
    if (got[0] != 15 || got[1] < 30 || got[1] > 35 || (got[2] & need) != need) Fail("app and game versions do not match");
    memcpy(session, got + 3, 16); caps = got[2]; minor_version = got[1]; connected = true;
    return true;
}
void MgsGodotClose(void) { free(commands); commands = 0; used = pending_count = 0; connected = false; caps = buttons = 0; }
unsigned MgsGodotSelectedMinor(void) { return minor_version; }
bool MgsGodotHasCapability(unsigned c) { return (caps & c) == c; }
void MgsGodotCopySessionId(unsigned char d[16]) { memcpy(d, session, 16); }
double MgsGodotTakeExchangeTimeUs(void) { double t = spent / 1000.0; spent = 0; return t; }
bool MgsGodotInputCaptured(void) { return MgsGodotHasCapability(67108864u) && (buttons & 0x40000000u); }
unsigned MgsGodotButtons(void) { return buttons & 0xffffu; }
bool MgsGodotQuitRequested(void) { return (buttons & 0x80000000u) != 0; }
