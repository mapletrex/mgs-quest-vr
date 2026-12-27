/* Lets the test runner answer the game's drawing commands with the app's real 2D renderer. */
#include "../vr/gpu2d.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <cstdarg>
void vrLog(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
static Gpu2D *gpu;
static void start() {
    if (gpu) return;
    EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr); eglInitialize(d, nullptr, nullptr); eglBindAPI(EGL_OPENGL_ES_API); const EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE}; EGLConfig c; EGLint n; eglChooseConfig(d, ca, &c, 1, &n);
    const EGLint xa[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE}; EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, xa); if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, x)) { puts("no GL"); exit(1); } gpu = new Gpu2D; gpu->init(); }
extern "C" void gpu_present(const void *p, unsigned n) { start(); gpu->commands(p, n); }
extern "C" int gpu_reply(unsigned op, void *r, unsigned n) { start(); gpu->reply(op, r, n, 0); return 1; }
