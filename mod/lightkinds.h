#pragma once
// The lights a job may play in (jobs.h ActionKind::Light), by name: how much of the day's light is left and what colour it has, how much darker or brighter the picture is
// (worldlight.h, ambience.h). Header-only and pure. A name is part of a job's text: one that players have used stays.
#include <array>
#include <string>
namespace mod::lightkinds {
// day: how much there is of the day's own light, 1 all of it, and tint: its colour, for sun and sky are taken times it; lamps and signs keep theirs and stand out. ground: how much
// more of it falls on the ground than from such a sky, so that one still sees the way.
// stops: the picture, one is twice as bright, minus one half as bright. film: a colour laid over all of the picture, lamps and signs too, by `over` (0 none of it, 1 nothing else is seen).
struct Light { float stops=0,day=1,ground=1;std::array<float,3> tint{1,1,1},film{1,1,1};float over=0;
    float height=0,side=0,there=0; };                                                   // the sun so many degrees over the horizon, from this side (-160: where the game has it), when there is 1; 0: where the game has it
struct Kind { const char* id;const char* title;const char* what;Light light; };
inline constexpr Kind Kinds[]={   // as they were seen in the running game, 2026-12-25
    {"dawn","Dawn","The sun has only just come up: long shadows, cool air.",{.3f,1.f,2.f,{1.05f,.9f,1.05f},{1,1,1},0,5,100,1}},
    {"evening","Evening","The sun stands low: gold light and long shadows.",{0,1.f,2.2f,{1.15f,.93f,.68f},{1,1,1},0,6,-160,1}},
    {"night","Night","Dark and blue. Lamps, signs and headlights stand out.",{.2f,.03f,4.f,{.5f,.68f,1.f}}},
    {"dark","Pitch dark","No moon and no stars. You see what a lamp shows you.",{.5f,1.f,6.f,{.6f,.75f,1.f},{1,1,1},0,-4,-160,1}},
    {"alarm","Alarm","Everything in red. Something has gone wrong.",{0,.2f,2.2f,{1.4f,.14f,.08f},{1.f,.1f,.05f},.04f}},
    {"frost","Frost","Cold, pale and bright.",{.4f,1.f,1.4f,{.68f,.92f,1.32f},{1,1,1},0,13,-160,1}},
    {"gloom","Gloom","A day that never quite came.",{0,.16f,1.6f,{.82f,1.f,.95f}}},
};
inline const Kind* find(const std::string& id){for(auto& k:Kinds)if(id==k.id)return &k;return nullptr;}
// How light it is with it, against the game's own day (1): what is left of the day, and how high the sun stands (its own 30 degrees; below the horizon it is night).
inline float bright(const Light& l){const float high=30+(l.height-30)*l.there,part=(high+2)/25;return l.day*(part<0?0:part>1?1:part);}
}
