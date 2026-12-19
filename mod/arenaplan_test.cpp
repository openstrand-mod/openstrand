#include "xboxpins_test.h"
#include "arenaplan.h"
#include "gamelayout.h"
#include <array>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::arenaplan;
struct World {
    static constexpr uint64_t B=0x140000000,S=0x100000,R=0x200000,M=0x300000,C=0x400000,F=0x500000;
    std::map<uint64_t,uint8_t> memory;
    unsigned calls=0;std::string logged;std::function<void(uint64_t)> hook;
    template<class T> void put(uint64_t at,const T& v){auto p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)memory[at+i]=p[i];}
    World(Boss boss=Boss::Titan,uint64_t klass=MainClass){
        put(B+mod::game::DSMissionSystem::Slot,S);put(R,M);put(M,B+klass);put(M+8,std::array<uint8_t,16>{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16});
        put(M+0x38,uint64_t(boss==Boss::Titan?20610:25640));put(M+0x88,uint16_t(400));put(M+(klass==FreeClass?0xb8:0x128),C);
        put(C,B+SceneClass);put(C+0x20,std::array<uint8_t,16>{16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1});
        put(C+0x30,F);put(C+0x38,uint64_t(0));put(F,B+FactClass);put(F+8,std::array<uint8_t,16>{0xaa});
        const std::array<uint8_t,16> pin={0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x0f,0x5e,0xc2};put(B+Lookup,pin);
    }
    bool read(uint64_t a,void* p,size_t n){if(hook)hook(a);for(size_t i=0;i<n;++i){auto it=memory.find(a+i);if(it==memory.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;}
    bool xbox=false;   // the lookup takes the mission system itself there (records minus the table offset)
    bool run(Boss boss=Boss::Titan,Gate gate={true,true,true}){
        static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
        mod::discovery::Sampler s{[this](uint64_t a,void* p,size_t n){return read(a,p,n);},xbox?mod::image::Base(B,&xmap):mod::image::Base(B)};
        LookupFn lookup=[&](uint64_t records,uint64_t id,uint8_t kinds){++calls;REQUIRE(records==(xbox?S:S+mod::game::DSMissionSystem::Records));REQUIRE(id==(boss==Boss::Titan?20610u:25640u));REQUIRE(kinds==0xff);return R;};
        return inspect(s,boss,gate,lookup,[this](const std::string& row){logged+=row;});
    }
};
int main(){try{
    REQUIRE(mod::arenaplan::pinTable().size()==1);REQUIRE(mod::arenaplan::pinTable()[0].builds.size()==1);REQUIRE(mod::xboxpins::problems(mod::arenaplan::pinTable()).empty());
    {auto img=std::make_unique<mod::fakexbox::Image>();img->put(mod::arenaplan::pinTable());REQUIRE(mod::codepins::compare(img->sampler,mod::arenaplan::pinTable()[0]).empty());}
    REQUIRE(parse("arenaplan titan run","run")==Boss::Titan);REQUIRE(parse("arenaplan whale run\n","run")==Boss::Whale);
    for(auto t:{"arenaplan titan old","arenaplan titan run extra","arenaplan catcher run","arenaplan run","arenaload titan run"})REQUIRE(!parse(t,"run"));
    REQUIRE(!parse("arenaplan titan run",""));
    for(auto klass:{MainClass,SubClass,FreeClass})for(auto boss:{Boss::Titan,Boss::Whale}){
        World w(boss,klass);const auto before=w.memory;REQUIRE(w.run(boss));REQUIRE(w.calls==1&&w.memory==before);
        REQUIRE(w.logged.find("resource UUID 0102030405060708090a0b0c0d0e0f10")!=std::string::npos);
        REQUIRE(w.logged.find("scene UUID 100f0e0d0c0b0a090807060504030201")!=std::string::npos);
        REQUIRE(w.logged.find("unloading absent")!=std::string::npos);REQUIRE(w.logged.find(", area 400")!=std::string::npos);REQUIRE(w.logged.find("no load or holds taken")!=std::string::npos);
    }
    {World w;REQUIRE(w.run()&&w.calls==1);}                                  // pinned build: the record table
    {World w;w.xbox=true;w.put(World::B+Lookup,std::array<uint8_t,16>{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x43,0xd9,0xfe,0x01,0x48,0x33,0xc4});REQUIRE(w.run()&&w.calls==1);}
    {World w;w.xbox=true;REQUIRE(!w.run()&&!w.calls);}                          // the Steam bytes on the Xbox build refuse                        // Xbox build: the mission system itself
    for(unsigned i=0;i<3;++i){World w;Gate g{true,true,true};if(i==0)g.lab=false;if(i==1)g.thread=false;if(i==2)g.loaded=false;REQUIRE(!w.run(Boss::Titan,g)&&!w.calls);}
    {World w;w.put(World::B+Lookup,uint8_t(0));REQUIRE(!w.run()&&!w.calls);}
    {World w;w.memory.erase(World::C+0x20+15);REQUIRE(!w.run());REQUIRE(w.logged.find("read-only inventory")==std::string::npos);}
    {World w;w.put(World::M,uint64_t(World::B+0x123456));REQUIRE(!w.run());}
    {World w;w.put(World::M+0x38,uint64_t(25640));REQUIRE(!w.run());}
    {World w;w.put(World::C,uint64_t(World::B+0x123456));REQUIRE(!w.run());}
    {World w;w.put(World::F,uint64_t(World::B+0x123456));REQUIRE(!w.run());}
    {World w;w.put(World::M+0x128,uint64_t(0));REQUIRE(w.run());REQUIRE(w.logged.find("mission scene absent, scene UUID unknown")!=std::string::npos);}
    {World w;unsigned reads=0;w.hook=[&](uint64_t at){if(at==World::B+mod::game::DSMissionSystem::Slot&&++reads>2)w.put(at,uint64_t(World::S+8));};REQUIRE(!w.run());REQUIRE(w.logged.find("roots changed")!=std::string::npos);}
    // Every required byte unreadable in turn must refuse (null pointers remain separately represented as absent).
    for(auto at:{World::B+mod::game::DSMissionSystem::Slot,World::B+Lookup,World::R,World::M,World::M+8,World::M+0x38,World::M+0x88,World::M+0x128,
                 World::C,World::C+0x20,World::C+0x30,World::C+0x38,World::F,World::F+8}){
        World w;w.memory.erase(at);REQUIRE(!w.run());
    }
    std::cout<<"arena plan: read-only fake-world inventory and refusals passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
