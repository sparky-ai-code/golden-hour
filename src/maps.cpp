#include "kit.h"
World world;
extern const MapInfo TOWN, HARBOUR, FORTRESS;
const MapInfo* const MAPS[MAP_COUNT] = {&TOWN, &HARBOUR, &FORTRESS};
void World::build(int m) {
    using namespace kit; map = m; B = G = MeshBuilder(); R = Rng(7); solids.clear(); lamps.clear(); fires.clear(); props.clear(); ammo.clear();
    info().build(); for (vec3 f : fires) lamps.push_back({f + vec3(0, .8f, 0), vec3(1, .45f, .12f) * 9, 9, true});
    mesh = std::move(B.out); glass = std::move(G.out);
    bvh.build(mesh, [](const Vertex& v) { return v.mat != M_LEAF && v.mat != M_SIGN; });
}
