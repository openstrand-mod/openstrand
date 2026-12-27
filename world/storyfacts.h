#pragma once
// The story fact set (docs/reference/features/story-facts.md): the server's copy of the story facts the games report. Each
// game reads the facts of an allow-list (data/story/mirror-facts.txt, 158 facts: scene conditions, order and mission state,
// earlier cutscenes' done flags, the story progression integer) and says the ones that changed in its world; the server
// merges what every player says into one set, and every game applies the differences with the game's own setters.
// The list and the classes come from Stranded Together (TrollTaylor/stranded-together@937adbe, tools/testenv/mirror-facts.txt,
// native/mod/cut_mirror_rules.hpp "stage 4"), the merge for many players is ours. Header only, pure: no clock, no I/O.
//
// Classes (storycat::MFactClass): C a scene condition (both ways), P order or mission state, F an earlier demo's flag, G an
// integer gate (P, F and G rise only). Play facts are not on the list and are never kept. The class of a fact is the list's,
// never the sender's.
//
// The merge (merge()):
//   - a fact that is not on the list, or a value out of range (a bool is 0 or 1, an integer 0..ValueMax): refused;
//   - a fact the server does not hold yet: taken;
//   - the same value again: nothing changes;
//   - a rising fact (P, F, G): the higher value wins (a lower one is kept out: a game never takes progress back);
//   - a scene condition (C), both ways: the last writer in server order wins, except that the leader (the server's owner)
//     keeps a change of his against another player's opposite change for LeaderSeconds.
// What a game does with the answer (when it applies a fall, a success fact, a fact of a cutscene it follows) is the mod's
// part (mod/storyfacts.h).
#include "../common/hash.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace world::storyfacts {
enum Kind:uint8_t {Bool=0,Int=1};
enum Cls:uint8_t {C=0,P=1,F=2,G=3};
struct Row {int64_t id;Kind kind;Cls cls;bool rising;const char* name;};
constexpr int64_t ValueMax=100000000;     // an integer fact's largest value said (a finished story's progression integer is 1459095)
constexpr int64_t LeaderSeconds=3;        // C: the leader's change stands against another player's opposite one this long
constexpr int64_t KeepSeconds=90*24*3600; // a fact the server holds is kept this long after it was last said
constexpr int64_t SayWindowSeconds=10;constexpr size_t SayBurst=400;   // a player says at most this many facts in the window
inline const std::vector<Row>& rows(){
    static const std::vector<Row> all={
#define ST_FACT(id,kind,cls,rising,name) {id,Kind(kind),Cls(cls),(rising)!=0,name},
#include "storyfacts_list.inc"
#undef ST_FACT
    };
    return all;
}
inline const Row* find(int64_t id){
    static const std::map<int64_t,const Row*> index=[]{std::map<int64_t,const Row*> m;for(auto& r:rows())m.emplace(r.id,&r);return m;}();
    auto f=index.find(id);return f==index.end()?nullptr:f->second;
}
// The wire key of a fact's 16 GUID bytes (as the game holds them): the 52-bit FNV-1a, never 0.
inline int64_t keyOfGuid(const uint8_t* guid16){
    const int64_t k=int64_t(common::fnv1a64Bytes(guid16,16)&((uint64_t(1)<<52)-1));return k?k:1;
}
inline bool valueOk(const Row& r,int64_t value){return r.kind==Bool?(value==0||value==1):(value>=0&&value<=ValueMax);}
// What the server holds of one fact (have false: nothing yet).
struct Held {bool have=false;int64_t value=0;bool leader=false;int64_t at=0;};
struct Verdict {
    bool take=false;          // the server's value becomes `value`
    bool bad=false;           // refused: not a story fact, or a value out of range
    const char* why="";       // for the log and the answer
};
// `leader`: the sender is the leader; `now`: the server's seconds.
inline Verdict merge(const Row* row,const Held& held,int64_t value,bool leader,int64_t now){
    Verdict v;
#ifndef MUTANT_FACTS_LIST
    if(!row){v.bad=true;v.why="not a story fact the server keeps";return v;}
#else
    if(!row){static const Row any{0,Int,C,false,"any"};row=&any;}
#endif
#ifndef MUTANT_FACTS_RANGE
    if(!valueOk(*row,value)){v.bad=true;v.why="a value out of range";return v;}
#endif
    if(!held.have){v.take=true;v.why="first";return v;}
    if(held.value==value){v.why="same";return v;}
#ifndef MUTANT_FACTS_RISING
    if(row->rising){
        if(value<held.value){v.why="rising only: the server keeps the higher value";return v;}
        v.take=true;v.why="rises";return v;}
#endif
#ifndef MUTANT_FACTS_LEADER
    if(!leader&&held.leader&&now-held.at<LeaderSeconds){v.why="the leader's change stands";return v;}
#endif
    v.take=true;v.why="last writer";return v;
}
}
