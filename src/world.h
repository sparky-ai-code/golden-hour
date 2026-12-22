// Porto Solenne: street, side street, arch alley, cafe and piazza. The street runs north from the origin.
#pragma once
#include "mesh.h"

struct Solid { vec3 c, h; float yaw = 0; bool low = false; };       // oriented box collider; low = usable as cover
struct Lamp { vec3 p; vec3 col; float r; bool fire = false; };
struct Prop { vec3 p; int kind; int solid; };                       // explosive: 0 drum, 1 gas bottle
struct UvRect { float x0, y0, x1, y1; };
enum Sign { S_GRAFFITI, S_AURORA, S_AVVISO, S_ORO, S_DAL, S_VIA, S_CLOCK, S_ROSE, S_GUN, S_PISTOL, S_COUNT };
constexpr int SIGN_ATLAS = 2048;
UvRect signUv(Sign s);
std::vector<uint32_t> renderSignAtlas();                            // RGBA8, SIGN_ATLAS squared

struct World {
    Mesh mesh, glass;
    std::vector<Solid> solids;
    std::vector<Lamp> lamps;
    std::vector<vec3> fires;                                        // burning wrecks: flame + smoke emitters
    std::vector<Prop> props;
    std::vector<vec3> ammo;                                         // restock crates
    Bvh bvh;
    void build();
};
extern World world;

namespace layout {                                                 // shared by level geometry and mission script
constexpr float streetHalf = 4.6f, sideS = -33, sideN = -41, piazzaS = -56, piazzaN = -100, seaX = -31, hotelX = 28;
constexpr vec3 fountain{-3, 0, -77}, piazzaMark{0, 1.6f, -55}, wreck{7, 0, -90}, column{-18.6f, 0, -73.0f};
constexpr vec3 start{-1.45f, 0, 1.9f};
}

void append(MeshBuilder& b, const Mesh& m, const mat4& x);
void leaf(MeshBuilder& b, vec3 p, vec3 dir, vec3 up, float size);
Mesh buildProp(int kind);
void buildAirframe(MeshBuilder& b, bool wrecked);                   // Halo Six, nose toward +X
