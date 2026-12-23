// The building blocks every map is made of: walls with openings, whole house fronts, vehicles, cover, plants and street furniture.
#include "kit.h"

void append(MeshBuilder& b, const Mesh& m, const mat4& x) {
    mat4 t = b.xf * x; uint32_t base = uint32_t(b.out.v.size());
    for (Vertex v : m.v) { v.p = t.point(v.p); v.n = packNormal(norm(t.dir(unpackNormal(v.n)))); b.out.v.push_back(v); }
    for (uint32_t i : m.i) b.out.i.push_back(base + i);
}
void leaf(MeshBuilder& b, vec3 p, vec3 dir, vec3 up, float s) {
    vec3 r = norm(cross(dir, up)), n = cross(r, dir), t = p + dir * s;
    vec3 l = p + dir * (s * .42f) - r * (s * .40f) + n * (s * .13f), q = p + dir * (s * .42f) + r * (s * .40f) + n * (s * .13f);
    uint32_t a = b.vert(p, norm(n - r * .3f), .5f, 0), c = b.vert(l, norm(n + r * .3f), 0, .4f), d = b.vert(t, n, .5f, 1), e = b.vert(q, norm(n - r * .3f), 1, .4f);
    b.out.i.insert(b.out.i.end(), {a, d, c, a, e, d});
}

namespace kit {
MeshBuilder B, G;
Rng R(7);

void solid(vec3 c, vec3 size, float yaw, bool low) { world.solids.push_back({c, size * .5f, yaw, low}); }
void solidLocal(vec3 c, vec3 size, bool low) { // c in the current builder frame
    vec3 x = B.xf.dir({1, 0, 0}); solid(B.xf.point(c), size, std::atan2(-x.z, x.x), low);
}

// Wall in the local XY plane facing +Z with real openings, reveals and an optional inside face.
void wall(float w, float y0, float y1, const std::vector<Hole>& holes, float depth, bool inside, Surf in) {
    std::vector<float> xs{0, w}, ys{y0, y1};
    for (auto& h : holes) { xs.push_back(h.x0); xs.push_back(h.x1); ys.push_back(h.y0); ys.push_back(h.y1); }
    for (float x = 6; x < w; x += 6) xs.push_back(x);
    std::sort(xs.begin(), xs.end()); std::sort(ys.begin(), ys.end());
    Surf outer{B.mat, B.tint};
    for (int side = 0; side < (inside ? 2 : 1); side++) {
        if (side) B.use(in.mat, in.tint);
        for (size_t j = 0; j + 1 < ys.size(); j++) for (size_t i = 0; i + 1 < xs.size(); i++) {
            float a = xs[i], b = xs[i + 1], c = std::max(ys[j], y0), d = std::min(ys[j + 1], y1); if (b - a < 1e-3f || d - c < 1e-3f) continue;
            bool open = false; for (auto& h : holes) open |= a >= h.x0 - 1e-3f && b <= h.x1 + 1e-3f && c >= h.y0 - 1e-3f && d <= h.y1 + 1e-3f;
            if (open) continue;
            if (side) B.quadUV({b, c, -depth}, {a, c, -depth}, {a, d, -depth}, {b, d, -depth}, {b, c}, {a, d}); else B.rect(a, c, b, d, 0);
        }
        for (auto& h : holes) if (h.arch) { // fill the corners above the arch
            float r = (h.x1 - h.x0) / 2, cx = (h.x0 + h.x1) / 2, sy = h.y1 - r; const int N = 12;
            for (int s = -1; s <= 1; s += 2) for (int k = 0; k < N; k++) {
                float t0 = PI / 2 * k / N, t1 = PI / 2 * (k + 1) / N; float z = side ? -depth : 0;
                vec3 p(cx + s * r * std::cos(t0), sy + r * std::sin(t0), z), q(cx + s * r * std::cos(t1), sy + r * std::sin(t1), z), c(cx + s * r, h.y1, z);
                bool flip = (s > 0) == (side == 0); uint32_t v = B.vert(p, {0, 0, side ? -1.f : 1.f}, p.x, p.y); B.vert(q, {0, 0, side ? -1.f : 1.f}, q.x, q.y); B.vert(c, {0, 0, side ? -1.f : 1.f}, c.x, c.y);
                if (!flip) B.out.i.insert(B.out.i.end(), {v, v + 1, v + 2}); else B.out.i.insert(B.out.i.end(), {v, v + 2, v + 1});
            }
        }
    }
    B.use(outer.mat, outer.tint);
    for (auto& h : holes) {
        float top = h.arch ? h.y1 - (h.x1 - h.x0) / 2 : h.y1;
        B.quad({h.x0, h.y0, 0}, {h.x0, h.y0, -depth}, {h.x0, top, -depth}, {h.x0, top, 0});
        B.quad({h.x1, h.y0, -depth}, {h.x1, h.y0, 0}, {h.x1, top, 0}, {h.x1, top, -depth});
        if (h.y0 > y0 + .02f) B.quad({h.x0, h.y0, 0}, {h.x1, h.y0, 0}, {h.x1, h.y0, -depth}, {h.x0, h.y0, -depth});
        if (!h.arch) B.quad({h.x0, top, -depth}, {h.x1, top, -depth}, {h.x1, top, 0}, {h.x0, top, 0});
        else {
            float r = (h.x1 - h.x0) / 2, cx = (h.x0 + h.x1) / 2; const int N = 20;
            for (int k = 0; k < N; k++) { float a = PI * k / N, b = PI * (k + 1) / N; vec3 p(cx + r * std::cos(a), top + r * std::sin(a), 0), q(cx + r * std::cos(b), top + r * std::sin(b), 0); B.quad(p, q, q - vec3(0, 0, depth), p - vec3(0, 0, depth)); }
        }
    }
}

void lantern(vec3 p) { // wall bracket lamp, local frame, sticks out along +Z
    B.use(M_GUNMETAL, IRON);
    B.tube({p, p + vec3(0, .28f, .12f), p + vec3(0, .34f, .38f), p + vec3(0, .22f, .52f)}, .016f, 6); B.bevel(p + vec3(0, .1f, .01f), {.09f, .34f, .03f}, .01f);
    vec3 c = p + vec3(0, -.10f, .52f);
    for (int k = 0; k < 4; k++) { float a = PI / 4 + k * PI / 2; vec3 o(std::cos(a), 0, std::sin(a)); B.cyl(c + o * .085f + vec3(0, -.17f, 0), c + o * .135f + vec3(0, .15f, 0), .010f, .010f, 4); }
    B.lathe(c + vec3(0, .15f, 0), {{.17f, 0}, {.15f, .04f}, {.03f, .17f}, {0, .19f}}, 4, false); B.lathe(c + vec3(0, -.22f, 0), {{0, 0}, {.05f, .02f}, {.09f, .05f}, {0, .06f}}, 4, false);
    B.use(M_EMISSIVE, {1, .80f, .50f}); { auto n = B.out.v.size(); B.lathe(c + vec3(0, -.13f, 0), {{.045f, 0}, {.06f, .2f}, {0, .21f}}, 8); for (; n < B.out.v.size(); n++) B.out.v[n].wear = 60; }
    world.lamps.push_back({B.xf.point(c), vec3(1, .62f, .28f) * 1.6f, 5});
}
void flowers(vec3 p, float w, int n, vec3 bloom) {
    for (int k = 0; k < n; k++) {
        vec3 o = p + vec3(R.range(-w / 2, w / 2), R.range(0, .22f), R.range(-.09f, .12f)); vec3 d = norm(R.unit() + vec3(0, .7f, .4f));
        B.sway = .15f; if (R.chance(.42f)) { B.use(M_LEAF, bloom * R.range(.8f, 1.15f)); leaf(B, o + vec3(0, .06f, 0), d, R.unit(), .085f); } else { B.use(M_LEAF, vec3(.22f, .40f, .16f) * R.range(.7f, 1.3f)); leaf(B, o, d, R.unit(), .13f); }
    }
    B.sway = 0;
}
void window(float cx, float y, const Win& o) {
    float w = o.w, h = o.h; const float D = -.2f;
    B.use(M_CONCRETE, TRIM * 1.12f);
    B.bevel({cx - w / 2 - .07f, y + h / 2, .015f}, {.14f, h + .02f, .09f}, .012f); B.bevel({cx + w / 2 + .07f, y + h / 2, .015f}, {.14f, h + .02f, .09f}, .012f);
    B.bevel({cx, y + h + .08f, .025f}, {w + .36f, .16f, .12f}, .015f);
    if (!o.balcony) B.bevel({cx, y - .05f, .05f}, {w + .42f, .10f, .24f}, .018f);
    if (o.shut == CLOSED) {
        B.use(M_LOUVRE, o.shutter); for (int s = -1; s <= 1; s += 2) B.box({cx + s * w / 4, y + h / 2, -.06f}, {w / 2 - .015f, h, .045f});
        B.use(M_PAINT, o.shutter * .9f); for (int s = -1; s <= 1; s += 2) for (int e = -1; e <= 1; e += 2) B.box({cx + s * w / 4 + e * (w / 4 - .035f), y + h / 2, -.045f}, {.06f, h, .06f});
        return;
    }
    B.use(M_CARPAINT, {.10f, .13f, .17f}); B.rect(cx - w / 2, y, cx + w / 2, y + h, D - .04f);
    B.use(M_CLOTH, o.curtain); // gathered curtains
    for (int s = -1; s <= 1; s += 2) { float cw = w * R.range(.16f, .34f); const int N = 8; for (int k = 0; k < N; k++) { float a = s * (w / 2 - cw * k / N), b = s * (w / 2 - cw * (k + 1) / N); float za = D - .012f + .02f * std::sin(k * 2.1f), zb = D - .012f + .02f * std::sin((k + 1) * 2.1f); if (s > 0) std::swap(a, b), std::swap(za, zb); B.quad({cx + a, y, za}, {cx + b, y, zb}, {cx + b, y + h, zb}, {cx + a, y + h, za}); } }
    B.use(M_PAINT, CREAM); const float f = .055f, z = D + .025f;
    B.box({cx, y + f / 2, z}, {w, f, .06f}); B.box({cx, y + h - f / 2, z}, {w, f, .06f});
    for (float x : {-w / 2 + f / 2, 0.f, w / 2 - f / 2}) B.box({cx + x, y + h / 2, z + (x == 0 ? .008f : 0)}, {x == 0 ? .08f : f, h, .06f});
    for (float t : {.36f, .70f}) B.box({cx, y + h * t, z - .004f}, {w, .028f, .035f});
    if (o.shut == OPEN) for (int s = -1; s <= 1; s += 2) {
        float a = R.range(.04f, .20f) + (R.chance(.12f) ? .8f : 0); Push p(B, T(cx + s * (w / 2 + .13f), y, .07f) * RY(-s * a)); float W = w / 2;
        B.use(M_LOUVRE, o.shutter); B.box({s * W / 2, h / 2, 0}, {W - .1f, h - .1f, .028f}); B.use(M_PAINT, o.shutter * .92f);
        B.box({s * .03f, h / 2, 0}, {.06f, h, .045f}); B.box({s * (W - .03f), h / 2, 0}, {.06f, h, .045f}); B.box({s * W / 2, .035f, 0}, {W, .07f, .045f}); B.box({s * W / 2, h - .035f, 0}, {W, .07f, .045f}); B.box({s * W / 2, h * .5f, 0}, {W, .06f, .045f});
    }
    if (o.bars) { B.use(M_GUNMETAL, IRON); int n = int(w / .16f); for (int k = 0; k <= n; k++) { float x = cx - w / 2 + w * k / n; B.cyl({x, y - .02f, .07f}, {x, y + h + .02f, .07f}, .011f, .011f, 5, false); } for (float t : {.04f, .5f, .96f}) B.box({cx, y + h * t, .07f}, {w + .08f, .03f, .012f}); }
    if (o.balcony) {
        float bw = w + 1.1f, d = .85f; B.use(M_CONCRETE, TRIM * 1.08f); B.bevel({cx, y - .08f, d / 2}, {bw, .13f, d}, .02f); B.bevel({cx, y - .17f, d / 2 - .04f}, {bw - .12f, .07f, d - .08f}, .02f);
        for (int s = -1; s <= 1; s += 2) { Push p(B, T(cx + s * bw * .33f, y - .2f, 0) * RY(-PI / 2)); B.prism({{0, -.42f}, {.10f, -.38f}, {.20f, -.20f}, {.52f, -.10f}, {.58f, 0}, {0, 0}}, -.075f, .075f, .012f); }
        B.use(M_GUNMETAL, IRON); float H = .98f; auto rail = [&](vec3 a, vec3 b) { B.cyl(a + vec3(0, H, 0), b + vec3(0, H, 0), .020f, .020f, 6); B.cyl(a + vec3(0, .10f, 0), b + vec3(0, .10f, 0), .012f, .012f, 5); int n = int(len(b - a) / .115f); for (int k = 0; k <= n; k++) { vec3 q = mix(a, b, float(k) / n); B.cyl(q, q + vec3(0, H, 0), .0085f, .0085f, 4, false); } };
        vec3 a(cx - bw / 2 + .04f, y - .02f, d - .05f), b(cx + bw / 2 - .04f, y - .02f, d - .05f); rail(a, b); rail({a.x, a.y, .02f}, a); rail(b, {b.x, b.y, .02f});
        if (o.flowers) { vec3 bl = R.chance(.5f) ? vec3(.86f, .16f, .20f) : vec3(.90f, .34f, .44f); for (float x : {-.35f, .35f}) { B.use(M_ROOF, {.8f, .55f, .42f}); B.bevel({cx + x * bw * .6f, y + .12f, d - .18f}, {bw * .32f, .19f, .18f}, .02f); flowers({cx + x * bw * .6f, y + .2f, d - .15f}, bw * .36f, 46, bl); } }
        if (o.ac) { vec3 c(cx - bw * .28f, y + .30f, .52f); B.use(M_PAINT, {.86f, .84f, .78f}); B.bevel(c, {.74f, .54f, .30f}, .025f); B.use(M_RUBBER, {.10f, .10f, .11f}); B.cyl(c + vec3(.08f, 0, .15f), c + vec3(.08f, 0, .156f), .20f, .20f, 20); B.use(M_PAINT, {.5f, .5f, .5f}); for (float r : {.07f, .13f, .19f}) { std::vector<vec3> ring; for (int k = 0; k <= 16; k++) ring.push_back(c + vec3(.08f + r * std::cos(k * PI / 8), r * std::sin(k * PI / 8), .165f)); B.tube(ring, .005f, 4); } }
    }
}
void door(float cx, float w, float h, vec3 col, float z) {
    B.use(M_CONCRETE, TRIM * 1.1f); for (int s = -1; s <= 1; s += 2) B.bevel({cx + s * (w / 2 + .09f), h / 2, .02f}, {.18f, h, .12f}, .015f); B.bevel({cx, h + .10f, .035f}, {w + .5f, .20f, .16f}, .02f);
    for (int s = -1; s <= 1; s += 2) {
        float x = cx + s * w / 4, W = w / 2 - .012f; B.use(M_WOOD, col); B.bevel({x, h / 2, z}, {W, h, .06f}, .008f); B.use(M_WOOD, col * 1.12f);
        for (auto [a, b] : {std::pair{.07f, .27f}, {.32f, .62f}, {.67f, .94f}}) { float H = h * (b - a); B.bevel({x, h * (a + b) / 2, z + .035f}, {W - .16f, H, .03f}, .014f); B.use(M_WOOD, col * .86f); B.bevel({x, h * (a + b) / 2, z + .044f}, {W - .30f, H - .15f, .03f}, .012f); B.use(M_WOOD, col * 1.12f); }
        B.use(M_BRASS, {.85f, .62f, .28f}); B.sphere({cx + s * .09f, h * .46f, z + .085f}, vec3(.034f), 10); B.cyl({cx + s * .09f, h * .46f, z}, {cx + s * .09f, h * .46f, z + .08f}, .012f, .012f, 6);
    }
}
void sign(Sign s, vec3 c, float w, float h, vec3 tint) { // centred, facing +Z
    UvRect r = signUv(s); B.use(M_SIGN, tint); B.quadUV({c.x - w / 2, c.y - h / 2, c.z}, {c.x + w / 2, c.y - h / 2, c.z}, {c.x + w / 2, c.y + h / 2, c.z}, {c.x - w / 2, c.y + h / 2, c.z}, {r.x0, r.y1}, {r.x1, r.y0});
}
void rollShutter(float cx, float w, float h, vec3 col) {
    B.use(M_SHUTTER, col); B.rect(cx - w / 2, 0, cx + w / 2, h, -.12f); B.use(M_PAINT, col * .9f); B.bevel({cx, h - .16f, .05f}, {w + .16f, .36f, .34f}, .03f);
    for (int s = -1; s <= 1; s += 2) B.box({cx + s * (w / 2 - .03f), h / 2, -.07f}, {.08f, h, .10f});
}
void awning(float cx, float y, float w, float d, vec3 a, vec3 b, float drop) {
    int n = std::max(4, int(w / .32f)); const int M = 4;
    for (int k = 0; k < n; k++) {
        float x0 = cx - w / 2 + w * k / n, x1 = cx - w / 2 + w * (k + 1) / n; B.use(M_CLOTH, k & 1 ? a : b); vec3 pl(x0, y, .04f), pr(x1, y, .04f);
        for (int j = 1; j <= M; j++) { float t = float(j) / M; float sag = -.07f * std::sin(t * PI); vec3 l(x0, y - drop * t + sag, .04f + d * t), r(x1, l.y, l.z); B.quad(l, r, pr, pl); pl = l; pr = r; }
        B.sway = .10f; vec3 m((x0 + x1) / 2, pl.y - .27f, pl.z + .01f); B.quad({x0, pl.y - .20f, pl.z}, {x1, pl.y - .20f, pl.z}, pr, pl); B.tri({x0, pl.y - .20f, pl.z}, m, {x1, pl.y - .20f, pl.z}); B.sway = 0;
    }
    B.use(M_GUNMETAL, IRON); B.cyl({cx - w / 2, y - drop, d + .03f}, {cx + w / 2, y - drop, d + .03f}, .018f, .018f, 6); for (int s = -1; s <= 1; s += 2) B.cyl({cx + s * w / 2, y - drop - .1f, .03f}, {cx + s * w / 2, y - drop, d + .03f}, .014f, .014f, 6);
}
void cable(vec3 a, vec3 b, float sag, float r) { std::vector<vec3> p; for (int k = 0; k <= 12; k++) { float t = k / 12.f; p.push_back(mix(a, b, t) - vec3(0, sag * 4 * t * (1 - t), 0)); } B.use(M_RUBBER, {.10f, .09f, .09f}); B.tube(p, r, 4); }
void cornice(float w, float y, vec3 col) {
    B.use(M_CONCRETE, col); B.bevel({w / 2, y - .32f, .05f}, {w, .10f, .12f}, .02f); B.bevel({w / 2, y - .02f, .16f}, {w + .1f, .14f, .40f}, .03f); B.box({w / 2, y - .16f, .08f}, {w, .20f, .18f});
    for (float x = .15f; x < w; x += .34f) B.box({x, y - .15f, .22f}, {.14f, .14f, .14f});
    B.use(M_WOOD, WOOD * .8f); B.box({w / 2, y + .09f, .10f}, {w + .2f, .07f, .95f}); B.use(M_ROOF, {.95f, .85f, .8f});
    for (float x = .1f; x < w; x += .22f) B.cyl({x, y + .15f, .62f}, {x, y + .32f, -.1f}, .085f, .085f, 7, true);
    B.quad({-.1f, y + .12f, .58f}, {w + .1f, y + .12f, .58f}, {w + .1f, y + 1.7f, -5}, {-.1f, y + 1.7f, -5});
}

float facade(vec3 origin, vec3 out, float w, const Style& s, const std::vector<Ground>& ground) {
    Push P(B, wallFrame(origin, out)); float H = s.g + (s.floors - 1) * s.f + .55f;
    std::vector<Hole> holes; struct Slot { float x, y; Win o; }; std::vector<Slot> slots;
    for (auto& g : ground) {
        if (g.k == G_DOOR) { float W = g.w ? g.w : 1.35f; holes.push_back({g.x - W / 2, 0, g.x + W / 2, 2.55f}); }
        if (g.k == G_SHUTTER) { float W = g.w ? g.w : 2.6f; holes.push_back({g.x - W / 2, 0, g.x + W / 2, 2.75f}); }
        if (g.k == G_ARCH) { holes.push_back({g.x - g.w / 2, 0, g.x + g.w / 2, 3.45f, true}); }
        if (g.k == G_BARS || g.k == G_WINDOW) { Win o; o.w = g.w ? g.w : 1.05f; o.h = 1.45f; o.bars = g.k == G_BARS; o.shut = o.bars ? NONE : OPEN; o.shutter = s.shutter; if (R.chance(.35f)) o.curtain = {.55f, .20f, .14f}; holes.push_back({g.x - o.w / 2, 1.05f, g.x + o.w / 2, 1.05f + o.h}); slots.push_back({g.x, 1.05f, o}); }
    }
    int n = std::max(1, int(w / s.bay));
    for (int f = 1; f < s.floors; f++) for (int k = 0; k < n; k++) {
        Win o; o.shutter = s.shutter; float x = w * (k + .5f) / n, y = s.g + (f - 1) * s.f + .75f; if (R.chance(.2f)) o.shut = CLOSED;
        if (R.chance(f == 1 ? s.balcony : s.balcony * .5f)) { o.balcony = true; o.h = 2.15f; y -= .55f; o.w = 1.1f; o.flowers = R.chance(.65f); o.ac = R.chance(.3f); if (o.shut == CLOSED) o.shut = OPEN; }
        holes.push_back({x - o.w / 2, y, x + o.w / 2, y + o.h}); slots.push_back({x, y, o});
    }
    B.use(M_STUCCO, s.wall); wall(w, 0, H, holes, .24f, false);
    for (auto& q : slots) window(q.x, q.y, q.o);
    for (auto& g : ground) { if (g.k == G_DOOR) door(g.x, g.w ? g.w : 1.35f, 2.55f, g.col); if (g.k == G_SHUTTER) rollShutter(g.x, g.w ? g.w : 2.6f, 2.75f, g.col); }
    if (s.plinth) { // stone base between ground-floor openings
        std::vector<vec2> cut; for (auto& g : ground) if (g.k == G_DOOR || g.k == G_SHUTTER || g.k == G_ARCH) { float W = g.w ? g.w : g.k == G_DOOR ? 1.35f : 2.6f; float e = g.k == G_DOOR ? .18f : .02f; cut.push_back({g.x - W / 2 - e, g.x + W / 2 + e}); }
        std::sort(cut.begin(), cut.end(), [](vec2 a, vec2 b) { return a.x < b.x; }); float x = 0; cut.push_back({w, w}); B.use(M_CONCRETE, mix(s.wall, vec3(.78f, .68f, .52f), .7f));
        for (auto c : cut) { if (c.x - x > .05f) B.bevel({(x + c.x) / 2, .36f, .02f}, {c.x - x, .76f, .09f}, .025f); x = c.y; }
    }
    B.use(M_CONCRETE, s.trim); B.bevel({w / 2, s.g + .02f, .03f}, {w, .16f, .11f}, .02f);
    for (int k = 0; k < 3; k++) cable({0, s.g - .35f - k * .09f, .05f}, {w, s.g - .30f - k * .10f, .05f}, R.range(.05f, .16f), .010f);
    if (s.pipe) { B.use(M_PAINT, {.46f, .33f, .24f}); B.cyl({.16f, .1f, .13f}, {.16f, H - .2f, .13f}, .052f, .052f, 10); for (float y = .7f; y < H; y += 1.9f) B.cyl({.16f, y, .13f}, {.16f, y + .06f, .13f}, .068f, .068f, 10); }
    if (s.top) cornice(w, H, s.trim);
    return H;
}

void bougainvillea(vec3 base, float w, float h, int leaves) { // climbs the local +Z wall
    std::vector<vec3> pts; B.use(M_WOOD, {.42f, .29f, .24f});
    for (int s = 0; s < 6; s++) {
        std::vector<vec3> p; float x = base.x + R.range(-.35f, .35f), tx = base.x + R.range(-w / 2, w / 2), ph = R.range(0, 6);
        for (int k = 0; k <= 16; k++) { float t = k / 16.f; p.push_back({mix(x, tx, std::pow(t, .8f)) + .12f * std::sin(t * 9 + ph), base.y + t * h * R.range(.96f, 1.02f), base.z + .07f + .05f * std::sin(t * 13 + ph)}); }
        B.tube(p, .046f, 7, .014f); for (int k = 4; k <= 16; k++) pts.push_back(p[k]);
    }
    std::vector<vec3> clump; for (int k = 0; k < leaves / 60; k++) clump.push_back(pts[R.i(int(pts.size()))] + vec3(R.range(-.25f, .25f), R.range(-.1f, .2f), .06f));
    for (int k = 0; k < leaves; k++) {
        vec3 c = clump[R.i(int(clump.size()))]; float rr = std::sqrt(R.f()) * .42f; vec3 u = R.unit(); vec3 p = c + vec3(u.x, u.y, std::fabs(u.z) * .55f) * rr; if (p.y < base.y + .4f) p.y += .5f;
        bool pink = noise3(c * 2.7f + vec3(3, 0, 0)) > .42f && R.chance(.72f); vec3 d = norm(u + vec3(0, -.3f, .6f)); B.sway = .22f;
        if (pink) { B.use(M_LEAF, mix(vec3(.78f, .14f, .42f), vec3(.90f, .32f, .54f), R.f())); leaf(B, p, d, R.unit(), R.range(.07f, .115f)); } else { B.use(M_LEAF, mix(vec3(.16f, .32f, .15f), vec3(.36f, .48f, .20f), R.f())); leaf(B, p, d, R.unit(), R.range(.08f, .14f)); }
    }
    B.sway = 0;
}

void rubble(vec3 c, float rx, float rz, float h, int n, vec3 col) {
    for (int k = 0; k < n; k++) {
        float a = R.range(0, 2 * PI), t = std::sqrt(R.f()); vec3 p = c + vec3(std::cos(a) * rx * t, 0, std::sin(a) * rz * t); float s = std::pow(R.f(), 3.f) * .24f + .045f; p.y += h * std::pow(1 - t, 1.2f) * R.range(.6f, 1) + s * .3f;
        B.use(M_CONCRETE, R.chance(.22f) ? vec3(.74f, .36f, .22f) : col * R.range(.75f, 1.15f)); B.rock(p, vec3(s, s * R.range(.5f, .9f), s * R.range(.7f, 1.2f)), R.next());
    }
    B.use(M_ROCK, col); const int N = 20; std::vector<vec3> ring; // dirt mound under the stones
    for (int k = 0; k < N; k++) { float a = 2 * PI * k / N, a2 = 2 * PI * (k + 1) / N; auto P = [&](float ang, float t) { return c + vec3(std::cos(ang) * rx * t, h * .75f * std::pow(1 - t, 1.2f), std::sin(ang) * rz * t); }; vec3 prev0 = P(a, 0), prev1 = prev0; for (float t : {.35f, .7f, 1.f}) { vec3 q0 = P(a, t), q1 = P(a2, t); if (t < .4f) B.tri(prev0, q1, q0); else B.quad(q0, prev0, prev1, q1); prev0 = q0; prev1 = q1; } }
}

void car(vec3 p, float yaw, vec3 col, bool burnt) { // front toward local +X
    Push P(B, T(p) * RY(yaw)); Mat m = burnt ? M_PAINT : M_CARPAINT; vec3 dark = burnt ? vec3(.10f, .09f, .09f) : vec3(.045f, .045f, .05f); if (burnt) col = {.15f, .13f, .125f};
    const vec2 bot[2] = {{-1.42f, .72f}, {.86f, .72f}}, top[2] = {{-1.02f, .57f}, {.24f, .57f}}; const float y0 = .84f, y1 = 1.40f;
    auto body = [=](vec3 q) {
        float d = sdBox(q - vec3(0, .56f, 0), {1.93f, .30f, .765f}, .10f); d = smax(d, (q.y - .86f) + std::max(0.f, q.x - .85f) * .09f, .05f); d = smax(d, std::fabs(q.z) - .765f + std::max(0.f, q.y - .55f) * .16f, .04f);
        float t = sat((q.y - y0) / (y1 - y0)); float xb = mix(bot[0].x, top[0].x, t), xf = mix(bot[1].x, top[1].x, t), zz = mix(bot[0].y, top[0].y, t);
        float cab = smax(smax(smax(xb - q.x, q.x - xf, .06f) * .82f, (std::fabs(q.z) - zz) * .97f, .07f), q.y - y1, .09f); cab = std::max(cab, .6f - q.y); d = smin(d, cab, .05f);
        for (float wx : {-1.18f, 1.22f}) { float a = len(vec2{q.x - wx, q.y - .32f}) - .37f; d = smin(d, std::max(std::fabs(a) - .042f, std::fabs(std::fabs(q.z) - .745f) - .045f), .03f); d = smax(d, -std::max(a, .50f - std::fabs(q.z)), .015f); }
        return d;
    };
    B.sdf({-2.05f, .18f, -.86f}, {2.05f, 1.46f, .86f}, .040f, body, [=](vec3, vec3) { return Surf{m, col}; });
    auto pane = [&](vec3 a, vec3 b, vec3 c, vec3 d, float l, float r, float lo, float hi) { vec3 n = norm(cross(c - a, d - b)) * .014f; auto Q = [&](float u, float v) { return mix(mix(a, b, u), mix(d, c, u), v) + n; }; B.use(M_CARPAINT, dark); B.quad(Q(l, lo), Q(r, lo), Q(r, hi), Q(l, hi)); };
    vec3 c[8]; for (int s = 0; s < 2; s++) { float z = s ? 1.f : -1.f; c[s * 4] = {bot[0].x, y0, z * bot[0].y}; c[s * 4 + 1] = {bot[1].x, y0, z * bot[1].y}; c[s * 4 + 2] = {top[1].x, y1, z * top[1].y}; c[s * 4 + 3] = {top[0].x, y1, z * top[0].y}; }
    pane(c[4], c[5], c[6], c[7], .10f, .50f, .16f, .86f); pane(c[4], c[5], c[6], c[7], .545f, .90f, .16f, .86f); pane(c[1], c[0], c[3], c[2], .10f, .455f, .16f, .86f); pane(c[1], c[0], c[3], c[2], .50f, .90f, .16f, .86f);
    pane(c[5], c[1], c[2], c[6], .08f, .92f, .13f, .88f); pane(c[0], c[4], c[7], c[3], .10f, .90f, .18f, .86f);
    for (float wx : {-1.18f, 1.22f}) for (int s = -1; s <= 1; s += 2) { Push w(B, T(wx, burnt ? .27f : .315f, s * .665f) * RX(s * PI / 2)); B.use(M_RUBBER, {.10f, .10f, .10f}); B.lathe({0, -.10f, 0}, {{0, 0}, {.27f, 0}, {.315f, .035f}, {.315f, .165f}, {.27f, .20f}, {.20f, .19f}}, 22); B.use(burnt ? M_PAINT : M_CHROME, burnt ? dark : vec3(.55f, .54f, .52f)); B.lathe({0, .085f, 0}, {{.21f, 0}, {.17f, -.02f}, {.07f, .012f}, {0, .03f}}, 18); }
    if (!burnt) {
        for (int e = -1; e <= 1; e += 2) { B.use(M_CHROME, {.62f, .61f, .58f}); B.bevel({e * 1.98f, .42f, 0}, {.09f, .12f, 1.52f}, .035f); }
        B.use(M_PLAIN, {.12f, .12f, .12f}); B.bevel({1.935f, .64f, 0}, {.03f, .16f, .84f}, .01f); for (int k = 0; k < 4; k++) { B.use(M_CHROME, {.6f, .6f, .58f}); B.box({1.955f, .59f + k * .033f, 0}, {.012f, .010f, .82f}); }
        for (int s = -1; s <= 1; s += 2) { Push h(B, T(1.93f, .64f, s * .57f) * RZ(-PI / 2)); B.use(M_CHROME, {.7f, .68f, .62f}); B.lathe({0, 0, 0}, {{.118f, -.02f}, {.118f, .03f}, {.095f, .035f}}, 18); B.use(M_CARPAINT, {.95f, .90f, .78f}); B.lathe({0, .02f, 0}, {{.10f, 0}, {.07f, .025f}, {0, .035f}}, 16); }
        for (int s = -1; s <= 1; s += 2) { B.use(M_CARPAINT, {.70f, .07f, .05f}); B.bevel({-1.93f, .64f, s * .60f}, {.05f, .20f, .13f}, .015f); B.use(M_CHROME, {.6f, .6f, .58f}); B.bevel({-.12f, .78f, s * .775f}, {.16f, .025f, .03f}, .008f); B.use(m, col); B.sphere({.72f, .98f, s * .82f}, {.05f, .07f, .10f}, 10); }
        B.use(M_PAINT, {.92f, .92f, .88f}); B.box({-1.99f, .56f, 0}, {.02f, .11f, .42f});
    }
    solidLocal({0, .5f, 0}, {3.9f, 1.0f, 1.6f}, true); solidLocal({-.3f, 1.0f, 0}, {1.9f, .8f, 1.3f});
}
void barrier(vec3 p, float yaw) { // jersey barrier
    Push P(B, T(p) * RY(yaw)); B.use(M_CONCRETE, {.92f, .86f, .74f}); { Push q(B, RY(PI / 2)); B.prism({{-.31f, 0}, {.31f, 0}, {.31f, .10f}, {.15f, .36f}, {.10f, .92f}, {-.10f, .92f}, {-.15f, .36f}, {-.31f, .10f}}, -1.05f, 1.05f, .02f); }
    for (int s = -1; s <= 1; s += 2) { Push q(B, RY(s > 0 ? 0 : PI)); const int N = 12; for (int k = 0; k < N; k++) { float x0 = -.72f + 1.44f * k / N, w = 1.44f / N; B.use(M_PAINT, k & 1 ? vec3(.92f, .66f, .10f) : vec3(.12f, .11f, .10f)); auto z = [](float y) { return .15f - (y - .36f) * .0893f + .004f; }; B.quad({x0, .66f, z(.66f)}, {x0 + w, .66f, z(.66f)}, {x0 + w + .07f, .80f, z(.80f)}, {x0 + .07f, .80f, z(.80f)}); } }
    solidLocal({0, .47f, 0}, {2.1f, .94f, .5f}, true);
}
void sandbags(vec3 p, float yaw, float L, int rows) {
    Push P(B, T(p) * RY(yaw)); for (int j = 0; j < rows; j++) { int n = int(L / .62f) - (j & 1); for (int k = 0; k < n; k++) { vec3 c((k - (n - 1) / 2.f) * .62f + R.range(-.02f, .02f), .11f + j * .185f, R.range(-.03f, .03f)); B.use(M_BURLAP, vec3(.90f, .71f, .44f) * R.range(.85f, 1.1f)); Push q(B, T(c) * RY(R.range(-.06f, .06f)) * RZ(PI / 2)); B.lathe({0, -.33f, 0}, {{0, 0}, {.09f, .015f}, {.125f, .07f}, {.135f, .2f}, {.14f, .33f}, {.135f, .46f}, {.125f, .59f}, {.09f, .645f}, {0, .66f}}, 12); } }
    solidLocal({0, rows * .0925f + .03f, 0}, {L, rows * .185f + .06f, .36f}, true);
}
void barrelMesh(MeshBuilder& B, vec3 p, vec3 a, vec3 b, bool banded) { B.use(M_PAINT, a); B.lathe(p, {{0, 0}, {.285f, 0}, {.295f, .02f}, {.285f, .04f}, {.285f, .29f}}, 24); B.use(M_PAINT, banded ? b : a); B.lathe(p, {{.285f, .29f}, {.300f, .31f}, {.285f, .33f}, {.285f, .57f}, {.300f, .59f}, {.285f, .61f}}, 24); B.use(M_PAINT, a); B.lathe(p, {{.285f, .61f}, {.285f, .86f}, {.297f, .88f}, {.285f, .90f}, {.27f, .885f}, {0, .88f}}, 24); }
void barrel(vec3 p, vec3 a, vec3 b) { solid(p + vec3(0, .45f, 0), {.56f, .9f, .56f}, 0, true); if (a.x > .5f) world.props.push_back({p, 0, int(world.solids.size()) - 1}); else barrelMesh(B, p, a, b, true); }
void crate(vec3 p, float s, float yaw) { Push P(B, T(p) * RY(yaw)); B.use(M_CRATE, {.80f, .62f, .42f}); B.box({0, s / 2, 0}, vec3(s * .95f)); B.use(M_CRATE, {.70f, .50f, .32f}); float f = s * .1f; for (int a = -1; a <= 1; a += 2) for (int b = -1; b <= 1; b += 2) { B.bevel({a * (s - f) / 2, s / 2, b * (s - f) / 2}, {f, s, f}, .008f); B.bevel({0, s / 2 + a * (s - f) / 2, b * (s - f) / 2}, {s, f, f}, .008f); B.bevel({a * (s - f) / 2, s / 2 + b * (s - f) / 2, 0}, {f, f, s}, .008f); } solidLocal({0, s / 2, 0}, vec3(s), true); }
void bin(vec3 p) { B.use(M_PAINT, {.24f, .27f, .31f}); B.lathe(p, {{0, .03f}, {.22f, .03f}, {.25f, .82f}, {.275f, .84f}, {.27f, .88f}, {.23f, .87f}, {.21f, .5f}, {0, .5f}}, 20); for (int k = 0; k < 20; k++) { float a = k * PI / 10; vec3 o(std::cos(a), 0, std::sin(a)); B.cyl(p + o * .235f + vec3(0, .06f, 0), p + o * .258f + vec3(0, .8f, 0), .012f, .012f, 4); } solid(p + vec3(0, .43f, 0), {.5f, .86f, .5f}); }
void gasMesh(MeshBuilder& B, vec3 p) { B.use(M_CARPAINT, {.92f, .60f, .10f}); B.lathe(p, {{0, .02f}, {.15f, .02f}, {.165f, .06f}, {.165f, 1.02f}, {.14f, 1.13f}, {.07f, 1.20f}, {.05f, 1.22f}}, 20); B.use(M_CHROME, {.6f, .58f, .54f}); B.lathe(p, {{.05f, 1.20f}, {.05f, 1.26f}, {.10f, 1.27f}, {.10f, 1.36f}, {.08f, 1.36f}}, 14); }
void gas(vec3 p) { solid(p + vec3(0, .65f, 0), {.33f, 1.3f, .33f}); world.props.push_back({p, 1, int(world.solids.size()) - 1}); }
void pot(vec3 p, float s, vec3 bloom) { B.use(M_ROOF, {.95f, .68f, .52f}); B.lathe(p, {{0, 0}, {.17f * s, 0}, {.25f * s, .34f * s}, {.29f * s, .35f * s}, {.29f * s, .43f * s}, {.24f * s, .43f * s}, {.22f * s, .36f * s}, {0, .36f * s}}, 20); for (int k = 0; k < 130; k++) { vec3 u = R.unit(); u.y = std::fabs(u.y); vec3 q = p + vec3(0, .42f * s, 0) + u * R.range(.1f, .42f) * s; B.sway = .15f; if (R.chance(.2f)) { B.use(M_LEAF, bloom); leaf(B, q + u * .05f, norm(u + R.unit() * .5f), R.unit(), .10f * s); } else { B.use(M_LEAF, mix(vec3(.14f, .28f, .11f), vec3(.30f, .45f, .17f), R.f())); leaf(B, q, norm(u + R.unit() * .6f), R.unit(), .19f * s); } } B.sway = 0; solid(p + vec3(0, .3f, 0), {.5f * s, .6f * s, .5f * s}); }
void chair(vec3 p, float yaw, bool fallen) { Push P(B, T(p) * RY(yaw) * (fallen ? T(0, .22f, 0) * RX(PI / 2) : mat4())); B.use(M_GUNMETAL, {.20f, .24f, .20f}); for (int s = -1; s <= 1; s += 2) { B.tube({{s * .20f, 0, .20f}, {s * .17f, .45f, .17f}}, .011f, 6); B.tube({{s * .21f, 0, -.22f}, {s * .18f, .45f, -.17f}}, .011f, 6); } std::vector<vec3> bk; for (int k = 0; k <= 12; k++) { float a = PI * k / 12; bk.push_back({-.18f * std::cos(a), .45f + .46f * std::pow(std::sin(a), .6f), -.17f - .10f * std::sin(a)}); } B.tube(bk, .011f, 6); for (float x : {-.09f, 0.f, .09f}) B.tube({{x, .45f, -.17f}, {x, .88f - std::fabs(x) * .8f, -.265f}}, .007f, 5); B.use(M_WOOD, {.44f, .27f, .16f}); B.lathe({0, .44f, 0}, {{0, 0}, {.20f, 0}, {.21f, .012f}, {.20f, .03f}, {0, .03f}}, 18); }
void table(vec3 p) { B.use(M_GUNMETAL, {.16f, .16f, .16f}); B.lathe(p, {{.24f, 0}, {.23f, .025f}, {.05f, .05f}, {.028f, .10f}, {.028f, .70f}}, 16); B.use(M_WOOD, {.50f, .32f, .19f}); B.lathe(p + vec3(0, .70f, 0), {{0, 0}, {.37f, 0}, {.385f, .015f}, {.37f, .035f}, {0, .035f}}, 26); solid(p + vec3(0, .37f, 0), {.3f, .74f, .3f}); }
void umbrella(vec3 p) { B.use(M_PAINT, {.55f, .50f, .44f}); B.cyl(p, p + vec3(0, 2.75f, 0), .028f, .028f, 10); B.use(M_CONCRETE, {.7f, .7f, .68f}); B.lathe(p, {{.30f, 0}, {.29f, .08f}, {.05f, .12f}}, 16); vec3 t = p + vec3(0, 2.78f, 0); const int N = 8; const float r = 1.55f; for (int k = 0; k < N; k++) { float a = 2 * PI * k / N, b = 2 * PI * (k + 1) / N; vec3 A = t + vec3(std::cos(a) * r, -.62f, std::sin(a) * r), C = t + vec3(std::cos(b) * r, -.62f, std::sin(b) * r); B.use(M_CLOTH, k & 1 ? vec3(.93f, .87f, .74f) : vec3(.80f, .13f, .09f)); vec3 ma = mix(t, A, .5f) + vec3(0, .09f, 0), mb = mix(t, C, .5f) + vec3(0, .09f, 0); B.tri(t, mb, ma); B.quad(A, ma, mb, C); B.sway = .08f; B.quad(A - vec3(0, .17f, 0), A, C, C - vec3(0, .17f, 0)); B.sway = 0; } solid(p + vec3(0, 1, 0), {.1f, 2, .1f}); }
void balustrade(vec3 a, vec3 b, float H) { vec3 d = b - a; float L = len(d); mat4 m = basis(norm(d), {0, 1, 0}, cross(norm(d), vec3(0, 1, 0)), a); Push P(B, m); B.use(M_CONCRETE, {.96f, .87f, .71f}); B.bevel({L / 2, .09f, 0}, {L, .18f, .28f}, .02f); B.bevel({L / 2, H - .07f, 0}, {L, .14f, .30f}, .03f); int n = int(L / .27f); for (int k = 0; k <= n; k++) { float x = L * k / n; if (k % 12 == 0 || k == n) { B.bevel({x, H / 2, 0}, {.30f, H, .32f}, .02f); continue; } B.lathe({x, .18f, 0}, {{.06f, 0}, {.045f, .05f}, {.078f, .22f * H}, {.04f, .48f * H}, {.05f, .60f * H}, {.065f, .68f * H}}, 8); } }
void tree(vec3 p, float H) { // umbrella-crowned planter tree
    B.use(M_CONCRETE, {.90f, .80f, .64f}); B.lathe(p, {{1.25f, 0}, {1.25f, .12f}, {1.12f, .16f}, {1.12f, .55f}, {1.28f, .58f}, {1.28f, .72f}, {1.05f, .72f}, {1.05f, .60f}, {0, .62f}}, 24); solid(p + vec3(0, .36f, 0), {2.2f, .72f, 2.2f}, 0, true);
    std::vector<vec3> tips; B.use(M_WOOD, {.52f, .40f, .30f}); vec3 fork = p + vec3(.1f, H * .55f, 0); B.tube({p + vec3(0, .5f, 0), p + vec3(.12f, H * .3f, .05f), fork}, .13f, 8, .09f);
    for (int k = 0; k < 9; k++) { float a = k * 2.4f; vec3 e = fork + vec3(std::cos(a) * R.range(.6f, 1.6f), H * R.range(.26f, .45f), std::sin(a) * R.range(.6f, 1.6f)); B.tube({fork, mix(fork, e, .5f) + vec3(0, .15f, 0), e}, .06f, 6, .015f); tips.push_back(e); }
    for (int k = 0; k < 1700; k++) { vec3 c = tips[R.i(9)], u = R.unit(); vec3 q = c + vec3(u.x, u.y * .42f, u.z) * std::pow(R.f(), .4f) * .85f; B.use(M_LEAF, mix(vec3(.15f, .27f, .10f), vec3(.42f, .50f, .18f), R.f())); B.sway = .3f; leaf(B, q, norm(u + vec3(0, .3f, 0)), R.unit(), R.range(.12f, .2f)); } B.sway = 0;
    for (int k = 0; k < 160; k++) { float a = R.range(0, 6.28f), r = R.range(0, 1); vec3 q = p + vec3(std::cos(a) * r, .66f, std::sin(a) * r); B.use(M_LEAF, R.chance(.25f) ? vec3(.86f, .20f, .24f) : vec3(.20f, .36f, .14f)); leaf(B, q, norm(R.unit() + vec3(0, 1, 0)), R.unit(), .2f); }
}
void laundry(float z, float y, float x0, float x1) {
    vec3 a(x0, y, z), b(x1, y + R.range(-.3f, .3f), z + R.range(-.5f, .5f)); cable(a, b, .35f, .008f); static const vec3 cols[] = {{.62f, .24f, .20f}, {.80f, .62f, .32f}, {.42f, .52f, .54f}, {.86f, .80f, .68f}, {.34f, .38f, .42f}, {.78f, .70f, .58f}};
    for (float t = .10f; t < .9f;) { float w = R.range(.45f, .85f), h = R.range(.55f, .95f), T1 = t + w / len(b - a); auto P = [&](float s) { return mix(a, b, s) - vec3(0, .35f * 4 * s * (1 - s), 0); }; vec3 l = P(t), r = P(T1); B.use(M_CLOTH, cols[R.i(6)]); const int N = 4; for (int k = 0; k < N; k++) { float v0 = float(k) / N, v1 = float(k + 1) / N; vec3 z0(0, 0, .05f * std::sin(v0 * 5)), z1(0, 0, .05f * std::sin(v1 * 5)); float s0 = v0 * .9f, s1 = v1 * .9f; uint32_t i = 0; vec3 n(0, 0, 1); B.sway = s1; i = B.vert(l - vec3(0, h * v1, 0) + z1, n, 0, h * v1); B.vert(r - vec3(0, h * v1, 0) + z1, n, w, h * v1); B.sway = s0; B.vert(r - vec3(0, h * v0, 0) + z0, n, w, h * v0); B.vert(l - vec3(0, h * v0, 0) + z0, n, 0, h * v0); B.out.i.insert(B.out.i.end(), {i, i + 1, i + 2, i, i + 2, i + 3}); } B.sway = 0; t = T1 + R.range(.02f, .07f); }
}
void bunting(vec3 a, vec3 b, float sag) { cable(a, b, sag, .006f); static const vec3 c[] = {{.86f, .20f, .12f}, {.93f, .86f, .70f}, {.13f, .42f, .33f}, {.92f, .62f, .16f}}; float L = len(b - a); int n = int(L / 1.15f); vec3 d = norm(b - a); for (int k = 1; k < n; k++) { float t = float(k) / n; vec3 p = mix(a, b, t) - vec3(0, sag * 4 * t * (1 - t), 0); B.use(M_CLOTH, c[k % 4]); uint32_t i = B.vert(p - d * .2f, norm(cross(d, {0, 1, 0})), 0, 0); B.vert(p + d * .2f, norm(cross(d, {0, 1, 0})), .4f, 0); B.sway = .5f; B.vert(p - vec3(0, .52f, 0), norm(cross(d, {0, 1, 0})), .2f, .5f); B.sway = 0; B.out.i.insert(B.out.i.end(), {i, i + 2, i + 1}); } }
void brokenWall(float w, float h, float t, vec3 col, uint32_t seed, float slope) { // jagged-topped remnant in local XY
    Rng g(seed); std::vector<vec2> p{{0, 0}, {w, 0}}; float x = w; while (x > 0) { float y = h * (1 - slope * (1 - x / w)) * g.range(.82f, 1.05f); p.push_back({x, y}); float nx = std::max(0.f, x - g.range(.18f, .5f)); p.push_back({nx, y * g.range(.97f, 1.02f)}); x = nx - .001f; } B.use(M_STUCCO, col); B.prism(p, -t / 2, t / 2, .02f);
    for (size_t k = 2; k + 1 < p.size(); k += 2) if (g.chance(.6f)) { B.use(M_CONCRETE, {.74f, .46f, .33f}); B.bevel({(p[k].x + p[k + 1].x) / 2, p[k].y + .05f, 0}, {std::fabs(p[k].x - p[k + 1].x) * .9f, .12f, t * .85f}, .015f); }
    solidLocal({w / 2, h * .5f, 0}, {w, h, t}, h < 1.4f);
}


void ground(Mat m, float x0, float z0, float x1, float z1, float y, float wet) { B.use(m); for (float x = x0; x < x1 - .01f; x += 4) for (float z = z0; z < z1 - .01f; z += 4) { float X = std::min(x + 4, x1), Z = std::min(z + 4, z1); size_t n = B.out.v.size(); B.quad({x, y, Z}, {X, y, Z}, {X, y, z}, {x, y, z}); for (; n < B.out.v.size(); n++) B.out.v[n].wear = uint8_t(sat(wet) * 255); } }
void ammoBox(vec3 q) { world.ammo.push_back(q); Push P(B, T(q) * RY(.2f)); B.use(M_PAINT, {.36f, .40f, .28f}); B.bevel({0, .17f, 0}, {.72f, .32f, .38f}, .015f); B.bevel({0, .35f, 0}, {.76f, .06f, .42f}, .012f); B.use(M_PAINT, {.92f, .68f, .16f}); B.box({0, .19f, .192f}, {.34f, .05f, .004f}); B.use(M_CHROME, {.5f, .5f, .5f}); for (int s = -1; s <= 1; s += 2) B.bevel({s * .22f, .30f, .20f}, {.05f, .10f, .02f}, .005f); }

float hillH(float x, float z) { float n = std::max(0.f, -z - 132), e = std::max(0.f, x - 46); float d = std::max(n, e * .95f); return std::min(d * .54f, 60 + d * .08f) + (noise3({x * .03f, 0, z * .03f}) - .5f) * 14 * sat(d / 30) - 1.5f; }
void hills() {
    B.use(M_DIRT, {.85f, .85f, .72f}); const float s = 9; for (float x = -70; x < 240; x += s) for (float z = -330; z < 60; z += s) { if (x < 38 && z > -114) continue; if (hillH(x, z) < -1.4f && hillH(x + s, z) < -1.4f && hillH(x, z - s) < -1.4f) continue; auto P = [&](float a, float b) { return vec3(a, hillH(a, b), b); }; B.quad(P(x, z + s), P(x + s, z + s), P(x + s, z), P(x, z)); }
    static const vec3 cols[] = {{.93f, .72f, .36f}, {.90f, .56f, .38f}, {.94f, .84f, .62f}, {.88f, .48f, .32f}, {.95f, .78f, .50f}, {.86f, .62f, .52f}};
    for (int k = 0; k < 760; k++) {
        bool n = R.chance(.6f); float x = n ? R.range(-62, 150) : R.range(58, 150), z = n ? R.range(-255, -140) : R.range(-135, 30); float h = hillH(x, z); if (h < 2) continue;
        float w = R.range(5, 8.5f), d = R.range(5, 7.5f), H = R.range(6, 12); Push P(B, T(x, h - 2, z) * RY(R.range(-.35f, .35f))); vec3 c = cols[R.i(6)] * R.range(.88f, 1.05f); B.use(M_PLAIN, c); B.box({0, H / 2, 0}, {w, H, d}); B.use(M_ROOF, {.95f, .62f, .46f}); B.box({0, H + .25f, 0}, {w + .7f, .5f, d + .7f});
        B.use(M_PLAIN, {.22f, .19f, .17f}); for (int f = 0; f < 4; f++) { Push q(B, RY(f * PI / 2)); float W = f & 1 ? d : w, D = f & 1 ? w : d; for (float y = 3; y < H - 1.3f; y += 2.7f) for (float u = -W / 2 + 1; u < W / 2 - .6f; u += 1.9f) if (!R.chance(.12f)) B.rect(u, y, u + .75f, y + 1.25f, D / 2 + .03f); }
    }
    for (int k = 0; k < 150; k++) { float x = R.range(-62, 125), z = R.range(-250, -138); if (R.chance(.3f)) x = R.range(66, 140), z = R.range(-110, 20); float h = hillH(x, z); if (h < 1) continue; B.use(M_LEAF, {.16f, .24f, .13f}); float H = R.range(4, 9); B.lathe({x, h - 1, z}, {{.3f, 0}, {1.0f, H * .2f}, {.8f, H * .55f}, {0, H}}, 6); }
}
}
using namespace kit;
Mesh buildProp(int kind) { MeshBuilder b; if (kind == 0) barrelMesh(b, {}, {.78f, .12f, .08f}, {.93f, .86f, .72f}, true); else gasMesh(b, {}); return std::move(b.out); }

void buildAirframe(MeshBuilder& b, bool wrecked) {
    const vec3 HULL = wrecked ? vec3(.58f, .57f, .50f) : vec3(.62f, .62f, .56f);
    auto d = [=](vec3 p) { float body = sdBox(p, {2.6f, 1.0f, 1.05f}, .42f); body = smax(body, dot(p - vec3(2.1f, .3f, 0), norm({.75f, .66f, 0})), .3f); body = smin(body, sdEllipsoid(p - vec3(2.4f, -.28f, 0), {1.55f, .66f, .82f}), .35f); body = smin(body, sdCapsule(p, {-2.2f, .35f, 0}, {-5.0f, .72f, 0}, .55f, .22f), .4f); return body; };
    b.sdf({-5.5f, -1.4f, -1.4f}, {4.2f, 1.5f, 1.4f}, .11f, d, [=](vec3 p, vec3) { bool glass = p.x > 2.5f && p.y > -.25f; bool band = p.x > -1.9f && p.x < -1.62f; return Surf{glass ? M_CARPAINT : M_AIRFRAME, glass ? vec3(.07f, .08f, .09f) : band ? vec3(.80f, .34f, .16f) : HULL}; });
    b.use(M_AIRFRAME, HULL); { Push p(b, T(-4.9f, .75f, 0)); b.prism({{-.55f, -.15f}, {.45f, -.15f}, {-.15f, 1.6f}, {-.75f, 1.6f}}, -.07f, .07f, .03f); b.bevel({-.1f, .1f, 0}, {.8f, .09f, 3.2f}, .03f); }
    auto duct = [&](vec3 c, float tilt) { Push p(b, T(c) * RX(tilt)); b.use(M_AIRFRAME, HULL * .95f); b.lathe({0, -.38f, 0}, {{1.02f, 0}, {1.16f, .06f}, {1.22f, .3f}, {1.16f, .72f}, {1.06f, .78f}, {.98f, .70f}, {.96f, .3f}, {1.02f, 0}}, 32); b.use(M_PAINT, {.80f, .34f, .16f}); b.lathe({0, .02f, 0}, {{1.228f, 0}, {1.226f, .1f}}, 32); if (!wrecked) b.bone = 1; b.use(M_GUNMETAL, {.35f, .35f, .36f}); b.sphere({0, 0, 0}, {.2f, .3f, .2f}, 12); b.bone = 0; for (int k = 0; k < 8; k++) { Push q(b, RY(k * PI / 4) * T(.55f, 0, 0) * RX(.5f)); b.box({0, 0, 0}, {.86f, .03f, .17f}); } };
    float t = wrecked ? .5f : .10f; duct({.35f, .55f, 2.35f}, t); duct({.35f, .55f, -2.35f}, wrecked ? -.9f : -.10f); b.use(M_AIRFRAME, HULL * .9f); for (int s = -1; s <= 1; s += 2) b.bevel({.35f, .55f, s * 1.15f}, {.7f, .28f, .9f}, .08f);
    b.use(M_GUNMETAL, {.3f, .3f, .3f}); for (int s = -1; s <= 1; s += 2) { b.tube({{1.2f, -1.0f, s * .5f}, {1.2f, -1.35f, s * .95f}}, .05f, 6); b.tube({{-1.2f, -1.0f, s * .5f}, {-1.2f, -1.35f, s * .95f}}, .05f, 6); b.cyl({-1.9f, -1.37f, s * .95f}, {1.9f, -1.37f, s * .95f}, .045f, .045f, 8); }
}

