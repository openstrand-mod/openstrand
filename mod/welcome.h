#pragma once
// The first visits: what there is to do, on a small card, each ticked off once he has done it. On a server that is open to everyone: look who is here, say
// something, play a job, build one. In a group that plays the story: the co-op keys, who carries what, say something, point somewhere out. It stands for a
// minute or so after he arrives, longer while he tries things, and after a few visits never again. Pure: the caller says what happened, draws the rows and
// keeps the text of `kept`.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
namespace mod::welcome {
enum Step : unsigned { Find, Say, Play, Build, Steps,Keys=0,Group=2,Ping=3 };   // the second four: in a group (Say is the same)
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
    void lead(Step s){lead_=s;}   // the row that stands first: what he came for
    bool over() const {return over_;}
    bool changed(){return std::exchange(changed_,false);}
    bool shown(uint64_t now) const {return begun_&&!over_&&now<until_;}
    std::string title() const {return done()?"You know your way around":"Welcome";}
    // keys: of the four steps, in their order.
    std::vector<Row> rows(const std::vector<std::string>& keys,bool group=false,bool menu=false) const {   // menu: the group's key opens its menu (groupmenu.h)
        static const char* const Open[Steps]={"See who is here and what there is to play","Hold it and say something: everyone reads it in their own language","Play a job from the list","Build a job of your own, from the air"};
        static const char* const Story[Steps]={"Hold it to see every co-op key","Hold it and say something: everyone reads it in their own language","Hold it to see the order you share and who carries what","Show the others where you stand; hold it to point at a place"};
        std::vector<Row> v;auto add=[&](unsigned i){if(i<keys.size()&&can_>>i&1)v.push_back({keys[i],group&&menu&&i==Group?"Press it for your group's menu: everyone's cargo, what happened, the settings":(group?Story:Open)[i],bool(did_>>i&1)});};add(lead_);for(unsigned i=0;i<Steps;++i)if(i!=lead_)add(i);
        return v;}
private:
    bool done() const {return (did_&can_)==can_;}
    unsigned did_=0,visits_=0,can_=All,lead_=0;bool over_=false,begun_=false,changed_=false;uint64_t worldAt_=0,until_=0;
};
}
