/* A pretend Quest: just enough OpenXR, Android and sound to run the whole app, unmodified, on a desktop without a headset.
 * A script moves the head and presses buttons; chosen frames are saved as pictures. */
#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <aaudio/AAudio.h>
#include <android/asset_manager.h>
#include <android_native_app_glue.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
/* script: lines of "TIME name value [hand]", TIME counted in headset frames (emulation is slow and uneven); names: headx heady headz yaw pitch stickx sticky trigger touch squeeze a b click menu shot quit focus recenter handx handy handz */
struct Cue { double t; std::string what; float v; int hand; }; static std::vector<Cue> cues; static size_t cue = 0; static struct { float headx = 0.1f, heady = 1.7f, headz = 0.2f, yaw = 0, pitch = -0.15f, stickx[2] = {}, sticky[2] = {}, trigger[2] = {}, touch[2] = {}, squeeze[2] = {}, a[2] = {}, b[2] = {}, click[2] = {}, menu = 0, handx = 0.2f, handy = -0.25f, handz = -0.42f; } now;
static double start; static double secs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static std::vector<int> events; static std::string shot; static int permission = -1, buzzes = 0; static float loudest = 0; static long played = 0, nonzero = 0;
static int frames = 0;
static void runScript() {
    double t = frames; while (cue < cues.size() && cues[cue].t <= t) { Cue &c = cues[cue++]; int h = c.hand; float v = c.v; 
#define ONE(n) if (c.what == #n) now.n = v;
#define TWO(n) if (c.what == #n) now.n[h] = v;
        ONE(headx) ONE(heady) ONE(headz) ONE(yaw) ONE(pitch) ONE(menu) ONE(handx) ONE(handy) ONE(handz) TWO(stickx) TWO(sticky) TWO(trigger) TWO(touch) TWO(squeeze) TWO(a) TWO(b) TWO(click)
        if (c.what == "shot") shot = "shot" + std::to_string((int)v); if (c.what == "focus") events.push_back(v ? XR_SESSION_STATE_FOCUSED : XR_SESSION_STATE_VISIBLE); if (c.what == "recenter") events.push_back(1000); if (c.what == "quit") { events.push_back(XR_SESSION_STATE_STOPPING); events.push_back(XR_SESSION_STATE_EXITING); } } }
/* --- Android --- */
extern "C" int __android_log_print(int, const char *, const char *f, ...) { va_list a; va_start(a, f); printf("[%6.2f] ", secs() - start); vprintf(f, a); va_end(a); putchar('\n'); fflush(stdout); return 0; }
extern "C" int __android_log_write(int, const char *, const char *s) { return __android_log_print(0, "", "%s", s); }
jclass JNIEnv::GetObjectClass(jobject) { return this; } jmethodID JNIEnv::GetMethodID(jclass, const char *n, const char *) { return (jmethodID)n; } jstring JNIEnv::NewStringUTF(const char *s) { return (void *)s; } jint JNIEnv::CallIntMethod(jobject, jmethodID, ...) { return permission > 0 && secs() > start + permission ? 0 : -1; }
void JNIEnv::CallVoidMethod(jobject, jmethodID, ...) { printf("(asked for file access)\n"); permission = 1; } void JNIEnv::DeleteLocalRef(jobject) {} jobjectArray JNIEnv::NewObjectArray(int, jclass, jobject) { return this; } jclass JNIEnv::FindClass(const char *) { return this; } void JNIEnv::SetObjectArrayElement(jobjectArray, int, jobject) {} bool JNIEnv::ExceptionCheck() { return false; } void JNIEnv::ExceptionDescribe() {} void JNIEnv::ExceptionClear() {}
static JNIEnv env; jint JavaVM::AttachCurrentThread(JNIEnv **e, void *) { *e = &env; return 0; } jint JavaVM::DetachCurrentThread() { return 0; }
static JavaVM vm; static int token; static ANativeActivity activity = {&vm, &token, nullptr}; static android_app app = {&activity, 0};
extern "C" void ANativeActivity_finish(ANativeActivity *) { app.destroyRequested = 1; } extern "C" int ALooper_pollOnce(int ms, int *, int *, void **) { if (ms > 0) usleep(ms * 1000); return -3; }
extern "C" AAsset *AAssetManager_open(AAssetManager *, const char *n, int) { const char *g = getenv("GAME_IMAGE"); if (strcmp(n, "game.elf")) { const char *d = getenv("ASSETS"); return d ? (AAsset *)fopen((std::string(d) + "/" + n).c_str(), "rb") : nullptr; } return g ? (AAsset *)fopen(g, "rb") : nullptr; }
extern "C" const void *AAsset_getBuffer(AAsset *a) { static std::vector<char> keep[4]; static int k = 0; auto &b = keep[k++ & 3]; b.clear(); char part[65536]; size_t n; while ((n = fread(part, 1, sizeof part, (FILE *)a)) > 0) b.insert(b.end(), part, part + n); return b.data(); }
extern "C" off_t AAsset_getLength(AAsset *a) { FILE *f = (FILE *)a; long p = ftell(f); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, p, SEEK_SET); return n; } extern "C" int AAsset_read(AAsset *a, void *b, size_t n) { return (int)fread(b, 1, n > 65536 ? 65536 : n, (FILE *)a); } extern "C" void AAsset_close(AAsset *a) { fclose((FILE *)a); }
/* --- sound: pulls 44100 samples a second --- */
static aaudio_data_callback_result_t (*pull)(AAudioStream *, void *, void *, int32_t);
extern "C" { aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder **b) { *b = (AAudioStreamBuilder *)&token; return 0; } void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder *, int) {} void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder *, int) {} void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder *, int) {} void AAudioStreamBuilder_setFormat(AAudioStreamBuilder *, int) {} void AAudioStreamBuilder_setUsage(AAudioStreamBuilder *, int) {} void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder *, aaudio_data_callback_result_t (*f)(AAudioStream *, void *, void *, int32_t), void *) { pull = f; } void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder *, void (*)(AAudioStream *, void *, aaudio_result_t), void *) {}
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *, AAudioStream **s) { *s = (AAudioStream *)&token; return 0; } void AAudioStreamBuilder_delete(AAudioStreamBuilder *) {} const char *AAudio_convertResultToText(aaudio_result_t) { return "?"; } void AAudioStream_setBufferSizeInFrames(AAudioStream *, int) {} int AAudioStream_getFramesPerBurst(AAudioStream *) { return 192; } void AAudioStream_close(AAudioStream *) {}
aaudio_result_t AAudioStream_requestStart(AAudioStream *s) { std::thread([s] { double next = secs(); int16_t b[441 * 2]; for (;;) { pull(s, nullptr, b, 441); played += 441; for (int16_t v : b) { if (v) nonzero++; loudest = std::max(loudest, std::fabs((float)v)); } next += 0.01; double w = next - secs(); if (w > 0) usleep((useconds_t)(w * 1e6)); } }).detach(); return 0; } }
/* --- OpenXR --- */
struct Chain { GLuint tex[3]; int w, h, at = 0; }; struct Act { std::string name; XrActionType type; }; struct Space { Act *act = nullptr; int hand = 0; }; static int state = 0, eyeAt = 0; static double waited = 0, began = 0;
typedef struct { float x, y, z, w; } Q; static Q mul(Q a, Q b) { return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; }
static XrVector3f turn(Q q, XrVector3f v) { Q p = {v.x, v.y, v.z, 0}, c = {-q.x, -q.y, -q.z, q.w}, r = mul(mul(q, p), c); return {r.x, r.y, r.z}; }
static Q headQ(bool pitch) { Q y = {0, sinf(now.yaw / 2), 0, cosf(now.yaw / 2)}, p = {sinf(now.pitch / 2), 0, 0, cosf(now.pitch / 2)}; return pitch ? mul(y, p) : y; }
#define API extern "C" XRAPI_ATTR XrResult XRAPI_CALL
static XRAPI_ATTR XrResult XRAPI_CALL initLoader(const XrLoaderInitInfoBaseHeaderKHR *) { return XR_SUCCESS; } static XRAPI_ATTR XrResult XRAPI_CALL needs(XrInstance, XrSystemId, XrGraphicsRequirementsOpenGLESKHR *) { return XR_SUCCESS; } static XRAPI_ATTR XrResult XRAPI_CALL rate(XrSession, float) { return XR_SUCCESS; }
API xrGetInstanceProcAddr(XrInstance, const char *n, PFN_xrVoidFunction *f) { std::string s = n; *f = s == "xrInitializeLoaderKHR" ? (PFN_xrVoidFunction)initLoader : s == "xrGetOpenGLESGraphicsRequirementsKHR" ? (PFN_xrVoidFunction)needs : s == "xrRequestDisplayRefreshRateFB" ? (PFN_xrVoidFunction)rate : nullptr; return *f ? XR_SUCCESS : XR_ERROR_FUNCTION_UNSUPPORTED; }
API xrEnumerateInstanceExtensionProperties(const char *, uint32_t cap, uint32_t *n, XrExtensionProperties *p) { static const char *e[] = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME}; *n = 3; for (uint32_t i = 0; i < cap && i < 3; i++) strcpy(p[i].extensionName, e[i]); return XR_SUCCESS; }
API xrCreateInstance(const XrInstanceCreateInfo *, XrInstance *i) { *i = (XrInstance)&token; return XR_SUCCESS; } API xrGetSystem(XrInstance, const XrSystemGetInfo *, XrSystemId *s) { *s = 1; return XR_SUCCESS; }
API xrCreateSession(XrInstance, const XrSessionCreateInfo *, XrSession *s) { *s = (XrSession)&token; events = {XR_SESSION_STATE_IDLE, XR_SESSION_STATE_READY, XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED}; return XR_SUCCESS; }
API xrBeginSession(XrSession, const XrSessionBeginInfo *) { return XR_SUCCESS; } API xrEndSession(XrSession) { return XR_SUCCESS; }
API xrPollEvent(XrInstance, XrEventDataBuffer *b) { if (events.empty()) return XR_EVENT_UNAVAILABLE; int e = events.front(); events.erase(events.begin()); if (e == 1000) { b->type = XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING; return XR_SUCCESS; } auto *s = (XrEventDataSessionStateChanged *)b; s->type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED; s->state = (XrSessionState)e; state = e; return XR_SUCCESS; }
API xrCreateReferenceSpace(XrSession, const XrReferenceSpaceCreateInfo *, XrSpace *s) { *s = (XrSpace) new Space; return XR_SUCCESS; }
API xrEnumerateViewConfigurationViews(XrInstance, XrSystemId, XrViewConfigurationType, uint32_t, uint32_t *n, XrViewConfigurationView *v) { *n = 2; int s = getenv("EYE") ? atoi(getenv("EYE")) : 240; for (int i = 0; i < 2; i++) { v[i].recommendedImageRectWidth = v[i].recommendedImageRectHeight = s; v[i].maxImageRectWidth = v[i].maxImageRectHeight = 4096; } return XR_SUCCESS; }
API xrEnumerateSwapchainFormats(XrSession, uint32_t cap, uint32_t *n, int64_t *f) { *n = 2; if (cap >= 2) { f[0] = GL_SRGB8_ALPHA8; f[1] = GL_RGBA8; } return XR_SUCCESS; }
API xrCreateSwapchain(XrSession, const XrSwapchainCreateInfo *i, XrSwapchain *out) { Chain *c = new Chain; c->w = i->width; c->h = i->height; glGenTextures(3, c->tex); for (GLuint t : c->tex) { glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, (GLenum)i->format, c->w, c->h); } *out = (XrSwapchain)c; return XR_SUCCESS; }
API xrEnumerateSwapchainImages(XrSwapchain s, uint32_t cap, uint32_t *n, XrSwapchainImageBaseHeader *p) { *n = 3; for (uint32_t i = 0; i < cap && i < 3; i++) ((XrSwapchainImageOpenGLESKHR *)p)[i].image = ((Chain *)s)->tex[i]; return XR_SUCCESS; }
API xrAcquireSwapchainImage(XrSwapchain s, const XrSwapchainImageAcquireInfo *, uint32_t *i) { Chain *c = (Chain *)s; *i = c->at = (c->at + 1) % 3; return XR_SUCCESS; } API xrWaitSwapchainImage(XrSwapchain, const XrSwapchainImageWaitInfo *) { return XR_SUCCESS; }
API xrReleaseSwapchainImage(XrSwapchain s, const XrSwapchainImageReleaseInfo *) {
    int e = eyeAt++ & 1; if (shot.empty()) return XR_SUCCESS;
    Chain *c = (Chain *)s; GLuint f; glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c->tex[c->at], 0); std::vector<uint8_t> p(c->w * c->h * 4); glReadPixels(0, 0, c->w, c->h, GL_RGBA, GL_UNSIGNED_BYTE, p.data()); glDeleteFramebuffers(1, &f);
    const char *d = getenv("SHOTS"); std::string n = std::string(d ? d : ".") + "/" + shot + (e ? "_right.ppm" : "_left.ppm"); if (FILE *o = fopen(n.c_str(), "wb")) { fprintf(o, "P6 %d %d 255\n", c->w, c->h); for (int y = c->h - 1; y >= 0; y--) for (int x = 0; x < c->w; x++) fwrite(&p[(y * c->w + x) * 4], 1, 3, o); fclose(o); }
    if (e) shot.clear(); return XR_SUCCESS; }
API xrStringToPath(XrInstance, const char *s, XrPath *p) { *p = strstr(s, "right") ? 2 : strstr(s, "left") ? 1 : 3; return XR_SUCCESS; } API xrCreateActionSet(XrInstance, const XrActionSetCreateInfo *, XrActionSet *s) { *s = (XrActionSet)&token; return XR_SUCCESS; }
API xrCreateAction(XrActionSet, const XrActionCreateInfo *i, XrAction *a) { *a = (XrAction) new Act{i->actionName, i->actionType}; return XR_SUCCESS; } API xrSuggestInteractionProfileBindings(XrInstance, const XrInteractionProfileSuggestedBinding *b) { printf("(%u bindings)\n", b->countSuggestedBindings); return XR_SUCCESS; } API xrAttachSessionActionSets(XrSession, const XrSessionActionSetsAttachInfo *) { return XR_SUCCESS; }
API xrCreateActionSpace(XrSession, const XrActionSpaceCreateInfo *i, XrSpace *s) { *s = (XrSpace) new Space{(Act *)i->action, (int)i->subactionPath - 1}; return XR_SUCCESS; } API xrSyncActions(XrSession, const XrActionsSyncInfo *) { return state == XR_SESSION_STATE_FOCUSED ? XR_SUCCESS : XR_SESSION_NOT_FOCUSED; }
static float input(XrAction a, XrPath p) { int h = (int)p - 1; const std::string &n = ((Act *)a)->name; return n == "trigger" ? now.trigger[h] : n == "raise" ? now.touch[h] : n == "grip" ? now.squeeze[h] : n == "primary" ? now.a[h] : n == "secondary" ? now.b[h] : n == "quick" ? now.click[h] : n == "menu" ? now.menu : 0; }
API xrGetActionStateFloat(XrSession, const XrActionStateGetInfo *g, XrActionStateFloat *s) { s->isActive = 1; s->currentState = input(g->action, g->subactionPath); return XR_SUCCESS; } API xrGetActionStateBoolean(XrSession, const XrActionStateGetInfo *g, XrActionStateBoolean *s) { s->isActive = 1; s->currentState = input(g->action, g->subactionPath) > 0.5f; return XR_SUCCESS; }
API xrGetActionStateVector2f(XrSession, const XrActionStateGetInfo *g, XrActionStateVector2f *s) { int h = (int)g->subactionPath - 1; s->isActive = 1; s->currentState = {now.stickx[h], now.sticky[h]}; return XR_SUCCESS; } API xrApplyHapticFeedback(XrSession, const XrHapticActionInfo *, const XrHapticBaseHeader *) { buzzes++; return XR_SUCCESS; }
API xrLocateSpace(XrSpace s, XrSpace, XrTime, XrSpaceLocation *l) { Space *p = (Space *)s; float x = p->hand ? 1.f : -1.f; Q q = headQ(false); XrVector3f v = turn(q, {now.handx * x, now.handy, now.handz}); if (!p->hand) q = mul(q, Q{0.45f, 0, 0, 0.893f}); l->pose = {{q.x, q.y, q.z, q.w}, {now.headx + v.x, now.heady + v.y, now.headz + v.z}}; l->locationFlags = 15; if (l->next) ((XrSpaceVelocity *)l->next)->velocityFlags = 3; return XR_SUCCESS; }
API xrLocateViews(XrSession, const XrViewLocateInfo *, XrViewState *vs, uint32_t, uint32_t *n, XrView *v) { *n = 2; vs->viewStateFlags = 15; Q q = headQ(true); for (int i = 0; i < 2; i++) { XrVector3f o = turn(q, {i ? 0.032f : -0.032f, 0, 0}); v[i].pose = {{q.x, q.y, q.z, q.w}, {now.headx + o.x, now.heady + o.y, now.headz + o.z}}; v[i].fov = i ? XrFovf{-0.70f, 0.94f, 0.77f, -0.96f} : XrFovf{-0.94f, 0.70f, 0.77f, -0.96f}; } return XR_SUCCESS; }
API xrWaitFrame(XrSession, const XrFrameWaitInfo *, XrFrameState *f) { double hz = 90, t = secs(); if (waited && t < waited + 1 / hz) { usleep((useconds_t)((waited + 1 / hz - t) * 1e6)); waited += 1 / hz; } else waited = t; runScript(); f->predictedDisplayTime = (XrTime)((secs() + 0.03) * 1e9); f->shouldRender = state >= XR_SESSION_STATE_VISIBLE && state <= XR_SESSION_STATE_FOCUSED; return XR_SUCCESS; }
API xrBeginFrame(XrSession, const XrFrameBeginInfo *) { return XR_SUCCESS; } API xrEndFrame(XrSession, const XrFrameEndInfo *) { frames++; if (!began) began = secs(); GLenum e = glGetError(); if (e) printf("GL error %x at headset frame %d\n", e, frames); return XR_SUCCESS; }
static void summary() { double t = secs() - began; printf("== headset frames %d in %.1f s, sound %.1f s (%.0f%% not silent, peak %.0f), vibrations %d\n", frames, t, played / 44100., played ? nonzero * 50. / played : 0, loudest, buzzes); fflush(stdout); }
extern "C" void _exit(int c) { summary(); syscall(94, c); for (;;) {} }              /* the app leaves through here */
int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0); if (FILE *f = fopen(argv[1], "r")) { double t; char n[32]; float v; int h; char l[200]; while (fgets(l, sizeof l, f)) { h = 1; if (sscanf(l, "%lf %31s %f %d", &t, n, &v, &h) >= 3) cues.push_back({t, n, v, h}); } fclose(f); }
    start = secs(); android_main(&app); summary(); return 0; }
