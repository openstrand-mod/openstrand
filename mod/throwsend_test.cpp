// Player throwables (throwsend.h): the native ejector's chain, the own-authoritative gate, the flight tracker and the
// observation detour's pin and trampoline, all without a game.
#include "throwsend.h"
#include "codepatch_fake.h"
#include "codepins.h"
#include "detour.h"
#include "fakexbox.h"
#include <memory>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <vector>
#include "../common/test_support.h"
using namespace mod::throwsend;
namespace tr=mod::throwrules;
namespace {
template<class T> void put(std::map<uint64_t,uint8_t>& m,uint64_t at,const T& v){
    const uint8_t* p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)m[at+i]=p[i];
}
}
int main(){
    const uint64_t base=0x140000000;
    const uint64_t entity=base+0x10000,sam=base+0x20000;
    std::map<uint64_t,uint8_t> mem;
    auto reader=[&](uint64_t a,void* out,size_t n){
        for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}
        return true;};
    auto build=[&](bool javelin,uint8_t weapon,uint64_t thrower,double x,double y=0,double z=0){
        put<uint64_t>(mem,entity,base+(javelin?JavelinVtable:ThrowableVtable));
        put<uint8_t>(mem,entity+WeaponAt,weapon);put<uint8_t>(mem,entity+AmmoAt,7);
        put<uint64_t>(mem,entity+ThrowerAt,thrower?thrower+ThrowerBias:0);
        put<double>(mem,entity+RootAt,x);put<double>(mem,entity+RootAt+8,y);put<double>(mem,entity+RootAt+16,z);};
    build(false,5,sam,100,-20,5);
    // The ejector's entity: the DSThrowable/DSJavelin vtable, the weapon and ammo bytes, the thrower (ref minus the bias)
    // and the root, all read-only.
    {EjectRead e;CHECK(readEject(reader,base,entity,e)==ReadWhy::Ok);
     CHECK(e.entity==entity&&e.thrower==sam&&e.weapon==5&&e.ammo==7&&!e.javelin);
     CHECK(kindOf(e)==tr::Kind::Lethal&&valid(e));}
    // The weapon-id table and the javelin class: Lethal, Hematic, Electric, Smoke and Spear.
    {build(false,6,sam,1);EjectRead e;CHECK(readEject(reader,base,entity,e)==ReadWhy::Ok&&kindOf(e)==tr::Kind::Hematic);
     build(false,9,sam,1);CHECK(readEject(reader,base,entity,e)==ReadWhy::Ok&&kindOf(e)==tr::Kind::Electric);
     build(false,13,sam,1);CHECK(readEject(reader,base,entity,e)==ReadWhy::Ok&&kindOf(e)==tr::Kind::Smoke);
     build(true,0x3d,sam,1);CHECK(readEject(reader,base,entity,e)==ReadWhy::Ok&&e.javelin&&kindOf(e)==tr::Kind::Spear);
     build(false,0x3d,sam,1);CHECK(readEject(reader,base,entity,e)==ReadWhy::Ok&&kindOf(e)==tr::Kind::None);}
    // Every refusal.
    {build(false,5,sam,1);EjectRead e;
     CHECK(readEject(reader,base,0,e)==ReadWhy::Entity);
     put<uint64_t>(mem,entity,1);CHECK(readEject(reader,base,entity,e)==ReadWhy::Vtable);
     build(false,5,sam,1);put<uint64_t>(mem,entity+ThrowerAt,0);CHECK(readEject(reader,base,entity,e)==ReadWhy::Thrower);
     build(false,5,sam,1);put<uint64_t>(mem,entity+ThrowerAt,0x30);CHECK(readEject(reader,base,entity,e)==ReadWhy::Thrower);
     build(false,5,sam,1);mem.erase(entity+RootAt);CHECK(readEject(reader,base,entity,e)==ReadWhy::Spawn);
     build(false,5,sam,1);put<double>(mem,entity+RootAt,std::numeric_limits<double>::quiet_NaN());CHECK(readEject(reader,base,entity,e)==ReadWhy::Spawn);
     build(false,5,sam,1);put<double>(mem,entity+RootAt,1e7);CHECK(readEject(reader,base,entity,e)==ReadWhy::Spawn);
     CHECK(std::strcmp(readWhyText(ReadWhy::Ok),"ok")==0);}
    // Only the five exact receiver kinds are sendable; every other native path fails closed.
    {for(tr::Kind k:{tr::Kind::Lethal,tr::Kind::Hematic,tr::Kind::Electric,tr::Kind::Smoke,tr::Kind::Spear})CHECK(sendable(k));
     for(tr::Kind k:{tr::Kind::None,tr::Kind::Ex,tr::Kind::Shell,tr::Kind::Enemy,tr::Kind::Other,tr::Kind::WarShell,tr::Kind(99)})CHECK(!sendable(k));}
    // The own-authoritative gate: on, online, this game's porter, the thrower is this game's own Sam, a sendable kind,
    // within 200 m and under the live cap.
    {CHECK(verdict(true,true,true,7,7,tr::Kind::Lethal,10,0)==Produce::Send);
     CHECK(verdict(false,true,true,7,7,tr::Kind::Lethal,10,0)==Produce::Off);
     CHECK(verdict(true,false,true,7,7,tr::Kind::Lethal,10,0)==Produce::Offline);
     CHECK(verdict(true,true,false,7,7,tr::Kind::Lethal,10,0)==Produce::NoSam&&verdict(true,true,true,0,0,tr::Kind::Lethal,10,0)==Produce::NoSam);
     CHECK(verdict(true,true,true,7,8,tr::Kind::Lethal,10,0)==Produce::NotOurs);
     CHECK(verdict(true,true,true,7,7,tr::Kind::None,10,0)==Produce::NoKind);
     CHECK(verdict(true,true,true,7,7,tr::Kind::WarShell,10,0)==Produce::Unsupported);
     CHECK(verdict(true,true,true,7,7,tr::Kind::Ex,10,0)==Produce::Unsupported);
     CHECK(verdict(true,true,true,7,7,tr::Kind::Lethal,200.1,0)==Produce::TooFar&&verdict(true,true,true,7,7,tr::Kind::Lethal,-1,0)==Produce::TooFar);
     CHECK(verdict(true,true,true,7,7,tr::Kind::Lethal,10,16)==Produce::Full&&verdict(true,true,true,7,7,tr::Kind::Lethal,10,15)==Produce::Send);
     CHECK(std::strcmp(produceText(Produce::Send),"sent")==0&&std::strcmp(produceText(Produce::NotOurs),"not sent: another thrower (an enemy, an AI or a puppet), not this game's Sam")==0);}
    // The tracker: the first sample at the spawn, then flight samples whose velocity is read from two places, then an end
    // when the game removes the throw or it outlives MaxLifeMs.
    {build(false,5,sam,100,-20,5);EjectRead e;CHECK(readEject(reader,base,entity,e)==ReadWhy::Ok);
     Tracker t;tr::Sample s;CHECK(t.start(e,1000,s)&&s.type==tr::Type::Sample&&s.kind==tr::Kind::Lethal&&s.id==1&&s.seq==0);
     CHECK(s.pos[0]==100&&s.pos[1]==-20&&s.vel[0]==0&&t.live()==1);
     CHECK(!t.start(e,1000,s));   // already tracked
     std::vector<tr::Sample> out;auto emit=[&](const tr::Sample& m){out.push_back(m);};
     put<double>(mem,entity+RootAt,100.1);t.tick(1100,reader,base,emit);   // 0.1 s, moved 0.1 m: due
     CHECK(out.size()==1&&out[0].type==tr::Type::Sample&&out[0].seq==1&&std::fabs(out[0].pos[0]-100.1)<1e-3);
     CHECK(std::fabs(out[0].vel[0]-1.0)<1e-3&&out[0].kind==tr::Kind::Lethal);
     put<double>(mem,entity+RootAt,100.1001);t.tick(1200,reader,base,emit);   // still: not due before StillResendMs
     CHECK(out.size()==1);
     t.tick(1600,reader,base,emit);   // still for 500 ms: due
     CHECK(out.size()==2&&out[1].seq==2);
     // A changed vtable or an unreadable root is the game removing it: End + FlagGone.
     build(false,5,sam,5,6,7);EjectRead ue;CHECK(readEject(reader,base,entity,ue)==ReadWhy::Ok);
     Tracker u;CHECK(u.start(ue,2000,s));put<uint64_t>(mem,entity,1);
     {std::vector<tr::Sample> en;u.tick(2100,reader,base,[&](const tr::Sample& m){en.push_back(m);});
      CHECK(en.size()==1&&en[0].type==tr::Type::End&&en[0].flags==tr::FlagGone&&u.live()==0);}
     build(false,5,sam,5,6,7);EjectRead re;CHECK(readEject(reader,base,entity,re)==ReadWhy::Ok);
     Tracker r;CHECK(r.start(re,2200,s));mem.erase(entity+RootAt);
     {std::vector<tr::Sample> en;r.tick(2300,reader,base,[&](const tr::Sample& m){en.push_back(m);});
      CHECK(en.size()==1&&en[0].type==tr::Type::End&&en[0].flags==tr::FlagGone);}
     // A place jump no throw can make (> MaxSpeed) ends it as gone instead of sending an impossible sample.
     build(false,5,sam,5,6,7);EjectRead j;CHECK(readEject(reader,base,entity,j)==ReadWhy::Ok);
     Tracker q;CHECK(q.start(j,4000,s));std::vector<tr::Sample> jump;
     put<double>(mem,entity+RootAt,105);q.tick(4100,reader,base,[&](const tr::Sample& m){jump.push_back(m);});
     CHECK(jump.size()==1&&jump[0].type==tr::Type::End&&jump[0].flags==tr::FlagGone&&q.live()==0);
     // Outliving MaxLifeMs ends it as lost (no FlagGone).
     build(false,5,sam,5,6,7);Tracker v;CHECK(v.start(j,3000,s));std::vector<tr::Sample> w;
     v.tick(3000+Tracker::MaxLifeMs+1,reader,base,[&](const tr::Sample& m){w.push_back(m);});
     CHECK(w.size()==1&&w[0].type==tr::Type::End&&w[0].flags==0&&v.live()==0);
     // The table is bounded.
     Tracker full;CHECK(full.capacity()==Tracker::Max);
     for(size_t i=0;i<Tracker::Max;++i){EjectRead g;g.entity=base+0x30000+i;g.thrower=sam;g.weapon=5;g.spawn[0]=double(i);CHECK(full.start(g,0,s));}
     EjectRead over;over.entity=base+0x40000;over.thrower=sam;over.weapon=5;over.spawn[0]=1;CHECK(!full.start(over,0,s));
     full.clear();CHECK(full.live()==0);}
    // The detour's queue is bounded: a full queue drops the new eject and counts it.
    {clearEjects();const uint64_t lost0=ejectsLost();EjectRead q;q.entity=1;q.thrower=2;q.spawn[0]=0;
     for(size_t i=0;i<EjectsMax;++i)CHECK(offer(q));
     CHECK(!offer(q)&&ejectsLost()==lost0+1);
     EjectRead got;size_t n=0;while(take(got))++n;CHECK(n==EjectsMax&&!take(got));
     clearEjects();CHECK(!take(got));}
    // The pins and the detour over a byte map: the entry is the whole 13-byte prologue and the trampoline jumps back to
    // its end. The longer pin includes the rest of the prologue so an offline proof can tell it from the other occurrences.
    const auto& pin=pins().front();
    for(size_t i=0;i<pin.bytes.size();++i)mem[base+Eject+i]=pin.bytes[i]>=0?uint8_t(pin.bytes[i]):uint8_t(0);
    {mod::discovery::Sampler s(reader,base);
     s.sections={{base+0x2800000,0x300000,true}};
     CHECK(Entry.size()==13&&EjectSite.form==mod::codepatch::Jump::R11_13);
     CHECK(mod::codepins::check(s,pins()).empty());
     mem[base+Eject+13]^=1;CHECK(mod::codepins::check(s,pins()).find("differs")!=std::string::npos);mem[base+Eject+13]^=1;
     mod::codepatch::MapMemory code(mem);mod::hotload::PatchTable table;mod::codepatch::Group g("throwsend",code,table);
     mod::codepatch::Arena arena(code,0);
     uint64_t entry=0;std::string why;const auto before=mem;
     const bool ok=mod::detour::install(g,code,arena,base,EjectSite,0x7ff600001000,entry,why);
     CHECK(ok);
     if(ok){
         std::vector<uint8_t> head(Entry.size());for(size_t i=0;i<Entry.size();++i)head[i]=mem[base+Eject+i];
         CHECK(head[0]==0x49&&head[1]==0xbb&&head[Entry.size()-3]==0x41&&head[Entry.size()-2]==0xff&&head[Entry.size()-1]==0xe3);
         uint64_t target=0;std::memcpy(&target,&head[2],8);CHECK(target==0x7ff600001000);
         const auto* t=reinterpret_cast<const uint8_t*>(entry);
         CHECK(std::memcmp(t,Entry.data(),Entry.size())==0&&t[Entry.size()]==0xff&&t[Entry.size()+1]==0x25);
         uint64_t back=0;std::memcpy(&back,t+Entry.size()+6,8);CHECK(back==base+Eject+Entry.size());
         CHECK(g.restore()&&mem==before);}}
    // The Xbox app's build: its pin passes; its 14-byte entry (whole instructions) is the head of that pin and what the same
    // R11_13 detour steals there; the pinned build's 13 bytes are refused on its code.
    {auto img=std::make_unique<mod::fakexbox::Image>();img->put(pins());CHECK(mod::codepins::check(img->sampler,pins()).empty());}
    {auto img=std::make_unique<mod::fakexbox::Image>();for(auto p:pins()){p.builds.clear();img->put(p);}CHECK(!mod::codepins::check(img->sampler,pins()).empty());}
    {const auto& x=ejectSite("xbox");CHECK(&ejectSite("")==&EjectSite&&&ejectSite("epic")==&EjectSite);
     CHECK(x.expect==XboxEntry&&XboxEntry.size()==14&&x.form==mod::codepatch::Jump::R11_13&&pins()[0].builds.size()==1);
     for(size_t i=0;i<XboxEntry.size();++i)CHECK(int16_t(XboxEntry[i])==pins()[0].builds[0].bytes[i]);
     std::map<uint64_t,uint8_t> xm;const auto& xb=pins()[0].builds[0].bytes;
     for(size_t i=0;i<xb.size();++i)xm[base+Eject+i]=xb[i]>=0?uint8_t(xb[i]):uint8_t(0);
     mod::codepatch::MapMemory code(xm);mod::hotload::PatchTable table;mod::codepatch::Group g("throwsend-xbox",code,table);
     mod::codepatch::Arena arena(code,0);uint64_t entry=0;std::string why;const auto before=xm;
     CHECK(!mod::detour::install(g,code,arena,base,EjectSite,0x7ff600001000,entry,why)&&xm==before);
     why.clear();const bool ok=mod::detour::install(g,code,arena,base,x,0x7ff600001000,entry,why);CHECK(ok);
     if(ok){const auto* tr=reinterpret_cast<const uint8_t*>(entry);
         CHECK(std::memcmp(tr,XboxEntry.data(),14)==0&&tr[14]==0xff&&tr[15]==0x25);
         uint64_t back=0;std::memcpy(&back,tr+14+6,8);CHECK(back==base+Eject+14);
         CHECK(xm[base+Eject]==0x49&&xm[base+Eject+1]==0xbb);
         CHECK(g.restore()&&xm==before);}}
    if(!failures)std::puts("player throw send checks passed");
    return failures?1:0;
}
