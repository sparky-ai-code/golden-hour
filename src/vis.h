// What can be seen from where. The town was drawn from every place a player can stand, in all directions; whatever got no pixel from
// a place is never drawn from there. After changing a map, run ./build.sh sight to make these lists (assets/sight*.bin) again.
#pragma once
#include "core.h"
#include <bitset>
namespace vis {
constexpr int NEAR_SIDE = 32, COLUMNS = NEAR_SIDE * NEAR_SIDE + 1024, PARTS = COLUMNS + 3 * NEAR_SIDE * NEAR_SIDE; // 6 m squares in town, then 48 m squares of the surroundings
struct Seen { std::bitset<PARTS> town; std::bitset<448> air; };
constexpr float SMALL = .30f;                      // triangles with shorter edges are details, left out from some distance on
inline int part(int column, int kind) { return column < 0 || !kind ? column : column >= NEAR_SIDE * NEAR_SIDE ? -1 : COLUMNS + (kind - 1) * NEAR_SIDE * NEAR_SIDE + column; } // big surfaces, details, small details and signs of a square are seen separately
int column(vec3 c);                                // the square a triangle belongs to, by its middle; -1 = always drawn
bool bake(const char* path, int effort, int shard = 0, int shards = 1); // several PCs can each do every n-th square; tests/sight_merge.py joins the files
bool load();                                       // false = the map does not fit this town, so everything on screen is drawn
const Seen* from(vec3 eye);                        // null where no player can stand (intro, death camera): draw everything
bool actor(const Seen* s, vec3 c, float r);        // could something this big, standing here, be seen?
extern bool enabled;                               // tests compare pictures with and without
}
