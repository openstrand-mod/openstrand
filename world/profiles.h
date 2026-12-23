#pragma once
// Porter profiles (../docs/reference/server-api.md, "Porter profiles"): what a game says of its player once a session (setPlayerProfile): his
// grades, likes, distance, medals. Kept as the game's own short names and whole numbers, and handed to another player's game that asks for him
// (getPlayerProfile), as the official service does. Nothing else a game writes there is kept.
#include "../common/json.h"
#include <cstdint>
#include <string>
namespace world::profiles {
using json::Value;
// OTGCPlayerProfileBasic: title, delivery grade, the five evaluations, likes from players and from the people of the game, distance, weight and
// pieces carried, legend counts, open songs, last sign-in, medals large and small, banner.
constexpr const char* Basic[]={"nm","dr","esp","esf","edl","esv","ebr","rlo","rln","md","dw","db","lc","slc","sslc","mot","ll","rmdl","pmdl","gmdl","smdl","bmdl","rmd","pmd","gmd","smd","bmd","bid"};
constexpr const char* Detail[]={"esp","esf","edl","esv","ebr","mot","rlo","rln"};   // OTGCPlayerProfileDetail
constexpr size_t MostAsked=64;                       // the game asks for 20 at once
constexpr int64_t WantsBasic=1,WantsDetail=2;        // "f": what is asked for
// The numbers of a profile (the "b" of setPlayerProfile, or what a world file kept); an object without one of them is no profile.
inline Value read(const Value& b){
    Value out=Value::object();size_t n=0;
    for(const char* k:Basic)if(b.has(k)&&b.get(k).isInt()
#ifndef MUTANT_PROFILE_NEGATIVE
        &&b.get(k).integer()>=0
#endif
        ){out.set(k,b.get(k).integer());++n;}
    return n?out:Value();}
// One player's in an answer.
inline Value row(const std::string& id,const Value& kept,int64_t wants){
    Value v=Value::object();v.set("id",id);
    if(!(wants&WantsDetail)||(wants&WantsBasic))v.set("b",kept);
    if(wants&WantsDetail){Value d=Value::object();for(const char* k:Detail)if(kept.has(k))d.set(k,kept.get(k).integer());v.set("d",d);}
    return v;}
}
