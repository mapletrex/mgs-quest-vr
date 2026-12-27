/* A pretend player for tests: moves a headset and two controllers through the real control code. */
#include "../vr/rig.h"
#include <cstdio>
#include <cstdlib>
#include <string>
extern "C" { void script_input(VrInput *); void script_scene(const VrScene *); void script_pad(HostPad *); const void *script_tracked(uint32_t *); }
static Rig rig; static Tracked t; static int tick; static double now() { return host_now_ns() / 1e9; }
static float ramp(int a, int b) { return clampf((tick - a) / float(b - a), 0, 1); }
/* PLAY picks what the pretend player does; each starts at game tick 100. */
static void player() {
    if (!tick) { rig.settings.wristRadar = !getenv("NO_WRIST"); if (getenv("SMOOTH")) rig.settings.snapTurn = false; if (getenv("BIG")) rig.settings.bigScreen = true; if (getenv("LEFTY")) rig.settings.leftHanded = true; }
    const char *m = getenv("PLAY"); std::string play = m ? m : ""; float yaw = 0, pitch = -0.15f; V3 at{0.1f, 1.72f, 0.2f}; int k = tick - 100; int R = rig.main(), L = 1 - R; float side = R ? 1.f : -1.f;
    t = {}; t.headValid = t.handValid[0] = t.handValid[1] = true; V3 hand{0.18f * side, -0.22f, -0.42f};
    if (play == "walk") { at.z -= 1.0f * ramp(100, 160); at.x += 0.6f * ramp(170, 200); }              /* real steps */
    if (play == "wall") at.z -= 6.0f * ramp(100, 400);                                                  /* real steps into a wall */
    if (play == "look") yaw = -1.5f * ramp(100, 130);
    if (play == "stick" && k > 0 && k < 60) t.stickY[L] = 1;
    if (play == "strafe" && k > 0 && k < 60) t.stickX[L] = 1;
    if (play == "turn" && k > 0) { t.stickX[R] = k % 20 < 5 ? 1 : 0; if (k > 70) { t.stickX[R] = 0; if (k < 110) t.stickY[L] = 1; } }
    if (play == "crouch") { at.y -= 0.72f * ramp(110, 120); at.y += 0.72f * ramp(170, 180); }
    if (play == "crawl") { if (k > 0 && k < 4) t.secondary[R] = true; if (k > 40 && k < 120) t.stickY[L] = 1; if (k > 150 && k < 154) t.secondary[R] = true; }
    if (play == "punch") { float d = k > 0 && k % 40 < 5 ? 0.09f * (k % 40) : 0; hand.z -= d; if (d > 0) t.velocity[R] = {0, 0, -2.7f}; }
    if (play == "shoot") { t.touch[R] = k > 0 && k < 150; t.trigger[R] = k > 20 && k < 150 && k % 20 < 4 ? 1.f : 0; }
    if (play == "snapshot") t.trigger[R] = k > 0 && k % 30 < 3 ? 1.f : 0;                                /* no finger resting first */
    if (play == "raise") t.touch[R] = k > 0 && k < 60;                                                  /* raise and lower, never pull */
    if (play == "advance") { t.touch[R] = k > 0; if (k > 20 && k < 80) t.stickY[L] = 1; if (k > 90 && k < 120) t.stickX[L] = -1; }
    if (play == "burst") t.trigger[R] = k > 10 && k < 70 ? 1.f : 0;
    if (play == "throw") { int c = k % 70; if (k > 0) { t.trigger[R] = c > 5 && c < 40 ? 1.f : 0; if (c >= 32 && c < 44) { float u = (c - 32) / 12.f; hand = {0.18f * side, 0.15f - 0.25f * u, 0.1f - 0.7f * u}; t.velocity[R] = {0.4f, 2.0f, -6.0f}; } } }
    if (play == "aim") { t.touch[R] = true; }
    t.head = {yawQuat(yaw) * Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, at}; Pose flat{yawQuat(yaw), at};
    float turnHand = play == "aim" ? 0.5f * std::sin(k * 0.05f) : 0.02f; t.grip[R] = flat * Pose{yawQuat(turnHand) * Quat{std::sin(0.02f), 0, 0, std::cos(0.02f)}, hand}; t.aim[R] = t.grip[R];
    t.grip[L] = flat * Pose{L == 0 ? Quat{0.5f, 0.1f, 0.35f, 0.78f} : Quat{0.5f, -0.1f, -0.35f, 0.78f}, {-0.14f * side, -0.26f, -0.36f}}; 
    if (play == "watch") { yaw = -0.5f; t.head = {yawQuat(yaw) * Quat{std::sin(-0.3f), 0, 0, std::cos(-0.3f)}, at}; flat = {yawQuat(yaw), at}; t.grip[L] = flat * Pose{yawQuat(-1.2f * side) * Quat{std::sin(0.35f), 0, 0, std::cos(0.35f)} * Quat{0, 0, std::sin(-0.1f), std::cos(-0.1f)}, {-0.06f * side, -0.24f, -0.33f}}; }
    t.aim[L] = t.grip[L]; t.squeeze[R] = 0.3f; }
void script_input(VrInput *o) { player(); tick++; for (int i = 0; i < 3; i++) rig.sample(t, now()); rig.input(*o); }
void script_scene(const VrScene *s) { rig.scene(*s, now()); }
void script_pad(HostPad *o) { rig.pad(*o); }
const void *script_tracked(uint32_t *n) { *n = sizeof t; return &t; }
