#pragma once
// The goal of the week (docs/reference/features/porter-level.md#the-goal-of-the-week): so many points that all porters of a server bring in together
// from Monday to Sunday. The server keeps it (world/jobs.cpp together) and the game shows it (mod/finder.cpp). Pure.
#include <algorithm>
#include <cstdint>
namespace weekgoal {
constexpr int64_t Least=300,Most=1000000,Step=50;
// What a week asks for: a tenth more than all of them did the week before, in steps of 50. A quiet week makes the next goal small again.
inline int64_t target(int64_t before){return std::clamp<int64_t>((std::clamp<int64_t>(before,0,Most)*11/10+Step-1)/Step*Step,Least,Most);}
inline int percent(int64_t points,int64_t target){return target<=0?0:int(std::clamp<int64_t>(points*100/target,0,100));}   // 100 only when it is reached
}
