// War shells (warshell.h): the fire's authoritative chain, the authority gate, the flight tracker and the observation detour's
// pin and trampoline, all without a game.
#include "warshell.h"
#include "codepatch_fake.h"
#include "codepins.h"
#include "detour.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include "../common/test_support.h"
using namespace mod::warshell;
namespace tr=mod::throwrules;
namespace {
template<class T> void put(std::map<uint64_t,uint8_t>& m,uint64_t at,const T& v){
    const uint8_t* p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)m[at+i]=p[i];
}
}
int main(){
    const uint64_t base=0x140000000;
    const uint64_t actor=base+0x10000,unit=base+0x11000,data=base+0x12000,shell=base+0x13000;
    std::map<uint64_t,uint8_t> mem;
    auto reader=[&](uint64_t a,void* out,size_t n){
        for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}
        return true;};
    auto build=[&](double x,double y,double z){
        put<uint64_t>(mem,actor,base+LauncherActorVtable);
        put<uint64_t>(mem,actor+ActorUnit,unit);
        put<uint64_t>(mem,unit,base+LauncherUnitVtable);
        put<uint32_t>(mem,unit+UnitShells,1);put<uint32_t>(mem,unit+UnitShells+4,1);put<uint64_t>(mem,unit+UnitShellsData,data);
        put<uint64_t>(mem,data,shell);
        put<uint64_t>(mem,shell,base+ShellVtables[0]);
        put<double>(mem,shell+ShellRoot,x);put<double>(mem,shell+ShellRoot+8,y);put<double>(mem,shell+ShellRoot+16,z);};
    build(100,-20,5);
    // The authoritative chain: actor vtable, unit vtable, shell list, newest shell vtable and its place.
    {FireRead f;CHECK(readFire(reader,base,actor,f)==ReadWhy::Ok&&f.actor==actor&&f.unit==unit&&f.shell==shell);
     CHECK(f.spawn[0]==100&&f.spawn[1]==-20&&f.spawn[2]==5&&valid(f));}
    // DSShell and its two known derived shells are accepted; any other class is not.
    {for(uint64_t r:ShellVtables){put<uint64_t>(mem,shell,base+r);FireRead f;CHECK(readFire(reader,base,actor,f)==ReadWhy::Ok);}
     put<uint64_t>(mem,shell,base+0x3e01779);FireRead f;CHECK(readFire(reader,base,actor,f)==ReadWhy::Shell);
     put<uint64_t>(mem,shell,base+ShellVtables[0]);}
    // Every refusal.
    {FireRead f;
     put<uint64_t>(mem,actor,1);CHECK(readFire(reader,base,actor,f)==ReadWhy::Actor);put<uint64_t>(mem,actor,base+LauncherActorVtable);
     put<uint64_t>(mem,unit,1);CHECK(readFire(reader,base,actor,f)==ReadWhy::Unit);put<uint64_t>(mem,unit,base+LauncherUnitVtable);
     put<uint32_t>(mem,unit+UnitShells,0);CHECK(readFire(reader,base,actor,f)==ReadWhy::Vector);put<uint32_t>(mem,unit+UnitShells,1);
     put<uint64_t>(mem,unit+UnitShellsData,0);CHECK(readFire(reader,base,actor,f)==ReadWhy::Vector);put<uint64_t>(mem,unit+UnitShellsData,data);
     put<uint64_t>(mem,data,0);CHECK(readFire(reader,base,actor,f)==ReadWhy::Shell);put<uint64_t>(mem,data,shell);
     put<uint64_t>(mem,shell,1);CHECK(readFire(reader,base,actor,f)==ReadWhy::Shell);put<uint64_t>(mem,shell,base+ShellVtables[0]);
     put<double>(mem,shell+ShellRoot,std::numeric_limits<double>::quiet_NaN());CHECK(readFire(reader,base,actor,f)==ReadWhy::Spawn);
     build(1e7,0,0);CHECK(readFire(reader,base,actor,f)==ReadWhy::Spawn);build(100,-20,5);
     CHECK(readFire(reader,base,0,f)==ReadWhy::Actor);}
    // The authority gate: on, online, a war area, a known authority that is this game, within 400 m and under the live cap.
    CHECK(produceVerdict(true,true,500,true,7,7,10,0)==Produce::Send);
    CHECK(produceVerdict(true,true,510,true,7,7,400,0)==Produce::Send);
    CHECK(produceVerdict(false,true,500,true,7,7,10,0)==Produce::Off);
    CHECK(produceVerdict(true,false,500,true,7,7,10,0)==Produce::Offline);
    CHECK(produceVerdict(true,true,0,true,7,7,10,0)==Produce::NotWar&&produceVerdict(true,true,501,true,7,7,10,0)==Produce::NotWar);
    CHECK(produceVerdict(true,true,520,false,7,7,10,0)==Produce::NoAuthority&&produceVerdict(true,true,520,true,7,0,10,0)==Produce::NoAuthority);
    CHECK(produceVerdict(true,true,520,true,8,7,10,0)==Produce::NotAuthority&&produceVerdict(true,true,520,true,0,7,10,0)==Produce::NotAuthority);
    CHECK(produceVerdict(true,true,520,true,7,7,-1,0)==Produce::TooFar&&produceVerdict(true,true,520,true,7,7,400.1,0)==Produce::TooFar);
    CHECK(produceVerdict(true,true,520,true,7,7,10,16)==Produce::Full&&produceVerdict(true,true,520,true,7,7,10,15)==Produce::Send);
    CHECK(std::strcmp(produceText(Produce::Send),"sent")==0&&std::strcmp(readWhyText(ReadWhy::Ok),"ok")==0);
    // The tracker: the first sample at the spawn, then flight samples whose velocity is read from two places, then an end when
    // the game removes the shell or it outlives MaxLifeMs.
    {   Tracker t;FireRead f;CHECK(readFire(reader,base,actor,f)==ReadWhy::Ok);
        tr::Sample s;CHECK(t.start(f,1000,s)&&s.type==tr::Type::Sample&&s.kind==tr::Kind::WarShell&&s.id==1&&s.seq==0);
        CHECK(s.pos[0]==100&&s.pos[1]==-20&&s.pos[2]==5&&s.vel[0]==0&&t.live()==1);
        CHECK(!t.start(f,1000,s));   // already tracked
        std::vector<tr::Sample> out;
        auto emit=[&](const tr::Sample& m){out.push_back(m);};
        put<double>(mem,shell+ShellRoot,100.1);t.tick(1100,reader,base,emit);   // 0.1 s, moved 0.1 m: due
        CHECK(out.size()==1&&out[0].type==tr::Type::Sample&&out[0].seq==1&&std::fabs(out[0].pos[0]-100.1)<1e-3);
        CHECK(std::fabs(out[0].vel[0]-1.0)<1e-3&&out[0].kind==tr::Kind::WarShell);
        put<double>(mem,shell+ShellRoot,100.2);t.tick(1200,reader,base,emit);
        CHECK(out.size()==2&&out[1].seq==2&&std::fabs(out[1].vel[0]-1.0)<1e-3);
        put<double>(mem,shell+ShellRoot,100.3);put<uint64_t>(mem,shell,1);t.tick(1300,reader,base,emit);   // the game removed it
        CHECK(out.size()==3&&out[2].type==tr::Type::End&&out[2].flags==tr::FlagGone&&t.live()==0);
        // An unreadable root ends it the same way.
        build(5,6,7);Tracker u;CHECK(u.start(f,2000,s));mem.erase(shell+ShellRoot);
        {std::vector<tr::Sample> e;u.tick(2100,reader,base,[&](const tr::Sample& m){e.push_back(m);});
         CHECK(e.size()==1&&e[0].type==tr::Type::End);}
        // A place jump no shell can make (> MaxSpeed) ends it as gone instead of sending an impossible sample.
        build(5,6,7);FireRead jf;CHECK(readFire(reader,base,actor,jf)==ReadWhy::Ok);
        Tracker q;CHECK(q.start(jf,4000,s));std::vector<tr::Sample> jump;
        put<double>(mem,shell+ShellRoot,105);q.tick(4100,reader,base,[&](const tr::Sample& m){jump.push_back(m);});
        CHECK(jump.size()==1&&jump[0].type==tr::Type::End&&jump[0].flags==tr::FlagGone&&q.live()==0);
        // Outliving MaxLifeMs ends it as lost (no FlagGone).
        build(5,6,7);Tracker v;CHECK(v.start(f,3000,s));std::vector<tr::Sample> w;
        v.tick(3000+Tracker::MaxLifeMs+1,reader,base,[&](const tr::Sample& m){w.push_back(m);});
        CHECK(w.size()==1&&w[0].type==tr::Type::End&&w[0].flags==0&&v.live()==0);
        // The table is bounded.
        Tracker full;CHECK(full.capacity()==Tracker::Max);
        for(size_t i=0;i<Tracker::Max;++i){FireRead g;g.actor=1;g.unit=2;g.shell=base+0x20000+i;g.spawn[0]=double(i);CHECK(full.start(g,0,s));}
        FireRead over;over.actor=1;over.unit=2;over.shell=base+0x30000;over.spawn[0]=1;CHECK(!full.start(over,0,s));
        full.clear();CHECK(full.live()==0);}
    // The detour's queue is bounded: a full queue drops the new fire and counts it.
    {clearFires();const uint64_t lost0=firesLost();FireRead q;q.actor=1;q.unit=2;q.shell=3;q.spawn[0]=0;
     for(size_t i=0;i<FiresMax;++i)CHECK(offer(q));
     CHECK(!offer(q)&&firesLost()==lost0+1);
     FireRead got;size_t n=0;while(take(got))++n;CHECK(n==FiresMax&&!take(got));
     clearFires();CHECK(!take(got));}
    // The pins and the detour over a byte map: the entry is the whole 12-byte prologue and the trampoline jumps back to its end.
    for(size_t i=0;i<Entry.size();++i)mem[base+Fire+i]=Entry[i];
    {mod::discovery::Sampler s([&](uint64_t a,void* out,size_t n){
        for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}
        return true;},base);
     s.sections={{base+0x2c00000,0x200000,true}};
     CHECK(Entry.size()==12);
     CHECK(mod::codepins::check(s,pins()).empty());
     mem[base+Fire+11]^=1;CHECK(mod::codepins::check(s,pins()).find("differs")!=std::string::npos);mem[base+Fire+11]^=1;
     mod::codepatch::MapMemory code(mem);mod::hotload::PatchTable table;mod::codepatch::Group g("warshell",code,table);
     mod::codepatch::Arena arena(code,0);
     uint64_t entry=0;std::string why;const auto before=mem;
     CHECK(mod::detour::install(g,code,arena,base,FireSite,0x7ff600001000,entry,why)&&why.empty()&&entry);
     std::vector<uint8_t> head(Entry.size());for(size_t i=0;i<Entry.size();++i)head[i]=mem[base+Fire+i];
     CHECK(head[0]==0x48&&head[1]==0xb8&&head[Entry.size()-2]==0xff&&head[Entry.size()-1]==0xe0);
     uint64_t target=0;std::memcpy(&target,&head[2],8);CHECK(target==0x7ff600001000);
     const auto* t=reinterpret_cast<const uint8_t*>(entry);
     CHECK(std::memcmp(t,Entry.data(),Entry.size())==0&&t[Entry.size()]==0xff&&t[Entry.size()+1]==0x25);
     uint64_t back=0;std::memcpy(&back,t+Entry.size()+6,8);CHECK(back==base+Fire+Entry.size());
     CHECK(g.restore()&&mem==before);}
    if(!failures)std::puts("war shell checks passed");
    return failures?1:0;
}
