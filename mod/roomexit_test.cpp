// The actual roomexit transaction over fake memory. No game or native Windows callbacks.
#include "roomexit.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include <algorithm>
using namespace mod::roomexit;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"roomexit oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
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
        put<uint64_t>(PlayerList,Player);put<int32_t>(Player+0x88,0);put<uint64_t>(Player+0x70,WeakOwner);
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
}
int main(){
    CHECK(parse("roomexit stamp\n","stamp"));CHECK(!parse("roomexit 1 stamp","stamp"));
    CHECK(!parse("roomexit other","stamp"));CHECK(!parse("roomexit stamp extra","stamp"));CHECK(!parse("roomexit",""));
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
    if(failures)return 1;
    std::puts("roomexit: native event layout, preparation/dispatch/ack ordering, refusal gates and world restore gate passed");
}
