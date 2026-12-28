/* The controllers in your hands, from a GLB file (see THIRD_PARTY.md), ready to draw. */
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
    enum { LOWER, UPPER, STICK, TRIGGER, GRIP, MENU, SPOTS }; V3 button[SPOTS]; bool known[SPOTS] = {};      /* where each button is, in the hand's own space */
    V3 low, high;                                              /* its size, metres */
private:
    struct Piece { GLuint vao = 0, vbo = 0, ibo = 0, tex = 0; int count = 0; float colour[4] = {1, 1, 1, 1}; bool blend = false; }; std::vector<Piece> pieces; };
