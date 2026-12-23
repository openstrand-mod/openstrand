#pragma once
// A broken route in the save must not crash the game. The game records the way Sam walks for each order under way: per order a range of a list of
// points. An order opened and closed on the spot leaves an empty, closed range. When another order's range is taken out, the game numbers the ranges again
// (0x3409f20) and gives the empty one the mark of a point nobody uses, -1; the next time it reads in front of the list, and the time after that wherever the
// stray number points. The ranges are saved unchecked, so the game then dies at that order's results at every try (ds.exe+0x3409feb).
//
// The mod looks at the ranges just before the game numbers them: cut to the list, an empty closed one left out (it holds no way), an empty open one put at the
// end, where the next point goes. A range that holds points stays, and so does the order of the ranges. This also mends a save that has such a range already.
//
// The cause, the place and the rules are Stranded Together's (TrollTaylor, v1.0.19, commit 361fd9f4, native/mod/delivery_route.cpp and delivery_route_rules.hpp).
// On the game's worker, inside the recorder's own job, which owns both lists: nothing here locks or logs; the runtime logs the counts.
#include "detour.h"
#include "discovery.h"
#include <cstdint>
#include <string>
namespace mod::routeguard {
struct Range { uint64_t order=0;int32_t begin=0,end=0;uint8_t closed=0,pad[7]={}; };   // the game's layout
static_assert(sizeof(Range)==0x18);
struct Lists { int32_t ranges=0,rangeRoom=0;Range* range=nullptr;int32_t points=0,pointRoom=0;void* point=nullptr; };
static_assert(sizeof(Lists)==0x20);
constexpr uint64_t RenumberRva=0x3409f20;               // the function that numbers a route's points again (Steam and Epic)
constexpr int32_t MaxRanges=4096,MaxPoints=1000000;   // more than this, or less than nothing: not the lists this knows, left to the game
struct Mended { int32_t kept=0;unsigned left=0,cut=0;bool changed=false; };   // left: empty closed ones left out; cut: ranges that lay outside the list
Mended mend(Range*,int32_t ranges,int32_t points);
bool mend(Lists&);                                    // both checks, and the count put back; true when something was changed
struct Counts { uint64_t mends=0,left=0,cut=0,odd=0; };
Counts counts();
extern const detour::Spec Site;
bool install(discovery::Sampler&,std::string& why);   // once; false and why when it cannot
}
