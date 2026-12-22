#include "mesh.h"
#include <numeric>

uint32_t packNormal(vec3 n) {
    auto q = [](float f) { return uint32_t(int(std::lround(clampf(f, -1, 1) * 511)) & 1023); };
    return q(n.x) | q(n.y) << 10 | q(n.z) << 20;
}
vec3 unpackNormal(uint32_t n) {
    auto q = [](uint32_t b) { int i = int(b & 1023); return (i > 511 ? i - 1024 : i) / 511.0f; };
    return {q(n), q(n >> 10), q(n >> 20)};
}

uint32_t MeshBuilder::vert(vec3 p, vec3 n, float u, float v, float wear) {
    Vertex x;
    x.p = xf.point(p); x.n = packNormal(norm(xf.dir(n))); x.u = u * uvScale; x.v = v * uvScale;
    for (int k = 0; k < 3; k++) x.col[k] = uint8_t(sat(tint[k]) * 255 + 0.5f);
    x.col[3] = uint8_t(sat(sway) * 255);
    x.mat = mat; x.bone = bone; x.wear = uint8_t(sat(wear) * 255); x.pad = 0;
    out.v.push_back(x);
    return uint32_t(out.v.size() - 1);
}
static void idx(Mesh& m, uint32_t a, uint32_t b, uint32_t c) { m.i.insert(m.i.end(), {a, b, c}); }

void MeshBuilder::tri(vec3 a, vec3 b, vec3 c) {
    vec3 n = norm(cross(b - a, c - a)), t = norm(b - a), bt = cross(n, t);
    auto V = [&](vec3 p) { return vert(p, n, dot(p - a, t), dot(p - a, bt)); };
    uint32_t i = V(a), j = V(b), k = V(c); idx(out, i, j, k);
}
void MeshBuilder::quad(vec3 a, vec3 b, vec3 c, vec3 d) {
    quadUV(a, b, c, d, {0, 0}, {len(b - a), len(d - a)});
}
void MeshBuilder::quadUV(vec3 a, vec3 b, vec3 c, vec3 d, vec2 q, vec2 r) {
    vec3 n = norm(cross(c - a, d - b));
    uint32_t i = vert(a, n, q.x, q.y); vert(b, n, r.x, q.y); vert(c, n, r.x, r.y); vert(d, n, q.x, r.y);
    idx(out, i, i + 1, i + 2); idx(out, i, i + 2, i + 3);
}
void MeshBuilder::rect(float x0, float y0, float x1, float y1, float z) {
    if (x1 - x0 < 1e-4f || y1 - y0 < 1e-4f) return;
    quadUV({x0, y0, z}, {x1, y0, z}, {x1, y1, z}, {x0, y1, z}, {x0, y0}, {x1, y1});
}
// Axis triples so that cross(U, V) == N for each of the six faces.
static const vec3 FN[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
static const vec3 FU[6] = {{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
static const vec3 FV[6] = {{0,1,0},{0,1,0},{0,0,-1},{0,0,1},{0,1,0},{0,1,0}};

void MeshBuilder::box(vec3 c, vec3 s) {
    vec3 h = s * 0.5f;
    for (int f = 0; f < 6; f++) {
        vec3 n = FN[f] * h, u = FU[f] * h, v = FV[f] * h, o = c + n;
        float du = dot(c, FU[f]), dv = dot(c, FV[f]), hu = len(u), hv = len(v);
        quadUV(o - u - v, o + u - v, o + u + v, o - u + v, {du - hu, dv - hv}, {du + hu, dv + hv});
    }
}
void MeshBuilder::bevel(vec3 c, vec3 s, float r) {
    vec3 h = s * 0.5f; r = std::min(r, 0.49f * std::min(s.x, std::min(s.y, s.z)));
    vec3 in = h - vec3(r);
    for (int f = 0; f < 6; f++) {
        vec3 o = c + FN[f] * h, u = FU[f] * in, v = FV[f] * in;
        float du = dot(c, FU[f]), dv = dot(c, FV[f]), hu = len(u), hv = len(v);
        quadUV(o - u - v, o + u - v, o + u + v, o - u + v, {du - hu, dv - hv}, {du + hu, dv + hv});
    }
    // Edge strips blend normals between neighbouring faces, so a single strip reads as a rounded edge.
    for (int ax = 0; ax < 3; ax++) {
        int b = (ax + 1) % 3, d = (ax + 2) % 3;
        for (int k = 0; k < 4; k++) {
            float sb = k & 1 ? 1.f : -1.f, sd = k & 2 ? 1.f : -1.f;
            vec3 A(0), nB(0), nD(0); A[ax] = in[ax]; nB[b] = sb; nD[d] = sd;
            vec3 pB(0), pD(0); pB[b] = sb * h[b]; pB[d] = sd * in[d]; pD[b] = sb * in[b]; pD[d] = sd * h[d];
            uint32_t i0 = vert(c + pB - A, nB, 0, -in[ax], 1), i1 = vert(c + pB + A, nB, 0, in[ax], 1);
            uint32_t i2 = vert(c + pD + A, nD, r, in[ax], 1), i3 = vert(c + pD - A, nD, r, -in[ax], 1);
            if (sb * sd > 0) { idx(out, i0, i1, i2); idx(out, i0, i2, i3); } else { idx(out, i0, i2, i1); idx(out, i0, i3, i2); }
            // idx order is corrected below if it faces inward
            vec3 a = out.v[i0].p, e = cross(out.v[out.i[out.i.size() - 5]].p - a, out.v[out.i[out.i.size() - 4]].p - a);
            if (dot(e, xf.dir(nB + nD)) < 0) { size_t q = out.i.size(); std::swap(out.i[q - 5], out.i[q - 4]); std::swap(out.i[q - 2], out.i[q - 1]); }
        }
    }
    for (int k = 0; k < 8; k++) {
        vec3 s3(k & 1 ? 1.f : -1.f, k & 2 ? 1.f : -1.f, k & 4 ? 1.f : -1.f);
        uint32_t t[3];
        for (int a = 0; a < 3; a++) { vec3 p = in * s3, n(0); p[a] = h[a] * s3[a]; n[a] = s3[a]; t[a] = vert(c + p, n, 0, 0, 1); }
        if (s3.x * s3.y * s3.z > 0) idx(out, t[0], t[1], t[2]); else idx(out, t[0], t[2], t[1]);
    }
}
static void perp(vec3 d, vec3& x, vec3& z) { x = norm(cross(std::fabs(d.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0), d)); z = cross(x, d); }

void MeshBuilder::cyl(vec3 a, vec3 b, float ra, float rb, int seg, bool caps) {
    vec3 d = norm(b - a), x, z; perp(d, x, z);
    float L = len(b - a), slope = (ra - rb) / std::max(L, 1e-5f), r = std::max(ra, rb);
    uint32_t base = uint32_t(out.v.size());
    for (int i = 0; i <= seg; i++) {
        float t = 2 * PI * i / seg; vec3 o = x * std::cos(t) + z * std::sin(t), n = norm(o + d * slope);
        vert(a + o * ra, n, t * r, 0); vert(b + o * rb, n, t * r, L);
    }
    for (int i = 0; i < seg; i++) { uint32_t k = base + i * 2; idx(out, k, k + 1, k + 3); idx(out, k, k + 3, k + 2); }
    // cross(x, d) == z means increasing angle runs clockwise seen from +d.
    if (caps) for (int e = 0; e < 2; e++) {
        float R = e ? rb : ra; if (R < 1e-4f) continue;
        vec3 o = e ? b : a, n = e ? d : -d;
        uint32_t c = vert(o, n, 0, 0);
        for (int i = 0; i <= seg; i++) { float t = 2 * PI * i / seg; vert(o + (x * std::cos(t) + z * std::sin(t)) * R, n, std::cos(t) * R, std::sin(t) * R); }
        for (int i = 0; i < seg; i++) e ? idx(out, c, c + 2 + i, c + 1 + i) : idx(out, c, c + 1 + i, c + 2 + i);
    }
}
void MeshBuilder::lathe(vec3 base, const std::vector<vec2>& pr, int seg, bool smoothShade) {
    float run = 0;
    for (size_t k = 0; k + 1 < pr.size(); k++) {
        vec2 p = pr[k], q = pr[k + 1], e = q - p; float L = len(e); if (L < 1e-5f) continue;
        vec2 n0 = {e.y / L, -e.x / L}, n1 = n0;
        auto blend = [&](vec2 other) { vec2 s = n0 + other; float l = len(s); return l > 1.4f ? s * (1 / l) : n0; };
        if (smoothShade && k > 0) { vec2 g = pr[k] - pr[k - 1]; float l = len(g); if (l > 1e-5f) n0 = blend({g.y / l, -g.x / l}); }
        vec2 keep = {e.y / L, -e.x / L};
        if (smoothShade && k + 2 < pr.size()) { vec2 g = pr[k + 2] - q; float l = len(g); if (l > 1e-5f) { vec2 o = {g.y / l, -g.x / l}, s = keep + o; float m = len(s); if (m > 1.4f) n1 = s * (1 / m); } }
        uint32_t b = uint32_t(out.v.size());
        float r = std::max(p.x, q.x);
        for (int i = 0; i <= seg; i++) {
            float t = 2 * PI * i / seg, c = std::cos(t), s = std::sin(t);
            vert(base + vec3(c * p.x, p.y, s * p.x), {c * n0.x, n0.y, s * n0.x}, t * r, run);
            vert(base + vec3(c * q.x, q.y, s * q.x), {c * n1.x, n1.y, s * n1.x}, t * r, run + L);
        }
        for (int i = 0; i < seg; i++) { uint32_t j = b + i * 2; idx(out, j, j + 1, j + 3); idx(out, j, j + 3, j + 2); }
        run += L;
    }
}
void MeshBuilder::tube(const std::vector<vec3>& path, float r, int seg, float rEnd) {
    if (path.size() < 2) return;
    if (rEnd < 0) rEnd = r;
    uint32_t base = uint32_t(out.v.size()); float run = 0; vec3 x, z;
    for (size_t k = 0; k < path.size(); k++) {
        vec3 d = norm(path[std::min(k + 1, path.size() - 1)] - path[k ? k - 1 : 0]);
        if (!k) perp(d, x, z); else { x = norm(x - d * dot(x, d)); z = cross(x, d); run += len(path[k] - path[k - 1]); }
        float R = mix(r, rEnd, float(k) / (path.size() - 1));
        for (int i = 0; i <= seg; i++) { float t = 2 * PI * i / seg; vec3 o = x * std::cos(t) + z * std::sin(t); vert(path[k] + o * R, o, t * r, run); }
    }
    for (uint32_t k = 0; k + 1 < path.size(); k++)
        for (int i = 0; i < seg; i++) { uint32_t a = base + k * (seg + 1) + i, b = a + seg + 1; idx(out, a, b, b + 1); idx(out, a, b + 1, a + 1); }
}
void MeshBuilder::sphere(vec3 c, vec3 r, int seg) {
    uint32_t base = uint32_t(out.v.size()); int rows = seg / 2;
    for (int j = 0; j <= rows; j++)
        for (int i = 0; i <= seg; i++) {
            float a = PI * j / rows - PI / 2, t = 2 * PI * i / seg; vec3 n(std::cos(a) * std::cos(t), std::sin(a), std::cos(a) * std::sin(t));
            vert(c + n * r, norm({n.x / r.x, n.y / r.y, n.z / r.z}), t * r.x, a * r.y);
        }
    for (int j = 0; j < rows; j++)
        for (int i = 0; i < seg; i++) { uint32_t a = base + j * (seg + 1) + i, b = a + seg + 1; idx(out, a, b, b + 1); idx(out, a, b + 1, a + 1); }
}
static float cross2(vec2 a, vec2 b) { return a.x * b.y - a.y * b.x; }
void MeshBuilder::prism(const std::vector<vec2>& P, float z0, float z1, float bev) {
    int n = int(P.size());
    std::vector<vec2> in(P);
    if (bev > 0) for (int i = 0; i < n; i++) {
        vec2 e0 = P[i] - P[(i + n - 1) % n], e1 = P[(i + 1) % n] - P[i]; e0 = e0 * (1 / len(e0)); e1 = e1 * (1 / len(e1));
        vec2 m = {-e0.y - e1.y, e0.x + e1.x}; float d = 1 + e0.x * e1.x + e0.y * e1.y; in[i] = P[i] + m * (bev / std::max(d, 0.35f));
    }
    // Ear clipping handles concave outlines such as gun frames.
    std::vector<int> ring(n); std::iota(ring.begin(), ring.end(), 0);
    std::vector<std::array<int, 3>> tris;
    for (int guard = 0; ring.size() > 2 && guard < 4 * n; guard++) {
        int m = int(ring.size()); bool cut = false;
        for (int i = 0; i < m && !cut; i++) {
            int a = ring[(i + m - 1) % m], b = ring[i], c = ring[(i + 1) % m];
            if (cross2(in[b] - in[a], in[c] - in[b]) <= 1e-9f) continue;
            bool clear = true;
            for (int q : ring) if (q != a && q != b && q != c && cross2(in[b] - in[a], in[q] - in[a]) >= 0 && cross2(in[c] - in[b], in[q] - in[b]) >= 0 && cross2(in[a] - in[c], in[q] - in[c]) >= 0) { clear = false; break; }
            if (clear) { tris.push_back({a, b, c}); ring.erase(ring.begin() + i); cut = true; }
        }
        if (!cut) break;
    }
    for (int side = 0; side < 2; side++) {
        float z = side ? z1 : z0; vec3 nn(0, 0, side ? 1.f : -1.f); uint32_t b = uint32_t(out.v.size());
        for (auto& q : in) vert({q.x, q.y, z}, nn, q.x, q.y);
        for (auto& t : tris) side ? idx(out, b + t[0], b + t[1], b + t[2]) : idx(out, b + t[0], b + t[2], b + t[1]);
    }
    float run = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n; vec2 e = P[j] - P[i]; float L = len(e); if (L < 1e-6f) continue;
        vec3 nn(e.y / L, -e.x / L, 0); float w0 = z0 + bev, w1 = z1 - bev;
        uint32_t a = vert({P[i].x, P[i].y, w1}, nn, run, w1); vert({P[i].x, P[i].y, w0}, nn, run, w0); vert({P[j].x, P[j].y, w0}, nn, run + L, w0); vert({P[j].x, P[j].y, w1}, nn, run + L, w1);
        idx(out, a, a + 1, a + 2); idx(out, a, a + 2, a + 3);
        if (bev > 0) for (int side = 0; side < 2; side++) {
            float w = side ? w1 : w0, z = side ? z1 : z0; vec3 nz(0, 0, side ? 1.f : -1.f);
            uint32_t q = vert({P[i].x, P[i].y, w}, nn, 0, 0, 1); vert({P[j].x, P[j].y, w}, nn, L, 0, 1); vert({in[j].x, in[j].y, z}, nz, L, bev, 1); vert({in[i].x, in[i].y, z}, nz, 0, bev, 1);
            if (side) { idx(out, q, q + 1, q + 2); idx(out, q, q + 2, q + 3); } else { idx(out, q, q + 2, q + 1); idx(out, q, q + 3, q + 2); }
        }
        run += L;
    }
}
void MeshBuilder::rock(vec3 c, vec3 r, uint32_t seed) {
    // A box with jittered corners and flat facets reads as broken masonry.
    Rng g(seed); vec3 p[8];
    mat4 rot = RY(g.range(0, 6.28f)) * RX(g.range(-0.6f, 0.6f)) * RZ(g.range(-0.6f, 0.6f));
    for (int k = 0; k < 8; k++) {
        vec3 s(k & 1 ? 1.f : -1.f, k & 2 ? 1.f : -1.f, k & 4 ? 1.f : -1.f);
        p[k] = c + rot.dir(s * r * vec3(g.range(0.55f, 1), g.range(0.55f, 1), g.range(0.55f, 1)));
    }
    static const int q[6][4] = {{1, 5, 7, 3}, {4, 0, 2, 6}, {2, 3, 7, 6}, {4, 5, 1, 0}, {5, 4, 6, 7}, {0, 1, 3, 2}};
    for (auto& f : q) {
        vec3 a = p[f[0]], b = p[f[1]], d = p[f[2]], e = p[f[3]];
        if (dot(cross(d - a, e - b), (a + b + d + e) * 0.25f - c) < 0) std::swap(b, e);
        quad(a, b, d, e);
    }
}

void MeshBuilder::sdf(vec3 lo, vec3 hi, float cell, const SdfFn& d, const SurfFn& surf) {
    int nx = int((hi.x - lo.x) / cell) + 2, ny = int((hi.y - lo.y) / cell) + 2, nz = int((hi.z - lo.z) / cell) + 2;
    std::vector<float> g(size_t(nx) * ny * nz);
    auto at = [&](int x, int y, int z) -> float& { return g[(size_t(z) * ny + y) * nx + x]; };
    parallelFor(nz, [&](int z) { for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) at(x, y, z) = d(lo + vec3(float(x), float(y), float(z)) * cell); });
    std::vector<uint32_t> id(g.size(), ~0u);
    vec3 keep = tint; Mat keepM = mat;
    for (int z = 0; z + 1 < nz; z++) for (int y = 0; y + 1 < ny; y++) for (int x = 0; x + 1 < nx; x++) {
        float c[8]; int mask = 0;
        for (int k = 0; k < 8; k++) { c[k] = at(x + (k & 1), y + (k >> 1 & 1), z + (k >> 2)); mask |= (c[k] < 0) << k; }
        if (mask == 0 || mask == 255) continue;
        vec3 sum(0); int cnt = 0;
        for (int k = 0; k < 8; k++) for (int a = 0; a < 3; a++) {
            int j = k | 1 << a; if (j == k || (c[k] < 0) == (c[j] < 0)) continue;
            vec3 p(float(k & 1), float(k >> 1 & 1), float(k >> 2)); p[a] += c[k] / (c[k] - c[j]); sum += p; cnt++;
        }
        vec3 p = lo + (vec3(float(x), float(y), float(z)) + sum / float(cnt)) * cell;
        float e = cell * 0.35f;
        auto grad = [&](vec3 q) { return norm({d(q + vec3(e, 0, 0)) - d(q - vec3(e, 0, 0)), d(q + vec3(0, e, 0)) - d(q - vec3(0, e, 0)), d(q + vec3(0, 0, e)) - d(q - vec3(0, 0, e))}); };
        vec3 n = grad(p); p = p - n * clampf(d(p), -cell, cell) * 0.9f; // project onto the surface for crisp shapes
        Surf s = surf(p, n); mat = s.mat; tint = s.tint;
        vec3 an = vabs(n); float u, v; // box-projected uv
        if (an.y > an.x && an.y > an.z) u = p.x, v = p.z; else if (an.x > an.z) u = p.z, v = p.y; else u = p.x, v = p.y;
        id[(size_t(z) * ny + y) * nx + x] = vert(p, n, u, v, s.wear);
    }
    tint = keep; mat = keepM;
    auto I = [&](int x, int y, int z) { return id[(size_t(z) * ny + y) * nx + x]; };
    for (int z = 1; z + 1 < nz; z++) for (int y = 1; y + 1 < ny; y++) for (int x = 1; x + 1 < nx; x++) {
        bool s0 = at(x, y, z) < 0;
        for (int a = 0; a < 3; a++) {
            bool s1 = at(x + (a == 0), y + (a == 1), z + (a == 2)) < 0; if (s0 == s1) continue;
            int b = (a + 1) % 3, c = (a + 2) % 3; int B[3] = {0, 0, 0}, C[3] = {0, 0, 0}; B[b] = 1; C[c] = 1;
            uint32_t q0 = I(x - B[0] - C[0], y - B[1] - C[1], z - B[2] - C[2]), q1 = I(x - C[0], y - C[1], z - C[2]), q2 = I(x, y, z), q3 = I(x - B[0], y - B[1], z - B[2]);
            if (q0 == ~0u || q1 == ~0u || q2 == ~0u || q3 == ~0u) continue;
            if (s0) { idx(out, q0, q1, q2); idx(out, q0, q2, q3); } else { idx(out, q0, q2, q1); idx(out, q0, q3, q2); }
        }
    }
}

float sdBox(vec3 p, vec3 h, float r) { vec3 q = vabs(p) - h + vec3(r); return len(vmax(q, vec3(0))) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.f) - r; }
float sdCapsule(vec3 p, vec3 a, vec3 b, float ra, float rb) {
    if (rb < 0) rb = ra;
    vec3 ab = b - a; float t = sat(dot(p - a, ab) / dot(ab, ab)); return len(p - a - ab * t) - mix(ra, rb, t);
}
float sdEllipsoid(vec3 p, vec3 r) { float k0 = len(vec3(p.x / r.x, p.y / r.y, p.z / r.z)), k1 = len(vec3(p.x / (r.x * r.x), p.y / (r.y * r.y), p.z / (r.z * r.z))); return k1 > 1e-6f ? k0 * (k0 - 1) / k1 : -std::min(r.x, std::min(r.y, r.z)); }

void Bvh::build(const Mesh& m, const std::function<bool(const Vertex&)>& include) {
    size_t n = m.i.size() / 3; tris.clear(); nodes.clear();
    std::vector<vec3> lo(n), hi(n), mid(n);
    for (uint32_t t = 0; t < n; t++) {
        const Vertex &p = m.v[m.i[t * 3]], &q = m.v[m.i[t * 3 + 1]], &r = m.v[m.i[t * 3 + 2]];
        if (!include(p)) continue;
        lo[t] = vmin(p.p, vmin(q.p, r.p)); hi[t] = vmax(p.p, vmax(q.p, r.p)); mid[t] = (lo[t] + hi[t]) * 0.5f; tris.push_back(t);
    }
    if (tris.empty()) return;
    nodes.reserve(tris.size() * 2); nodes.push_back({{}, 0, {}, uint32_t(tris.size())});
    std::vector<uint32_t> todo{0};
    while (!todo.empty()) {
        uint32_t ni = todo.back(); todo.pop_back(); Node nd = nodes[ni];
        vec3 L(1e9f), H(-1e9f), cl(1e9f), ch(-1e9f);
        for (uint32_t k = nd.first; k < nd.first + nd.count; k++) { uint32_t t = tris[k]; L = vmin(L, lo[t]); H = vmax(H, hi[t]); cl = vmin(cl, mid[t]); ch = vmax(ch, mid[t]); }
        nodes[ni].lo = L; nodes[ni].hi = H;
        if (nd.count <= 4) continue;
        // Binned SAH.
        constexpr int B = 12; float best = 1e30f; int bax = -1, bcut = 0; vec3 ext = ch - cl;
        for (int ax = 0; ax < 3; ax++) {
            if (ext[ax] < 1e-5f) continue;
            struct Bin { vec3 l{1e9f}, h{-1e9f}; int c = 0; } bin[B];
            for (uint32_t k = nd.first; k < nd.first + nd.count; k++) { uint32_t t = tris[k]; int b = std::min(B - 1, int((mid[t][ax] - cl[ax]) / ext[ax] * B)); bin[b].l = vmin(bin[b].l, lo[t]); bin[b].h = vmax(bin[b].h, hi[t]); bin[b].c++; }
            auto area = [](vec3 l, vec3 h) { vec3 e = h - l; return e.x * e.y + e.y * e.z + e.z * e.x; };
            float right[B]; vec3 l(1e9f), h(-1e9f); int c = 0;
            for (int b = B - 1; b > 0; b--) { l = vmin(l, bin[b].l); h = vmax(h, bin[b].h); c += bin[b].c; right[b] = c ? area(l, h) * c : 1e30f; }
            l = vec3(1e9f); h = vec3(-1e9f); c = 0;
            for (int b = 0; b < B - 1; b++) { l = vmin(l, bin[b].l); h = vmax(h, bin[b].h); c += bin[b].c; if (!c || right[b + 1] > 1e29f) continue; float cost = area(l, h) * c + right[b + 1]; if (cost < best) best = cost, bax = ax, bcut = b; }
        }
        uint32_t midI;
        if (bax < 0) { if (nd.count <= 16) continue; midI = nd.first + nd.count / 2; }
        else midI = uint32_t(std::partition(tris.begin() + nd.first, tris.begin() + nd.first + nd.count, [&](uint32_t t) { return std::min(B - 1, int((mid[t][bax] - cl[bax]) / ext[bax] * B)) <= bcut; }) - tris.begin());
        uint32_t c0 = uint32_t(nodes.size());
        nodes.push_back({{}, nd.first, {}, midI - nd.first}); nodes.push_back({{}, midI, {}, nd.first + nd.count - midI});
        nodes[ni].first = c0; nodes[ni].count = 0; todo.push_back(c0); todo.push_back(c0 + 1);
    }
    a.resize(tris.size()); e1.resize(tris.size()); e2.resize(tris.size());
    for (size_t k = 0; k < tris.size(); k++) { vec3 p = m.v[m.i[tris[k] * 3]].p; a[k] = p; e1[k] = m.v[m.i[tris[k] * 3 + 1]].p - p; e2[k] = m.v[m.i[tris[k] * 3 + 2]].p - p; }
}
template <bool Any> Hit Bvh::walk(vec3 o, vec3 d, float maxT) const {
    Hit h; h.t = maxT; if (nodes.empty()) return h;
    vec3 inv(1 / (std::fabs(d.x) < 1e-9f ? 1e-9f : d.x), 1 / (std::fabs(d.y) < 1e-9f ? 1e-9f : d.y), 1 / (std::fabs(d.z) < 1e-9f ? 1e-9f : d.z));
    auto slab = [&](const Node& n) {
        vec3 a0 = (n.lo - o) * inv, b0 = (n.hi - o) * inv, l = vmin(a0, b0), g = vmax(a0, b0);
        float t0 = std::max(std::max(l.x, l.y), std::max(l.z, 0.f)), t1 = std::min(std::min(g.x, g.y), std::min(g.z, h.t)); return t0 <= t1 ? t0 : 1e30f;
    };
    uint32_t stack[64]; int sp = 0, best = -1; uint32_t cur = 0;
    if (slab(nodes[0]) > 1e29f) return h;
    for (;;) {
        const Node& n = nodes[cur];
        if (n.count) {
            for (uint32_t k = n.first; k < n.first + n.count; k++) {
                vec3 pv = cross(d, e2[k]); float det = dot(e1[k], pv); if (std::fabs(det) < 1e-12f) continue;
                float id = 1 / det; vec3 tv = o - a[k]; float u = dot(tv, pv) * id; if (u < 0 || u > 1) continue;
                vec3 qv = cross(tv, e1[k]); float v = dot(d, qv) * id; if (v < 0 || u + v > 1) continue;
                float t = dot(e2[k], qv) * id; if (t > 1e-4f && t < h.t) { h.t = t; best = int(k); if (Any) { h.tri = tris[k]; return h; } }
            }
            if (!sp) break; cur = stack[--sp];
        } else {
            uint32_t l = n.first, r = l + 1; float tl = slab(nodes[l]), tr = slab(nodes[r]);
            if (tl > tr) std::swap(l, r), std::swap(tl, tr);
            if (tl > 1e29f) { if (!sp) break; cur = stack[--sp]; } else { cur = l; if (tr < 1e29f) stack[sp++] = r; }
        }
    }
    if (best >= 0) { h.tri = tris[best]; h.p = o + d * h.t; h.n = norm(cross(e1[best], e2[best])); }
    return h;
}
Hit Bvh::trace(vec3 o, vec3 d, float maxT) const { return walk<false>(o, d, maxT); }
bool Bvh::occluded(vec3 o, vec3 d, float maxT) const { return walk<true>(o, d, maxT).ok(); }
