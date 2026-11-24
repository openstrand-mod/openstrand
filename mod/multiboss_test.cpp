// Fake catcher manager and actor manager: the census of several fights and the rules for one more.
// make multiboss-test (the Makefile runs it and its mutants).
#include "multiboss.h"
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mod::multiboss;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__));}while(0)
struct World {
    static constexpr uint64_t B=0x140000000,C=0x110000,Recs=0x120000,M=0x130000,UA=0x140000;
    std::map<uint64_t,unsigned char> bytes;
    template<class T> void put(uint64_t at,T v){auto p=reinterpret_cast<const unsigned char*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[at+i]=p[i];}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    bool read(uint64_t at,void* p,size_t n){for(size_t i=0;i<n;++i){auto b=bytes.find(at+i);if(b==bytes.end())return false;static_cast<unsigned char*>(p)[i]=b->second;}return true;}
    mod::discovery::Sampler sampler(){return {[this](uint64_t a,void* p,size_t n){return read(a,p,n);},B};}
    uint32_t n=0,units=0;
    World(){put(B+CatcherSlot,C);zero(C,0x320);put(C+RecordArray,Recs);put(B+ActorSlot,M);zero(M,0x450);put(M+UnitArray,UA);
        put(C+Newest,NoActor);put(C+FreeSlots,int32_t(4));}
    // A territory of the type with its unit resource; `override` names T+0x88 instead of R+0x60.
    uint64_t territory(unsigned type,uint32_t pool,bool override=false){
        const uint64_t T=0x200000+0x10000*units,R=T+0x1000,P=T+0x2000;zero(T,0x200);zero(R,0x100);zero(P,0xc0);
        put(T+TerritoryResource,R);put(R+ResourceType,uint8_t(type));put(R+ResourcePool,pool);
        if(override)put(T+TerritoryParameter,P);else put(R+ResourceParameter,P);
        const uint64_t U=T+0x3000,A=T+0x4000;zero(U,0x90);put(U,B+CatcherUnitClass);put(U+UnitResource,R);put(U+UnitPool,pool);put(U+UnitActors,A);
        for(uint32_t k=0;k<pool;++k){const uint64_t a=A+0x100+0x200*k;zero(a,0x30);put(A+8*k,a);}
        put(UA+8*units,U);put(M+Units,int32_t(++units));return T;}
    uint64_t parameter(uint64_t T){uint64_t p=0;read(T+TerritoryParameter,&p,8);if(p)return p;uint64_t r=0;read(T+TerritoryResource,&r,8);read(r+ResourceParameter,&p,8);return p;}
    void liveActor(uint64_t T,uint32_t k){put(T+0x4000+0x100+0x200*k+ActorLive,uint8_t(1));}
    // A fight as the request makes it: the record appended, C+0xc0 set only for the first, a slot taken.
    uint32_t fight(uint64_t T,unsigned type,bool entity=true){
        const uint64_t at=Recs+RecordSize*n;zero(at,RecordSize);const uint32_t id=(7u<<13)|n;
        put(at+RecordEntity,entity?uint64_t(0x900020+0x1000*n):uint64_t(0));put(at+RecordId,id);put(at+RecordType,uint8_t(type));
        put(at+RecordTerritory,T);put(at+RecordSlot,int32_t(n<4?n:-1));put(at+RecordPercent,100.f);
        if(!n){put(C+FirstParameter,parameter(T));put(C+Running,uint32_t(1));}
        int32_t f=0;read(C+FreeSlots,&f,4);put(C+FreeSlots,int32_t(f>0?f-1:0));
        put(C+Records,int32_t(++n));uint32_t s=0;read(C+Started,&s,4);put(C+Started,s+1);put(C+Newest,id);return id;}
    void end(uint32_t i){put(Recs+RecordSize*i+RecordEnded,uint8_t(1));}
};
int main(){
    try{
        CHECK(parse("multiboss run42","run42")&&!parse("multiboss","run42")&&!parse("multiboss run41","run42")&&!parse("multiboss 1 run42","run42")&&!parse("multiboss run42",""));
        {   // No manager: unknown, refused.
            World w;w.put(World::B+CatcherSlot,uint64_t(0));auto s=w.sampler();auto c=read(s);
            CHECK(!c.known);CHECK(!refusal(c,{},{}).empty());CHECK(text(c).find("no catcher manager")!=std::string::npos);
        }
        {   // Titan first, whale second: C+0xc0 is the titan's, owned by fight #0; a third of either type is refused by pools.
            World w;const uint64_t titan=w.territory(Titan,1),whale=w.territory(Whale,1,true);auto s=w.sampler();
            CHECK(refusal(read(s),{Titan,titan},{}).empty());
            w.fight(titan,Titan);w.liveActor(titan,0);
            auto c=read(s);CHECK(c.known&&c.active()==1&&c.firstOwner==0&&c.firstParameter==w.parameter(titan));
            CHECK(refusal(c,{Whale,whale},{}).find("not held")!=std::string::npos);       // the first fight's data must be held
            CHECK(refusal(c,{Whale,whale},{titan}).empty());
            CHECK(refusal(c,{Titan,titan},{titan}).find("no free actor")!=std::string::npos);
            w.fight(whale,Whale,false);w.liveActor(whale,0);c=read(s);
            CHECK(c.active()==2&&c.firstParameter==w.parameter(titan)&&c.fights[1].parameter==w.parameter(whale)&&c.freeSlots==2);
            CHECK(refusal(c,{Quad,0},{titan,whale}).find("whale")!=std::string::npos);    // the whale must take its parameter first
            w.put(World::Recs+RecordSize+RecordEntity,uint64_t(0x950020));c=read(s);
            CHECK(refusal(c,{Quad,0},{titan,whale}).find("no catcher unit")!=std::string::npos);
            const std::string t=text(c);CHECK(t.find("fight #1 id 0xe001 whale active")!=std::string::npos&&t.find("owner #0")!=std::string::npos);
        }
        {   // The first fight ended while a later one runs: C+0xc0 owned by nobody; an ended record blocks until removed.
            World w;const uint64_t a=w.territory(Quad,4),b=w.territory(Octopus,4);auto s=w.sampler();
            w.fight(a,Quad);w.fight(b,Octopus);w.end(0);auto c=read(s);
            CHECK(c.active()==1&&c.firstOwner<0);CHECK(refusal(c,{Quad,a},{a,b}).find("not removed")!=std::string::npos);
        }
        {   // C+0xc0 with no active owner (the ended record already removed: the stale case of the rubble crash).
            World w;const uint64_t a=w.territory(Quad,4),b=w.territory(Octopus,4);auto s=w.sampler();
            w.fight(a,Quad);w.fight(b,Octopus);
            w.put(World::Recs,uint64_t(0));std::vector<unsigned char> second(RecordSize);w.read(World::Recs+RecordSize,second.data(),RecordSize);
            for(size_t i=0;i<RecordSize;++i)w.put(World::Recs+i,second[i]);
            w.put(World::C+Records,int32_t(1));
            auto c=read(s);CHECK(c.active()==1&&c.firstOwner<0);CHECK(refusal(c,{Quad,a},{a,b}).find("C+0xc0")!=std::string::npos);
        }
        {   // Four fights: the effect slots are gone, a fifth is refused; quads from one unit of pool 4.
            World w;const uint64_t q=w.territory(Quad,4);auto s=w.sampler();
            for(uint32_t i=0;i<4;++i){CHECK(refusal(read(s),{Quad,q},{q}).empty());w.fight(q,Quad);w.liveActor(q,i);}
            auto c=read(s);CHECK(c.active()==4&&c.freeSlots==0);CHECK(refusal(c,{Quad,q},{q}).find("limit")!=std::string::npos);
            CHECK(refusal(c,{Quad,q},{q},2).find("limit is 2")!=std::string::npos);
        }
        {   // Rule 3 for a give-back: the first fight's data stays while C+0xc0 names it, also after its own fight ended;
            // a territory goes back only once no active record names it.
            World w;const uint64_t titan=w.territory(Titan,1),whale=w.territory(Whale,1,true);auto s=w.sampler();
            CHECK(firstData(read(s),parameterOf(s,titan)).empty()&&territoryBusy(read(s),titan).empty());
            w.fight(titan,Titan);w.fight(whale,Whale);auto c=read(s);
            CHECK(parameterOf(s,titan)==w.parameter(titan)&&parameterOf(s,whale)==w.parameter(whale));
            CHECK(firstData(c,parameterOf(s,titan)).find("C+0xc0")!=std::string::npos&&firstData(c,parameterOf(s,whale)).empty());
            CHECK(!territoryBusy(c,titan).empty()&&!territoryBusy(c,whale).empty());
            w.end(0);c=read(s);CHECK(!firstData(c,parameterOf(s,titan)).empty()&&territoryBusy(c,titan).empty()&&!territoryBusy(c,whale).empty());
            w.put(World::C+FirstParameter,uint64_t(0));w.put(World::C+Records,int32_t(0));c=read(s);
            CHECK(firstData(c,parameterOf(s,titan)).empty()&&territoryBusy(c,whale).empty());
        }
        {   // An unreadable record makes the census unknown.
            World w;const uint64_t q=w.territory(Quad,4);w.fight(q,Quad);w.bytes.erase(World::Recs+RecordSlot);auto s=w.sampler();
            CHECK(!read(s).known);
        }
        std::cout<<"multiboss: all checks passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<"multiboss FAILED: "<<e.what()<<"\n";return 1;}
}
