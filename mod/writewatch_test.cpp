// The write watch's bookkeeping without a game: DR7/DR6 encoding, the merge with other users of the registers, the
// handler's return registers, parsing and address helpers, slots, aggregation, limits, timeouts, the log's rate limit
// and the worker's thread sweeps. make writewatch-test (the Makefile runs it and its mutants).
#include "writewatch.h"
#include "btareas.h"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <thread>
#include "../common/test_support.h"
using namespace mod::writewatch;
namespace {
using Memory=testsup::Memory;
Hit hitAt(uint64_t rip,uint64_t caller,uint64_t value,uint32_t tid=7){
    Hit h;h.rip=rip;h.stack[0]=rip;h.stack[1]=caller;h.stack[2]=0x140000300;h.depth=3;h.value=value;h.tid=tid;
    for(unsigned k=0;k<Regs;++k)h.regs[k]=0x100+k+value;
    return h;}
Format game(){Format f;f.image=0x140000000;f.imageSize=0x8000000;f.module=[](uint64_t at){return at>=0x7ff800000000ull&&at<0x7ff800100000ull?"mod.dll+0x"+std::to_string(at-0x7ff800000000ull):std::string();};return f;}
bool has(const std::string& s,const std::string& part){return s.find(part)!=std::string::npos;}
}
int main(){
    // A read/write watch's value is never read inside the handler (the read would hit the same watch again).
    if(!readsValue(Type::Write)||readsValue(Type::ReadWrite)||readsValue(Type::Execute)){std::puts("FAIL readsValue");return 1;}
    try{
        // ---- DR7: L bit, R/W at 16+4n, LEN at 18+4n (1:00 2:01 8:10 4:11) ----
        REQUIRE(lenField(1)==0u&&lenField(2)==1u&&lenField(8)==2u&&lenField(4)==3u&&!lenField(3)&&!lenField(16));
        REQUIRE(dr7Bits(0,4,Type::Write)==(1ull|(1ull<<16)|(3ull<<18)));
        REQUIRE(dr7Bits(2,8,Type::ReadWrite)==((1ull<<4)|(3ull<<24)|(2ull<<26)));
        REQUIRE(dr7Bits(3,1,Type::Execute)==(1ull<<6));
        REQUIRE(dr7Bits(1,2,Type::Write)==((1ull<<2)|(1ull<<20)|(1ull<<22)));
        REQUIRE(dr7Bits(0,4,Type::Execute)==0&&dr7Bits(4,4,Type::Write)==0&&dr7Bits(0,3,Type::Write)==0);
        REQUIRE(slotMask(1)==((3ull<<2)|(0xfull<<20))&&enableBits(3)==(3ull<<6));
        // ---- DR6: only our slots, never a trap-flag step ----
        REQUIRE(slotsHit(0x5,0x1)==0x1&&slotsHit(0x5,0xf)==0x5&&slotsHit(0x2,0x1)==0);
        REQUIRE(slotsHit(0x4001,0xf)==0);
        // ---- merge: someone else's slot is left alone; ours rewritten or cleared ----
        {const uint64_t foreign=dr7Bits(1,8,Type::Write),want=dr7Bits(0,4,Type::Write)|dr7Bits(1,4,Type::ReadWrite);
            const auto m=merge(foreign|0x100,0,want);   // LE (bit 8) set by someone: kept
            REQUIRE(m.foreign==0x2&&(m.dr7&slotMask(1))==(foreign&slotMask(1))&&(m.dr7&slotMask(0))==(want&slotMask(0))&&(m.dr7&0x100));
            REQUIRE(m.write==0x1);
            const uint64_t ours=dr7Bits(2,4,Type::Write);
            const auto c=merge(ours,ours,0);   // ours before, nothing wanted: cleared, its DR2 written
            REQUIRE(c.foreign==0&&c.dr7==0&&c.write==0x4);
            const auto d=merge(dr7Bits(2,8,Type::Write),ours,0);   // changed by someone since: not ours any more
            REQUIRE(d.foreign==0x4&&d.dr7==dr7Bits(2,8,Type::Write)&&d.write==0);}
        // ---- the handler's return: DR6 cleared, RF for x, a slot past its limit disarmed on this thread ----
        {const uint64_t dr7=dr7Bits(0,4,Type::Write)|dr7Bits(1,1,Type::Execute)|dr7Bits(2,8,Type::Write);
            const std::array<Took,Slots> took{Took::Limit,Took::Recorded,Took::Recorded,Took::Recorded};
            const std::array<Type,Slots> type{Type::Write,Type::Execute,Type::Write,Type::Write};
            auto r=resume(dr7,0x3,0x246,0x3,took,type);
            REQUIRE(r.dr6==0&&(r.dr7&slotMask(0))==0&&(r.dr7&slotMask(1))==(dr7&slotMask(1))&&(r.dr7&slotMask(2))==(dr7&slotMask(2)));
            REQUIRE(r.eflags&ResumeFlag);
            const std::array<Took,Slots> late{Took::Late,Took::Idle,Took::Busy,Took::Recorded};
            auto q=resume(dr7,0x7,0x246,0x7,late,{Type::Write,Type::Write,Type::Write,Type::Write});
            REQUIRE((q.dr7&slotMask(0))==0&&(q.dr7&slotMask(1))==0&&(q.dr7&slotMask(2))==(dr7&slotMask(2))&&!(q.eflags&ResumeFlag));}
        // ---- parsing ----
        REQUIRE(!parse("watch 0x1000 T1","T2")&&!parse("watch 0x1000 T1","")&&!parse("watchx 0x1000 T1","T1")&&!parse("targetinfo T1","T1"));
        {auto c=parse("watch 0x1000 8 rw 60 100 T1","T1");REQUIRE(c&&c->error.empty()&&c->verb==Verb::Arm);
            REQUIRE(c->arm.where.base==Base::Raw&&c->arm.where.value==0x1000&&c->arm.len==8&&c->arm.type==Type::ReadWrite&&c->arm.secs==60&&c->arm.hits==100);}
        {auto c=parse("watch image+0x2518076 1 x T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.where.base==Base::Image&&c->arm.where.value==0x2518076&&c->arm.type==Type::Execute&&c->arm.len==1);}
        {auto c=parse("watch image+2518076 x 120 T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.where.value==0x2518076&&c->arm.len==1&&c->arm.secs==120);}
        {auto c=parse("watch image+0x2518076 4 x T1","T1");REQUIRE(c&&!c->error.empty());}
        {auto c=parse("watch group 3 member 0 entity +0xc8 8 w T1","T1");
            REQUIRE(c&&c->error.empty()&&c->arm.where.base==Base::Member&&c->arm.where.group==3&&c->arm.where.member==0&&c->arm.where.entity&&!c->arm.where.last);
            REQUIRE(c->arm.where.steps.size()==1&&!c->arm.where.steps[0].deref&&c->arm.where.steps[0].add==0xc8&&c->arm.len==8);
            REQUIRE(c->arm.where.text=="group 3 member 0 entity +0xc8");}
        {auto c=parse("watch group last member 1 +0x24 T1","T1");
            REQUIRE(c&&c->error.empty()&&c->arm.where.last&&!c->arm.where.entity&&c->arm.len==4&&c->arm.type==Type::Write&&c->arm.secs==DefaultSecs&&c->arm.hits==DefaultHits);}
        {auto c=parse("watch porter +0x178 * +0x6c -0x4 1 rw T1","T1");
            REQUIRE(c&&c->error.empty()&&c->arm.where.base==Base::Porter&&c->arm.where.steps.size()==4&&c->arm.where.steps[1].deref&&c->arm.where.steps[3].add==-4&&c->arm.len==1);}
        {auto c=parse("watch gazer 2 +0x24 4 w 120 T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.where.base==Base::Gazer&&c->arm.where.index==2&&c->arm.secs==120);}
        {auto c=parse("watch hunter 0 +0x24 T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.where.base==Base::Hunter);}
        {auto c=parse("watch body 1 +0xc8 8 T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.where.base==Base::Body&&c->arm.where.index==1&&c->arm.len==8);}
        {auto c=parse("watch hit 0 rbx +0x6c 1 rw T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.where.base==Base::Hit&&c->arm.where.index==0&&c->arm.where.reg==1);}
        {auto c=parse("watch 0x1000 w 30 T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.len==4&&c->arm.secs==30);}
        {auto c=parse("watch 0x1000 2 10 50 T1","T1");REQUIRE(c&&c->error.empty()&&c->arm.len==2&&c->arm.secs==10&&c->arm.hits==50);}
        {auto c=parse("watch off T1","T1");REQUIRE(c&&c->verb==Verb::Off&&!c->slot);}
        {auto c=parse("watch off 2 T1","T1");REQUIRE(c&&c->verb==Verb::Off&&c->slot==2u);}
        {auto c=parse("watch list T1","T1");REQUIRE(c&&c->verb==Verb::List&&c->error.empty());}
        {auto c=parse("watchreport T1","T1");REQUIRE(c&&c->verb==Verb::Report&&!c->slot);}
        {auto c=parse("watchreport 3 T1","T1");REQUIRE(c&&c->verb==Verb::Report&&c->slot==3u);}
        for(const char* bad:{"watch 0x1000 3 T1","watch 0x1000 w 0 T1","watch 0x1000 4 w 30 100 7 T1","watch porter +24 T1","watch 4096 T1",
                             "watch hit 4 rax T1","watch hit 0 rip T1","watch group 1 member T1","watch off 4 T1","watchreport 9 T1","watch 0x1000 w rw T1",
                             "watch 0x1000 w 30 2000000 T1","watch T1"}){
            auto c=parse(bad,"T1");if(!c||c->error.empty())throw std::runtime_error(std::string("accepted: ")+bad);}
        // ---- follow and check ----
        {Memory m;m.put<uint64_t>(0x5000,0x6000);m.put<uint64_t>(0x6010,0);
            Read8 r=[&](uint64_t at,uint64_t& v){return m.read(at,&v,8);};std::string why;
            auto a=follow(0x4ff0,{{false,0x10},{true,0},{false,0x6c}},r,why);REQUIRE(a==0x606cu);
            REQUIRE(!follow(0x6010,{{true,0}},r,why)&&has(why,"null"));
            REQUIRE(!follow(0x9000,{{true,0}},r,why)&&has(why,"unreadable"));}
        REQUIRE(check(0x1004,4,Type::Write).empty()&&!check(0x1002,4,Type::Write).empty()&&!check(0x1001,2,Type::ReadWrite).empty());
        REQUIRE(!check(0,1,Type::Write).empty()&&!check(0xffff800000001000ull,8,Type::Write).empty()&&check(0x140001003,1,Type::Execute).empty());
        // ---- the gate ----
        REQUIRE(refusal({true,false,true,""}).empty()&&!refusal({false,false,true,""}).empty()&&!refusal({true,true,true,""}).empty());
        REQUIRE(refusal({true,false,false,"off Windows"})=="off Windows");
        // ---- slots, the wanted registers ----
        {Table t;Controller c(t);Arm a;a.len=4;a.type=Type::Write;a.secs=10;a.hits=1000;
            for(unsigned i=0;i<Slots;++i){auto r=c.arm(a,0x10000+0x100*i,0,1000,"slot");REQUIRE(r.slot==i);}
            REQUIRE(!c.arm(a,0x20000,0,1000,"fifth").slot);
            const auto& d=c.desired();REQUIRE(d.dr[2]==0x10200&&d.dr7==(dr7Bits(0,4,Type::Write)|dr7Bits(1,4,Type::Write)|dr7Bits(2,4,Type::Write)|dr7Bits(3,4,Type::Write)));
            const uint64_t g=d.generation;
            REQUIRE(c.off(1)==std::vector<unsigned>{1});
            REQUIRE(c.desired().generation==g+1&&(c.desired().dr7&slotMask(1))==0&&c.desired().dr[1]==0&&(c.desired().dr7&slotMask(0)));
            REQUIRE(!c.arm(a,0x10000,0,1000,"again").slot);   // slot 0 watches it already
            auto r=c.arm(a,0x10100,0,1000,"reuse");REQUIRE(r.slot==1u);
            REQUIRE(!c.arm(a,0x10002,0,1000,"misaligned").slot);
            REQUIRE(c.off(std::nullopt).size()==4&&c.desired().dr7==0&&!c.any());}
        // ---- runs: `watch off` ends one; the next takes slots 0.. in order and `hit S` never reads an earlier run ----
        {Table t;Controller c(t);Arm a;a.len=4;a.type=Type::Write;a.hits=1000;
            REQUIRE(c.arm(a,0x70000,0,0,"quad body").slot==0u&&c.arm(a,0x70100,0,0,"quad actor").slot==1u);
            t.record(1,hitAt(0x140001000,0x140002000,0x9));
            REQUIRE(c.reg(1,1)==0x101u+0x9);
            REQUIRE(c.off(std::nullopt).size()==2);
            // The live ww3 sequence: three new watches, then `hit 1 rbx` before slot 1 saw anything.
            a.type=Type::Execute;a.len=1;
            REQUIRE(c.arm(a,0x142518065,0,0,"image+0x2518065").slot==0u);
            std::string why;REQUIRE(!c.reg(1,1,&why)&&has(why,"before the last `watch off`"));
            REQUIRE(c.arm(a,0x142518076,0,0,"image+0x2518076").slot==1u&&c.arm(a,0x14251808f,0,0,"image+0x251808f").slot==2u);
            REQUIRE(!c.reg(1,1,&why)&&has(why,"slot 1 (image+0x2518076) has no hit yet"));
            t.record(1,hitAt(0x142518076,0x1424ffa95,0x5));REQUIRE(c.reg(1,1)==0x101u+0x5);
            // Within a run a cleared slot's table is kept while a fresh slot is left, and its hit still chains.
            REQUIRE(c.off(1u).size()==1&&c.reg(1,1)==0x101u+0x5&&c.arm(a,0x142518090,0,0,"next").slot==3u);
            // `watch off` with nothing armed still ends the run.
            c.off(std::nullopt);REQUIRE(c.off(std::nullopt).empty()&&!c.reg(1,1,&why));
            REQUIRE(!c.reg(3,1,&why)&&!c.reg(0,9,&why));
            Table u;Controller n(u);REQUIRE(!n.reg(2,0,&why)&&has(why,"never armed"));}
        // ---- the self-test: an execute watch on the frame loop's return, PASS or FAIL in its report ----
        {auto p=parse("watch selftest T1","T1");
            REQUIRE(p&&p->error.empty()&&p->verb==Verb::Arm&&p->arm.selftest&&p->arm.where.base==Base::Image&&p->arm.where.value==0x263d2ae);
            REQUIRE(p->arm.type==Type::Execute&&p->arm.len==1&&p->arm.secs==SelfTestSecs&&p->arm.hits==SelfTestHits&&p->arm.where.text=="selftest");
            REQUIRE(!parse("watch selftest 9 T1","T1")->error.empty());
            Table t;Controller c(t);
            REQUIRE(c.arm(p->arm,0x140000000+SelfTestRva,0,0,"selftest").slot==0u&&c.desired().dr7==dr7Bits(0,1,Type::Execute));
            auto r=c.report(0,game());REQUIRE(has(r.back(),"WATCH selftest slot 0 waiting"));
            t.record(0,hitAt(0x140000000+SelfTestRva,0x140001000,0,42));t.record(0,hitAt(0x140000000+SelfTestRva,0x140001000,0,42));
            c.expire(6000);r=c.report(0,game());
            REQUIRE(has(r.back(),"WATCH selftest slot 0 PASS")&&has(r.back(),"fired 2 times, first on thread 42"));
            Table u;Controller d(u);d.arm(p->arm,0x140000000+SelfTestRva,0,0,"selftest");d.expire(6000);
            r=d.report(0,game());REQUIRE(has(r.back(),"FAIL")&&has(r.back(),"(timeout)"));
            REQUIRE(selftestVerdict(1,0,false,0,"off").find("FAIL")!=std::string::npos&&selftestVerdict(1,3,true,5,"").find("PASS")!=std::string::npos);
            Arm plain;Table v;Controller e(v);e.arm(plain,0x80000,0,0,"plain");REQUIRE(!has(e.report(0,game()).back(),"selftest"));}
        // ---- aggregation: (RIP, caller), the shadow value, masks, rows ----
        {Table t;Controller c(t);Arm a;a.len=1;a.type=Type::Write;a.hits=100000;
            auto s=c.arm(a,0x30001,0x5,0,"byte");REQUIRE(s.slot==0u);
            REQUIRE(t.record(0,hitAt(0x140001000,0x140002000,0x7))==Took::Recorded);
            REQUIRE(t.record(0,hitAt(0x140001000,0x140002000,0x1ff))==Took::Recorded);
            REQUIRE(t.record(0,hitAt(0x140001000,0x140003000,0x2))==Took::Recorded);
            Copy k;REQUIRE(t.copy(0,k)&&k.rows==2&&k.hits==3);
            REQUIRE(k.row[0].count==2&&k.row[0].before==0x5&&k.row[0].first==0x7&&k.row[0].last==0xff);
            REQUIRE(k.row[1].count==1&&k.row[1].before==0xff&&k.row[1].first==0x2);
            REQUIRE(c.reg(0,1)==0x101u+0x7);
            for(unsigned i=0;i<MaxRows;++i)t.record(0,hitAt(0x140010000+i,0,1));
            REQUIRE(t.copy(0,k)&&k.rows==MaxRows&&k.overflow==2);
            auto rep=c.report(0,game());REQUIRE(rep.size()==1+MaxRows&&has(rep[0],"WATCH slot 0 0x30001 (byte) len 1 w hits 35 rows 32 overflow 2"));
            REQUIRE(has(rep[1],"rip image+0x1000 count 2")&&has(rep[1],"value 0x5->0x7 last 0xff")&&has(rep[1],"stack image+0x1000<image+0x2000<image+0x300"));}
        // ---- x: no shadow, the registers first and last; other modules named ----
        {Table t;Controller c(t);Arm a;a.len=1;a.type=Type::Execute;
            c.arm(a,0x142518076,0,0,"image+0x2518076");
            t.record(0,hitAt(0x142518076,0x7ff800000040ull,0x11));t.record(0,hitAt(0x142518076,0x7ff800000040ull,0x22));
            auto rep=c.report(0,game());REQUIRE(rep.size()==2&&!has(rep[1]," value ")&&has(rep[1],"rbx=0x112")&&has(rep[1],"last rax=0x122")&&has(rep[1],"mod.dll+0x64"));}
        // ---- limits and timeouts ----
        {Table t;Controller c(t);Arm a;a.secs=5;a.hits=3;
            c.arm(a,0x40000,0,1000,"limit");
            REQUIRE(t.record(0,hitAt(1,2,1))==Took::Recorded&&t.record(0,hitAt(1,2,2))==Took::Recorded&&t.record(0,hitAt(1,2,3))==Took::Limit);
            REQUIRE(t.record(0,hitAt(1,2,4))==Took::Late);
            Copy k;REQUIRE(t.copy(0,k)&&k.row[0].count==3&&k.late==1);
            auto e=c.expire(1001);REQUIRE(e.size()==1&&e[0].first==0&&e[0].second=="hits"&&c.desired().dr7==0);
            REQUIRE(t.record(0,hitAt(1,2,5))==Took::Idle);
            auto l=c.list(1001,{});REQUIRE(has(l[0],"cleared (hits)"));
            a.hits=1000;c.arm(a,0x40008,0,1000,"time");
            REQUIRE(c.expire(5999).empty());
            auto f=c.expire(6000);REQUIRE(f.size()==1&&f[0].second=="timeout");}
        // ---- the log's rate limit: new rows a few at a time, each once ----
        {Table t;Controller c(t);Arm a;c.arm(a,0x50000,0,0,"rate");
            for(unsigned i=0;i<10;++i)t.record(0,hitAt(0x140000000+i*0x10,0,i));
            auto one=c.fresh(game(),8);REQUIRE(one.size()==8&&has(one[0],"WATCH new slot 0 #0 rip image+0x0"));
            auto two=c.fresh(game(),8);REQUIRE(two.size()==2&&has(two[1],"#9"));
            REQUIRE(c.fresh(game(),8).empty());
            t.record(0,hitAt(0x140000000,0,1));REQUIRE(c.fresh(game(),8).empty());}
        // ---- many threads at once: every hit counted somewhere ----
        {Table t;Controller c(t);Arm a;a.hits=MaxHits;c.arm(a,0x60000,0,0,"threads");
            std::vector<std::thread> ts;for(unsigned n=0;n<4;++n)ts.emplace_back([&t,n]{for(unsigned i=0;i<20000;++i)t.record(0,hitAt(0x140000000+(i%8),n,i,n));});
            for(auto& x:ts)x.join();
            Copy k;REQUIRE(t.copy(0,k));uint64_t sum=0;for(unsigned i=0;i<k.rows;++i)sum+=k.row[i].count;
            REQUIRE(k.hits==80000&&sum+k.busy+k.overflow==80000&&k.rows==32);}
        // ---- sweeps: all threads at a new generation, new ones later, failures retried, exited forgotten ----
        {Sweep s;auto p=s.plan({10,11,12},1);REQUIRE(p.size()==3&&p[0].fresh);
            s.done(10,0x1,1);s.done(11,0x1,1);   // 12 failed: never set, so it holds nothing of ours
            REQUIRE(s.settled(1));
            p=s.plan({10,11,12,13},1);REQUIRE(p.size()==2&&p[0].tid==12&&p[1].tid==13&&p[1].fresh);
            s.done(12,0x1,1);s.done(13,0x1,1);REQUIRE(s.settled(1)&&s.size()==4);
            p=s.plan({10,13},2);REQUIRE(s.size()==2&&p.size()==2&&p[0].last==0x1&&!p[0].fresh);
            s.done(10,0,2);REQUIRE(!s.settled(2));s.done(13,0,2);REQUIRE(s.settled(2));}
        // ---- gazers: the actor manager's gazer units, hunting or not, nearest first ----
        {namespace bt=mod::btareas;Memory m;const uint64_t B=0x140000000,M=0x200000000,U=0x200001000,A=0x200002000;
            m.put<uint64_t>(B+bt::ActorManagerSlot,M);m.put<int32_t>(M+0x440,2);m.put<uint64_t>(M+0x448,M+0x800);
            m.put<uint64_t>(M+0x800,U);m.put<uint64_t>(M+0x808,0x200009000);m.put<uint64_t>(0x200009000,B+0x1234);   // a unit of another class
            m.put<uint64_t>(U,B+bt::GazerUnitVtable);m.put<uint32_t>(U+bt::UnitPool,4);m.put<uint64_t>(U+bt::UnitActors,A);
            const double xs[4]={50,10,30,5};const uint32_t st[4]={0,0,2,0};const uint8_t live[4]={1,1,1,0};
            for(unsigned i=0;i<4;++i){const uint64_t a=0x200003000+0x400*i;m.put<uint64_t>(A+8*i,a);m.put<uint8_t>(a+bt::ActorLive,live[i]);
                m.put<uint32_t>(a+bt::GazerState,st[i]);m.put<double>(a+bt::ActorPos,xs[i]);m.put<double>(a+bt::ActorPos+8,0.0);m.put<double>(a+bt::ActorPos+16,0.0);}
            mod::discovery::Sampler s([&](uint64_t at,void* p,size_t n){return m.read(at,p,n);},B);
            auto rest=gazers(s,{0,0,0},false);REQUIRE(rest.size()==2&&rest[0].actor==0x200003400&&rest[1].actor==0x200003000);
            auto hunt=gazers(s,{0,0,0},true);REQUIRE(hunt.size()==1&&hunt[0].actor==0x200003800&&hunt[0].state==2&&hunt[0].distance==30);}
        // ---- `group last`: the newest live group (a live run named group 1 while its MULEs were group 14) ----
        {const std::map<uint32_t,bool> groups{{1,false},{3,true},{14,true},{20,false}};
            REQUIRE(newestLive(groups,[](bool alive){return alive;})==14);
            REQUIRE(newestLive(std::map<uint32_t,bool>{{2,false}},[](bool alive){return alive;})==0);}
        // ---- formatting ----
        REQUIRE(where(0x140123000,game())=="image+0x123000"&&where(0x7ff800000010ull,game())=="mod.dll+0x16"&&where(0x1000,game())=="0x1000");
        // Off Windows there is no engine: it says so.
        {std::string why;
#ifndef _WIN32
            REQUIRE(!engine::available(why)&&!why.empty());
#else
            (void)why;
#endif
        }
        std::cout<<"writewatch tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
