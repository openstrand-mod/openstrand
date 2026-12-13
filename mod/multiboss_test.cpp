// Fake catcher manager and actor manager: the census of several fights and the rules for one more.
// make multiboss-test (the Makefile runs it and its mutants).
#include "multiboss.h"
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::multiboss;
struct World {
    static constexpr uint64_t B=0x140000000,C=0x110000,Recs=0x120000,M=0x130000,UA=0x140000;
    std::map<uint64_t,unsigned char> bytes;
    template<class T> void put(uint64_t at,T v){auto p=reinterpret_cast<const unsigned char*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[at+i]=p[i];}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    bool read(uint64_t at,void* p,size_t n){for(size_t i=0;i<n;++i){auto b=bytes.find(at+i);if(b==bytes.end())return false;static_cast<unsigned char*>(p)[i]=b->second;}return true;}
    mod::discovery::Sampler sampler(){return {[this](uint64_t a,void* p,size_t n){return read(a,p,n);},B};}
    uint32_t n=0,units=0;
    World(){put(B+mod::game::DSCatcherManager::Slot,C);zero(C,0x320);put(C+mod::game::DSCatcherManager::Records,Recs);put(B+mod::game::GameActorManager::Slot,M);zero(M,0x450);put(M+mod::game::GameActorManager::Units,UA);
        put(C+Newest,mod::game::GameActor::NoActor);put(C+FreeSlots,int32_t(4));}
    // A territory of the type with its unit resource; `override` names T+0x88 instead of R+0x60.
    // `slots`: the unit's entity slots as its init made them from R+0x24 (-1: as many as the pool).
    uint64_t territory(unsigned type,uint32_t pool,bool override=false,int32_t slots=-1){
        const uint64_t T=0x200000+0x10000*units,R=T+0x1000,P=T+0x2000;zero(T,0x200);zero(R,0x100);zero(P,0xc0);
        if(slots<0)slots=int32_t(pool);
        put(T+mod::game::DSCatcherTerritoryLocator::Resource,R);put(R+mod::game::BtUnitResource::CatcherType,uint8_t(type));put(R+mod::game::BtUnitResource::Pool,pool);put(R+mod::game::BtUnitResource::Entities,uint32_t(slots));
        if(override)put(T+mod::game::DSCatcherTerritoryLocator::Param,P);else put(R+mod::game::BtUnitResource::Param,P);
        const uint64_t U=T+0x3000,A=T+0x4000,S=T+0x6000;zero(U,0x270);put(U,B+mod::game::DSCatcherGameActorUnit::Vtable);put(U+mod::game::GameActorUnit::Resource,R);put(U+mod::game::GameActorUnit::ActorCount,pool);put(U+mod::game::GameActorUnit::Actors,A);
        put(U+UnitSlots,slots);put(U+UnitSlotArray,S);zero(S,SlotSize*uint64_t(slots));
        for(uint32_t k=0;k<pool;++k){const uint64_t a=A+0x100+0x200*k;zero(a,0x30);put(A+8*k,a);}
        put(UA+8*units,U);put(M+mod::game::GameActorManager::UnitCount,int32_t(++units));return T;}
    uint64_t parameter(uint64_t T){uint64_t p=0;read(T+mod::game::DSCatcherTerritoryLocator::Param,&p,8);if(p)return p;uint64_t r=0;read(T+mod::game::DSCatcherTerritoryLocator::Resource,&r,8);read(r+mod::game::BtUnitResource::Param,&p,8);return p;}
    void liveActor(uint64_t T,uint32_t k){put(T+0x4000+0x100+0x200*k+mod::game::GameActor::Live,uint8_t(1));}
    void slotInUse(uint64_t T,uint32_t k){put(T+0x6000+SlotSize*k+SlotState,uint8_t(4));}
    // A fight as the request makes it: the record appended, C+0xc0 set only for the first, a slot taken.
    uint32_t fight(uint64_t T,unsigned type,bool entity=true){
        const uint64_t at=Recs+mod::game::CatcherRecord::Stride*n;zero(at,mod::game::CatcherRecord::Stride);const uint32_t id=(7u<<13)|n;
        put(at+mod::game::CatcherRecord::Entity,entity?uint64_t(0x900020+0x1000*n):uint64_t(0));put(at+mod::game::CatcherRecord::Id,id);put(at+mod::game::CatcherRecord::Type,uint8_t(type));
        put(at+mod::game::CatcherRecord::Territory,T);put(at+mod::game::CatcherRecord::Slot,int32_t(n<4?n:-1));put(at+mod::game::CatcherRecord::Percent,100.f);
        if(!n){put(C+mod::game::DSCatcherManager::FirstParam,parameter(T));put(C+mod::game::DSCatcherManager::Running,uint32_t(1));}
        int32_t f=0;read(C+FreeSlots,&f,4);put(C+FreeSlots,int32_t(f>0?f-1:0));
        put(C+mod::game::DSCatcherManager::RecordCount,int32_t(++n));uint32_t s=0;read(C+Started,&s,4);put(C+Started,s+1);put(C+Newest,id);return id;}
    void end(uint32_t i){put(Recs+mod::game::CatcherRecord::Stride*i+mod::game::CatcherRecord::Ended,uint8_t(1));}
};
int main(){
    try{
        REQUIRE(parse("multiboss run42","run42")&&!parse("multiboss","run42")&&!parse("multiboss run41","run42")&&!parse("multiboss 1 run42","run42")&&!parse("multiboss run42",""));
        {   // No manager: unknown, refused.
            World w;w.put(World::B+mod::game::DSCatcherManager::Slot,uint64_t(0));auto s=w.sampler();auto c=read(s);
            REQUIRE(!c.known);REQUIRE(!refusal(c,{},{}).empty());REQUIRE(text(c).find("no catcher manager")!=std::string::npos);
        }
        {   // Titan first, whale second: C+0xc0 is the titan's, owned by fight #0; a third of either type is refused by pools.
            World w;const uint64_t titan=w.territory(Titan,1),whale=w.territory(Whale,1,true);auto s=w.sampler();
            REQUIRE(refusal(read(s),{Titan,titan},{}).empty());
            w.fight(titan,Titan);w.liveActor(titan,0);
            auto c=read(s);REQUIRE(c.known&&c.active()==1&&c.firstOwner==0&&c.firstParameter==w.parameter(titan));
            REQUIRE(refusal(c,{Whale,whale},{}).find("not held")!=std::string::npos);       // the first fight's data must be held
            REQUIRE(refusal(c,{Whale,whale},{titan}).empty());
            REQUIRE(refusal(c,{Titan,titan},{titan}).find("no free actor")!=std::string::npos);
            w.fight(whale,Whale,false);w.liveActor(whale,0);c=read(s);
            REQUIRE(c.active()==2&&c.firstParameter==w.parameter(titan)&&c.fights[1].parameter==w.parameter(whale)&&c.freeSlots==2);
            REQUIRE(refusal(c,{Quad,0},{titan,whale}).find("whale")!=std::string::npos);    // the whale must take its parameter first
            w.put(World::Recs+mod::game::CatcherRecord::Stride+mod::game::CatcherRecord::Entity,uint64_t(0x950020));c=read(s);
            REQUIRE(refusal(c,{Quad,0},{titan,whale}).find("no catcher unit")!=std::string::npos);
            const std::string t=text(c);REQUIRE(t.find("fight #1 id 0xe001 whale active")!=std::string::npos&&t.find("owner #0")!=std::string::npos);
        }
        {   // One odd catcher unit (no resource, a pool of zero or over MaxPool) is left out; the fights and the other units stay.
            World w;const uint64_t titan=w.territory(Titan,1),quad=w.territory(Quad,4);auto s=w.sampler();
            w.fight(titan,Titan);w.liveActor(titan,0);
            w.put(quad+0x3000+mod::game::GameActorUnit::Resource,uint64_t(0));
            auto c=read(s);REQUIRE(c.known&&c.active()==1&&c.units.size()==1&&c.units[0].type==Titan&&c.oddUnits==1);
            REQUIRE(text(c).find("catcher units not readable 1")!=std::string::npos);
            REQUIRE(refusal(c,{Quad,quad},{titan}).find("no catcher unit")!=std::string::npos);   // its kind is still refused
            w.put(quad+0x3000+mod::game::GameActorUnit::Resource,quad+0x1000);w.put(quad+0x3000+mod::game::GameActorUnit::ActorCount,uint32_t(MaxPool+1));c=read(s);
            REQUIRE(c.known&&c.units.size()==1&&c.oddUnits==1);
        }
        {   // The first fight ended while a later one runs: C+0xc0 owned by nobody; an ended record blocks until removed.
            World w;const uint64_t a=w.territory(Quad,4),b=w.territory(Octopus,4);auto s=w.sampler();
            w.fight(a,Quad);w.fight(b,Octopus);w.end(0);auto c=read(s);
            REQUIRE(c.active()==1&&c.firstOwner<0);REQUIRE(refusal(c,{Quad,a},{a,b}).find("not removed")!=std::string::npos);
        }
        {   // C+0xc0 with no active owner (the ended record already removed: the stale case of the rubble crash).
            World w;const uint64_t a=w.territory(Quad,4),b=w.territory(Octopus,4);auto s=w.sampler();
            w.fight(a,Quad);w.fight(b,Octopus);
            w.put(World::Recs,uint64_t(0));std::vector<unsigned char> second(mod::game::CatcherRecord::Stride);w.read(World::Recs+mod::game::CatcherRecord::Stride,second.data(),mod::game::CatcherRecord::Stride);
            for(size_t i=0;i<mod::game::CatcherRecord::Stride;++i)w.put(World::Recs+i,second[i]);
            w.put(World::C+mod::game::DSCatcherManager::RecordCount,int32_t(1));
            auto c=read(s);REQUIRE(c.active()==1&&c.firstOwner<0);REQUIRE(refusal(c,{Quad,a},{a,b}).find("C+0xc0")!=std::string::npos);
        }
        {   // Four fights: the effect slots are gone, a fifth is refused; quads from one unit of pool 4.
            World w;const uint64_t q=w.territory(Quad,4);auto s=w.sampler();
            for(uint32_t i=0;i<4;++i){REQUIRE(refusal(read(s),{Quad,q},{q}).empty());w.fight(q,Quad);w.liveActor(q,i);}
            auto c=read(s);REQUIRE(c.active()==4&&c.freeSlots==0);REQUIRE(refusal(c,{Quad,q},{q}).find("limit")!=std::string::npos);
            REQUIRE(refusal(c,{Quad,q},{q},2).find("limit is 2")!=std::string::npos);
        }
        {   // Ten titans and more: one titan unit of pool 16 (arenaload ... pool 16), each fight beyond the fourth without an
            // effect slot. The limit asked (multiboss cap) holds; one above MaxFights is clamped to it.
            World w;const uint64_t t=w.territory(Titan,16);auto s=w.sampler();
            for(uint32_t i=0;i<10;++i){REQUIRE(refusal(read(s),{Titan,t},{t},10).empty());w.fight(t,Titan);w.liveActor(t,i);w.slotInUse(t,i);}
            REQUIRE(refusal(read(s),{Titan,t},{t},10).find("limit is 10")!=std::string::npos);
            for(uint32_t i=10;i<16;++i){REQUIRE(refusal(read(s),{Titan,t},{t},99).empty());w.fight(t,Titan);w.liveActor(t,i);w.slotInUse(t,i);}
            auto c=read(s);REQUIRE(c.known&&c.active()==16&&c.fights[15].slot==-1);
            REQUIRE(refusal(c,{Titan,t},{t},16).find("limit is 16")!=std::string::npos);
            REQUIRE(!refusal(c,{Titan,t},{t},99).empty());   // above the asked limit: the pool of 16 has no free actor
        }
        {   // The mod's bound: 64 fights of one unit (arenaload ... pool 64); a limit asked above it is clamped to it.
            World w;const uint64_t t=w.territory(Titan,64);auto s=w.sampler();
            for(uint32_t i=0;i<64;++i){w.fight(t,Titan);w.liveActor(t,i);w.slotInUse(t,i);}
            auto c=read(s);REQUIRE(c.known&&c.active()==64);REQUIRE(refusal(c,{Titan,t},{t},99).find("limit is 64")!=std::string::npos);
        }
        {   // multiboss cap: the lab gate, 1..MaxFights, back to 4 with `multiboss cap` and at a world change.
            auto r=parse("multiboss cap 10 run42","run42");REQUIRE(r&&r->cap&&r->value&&*r->value==10);
            r=parse("multiboss cap run42","run42");REQUIRE(r&&r->cap&&!r->value);
            REQUIRE(!parse("multiboss run42","run42")->cap);
            REQUIRE(!parse("multiboss cap x run42","run42")&&!parse("multiboss cap 10","run42")&&!parse("multiboss cup 10 run42","run42")&&!parse("multiboss cap -1 run42","run42")
                  &&!parse("multiboss cap 1 2 run42","run42"));
            Cap cap;REQUIRE(cap.value==EffectSlots);
            REQUIRE(cap.ask(*parse("multiboss cap 10 run42","run42"),false).find("refused")!=std::string::npos&&cap.value==4);
            REQUIRE(cap.ask({true,MaxFights+1},true).find("refused: 1.."+std::to_string(MaxFights))!=std::string::npos&&cap.value==4);
            REQUIRE(cap.ask({true,0},true).find("refused")!=std::string::npos&&cap.value==4);
            REQUIRE(cap.ask({true,10},true).find("no effect slot")!=std::string::npos&&cap.value==10);
            REQUIRE(cap.ask({},false).find("limit 10")!=std::string::npos&&cap.value==10);
            REQUIRE(cap.ask({true,std::nullopt},true).find("back to 4")!=std::string::npos&&cap.value==4);
            REQUIRE(cap.ask({true,16},true).find("cap 16")!=std::string::npos&&cap.value==16);
            REQUIRE(!cap.world(0x1000)&&cap.value==16&&!cap.world(0x1000)&&cap.value==16);   // the first porter seen: this world
            REQUIRE(cap.world(0x2000)&&cap.value==4&&!cap.world(0x3000));                     // another world: back to 4
        }
        {   // Rule 3 for a give-back: the first fight's data stays while C+0xc0 names it, also after its own fight ended;
            // a territory goes back only once no active record names it.
            World w;const uint64_t titan=w.territory(Titan,1),whale=w.territory(Whale,1,true);auto s=w.sampler();
            REQUIRE(firstData(read(s),parameterOf(s,titan)).empty()&&territoryBusy(read(s),titan).empty());
            w.fight(titan,Titan);w.fight(whale,Whale);auto c=read(s);
            REQUIRE(parameterOf(s,titan)==w.parameter(titan)&&parameterOf(s,whale)==w.parameter(whale));
            REQUIRE(firstData(c,parameterOf(s,titan)).find("C+0xc0")!=std::string::npos&&firstData(c,parameterOf(s,whale)).empty());
            REQUIRE(!territoryBusy(c,titan).empty()&&!territoryBusy(c,whale).empty());
            w.end(0);c=read(s);REQUIRE(!firstData(c,parameterOf(s,titan)).empty()&&territoryBusy(c,titan).empty()&&!territoryBusy(c,whale).empty());
            w.put(World::C+mod::game::DSCatcherManager::FirstParam,uint64_t(0));w.put(World::C+mod::game::DSCatcherManager::RecordCount,int32_t(0));c=read(s);
            REQUIRE(firstData(c,parameterOf(s,titan)).empty()&&territoryBusy(c,whale).empty());
        }
        {   // Two titans: a pool of 2 is not enough while the unit has one entity slot (R+0x24 when it was made): the second
            // actor would never get an entity (live mb4). With two slots the second is allowed; the census shows them.
            World w;const uint64_t titan=w.territory(Titan,2,false,1);auto s=w.sampler();
            REQUIRE(refusal(read(s),{Titan,titan},{titan}).empty());
            w.fight(titan,Titan);w.liveActor(titan,0);w.slotInUse(titan,0);auto c=read(s);
            REQUIRE(c.units.size()==1&&c.units[0].slots==1&&c.units[0].slotsUsed==1&&c.units[0].resourceEntities==1);
            REQUIRE(refusal(c,{Titan,titan},{titan}).find("1 entity slot(s)")!=std::string::npos);
            REQUIRE(text(c).find("pool 2 (R+0x20 2) live 1 entity slots 1 used 1 (R+0x24 1)")!=std::string::npos);
            World v;const uint64_t two=v.territory(Titan,2,false,2);auto t=v.sampler();
            v.fight(two,Titan);v.liveActor(two,0);v.slotInUse(two,0);REQUIRE(refusal(read(t),{Titan,two},{two}).empty());
            v.bytes.erase(two+0x3000+UnitSlots);REQUIRE(refusal(read(t),{Titan,two},{two}).find("not readable")!=std::string::npos);
        }
        {   // The titan path the AI reads: none, then one registered (its weak slot names path+0x90).
            World w;w.territory(Titan,1);auto s=w.sampler();REQUIRE(text(read(s)).find("titan path none")!=std::string::npos);
            const uint64_t P=0x700000,N=0x701000;w.zero(P,0xb0);w.put(P,World::B+mod::game::DSCatcherTitanPath::Vtable);w.put(P+TitanPathNodes,int32_t(2));w.put(P+TitanPathNodeArray,N);
            for(uint64_t k=0;k<2;++k){const uint64_t node=N+0x100+0x100*k;w.zero(node,0x40);w.put(N+8*k,node);w.put(node+NodePlace,10.0*double(k+1));w.put(node+NodePlace+8,-5.0);w.put(node+NodePlace+16,2.5);}
            w.put(World::B+mod::game::DSCatcherTitanPath::Slot,P+TitanPathWeak);auto c=read(s);
            REQUIRE(c.titanPath.known&&c.titanPath.path==P&&c.titanPath.nodes==2);
            REQUIRE(text(c).find("titan path 0x700000 nodes 2 from 10.0,-5.0,2.5 to 20.0,-5.0,2.5")!=std::string::npos);
            w.put(P,World::B+0x123);REQUIRE(text(read(s)).find("unreadable")!=std::string::npos);
        }
        {   // A titan fight's controller (DSCatcherTitanComponent on its entity) and what its move action does with the
            // path (0x2a4ad40): the porter's nearest path point beside the titan (ate1: he stood east of a path in -y) keeps
            // it in place; on the path 40 m on, it steers 30 m along; the no-move flag and the start distance hold it.
            World w;const uint64_t T=w.territory(Titan,1);w.fight(T,Titan);auto s=w.sampler();
            const uint64_t E=0x900000,L=0x910000,K=0x920000,Prm=0x930000,I=0x940000,G=0x950000,V=0x960000;
            w.zero(E,0x100);w.put(E+mod::game::Entity::ComponentCount,int32_t(2));w.put(E+mod::game::Entity::Components,L);w.put(L,uint64_t(0x980000));w.zero(0x980000,0x60);w.put(L+8,K);
            w.zero(K,0xdc0);w.put(K,World::B+mod::game::DSCatcherTitanComponent::Vtable);w.put(K+mod::game::EntityComponent::Owner,E);w.put(K+TitanParameterSlot,Prm);
            w.zero(Prm,0x50);w.put(Prm+StartMoveDistance,20.f);w.put(Prm+EndMoveDistance,8.f);
            w.put(K+TitanVariables+VariableIndices,I);w.put(I,int32_t(2));w.put(K+TitanVariables+VariableGraph,G);w.put(G+GraphValues,V);w.zero(V,0x100);w.put(V+2*ValueSize+ValueAt,uint8_t(1));
            auto at=[&](uint64_t a,double x,double y,double z){w.put(a,x);w.put(a+8,y);w.put(a+16,z);};
            at(E+mod::game::Entity::Position,0,0,0);
            const uint64_t P=0x700000,N=0x701000;w.zero(P,0xb0);w.put(P,World::B+mod::game::DSCatcherTitanPath::Vtable);w.put(P+TitanPathNodes,int32_t(3));w.put(P+TitanPathNodeArray,N);
            for(uint64_t k=0;k<3;++k){const uint64_t node=N+0x100+0x100*k;w.zero(node,0x40);w.put(N+8*k,node);at(node+NodePlace,0,k?-50.0*double(k):0.0,0);}
            auto look=[&](double x,double y,uint32_t flags){at(K+TitanTarget,x,y,0);w.put(K+TitanTargetDistance,float(std::hypot(x,y)));w.put(K+TitanFlags,flags);return text(read(s));};
            std::string t=look(35,0,0);
            REQUIRE(t.find("titan path none")!=std::string::npos&&t.find("no titan path: the move action ends")!=std::string::npos);
            w.put(World::B+mod::game::DSCatcherTitanPath::Slot,P+TitanPathWeak);
            auto c=read(s);REQUIRE(c.titans.size()==1&&c.titans[0].known&&c.titans[0].component==K&&c.titans[0].moving==true&&c.titans[0].startMove==20.f&&c.titanPath.places.size()==3);
            t=look(35,0,0);REQUIRE(t.find("follows 35.0,0.0,0.0")!=std::string::npos&&t.find("start/end move 20.0/8.0 m")!=std::string::npos);
            REQUIRE(t.find("their nearest path point 0.0,0.0,0.0 0.0 m from the titan")!=std::string::npos&&t.find("stays (that point is within 15")!=std::string::npos);
            t=look(0,-40,0);REQUIRE(t.find("steer point 0.0,-30.0,0.0: walks")!=std::string::npos);
            t=look(0,-40,TitanNoMove);REQUIRE(t.find("held (C+0x214 bit 3")!=std::string::npos&&t.find("no-move")!=std::string::npos);
            t=look(5,-17,0);REQUIRE(t.find("stays (porter within the start distance)")!=std::string::npos);
            t=look(0,-120,0);REQUIRE(t.find("steer point 0.0,-30.0,0.0: walks")!=std::string::npos);   // 30 m along, over a node
            at(E+mod::game::Entity::Position,0,-60,0);t=look(0,-10,0);REQUIRE(t.find("steer point 0.0,-30.0,0.0")!=std::string::npos);   // back along the path
            at(E+mod::game::Entity::Position,0,0,0);
            w.put(K+mod::game::EntityComponent::Owner,uint64_t(0x123));t=look(0,-40,0);REQUIRE(t.find("no DSCatcherTitanComponent")!=std::string::npos&&t.find("walks")==std::string::npos);
        }
        {   // The titan's own move helper (path=hold): the AIIndividualComponent's agent holds it; the path its weak
            // reference names (helper+0x80 = route+0x90) is the one the move action reads, so the verdict takes it: a
            // ring around the titan keeps it in place while the global path would make it walk. Another entity's helper
            // on this agent names nothing of this titan.
            World w;const uint64_t T=w.territory(Titan,1);w.fight(T,Titan);auto s=w.sampler();
            const uint64_t E=0x900000,L=0x910000,K=0x920000,Prm=0x930000,AI=0x9a0000,Host=0x9b0000,Agent=0x9c0000,HA=0x9d0000,H=0x9e0000,Own=0xa00000;
            w.zero(E,0x100);w.put(E+mod::game::Entity::ComponentCount,int32_t(2));w.put(E+mod::game::Entity::Components,L);w.put(L,AI);w.put(L+8,K);
            w.zero(K,0xdc0);w.put(K,World::B+mod::game::DSCatcherTitanComponent::Vtable);w.put(K+mod::game::EntityComponent::Owner,E);w.put(K+TitanParameterSlot,Prm);
            w.zero(Prm,0x50);w.put(Prm+StartMoveDistance,20.f);w.put(Prm+EndMoveDistance,8.f);
            // The AI component is of a class derived from AIIndividualComponent (live: not vtable 0x3dc9c10): found by the
            // game's type-id range (type id 0x120, range 3; this one's id 0x122), the ids sorted beside the components.
            w.zero(AI,0x60);w.put(AI,World::B+0x3d5d140);w.put(AI+mod::game::EntityComponent::Owner,E);w.put(AI+mod::game::AIIndividualComponent::Ai,Host);
            const uint64_t Ids=0x9a8000;w.put(World::B+AIIndividualType+mod::game::RTTI::TypeId,uint16_t(0x120));w.put(World::B+AIIndividualType+mod::game::RTTI::TypeRange,uint16_t(3));
            w.put(E+EntityComponentIdCount,int32_t(2));w.put(E+EntityComponentIds,Ids);w.put(Ids,uint16_t(0x122));w.put(Ids+2,uint16_t(0x300));
            w.zero(Host+HostAgent,8);w.put(Host+HostAgent,Agent);w.zero(Agent,0x30);w.put(Agent,World::B+AgentClass);w.put(Agent+AgentHelpers,int32_t(2));w.put(Agent+AgentHelperArray,HA);
            w.put(HA,uint64_t(0x9f0000));w.zero(0x9f0000,0xb0);w.put(uint64_t(0x9f0000),World::B+0x3db1d00);   // another kind of helper
            w.put(HA+8,H);w.zero(H,0xb0);w.put(H,World::B+MoveHelperClass);w.put(H+HelperEntity,E);
            auto at=[&](uint64_t a,double x,double y,double z){w.put(a,x);w.put(a+8,y);w.put(a+16,z);};
            at(E+mod::game::Entity::Position,0,0,0);at(K+TitanTarget,0,-40,0);w.put(K+TitanTargetDistance,40.f);w.put(K+TitanFlags,uint32_t(0));
            const uint64_t P=0x700000,N=0x701000;w.zero(P,0xb0);w.put(P,World::B+mod::game::DSCatcherTitanPath::Vtable);w.put(P+TitanPathNodes,int32_t(3));w.put(P+TitanPathNodeArray,N);
            for(uint64_t k=0;k<3;++k){const uint64_t node=N+0x100+0x100*k;w.zero(node,0x40);w.put(N+8*k,node);at(node+NodePlace,0,k?-50.0*double(k):0.0,0);}
            w.put(World::B+mod::game::DSCatcherTitanPath::Slot,P+TitanPathWeak);
            w.put(H+HelperPath,P+TitanPathWeak);   // as its init left it: the global path
            auto c=read(s);REQUIRE(c.titans.size()==1&&c.titans[0].helper==H&&c.titans[0].helperPath==P&&!c.titans[0].own);
            std::string t=text(c);REQUIRE(t.find("move helper 0x9e0000 path 0x700000 (the titan path)")!=std::string::npos&&t.find("steer point 0.0,-30.0,0.0: walks")!=std::string::npos);
            // Its own ring of 9 nodes, 2 m around the titan (a mod-owned route: no class word).
            w.zero(Own,0x400);w.put(Own+TitanPathNodes,int32_t(9));w.put(Own+TitanPathNodeArray,Own+0xa0);
            for(uint64_t k=0;k<9;++k){const uint64_t node=Own+0x100+0x40*k;w.put(Own+0xa0+8*k,node);const double a=6.283185307179586*double(k%8)/8;at(node+NodePlace,2*std::cos(a),2*std::sin(a),0);}
            w.put(H+HelperPath,Own+TitanPathWeak);
            c=read(s);REQUIRE(c.titans[0].helperPath==Own&&c.titans[0].own&&c.titans[0].helperPlaces.size()==9);
            t=text(c);REQUIRE(t.find("path 0xa00000 (its own, 9 nodes)")!=std::string::npos&&t.find("stays (that point is within 15")!=std::string::npos);
            w.put(H+HelperPath,uint64_t(0));REQUIRE(text(read(s)).find("its move helper names no path")!=std::string::npos);
            w.put(Ids,uint16_t(0x124));t=text(read(s));   // an id outside the range: no AI component; the line lists the components
            REQUIRE(t.find("no AIIndividualComponent (type 0x4e096b0 or derived): no component of type id 288 (+3); components image+0x3d5d140#292 image+0x3dae7a0#768")!=std::string::npos);
            w.put(Ids,uint16_t(0x122));
            w.put(H+HelperPath,Own+TitanPathWeak);w.put(H+HelperEntity,uint64_t(0x123));   // another entity's helper
            c=read(s);t=text(c);REQUIRE(!c.titans[0].helper&&t.find("move helper not found (no titan move helper")!=std::string::npos&&t.find("walks")!=std::string::npos);
        }
        {   // An unreadable record makes the census unknown.
            World w;const uint64_t q=w.territory(Quad,4);w.fight(q,Quad);w.bytes.erase(World::Recs+mod::game::CatcherRecord::Slot);auto s=w.sampler();
            REQUIRE(!read(s).known);
        }
        std::cout<<"multiboss: all checks passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<"multiboss FAILED: "<<e.what()<<"\n";return 1;}
}
