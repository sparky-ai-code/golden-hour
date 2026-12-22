// CPU light bake: irradiance probes on a regular grid, traced against the level BVH with two bounces.
#include "render.h"
#include "world.h"

GiVolume bakeGi(vec3 sunDir, vec3 sunCol, const std::vector<vec3>& sky, int skyW, int skyH) {
    GiVolume g; g.lo = {-34, -.4f, -103}; g.size = {66, 16, 115}; g.nx = 56; g.ny = 13; g.nz = 96;
    const int RAYS = 80; const size_t N = size_t(g.nx) * g.ny * g.nz;
    std::vector<vec3> dirs; for (int k = 0; k < RAYS; k++) { float z = 1 - (2 * k + 1.f) / RAYS, a = k * 2.399963f, r = std::sqrt(1 - z * z); dirs.push_back({r * std::cos(a), z, r * std::sin(a)}); }
    auto skyAt = [&](vec3 d) { int x = int((std::atan2(d.x, -d.z) / (2 * PI) + .5f) * skyW) % skyW, y = std::min(skyH - 1, int(std::acos(clampf(d.y, -1, 1)) / PI * skyH)); return sky[size_t(y) * skyW + x]; };
    static const float refl[M_COUNT] = {.62f, .50f, .32f, .33f, .38f, .22f, .30f, .40f, .55f, .10f, .3f, .55f, .4f, .42f, .4f, .4f, .25f, .4f, .4f, .6f, .7f, .5f, .5f, 0, 0, .05f, .4f, .1f, .55f, .4f, .4f};
    const Mesh& m = world.mesh; const Bvh& bvh = world.bvh;
    std::vector<vec3> ray(N * RAYS); std::vector<uint8_t> valid(N);
    struct Rec { vec3 alb; vec3 p, n; vec3 direct; bool hit; }; // cached hits so later bounces skip tracing
    std::vector<Rec> rec(N * RAYS);
    auto pos = [&](size_t i) { int x = int(i % g.nx), y = int(i / g.nx % g.ny), z = int(i / g.nx / g.ny); return g.lo + vec3((x + .5f) / g.nx, (y + .5f) / g.ny, (z + .5f) / g.nz) * g.size; };
    parallelFor(g.nz, [&](int z) {
        for (size_t i = size_t(z) * g.nx * g.ny; i < size_t(z + 1) * g.nx * g.ny; i++) {
            vec3 o = pos(i); int back = 0, close = 0;
            for (int k = 0; k < RAYS; k++) {
                Rec& r = rec[i * RAYS + k]; Hit h = bvh.trace(o, dirs[k], 90); r.hit = h.ok(); if (!r.hit) continue;
                const Vertex& v = m.v[m.i[h.tri * 3]]; bool thin = v.mat == M_CLOTH; bool isBack = dot(h.n, dirs[k]) > 0; if (isBack && !thin) back++; if (h.t < .15f) close++;
                r.n = isBack ? -h.n : h.n; r.p = h.p + r.n * .03f; r.alb = vec3(std::pow(v.col[0] / 255.f, 2.2f), std::pow(v.col[1] / 255.f, 2.2f), std::pow(v.col[2] / 255.f, 2.2f)) * refl[v.mat];
                float nl = dot(r.n, sunDir); r.direct = nl > 0 && !bvh.occluded(r.p, sunDir, 200) ? sunCol * (nl / PI) : vec3(0);
                if (v.mat == M_EMISSIVE) r.direct = vec3(0);
            }
            valid[i] = back < RAYS / 5 && close < RAYS / 3;
        }
    });
    for (auto& s : g.sh) s.assign(N * 4, 0);
    auto project = [&](const std::vector<float>* prev, std::vector<float>* dst) {
        parallelFor(g.nz, [&](int z) {
            for (size_t i = size_t(z) * g.nx * g.ny; i < size_t(z + 1) * g.nx * g.ny; i++) {
                float c[3][4] = {};
                if (valid[i]) for (int k = 0; k < RAYS; k++) {
                    const Rec& r = rec[i * RAYS + k]; vec3 L;
                    if (!r.hit) L = skyAt(dirs[k]);
                    else {
                        vec3 ind(0); if (prev) { vec3 q = (r.p + r.n * .7f - g.lo); int x = int(clampf(q.x / g.size.x * g.nx, 0, g.nx - 1.f)), y = int(clampf(q.y / g.size.y * g.ny, 0, g.ny - 1.f)), zz = int(clampf(q.z / g.size.z * g.nz, 0, g.nz - 1.f)); size_t j = (size_t(zz) * g.ny + y) * g.nx + x; for (int ch = 0; ch < 3; ch++) ind[ch] = std::max(0.f, prev[ch][j * 4] * r.n.x + prev[ch][j * 4 + 1] * r.n.y + prev[ch][j * 4 + 2] * r.n.z + prev[ch][j * 4 + 3]); }
                        L = r.alb * (r.direct + ind);
                    }
                    for (int ch = 0; ch < 3; ch++) { c[ch][0] += L[ch] * dirs[k].x; c[ch][1] += L[ch] * dirs[k].y; c[ch][2] += L[ch] * dirs[k].z; c[ch][3] += L[ch]; }
                }
                // Cosine-convolved L1, already divided by pi so it multiplies albedo directly.
                for (int ch = 0; ch < 3; ch++) { for (int a = 0; a < 3; a++) dst[ch][i * 4 + a] = c[ch][a] * 2.f / RAYS; dst[ch][i * 4 + 3] = c[ch][3] / RAYS; }
            }
        });
        // Probes buried in walls borrow from their valid neighbours so filtering never darkens a surface.
        std::vector<uint8_t> ok = valid;
        for (int pass = 0; pass < 4; pass++) { std::vector<uint8_t> next = ok; for (int z = 0; z < g.nz; z++) for (int y = 0; y < g.ny; y++) for (int x = 0; x < g.nx; x++) { size_t i = (size_t(z) * g.ny + y) * g.nx + x; if (ok[i]) continue; float w = 0, s[3][4] = {}; for (int d = 0; d < 6; d++) { int X = x + (d == 0) - (d == 1), Y = y + (d == 2) - (d == 3), Z = z + (d == 4) - (d == 5); if (X < 0 || Y < 0 || Z < 0 || X >= g.nx || Y >= g.ny || Z >= g.nz) continue; size_t j = (size_t(Z) * g.ny + Y) * g.nx + X; if (!ok[j]) continue; w++; for (int ch = 0; ch < 3; ch++) for (int a = 0; a < 4; a++) s[ch][a] += dst[ch][j * 4 + a]; } if (w > 0) { for (int ch = 0; ch < 3; ch++) for (int a = 0; a < 4; a++) dst[ch][i * 4 + a] = s[ch][a] / w; next[i] = 1; } } ok = next; }
    };
    std::vector<float> a[3], b[3]; for (int c = 0; c < 3; c++) { a[c] = g.sh[c]; b[c] = g.sh[c]; }
    project(nullptr, a); project(a, b); project(b, g.sh);
    return g;
}
