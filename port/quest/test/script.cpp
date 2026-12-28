/* A pretend player for tests: moves a headset and two controllers through the real control code. */
#include "../vr/rig.h"
#include <cstdio>
#include <cstdlib>
#include <string>
extern "C" { void script_input(VrInput *); void script_scene(const VrScene *); void script_pad(HostPad *); const void *script_tracked(uint32_t *); }
static Rig rig; static Tracked t; static int tick; static VrScene last{}; static double now() { return host_now_ns() / 1e9; }
static float ramp(int a, int b) { return clampf((tick - a) / float(b - a), 0, 1); }
/* PLAY picks what the pretend player does; each starts at game tick 100. */
static void player() {
    if (!tick) { rig.settings.wristRadar = !getenv("NO_WRIST"); if (getenv("SMOOTH")) rig.settings.snapTurn = false; if (getenv("BIG")) rig.settings.bigScreen = true; if (getenv("ORIGINAL")) rig.settings.originalWalk = true; if (getenv("FAST")) rig.settings.speed = atof(getenv("FAST")); if (getenv("LEFTY")) rig.settings.leftHanded = true; }
    const char *m = getenv("PLAY"); std::string play = m ? m : ""; float yaw = 0, pitch = -0.15f; V3 at{0.1f, 1.72f, 0.2f}; int k = tick - 100; int R = rig.main(), L = 1 - R; float side = R ? 1.f : -1.f;
    t = {}; t.headValid = t.handValid[0] = t.handValid[1] = true; V3 hand{0.18f * side, -0.22f, -0.42f};
    if (play == "walk") { at.z -= 1.0f * ramp(100, 160); at.x += 0.6f * ramp(170, 200); }              /* real steps */
    if (play == "wall") at.z -= 6.0f * ramp(100, 400);                                                  /* real steps into a wall */
    if (play == "look") yaw = -1.5f * ramp(100, 130);
    if (play == "stick" && k > 0 && k < 60) t.stickY[L] = 1;
    if (play == "gripstick" && k > 0 && k < 60) { t.stickY[L] = 1; t.squeeze[L] = 0.8f; }                 /* holding the controller firmly while walking */
    if (play == "strafe" && k > 0 && k < 60) t.stickX[L] = 1;
    if (play == "turn" && k > 0) { t.stickX[R] = k % 20 < 5 ? 1 : 0; if (k > 70) { t.stickX[R] = 0; if (k < 110) t.stickY[L] = 1; } }
    if (play == "crouch") { at.y -= 0.72f * ramp(110, 120); at.y += 0.72f * ramp(170, 180); }
    if (play == "crawl") { if ((k > 0 && k < 6) || (k > 20 && k < 26)) t.stickY[R] = -1; if (k > 60 && k < 130) t.stickY[L] = 1; if ((k > 150 && k < 156) || (k > 175 && k < 181)) t.stickY[R] = 1; }
    if (play == "liedown") { at.y -= 1.1f * ramp(110, 140); if (k > 90 && k < 130) t.stickY[L] = 1; at.y += 1.1f * ramp(250, 280); }      /* for real */
    if (play == "corner" && k > 0 && last.magic) { static const float to[6][2] = {{-1.6f, -1.8f}, {-3.0f, -1.0f}, {-2.6f, 3.3f}, {2.95f, -1.5f}, {-3.9f, 3.9f}, {-3.9f, 3.2f}}; int g = k / 130 % 6; float x = to[g][0] - last.player[0] * 0.001f, z = to[g][1] - last.player[2] * 0.001f, a = headingOf({x, 0, z}) + 0.5f * std::sin(k * 0.7f); t.stickX[L] = -std::sin(a); t.stickY[L] = std::cos(a); }
    if (play == "dock" && k > 0) { static float a = 0; if (k % 23 == 1) a = (rand() % 200 - 100) * 0.012f + (k / 23 % 5 == 4 ? 3.14f : 0); if (k == 1) srand(getenv("SEED") ? atoi(getenv("SEED")) : 1); t.stickX[L] = std::sin(a); t.stickY[L] = std::cos(a); }
    if (play == "fuzz" && k > 0) { static float a, y; if (k % 11 == 1) a = rand() % 628 / 100.f; if (k % 37 == 1) y = rand() % 628 / 100.f; yaw = y; t.stickX[L] = std::sin(a); t.stickY[L] = std::cos(a); at.x += 0.25f * std::sin(k * 0.09f); if (k % 400 > 330) t.stickY[R] = k % 20 < 6 ? (k % 400 < 365 ? -1.f : 1.f) : 0; if (k == 1) srand(getenv("SEED") ? atoi(getenv("SEED")) : 1); }
    if (play == "soft" && k > 0 && k < 90) t.stickY[L] = 0.5f;                                              /* a quiet step */
    if (play == "crouchshot") { if (k > 0 && k < 6) t.stickY[R] = -1; if (k > 40) { t.touch[R] = true; t.trigger[R] = k % 40 < 5 ? 1.f : 0; } }
    if (play == "resting") { t.touch[R] = true; if (k > 30 && k < 36) t.stickY[R] = -1; if (k > 90 && k < 96) t.stickY[R] = 1; }      /* a finger on the trigger all the time */
    if (play == "circle" && k > 0 && k < 160) { t.stickX[L] = std::sin(k * 0.08f); t.stickY[L] = std::cos(k * 0.08f); }
    if (play == "swap") { if ((k > 0 && k < 4) || (k > 40 && k < 44)) t.secondary[R] = true; if (k > 80 && k < 120) { t.secondary[R] = true; if (k > 95 && k < 99) t.stickX[R] = 1; } }
    if (play == "knock") { at.z -= 0.0f; if (k > 0 && k < 70) t.stickY[L] = 1; if (k > 90 && k < 94) t.primary[R] = true; }
    if (play == "rest") { hand = {0.20f * side, -0.55f, -0.18f}; }
    if (play == "punch") { float d = k > 0 && k % 40 < 5 ? 0.09f * (k % 40) : 0; hand.z -= d; if (d > 0) t.velocity[R] = {0, 0, -2.7f}; }
    if (play == "shoot") { t.touch[R] = k > 0 && k < 150; t.trigger[R] = k > 20 && k < 150 && k % 20 < 4 ? 1.f : 0; }
    if (play == "snapshot") t.trigger[R] = k > 0 && k % 30 < 3 ? 1.f : 0;                                /* no finger resting first */
    if (play == "raise") t.touch[R] = k > 0 && k < 60;                                                  /* raise and lower, never pull */
    if (play == "advance") { t.touch[R] = k > 0; if (k > 20 && k < 80) t.stickY[L] = 1; if (k > 90 && k < 120) t.stickX[L] = -1; }
    if (play == "burst") t.trigger[R] = k > 10 && k < 70 ? 1.f : 0;
    if (play == "throw") { int c = k % 70; if (k > 0) { t.trigger[R] = c > 5 && c < 40 ? 1.f : 0; if (c >= 32 && c < 44) { float u = (c - 32) / 12.f; hand = {0.18f * side, 0.15f - 0.25f * u, 0.1f - 0.7f * u}; t.velocity[R] = {0.4f, 2.0f, -6.0f}; } } }
    if (play == "aim") { t.touch[R] = true; }
    t.head = {yawQuat(yaw) * Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, at}; Pose flat{yawQuat(yaw), at};
    float turnHand = play == "aim" ? 0.5f * std::sin(k * 0.05f) : 0.02f; t.grip[R] = flat * Pose{yawQuat(turnHand) * Quat{std::sin(0.02f), 0, 0, std::cos(0.02f)}, hand}; t.aim[R] = t.grip[R]; t.grip[R].q = t.grip[R].q * Quat{std::sin(0.42f), 0, 0, std::cos(0.42f)};      /* a Touch controller's handle leans back from where it points */
    t.grip[L] = flat * Pose{yawQuat(-0.35f * side) * Quat{std::sin(0.42f), 0, 0, std::cos(0.42f)} * Quat{0, 0, std::sin(0.12f * side), std::cos(0.12f)}, {-0.17f * side, -0.30f, -0.38f}}; 
    if (play == "watch") { pitch = -0.45f; t.head = {Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, at}; V3 fingers{0.95f * side, 0.1f, -0.3f}, thumb{0, -0.55f, 0.83f}; fingers = normalize(fingers); thumb = normalize(thumb - fingers * dot(thumb, fingers));      /* forearm across the chest, back of the hand up */
        V3 y = fingers * -1, z = thumb * -1, x = cross(y, z); float w = std::sqrt(std::max(0.0001f, 1 + x.x + y.y + z.z)) / 2; Quat q{(y.z - z.y) / (4 * w), (z.x - x.z) / (4 * w), (x.y - y.x) / (4 * w), w}; t.grip[L] = {q, at + V3{0.02f * side, -0.24f, -0.34f}}; }
    if (play == "down") { pitch = -1.05f; t.head = {Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, at}; if (k > 0 && k < 90) t.stickY[L] = 0.5f; }
    t.aim[L] = t.grip[L]; t.squeeze[R] = 0.3f; }
void script_input(VrInput *o) { player(); tick++; for (int i = 0; i < 3; i++) rig.sample(t, now()); rig.input(*o); }
void script_scene(const VrScene *s) { last = *s; rig.scene(*s, now()); }
void script_pad(HostPad *o) { rig.pad(*o); }
const void *script_tracked(uint32_t *n) { *n = sizeof t; return &t; }
