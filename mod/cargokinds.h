#pragma once
// The cargo a job may place (jobs.h Object, asset NAME): the game's items by their hash (testmode.cpp has where the crates were
// read; the arms and the gear are from the game's own list of items, game_offsets.md "Every item of the game"). It lies at its place once
// the run is under way and someone is near, belongs to the job, and is taken away when the run ends (cargoset.h).
//   A crate is there once, for everyone: whoever carries it, delivers it.
//   Arms and gear (`own`) lie there for every player: each game makes its own, the others do not see it, and none of it counts as cargo.
// Header-only and pure.
#include <cstdint>
#include <string>
namespace mod::cargokinds {
constexpr const char* Arms="Arms";constexpr const char* Gear="Gear";                                     // their shelves
struct Kind { const char* name;uint32_t hash;const char* title;const char* shelf="Cargo";bool own() const {return shelf[0]!='C';}bool arms() const {return shelf[0]=='A';} };
constexpr unsigned GearMost=60,CountMax=8,BackMin=10,BackMax=600;                                       // things of a job that are each player's own; pieces of one; seconds until it comes back
inline constexpr Kind Kinds[]={{"resins_small",0x0782598d,"Small resins crate"},{"resins",0x0ae5c9ac,"Resins crate"},{"metals",0x485b9f46,"Metals crate"},{"ceramics",0x09e6bb84,"Ceramics crate"},
    {"chemicals",0x2b555a36,"Chemicals crate"},{"special_alloys",0x0f0cdc02,"Special alloys crate"},{"chiral_crystals",0x3325515b,"Chiral crystals"},
    {"hematic_grenades",0x22de3832,"Hematic grenades",Arms},{"grenades",0x2f7a7de8,"Grenades",Arms},{"stun_bombs",0x76e6375a,"Stun bombs",Arms},{"smoke_grenades",0x17dd47ad,"Smoke grenades",Arms},
    {"handgun",0x4d53130a,"Handgun",Arms},{"anti_bt_handgun",0x6bf2f4e2,"Anti-BT handgun",Arms},{"rifle",0x10898122,"Assault rifle",Arms},{"rifle_rubber",0x62e20221,"Non-lethal assault rifle",Arms},
    {"shotgun",0x736de35c,"Shotgun",Arms},{"shotgun_riot",0x2d7edf78,"Riot shotgun",Arms},{"bola_gun",0x264350b1,"Bola gun",Arms},{"maser_gun",0x61f1f8e3,"Maser gun",Arms},{"sticky_gun",0x1aa2b26e,"Sticky gun",Arms},
    {"grenade_launcher",0x6a1623e4,"Grenade launcher",Arms},{"rocket_launcher",0x36da0d49,"Multi-rocket launcher",Arms},{"quad_launcher",0x44b18e4a,"Quadruple rocket launcher",Arms},{"decoy",0x1a8b69f4,"Decoy cargo",Arms},
    {"blood_bag",0x6661b0bf,"Blood bag",Gear},{"climbing_anchors",0x7a8e9acb,"Climbing anchors",Gear},{"carry_ladder",0x56f625ec,"Ladder to carry",Gear},{"pcc",0x656ebd19,"PCC",Gear},
    {"floating_carrier",0x1d551e51,"Floating carrier",Gear},{"power_skeleton",0x235a9392,"Power skeleton",Gear},{"speed_skeleton",0x4261e365,"Speed skeleton",Gear},{"terrain_skeleton",0x6e195c42,"All-terrain skeleton",Gear},
    {"repair_spray",0x03d972d6,"Container repair spray",Gear}};
inline const Kind* find(const std::string& n){for(auto& k:Kinds)if(n==k.name)return &k;return nullptr;}
inline bool own(const std::string& n){const auto* k=find(n);return k&&k->own();}
}
