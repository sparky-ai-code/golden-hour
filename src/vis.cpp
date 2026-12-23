#include "vis.h"
#include "game.h"
#include <cstring>
#include <windows.h>
namespace vis {
bool enabled = true;
namespace {
constexpr float X0 = -32, Z0 = -102, EYE = 2, AIR = 4, TOP = 4; constexpr int EX = 32, EZ = 56, AX = 16, AZ = 28; constexpr uint16_t SHUT = 0xffff;
std::vector<Seen> sets; std::vector<uint16_t> which; // which = the set of each 2 m square, SHUT where nobody can stand
struct Head { uint32_t triangles, sets; }; // the map only fits the town it was made for
int eyeCell(int x, int z) { return x < 0 || z < 0 || x >= EX || z >= EZ ? -1 : z * EX + x; }
int airCell(float x, float z) { int i = int(std::floor((x - X0) / AIR)), k = int(std::floor((z - Z0) / AIR)); return i < 0 || k < 0 || i >= AX || k >= AZ ? -1 : k * AX + i; }
uint32_t triangles() { return uint32_t(world.mesh.i.size() / 3); }
}
int column(vec3 c) {
    bool far_ = len(flat(c - vec3(0, 0, -50))) > 90; float s = far_ ? 48.f : 6.f; int n = far_ ? 32 : NEAR_SIDE, x = int(std::floor(c.x / s)) + n / 2, z = int(std::floor((c.z + (far_ ? 0 : 48)) / s)) + n / 2;
    return x < 0 || z < 0 || x >= n || z >= n ? -1 : (far_ ? NEAR_SIDE * NEAR_SIDE : 0) + z * n + x;
}
bool bake(const char* path, int effort, int shard, int shards) {
    std::vector<Seen> own(EX * EZ); std::vector<std::vector<vec3>> stand(EX * EZ); Mesh boxes; // one box per air square: any pixel of it on screen means somebody in there could be seen
    for (int c = 0; c < AX * AZ; c++) { uint32_t first = uint32_t(boxes.v.size()); for (int k = 0; k < 8; k++) { Vertex v{}; v.p = {X0 + float(c % AX + (k & 1)) * AIR, k & 2 ? TOP : .02f, Z0 + float(c / AX + (k >> 2)) * AIR}; boxes.v.push_back(v); } for (uint32_t i : {0, 1, 3, 0, 3, 2, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 3, 7, 1, 7, 5}) boxes.i.push_back(first + i); }
    int mesh = render::upload(boxes); std::vector<uint32_t> hit;
    for (int e = 0; e < EX * EZ; e++) {
        if (e % shards != shard) continue; Rng rng(uint32_t(e) * 7919 + 17); auto& at = stand[size_t(e)]; for (int k = 0; k < 16; k++) { vec3 p(X0 + float(e % EX) * EYE + (float(k % 4) + .5f) * .5f, 0, Z0 + float(e / EX) * EYE + (float(k / 4) + .5f) * .5f); if (nav::walkable(p)) at.push_back(p); } if (at.empty()) continue;
        std::vector<vec3> eyes; for (int k = 0; k < effort; k++) eyes.push_back(at[size_t(rng.i(int(at.size())))] + vec3(rng.range(-.45f, .45f), k & 1 ? rng.range(1.3f, 1.9f) : rng.range(.8f, 3.1f), rng.range(-.45f, .45f)));
        render::lookAround(eyes, mesh, AX * AZ, hit); for (size_t c = 0; c < PARTS; c++) own[size_t(e)].town[c] = hit[c] != 0; for (size_t c = 0; c < size_t(AX * AZ); c++) own[size_t(e)].air[c] = hit[PARTS + c] != 0; for (vec3 p : eyes) if (int c = airCell(p.x, p.z); c >= 0) own[size_t(e)].air[size_t(c)] = true;
    }
    which.assign(EX * EZ, SHUT); sets.clear(); 
    for (int z = 0; z < EZ; z++) for (int x = 0; x < EX; x++) { if (stand[size_t(eyeCell(x, z))].empty()) continue; which[size_t(eyeCell(x, z))] = uint16_t(sets.size()); sets.push_back(own[size_t(eyeCell(x, z))]); }
    FILE* f = fopen(path, "wb"); if (!f) return false; Head h{triangles(), uint32_t(sets.size())}; fwrite(&h, sizeof h, 1, f); fwrite(which.data(), 2, which.size(), f); fwrite(sets.data(), sizeof(Seen), sets.size(), f); return fclose(f) == 0;
}
bool load() {
    sets.clear(); HRSRC r = FindResourceA(nullptr, ("SIGHT" + std::to_string(world.map)).c_str(), MAKEINTRESOURCEA(10)); size_t n = r ? SizeofResource(nullptr, r) : 0; HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr; auto* p = g ? static_cast<const char*>(LockResource(g)) : nullptr; Head h{}; constexpr size_t W = size_t(EX) * EZ * 2;
    if (!p || n < sizeof h + W) return false; memcpy(&h, p, sizeof h); if (h.triangles != triangles() || n < sizeof h + W + size_t(h.sets) * sizeof(Seen)) return false;
    which.resize(W / 2); memcpy(which.data(), p + sizeof h, W); sets.resize(h.sets); memcpy(static_cast<void*>(sets.data()), p + sizeof h + W, h.sets * sizeof(Seen)); return true;
}
const Seen* from(vec3 eye) { if (!enabled || sets.empty() || eye.y > 3.1f || eye.y < .8f) return nullptr; int c = eyeCell(int(std::floor((eye.x - X0) / EYE)), int(std::floor((eye.z - Z0) / EYE))); return c >= 0 && which[size_t(c)] < sets.size() ? &sets[which[size_t(c)]] : nullptr; }
bool actor(const Seen* s, vec3 c, float r) { if (!s || c.y + r > TOP) return true; for (float x : {-r, 0.f, r}) for (float z : {-r, 0.f, r}) { int a = airCell(c.x + x, c.z + z); if (a < 0 || s->air[size_t(a)]) return true; } return false; }
}
