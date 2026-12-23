// Building blocks shared by the maps. Everything is added to B (solid) or G (glass) and, where it stops a player, to world.solids.
#pragma once
#include "world.h"
namespace kit {
extern MeshBuilder B, G; // opaque and glass
extern Rng R;
const vec3 TRIM{.80f, .71f, .57f}, IRON{.13f, .13f, .14f}, CREAM{.93f, .88f, .76f}, GREEN{.22f, .36f, .22f}, WOOD{.50f, .34f, .22f}, RED{.78f, .12f, .08f};
inline mat4 wallFrame(vec3 p, vec3 out) { return basis(cross(vec3(0, 1, 0), out), {0, 1, 0}, out, p); }
struct Hole { float x0, y0, x1, y1; bool arch = false; };
enum Shut { OPEN, CLOSED, NONE };
struct Win { float w = 1.0f, h = 1.55f; Shut shut = OPEN; bool bars = false, balcony = false, ac = false; vec3 shutter = GREEN; vec3 curtain = {.90f, .84f, .70f}; bool flowers = false; };
enum Kind { G_NONE, G_DOOR, G_BARS, G_SHUTTER, G_ARCH, G_WINDOW };
struct Ground { Kind k; float x; float w = 0; vec3 col = GREEN; };
struct Style { vec3 wall; vec3 shutter = GREEN; int floors = 3; float g = 3.7f, f = 3.05f; float bay = 2.5f; float balcony = .4f; bool plinth = true; bool pipe = true; vec3 trim = TRIM; bool top = true; };
void solid(vec3 c, vec3 size, float yaw = 0, bool low = false);
void solidLocal(vec3 c, vec3 size, bool low = false);
void wall(float w, float y0, float y1, const std::vector<Hole>& holes, float depth, bool inside, Surf in = {});
void lantern(vec3 p);
void flowers(vec3 p, float w, int n, vec3 bloom);
void window(float cx, float y, const Win& o);
void door(float cx, float w, float h, vec3 col, float z = -.16f);
void sign(Sign s, vec3 c, float w, float h, vec3 tint = {1, 1, 1});
void rollShutter(float cx, float w, float h, vec3 col);
void awning(float cx, float y, float w, float d, vec3 a, vec3 b, float drop = .75f);
void cable(vec3 a, vec3 b, float sag, float r = .012f);
void cornice(float w, float y, vec3 col);
float facade(vec3 origin, vec3 out, float w, const Style& s, const std::vector<Ground>& ground);
void bougainvillea(vec3 base, float w, float h, int leaves);
void rubble(vec3 c, float rx, float rz, float h, int n, vec3 col = {.86f, .70f, .56f});
void car(vec3 p, float yaw, vec3 col, bool burnt = false);
void barrier(vec3 p, float yaw);
void sandbags(vec3 p, float yaw, float L, int rows);
void barrelMesh(MeshBuilder& B, vec3 p, vec3 a, vec3 b, bool banded);
void barrel(vec3 p, vec3 a, vec3 b);
void crate(vec3 p, float s, float yaw);
void bin(vec3 p);
void gasMesh(MeshBuilder& B, vec3 p);
void gas(vec3 p);
void pot(vec3 p, float s, vec3 bloom);
void chair(vec3 p, float yaw, bool fallen = false);
void table(vec3 p);
void umbrella(vec3 p);
void balustrade(vec3 a, vec3 b, float H = 1.0f);
void tree(vec3 p, float H);
void laundry(float z, float y, float x0, float x1);
void bunting(vec3 a, vec3 b, float sag);
void brokenWall(float w, float h, float t, vec3 col, uint32_t seed, float slope);
void ground(Mat m, float x0, float z0, float x1, float z1, float y, float wet); // paving in 4 m slabs; wet = 0 dry ... 1 puddles
void ammoBox(vec3 p);
void hills();                                       // the far shore with its houses, seen from every map
}
