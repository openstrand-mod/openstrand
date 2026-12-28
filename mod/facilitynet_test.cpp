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
    void level(uint32_t at,uint8_t to){mem.put(Table+at*EntrySize+EntryLevel,to);}
    uint8_t level(uint32_t at){return mem.get<uint8_t>(Table+at*EntrySize+EntryLevel);}
    uint8_t state(uint32_t at){return mem.get<uint8_t>(Table+at*EntrySize+EntryState);}
    // The game's setter: writes any state it is given, up or down, unless the entry is fixed.
    Setter setter(){return [this](uint64_t m,int32_t unit,uint8_t to){
        ++calls;CHECK(m==manager);
        for(uint32_t i=0;i<Capacity;++i){const uint64_t e=Table+i*EntrySize;
            if(mem.get<uint32_t>(e+EntryHash)&&mem.get<int32_t>(e+EntryUnit)==unit&&!mem.get<uint8_t>(e+EntryFixed))mem.put(e+EntryState,to);}};}
    // Its level setter: any level it is given.
    Setter leveller(){return [this](uint64_t m,int32_t unit,uint8_t to){
        ++calls;CHECK(m==manager);
        for(uint32_t i=0;i<Capacity;++i)if(mem.get<uint32_t>(Table+i*EntrySize+EntryHash)&&mem.get<int32_t>(Table+i*EntrySize+EntryUnit)==unit)level(i,to);};}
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
    // the level: raised on a connected place only, never lowered, in the list after the state
    { World w;w.add(2,202,Bridges);w.add(3,203,NotConnected);w.add(4,204,Uca,Heap+0x2000);
      auto r=raiseLevel(w.s,202,1,w.leveller());CHECK(r.done&&r.why.empty()&&r.before==0&&r.after==1&&w.level(2)==1&&w.state(2)==Bridges&&w.calls==1);
      CHECK(lab(w.s,"")=="FACILITY list: 202=2/1 203=1 204=3f"&&places(w.s)[0].level==1);
      w.level(2,3);r=raiseLevel(w.s,202,2,w.leveller());CHECK(r.done&&w.level(2)==3&&w.calls==1);
      for(int32_t unit:{201,203,204}){r=raiseLevel(w.s,unit,1,w.leveller());CHECK(!r.done&&!r.why.empty());}
      for(int to:{0,6,200}){r=raiseLevel(w.s,202,uint8_t(to),w.leveller());CHECK(!r.done&&!r.why.empty());}
      CHECK(w.calls==1&&lab(w.s,"level 202").find("usage")!=std::string::npos);
      r=raiseLevel(w.s,202,4,[](uint64_t,int32_t,uint8_t){});CHECK(!r.done&&r.after==3); }
    // the player's stars at a household: by its name, held to 0..5; no record or nothing readable: none
    { testsup::FlatMemory mem{Heap,0x4000};const uint64_t residents=Heap+0x40,records=Heap+0x100,data=Heap+0x1000,house=Heap+0x2000;
      constexpr uint64_t Image=0x140000000;uint64_t root=residents;
      mod::discovery::Sampler s([&](uint64_t a,void* o,size_t n){if(a==Image+Residents&&n==8){std::memcpy(o,&root,8);return true;}return mem.read(a,o,n);},Image);
      mem.put(residents+ResidentsRecords,records);mem.put(records+RecordsData,data);mem.put<uint32_t>(records+RecordsCapacity,8);
      const auto add=[&](uint32_t at,uint32_t hash,uint32_t name,int32_t v){mem.put(data+at*RecordSize+RecordHash,hash);mem.put(data+at*RecordSize+RecordName,name);mem.put(data+at*RecordSize+RecordStars,v);};
      add(1,0,0x748fa7a0,4);add(3,0x80000003,0x748fa7a0,1);add(5,0x80000005,0x1234,77);add(6,0x80000006,0x99,-2);
      const auto at=[&](uint32_t name){mem.put(house+HouseholdName,name);return stars(s,house);};
      CHECK(at(0x748fa7a0)==uint8_t(1)&&at(0x1234)==uint8_t(5)&&at(0x99)==uint8_t(0)&&!at(0x77)&&!stars(s,0));
      mem.put<uint32_t>(records+RecordsCapacity,CapacityMax+1);CHECK(!at(0x748fa7a0));mem.put<uint32_t>(records+RecordsCapacity,8);
      root=0;CHECK(!at(0x748fa7a0));
      // the fact that limits them, and raising it
      CHECK(!limitOf(s,house)&&!limitOf(s,0));const uint64_t fact=Heap+0x2100;
      mem.put(house+HouseholdLimit,fact);mem.put<uint64_t>(fact+FactGuid,0x1122334455667788);mem.put<int32_t>(fact+FactDefault,2);
      const auto l=limitOf(s,house);CHECK(l&&l->fact==fact&&l->guid[0]==0x88&&l->guid[7]==0x11&&l->least==2);
      if(l){int64_t v=2;unsigned sets=0;
        const ReadFact get=[&](const Limit&)->std::optional<int64_t>{return v;};const SetFact set=[&](const Limit& x,int32_t to){CHECK(x.fact==fact);++sets;v=to;return true;};
        auto r=raiseLimit(*l,4,get,set);CHECK(r.done&&r.before==2&&r.after==4&&sets==1&&v==4);
        r=raiseLimit(*l,3,get,set);CHECK(r.done&&sets==1&&v==4);
        for(int to:{0,6})CHECK(!raiseLimit(*l,uint8_t(to),get,set).done);
        CHECK(sets==1&&!raiseLimit(*l,5,get,[](const Limit&,int32_t){return true;}).done&&!raiseLimit(*l,5,get,[](const Limit&,int32_t){return false;}).done);
        CHECK(!raiseLimit(*l,5,[](const Limit&){return std::optional<int64_t>();},set).done&&sets==1);} }
    // a table that is not one: refused, never guessed
    { World w;w.add(2,202,NotConnected);w.mem.put<uint32_t>(w.manager+TableCount,2);CHECK(!raise(w.s,202,Bridges,w.setter()).done&&w.calls==0);
      w.mem.put<uint32_t>(w.manager+TableCount,1);w.mem.put<uint32_t>(w.manager+TableCapacity,CapacityMax+1);CHECK(!raise(w.s,202,Bridges,w.setter()).done);
      w.mem.put<uint32_t>(w.manager+TableCapacity,Capacity);w.mem.deny(Table+0x80,8);CHECK(!raise(w.s,202,Bridges,w.setter()).done);
      w.manager=0;CHECK(lab(w.s,"list").find("refused")!=std::string::npos&&w.calls==0); }
    // the functions' bytes: this build's pass, any other are refused by name
    for(size_t broken=0;broken<=pinTable().size();++broken){   // the last round: none
      const uint64_t base=broken<pinTable().size()?0x180000000+broken*0x10000000:0x140000000;
      auto s=mod::discovery::Sampler([=](uint64_t a,void* o,size_t n){
            for(size_t i=0;i<n;++i){bool in=false;
                for(size_t k=0;k<pinTable().size();++k){const auto& p=pinTable()[k];const uint64_t d=a+i-base-p.rva;
                    if(d<p.bytes.size()){in=true;static_cast<uint8_t*>(o)[i]=uint8_t((p.bytes[d]<0?0x5a:p.bytes[d])^(k==broken&&d==2?0x40:0));}}
                if(!in)return false;}
            return true;},base);
      s.sections={{base+0x1000,0x4000000,true}};
      if(broken==pinTable().size())CHECK(verify(s).empty()&&lab(s,"verify")=="FACILITY verify: ok");
      else CHECK(verify(s).find(pinTable()[broken].name)!=std::string::npos); }
    if(failures)return 1;
    std::puts("facility connection checks passed");
}
