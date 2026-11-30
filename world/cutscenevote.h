#pragma once
// Shared cutscenes with a vote to skip (docs/reference/features/cutscene-vote.md). The event kind `cutscene` is one
// entry per cutscene (key: the game's 62-bit hash of its identity) and player (party: supplyParty of his id, set by the
// server). The mod says its state; the server validates, orders and expires; the others count.
// data: generation, flags, sequence, seconds in. flags: bits 0-1 kind, 2 skippable, 3-4 rule, 6 host (set by the server).
#include <cstdint>
namespace world::cutscene {
constexpr int64_t KeepSeconds=120;                 // an entry not said again for this long is gone
constexpr unsigned PerPlayer=16,SayBurst=24;       // entries one player keeps, says in SayWindowSeconds
constexpr int64_t SayWindowSeconds=10,KeyMax=(int64_t(1)<<62)-1;
constexpr int64_t GenerationMax=int64_t(1)<<40,SequenceMax=int64_t(1)<<31,InSecondsMax=86400;
enum State:int {Left=0,In=1,Voted=2,Ready=3,Decided=4,LeftDecided=5};
constexpr int StateMax=LeftDecided,FlagHost=64,FlagMax=31;
inline bool left(int state){return state==Left||state==LeftDecided;}
// The rule values of the server's `cutscene_skip` and of the player's: the code in the flags is the index.
constexpr const char* Rules[]={"each","majority","all","host"};
}
