/* The game thread: finds the discs, loads the game image, runs it, and answers its calls. Also sound. */
#include "app.h"
#include "../../../../host/image.h"
#include "../../../../host_api.h"
#include "../../../../vr/discs.h"
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <condition_variable>
#include <csignal>
#include <ctime>
#include <fcntl.h>
#include <pthread.h>
#include <cstdarg>
#include <sys/stat.h>
#include <thread>
#include <ucontext.h>
#include <unistd.h>
Shared shared; static FILE *logFile; static std::mutex logLock;
void vrLog(const char *f, ...) { char b[1000]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); __android_log_print(ANDROID_LOG_INFO, "snakevr", "%s", b); std::lock_guard<std::mutex> g(logLock); if (logFile) { fprintf(logFile, "%s\n", b); fflush(logFile); }
    for (const char *k : {"[odd]", "[spot]", "rescue:", "[caught]", "CAUGHT", "last time:", "unstick:"}) if (const char *at = strstr(b, k)) { std::lock_guard<std::mutex> r(shared.reportLock); if (shared.report.size() >= 22) shared.report.erase(shared.report.begin() + 6); shared.report.push_back(at); break; } }
std::string Shared::reportText() { std::lock_guard<std::mutex> r(reportLock); std::string m = "Snake VR 0.9"; for (auto &l : report) m += "\n" + l; return m; }
static uint64_t mono() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
double appNow() { return mono() / 1e9; }

/* --- pausing: the game's clock stops too, so it does not try to catch up afterwards --- */
static std::mutex pauseLock; static std::condition_variable pauseGo; static uint64_t pausedAt = mono(), pausedFor = 0; static AAudioStream *stream; static std::atomic<bool> soundOn{false};
void setPaused(bool p) {
    std::lock_guard<std::mutex> g(pauseLock); if (p == shared.paused) return;
    if (p) pausedAt = mono(); else { pausedFor += mono() - pausedAt; pausedAt = 0; }
    shared.paused = p; pauseGo.notify_all(); }
static void waitWhilePaused() { if (!shared.paused) return; std::unique_lock<std::mutex> g(pauseLock); pauseGo.wait(g, [] { return !shared.paused; }); }
extern "C" uint64_t host_now_ns(void) { std::lock_guard<std::mutex> g(pauseLock); return (pausedAt ? pausedAt : mono()) - pausedFor; }
extern "C" void host_sleep_us(unsigned us) { waitWhilePaused(); usleep(us); }

/* --- sound: a ring buffer the headset's audio thread drains, resampled slightly to stay in step --- */
static const unsigned RING = 1 << 15; static int16_t ring[RING][2]; static std::atomic<uint32_t> wr{0}, rd{0}; static std::atomic<unsigned> ratio{65536}; static std::atomic<uint32_t> cutAt{0};   /* cutAt: skip everything written before this point */ static float frac = 0, level = 0; static int16_t held[2];
static std::atomic<bool> crawling{false};      /* slow motion: everything sounds as if from the next room */
static std::atomic<float> stretched{0};        /* a guard has seen you: how much of the moment is left, 1..0; 0: nothing */
static float muffled = 0, far_[2][2], beat = 0; static int since = 0;
/* A heart: two dull knocks, faster as the time runs out. */
static float heart(float left) {
    beat += (1.25f + 1.35f * (1 - left)) / 44100; if (beat >= 1) { beat -= 1; } const float t = beat / (1.25f + 1.35f * (1 - left)); auto knock = [](float t) { return t < 0 || t > 0.3f ? 0.f : std::sin(6.2831853f * (52 * t + 2.6f * (1 - std::exp(-t * 26)))) * std::exp(-t * 17) * std::min(1.f, t * 400); }; return knock(t) + 0.62f * knock(t - 0.17f); }
static aaudio_data_callback_result_t soundOut(AAudioStream *, void *, void *data, int32_t n) {
    int16_t *o = (int16_t *)data; uint32_t r = rd.load(std::memory_order_relaxed), w = wr.load(std::memory_order_acquire); float step = ratio / 65536.f; bool play = soundOn && !shared.paused;
    uint32_t cut = cutAt; if ((int32_t)(cut - r) > 0) r = cut;
    for (int i = 0; i < n; i++) {
        bool have = play && (int32_t)(w - r) > 2; level += ((have ? 1.f : 0.f) - level) * 0.01f;               /* fade instead of clicking */
        if (have) { const int16_t *a = ring[r % RING], *b = ring[(r + 1) % RING]; for (int c = 0; c < 2; c++) held[c] = (int16_t)(a[c] + (b[c] - a[c]) * frac); frac += step; while (frac >= 1) { frac -= 1; r++; } }
        const float left = stretched; if (left > 0) { if (!since++) beat = 0.55f; } else since = 0; const bool dull = crawling || since > 15000;      /* the "!" itself comes through clean */
        muffled += ((dull ? 1.f : 0.f) - muffled) * (dull && !crawling ? 0.00015f : 0.0004f); const float k = 0.14f;      /* two gentle filters, about 1 kHz, faded in over a twentieth of a second */
        static float body = 0; body += ((left > 0 && play ? 1.f : 0.f) - body) * 0.0006f; const float extra = body > 0.001f ? heart(left) * 9500 * body : 0;
        for (int c = 0; c < 2; c++) { float v = held[c] * level; far_[c][0] += (v - far_[c][0]) * k; far_[c][1] += (far_[c][0] - far_[c][1]) * k; o[i * 2 + c] = (int16_t)clampf(v + (far_[c][1] * 0.9f - v) * muffled + extra, -32767, 32767); } }
    rd.store(r, std::memory_order_release); return AAUDIO_CALLBACK_RESULT_CONTINUE; }
static void openSound();
static void soundLost(AAudioStream *s, void *, aaudio_result_t) { std::thread([s] { AAudioStream_close(s); openSound(); }).detach(); }
static void openSound() {
    AAudioStreamBuilder *b; if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY); AAudioStreamBuilder_setSampleRate(b, 44100); AAudioStreamBuilder_setChannelCount(b, 2); AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16); AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setDataCallback(b, soundOut, nullptr); AAudioStreamBuilder_setErrorCallback(b, soundLost, nullptr); aaudio_result_t e = AAudioStreamBuilder_openStream(b, &stream); AAudioStreamBuilder_delete(b);
    if (e != AAUDIO_OK) { vrLog("sound: %s", AAudio_convertResultToText(e)); return; }
    AAudioStream_setBufferSizeInFrames(stream, AAudioStream_getFramesPerBurst(stream) * 3); AAudioStream_requestStart(stream); }
static std::string wrap(const std::string &s) { std::string o; size_t col = 0; for (size_t i = 0; i < s.size(); i++) { if (s[i] == ' ' && col > 36) { o += '\n'; col = 0; } else { o += s[i]; col++; } } return o; }
static std::string problem;                                             /* the last thing the game complained about */
extern "C" {
void host_audio_put(const void *s, unsigned bytes) { const int16_t *p = (const int16_t *)s; uint32_t w = wr, n = bytes / 4; if (w - rd > RING - n) return; for (uint32_t i = 0; i < n; i++) { ring[(w + i) % RING][0] = p[i * 2]; ring[(w + i) % RING][1] = p[i * 2 + 1]; } wr.store(w + n, std::memory_order_release); }
int host_audio_queued(void) { uint32_t r = rd, c = cutAt; if ((int32_t)(c - r) > 0) r = c; return (int)(wr - r) * 4; }
void host_audio_pause(int p) { soundOn = !p; }
void host_audio_clear(void) { cutAt = wr.load(); }
void host_audio_ratio(unsigned r) { ratio = r; }

/* --- everything else the game asks for --- */
int host_write(int fd, const void *b, unsigned n) {
    if (fd != 1 && fd != 2) return (int)write(fd, b, n);
    static char line[1000]; static unsigned used = 0; for (unsigned i = 0; i < n; i++) { char c = ((const char *)b)[i]; if (c == '\n' || used == sizeof line - 1) { line[used] = 0; if (used) { vrLog("| %s", line); if (strstr(line, "failed:") && !strstr(line, "startup")) problem = strstr(line, "failed:") + 8; if (strstr(line, "requested Disc 2")) problem = "Disc 2 is needed now. Put it in the Download folder."; } used = 0; } if (c != '\n') line[used++] = c; }
    return (int)n; }
void host_exit(int code) { vrLog("game ended with code %d", code); if (stream) soundOn = false; shared.say(Stage::Stopped, code == 0 ? "The game has ended.\n\nStart the app again to play on." : "The game stopped because of a problem.\n\n" + wrap(problem) + "\n\nDetails are in the file\n" + shared.home + "/log.txt"); for (;;) sleep(1000); }
void host_present(const void *c, unsigned n) { waitWhilePaused(); shared.gpu.commands(c, n); }
unsigned host_reply(unsigned op, void *r, unsigned n) { return shared.gpu.reply(op, r, n, 0); }
void host_pad(unsigned port, HostPad *o) { memset(o, 0, sizeof *o); if (port) return; shared.rig.pad(*o); }
void host_rumble(unsigned, unsigned lo, unsigned hi) { shared.rumble = std::max(lo * 1.0f, hi * 0.7f) / 65535.f; }
void host_vr_input(VrInput *o) { shared.rig.input(*o); }
void host_vr_scene(const VrScene *s) { static TickClock clock; double now = clock.tick(appNow()); bool fp = s->flags & VR_FIRST_PERSON; if (fp) shared.world.submit(*s, shared.gpu, now); shared.gpu.skipWorld = fp; shared.rig.scene(*s, now); crawling = s->flags & VR_SLOW; stretched = s->flags & VR_MOMENT ? s->moment : 0; }
}

static struct sigaction oldAction[NSIG]; static pthread_t gameId;
static void crashed(int s, siginfo_t *i, void *u) {
    if ((s == SIGSEGV || s == SIGBUS) && pthread_equal(pthread_self(), gameId) && image_low_access(u)) { if (image_note[0]) { int fd = open((shared.home + "/log.txt").c_str(), O_WRONLY | O_APPEND); if (fd >= 0) { if (write(fd, image_note, strlen(image_note)) && write(fd, "\n", 1)) {} close(fd); } } return; }
    if (pthread_equal(pthread_self(), gameId) && image_recover(u)) { static int told = 0; if (told < 60) { told++; char b[300]; const uint32_t *v = (const uint32_t *)(uintptr_t)image_symbol("vr_shield"); int n = snprintf(b, sizeof b, "CAUGHT signal %d at %08x in %s\n", s, v[3], image_where(v[2])); int fd = open((shared.home + "/log.txt").c_str(), O_WRONLY | O_APPEND); if (fd >= 0) { if (write(fd, b, n)) {} close(fd); } snprintf(shared.caught, sizeof shared.caught, "%s", image_where(v[2])); shared.caughtCount++; } return; }
    ucontext_t *c = (ucontext_t *)u; uint64_t pc = c->uc_mcontext.pc, lr = c->uc_mcontext.regs[30], fp = c->uc_mcontext.regs[29]; char b[400]; int fd = open((shared.home + "/log.txt").c_str(), O_WRONLY | O_APPEND);
    auto put = [&](int n) { if (fd >= 0 && write(fd, b, std::min<int>(n, sizeof b)) < 0) {} __android_log_write(ANDROID_LOG_ERROR, "snakevr", b); };
    put(snprintf(b, sizeof b, "CRASH signal %d at address %p, code %llx %s, from %llx %s\n", s, i->si_addr, (unsigned long long)pc, pc >> 32 ? "" : image_where((uint32_t)pc), (unsigned long long)lr, lr >> 32 ? "" : image_where((uint32_t)lr)));
    for (int k = 0; k < 12 && fp >= image_base() - 0x800000u && fp < image_base(); k++) { uint64_t *f = (uint64_t *)fp; put(snprintf(b, sizeof b, "  %llx %s\n", (unsigned long long)f[1], f[1] >> 32 ? "" : image_where((uint32_t)f[1]))); if (f[0] <= fp) break; fp = f[0]; }
    if (fd >= 0) close(fd);
    sigaction(s, &oldAction[s], nullptr); }
struct Start { EGLDisplay d; EGLContext c; EGLSurface s; std::vector<std::string> folders; };
static void *gameThread(void *p) {
    Start *st = (Start *)p; gameId = pthread_self(); pthread_setname_np(pthread_self(), "game"); static char alt[65536]; stack_t ss{}; ss.ss_sp = alt; ss.ss_size = sizeof alt; sigaltstack(&ss, nullptr);
    struct sigaction sa{}; sa.sa_sigaction = crashed; sa.sa_flags = SA_SIGINFO | SA_ONSTACK; for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(s, &sa, &oldAction[s]);
    mkdir(shared.home.c_str(), 0755); std::string lf = shared.home + "/log.txt"; rename(lf.c_str(), (shared.home + "/log-previous.txt").c_str()); logFile = fopen(lf.c_str(), "w"); vrLog("Snake VR 0.9 started");
    if (FILE *f = fopen((shared.home + "/log-previous.txt").c_str(), "r")) { char l[500]; std::string why; while (fgets(l, sizeof l, f)) if (!strncmp(l, "CRASH ", 6)) { why = l; for (int k = 0; k < 4 && fgets(l, sizeof l, f) && l[0] == ' '; k++) why += l; } fclose(f);
        if (!why.empty()) { vrLog("last time: %s", why.c_str()); shared.startTap = false; std::string place = "unknown"; size_t c = why.find(", code "); if (c != std::string::npos) { size_t a = why.find(' ', c + 7), e = why.find(", from", c); if (a != std::string::npos && e != std::string::npos && e > a + 1) place = why.substr(a + 1, e - a - 1); }
            std::string m = "The game crashed last time. Sorry.\n\nIf it happens again, this is the word\nthat helps to fix it:\n\n" + place.substr(0, 50) + "\n\nPress A to play."; shared.say(Stage::NoDiscs, m); while (!shared.startTap) usleep(100000); } }
    if (!eglMakeCurrent(st->d, st->s, st->s, st->c)) { shared.say(Stage::Stopped, "Could not set up graphics for the game."); return nullptr; }
    if (shared.image.empty()) { shared.say(Stage::NoGame, "This is the public build of the app.\nIt has no game part, so there is\nnothing to play in it."); return nullptr; }
    DiscSet discs;
    for (;;) { shared.say(Stage::Searching, "Looking for your discs..."); discs = findDiscs(st->folders, shared.home, [](const std::string &m) { shared.say(Stage::Searching, m); });
        for (auto &n : discs.notes) vrLog("disc: %s", n.c_str());
        if (!discs.cue[0].empty()) break;
        std::string m = "Disc 1 was not found.\n\nPut these files in the headset's Download folder,\nunpacked or as a .zip:\n   Disc 1 .bin   (SLPM-86247)\n   Disc 2 .bin   (SLPM-86248)\n"; for (auto &n : discs.notes) m += "\n" + n; m += "\n\nPress A to look again.";
        shared.startTap = false; shared.say(Stage::NoDiscs, m); while (!shared.startTap) usleep(100000); }
    if (image_load(shared.image.data(), (long)shared.image.size())) { vrLog("load: %s", image_error); shared.say(Stage::Stopped, std::string("The game part could not be loaded:\n") + image_error); return nullptr; }
    std::vector<unsigned char>().swap(shared.image); vrLog("game part at %08x", image_base());
    std::string saves = shared.home + "/saves"; mkdir(saves.c_str(), 0755); if (chdir(saves.c_str())) vrLog("cannot use %s", saves.c_str());
    openSound(); shared.world.initShared(); shared.gpu.init(); shared.say(Stage::Running, "");
    const char *first = "title";
#ifdef HOST_APP                                                         /* tests on a desk: start in the middle of the story (see POKE in host/runner.c) */
    if (getenv("STAGE")) first = getenv("STAGE"); if (getenv("POKE") && image_symbol("vr_poke")) { struct Put { uint32_t at, size, value; } *t = GP(Put, image_symbol("vr_poke")); int k = 0; uint32_t link = image_symbol("linkvarbuf"); char *l = strdup(getenv("POKE")), *q = strtok(l, ","); for (; q && k < 63; q = strtok(nullptr, ","), k++) { char *e; uint32_t off = strtoul(q + 1, &e, 16); t[k].at = link + ((*q | 32) == 'v' ? (uint32_t)atoi(getenv("VARS")) : 0) + off; t[k].size = *q < 'a' ? 1 : 2; t[k].value = strtoul(e + 1, nullptr, 16); } }
#endif
    char *s = image_scratch(); const std::string arg[3] = {discs.cue[0], discs.cue[1], first}; uint32_t at[3]; for (int i = 0; i < 3; i++) { strcpy(s, arg[i].c_str()); at[i] = LOW(s); s += arg[i].size() + 1; }
    int r = (int)image_call(image_symbol("quest_main"), at[0], at[1], at[2], 0); host_exit(r); return nullptr; }
void startGame(EGLDisplay d, EGLContext c, EGLSurface s, std::vector<std::string> folders) { pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 2 << 20); pthread_create(&t, &a, gameThread, new Start{d, c, s, std::move(folders)}); }
