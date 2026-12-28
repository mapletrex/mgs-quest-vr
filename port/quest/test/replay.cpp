/* Desktop check: replays what the game sent and renders it exactly as the headset app does, into PNG-ready PPM files. */
#include <string>
#include "../vr/world.h"
#include "../vr/rig.h"
#include "../vr/view.h"
#include "../vr/menu.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <cstdarg>
#include <vector>
void vrLog(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
static void save(const char *name, int w, int h) { std::vector<uint8_t> p(w * h * 4); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p.data()); FILE *f = fopen(name, "wb"); fprintf(f, "P6 %d %d 255\n", w, h); for (int y = h - 1; y >= 0; y--) for (int x = 0; x < w; x++) fwrite(&p[(y * w + x) * 4], 1, 3, f); fclose(f); }
int main(int argc, char **argv) {
    EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr); eglInitialize(d, nullptr, nullptr); eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE}; EGLConfig c; EGLint n; eglChooseConfig(d, ca, &c, 1, &n); const EGLint xa[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE}; EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, xa);
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, x)) { puts("no GL"); return 1; }
    printf("GL: %s\n", glGetString(GL_VERSION)); GLuint any; glGenVertexArrays(1, &any);
    Gpu2D gpu; World world; Rig rig; Viewer viewer; gpu.init(); world.initShared(); world.initRender(); viewer.init(&gpu, &world, &rig);
    FILE *f = fopen(argv[1], "rb"); uint32_t h[2]; std::vector<uint8_t> b; int scenes = 0; double now = 1; Tracked t; t.headValid = true; t.head.p = {0.1f, 1.7f, 0.2f}; t.handValid[0] = t.handValid[1] = true;
    
    /* SHOTS="900,1200": a picture at each of these scenes, named after them. Without it: one at the end. */
    std::vector<int> shots; if (const char *l = getenv("SHOTS")) while (*l) { char *e; shots.push_back((int)strtol(l, &e, 10)); l = *e ? e + 1 : e; }
    int W = 1200, H = 1200; GLuint tex = makeTexture(W, H, GL_RGBA8, GL_NEAREST), fbo = makeTarget(tex), rb; glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
    TextPanel options; options.init(1200, 960); Settings set; Menu menu;
    viewer.initText(); viewer.guide.lesson = getenv("LESSON") ? atoi(getenv("LESSON")) : 99;
    for (int h = 0; h < 2; h++) { std::string n = std::string(getenv("PADS") ? getenv("PADS") : "../../port/quest/app/src/main/assets/controllers") + (h ? "/right.glb" : "/left.glb"); FILE *q = fopen(n.c_str(), "rb"); if (!q) continue; std::vector<uint8_t> v(4 << 20); v.resize(fread(v.data(), 1, v.size(), q)); fclose(q); bool ok = viewer.pad[h].load(v.data(), v.size()); printf("controller %d %s\n", h, ok ? "read" : "NOT read"); for (int k = 0; k < 6; k++) if (viewer.pad[h].known[k]) printf("  spot %d %.4f %.4f %.4f\n", k, viewer.pad[h].button[k].x, viewer.pad[h].button[k].y, viewer.pad[h].button[k].z); }
    if (getenv("CLOSE")) { t.stickX[0] = t.stickY[0] = 0; for (int h = 0; h < 2; h++) { V3 at{h ? 0.075f : -0.075f, -0.04f, -0.17f}; t.grip[h] = t.head * Pose{Quat{std::sin((float)atof(getenv("CLOSE")) / 2), 0, 0, std::cos((float)atof(getenv("CLOSE")) / 2)}, at}; } t.trigger[1] = 0; }
    if (getenv("SHOW_MENU")) { menu.open = true; if (atoi(getenv("SHOW_MENU")) == 2) menu.showControls(); menu.draw(options, set); viewer.front = &options; viewer.optionsOpen = true; }
    auto shoot = [&](const std::string &out) {
    for (int i = 0; i < (shots.empty() ? 90 : 24); i++) { now += 0.0139; rig.sample(t, now); viewer.begin(now, t); }
    for (int eye = 0; eye < 2; eye++) { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, W, H); Pose e = t.head * Pose{{}, {eye ? 0.032f : -0.032f, 0, 0}}; viewer.eye(e, {-0.87f, 0.87f, 0.87f, -0.87f}); glBindFramebuffer(GL_FRAMEBUFFER, fbo); char name[300]; snprintf(name, sizeof name, "%s_eye%d.ppm", out.c_str(), eye); save(name, W, H); }
    printf("scenes %d, 2D frames %u, 2D draws %u, copies %u, texture layers %u, decodes %u, GL error %x\n", scenes, gpu.frames, gpu.draws, gpu.syncs, world.layersUsed, world.decodes, glGetError());
    Gpu2D::Picture p; if (gpu.latestScreen(p)) { GLuint fb = makeTarget(p.tex); glBindFramebuffer(GL_FRAMEBUFFER, fb); std::vector<uint8_t> q(p.w * p.h * 4); glReadPixels(0, 0, p.w, p.h, GL_RGBA, GL_UNSIGNED_BYTE, q.data()); char name[300]; snprintf(name, sizeof name, "%s_screen.ppm", out.c_str()); FILE *o = fopen(name, "wb"); fprintf(o, "P6 %d %d 255\n", p.w, p.h); for (int i = 0; i < p.w * p.h; i++) fwrite(&q[i * 4], 1, 3, o); fclose(o); }
    };
    while (fread(h, 8, 1, f) == 1) { b.resize(h[1]); if (fread(b.data(), 1, h[1], f) != h[1]) break; now += 0.004;
        if (h[0] == 1) { gpu.commands(b.data(), h[1]); static uint8_t sink[1024 * 512 * 4]; (void)sink; }
        if (h[0] == 3 && h[1] == sizeof t) { memcpy(&t, b.data(), sizeof t); rig.sample(t, now); VrInput in; rig.input(in); }
        if (h[0] == 2) { VrScene s; memcpy(&s, b.data(), sizeof s); static std::vector<uint8_t> low; size_t need = b.size() - sizeof s;
            /* the scene carries 32-bit addresses, so its arrays must live below 4 GB here too */
            static uint8_t *lowmem = nullptr; extern uint8_t *lowAlloc(size_t); if (!lowmem) lowmem = lowAlloc(64 << 20); memcpy(lowmem, b.data() + sizeof s, need);
            uint32_t at = (uint32_t)(uintptr_t)lowmem; s.parts = at; s.quads = at + s.n_parts * sizeof(VrPart); s.effects = s.quads + s.n_quads * sizeof(VrQuad);
            if (getenv("PIECES") && s.n_quads && scenes % 1 == 0) { const VrPart *pp = (const VrPart *)lowmem; const VrQuad *qq = (const VrQuad *)(uintptr_t)s.quads; const VrEffect *ee = (const VrEffect *)(uintptr_t)s.effects;      /* colours of his own pieces, and whatever floats close to his head */
                for (int id = 0; id < 16; id++) { int n = 0, c[3] = {}, lo[3] = {255, 255, 255}, hi[3] = {}; for (unsigned i = 0; i < s.n_quads; i++) { const VrPart &o = pp[qq[i].owner]; if (!(o.flags & PART_PLAYER) || (int)o.piece != id) continue; for (auto &v : qq[i].v) { int k[3] = {v.r, v.g, v.b}; n++; for (int j = 0; j < 3; j++) { c[j] += k[j]; lo[j] = std::min(lo[j], k[j]); hi[j] = std::max(hi[j], k[j]); } } } if (n) printf("scene %d piece %d: %d corners, colour %d %d %d (%d-%d %d-%d %d-%d)\n", scenes + 1, id, n, c[0] / n, c[1] / n, c[2] / n, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]); }
                for (unsigned i = 0; i < s.n_effects; i++) { const VrEffect &e = ee[i]; float d = 0; for (int k = 0; k < 3; k++) { float a = e.p[0][k] - (k == 1 ? s.foot + 1650 : s.player[k]); d += a * a; } d = std::sqrt(d); if (d < 1500) printf("scene %d effect at %.0f mm: object %x size %.0f %.0f code %x tex %d tpage %x rgb %d %d %d\n", scenes + 1, d, e.object, e.size[0], e.size[1], e.code, e.textured, e.tpage, e.rgb[0][0], e.rgb[0][1], e.rgb[0][2]); } }
            now += 0.029; if (getenv("SKIP_WORLD")) gpu.skipWorld = s.flags & VR_FIRST_PERSON; world.submit(s, gpu, now); rig.scene(s, now); scenes++; for (int k : shots) if (k == scenes) { Tracked keep = t; shoot(std::string(argv[2]) + "_" + std::to_string(k)); t = keep; } } }
    if (shots.empty()) shoot(argv[2]);
    return 0; }
#include <sys/mman.h>
uint8_t *lowAlloc(size_t n) { void *p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0); return (uint8_t *)p; }
