// A facility's connection (facilitynet.h) over a fake manager laid out as the game's: reading the table, raising a state and
// never lowering one, the setter's bytes. Every protection has a MUTANT_FACILITY_* build of facilitynet.cpp that must fail it.
#include "facilitynet.h"
#include "../common/test_support.h"
using namespace mod::facilitynet;
namespace {
constexpr uint64_t Heap=0x200000000,Table=Heap+0x1000;
constexpr uint32_t Capacity=8;
struct World {
    testsup::FlatMemory mem{Heap,0x4000};
    uint64_t manager=Heap+0x100;
    static constexpr uint64_t Image=0x140000000;
    mod::discovery::Sampler s;
    unsigned calls=0;
    World():s([this](uint64_t a,void* o,size_t n){
            if(a==Image+Manager&&n==8){std::memcpy(o,&manager,8);return true;}
            return mem.read(a,o,n);},Image){
        mem.put<uint64_t>(manager+TableData,Table);mem.put<uint32_t>(manager+TableCapacity,Capacity);
    }
    void add(uint32_t at,int32_t unit,uint8_t state,uint64_t follows=0,uint8_t fixed=0){
        const uint64_t e=Table+at*EntrySize;
        mem.put<uint32_t>(e+EntryHash,0x80000000u|at);mem.put(e+EntryUnit,unit);mem.put(e+EntryState,state);mem.put(e+EntryFollows,follows);mem.put(e+EntryFixed,fixed);
        mem.put<uint32_t>(manager+TableCount,mem.get<uint32_t>(manager+TableCount)+1);
    }
    uint8_t state(uint32_t at){return mem.get<uint8_t>(Table+at*EntrySize+EntryState);}
    // The game's setter: writes any state it is given, up or down, unless the entry is fixed.
    Setter setter(){return [this](uint64_t m,int32_t unit,uint8_t to){
        ++calls;CHECK(m==manager);
        for(uint32_t i=0;i<Capacity;++i){const uint64_t e=Table+i*EntrySize;
            if(mem.get<uint32_t>(e+EntryHash)&&mem.get<int32_t>(e+EntryUnit)==unit&&!mem.get<uint8_t>(e+EntryFixed))mem.put(e+EntryState,to);}};}
};
}
int main(){
    { World w;w.add(5,202,NotConnected);w.add(1,201,Bridges);w.add(6,-1,Uca,Heap+0x2000);
      const auto v=places(w.s);
      CHECK(v.size()==3&&v[0].unit==-1&&v[1].unit==201&&v[2].unit==202);
      CHECK(v[0].follows&&!v[1].follows&&v[1].state==Bridges&&v[2].state==NotConnected);
      CHECK(find(v,202)&&!find(v,203));
      CHECK(lab(w.s,"")=="FACILITY list: -1=3f 201=2 202=1"&&lab(w.s,"list")==lab(w.s,""));
      CHECK(lab(w.s,"bogus").find("usage")!=std::string::npos&&lab(w.s,"raise 202").find("usage")!=std::string::npos); }
    // raised, once, and read back
    { World w;w.add(5,202,NotConnected);
      auto r=raise(w.s,202,Bridges,w.setter());CHECK(r.done&&r.why.empty()&&r.before==NotConnected&&r.after==Bridges&&w.state(5)==Bridges&&w.calls==1);
      r=raise(w.s,202,Bridges,w.setter());CHECK(r.done&&r.why=="already Bridges"&&w.calls==1); }
    // never lowered
    { World w;w.add(2,202,Uca);const auto r=raise(w.s,202,Bridges,w.setter());CHECK(r.done&&w.calls==0&&w.state(2)==Uca&&r.after==Uca); }
    // unknown places and states, places that follow another or are kept fixed: the game is not called
    { World w;w.add(2,202,NotConnected);w.add(3,203,NotConnected,Heap+0x2000);w.add(4,204,NotConnected,0,1);
      for(int32_t unit:{201,203,204}){const auto r=raise(w.s,unit,Bridges,w.setter());CHECK(!r.done&&!r.why.empty());}
      for(int to:{0,4,200}){const auto r=raise(w.s,202,uint8_t(to),w.setter());CHECK(!r.done&&!r.why.empty());}
      CHECK(w.calls==0&&w.state(2)==NotConnected); }
    // the game did not take it
    { World w;w.add(2,202,NotConnected);const auto r=raise(w.s,202,Bridges,[](uint64_t,int32_t,uint8_t){});CHECK(!r.done&&!r.why.empty()&&r.after==NotConnected); }
    // a table that is not one: refused, never guessed
    { World w;w.add(2,202,NotConnected);w.mem.put<uint32_t>(w.manager+TableCount,2);CHECK(!raise(w.s,202,Bridges,w.setter()).done&&w.calls==0);
      w.mem.put<uint32_t>(w.manager+TableCount,1);w.mem.put<uint32_t>(w.manager+TableCapacity,CapacityMax+1);CHECK(!raise(w.s,202,Bridges,w.setter()).done);
      w.mem.put<uint32_t>(w.manager+TableCapacity,Capacity);w.mem.deny(Table+0x80,8);CHECK(!raise(w.s,202,Bridges,w.setter()).done);
      w.manager=0;CHECK(lab(w.s,"list").find("refused")!=std::string::npos&&w.calls==0); }
    // the setter's bytes: this build's pass, any other are refused by name
    { const auto image=[](uint64_t base,size_t flip){return mod::discovery::Sampler([=](uint64_t a,void* o,size_t n){
            const auto& p=pinTable()[0];
            for(size_t i=0;i<n;++i){const uint64_t k=a+i-base-p.rva;if(k>=p.bytes.size())return false;
                static_cast<uint8_t*>(o)[i]=uint8_t((p.bytes[k]<0?0x5a:p.bytes[k])^(k==flip?0x40:0));}
            return true;},base);};
      auto good=image(0x140000000,9999);good.sections={{0x140001000,0x4000000,true}};
      auto bad=image(0x180000000,2);bad.sections={{0x180001000,0x4000000,true}};
      CHECK(verify(good).empty()&&lab(good,"verify")=="FACILITY verify: ok");
      CHECK(verify(bad).find("facility state setter")!=std::string::npos); }
    if(failures)return 1;
    std::puts("facility connection checks passed");
}
