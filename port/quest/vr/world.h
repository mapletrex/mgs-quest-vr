/* Draws the game's live 3D scene for each eye. Scenes arrive 30 times a second from the game thread;
 * the headset asks for 72 or more, so models are blended between the last two scenes. */
#pragma once
#include "../vr_shared.h"
#include "body.h"
#include "gpu2d.h"
#include "vmath.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>
struct EyeView { M4 view, proj; };
struct Panel { GLuint tex = 0; float u0 = 0, v0 = 0, u1 = 1, v1 = 1, w = 1, h = 1, curve = 0, alpha = 1; bool opaque = false, onTop = false; float sharpW = 0, sharpH = 0; float dialN = 0, dialR = 0, turn = 0, ring = 0; };
class World {
public:
    static constexpr int LAYERS = 320, PAGE = 256, LEVELS = 4;
    void initShared();                                                     /* either context; once */
    void initRender();                                                     /* render context */
    void submit(const VrScene &s, Gpu2D &gpu, double now);                 /* game thread */
    /* Everything below belongs to the render thread. held: matrix for the item in the right hand, or null. */
    bool begin(double now, const float *held, V3 headWorld, V3 headForward, const BodyDrive &drive);
    void draw(const EyeView &v, float brightness, bool away = false);      /* away: without your own body and what you hold */
    void drawController(const EyeView &v, const M4 &model, float trigger, bool left);      /* menus and big screen */
    std::atomic<bool> showBody{true}; Body body; bool laser = false;       /* the beam of the pistol: from the gun in your hand to whatever it meets */
    void drawPanel(const EyeView &v, const M4 &model, const Panel &p);
    void drawLens(const EyeView &v, const M4 &model, GLuint scene, GLuint hud, float radius, bool onTop, bool calling);
    void drawTint(int mode, float r, float g, float b, float a);
    void drawVignette(const EyeView &v, float amount);
    void drawCue(const EyeView &v, float x, float y, float alpha, float beat);      /* a red arc at the edge of what you see, toward (x, y) */
    void drawRoom(const EyeView &v);
    V3 laserFrom, laserTo; bool laserShown = false, laserEnds = false;     /* where it was drawn this frame; ends: it meets something */
    float meets(V3 from, V3 along, float far_) const;                      /* how far a beam gets, metres */
    bool headBlocked(V3 from, V3 to) const;                                /* is there a wall between two points? (metres) */
    bool shownAt(uint32_t object, uint32_t piece, V3 &out) const { if (!current) return false; auto it = current->index.find((uint64_t)object << 32 | piece); if (it == current->index.end()) return false; const float *m = &matrices[(it->second / 256 * 1024 + it->second % 256 * 4) * 4]; out = {m[3], m[7], m[11]}; return true; }      /* for tests: where a piece was drawn, mm */
    unsigned layersUsed = 0, decodes = 0; bool smooth = true; float bright = 1, drain = 0;      /* drain: how far the colours are gone, 0..1 */
private:
    struct GVert { int16_t x, y, z; uint16_t part; uint8_t u, v, r, g, b, flags; uint16_t layer; };
    struct FxVert { float x, y, z; uint8_t u, v, r, g, b, flags; uint16_t layer; };
    struct Frame { VrScene head; double time, span = 0.0333; float done = 0; bool still = false; std::unordered_map<uint32_t, int> effectIndex; std::vector<VrPart> parts; std::vector<GVert> verts; std::vector<uint32_t> opaque, opaqueTwoSided, blended; std::vector<VrEffect> effects; std::vector<uint16_t> effectLayer; std::vector<V3> walls; struct Ball { V3 at; float r; }; std::vector<Ball> balls; std::vector<V3> faces; bool gun = false; int player0 = -1, playerN = 0; std::unordered_map<uint64_t, int> index; };
    static void settle(Frame &f, const Frame &was, float t);
    float blendAt(double now) const { return !previous ? 1.f : current->done + (1 - current->done) * clampf(float((now - current->time) / current->span), 0, 1); }
    struct Layer { uint32_t key = ~0u, used = 0; uint64_t rev = ~0ull; };
    int layerFor(uint16_t tpage, uint16_t clut, bool stp, Gpu2D &gpu); void decode(int layer, uint16_t tpage, uint16_t clut, bool stp, Gpu2D &gpu);
    std::shared_ptr<Frame> pending, previous, current, uploaded; std::mutex lock; GLsync fence = nullptr;
    GLuint array = 0, prog = 0, fxProg = 0, padProg = 0, panelProg = 0, tintProg = 0, vignetteProg = 0, cueProg = 0, roomProg = 0, lensProg = 0, beamProg = 0, vao = 0, vbo = 0, ibo = 0, fxVao = 0, fxVbo = 0, padVao = 0, padVbo = 0, quadVao = 0, partTex = 0;
    Layer layers[LAYERS]; std::unordered_map<uint32_t, int> lookup; uint32_t clock = 0; std::vector<uint32_t> page; int padCount = 0;
    int nOpaque = 0, nTwoSided = 0, nBlended = 0, nFx = 0, nFxSub = 0; std::vector<float> matrices; double lastBegin = 0, tickStep = 0.0333; float clockTime = 0;
};
