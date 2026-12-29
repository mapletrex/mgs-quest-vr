/* A pretend player for tests: moves a headset and two controllers through the real control code. */
#include "../vr/rig.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <cstring>
extern "C" { void script_input(VrInput *); void script_scene(const VrScene *); void script_pad(HostPad *); const void *script_tracked(uint32_t *); uint32_t image_symbol(const char *); }
static Rig rig; static Tracked t; static int tick; static VrScene last{}; static double part = 0; static double now() { return 100 + (tick + part) / 30.0; }      /* game time, however slowly the test runs */
static float ramp(int a, int b) { return clampf((tick - a) / float(b - a), 0, 1); }
/* A walk through the real game, told by a small text file (TOUR): "go x z" walks there with the stick, "wait n", "stance 0|1|2", "tap a|b|x|y|menu|stick", "hold name n", "look degrees", "pull n", "goal name" waits for an area. */
static int tourAt = 0, tourTime = 0, tourTick = 0; static std::vector<std::vector<std::string>> tour; static float tourLook = 0; static int stuckTicks = 0; static int lastX = 0, lastZ = 0;
/* Real hands for the tour: each can be sent to a place in the world (the middle of the palm) and turned; it travels there like a person's. */
struct Reach { bool on = false; V3 to, now_; Quat q; bool turned = false, squeeze = false; V3 speed; } static reach[2];
static V3 column(const float *m, int c) { return {m[c], m[4 + c], m[8 + c]}; }
static Quat axes(V3 x, V3 y, V3 z) { float w = std::sqrt(std::max(0.0001f, 1 + x.x + y.y + z.z)) / 2; if (w > 0.05f) return {(y.z - z.y) / (4 * w), (z.x - x.z) / (4 * w), (x.y - y.x) / (4 * w), w}; float s = std::sqrt(std::max(0.0001f, 1 + x.x - y.y - z.z)) * 2; if (x.x > y.y && x.x > z.z) return {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}; s = std::sqrt(std::max(0.0001f, 1 + y.y - x.x - z.z)) * 2; if (y.y > z.z) return {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}; s = std::sqrt(std::max(0.0001f, 1 + z.z - x.x - y.y)) * 2; return {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s}; }
static void send(int h, V3 at) { reach[h].on = true; reach[h].to = at; }
static bool there(int h) { return length(reach[h].to - reach[h].now_) < 0.006f; }
/* The magazine well of the gun in hand, in the world: where its mouth is and which way is out. */
static void well(const RigFrame &f, int g, V3 &mouth, V3 &out, V3 &front, V3 &side) { const float *m = f.bone[rig.main()].m; const VrSeat &s = VR_SEATS[g]; V3 x = column(m, 0), y = column(m, 1), z = column(m, 2), p = column(m, 3); mouth = (p + y * s.mouth_y + z * s.mouth_z) * 0.001f; out = y * s.axis_y + z * s.axis_z; front = y * s.axis_z - z * s.axis_y; side = x; }
static void fistAlong(int h, const RigFrame &f, V3 up, V3 front) { V3 zb = up, yb = front * -1, xb = cross(yb, zb); Quat w = axes(xb * -1, yb, zb * -1); Quat i = f.worldFromStage.q; i = {-i.x, -i.y, -i.z, i.w}; reach[h].q = i * w; reach[h].turned = true; }
static V3 headWas;
static V3 onBody(const RigFrame &f, float side, float front, float high) { V3 c{std::sin(f.chest), 0, std::cos(f.chest)}, r = V3{-c.z, 0, c.x} * (rig.main() ? 1.f : -1.f); V3 eye = f.worldFromStage * headWas; return eye + r * side + c * front + V3{0, high, 0}; }
static bool shaking = false, quick_ = false; static int equip = -2; static int aimMode = 0; static float aimYaw = 0, aimPitch = 0; static bool shouldered = false;      /* aimMode: 1 a fixed direction, 2 the nearest person */
/* One particular opponent, by the name the level gives him (hex), however many people are nearer. */
static bool wanted(unsigned name) { static int at = 0; const uint32_t *list = (const uint32_t *)(uintptr_t)image_symbol("GM_WhereList"); auto half = [](uint32_t p, int i) { return ((const unsigned short *)(uintptr_t)p)[i]; }; if (!at && list[0]) for (int i = 8; i < 24 && !at; i++) if (half(list[0], i) == 0x21ca) at = i;
    static int told = 0; if (at && told != tourAt) { told = tourAt; printf("[there]"); for (int i = 1; i < 96; i++) if (list[i] && half(list[i], at) != 0) printf(" %04x@%d,%d,%d", half(list[i], at), (short)half(list[i], 0), (short)half(list[i], 1), (short)half(list[i], 2)); printf("\n"); }
    for (int i = 1; at && i < 96; i++) if (list[i] && half(list[i], at) == name) { if (getenv("NINJA") && name == 0x30ba && tourTick % 15 == 0) { const int *w = (const int *)(uintptr_t)(list[i] - 0x20); printf("[ninja] %d phase %d part %d does %d time %d hits %d combo %d life %d far %d, %d %d %d, stance %d\n", tourTick, w[0x19c4 / 4], w[0x19c8 / 4], w[0x19cc / 4], w[0x19d0 / 4], w[0x19e0 / 4], w[0x1a3c / 4], w[0x19e4 / 4], w[0x1a2c / 4], (short)half(list[i], 0), (short)half(list[i], 1), (short)half(list[i], 2), last.stance); } for (int k = 0; k < 3; k++) last.other[k] = (short)half(list[i], k); last.other[3] = name; return true; } return false; }
static void tourStep() {
    if (tour.empty()) { FILE *f = fopen(getenv("TOUR"), "r"); char l[200]; while (f && fgets(l, sizeof l, f)) { std::vector<std::string> w; char *p = strtok(l, " \t\r\n"); while (p && *p != '#') { w.push_back(p); p = strtok(nullptr, " \t\r\n"); } if (!w.empty()) tour.push_back(w); } if (f) fclose(f); }
    int R = rig.main(), L = 1 - R; bool fp = last.flags & VR_FIRST_PERSON; tourTick++;
    if (tourTick % 30 == 0) printf("[t] %d step %d %s at %d %d %d foot %d stance %d life %d flags %x granted %.0f %.0f run %.0f weapon %d ammo %d facing %d\n", tourTick, tourAt, last.stage, last.player[0], last.player[1], last.player[2], last.foot, last.stance, last.life, last.flags, last.granted[0], last.granted[1], last.run_speed, last.weapon, last.ammo, last.facing);
    if (tourAt >= (int)tour.size()) return;
    auto &w = tour[tourAt]; auto num = [&](int i) { return i < (int)w.size() ? atof(w[i].c_str()) : 0.; }; auto next = [&](const char *why) { printf("[tour] %d ", tourTick); for (auto &s : w) printf("%s ", s.c_str()); printf("%s, at %d %d %d stage %s\n", why, last.player[0], last.player[1], last.player[2], last.stage); tourAt++; tourTime = 0; stuckTicks = 0; }; tourTime++;
    static bool resting = false; if (resting) t.touch[R] = true;
    auto press = [&](const std::string &n) { if (n == "a") t.primary[R] = true; if (n == "b") t.secondary[R] = true; if (n == "x") t.primary[L] = true; if (n == "y") t.secondary[L] = true; if (n == "menu") t.menu = true; if (n == "stick") t.stickClick[R] = true; if (n == "right") t.stickX[R] = 1; if (n == "left") t.stickX[R] = -1; if (n == "up") t.stickY[R] = 1; if (n == "down") t.stickY[R] = -1; if (n == "grip") t.squeeze[R] = t.squeeze[L] = 1; if (n == "pull") t.trigger[R] = 1; if (n == "rest") t.touch[R] = true; };
    if (w[0] == "go") { if (!fp) return; float dx = num(1) - last.player[0], dz = num(2) - last.player[2], d = std::hypot(dx, dz), near_ = w.size() > 3 ? num(3) : 150; if (d < near_) { next("arrived"); return; }
        float a = rig.frame(now()).headYaw - std::atan2(dx, dz), k = d < 500 ? 0.55f : 1; t.stickX[L] = std::sin(a) * k; t.stickY[L] = std::cos(a) * k;
        if (std::abs(last.player[0] - lastX) + std::abs(last.player[2] - lastZ) < 8) { if (++stuckTicks == 90) next("STUCK"); } else stuckTicks = 0; lastX = last.player[0]; lastZ = last.player[2]; }
    else if (w[0] == "chase") {      /* walk up to the nearest person and look at him */
        if (!fp || !last.other[3]) { if (tourTime > 600) next("NOBODY"); return; } float dx = last.other[0] - last.player[0], dz = last.other[2] - last.player[2], d = std::hypot(dx, dz); tourLook = wrapPi(tourLook + wrapPi(std::atan2(dx, dz) - rig.frame(now()).headYaw)); if (tourTime % 20 == 1) printf("[chase] %x at %d %d %d, %.0f away\n", last.other[3], last.other[0], last.other[1], last.other[2], d);
        if (d < num(1)) { next("there"); return; } float a = rig.frame(now()).headYaw - std::atan2(dx, dz); t.stickX[L] = std::sin(a); t.stickY[L] = std::cos(a); if (tourTime > 900) next("LOST"); }
    else if (w[0] == "face") { if (last.other[3]) { float dx = last.other[0] - last.player[0], dz = last.other[2] - last.player[2]; tourLook = wrapPi(tourLook + wrapPi(std::atan2(dx, dz) - rig.frame(now()).headYaw)); } printf("[face] ask %x flags %x\n", last.ask, last.flags); if (tourTime >= num(1)) next("done"); }
    else if (w[0] == "wait") { if (tourTime >= num(1)) next("done"); }
    else if (w[0] == "stance") { if (last.stance == (int)num(1) && tourTime > 20) { next("ok"); return; } if (fp && tourTime % 24 < 6 && last.stance != (int)num(1)) t.stickY[R] = last.stance < num(1) ? -1 : 1; if (tourTime > 200) next("FAILED"); }
    else if (w[0] == "tap") { if (tourTime < 4) press(w[1]); if (tourTime > 10) next("ok"); }
    else if (w[0] == "hold") { for (size_t i = 1; i + 1 < w.size(); i++) press(w[i]); if (tourTime > atoi(w.back().c_str())) next("ok"); }
    else if (w[0] == "push") { float a = num(2) * 0.0174533f; t.stickX[L] = std::sin(a); t.stickY[L] = std::cos(a); for (size_t i = 3; i < w.size(); i++) press(w[i]); if (tourTime >= num(1)) next("ok"); }      /* the walking stick, for so many ticks, that way */
    else if (w[0] == "link") { *(short *)(uintptr_t)(image_symbol("linkvarbuf") + strtoul(w[1].c_str(), 0, 16)) = (short)strtol(w[2].c_str(), 0, 16); next("set"); }      /* one of the game's saved numbers, both hex */
    else if (w[0] == "finger") { resting = num(1) != 0; next("ok"); }      /* a finger on the trigger from now on */
    else if (w[0] == "word") { *(int *)(uintptr_t)image_symbol(w[1].c_str()) = atoi(w[2].c_str()); next("set"); }
    else if (w[0] == "warp") { if (wanted(strtoul(w[1].c_str(), 0, 16))) { short *me = (short *)(uintptr_t)*(uint32_t *)(uintptr_t)image_symbol("GM_PlayerControl"); me[0] = (short)(last.other[0] + num(2)); me[1] = (short)(last.other[1] + 30); me[2] = (short)(last.other[2] + num(3)); next("there"); } else next("NOBODY"); }      /* next to somebody */
    else if (w[0] == "contacts") { struct Entry { short freq; char name[18]; }; const Entry *e = (const Entry *)(uintptr_t)image_symbol("radio_memory"); const unsigned char *v = (const unsigned char *)(uintptr_t)(image_symbol("linkvarbuf") + atoi(getenv("VARS") ? getenv("VARS") : "0")); printf("[contacts] %d %s:", tourTick, last.stage); for (int i = 0; i < 16; i++) if (e[i].freq) printf(" %d %s,", e[i].freq, e[i].name);
        auto word = [&](int o) { return (int)*(const short *)(v + o); }; printf(" talks master %d nastasha %d otacon %d meryl %d staff %d deepthroat %x\n", word(0xe), word(0x10), word(0x12), word(0x1f0), word(0x462), v[0x23d]); next("listed"); }
    else if (w[0] == "call") {      /* open the Codec, tune, talk (or skip, with a third word), hang up */
        static int at_ = 0, part_ = 0; if (tourTime == 1) at_ = part_ = 0; bool open_ = last.flags & VR_CODEC; int k = tourTime - at_, gap = w.size() > 2 ? 20 : 26; auto to = [&](int p) { part_ = p; at_ = tourTime; };
        if (part_ == 0) { if (open_) to(1); else if (k % 50 < 3) press("x"); }
        else if (part_ == 1) { if (k > 90) { *(int *)(uintptr_t)image_symbol("codec_freq_800AB638") = (int)num(1); to(2); } }
        else if (part_ == 2) { if (k > 20 && k < 24) press("a"); if (k > 150) to(3); }
        else if (part_ == 3) { if (w.size() > 2) { if (k % gap < 3) press("b"); } else if (k < 2400) { if (k % gap < 3) press("a"); } else if (k % gap < 3) press("b"); if (!open_) to(4); }
        else if (k > 30) next("hung up"); if (tourTime > 6000) next("STUCK"); }
    else if (w[0] == "pick") {      /* open the Codec, open its list, go to number n (two to a row), call, skip what is said, hang up */
        static int at_ = 0, part_ = 0, n = 0; if (tourTime == 1) at_ = part_ = 0, n = (int)num(1); bool open_ = last.flags & VR_CODEC, list = last.flags & VR_CONTACTS; int k = tourTime - at_, R_ = rig.main(); auto to = [&](int p) { part_ = p; at_ = tourTime; }; (void)R_;
        auto freq = [&]() { return *(int *)(uintptr_t)image_symbol("codec_freq_800AB638"); };
        if (part_ == 0) { if (open_) to(1); else if (k % 50 < 3) press("x"); }
        else if (part_ == 1) { if (k > 90) { if (list) { printf("[pick] list open\n"); to(2); } else if (k % 40 < 3) t.stickY[L] = -1; if (k > 600) next("NO LIST"); } }
        else if (part_ == 2) { if (k > 30 && w.size() > 2 && w[2] == "look") { if (k > 60) { if (k % 40 < 3) press("b"); if (!list) { printf("[pick] list closed, tuned to %d\n", freq()); to(3); } } } else if (k > 47) { if (n >= 2) { if (k % 12 < 2) t.stickY[L] = -1; if (k % 12 == 11) n -= 2; } else if (n == 1) { if (k % 12 < 2) t.stickX[L] = 1; if (k % 12 == 11) n = 0; } else if (k % 12 == 5) { press("a"); } if (!list) { printf("[pick] %d is %d\n", (int)num(1), freq()); to(3); } } }
        else if (part_ == 3) { if (k > 150 && k % 20 < 3) press("b"); if (!open_) to(4); }
        else if (k > 30) next("hung up"); if (tourTime > 6000) next("STUCK"); }
    else if (w[0] == "list") {      /* list weapon|item TICKS [moves]: open it with its button, go on a few places, leave it open that long, close it again */
        int h = w.size() > 1 && w[1] == "item" ? 1 - rig.main() : rig.main(), n = (int)num(2), moves = w.size() > 3 ? (int)num(3) : 0; static int opened, shut; if (tourTime == 1) opened = shut = 0; bool open_ = last.flags & VR_MENU;
        if (open_ && !opened) { opened = tourTime; printf("[list] open after %d ticks\n", tourTime); } if (opened && !open_ && !shut) { shut = tourTime; printf("[list] closed at %d, weapon %d item %d\n", tourTime, last.weapon, last.item); }
        if (w.size() > 5 && opened && tourTime == opened + 30) { *(unsigned *)(uintptr_t)image_symbol(w[4].c_str()) |= (unsigned)strtoul(w[5].c_str(), 0, 0); printf("[list] now %s |= %s\n", w[4].c_str(), w[5].c_str()); }      /* something comes between */
        if (tourTime >= 2 && tourTime < 5) t.secondary[h] = true; if (opened && tourTime > opened + 12 && moves > 0) { int k = (tourTime - opened - 12); if (k / 14 < moves && k % 14 < 3) t.stickY[rig.main()] = 1; }
        if (opened && tourTime >= opened + n && tourTime < opened + n + 3) t.secondary[h] = true;
        printf("[slow] %u flags %x still %d ahead %d other %d %d %d you %d %d %d\n", last.tick, last.flags, last.still, last.ahead, last.other[0], last.other[1], last.other[2], last.player[0], last.player[1], last.player[2]);
        if ((shut && tourTime > shut + 25) || tourTime > n + 200) next(shut ? "ok" : opened ? "STUCK OPEN" : "NEVER OPENED"); }
    else if (w[0] == "shake") { shaking = tourTime < num(1); if (!shaking) next("ok"); }      /* both hands up and down, about four times a second */
    else if (w[0] == "equip") { if (tourTime == 1) equip = (int)num(1); if (tourTime > 20) next(last.weapon == (int)num(1) ? "ok" : "FAILED"); }      /* without the list */
    else if (w[0] == "shoulder") { shouldered = w.size() < 2 || w[1] != "off"; next("ok"); }
    else if (w[0] == "aim") { aimMode = w.size() > 1; aimYaw = num(1) * 0.0174533f; aimPitch = num(2) * 0.0174533f; next("ok"); }
    else if (w[0] == "snipeat") { last.other[0] = (int)num(1); last.other[1] = (int)num(2); last.other[2] = (int)num(3); last.other[3] = 1; aimMode = 2; float dx = last.other[0] - last.player[0], dz = last.other[2] - last.player[2]; tourLook = wrapPi(tourLook + wrapPi(std::atan2(dx, dz) - rig.frame(now()).headYaw) * 0.3f); t.touch[R] = true; if (tourTime % 40 > 34) t.trigger[R] = 1; if (tourTime >= num(4)) { aimMode = 0; next("ok"); } }
    else if (w[0] == "snipe") { aimMode = 2; if (w.size() > 3) last.other[1] = 0; if (w.size() > 2 && !wanted(strtoul(w[2].c_str(), 0, 16))) last.other[3] = 0; if (w.size() > 3) last.other[1] += (int)num(3); if (last.other[3]) { float dx = last.other[0] - last.player[0], dz = last.other[2] - last.player[2]; tourLook = wrapPi(tourLook + wrapPi(std::atan2(dx, dz) - rig.frame(now()).headYaw) * 0.3f); } t.touch[R] = true; if (tourTime % 40 > 34) t.trigger[R] = 1; if (tourTime >= num(1)) { aimMode = 0; next("ok"); } }
    else if (w[0] == "brawl" || w[0] == "lob") {      /* goes after somebody (n ticks, name) and hits him with bare hands, or throws at him from a few metres */
        bool b = w[0] == "brawl"; quick_ = b; t.velocity[R] = {}; bool known = w.size() < 3 || wanted(strtoul(w[2].c_str(), 0, 16)); if (!known) last.other[3] = 0; if (w.size() == 5) if (uint32_t tank = *(const uint32_t *)(uintptr_t)image_symbol("s05a_dword_800C362C")) { uint32_t man = *(const uint32_t *)(uintptr_t)(tank + 0xeb0); const short *c = (const short *)(uintptr_t)(tank + 0x20), *g = (const short *)(uintptr_t)((man ? man : tank) + 0x20); if (tourTime % 30 == 0) printf("[tank] %d at %d %d %d turn %d man %x at %d %d %d me %d %d %d\n", tourTick, c[0], c[1], c[2], c[5], man, g[0], g[1], g[2], last.player[0], last.player[1], last.player[2]); for (int i = 0; i < 3; i++) last.other[i] = c[i]; last.other[3] = 1; } if (w.size() > 6) { for (int i = 0; i < 3; i++) last.other[i] = (int)num(4 + i); last.other[3] = 1; }
        if (!fp) { if (tourTime % 40 < 3) press("a"); reach[R].on = false; }
        else if (last.other[3]) { float dx = last.other[0] - last.player[0], dz = last.other[2] - last.player[2], d = std::hypot(dx, dz); tourLook = wrapPi(tourLook + wrapPi(std::atan2(dx, dz) - rig.frame(now()).headYaw) * 0.4f); int k = tourTime % 14; if (tourTime % 21 == 0) printf("[brawl] %d far %.0f look %.2f head %.2f hand %d %.2f\n", tourTick, d, std::atan2(dx, dz), rig.frame(now()).headYaw, reach[R].on, length(reach[R].speed));
            static float best = 0; static int since = 0, around = 0, way = 1; if (tourTime == 1 || d < best - 150 || d > best + 1500) { best = d; since = tourTime; } if (d > 1500 && tourTime - since > 45 && !around) { around = 45; way = -way; since = tourTime; best = d; } if (around) { around--; t.stickX[L] = way; t.stickY[L] = 0.3f; } else if (d > (b ? 750 : num(3))) { t.stickY[L] = 1; if (b && tourTime % 90 > 80) t.stickX[L] = 1; }
            if (b) { reach[R].on = k < 7 && d < 1500; if (reach[R].on) { RigFrame f = rig.frame(now()); send(R, onBody(f, 0.1f, k < 2 ? 0.1f : 0.62f, -0.2f)); } }
            else { int c = tourTime % 150; static bool go = false; if (c == 5) go = d < 12000; if (go) { t.trigger[R] = c > 5 && c < 92 ? 1.f : 0; if (c >= 82 && c < 98) { float up = 4.2f, u = up * 45, h = 1300.f + last.player[1] - 1000 - last.other[1], T = (u + std::sqrt(std::max(0.f, u * u + 4 * 8.2f * h))) / 16.4f; t.velocity[R] = rotate(yawQuat(tourLook), {0, up, -std::min(8.f, d / (T * 45))}); } } } }
        if (tourTime >= num(1)) { reach[R] = {}; quick_ = false; next("ok"); } }
    else if (w[0] == "punch") { int k = tourTime % 14; reach[R].on = k < 7; if (k < 7) { RigFrame f = rig.frame(now()); send(R, onBody(f, 0.1f, k < 2 ? 0.1f : 0.62f, -0.2f)); } if (tourTime >= num(1)) { reach[R] = {}; next("ok"); } }
    else if (w[0] == "look") { tourLook = num(1) * 0.0174533f; next("ok"); }
    else if (w[0] == "goal") { if (last.stage == w[1]) next("reached"); else if (!fp && tourTime % 40 < 3 && w.size() > 2) press(w[2]); }
    else if (w[0] == "first") { if (fp) next("ok"); else if (tourTime % 40 < 3 && w.size() > 1) press(w[1]); }
    else if (w[0] == "weapon" || w[0] == "item") {      /* the way you do it: tap the top button, pick with the stick, tap again */
        bool wp = w[0] == "weapon"; int have_ = wp ? last.weapon : last.item; bool open_ = wp ? rig.frame(now()).weaponsOpen : rig.frame(now()).itemsOpen; static int from = 0, moves = 0, sent = 0; if (tourTime == 1) from = 0, moves = w.size() > 3 ? (int)num(3) : 1; auto &btn = wp ? t.secondary[R] : t.secondary[L];
        int k = tourTime - from; if (k == 1) sent = 0; if (k < 4) btn = true; else if (k > 12 && sent < moves) { if ((k - 13) % 14 < 4) t.stickX[R] = w.size() > 2 && w[2] == "left" ? -1 : 1; if ((k - 13) % 14 == 13) sent++; } else if (k > 12 && open_ && sent >= moves) btn = (k & 7) < 3; else if (k > 12 && !open_) { static int calm = 0; calm = last.flags & VR_MENU || have_ != (int)num(1) ? 0 : calm + 1; if (calm > 8 && k > 24) next("ok"); else if (k > 60 && !calm) { printf("[pick] %s after %d moves: %d\n", w[0].c_str(), moves, have_); from = tourTime, moves++; } }
        if (tourTime > 6000) next("FAILED"); }
    else if (w[0] == "roam") {      /* anywhere, anyhow: walks, turns, crouches, uses, shoots; taps on through scenes */
        static float a = 0; static int what = 0; if (tourTime % 25 == 1) { a = rand() % 628 / 100.f; what = rand() % 12; tourLook = rand() % 628 / 100.f; }
        static int paused = 0; paused = fp && last.flags & VR_MENU && !rig.frame(now()).weaponsOpen && !rig.frame(now()).itemsOpen ? paused + 1 : 0; if (paused > 20) { if (paused % 20 < 3) t.menu = true; if (paused > 400) paused = 0; }
        else if (fp) { t.stickX[L] = std::sin(a); t.stickY[L] = std::cos(a); int k = tourTime % 25; if (k < 4) { if (what == 0) t.stickY[R] = -1; if (what == 1) t.stickY[R] = 1; if (what == 2) t.primary[R] = true; if (what == 3) t.trigger[R] = 1; if (what == 4) t.squeeze[R] = 1; if (what == 5) t.secondary[R] = true; if (what == 6) t.secondary[L] = true; } if (what == 7 || what == 8) { RigFrame f = rig.frame(now()); static int spot = 0; static const float at_[7][3] = {{0.19f, 0.02f, -0.74f}, {-0.13f, 0.12f, -0.36f}, {0.16f, -0.12f, 0.02f}, {-0.19f, 0.02f, -0.72f}, {0.13f, 0.12f, -0.36f}, {0, 0.07f, 0.09f}, {0, 0.09f, -0.10f}}; if (k == 1) spot = rand() % 7; int h = spot < 3 ? R : L; reach[h].on = k < 22; send(h, onBody(f, at_[spot][0], at_[spot][1], at_[spot][2])); reach[h].squeeze = k > 12 && k < 20; if (k > 22) reach[h] = {}; } else reach[0] = reach[1] = {}; }
        else { int k = tourTime % 40; if (k < 3) t.primary[R] = true; if (k > 20 && k < 24) t.menu = true; }
        if (tourTime > num(1)) next("done"); }
    else if (w[0] == "reload") {      /* by hand, the whole way: grip, pull, let go, hip, a new one, in */
        static int step_ = 0, at_ = 0; if (tourTime == 1) step_ = at_ = 0; int k = tourTime - at_; RigFrame f = rig.frame(now()); int g = last.gun; if (g < 0) { next("NO GUN"); return; } V3 mouth, out, front, side; well(f, g, mouth, out, front, side); float len = VR_SEATS[g].length * 0.001f; Reach &l = reach[L]; bool quick = w.size() > 1 && w[1] == "fast"; auto to = [&](int n) { step_ = n; at_ = tourTime; printf("[reload] %d step %d: magazine %d of %d, out %d, spare %d, tip %s\n", tourTick, n, last.magazine, last.mag_size, last.mag_out, last.spare, f.tip ? f.tip : "-"); };
        if (step_ == 0) { fistAlong(L, f, out * -1, front); send(L, mouth + out * (len + 0.005f)); if (quick) to(4); else if (k > 6 && there(L)) to(1); }
        else if (step_ == 1) { l.squeeze = true; send(L, mouth + out * (len + 0.005f)); if (k > 3) to(2); }
        else if (step_ == 2) { send(L, mouth + out * (len + 0.15f)); if (there(L)) to(3); }
        else if (step_ == 3) { l.squeeze = false; if (k > 3) to(4); }
        else if (step_ == 4) { send(L, onBody(f, -0.19f, 0.02f, -0.72f)); if (k > 6 && there(L)) to(5); }
        else if (step_ == 5) { l.squeeze = true; send(L, onBody(f, -0.19f, 0.02f, -0.72f)); if (k > 3) to(6); }
        else if (step_ == 6) { fistAlong(L, f, out * -1, front); send(L, mouth + out * (len - 0.024f + 0.11f)); if (k > 6 && there(L)) to(7); }
        else if (step_ == 7) { fistAlong(L, f, out * -1, front); send(L, mouth + out * (len - 0.024f - 0.004f)); if (k > 14) to(8); }
        else if (step_ == 8) { l.squeeze = false; if (k > 4) { to(9); l = {}; next(last.magazine >= last.mag_size && !last.mag_out ? "ok" : "FAILED"); } }
        if (tourTime > 300) next("FAILED"); }
    else if (w[0] == "slot") {      /* hand to a place on the body, and grip */
        RigFrame f = rig.frame(now()); std::string p = w.size() > 1 ? w[1] : ""; int h = p == "hip" || p == "back" || p == "belt" ? R : L; V3 at = p == "hip" ? onBody(f, 0.19f, 0.02f, -0.74f) : p == "belt" ? onBody(f, -0.13f, 0.12f, -0.36f) : p == "back" ? onBody(f, 0.16f, -0.12f, 0.02f) : p == "spare" ? onBody(f, -0.19f, 0.02f, -0.72f) : p == "pouch" ? onBody(f, 0.13f, 0.12f, -0.36f) : p == "brow" ? onBody(f, 0, 0.07f, 0.09f) : onBody(f, 0, 0.09f, -0.10f);
        static int came = 0; if (tourTime == 1) came = 0; send(h, at); if (there(h) && !came && tourTime > 4) { came = tourTime; printf("[slot] %s: %s\n", p.c_str(), f.tip ? f.tip : "-"); } int k = came ? tourTime - came : 0; bool look = w.size() > 2 && w[2] == "look", keep = w.size() > 2 && w[2] == "keep"; if (w.size() > 2 && w[2] == "next" && k > 5 && k < 9) (h == R ? t.primary[R] : t.primary[L]) = true; int g = w.size() > 2 && w[2] == "next" ? k - 14 : k; reach[h].squeeze = came && g > 6 && (g < 10 || keep) && !look;
        if (k > (w.size() > 2 && w[2] == "next" ? 32 : 18)) { if (!keep && !look) reach[h] = {}; printf("[slot] now weapon %d item %d life %d, props", last.weapon, last.item, last.life); for (int i = PROP_HIP; i < PROPS; i++) printf(" %d:%d..%d,%d..%d,%d..%d", last.prop_model[i], last.prop_lo[i][0], last.prop_hi[i][0], last.prop_lo[i][1], last.prop_hi[i][1], last.prop_lo[i][2], last.prop_hi[i][2]); printf(" items"); for (int i = 0; i < 24; i++) printf(" %d", last.items[i]); puts(""); next("ok"); } }
    else if (w[0] == "bring") {      /* what the other hand holds, to the mouth, the eyes, over the head */
        RigFrame f = rig.frame(now()); std::string p = w.size() > 1 ? w[1] : ""; send(L, p == "mouth" ? onBody(f, 0, 0.08f, -0.09f) : p == "eyes" ? onBody(f, 0, 0.08f, 0) : onBody(f, -0.1f, 0.05f, 0.25f)); if (tourTime > (w.size() > 2 ? num(2) : 24)) { reach[L] = {}; printf("[bring] now item %d life %d\n", last.item, last.life); next("ok"); } }
    else if (w[0] == "poke") {      /* press something with the free hand's finger: x y z, straight ahead */
        RigFrame f = rig.frame(now()); V3 d{std::sin(f.headYaw), 0, std::cos(f.headYaw)}, at{(float)num(1) * 0.001f, (float)num(2) * 0.001f, (float)num(3) * 0.001f}; fistAlong(L, f, {0, 1, 0}, d); send(L, at - d * (tourTime < 14 ? 0.30f : 0.055f)); if (tourTime > 24) { reach[L] = {}; next("done"); } }
    else if (w[0] == "hands") { reach[0] = reach[1] = {}; next("back"); }
    else next("?"); }
/* PLAY picks what the pretend player does; each starts at game tick 100. */
static void player() {
    if (!tick) { if (getenv("RADAR")) rig.settings.radarAt = atoi(getenv("RADAR")); if (getenv("FROZEN")) rig.settings.slowMotion = false; if (getenv("SMOOTH")) rig.settings.snapTurn = false; if (getenv("BIG")) rig.settings.bigScreen = true; if (getenv("PORT2")) rig.settings.secondPort = true; if (getenv("ORIGINAL")) rig.settings.originalWalk = true; if (getenv("FAST")) rig.settings.speed = atof(getenv("FAST")); if (getenv("LEFTY")) rig.settings.leftHanded = true; if (getenv("FEW")) rig.settings.allContacts = false; }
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
    if (play == "tour") { tourStep(); yaw = tourLook; }
    if (play == "real") { static int in = 0; if (last.flags & VR_FIRST_PERSON) in++; int go = in - 60; if (go > 0) { int leg = go / 45 % 8; float a = leg * 0.785f; if (go % 45 < 30) { t.stickX[L] = std::sin(a); t.stickY[L] = std::cos(a); } }
        if (in > 40 && in < 260) printf("[r] in %d pos %d %d %d foot %d ceil %d flags %x stance %d granted %.0f %.0f run %.0f\n", in, last.player[0], last.player[1], last.player[2], last.foot, last.ceiling, last.flags, last.stance, last.granted[0], last.granted[1], last.run_speed); else if (tick % 60 == 0) printf("[r] tick %d stage %s flags %x\n", tick, last.stage, last.flags); }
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
    t.head = {yawQuat(yaw) * Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, at}; Pose flat{yawQuat(yaw), at}; headWas = at;
    float turnHand = play == "aim" ? 0.5f * std::sin(k * 0.05f) : 0.02f; t.grip[R] = flat * Pose{yawQuat(turnHand) * Quat{std::sin(0.02f), 0, 0, std::cos(0.02f)}, hand}; t.aim[R] = t.grip[R]; t.grip[R].q = t.grip[R].q * Quat{std::sin(0.42f), 0, 0, std::cos(0.42f)};      /* a Touch controller's handle leans back from where it points */
    t.grip[L] = flat * Pose{yawQuat(-0.35f * side) * Quat{std::sin(0.42f), 0, 0, std::cos(0.42f)} * Quat{0, 0, std::sin(0.12f * side), std::cos(0.12f)}, {-0.17f * side, -0.30f, -0.38f}}; 
    if (play == "watch") { pitch = -0.45f; t.head = {Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, at}; V3 fingers{0.95f * side, 0.1f, -0.3f}, thumb{0, -0.55f, 0.83f}; fingers = normalize(fingers); thumb = normalize(thumb - fingers * dot(thumb, fingers));      /* forearm across the chest, back of the hand up */
        V3 y = fingers * -1, z = thumb * -1, x = cross(y, z); float w = std::sqrt(std::max(0.0001f, 1 + x.x + y.y + z.z)) / 2; Quat q{(y.z - z.y) / (4 * w), (z.x - x.z) / (4 * w), (x.y - y.x) / (4 * w), w}; t.grip[L] = {q, at + V3{0.02f * side, -0.24f, -0.34f}}; }
    if (play == "down") { pitch = -1.05f; t.head = {Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, at}; if (k > 0 && k < 90) t.stickY[L] = 0.5f; }
    t.squeeze[R] = 0.3f;
    if (play == "tour" && last.flags & VR_FIRST_PERSON) { Pose w = rig.frame(now()).worldFromStage; for (int h = 0; h < 2; h++) { Reach &c = reach[h]; V3 rest = w * t.grip[h].p; if (c.on || length(c.now_ - rest) < 3) { V3 want = c.on ? c.to : rest, d = want - c.now_; float l = length(d), most = quick_ ? 0.11f : 0.055f; if (l > 3) d = {}, c.now_ = want; else if (l > most) d = d * (most / l); if (!c.on && l < most) { c.now_ = want; } else { c.now_ = c.now_ + d; t.grip[h].p = inverse(w) * c.now_; } t.velocity[h] = rotate(Quat{-w.q.x, -w.q.y, -w.q.z, w.q.w}, d * 30); } else c.now_ = rest; if (c.turned && c.on) t.grip[h].q = c.q; if (c.on || c.squeeze) t.squeeze[h] = c.squeeze ? 1.f : 0; } }
    if (shaking) { static int n = 0; n++; for (int h = 0; h < 2; h++) t.velocity[h] = {0, 1.7f * std::sin(n * 0.28f + h), 0}; }
    t.aim[L] = t.grip[L];
    if (play == "tour" && (aimMode || shouldered) && last.flags & VR_FIRST_PERSON) { V3 at_ = flat * (shouldered ? last.weapon == 4 ? V3{0.17f * side, -0.20f, -0.28f} : V3{0.032f * side, -0.137f, -0.30f} : hand), D{std::sin(aimYaw) * std::cos(aimPitch), std::sin(aimPitch), std::cos(aimYaw) * std::cos(aimPitch)}; if (!aimMode) D = rotate(yawQuat(yaw), {0, 0, -1}); else { Pose w = rig.frame(now()).worldFromStage, i = inverse(w);
            if (aimMode == 2 && last.other[3]) { V3 p{last.other[0] * 0.001f, last.other[1] * 0.001f, last.other[2] * 0.001f}; D = normalize(p - w * at_); static int n = 0; if (n++ % 30 == 0) printf("[snipe] %x at %d %d %d, %.1f m\n", last.other[3], last.other[0], last.other[1], last.other[2], length(p - w * at_)); } D = rotate(i.q, D); }
        float a = std::atan2(-D.x, -D.z), e = std::asin(clampf(D.y, -1, 1)); t.aim[R] = {yawQuat(a) * Quat{std::sin(e / 2), 0, 0, std::cos(e / 2)}, at_}; t.grip[R] = t.aim[R]; t.grip[R].q = t.grip[R].q * Quat{std::sin(0.42f), 0, 0, std::cos(0.42f)}; if (shouldered) { t.grip[L] = t.grip[R]; t.grip[L].p = at_ + rotate(t.aim[R].q, {0.0f, 0.0f, -0.36f}); t.aim[L] = t.grip[L]; } } }
void script_input(VrInput *o) { player(); tick++; for (int i = 0; i < 3; i++) { part = i / 3.0; rig.sample(t, now()); } rig.input(*o); if (getenv("STRIKES") && (o->strike || (o->buttons && last.ride == RIDE_FIGHT))) printf("[strike] %d kind %d buttons %x at %d %d %d him %d %d %d facing %d push %d\n", tick, o->strike, o->buttons, last.player[0], last.player[1], last.player[2], last.other[0], last.other[1], last.other[2], last.facing, o->push); if (equip >= -1) { o->set_weapon = equip; equip = -2; } }
void script_scene(const VrScene *s) { last = *s; part = 0.5; rig.scene(*s, now()); part = 0; }
void script_pad(HostPad *o) { rig.pad(*o); }
const void *script_tracked(uint32_t *n) { *n = sizeof t; return &t; }
