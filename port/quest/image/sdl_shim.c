/* The part of SDL 3 that PsyZ and Re:Integral use, on top of the app. One controller, no window, no GPU. */
#undef random
#include <SDL3/SDL.h>
#include "../host_api.h"
static char error_text[128] = "";
const char *SDL_GetError(void) { return error_text; }
bool SDL_Init(SDL_InitFlags f) { return true; }
bool SDL_InitSubSystem(SDL_InitFlags f) { return true; }
SDL_InitFlags SDL_WasInit(SDL_InitFlags f) { return f; }
void SDL_Quit(void) {}
void SDL_free(void *p) { free(p); }
size_t SDL_strlen(const char *s) { return strlen(s); }
int SDL_strcmp(const char *a, const char *b) { return strcmp(a, b); }
size_t SDL_strlcpy(char *d, const char *s, size_t n) { size_t l = strlen(s); if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; } return l; }
const char *SDL_getenv(const char *n) { return getenv(n); }
Uint32 SDL_crc32(Uint32 crc, const void *data, size_t n) {
    const Uint8 *p = data; crc = ~crc;
    while (n--) { crc ^= *p++; for (int i = 0; i < 8; i++) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0); }
    return ~crc; }
bool SDL_SetHintWithPriority(const char *n, const char *v, SDL_HintPriority p) { return true; }
/* time */
Uint64 SDL_GetTicksNS(void) { return host_now_ns(); }
Uint64 SDL_GetPerformanceCounter(void) { return host_now_ns(); }
Uint64 SDL_GetPerformanceFrequency(void) { return 1000000000u; }
void SDL_DelayNS(Uint64 ns) { host_sleep_us((unsigned)((ns + 999) / 1000)); }
void SDL_Delay(Uint32 ms) { host_sleep_us(ms * 1000); }
/* threads: the game runs on one thread (PSYZ_POLL_IRQ_ONLY) */
SDL_ThreadID SDL_GetCurrentThreadID(void) { return 1; }
bool SDL_SetCurrentThreadPriority(SDL_ThreadPriority p) { return true; }
SDL_Thread *SDL_CreateThreadRuntime(SDL_ThreadFunction f, const char *n, void *d, SDL_FunctionPointer b, SDL_FunctionPointer e) {
    fprintf(stderr, "unexpected thread: %s\n", n); return 0; }
void SDL_DetachThread(SDL_Thread *t) {}
SDL_Mutex *SDL_CreateMutex(void) { return (SDL_Mutex *)malloc(4); }
void SDL_LockMutex(SDL_Mutex *m) {}
void SDL_UnlockMutex(SDL_Mutex *m) {}
void SDL_DestroyMutex(SDL_Mutex *m) { free(m); }
SDL_Semaphore *SDL_CreateSemaphore(Uint32 n) { Uint32 *s = malloc(4); *s = n; return (SDL_Semaphore *)s; }
Uint32 SDL_GetSemaphoreValue(SDL_Semaphore *s) { return *(Uint32 *)s; }
void SDL_SignalSemaphore(SDL_Semaphore *s) { ++*(Uint32 *)s; }
void SDL_WaitSemaphore(SDL_Semaphore *s) { Uint32 *n = (Uint32 *)s; if (!*n) { fputs("deadlock: semaphore wait on one thread\n", stderr); abort(); } --*n; }
bool SDL_WaitSemaphoreTimeout(SDL_Semaphore *s, Sint32 ms) { Uint32 *n = (Uint32 *)s; if (!*n) { host_sleep_us(ms * 1000); return false; } --*n; return true; }
int SDL_GetAtomicInt(SDL_AtomicInt *a) { return a->value; }
int SDL_SetAtomicInt(SDL_AtomicInt *a, int v) { int o = a->value; a->value = v; return o; }
int SDL_AddAtomicInt(SDL_AtomicInt *a, int v) { int o = a->value; a->value += v; return o; }
/* log */
void SDL_SetLogPriority(int c, SDL_LogPriority p) {}
void SDL_LogMessage(int c, SDL_LogPriority p, const char *f, ...) {
    if (p < SDL_LOG_PRIORITY_INFO) return;
    va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
/* window: the app owns the display */
static int window_token;
SDL_Window *SDL_CreateWindow(const char *t, int w, int h, SDL_WindowFlags f) { return (SDL_Window *)&window_token; }
void SDL_DestroyWindow(SDL_Window *w) {}
bool SDL_SetWindowTitle(SDL_Window *w, const char *t) { return true; }
bool SDL_SetWindowSize(SDL_Window *w, int x, int y) { return true; }
bool SDL_SetWindowFullscreen(SDL_Window *w, bool f) { return true; }
bool SDL_SetWindowFullscreenMode(SDL_Window *w, const SDL_DisplayMode *m) { return true; }
bool SDL_SyncWindow(SDL_Window *w) { return true; }
float SDL_GetWindowPixelDensity(SDL_Window *w) { return 1; }
bool SDL_GetWindowSizeInPixels(SDL_Window *w, int *x, int *y) { if (x) *x = 1280; if (y) *y = 960; return true; }
SDL_DisplayID SDL_GetPrimaryDisplay(void) { return 1; }
SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window *w) { return 1; }
static SDL_DisplayMode mode = {.displayID = 1, .format = SDL_PIXELFORMAT_RGBA32, .w = 1280, .h = 960, .pixel_density = 1, .refresh_rate = 60};
const SDL_DisplayMode *SDL_GetDesktopDisplayMode(SDL_DisplayID d) { return &mode; }
const SDL_DisplayMode *SDL_GetCurrentDisplayMode(SDL_DisplayID d) { return &mode; }
bool SDL_GetClosestFullscreenDisplayMode(SDL_DisplayID d, int w, int h, float r, bool hd, SDL_DisplayMode *m) { *m = mode; return true; }
/* events and controls */
static SDL_Event queue[16]; static unsigned head, tail; static bool keys[SDL_SCANCODE_COUNT];
static struct { SDL_EventFilter f; void *d; } watch[4];
bool SDL_AddEventWatch(SDL_EventFilter f, void *d) { for (int i = 0; i < 4; i++) if (!watch[i].f) { watch[i].f = f; watch[i].d = d; return true; } return false; }
void SDL_RemoveEventWatch(SDL_EventFilter f, void *d) { for (int i = 0; i < 4; i++) if (watch[i].f == f && watch[i].d == d) watch[i].f = 0; }
bool SDL_PushEvent(SDL_Event *e) {
    if (head - tail == 16) return false;
    for (int i = 0; i < 4; i++) if (watch[i].f) watch[i].f(watch[i].d, e);
    queue[head++ & 15] = *e; return true; }
static HostPad pad;
bool SDL_PollEvent(SDL_Event *e) { host_pad(0, &pad); if (head == tail) return false; *e = queue[tail++ & 15]; return true; }
const bool *SDL_GetKeyboardState(int *n) { if (n) *n = SDL_SCANCODE_COUNT; return keys; }
bool SDL_HasKeyboard(void) { return false; }
static int pad_token;
SDL_JoystickID *SDL_GetGamepads(int *n) { SDL_JoystickID *v = calloc(2, sizeof *v); host_pad(0, &pad); if (n) *n = pad.connected ? 1 : 0; if (pad.connected) v[0] = 1; return v; }
bool SDL_IsGamepad(SDL_JoystickID id) { return id == 1; }
SDL_Gamepad *SDL_OpenGamepad(SDL_JoystickID id) { return id == 1 ? (SDL_Gamepad *)&pad_token : 0; }
SDL_Gamepad *SDL_GetGamepadFromID(SDL_JoystickID id) { return SDL_OpenGamepad(id); }
void SDL_CloseGamepad(SDL_Gamepad *g) {}
const char *SDL_GetGamepadName(SDL_Gamepad *g) { return "Quest Touch"; }
bool SDL_GetGamepadButton(SDL_Gamepad *g, SDL_GamepadButton b) { return b >= 0 && b < 32 && (pad.buttons >> b & 1); }
Sint16 SDL_GetGamepadAxis(SDL_Gamepad *g, SDL_GamepadAxis a) { return a >= 0 && a < 6 ? pad.axis[a] : 0; }
SDL_PropertiesID SDL_GetGamepadProperties(SDL_Gamepad *g) { return 1; }
bool SDL_GetBooleanProperty(SDL_PropertiesID p, const char *n, bool d) { return !strcmp(n, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN) ? true : d; }
bool SDL_RumbleGamepad(SDL_Gamepad *g, Uint16 lo, Uint16 hi, Uint32 ms) { host_rumble(0, lo, hi); return true; }
SDL_JoystickID SDL_AttachVirtualJoystick(const SDL_VirtualJoystickDesc *d) { return 0; }   /* test probes only */
bool SDL_DetachVirtualJoystick(SDL_JoystickID i) { return false; }
SDL_Joystick *SDL_OpenJoystick(SDL_JoystickID i) { return 0; }
void SDL_CloseJoystick(SDL_Joystick *j) {}
bool SDL_SetJoystickVirtualAxis(SDL_Joystick *j, int a, Sint16 v) { return false; }
bool SDL_SetJoystickVirtualButton(SDL_Joystick *j, int b, bool d) { return false; }
/* sound */
static int stream_token; static bool audio_paused = true;
SDL_AudioStream *SDL_OpenAudioDeviceStream(SDL_AudioDeviceID d, const SDL_AudioSpec *s, SDL_AudioStreamCallback c, void *u) { return (SDL_AudioStream *)&stream_token; }
void SDL_DestroyAudioStream(SDL_AudioStream *s) { host_audio_pause(1); }
bool SDL_PauseAudioStreamDevice(SDL_AudioStream *s) { host_audio_pause(1); return audio_paused = true; }
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream *s) { host_audio_pause(0); audio_paused = false; return true; }
bool SDL_AudioStreamDevicePaused(SDL_AudioStream *s) { return audio_paused; }
bool SDL_PutAudioStreamData(SDL_AudioStream *s, const void *b, int n) { host_audio_put(b, n); return true; }
int SDL_GetAudioStreamQueued(SDL_AudioStream *s) { return host_audio_queued(); }
bool SDL_ClearAudioStream(SDL_AudioStream *s) { host_audio_clear(); return true; }
bool SDL_SetAudioStreamFrequencyRatio(SDL_AudioStream *s, float r) { host_audio_ratio((unsigned)(r * 65536)); return true; }
/* rectangles and pictures */
bool SDL_GetRectIntersection(const SDL_Rect *a, const SDL_Rect *b, SDL_Rect *r) {
    int x0 = SDL_max(a->x, b->x), y0 = SDL_max(a->y, b->y), x1 = SDL_min(a->x + a->w, b->x + b->w), y1 = SDL_min(a->y + a->h, b->y + b->h);
    r->x = x0; r->y = y0; r->w = SDL_max(0, x1 - x0); r->h = SDL_max(0, y1 - y0); return r->w > 0 && r->h > 0; }
bool SDL_HasRectIntersection(const SDL_Rect *a, const SDL_Rect *b) { SDL_Rect r; return SDL_GetRectIntersection(a, b, &r); }
SDL_Surface *SDL_CreateSurface(int w, int h, SDL_PixelFormat f) { return 0; }                /* screenshots: not supported */
SDL_Surface *SDL_CreateSurfaceFrom(int w, int h, SDL_PixelFormat f, void *p, int pitch) { return 0; }
void SDL_DestroySurface(SDL_Surface *s) {}
bool SDL_SaveBMP(SDL_Surface *s, const char *p) { return false; }
