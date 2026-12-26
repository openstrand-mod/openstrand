#pragma once
// The three sides somebody can play for on a server (docs/reference/features/factions.md): who they are, what their work is and what one is called after how
// much of it. The server keeps whose side a player is on and what they did for it (world/jobs.cpp), the game shows it (mod/finder.cpp, the name tags). Pure.
// What somebody did for a side stays theirs, also when they change; a rank gives a name and work, never power over others.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
namespace factions {
struct Rank { int64_t from;const char* name; };
struct Side { const char* id;const char* name;const char* who;const char* work;const char* mark;std::array<Rank,6> ranks; };   // mark: before a name, short
constexpr size_t Count=3;
inline constexpr std::array<Side,Count> Sides{{
    {"bridges","Bridges","They carry what others need, and build the way there.","Deliveries, races, escorts and standing up to MULEs.","Bridges",{{{0,"Recruit"},{100,"Carrier"},{400,"Pathfinder"},{1000,"Line keeper"},{2500,"Captain"},{6000,"Pillar of the network"}}}},
    {"mules","MULEs","They take what others carry, because they cannot stop.","Matches against others, raids and stolen cargo.","MULE",{{{0,"Stray"},{100,"Lookout"},{400,"Raider"},{1000,"Ringleader"},{2500,"Camp boss"},{6000,"King of the road"}}}},
    {"drowned","The Drowned","They follow the tar, and what lives in it.","BTs, nights and everything that comes out of the tar.","Drowned",{{{0,"Listener"},{100,"Wader"},{400,"Tar walker"},{1000,"Caller"},{2500,"Voice of the deep"},{6000,"Tide bringer"}}}}}};
inline int index(const std::string& id){for(size_t i=0;i<Count;++i)if(id==Sides[i].id)return int(i);return -1;}   // -1: none
inline size_t rank(size_t side,int64_t standing){size_t r=0;for(size_t i=0;i<Sides[side].ranks.size();++i)if(standing>=Sides[side].ranks[i].from)r=i;return r;}
inline const char* rankName(size_t side,int64_t standing){return Sides[side].ranks[rank(side,standing)].name;}
inline int64_t next(size_t side,int64_t standing){for(auto& r:Sides[side].ranks)if(r.from>standing)return r.from;return 0;}   // what the next one begins at; 0: there is none
// What finished work is worth to one's side: twice as much when it is that side's own kind of work.
constexpr int64_t Job=10,Win=15,Event=40,Own=2;
constexpr int Shared=int(Count);                                                // a kind of work that is every side's own: a match between them
constexpr int64_t ChangeSeconds=3*86400;                                       // so long somebody stays before they may change
}
