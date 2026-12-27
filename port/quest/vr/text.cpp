#include "text.h"
#include "font.inc"
#include <cstring>
static const int GW = 24, GH = 48, COLS = 16, AW = GW * COLS, AH = GH * 6 + 8;
void TextPanel::init(int width, int height) {
    w = width; h = height; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexStorage2D(GL_TEXTURE_2D, 4, GL_RGBA8, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); fbo = makeTarget(tex);
    static GLuint shared = 0; if (!shared) { std::vector<uint8_t> px(AW * AH);
        for (int c = 0; c < 95; c++) for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) if (FONT[(c * GH + y) * 3 + x / 8] >> (x & 7) & 1) px[(c / COLS * GH + y) * AW + c % COLS * GW + x] = 255;
        for (int y = AH - 8; y < AH; y++) memset(&px[y * AW], 255, AW);                          /* solid strip for boxes */
        glGenTextures(1, &shared); glBindTexture(GL_TEXTURE_2D, shared); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, AW, AH, 0, GL_RED, GL_UNSIGNED_BYTE, px.data()); glGenerateMipmap(GL_TEXTURE_2D); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 2); }
    font = shared;
    prog = makeProgram("layout(location=0) in vec2 a_p; layout(location=1) in vec2 a_uv; layout(location=2) in vec4 a_c; uniform vec2 u_size; out vec2 v_uv; out vec4 v_c; void main() { v_uv = a_uv; v_c = a_c; gl_Position = vec4(a_p / u_size * 2.0 - 1.0, 0.0, 1.0); }",
                       "in vec2 v_uv; in vec4 v_c; uniform sampler2D u_font; layout(location=0) out vec4 o; void main() { float a = texture(u_font, v_uv).r * v_c.a; o = vec4(v_c.rgb * a, a); }");
    glGenVertexArrays(1, &vao); glBindVertexArray(vao); glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo); for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void *)8); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(V), (void *)16); glBindVertexArray(0); }
void TextPanel::begin(float r, float g, float b, float a) { verts.clear(); back[0] = r * a; back[1] = g * a; back[2] = b * a; back[3] = a; }
void TextPanel::quad(float x, float y, float qw, float qh, float u0, float v0, float u1, float v1, uint32_t c, float a) {
    float r = (c >> 16 & 255) / 255.f, g = (c >> 8 & 255) / 255.f, b = (c & 255) / 255.f; V q[4] = {{x, y, u0, v0, r, g, b, a}, {x + qw, y, u1, v0, r, g, b, a}, {x, y + qh, u0, v1, r, g, b, a}, {x + qw, y + qh, u1, v1, r, g, b, a}}; for (int i : {0, 1, 2, 1, 3, 2}) verts.push_back(q[i]); }
void TextPanel::text(float x, float y, float size, uint32_t rgb, const std::string &s) {
    for (unsigned char ch : s) { int c = ch < 32 || ch > 126 ? '?' - 32 : ch - 32; if (c) quad(x, y, size * 0.5f, size, float(c % COLS * GW) / AW, float(c / COLS * GH) / AH, float((c % COLS + 1) * GW) / AW, float((c / COLS + 1) * GH) / AH, rgb, 1); x += size * 0.5f; } }
void TextPanel::box(float x, float y, float bw, float bh, uint32_t rgb, float a) { float v = (AH - 4.f) / AH; quad(x, y, bw, bh, 0.5f, v, 0.5f, v, rgb, a); }
void TextPanel::end() {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glClearColor(back[0], back[1], back[2], back[3]); glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(prog); glUniform2f(uloc(prog, "u_size"), (float)w, (float)h); glUniform1i(uloc(prog, "u_font"), 0); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, font); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(V), verts.data(), GL_STREAM_DRAW); glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size()); glBindVertexArray(0); glDisable(GL_BLEND); glBindTexture(GL_TEXTURE_2D, tex); glGenerateMipmap(GL_TEXTURE_2D); }
