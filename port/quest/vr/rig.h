/* Turns headset and controller tracking into Snake: where you stand, what you hold, what each button does. No GL or OpenXR here. */
#pragma once
#include "../host_api.h"
#include "../vr_shared.h"
#include "hands.h"
#include "vmath.h"
#include <mutex>
struct Tracked {                                  /* one sample, in the play-space's own coordinates (metres, floor at 0); hands: 0 left, 1 right */
    bool headValid = false; Pose head; bool handValid[2] = {false, false}; Pose grip[2], aim[2]; V3 velocity[2];
    float stickX[2] = {}, stickY[2] = {}, trigger[2] = {}, squeeze[2] = {}; bool touch[2] = {}, stickClick[2] = {}, primary[2] = {}, secondary[2] = {}, menu = false;
    bool bare[2] = {false, false}, pinch[2] = {false, false}; float curl[2] = {}, thumb[2] = {}; };      /* bare: no controller, the hand itself is seen; curl, thumb: 0 open, 1 closed; pinch: thumb and forefinger meet */
enum { RADAR_RIGHT, RADAR_LEFT, RADAR_WRIST, RADAR_PANEL, RADAR_PLACES };      /* in the corner of your eye, on the wrist, with the rest of the display */
struct RigSettings { bool snapTurn = true; float snapDegrees = 30, turnSpeed = 120; bool leftHanded = false, smoothTextures = true, gestures = true, bigScreen = false, moveByHand = false, secondPort = false; float seatedEye = 1.65f, heightOffset = 0, weaponPitch = 0, handPitch = 0, speed = 1, handLift = 0; bool originalWalk = false, reloadByHand = true, bodyGear = true, rideInside = true, scopeByHand = true, laserAlways = true, allContacts = true, slowMotion = true, stretchMoment = true, bareHands = true; int radarAt = RADAR_RIGHT, radarSize = 1; };
struct RigFrame { bool bare = false, guard = false; float jam = 0; int duel = 0; bool haveScene = false, firstPerson = false, heldValid = false; Pose worldFromStage; float held[12] = {}; bool boneValid[2] = {false, false}; M34 bone[2]; float outside = 0, motion = 0, headYaw = 0, handShift[2] = {0, 0}; V3 body, travel; uint32_t flags = 0, ask = 0; bool weaponsOpen = false, itemsOpen = false, scope = false; int limited = 0; float thick = 50, eyeAbove = 0, foot = 0; int stance = 0, bodyStance = 0, weapon = -1, item = -1, ammo = 0; float chest = 0; Prop prop[PROPS]; int model[PROPS] = {}, gun = -1, reloads = 0; const char *tipKey = nullptr, *tip = nullptr; bool handsBusy = false, carries = false, pouch = false, glasses = false; int ride = 0; bool hurt = false, laser = false, slow = false, stretched = false; float moment = 0; float curl[2] = {0, 0}, thumb[2] = {0, 0}, asDrawn[2] = {1, 1}; int spotters = 0; VrSpotter spotter[4]; int sight = 0; float sightZoom = 320, sightYaw = 0, sightPitch = 0; };      /* sight: SCOPE_*, where it looks (radians, up positive) */
/* Your chest turns after your head: at once when you walk, while standing it lets you glance around. */
inline float chestTurn(float yaw, float headYaw, float speed, bool lying, float dt) { float off = wrapPi(headYaw - yaw), slack = lying ? 0.35f : speed > 0.2f ? 0.05f : 0.6f, over = std::fabs(off) > slack ? off - (off > 0 ? slack : -slack) : 0; yaw = wrapPi(yaw + over * clampf(dt * 9, 0, 1)); return std::fabs(wrapPi(headYaw - yaw)) > 1.4f ? wrapPi(headYaw - (off > 0 ? 1.4f : -1.4f)) : yaw; }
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
    void pad(HostPad &out);                                    /* game thread: the plain gamepad used on the big screen */
    void scene(const VrScene &s, double now);                  /* game thread, end of each game tick */
    void recenter(); void comeBack() { std::lock_guard<std::mutex> g(lock); back = true; } void unstick() { std::lock_guard<std::mutex> g(lock); rescue = 2; }
    float takePulse(bool &both);                               /* haptic kick, 0..1: weapon hand, or both when hurt */
    int main() const { return settings.leftHanded ? 0 : 1; }
    float takeTouch(int h) { std::lock_guard<std::mutex> g(lock); float b = gear.buzz[h]; gear.buzz[h] = 0; return b; }      /* what your fingers should feel: a click, an edge */
    VrScene last{};                                            /* newest scene header; arrays are not valid here */
private:
    Hands gear; float chest = 0; bool chestKnown = false; char tipText[160] = {}, tipKeyText[12] = {}; std::mutex lock; Tracked t; bool have = false, fp = false, wantAlign = true, start = false, back = false, fromScope = false, arrived = true;
    /* Where you are = where Snake is + what you asked for and he has not done yet + a small correction that fades out. */
    V3 snake, anchor, asked, predicted, askedAtTick, predictedAtTick, roomAtTick, err; double tickAt = 0, sampled = 0; float tickSpan = 0.0333f, yawErr = 0, stretch = 0.0333f; int beat = 0, shakes = 0, quit = 0; bool shook = false; V3 swing[2]; float open[2][2] = {{1, 1}, {1, 1}};      /* open: share of movement getting through, per axis and direction */
    V3 travel; float speedNow = 0, yaw = 0, lift = 0, slowEye = 1.6f, standing = 0, extra = 0, motion = 0, turnLatch = 0, stanceLatch = 0; int virtualStance = 0;
    double quickUntil[2] = {-1, -1}, upperSince[2] = {-1, -1}, openedAt = 0; bool window[2] = {false, false}, held[2] = {false, false}, swallow[2] = {false, false}, clickWas = false, gripWas[2] = {false, false}; double gripSince[2] = {-9, -9}; int tapWeapon = 0, tapItem = 0, tapCodec = 0, cool = 0;
    struct Fist { float peak = 0; V3 dir; double at = 0, rest = 0; float low = 9, high = 0; bool out = false; } fist[2]; V3 stand, bareGo; float jam = 0; bool standing_ = false, guarding = false, blocking = false; float push = 0, guardFor = 0; double struck = -9; bool bareDuel() const { return fp && last.duel && t.bare[0] && t.bare[1]; } int strike = 0; V3 strikeAt, strikeDir;
    int readyTicks = 0, readyHold = 0; bool shotQueued = false, pulled = false, wasPulled = false, fireNow = false; V3 throwBest, thrown, thrownFrom; int throwAge = 0, thrownTicks = 0;
    float curl[2] = {0.25f, 0.25f}, thumb[2] = {0.3f, 0.3f}, asDrawn[2] = {1, 1};
    int rescue = 0, rise = 0, letGo = 0; bool sighting = false; float aimYaw = 0, aimPitch = 0, zoomNow = 320, sway[2] = {0, 0}; float steerYaw = 0, steerPitch = 0, pulse = 0, hurt = 0; bool steering = false;
    bool scope() const { return have && !fp && !settings.bigScreen && last.flags & VR_PLAYER && last.flags & VR_AIMING && (last.weapon == 3 || last.weapon == 4 || last.weapon == 9); }
    bool aiming() const { return last.flags & VR_AIMING; }
    float headHeading() const { return headingOf(rotate(t.head.q, {0, 0, -1})); }
    mutable int limited = 0; V3 correction(double now) const; Pose worldFrom(double now) const; void align(const VrScene &s); uint32_t weapon(); int bodyStance() const; int stance() const { return std::max(bodyStance(), virtualStance); } void shift(int by); bool choosing() const { return window[0] || window[1]; }
    void place(const Pose &w, int hand, bool holding, float *m) const; V3 handAt(const Pose &w, int hand) const;
};
