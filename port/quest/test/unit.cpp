/* Checks for the parts of the app that need no headset: disc finder, options, and the movement math. */
#include "../vr/discs.h"
#include "../vr/menu.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
void vrLog(const char *, ...) {}
static int bad = 0, ran = 0;
#define OK(c) do { ran++; if (!(c)) { bad++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)
static bool near(float a, float b, float e = 0.002f) { return std::fabs(a - b) < e; }
static Quat pitchQ(float a) { return {std::sin(a / 2), 0, 0, std::cos(a / 2)}; }
static Tracked stand(V3 at, float yaw, float pitch = 0) { Tracked t; t.headValid = t.handValid[0] = t.handValid[1] = true; t.head = {yawQuat(yaw) * pitchQ(pitch), at}; t.grip[1] = t.aim[1] = {yawQuat(yaw), at + rotate(yawQuat(yaw), {0.2f, -0.3f, -0.4f})}; t.grip[0] = t.aim[0] = {yawQuat(yaw), at + rotate(yawQuat(yaw), {-0.2f, -0.3f, -0.4f})}; return t; }
static VrScene snake(int x, int z, int facing, uint32_t more = 0) { VrScene s{}; s.flags = VR_PLAYER | VR_FIRST_PERSON | more; s.player[0] = x; s.player[1] = 850; s.player[2] = z; s.facing = facing; s.weapon = -1; strcpy(s.stage, "s01a"); s.life = 100; return s; }
static void rigTests() {
    for (float roomYaw : {0.f, 1.f, -2.5f}) for (int facing : {0, 1024, 2048, 3500}) {
        Rig r; double n = 1; V3 at{0.7f, 1.7f, -0.4f}; Tracked t = stand(at, roomYaw); r.sample(t, n); r.scene(snake(1000, 2000, facing), n); r.scene(snake(1000, 2000, facing), n += 0.033); r.sample(t, n += 0.05); RigFrame f = r.frame(n);
        V3 eye = f.worldFromStage * t.head.p, fwd = rotate(f.worldFromStage.q * t.head.q, {0, 0, -1}); float want = fromGameAngle(facing);
        OK(near(eye.x, 1) && near(eye.z, 2) && near(eye.y, 1.7f, 0.01f)); OK(near(fwd.x, std::sin(want)) && near(fwd.z, std::cos(want)));      /* you start where Snake stands, facing his way */
        /* hand matrix: barrel (-Y) goes where the controller points, sights (+Z) up, and it is a proper rotation */
        V3 aim = rotate(f.worldFromStage.q * t.aim[1].q, {0, 0, -1}); const float *h = f.held; OK(f.heldValid && near(-h[1], aim.x) && near(-h[5], aim.y) && near(-h[9], aim.z) && near(h[6], 1));
        V3 cx{h[0], h[4], h[8]}, cy{h[1], h[5], h[9]}, cz{h[2], h[6], h[10]}; OK(near(dot(cross(cx, cy), cz), 1));
        /* a real step forward asks the game for the same step in the world, minus the small leaning room */
        Tracked m = t; m.head.p = m.head.p + rotate(yawQuat(roomYaw), {0, 0, -0.2f}); r.sample(m, n += 0.01); VrInput in; r.input(in); OK(near(in.room[0], std::sin(want) * 100, 3) && near(in.room[1], std::cos(want) * 100, 3));
        VrScene g = snake(1000 + in.room[0], 2000 + in.room[1], facing); g.granted[0] = in.room[0]; g.granted[1] = in.room[1]; r.scene(g, n += 0.033); r.sample(m, n += 0.05); f = r.frame(n); V3 e2 = f.worldFromStage * m.head.p; OK(near(e2.x, 1 + std::sin(want) * 0.2f, 0.004f) && near(e2.z, 2 + std::cos(want) * 0.2f, 0.004f));       /* your view moved exactly as far as you did */
        /* blocked by a wall: Snake stays, and the view tells how far you leaned out */
        r.input(in); g.granted[0] = g.granted[1] = 0; r.scene(g, n += 0.033); r.scene(g, n += 0.033); f = r.frame(n += 0.05); OK(near(f.outside, 0.1f, 0.006f));
        /* stick forward and right follow the head */
        m.stickY[0] = 1; r.sample(m, n += 0.01); r.input(in); OK(std::abs(((in.move - facing + 2048) & 4095) - 2048) <= 3); m.stickY[0] = 0; m.stickX[0] = 1; r.sample(m, n += 0.01); r.input(in); OK(std::abs(((in.move - facing + 1024 + 2048) & 4095) - 2048) <= 3);
        /* snap turn: 30 degrees right, around your own head */
        m.stickX[0] = 0; V3 before = r.frame(n).worldFromStage * m.head.p; m.stickX[1] = 1; r.sample(m, n += 0.01); r.sample(m, n += 0.01); f = r.frame(n); V3 after = f.worldFromStage * m.head.p, d = rotate(f.worldFromStage.q * m.head.q, {0, 0, -1}); OK(length(after - before) < 0.002f); OK(near(wrapPi(headingOf(d) - want), -0.5236f, 0.003f)); }
    { Rig r; r.settings.heightOffset = 0.2f; double n = 1; Tracked t = stand({0, 1.7f, 0}, 0); r.sample(t, n); r.scene(snake(0, 0, 0), n); for (int i = 0; i < 100; i++) { r.scene(snake(0, 0, 0), n += 0.03); r.sample(t, n); } OK(near((r.frame(n).worldFromStage * t.head.p).y, 1.9f, 0.01f));
        VrScene s = snake(0, 0, 0); s.stance = VR_GROUND; for (int i = 0; i < 100; i++) { r.scene(s, n += 0.03); r.sample(t, n); } OK(near((r.frame(n).worldFromStage * t.head.p).y, 0.42f, 0.02f)); }                                     /* crawling puts your eyes near the floor */
    { Rig r; double n = 1; Tracked t = stand({0, 1.15f, 0}, 0); r.sample(t, n); r.scene(snake(0, 0, 0), n); for (int i = 0; i < 60; i++) { r.scene(snake(0, 0, 0), n += 0.03); r.sample(t, n); } OK(near((r.frame(n).worldFromStage * t.head.p).y, 1.65f, 0.02f)); }                                      /* seated: standing eye height */
    { Rig r; r.settings.leftHanded = true; double n = 1; Tracked t = stand({0, 1.7f, 0}, 0); r.sample(t, n); r.scene(snake(0, 0, 0), n); r.scene(snake(0, 0, 0), n += 0.033); t.stickY[1] = 1; r.sample(t, n += 0.01); VrInput in; r.input(in); OK(in.move == 0); OK(in.hand[3] > 0); }                       /* left-handed: other stick walks, other hand aims (+X is left when facing +Z) */
    { Rig r; double n = 1; Tracked t = stand({0, 1.7f, 0}, 0); r.sample(t, n); VrInput in; HostPad p; r.scene(VrScene{}, n); t.primary[1] = true; t.stickX[0] = 1; r.sample(t, n); r.input(in); r.pad(p); OK(p.connected && p.buttons == 2 && p.axis[0] == 32767 && in.move >= -1); r.set(r.settings, true); r.pad(p); OK(p.buttons & 64); }     /* menus: plain gamepad; Menu tap is Start */
}
static void menuTests() {
    Settings s; Menu m; Tracked t; double n = 10; bool changed; auto step = [&](double dt = 0.05) { changed = m.update(t, s, n += dt); };
    t.menu = true; step(); step(); t.menu = false; step(); OK(!m.open && m.menuTap()); for (int i = 0; i < 20; i++) m.menuTap(); OK(!m.menuTap());           /* tap */
    t.menu = true; step(); step(0.7); OK(m.open); t.menu = false; step(); OK(m.open && !m.menuTap());                                                            /* hold */
    t.stickY[1] = -1; step(); t.stickY[1] = 0; step(); t.stickX[1] = 1; step(); OK(changed && s.snapTurn && s.snapDegrees == 45); t.stickX[1] = 0; step(); t.primary[1] = true; step(); OK(s.snapDegrees == 90); step(); OK(s.snapDegrees == 90); t.primary[1] = false; step(); t.primary[1] = true; step(); OK(!s.snapTurn); t.primary[1] = false; step();
    s.heightOffset = 0.15f; s.weaponPitch = -6; s.leftHanded = true; s.vignette = false; saveSettings(s, "/tmp/unit-settings.txt"); Settings q; OK(loadSettings(q, "/tmp/unit-settings.txt") && !q.snapTurn && near(q.heightOffset, 0.15f) && q.weaponPitch == -6 && q.leftHanded && !q.vignette && q.wristRadar);
    FILE *f = fopen("/tmp/unit-settings.txt", "w"); fputs("garbage\nheightOffset=nan\nweaponPitch=99999\nsnapDegrees=-5\n=\n", f); fclose(f); Settings z; OK(loadSettings(z, "/tmp/unit-settings.txt") && z.heightOffset == 0 && z.weaponPitch == 0 && z.snapDegrees == 5);
    for (int i = 0; i < 9; i++) { t.stickY[1] = -1; step(0.5); t.stickY[1] = 0; step(); } t.primary[1] = true; step(); t.primary[1] = false; step(); t.secondary[1] = true; step(); OK(m.open); t.secondary[1] = false; step();      /* controls page: back returns to the list, not to the game */
    t.secondary[1] = true; step(); OK(!m.open); }
static void discTests(const char *dir) {
    std::string d = dir, w = d + "/work"; int calls = 0; auto say = [&](const std::string &) { calls++; }; DiscSet r = findDiscs({d + "/plain"}, w, say); OK(!r.cue[0].empty() && !r.cue[1].empty()); for (auto &n : r.notes) printf("  note: %s\n", n.c_str());
    r = findDiscs({d + "/zipped"}, w + "2", say); OK(!r.cue[0].empty() && r.cue[1].empty()); OK(calls > 20); for (auto &n : r.notes) printf("  note: %s\n", n.c_str());
    r = findDiscs({d + "/cut"}, w + "3", say); OK(r.cue[0].empty() && r.notes.size() == 1); for (auto &n : r.notes) printf("  note: %s\n", n.c_str());
    r = findDiscs({d + "/nothing"}, w + "4", say); OK(r.cue[0].empty() && r.notes.empty()); r = findDiscs({d + "/broken"}, w + "5", say); OK(r.cue[0].empty()); for (auto &n : r.notes) printf("  note: %s\n", n.c_str()); }
static void clockTests() {
    TickClock c; double t = 5, prev = 0, worst = 0; srand(1); for (int i = 0; i < 600; i++) { t += 1 / 30.0; double seen = c.tick(t + (rand() % 1000 - 500) / 1000.0 * 0.010); if (i > 100) worst = std::max(worst, std::fabs(seen - prev - 1 / 30.0)); prev = seen; } OK(worst < 0.0022); OK(std::fabs(prev - t) < 0.004);       /* 5 ms of shake goes in, about 1 ms comes out */
    double after = c.tick(t + 2); OK(std::fabs(after - t - 2) < 1e-9); }                                                                                    /* a pause is not smoothed over */
int main(int argc, char **argv) { rigTests(); clockTests(); menuTests(); if (argc > 1) discTests(argv[1]); printf("%d checks, %d failed\n", ran, bad); return bad != 0; }
