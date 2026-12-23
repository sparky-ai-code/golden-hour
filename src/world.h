// The maps and the one that is loaded. Every map fits the same box: x -30 to 27.5 (west to east), z 8 to -99.6 (south to north), ground at 0.
#pragma once
#include "mesh.h"

struct Solid { vec3 c, h; float yaw = 0; bool low = false; };       // oriented box collider; low = usable as cover
struct Lamp { vec3 p; vec3 col; float r; bool fire = false; };
struct Prop { vec3 p; int kind; int solid; };                       // explosive: 0 drum, 1 gas bottle
struct UvRect { float x0, y0, x1, y1; };
enum Sign { S_GRAFFITI, S_AURORA, S_AVVISO, S_ORO, S_DAL, S_VIA, S_CLOCK, S_ROSE, S_GUN, S_PISTOL, S_DOCK, S_STATION, S_TRACK, S_COUNT };
constexpr int SIGN_ATLAS = 2048;
UvRect signUv(Sign s);
std::vector<uint32_t> renderSignAtlas();                            // RGBA8, SIGN_ATLAS squared

struct Spot { vec3 p; float yaw = 0; const wchar_t* name = L""; }; // yaw 0 looks north, positive turns east
struct Sky { vec3 sunDir, sun, zenith, horizon; float haze, cloud; };  // cloud: 0 clear, .5 broken, 1 overcast
struct MapInfo {                                                    // everything the rules need to know about a map
    const wchar_t *name, *blurb; void (*build)(); Sky sky;
    Spot menu; float menuPitch;                                     // the view behind the menu
    vec3 probe[4];                                                  // where reflections are recorded, in the open
    Spot start; vec3 centre;                                        // survival: where the player begins, and the middle of the fight
    Spot areas[12];                                                 // players appear here: 0 9 11 5 2 are the south side, 1 4 7 6 3 the north
    vec3 sites[12];                                                 // missions and patrols
    vec3 gates[7];                                                  // machines arrive here
    Spot lion, perch;                                               // where the lion wakes; the sniper's nest
    vec3 rings[6], flags[2], airlift;
};
constexpr int MAP_COUNT = 3;
extern const MapInfo* const MAPS[MAP_COUNT];                        // 0 is the old town, where the campaign plays

struct World {
    int map = 0; Mesh mesh, glass; const MapInfo& info() const { return *MAPS[map]; }
    std::vector<Solid> solids;
    std::vector<Lamp> lamps;
    std::vector<vec3> fires;                                        // burning wrecks: flame + smoke emitters
    std::vector<Prop> props;
    std::vector<vec3> ammo;                                         // restock crates
    Bvh bvh;
    void build(int map);
};
extern World world;

namespace layout {                                                 // old town, shared by its geometry and the campaign
constexpr float streetHalf = 4.6f, sideS = -33, sideN = -41, piazzaS = -56, piazzaN = -100, seaX = -31, hotelX = 28;
constexpr vec3 fountain{-3, 0, -77}, piazzaMark{0, 1.6f, -55}, wreck{7, 0, -90}, column{-18.6f, 0, -73.0f};
constexpr vec3 start{-1.45f, 0, 1.9f};
}

void append(MeshBuilder& b, const Mesh& m, const mat4& x);
void leaf(MeshBuilder& b, vec3 p, vec3 dir, vec3 up, float size);
Mesh buildProp(int kind);
void buildAirframe(MeshBuilder& b, bool wrecked);                   // Halo Six, nose toward +X
