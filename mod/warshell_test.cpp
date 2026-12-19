// War shells (warshell.h): the fire's authoritative chain, the authority gate, the flight tracker, the freeze (heard launchers,
// its verdict, the held set and the detour's question) and the detour's pin and trampoline, all without a game.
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
    // The locator names the launcher (its tag, the same hash of its UUID in every game) and its shell resource; a locator that
    // does not read is no refusal (tag 0).
    {   const uint64_t loc=base+0x14000,res=base+0x15000;
        build(100,-20,5);uint8_t uuid[16];for(int i=0;i<16;++i)uuid[i]=uint8_t(0x10+i);
        put<uint64_t>(mem,actor+ActorLocator,loc);put<uint64_t>(mem,loc,base+LauncherLocatorVtable);
        for(int i=0;i<16;++i){mem[loc+LocatorUuid+i]=uuid[i];}
        put<uint64_t>(mem,loc+LocatorShellResource,res);
        FireRead f;CHECK(readFire(reader,base,actor,f)==ReadWhy::Ok&&f.locator==loc&&f.resource==res&&f.tag==launcherTag(uuid)&&f.tag!=0);
        uint8_t other[16];std::memcpy(other,uuid,16);other[15]^=1;CHECK(launcherTag(other)!=launcherTag(uuid));
        put<uint64_t>(mem,loc,1);CHECK(readFire(reader,base,actor,f)==ReadWhy::Ok&&f.tag==0&&f.resource==0);   // not a locator: taken, tag 0
        put<uint64_t>(mem,loc,base+LauncherLocatorVtable);
        // The tag rides every sample of the shell; a burst ends it with FlagImpact at the burst's place.
        Tracker t;CHECK(readFire(reader,base,actor,f)==ReadWhy::Ok);tr::Sample s;CHECK(t.start(f,1000,s)&&tr::warTag(s)==f.tag);
        std::vector<tr::Sample> out;auto emit=[&](const tr::Sample& m){out.push_back(m);};
        put<uint32_t>(mem,shell+ShellBurst,0);put<double>(mem,shell+ShellRoot,100.1);t.tick(1100,reader,base,emit);
        CHECK(out.size()==1&&out[0].type==tr::Type::Sample&&tr::warTag(out[0])==f.tag);
        put<double>(mem,shell+ShellRoot,100.15);put<uint32_t>(mem,shell+ShellBurst,1);t.tick(1150,reader,base,emit);
        CHECK(out.size()==2&&out[1].type==tr::Type::End&&out[1].flags==tr::FlagImpact&&std::fabs(out[1].pos[0]-100.15)<1e-3&&tr::warTag(out[1])==f.tag&&t.live()==0);
        mem.erase(shell+ShellBurst);mem.erase(shell+ShellBurst+1);mem.erase(shell+ShellBurst+2);mem.erase(shell+ShellBurst+3);
        put<uint64_t>(mem,actor+ActorLocator,0);build(100,-20,5);}
    // The shell's look on a receiver: the resource's class, its trail and whistle for the flight, its explosion effect for the
    // burst (or the explosion entity's effect components when that is empty, never the entity), and the hold time.
    {   const uint64_t res=base+0x40000,trail=base+0x41000,whistle=base+0x42000,boom=base+0x43000,ex=base+0x44000,comps=base+0x45000,fx=base+0x46000,dmg=base+0x47000;
        auto clearRes=[&]{for(uint64_t a=res;a<res+0x200;++a)mem.erase(a);};
        Look l;CHECK(readLook(reader,base,0,l)==LookWhy::NoResource);
        put<uint64_t>(mem,res,base+0x3e01779);CHECK(readLook(reader,base,res,l)==LookWhy::NotShellResource);
        for(uint64_t v:ShellResourceVtables){put<uint64_t>(mem,res,base+v);CHECK(readLook(reader,base,res,l)==LookWhy::NoEffects);}
        put<uint64_t>(mem,trail,base+EffectResourceVtables[0]);put<uint64_t>(mem,whistle,base+EffectResourceVtables[1]);put<uint64_t>(mem,boom,base+EffectResourceVtables[0]);
        put<uint64_t>(mem,res+ResTrail,trail);put<uint64_t>(mem,res+ResWhistle,whistle);put<uint64_t>(mem,res+ResExplosionEffect,boom);
        put<float>(mem,res+ResLifeAfterExplode,2.5f);put<float>(mem,boom+EffectLifeTime,4.0f);
        CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.resource==res&&l.flightN==2&&l.flight[0]==trail&&l.flight[1]==whistle);
        CHECK(l.impactN==1&&l.impact[0]==boom&&!l.impactFromExplosion&&l.holdMs==4000);
        put<float>(mem,boom+EffectLifeTime,30.0f);CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.holdMs==HoldMaxMs);       // bounded
        put<float>(mem,boom+EffectLifeTime,0.1f);put<float>(mem,res+ResLifeAfterExplode,0.2f);CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.holdMs==HoldMinMs);
        put<float>(mem,res+ResLifeAfterExplode,std::numeric_limits<float>::quiet_NaN());put<float>(mem,boom+EffectLifeTime,-1.0f);
        CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.holdMs==HoldDefaultMs);
        put<uint64_t>(mem,trail,base+0x3cf70a9);CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.flightN==1&&l.flight[0]==whistle);   // not an effect: left out
        // An empty ExplosionEffect: the explosion entity's effect components stand in (its other components, damage among them, never).
        put<uint64_t>(mem,res+ResExplosionEffect,0);put<uint64_t>(mem,res+ResExplosion,ex);put<uint64_t>(mem,ex,base+ExplosionResourceVtable);
        put<uint32_t>(mem,ex+EntityComponents,2);put<uint32_t>(mem,ex+EntityComponents+4,2);put<uint64_t>(mem,ex+EntityComponents+8,comps);
        put<uint64_t>(mem,comps,dmg);put<uint64_t>(mem,dmg,base+0x3f0fc79);put<uint64_t>(mem,comps+8,fx);put<uint64_t>(mem,fx,base+EffectResourceVtables[1]);
        CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.impactN==1&&l.impact[0]==fx&&l.impactFromExplosion);
        put<uint32_t>(mem,ex+EntityComponents,ComponentsMax+1);put<uint32_t>(mem,ex+EntityComponents+4,ComponentsMax+1);
        CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.impactN==0);                                  // a corrupt count: nothing taken
        put<uint64_t>(mem,ex,base+0x3f0fc79);put<uint32_t>(mem,ex+EntityComponents,2);
        CHECK(readLook(reader,base,res,l)==LookWhy::Ok&&l.impactN==0);                                  // not an explosion resource
        clearRes();
        CHECK(effectResource(reader,base,fx)&&!effectResource(reader,base,dmg)&&!effectResource(reader,base,0));}
    // The launchers this game saw fire: the shell resource by tag, the newest standing in for an unknown tag; bounded.
    {   Launchers ls;bool exact=true;CHECK(ls.find(5,&exact)==0&&!exact);
        ls.learn(5,0x500,1);ls.learn(6,0x600,2);CHECK(ls.find(5,&exact)==0x500&&exact&&ls.find(6)==0x600);
        CHECK(ls.find(7,&exact)==0x600&&!exact&&ls.find(0)==0x600);                    // unknown: the newest learned
        ls.learn(5,0x501,3);CHECK(ls.find(5)==0x501&&ls.size()==2);                   // a reload's new resource replaces the old
        ls.learn(0,0x700,4);CHECK(ls.size()==2&&ls.find(9)==0x700);                    // tag 0: only the newest
        ls.learn(8,0,5);CHECK(ls.size()==2);                                           // no resource: nothing learned
        for(uint16_t i=100;i<100+Launchers::Max;++i)ls.learn(i,0x1000+i,10+i);
        CHECK(ls.size()==Launchers::Max&&ls.find(100+Launchers::Max-1)==0x1000+100+Launchers::Max-1);
        ls.clear();CHECK(ls.size()==0&&ls.find(100)==0);}
    // The freeze: the heard launchers. A shell of tag T from player P: its first sample is where P's shells start; later samples do
    // not move it; an older row does not take the newest sender back; another sender learns its start anew; tag 0 or source 0 is no row.
    {   Heard h;const float a[3]={10,0,20},b[3]={50,0,80},c[3]={-5,1,2};
        h.hear(0,8,a,true,1000);h.hear(7,0,a,true,1000);CHECK(h.rows().empty()&&!h.find(7)&&!h.find(0));
        h.hear(7,8,a,true,1000);const auto* r=h.find(7);
        CHECK(r&&r->source==8&&r->at[0]==10&&r->at[2]==20&&r->atFirst&&r->lastMs==1000&&h.rows().size()==1);
        h.hear(7,8,b,false,1200);r=h.find(7);CHECK(r->at[0]==10&&r->lastMs==1200);                    // in flight: the start stays
        h.hear(7,9,c,false,1100);r=h.find(7);CHECK(r->source==8&&r->lastMs==1200);                    // older: ignored
        h.hear(7,9,b,false,1300);r=h.find(7);CHECK(r->source==9&&r->at[0]==50&&!r->atFirst);           // another sender: learned anew
        h.hear(7,9,c,true,1400);r=h.find(7);CHECK(r->at[0]==-5&&r->atFirst);                           // its first sample: the start
        h.hear(8,9,a,false,1500);CHECK(h.find(8)&&h.find(8)->at[0]==10&&!h.find(8)->atFirst&&h.rows().size()==2);
        for(uint16_t i=100;i<100+Heard::Max;++i)h.hear(i,9,a,true,2000+i);
        CHECK(h.rows().size()==Heard::Max&&!h.find(7)&&!h.find(8)&&h.find(100+Heard::Max-1));            // full: the longest unheard go
        h.clear();CHECK(h.rows().empty());}
    // The freeze's verdict: held only in a war, for a heard tag, within a minute of its last shell, with every place known, while
    // the sender is the authority this game computes too and stands within 400 m of the launcher (the range it sends in).
    {   HeardLauncher r;r.tag=7;r.source=8;r.lastMs=10000;
        CHECK(holdVerdict(true,500,7,&r,10000,true,8,5,100)==Hold::Hold);
        CHECK(holdVerdict(true,520,7,&r,10000+HeardHoldMs,true,8,5,400)==Hold::Hold);                  // the edges hold
        CHECK(holdVerdict(true,510,7,&r,9000,true,8,5,100)==Hold::Hold);                               // a clock behind the row: fresh
        CHECK(holdVerdict(false,500,7,&r,10000,true,8,5,100)==Hold::Off);
        CHECK(holdVerdict(true,0,7,&r,10000,true,8,5,100)==Hold::NotWar&&holdVerdict(true,501,7,&r,10000,true,8,5,100)==Hold::NotWar);
        CHECK(holdVerdict(true,500,0,&r,10000,true,8,5,100)==Hold::NoTag);
        CHECK(holdVerdict(true,500,7,nullptr,10000,true,8,5,100)==Hold::NotHeard&&holdVerdict(true,500,6,&r,10000,true,8,5,100)==Hold::NotHeard);
        CHECK(holdVerdict(true,500,7,&r,10000,true,8,8,100)==Hold::NotHeard);                          // our own shells never hold us
        CHECK(holdVerdict(true,500,7,&r,10001+HeardHoldMs,true,8,5,100)==Hold::Stale);
        CHECK(holdVerdict(true,500,7,&r,10000,false,8,5,100)==Hold::Unknown&&holdVerdict(true,500,7,&r,10000,true,8,0,100)==Hold::Unknown);
        CHECK(holdVerdict(true,500,7,&r,10000,true,5,5,100)==Hold::NotSender);                         // we are its authority: we fire
        CHECK(holdVerdict(true,500,7,&r,10000,true,9,5,100)==Hold::NotSender);                         // a third player that sends nothing
        CHECK(holdVerdict(true,500,7,&r,10000,true,0,5,100)==Hold::NotSender);
        CHECK(holdVerdict(true,500,7,&r,10000,true,8,5,400.5)==Hold::SenderFar&&holdVerdict(true,500,7,&r,10000,true,8,5,-1)==Hold::SenderFar);
        CHECK(std::strcmp(holdText(Hold::Hold),"held: another player's game runs it")==0&&std::strncmp(holdText(Hold::Stale),"fires here",10)==0);
        // With the authority rule: the sender nearer holds us; within the 40 m hold the sender keeps it; clearly nearer, we fire.
        auto with=[&](double self,double sender){return holdVerdict(true,500,7,&r,10000,true,tr::launcherAuthority({{5,self},{8,sender}},8),5,sender);};
        CHECK(with(300,100)==Hold::Hold&&with(100,120)==Hold::Hold&&with(50,120)==Hold::NotSender&&with(100,700)==Hold::NotSender);}
    // The held set the detour reads: what the game thread published last, bounded, tag 0 never held.
    {   const uint16_t tags[]={5,9};setHeld(tags,2);CHECK(heldCount()==2&&held(5)&&held(9)&&!held(6)&&!held(0));
        setHeld(tags,1);CHECK(heldCount()==1&&held(5)&&!held(9));
        std::vector<uint16_t> many;for(uint16_t i=1;i<=HeldMax+5;++i)many.push_back(i);
        setHeld(many.data(),many.size());CHECK(heldCount()==HeldMax&&held(uint16_t(HeldMax))&&!held(uint16_t(HeldMax+1)));
        setHeld(nullptr,0);CHECK(heldCount()==0&&!held(5));}
    // The detour's question before the fire, over the byte map: the launcher's locator names its tag; a held tag is not fired and
    // still names its shell resource (the look is learned); nothing held, another tag, or not a launcher or locator: it fires.
    {   const uint64_t loc=base+0x14000,res=base+0x15000;
        build(100,-20,5);uint8_t uuid[16];for(int i=0;i<16;++i)uuid[i]=uint8_t(0x10+i);
        put<uint64_t>(mem,actor+ActorLocator,loc);put<uint64_t>(mem,loc,base+LauncherLocatorVtable);
        for(int i=0;i<16;++i){mem[loc+LocatorUuid+i]=uuid[i];}
        put<uint64_t>(mem,loc+LocatorShellResource,res);
        const uint16_t tag=launcherTag(uuid);FireRead h;
        setHeld(nullptr,0);CHECK(!holdFire(reader,base,actor,h)&&!h.held);
        const uint16_t other=uint16_t(tag^0x55);setHeld(&other,1);CHECK(!holdFire(reader,base,actor,h));
        setHeld(&tag,1);
        CHECK(holdFire(reader,base,actor,h)&&h.held&&h.actor==actor&&h.locator==loc&&h.tag==tag&&h.resource==res&&!h.unit&&!h.shell&&!valid(h));
        put<uint64_t>(mem,loc,1);CHECK(!holdFire(reader,base,actor,h));put<uint64_t>(mem,loc,base+LauncherLocatorVtable);
        put<uint64_t>(mem,actor,1);CHECK(!holdFire(reader,base,actor,h));put<uint64_t>(mem,actor,base+LauncherActorVtable);
        CHECK(!holdFire(reader,base,0,h));
        // A held fire rides the same queue (the game thread learns its look), and is never a valid fire.
        clearFires();CHECK(holdFire(reader,base,actor,h)&&offer(h));FireRead got;CHECK(take(got)&&got.held&&got.tag==tag&&!valid(got)&&!take(got));
        setHeld(nullptr,0);}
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
     // The effect call's pin: its prologue, the cookie displacement and the first call's target free.
     s.sections.push_back({base+0x2400000,0x100000,true});
     {const auto& ep=effectPins()[0].bytes;for(size_t i=0;i<ep.size();++i)mem[base+AddEffect+i]=ep[i]<0?uint8_t(0x5a+i):uint8_t(ep[i]);}
     for(int i=0;i<4;++i)mem[base+AddEffect+effectPins()[0].bytes.size()+i]=0;
     CHECK(mod::codepins::check(s,effectPins()).empty());
     mem[base+AddEffect+18]^=0xff;CHECK(mod::codepins::check(s,effectPins()).empty());            // a wildcard
     mem[base+AddEffect+31]^=1;CHECK(!mod::codepins::check(s,effectPins()).empty());mem[base+AddEffect+31]^=1;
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
     CHECK(g.restore()&&mem==before);
     // The Xbox app's build: its own 14-byte prologue (push r13 as well) is pinned and stolen whole; the pinned bytes there fail.
     static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};
     static const mod::image::Map xmap{"xbox","00",runs,1};
     mod::discovery::Sampler xs([&](uint64_t a,void* out,size_t n){
        for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}
        return true;},mod::image::Base(base,&xmap));xs.sections=s.sections;
     CHECK(!mod::codepins::check(xs,pins()).empty());
     const auto x=mod::detour::forBuild(FireSite,&xmap);
     CHECK(x.expect.size()==14&&x.expect[5]==0x41&&x.expect[6]==0x55);
     for(size_t i=0;i<x.expect.size();++i)mem[base+Fire+i]=x.expect[i];
     CHECK(mod::codepins::check(xs,pins()).empty()&&!mod::codepins::check(s,pins()).empty());
     const auto tx=mod::detour::trampoline(x,base+Fire);
     CHECK(tx.size()>14&&std::memcmp(tx.data(),x.expect.data(),14)==0);
     const auto& ex=effectPins()[0].builds;
     CHECK(ex.size()==1&&std::strcmp(ex[0].build,"xbox")==0&&ex[0].bytes.size()==27);}
    if(!failures)std::puts("war shell checks passed");
    return failures?1:0;
}
