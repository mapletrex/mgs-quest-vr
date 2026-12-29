#include "rig.h"
#include <cstdio>
static const float MM = 0.001f;
enum { SOCOM, FAMAS, GRENADE, NIKITA, STINGER, CLAYMORE, C4, STUN, CHAFF, RIFLE };
/* SDL gamepad numbers, for the big screen: the game reads South = Cross, East = Circle, West = Square, North = Triangle. */
enum { G_CROSS = 1 << 0, G_CIRCLE = 1 << 1, G_SQUARE = 1 << 2, G_TRIANGLE = 1 << 3, G_SELECT = 1 << 4, G_START = 1 << 6, G_L1 = 1 << 9, G_R1 = 1 << 10 };
/* PlayStation button bits, for first person. */
enum { L2 = 1, R2 = 2, L1 = 4, R1 = 8, TRIANGLE = 0x10, CIRCLE = 0x20, CROSS = 0x40, SQUARE = 0x80, SELECT = 0x100, START = 0x800, UP = 0x1000, RIGHT = 0x2000, DOWN = 0x4000, LEFT = 0x8000 };
static V3 flat(V3 v) { return {v.x, 0, v.z}; }
static float &axis(V3 &v, int k) { return k ? v.z : v.x; }
/* --- where you are --- */
V3 Rig::correction(double now) const { if (last.flags & VR_RIDE) return err * (1 - clampf(float((now - tickAt) / tickSpan), 0, 1)); float k = clampf(float((now - tickAt) / stretch), 0, 1), y = stretch > 0.05f ? 1 - k : std::exp(-float(now - tickAt) / 0.07f); return {err.x * (1 - k), err.y * y, err.z * (1 - k)}; }
Pose Rig::worldFrom(double now) const {
    Quat q = yawQuat(yaw + yawErr * (1 - clampf(float((now - tickAt) / tickSpan), 0, 1))); Pose w{q, snake + predicted + correction(now) + V3{0, lift + extra + settings.heightOffset, 0} - rotate(q, flat(anchor))};
    if (!fp) return w;
    /* Whatever happens elsewhere: your eyes stay within reach of him, and between the floor and a tall person's height. */
    V3 eye = w * t.head.p, off = eye - snake, side = flat(off); float d = length(side), high = std::max(2.1f, t.head.p.y + std::max(0.f, settings.heightOffset) + 0.1f), y = clampf(off.y, 0.15f, high); if (!(d < 1e6f) || !(std::fabs(off.y) < 1e6f)) { limited++; return {q, snake + V3{0, 1.6f, 0} - rotate(q, t.head.p)}; }
    if (d > 0.7f) { w.p = w.p - side * ((d - 0.7f) / d); limited++; } if (std::fabs(y - off.y) > 0.001f) { w.p.y += y - off.y; if (std::fabs(y - off.y) > 0.05f) limited++; }
    return w; }
void Rig::align(const VrScene &s) {                /* face the way Snake faces, standing exactly where he stands */
    yaw = wrapPi(fromGameAngle(s.facing) - headHeading()); standing = clampf(t.head.p.y, 0.2f, 2.2f); slowEye = standing;
    extra = standing < 1.3f ? settings.seatedEye - standing : 0;                    /* playing seated */
    anchor = flat(t.head.p); lift = 0; asked = predicted = err = askedAtTick = predictedAtTick = roomAtTick = {}; if (!fromScope) virtualStance = arrived ? s.stance : std::min(virtualStance, (int)s.stance); fromScope = arrived = false; }      /* a scene or a new place can put him on his knees; being knocked over is not how you want to go on */
void Rig::recenter() { std::lock_guard<std::mutex> g(lock); wantAlign = true; }
void Rig::scene(const VrScene &s, double now) {
    std::lock_guard<std::mutex> g(lock); bool was = fp; fp = (s.flags & VR_FIRST_PERSON) != 0; V3 pos{s.player[0] * MM, s.foot * MM, s.player[2] * MM}; bool newStage = have && memcmp(last.stage, s.stage, sizeof s.stage); if (newStage || !have || s.flags & (VR_SCENE | VR_LOADING)) arrived = true;
    if (was && last.weapon == s.weapon && s.weapon >= 0 && s.ammo < last.ammo) pulse = std::max(pulse, s.weapon == FAMAS ? 0.55f : 1.f);
    if (was && s.life < last.life) hurt = 1;
    if (s.ask & ASK_TOUCH_LEFT) gear.buzz[0] = 1; if (s.ask & ASK_TOUCH_RIGHT) gear.buzz[1] = 1;
    V3 before = snake + predicted + correction(now) - rotate(yawQuat(yaw), anchor);
    /* How much of the step got through? Shared between the stick and your real walking. In stretched time the world takes one step for several of yours: until it does, they add up. */
    const bool waits = fp && was && s.still && s.flags & VR_MOMENT && !(s.flags & VR_MENU); if (waits) roomAtTick = {}; else {
        V3 want = askedAtTick + roomAtTick; float share[2];
        for (int k = 0; k < 2; k++) { float w = axis(want, k), g = s.granted[k] * MM; share[k] = std::fabs(w) > 0.002f ? clampf(g / w, 0, 1) : 1; if (std::fabs(w) > 0.004f) { open[k][w > 0] = share[k]; open[k][w <= 0] = 1; } }
        { const float w = want.x * want.x + want.z * want.z, g = (s.granted[0] * want.x + s.granted[1] * want.z) * MM; if (!bareDuel()) jam = 0; else if (w > 0.0004f) jam = clampf(jam + (g < w * 0.4f ? 0.034f : -0.017f), 0, 1); }
        asked = asked - askedAtTick; predicted = predicted - predictedAtTick;
        anchor = anchor + rotate(yawQuat(-yaw), {roomAtTick.x * share[0], 0, roomAtTick.z * share[1]}); roomAtTick = {}; }
    askedAtTick = predictedAtTick = {};
    if (fp && s.flags & VR_MOMENT && s.spotters > (was && last.flags & VR_MOMENT ? last.spotters : 0) && t.headValid) {      /* seen: feel on which side */
        const float *a = s.spotter[s.spotters - 1].at; V3 eye = worldFrom(now) * t.head.p; float off = wrapPi(std::atan2(a[0] * MM - eye.x, a[2] * MM - eye.z) - (headHeading() + yaw)); gear.buzz[off > 0 ? 0 : 1] = 1; if (std::fabs(off) < 0.35f) gear.buzz[0] = gear.buzz[1] = 1; }
    bool ride = fp && s.flags & VR_RIDE, jump = !have || !was || newStage || length(pos - snake) > 1.5f; V3 wasAt = snake; if (jump || !ride) yawErr = 0; else { float d = s.ride == RIDE_JEEP ? wrapPi(fromGameAngle(s.carrier) - fromGameAngle(last.carrier)) : 0; if (std::fabs(d) > 0.5f) d = 0; yaw = wrapPi(yaw + d); yawErr = -d; }      /* what carries you turns you with it */
    stretch = std::max(1, s.ahead) * 0.0333f; snake = pos; last = s; have = true; tickSpan = clampf(float(now - tickAt), 0.012f, 0.1f); tickAt = now; if (scope()) fromScope = true; else if (!fp && !(s.flags & VR_PLAYER)) fromScope = false;      /* he lies down for the sniper rifle and gets up after it: that was not you */
    err = before - (snake + predicted - rotate(yawQuat(yaw), anchor)); if (jump || length(err) > 1.5f) err = {}; else if (ride) err = wasAt - snake;      /* carried along: exactly in step with the pieces around you */
    if (fp && t.headValid && (!was || newStage || wantAlign)) { align(s); wantAlign = false; } }
int Rig::bodyStance() const {                                                      /* what your body does; the stick can only ask for lower */
    if (!settings.gestures || extra != 0 || standing <= 1.3f) return 0;
    float p = t.head.p.y / standing; int real = p < 0.44f ? 2 : p < (last.stance ? 0.82f : 0.72f) ? 1 : 0; return last.stance == VR_GROUND && p < 0.55f ? 2 : real; }
void Rig::shift(int by) {                                                          /* one step down or up. Asking for up always works, also when you sat down since: how you are now becomes "standing" */
    int want = stance() + by; if (by < 0 && stance() == 2 && bodyStance() == 0) want = 0; /* he always gets up all the way */ want = want < 0 ? 0 : want > 2 ? 2 : want; if (bodyStance() > want) { standing = clampf(t.head.p.y, 0.2f, 2.2f); slowEye = standing; extra = standing < 1.3f ? settings.seatedEye - standing : 0; if (extra == 0) extra = 0.001f; }
    virtualStance = want; }
void Rig::sample(const Tracked &n, double now) {
    std::lock_guard<std::mutex> g(lock); float dt = sampled > 0 ? clampf(float(now - sampled), 0, 0.1f) : 0; sampled = now; Tracked old = t; t = n; int m = main(), f = 1 - m;
    if (!t.headValid) { t.head = old.head; t.headValid = old.headValid; }
    for (int i = 0; i < 2; i++) if (!t.handValid[i]) { t.grip[i] = old.grip[i]; t.aim[i] = old.aim[i]; }
    if (back) { back = false; if (t.headValid) anchor = flat(t.head.p); }
    /* Whoever starts bent over or on the couch and gets up afterwards must not end up above the ceiling: the added height only ever covers what is missing. */
    if (fp && t.headValid && t.head.p.y > standing) { standing = std::min(t.head.p.y, 2.2f); extra = extra > 0 ? clampf(settings.seatedEye - standing, 0, extra) : 0; }
    /* Top buttons: a tap opens the item or weapon list and it stays open, so your thumb is free for the stick. The same button or a trigger takes
     * what is picked. Holding the button puts the thing in hand away, or takes it out again. */
    bool riding = fp && last.flags & VR_RIDE, panel = riding || (fp && last.flags & VR_PANEL), lists = (fp || scope()) && !panel; if (!lists) window[0] = window[1] = held[0] = held[1] = false;
    if (choosing() && now - openedAt > 0.8 && !(last.flags & VR_MENU)) window[0] = window[1] = false;      /* the game said no, or something else came up */
    for (int i = 0; i < 2; i++) { bool down = t.secondary[i] && lists; if (down && !held[i]) { held[i] = true; upperSince[i] = now; }
        if (down && upperSince[i] >= 0 && !choosing() && now - upperSince[i] > 0.45) { (i == m ? tapWeapon : tapItem) = 2; quickUntil[i] = now + 0.12; upperSince[i] = -1; }
        if (!down && held[i]) { held[i] = false; if (upperSince[i] >= 0) { bool open = !window[i]; window[0] = window[1] = false; window[i] = open; openedAt = now; } }
        if (choosing() && t.trigger[i] > 0.55f) { window[0] = window[1] = false; swallow[i] = true; }
        if (window[m] && t.primary[m] && now - openedAt > 0.2) window[m] = false;
        if (swallow[i]) { if (t.trigger[i] < 0.2f) swallow[i] = false; t.trigger[i] = 0; t.touch[i] = false; }
        bool grip = t.squeeze[i] > (gripWas[i] ? 0.25f : 0.45f); if (grip && !gripWas[i]) gripSince[i] = now; gripWas[i] = grip; }
    if (fp && t.headValid) {
        float x = choosing() || (panel && !riding) ? 0 : t.stickX[m], y = choosing() || panel ? 0 : t.stickY[m], turn = 0; if (std::fabs(y) > std::fabs(x) * 1.5f) x = 0;
        if (settings.snapTurn) { if (std::fabs(x) > 0.7f) { if (turnLatch == 0) { turn = (x > 0 ? -1 : 1) * settings.snapDegrees * 0.0174533f; turnLatch = 1; } } else if (std::fabs(x) < 0.4f) turnLatch = 0; }
        else if (std::fabs(x) > 0.2f) turn = -x * std::fabs(x) * settings.turnSpeed * 1.3f * 0.0174533f * dt;
        if (turn != 0) { V3 h = flat(t.head.p); float b = yaw; yaw = wrapPi(yaw + turn); anchor = h - rotate(yawQuat(b - yaw), h - anchor); }      /* turn around your head, not the room's centre */
        if (std::fabs(y) > 0.6f && std::fabs(y) > std::fabs(t.stickX[m])) { if (stanceLatch == 0) { shift(y < 0 ? 1 : -1); stanceLatch = 1; turnLatch = 1; } } else if (std::fabs(y) < 0.35f) stanceLatch = 0;
        bool click = t.stickClick[m] && !choosing() && !riding; if (click && !clickWas) shift(stance() ? -stance() : 1); clickWas = click;      /* pressing the stick in: crouch, or stand up */
        slowEye += (t.head.p.y - slowEye) * clampf(dt / 0.35f, 0, 1);
        float target = 0, eye = slowEye + extra + settings.heightOffset; if (last.stance == VR_SQUAT || (rise && last.stance == VR_STAND)) target = eye > 1.15f ? 1.05f - eye : 0; else if (last.stance == VR_GROUND || last.flags & VR_INTRUDE) target = (last.flags & VR_INTRUDE ? 0.30f : 0.42f) - eye;
        if (last.flags & VR_BOX) target = std::min(target, 0.85f - eye);
        if (last.ceiling < 30000 && last.ceiling > last.foot + 300) target = std::min(target, std::max((last.ceiling - last.foot) * MM - 0.10f, last.stance == VR_STAND ? 1.35f : 0.3f) - eye);
        lift += (std::min(target, 0.f) - lift) * clampf(dt / 0.12f, 0, 1);
        /* Walking: straight from the stick, every headset frame. */
        float sx = choosing() ? 0 : t.stickX[f], sy = choosing() ? 0 : t.stickY[f], tilt = clampf((std::sqrt(sx * sx + sy * sy) - 0.15f) / 0.77f, 0, 1); V3 dir{}; float speed = 0; bool free = last.flags & VR_FREE && !(last.flags & VR_MENU);
        if (tilt > 0) { float way = (settings.moveByHand && t.handValid[f] ? headingOf(rotate(t.aim[f].q, {0, 0, -1})) : headHeading()) + yaw - std::atan2(sx, sy); dir = {std::sin(way), 0, std::cos(way)};
            float run = clampf(last.run_speed > 0 ? last.run_speed * 0.036f : 2.4f, 2.0f, 3.6f) * settings.speed, top = last.flags & VR_INTRUDE || last.stance == VR_GROUND ? 0.18f : last.stance == VR_SQUAT || rise ? 0.42f : last.flags & VR_BOX ? 0.35f : aiming() ? 0.55f : 1.f;
            speed = std::min(run * (0.25f * tilt + 0.75f * tilt * tilt), run * top); if (last.flags & VR_MOMENT) speed *= 0.55f; }
        /* A fist fight with bare hands: nobody has a stick. Raise your fists and you go for him; step or lean any way and you go that way; hands down, you stay. */
        bareGo = {}; if (!bareDuel()) { standing_ = false; push = 0; } else { const float h = headHeading() + yaw, run = clampf(last.run_speed > 0 ? last.run_speed * 0.036f : 2.4f, 2.0f, 3.2f) * settings.speed; const V3 look{std::sin(h), 0, std::cos(h)}, to = flat(V3{last.foe[0], last.foe[1], last.foe[2]} * MM - snake); const float far_ = length(to); const V3 at = far_ > 0.01f ? to * (1 / far_) : look; const bool sees = far_ < 7 && dot(at, look) > (far_ < 2.2f ? 0.62f : 0.93f);      /* far away you go exactly where you look: there are desks to walk around */
            const V3 room = flat(t.head.p); if (!standing_) { standing_ = true; stand = room; } stand = stand + (room - stand) * clampf(dt / 2.2f, 0, 1); const V3 off = rotate(yawQuat(yaw), room - stand); const float l = length(off); const V3 lean = l > 0.11f ? off * (clampf((l - 0.11f) / 0.13f, 0, 1) / l) : V3{};
            push += ((guarding ? 1.f : 0.f) - push) * clampf(dt / 0.18f, 0, 1); V3 way = sees ? at : look; if (jam > 0.3f && far_ > 1.3f) { way = look; for (int k = 0; k < 2; k++) if (open[k][axis(way, k) > 0] < 0.35f) (k ? way.z : way.x) *= 0.12f; const float w = length(way); way = w > 0.2f ? way * (1 / w) : look; }      /* a desk between you: look past it and you go along it */
            float want = push * (sees && (jam <= 0.3f || far_ <= 1.3f) ? clampf((far_ - 0.95f) / 0.8f, 0, 1) : 0.75f); if (dot(lean, way) < -0.15f) want = 0;
            bareGo = way * want + lean; const float g = length(bareGo); if (g > 1) bareGo = bareGo * (1 / g); if (g > 0.03f) { dir = bareGo * (1 / std::min(g, 1.f)); speed = run * std::min(g, 1.f); } else speed = 0; }
        if (settings.originalWalk) speed = 0;
        V3 goal = dir * (free ? speed : 0); travel = travel + (goal - travel) * clampf(dt / 0.045f, 0, 1); if (!free) travel = {}; speedNow = length(travel);     /* a hint of weight, far too short to feel as lag */
        if (now - tickAt < 0.12) { V3 d = travel * dt; asked = asked + d; predicted = predicted + V3{d.x * open[0][d.x > 0], 0, d.z * open[1][d.z > 0]}; }
        float go = speedNow > 0.2f ? 1.f : 0; if (!settings.snapTurn && std::fabs(x) > 0.2f) go = 1; motion += (go - motion) * clampf(dt / 0.15f, 0, 1);
    } else { travel = {}; speedNow = 0; motion = 0; }
    /* Fists before the face: nobody gets through as easily. */
    { const float a = headHeading(); const V3 look{std::sin(a), 0, std::cos(a)}, right{-look.z, 0, look.x}; bool up[2], high = true; for (int i = 0; i < 2; i++) { const V3 r = t.grip[i].p - t.head.p; const float ahead_ = dot(r, look), side = dot(r, right); up[i] = t.handValid[i] && ahead_ > 0.04f && ahead_ < 0.58f && std::fabs(side) < 0.42f && r.y > -0.48f && r.y < 0.15f; high = high && up[i] && r.y > -0.31f; }
        const bool g = fp && last.duel && ((up[0] && up[1]) || ((up[0] || up[1]) && now - struck < 0.6)); guardFor = clampf(guardFor + (g ? dt : -dt * 0.7f), 0, 0.16f); guarding = guardFor > (guarding ? 0.01f : 0.11f); blocking = g && high && now - struck > 0.22; }
    /* Bare fists: every time an arm goes out fast enough, far enough, after it had come back. */
    for (int i = 0; i < 2; i++) if (t.bare[i]) { Fist &k = fist[i]; const float a = headHeading(); const V3 look{std::sin(a), 0, std::cos(a)}, r = t.grip[i].p - t.head.p, v = t.velocity[i]; const float reach = dot(r, look), on = dot(v, look), l = length(v); k.low = reach < k.low ? reach : std::min(reach, k.low + dt * 0.22f); if (k.out && reach < k.high - 0.06f) { k.out = false; k.low = reach; } if (!k.out) k.high = reach; else k.high = std::max(k.high, reach);
        if (!k.out && now > k.rest && reach > 0.16f && reach - k.low > 0.085f && (on > 1.0f || (l > 1.8f && on > 0.4f)) && r.y > -0.75f && !(last.flags & VR_MENU)) { strike = 2; struck = now; k.at = now; k.rest = now + 0.16; k.out = true; strikeAt = handAt(worldFrom(now), i); strikeDir = rotate(yawQuat(yaw), v * (1 / std::max(l, 0.1f))); } }
    /* Fists: a tap that stops short is a knock, a fast one is a punch. */
    for (int i = 0; i < 2; i++) if (!t.bare[i]) { V3 v = rotate(yawQuat(yaw), t.velocity[i]); float s = t.handValid[i] ? length(v) : 0; Fist &k = fist[i]; if (now < k.rest) { k.peak = 0; continue; }
        if (s > k.peak && s > 0.7f) { k.peak = s; k.dir = v * (1 / s); k.at = now; }
        bool hard = k.peak > 1.7f && dot(k.dir, rotate(yawQuat(yaw) * t.head.q, {0, 0, -1})) > 0.5f; if (k.peak > 0 && (hard || s < k.peak * 0.45f)) { if (now - k.at < 0.16) { strike = hard ? 2 : 1; strikeAt = handAt(worldFrom(now), i); strikeDir = k.dir; k.rest = now + 0.28; if (hard) struck = now; } k.peak = 0; } else if (now - k.at > 0.25) k.peak = 0; }
    if (fp && last.ride == RIDE_TABLE) { for (int i = 0; i < 2; i++) { V3 s = t.velocity[i]; float l = length(s); if (!t.handValid[i] || l < 0.55f) continue; if (dot(s, swing[i]) < 0 && shakes < 4) shakes++; swing[i] = s * (1 / l); } } else shakes = 0;      /* fighting the straps: every change of direction counts */
    V3 v = rotate(yawQuat(yaw), t.velocity[m]); if (length(v) > length(throwBest) || throwAge++ > 9) { throwBest = v; throwAge = 0; }
    /* Magazines, holsters, pouches. */
    HandsIn hi; Pose w = worldFrom(now); hi.now = now; hi.dt = dt; hi.s = &last; hi.main = m; hi.active = have && t.headValid && !(last.flags & (VR_MENU | VR_LOADING | VR_RIDE)) && !choosing() && ((fp && settings.gestures) || gear.looking) && !t.bare[0] && !t.bare[1]; hi.byHand = settings.reloadByHand && settings.gestures && fp; hi.body = settings.bodyGear;
    hi.eye = w * t.head.p; hi.headYaw = headHeading() + yaw; if (!chestKnown) { chestKnown = true; chest = hi.headYaw; } chest = chestTurn(chest, hi.headYaw, length(travel), last.stance == VR_GROUND, dt); hi.chest = chest; hi.tall = standing > 1.3f ? clampf(standing / 1.65f, 0.8f, 1.2f) : 1;
    for (int h = 0; h < 2; h++) { hi.valid[h] = t.handValid[h]; hi.grip[h] = gripWas[h]; hi.press[h] = t.primary[h]; hi.palm[h] = w * t.grip[h].p + V3{0, settings.handLift, 0}; hi.speed[h] = rotate(yawQuat(yaw), t.velocity[h]); if (t.handValid[h]) place(w, h, h == m && last.weapon >= 0, hi.bone[h].m); }
    /* A long lens shows every tremble: small movements are calmed the more it magnifies, big ones come straight through. */
    if (fp && last.scope && t.handValid[m]) { const float *b = hi.bone[m].m; float yy = std::atan2(-b[1], -b[9]), pp = std::asin(clampf(-b[5], -1, 1)); if (!sighting) { sighting = true; aimYaw = yy; aimPitch = pp; zoomNow = last.zoom; sway[0] = sway[1] = 0; }
        float dy = wrapPi(yy - aimYaw), dp = pp - aimPitch, off = (std::fabs(dy) + std::fabs(dp)) * 57.3f, close = clampf(last.zoom / 1000 - 0.32f, 0, 1), k = last.scope == SCOPE_LAUNCHER ? 1 : 1 - std::exp(-dt * (90 - 80 * close * (1 - clampf(off / 2.5f, 0, 1)))); aimYaw = wrapPi(aimYaw + dy * k); aimPitch += dp * k;
        float e = 1 - std::exp(-dt * 18); zoomNow += (last.zoom - zoomNow) * e; for (int i = 0; i < 2; i++) sway[i] += (last.sway[i] - sway[i]) * e; } else sighting = false;
    gear.update(hi);
    /* Fingers: they close around the grip as you squeeze, and hang loose when you do not. A hand that holds something keeps the grip the game gave it. */
    for (int h = 0; h < 2; h++) { const bool full = (h == m && last.weapon >= 0) || gear.moved[h] || gear.busy[h] || (h != m && gear.holdsMagazine()), hits = now - fist[h].at < 0.18; float c = t.bare[h] ? t.curl[h] : std::max(std::max(t.squeeze[h], hits ? 1.f : 0.f), 0.22f + 0.45f * t.trigger[h]), u = t.bare[h] ? t.thumb[h] : std::max(c, t.touch[h] ? 0.5f : 0.3f);
        curl[h] += (c - curl[h]) * clampf(dt / 0.045f, 0, 1); thumb[h] += (u - thumb[h]) * clampf(dt / 0.045f, 0, 1); asDrawn[h] += ((full ? 1.f : 0.f) - asDrawn[h]) * clampf(dt / 0.06f, 0, 1); }
    snprintf(tipText, sizeof tipText, "%s", gear.tip.c_str()); snprintf(tipKeyText, sizeof tipKeyText, "%s", gear.key.c_str()); }
/* Your hands keep their true distance from your eyes. Only the floor stops them, when you lie down with the stick while really standing. */
V3 Rig::handAt(const Pose &w, int h) const {
    V3 p = w * t.grip[h].p; if (!t.bare[h]) p.y += settings.handLift;
    p.y = std::max(p.y, snake.y + 0.07f); return p; }
/* A hand bone of the game's: fingers along -Y, thumb side toward +Z, its origin at the wrist. The headset reports the middle of your palm. */
void Rig::place(const Pose &w, int h, bool holding, float *o) const {
    V3 x, y, z; float tilt = (holding ? settings.weaponPitch : t.bare[h] ? 0 : settings.handPitch) * 0.0087266f; Quat nudge{std::sin(tilt), 0, 0, std::cos(tilt)};
    if (holding) {                                                            /* the barrel points exactly where the controller points */
        Quat q = w.q * t.aim[h].q * nudge; V3 r = rotate(q, {1, 0, 0}), u = rotate(q, {0, 1, 0}), back = rotate(q, {0, 0, 1});
        if ((last.weapon == FAMAS || last.weapon == RIFLE || last.weapon == STINGER) && t.handValid[1 - h] && !gear.holdsMagazine()) {                       /* rifle: hold the barrel with your other hand to steady it */
            V3 to = handAt(w, 1 - h) - handAt(w, h); float d = length(to); if (d > 0.14f && d < 0.65f) { V3 along = to * (1 / d); float c = dot(along, back * -1), k = clampf((c - 0.80f) / 0.12f, 0, 1); if (k > 0) { back = normalize(lerp(back, along * -1, k)); r = normalize(cross(u, back)); u = cross(back, r); } } }
        x = r * -1; y = back; z = u;
    } else { Quat q = w.q * t.grip[h].q * nudge; x = rotate(q, {-1, 0, 0}); y = rotate(q, {0, 1, 0}); z = rotate(q, {0, 0, -1}); }      /* OpenXR grip: X through the palm, -Z from little finger to thumb */
    const VrArm &a = last.arm[h]; V3 palm = a.hand >= 0 && a.palm[1] < -10 ? V3{a.palm[0], a.palm[1], a.palm[2]} : V3{0, -72, 0}; if (holding && h == 0) { const VrArm &r = last.arm[1]; if (r.hand >= 0 && r.palm[1] < -10) palm = {-r.palm[0], r.palm[1], r.palm[2]}; }
    V3 p = handAt(w, h) * 1000 - (x * palm.x + y * palm.y + z * palm.z); V3 c[4] = {x, y, z, p}; for (int i = 0; i < 4; i++) { o[i] = c[i].x; o[4 + i] = c[i].y; o[8 + i] = c[i].z; } }
RigFrame Rig::frame(double now) {
    std::lock_guard<std::mutex> g(lock); RigFrame f; f.haveScene = have; f.firstPerson = fp && t.headValid; f.flags = last.flags; f.ask = last.ask; f.motion = motion; f.worldFromStage = worldFrom(now); int m = main(); f.weaponsOpen = window[m]; f.slow = fp && last.flags & VR_SLOW; f.stretched = fp && last.flags & VR_MOMENT; if (f.stretched) { f.moment = last.moment; f.spotters = last.spotters; for (int i = 0; i < last.spotters; i++) f.spotter[i] = last.spotter[i]; } f.itemsOpen = window[1 - m]; f.stance = stance(); f.bodyStance = last.stance; f.weapon = have ? last.weapon : -1; f.item = have ? last.item : -1; f.ammo = last.ammo; f.limited = limited; f.thick = last.arm[1 - m].thick; f.scope = scope(); f.glasses = have && !fp && last.flags & VR_PLAYER && !(last.flags & VR_CODEC) && (last.item == 1 || last.item == 12); f.travel = travel; f.headYaw = headHeading() + yaw;
    f.bare = t.bare[0] || t.bare[1]; f.duel = f.firstPerson ? last.duel : 0; f.guard = f.duel && blocking; f.jam = f.duel ? jam : 0;
    f.ride = f.firstPerson && last.flags & VR_RIDE ? last.ride : 0; if (f.firstPerson) for (int h = 0; h < 2; h++) if ((f.boneValid[h] = t.handValid[h])) { if (gear.moved[h]) f.bone[h] = gear.hand[h]; else place(f.worldFromStage, h, h == m && last.weapon >= 0, f.bone[h].m); }
    f.hurt = last.life < last.life_max; if (f.firstPerson && sighting) { f.sight = last.scope; f.sightZoom = zoomNow; f.sightYaw = aimYaw + sway[0] / 651.9f; f.sightPitch = aimPitch - sway[1] / 651.9f; }
    for (int w : last.weapons) if (w != -1 && have && last.flags & VR_PLAYER) f.carries = true;
    for (int i : last.items) if (i && last.flags & VR_PLAYER) f.pouch = true;
    for (int h = 0; h < 2; h++) { f.curl[h] = curl[h]; f.thumb[h] = thumb[h]; f.asDrawn[h] = asDrawn[h]; }
    f.chest = chest; f.gun = last.gun; f.reloads = gear.reloads; f.handsBusy = gear.busy[0] || gear.busy[1] || gear.holdsMagazine(); if (f.firstPerson) for (int i = 0; i < PROPS; i++) { f.prop[i] = gear.prop[i]; f.model[i] = gear.model[i]; } if (f.firstPerson && tipText[0]) { f.tip = tipText; f.tipKey = tipKeyText; }
    if (f.firstPerson) for (int h = 0; h < 2; h++) f.handShift[h] = (handAt(f.worldFromStage, h) - f.worldFromStage * t.grip[h].p).y;
    f.heldValid = f.firstPerson && t.handValid[m] && !f.ride; if (f.heldValid) memcpy(f.held, f.bone[m].m, sizeof f.held); f.laser = f.heldValid && last.weapon == SOCOM && (settings.laserAlways || aiming() || readyHold);
    V3 head = f.worldFromStage * t.head.p; f.body = snake + predicted + correction(now); f.body.y = head.y; f.foot = snake.y; f.eyeAbove = head.y - snake.y; f.outside = length(flat(head - f.body)); return f; }
/* --- buttons --- */
uint32_t Rig::weapon() {
    int m = main(); float tr = t.trigger[m]; bool pull = pulled ? tr > 0.35f : tr > 0.55f, edge = pull && !pulled; pulled = pull; fireNow = false;
    if (last.flags & (VR_PAD_OFF | VR_MENU)) { shotQueued = false; readyTicks = readyHold = 0; return 0; }
    if (last.weapon < 0) return edge || pull ? CIRCLE : 0;                                                        /* empty hands: punch */
    if (last.weapon != SOCOM && last.weapon != RIFLE && last.weapon != STINGER) { readyTicks = 0; return pull ? SQUARE : 0; }
    /* These are raised while the button is held and fire when it is let go. Resting a finger on the trigger raises
     * the weapon and its laser; pulling it lets go of the button for exactly one tick. */
    if ((t.touch[m] && !stance()) || tr > 0.08f) readyHold = 8; else if (readyHold) readyHold--;
    if (edge) shotQueued = true;
    if (!readyHold && !shotQueued) { readyTicks = 0; return 0; }
    if (shotQueued && readyTicks >= 1 && aiming()) { shotQueued = false; readyTicks = 0; fireNow = true; return 0; }
    readyTicks++; if (readyTicks > 40 && shotQueued) shotQueued = false;
    return SQUARE; }
void Rig::input(VrInput &o) {
    std::lock_guard<std::mutex> g(lock); memset(&o, 0, sizeof o); o.set_weapon = o.set_item = -2; o.use_item = -1; o.enabled = t.headValid && !settings.bigScreen; o.push = -1; o.second_port = settings.secondPort; if (!o.enabled) return;
    int m = main(), f = 1 - m; float head = wrapPi(headHeading() + yaw); V3 aim = rotate(t.aim[m].q, {0, 0, -1}); bool aims = aiming() && t.handValid[m];
    o.heading = toGameAngle(aims ? headingOf(aim) + yaw : head); o.head_dir = toGameAngle(head);
    o.ride = settings.rideInside; o.scope_by_hand = settings.scopeByHand; o.all_contacts = settings.allContacts; o.slow = settings.slowMotion; o.moment = settings.stretchMoment; o.round_radar = settings.radarAt != RADAR_PANEL; { float a = aimYaw * 651.8986f; o.barrel[0] = a < 0 ? a + 4096 : a; o.barrel[1] = -aimPitch * 651.8986f; }
    if (fp && last.flags & VR_RIDE) {                                             /* carried along by the game: its own controls, on your hands */
        uint32_t b = 0; float sx = t.stickX[f], sy = t.stickY[f]; bool a = t.primary[m] || t.trigger[m] > 0.55f, c = t.secondary[m], grip = gripWas[0] || gripWas[1]; asked = predicted = askedAtTick = predictedAtTick = roomAtTick = {};
        if (last.ride == RIDE_ROPE) { if (std::max(std::fabs(sx), std::fabs(sy)) > 0.5f) b |= std::fabs(sy) > std::fabs(sx) ? (sy > 0 ? UP : DOWN) : (sx > 0 ? RIGHT : LEFT); else if (a) b |= DOWN; if (a) { if (beat++ % 7 < 4) b |= CROSS; } else beat = 0;      /* the game wants a second press in the air to let the rope run: keep holding and that happens by itself */ 
            if (c || grip) b |= CIRCLE; }
        if (last.ride == RIDE_JEEP) { if (t.trigger[m] > 0.45f || t.trigger[f] > 0.45f) b |= SQUARE; if (t.handValid[m]) o.heading = toGameAngle(headingOf(aim) + yaw); }
        if (last.ride == RIDE_FIGHT) { if (a) b |= CIRCLE; if (c) b |= CROSS; if (grip) b |= SQUARE; if (sx * sx + sy * sy > 0.16f) o.push = toGameAngle(head - std::atan2(sx, sy)); if (strike && (settings.gestures || t.bare[0])) o.strike = strike; if (t.bare[0] && t.bare[1] && length(bareGo) > 0.3f) o.push = toGameAngle(headingOf(bareGo)); }
        if (last.ride == RIDE_TABLE) { if (a) b |= CIRCLE; if (c) b |= CROSS; if (shakes && !shook && settings.gestures) { shakes--; shook = true; b |= CIRCLE; } else shook = false; quit = t.primary[f] ? quit + 1 : 0; if (quit > 60) b |= SELECT; }      /* giving up has consequences: only after two full seconds */
        else if (t.primary[f]) b |= SELECT;
        if (t.menu || start) b |= START;
        o.buttons = b; o.hand_valid = 0;
    } else if (fp) {
        uint32_t b = weapon(); auto dirs = [&]() { int h = std::max(std::fabs(t.stickX[0]), std::fabs(t.stickY[0])) > std::max(std::fabs(t.stickX[1]), std::fabs(t.stickY[1])) ? 0 : 1; float x = t.stickX[h], y = t.stickY[h];      /* either stick */
            if (std::max(std::fabs(x), std::fabs(y)) > 0.5f) b |= std::fabs(y) > std::fabs(x) ? (y > 0 ? UP : DOWN) : (x > 0 ? RIGHT : LEFT); }; auto tap = [&](int &n, uint32_t bit) { if (n) { n--; b |= bit; } };
        if (last.flags & VR_PANEL) { dirs(); if (t.secondary[m]) b |= CROSS; }
        if (window[m]) { b |= R2; dirs(); } if (window[f]) { b |= L2; dirs(); }
        tap(tapWeapon, R1); tap(tapItem, L1); tap(tapCodec, SELECT);
        if ((t.primary[m] && !window[m] && !gear.swallow[m]) || t.trigger[f] > 0.55f) b |= CIRCLE;
        if (t.primary[f] && !choosing() && !gear.swallow[f]) b |= SELECT;
        if (t.menu || start) b |= START;
        bool holding = last.flags & VR_HOLDING; if (last.weapon < 0) for (int i = 0; i < 2; i++) if (gripWas[i] && !gear.busy[i] && (holding || (last.ask & ASK_GRAB && sampled - gripSince[i] < 0.6))) b |= SQUARE;      /* grab him: a fresh squeeze, so simply holding the controllers does nothing */
        if (cool) cool--;
        V3 ear = t.head * V3{f == 0 ? -0.1f : 0.1f, -0.02f, 0}; if (settings.gestures && !cool && t.handValid[f] && length(t.grip[f].p - ear) < 0.17f && t.trigger[f] > 0.6f) { tapCodec = 2; cool = 45; }          /* hand to ear: Codec */
        o.buttons = b; if (stance() == 1 && t.trigger[m] > 0.08f && !(last.flags & VR_MENU)) rise = 30; else if (rise) rise--;      /* he cannot use a weapon while crouched: he rises for the shot, your eyes stay behind cover */
        if (stance() != 1) rise = 0;
        o.stance = rise ? 0 : stance(); o.running = speedNow > 1.3f && !aiming(); o.original = settings.originalWalk;
        float sx = t.stickX[f], sy = t.stickY[f]; if (!choosing() && sx * sx + sy * sy > 0.16f) o.push = toGameAngle(head - std::atan2(sx, sy));
        /* The step for this tick: the stick, plus your own feet. Small leans move your head, not Snake, unless he is walking anyway. */
        V3 off = rotate(yawQuat(yaw), flat(t.head.p) - anchor); float d = length(off), slack = speedNow > 0.2f ? 0.f : 0.10f; roomAtTick = {};
        if (d > 0.35f && d < 1.5f && speedNow < 3) { float over = d - 0.35f; if (last.flags & VR_FREE && last.tick && (settings.originalWalk || std::min(open[0][off.x > 0], open[1][off.z > 0]) < 0.5f)) { anchor = anchor + rotate(yawQuat(-yaw), off * (over / d)); off = off * (0.35f / d); d = 0.35f; } }      /* leaning into a wall slides the room along instead of leaving you outside */
        if (d >= 1.5f) anchor = flat(t.head.p); else if (d > slack && last.flags & VR_FREE) { V3 s = off * ((d - slack) / d); float l = length(s); const float most = last.flags & VR_MOMENT ? 0.28f : 0.12f; if (l > most) s = s * (most / l); roomAtTick = s; }                /* 1.5 m at once: tracking jumped */
        askedAtTick = asked; predictedAtTick = predicted; o.step[0] = (asked.x + roomAtTick.x) * 1000; o.step[1] = (asked.z + roomAtTick.z) * 1000;
        o.hand_valid = t.handValid[m]; if (o.hand_valid) place(worldFrom(sampled), m, last.weapon >= 0, o.hand);
        if (strike && !gear.holdsMagazine() && !gear.busy[0] && !gear.busy[1]) { o.strike = strike; V3 at = strikeAt * 1000; o.strike_at[0] = at.x; o.strike_at[1] = at.y; o.strike_at[2] = at.z; o.strike_dir[0] = strikeDir.x; o.strike_dir[1] = strikeDir.y; o.strike_dir[2] = strikeDir.z; if (last.ask & ASK_KNOCK) pulse = std::max(pulse, 0.5f); if (!settings.gestures && !t.bare[0] && !t.bare[1]) o.strike = 0; }
    } else { asked = predicted = askedAtTick = predictedAtTick = roomAtTick = {}; o.buttons = 0; if (scope()) weapon(); else { pulled = false; shotQueued = false; fireNow = false; } }
    for (int h = 0; h < 2; h++) if ((o.finger_on[h] = fp && t.handValid[h] && settings.gestures)) { float b[12]; const VrArm &a = last.arm[h]; place(worldFrom(sampled), h, h == m && last.weapon >= 0, b); for (int k = 0; k < 3; k++) o.finger[h][k] = b[k * 4] * a.palm[0] + b[k * 4 + 1] * -128 + b[k * 4 + 2] * a.palm[2] + b[k * 4 + 3]; }
    for (int i = 0; i < PROPS; i++) o.prop[i] = (int16_t)gear.model[i];
    o.by_hand = settings.reloadByHand && settings.gestures && fp; o.mag = gear.takeMag(); o.mag_gone = gear.magGone; o.set_weapon = gear.setWeapon; o.set_item = gear.setItem; o.use_item = gear.useItem; gear.setWeapon = gear.setItem = -2; gear.useItem = -1;
    /* What must not wait for a world in slow motion: a shot, a punch, the arm that throws. Automatic fire goes at half speed. */
    if (fp) { const bool thrower = last.weapon == GRENADE || last.weapon == STUN || last.weapon == CHAFF; if (thrower && wasPulled && !pulled) letGo = 14; else if (letGo) letGo--; bool aims_ = last.weapon == SOCOM || last.weapon == RIFLE || last.weapon == STINGER; o.hurry = shotQueued || fireNow || o.strike || letGo || (readyHold && aims_ && !aiming()) || (pulled && !aims_ && !thrower && last.weapon != FAMAS) ? 1 : pulled && last.weapon == FAMAS ? 2 : 0; } else letGo = 0;
    if (bareDuel() && last.weapon >= 0 && !(last.flags & VR_RIDE)) o.set_weapon = -1; o.guard = fp && last.duel && blocking;
    strike = 0; if (rescue) { rescue--; o.unstick = rescue == 0; }
    { Pose e = worldFrom(sampled) * t.head; V3 c[4] = {rotate(e.q, {1, 0, 0}), rotate(e.q, {0, -1, 0}), rotate(e.q, {0, 0, -1}), e.p * 1000}; for (int i = 0; i < 4; i++) { o.head[i] = c[i].x; o.head[4 + i] = c[i].y; o.head[8 + i] = c[i].z; } }
    /* Grenades: remember the fastest swing just before the finger lets go. The game's animation lets the grenade out a little later.
     * Its gravity is about 1.5 times ours, so throws get the same factor back (as a square root), plus a little help. */
    if (wasPulled && !pulled && (last.weapon == GRENADE || last.weapon == STUN || last.weapon == CHAFF)) { thrown = throwBest * (1000.f / 30 * 1.35f); float l = length(thrown); if (l > 420) thrown = thrown * (420 / l); thrownFrom = handAt(worldFrom(sampled), m) * 1000; thrownTicks = 40; }
    wasPulled = pulled; if (thrownTicks) thrownTicks--; else thrown = {};
    o.throw_velocity[0] = thrown.x; o.throw_velocity[1] = thrown.y; o.throw_velocity[2] = thrown.z; o.throw_from[0] = thrownFrom.x; o.throw_from[1] = thrownFrom.y; o.throw_from[2] = thrownFrom.z;
    bool glasses = have && !fp && last.flags & VR_PLAYER && !(last.flags & VR_CODEC) && (last.item == 1 || last.item == 12); V3 where = glasses ? rotate(t.head.q, {0, 0, -1}) : aim;      /* binoculars and camera go with your head */
    float ay = headingOf(where), ap = std::asin(clampf(where.y, -1, 1)); o.steer = !fp && (aims || glasses);
    if (o.steer && steering) { o.steer_yaw = (int)std::lround(wrapPi(ay - steerYaw) * 651.9f); o.steer_pitch = (int)std::lround(-(ap - steerPitch) * 651.9f); }
    o.fire = fireNow; steering = o.steer; steerYaw = ay; steerPitch = ap; }
void Rig::pad(HostPad &o) {
    std::lock_guard<std::mutex> g(lock); memset(&o, 0, sizeof o); o.connected = 1; if (fp) return;                      /* first person feeds the game directly */
    int m = main(), f = 1 - m; auto axis = [](float v) { return (int16_t)(clampf(v, -1, 1) * 32767); }; uint32_t b = 0; auto on = [&](bool c, uint32_t bit) { if (c) b |= bit; };
    on(t.menu || start, G_START); on(t.primary[m] || t.pinch[m], G_CIRCLE); on(t.secondary[m] || t.pinch[f], G_CROSS); on(t.stickClick[f], G_SELECT); o.axis[0] = axis(t.stickX[f]); o.axis[1] = axis(-t.stickY[f]); o.axis[2] = axis(t.stickX[m]); o.axis[3] = axis(-t.stickY[m]);
    if (scope()) { b &= ~(uint32_t)G_CROSS; on(t.primary[f], G_CROSS); on(aiming() && !fireNow && (readyHold || shotQueued || pulled), G_SQUARE); if (sampled < quickUntil[m]) { b |= G_R1; tapWeapon = 0; } if (sampled < quickUntil[f]) { b |= G_L1; tapItem = 0; }
        if (choosing()) { int h = std::max(std::fabs(t.stickX[0]), std::fabs(t.stickY[0])) > std::max(std::fabs(t.stickX[1]), std::fabs(t.stickY[1])) ? 0 : 1; b &= ~(uint32_t)(G_CIRCLE | G_CROSS | G_SQUARE); o.axis[window[m] ? 5 : 4] = 32767; o.axis[0] = axis(t.stickX[h]); o.axis[1] = axis(-t.stickY[h]); } }
    else { on(t.primary[f], last.flags & VR_CARD ? G_CROSS : G_SQUARE); on(t.secondary[f], have && last.flags & VR_PLAYER && (last.item == 1 || last.item == 12) ? G_L1 : G_TRIANGLE); on(t.squeeze[f] > 0.6f, G_L1); on(t.squeeze[m] > 0.6f, G_R1); if (t.trigger[f] > 0.5f) o.axis[4] = 32767;
        if (t.trigger[m] > 0.5f) { if (last.flags & VR_PLAYER && !(last.flags & (VR_SCENE | VR_CODEC))) b |= G_SQUARE; else o.axis[5] = 32767; } }
    o.buttons = b; }
float Rig::takePulse(bool &both) { std::lock_guard<std::mutex> g(lock); both = hurt > 0; float p = std::max(pulse, hurt); pulse = hurt = 0; return p; }
