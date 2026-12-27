/* Turns headset and controller tracking into Snake: where you stand, what you hold, what each button does. No GL or OpenXR here. */
#pragma once
#include "../host_api.h"
#include "../vr_shared.h"
#include "vmath.h"
#include <mutex>
struct Tracked {                                  /* one sample, in the play-space's own coordinates (metres, floor at 0) */
    bool headValid = false; Pose head; bool handValid[2] = {false, false}; Pose grip[2], aim[2]; V3 velocity[2];
    float stickX[2] = {}, stickY[2] = {}, trigger[2] = {}, squeeze[2] = {}; bool touch[2] = {}, stickClick[2] = {}, primary[2] = {}, secondary[2] = {}, menu = false; };
struct RigSettings { bool snapTurn = true; float snapDegrees = 30, turnSpeed = 120; bool leftHanded = false, wristRadar = true, smoothTextures = true, gestures = true, bigScreen = false; float seatedEye = 1.65f, heightOffset = 0, weaponPitch = 0; };
struct RigFrame { bool haveScene = false, firstPerson = false, heldValid = false; Pose worldFromStage; float held[12] = {}; float outside = 0, motion = 0; V3 body; uint32_t flags = 0; };
/* The game's ticks arrive a few milliseconds early or late. Motion is blended along this steadier clock so it does not shake. */
struct TickClock { double at = 0, step = 1 / 30.0; int n = 0;
    double tick(double now) { double d = now - last; last = now; if (n && d > 0.008 && d < 0.1) step += (d - step) * 0.05; double guess = at + step, err = now - guess; if (!n++ || std::fabs(err) > 0.025) at = now; else at = guess + err * 0.12; return at; }
private: double last = 0; };
class Rig {
public:
    RigSettings settings;
    void set(const RigSettings &s, bool startTapped) { std::lock_guard<std::mutex> g(lock); settings = s; start = startTapped; }
    void sample(const Tracked &t, double now);                 /* render thread, every headset frame */
    RigFrame frame(double now);                                /* render thread */
    void input(VrInput &out);                                  /* game thread, start of each game tick */
    void pad(HostPad &out);                                    /* game thread */
    void scene(const VrScene &s, double now);                  /* game thread, end of each game tick */
    void recenter();
    float takePulse(bool &both);                               /* haptic kick, 0..1: weapon hand, or both when hurt */
    int main() const { return settings.leftHanded ? 0 : 1; }
private:
    struct Key { V3 snake, anchor; double time = 0; };
    std::mutex lock; Tracked t; VrScene last{}; bool have = false, fp = false, wantAlign = true; Key a, b;
    float motion = 0, yaw = 0, turnLatch = 0, lift = 0, slowEye = 1.6f, standing = 0, extra = 0; double sampled = 0; bool byBody = false, start = false;
    int crossPulse = 0, circlePulse = 0, selectPulse = 0, cool = 0, readyTicks = 0, readyHold = 0; bool shotQueued = false, pulled = false, fireNow = false; V3 throwBest, thrown, thrownFrom; int throwAge = 0, thrownTicks = 0; bool wasPulled = false;
    float steerYaw = 0, steerPitch = 0; bool steering = false; float pulse = 0, hurt = 0; uint32_t buttons = 0;
    float headHeading() const { return headingOf(rotate(t.head.q, {0, 0, -1})); }
    Pose worldFrom(double now) const; void heldMatrix(const Pose &w, float *m) const; void align(const VrScene &s); void weapons(bool gameplay); void compute(HostPad &o); HostPad held_{};
    /* Snake's controls: in first person, or while looking through a scope. Otherwise the controllers act as a plain gamepad. */
    bool gameplay() const { return have && (last.flags & VR_PLAYER) && (fp || (!settings.bigScreen && last.flags & VR_AIMING && last.weapon >= 3 && last.weapon != 5 && last.weapon != 6 && last.weapon != 7 && last.weapon != 8)); }
};
