// The Sam damage detour's pure side and hostile mode's damage rules (samdamage.h, hostiledmg.h, detour.h): the view of a message
// read through any reader, the detour built from the game's real prologue bytes on a byte map (trampoline, jump, refusals), and
// the rules that decide whether a replayed hit lands on our Sam. Each protection has a mutant (the Makefile's SAMDAMAGE list).
#include "samdamage.h"
#include "hostiledmg.h"
#include "codepatch_fake.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"
using namespace mod;
namespace {
using testsup::Memory;
void view(){
    Memory g;const uint64_t sam=0x1000,msg=0x2000,di=msg+0x20,ctx=0x3000;
    g.put<uint64_t>(di+0x28,0xABCD);g.put<uint64_t>(di+0x40,ctx);g.put<float>(di+0x78,42.5f);
    g.put<double>(di+0x80,1.0);g.put<double>(di+0x88,2.0);g.put<double>(di+0x90,3.0);g.put<uint64_t>(ctx+0x68,0x9020);
    auto v=samdamage::read(g.reader(),sam,msg);
    CHECK(v.readable&&v.ref==0xABCD&&v.ctx==ctx&&v.attacker==0x9000&&v.amount==42.5f&&v.hit[0]==1.0&&v.hit[2]==3.0&&v.sam==sam&&v.msg==msg);
    g.put<uint64_t>(ctx+0x68,0);v=samdamage::read(g.reader(),sam,msg);CHECK(v.readable&&v.attacker==0);
    g.put<uint64_t>(di+0x40,0);v=samdamage::read(g.reader(),sam,msg);CHECK(v.readable&&v.ctx==0&&v.attacker==0);
    g.put<float>(di+0x78,NAN);v=samdamage::read(g.reader(),sam,msg);CHECK(!v.readable&&v.amount==0);
    g.put<float>(di+0x78,1.0f);g.put<double>(di+0x88,INFINITY);v=samdamage::read(g.reader(),sam,msg);CHECK(!v.readable&&v.hit[1]==0);
    CHECK(!samdamage::read(g.reader(),0,msg).readable&&!samdamage::read(g.reader(),sam,0).readable&&!samdamage::read(g.reader(),sam,0x7000).readable&&!samdamage::read({},sam,msg).readable);
}
void detours(){
    using namespace codepatch;
    const uint64_t base=0x140000000;
    const detour::Spec& s=samdamage::Site;const uint64_t site=base+s.rva;
    CHECK(s.rva==0x271bc00&&s.expect.size()==13&&s.form==Jump::R11_13);
    auto t=detour::trampoline(s,site);
    CHECK(t.size()==13+14&&std::equal(s.expect.begin(),s.expect.end(),t.begin())&&t[13]==0xff&&t[14]==0x25);
    uint64_t back=0;std::memcpy(&back,t.data()+13+6,8);CHECK(back==site+13);                    // returns after the stolen bytes
    detour::Spec shortSpec{"short",0x100,Jump::R11_13,{0x90,0x90}};CHECK(detour::trampoline(shortSpec,0).empty());
    detour::Spec rel{"rel",0x100,Jump::Rel5,{1,2,3,4,5}};CHECK(detour::trampoline(rel,0).empty());
    std::map<uint64_t,uint8_t> bytes;for(size_t i=0;i<13;++i)bytes[site+i]=s.expect[i];bytes[site+13]=0x20;
    MapMemory mem(bytes);hotload::PatchTable table;Group g("t",mem,table);Arena arena(mem,base);std::string why;uint64_t entry=0;
    CHECK(detour::install(g,mem,arena,base,s,0x7ff000001234,entry,why)&&why.empty()&&entry);
    CHECK(bytes[site]==0x49&&bytes[site+1]==0xbb&&bytes[site+10]==0x41&&bytes[site+12]==0xe3&&bytes[site+13]==0x20);   // mov r11,hook; jmp r11
    uint64_t to=0;for(int i=0;i<8;++i)to|=uint64_t(bytes[site+2+i])<<(8*i);CHECK(to==0x7ff000001234);
    CHECK(mem.pool.size()==1&&std::equal(t.begin(),t.end(),mem.pool[0].begin()));
    CHECK(g.restore()&&bytes[site]==0x48&&bytes[site+12]==0xf9&&bytes[site+13]==0x20);               // put back
    // The game's other threads may be in the hook as soon as the jump is there: by then it has what it calls. A hook's own pointer is filled the same way.
    {using Fn=void(*)(uint64_t,uint64_t);struct Watched:MapMemory { using MapMemory::MapMemory;const Fn* seen=nullptr;bool early=true;uint64_t at=0;
         bool write(uint64_t a,const void* p,size_t n) override {if(a==at&&!*seen)early=false;return MapMemory::write(a,p,n);} } w(bytes);
     Fn original=nullptr;w.seen=&original;w.at=site;hotload::PatchTable t0;Group g0("t0",w,t0);Arena a0(w,base);
     CHECK(detour::install(g0,w,a0,base,s,0x7ff000001234,original,why)&&original&&w.early&&w.writes>0);CHECK(g0.restore()&&original);}   // and keeps it: a call may still be in it
    // refusals change nothing
    bytes[site+3]^=1;Group g2("t2",mem,table);const int w=mem.writes;
    CHECK(!detour::install(g2,mem,arena,base,s,1,entry,why)&&why.find("differs")!=std::string::npos&&entry==0&&mem.writes==w);
    bytes[site+3]^=1;bytes.erase(site+5);CHECK(!detour::install(g2,mem,arena,base,s,1,entry,why)&&why.find("unreadable")!=std::string::npos);
    bytes[site+5]=0x57;
    CHECK(detour::install(g2,mem,arena,base,s,1,entry,why));
    // A mapped build with its own first bytes (detour.h BuildExpect): checked and stolen with those, at the mapped place.
    {
        static const image::Run runs[]={{0x100,0x900,0x40}};
        static const image::Map other{"xbox","",runs,1};
        const std::vector<uint8_t> own={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x90};   // 14: whole instructions
        detour::Spec bs{"built",0x100,Jump::Ind14,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x01,0x90,0x90},{{"xbox",own}}};
        CHECK(detour::forBuild(bs,&other).expect==own&&detour::forBuild(bs,nullptr).expect==bs.expect);
        static const image::Map epic{"epic","",runs,1};CHECK(detour::forBuild(bs,&epic).expect==bs.expect);   // another build: the pinned bytes
        const image::Base mb(base,&other);const uint64_t at=base+0x900;
        std::map<uint64_t,uint8_t> b2;for(size_t i=0;i<own.size();++i)b2[at+i]=own[i];b2[at+own.size()]=0xc3;
        {   // one the map does not reach: that build says where it has it; to any other build it stays unknown
            detour::Spec far{"far",0x5000,Jump::Ind14,bs.expect,{{"xbox",own,image::BuildOnly{"xbox",0x900}}}};auto b3=b2;MapMemory m3(b3);hotload::PatchTable t3;Group g4("t4",m3,t3);Arena a3(m3,base);uint64_t e3=0;
            CHECK(detour::install(g4,m3,a3,mb,far,0x7ff000001234,e3,why)&&e3&&b3[at]==0xff&&g4.restore());far.builds[0].at={nullptr,0};CHECK(!detour::install(g4,m3,a3,mb,far,0x7ff000001234,e3,why)&&!e3);}
        MapMemory m2(b2);hotload::PatchTable t2;Group g3("t3",m2,t2);Arena a2(m2,base);uint64_t e2=0;
        CHECK(detour::install(g3,m2,a2,mb,bs,0x7ff000005678,e2,why)&&e2&&m2.pool.size()==1&&std::equal(own.begin(),own.end(),m2.pool[0].begin()));
        uint64_t back2=0;std::memcpy(&back2,m2.pool[0].data()+own.size()+6,8);CHECK(back2==at+own.size());
        CHECK(g3.restore()&&b2[at]==0x48&&b2[at+13]==0x90);
        Group g4("t4",m2,t2);bs.builds.clear();CHECK(!detour::install(g4,m2,a2,mb,bs,1,e2,why)&&why.find("differs")!=std::string::npos);   // the pinned bytes are not the build's
    }
}
void rules(){
    using namespace hostiledmg;
    CHECK(capAmount(50)==50&&capAmount(100)==100&&capAmount(10000)==AmountCap&&capAmount(-5)==0&&capAmount(NAN)==0&&capAmount(INFINITY)==0);
    Budget b;CHECK(b.take(0,100)==100&&b.take(10,100)==50&&b.take(20,10)==0&&b.take(999,1)==0&&b.take(1000,100)==100&&b.take(500,5)==5);   // 500 < start: the clock went back, a fresh window
    CHECK(b.take(0,0)==0&&b.take(0,-3)==0&&b.take(0,NAN)==0);
    double root[3]={10,20,30},c[3];samCentre(root,c);CHECK(c[2]==31);
    const double near[3]={10.5,20,31},far[3]={13,20,31},bad[3]={NAN,20,31};
    CHECK(hitIsSams(near,c)&&!hitIsSams(far,c)&&!hitIsSams(bad,c));
    In in;in.replay=true;in.onSam=true;in.hostileOn=true;in.amount=500;
    in.facts.optedIn=in.facts.hostileRun=in.facts.running=in.facts.inWorld=true;in.facts.level=Level::Full;
    Budget bb;Out o=decide(in,bb,0);CHECK(o.verdict==Verdict::cap&&o.amount==AmountCap);
    o=decide(in,bb,1);CHECK(o.verdict==Verdict::cap&&o.amount==50);                                  // the budget: 100 then 50 of 150
    o=decide(in,bb,2);CHECK(o.verdict==Verdict::drop);
    auto with=[&](auto f){In x=in;f(x);Budget fresh;return decide(x,fresh,0);};
    CHECK(with([](In& x){x.replay=false;}).verdict==Verdict::keep);                                 // the game's own damage
    CHECK(with([](In& x){x.onSam=false;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.hostileOn=false;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.facts.optedIn=false;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.facts.hostileRun=false;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.facts.running=false;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.facts.inWorld=false;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.facts.down=true;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.facts.safeZone=true;}).verdict==Verdict::drop);
    CHECK(with([](In& x){x.facts.level=Level::Stamina;}).verdict==Verdict::drop);                    // stamina only: gunfire costs nothing
    {auto o2=with([](In& x){x.facts.hitCap=30;});CHECK(o2.verdict==Verdict::cap&&o2.amount==30);}    // the server's caps are the settings
    {In x=in;x.facts.hitCap=80;x.facts.budget=100;Budget fresh;auto a=decide(x,fresh,0),b2=decide(x,fresh,1),c=decide(x,fresh,2);
     CHECK(a.verdict==Verdict::cap&&a.amount==80&&b2.verdict==Verdict::cap&&b2.amount==20&&c.verdict==Verdict::drop);}
    {Budget one;CHECK(one.take(0,500,NAN)==150&&one.take(2000,500,0)==150&&capAmount(500,NAN)==AmountCap&&capAmount(500,0)==AmountCap&&capAmount(500,5)==5);}   // a bad setting is the default
    CHECK(levelOf("stamina")==Level::Stamina&&levelOf("full")==Level::Full&&levelOf("job")==Level::Job&&!levelOf("")&&!levelOf("Full")&&std::string(levelName(Level::Full))=="full"&&std::string(levelName(Level::Job))=="job");
    CHECK(covers(Level::Stamina,Level::Stamina)&&covers(Level::Full,Level::Stamina)&&covers(Level::Full,Level::Full)&&!covers(Level::Stamina,Level::Full));   // opting in to stamina never covers full
    CHECK(covers(Level::Job,Level::Job)&&covers(Level::Full,Level::Job)&&covers(Level::Job,Level::Stamina)&&!covers(Level::Job,Level::Full)&&!covers(Level::Stamina,Level::Job));   // what the job says is not everything
    CHECK(of(Level::Job,true)==Level::Full&&of(Level::Job,false)==Level::Stamina&&of(Level::Full,false)==Level::Full&&of(Level::Stamina,true)==Level::Stamina);
    // A message that carries no amount (0, NaN; the live run's replays on our Sam read so): the game's own amount stands (keep, untouched), a tenth of the cap from the budget each
    CHECK(with([](In& x){x.amount=0;}).verdict==Verdict::keep&&with([](In& x){x.amount=NAN;}).verdict==Verdict::keep&&with([](In& x){x.amount=0;}).reason==ReasonNoAmount);
    {Budget b;In x;x.replay=true;x.hostileOn=true;x.facts.optedIn=x.facts.hostileRun=x.facts.running=x.facts.inWorld=true;x.facts.level=Level::Full;x.amount=0;
     int landed=0;for(int i=0;i<30;++i)if(decide(x,b,0).verdict==Verdict::keep)++landed;CHECK(landed==15);}
    // hostile_round_blood: blood on top of the game's own effect for a round whose own amount is 0, within the hit cap and the budget; 0 (the default) adds none
    {In x=in;x.amount=0;Budget f0;CHECK(decide(x,f0,0).blood==0);                                     // the default: the game's own effect only
     x.facts.roundBlood=40;Budget f1;auto r1=decide(x,f1,0);CHECK(r1.verdict==Verdict::keep&&r1.blood==40&&r1.reason==ReasonNoAmount);
     x.facts.roundBlood=500;Budget f2;CHECK(decide(x,f2,0).blood==100);                                // bounded by hostile_hit_cap (100)
     x.facts.hitCap=30;Budget f3;CHECK(decide(x,f3,0).blood==30);
     x.facts.hitCap=100;x.facts.roundBlood=100;x.facts.budget=150;Budget f4;auto a1=decide(x,f4,0),a2=decide(x,f4,1),a3=decide(x,f4,2);
     CHECK(a1.blood==100&&a2.blood==50&&a3.blood==0&&a3.verdict==Verdict::drop);                       // bounded by hostile_budget: 100, then 50, then none
     x.facts.level=Level::Stamina;Budget f5;CHECK(decide(x,f5,0).blood==0);                            // only under full
     x.facts.level=Level::Full;x.facts.down=true;Budget f6;CHECK(decide(x,f6,0).blood==0);            // never while down
     x.facts.down=false;x.replay=false;Budget f7;CHECK(decide(x,f7,0).blood==0);                       // only a replayed round
     x.replay=true;x.amount=7;Budget f8;CHECK(decide(x,f8,0).blood==0);                                // a round with its own amount is capped as before, no extra blood
     x.amount=0;x.facts.roundBlood=NAN;Budget f9;CHECK(decide(x,f9,0).blood==0);}
    // The floor: a loss never takes his blood below a fifth of the maximum, and a reading that is not a gauge takes nothing
    CHECK(bloodAfter(1000,1000,100).value()==900&&bloodAfter(300,1000,100).value()==200&&bloodAfter(250,1000,100).value()==200);
    CHECK(!bloodAfter(200,1000,100)&&!bloodAfter(100,1000,100)&&!bloodAfter(1000,1000,0)&&!bloodAfter(1000,1000,-5));
    CHECK(!bloodAfter(NAN,1000,10)&&!bloodAfter(500,0,10)&&!bloodAfter(500,2e6f,10)&&!bloodAfter(1500,1000,10)&&!bloodAfter(0,1000,10));
    CHECK(tackleSlot(true,true)==0x9E0&&tackleSlot(false,true)==0xA00&&tackleSlot(true,false)==0xA00);
    CHECK(tackleAttack(0x9E0)==0x157&&tackleAttack(0xA00)==0x158&&tackleAttack(0xA20)==0&&tackleAttackIs(0x157)&&tackleAttackIs(0x158)&&!tackleAttackIs(0x159));
}
}
int main(){
    view();detours();rules();
    if(failures){std::fprintf(stderr,"samdamage test: %u failure(s)\n",failures);return 1;}
    std::puts("samdamage: all checks passed");return 0;
}
