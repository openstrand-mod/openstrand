#pragma once
// The weather a job may place (jobs.h Object, asset NAME; its radius is the object's spread) and the hours it may be played at.
// Both hold only in the games of those who play it, while it is under way. Header-only and pure.
#include <cstdint>
#include <string>
namespace mod::skykinds {
struct Kind { const char* name;bool rain;const char* title; };
inline constexpr Kind Kinds[]={{"timefall",true,"Timefall"},{"clear_sky",false,"Clear sky"}};
inline const Kind* find(const std::string& n){for(auto& k:Kinds)if(n==k.name)return &k;return nullptr;}
constexpr unsigned Most=6,RadiusMin=20,RadiusMax=500,RadiusDefault=100;   // Most: of one job (the mod's influences 10..15, weather.h)
constexpr unsigned FirstSlot=10;constexpr float LifetimeS=20;constexpr uint64_t RenewMs=8000;
struct Hour { const char* name;unsigned hour;const char* title; };
inline constexpr Hour Hours[]={{"dawn",6,"Dawn"},{"noon",12,"Noon"},{"dusk",19,"Dusk"},{"night",0,"Night"}};
inline const Hour* hour(const std::string& n){for(auto& k:Hours)if(n==k.name)return &k;return nullptr;}
}
