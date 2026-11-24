#pragma once
// What coop-swarm's stand-ins show of themselves in the broadcast mode (swarm.cpp --gear, --weapon, --cases), so a game
// draws them as porters rather than bare bodies: each one's gear set (gear.h, the same events a porter's game sends:
// the backpack, the wrist cuff on some, a weapon with --weapon) and what he carries on his back (carry_visual.h: a few
// cases). Every choice comes from the player's id alone: the same stand-in looks the same in every run, and two
// stand-ins next to each other mostly differ. Header-only (the swarm and its test need no game code).
#include "gear.h"
#include "carry_visual.h"
#include <algorithm>
#include <cstdint>
#include <vector>
namespace mod::standin {
// The cases a stand-in carries when nothing else is asked for: the small resins crate (made live by CreateBaggage,
// game_offsets.md "Test mode: material crates") and an id no item has, which the game side draws as its plain medium
// case (cargo_stack.cpp, caseFor).
constexpr uint32_t Resins=0x0782598d,PlainCase=0;
constexpr unsigned VariedLeast=2,VariedMost=5;   // --cases varied
// A well-mixed number for (id, what): splitmix64.
inline uint64_t mix(uint64_t id,uint64_t what){
#ifndef MUTANT_PARTNER_STANDIN_SAME
    uint64_t z=id*0x9e3779b97f4a7c15ull+what*0xbf58476d1ce4e5b9ull+0x632be59bd9b14e5bull;
#else
    uint64_t z=what*0xbf58476d1ce4e5b9ull+0x632be59bd9b14e5bull;
#endif
    z=(z^(z>>30))*0xbf58476d1ce4e5b9ull;z=(z^(z>>27))*0x94d049bb133111ebull;return z^(z>>31);
}
// The gear: the backpack always (the cases hang on its copy), the cuff on about half, and with `weapon` one weapon
// entry (gear.h WeaponHash; the ordinal picks one of the watching porter's weapons, modulo how many he has).
inline gear::WornSet wears(uint64_t id,bool weapon){
    gear::WornSet set{{gear::fnv("HLP_Backpack"),0}};
    if(mix(id,1)&1)set.push_back({gear::fnv("HLP_Hcuf"),0});
    if(weapon)set.push_back({gear::WeaponHash,uint8_t(mix(id,2)%16)});
    return set;
}
// The cases: between least and most of them (at most stack::Stack::MaxCases, 12), each one of `items`, on the back
// (slot 1), two columns as the stack draws them.
inline carry::Summary carries(uint64_t id,unsigned least,unsigned most,const std::vector<uint32_t>& items){
    carry::Summary out;if(items.empty()||most<least)return out;
    most=std::min(most,12u);least=std::min(least,most);
    unsigned n=least+unsigned(mix(id,3)%(most-least+1));
    for(unsigned i=0;i<n;++i){
        carry::Entry e;e.hash=items[mix(id,10+i)%items.size()];e.slot=1;e.column=uint8_t(i%2);e.level=uint8_t(i/2);e.count=1;
        out.push_back(e);}
    return out;
}
}
