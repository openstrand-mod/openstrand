#pragma once
// How much light there is in the open world at all: sun, sky, clouds, what they throw back, haze that glows (docs/design/world-light.md). worldlight.h lays its colour over the
// finished picture, and that makes lamps as dark as the ground they stand on; less light in the world leaves lamps, signs and headlights as bright as they are.
// The game works it out anew for every frame: each of its light cycles (the hour's, the weather's) is blended into one state (AmbienceCycleBase's vfunc 13, game_offsets.md
// "The light of the open world"). That one function is wrapped: what a cycle has just added to the numbers that say how much light there is, is taken times `amount`.
// No resource of the game is changed, and with the amount 1 nothing is.
#include "codepins.h"
#include "discovery.h"
#include <cstddef>
#include <cstdint>
#include <string>
namespace mod::ambience {
constexpr uint64_t BlendAt=0x1ae1d00,WhichAt=0x578ff04;         // blend(cycle, state, hour, shafts, weights[3]); which of the three weights counts
// Floats of that state, by what they light. Part: a bit each, so that the lab can try them one by one.
struct Field { uint16_t at;uint8_t count;uint16_t part; };
enum Part : uint16_t { Clouds=1,Sun=2,Sky=4,Bounce=8,Still=16,Outer=32,Dome=64,Mist=128,Space=256,All=0xffff };
constexpr Field Fields[]={{0x4d0,3,Clouds},{0x514,2,Sun},{0x51c,1,Still},{0x520,1,Sky},{0x528,1,Bounce},{0x5e0,3,Outer},{0x630,1,Dome},{0x6a0,3,Mist},{0x74c,1,Dome},{0x764,1,Space},{0x7c0,2,Space}};
constexpr size_t Floats=[]{size_t n=0;for(auto& f:Fields)n+=f.count;return n;}();
void take(const uint8_t* state,float (&was)[Floats]);            // before a cycle is blended in
// Afterwards. The game's blend is new = was + (cycle - was) * weight: what was is already as dark as it should be, so only the cycle's share is taken times the amount.
void dim(uint8_t* state,const float (&was)[Floats],float weight,float amount,uint16_t parts=All);
using Amount=float(*)();                                         // asked in every frame, on the game's own threads: 1 all of the day's light, 0 none
bool install(const discovery::Sampler&,Amount,std::string& why);  // once; Windows
bool installed();
void parts(uint16_t);                                            // the lab's: only these
}
