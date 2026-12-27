/* Plain text on a see-through panel, for messages, button hints and the options menu. */
#pragma once
#include "gl_util.h"
#include <string>
#include <vector>
class TextPanel {
public:
    void init(int w, int h);                                    /* render context */
    void begin(float r, float g, float b, float a);             /* clears to a background colour */
    void text(float x, float y, float size, uint32_t rgb, const std::string &s);      /* size = line height in pixels */
    void box(float x, float y, float w, float h, uint32_t rgb, float a);
    void end();
    float width(float size, const std::string &s) const { return s.size() * size * 0.5f; }
    GLuint tex = 0; int w = 0, h = 0;
private:
    struct V { float x, y, u, v, r, g, b, a; }; std::vector<V> verts; float back[4] = {}; GLuint fbo = 0, prog = 0, vao = 0, vbo = 0, font = 0;
    void quad(float x, float y, float qw, float qh, float u0, float v0, float u1, float v1, uint32_t rgb, float a);
};
