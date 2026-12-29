/* The PS1's 2D side: video memory, sprites and polygons drawn into it, and the picture sent to the TV.
 * Runs on the game thread with its own GL context, sharing textures with the headset renderer. */
#pragma once
#include "gl_util.h"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>
class Gpu2D {
public:
    static constexpr int W = 1024, H = 512, HUD_SCALE = 3, HUD_W = 320 * HUD_SCALE, HUD_H = 240 * HUD_SCALE, RADAR_X = 269, RADAR_Y = 42, RADAR_R = 36, RADAR_SCALE = 6, RADAR_N = 2 * RADAR_R * RADAR_SCALE;      /* the game keeps its radar around this point, in its 320 x 240 */
   
    struct Picture { GLuint tex = 0; GLsync fence = nullptr; int w = 320, h = 240; bool on = false; float shape = 0.75f; GLuint radar = 0; int radarKind = 0; };      /* the radar on a picture of its own; kind 0: none now, 1: a sign, 2: the map */
    void init();
    void commands(const void *data, unsigned size);
    unsigned reply(unsigned op, void *out, unsigned size, unsigned buttons);
    uint16_t shadow[H][W] = {};                 /* what was uploaded, in the PS1's own pixel format */
    uint32_t cellRev[2][16] = {}, clutRev[H][W / 16] = {};
    /* newest finished pictures, safe to call from the render thread */
    bool latestScreen(Picture &out) { return latest(screen, screenNew, out); }
    bool latestHud(Picture &out) { return latest(hud, hudNew, out); }
    std::atomic<uint32_t> fade{0};              /* full-screen tint requested by the game: mode<<24 | rgb */
    bool skipWorld = false;                     /* first person: only the status display is needed */
    unsigned frames = 0, draws = 0, syncs = 0;
private:
    struct Ring { Picture p[3]; int next = 0; };
    bool latest(Ring &r, std::atomic<int> &n, Picture &out);
    void draw(const uint8_t *p, unsigned size); void upload(const uint8_t *p, unsigned size); void move(const int32_t *r); void clear(const int32_t *r); void frame(const uint32_t *f);
    void sync(int x, int y, int w, int h); void dirty(int x, int y, int w, int h); void touched(int x, int y, int w, int h);
    GLuint vram = 0, vramFbo = 0, copy = 0, copyFbo = 0, prog = 0, hudProg = 0, vao = 0, vbo = 0, ibo = 0; Ring screen, hud; GLuint hudWork = 0, hudFbo = 0, tmpFbo = 0;
    std::atomic<int> screenNew{-1}, hudNew{-1}; std::mutex lock; int layer = 3; bool hudDrawn = false, fetch = false; uint32_t fadeNow = 0; int radarKind = 0; bool inRadar = false; GLuint radarWork = 0, radarFbo = 0;
    int dx0 = W, dy0 = H, dx1 = 0, dy1 = 0; std::vector<uint8_t> replies;
};
