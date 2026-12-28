/* The headset's own picture of the controllers in your hands (a GLB file it hands to the app), ready to draw. */
#pragma once
#include "gl_util.h"
#include "vmath.h"
#include <vector>
struct Lit { M4 viewProj, model; };
class ControllerModel {
public:
    bool load(const void *glb, size_t size);                   /* render context; false: file not understood */
    void draw(const Lit &at) const;
    bool ready() const { return !pieces.empty(); }
    V3 low, high;                                              /* its size, metres */
private:
    struct Piece { GLuint vao = 0, vbo = 0, ibo = 0, tex = 0; int count = 0; float colour[4] = {1, 1, 1, 1}; bool blend = false; }; std::vector<Piece> pieces; };
