// The actual roomexit transaction over fake memory. No game or native Windows callbacks.
#include "roomexit.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include <algorithm>
#include "fakexbox.h"
#include "../common/test_support.h"
using namespace mod::roomexit;
namespace {
constexpr uint64_t Base=0x140000000,Flow=0x200000, Mission=0x300000, Receiver=0x400000,ContextObject=0x500000;
constexpr uint64_t Nodes=0x600000,Room=0x700000,Players=0x800000,PlayerList=0x810000,Player=0x820000;
constexpr uint64_t Porter=0x900000,WeakOwner=0x920000,ControlList=0xa00000,Control=0xb00000,Model=0xc00000;
struct World {
    std::map<uint64_t,uint8_t> bytes;uint64_t deny=0;std::vector<std::string> calls;std::string logs;
    bool preparation=true,ack=true;Context c;
    void write(uint64_t a,const void* p,size_t n){for(size_t i=0;i<n;++i)bytes[a+i]=static_cast<const uint8_t*>(p)[i];}
    template<class T> void put(uint64_t a,T v){write(a,&v,sizeof v);}
    template<class T> T get(uint64_t a){T v{};for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=bytes[a+i];return v;}
    void sig(uint64_t a,std::initializer_list<uint8_t> b){write(Base+a,b.begin(),b.size());}
    World(){
        c.enabled=c.thread=true;c.replay=0;c.ui.flagsKnown=c.ui.menuKnown=true;
        c.hasDestination=true;c.destination={1145,295,165};
        c.ui.flags=c.ui.next=mod::ui::bit(3)|mod::ui::bit(39);
        sig(Prepare,{0x80,0x79,0x4f,0,0x74,8,0x84,0xd2,0x74,4,0xc6,0x41,0x4f,0,0x88,0x51,0x4e,0x84,0xd2,0x75,4,0xc6,0x41,0x4f,1,0xc3});
        sig(Dispatch,{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x48,0x8b,0xf1});
        sig(RoomHandler,{0x48,0x83,0xec,0x48,0x48,0x8b,0x81,0x80,0,0,0,0x48,0x85,0xc0});
        sig(ClearStay,{0x48,0x8b,0x0d,0x31,0xb0,0x83,4,0x84,0xd2,0x74,0x27});
        sig(0x33cb020,{0x48,0x81,0xf9,0xa0,0x50,0,0,0x77,0x47,0x0f,0x84,0x82,0,0,0});
        put<uint64_t>(Base+FlowSlot,Flow);put<uint64_t>(Base+MissionSlot,Mission);
        put<uint64_t>(Mission+0x60,Receiver);put<uint64_t>(Mission+8,ContextObject);
        for(uint64_t i=0;i<40;++i)put<uint8_t>(Receiver+0x10a0+i,0);
        put<int32_t>(Flow+8,17);put<uint64_t>(Flow+0x10,Nodes);put<uint64_t>(Nodes+8,Room);
        put<uint64_t>(Room,Base+RoomVtable);put<uint64_t>(Room+0x80,Flow);
        put<uint64_t>(Base+RoomVtable+0x48,Base+RoomHandler);put<uint64_t>(Flow+0x58,mod::ui::bit(25));
        put<uint32_t>(Room+0x14,1);put<uint32_t>(Room+0x90,0);put<uint32_t>(Room+0xac,1);
        put<uint32_t>(Room+0xb4,0xffff);put<uint32_t>(Room+0x8c,12);
        put<uint8_t>(Flow+0x8c,0);put<uint8_t>(Flow+0x4e,0);put<uint8_t>(Flow+0x4f,1);
        for(uint64_t a:{0x814f0,0x81500,0x81530}){put<int32_t>(Mission+a,0);put<uint64_t>(Mission+a+8,0);}
        put<uint64_t>(Base+0x7bc7568,Players);put<int32_t>(Players+0x38,1);put<uint64_t>(Players+0x40,PlayerList);
        put<uint64_t>(PlayerList,Player);put<int32_t>(Player+0x88,0);put<uint64_t>(Player+0x70,WeakOwner);put<uint8_t>(Player+0x78,1);put<uint8_t>(Player+0x79,0);
        put<uint64_t>(WeakOwner+0x330,Porter+0x20);put<uint64_t>(Porter+0x5370,ControlList);
        put<uint64_t>(ControlList+40,Control);put<uint8_t>(Control+8,0x80);
        put<uint64_t>(Base+PlayerSlot,Player);put<uint64_t>(Player+0x207c8,Model);
    }
    auto sampler(){return mod::discovery::Sampler([this](uint64_t a,void* p,size_t n){
        if(deny&&a<=deny&&deny<a+n)return false;
        for(size_t i=0;i<n;++i){auto it=bytes.find(a+i);if(it==bytes.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},Base);}
    Api api(){Api a;
        a.poke=[this](uint64_t p,const void* v,size_t n){CHECK(p==Control+8&&n==1);calls.push_back("control");write(p,v,n);};
        a.prepare=[this](uint64_t p,bool v){CHECK(p==Flow&&v);CHECK(get<uint8_t>(Control+8)==0x84);calls.push_back("prepare");
            if(preparation){put<uint8_t>(p+0x4e,1);put<uint8_t>(p+0x4f,0);}};
        a.dispatch=[this](uint64_t p,const Event& e,bool immediate){CHECK(p==Receiver&&immediate);
            CHECK(get<uint8_t>(Flow+0x4e)==1&&get<uint8_t>(Flow+0x4f)==0);
            // Independent byte oracle: hashes, zero payload, delivery byte 0, source byte 1, reserved zero.
            const uint8_t expected[28]={0x68,0x5c,1,0x52,0xf9,0x67,0x37,0x30,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0};
            CHECK(!std::memcmp(&e,expected,sizeof expected));calls.push_back("dispatch");
            if(ack){put<uint32_t>(Room+0x90,1);put<uint32_t>(Room+0xb4,2);put<uint32_t>(Room+0x8c,0);}};
        a.clearStay=[this](uint64_t p,bool v){CHECK(p==ContextObject&&!v);CHECK(get<uint32_t>(Room+0xb4)==2);calls.push_back("clearStay");};
        a.replayId=[](uint64_t id){return id==20610||id==25640;};return a;}
    bool run(){auto s=sampler();return request(s,Base,c,api(),[this](const std::string& s){logs+=s;});}
    void refused(){CHECK(!run());CHECK(calls.empty());CHECK(logs.find("ROOMEXIT refused:")!=std::string::npos);}
};
// What the landing and roomexit_state read besides the request's chain: the room's facility among the constructions, the
// player's busy byte and the loaded-scene tree. Kept out of World: the request must not depend on any of it.
constexpr uint64_t Manager=0x1000000,Objects=0x1100000,Scene=0x1200000,Holder=0x1210000,SceneData=0x1220000,Root=0x1230000,Kids=0x1240000;
constexpr uint64_t ObjectA=0x1300000,ObjectB=0x1310000,ObjectC=0x1320000,KidA=0x1400000,KidB=0x1410000;
void outside(World& w){
    w.put<uint32_t>(Player+RoomFacilityId,77);w.put<uint32_t>(Player+RoomFacilityHandle,0x12345);
    w.put<uint64_t>(Base+FacilityManagerSlot,Manager);w.put<int32_t>(Manager+FacilityCount,3);w.put<uint64_t>(Manager+FacilityArray,Objects);
    w.put<uint64_t>(Manager+HashTableOffset,0);   // no id hash: 0x2c57350's exact list fallback
    const uint64_t objects[3]={ObjectA,ObjectB,ObjectC};const uint32_t ids[3]={5,77,9};
    for(int i=0;i<3;++i){w.put<uint64_t>(Objects+8*i,objects[i]);w.put<uint32_t>(objects[i]+FacilityId,ids[i]);
        w.put<uint8_t>(objects[i]+FacilityType,uint8_t(i+1));w.put<uint16_t>(objects[i]+FacilityArea,uint16_t(100+i));
        const Vec3 at{1000.0+i,200.0+i,50.0+i};w.write(objects[i]+FacilityPosition,at.data(),24);}
    w.put<uint8_t>(Player+PlayerBusy,0);w.put<uint64_t>(Flow+0x58,0);
    w.put<uint64_t>(Base+SceneSlot,Scene);w.put<uint64_t>(Scene+0x28,Holder);w.put<int32_t>(Holder+0x30,1);w.put<uint64_t>(Holder+0x38,SceneData);
    w.put<uint64_t>(SceneData,Root);w.put<uint8_t>(Root+TreeState,3);w.put<int32_t>(Root+TreeChildren,2);w.put<uint64_t>(Root+TreeChildArray,Kids);
    w.put<uint64_t>(Kids,KidA);w.put<uint64_t>(Kids+8,KidB);
    for(auto k:{KidA,KidB}){w.put<uint8_t>(k+TreeState,3);w.put<int32_t>(k+TreeChildren,0);}
}
// The id hash 0x1975790 reads: M+0x572e28 table, M+0x572e34 capacity, 0x18-byte buckets, value +0x10.
constexpr uint64_t HashTable=0x1500000;
uint32_t test_crc32(const void* data,size_t n){
    const uint8_t* p=static_cast<const uint8_t*>(data);uint32_t c=0xffffffffu;
    for(size_t i=0;i<n;++i){c^=p[i];for(int k=0;k<8;++k)c=(c>>1)^(0xedb88320u&uint32_t(0u-uint32_t(c&1u)));}
    return ~c;
}
void hash_object(World& w,uint32_t id,uint64_t object,bool zero_value=false){
    const uint32_t capacity=4,mask=capacity-1,hash=test_crc32(&id,sizeof id)|0x80000000u,slot=hash&mask;
    w.put<uint64_t>(Manager+HashTableOffset,HashTable);w.put<uint32_t>(Manager+HashMaskOffset,capacity);
    for(uint32_t i=0;i<capacity;++i){w.put<uint32_t>(HashTable+i*HashStride,0);w.put<uint32_t>(HashTable+i*HashStride+8,0);
        w.put<uint64_t>(HashTable+i*HashStride+HashValueOffset,0);}
    w.put<uint32_t>(HashTable+slot*HashStride,hash);w.put<uint32_t>(HashTable+slot*HashStride+8,id);
    w.put<uint64_t>(HashTable+slot*HashStride+HashValueOffset,zero_value?0:object);
}
}
int main(){
    CHECK(parse("roomexit stamp\n","stamp"));CHECK(!parse("roomexit 1 stamp","stamp"));
    CHECK(!parse("roomexit other","stamp"));CHECK(!parse("roomexit stamp extra","stamp"));CHECK(!parse("roomexit",""));
    {auto r=parse("roomexit stamp","stamp");CHECK(r&&!r->state&&!r->hasAt);}
    {auto r=parse("roomexit 1145 295.5 -15 stamp","stamp");CHECK(r&&!r->state&&r->hasAt&&r->at==(Vec3{1145,295.5,-15}));}
    {auto r=parse("roomexit_state stamp","stamp");CHECK(r&&r->state);}
    CHECK(!parse("roomexit_state 1 stamp","stamp"));CHECK(!parse("roomexit 1 2 stamp","stamp"));CHECK(!parse("roomexit 1 2 3 4 stamp","stamp"));
    CHECK(!parse("roomexit 1 2 x stamp","stamp"));CHECK(!parse("roomexit 1 2 3x stamp","stamp"));CHECK(!parse("roomexit 1 2 nan stamp","stamp"));
    CHECK(!parse("roomexit 1 2 3","stamp"));CHECK(!parse("roomexits stamp","stamp"));
    // A destination outside the map's box is refused at the parse and at the request.
    CHECK(!parse("roomexit 20000 0 0 stamp","stamp"));CHECK(!parse("roomexit 0 0 5000 stamp","stamp"));
    {World w;w.c.destination={0,-20000,0};w.refused();}
    // No destination: the event alone would leave the porter at the room's place, under the map.
    {World w;w.c.hasDestination=false;w.refused();CHECK(w.logs.find("no destination")!=std::string::npos);}
    {World w;CHECK(w.run());CHECK(w.calls==(std::vector<std::string>{"control","prepare","dispatch","clearStay"}));
        CHECK(w.logs.find("world arrival unknown")!=std::string::npos);
        const auto calls=w.calls;CHECK(!w.run());CHECK(w.calls==calls); // native acknowledgement refuses duplicates
    }
    {World w;w.c.enabled=false;w.refused();}{World w;w.c.thread=false;w.refused();}
    {World w;w.c.replay=1;w.refused();}{World w;w.c.replay=-1;w.refused();}{World w;w.c.replayPending=true;w.refused();}
    {World w;w.c.riding=true;w.refused();}{World w;w.c.arenaListed=true;w.refused();}
    for(auto b:{3,39})for(bool next:{false,true}){World w;(next?w.c.ui.next:w.c.ui.flags)&=~mod::ui::bit(b);w.refused();}
    {World w;w.c.ui.flagsKnown=false;w.refused();}{World w;w.c.ui.menuKnown=false;CHECK(w.run());}   // the room: no menu object read
    {World w;w.c.ui.page=0x1234;w.refused();}
    // Figures closed, both current and pending flags; no event/loading/game-over/cancel path is permitted.
    for(auto b:{0,2,6,12,13,15,17,18,19,20,22,24,26,28,29,30,37,41,42,43})for(bool next:{false,true}){
        World w;(next?w.c.ui.next:w.c.ui.flags)|=mod::ui::bit(b);w.refused();}
    for(auto rva:{Prepare,Dispatch,RoomHandler,ClearStay,uint64_t(0x33cb020)}){World w;w.put<uint8_t>(Base+rva,0xcc);w.refused();}
    for(auto address:{Base+FlowSlot,Base+MissionSlot,Mission+0x60,Mission+8,Flow+0x10,Nodes+8}){World w;w.put<uint64_t>(address,0);w.refused();}
    {World w;w.put<uint64_t>(Room,Base+RoomVtable+8);w.refused();}
    {World w;w.put<uint64_t>(Base+RoomVtable+0x48,Base+RoomHandler+1);w.refused();}
    {World w;w.put<uint64_t>(Room+0x80,Flow+8);w.refused();}
    {World w;w.put<uint64_t>(Flow+0x58,0);w.refused();}
    for(auto [a,v]:std::vector<std::pair<uint64_t,uint32_t>>{{Room+0x14,0},{Room+0x14,0x401},{Room+0x90,1},
        {Room+0xac,0},{Room+0xac,2},{Room+0xb4,0},{Room+0xb4,2}}){World w;w.put<uint32_t>(a,v);w.refused();}
    {World w;w.put<uint8_t>(Flow+0x8c,1);w.refused();}
    for(uint64_t head:{0x814f0,0x81500,0x81530}){
        for(int count:{-1,4097}){World w;w.put<int32_t>(Mission+head,count);w.refused();}
        World w;w.put<int32_t>(Mission+head,1);w.put<uint64_t>(Mission+head+8,0xd00000);
        w.put<uint64_t>(0xd00000,20610);w.refused();
    }
    for(auto a:{Base+PlayerSlot,Base+uint64_t(0x7bc7568),Player+0x70,WeakOwner+0x330,Porter+0x5370,ControlList+40}){
        World w;w.put<uint64_t>(a,0);w.refused();}
    // Every unreadable byte used by preflight must refuse before mutation.
    {World example;for(const auto& [a,v]:example.bytes){(void)v;World w;w.deny=a;w.refused();}}
    {World w;w.preparation=false;CHECK(!w.run());CHECK(w.calls==(std::vector<std::string>{"control","prepare"}));}
    {World w;w.ack=false;CHECK(!w.run());CHECK(w.calls==(std::vector<std::string>{"control","prepare","dispatch"}));}
    // No scene is re-listed in the room, while exit is pending, or while the new world is still loading.
    {World w;CHECK(!restoreGate(w.c).empty());w.c.ui.flags=w.c.ui.next=0;CHECK(!restoreGate(w.c).empty());
        w.c.world=true;CHECK(restoreGate(w.c).empty());
        w.c.ui.next=mod::ui::bit(22);CHECK(!restoreGate(w.c).empty());}
    // roomload: only from the settled room, with nothing of a held arena listed and the save system idle; a named save.
    {World w;CHECK(loadGate(w.c).empty());}
    {World w;w.c.world=true;w.c.ui.flags=w.c.ui.next=0;CHECK(!loadGate(w.c).empty());}                 // the world: not the room's load
    for(auto b:{3,39})for(bool next:{false,true}){World w;(next?w.c.ui.next:w.c.ui.flags)&=~mod::ui::bit(b);CHECK(!loadGate(w.c).empty());}
    {World w;w.c.arenaListed=true;CHECK(!loadGate(w.c).empty());}
    {World w;w.c.saving=true;CHECK(!loadGate(w.c).empty());}
    {World w;w.c.replay=1;CHECK(!loadGate(w.c).empty());}{World w;w.c.enabled=false;CHECK(!loadGate(w.c).empty());}
    {World w;w.c.ui.flags|=mod::ui::bit(22);CHECK(!loadGate(w.c).empty());}
    {const std::string st="run42";auto p=[&](const std::string& line){return parse(line+" "+st,st);};
        CHECK(p("roomload 406")&&p("roomload 406")->load==406&&!p("roomload 406")->state&&!p("roomload 406")->hasAt);
        CHECK(p("roomload 100")&&p("roomload 222")&&p("roomexit")&&p("roomexit")->load==-1);
        for(auto bad:{"roomload","roomload 6","roomload 306","roomload 423","roomload 99999","roomload -406","roomload 4x6","roomload 406 1","roomload 4.6"})CHECK(!p(bad));}
    // The room's facility: the one whose id the game recorded, never another construction.
    {World w;outside(w);auto s=w.sampler();auto f=roomFacility(s,Base);
        CHECK(f.recorded&&f.found&&f.id==77&&f.handle==0x12345&&f.object==ObjectB&&f.type==2&&f.area==101&&f.at==(Vec3{1001,201,51}));}
    {World w;outside(w);w.put<uint32_t>(Player+RoomFacilityId,0xffffffff);auto s=w.sampler();auto f=roomFacility(s,Base);CHECK(!f.recorded&&!f.found);}
    {World w;outside(w);w.put<uint32_t>(Player+RoomFacilityId,78);auto s=w.sampler();auto f=roomFacility(s,Base);CHECK(f.recorded&&!f.found);}
    {World w;outside(w);const Vec3 far{1e7,0,0};w.write(ObjectB+FacilityPosition,far.data(),24);auto s=w.sampler();CHECK(!roomFacility(s,Base).found);}
    for(int count:{0,-1,MaxFacilities+1}){World w;outside(w);w.put<int32_t>(Manager+FacilityCount,count);auto s=w.sampler();CHECK(!roomFacility(s,Base).found);}
    for(auto a:{Base+FacilityManagerSlot,Manager+FacilityArray,Objects+8,ObjectB+FacilityPosition+16,Player+RoomFacilityId}){
        World w;outside(w);w.deny=a;auto s=w.sampler();CHECK(!roomFacility(s,Base).found);}
    // The wake observer: the exact 0x2c57350 lookup (hash first, list only on a miss), the +0xa8 wake bit, and the
    // private-room mode (*(GF+0x10)+8) whose +0x14 bit 0 makes 0x3411c30 return without starting a flow.
    {World w;outside(w);w.put<uint32_t>(ObjectB+0xa8,WakeBit);w.put<uint32_t>(Room+ModeStateOffset,7);auto s=w.sampler();
        auto r=roomRecord(s,Base);
        CHECK(r.recorded&&r.found&&r.lookup==std::string("array")&&r.object==ObjectB);
        CHECK(r.flags_readable&&r.flags==WakeBit&&r.wake_bit);
        CHECK(r.mode_readable&&r.mode==Room&&r.mode_active==1&&r.mode1_active&&r.state_readable&&r.mode_state==7);}
    {World w;outside(w);w.put<uint32_t>(ObjectB+0xa8,0);auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.flags_readable&&!r.wake_bit);}                                   // a clear wake bit is observable
    {World w;outside(w);w.put<uint32_t>(Room+ModeActiveOffset,0);auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.mode_readable&&!r.mode1_active);}                                // mode 1 inactive: 0x3411c30 would start it
    {uint32_t id=77;CHECK(test_crc32(&id,sizeof id)==0x483a5ffcu);}                // zlib crc32(0, id=77, 4)
    {World w;outside(w);w.put<uint32_t>(ObjectA+FacilityId,77);hash_object(w,77,ObjectA);auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.found&&r.lookup==std::string("hash")&&r.object==ObjectA&&r.object_id_readable&&r.id_matches);}  // hash wins over the list
    {World w;outside(w);hash_object(w,77,ObjectA);auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.found&&r.object_id_readable&&!r.id_matches);}                    // a hash value that names a different object is reported
    {World w;outside(w);hash_object(w,77,ObjectA);w.deny=ObjectA+FacilityId;auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.found&&!r.object_id_readable&&!r.id_matches);}
    {World w;outside(w);hash_object(w,77,ObjectA);w.deny=Manager+HashMaskOffset;auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.recorded&&!r.hash_readable&&!r.found&&r.lookup==std::string("none"));}
    {   // A probe: the home bucket holds another key's word, so the exact loop must advance to the next bucket.
        World w;outside(w);w.put<uint32_t>(ObjectA+FacilityId,77);
        const uint32_t id77=77,capacity=8,mask=capacity-1,hash=test_crc32(&id77,sizeof id77)|0x80000000u;
        w.put<uint64_t>(Manager+HashTableOffset,HashTable);w.put<uint32_t>(Manager+HashMaskOffset,capacity);
        for(uint32_t i=0;i<capacity;++i)w.put<uint32_t>(HashTable+i*HashStride,0);
        const uint32_t at=hash&mask;
        w.put<uint32_t>(HashTable+at*HashStride,(hash^0x10u));                       // same home, different key word
        w.put<uint32_t>(HashTable+at*HashStride+8,5);
        w.put<uint32_t>(HashTable+((at+1)&mask)*HashStride,hash);
        w.put<uint32_t>(HashTable+((at+1)&mask)*HashStride+8,77);
        w.put<uint64_t>(HashTable+((at+1)&mask)*HashStride+HashValueOffset,ObjectA);
        auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.found&&r.lookup==std::string("hash")&&r.object==ObjectA&&r.id_matches);
    }
    {World w;outside(w);hash_object(w,77,0,true);auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.lookup==std::string("hash")&&!r.found);}                        // a zero hash value does NOT fall back
    {World w;outside(w);w.deny=ObjectB+0xa8;auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.found&&!r.flags_readable&&!r.wake_bit);}                        // unreadable flags are never a wake bit
    {World w;outside(w);w.put<uint32_t>(Player+RoomFacilityId,0xffffffff);auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(!r.recorded&&!r.found&&r.lookup==std::string("none"));}
    {World w;outside(w);w.put<int32_t>(Manager+FacilityCount,0);auto s=w.sampler();auto r=roomRecord(s,Base);
        CHECK(r.recorded&&!r.found);}
    // The look the landing waits on: the game's own three conditions.
    {World w;outside(w);auto s=w.sampler();auto l=landLook(s,Base);CHECK(l.readable&&!l.room&&!l.busy&&l.loaded);}
    {World w;outside(w);w.put<uint64_t>(Flow+0x58,mod::ui::bit(25));auto s=w.sampler();auto l=landLook(s,Base);CHECK(l.readable&&l.room);}
    {World w;outside(w);w.put<uint8_t>(Player+PlayerBusy,4);auto s=w.sampler();auto l=landLook(s,Base);CHECK(l.readable&&l.busy);}
    {World w;outside(w);w.put<uint8_t>(Player+PlayerBusy,0xfb);auto s=w.sampler();CHECK(!landLook(s,Base).busy);}
    {World w;outside(w);w.put<uint8_t>(KidB+TreeState,2);auto s=w.sampler();auto l=landLook(s,Base);CHECK(l.readable&&!l.loaded);}
    {World w;outside(w);w.put<uint8_t>(Root+TreeState,1);auto s=w.sampler();auto l=landLook(s,Base);CHECK(l.readable&&!l.loaded);}
    for(auto a:{Base+SceneSlot,Scene+0x28,Holder+0x38,SceneData,Root+TreeState,Kids+8,KidB+TreeChildren,Player+PlayerBusy,Flow+0x58}){
        World w;outside(w);w.deny=a;auto s=w.sampler();CHECK(!landLook(s,Base).readable);}
    {World w;outside(w);w.put<int32_t>(Root+TreeChildren,-1);auto s=w.sampler();CHECK(!landLook(s,Base).readable);}
    {World w;outside(w);w.put<uint64_t>(Kids+8,Root);auto s=w.sampler();CHECK(!landLook(s,Base).readable);}   // a cycle ends at the depth bound
    // The landing: waits on each condition, fires once, reports once, expires.
    {using S=Landing::Step;LandLook ok;ok.readable=true;ok.room=ok.busy=false;ok.loaded=true;
        mod::ui::State world;world.flagsKnown=true;world.flags=world.next=mod::ui::bit(35);
        Landing none;CHECK(!none.on()&&none.step(ok,world,5)==S::Off);
        auto armed=[&]{Landing l;l.arm({1,2,3},1000);return l;};
        {auto l=armed();auto look=ok;look.room=true;CHECK(l.step(look,world,1100)==S::Wait);CHECK(l.step(ok,world,1200)==S::Fire);}
        {auto l=armed();auto look=ok;look.busy=true;CHECK(l.step(look,world,1100)==S::Wait);}
        {auto l=armed();auto look=ok;look.loaded=false;CHECK(l.step(look,world,1100)==S::Wait);}
        {auto l=armed();auto look=ok;look.readable=false;CHECK(l.step(look,world,1100)==S::Wait);}
        for(auto b:{3,39,22,29,12,41,13,42,43})for(bool next:{false,true}){auto l=armed();auto u=world;(next?u.next:u.flags)|=mod::ui::bit(b);
            CHECK(l.step(ok,u,1100)==S::Wait);}
        {auto l=armed();auto u=world;u.flagsKnown=false;CHECK(l.step(ok,u,1100)==S::Wait);}
        {auto l=armed();CHECK(l.on()&&l.at()==(Vec3{1,2,3}));CHECK(l.step(ok,world,1100)==S::Fire);
            CHECK(l.on());CHECK(l.step(ok,world,1200)==S::Wait);                       // never a second teleport
            auto loading=world;loading.flags|=mod::ui::bit(22);
            CHECK(l.step(ok,loading,1100+LandReportMs)==S::Wait);                      // the report waits for a load to end
            CHECK(l.step(ok,world,1100+LandReportMs+50)==S::Report);CHECK(!l.on());CHECK(l.step(ok,world,1100+LandReportMs+60)==S::Off);}
        {auto l=armed();auto look=ok;look.room=true;CHECK(l.step(look,world,1000+LandWaitMs-1)==S::Wait);
            CHECK(l.step(look,world,1000+LandWaitMs)==S::Expired);CHECK(!l.on());CHECK(l.step(ok,world,1000+LandWaitMs+1)==S::Off);}
        {auto l=armed();l.stop();CHECK(!l.on()&&l.step(ok,world,1100)==S::Off);}
    }
    // The report: at the place and on the ground, away from it, or hanging above it (live re5: 382 m above the asked height).
    {auto a=arrival({1145,295,165},{1145.5,295,165.4});CHECK(a.near&&!a.lifted);CHECK(describe(a,{1145.5,295,165.4}).find(": at the destination")!=std::string::npos);}
    {auto a=arrival({1145,295,165},{1145,295,547});CHECK(a.near&&a.lifted);CHECK(describe(a,{1145,295,547}).find("NOT on the ground")!=std::string::npos);}
    {auto a=arrival({1145,295,165},{-475,261,-15});CHECK(!a.near);CHECK(describe(a,{-475,261,-15}).find("NOT at the destination")!=std::string::npos);}
    // roomexit_state: reads only, names the destination, survives unreadable memory.
    {World w;outside(w);const Vec3 at{-475,261,-15};w.write(WeakOwner+0xc8,at.data(),24);w.put<uint8_t>(WeakOwner+0x322,1);w.put<int32_t>(Porter+0x54b8,5);
        w.put<uint32_t>(ObjectB+0xa8,WakeBit);w.put<uint32_t>(Room+ModeStateOffset,0);
        auto s=w.sampler();std::string out;const auto before=w.bytes;
        state(s,Base,w.c.ui,[&](const std::string& row){out+=row;});
        CHECK(w.bytes==before&&w.calls.empty());
        CHECK(out.find("id (P+0xfeb0) 0x4d")!=std::string::npos&&out.find("at 1001.0,201.0,51.0")!=std::string::npos);
        CHECK(out.find("at -475.0,261.0,-15.0")!=std::string::npos&&out.find("control state index (+0x54b8) 0x5")!=std::string::npos);
        CHECK(out.find("room/terminal flag (entity+0x322) 0x1")!=std::string::npos&&out.find("the landing would fire")!=std::string::npos);
        CHECK(out.find("ROOMEXIT state room record: id (P+0xfeb0) 0x4d, lookup array, object 0x1310000 (id 0x4d), flags (+0xa8) 0x2, wake bit 1, private-room mode (GF+0x10[1]) 0x700000, active 0x1")!=std::string::npos);}
    {World w;w.bytes.clear();auto s=w.sampler();std::string out;state(s,Base,w.c.ui,[&](const std::string& row){out+=row;});
        CHECK(out.find("?")!=std::string::npos&&out.find("none recorded")!=std::string::npos&&out.find("state unreadable")!=std::string::npos);}
    // Xbox build: prepare, dispatch and clear-Stay are inlined there, so the helpers and the inline bytes are pinned where they are.
    {
        namespace fx=mod::fakexbox;
        const std::vector<int16_t> ready{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1};
        const std::vector<int16_t> queued{0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40};
        const std::vector<int16_t> clearer{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x20};
        const std::vector<int16_t> handler{0x48,0x83,0xec,0x38,0x48,0x8b,0x81,0x80,0,0,0,0x4c,0x8b,0xda};
        const std::vector<int16_t> replay{0x48,0x81,0xf9,0xa0,0x50,0,0,0x77,0x47,0x0f,0x84,0x82,0,0,0};
        const std::vector<int16_t> inlined{0x80,0x78,0x4f,0x00,0x74,0x04,0xc6,0x40,0x4f,0x00,0xc6,0x40,0x4e,0x01};
        auto lay=[&](fx::Image& im){
            im.bytes(0x398e540,ready);im.bytes(0x398e460,queued);im.bytes(0x2f1a570,clearer);im.bytes(0x39df820,handler);
            im.bytes(0x3965e40,replay);im.bytes(0x39d3434,inlined);};
        auto sites=[]{return std::vector<fx::Site>{{0x2dd0040,0x2f1a570,0x20},{0x33c4ac0,0x398e540,0x20},{0x33c4bc0,0x398e460,0x20},
            {RoomHandler,0x39df820,0x20},{0x33cb020,0x3965e40,0x20}};};
        {fx::Image im(sites());lay(im);CHECK(nativeSignaturesOk(im.sampler,im.sampler.base));}
        {fx::Image im(sites());lay(im);im.mem[0x39d3434]=0xcc;CHECK(!nativeSignaturesOk(im.sampler,im.sampler.base));}   // the prepare inline
        {fx::Image im(sites());lay(im);im.mem[0x398e460+2]^=1;CHECK(!nativeSignaturesOk(im.sampler,im.sampler.base));}
        {fx::Image im(sites());lay(im);im.mem[0x398e540+2]^=1;CHECK(!nativeSignaturesOk(im.sampler,im.sampler.base));}
        {fx::Image im(sites());lay(im);im.mem[0x2f1a570+2]^=1;CHECK(!nativeSignaturesOk(im.sampler,im.sampler.base));}
        {fx::Image im(sites());lay(im);im.mem[0x39df820+2]^=1;CHECK(!nativeSignaturesOk(im.sampler,im.sampler.base));}
        {fx::Image im(sites());lay(im);im.mem[0x3965e40+2]^=1;CHECK(!nativeSignaturesOk(im.sampler,im.sampler.base));}
        // The pinned build's own function bytes are not what that build holds.
        {fx::Image im(sites());lay(im);im.bytes(0x39df820,{0x48,0x83,0xec,0x48,0x48,0x8b,0x81,0x80,0,0,0,0x48,0x85,0xc0});CHECK(!nativeSignaturesOk(im.sampler,im.sampler.base));}
        // The inlined prepare's writes and the dispatch helper chosen by the event's delivery byte.
        uint8_t flow[0x60]{};flow[0x4f]=1;xboxPrepare(flow,true);CHECK(flow[0x4e]==1&&flow[0x4f]==0);
        bool threw=false;try{xboxPrepare(flow,false);}catch(const std::runtime_error&){threw=true;}CHECK(threw);
        Event e;e.delivery=0;CHECK(!xboxEventQueued(&e));e.delivery=1;CHECK(!xboxEventQueued(&e));e.delivery=2;CHECK(xboxEventQueued(&e));
    }
    if(failures)return 1;
    std::puts("roomexit: native event layout, preparation/dispatch/ack ordering, refusal gates, destination, facility, landing, state, world restore gate and room load gate passed");
}
