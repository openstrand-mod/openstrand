#include "commands.h"
#include <cstdio>
#include <cstring>
#include <map>
using namespace mod::commands;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"oracle %d: %s\n",__LINE__,#x);++failures;}}while(0)
struct Memory {
    std::map<uint64_t,unsigned char> data;unsigned reads=0;
    template<class T> void put(uint64_t at,T v){auto p=reinterpret_cast<unsigned char*>(&v);for(size_t i=0;i<sizeof(v);++i)data[at+i]=p[i];}
    bool read(uint64_t at,void* out,size_t n){++reads;auto p=static_cast<unsigned char*>(out);for(size_t i=0;i<n;++i){auto it=data.find(at+i);if(it==data.end())return false;p[i]=it->second;}return true;}
    DebugRead reader(){return [this](uint64_t at,void* p,size_t n){return read(at,p,n);};}
};
int main(){
    auto parse=[](const char* line){return parseDebug(line,"s");};
    CHECK(parse("porter.heal s\n"));CHECK(parse("porter.stamina s"));CHECK(parse("porter.battery s"));
    CHECK(parse("porter.health 500.5 s")->value==500.5);
    CHECK(parse("cargo.bytype 0x0782598d s")->value==0x0782598d);
    CHECK(parse("cargo.bytype 4294967295 s"));
    for(const auto* s:{"porter.heal other","porter.heal", "porter.heal 1 s", "porter.health s", "porter.health 0 s", "porter.health -1 s", "porter.health nan s", "porter.health inf s", "porter.health 1000001 s", "porter.material 6 s", "porter.material 1.5 s", "cargo.bytype 0 s", "cargo.bytype 4294967296 s", "cargo.bytype -1 s", "cargo.bytype 12x s", "vehicles.truck 0 0 200001 s", "vehicles.bike 0 0 nan s", "bosses.replay 30 s", "bosses.replay 36 s", "bosses.replay_here 31.5 s", "bogus 31 s", "porter.heal s extra"})CHECK(!parse(s));
    CHECK(!parseDebug("porter.heal s",""));
    for(int i=0;i<6;++i)CHECK(parseDebug("porter.material "+std::to_string(i)+" s","s"));
    CHECK(parse("vehicles.truck -12.25 30 5 s")->at[0]==-12.25);
    CHECK(debugVehicleRoom(0)&&debugVehicleRoom(3)&&!debugVehicleRoom(4)&&!debugVehicleRoom(5));
    DebugState good;good.enabled=true;good.thread=true;good.healthy=true;good.world=true;good.busy=false;good.riding=false;good.identity=5;
    int calls=0,entries=0,codes=0,lastCode=0;bool entryOk=true,codeOk=true;DebugApi api;
    api.apply=[&](const DebugAction&){++calls;return "observed: fake action";};
    api.enterRoom=[&]{++entries;return entryOk;};api.replayCode=[&](int c){++codes;lastCode=c;return codeOk;};
    auto refused=[](const std::string& r){return r.find("refused:")==0;};
    DebugAction heal=*parse("porter.heal s"),replay=*parse("bosses.replay 31 s"),here=*parse("bosses.replay_here 35 s");
    // Every direct-file path gets the same gates as menu execution, before any native callback.
    for(int gate=0;gate<7;++gate){DebugActions actions;auto s=good;
        switch(gate){case 0:s.enabled=false;break;case 1:s.thread=false;break;case 2:s.healthy=false;break;case 3:s.identity=0;break;case 4:s.busy=true;break;case 5:s.world=false;break;case 6:s.room=true;s.world=false;s.controllable=false;break;}
        const int before=calls;CHECK(refused(actions.run(heal,s,api,0)));CHECK(calls==before);}
    {DebugActions actions;CHECK(actions.run(heal,good,api,0)=="observed: fake action");CHECK(refused(actions.run(heal,good,{},1)));}
    {DebugActions actions;CHECK(refused(actions.run(here,good,api,0)));auto s=good;s.riding=true;CHECK(refused(actions.run(replay,s,api,0)));CHECK(!actions.waiting());}
    {DebugActions actions;auto s=good;s.room=true;s.controllable=false;CHECK(refused(actions.run(replay,s,api,0)));s.world=false;s.controllable=true;
        const int before=entries;CHECK(!refused(actions.run(here,s,api,0)));CHECK(lastCode==291&&entries==before);codeOk=false;CHECK(refused(actions.run(here,s,api,0)));codeOk=true;}
    {DebugActions actions;entryOk=false;CHECK(refused(actions.run(replay,good,api,0)));CHECK(!actions.waiting());entryOk=true;}
    {DebugActions actions;const int before=codes;CHECK(!refused(actions.run(replay,good,api,100)));CHECK(actions.waiting());
        CHECK(refused(actions.run(heal,good,api,101)));CHECK(actions.poll(good,api,200).empty());
        auto s=good;s.world=false;s.room=true;s.controllable=true;s.busy=true;CHECK(actions.poll(s,api,300).empty());CHECK(codes==before);
        s.busy=false;CHECK(!refused(actions.poll(s,api,400)));CHECK(!actions.waiting()&&lastCode==287&&codes==before+1);CHECK(actions.poll(s,api,500).empty()&&codes==before+1);}
    // Refusal while waiting discards the request, never delayed replay writes after timeout/load/disable.
    for(int gate=0;gate<5;++gate){DebugActions actions;CHECK(!refused(actions.run(replay,good,api,100)));auto s=good;uint64_t now=101;
        switch(gate){case 0:s.enabled=false;break;case 1:s.thread=false;break;case 2:s.healthy=false;break;case 3:s.identity=6;break;case 4:now=90100;break;}
        const int before=codes;CHECK(refused(actions.poll(s,api,now)));CHECK(!actions.waiting()&&codes==before);s=good;s.room=true;s.controllable=true;CHECK(actions.poll(s,api,now+1).empty()&&codes==before);}
    {DebugActions actions;actions.run(replay,good,api,0);auto s=good;s.room=true;s.controllable=true;codeOk=false;CHECK(refused(actions.poll(s,api,1)));CHECK(!actions.waiting());codeOk=true;}
    // Fake loaded catalogue, including unreadable manager, bad capacities and stale entry keys.
    using namespace debugoffsets;constexpr uint64_t base=0x10000000,mgr=0x20000000,table=0x30000000,def=0x40000000;
    {Memory m;CHECK(!debugCatalogueKey(m.reader(),base,7));m.put(base+Definitions,mgr);m.put(mgr+Entries,table);m.put<uint32_t>(mgr+Capacity,1);
        m.put<uint32_t>(table+EntryKey,7);m.put(table+EntryDefinition,def);m.put<uint32_t>(def+0x34,7);CHECK(debugCatalogueKey(m.reader(),base,7));
        CHECK(!debugCatalogueKey(m.reader(),base,8));CHECK(!debugCatalogueKey(m.reader(),base,0));m.put<uint32_t>(def+0x34,8);CHECK(!debugCatalogueKey(m.reader(),base,7));
        m.put<uint32_t>(mgr+Capacity,(1u<<20)+1);const auto before=m.reads;CHECK(!debugCatalogueKey(m.reader(),base,7));CHECK(m.reads==before+3);}
    // Current-map owned delivery base only; unknown class/type/owner/map are never passed to the engine.
    {Memory m;CHECK(!debugFacility(m.reader(),base,1,{0,0,0}));m.put(base+Construction,mgr);m.put<uint32_t>(mgr+FacilityCount,1);m.put(mgr+Facilities,table);m.put(table,def);
        m.put(def,base+0x100);m.put<uint32_t>(def+FacilityId,20);m.put<uint8_t>(def+FacilityType,0);m.put<uint8_t>(def+FacilityOwner,0);m.put<int32_t>(def+FacilityMap,1);
        for(size_t i=0;i<3;++i)m.put<double>(def+FacilityPosition+8*i,10);
        CHECK(debugFacility(m.reader(),base,1,{0,0,0})==def);CHECK(!debugFacility(m.reader(),base,2,{0,0,0}));
        m.put<uint8_t>(def+FacilityOwner,2);CHECK(!debugFacility(m.reader(),base,1,{0,0,0}));m.put<uint8_t>(def+FacilityOwner,0);
        m.put<uint8_t>(def+FacilityType,3);CHECK(!debugFacility(m.reader(),base,1,{0,0,0}));m.put<uint8_t>(def+FacilityType,0);
        m.put(def,uint64_t(1));CHECK(!debugFacility(m.reader(),base,1,{0,0,0}));m.put(def,base+0x100);
        m.put<uint32_t>(mgr+FacilityCount,4097);const auto before=m.reads;CHECK(!debugFacility(m.reader(),base,1,{0,0,0}));CHECK(m.reads==before+2);}
    if(!failures)std::puts("debug action parser, gates, asynchronous replay and fake-memory checks passed");
    return failures?1:0;
}
