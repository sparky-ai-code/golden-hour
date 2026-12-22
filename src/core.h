// Math, random and threading helpers shared by every module. Y is up, north is -Z, units are metres.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

constexpr float PI = 3.14159265f;
inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float sat(float x) { return clampf(x, 0, 1); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float a, float b, float x) { float t = sat((x - a) / (b - a)); return t * t * (3 - 2 * t); }
// Frame-rate independent exponential approach.
inline float damp(float a, float b, float rate, float dt) { return mix(b, a, std::exp(-rate * dt)); }

struct vec2 { float x = 0, y = 0; };
struct vec3 {
    float x = 0, y = 0, z = 0;
    vec3() = default;
    constexpr vec3(float a) : x(a), y(a), z(a) {}
    constexpr vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    float& operator[](int i) { return (&x)[i]; }
    float operator[](int i) const { return (&x)[i]; }
    vec3& operator+=(vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    vec3& operator-=(vec3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};
inline vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline vec2 operator-(vec2 a, vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline vec2 operator*(vec2 a, float s) { return {a.x * s, a.y * s}; }
inline vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline vec3 operator-(vec3 a) { return {-a.x, -a.y, -a.z}; }
inline vec3 operator*(vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline vec3 operator*(float s, vec3 a) { return a * s; }
inline vec3 operator*(vec3 a, vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline vec3 operator/(vec3 a, float s) { return a * (1 / s); }
inline float dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline vec3 cross(vec3 a, vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(vec3 a) { return std::sqrt(dot(a, a)); }
inline float len(vec2 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
inline vec3 norm(vec3 a) { float l = len(a); return l > 1e-9f ? a / l : vec3(0, 1, 0); }
inline vec3 mix(vec3 a, vec3 b, float t) { return a + (b - a) * t; }
inline vec3 vmin(vec3 a, vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline vec3 vmax(vec3 a, vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline vec3 vabs(vec3 a) { return {std::fabs(a.x), std::fabs(a.y), std::fabs(a.z)}; }
inline vec3 flat(vec3 a) { return {a.x, 0, a.z}; }
// Yaw 0 looks north; positive yaw turns right (east). Pitch up is positive.
inline vec3 dirFromAngles(float yaw, float pitch) {
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
inline float wrapAngle(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

// Column-major, matching GL.
struct mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    vec3 col(int i) const { return {m[i * 4], m[i * 4 + 1], m[i * 4 + 2]}; }
    void setCol(int i, vec3 v) { m[i * 4] = v.x; m[i * 4 + 1] = v.y; m[i * 4 + 2] = v.z; }
    vec3 point(vec3 p) const { return col(0) * p.x + col(1) * p.y + col(2) * p.z + col(3); }
    vec3 dir(vec3 p) const { return col(0) * p.x + col(1) * p.y + col(2) * p.z; }
};
inline mat4 operator*(const mat4& a, const mat4& b) {
    mat4 r;
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + i] * b.m[c * 4 + k];
            r.m[c * 4 + i] = s;
        }
    return r;
}
inline mat4 basis(vec3 x, vec3 y, vec3 z, vec3 t) { mat4 r; r.setCol(0, x); r.setCol(1, y); r.setCol(2, z); r.setCol(3, t); return r; }
inline mat4 T(vec3 t) { mat4 r; r.setCol(3, t); return r; }
inline mat4 T(float x, float y, float z) { return T(vec3(x, y, z)); }
inline mat4 S(vec3 s) { mat4 r; r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
inline mat4 RX(float a) { float c = std::cos(a), s = std::sin(a); return basis({1, 0, 0}, {0, c, s}, {0, -s, c}, {}); }
inline mat4 RY(float a) { float c = std::cos(a), s = std::sin(a); return basis({c, 0, -s}, {0, 1, 0}, {s, 0, c}, {}); }
inline mat4 RZ(float a) { float c = std::cos(a), s = std::sin(a); return basis({c, s, 0}, {-s, c, 0}, {0, 0, 1}, {}); }
inline mat4 rigidInverse(const mat4& a) {
    vec3 x = a.col(0), y = a.col(1), z = a.col(2), t = a.col(3);
    return basis({x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}, {-dot(x, t), -dot(y, t), -dot(z, t)});
}
inline mat4 inverse(const mat4& a) {
    const float* m = a.m; mat4 out; float inv[16];
    inv[0] = m[5]*m[10]*m[15]-m[5]*m[11]*m[14]-m[9]*m[6]*m[15]+m[9]*m[7]*m[14]+m[13]*m[6]*m[11]-m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15]+m[4]*m[11]*m[14]+m[8]*m[6]*m[15]-m[8]*m[7]*m[14]-m[12]*m[6]*m[11]+m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15]-m[4]*m[11]*m[13]-m[8]*m[5]*m[15]+m[8]*m[7]*m[13]+m[12]*m[5]*m[11]-m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]+m[4]*m[10]*m[13]+m[8]*m[5]*m[14]-m[8]*m[6]*m[13]-m[12]*m[5]*m[10]+m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15]+m[1]*m[11]*m[14]+m[9]*m[2]*m[15]-m[9]*m[3]*m[14]-m[13]*m[2]*m[11]+m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15]-m[0]*m[11]*m[14]-m[8]*m[2]*m[15]+m[8]*m[3]*m[14]+m[12]*m[2]*m[11]-m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15]+m[0]*m[11]*m[13]+m[8]*m[1]*m[15]-m[8]*m[3]*m[13]-m[12]*m[1]*m[11]+m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14]-m[0]*m[10]*m[13]-m[8]*m[1]*m[14]+m[8]*m[2]*m[13]+m[12]*m[1]*m[10]-m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15]-m[1]*m[7]*m[14]-m[5]*m[2]*m[15]+m[5]*m[3]*m[14]+m[13]*m[2]*m[7]-m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15]+m[0]*m[7]*m[14]+m[4]*m[2]*m[15]-m[4]*m[3]*m[14]-m[12]*m[2]*m[7]+m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15]-m[0]*m[7]*m[13]-m[4]*m[1]*m[15]+m[4]*m[3]*m[13]+m[12]*m[1]*m[7]-m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]+m[0]*m[6]*m[13]+m[4]*m[1]*m[14]-m[4]*m[2]*m[13]-m[12]*m[1]*m[6]+m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11]+m[1]*m[7]*m[10]+m[5]*m[2]*m[11]-m[5]*m[3]*m[10]-m[9]*m[2]*m[7]+m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11]-m[0]*m[7]*m[10]-m[4]*m[2]*m[11]+m[4]*m[3]*m[10]+m[8]*m[2]*m[7]-m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]+m[0]*m[7]*m[9]+m[4]*m[1]*m[11]-m[4]*m[3]*m[9]-m[8]*m[1]*m[7]+m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10]-m[0]*m[6]*m[9]-m[4]*m[1]*m[10]+m[4]*m[2]*m[9]+m[8]*m[1]*m[6]-m[8]*m[2]*m[5];
    float det = m[0]*inv[0]+m[1]*inv[4]+m[2]*inv[8]+m[3]*inv[12];
    for (int i = 0; i < 16; i++) out.m[i] = inv[i] / det;
    return out;
}
// Matrix whose -Z looks along f.
inline mat4 lookAlong(vec3 pos, vec3 f, vec3 up = {0, 1, 0}) {
    f = norm(f); vec3 r = norm(cross(f, up)); return basis(r, cross(r, f), -f, pos);
}
// Matrix whose +Y runs from a to b, with +Z leaning toward `fwd`. Limbs are modelled hanging along Y.
inline mat4 boneFrame(vec3 a, vec3 b, vec3 fwd) {
    vec3 y = norm(b - a), x = norm(cross(y, fwd)); return basis(x, y, cross(x, y), a);
}
// Reversed-Z infinite perspective for a zero-to-one clip volume.
inline mat4 perspective(float fovY, float aspect, float nearZ) {
    mat4 r; float f = 1 / std::tan(fovY / 2);
    std::memset(r.m, 0, sizeof r.m);
    r.m[0] = f / aspect; r.m[5] = f; r.m[11] = -1; r.m[14] = nearZ;
    return r;
}
inline mat4 ortho(float w, float h, float zn, float zf) {
    mat4 r; r.m[0] = 2 / w; r.m[5] = 2 / h; r.m[10] = -1 / (zf - zn); r.m[14] = -zn / (zf - zn); return r;
}

struct Rng {
    uint32_t s = 1;
    explicit Rng(uint32_t seed = 1) : s(seed * 747796405u + 2891336453u) {}
    uint32_t next() { s = s * 747796405u + 2891336453u; uint32_t w = ((s >> ((s >> 28) + 4)) ^ s) * 277803737u; return (w >> 22) ^ w; }
    float f() { return (next() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * f(); }
    int i(int n) { return int(next() % uint32_t(n)); }
    bool chance(float p) { return f() < p; }
    vec3 unit() { float z = range(-1, 1), a = range(0, 2 * PI), r = std::sqrt(1 - z * z); return {r * std::cos(a), z, r * std::sin(a)}; }
};

inline float hash3(int x, int y, int z) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
}
inline float noise3(vec3 p) {
    int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z));
    float fx = p.x - x, fy = p.y - y, fz = p.z - z;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    auto L = [&](int dy, int dz) { return mix(hash3(x, y + dy, z + dz), hash3(x + 1, y + dy, z + dz), fx); };
    return mix(mix(L(0, 0), L(1, 0), fy), mix(L(0, 1), L(1, 1), fy), fz);
}

inline void parallelFor(int n, const std::function<void(int)>& fn) {
    int count = std::max(1u, std::thread::hardware_concurrency());
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < std::min(count, n); t++)
        pool.emplace_back([&] { for (int i; (i = next++) < n;) fn(i); });
    for (auto& t : pool) t.join();
}
