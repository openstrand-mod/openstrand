#include "jobaction.h"
#include <cmath>
namespace mod::jobaction {
namespace {
const std::string Cargo="puppet.cargo";
long cm(double metres){return long(std::lround(metres*100));}
}
jobs::Tier tierOf(jobs::ActionKind k){
    using K=jobs::ActionKind;using T=jobs::Tier;
    switch(k){
    case K::Rain:return T::Weather;
    case K::Alarm:case K::MulesTo:return T::Enemies;
    case K::BossTrap:case K::Arena:case K::Catcher:return T::Boss;
    default:return T::Message;}
}
std::optional<Line> line(const jobs::Action& a,unsigned step){
    using K=jobs::ActionKind;
    switch(a.kind){
    case K::Rain:if(a.seconds<jobs::RainMin||a.seconds>jobs::RainMax)return std::nullopt;return Line{Cargo,"rain "+std::to_string(a.seconds)};
    case K::Alarm:return Line{Cargo,"mule 9"};                                   // every calm camp (the lab's `mule 9`)
    case K::MulesTo:if(a.east<1||a.east>jobs::MulesEastMax)return std::nullopt;return Line{Cargo,"mulegoto "+std::to_string(a.east*100)};
    case K::Catcher:return Line{Cargo,"catcher 0"};
    case K::Arena:
        if(a.replay<jobs::ReplayFirst||a.replay>jobs::ReplayLast)return std::nullopt;
        return step?Line{Cargo,"replaycode "+std::to_string(a.replay)}:Line{Cargo,"privateroom 1"};
    case K::BossTrap:{   // the open-world spawner's line, for when its handler exists: kind and place in centimetres
        unsigned kind=0;const char* const bosses[]={"catcher","whale","titan","higgs","cliff"};
        for(unsigned i=0;i<5;++i)if(a.boss==bosses[i])kind=i+1;
        if(!kind)return std::nullopt;
        return Line{Cargo,"spawnboss "+std::to_string(kind)+" "+std::to_string(cm(a.at.x))+" "+std::to_string(cm(a.at.y))+" "+std::to_string(cm(a.at.z))};}
#ifdef MUTANT_JOB_RAW_COMMAND
    case K::Message:return Line{Cargo,a.text};   // the mutant: a job's text reaches the command path as it is
#endif
    default:return std::nullopt;}
}
std::string Gate::allowed(const jobs::Job& j,const Facts& f){
#ifndef MUTANT_JOB_TIER_IGNORED
    if(jobs::tier(j)>f.limit)return std::string("its actions need the ")+jobs::tierName(jobs::tier(j))+" tier and this server allows "+jobs::tierName(f.limit);
#endif
    if(jobs::writesSave(j)&&!f.saves)return "it has an action that writes the save, and this server keeps those off";
    return {};
}
std::string Gate::check(const jobs::Dispatch& d,const Facts& f,uint64_t now){
    using K=jobs::ActionKind;const K k=d.action.kind;
#ifndef MUTANT_JOB_TIER_IGNORED
    if(tierOf(k)>f.limit)return std::string("above this server's tier (")+jobs::tierName(f.limit)+")";
#endif
    if(k==K::Catcher&&!f.saves)return "it writes the save (job_saves is off)";
    if(k==K::BossTrap&&!f.spawner)return "needs the open-world spawner (not in this build)";
    if(k==K::Arena&&!f.fallback)return "the private-room fallback is off (job_arena_fallback)";
    if(!line(d.action,d.step))return "out of bounds";
    if(!f.cargoCommands)return "off here (the cargo commands need puppet_probe)";
    if(k==K::MulesTo&&!f.enemyPositions)return "off here (MULE moves need share_enemy_positions)";
    const bool second=k==K::Arena&&d.step==1;   // the replay code: in the private room, not in the world
    if(!second){
        if(!f.inWorld)return "the porter is not in the world";
        if(f.inEvent)return "a game event runs";
        if(f.down)return "the porter is down";
        if(k==K::Arena&&arenas_.count(d.trigger))return "this trap's arena already ran";
        auto it=last_.find(k);
        if(it!=last_.end()&&now<it->second+KindEveryMs)return "one of its kind every 5 s";
        last_[k]=now;if(k==K::Arena)arenas_.insert(d.trigger);}
    return {};
}
}
