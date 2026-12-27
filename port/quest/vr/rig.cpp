#include "rig.h"
static const float MM = 0.001f;
enum { SOCOM, FAMAS, GRENADE, NIKITA, STINGER, CLAYMORE, C4, STUN, CHAFF, RIFLE };
/* SDL gamepad numbers: the game reads South = Cross, East = Circle, West = Square, North = Triangle. */
enum { CROSS = 1 << 0, CIRCLE = 1 << 1, SQUARE = 1 << 2, TRIANGLE = 1 << 3, SELECT = 1 << 4, START = 1 << 6, L3 = 1 << 7, R3 = 1 << 8, L1 = 1 << 9, R1 = 1 << 10, UP = 1 << 11, DOWN = 1 << 12, LEFT = 1 << 13, RIGHT = 1 << 14 };
static V3 flat(V3 v) { return {v.x, 0, v.z}; }
Pose Rig::worldFrom(double now) const {
    float k = 1; if (b.time > a.time) k = clampf(float((now - b.time) / clampf(float(b.time - a.time), 0.012f, 0.1f)), 0, 1);
    V3 snake = lerp(a.snake, b.snake, k), anchor = lerp(a.anchor, b.anchor, k); Quat q = yawQuat(yaw);
    return {q, snake + V3{0, lift + extra + settings.heightOffset, 0} - rotate(q, flat(anchor))}; }
void Rig::align(const VrScene &s) {                /* face the way Snake faces, standing exactly where he stands */
    yaw = wrapPi(fromGameAngle(s.facing) - headHeading()); standing = clampf(t.head.p.y, 0.6f, 2.2f); slowEye = standing;
    extra = standing < 1.3f ? settings.seatedEye - standing : 0;                    /* playing seated */
    b.anchor = a.anchor = flat(t.head.p); lift = 0; }
void Rig::recenter() { std::lock_guard<std::mutex> g(lock); wantAlign = true; }
void Rig::scene(const VrScene &s, double now) {
    std::lock_guard<std::mutex> g(lock); bool was = fp; fp = (s.flags & VR_FIRST_PERSON) != 0; V3 pos{s.player[0] * MM, s.foot * MM, s.player[2] * MM};
    bool moved = have && length(pos - b.snake) > 1.5f, newStage = have && memcmp(last.stage, s.stage, sizeof s.stage);
    V3 step = rotate(yawQuat(-yaw), {s.granted[0] * MM, 0, s.granted[1] * MM});       /* your real steps that Snake also took */
    if (was && last.weapon == s.weapon && s.weapon >= 0 && s.ammo < last.ammo) pulse = std::max(pulse, s.weapon == FAMAS ? 0.55f : 1.f);
    if (was && s.life < last.life) hurt = 1;
    a = b; b.snake = pos; b.time = now; b.anchor = b.anchor + step; last = s; have = true;
    if (fp && t.headValid && (!was || newStage || wantAlign)) { align(s); wantAlign = false; moved = true; }
    if (moved || !was) { a = b; a.time = b.time; } }
void Rig::sample(const Tracked &n, double now) {
    std::lock_guard<std::mutex> g(lock); float dt = sampled > 0 ? clampf(float(now - sampled), 0, 0.1f) : 0; sampled = now; Tracked old = t; t = n;
    if (!t.headValid) { t.head = old.head; t.headValid = old.headValid; }
    for (int i = 0; i < 2; i++) if (!t.handValid[i]) { t.grip[i] = old.grip[i]; t.aim[i] = old.aim[i]; }
    if (fp && t.headValid) {
        int m = main(); float x = t.squeeze[m] > 0.5f ? 0 : t.stickX[m], turn = 0;
        if (settings.snapTurn) { if (std::fabs(x) > 0.7f) { if (turnLatch == 0) { turn = (x > 0 ? -1 : 1) * settings.snapDegrees * 0.0174533f; turnLatch = 1; } } else if (std::fabs(x) < 0.4f) turnLatch = 0; }
        else if (std::fabs(x) > 0.2f) turn = -x * settings.turnSpeed * 0.0174533f * dt;
        if (turn != 0) { V3 h = flat(t.head.p); float before = yaw; yaw = wrapPi(yaw + turn);      /* turn around your head, not the room's centre */
            for (Key *k : {&a, &b}) k->anchor = h - rotate(yawQuat(before - yaw), h - k->anchor); }
        slowEye += (t.head.p.y - slowEye) * clampf(dt / 0.6f, 0, 1);
        float target = 0, eye = slowEye + extra + settings.heightOffset; if (last.stance == VR_SQUAT) target = eye > 1.15f ? 1.02f - eye : 0; else if (last.stance == VR_GROUND || last.flags & VR_INTRUDE) target = (last.flags & VR_INTRUDE ? 0.30f : 0.42f) - eye;
        if (last.flags & VR_BOX) target = std::min(target, 0.85f - eye);
        lift += (std::min(target, 0.f) - lift) * clampf(dt / 0.14f, 0, 1); }
    { int l = 1 - main(); float go = 0; if (fp && !(last.flags & VR_PAD_OFF)) { if (t.squeeze[l] <= 0.5f) go = std::sqrt(t.stickX[l] * t.stickX[l] + t.stickY[l] * t.stickY[l]); if (!settings.snapTurn && t.squeeze[1 - l] <= 0.5f) go = std::max(go, std::fabs(t.stickX[1 - l])); } motion += ((go > 0.3f ? 1.f : 0.f) - motion) * clampf(dt / 0.15f, 0, 1); }
    int m = main(); V3 v = rotate(yawQuat(yaw), t.velocity[m]); if (length(v) > length(throwBest) || throwAge++ > 9) { throwBest = v; throwAge = 0; } }
void Rig::heldMatrix(const Pose &w, float *o) const {
    int m = main(); float tilt = settings.weaponPitch * 0.0087266f; Quat q = w.q * t.aim[m].q * Quat{std::sin(tilt), 0, 0, std::cos(tilt)}; V3 r = rotate(q, {1, 0, 0}), u = rotate(q, {0, 1, 0}), back = rotate(q, {0, 0, 1}), p = w * t.grip[m].p + back * 0.075f + u * 0.012f;       /* the bone's origin is the wrist, just behind your palm */
    if (last.weapon == FAMAS && t.handValid[1 - m]) {                       /* rifle: hold the barrel with your other hand to steady it */
        V3 to = w * t.grip[1 - m].p - w * t.grip[m].p; float d = length(to); if (d > 0.14f && d < 0.65f) { V3 along = to * (1 / d); float c = dot(along, back * -1), k = clampf((c - 0.80f) / 0.12f, 0, 1); if (k > 0) { back = normalize(lerp(back, along * -1, k)); r = normalize(cross(u, back)); u = cross(back, r); } } }
    /* The game's hand bone: barrel along -Y, sights toward +Z. */
    V3 c[3] = {r * -1, back, u}; for (int i = 0; i < 3; i++) { o[i] = c[i].x; o[4 + i] = c[i].y; o[8 + i] = c[i].z; }
    o[3] = p.x * 1000; o[7] = p.y * 1000; o[11] = p.z * 1000; }
RigFrame Rig::frame(double now) {
    std::lock_guard<std::mutex> g(lock); RigFrame f; f.haveScene = have; f.firstPerson = fp && t.headValid; f.flags = last.flags; f.motion = motion; f.worldFromStage = worldFrom(now);
    f.heldValid = f.firstPerson && t.handValid[main()]; if (f.heldValid) heldMatrix(f.worldFromStage, f.held);
    V3 head = f.worldFromStage * t.head.p; float k = 1; if (b.time > a.time) k = clampf(float((now - b.time) / clampf(float(b.time - a.time), 0.012f, 0.1f)), 0, 1);
    f.body = lerp(a.snake, b.snake, k); f.body.y = head.y; f.outside = length(flat(head - f.body)); return f; }
void Rig::input(VrInput &o) {
    std::lock_guard<std::mutex> g(lock); memset(&o, 0, sizeof o); o.enabled = t.headValid && !settings.bigScreen; o.move = o.body = -1; if (gameplay()) compute(held_);
    if (!o.enabled) return;
    int m = main(), f = 1 - m; float head = wrapPi(headHeading() + yaw); V3 aim = rotate(t.aim[m].q, {0, 0, -1});
    float sx = t.stickX[f], sy = t.stickY[f]; if (t.squeeze[f] <= 0.5f && sx * sx + sy * sy > 0.09f) o.move = toGameAngle(head - std::atan2(sx, sy));
    bool aiming = (last.flags & VR_AIMING) && t.handValid[m]; o.body = toGameAngle(aiming ? headingOf(aim) + yaw : head);
    if (fp) {
        V3 off = rotate(yawQuat(yaw), flat(t.head.p) - b.anchor); float d = length(off); const float slack = 0.10f;    /* small leans move your head, not Snake */
        if (d > slack && d < 1.5f) { V3 s = off * ((d - slack) / d); float l = length(s); if (l > 0.12f) s = s * (0.12f / l); o.room[0] = (int)(s.x * 1000); o.room[1] = (int)(s.z * 1000); }
        else if (d >= 1.5f) b.anchor = a.anchor = flat(t.head.p);                                                       /* tracking jumped */
        if (aiming && !(last.flags & (VR_PAD_OFF | VR_INTRUDE | VR_ON_WALL | VR_CLIMB)) && o.move >= 0) {              /* walk while aiming */
            float a = fromGameAngle(o.move), sp = 42 * clampf((std::sqrt(sx * sx + sy * sy) - 0.3f) / 0.6f, 0, 1) * (last.stance == VR_STAND ? 1.f : last.stance == VR_SQUAT ? 0.55f : 0.25f);
            o.glide[0] = (int)(std::sin(a) * sp); o.glide[1] = (int)(std::cos(a) * sp); o.move = -1; }
        o.hand_valid = t.handValid[m]; if (o.hand_valid) heldMatrix(worldFrom(b.time + 1), o.hand); }
    { Pose e = worldFrom(b.time + 1) * t.head; V3 c[4] = {rotate(e.q, {1, 0, 0}), rotate(e.q, {0, -1, 0}), rotate(e.q, {0, 0, -1}), e.p * 1000};
      for (int i = 0; i < 4; i++) { o.head[i] = c[i].x; o.head[4 + i] = c[i].y; o.head[8 + i] = c[i].z; } }
    o.head_dir = toGameAngle(head);
    /* Grenades: remember the fastest swing just before the finger lets go. The game's animation lets the grenade out a little later.
     * Its gravity is about 1.5 times ours, so throws get the same factor back (as a square root), plus a little help. */
    if (wasPulled && !pulled && (last.weapon == GRENADE || last.weapon == STUN || last.weapon == CHAFF)) { thrown = throwBest * (1000.f / 30 * 1.35f); float l = length(thrown); if (l > 420) thrown = thrown * (420 / l); thrownFrom = worldFrom(b.time + 1) * t.grip[m].p * 1000; thrownTicks = 40; }
    wasPulled = pulled; if (thrownTicks) thrownTicks--; else thrown = {};
    o.throw_velocity[0] = thrown.x; o.throw_velocity[1] = thrown.y; o.throw_velocity[2] = thrown.z; o.throw_from[0] = thrownFrom.x; o.throw_from[1] = thrownFrom.y; o.throw_from[2] = thrownFrom.z;
    float ay = headingOf(aim), ap = std::asin(clampf(aim.y, -1, 1)); o.steer = !fp && aiming;
    if (o.steer && steering) { o.steer_yaw = (int)std::lround(wrapPi(ay - steerYaw) * 651.9f); o.steer_pitch = (int)std::lround(-(ap - steerPitch) * 651.9f); }
    o.fire = fireNow; steering = o.steer; steerYaw = ay; steerPitch = ap; }
void Rig::weapons(bool gameplay) {
    fireNow = false;
    int m = main(); float tr = t.trigger[m]; bool pull = pulled ? tr > 0.35f : tr > 0.55f, edge = pull && !pulled; pulled = pull;
    if (!gameplay || last.flags & VR_PAD_OFF) { shotQueued = false; readyTicks = readyHold = 0; return; }
    bool releaseFires = last.weapon == SOCOM || last.weapon == RIFLE || last.weapon == STINGER;
    if (!releaseFires) { if (pull) buttons |= SQUARE; readyTicks = 0; return; }
    /* These weapons are raised while the button is held and fire when it is let go. Resting a finger on the trigger raises
     * the weapon and its laser; pulling it lets go of the button for exactly one tick. */
    if (t.touch[m] || tr > 0.05f) readyHold = 8; else if (readyHold) readyHold--;
    if (edge) shotQueued = true;
    if (!readyHold && !shotQueued) { readyTicks = 0; return; }
    if (shotQueued && readyTicks >= 1 && last.flags & VR_AIMING) { shotQueued = false; readyTicks = 0; fireNow = true; return; }
    readyTicks++; if (readyTicks > 40 && shotQueued) shotQueued = false;
    buttons |= SQUARE; }
/* In play, buttons are decided once per game tick, so a one-tick press is never missed or doubled. */
void Rig::pad(HostPad &o) { std::lock_guard<std::mutex> g(lock); if (gameplay()) o = held_; else compute(o); }
void Rig::compute(HostPad &o) {
    memset(&o, 0, sizeof o); o.connected = 1; buttons = 0; int m = main(), f = 1 - m; auto axis = [](float v) { return (int16_t)(clampf(v, -1, 1) * 32767); };
    bool gameplay = this->gameplay(); float lx = t.stickX[f], ly = t.stickY[f], rx = t.stickX[m], ry = t.stickY[m];
    auto dirs = [&](float x, float y) { if (y > 0.5f) buttons |= UP; if (y < -0.5f) buttons |= DOWN; if (x < -0.5f) buttons |= LEFT; if (x > 0.5f) buttons |= RIGHT; };
    if (t.menu || start) buttons |= START;
    if (gameplay) {
        weapons(true); if (t.primary[m]) buttons |= CIRCLE; if (t.secondary[m]) buttons |= CROSS; if (t.primary[f]) buttons |= fp ? R1 : TRIANGLE; if (t.secondary[f]) buttons |= SELECT;      /* X: draw or put away the weapon (looking around needs no button here) */ if (t.stickClick[f]) buttons |= L1; if (t.stickClick[m]) buttons |= R1;
        bool items = t.squeeze[f] > 0.5f, arms = t.squeeze[m] > 0.5f; if (items) { o.axis[4] = 32767; dirs(lx, ly); lx = ly = 0; } if (arms) { o.axis[5] = 32767; dirs(rx, ry); if (std::fabs(rx) > 0.5f || std::fabs(ry) > 0.5f) lx = ly = 0; }
        if (fp && last.flags & VR_AIMING && !(last.flags & (VR_INTRUDE | VR_ON_WALL | VR_CLIMB))) lx = ly = 0;                 /* the stick walks instead of turning him (see input) */
        if (cool) cool--;
        if (settings.gestures && fp && !(last.flags & VR_PAD_OFF)) {
            if (extra == 0 && standing > 1.3f && !cool) {                       /* really crouching makes Snake crouch */
                float p = t.head.p.y / standing; if (last.stance == VR_STAND && p < 0.70f) { crossPulse = 2; cool = 24; byBody = true; } else if (last.stance == VR_SQUAT && byBody && p > 0.86f) { crossPulse = 2; cool = 24; byBody = false; } }
            if (last.weapon < 0 && !cool) for (int i = 0; i < 2; i++) { V3 v = t.velocity[i], fwd = rotate(t.head.q, {0, 0, -1}); if (t.handValid[i] && dot(v, fwd) > 1.9f) { circlePulse = 2; cool = 9; pulse = 0.7f; break; } }    /* a real punch */
            V3 ear = t.head * V3{f == 0 ? -0.1f : 0.1f, -0.02f, 0}; if (t.handValid[f] && length(t.grip[f].p - ear) < 0.17f && t.trigger[f] > 0.6f && !cool) { selectPulse = 2; cool = 45; } }    /* hand to ear: Codec */
        auto tap = [&](int &n, uint32_t b) { if (n) { n--; buttons |= b; } }; tap(crossPulse, CROSS); tap(circlePulse, CIRCLE); tap(selectPulse, SELECT);
        if (fp) rx = ry = 0;
    } else {
        weapons(false); if (t.primary[m]) buttons |= CIRCLE; if (t.secondary[m]) buttons |= CROSS; if (t.primary[f]) buttons |= SQUARE; if (t.secondary[f]) buttons |= TRIANGLE; if (t.stickClick[f]) buttons |= SELECT;
        if (t.squeeze[f] > 0.5f) buttons |= L1;
        if (t.squeeze[m] > 0.5f) buttons |= R1;
        if (t.trigger[f] > 0.5f) o.axis[4] = 32767;
        if (t.trigger[m] > 0.5f) o.axis[5] = 32767; }
    o.axis[0] = axis(lx); o.axis[1] = axis(-ly); o.axis[2] = axis(rx); o.axis[3] = axis(-ry); o.buttons = buttons; }
float Rig::takePulse(bool &both) { std::lock_guard<std::mutex> g(lock); both = hurt > 0; float p = std::max(pulse, hurt); pulse = hurt = 0; return p; }
