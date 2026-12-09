// The puppet glue (enemypuppet_glue.h) over fake calls: members handed to the fleet, a factory the build refuses, and a member no longer listed.
#include "enemypuppet_glue.h"
#include <cstdio>
#include <map>
#include "../common/test_support.h"
using namespace mod::enemypuppet;
namespace {
struct Copy {View v;int posts=0,unposts=0;};
std::map<uint64_t,Copy> copies;
Ops opsOf(uint64_t actor){
    Ops o;Copy* c=&copies[actor];
    o.view=[c]{return c->v;};
    o.postOccupied=[c](bool on){if(on){++c->posts;c->v.occupied=true;}else{++c->unposts;c->v.occupied=false;}return true;};
    o.postRequired=[](bool){return true;};
    o.place=[c](const Vec3& at,float,bool){c->v.pos=at;return true;};
    o.setHidden=[](bool){return true;};o.setAsleep=[](bool){return true;};o.writeWeapon=[](uint8_t){return true;};o.farPlace=[](const Vec3&,float){return true;};
    return o;
}
GlueMember member(uint64_t key,double dist=20){GlueMember m;m.key=key;m.actor=0x1000+key;m.entity=0x2000+key;m.heard=true;m.at={100,200,10};m.distM=dist;return m;}
}
int main(){
    for(uint64_t k=1;k<=3;++k){copies[0x1000+k].v.realized=true;copies[0x1000+k].v.pos={100,200,10};}
    std::vector<std::string> log;
    Glue g([](uint64_t,uint64_t actor,uint64_t)->Ops{return opsOf(actor);},GlueSettings{},[&](const std::string& s){log.push_back(s);});
    std::vector<GlueMember> ms={member(1),member(2),member(3)};ms[2].mine=true;
    g.tick(ms,0,false,false);
    CHECK(g.frozen()==2&&copies[0x1001].posts==1&&copies[0x1002].posts==1&&copies[0x1003].posts==0);   // the member this game holds is never frozen
    ms.erase(ms.begin());g.tick(ms,100,false,false);
    CHECK(g.frozen()==1&&copies[0x1001].unposts==1);                                                    // no longer listed: given back through its own calls
    g.tick(ms,200,true,false);CHECK(g.frozen()==1&&copies[0x1002].unposts==0);                           // a cutscene holds it
    g.tick(ms,250,false,false);g.tick(ms,2300,false,false);g.releaseAll(2400,"test");CHECK(g.frozen()==0&&copies[0x1002].unposts==1);
    Glue bad([](uint64_t,uint64_t,uint64_t)->Ops{throw std::runtime_error("the build differs");},GlueSettings{},[&](const std::string& s){log.push_back(s);});
    bad.tick({member(1)},0,false,false);
    CHECK(bad.broken()&&bad.frozen()==0&&bad.text().find("differ")!=std::string::npos);                  // refused by the build: nothing posted
    if(!failures)std::puts("enemy puppet glue tests passed");
    return failures?1:0;}
