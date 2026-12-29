#include "body.h"
#include <cstring>
static V3 vec(const float *f) { return {f[0], f[1], f[2]}; }
static V3 col(const float *m, int c) { return {m[c], m[4 + c], m[8 + c]}; }
static V3 at(const float *m, V3 p) { return col(m, 0) * p.x + col(m, 1) * p.y + col(m, 2) * p.z + col(m, 3); }
static void put(float *m, const M33 &r, V3 p) { V3 c[4] = {r.x, r.y, r.z, p}; for (int i = 0; i < 4; i++) { m[i] = c[i].x; m[4 + i] = c[i].y; m[8 + i] = c[i].z; } }
static M33 mul(const M33 &a, const M33 &b) { auto f = [&](V3 v) { return a.x * v.x + a.y * v.y + a.z * v.z; }; return {f(b.x), f(b.y), f(b.z)}; }
static M33 flip(const M33 &a) { return {{a.x.x, a.y.x, a.z.x}, {a.x.y, a.y.y, a.z.y}, {a.x.z, a.y.z, a.z.z}}; }      /* transpose = inverse of a rotation */
static M33 frame(V3 back, V3 front) {                          /* Y along `back`, Z as close to `front` as it can be */
    V3 y = normalize(back), z = front - y * dot(front, y); if (length(z) < 1e-4f) z = std::fabs(y.x) < 0.9f ? V3{1, 0, 0} - y * y.x : V3{0, 0, 1} - y * y.z; z = normalize(z); return {cross(y, z), y, z}; }
static V3 spin(V3 v, V3 axis, float a) { float c = std::cos(a), s = std::sin(a); return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1 - c)); }
static V3 about2(V3 v, float a) { float c = std::cos(a), q = std::sin(a); return {v.x * c + v.z * q, v.y, -v.x * q + v.z * c}; }
void Body::solve(const VrScene &s, float (*m)[12], int n, const BodyDrive &d, float dt) {
    const VrArm &R = s.arm[1], &L = s.arm[0]; if (R.hand < 0 || s.torso < 0 || R.hand >= n || s.torso >= n) return;
    if (!known) { known = true; yaw = d.headYaw; }
    float speed = length(d.travel); yaw = d.chestKnown ? d.chest : chestTurn(yaw, d.headYaw, speed, s.stance == VR_GROUND, dt);
    V3 face{std::sin(yaw), 0, std::cos(yaw)};
    /* Move the whole body so its shoulders sit where yours are: a hand and a half below your eyes, a little behind. */
    V3 neck = L.hand >= 0 ? (at(m[s.torso], vec(L.shoulder)) + at(m[s.torso], vec(R.shoulder))) * 0.5f : at(m[s.torso], s.neck >= 0 ? vec(s.neck_at) : V3{0, 400, 0}), headFwd{std::sin(d.headYaw), 0, std::cos(d.headYaw)};
    float drop = s.stance == VR_GROUND ? 130.f : 285.f, behind = s.stance == VR_GROUND ? 210.f : 110.f; V3 want = d.head * 1000 - headFwd * behind + V3{0, -drop, 0}; float tall = neck.y - s.foot, scale = s.stance == VR_STAND && tall > 700 ? clampf((want.y - s.foot) / tall, 0.92f, 1.14f) : 1;
    float turn = yaw - fromGameAngle(s.root_turn), c = std::cos(turn), q = std::sin(turn); auto about = [&](V3 v) { return V3{v.x * c + v.z * q, v.y, -v.x * q + v.z * c}; };
    float knee[2] = {0, 0}, thigh[2] = {0, 0};
    for (int i = 0; i < n; i++) { M33 r{about(col(m[i], 0)), about(col(m[i], 1)), about(col(m[i], 2))}; V3 p = about((col(m[i], 3) - neck) * scale) + want; for (V3 *v : {&r.x, &r.y, &r.z}) *v = *v * scale; put(m[i], r, p); }
    /* Legs: his own run plays when you run. For slow steps, which the game never drew, swing them here. */
    float slow = s.stance == VR_STAND && speed > 0.15f && speed < 2.0f && s.leg[0].hand >= 0 && s.leg[1].hand >= 0 ? 1.f : 0; stride += (slow - stride) * clampf(dt * 7, 0, 1); step += dt * (3.2f + speed * 2.6f);
    V3 right{-face.z, 0, face.x}, go = speed > 0.05f ? d.travel * (1 / speed) : face; bool legs = s.leg[0].hand >= 0 && s.leg[1].hand >= 0;
    if (stride > 0.02f) { float a = 0.42f * stride * clampf(speed / 1.2f, 0.4f, 1); V3 axis{-go.z, 0, go.x};
        for (int k = 0; k < 2; k++) { const VrArm &g = s.leg[k]; if (g.upper < 0 || g.fore < 0 || g.hand >= n || g.upper >= n || g.fore >= n) continue; float ph = step + (k ? 3.14159265f : 0); thigh[k] = std::sin(ph) * a; knee[k] = std::max(0.f, std::cos(ph)) * a * 1.5f;
            int ids[3] = {g.upper, g.fore, g.hand}; V3 hip = col(m[g.upper], 3); for (int id : ids) { M33 r{spin(col(m[id], 0), axis, thigh[k]), spin(col(m[id], 1), axis, thigh[k]), spin(col(m[id], 2), axis, thigh[k])}; put(m[id], r, hip + spin(col(m[id], 3) - hip, axis, thigh[k])); }
            V3 kn = col(m[g.fore], 3), kx = right; for (int j = 1; j < 3; j++) { int id = ids[j]; M33 r{spin(col(m[id], 0), kx, -knee[k]), spin(col(m[id], 1), kx, -knee[k]), spin(col(m[id], 2), kx, -knee[k])}; put(m[id], r, kn + spin(col(m[id], 3) - kn, kx, -knee[k])); } } }
    /* Running sideways or backwards: the hips turn to where you are going, the chest stays with you. */
    float side = 0; if (legs && speed >= 1.2f && s.stance == VR_STAND) { side = wrapPi(headingOf(go) - yaw); if (std::fabs(side) > 1.75f) side = wrapPi(side + 3.14159265f); side = clampf(side * 0.75f, -1.1f, 1.1f); } hips += (side - hips) * clampf(dt * 8, 0, 1);
    if (legs && std::fabs(hips) > 0.02f) { V3 mid = (col(m[s.leg[0].upper], 3) + col(m[s.leg[1].upper], 3)) * 0.5f, up{0, 1, 0};
        for (int i = 0; i < n; i++) { if (i == s.torso || i == s.neck || i == s.head_piece) continue; bool arm = false; for (auto &a : s.arm) if (i == a.upper || i == a.fore || i == a.hand) arm = true; if (arm) continue;
            M33 r{spin(col(m[i], 0), up, hips), spin(col(m[i], 1), up, hips), spin(col(m[i], 2), up, hips)}; put(m[i], r, mid + spin(col(m[i], 3) - mid, up, hips)); } }
    /* Arms: two bones from the shoulder to your hand, the elbow where your wrist says it is. */
    for (int k = 0; k < 2; k++) { const VrArm &a = k ? R : L; if (a.hand < 0 || a.upper >= n || a.fore >= n || a.hand >= n) continue;
        V3 S = at(m[s.torso], vec(a.shoulder)); shoulder[k] = S; if (!d.valid[k]) { elbow[k] = col(m[a.fore], 3); wrist[k] = col(m[a.hand], 3); continue; }
        const float *h = d.bone[k].m; V3 W = col(h, 3); V3 eu = vec(a.elbow), ef = vec(a.wrist); float u = length(eu), f = length(ef); if (u < 20 || f < 20) continue;
        V3 to = W - S; float dist = length(to), reach = u + f; if (dist > reach * 0.985f) { V3 slide = to * (std::min(dist - reach * 0.985f, 130.f) / dist); S = S + slide; to = W - S; dist = length(to); }      /* a reaching shoulder comes along */
        float grow = dist > reach * 0.999f ? dist / (reach * 0.999f) : 1; float U = u * grow, F = f * grow; dist = std::max(dist, std::fabs(U - F) + 5); V3 dir = normalize(to), out = V3{-face.z, 0, face.x} * (k ? 1.f : -1.f);
        V3 hint = W + col(h, 1) * F, mid = (S + W) * 0.5f, pole = V3{0, -1, 0} * 0.75f + out * 0.45f + face * -0.25f + normalize(hint - mid) * 0.9f; pole = pole - dir * dot(pole, dir);
        /* An elbow swings, it never flips: carry its direction with the body and turn it at a human speed. */
        V3 was = about2(keep[k], yaw), now = was - dir * dot(was, dir); if (length(now) < 0.05f) now = length(pole) > 0.05f ? pole : V3{0, -1, 0} + dir * dir.y; now = normalize(now); if (length(pole) > 0.12f) { V3 p = normalize(pole); float a = std::atan2(dot(cross(now, p), dir), dot(now, p)), most = 9 * dt; now = seen[k] ? spin(now, dir, clampf(a * clampf(dt * 16, 0, 1), -most, most)) : p; } seen[k] = true; pole = now; keep[k] = about2(now, -yaw);
        float along = clampf((U * U - F * F + dist * dist) / (2 * dist), -U, U), high = std::sqrt(std::max(0.f, U * U - along * along)); V3 E = S + dir * along + pole * high; shoulder[k] = S; elbow[k] = E; wrist[k] = W;
        M33 lu = frame(eu * -1, {0, 0, 1}), lf = frame(ef * -1, {0, 0, 1}), wu = frame(S - E, pole * -1), wf = frame(E - W, pole * -1);
        /* the forearm turns most of the way with the hand, the way real ones do */
        V3 hz = col(h, 2), ax = wf.y; hz = hz - ax * dot(hz, ax); if (length(hz) > 0.2f) { hz = normalize(hz); wf.z = normalize(spin(wf.z, ax, 0.6f * std::atan2(dot(cross(wf.z, hz), ax), dot(wf.z, hz)))); wf.x = cross(wf.y, wf.z); }
        M33 mu = mul(wu, flip(lu)), mf = mul(wf, flip(lf)); if (grow > 1) { auto longer = [&](M33 &r, V3 axis) { V3 g = normalize(axis); for (V3 *v : {&r.x, &r.y, &r.z}) *v = *v + g * (dot(*v, g) * (grow - 1)); }; longer(mu, S - E); longer(mf, E - W); }
        put(m[a.upper], mu, S); put(m[a.fore], mf, E); memcpy(m[a.hand], h, 48); } }

/* Right hand: fingers along -Y, they close toward +X, thumb toward +Z. The left is its mirror image across X, with a slightly longer block of fingers. */
struct HandShape { V3 knuckle, middle, tips, thumb; float a1, a2; };      /* the middle of each row; how far the drawn fingers are bent already (radians from straight) */
static const HandShape SHAPE[2] = {{{8, -75, 0}, {5.5f, -108, 0}, {-14, -140, 5}, {-39, -78, 37}, -0.08f, -0.55f}, {{-8, -73.5f, 0}, {-2.5f, -105.5f, 0}, {26.5f, -118.5f, 5}, {54.5f, -68, 37.5f}, 0.17f, 1.14f}};
int handRow(float x, float y, float z, bool thumb, bool right) {
    const float out = right ? x : -x; if (thumb) return out > 33 && z > 15 ? HAND_THUMB : HAND_PALM; if (y > -90) return HAND_PALM; if (right ? y < -115 || out > 18 : y < -125) return HAND_TIPS; return HAND_MIDDLE; }
void bendHand(bool right, float curl, float thumb, float asDrawn, float (*m)[12]) {
    const HandShape &s = SHAPE[right]; const float side = right ? 1.f : -1.f; for (int i = 0; i < HAND_ROWS; i++) { memset(m[i], 0, 48); m[i][0] = m[i][5] = m[i][10] = 1; } const float k = 1 - asDrawn; if (k <= 0) return;
    /* straight: a hand at ease is never flat. closed: the first joint square to the palm, the tips back to it. */
    const float b1 = 0.12f + curl * 1.33f, b2 = 0.42f + curl * 2.38f, r1 = (side * b1 - s.a1) * k, r2 = (side * b2 - s.a2) * k; const float long1 = 1 + (0.22f - 0.12f * curl) * k, long2 = 1 + 0.45f * (1 - curl) * k;      /* its fingers are short stubs: opening they come out to about their length */
    auto turn = [&](float *o, float a, V3 from, V3 to, float grow, float dir) {      /* about Z: down (-Y) swings toward +X. grow: longer along `dir`, the way it points when turned */
        const float c = std::cos(a), q = std::sin(a); float r[2][2] = {{c, -q}, {q, c}}; const float ux = std::sin(dir), uy = -std::cos(dir); float g[2][2] = {{1 + (grow - 1) * ux * ux, (grow - 1) * ux * uy}, {(grow - 1) * ux * uy, 1 + (grow - 1) * uy * uy}}, kk[2][2]; for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) kk[i][j] = g[i][0] * r[0][j] + g[i][1] * r[1][j];
        o[0] = kk[0][0]; o[1] = kk[0][1]; o[4] = kk[1][0]; o[5] = kk[1][1]; o[3] = to.x - kk[0][0] * from.x - kk[0][1] * from.y; o[7] = to.y - kk[1][0] * from.x - kk[1][1] * from.y; o[11] = 0; };
    turn(m[HAND_MIDDLE - 1], r1, s.knuckle, s.knuckle, long1, s.a1 + r1); const float *a = m[HAND_MIDDLE - 1]; V3 mid{a[0] * s.middle.x + a[1] * s.middle.y + a[3], a[4] * s.middle.x + a[5] * s.middle.y + a[7], 0};
    turn(m[HAND_TIPS - 1], r2, s.middle, mid, long2, s.a2 + r2);
    const V3 open{side * 26, -84, 68}, shut{side * 52, -84, 12}, at = lerp(open, shut, clampf(thumb, 0, 1)), d = (at - s.thumb) * k; m[HAND_THUMB - 1][3] = d.x; m[HAND_THUMB - 1][7] = d.y; m[HAND_THUMB - 1][11] = d.z; }
