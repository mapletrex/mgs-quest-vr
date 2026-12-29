#include "bare.h"
static Quat fromAxes(V3 x, V3 y, V3 z) {
    float w = 1 + x.x + y.y + z.z; if (w > 0.01f) { w = std::sqrt(w) / 2; return {(y.z - z.y) / (4 * w), (z.x - x.z) / (4 * w), (x.y - y.x) / (4 * w), w}; }
    if (x.x >= y.y && x.x >= z.z) { float s = std::sqrt(1 + x.x - y.y - z.z) * 2; return {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}; }
    if (y.y >= z.z) { float s = std::sqrt(1 + y.y - x.x - z.z) * 2; return {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}; }
    float s = std::sqrt(1 + z.z - x.x - y.y) * 2; return {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s}; }
static Quat blend(Quat a, Quat b, float k) { if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = {-b.x, -b.y, -b.z, -b.w}; Quat q{a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w + (b.w - a.w) * k}; float l = 1 / std::max(1e-6f, std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w)); return {q.x * l, q.y * l, q.z * l, q.w * l}; }
/* A controller's grip: X through the palm toward the right, -Z from the little finger to the thumb. */
static Quat gripOf(Quat palm, int h) { V3 x = rotate(palm, {1, 0, 0}), y = rotate(palm, {0, 1, 0}), z = rotate(palm, {0, 0, 1}); return h ? fromAxes(y, z, x) : fromAxes(y * -1, z, x * -1); }
void BareHands::update(const HandSample s[2], const bool controller[2], double now, Tracked &t) {
    const float dt = last > 0 ? clampf(float(now - last), 0.001f, 0.1f) : 0.011f; last = now; const float yaw = headingOf(rotate(t.head.q, {0, 0, -1}));
    for (int h = 0; h < 2; h++) { One &o = hand[h]; const HandSample &n = s[h]; if (controller[h]) { o = {}; continue; }
        if (n.active) {
            V3 v = n.velocityKnown ? n.velocity : o.on && now - o.at < 0.1 ? (n.palm.p - o.raw) * (1 / dt) : V3{}; if (length(v) > 14) v = {};
            o.raw = n.palm.p;
            if (!o.on) { o.on = true; o.palm = n.palm; o.v = {}; o.since = now; o.fresh = 4; }
            else if (now - o.at > 0.06) { o.back = now; o.fresh = 3; }      /* back in the picture: glide there, and do not take the way for a blow */
            /* Calm when still, straight through when fast. */
            const float speed = length(v), settle = now - o.back < 0.12 ? 0.04f : speed > 0.6f ? 0.0f : 0.022f * (1 - speed / 0.6f), k = settle > 0 ? 1 - std::exp(-dt / settle) : 1; o.palm.p = lerp(o.palm.p, n.palm.p, k); o.palm.q = blend(o.palm.q, n.palm.q, std::max(k, 0.5f));
            if (o.fresh > 0) { o.fresh--; o.v = o.v * 0.5f; } else o.v = lerp(o.v, v, 0.6f); o.at = now;
            float curl = 0; for (int i = 1; i < 5; i++) { V3 d = n.tip[i] - n.knuckle[i]; float along = dot(d, rotate(n.palm.q, {0, 0, -1})); o.reach[i] = clampf(std::max(o.reach[i], length(d)), 0.05f, 0.12f); curl += clampf((1 - along / o.reach[i]) / 0.95f, 0, 1) * 0.25f; }
            const float across = length(n.tip[0] - n.knuckle[1]); float thumb = clampf((0.085f - across) / 0.05f, 0, 1); const float close = length(n.tip[0] - n.tip[1]); o.pinch = curl < 0.72f && close < (o.pinch ? 0.032f : 0.018f);
            const float f = clampf(dt / 0.035f, 0, 1); o.curl += (clampf((curl - 0.06f) / 0.72f, 0, 1) - o.curl) * f; o.thumb += (thumb - o.thumb) * f;
        } else if (o.on) { const float gone = float(now - o.at); o.pinch = false; if (gone > 6) { o = {}; continue; }
            if (gone < 0.12f) { o.palm.p = o.palm.p + o.v * dt; o.v = o.v * std::exp(-dt * 11); }      /* a blow that left the picture still lands */
            else { o.v = {}; const float side = h ? 1.f : -1.f; V3 f{std::sin(yaw), 0, std::cos(yaw)}, r{-f.z, 0, f.x}, home = t.head.p + r * (0.17f * side) + f * 0.26f + V3{0, -0.36f, 0}; o.palm.p = lerp(o.palm.p, home, clampf(dt * 5, 0, 1)); } }
        if (!o.on) continue;
        t.handValid[h] = t.bare[h] = true; t.grip[h] = {gripOf(o.palm.q, h), o.palm.p}; t.aim[h] = o.palm; t.velocity[h] = o.v; t.curl[h] = o.curl; t.thumb[h] = o.thumb; t.pinch[h] = o.pinch;
        t.trigger[h] = t.squeeze[h] = t.stickX[h] = t.stickY[h] = 0; t.touch[h] = t.stickClick[h] = t.primary[h] = t.secondary[h] = false; } }
