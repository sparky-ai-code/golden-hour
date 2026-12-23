// Deferred renderer: G-buffer, baked bounce light, screen-space reflections, volumetric sun, TAA, film grade.
#pragma once
#include "mesh.h"
#include <functional>

struct Draw { int mesh; int bone; int stride = 0, count = 1; vec3 c; float r = 0; }; // c, r = bounds, so it is skipped when out of sight (r = 0: always drawn); with stride 1 each copy sits at its own matrix.          // bone = first matrix index in RenderScene::bones
struct PointLight { vec3 p; float r; vec3 c; };
enum PartType { P_SMOKE, P_FIRE, P_STREAK, P_STAR, P_GLOW, P_CHIP, P_RING };
struct PartGpu { vec3 p; float size; vec3 c; float a; float type, rot, seed, gain; vec3 axis; float length; };
struct DecalGpu { vec3 p; float size; vec3 x; float seed; vec3 y; float pad; };
struct UiVert { float x, y, u, v; uint8_t c[4]; };

struct RenderScene {
    mat4 cam;                       // camera-to-world, -Z forward
    float fov = 1.2f, vmFov = .95f;
    float time = 0, dt = 0;
    std::vector<mat4> bones{mat4()}; // index 0 is identity
    std::vector<Draw> world, view;  // view = first-person model, drawn over the scene
    std::vector<PointLight> lights;
    std::vector<PartGpu> parts;
    std::vector<DecalGpu> decals;
    float hurt = 0, desat = 0, fade = 0, ads = 0, letterbox = 0, menu = 0;
    bool cut = false;               // camera teleported: drop history
    int bone(const mat4& m) { bones.push_back(m); return int(bones.size()) - 1; }
};
struct Quality { float scale = .75f; float blur = .6f; bool light = false; }; // light = cheaper effects for weak graphics
extern Quality quality;

namespace render {
void initCore();                    // shaders and UI, enough for the loading screen
void initMaterials();
void initWorld(const std::function<void()>& waiting); // uploads the current map, paints its sky, bakes sun shadow and bounced light; calls `waiting` meanwhile
void bakeProbes();                  // needs everything above
int upload(const Mesh& m);
void frame(const RenderScene& s, int w, int h, unsigned target = 0);
void beginUi(int w, int h, bool clear, unsigned target = 0);
void uiTexture(int w, int h, const uint8_t* a, int y0, int y1); // only rows y0 to y1 changed
void drawUi(const std::vector<UiVert>& v, int w, int h);
extern vec3 sunDir;
extern int failChecks;              // tests: pretend this many "did the town draw" checks failed
struct Stats { int tris = 0; float gpuMs = 0; bool profile = false; std::vector<std::pair<const char*, std::vector<double>>> passes; } extern stats;
void lookAround(const std::vector<vec3>& eyes, int boxes, int boxCount, std::vector<uint32_t>& hit); // which town squares, then which boxes, get a pixel from any of the eyes; for vis::bake
extern bool still; void readDepth(std::vector<float>& d); // for tests: no per-frame jitter, and what the last frame drew
}
struct GiVolume { int nx, ny, nz; vec3 lo, size; std::vector<float> sh[3]; }; // four floats per probe and channel
GiVolume bakeGi(vec3 sunDir, vec3 sunCol, const std::vector<vec3>& sky, int skyW, int skyH);
