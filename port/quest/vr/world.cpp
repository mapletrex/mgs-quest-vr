#include "world.h"
#include <algorithm>
#include <cstring>
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
static const float MM = 0.001f;
static const char *VS = R"(
layout(location=0) in ivec4 a_pos; layout(location=1) in vec2 a_uv; layout(location=2) in uvec4 a_color; layout(location=3) in uint a_layer;
uniform mat4 u_viewProj; uniform vec3 u_eye; uniform sampler2D u_parts; uniform float u_away; out vec2 v_uv; out vec3 v_color; out vec3 v_far; flat out uint v_layer; flat out uint v_flags; flat out float v_keep;
void main() { int i = a_pos.w & 65535; ivec2 at = ivec2((i % 256) * 4, i / 256); vec4 r0 = texelFetch(u_parts, at, 0), r1 = texelFetch(u_parts, at + ivec2(1, 0), 0), r2 = texelFetch(u_parts, at + ivec2(2, 0), 0), x = texelFetch(u_parts, at + ivec2(3, 0), 0);
    vec4 p = vec4(vec3(a_pos.xyz), 1.0); vec3 w = vec3(dot(r0, p), dot(r1, p), dot(r2, p)) * 0.001;
    gl_Position = x.y + x.z * u_away > 0.5 ? vec4(2.0, 2.0, 2.0, 1.0) : u_viewProj * vec4(w, 1.0); gl_Position.z -= clamp(x.x, -2000.0, 2000.0) * 4e-6; v_far = w - u_eye;
    v_uv = a_uv + 0.5; v_color = vec3(a_color.rgb) / 128.0; v_flags = a_color.a; v_layer = a_layer; v_keep = x.w; })";
static const char *VS_FX = R"(
layout(location=0) in vec3 a_pos; layout(location=1) in vec2 a_uv; layout(location=2) in vec4 a_color; layout(location=3) in uint a_layer;
uniform mat4 u_viewProj; uniform vec3 u_eye; out vec2 v_uv; out vec3 v_color; out vec3 v_far; flat out uint v_layer; flat out uint v_flags; flat out float v_keep;
void main() { v_keep = -1.0; gl_Position = u_viewProj * vec4(a_pos, 1.0); v_far = a_pos - u_eye; gl_Position.z -= 0.0006; v_uv = a_uv + 0.5; v_color = a_color.rgb * 255.0 / 128.0; v_flags = uint(a_color.a * 255.0 + 0.5); v_layer = a_layer; })";
/* flags: 1 textured, 2 see-through, 4.. blend rule. Output is premultiplied so one blend state covers three of the PS1's four rules. */
static const char *FS = R"(
in vec2 v_uv; in vec3 v_color; in vec3 v_far; flat in uint v_layer; flat in uint v_flags; flat in float v_keep; layout(location=0) out vec4 o; uniform float u_drain; uniform sampler2DArray u_pages; uniform vec2 u_fog; uniform float u_bright; uniform float u_time; uniform int u_smooth;
void main() { vec3 c = v_color * 0.5; float a = 1.0; bool blend = (v_flags & 2u) != 0u;
    if ((v_flags & 16u) != 0u) {      /* stealth camouflage: the PS1 copied the TV picture; here it is a faint shimmer, brighter at the edges */
        vec3 n = normalize(cross(dFdx(v_far), dFdy(v_far))); float rim = 1.0 - abs(dot(n, normalize(v_far))), wave = 0.5 + 0.5 * sin(v_far.y * 60.0 + u_time * 5.0); float k = 0.05 + 0.30 * rim * rim + 0.05 * wave; o = vec4(vec3(0.42, 0.62, 0.66) * k, k * 0.6); return; }
    if ((v_flags & 1u) != 0u) { vec3 uvw = vec3(v_uv / 256.0, float(v_layer));
        if (blend) { vec4 t = texelFetch(u_pages, ivec3(ivec2(v_uv) & 255, int(v_layer)), 0); if (t.a < 0.25) discard; blend = t.a > 0.75; c = t.rgb * v_color; }
        else { vec4 t;
            if (u_smooth != 0) { vec2 fw = max(fwidth(v_uv), vec2(1e-4)), f = fract(v_uv) - 0.5; vec2 snapped = floor(v_uv) + 0.5 + sign(f) * clamp((abs(f) - 0.5) / min(fw, vec2(1.0)) + 0.5, 0.0, 0.5) * 0.999; t = texture(u_pages, vec3((fw.x > 1.0 || fw.y > 1.0 ? v_uv : snapped) / 256.0, uvw.z)); }
            else t = texelFetch(u_pages, ivec3(ivec2(v_uv) & 255, int(v_layer)), 0);
            if (t.a < 0.5) discard; c = t.rgb / t.a * v_color; } }
    c = min(c, vec3(1.0)) * u_bright * (1.0 - clamp((length(v_far) - u_fog.x) * u_fog.y, 0.0, 1.0)); uint m = (v_flags >> 2) & 3u;
    if (u_drain > 0.0) { float g = dot(c, vec3(0.30, 0.59, 0.11)), keep = v_keep < 0.0 ? smoothstep(1.3, 2.0, c.r / (c.b + 0.03)) : v_keep; c = mix(c, g * vec3(0.60, 0.78, 0.92), u_drain * (1.0 - keep)); if (v_keep > 0.9) c *= 1.0 + 0.35 * u_drain; }      /* the moment somebody sees you: the colour runs out of everything but him */
    if (blend) { if (m == 0u) { c *= 0.5; a = 0.5; } else if (m == 3u) { c *= 0.25; a = 0.0; } else a = 0.0; }
    o = vec4(c, a); })";
static const char *VS_PAD = R"(layout(location=0) in vec3 a_pos; layout(location=1) in vec3 a_normal; layout(location=2) in vec4 a_color; uniform mat4 u_viewProj, u_model; uniform float u_side, u_pull; out vec3 v_c;
void main() { vec3 p = a_pos, n = a_normal; if (a_color.a > 0.5) p.z += 0.006 * u_pull, p.y += 0.007 * u_pull; p.x *= u_side; n.x *= u_side; vec3 w = mat3(u_model) * n; v_c = a_color.rgb * (0.4 + 0.6 * max(dot(normalize(w), normalize(vec3(0.3, 0.9, 0.25))), 0.0)); gl_Position = u_viewProj * u_model * vec4(p, 1.0); })";
static const char *VS_PANEL = R"(uniform mat4 u_viewProj, u_model; uniform vec4 u_uv; uniform vec3 u_size; out vec2 v_uv;
const vec2 K[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 0), vec2(1, 1), vec2(0, 1));
void main() { int i = gl_VertexID / 6; vec2 q = K[gl_VertexID % 6];
    float x = (float(i) + q.x) / 24.0; vec3 p = vec3((x - 0.5) * u_size.x, (0.5 - q.y) * u_size.y, 0.0); if (u_size.z > 0.0) { float a = p.x / u_size.z; p.x = sin(a) * u_size.z; p.z = u_size.z * (1.0 - cos(a)); }
    v_uv = mix(u_uv.xy, u_uv.zw, vec2(x, q.y)); gl_Position = u_viewProj * u_model * vec4(p, 1.0); })";
static const char *FS_PANEL = R"(in vec2 v_uv; layout(location=0) out vec4 o; uniform sampler2D u_tex; uniform float u_alpha; uniform int u_opaque; uniform vec2 u_texSize; uniform vec4 u_dial; uniform vec2 u_turn;    /* dial: the size of the picture, unused, the radius within it, ring */
void main() { vec2 uv = v_uv; float edge = 1.0, rim = 1.0, ahead = 0.0;
    if (u_dial.z > 0.0) { vec2 q = (uv - 0.5) * u_dial.x; float r = length(q); if (r > u_dial.z) discard; edge = smoothstep(u_dial.z, u_dial.z - 1.5, r); if (u_dial.w > 0.5) { edge = smoothstep(u_dial.z - 1.1, u_dial.z - 1.8, r); rim = smoothstep(u_dial.z, u_dial.z - 0.6, r); float up = q.y + u_dial.z - 2.6; ahead = smoothstep(0.0, 0.5, up) * smoothstep(0.35, -0.35, abs(q.x) - up * 0.62) * smoothstep(5.0, 4.5, up); ahead = max(ahead, smoothstep(1.7, 1.1, r)); } q = vec2(-q.x * u_turn.x - q.y * u_turn.y, q.x * u_turn.y - q.y * u_turn.x); uv = q / u_dial.x + 0.5; } if (u_texSize.x > 0.0) { vec2 p = uv * u_texSize, fw = max(fwidth(p), vec2(1e-4)), f = fract(p) - 0.5; p = floor(p) + 0.5 + sign(f) * clamp((abs(f) - 0.5) / min(fw, vec2(1.0)) + 0.5, 0.0, 0.5); uv = p / u_texSize; }
    vec4 c = texture(u_tex, uv); if (u_dial.z > 0.0) { c = vec4(0.01, 0.05, 0.045, 0.8) * (1.0 - c.a) + c; c = mix(vec4(0.1, 0.45, 0.38, 1.0), c, edge); c = mix(c, vec4(0.75, 1.0, 0.92, 1.0), ahead) * rim; } o = u_opaque != 0 ? vec4(c.rgb, 1.0) : c * u_alpha; })";
/* The glass of a rifle scope: the magnified view, the game's own crosshair, a dark edge. */
static const char *FS_LENS = R"(in vec2 v_uv; layout(location=0) out vec4 o; uniform sampler2D u_tex, u_hud; uniform float u_has;
void main() { float r = length(v_uv); if (r > 1.0) discard; vec3 c = texture(u_tex, vec2(v_uv.x, -v_uv.y) * 0.5 + 0.5).rgb; vec2 p = v_uv * 108.0;
    if (min(abs(p.x), abs(p.y)) < 5.0 && u_has > 0.5 && !(u_has > 1.5 && p.y < -8.0)) {      /* the game writes CALL across the upper half */ vec4 h = texture(u_hud, (p + vec2(160.0, 120.0)) / vec2(320.0, 240.0)); c = c * (1.0 - h.a) + h.rgb; }
    c *= 1.0 - smoothstep(0.90, 0.985, r); o = vec4(c, 1.0) * smoothstep(1.0, 0.99, r); })";
/* The pistol's laser. The game drew it a sixteenth as bright as this and ended it after ten metres. Here it keeps the same width before your eyes at any
 * distance, and where it ends sits a dot that never gets too small to see. Not dimmed by fog. */
static const char *VS_BEAM = R"(uniform mat4 u_viewProj; uniform vec3 u_eye, u_a, u_b; uniform float u_dot; out vec2 v_q;
const vec2 K[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 0), vec2(1, 1), vec2(0, 1));
void main() { vec2 q = K[gl_VertexID % 6];
    if (u_dot > 0.5) { vec3 to = u_eye - u_b; float d = length(to); to /= d; vec3 r = normalize(cross(vec3(0.0, 1.0, 0.0), abs(to.y) > 0.98 ? vec3(1.0, 0.0, 0.0) : to)), u = cross(to, r); float w = max(0.020, d * 0.013), k = 1.0 - min(w * 1.6 / d, 0.5);
        v_q = q * 2.0 - 1.0; vec3 p = u_eye + (u_b + (r * v_q.x + u * v_q.y) * w - u_eye) * k; gl_Position = u_viewProj * vec4(p, 1.0); return; }      /* a little nearer and as much smaller: looks the same, and no half of it sinks into the wall */
    float s = (float(gl_VertexID / 6) + q.y) / 24.0; vec3 along = u_b - u_a, p = u_a + along * (s * s * s), to = u_eye - p, side = cross(along, to); float l = length(side), d = length(to);
    v_q = vec2(q.x * 2.0 - 1.0, 0.0); p += (l > 1e-6 ? side / l : vec3(0.0)) * v_q.x * max(0.004, d * 0.0038); gl_Position = u_viewProj * vec4(p, 1.0); gl_Position.z -= 0.0006; })";
static const char *FS_BEAM = R"(in vec2 v_q; uniform float u_dot, u_bright; layout(location=0) out vec4 o;
void main() { float r = length(v_q); if (r >= 1.0) discard; float core, glow; if (u_dot > 0.5) { core = 1.0 - smoothstep(0.20, 0.34, r); glow = pow(1.0 - r, 1.7) * 0.9; } else { core = 1.0 - smoothstep(0.16, 0.44, r); glow = pow(1.0 - r, 2.2) * 0.6; }
    float a = max(core, glow); vec3 c = mix(vec3(1.0, 0.02, 0.01), u_dot > 0.5 ? vec3(1.0, 0.80, 0.74) : vec3(1.0, 0.36, 0.30), core); o = vec4(c * a * u_bright, a * 0.85); })";
static const char *VS_TINT = R"(void main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); })";
static const char *FS_TINT = R"(uniform vec4 u_c; layout(location=0) out vec4 o; void main() { o = u_c; })";
static const char *VS_VIGNETTE = R"(uniform vec4 u_lens; out vec2 v_t; void main() { vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0); v_t = p * u_lens.xy + u_lens.zw; gl_Position = vec4(p, 0.0, 1.0); })";
static const char *FS_VIGNETTE = R"(in vec2 v_t; uniform float u_a; layout(location=0) out vec4 o; void main() { o = vec4(0.0, 0.0, 0.0, smoothstep(0.65, 1.15, length(v_t)) * u_a); })";
/* Somebody has seen you, over there: an arc with a tip, at the edge of what you see. */
static const char *FS_CUE = R"(in vec2 v_t; uniform vec4 u_to; layout(location=0) out vec4 o; void main() { float r = length(v_t); vec2 q = vec2(dot(v_t, u_to.xy), abs(dot(v_t, vec2(-u_to.y, u_to.x)))); if (q.x <= 0.0 || r > 0.9) discard; float a = atan(q.y, q.x);
    float R = 0.60 + 0.015 * u_to.w, arc = smoothstep(0.010, 0.006, abs(r - R)) * smoothstep(0.46, 0.30, a) * smoothstep(0.050, 0.062, a), x = q.x - R - 0.012, tip = smoothstep(0.004, 0.0, max(q.y - (0.034 - x) * 0.80, -x));
    float core = max(arc, tip), glow = (exp(-abs(r - R) * 26.0) * smoothstep(0.52, 0.1, a)) * (0.16 + 0.22 * u_to.w), k = max(core, glow) * u_to.z; o = vec4(mix(vec3(1.0, 0.08, 0.04), vec3(1.0, 0.45, 0.34), core * u_to.w) * k, k * 0.95); })";
static const char *VS_ROOM = R"(uniform mat4 u_viewProj; out vec2 v_p; void main() { vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; v_p = q * 12.0; gl_Position = u_viewProj * vec4(q.x * 12.0, 0.0, q.y * 12.0, 1.0); })";
static const char *FS_ROOM = R"(in vec2 v_p; layout(location=0) out vec4 o; void main() { vec2 g = abs(fract(v_p) - 0.5) / fwidth(v_p); float l = 1.0 - min(min(0.5 / fwidth(v_p.x) - g.x, 0.5 / fwidth(v_p.y) - g.y), 1.0), d = length(v_p); o = vec4(mix(vec3(0.008, 0.012, 0.012), vec3(0.03, 0.10, 0.08), clamp(l, 0.0, 1.0)) * clamp(1.0 - d / 11.0, 0.0, 1.0), 1.0); })";

/* A plain controller for menus and the big screen, in the headset's grip space: the handle runs along Z, buttons face you. */
struct PV { float p[3], n[3], c[4]; };
static void tube(std::vector<PV> &o, V3 a, V3 b, V3 across, float ra, float rb, float flat, V3 colour, float pull = 0) {       /* rounded bar from a to b, with caps */
    V3 d = normalize(b - a), u = normalize(across - d * dot(across, d)), v = cross(d, u); const int N = 14; auto add = [&](V3 p, V3 n) { o.push_back({{p.x, p.y, p.z}, {n.x, n.y, n.z}, {colour.x, colour.y, colour.z, pull}}); };
    for (int i = 0; i < N; i++) { float t0 = i * 6.2831853f / N, t1 = (i + 1) * 6.2831853f / N; auto dir = [&](float t) { return u * std::cos(t) + v * (std::sin(t) * flat); }; V3 n0 = normalize(dir(t0)), n1 = normalize(dir(t1)), a0 = a + dir(t0) * ra, a1 = a + dir(t1) * ra, b0 = b + dir(t0) * rb, b1 = b + dir(t1) * rb;
        add(a0, n0); add(b0, n0); add(b1, n1); add(a0, n0); add(b1, n1); add(a1, n1); add(b, d); add(b0, d); add(b1, d); add(a, d * -1); add(a1, d * -1); add(a0, d * -1); } }
void World::initShared() {
    glGenTextures(1, &array); glBindTexture(GL_TEXTURE_2D_ARRAY, array); glTexStorage3D(GL_TEXTURE_2D_ARRAY, LEVELS, GL_RGBA8, PAGE, PAGE, LAYERS);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4); glGetError(); page.resize(PAGE * PAGE); }
void World::initRender() {
    prog = makeProgram(VS, FS); fxProg = makeProgram(VS_FX, FS); panelProg = makeProgram(VS_PANEL, FS_PANEL); tintProg = makeProgram(VS_TINT, FS_TINT); vignetteProg = makeProgram(VS_VIGNETTE, FS_VIGNETTE); cueProg = makeProgram(VS_VIGNETTE, FS_CUE); roomProg = makeProgram(VS_ROOM, FS_ROOM);
    beamProg = makeProgram(VS_BEAM, FS_BEAM); padProg = makeProgram(VS_PAD, "in vec3 v_c; layout(location=0) out vec4 o; void main() { o = vec4(v_c, 1.0); }");
    partTex = makeTexture(1024, 16, GL_RGBA32F, GL_NEAREST); matrices.assign(1024 * 16 * 4, 0);
    glGenVertexArrays(1, &vao); glBindVertexArray(vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribIPointer(0, 4, GL_SHORT, sizeof(GVert), (void *)0); glVertexAttribPointer(1, 2, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(GVert), (void *)8); glVertexAttribIPointer(2, 4, GL_UNSIGNED_BYTE, sizeof(GVert), (void *)10); glVertexAttribIPointer(3, 1, GL_UNSIGNED_SHORT, sizeof(GVert), (void *)14);
    glGenVertexArrays(1, &fxVao); glBindVertexArray(fxVao); glGenBuffers(1, &fxVbo); glBindBuffer(GL_ARRAY_BUFFER, fxVbo); for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(FxVert), (void *)0); glVertexAttribPointer(1, 2, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(FxVert), (void *)12); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(FxVert), (void *)14); glVertexAttribIPointer(3, 1, GL_UNSIGNED_SHORT, sizeof(FxVert), (void *)18);
    std::vector<PV> h; V3 dark{0.10f, 0.115f, 0.125f}, light{0.20f, 0.225f, 0.24f}, mark{0.25f, 0.85f, 0.68f}, side{1, 0, 0};
    tube(h, {0, 0.004f, 0.055f}, {0, 0, -0.030f}, side, 0.0145f, 0.0165f, 1.12f, dark); tube(h, {0, 0.013f, -0.036f}, {0, -0.007f, -0.044f}, side, 0.0235f, 0.0225f, 1.05f, light);
    tube(h, {-0.008f, 0.0135f, -0.036f}, {-0.008f, 0.025f, -0.031f}, side, 0.0045f, 0.0075f, 1, dark); tube(h, {0.009f, 0.0135f, -0.030f}, {0.009f, 0.0170f, -0.0287f}, side, 0.0045f, 0.0042f, 1, mark); tube(h, {0.0125f, 0.0145f, -0.044f}, {0.0125f, 0.0178f, -0.0427f}, side, 0.0045f, 0.0042f, 1, mark);
    tube(h, {0, -0.010f, -0.034f}, {0, -0.028f, -0.040f}, side, 0.0085f, 0.0060f, 1.2f, dark, 1); tube(h, {-0.0135f, -0.004f, 0.004f}, {-0.0175f, -0.006f, 0.002f}, {0, 0, 1}, 0.0110f, 0.0095f, 0.6f, light);
    padCount = (int)h.size(); glGenVertexArrays(1, &padVao); glBindVertexArray(padVao); glGenBuffers(1, &padVbo); glBindBuffer(GL_ARRAY_BUFFER, padVbo); glBufferData(GL_ARRAY_BUFFER, h.size() * sizeof(PV), h.data(), GL_STATIC_DRAW);
    for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PV), (void *)0); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(PV), (void *)12); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(PV), (void *)24);
    glGenVertexArrays(1, &quadVao); glBindVertexArray(0); }

/* --- textures: each PS1 texture page + palette pair in use becomes one layer with its own mip levels --- */
void World::decode(int layer, uint16_t tp, uint16_t clut, bool stp, Gpu2D &g) {
    int bx = (tp & 15) * 64, by = (tp >> 4 & 1) * 256, depth = tp >> 7 & 3; uint32_t pal[256]; int n = depth == 0 ? 16 : 256, cx = (clut & 63) * 16, cy = clut >> 6 & 511;
    auto rgba = [&](uint16_t c) -> uint32_t { if (!c) return 0; uint32_t r = c & 31, gg = c >> 5 & 31, b = c >> 10 & 31; r = r << 3 | r >> 2; gg = gg << 3 | gg >> 2; b = b << 3 | b >> 2; return r | gg << 8 | b << 16 | (stp && !(c & 0x8000) ? 128u : 255u) << 24; };
    if (depth < 2) for (int i = 0; i < n; i++) pal[i] = rgba(g.shadow[cy][(cx + i) & 1023]);
    for (int y = 0; y < PAGE; y++) { const uint16_t *row = g.shadow[(by + y) & 511]; uint32_t *o = &page[y * PAGE];
        if (depth == 0) for (int x = 0; x < PAGE; x++) o[x] = pal[row[(bx + (x >> 2)) & 1023] >> ((x & 3) * 4) & 15];
        else if (depth == 1) for (int x = 0; x < PAGE; x++) o[x] = pal[row[(bx + (x >> 1)) & 1023] >> ((x & 1) * 8) & 255];
        else for (int x = 0; x < PAGE; x++) o[x] = rgba(row[(bx + x) & 1023]); }
    glBindTexture(GL_TEXTURE_2D_ARRAY, array); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, PAGE, PAGE, 1, GL_RGBA, GL_UNSIGNED_BYTE, page.data()); decodes++;
    if (stp) return;                                          /* see-through surfaces are read exactly, without smaller versions */
    static thread_local std::vector<uint32_t> small; small = page;
    for (int l = 1, w = PAGE / 2; l < LEVELS; l++, w /= 2) {
        for (int y = 0; y < w; y++) for (int x = 0; x < w; x++) { uint32_t a = small[y * 2 * w * 2 + x * 2], b = small[y * 2 * w * 2 + x * 2 + 1], c = small[(y * 2 + 1) * w * 2 + x * 2], d = small[(y * 2 + 1) * w * 2 + x * 2 + 1], o = 0;
            for (int s = 0; s < 32; s += 8) o |= (((a >> s & 255) + (b >> s & 255) + (c >> s & 255) + (d >> s & 255) + 2) >> 2) << s;
            small[y * w + x] = o; }
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, l, 0, 0, layer, w, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, small.data()); } }
int World::layerFor(uint16_t tp, uint16_t clut, bool stp, Gpu2D &g) {
    int depth = tp >> 7 & 3; tp &= 0x19f; if (depth >= 2) clut = 0;
    uint32_t key = tp | (uint32_t)clut << 9 | (uint32_t)stp << 25; auto it = lookup.find(key); int i;
    if (it != lookup.end()) i = it->second;
    else { i = 0; for (int k = 1; k < LAYERS; k++) if (layers[k].used < layers[i].used) i = k;
        if (layers[i].used == clock) return 0;               /* more textures in one view than we can hold */
        if (layers[i].key != ~0u) lookup.erase(layers[i].key);
        layers[i].key = key; layers[i].rev = ~0ull; lookup[key] = i; }
    if (layers[i].used == clock) return i;
    layers[i].used = clock; layersUsed++;
    uint64_t rev = 0; for (int c = 0, n = depth == 0 ? 1 : depth == 1 ? 2 : 4; c < n; c++) rev = rev * 1000003 + g.cellRev[tp >> 4 & 1][((tp & 15) + c) & 15];
    if (depth < 2) { int row = clut >> 6 & 511, col = clut & 63; for (int c = 0; c < (depth ? 16 : 1); c++) rev = rev * 1000003 + g.clutRev[row][(col + c) & 63]; }
    if (rev != layers[i].rev) { layers[i].rev = rev; decode(i, tp, clut, stp, g); }
    return i; }

void World::submit(const VrScene &s, Gpu2D &g, double now) {
    auto f = std::make_shared<Frame>(); f->head = s; f->time = now;
    const VrPart *ps = (const VrPart *)(uintptr_t)s.parts; const VrQuad *q = (const VrQuad *)(uintptr_t)s.quads; const VrEffect *e = (const VrEffect *)(uintptr_t)s.effects;
    f->parts.assign(ps, ps + s.n_parts); f->effects.assign(e, e + s.n_effects); clock++; layersUsed = 0;
    for (unsigned i = 0; i < s.n_parts; i++) { f->index[(uint64_t)ps[i].object << 32 | ps[i].piece] = i; if (ps[i].flags & PART_PLAYER) { if (f->player0 < 0) f->player0 = i; f->playerN = i - f->player0 + 1; } }
    const bool lit = s.flags & VR_FIRST_PERSON && s.gun == VR_SEAT_SOCOM; if (lit) { f->balls.reserve(s.n_quads); f->faces.reserve(s.n_quads * 4); }
    f->verts.reserve(s.n_quads * 4); f->opaque.reserve(s.n_quads * 6);
    const int rows = f->player0 >= 0 && s.n_parts + 2 * HAND_ROWS <= 4096 ? (int)s.n_parts : -1; if (rows >= 0) for (int h = 0; h < 2; h++) for (int i = 0; i < HAND_ROWS; i++) { VrPart p{}; p.object = 1; p.piece = h * HAND_ROWS + i; p.flags = PART_PLAYER | PART_FINGERS; f->parts.push_back(p); }      /* the moving rows of both hands */
    bool fingers[2] = {false, false}; if (rows >= 0) for (unsigned i = 0; i < s.n_quads; i++) if (ps[q[i].owner < s.n_parts ? q[i].owner : 0].flags & PART_PLAYER) for (int h = 0; h < 2; h++) if ((int)ps[q[i].owner < s.n_parts ? q[i].owner : 0].piece == s.arm[h].hand) for (auto &v : q[i].v) if (v.y < -108 && (int)ps[v.part].piece == s.arm[h].hand) fingers[h] = true;      /* some bodies have solid fists: those stay as they are */
    for (unsigned i = 0; i < s.n_quads; i++) { const VrQuad &k = q[i]; bool blend = k.code & 2; const VrPart &part = ps[k.v[0].part]; int hand = -1; bool thumb = false;
        const VrPart &own = ps[k.owner < s.n_parts ? k.owner : 0]; if (own.flags & PART_PLAYER) {                                   /* you wear this body: everything but the head, which your eyes are in */
            int id = (int)own.piece; if (s.arm[1].hand < 0 || id == s.head_piece || id == s.neck) continue;
            bool arm = false; for (auto &a : s.arm) if (id == a.upper || id == a.fore || id == a.hand) arm = true; if (!arm && !showBody) continue;
            if (rows >= 0) for (int h = 0; h < 2; h++) if (id == s.arm[h].hand && fingers[h]) { hand = h; for (auto &v : k.v) if (h ? v.x > 40 : v.x < -31) thumb = true; } }
        if (part.flags & PART_OTHER_HELD) continue; if (part.flags & PART_RIGHT_HAND) f->gun = true;
        bool camo = k.code & 4 && (k.tpage >> 7 & 3) == 2 && (k.tpage & 15) < 10 && !(k.tpage & 16); if (camo) blend = true;      /* textured with the TV picture itself */
        int layer = k.code & 4 && !camo ? layerFor(k.tpage, k.clut, blend, g) : 0; uint32_t at = (uint32_t)f->verts.size(); uint8_t fl = (k.code & 4 ? 1 : 0) | (blend ? 2 : 0) | (k.tpage >> 5 & 3) << 2 | (camo ? 16 : 0);
        for (auto &v : k.v) { uint16_t on = v.part; if (hand >= 0 && (int)ps[v.part].piece == s.arm[hand].hand && ps[v.part].flags & PART_PLAYER) if (int row = handRow(v.x, v.y, v.z, thumb, hand)) on = (uint16_t)(rows + hand * HAND_ROWS + row - 1);
            f->verts.push_back({v.x, v.y, v.z, on, v.u, v.v, v.r, v.g, v.b, fl, (uint16_t)layer}); }
        auto &list = blend ? f->blended : k.flags & PART_BOTH_FACES ? f->opaqueTwoSided : f->opaque;
        for (uint32_t c : {0u, 1u, 2u, 1u, 3u, 2u}) list.push_back(at + c);
        if (lit && !(part.flags & (PART_PLAYER | PART_RIGHT_HAND | PART_PROP)) && (!blend || camo)) {      /* everything a beam can land on, people and their camouflage too */
            V3 w[4], mid; for (int c = 0; c < 4; c++) { const float *m = ps[k.v[c].part].m; float x = k.v[c].x, y = k.v[c].y, z = k.v[c].z; w[c] = {(m[0] * x + m[1] * y + m[2] * z + m[3]) * MM, (m[4] * x + m[5] * y + m[6] * z + m[7]) * MM, (m[8] * x + m[9] * y + m[10] * z + m[11]) * MM}; mid = mid + w[c] * 0.25f; }
            float r = 0; for (V3 &c : w) r = std::max(r, length(c - mid)); f->balls.push_back({mid, k.flags & PART_BOTH_FACES || camo ? -r : r}); f->faces.insert(f->faces.end(), w, w + 4); }
        auto corner = [&](int c) { return V3{(float)k.v[c].x, (float)k.v[c].y, (float)k.v[c].z}; };      /* walls are big flat pieces; guards, chains and railings are not */
        if (!blend && !part.flags && std::min(length(corner(1) - corner(0)), length(corner(2) - corner(0))) > 250) for (int c : {0, 1, 2, 1, 3, 2}) { const float *m = ps[k.v[c].part].m; float x = k.v[c].x, y = k.v[c].y, z = k.v[c].z; f->walls.push_back({(m[0] * x + m[1] * y + m[2] * z + m[3]) * MM, (m[4] * x + m[5] * y + m[6] * z + m[7]) * MM, (m[8] * x + m[9] * y + m[10] * z + m[11]) * MM}); } }
    for (auto &x : f->effects) f->effectLayer.push_back(x.textured ? layerFor(x.tpage, x.clut, x.code & 2, g) : 0);
    GLsync sy = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); glFlush();
    for (int i = 0; i < (int)f->effects.size(); i++) f->effectIndex.emplace(f->effects[i].object, i);
    std::lock_guard<std::mutex> l(lock); if (fence) glDeleteSync(fence); fence = sy; f->still = s.still && !(pending && !pending->still); pending = f; }      /* the world moved in a tick nobody drew: it still has to be shown moving */

/* Snow, sparks, smoke and bullets between two ticks, like the models. What has jumped is a new one in an old place, and stays where it is. */
static void glide(VrEffect &e, const VrEffect &b, float t) {
    if (b.textured != e.textured || b.on_hand || (b.half_width > 0) != (e.half_width > 0) || (b.size[0] != 0) != (e.size[0] != 0)) return; const int n = e.half_width > 0 ? 2 : e.size[0] != 0 ? 1 : 4; float far_ = 0; V3 d[4];
    for (int k = 0; k < n; k++) { d[k] = V3{e.p[k][0] - b.p[k][0], e.p[k][1] - b.p[k][1], e.p[k][2] - b.p[k][2]}; far_ = std::max(far_, length(d[k])); }
    if (far_ > 600) { if (e.half_width <= 0 || far_ > 6000) return; V3 along = normalize(V3{e.p[1][0] - e.p[0][0], e.p[1][1] - e.p[0][1], e.p[1][2] - e.p[0][2]}); for (int k = 0; k < 2; k++) if (std::fabs(dot(d[k], along)) < length(d[k]) * 0.97f) return; }      /* a shot flies along its own line */
    for (int k = 0; k < 4; k++) { if (k < n) for (int c = 0; c < 3; c++) e.p[k][c] = b.p[k][c] + (e.p[k][c] - b.p[k][c]) * t; for (int c = 0; c < 3; c++) e.rgb[k][c] = (uint8_t)(b.rgb[k][c] + (e.rgb[k][c] - b.rgb[k][c]) * t + 0.5f); }
    for (int k = 0; k < 2; k++) { e.size[k] = b.size[k] + (e.size[k] - b.size[k]) * t; e.offset[k] = b.offset[k] + (e.offset[k] - b.offset[k]) * t; } }
/* One rigid piece between two ticks. Jumps (doors, teleports) are not blended: false. */
static bool between(const float *b, const float *a, float t, float *m) {
    float d = 0, w = 0; for (int k = 3; k < 12; k += 4) d += (a[k] - b[k]) * (a[k] - b[k]); for (int k = 0; k < 3; k++) w += a[k] * b[k] + a[4 + k] * b[4 + k] + a[8 + k] * b[8 + k];
    if (d >= 700 * 700 || w <= 1) return false; for (int k = 0; k < 12; k++) m[k] = b[k] + (a[k] - b[k]) * t; return true; }
/* The world took its next step before the last one was fully shown (a shot in stretched time): go on from what is before your eyes, not from where it was heading. */
void World::settle(Frame &f, const Frame &was, float t) {
    for (auto &p : f.parts) { auto it = was.index.find((uint64_t)p.object << 32 | p.piece); float m[12]; if (it != was.index.end() && between(was.parts[it->second].m, p.m, t, m)) memcpy(p.m, m, sizeof m); }
    for (auto &e : f.effects) if (!e.on_hand) { auto it = was.effectIndex.find(e.object); if (it != was.effectIndex.end()) glide(e, was.effects[it->second], t); } }
bool World::begin(double now, const float *held, V3 head, V3 fwd, const BodyDrive &drive) {
    { std::lock_guard<std::mutex> l(lock); if (fence) { glWaitSync(fence, 0, GL_TIMEOUT_IGNORED); }
      if (pending) { if (current) { double d = pending->time - current->time; if (d > 0.012 && d < 0.1) tickStep += (d - tickStep) * 0.1; } const double step = std::max(1, pending->head.ahead) * tickStep;
        /* Every tick a step: blend from the last one over about the time it took. In slow motion one step has to last until the next, and the ticks between only shorten what is left of it. */
        if (pending->still && current) { pending->done = blendAt(pending->time); pending->span = step; } else { if (previous && current->head.ahead > 1) { float t = blendAt(pending->time); if (t < 0.97f) settle(*current, *previous, t); } pending->done = 0; pending->span = pending->head.ahead > 1 ? step : current ? clampf(float(pending->time - current->time), 0.012f, 0.1f) : 0.0333; previous = current; }
        current = pending; pending = nullptr; if (previous && (previous->head.flags & VR_FIRST_PERSON) != (current->head.flags & VR_FIRST_PERSON)) previous = nullptr; } }
    if (!current) return false;
    Frame &c = *current; float dt = clampf(float(now - lastBegin), 0, 0.1f); lastBegin = now; clockTime = (float)std::fmod(now, 1000.0);
        if (uploaded != current) { uploaded = current; glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, c.verts.size() * sizeof(GVert), c.verts.data(), GL_STREAM_DRAW);
        nOpaque = (int)c.opaque.size(); nTwoSided = (int)c.opaqueTwoSided.size(); nBlended = (int)c.blended.size();
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (nOpaque + nTwoSided + nBlended) * 4, nullptr, GL_STREAM_DRAW); glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, nOpaque * 4, c.opaque.data()); glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, nOpaque * 4, nTwoSided * 4, c.opaqueTwoSided.data()); glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, (nOpaque + nTwoSided) * 4, nBlended * 4, c.blended.data()); }
    /* Blend each piece between the last two ticks. Jumps (doors, teleports, new objects) are not blended. */
    const float t = blendAt(now);
    int n = std::min<int>((int)c.parts.size(), 4096);
    for (int i = 0; i < n; i++) { const VrPart &p = c.parts[i]; float *o = &matrices[(i / 256 * 1024 + i % 256 * 4) * 4]; const float *a = p.m; float m[12];
        if (held && p.flags & PART_RIGHT_HAND) a = held;         /* what you hold follows your hand at full headset speed */
        else if (previous && t < 1) { auto it = previous->index.find((uint64_t)p.object << 32 | p.piece);
            if (it != previous->index.end() && between(previous->parts[it->second].m, a, t, m)) a = m; }
        memcpy(o, a, 48); o[12] = (float)p.raise; o[13] = 0; o[14] = p.flags & (PART_PLAYER | PART_RIGHT_HAND | PART_OTHER_HELD | PART_PROP) ? 1 : 0; o[15] = o[14] * 0.6f;
        for (int k = 0; k < c.head.spotters && c.head.flags & VR_MOMENT; k++) if (p.object == c.head.spotter[k].body || p.object == c.head.spotter[k].gun) o[15] = c.head.spotter[k].down ? 0.5f : 1; }
    if (drive.on && c.player0 >= 0 && c.playerN <= 40 && c.player0 + c.playerN <= n) {       /* the body follows you, not the game's animation */
        static float body12[40][12]; auto row = [&](int i) { i += c.player0; return &matrices[(i / 256 * 1024 + i % 256 * 4) * 4]; };
        for (int i = 0; i < c.playerN; i++) memcpy(body12[i], row(i), 48);
        body.solve(c.head, body12, c.playerN, drive, dt); for (int i = 0; i < c.playerN; i++) memcpy(row(i), body12[i], 48); }
    for (int i = 0; i < n; i++) if (c.parts[i].flags & PART_FINGERS) { auto row = [&](int k) { return &matrices[(k / 256 * 1024 + k % 256 * 4) * 4]; }; float *o = row(i); const int h = c.parts[i].piece / HAND_ROWS, hand = c.head.arm[h].hand; o[13] = 0; o[14] = 1; o[15] = 0.6f; if (hand < 0 || c.player0 < 0 || hand >= c.playerN) { o[13] = 1; continue; }
        static float bend[2][HAND_ROWS][12]; if (c.parts[i].piece % HAND_ROWS == 0) bendHand(h, drive.curl[h], drive.thumb[h], drive.on ? drive.asDrawn[h] : 1, bend[h]); const float *a = row(c.player0 + hand), *b = bend[h][c.parts[i].piece % HAND_ROWS]; for (int r = 0; r < 3; r++) for (int q = 0; q < 4; q++) o[r * 4 + q] = a[r * 4] * b[q] + a[r * 4 + 1] * b[4 + q] + a[r * 4 + 2] * b[8 + q] + (q == 3 ? a[r * 4 + 3] : 0); o[12] = row(c.player0 + hand)[12]; }
    /* Things the app places: in the hand, on the rail of a magazine well, or fixed to a piece of the body. */
    for (int i = 0; i < n; i++) if (c.parts[i].flags & PART_PROP) { auto row = [&](int k) { return &matrices[(k / 256 * 1024 + k % 256 * 4) * 4]; }; float *o = row(i); unsigned k = c.parts[i].piece; o[13] = 1; if (!drive.on || !drive.prop || k >= PROPS || !drive.prop[k].show || drive.model[k] != c.head.prop_model[k]) continue;
        const Prop &p = drive.prop[k]; if (p.on == ON_WORLD) { memcpy(o, p.at.m, 48); o[13] = 0; continue; }
        const VrScene &h = c.head; int piece = p.on == ON_CHEST ? h.torso : h.leg[p.on == ON_THIGH ? drive.main : 1 - drive.main].hand < 0 ? -1 : h.leg[p.on == ON_THIGH ? drive.main : 1 - drive.main].upper; if (piece < 0 || c.player0 < 0 || piece >= c.playerN || !showBody) continue;
        const float *a = row(c.player0 + piece), *b = p.at.m; for (int r = 0; r < 3; r++) for (int q = 0; q < 4; q++) o[r * 4 + q] = a[r * 4] * b[q] + a[r * 4 + 1] * b[4 + q] + a[r * 4 + 2] * b[8 + q] + (q == 3 ? a[r * 4 + 3] : 0); o[13] = 0; }
    glBindTexture(GL_TEXTURE_2D, partTex); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); if (n) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1024, (n + 255) / 256, GL_RGBA, GL_FLOAT, matrices.data());
    /* Effects: turn billboards and beams toward the viewer, far to near. */
    V3 up{0, 1, 0}, view = normalize(fwd); struct Item { float d; int i; }; static std::vector<Item> order; order.clear(); static std::vector<FxVert> out, sub; out.clear(); sub.clear();
    for (int i = 0; i < (int)c.effects.size(); i++) { V3 p{c.effects[i].p[0][0] * MM, c.effects[i].p[0][1] * MM, c.effects[i].p[0][2] * MM}; order.push_back({length(p - head), i}); }
    std::sort(order.begin(), order.end(), [](const Item &a, const Item &b) { return a.d > b.d; });
    float follow[12]; if (held) { const float *h = c.head.hand; for (int r = 0; r < 3; r++) { for (int k = 0; k < 3; k++) follow[r * 4 + k] = held[r * 4] * h[k * 4] + held[r * 4 + 1] * h[k * 4 + 1] + held[r * 4 + 2] * h[k * 4 + 2]; follow[r * 4 + 3] = held[r * 4 + 3] - (follow[r * 4] * h[3] + follow[r * 4 + 1] * h[7] + follow[r * 4 + 2] * h[11]); } }
    for (auto &it : order) { VrEffect e = c.effects[it.i]; V3 p[4]; if (previous && t < 1 && !e.on_hand) { auto was = previous->effectIndex.find(e.object); if (was != previous->effectIndex.end()) glide(e, previous->effects[was->second], t); }
        for (int k = 0; k < 4; k++) { const float *q = e.p[k]; p[k] = {q[0] * MM, q[1] * MM, q[2] * MM};
            if (held && e.on_hand) p[k] = {(follow[0] * q[0] + follow[1] * q[1] + follow[2] * q[2] + follow[3]) * MM, (follow[4] * q[0] + follow[5] * q[1] + follow[6] * q[2] + follow[7]) * MM, (follow[8] * q[0] + follow[9] * q[1] + follow[10] * q[2] + follow[11]) * MM}; }
        if (c.head.flags & VR_RIDE && e.half_width <= 0 && e.size[0] == 0) { bool close = false; for (auto &q : p) if (length(q - head) < 0.3f) close = true; V3 mid = (p[0] + p[1] + p[2] + p[3]) * 0.25f; if (close || length(mid - head) < 0.25f) continue; }      /* the rope right in front of your nose */
        if (e.half_width > 0) { V3 along = normalize(p[1] - p[0]), side = normalize(cross(along, head - (p[0] + p[1]) * 0.5f)) * (std::max(e.half_width * MM, it.d * 0.0007f)); V3 a = p[0], b = p[1]; p[0] = a - side; p[1] = b - side; p[2] = a + side; p[3] = b + side; }
        else if (e.size[0] != 0) { V3 to = normalize(head - p[0]); if (std::fabs(to.y) > 0.98f) to = view * -1; V3 right = normalize(cross(up, to)), u = cross(to, right), o = p[0]; float x0 = e.offset[0] * MM, y0 = e.offset[1] * MM, x1 = x0 + e.size[0] * MM, y1 = y0 + e.size[1] * MM;
            p[0] = o + right * x0 - u * y0; p[1] = o + right * x1 - u * y0; p[2] = o + right * x0 - u * y1; p[3] = o + right * x1 - u * y1; }
        bool blend = e.code & 2; int mode = e.textured ? e.tpage >> 5 & 3 : 0; auto &list = blend && mode == 2 ? sub : out; uint8_t fl = (e.textured ? 1 : 0) | (blend ? 2 : 0) | mode << 2;
        for (int k : {0, 1, 2, 1, 3, 2}) list.push_back({p[k].x, p[k].y, p[k].z, e.uv[k][0], e.uv[k][1], e.rgb[k][0], e.rgb[k][1], e.rgb[k][2], fl, c.effectLayer[it.i]}); }
    laserShown = laser && held && c.gun && c.head.gun == VR_SEAT_SOCOM; if (laserShown) { auto on = [&](float y) { return V3{(held[1] * y + held[2] * 32 + held[3]) * MM, (held[5] * y + held[6] * 32 + held[7]) * MM, (held[9] * y + held[10] * 32 + held[11]) * MM}; };      /* where the game has it on the gun */
        const float FAR_ = 80; V3 along = normalize(V3{-held[1], -held[5], -held[9]}); float d = meets(on(-60), along, FAR_);
        if (c.head.beam) { const float *q = c.head.beam_at, *w = c.head.beam_normal; V3 to = V3{q[0], q[1], q[2]} * MM - on(-60), flat = normalize(V3{w[0], w[1], w[2]}); float there = dot(to, along), slope = dot(along, flat), t = std::fabs(slope) > 0.05f ? dot(to, flat) / slope : there; if (t < 0.05f || std::fabs(t - there) > 0.3f + there * 0.3f) t = there;      /* the hand has turned a little since */
            if (t < d - std::max(0.35f, d * 0.05f)) d = std::max(t, 0.05f); }
        laserEnds = d < FAR_; laserFrom = on(-215); laserTo = on(-60) + along * std::max(d, 0.16f); }
    nFx = (int)out.size(); nFxSub = (int)sub.size(); glBindVertexArray(fxVao); glBindBuffer(GL_ARRAY_BUFFER, fxVbo); glBufferData(GL_ARRAY_BUFFER, (nFx + nFxSub) * sizeof(FxVert), nullptr, GL_STREAM_DRAW); glBufferSubData(GL_ARRAY_BUFFER, 0, nFx * sizeof(FxVert), out.data()); glBufferSubData(GL_ARRAY_BUFFER, nFx * sizeof(FxVert), nFxSub * sizeof(FxVert), sub.data()); glBindVertexArray(0);
    return true; }

void World::draw(const EyeView &v, float bright, bool away) {
    M4 vp = v.proj * v.view; const float *m = v.view.m; V3 eye{-(m[0] * m[12] + m[1] * m[13] + m[2] * m[14]), -(m[4] * m[12] + m[5] * m[13] + m[6] * m[14]), -(m[8] * m[12] + m[9] * m[13] + m[10] * m[14])};
    float fogRange = current ? current->head.fog_range : 0, fogStart = fogRange > 0 ? current->head.fog_start : 1e6f; glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE); glFrontFace(GL_CW); glCullFace(GL_BACK); glDisable(GL_BLEND);
    auto use = [&](GLuint p) { glUseProgram(p); glUniformMatrix4fv(uloc(p, "u_viewProj"), 1, GL_FALSE, vp.m); glUniform1i(uloc(p, "u_pages"), 0); glUniform1f(uloc(p, "u_bright"), bright); glUniform3f(uloc(p, "u_eye"), eye.x, eye.y, eye.z); glUniform2f(uloc(p, "u_fog"), fogStart, fogRange > 0 ? 1 / fogRange : 0); glUniform1f(uloc(p, "u_time"), clockTime); glUniform1i(uloc(p, "u_smooth"), smooth ? 1 : 0); glUniform1f(uloc(p, "u_drain"), drain); };
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D_ARRAY, array); use(prog); glUniform1f(uloc(prog, "u_away"), away ? 1 : 0); glUniform1i(uloc(prog, "u_parts"), 1); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, partTex); glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(vao); glEnable(GL_CULL_FACE); if (nOpaque) glDrawElements(GL_TRIANGLES, nOpaque, GL_UNSIGNED_INT, nullptr);
    glDisable(GL_CULL_FACE); if (nTwoSided) glDrawElements(GL_TRIANGLES, nTwoSided, GL_UNSIGNED_INT, (void *)(size_t)(nOpaque * 4));
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); if (nBlended) glDrawElements(GL_TRIANGLES, nBlended, GL_UNSIGNED_INT, (void *)(size_t)((nOpaque + nTwoSided) * 4));
    glDepthMask(GL_FALSE); use(fxProg); glBindVertexArray(fxVao); if (nFx) glDrawArrays(GL_TRIANGLES, 0, nFx);
    if (nFxSub) { glBlendEquation(GL_FUNC_REVERSE_SUBTRACT); glBlendFunc(GL_ONE, GL_ONE); glDrawArrays(GL_TRIANGLES, nFx, nFxSub); glBlendEquation(GL_FUNC_ADD); }
    if (laserShown && !away) { glUseProgram(beamProg); glUniformMatrix4fv(uloc(beamProg, "u_viewProj"), 1, GL_FALSE, vp.m); glUniform3f(uloc(beamProg, "u_eye"), eye.x, eye.y, eye.z); glUniform3f(uloc(beamProg, "u_a"), laserFrom.x, laserFrom.y, laserFrom.z); glUniform3f(uloc(beamProg, "u_b"), laserTo.x, laserTo.y, laserTo.z); glUniform1f(uloc(beamProg, "u_bright"), bright);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glBindVertexArray(quadVao); glUniform1f(uloc(beamProg, "u_dot"), 0); glDrawArrays(GL_TRIANGLES, 0, 144); if (laserEnds) { glUniform1f(uloc(beamProg, "u_dot"), 1); glDrawArrays(GL_TRIANGLES, 0, 6); } }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glBindVertexArray(0); }
void World::drawController(const EyeView &v, const M4 &model, float trigger, bool left) {
    M4 vp = v.proj * v.view; glUseProgram(padProg); glUniformMatrix4fv(uloc(padProg, "u_viewProj"), 1, GL_FALSE, vp.m); glUniformMatrix4fv(uloc(padProg, "u_model"), 1, GL_FALSE, model.m); glUniform1f(uloc(padProg, "u_side"), left ? -1.f : 1.f); glUniform1f(uloc(padProg, "u_pull"), trigger);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glBindVertexArray(padVao); glDrawArrays(GL_TRIANGLES, 0, padCount); glBindVertexArray(0); }
void World::drawPanel(const EyeView &v, const M4 &model, const Panel &p) {
    M4 vp = v.proj * v.view; glUseProgram(panelProg); glUniformMatrix4fv(uloc(panelProg, "u_viewProj"), 1, GL_FALSE, vp.m); glUniformMatrix4fv(uloc(panelProg, "u_model"), 1, GL_FALSE, model.m);
    glUniform4f(uloc(panelProg, "u_uv"), p.u0, p.v0, p.u1, p.v1); glUniform3f(uloc(panelProg, "u_size"), p.w, p.h, p.curve); glUniform1f(uloc(panelProg, "u_alpha"), p.alpha); glUniform1i(uloc(panelProg, "u_opaque"), p.opaque); glUniform2f(uloc(panelProg, "u_texSize"), p.sharpW, p.sharpH); glUniform1i(uloc(panelProg, "u_tex"), 0); glUniform4f(uloc(panelProg, "u_dial"), p.dialN, 0.f, p.dialR, p.ring); glUniform2f(uloc(panelProg, "u_turn"), std::cos(p.turn), std::sin(p.turn));
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, p.tex); glDisable(GL_CULL_FACE); if (p.opaque) { glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND); } else { if (p.onTop) glDisable(GL_DEPTH_TEST); else glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
    glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLES, 0, 144); glBindVertexArray(0); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST); }
void World::drawLens(const EyeView &v, const M4 &model, GLuint scene, GLuint hud, float radius, bool onTop, bool calling) {
    if (!lensProg) lensProg = makeProgram(VS_PANEL, FS_LENS); M4 vp = v.proj * v.view; glUseProgram(lensProg); glUniformMatrix4fv(uloc(lensProg, "u_viewProj"), 1, GL_FALSE, vp.m); glUniformMatrix4fv(uloc(lensProg, "u_model"), 1, GL_FALSE, model.m); glUniform4f(uloc(lensProg, "u_uv"), -1, -1, 1, 1); glUniform3f(uloc(lensProg, "u_size"), 2 * radius, 2 * radius, 0);
    glUniform1i(uloc(lensProg, "u_tex"), 0); glUniform1i(uloc(lensProg, "u_hud"), 1); glUniform1f(uloc(lensProg, "u_has"), !hud ? 0 : calling ? 2 : 1); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, hud); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, scene);
    glDisable(GL_CULL_FACE); if (onTop) glDisable(GL_DEPTH_TEST); else glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLES, 0, 144); glBindVertexArray(0); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST); }
void World::drawTint(int mode, float r, float g, float b, float a) {   /* the PS1's four full-screen blend rules, plus plain darkening (mode 4) */
    glUseProgram(tintProg); glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); float k = mode == 0 ? 0.5f : mode == 3 ? 0.25f : 1;
    if (mode == 0) { glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); a = 0.5f; } else if (mode == 2) { glBlendEquation(GL_FUNC_REVERSE_SUBTRACT); glBlendFunc(GL_ONE, GL_ONE); } else if (mode == 4) glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); else glBlendFunc(GL_ONE, GL_ONE);
    glUniform4f(uloc(tintProg, "u_c"), r * k, g * k, b * k, mode == 0 || mode == 4 ? a : 0); glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0); glBlendEquation(GL_FUNC_ADD); glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); }
void World::drawVignette(const EyeView &v, float amount) {
    glUseProgram(vignetteProg); const float *p = v.proj.m; glUniform4f(uloc(vignetteProg, "u_lens"), 1 / p[0], 1 / p[5], p[8] / p[0], p[9] / p[5]); glUniform1f(uloc(vignetteProg, "u_a"), amount);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0); glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); }
void World::drawCue(const EyeView &v, float x, float y, float alpha, float beat) {
    const float l = std::sqrt(x * x + y * y); if (l < 1e-4f || alpha < 0.01f) return; glUseProgram(cueProg); const float *p = v.proj.m; glUniform4f(uloc(cueProg, "u_lens"), 1 / p[0], 1 / p[5], p[8] / p[0], p[9] / p[5]); glUniform4f(uloc(cueProg, "u_to"), x / l, y / l, alpha, beat);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0); glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); }
void World::drawRoom(const EyeView &v) { M4 vp = v.proj * v.view; glUseProgram(roomProg); glUniformMatrix4fv(uloc(roomProg, "u_viewProj"), 1, GL_FALSE, vp.m); glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); glBindVertexArray(0); }
/* How far a beam gets before it lands on something you can see. */
float World::meets(V3 from, V3 along, float best) const {
    const auto &b = current->balls; const V3 *w = current->faces.data();
    for (size_t i = 0; i < b.size(); i++) { V3 to = b[i].at - from; float r = std::fabs(b[i].r), near_ = dot(to, along); if (near_ < -r || near_ - r > best || dot(to, to) - near_ * near_ > r * r) continue;
        const V3 *q = w + i * 4; for (int k = 0; k < 2; k++) { V3 p0 = q[k], p1 = q[k ? 3 : 1], p2 = q[2], e1 = p1 - p0, e2 = p2 - p0, h = cross(along, e2); float a = dot(e1, h); if (std::fabs(a) < 1e-9f || (b[i].r > 0 && a > 0)) continue;      /* the back of a wall is not there */
            float f = 1 / a; V3 s = from - p0; float u = f * dot(s, h); if (u < 0 || u > 1) continue; V3 x = cross(s, e1); float v = f * dot(along, x); if (v < 0 || u + v > 1) continue; float t = f * dot(e2, x); if (t > 0 && t < best) best = t; } }
    return best; }
bool World::headBlocked(V3 from, V3 to) const {
    if (!current) return false;
    V3 d = to - from; if (length(d) < 0.02f) return false;
    const auto &w = current->walls; for (size_t i = 0; i + 2 < w.size(); i += 3) { V3 e1 = w[i + 1] - w[i], e2 = w[i + 2] - w[i], h = cross(d, e2); float a = dot(e1, h); if (std::fabs(a) < 1e-9f) continue; float f = 1 / a; V3 s = from - w[i]; float u = f * dot(s, h); if (u < 0 || u > 1) continue; V3 q = cross(s, e1); float vv = f * dot(d, q); if (vv < 0 || u + vv > 1) continue; float t = f * dot(e2, q); if (t > 0 && t < 1) return true; }
    return false; }
