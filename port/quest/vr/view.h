/* Puts it all together for one headset frame: first person world, or the big screen, plus hands and panels. */
#pragma once
#include "gpu2d.h"
#include "rig.h"
#include "world.h"
#include "text.h"
class Viewer {
public:
    static constexpr float RX = 269, RY = 42, RW = 39, RH = 31;      /* the game's radar: centre and half size, in PS1 pixels */
    void init(Gpu2D *g, World *w, Rig *r) { gpu = g; world = w; rig = r; }
    void begin(double now, const Tracked &t);
    void eye(const Pose &eyeInStage, const Fov &fov);         /* target framebuffer and viewport already set */
    void recenter() { placed = false; }
    TextPanel *front = nullptr, *hints = nullptr;            /* front: message or options panel; hints: under the big screen */
    bool vignette = true, gameRunning = true;
    bool firstPerson() const { return f.firstPerson && haveWorld; }
private:
    Gpu2D *gpu = nullptr; World *world = nullptr; Rig *rig = nullptr; RigFrame f; Tracked t; Gpu2D::Picture screen, hud; bool haveScreen = false, haveHud = false, haveWorld = false, placed = false, wasFirst = false, following = false;
    Pose theatre, panel, menuAt; bool menuShown = false; float dark = 0, change = 0; double last = 0;
};
