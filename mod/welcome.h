#pragma once
// The first visits to a server: what there is to do there, on a small card, each ticked off once he has done it: look who is here, say something, play a
// job, build one. It stands for a minute or so after he arrives, longer while he tries things, and after a few visits never again. Pure: the caller says
// what happened, draws the rows and keeps the text of `kept`.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
namespace mod::welcome {
enum Step : unsigned { Find, Say, Play, Build, Steps };
constexpr unsigned All=(1u<<Steps)-1,VisitsMost=3;constexpr uint64_t SettleMs=12000,ShowMs=75000,MoreMs=40000,DoneMs=8000;   // SettleMs: after he is in the world
struct Row { std::string key,text;bool done=false; };
class Guide {
public:
    // kept: what `kept` gave the last time; can: the steps this server and these settings have (a bit each): the others are not shown.
    explicit Guide(const std::string& kept={},unsigned can=All):can_(can&All){
        char* end=nullptr;did_=unsigned(std::strtoul(kept.c_str(),&end,10))&All;if(end&&*end)visits_=unsigned(std::strtoul(end,nullptr,10));
#ifndef MUTANT_WELCOME_ALWAYS
        over_=done()||visits_>=VisitsMost;
#endif
        if(!can_)over_=true;}
    std::string kept() const {return std::to_string(did_)+" "+std::to_string(visits_)+"\n";}
    void inWorld(uint64_t now){if(over_||begun_)return;if(!worldAt_)worldAt_=now;if(now<worldAt_+SettleMs)return;begun_=true;until_=now+ShowMs;++visits_;changed_=true;}
    void saw(Step s,uint64_t now){
        if(did_>>s&1)return;
        did_|=1u<<s;changed_=true;if(begun_&&now<until_)until_=std::max(until_,now+MoreMs);
        if(done())until_=now+DoneMs;}
    bool over() const {return over_;}
    bool changed(){return std::exchange(changed_,false);}
    bool shown(uint64_t now) const {return begun_&&!over_&&now<until_;}
    std::string title() const {return done()?"You know your way around":"Welcome";}
    std::vector<Row> rows(const std::string& findKey,const std::string& sayKey,const std::string& buildKey) const {
        std::vector<Row> v;auto add=[&](Step s,const std::string& k,const char* t){if(can_>>s&1)v.push_back({k,t,bool(did_>>s&1)});};
        add(Find,findKey,"See who is here and what there is to play");add(Say,sayKey,"Hold it and say something: everyone reads it in their own language");
        add(Play,findKey,"Play a job from the list");add(Build,buildKey,"Build a job of your own, from the air");return v;}
private:
    bool done() const {return (did_&can_)==can_;}
    unsigned did_=0,visits_=0,can_=All;bool over_=false,begun_=false,changed_=false;uint64_t worldAt_=0,until_=0;
};
}
