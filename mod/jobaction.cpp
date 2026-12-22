#include "jobaction.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace mod::jobaction {
namespace {
const std::string Cargo="puppet.cargo";
std::string decimal(double v){char b[32];std::snprintf(b,sizeof b,"%.2f",v);std::string s=b;while(s.back()=='0')s.pop_back();if(s.back()=='.')s.pop_back();return s=="-0"?"0":s;}
}
std::string gamePlace(const jobs::Point& p){return decimal(p.x)+" "+decimal(p.z)+" "+decimal(p.y);}
Line trapLife(uint32_t trap,unsigned member,unsigned percent){return Line{Cargo,"traplife "+std::to_string(trap&0xffffff)+" "+std::to_string(member)+" "+std::to_string(percent>100?100:percent)};}
std::optional<Line> cleanup(jobs::ActionKind k,uint32_t trap){
    if(k==jobs::ActionKind::BossTrap)return Line{Cargo,"catcherat_end 101"};
    if(k==jobs::ActionKind::MuleTrap)return Line{Cargo,"mulerelease 0"+(trap?" "+std::to_string(trap):std::string())};
#ifndef MUTANT_JOB_SPAWN_KEPT
    if(k==jobs::ActionKind::Spawn&&trap)return Line{Cargo,"despawn tag "+std::to_string(trap&0xffffff)};
#endif
    return std::nullopt;}
jobs::Tier tierOf(jobs::ActionKind k){
    using K=jobs::ActionKind;using T=jobs::Tier;
    switch(k){
    case K::Rain:return T::Weather;
    case K::Alarm:case K::MulesTo:case K::MuleTrap:return T::Enemies;
    case K::BossTrap:case K::Arena:case K::Catcher:return T::Boss;
    case K::Spawn:return T::Enemies;
    default:return T::Message;}
}
jobs::Tier tierOf(const jobs::Action& a){
#ifndef MUTANT_JOB_SPAWN_TIER
    if(a.kind==jobs::ActionKind::Spawn&&jobs::spawnBoss(a))return jobs::Tier::Boss;
#endif
    return tierOf(a.kind);}
namespace {
std::string routeWords(const jobs::Action& a,const std::vector<jobs::Path>* paths){
    if(!paths||a.options.get("move.mode")!="route")return {};
    for(const auto& p:*paths){if(p.id!=a.options.get("move.route")||p.decoded.empty())continue;
        std::string s=std::string(" route.mode=")+(p.mode==jobs::PathMode::Loop?"loop":p.mode==jobs::PathMode::Pingpong?"pingpong":"once")+" route.points=";
        for(size_t i=0;i<p.decoded.size()&&i<512;++i){const auto& q=p.decoded[i];s+=(i?"/":"")+decimal(q.x)+","+decimal(q.z)+","+decimal(q.y);}
#ifdef MUTANT_JOB_ROUTE_DROPPED
        return {};
#endif
        return s;}
    return {};
}
}
std::optional<Line> line(const jobs::Action& a,unsigned step,uint32_t trap,const std::vector<jobs::Path>* paths){
    using K=jobs::ActionKind;
    switch(a.kind){
    case K::Rain:if(a.seconds<jobs::RainMin||a.seconds>jobs::RainMax)return std::nullopt;return Line{Cargo,"rain "+std::to_string(a.seconds)};
    case K::Alarm:return Line{Cargo,"mule 9"};                                   // every calm camp (the lab's `mule 9`)
    case K::MulesTo:if(a.east<1||a.east>jobs::MulesEastMax)return std::nullopt;return Line{Cargo,"mulegoto "+std::to_string(a.east*100)};
    case K::Catcher:return Line{Cargo,"catcher 0"};
    case K::Arena:
        if(a.replay<jobs::ReplayFirst||a.replay>jobs::ReplayLast)return std::nullopt;
        return step?Line{Cargo,"replaycode "+std::to_string(a.replay)}:Line{Cargo,"privateroom 1"};
    case K::BossTrap:{   // a catcher at the place (spawners.h catcherat X Y Z TYPE); no spawner for the other bosses
        auto type=jobs::catcherType(a.boss);if(!type)return std::nullopt;
        return Line{Cargo,"catcherat "+gamePlace(a.at)+" "+std::to_string(*type)};}
    case K::Spawn:{const auto* k=spawnkinds::find(a.spawn);
        if(!k||!trap||a.count<1||a.count>spawnkinds::CountMax||a.spread>spawnkinds::SpreadMax||!spawnkinds::allows(*k,a.behaviour))return std::nullopt;
        return Line{Cargo,"spawn "+a.spawn+" "+std::to_string(a.count)+" "+gamePlace(a.at)+" "+spawnkinds::behaviourName(a.behaviour)+" spread "+std::to_string(a.spread)
            +" tag "+std::to_string(trap&0xffffff)+trapopts::words(a.options)+routeWords(a,paths)};}   // its options as key=value (the registry refuses one not built)
    case K::MuleTrap:if(a.count<1||a.count>jobs::MuleTrapMax)return std::nullopt;
        return Line{Cargo,"mulereinforce "+std::to_string(a.count)+" "+gamePlace(a.at)+(trap?" "+std::to_string(trap&0xffffff):std::string())};
#ifdef MUTANT_JOB_RAW_COMMAND
    case K::Message:return Line{Cargo,a.text};   // the mutant: a job's text reaches the command path as it is
#endif
    default:return std::nullopt;}
}
std::optional<Line> shown(const jobs::Action& given,uint32_t tag,const Facts& f,std::string* why){
    auto no=[&](const std::string& s){if(why)*why=s;return std::optional<Line>();};
    const auto* k=given.kind==jobs::ActionKind::Spawn?spawnkinds::find(given.spawn):nullptr;
    if(!k)return no("no such kind");
    if(jobs::spawnBoss(given))return no("a boss comes only when the job is played");
    if(!spawnkinds::ready(*k))return no(given.spawn+" is not available in this build");
    if(tierOf(given)>f.limit)return no(std::string("this server's jobs have no enemies (")+jobs::tierName(f.limit)+")");
    if(!f.spawner||!f.cargoCommands)return no("enemies are off here");
    auto a=given;auto& l=a.options.set;
    l.erase(std::remove_if(l.begin(),l.end(),[](auto& o){static const std::set<std::string> later{"wait","games","player","owner","sync","range","target","aware","preload"};
        return later.count(o.first)||o.first.rfind("until.",0)==0||o.first.rfind("respawn.",0)==0||o.first.rfind("wave.",0)==0||o.first.rfind("move.",0)==0;}),l.end());
    auto calm=a.options;if(trapopts::put(calm,"aware","calm").empty()&&trapopts::check(calm,a.spawn,a.behaviour).empty()&&trapopts::unbuilt(calm,a.spawn,a.behaviour).empty())a.options=calm;
    auto r=line(a,0,tag);return r?r:no("out of bounds");}
bool sleeps(const jobs::Action& a){
    if(jobs::spawnBoss(a))return false;
    trapopts::Options calm;return trapopts::put(calm,"aware","calm").empty()&&trapopts::check(calm,a.spawn,a.behaviour).empty()&&trapopts::unbuilt(calm,a.spawn,a.behaviour).empty();}
std::set<std::string> standing(const jobs::Job& j,const jobs::Point& eye,const std::set<std::string>& now){
    std::vector<std::pair<double,const jobs::Object*>> l;
    for(auto& o:j.objects)if(!o.fixed()&&sleeps(o.spawn)){const bool here=now.count(o.id)>0;const double d=std::hypot(o.spawn.at.x-eye.x,o.spawn.at.z-eye.z);if(d<=(here?StandLeave:StandMetres))l.push_back({here?d-(StandLeave-StandMetres):d,&o});}
    std::stable_sort(l.begin(),l.end(),[](auto& a,auto& b){return a.first<b.first;});
    std::set<std::string> v;unsigned n=0;for(auto& x:l){const unsigned k=std::max(1u,x.second->spawn.count);if(n+k>StandMost&&n)continue;n+=k;v.insert(x.second->id);if(n>=StandMost)break;}
    return v;}
std::optional<Line> storyLine(const jobs::StoryEntry& e,unsigned step){
    if(!e.verified)return std::nullopt;
    if(e.kind==jobs::StoryKind::BossReplay){
        if(e.replay<jobs::ReplayFirst||e.replay>jobs::ReplayLast)return std::nullopt;
        return step?Line{Cargo,"replaycode "+std::to_string(e.replay)}:Line{Cargo,"privateroom 1"};}
    if(e.kind==jobs::StoryKind::StandardOrder&&!step){if(!e.order||e.order>jobs::OrderIdMax)return std::nullopt;return Line{Cargo,"order "+std::to_string(e.order)};}
    return std::nullopt;
}
std::string Gate::story(const jobs::Dispatch& d,const jobs::StoryEntry& e,const Facts& f){
#ifndef MUTANT_JOB_TIER_IGNORED
    if(e.tier()>f.limit)return std::string("above this server's tier (")+jobs::tierName(f.limit)+")";
#endif
    if(!storyLine(e,d.step))return "this story entry has no start here";
    if(!f.cargoCommands)return "off here (the story starts need puppet_probe's command file)";
    if(!d.step){
        if(!f.inWorld)return "the porter is not in the world";
        if(f.inEvent)return "a game event runs";
        if(f.down)return "the porter is down";}
    return {};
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
    if(tierOf(d.action)>f.limit)return std::string("above this server's tier (")+jobs::tierName(f.limit)+")";
#endif
    const auto* spawn=k==K::Spawn?spawnkinds::find(d.action.spawn):nullptr;
    if(k==K::Spawn){
        if(!spawn)return "no such spawn kind";
        if(!spawnkinds::ready(*spawn))return d.action.spawn+" is not available in this build: "+spawnkinds::refusal(*spawn);
#ifndef MUTANT_JOB_ARENA_UNGATED
        if(spawn->family==spawnkinds::Family::Boss&&!f.arenaBosses)return "boss arenas are off here (job_arena_bosses)";
#endif
        if(!f.spawner)return "needs the open-world spawner (not in this build)";}
    if(k==K::Catcher&&!f.saves)return "it writes the save (job_saves is off)";
    if(k==K::BossTrap&&!jobs::trapRuns(d.action.boss))return "needs the open-world spawner (none yet for "+d.action.boss+")";
    const bool arena=k==K::BossTrap&&!jobs::catcherType(d.action.boss)&&jobs::arenaType(d.action.boss);   // a titan or whale trap
#ifndef MUTANT_JOB_ARENA_UNGATED
    if(arena&&!f.arenaBosses)return "titan and whale traps are off here (job_arena_bosses)";
#endif
    if((k==K::BossTrap||k==K::MuleTrap)&&!f.spawner)return "needs the open-world spawner (not in this build)";
    if(k==K::Arena&&!f.fallback)return "the private-room fallback is off (job_arena_fallback)";
    if(!arena&&!line(d.action,d.step,k==K::Spawn?1:0))return "out of bounds";
    if(!f.cargoCommands)return "off here (the cargo commands need puppet_probe)";
    const bool second=k==K::Arena&&d.step==1;   // the replay code: in the private room, not in the world
    if(!second){
        if(!f.inWorld)return "the porter is not in the world";
        if(f.inEvent)return "a game event runs";
        if(f.down)return "the porter is down";
        if(k==K::Arena&&arenas_.count(d.trigger))return "this trap's arena already ran";
        if(arena||spawn){   // a titan and a whale may come at once (one driver each); one of each boss every 5 s
            const std::string what=spawn?"spawn "+d.action.spawn:d.action.boss;
            // A spawn is one group: a trigger may make several of one kind (soldiers from both sides), so only the same group
            // again within 5 s is refused (a convoy member's copy of a trigger that fired here as well).
#ifndef MUTANT_JOB_SPAWN_KIND_RATE
            const std::string once=spawn?what+" "+std::to_string(d.trigger)+" "+gamePlace(d.action.at):what;
#else
            const std::string once=what;
#endif
            auto at=lastArena_.find(once);
            if(at!=lastArena_.end()&&now<at->second+KindEveryMs)return "one "+what+" every 5 s";
            lastArena_[once]=now;}
        else{
        auto it=last_.find(k);
        if(it!=last_.end()&&now<it->second+KindEveryMs)return "one of its kind every 5 s";
        last_[k]=now;if(k==K::Arena)arenas_.insert(d.trigger);}}
    return {};
}
}
