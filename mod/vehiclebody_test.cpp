#include "vehiclebody.h"
#include "fakexbox.h"
#include <cstdio>
#include <cstring>
#include <limits>
#include "../common/test_support.h"
using namespace mod;
using namespace vehiclebody;
using Memory=testsup::Memory;
struct Fake {
    static constexpr uint64_t B=0x10000000,M=0x20000000,U=0x20001000,A=0x20002000,R=0x20003000,H=0x20004000,O=0x20005000,D=0x20006000,E=0x20007000,
                              Body=0x20008000,Array=0x2000a000,Id=0x2000b008,Flow=0x2000c000,State=0x2000d000;
    Memory mem;discovery::Sampler sampler;parked::Vehicle v;parked::UnitActor actor;Calls calls;unsigned made=0,resolved=0,promoted=0;bool makeBody=true;uint16_t scene=200;
    std::vector<std::string> logs;
    explicit Fake(uint8_t kind=2):sampler([this](uint64_t a,void* p,size_t n){return mem.read(a,p,n);},B){
        v.id="ydebug-test";v.kind=kind;v.at.position={1,2,3};actor={A,0,v.at.position,0x20001000,0,v.id};
        for(auto a:{M,U,A,R,H,O,D,E,Body,Array,Id-8,Flow,State})mem.zero(a,0x1000);
        for(auto& f:fingerprints())for(size_t i=0;i<f.bytes.size();++i)mem.bytes[B+f.rva+i]=f.bytes[i];
        const auto ut=B+(kind==1?0x3e261c0:0x3e26b98),at=B+(kind==1?0x3e26070:0x3e26a48);
        mem.put(B+0x7bfecc0,M);mem.put(M+(kind==1?0x40:0x38),U);mem.put(U,ut);mem.put(A,at);mem.put(A+0x10,U);
        mem.put(at+0x100,B+0x2f72cc0);mem.put(at+0x148,B+(kind==1?0x2f6c740:0x2f6c780));mem.put(ut+0xc0,B+0x22f71e0);mem.put(ut+0x118,B+0x22f72d0);
        mem.put<uint32_t>(U+0x40,1);mem.put(U+0x48,Array);mem.put(Array,A);mem.put<uint8_t>(A+0x20,1);mem.put(A+0x198,actor.flags);
        mem.put(A+0x1b8,Id);mem.put<uint32_t>(Id-8,v.id.size());for(size_t i=0;i<v.id.size();++i)mem.put<uint8_t>(Id+i,v.id[i]);
        for(size_t i=0;i<3;++i)mem.put(A+0x28+8*i,v.at.position[i]);
        // Reproduce the native spawn record, alongside vb2's observed source 0x20001000, LOD 0, null body.
        // These record fields are statically recovered expectations; vb2 did not log their live values.
        mem.put<uint32_t>(A+8,0x1234);mem.put(A+0x140,State);mem.put<uint8_t>(State,kind==1?4:3);
        mem.put<uint32_t>(State+8,kind==1?12:266);mem.put<uint32_t>(State+0x38,0x1234);
        for(size_t i=0;i<0x3c;++i)mem.bytes[State+0x40+i]=mem.bytes[A+0x28+i];
        mem.put<uint8_t>(State+0x88,kind==1?0x20:0);mem.put<uint32_t>(State+0x8c,4);
        mem.put<uint32_t>(A+0x158,0x1fffff);mem.put<uint16_t>(A+0x1a4,scene);
        mem.put(U+0x80,R);mem.put(R+0x38,H);mem.put(H,O);mem.put<uint64_t>(H+8,1ull<<59);mem.put(O+0x20,D);mem.put(D+0x38,E);
        mem.put(E,B+(kind==1?0x3e246b8:0x3e266b8));mem.put(B+0x7be6318,Flow);
        calls.resolve=[this](uint64_t ref){CHECK(ref==R+0x38);++resolved;return D;};
        calls.scene=[this](uint64_t f){CHECK(f==Flow);return scene;};
        calls.create=[this,kind](uint64_t a){CHECK(a==A);++made;if(!makeBody)return;
            mem.put(A+0x68,Body+0x20);mem.put(Body,B+(kind==1?0x3e25db8:0x3e26790));mem.put(Body+0x8a8,A);mem.put(Body+0x898,A+0xb0);};
        calls.promote=[this](uint64_t a){CHECK(a==A&&made==1&&makeBody);++promoted;mem.put<uint32_t>(A+0x24,2);};
    }
    std::string run(){return promote(sampler,v,actor,calls,[this](const std::string& s){logs.push_back(s);});}
};
static void nativeSequence(){
    for(uint8_t k:{1,2}){Fake f(k);CHECK(f.run().empty()&&f.made==1&&f.promoted==1&&f.resolved==1);CHECK(f.logs.size()==7&&f.logs.back().find("typed body/back-links yes")!=std::string::npos);
        CHECK(!f.logs.empty()&&f.logs.front()=="preconditions: locator actor+0x18=0x0, state actor+0x140=0x2000d000, parking actor+0x148=0x0, attachments count actor+0x160=0x0, attachment id actor+0x158=0x1fffff, release pending (mask 0x8) actor+0x19e=0x0");}
    // Every changed instruction fingerprint refuses before a native call.
    for(auto& fp:fingerprints()){Fake f;f.mem.bytes[Fake::B+fp.rva]^=1;CHECK(!f.run().empty()&&f.made==0&&f.resolved==0);}
    // Wrong class, owner, pool membership, and each indirect slot in the recovered chain.
    for(int i=0;i<8;++i){Fake f;switch(i){
        case 0:f.mem.put(Fake::U,uint64_t(0));break;case 1:f.mem.put(Fake::A,uint64_t(0));break;case 2:f.mem.put(Fake::A+0x10,Fake::M);break;
        case 3:f.mem.put(Fake::B+0x3e26a48+0x100,Fake::B+1);break;case 4:f.mem.put(Fake::B+0x3e26a48+0x148,Fake::B+1);break;
        case 5:f.mem.put(Fake::B+0x3e26b98+0xc0,Fake::B+1);break;case 6:f.mem.put(Fake::B+0x3e26b98+0x118,Fake::B+1);break;
        case 7:f.mem.put(Fake::Array,Fake::M);break;}
        CHECK(!f.run().empty()&&f.made==0);}
    for(int i=0;i<8;++i){Fake f;switch(i){
        case 0:f.v.id="other";break;case 1:f.mem.put<uint8_t>(Fake::A+0x20,0);break;case 2:f.mem.put(Fake::A+0x68,Fake::Body+0x20);break;
        case 3:f.mem.put<uint32_t>(Fake::A+0x24,2);break;case 4:f.mem.put<uint32_t>(Fake::A+0x198,0x80001000);break;
        case 5:f.mem.put<uint32_t>(Fake::A+0x198,0x1800);break;case 6:f.mem.put<uint32_t>(Fake::A+0x198,0x1000|(7<<22));break;
        case 7:f.mem.put<uint32_t>(Fake::A+0x198,0);break;}
        CHECK(!f.run().empty()&&f.made==0);}
    for(auto offset:{0x18,0x140,0x148,0x160,0x158,0x19e}){Fake f;
        if(offset==0x19e)f.mem.put<uint8_t>(Fake::A+offset,8);else f.mem.put<uint32_t>(Fake::A+offset,1);
        CHECK(!f.run().empty()&&f.made==0);}
    // Report every active refusal, including high pointer bits and the full raw release byte.
    {Fake f;f.mem.put<uint64_t>(Fake::A+0x18,0x123456780000ull);f.mem.put<uint64_t>(Fake::A+0x148,0x234567890000ull);
        f.mem.put<uint32_t>(Fake::A+0x160,2);f.mem.put<uint32_t>(Fake::A+0x158,0x12345);f.mem.put<uint8_t>(Fake::A+0x19e,0x48);
        f.mem.put<uint32_t>(Fake::State+0x8c,0);const auto why=f.run();CHECK(f.made==0&&f.resolved==0);
        for(auto text:{"locator actor+0x18=0x123456780000","state actor+0x140=0x2000d000", "pending mask state+0x8c=0x0",
                      "parking actor+0x148=0x234567890000","attachments count actor+0x160=0x2","attachment id actor+0x158=0x12345",
                      "release pending (mask 0x8) actor+0x19e=0x48"})CHECK(why.find(text)!=std::string::npos);}
    // Only the initialized, unbound, matching pending record is eligible. Never accept arbitrary saved state.
    for(uint8_t k:{1,2})for(int i=0;i<13;++i){Fake f(k);switch(i){
        case 0:f.mem.put<uint64_t>(Fake::A+0x140,0);break;
        case 1:f.mem.put<uint8_t>(Fake::State,k==1?3:4);break;
        case 2:f.mem.put<uint32_t>(Fake::State+8,999);break;
        case 3:f.mem.put<uint32_t>(Fake::State+0xc,1);break;
        case 4:f.mem.put(Fake::State+0x20,Fake::Body+0x20);break;
        case 5:f.mem.put<uint32_t>(Fake::State+0x38,0x5678);break;
        case 6:f.mem.put<uint8_t>(Fake::State+0x88,4);break;
        case 7:f.mem.put<uint32_t>(Fake::State+0x8c,0);break;
        case 8:f.mem.put<uint32_t>(Fake::State+0x8c,12);break;
        case 9:f.mem.put(Fake::State+0x40,100.);break;
        case 10:f.mem.put<uint8_t>(Fake::State+0x58,1);break;
        case 11:f.mem.deny(Fake::State+0xc7,1);break;
        case 12:f.mem.put(Fake::A+0x140,Fake::State+1);break;}
        CHECK(!f.run().empty()&&f.made==0&&f.resolved==0);}
    {Fake f(1);f.mem.put<uint32_t>(Fake::A+0x198,0x20001000|(8u<<22));f.mem.put<uint32_t>(Fake::State+8,44);
        f.mem.put<uint8_t>(Fake::State+0x88,0x28);CHECK(f.run().empty()&&f.made==1&&f.promoted==1);}
    // Move the pending record as well, so the independent request-distance check must refuse.
    for(double x:{100.,std::numeric_limits<double>::quiet_NaN()}){Fake f;f.mem.put(Fake::A+0x28,x);f.mem.put(Fake::State+0x40,x);CHECK(!f.run().empty()&&f.made==0);}
    for(int i=0;i<7;++i){Fake f;switch(i){
        case 0:f.mem.put<uint64_t>(Fake::H+8,0);break;case 1:f.mem.put(Fake::E,Fake::B+1);break;
        case 2:f.mem.put<uint64_t>(Fake::U+0x80,0);break;case 3:f.mem.put<uint64_t>(Fake::R+0x38,0);break;
        case 4:f.mem.put<uint64_t>(Fake::H,0);break;case 5:f.mem.put<uint64_t>(Fake::D+0x38,0);break;
        case 6:f.calls.resolve=[](uint64_t){return uint64_t(0);};break;}
        CHECK(!f.run().empty()&&f.made==0);}
    for(uint16_t scene:{201,0xffff}){Fake f;f.scene=scene;CHECK(!f.run().empty()&&f.made==0);}
    {Fake f;f.mem.deny(Fake::A+0x140,1);CHECK(!f.run().empty()&&f.made==0);}
    {Fake f;f.mem.deny(Fake::A+0x18,1);CHECK(!f.run().empty()&&f.made==0);}
    {Fake f;f.calls.promote={};CHECK(!f.run().empty()&&f.made==0&&f.resolved==0);}
    {Fake f;f.v.kind=3;CHECK(!f.run().empty()&&f.made==0);}
    {Fake f;f.mem.zero(Fake::Array,8192);f.mem.put(Fake::Array,Fake::A);f.mem.put<uint32_t>(Fake::U+0x40,513);
        f.mem.put<uint32_t>(Fake::Id-8,f.v.id.size());for(size_t i=0;i<f.v.id.size();++i)f.mem.put<uint8_t>(Fake::Id+i,f.v.id[i]);
        CHECK(!f.run().empty()&&f.made==0);}
    {Fake f;std::vector<uint8_t> header;for(size_t i=0;i<16;++i)header.push_back(f.mem.bytes[Fake::H+i]);
        for(size_t i=0;i<header.size();++i)f.mem.bytes[Fake::H+1+i]=header[i];
        f.mem.put(Fake::R+0x38,Fake::H+1);CHECK(!f.run().empty()&&f.made==0);}
    {Fake f;f.calls.resolve=[](uint64_t){return Fake::Body;};CHECK(!f.run().empty()&&f.made==0);}
    {Fake f;f.makeBody=false;CHECK(!f.run().empty()&&f.made==1&&f.promoted==0);CHECK(!f.logs.empty()&&f.logs.back().find("typed body/back-links no")!=std::string::npos);}
    {Fake f;auto real=f.calls.create;f.calls.create=[&](uint64_t a){real(a);f.mem.put<uint64_t>(Fake::Body+0x8a8,0);};CHECK(!f.run().empty()&&f.made==1&&f.promoted==0);}
    {Fake f;f.calls.promote=[&](uint64_t){++f.promoted;};CHECK(!f.run().empty()&&f.promoted==1);}
}
static void probes(){
    parked::Vehicle v;v.kind=2;v.id="ydebug-test";v.at.position={1,2,3};parked::UnitActor actor{0x50000,0,v.at.position,0x20001000,0,v.id};
    Gate good{true,true,true,true,true};
    auto checkProbe=[&](std::vector<parked::UnitActor> actors,std::set<uint64_t> before,Gate g,unsigned expected){
        Probe p(v,std::move(before),1000);parked::Api api;unsigned calls=0;std::vector<std::string> logs;
        api.unitActors=[&](uint8_t k){CHECK(k==2);return actors;};api.promote=[&](const auto&,const auto&,const auto& log){++calls;log("fake native call");return std::string("fake missing prerequisite");};
        auto log=[&](const std::string& s){logs.push_back(s);};
        p.step(1000,g,api,log);const auto size=logs.size();p.step(1500,good,api,log);CHECK(logs.size()==size);
        for(uint64_t t=2000;t<=21000;t+=1000)p.step(t,good,api,log);
        CHECK(p.done()&&calls==expected);const auto end=logs.size();p.step(22000,good,api,log);CHECK(logs.size()==end);
        unsigned samples=0;for(auto& s:logs)if(s.find("sample:")!=std::string::npos)++samples;CHECK(samples==21);
    };
    checkProbe({actor},{},good,1);
    for(int i=0;i<5;++i){auto g=good;switch(i){case 0:g.enabled=false;break;case 1:g.probe=false;break;case 2:g.thread=false;break;case 3:g.world=false;break;case 4:g.safe=false;break;}CHECK(!gate(g).empty());checkProbe({actor},{},g,0);}
    checkProbe({actor},{actor.actor},good,0);
    {auto a=actor;a.id="unrelated";checkProbe({a},{},good,0);}
    {auto a=actor;a.at[0]=100;checkProbe({a},{},good,0);}
    {auto a=actor;a.at[0]=std::numeric_limits<double>::quiet_NaN();checkProbe({a},{},good,0);}
    checkProbe({actor,actor},{},good,0);
    {auto a=actor;a.readable=false;checkProbe({a},{},good,0);}
    {auto a=actor;a.lod=2;checkProbe({a},{},good,0);}
    {auto a=actor;a.flags=0x1800;checkProbe({a},{},good,0);}
    // Immediate readback and continued samples after success (LOD 2 alone is never considered a body).
    {auto a=actor;Probe p(v,{},0);parked::Api api;unsigned calls=0;std::vector<std::string> logs;
        api.unitActors=[&](uint8_t){return std::vector<parked::UnitActor>{a};};api.promote=[&](const auto&,const auto&,const auto&){++calls;a.entity=0x60000;a.lod=2;return std::string();};
        auto log=[&](const std::string& s){logs.push_back(s);};p.step(0,good,api,log);CHECK(calls==1&&logs.back().find("readback:")!=std::string::npos&&logs.back().find("entity 0x60000")!=std::string::npos);
        a.at[0]=100;p.step(1000,good,api,log);CHECK(calls==1&&logs.back().find("sample:")!=std::string::npos&&logs.back().find("entity 0x60000")!=std::string::npos);
        p.step(20000,good,api,log);CHECK(p.done()&&calls==1);}
    // No catch-up call at or after the deadline, including a clock discontinuity.
    for(uint64_t t:{uint64_t(21000),uint64_t(999)}){Probe p(v,{},1000);parked::Api api;unsigned calls=0;
        api.unitActors=[&](uint8_t){return std::vector<parked::UnitActor>{actor};};api.promote=[&](const auto&,const auto&,const auto&){++calls;return std::string();};
        p.step(t,good,api,[](const auto&){});CHECK(p.done()&&calls==0);}
}
// The Xbox app's build: each fingerprint at the map's place with that build's own bytes; the promotion by hand.
void xbox(){
    CHECK(promoteByHand("xbox")&&!promoteByHand("")&&!promoteByHand("epic"));
    mod::fakexbox::Image img({{Promote,0x34ef529,24},{0x2f690ba,0x34eb2a0,13}});
    for(auto& f:fingerprints())img.bytes(img.build(f.rva),f.xbox.empty()?std::vector<int16_t>(f.bytes.begin(),f.bytes.end()):f.xbox);
    for(auto& f:fingerprints()){
        codepins::Pin pin{"vehicle body",f.rva,std::vector<int16_t>(f.bytes.begin(),f.bytes.end())};
        if(!f.xbox.empty())pin.builds.push_back({"xbox",f.xbox});
        const auto why=codepins::differs(img.sampler,pin);if(!why.empty())std::printf("xbox: %s\n",why.c_str());
        CHECK(why.empty());}
    CHECK(img.build(Promote)==0x34ef529);
    // the pin table: the Xbox app's own bytes are accepted, the pinned build's are refused where the Xbox build has its own
    {mod::fakexbox::Image own({{Promote,0x34ef529,24},{0x2f690ba,0x34eb2a0,13}}),steam({{Promote,0x34ef529,24},{0x2f690ba,0x34eb2a0,13}});
     own.put(fingerprintPins());for(auto p:fingerprintPins()){p.builds.clear();steam.put(p);}
     CHECK(fingerprintPins().size()==9);
     for(const auto& p:fingerprintPins()){CHECK(codepins::differs(own.sampler,p).empty());
         CHECK(codepins::differs(steam.sampler,p).empty()==p.builds.empty());}}
    // promoteLod: a live actor whose vt+0x100 made a body is LOD 2; not live, or no body: untouched.
    alignas(8) uint8_t actor[0x40]{};unsigned calls=0;bool made=true;
    auto create=[&](uint64_t a){++calls;CHECK(a==reinterpret_cast<uint64_t>(actor));return made;};
    auto lod=[&]{uint32_t v;std::memcpy(&v,actor+0x24,4);return v;};
    promoteLod(reinterpret_cast<uint64_t>(actor),create);CHECK(calls==0&&lod()==0);
    actor[0x20]=1;made=false;promoteLod(reinterpret_cast<uint64_t>(actor),create);CHECK(calls==1&&lod()==0);
    made=true;promoteLod(reinterpret_cast<uint64_t>(actor),create);CHECK(calls==2&&lod()==2);
}
int main(){nativeSequence();probes();xbox();if(!failures)std::puts("vehicle body fake-memory guards, one-shot promotion and 20-second observations passed");return failures?1:0;}
