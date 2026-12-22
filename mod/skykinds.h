#pragma once
// The weather a job may place (jobs.h Object, asset NAME; its radius is the object's spread). It holds only in the games of those
// who play it, while it is under way. No time of day: the game keeps one light whatever its clock says (live sm2, 2026-12-22:
// hour 0 read back, the sky as at noon). Header-only and pure.
#include <cstdint>
#include <string>
namespace mod::skykinds {
struct Kind { const char* name;int mode;const char* title; };   // mode: 0 clear, 1 timefall, 2 heavy timefall
inline constexpr Kind Kinds[]={{"timefall",1,"Timefall"},{"storm",2,"Storm"},{"clear_sky",0,"Clear sky"}};
inline const Kind* find(const std::string& n){for(auto& k:Kinds)if(n==k.name)return &k;return nullptr;}
constexpr unsigned Most=6,RadiusMin=20,RadiusMax=500,RadiusDefault=100;   // Most: of one job (the mod's influences 10..15, weather.h)
constexpr unsigned FirstSlot=10;constexpr float LifetimeS=20;constexpr uint64_t RenewMs=8000;
}
