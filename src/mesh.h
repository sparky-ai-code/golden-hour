// Procedural mesh building: every model in the game is generated through MeshBuilder at load.
#pragma once
#include "core.h"

// Layer indices into the generated material texture arrays. Order must match material() in shaders_tex.
enum Mat : uint8_t {
    M_STUCCO, M_STONE, M_COBBLE, M_FLAGSTONE, M_CONCRETE, M_WOOD, M_CRATE, M_ROOF, M_PAINT, M_GUNMETAL, M_KNIT, M_CANVAS,
    M_SHUTTER, M_TILE, M_ROCK, M_LOUVRE, M_DIRT, M_BURLAP, M_LEAF, M_PANEL, M_PLAIN, M_AIRFRAME, M_TEXTURED_LAYERS,
    M_SIGN = M_TEXTURED_LAYERS, // sampled from the sign atlas, alpha tested
    M_GLASS, M_EMISSIVE, M_WATER, M_CHROME, M_RUBBER, M_CLOTH, M_CARPAINT, M_BRASS, M_COUNT
};

struct Vertex {
    vec3 p; uint32_t n; float u, v;
    uint8_t col[4];              // sRGB tint, alpha = wind sway amount
    uint8_t mat, bone, wear, pad;
};
static_assert(sizeof(Vertex) == 32);
uint32_t packNormal(vec3 n);
vec3 unpackNormal(uint32_t n);

struct Mesh { std::vector<Vertex> v; std::vector<uint32_t> i; };

struct Surf { Mat mat = M_PLAIN; vec3 tint = {1, 1, 1}; float wear = 0; };
using SdfFn = std::function<float(vec3)>;
using SurfFn = std::function<Surf(vec3 p, vec3 n)>;

struct MeshBuilder {
    Mesh out;
    mat4 xf;
    Mat mat = M_PLAIN;
    vec3 tint = {1, 1, 1};
    uint8_t bone = 0;
    float sway = 0, uvScale = 1;

    MeshBuilder& use(Mat m, vec3 t = {1, 1, 1}) { mat = m; tint = t; return *this; }
    uint32_t vert(vec3 p, vec3 n, float u, float v, float wear = 0);
    void tri(vec3 a, vec3 b, vec3 c);
    void quad(vec3 a, vec3 b, vec3 c, vec3 d);                                 // CCW, uv in metres
    void quadUV(vec3 a, vec3 b, vec3 c, vec3 d, vec2 uv0, vec2 uv1);           // a = uv0, c = uv1
    void rect(float x0, float y0, float x1, float y1, float z);                // faces +Z, uv = (x, y)
    void box(vec3 centre, vec3 size);
    void bevel(vec3 centre, vec3 size, float r);                               // rounded shading + edge wear
    void cyl(vec3 a, vec3 b, float ra, float rb, int seg = 12, bool caps = true);
    void lathe(vec3 base, const std::vector<vec2>& profile, int seg = 24, bool smoothShade = true); // (radius, y)
    void tube(const std::vector<vec3>& path, float r, int seg = 6, float rEnd = -1);
    void sphere(vec3 c, vec3 r, int seg = 12);
    void prism(const std::vector<vec2>& ccw, float z0, float z1, float bev = 0); // extrude XY outline along Z
    void rock(vec3 c, vec3 r, uint32_t seed);
    void sdf(vec3 lo, vec3 hi, float cell, const SdfFn& d, const SurfFn& s);
};
struct Push { // scoped transform
    MeshBuilder& b; mat4 old;
    Push(MeshBuilder& mb, const mat4& m) : b(mb), old(mb.xf) { b.xf = b.xf * m; }
    ~Push() { b.xf = old; }
};

// Signed-distance primitives.
float sdBox(vec3 p, vec3 half, float r = 0);
float sdCapsule(vec3 p, vec3 a, vec3 b, float ra, float rb = -1);
float sdEllipsoid(vec3 p, vec3 r);
inline float smin(float a, float b, float k) { float h = std::max(k - std::fabs(a - b), 0.f) / k; return std::min(a, b) - h * h * k * 0.25f; }
inline float smax(float a, float b, float k) { return -smin(-a, -b, k); }

struct Hit { float t = 1e9f; vec3 p, n; uint32_t tri = ~0u; bool ok() const { return tri != ~0u; } };
struct Bvh {
    struct Node { vec3 lo; uint32_t first; vec3 hi; uint32_t count; };
    std::vector<Node> nodes; std::vector<uint32_t> tris;
    std::vector<vec3> a, e1, e2;      // reordered triangle data
    void build(const Mesh& m, const std::function<bool(const Vertex&)>& include);
    Hit trace(vec3 o, vec3 d, float maxT) const;
    bool occluded(vec3 o, vec3 d, float maxT) const;
private:
    template <bool Any> Hit walk(vec3 o, vec3 d, float maxT) const;
};
