#include "hands.h"
#include <cstdio>
enum { SOCOM, FAMAS, GRENADE, NIKITA, STINGER, CLAYMORE, C4, STUN, CHAFF, RIFLE, WEAPONS };
enum { CIGS, SCOPE, BOX1, BOX2, BOX3, NVG, THERMAL, MASK, ARMOR, KETCHUP, STEALTH, BANDANA, CAMERA, RATION, MEDICINE, DIAZEPAM, PALKEY, CARD, TIMEBOMB, DETECTOR, DISC, ROPE, CLOTH, SILENCER, ITEMS };
enum { NO_SLOT, HIP, BACK, BELT, SPARE, POUCH, BROW, MOUTH };          /* places on your body */
const char *weaponName(int w) { static const char *const n[WEAPONS] = {"the pistol", "the FAMAS", "a grenade", "the Nikita", "the Stinger", "a mine", "C4", "a stun grenade", "a chaff grenade", "the PSG1"}; return w >= 0 && w < WEAPONS ? n[w] : "nothing"; }
const char *itemName(int i) { static const char *const n[ITEMS] = {"cigarettes", "binoculars", "cardboard box A", "cardboard box B", "cardboard box C", "night vision", "thermal goggles", "gas mask", "body armor", "ketchup", "stealth camouflage", "bandana", "camera", "ration", "cold medicine", "diazepam", "PAL key", "key card", "time bomb", "mine detector", "disc", "rope", "handkerchief", "suppressor"}; return i >= 0 && i < ITEMS ? n[i] : "nothing"; }
static int slotOf(int w) { return w == SOCOM ? HIP : w == FAMAS || w == NIKITA || w == STINGER || w == RIFLE ? BACK : w >= 0 && w < WEAPONS ? BELT : NO_SLOT; }
static int modelOf(int w) { static const int m[WEAPONS] = {MODEL_SOCOM, MODEL_FAMAS, MODEL_GRENADE, MODEL_NIKITA, MODEL_STINGER, MODEL_CLAYMORE, MODEL_C4, MODEL_CANISTER, MODEL_CANISTER, MODEL_RIFLE}; return w >= 0 && w < WEAPONS ? m[w] : MODEL_NONE; }
static int modelOfItem(int i) { return i == CIGS ? MODEL_CIGAR : i == SCOPE || i == CAMERA || i == NVG || i == THERMAL ? MODEL_GOGGLES : i == MASK ? MODEL_MASK : i == BANDANA ? MODEL_BANDANA : i == SILENCER ? MODEL_SILENCER : i >= BOX1 && i <= BOX3 ? MODEL_CRATE : i >= 0 ? MODEL_PACK : MODEL_NONE; }
/* --- matrices --- */
static V3 col(const M34 &a, int c) { return {a.m[c], a.m[4 + c], a.m[8 + c]}; }
static M34 make(V3 x, V3 y, V3 z, V3 p) { return {{x.x, y.x, z.x, p.x, x.y, y.y, z.y, p.y, x.z, y.z, z.z, p.z}}; }
static V3 turn(const M34 &a, V3 v) { return col(a, 0) * v.x + col(a, 1) * v.y + col(a, 2) * v.z; }
static V3 at(const M34 &a, V3 v) { return turn(a, v) + col(a, 3); }
static M34 operator*(const M34 &a, const M34 &b) { return make(turn(a, col(b, 0)), turn(a, col(b, 1)), turn(a, col(b, 2)), at(a, col(b, 3))); }
static V3 into(const M34 &a, V3 w) { V3 d = w - col(a, 3); return {dot(d, col(a, 0)), dot(d, col(a, 1)), dot(d, col(a, 2))}; }      /* a rigid one, the other way round */
static M34 back(const M34 &a) { V3 x{a.m[0], a.m[1], a.m[2]}, y{a.m[4], a.m[5], a.m[6]}, z{a.m[8], a.m[9], a.m[10]}; M34 r = make(x, y, z, {}); V3 p = turn(r, col(a, 3)) * -1; r.m[3] = p.x; r.m[7] = p.y; r.m[11] = p.z; return r; }
static M34 mix(const M34 &a, const M34 &b, float t) { V3 y = normalize(lerp(col(a, 1), col(b, 1), t)), z = lerp(col(a, 2), col(b, 2), t); z = normalize(z - y * dot(z, y)); return make(cross(y, z), y, z, lerp(col(a, 3), col(b, 3), t)); }
static M34 shift(V3 p) { return make({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, p); }
static M34 grown(const M34 &a, float k) { return make(col(a, 0) * k, col(a, 1) * k, col(a, 2) * k, col(a, 3)); }
static M34 seat(const VrSeat &g) { return make({1, 0, 0}, {0, -g.axis_z, g.axis_y}, {0, -g.axis_y, -g.axis_z}, {0, g.mouth_y, g.mouth_z}); }      /* magazine to gun: mouth at the origin, hanging down -Z, front toward -Y */
/* The magazine in your fist: its foot in the palm, its mouth past the thumb, its front where your fingers point. */
static M34 fist(const VrScene &s, const VrSeat &g, int h) { const VrArm &a = s.arm[h]; V3 p = a.hand >= 0 && a.palm[1] < -10 ? V3{a.palm[0], a.palm[1], a.palm[2]} : V3{0, -72, 0}; return shift(p + V3{0, 0, g.length - 24}); }
/* Any model, turned like `r`, its middle at `to`, no bigger than `size` (mm). The game says how big it came out. */
static M34 fit(const VrScene &s, int slot, const M34 &r, float size, V3 to) { const int16_t *lo = s.prop_lo[slot], *hi = s.prop_hi[slot]; V3 mid{(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f}; float big = std::max(1.f, (float)std::max(hi[0] - lo[0], std::max(hi[1] - lo[1], hi[2] - lo[2]))), k = std::min(1.f, size / big); M34 m = grown(r, k); V3 p = to - turn(m, mid); m.m[3] = p.x; m.m[7] = p.y; m.m[11] = p.z; return m; }
/* ...and moved along one of the body's axes until it just touches the surface there. */
static M34 against(const VrScene &s, int slot, M34 m, int axis, float way, float surface) { const int16_t *lo = s.prop_lo[slot], *hi = s.prop_hi[slot]; float in = 1e9f; for (int c = 0; c < 8; c++) { V3 p = at(m, {(float)(c & 1 ? hi : lo)[0], (float)(c & 2 ? hi : lo)[1], (float)(c & 4 ? hi : lo)[2]}); in = std::min(in, (axis == 0 ? p.x : p.z) * way); } m.m[axis * 4 + 3] += (surface - 3 - in) * way; return m; }
static float near_(float v, float want, float rate) { return v + (want - v) * clampf(rate, 0, 1); }

void Hands::drop(const M34 &a, V3 v, double now) { fall.on = true; fall.still = false; fall.at = a; float l = length(v); fall.v = l > 5 ? v * (5 / l) : v; fall.since = now; }
void Hands::falling(const HandsIn &in) {
    if (!fall.on) return; if (in.now - fall.since > 9 || in.now < fall.since) { fall.on = false; return; }
    if (fall.still) return; const VrScene &s = *in.s; V3 p = col(fall.at, 3); fall.v.y -= 9.8f * in.dt; p = p + fall.v * (1000 * in.dt);
    float a = 5 * in.dt; V3 x = col(fall.at, 0), y = col(fall.at, 1), z = col(fall.at, 2); y = normalize(y + z * a); z = normalize(z - y * dot(z, y)); x = cross(y, z);      /* tumbles */
    float floor_ = s.foot + 12.f; if (p.y < floor_ + 25 && fall.v.y < 0) { if (fall.v.y < -1.2f) { fall.v = fall.v * 0.35f; fall.v.y *= -0.7f; p.y = std::max(p.y, floor_); } else { fall.still = true; p.y = floor_; z.y = 0; z = normalize(z); x = {0, 1, 0}; y = cross(z, x); } }
    fall.at = make(x, y, z, p); }

/* --- the magazine --- */
void Hands::magazine(const HandsIn &in, const bool *squeezed) {
    const VrScene &s = *in.s; int m = in.main, o = 1 - m; int g = s.gun;
    if (g != gun) { gun = g; state = g >= 0 && s.mag_out ? GONE : SEATED; out = state == GONE; stick = 0; quick = -1; slide = 0; for (int &t : todo) t = 0; }      /* another gun in your hand */
    for (int i : {PROP_MAG_HAND, PROP_MAG_GUN, PROP_MAG_POUCH}) { prop[i].show = false; model[i] = MODEL_NONE; } magGone = false;
    if (g < 0 || !in.active) { if (!in.active) stick = 0; return; }
    const VrSeat &seat_ = VR_SEATS[g]; int kind = g == VR_SEAT_SOCOM ? MODEL_MAGAZINE : MODEL_MAGAZINE_LONG; model[PROP_MAG_HAND] = model[PROP_MAG_GUN] = kind; model[PROP_MAG_POUCH] = in.byHand ? kind : MODEL_NONE; if (fall.on) model[PROP_MAG_FALL] = kind;
    const M34 home = in.bone[m] * seat(seat_), hold = fist(s, seat_, o); bool can = in.byHand && in.valid[o] && in.valid[m]; if (!in.byHand) { state = SEATED; quick = -1; }
    if (in.now - sent > 0.5 && todo[0] == 0 && in.byHand && quick < 0) { if (state == SEATED && s.mag_out) state = GONE; else if ((state == GONE || (state == HELD && out)) && !s.mag_out) { state = SEATED; } out = s.mag_out != 0; }      /* the game has the last word */
    M34 mine = in.bone[o] * hold; V3 palm = col(in.bone[o], 3) + turn(in.bone[o], V3{col(hold, 3).x, col(hold, 3).y, 0}), v = in.speed[o];
    float full = s.mag_size; bool empty = s.magazine == 0;
    /* One press does it all, for whoever has only one hand free: the old one drops out, a new one slides in. */
    if (quick < 0 && in.press[m] && in.byHand && empty && s.spare > 0 && !(s.ask & ASK_ACTION) && (state == SEATED || state == GONE)) { quick = in.now; swallow[m] = true; if (state == SEATED) { drop(home, in.speed[m], in.now); ask(MAG_OUT, in.now); buzz[m] = 0.5f; } state = GONE; }
    if (quick >= 0) { float t = float(in.now - quick); magGone = true; if (t > 0.4f) { prop[PROP_MAG_GUN].show = true; prop[PROP_MAG_GUN].at = home * shift({0, 0, -(seat_.rail + 60) * clampf((0.85f - t) / 0.4f, 0, 1)}); } if (t > 0.85f) { quick = -1; state = SEATED; ask(MAG_IN_NEW, in.now); buzz[m] = 0.9f; } return; }
    V3 rel = into(home, palm);
    switch (state) {
    case SEATED: slide = 0; if (can && squeezed[o] && !busy[o]) { V3 foot = at(home, {0, 0, -seat_.length}); if (length(palm - foot) < (g == VR_SEAT_SOCOM ? 85 : 105)) { state = RAIL; pulling = true; grab = rel; busy[o] = true; fresh = false; stick = 0; buzz[o] = 0.35f; from = back(home) * in.bone[o]; } } break;
    case RAIL: { bool let = !in.grip[o] || !can; float want;
        if (pulling) { V3 d = rel - grab; float l = length(d); want = -d.z; if (want > -0.3f * l) want = std::max(want, 0.75f * l); if (l < 14) want = 0; }
        else { V3 p = into(home, col(mine, 3)); want = -p.z; float aside = std::sqrt(p.x * p.x + p.y * p.y); if (aside > 120) { state = HELD; blend = 0; break; } }
        slide = near_(slide, clampf(want, 0, seat_.rail + 30), in.dt * 30);
        if (let) { if (slide < 22) { state = SEATED; if (!pulling) { ask(fresh ? MAG_IN_NEW : MAG_IN_SAME, in.now); reloads++; } } else { if (pulling) ask(MAG_OUT, in.now); state = GONE; drop(home * shift({0, 0, -slide}), v, in.now); } break; }
        if (pulling && slide > seat_.rail) { state = HELD; ask(MAG_OUT, in.now); buzz[o] = 0.9f; buzz[m] = 0.5f; blend = 0; from = back(in.bone[o]) * (home * shift({0, 0, -slide})); }
        else if (!pulling && slide > seat_.rail + 26 && want > seat_.rail + 40) { state = HELD; blend = 1; }
        else if (!pulling && want < 9 && slide < 14) { state = SEATED; slide = 0; ask(fresh ? MAG_IN_NEW : MAG_IN_SAME, in.now); buzz[o] = 1; buzz[m] = 0.9f; reloads++; }
        break; }
    case HELD: { blend = std::min(1.f, blend + in.dt / 0.15f); if (!in.grip[o] || !in.valid[o]) { state = out || s.mag_out ? GONE : SEATED; if (slotNow != SPARE) drop(mine, v, in.now); else buzz[o] = 0.3f; break; }
        V3 p = into(home, col(mine, 3)); float aside = std::sqrt(p.x * p.x + p.y * p.y), along = -p.z, ang = dot(col(mine, 2), col(home, 2));
        if ((out || s.mag_out) && blend >= 1 && in.valid[m] && aside < 60 && along > -25 && along < seat_.rail + 35 && ang > 0.3f) { state = RAIL; pulling = false; slide = clampf(along, 10, seat_.rail + 25); buzz[o] = 0.4f; stick = 0; }
        break; }
    case GONE: slide = 0; break; }
    if ((state == GONE || state == SEATED) && can && slotNow == SPARE && squeezed[o] && !busy[o]) { busy[o] = true;      /* a new one from the pouch; the old one drops out when you reach for it, as a trained thumb would do it */
        if (s.spare <= 0) { buzz[o] = 0.15f; key = "!"; tip = "No spare magazines left"; urgent = true; }
        else if (state == SEATED && s.magazine >= full) buzz[o] = 0.15f;
        else { if (state == SEATED) { ask(MAG_OUT, in.now); drop(home, in.speed[m], in.now); buzz[m] = 0.4f; } state = HELD; fresh = true; blend = 1; buzz[o] = 0.6f; } }
    /* what to draw */
    bool rifle = g != VR_SEAT_SOCOM; magGone = rifle && state != SEATED;
    if (state == SEATED && !rifle) { prop[PROP_MAG_GUN].show = true; prop[PROP_MAG_GUN].at = home; }
    if (state == RAIL) { prop[PROP_MAG_GUN].show = true; prop[PROP_MAG_GUN].at = home * shift({0, 0, -slide}); }
    if (state == HELD) { prop[PROP_MAG_HAND].show = true; prop[PROP_MAG_HAND].at = blend < 1 ? mix(in.bone[o] * from, mine, blend) : mine; }
    /* A hand on the magazine stays on it. */
    stick = near_(stick, state == RAIL ? 1.f : 0.f, in.dt * (state == RAIL ? 22 : 12)); if (stick > 0.02f && in.valid[o]) { M34 on = state == RAIL && pulling ? home * shift({0, 0, -slide}) * from : prop[PROP_MAG_GUN].show && state == RAIL ? prop[PROP_MAG_GUN].at * back(hold) : in.bone[o]; moved[o] = true; hand[o] = mix(in.bone[o], on, stick); }
    if (in.byHand && s.spare > 0) { float x = m ? 1.f : -1.f; prop[PROP_MAG_POUCH] = {true, ON_OTHER_THIGH, against(s, PROP_MAG_POUCH, make({1, 0, 0}, {0, 0, -1}, {0, 1, 0}, {0, 40, 15}), 0, x, 55)}; }
    /* and what to say */
    const char *side = o ? "right" : "left"; char t[120]; t[0] = 0; if (!in.byHand || !tip.empty()) return;
    if (empty && state == SEATED && s.spare > 0) { snprintf(t, sizeof t, "Empty: pull the magazine out with your %s hand, or press %s", side, m ? "A" : "X"); key = "Grip"; }
    else if (state == GONE && s.spare > 0) { snprintf(t, sizeof t, "Take a new magazine from your %s hip", side); key = "Grip"; }
    else if (state == HELD && (out || s.mag_out)) { snprintf(t, sizeof t, "Push the magazine up into the gun"); key = "Hold"; }
    if (t[0]) { tip = t; urgent = true; } }

/* --- what you wear --- */
void Hands::wear(const HandsIn &in, const bool *squeezed) {
    const VrScene &s = *in.s; int m = in.main, o = 1 - m; for (int i : {PROP_HIP, PROP_BACK, PROP_BELT, PROP_ITEM, PROP_HELD}) { prop[i].show = false; model[i] = MODEL_NONE; }
    if (s.weapon != weapon) { weapon = s.weapon; int k = slotOf(weapon); if (k == BACK) longSel = weapon; if (k == BELT) beltSel = weapon; } if (in.active && s.item >= 0 && s.item < ITEMS && heldItem < 0) itemSel = s.item, chose = true;
    auto owned = [&](int w) { return w >= 0 && w < WEAPONS && s.weapons[w] != -1; }; auto has = [&](int i) { return i >= 0 && i < ITEMS && s.items[i] != 0; };
    auto nextWeapon = [&](int from, int slot) { for (int k = 1; k <= WEAPONS; k++) { int w = (from + k) % WEAPONS; if (slotOf(w) == slot && owned(w)) return w; } return -1; }; auto nextItem = [&](int from) { for (int k = 1; k <= ITEMS; k++) { int i = (from + k) % ITEMS; if (has(i)) return i; } return -1; };
    if (!owned(longSel)) { int w = nextWeapon(longSel < 0 ? 0 : longSel, BACK); if (w >= 0) longSel = w; } if (!owned(beltSel)) { int w = nextWeapon(beltSel < 0 ? 0 : beltSel, BELT); if (w >= 0) beltSel = w; } if (!has(itemSel) || (!chose && itemSel != RATION && has(RATION))) { int i = has(RATION) ? RATION : nextItem(itemSel < 0 ? 0 : itemSel); if (i >= 0) itemSel = i; }
    int slotWas = slotNow; slotNow = NO_SLOT; if (!in.active) { heldItem = -1; return; }
    bool guns = in.body, grabbing = (s.weapon < 0 && s.ask & ASK_GRAB) || s.flags & VR_HOLDING;
    V3 f{std::sin(in.chest), 0, std::cos(in.chest)}, r = V3{-f.z, 0, f.x} * (m ? 1.f : -1.f), up{0, 1, 0}, hf{std::sin(in.headYaw), 0, std::cos(in.headYaw)}, hr = V3{-hf.z, 0, hf.x} * (m ? 1.f : -1.f); float k = in.tall;
    auto spot = [&](float side, float front, float high) { return in.eye + (r * side + f * front + up * high) * k; };
    auto close = [&](int h, V3 p, float d) { return in.valid[h] && length(in.palm[h] - p) < d * k; };
    if (guns && !grabbing) {
        V3 b = in.palm[m] - in.eye; bool behind = in.valid[m] && dot(b, hf) < -0.02f && dot(b, hr) > -0.05f && b.y > -0.30f && length(b) < 0.42f;
        if (behind) slotNow = BACK; else if (close(m, spot(0.19f, 0.02f, -0.74f), 0.17f)) slotNow = HIP; else if (close(m, spot(-0.13f, 0.12f, -0.36f), 0.13f)) slotNow = BELT; }
    int mine = slotNow;                                               /* the weapon hand's place comes first */
    if (!grabbing && slotNow == NO_SLOT && heldItem < 0 && state != HELD && state != RAIL) { if (s.gun >= 0 && in.byHand && close(o, spot(-0.19f, 0.02f, -0.72f), 0.18f)) slotNow = SPARE;
        else if (guns && close(o, spot(0.13f, 0.12f, -0.36f), 0.13f)) slotNow = POUCH; else if (guns && close(o, in.eye + hf * 0.07f + up * 0.09f, 0.11f)) slotNow = BROW; else if (guns && close(o, in.eye + hf * 0.09f - up * 0.10f, 0.09f)) slotNow = MOUTH; }
    else if (state == HELD && close(o, spot(-0.19f, 0.02f, -0.72f), 0.18f)) slotNow = SPARE;
    if (slotNow != slotWas) { slotSince = in.now; if (slotNow != NO_SLOT) buzz[mine != NO_SLOT ? m : o] = std::max(buzz[mine != NO_SLOT ? m : o], 0.22f); }
    bool may = s.flags & VR_WEAPONS, mayItem = s.flags & VR_ITEMS; char t[140]; t[0] = 0; const char *A = m ? "A" : "X", *X = m ? "X" : "A"; bool settled = in.now - slotSince > 0.10;
    auto weaponSlot = [&](int slot, int &sel) {
        bool out_ = slotOf(s.weapon) == slot; int other = out_ ? -1 : nextWeapon(sel, slot); bool any = owned(sel) && slotOf(sel) == slot; if (!any && !out_) return;
        if (in.press[m] && !out_ && other >= 0 && other != sel) { sel = other; swallow[m] = true; buzz[m] = 0.3f; }
        if (out_) snprintf(t, sizeof t, "Put away %s", weaponName(s.weapon)); else snprintf(t, sizeof t, other >= 0 && other != sel ? "Take %s.  %s: another" : "Take %s", weaponName(sel), A);
        if (squeezed[m] && !busy[m]) { busy[m] = true; if (!may) { buzz[m] = 0.12f; return; } setWeapon = out_ ? -1 : sel; buzz[m] = 0.7f; } };
    if (mine == HIP) { int pistol = SOCOM; weaponSlot(HIP, pistol); } else if (mine == BACK) weaponSlot(BACK, longSel); else if (mine == BELT) weaponSlot(BELT, beltSel);
    /* The pouch on your chest: what you eat, wear or look through comes out into your hand, everything else is simply put to use. */
    auto worn = [&](int i) { return s.item == i; };
    if (slotNow == POUCH && has(itemSel)) { int other = nextItem(itemSel); if (in.press[o] && other >= 0 && other != itemSel) { itemSel = other; chose = swallow[o] = true; buzz[o] = 0.3f; }
        int i = itemSel; bool carry = i == CIGS || i == SCOPE || i == CAMERA || (i >= BOX1 && i <= BOX3) || i == NVG || i == THERMAL || i == MASK || i == KETCHUP || i == BANDANA || i == RATION || i == MEDICINE || i == DIAZEPAM || i == TIMEBOMB; int count = s.items[i];
        char n[60]; if (count > 1 && (i == RATION || i == MEDICINE || i == DIAZEPAM)) snprintf(n, sizeof n, "%s (%d)", itemName(i), count); else snprintf(n, sizeof n, "%s", itemName(i));
        snprintf(t, sizeof t, other >= 0 && other != i ? "%s: %s.  %s: next" : "%s: %s", worn(i) ? "Take off" : "Take out", n, X);
        if (squeezed[o] && !busy[o]) { busy[o] = true; if (!mayItem || count == -2) buzz[o] = 0.12f; else if (worn(i)) { setItem = -1; buzz[o] = 0.6f; } else if (carry) { heldItem = i; buzz[o] = 0.5f; } else { setItem = i; buzz[o] = 0.6f; } } }
    if (slotNow == BROW) { int on = worn(NVG) ? NVG : worn(THERMAL) ? THERMAL : -1, have = has(itemSel) && (itemSel == NVG || itemSel == THERMAL) ? itemSel : has(THERMAL) ? THERMAL : has(NVG) ? NVG : -1; if (on >= 0) snprintf(t, sizeof t, "Goggles off"); else if (have >= 0 && s.item < 0) snprintf(t, sizeof t, "Goggles on: %s", itemName(have));
        if (t[0] && squeezed[o] && !busy[o] && mayItem) { busy[o] = true; setItem = on >= 0 ? -1 : have; buzz[o] = 0.6f; } }
    if (slotNow == MOUTH) { bool off = worn(MASK) || worn(CIGS); if (off) snprintf(t, sizeof t, worn(MASK) ? "Take the gas mask off" : "Put the cigarette out"); else if (has(MASK) && s.item < 0) snprintf(t, sizeof t, "Put the gas mask on");
        if (t[0] && squeezed[o] && !busy[o] && mayItem) { busy[o] = true; setItem = off ? -1 : MASK; buzz[o] = 0.6f; } }
    if (heldItem >= 0) { int i = heldItem; V3 h = in.palm[o], mouth = in.eye + hf * 0.08f - up * 0.09f, eyes = in.eye + hf * 0.08f; bool eat = i == RATION || i == MEDICINE || i == DIAZEPAM || i == KETCHUP, box = i >= BOX1 && i <= BOX3, glass = i == SCOPE || i == CAMERA;
        if (i == TIMEBOMB) snprintf(t, sizeof t, "A bomb! Throw it away"); else snprintf(t, sizeof t, eat ? "To your mouth: %s" : box ? "Over your head: %s" : i == CIGS || i == MASK ? "To your mouth: %s" : "To your eyes: %s", itemName(i)); key = "Hold";
        bool there = eat || i == CIGS || i == MASK ? length(h - mouth) < 0.16f : box ? h.y > in.eye.y + 0.10f && length(h - in.eye) < 0.45f : i == TIMEBOMB ? false : i == BANDANA ? length(h - in.eye) < 0.20f : length(h - eyes) < (glass ? 0.17f : 0.18f);
        if (there) { if (eat) useItem = i; else setItem = i; buzz[o] = 0.8f; if (glass) looking = true; heldItem = -1; }
        else if (!in.grip[o] || !in.valid[o] || !has(i)) { if (i == TIMEBOMB && length(in.speed[o]) > 1.2f) { useItem = i; buzz[o] = 0.8f; } heldItem = -1; } }
    if (t[0] && (settled || heldItem >= 0)) { tip = t; if (heldItem < 0) key = "Grip"; urgent = true; }
    /* What hangs on you. Fixed to the pieces of Snake's body, so it moves with him. */
    float x = m ? 1.f : -1.f; const V3 X_{1, 0, 0}, Y_{0, 1, 0}, Z_{0, 0, 1};
    if (guns && owned(SOCOM) && s.weapon != SOCOM) { model[PROP_HIP] = MODEL_SOCOM; prop[PROP_HIP] = {true, ON_THIGH, against(s, PROP_HIP, make(X_, Y_, Z_, {0, 40, 5}), 0, -x, 55)}; }
    if (guns && owned(longSel) && s.weapon != longSel) { model[PROP_BACK] = modelOf(longSel); float c = std::cos(0.45f), q = std::sin(0.45f) * x; prop[PROP_BACK] = {true, ON_CHEST, make({0, 0, 1}, {-q, c, 0}, {-c, -q, 0}, {-x * 60, 250, -175})}; }
    if (guns && owned(beltSel) && s.weapon != beltSel) { model[PROP_BELT] = modelOf(beltSel); prop[PROP_BELT] = {true, ON_CHEST, against(s, PROP_BELT, fit(s, PROP_BELT, make({-1, 0, 0}, {0, 0, -1}, {0, -1, 0}, {}), 82, {x * 88, 200, 0}), 2, 1, 72)}; }
    if (guns && has(itemSel) && !worn(itemSel) && heldItem < 0) { int mo = modelOfItem(itemSel); model[PROP_ITEM] = mo; prop[PROP_ITEM] = {true, ON_CHEST, against(s, PROP_ITEM, fit(s, PROP_ITEM, make(X_ * -1, Y_, Z_ * -1, {}), mo == MODEL_CIGAR ? 75 : 100, {-x * 88, 195, 0}), 2, 1, 72)}; }
    if (heldItem >= 0) { int mo = modelOfItem(heldItem); model[PROP_HELD] = mo; prop[PROP_HELD].show = in.valid[o]; const VrArm &a = s.arm[o]; V3 p{0, -95, 0}; if (a.hand >= 0 && a.palm[1] < -10) p = {a.palm[0], a.palm[1] - 25, a.palm[2]}; M34 way = mo == MODEL_PACK || mo == MODEL_CRATE ? make({0, 0, 1}, {1, 0, 0}, {0, 1, 0}, {}) : M34{}; prop[PROP_HELD].at = in.bone[o] * fit(s, PROP_HELD, way, mo == MODEL_PACK ? 125 : mo == MODEL_CRATE ? 260 : 190, p); prop[PROP_HELD].on = ON_WORLD; } }

void Hands::update(const HandsIn &in) {
    if (!in.s) return; bool squeezed[2]; HandsIn c = in; for (int h = 0; h < 2; h++) { squeezed[h] = in.grip[h] && !was[h]; was[h] = in.grip[h]; if (!in.grip[h]) busy[h] = false; bool down = in.press[h]; c.press[h] = down && !pressed[h]; pressed[h] = down; if (!down) swallow[h] = false; moved[h] = false; }
    tip.clear(); key.clear(); urgent = false; model[PROP_MAG_FALL] = MODEL_NONE;
    /* Binoculars and camera stay at your eyes as long as your hand is there. */
    if (looking) { int o = 1 - in.main; bool on = in.s->item == SCOPE || in.s->item == CAMERA; if (on) slotSince = in.now; if ((on && (!in.grip[o] || length(in.palm[o] - in.eye) > 0.30f)) || (!on && in.now - slotSince > 1)) { if (on) setItem = -1; looking = false; } }
    wear(c, squeezed); magazine(c, squeezed); falling(c); prop[PROP_MAG_FALL].show = fall.on && model[PROP_MAG_FALL] != MODEL_NONE; prop[PROP_MAG_FALL].on = ON_WORLD; prop[PROP_MAG_FALL].at = fall.at; }
