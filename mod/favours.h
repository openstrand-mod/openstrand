#pragma once
// A small delivery somebody on the way asks for (docs/reference/features/passers.md "Something to take along"): a crate on his back, somebody who waits for
// it some way off, and a word of thanks. It is an ordinary job (jobs.h) made in his own game, for himself; the server is told once it is done
// (../world/passers.cpp). Pure. Points as in jobs: x and z on the map, y up.
#include "jobs.h"
#include <optional>
#include <string>
#include <vector>
namespace mod::favours {
constexpr double NearestM=250,FarthestM=1400;                                  // from here to whoever waits
constexpr const char* JobId="local-fa500001";
struct Goal { std::string id;jobs::Point at; };                                // a place where people really go: a home, the hub, an end of a path
// Which of them it is for: one further than NearestM and nearer than FarthestM, by the seed; none: there is nobody to take anything to.
std::optional<Goal> choose(const std::vector<Goal>&,const jobs::Point& here,uint64_t seed);
// `from`: who asks. The start is where he stands. `there`: whoever else is about, here and where it goes: whoever waits is somebody else, by name and by looks.
jobs::Job parcel(const std::string& from,const jobs::Point& here,const Goal&,uint64_t seed,const std::vector<jobs::Object>& there={});
}
