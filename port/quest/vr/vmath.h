#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 normalize(V3 a) { float l = length(a); return l > 1e-9f ? a * (1 / l) : V3{0, 0, 1}; }
inline V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }
struct Quat { float x = 0, y = 0, z = 0, w = 1; };
inline V3 rotate(Quat q, V3 v) { V3 u{q.x, q.y, q.z}, t = cross(u, v) * 2; return v + t * q.w + cross(u, t); }
inline Quat operator*(Quat a, Quat b) { return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; }
inline Quat yawQuat(float a) { return {0, std::sin(a / 2), 0, std::cos(a / 2)}; }
struct Pose { Quat q; V3 p; };
inline V3 operator*(Pose a, V3 v) { return rotate(a.q, v) + a.p; }
inline Pose operator*(Pose a, Pose b) { return {a.q * b.q, a * b.p}; }
inline Pose inverse(Pose a) { Quat c{-a.q.x, -a.q.y, -a.q.z, a.q.w}; return {c, rotate(c, a.p) * -1}; }
struct M4 { float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; };     /* column-major */
inline M4 operator*(const M4 &a, const M4 &b) { M4 r; for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) { r.m[c * 4 + i] = 0; for (int k = 0; k < 4; k++) r.m[c * 4 + i] += a.m[k * 4 + i] * b.m[c * 4 + k]; } return r; }
inline M4 toMat(Pose p) { V3 x = rotate(p.q, {1, 0, 0}), y = rotate(p.q, {0, 1, 0}), z = rotate(p.q, {0, 0, 1}); return {{x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, p.p.x, p.p.y, p.p.z, 1}}; }
struct Fov { float left, right, up, down; };                                       /* radians, as in OpenXR */
inline M4 projection(Fov f, float n, float fa) {
    float l = std::tan(f.left), r = std::tan(f.right), u = std::tan(f.up), d = std::tan(f.down); M4 m; std::memset(m.m, 0, 64);
    m.m[0] = 2 / (r - l); m.m[5] = 2 / (u - d); m.m[8] = (r + l) / (r - l); m.m[9] = (u + d) / (u - d); m.m[10] = -(fa + n) / (fa - n); m.m[11] = -1; m.m[14] = -2 * fa * n / (fa - n); return m; }
inline float clampf(float v, float a, float b) { return std::min(std::max(v, a), b); }
inline float wrapPi(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
/* Game angles: 4096 per turn, 0 = +Z, 1024 = +X. Same axes as our world, so heading = atan2(x, z). */
inline float headingOf(V3 d) { return std::atan2(d.x, d.z); }
inline int toGameAngle(float a) { return (int)std::lround(a * 4096 / 6.2831853f) & 4095; }
inline float fromGameAngle(int a) { return a * 6.2831853f / 4096; }
