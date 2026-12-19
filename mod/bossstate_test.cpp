#include "census.h"
// Fake memory has no UI/replay state: read actors in open world, independently of fight records.
#include "bossstate.h"
#include "xboxpins_test.h"
#include "../world/json.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::bossstate;
struct World {
    static constexpr uint64_t B=0x140000000,M=0x100000,C=0x110000,Units=0x120000,U=0x130000,Pool=0x140000,R=0x150000;
    static constexpr uint64_t A=0x160000,Dead=0x170000,E=0x180000,Comps=0x190000,D=0x1a0000,S=0x1b0000,S2=0x1c0000;
    static constexpr uint64_t Records=0x1d0000,Territory=0x1e0000,P=0x200000,Status=0x210000;
    static constexpr uint32_t Id=7u<<13;
    std::map<uint64_t,unsigned char> bytes;
    unsigned writes=0;std::function<void(uint64_t)> hook;
    template<class T> void put(uint64_t at,T v){auto p=reinterpret_cast<const unsigned char*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[at+i]=p[i];}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    bool read(uint64_t at,void* p,size_t n){if(hook)hook(at);for(size_t i=0;i<n;++i){auto b=bytes.find(at+i);if(b==bytes.end())return false;static_cast<unsigned char*>(p)[i]=b->second;}return true;}
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},B);s.sections.push_back({B,0x3b00000,true});return s;}   // the pinned code (codepins.h checks it lies in an executable section)
    World(unsigned kind=3){
        put(B+0x7bbb8c0,M);put(M+0x440,int32_t(1));put(M+0x448,Units);put(Units,U);
        zero(U,0x88);put(U,B+mod::game::DSCatcherGameActorUnit::Vtable);put(U+0x40,uint32_t(2));put(U+0x48,Pool);put(U+0x80,R);put(R+0x58,uint8_t(kind));put(Pool,A);put(Pool+8,Dead);
        zero(A,0x190);put(A,B+mod::game::DSCatcherGameActor::Vtable);put(A+8,Id);put(A+0x20,uint8_t(1));put(A+0x24,uint32_t(2));put(A+0x68,E+0x20);
        put(A+0x28,12.25);put(A+0x30,-45.5);put(A+0x38,77.75);put(Dead+0x20,uint8_t(0));
        put(E+0x90,int32_t(1));put(E+0x98,Comps);put(Comps,D);zero(D,0x8e8);put(D,B+(kind==3?mod::game::DSCatcherTitanDamageComponent::Vtable:mod::game::DSCatcherBaseComponent::Vtable));put(D+0x48,E);put(D+0x58,Id);
        zero(S,0x140);zero(S2,0x140);put(D+0x880,S);put(S+0x50,800.f);put(S+0x54,1000.f);put(S2+0x50,800.f);put(S2+0x54,1000.f);
        put(S+0x134,uint32_t(0x01000001));for(unsigned i=0;i<18;++i){put(S+0x5c+12*i,20.f);put(S+0x60+12*i,40.f);}
        put(D+0x13c,800.f);put(D+0x138,1000.f);put(D+0x160,uint32_t(0x444e7510));put(D+0x168,uint64_t(0x222000));put(D+0x170,2.5f);
        put(B+0x7bee060,C);put(C+0x88,int32_t(1));put(C+0x90,Records);zero(Records,0x110);put(Records,E+0x20);put(Records+0x20,Id);put(Records+0x28,uint8_t(kind));put(Records+0x30,Territory);put(Records+0xf4,80.f);
        put(P+0xc0,uint64_t(0));put(P+0x314,uint32_t(123));put(P+0x54e0,Status);put(Status+0xc0,900.f);put(Status+0xc4,1000.f);
        const std::pair<uint64_t,std::vector<unsigned char>> pins[]={
            {0x2a0db30,{0x40,0x53,0x56,0x57,0x41,0x54,0x48,0x81,0xec,0x48,0x01,0x00,0x00,0x48,0x8b,0x05}},
            {0x2a5ec50,{0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x08,0x06,0x00,0x00,0xc4,0xc1,0x78,0x29}},
            {0x2a68da0,{0x40,0x55,0x53,0x41,0x55,0x41,0x56,0x48,0x8d,0xac,0x24,0x58,0xff,0xff,0xff,0x48}}};
        for(auto& p:pins)for(size_t i=0;i<p.second.size();++i)put(B+p.first+i,p.second[i]);
    }
    Gate gate(){return {true,true,true,true,false,false};}
    Owned owned(){return {Id,Territory,P,C,true};}
    Hurt writer(){return [this](const Actor& a,float percent){++writes;put(a.lifeAddress,a.life->full*percent/100.f);};}
    Hit hit(unsigned n=10){auto s=sampler();return mod::bossstate::hit(s,P,gate(),owned(),n,writer());}
};
void commands(){
    REQUIRE(parse("bossstate stamp\n","stamp")&&!parse("bossstate bad\n","stamp"));
    REQUIRE(!parse("bossstate stamp\n","")&&!parse("bossstate 1 stamp","stamp"));
    REQUIRE(parse("bosshit 10 stamp","stamp")->damage==10);
    for(auto t:{"bosshit 0 stamp","bosshit 101 stamp","bosshit 10 20 stamp","bosshit -1 stamp","bosshit 1.5 stamp","bosshit nan stamp","bosshit 9999999999999999999999 stamp"})REQUIRE(!parse(t,"stamp"));
    REQUIRE(!parse("bosshit 10 old","stamp"));
    World w;auto g=w.gate();REQUIRE(refusal(g,false).empty()&&refusal(g,true).empty());
    g.lab=false;REQUIRE(!refusal(g,false).empty()&&!refusal(g,true).empty());g=w.gate();g.thread=false;REQUIRE(!refusal(g,false).empty()&&!refusal(g,true).empty());
    g=w.gate();g.loaded=false;REQUIRE(!refusal(g,false).empty()&&!refusal(g,true).empty());
    for(unsigned i=0;i<3;++i){g=w.gate();if(!i)g.inWorld=false;if(i==1)g.event=true;if(i==2)g.riding=true;REQUIRE(!refusal(g,true).empty());REQUIRE(refusal(g,false).empty());}
}
void reader(){
    for(unsigned k:{0u,1u,2u,3u,4u}){
        World w(k);auto s=w.sampler();auto snap=read(s,World::P);
        REQUIRE(snap.actorsKnown&&snap.recordsKnown&&snap.actors.size()==1);auto& a=snap.actors[0];
        REQUIRE(a.id==World::Id&&a.address==World::A&&a.kind==k&&a.entity==World::E&&a.lod==2);
        REQUIRE(a.position&&(*a.position)[0]==12.25&&(*a.position)[1]==-45.5&&(*a.position)[2]==77.75);
        REQUIRE(a.life&&a.life->current==800&&a.life->full==1000);
        REQUIRE(snap.porter.destructibility==0&&snap.porter.blood&&snap.porter.blood->current==900);
        if(k==3){REQUIRE(a.parts.size()==18&&a.parts[17]->full==40&&a.phaseFlags==0x01000001);}else REQUIRE(a.actions.size()==2&&a.actions[0].id==0x444e7510&&a.actions[0].timer==2.5f);
        auto j=json::parse(mod::bossstate::json(snap));REQUIRE(j.get("actors").items().size()==1&&j.get("porter").get("destructibility_state").string()=="absent");
        REQUIRE(j.get("actors").items()[0].get("ai").get("targets_porter").isNull());REQUIRE(j.get("actors").items()[0].get("accepts_combat_damage").isNull());
        REQUIRE(w.writes==0);
        w.put(World::C+0x88,int32_t(0));snap=read(s,World::P);REQUIRE(snap.actors.size()==1&&snap.records.empty()); // no replay/fight record dependency
        w.put(World::A+0x24,uint32_t(0));w.put(World::A+0x68,uint64_t(0));snap=read(s,World::P);REQUIRE(snap.actors.size()==1&&snap.actors[0].lod==0&&!snap.actors[0].life);
    }
    {   // A titan's controller (multiboss::titanMind): the place it follows, its flags and the start/end move distances.
        World w;auto s=w.sampler();const uint64_t K=0x220000,Prm=0x230000;
        REQUIRE(read(s,World::P).actors[0].mind&&!read(s,World::P).actors[0].mind->component);
        w.put(World::E+0x90,int32_t(2));w.put(World::Comps+8,K);w.zero(K,0xdc0);w.put(K,World::B+mod::multiboss::TitanComponentClass);w.put(K+0x48,World::E);
        w.put(World::E+0xc8,1.0);w.put(World::E+0xd0,2.0);w.put(World::E+0xd8,3.0);w.put(K+0xe0,40.0);w.put(K+0xe8,2.0);w.put(K+0xf0,3.0);w.put(K+0x22c,39.f);w.put(K+0x214,uint32_t(8));
        w.put(K+0xdb8,Prm);w.zero(Prm,0x50);w.put(Prm+0x40,20.f);w.put(Prm+0x44,8.f);
        auto snap=read(s,World::P);auto& m=snap.actors[0].mind;REQUIRE(m&&m->known&&m->component==K&&m->target[0]==40.0&&m->distance==39.f&&m->endMove==8.f);
        auto j=json::parse(mod::bossstate::json(snap));auto ai=j.get("actors").items()[0].get("ai");
        REQUIRE(ai.get("target").items().size()==3&&ai.get("titan_controller").get("no_move").boolean()&&ai.get("titan_controller").get("start_move_distance").real()==20);
        REQUIRE(ai.get("titan_controller").get("move_flag").isNull()&&snap.actors[0].life);
        REQUIRE(ai.get("titan_controller").get("move_helper").isNull()&&ai.get("titan_controller").get("path").isNull()&&!ai.get("titan_controller").get("own_path").boolean());   // no animation variables here; life as before
        World q(2);auto t=q.sampler();REQUIRE(!read(t,World::P).actors[0].mind);}   // not a titan: none
    // Over the census's one bound (census::MaxUnits; the list's old bound here was 256): not known.
    {World w;w.put(World::M+0x440,int32_t(mod::census::MaxUnits+1));for(unsigned i=1;i<=mod::census::MaxUnits;++i)w.put(World::Units+8*i,uint64_t(0));auto s=w.sampler();REQUIRE(!read(s,World::P).actorsKnown);}
    {World w;w.put(World::M+0x440,int32_t(257));for(unsigned i=1;i<257;++i)w.put(World::Units+8*i,uint64_t(0));auto s=w.sampler();REQUIRE(read(s,World::P).actorsKnown&&read(s,World::P).actors.size()==1);}
    {World w;w.put(World::U+0x40,uint32_t(8193));auto s=w.sampler();REQUIRE(!read(s,World::P).actorsKnown);}
    {World w;w.put(World::A,World::B+mod::game::DSCatcherGameActor::Vtable+8);auto s=w.sampler();REQUIRE(read(s,World::P).actors.empty());}
    for(unsigned k:{2u,3u}){
        {World w(k);w.put(World::D+0x48,World::P);auto s=w.sampler();REQUIRE(!read(s,World::P).actors[0].life);REQUIRE(!w.hit().changed&&w.writes==0);}
        if(k==2){World w(k);w.put(World::D+0x58,uint32_t(99));auto s=w.sampler();REQUIRE(!read(s,World::P).actors[0].life);}
        for(float v:{-1.f,1001.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}){
            World w(k);w.put(k==3?World::S+0x50:World::D+0x13c,v);auto s=w.sampler();REQUIRE(!read(s,World::P).actors[0].life);REQUIRE(!w.hit().changed&&w.writes==0);
        }
    }
    {World w;w.put(World::A+0x28,std::numeric_limits<double>::quiet_NaN());auto s=w.sampler();REQUIRE(!read(s,World::P).actors[0].position);json::parse(mod::bossstate::json(read(s,World::P)));}
    {World w;w.bytes.erase(World::P+0xc0);auto s=w.sampler();auto snap=read(s,World::P);REQUIRE(!snap.porter.destructibility&&snap.porter.blood);}
}
void writes(){
    for(unsigned k:{0u,1u,2u,3u}){World w(k);auto h=w.hit();REQUIRE(h.changed&&w.writes==1);auto s=w.sampler();REQUIRE(read(s,World::P).actors[0].life->current==700);}
    {World w;auto s=w.sampler();auto h=hit(s,World::P,w.gate(),w.owned(),10,{});REQUIRE(!h.changed);}
    for(auto n:{0u,101u}){World w;REQUIRE(!w.hit(n).changed&&w.writes==0);}
    for(unsigned k=0;k<6;++k){World w;auto o=w.owned();if(k==0)o.farFight=false;if(k==1)o.id=NoActor;if(k==2)o.territory=0;if(k==3)o.porter++;if(k==4)o.manager++;if(k==5)o.porter=0;auto s=w.sampler();REQUIRE(!hit(s,World::P,w.gate(),o,10,w.writer()).changed&&w.writes==0);}
    for(unsigned k=0;k<5;++k){World w;if(k==0)w.put(World::Records+0xf0,uint8_t(1));if(k==1)w.put(World::Records+0x20,uint32_t(99));if(k==2)w.put(World::Records,World::P+0x20);if(k==3)w.put(World::Records+0x30,uint64_t(1));if(k==4)w.put(World::Records+0x28,uint8_t(2));REQUIRE(!w.hit().changed&&w.writes==0);}
    for(auto at:{0x2a0db30u,0x2a5ec50u,0x2a68da0u}){World w;w.put(World::B+at,uint8_t(0));REQUIRE(!w.hit().changed&&w.writes==0);}
    {World w;w.put(World::S+0x50,0.5f);REQUIRE(!w.hit(100).changed&&w.writes==0);}
    {World w;REQUIRE(w.hit(100).changed);auto s=w.sampler();auto a=read(s,World::P).actors[0];REQUIRE(a.life->current>0&&std::fabs(a.life->current-0.5f)<0.001f);}
    {World w;auto s=w.sampler();REQUIRE(!hit(s,World::P,w.gate(),w.owned(),10,[](const Actor&,float){}).changed);}
    {World w;unsigned reads=0;w.hook=[&](uint64_t at){if(at==World::A+0x28&&++reads==3)w.put(World::Records+0xf0,uint8_t(1));};REQUIRE(!w.hit().changed&&w.writes==0);}
    {World w;unsigned reads=0;w.hook=[&](uint64_t at){if(at==World::A+0x28&&++reads==3)w.put(World::D+0x880,World::S2);};REQUIRE(!w.hit().changed&&w.writes==0);REQUIRE(reads>=3);}
}
// The Xbox build: the three boss functions' pins hold its own bytes and refuse the pinned ones there.
void xbox(){
    const auto& t=pinTable();
    REQUIRE(t.size()==3&&mod::xboxpins::withXbox(t)==3);
    const std::string why=mod::xboxpins::problems(t);
    if(!why.empty())std::cerr<<why<<"\n";
    REQUIRE(why.empty());
}
int main(){try{commands();reader();writes();xbox();std::cout<<"bossstate: fake actor/record, porter, command and write guards passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
