/* What your hands do besides pointing a weapon: changing the magazine, drawing and putting away what hangs on your body, using things from
 * the pouch. Tracking comes in, places for the game's own models and wishes for the game go out. No GL or OpenXR here. */
#pragma once
#include "../vr_shared.h"
#include "vmath.h"
#include <string>
struct M34 { float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}; };        /* row-major 3x4, millimetres, like the game's */
struct HandsIn {
    double now = 0; float dt = 0; const VrScene *s = nullptr; bool active = false, byHand = true, body = true; int main = 1;
    V3 eye; float chest = 0, headYaw = 0, tall = 1;                /* metres, world; chest: where your body faces; tall: your size, 1 = 1.65 m to the eyes */
    bool valid[2] = {false, false}, grip[2] = {false, false}, press[2] = {false, false}; M34 bone[2]; V3 palm[2], speed[2];      /* palm: where the hand really is, also below the floor; press: A or X went down */
};
enum { ON_WORLD, ON_THIGH, ON_OTHER_THIGH, ON_CHEST };              /* Prop.on: what `at` is measured from */
struct Prop { bool show = false; int on = ON_WORLD; M34 at; };
class Hands {
public:
    void update(const HandsIn &in);
    /* for the renderer */
    int model[PROPS] = {}; Prop prop[PROPS]; bool moved[2] = {false, false}; M34 hand[2];      /* moved: draw this hand at `hand`, on what it holds, rather than at the controller */
    /* for the game, taken once per tick */
    int takeMag() { int v = todo[0]; todo[0] = todo[1]; todo[1] = todo[2]; todo[2] = 0; return v; }
    int setWeapon = -2, setItem = -2, useItem = -1; bool magGone = false;
    /* for the buttons */
    bool busy[2] = {false, false}, swallow[2] = {false, false};      /* this squeeze, this A or X is not for the game */
    bool holdsMagazine() const { return state == RAIL || state == HELD; } bool looking = false;
    float buzz[2] = {0, 0}; std::string key, tip; bool urgent = false;      /* urgent: say it even while something else could be said */
    int reloads = 0;                                                /* done by hand so far */
private:
    enum State { SEATED, RAIL, HELD, GONE } state = SEATED; bool fresh = false, pulling = false, was[2] = {false, false}, out = false; float slide = 0, stick = 0, blend = 0; V3 grab; M34 from; double sent = -9, quick = -1; int todo[3] = {}, gun = -1, weapon = -1;
    struct { bool on = false, still = false; M34 at; V3 v; double since = 0; } fall;
    int longSel = 1, beltSel = 2, itemSel = 13, slotNow[2] = {0, 0}, heldItem = -1; bool chose = false; double slotSince[2] = {0, 0}, lastIn[2] = {-9, -9}, gripAt[2] = {-9, -9}, lookSince = 0; bool used[2] = {false, false}, armed = false, wasNear = false; float snap = 0; M34 start; bool pressed[2] = {false, false}; std::string said;
    void ask(int what, double now) { for (int &t : todo) if (!t) { t = what; break; } sent = now; out = what == MAG_OUT; } void drop(const M34 &at, V3 v, double now);
    float atMagazine(const HandsIn &in) const; void magazine(const HandsIn &in, const bool *squeezed); void wear(const HandsIn &in, const bool *squeezed); void falling(const HandsIn &in);
};
const char *weaponName(int w); const char *itemName(int i);
