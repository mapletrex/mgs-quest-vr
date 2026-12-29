/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0: the pixel rules in the
 * fragment shader follow PsyZ's psx.frag.glsl (https://github.com/Xeeynamo/psyz, MPL 2.0). */
#include "gpu2d.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
static const char *VS = R"(
layout(location=0) in ivec2 pos; layout(location=1) in uvec4 tex; layout(location=2) in vec4 color; layout(location=3) in uvec4 twin;
uniform vec4 u_offset; uniform vec2 u_horizontal; uniform vec4 u_target;   /* target: origin x, y, size w, h */
out vec4 v_color; out vec2 v_uv; flat out uvec4 v_info; flat out ivec2 v_page; flat out uvec4 v_twin;
void main() {
    uint word = tex.w; bool polygon = (word & 0x2000u) != 0u;
    vec2 origin = u_offset.xy + (polygon ? u_offset.zw : vec2(0.0));
    float x = (float(pos.x) + origin.x) * u_horizontal.x + u_horizontal.y, y = float(pos.y) + origin.y;
    gl_Position = vec4((x - u_target.x) / u_target.z * 2.0 - 1.0, (y - u_target.y) / u_target.w * 2.0 - 1.0, 0.0, 1.0);
    v_color = color; v_uv = vec2(tex.xy); v_twin = twin;
    uint mode = (word & 0x8000u) != 0u ? 0u : ((word >> 7) & 3u) == 0u ? 4u : ((word >> 7) & 3u) == 1u ? 8u : 16u;
    if (mode != 0u) v_color.rgb *= 2.0;
    v_info = uvec4(mode, tex.z, (word >> 5) & 3u, (word & 0x4000u) != 0u ? 1u : 0u) | uvec4(0u, 0u, 0u, polygon ? 2u : 0u);
    v_page = ivec2(int(word & 15u) * 64, int((word >> 4) & 1u) * 256); })";
static const char *FS_COMMON = R"(
in vec4 v_color; in vec2 v_uv; flat in uvec4 v_info; flat in ivec2 v_page; flat in uvec4 v_twin; layout(location=0) OUT vec4 o_color;
uniform sampler2D u_vram; uniform uvec4 u_flags;   /* force mask, preserve masked, aligned uv, unused */
vec4 at(ivec2 p) { return texelFetch(u_vram, p & ivec2(1023, 511), 0); }
uint word(vec4 c) { uvec4 v = uvec4(c * vec4(31.0, 31.0, 31.0, 1.0) + 0.5); return v.r | v.g << 5 | v.b << 10 | v.a << 15; }
bool shade(out vec3 color, out bool blend) {
    uint mode = v_info.x; vec4 t = vec4(1.0, 1.0, 1.0, 0.0);
    if (mode != 0u) {
        vec2 uv = v_uv + ((v_info.w & 2u) != 0u ? vec2(0.5) : vec2(0.0)); uvec2 p = uvec2(ivec2(floor(uv))) & uvec2(255u); p = (p & v_twin.xy) | v_twin.zw;
        if (mode == 16u) t = at(v_page + ivec2(p));
        else { uint per = 16u / mode, w = word(at(v_page + ivec2(p.x / per, p.y))), i = (w >> ((p.x % per) * mode)) & ((1u << mode) - 1u);
               t = at(ivec2(int(v_info.y % 64u) * 16 + int(i), int(v_info.y / 64u))); }
        if (t == vec4(0.0)) return false; }
    blend = v_color.a < 0.75 && (mode == 0u || t.a > 0.5);
    vec3 c8 = mode == 0u ? v_color.rgb * 255.0 : min(floor(t.rgb * 31.0 + 0.5) * min(floor(v_color.rgb * 127.5 + 0.5), vec3(255.0)) / 16.0, vec3(255.0));
    if ((v_info.w & 1u) != 0u) { const mat4 d = mat4(-4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2); ivec2 q = ivec2(gl_FragCoord.xy) & 3; c8 += d[q.y][q.x]; }
    color = clamp(floor(c8 / 8.0), 0.0, 31.0) / 31.0;
    if (mode != 0u) o_color.a = t.a; else o_color.a = 0.0;
    return true; }
)";
static const char *FS_VRAM = R"(
void main() { vec4 d = DEST; vec3 c; bool blend; if (!shade(c, blend)) discard;
    if (u_flags.y != 0u && d.a > 0.5) discard;
    if (blend) { vec3 f = floor(c * 31.0 + 0.5), b = floor(d.rgb * 31.0 + 0.5); uint m = v_info.z;
        c = (m == 0u ? floor((f + b) / 2.0) : m == 1u ? min(f + b, 31.0) : m == 2u ? max(b - f, 0.0) : min(b + floor(f / 4.0), 31.0)) / 31.0; }
    o_color = vec4(c, u_flags.x != 0u ? 1.0 : o_color.a > 0.5 ? 1.0 : 0.0); })";
static const char *FS_HUD = R"(
void main() { vec3 c; bool blend; if (!shade(c, blend)) discard; uint m = v_info.z; float a = 1.0;
    if (blend) { if (m == 0u) { c *= 0.5; a = 0.5; } else if (m == 1u) a = 0.0; else if (m == 2u) { a = max(c.r, max(c.g, c.b)); c = vec3(0.0); } else { c *= 0.25; a = 0.0; } }
    o_color = vec4(c, a); })";
struct Vtx { int16_t x, y; uint16_t u, v, clut, tpage; uint8_t r, g, b, a; uint32_t twin; };
struct DrawHead { uint32_t vertices, indices; int32_t clip[4]; float offset[8]; uint32_t force, preserve; float scale; uint32_t sampling; };
void Gpu2D::init() {
    vram = makeTexture(W, H, GL_RGBA8, GL_NEAREST); vramFbo = makeTarget(vram); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    copy = makeTexture(W, H, GL_RGBA8, GL_NEAREST); copyFbo = makeTarget(copy); glClear(GL_COLOR_BUFFER_BIT);
    hudWork = makeTexture(HUD_W, HUD_H, GL_RGBA8, GL_LINEAR); hudFbo = makeTarget(hudWork); glClear(GL_COLOR_BUFFER_BIT); glGenFramebuffers(1, &tmpFbo);
    for (auto &p : screen.p) p.tex = makeTexture(640, 480, GL_RGBA8, GL_LINEAR);
    for (auto &p : hud.p) p.tex = makeTexture(HUD_W, HUD_H, GL_RGBA8, GL_LINEAR), p.radar = makeTexture(RADAR_N, RADAR_N, GL_RGBA8, GL_LINEAR);
    radarWork = makeTexture(RADAR_N, RADAR_N, GL_RGBA8, GL_LINEAR); radarFbo = makeTarget(radarWork); glClear(GL_COLOR_BUFFER_BIT);
    /* Headset GPUs can read the pixel they are about to replace. Without that, a copy of video memory is kept up to date instead. */
    const char *ext = (const char *)glGetString(GL_EXTENSIONS); fetch = ext && strstr(ext, "GL_EXT_shader_framebuffer_fetch") && !getenv("VR_NO_FETCH");
    if (fetch) { prog = makeProgram(VS, std::string("#define OUT inout\n#define DEST o_color\n") + FS_COMMON + FS_VRAM, "#extension GL_EXT_shader_framebuffer_fetch : require\n", true); fetch = prog != 0; }
    if (!prog) prog = makeProgram(VS, std::string("#define OUT out\n#define DEST texelFetch(u_vram, ivec2(gl_FragCoord.xy), 0)\n") + FS_COMMON + FS_VRAM);
    hudProg = makeProgram(VS, std::string("#define OUT out\n") + FS_COMMON + FS_HUD);
    glGenVertexArrays(1, &vao); glBindVertexArray(vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribIPointer(0, 2, GL_SHORT, 20, (void *)0); glVertexAttribIPointer(1, 4, GL_UNSIGNED_SHORT, 20, (void *)4); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20, (void *)12); glVertexAttribIPointer(3, 4, GL_UNSIGNED_BYTE, 20, (void *)16);
    glBindVertexArray(0); }
void Gpu2D::dirty(int x, int y, int w, int h) { dx0 = std::min(dx0, x); dy0 = std::min(dy0, y); dx1 = std::max(dx1, x + w); dy1 = std::max(dy1, y + h); }
void Gpu2D::sync(int x, int y, int w, int h) {          /* refresh the copy that shaders read from, if this area changed */
    if (dx1 <= dx0 || dy1 <= dy0 || x >= dx1 || y >= dy1 || x + w <= dx0 || y + h <= dy0) return;
    dx0 = std::max(dx0, 0); dy0 = std::max(dy0, 0); dx1 = std::min(dx1, W); dy1 = std::min(dy1, H); syncs++;
    if (dx1 > dx0 && dy1 > dy0) glCopyImageSubData(vram, GL_TEXTURE_2D, 0, dx0, dy0, 0, copy, GL_TEXTURE_2D, 0, dx0, dy0, 0, dx1 - dx0, dy1 - dy0, 1);
    dx0 = W; dy0 = H; dx1 = dy1 = 0; }
void Gpu2D::touched(int x, int y, int w, int h) {
    for (int r = std::max(y, 0) / 256; r <= std::min(y + h - 1, H - 1) / 256; r++) for (int c = std::max(x, 0) / 64; c <= std::min(x + w - 1, W - 1) / 64; c++) cellRev[r][c]++;
    for (int r = std::max(y, 0); r < std::min(y + h, H); r++) for (int c = std::max(x, 0) / 16; c <= std::min(x + w - 1, W - 1) / 16; c++) clutRev[r][c]++; }
void Gpu2D::upload(const uint8_t *p, unsigned size) {
    int32_t r[4]; memcpy(r, p, 16); p += 16; int x = r[0], y = r[1], w = r[2], h = r[3];
    if (w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > W || y + h > H || size < 16u + (unsigned)w * h * 4) return;
    glBindTexture(GL_TEXTURE_2D, vram); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p);
    glBindTexture(GL_TEXTURE_2D, copy); glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++, p += 4) shadow[y + j][x + i] = p[0] >> 3 | (p[1] >> 3) << 5 | (p[2] >> 3) << 10 | (p[3] ? 0x8000 : 0);
    touched(x, y, w, h); }
void Gpu2D::move(const int32_t *r) {
    int sx = r[0], sy = r[1], w = r[2], h = r[3], x = r[4], y = r[5]; if (w <= 0 || h <= 0 || sx < 0 || sy < 0 || x < 0 || y < 0 || sx + w > W || sy + h > H || x + w > W || y + h > H) return;
    sync(0, 0, W, H); glCopyImageSubData(copy, GL_TEXTURE_2D, 0, sx, sy, 0, vram, GL_TEXTURE_2D, 0, x, y, 0, w, h, 1); dirty(x, y, w, h);
    std::vector<uint16_t> t(w * h); for (int j = 0; j < h; j++) memcpy(&t[j * w], &shadow[sy + j][sx], w * 2);
    for (int j = 0; j < h; j++) memcpy(&shadow[y + j][x], &t[j * w], w * 2);
    touched(x, y, w, h); }
void Gpu2D::clear(const int32_t *r) {
    int x = std::max(r[0], 0), y = std::max(r[1], 0), w = std::min(r[0] + r[2], W) - x, h = std::min(r[1] + r[3], H) - y; if (w <= 0 || h <= 0) return;
    glBindFramebuffer(GL_FRAMEBUFFER, vramFbo); glEnable(GL_SCISSOR_TEST); glScissor(x, y, w, h); glClearColor((r[4] >> 3) / 31.f, (r[5] >> 3) / 31.f, (r[6] >> 3) / 31.f, 0); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST); dirty(x, y, w, h);
    uint16_t v = (r[4] >> 3 & 31) | (r[5] >> 3 & 31) << 5 | (r[6] >> 3 & 31) << 10; for (int j = y; j < y + h; j++) std::fill(&shadow[j][x], &shadow[j][x] + w, v);
    touched(x, y, w, h); }
void Gpu2D::draw(const uint8_t *p, unsigned size) {
    DrawHead h; if (size < sizeof h) return; memcpy(&h, p, sizeof h); if (!h.vertices || !h.indices || size < sizeof h + h.vertices * 20 + h.indices * 2) return;
    const Vtx *v = (const Vtx *)(p + sizeof h); draws++;
    bool own = layer == 1 || layer == 3 || layer == 4, picture = h.clip[0] < 640 && h.clip[1] < 256;
    if (skipWorld && own && picture) return;                                    /* the headset draws the world itself */
    bool toVram = !(skipWorld && picture);
    /* What will the shader read? Texture pages, palettes, and (without fetch) the pixels underneath see-through parts. */
    uint32_t lastPage = ~0u, lastClut = ~0u; bool under = h.preserve != 0;
    for (unsigned i = 0; i < h.vertices; i++) { if (v[i].a < 192) under = true;
        if (v[i].tpage & 0x8000) continue;
        uint32_t pg = v[i].tpage & 0x19f; if (pg != lastPage) { lastPage = pg; int depth = pg >> 7 & 3; sync((pg & 15) * 64, (pg >> 4 & 1) * 256, depth == 0 ? 64 : depth == 1 ? 128 : 256, 256); }
        if ((pg >> 7 & 3) < 2 && v[i].clut != lastClut) { lastClut = v[i].clut; sync((lastClut & 63) * 16, lastClut >> 6 & 511, (pg >> 7 & 3) ? 256 : 16, 1); } }
    if (toVram && under && !fetch) sync(h.clip[0], h.clip[1], h.clip[2], h.clip[3]);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, h.vertices * 20, v, GL_STREAM_DRAW); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, h.indices * 2, v + h.vertices, GL_STREAM_DRAW);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, copy); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    auto run = [&](GLuint pr, float ox, float oy, float w, float hh) { glUseProgram(pr);
        glUniform4f(uloc(pr, "u_offset"), h.offset[0], h.offset[1], h.offset[2], h.offset[3]); glUniform2f(uloc(pr, "u_horizontal"), h.offset[4], h.offset[5]);
        glUniform4f(uloc(pr, "u_target"), ox, oy, w, hh); glUniform4ui(uloc(pr, "u_flags"), h.force, h.preserve, 0, 0); glUniform1i(uloc(pr, "u_vram"), 0);
        glDrawElements(GL_TRIANGLES, h.indices, GL_UNSIGNED_SHORT, nullptr); };
    glEnable(GL_SCISSOR_TEST);
    if (toVram) { glBindFramebuffer(GL_FRAMEBUFFER, vramFbo); glViewport(0, 0, W, H); glDisable(GL_BLEND); glScissor(h.clip[0], h.clip[1], h.clip[2], h.clip[3]); run(prog, 0, 0, W, H); dirty(h.clip[0], h.clip[1], h.clip[2], h.clip[3]); }
    float base = h.offset[0] >= 320 ? 320 : 0;
    bool bars = false;
    /* A flat, see-through sheet over the whole picture is a fade: in the headset it must cover everything you see. */
    if (h.vertices == 4 && (v[0].tpage & 0x8000) && v[0].a < 192) { int x0 = 9999, y0 = 9999, x1 = -9999, y1 = -9999; for (int i = 0; i < 4; i++) { x0 = std::min<int>(x0, v[i].x); x1 = std::max<int>(x1, v[i].x); y0 = std::min<int>(y0, v[i].y); y1 = std::max<int>(y1, v[i].y); }
        if (x1 - x0 >= 300 && y1 - y0 >= 200) { fadeNow = (uint32_t)((v[0].tpage >> 5 & 3) + 1) << 24 | v[0].r << 16 | v[0].g << 8 | v[0].b; glDisable(GL_SCISSOR_TEST); return; }
        if (x0 <= 0 && x1 >= 320 && y1 - y0 <= 60 && (y0 <= 0 || y1 >= 224) && layer == 0) bars = true; }        /* the black bars above and below a scene: they belong to the big screen */
    if (inRadar && layer == 0) { const int k = RADAR_SCALE, x0 = RADAR_X - RADAR_R, y0 = RADAR_Y - RADAR_R; glBindFramebuffer(GL_FRAMEBUFFER, radarFbo); glViewport(-x0 * k, -y0 * k, 320 * k, 240 * k); glScissor(((int)h.clip[0] - (int)base - x0) * k, ((int)h.clip[1] - y0) * k, h.clip[2] * k, h.clip[3] * k);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); run(hudProg, base, 0, 320, 240); glDisable(GL_BLEND); hudDrawn = true; }
    else if ((layer == 0 && !bars) || layer == 5) { glBindFramebuffer(GL_FRAMEBUFFER, hudFbo); glViewport(0, 0, HUD_W, HUD_H); glScissor(std::max(0.f, h.clip[0] - base) * HUD_SCALE, h.clip[1] * HUD_SCALE, h.clip[2] * HUD_SCALE, h.clip[3] * HUD_SCALE);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); run(hudProg, base, 0, 320, 240); glDisable(GL_BLEND); hudDrawn = true; }
    glDisable(GL_SCISSOR_TEST); }
bool Gpu2D::latest(Ring &r, std::atomic<int> &n, Picture &out) { std::lock_guard<std::mutex> g(lock); int i = n.load(); if (i < 0) return false; if (r.p[i].fence) { glWaitSync(r.p[i].fence, 0, GL_TIMEOUT_IGNORED); } out = r.p[i]; return true; }
static float clampShape(float s) { return std::min(std::max(s, 0.5f), 1.f); }
void Gpu2D::frame(const uint32_t *f) {
    frames++; int w = std::min<int>(f[3], 640), h = std::min<int>(f[4], 480);
    auto publish = [&](Ring &r, std::atomic<int> &n, auto fill) { int i = r.next; { std::lock_guard<std::mutex> g(lock); if (r.p[i].fence) glDeleteSync(r.p[i].fence); r.p[i].fence = nullptr; }
        fill(r.p[i]); GLsync s = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); glFlush(); std::lock_guard<std::mutex> g(lock); r.p[i].fence = s; n = i; r.next = (i + 1) % 3; };
    if (!skipWorld) publish(screen, screenNew, [&](Picture &p) { p.w = w; p.h = h; p.on = f[0] != 0; p.shape = f[5] && f[6] ? clampShape((float)f[6] / f[5]) : 0.75f; if (w > 0 && h > 0 && f[1] + w <= (unsigned)W && f[2] + h <= (unsigned)H) glCopyImageSubData(vram, GL_TEXTURE_2D, 0, f[1], f[2], 0, p.tex, GL_TEXTURE_2D, 0, 0, 0, 0, w, h, 1); });
    if (hudDrawn) { publish(hud, hudNew, [&](Picture &p) { p.w = HUD_W; p.h = HUD_H; p.on = true; p.radarKind = radarKind; if (radarKind) glCopyImageSubData(radarWork, GL_TEXTURE_2D, 0, 0, 0, 0, p.radar, GL_TEXTURE_2D, 0, 0, 0, 0, RADAR_N, RADAR_N, 1); glCopyImageSubData(hudWork, GL_TEXTURE_2D, 0, 0, 0, 0, p.tex, GL_TEXTURE_2D, 0, 0, 0, 0, HUD_W, HUD_H, 1); }); hudDrawn = false; } }
void Gpu2D::commands(const void *data, unsigned size) {
    const uint8_t *p = (const uint8_t *)data, *end = p + size;
    while (p + 8 <= end) { uint32_t n, op; memcpy(&n, p, 4); memcpy(&op, p + 4, 4); p += 8; if (n > (size_t)(end - p)) { vrLog("truncated command %u", op); return; }
        int32_t a[16] = {}; memcpy(a, p, std::min<size_t>(n, sizeof a));
        switch (op) {
        case 2: draw(p, n); break;
        case 3: upload(p, n); break;
        case 4: move(a); break;
        case 5: { int w = a[2], h = a[3]; size_t at = replies.size(); if (w <= 0 || h <= 0 || w > W || h > H) break; replies.resize(at + w * h * 4);
            if (a[0] >= 768 && a[1] >= 196 && a[0] + w <= 1024 && a[1] + h <= 256) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { uint16_t c = shadow[a[1] + j][a[0] + i]; uint8_t *o = &replies[at + (j * w + i) * 4]; o[0] = (c & 31) << 3; o[1] = (c >> 5 & 31) << 3; o[2] = (c >> 10 & 31) << 3; o[3] = c & 0x8000 ? 255 : 0; } break; }      /* palettes: nothing is ever drawn there, so no need to wait for the graphics chip */ glBindFramebuffer(GL_FRAMEBUFFER, vramFbo); glPixelStorei(GL_PACK_ALIGNMENT, 4); glReadPixels(a[0], a[1], w, h, GL_RGBA, GL_UNSIGNED_BYTE, &replies[at]); break; }
        case 7: frame((const uint32_t *)a); break;
        case 8: clear(a); break;
        case 100: layer = a[0]; if (layer == 1) { fade = fadeNow; fadeNow = 0; radarKind = 0; inRadar = false; glBindFramebuffer(GL_FRAMEBUFFER, hudFbo); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); hudDrawn = true; } break;
        case 101: inRadar = !(a[0] & 0x20); if (inRadar) { radarKind = a[0] & 0x40 ? 2 : 1; glBindFramebuffer(GL_FRAMEBUFFER, radarFbo); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); } break;
        default: break; }
        p += n; } }
unsigned Gpu2D::reply(unsigned op, void *out, unsigned size, unsigned buttons) {
    if (out) memset(out, 0, size);
    if (op == 1) { uint32_t v[7] = {15, 35, 29, 1, 2, 3, 4}; memcpy(out, v, std::min<size_t>(size, sizeof v)); }
    else if (op == 5) { memcpy(out, replies.data(), std::min<size_t>(size, replies.size())); replies.clear(); }
    else if (op >= 26 && op <= 31) { uint32_t one = 1; memcpy(out, &one, 4); }
    return buttons; }
