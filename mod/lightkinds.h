#pragma once
// The lights a job may play in (jobs.h ActionKind::Light), by name: how much of the day's light is left, how much darker or brighter the picture is, and what colour lies over
// it (worldlight.h, ambience.h). Header-only and pure. A name is part of a job's text: one that players have used stays.
#include <array>
#include <string>
namespace mod::lightkinds {
// stops: one is twice the light, minus one half of it. colour lies over the picture by `over` (0 to 1): everywhere from `inner` 0 on, or from there to `outer` only
// (a picture's half width is about 1). day: how much there is of the day's own light, 1 all of it (ambience.h): with little of it, lamps and signs stand out.
struct Light { float stops=0;std::array<float,3> colour{1,1,1};float over=0,inner=0,outer=0.01f,day=1; };
struct Kind { const char* id;const char* title;const char* what;Light light; };
inline constexpr Kind Kinds[]={
    {"night","Night","Dark and blue. Lamps, signs and headlights stand out.",{0,{.55f,.7f,1.f},.6f,0,.01f,.03f}},
    {"evening","Evening","Low gold light, long before the dark.",{-.4f,{1.f,.78f,.5f},.7f,0,.01f,.7f}},
    {"alarm","Alarm","Everything in red. Something has gone wrong.",{-1.f,{1.f,.22f,.16f},.75f,0,.01f,.5f}},
    {"frost","Frost","Cold, pale and bright.",{.4f,{.72f,.9f,1.f},.7f,0,.01f,1.f}},
    {"gloom","Gloom","A day that never quite came.",{-1.6f,{.8f,.86f,.86f},.4f,0,.01f,.45f}},
};
inline const Kind* find(const std::string& id){for(auto& k:Kinds)if(id==k.id)return &k;return nullptr;}
}
