/* Puts it all together for one headset frame: first person world, or the big screen, plus hands and panels. */
#pragma once
#include "controller.h"
#include "gpu2d.h"
#include "guide.h"
#include "rig.h"
#include "world.h"
#include "text.h"
class Viewer {
public:
    static constexpr float RX = 269, RY = 42, RW = 39, RH = 31;      /* the game's radar: centre and half size, in PS1 pixels */
    void init(Gpu2D *g, World *w, Rig *r) { gpu = g; world = w; rig = r; }
    void initText();                                          /* render context */
    void begin(double now, const Tracked &t);
    void eye(const Pose &eyeInStage, const Fov &fov);         /* target framebuffer and viewport already set */
    void drawPad(const EyeView &v, int h);
    void recenter() { placed = false; }
    TextPanel *front = nullptr;                               /* message or options panel */
    bool vignette = false, gameRunning = true, optionsOpen = false, prompts = true; int labels = 2;      /* labels beside the controllers: 0 off, 1 when looked at, 2 always */
    Guide guide; ControllerModel pad[2];                      /* 0 left, 1 right */
    bool firstPerson() const { return f.firstPerson && haveWorld; }
private:
    Gpu2D *gpu = nullptr; World *world = nullptr; Rig *rig = nullptr; RigFrame f; Tracked t; Gpu2D::Picture screen, hud; bool haveScreen = false, haveHud = false, haveWorld = false, placed = false, wasFirst = false, following = false;
    TextPanel label[2], prompt, tags; void drawTags(const EyeView &v, int h); std::vector<Hint> labelText[2]; Hint promptText; std::string titleText; float labelAlpha[2] = {}, promptAlpha = 0; bool textReady = false; void paint(); Pose besideHand(int h) const;
    Pose theatre, panel, menuAt; bool menuShown = false; GLuint lensTex = 0, lensDepth = 0, lensFbo = 0; float lensNear = 0; Pose lensAt; void lens(); float dark = 0, change = 0, insideFor = 0, glassFor = 0; double last = 0;
};
