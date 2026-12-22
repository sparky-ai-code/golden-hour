// Walkable grid, A* paths, cover points and character collision, all derived from the level's box colliders.
#include "game.h"
#include <queue>
namespace {
constexpr float CELL = .5f, X0 = -31, Z0 = -101; constexpr int NX = 120, NZ = 222;
std::vector<uint8_t> open_; std::vector<float> clearance;
int cellOf(vec3 p) { int x = int((p.x - X0) / CELL), z = int((p.z - Z0) / CELL); return x < 0 || z < 0 || x >= NX || z >= NZ ? -1 : z * NX + x; }
vec3 centre(int c) { return {X0 + (c % NX + .5f) * CELL, 0, Z0 + (c / NX + .5f) * CELL}; }
vec3 toLocal(const Solid& s, vec3 p) { vec3 d = p - s.c; float c = std::cos(s.yaw), n = std::sin(s.yaw); return {d.x * c - d.z * n, d.y, d.x * n + d.z * c}; }
vec3 toWorld(const Solid& s, vec3 d) { float c = std::cos(s.yaw), n = std::sin(s.yaw); return {d.x * c + d.z * n, d.y, -d.x * n + d.z * c}; }
}
float groundAt(vec3 p, float step) { float g = 0; for (auto& s : world.solids) { float top = s.c.y + s.h.y; if (top > p.y + step || top <= g || s.h.y <= 0) continue; vec3 l = toLocal(s, p); if (std::fabs(l.x) < s.h.x + .12f && std::fabs(l.z) < s.h.z + .12f) g = top; } return g; }
void collide(vec3& p, float r, float height) {
    for (int it = 0; it < 3; it++) for (auto& s : world.solids) {
        if (s.h.y <= 0 || s.c.y + s.h.y < p.y + .42f || s.c.y - s.h.y > p.y + height) continue; vec3 l = toLocal(s, p); float dx = std::fabs(l.x) - s.h.x, dz = std::fabs(l.z) - s.h.z; if (dx > r || dz > r) continue;
        vec3 push(0); if (dx <= 0 && dz <= 0) { if (dx > dz) push.x = (r - dx) * (l.x < 0 ? -1.f : 1.f); else push.z = (r - dz) * (l.z < 0 ? -1.f : 1.f); }
        else { vec3 q(std::max(dx, 0.f), 0, std::max(dz, 0.f)); float d = len(q); if (d >= r) continue; push = q * ((r - d) / d); push.x *= l.x < 0 ? -1.f : 1.f; push.z *= l.z < 0 ? -1.f : 1.f; }
        p += toWorld(s, push);
    }
    p.x = clampf(p.x, -30, 27.5f); p.z = clampf(p.z, -99.6f, 8);
}
namespace nav {
std::vector<vec3> cover;
void build() {
    open_.assign(NX * NZ, 1); cover.clear();
    for (int c = 0; c < NX * NZ; c++) { vec3 p = centre(c); for (auto& s : world.solids) { if (s.c.y + s.h.y < .45f || s.c.y - s.h.y > 1.7f) continue; vec3 l = toLocal(s, p); if (std::fabs(l.x) < s.h.x + .36f && std::fabs(l.z) < s.h.z + .36f) { open_[c] = 0; break; } } }
    // Flood from the street so sealed interiors never become spawn or cover spots.
    std::vector<uint8_t> seen(NX * NZ, 0); std::vector<int> st{cellOf({0, 0, -8})}; if (open_[st[0]]) seen[st[0]] = 1; while (!st.empty()) { int c = st.back(); st.pop_back(); int x = c % NX, z = c / NX; for (auto [a, b] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) { int X = x + a, Z = z + b; if (X < 0 || Z < 0 || X >= NX || Z >= NZ) continue; int n = Z * NX + X; if (open_[n] && !seen[n]) { seen[n] = 1; st.push_back(n); } } } open_ = seen;
    for (auto& s : world.solids) if (s.low && s.c.y + s.h.y > .7f) for (int e = 0; e < 4; e++) { float hx = e < 2 ? 0 : s.h.x + .55f, hz = e < 2 ? s.h.z + .55f : 0; float along = e < 2 ? s.h.x : s.h.z; for (float t = -along + .3f; t <= along; t += .9f) { vec3 l(hx * (e == 3 ? -1 : 1), 0, hz * (e == 1 ? -1 : 1)); if (e < 2) l.x = t; else l.z = t; vec3 w = flat(s.c) + toWorld(s, l); if (walkable(w)) cover.push_back(w); } }
    fprintf(stderr, "nav: %zu cover points\n", cover.size());
}
bool walkable(vec3 p) { int c = cellOf(p); return c >= 0 && open_[c]; }
vec3 nearest(vec3 p) { if (walkable(p)) return flat(p); int c0 = cellOf(vmax(vec3(X0 + .1f, 0, Z0 + .1f), vmin(p, vec3(X0 + NX * CELL - .1f, 0, Z0 + NZ * CELL - .1f)))), x = c0 % NX, z = c0 / NX; for (int r = 1; r < 24; r++) { float best = 1e9f; vec3 q; for (int a = -r; a <= r; a++) for (int b = -r; b <= r; b++) { if (std::max(std::abs(a), std::abs(b)) != r) continue; int X = x + a, Z = z + b; if (X < 0 || Z < 0 || X >= NX || Z >= NZ || !open_[Z * NX + X]) continue; vec3 w = centre(Z * NX + X); float d = len(flat(w - p)); if (d < best) best = d, q = w; } if (best < 1e8f) return q; } return flat(p); }
bool path(vec3 a, vec3 b, std::vector<vec3>& out) {
    static std::vector<float> g; static std::vector<int> from; g.assign(NX * NZ, 1e9f); from.assign(NX * NZ, -1); int s = cellOf(nearest(a)), t = cellOf(nearest(b)); out.clear(); if (s < 0 || t < 0) return false;
    auto h = [&](int c) { float dx = std::fabs(float(c % NX - t % NX)), dz = std::fabs(float(c / NX - t / NX)); return std::max(dx, dz) + .414f * std::min(dx, dz); };
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> q; g[s] = 0; q.push({h(s), s});
    while (!q.empty()) { auto [f, c] = q.top(); q.pop(); if (c == t) break; if (f > g[c] + h(c) + 1e-3f) continue; int x = c % NX, z = c / NX; for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { if (!dx && !dz) continue; int X = x + dx, Z = z + dz; if (X < 0 || Z < 0 || X >= NX || Z >= NZ) continue; int n = Z * NX + X; if (!open_[n] || (dx && dz && (!open_[z * NX + X] || !open_[Z * NX + x]))) continue; float ng = g[c] + (dx && dz ? 1.414f : 1); if (ng < g[n]) { g[n] = ng; from[n] = c; q.push({ng + h(n), n}); } } }
    if (from[t] < 0 && s != t) return false; std::vector<vec3> raw; for (int c = t; c >= 0; c = from[c]) raw.push_back(centre(c)); std::reverse(raw.begin(), raw.end());
    auto clear = [&](vec3 u, vec3 v) { float L = len(v - u); int n = int(L / .2f) + 1; for (int k = 0; k <= n; k++) if (!walkable(mix(u, v, float(k) / n))) return false; return true; };
    for (size_t k = 0; k < raw.size();) { out.push_back(raw[k]); size_t j = k + 1; while (j + 1 < raw.size() && j - k < 24 && clear(raw[k], raw[j + 1])) j++; k = j; } return true;
}
}
