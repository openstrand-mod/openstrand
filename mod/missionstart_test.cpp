// Mission start transition probe (missionstart.h) over fake memory: the instance/record/graph-cache decode, the
// allowlist, the rate limit, the bounded rings, the exact MSTART lines, and the pins.
#include "missionstart.h"
#include "../common/test_support.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
using namespace mod::missionstart;
namespace {
constexpr uint64_t Base=0x140000000;
uint8_t byte(uint64_t v,int i){return uint8_t(v>>(8*i));}
void put64(uint8_t* p,uint64_t v){for(int i=0;i<8;++i)p[i]=byte(v,i);}
void put32(uint8_t* p,uint32_t v){for(int i=0;i<4;++i)p[i]=byte(v,i);}
void put16(uint8_t* p,uint16_t v){for(int i=0;i<2;++i)p[i]=byte(v,i);}

void decoding(){
    uint8_t r[RecordBytes]={};
    put64(r+RecordMission,270);put16(r+RecordState,4);r[RecordResult]=2;put32(r+RecordFlags,0x800);
    Record rec;CHECK(decodeRecord(r,RecordBytes,rec)&&rec.ok&&rec.mission==270&&rec.state==4&&rec.result==2&&rec.flags==0x800);
    CHECK(!decodeRecord(r,RecordBytes-1,rec));
    uint8_t i[InstanceBytes]={};
    put64(i+InstanceResource,0x222);put64(i+InstanceRecord,0x333);put16(i+InstanceFlags,1);
    Instance inst;CHECK(decodeInstance(i,InstanceBytes,inst)&&inst.ok&&inst.resource==0x222&&inst.record==0x333&&inst.flags==1);
    CHECK(!decodeInstance(i,InstanceBytes-1,inst));
}

void allowance_and_rate(){
    CHECK(detailMission(270));
    CHECK(!detailMission(269)&&!detailMission(271)&&!detailMission(0)&&!detailMission(0xffffffffu));
    Rate r;
    CHECK(r.allow(Fn::Transition,270,1000));CHECK(!r.allow(Fn::Transition,270,1500));   // one per second
    CHECK(r.allow(Fn::Transition,270,2000));
    CHECK(r.suppressed()==1);
    CHECK(r.allow(Fn::Progress,270,2000));                                             // another function has its own slot
    Rate b;for(uint64_t m=1;m<=MaxRateSlots+8;++m)b.allow(Fn::Transition,m,0);         // the table itself is bounded
    CHECK(b.suppressed()>=8);
    Rate z;z.allow(Fn::Transition,270,0);z.reset();CHECK(z.allow(Fn::Transition,270,0));
}

void formatting(){
    Record rec;rec.ok=true;rec.mission=270;rec.state=4;rec.result=2;rec.flags=0;
    Detail d;d.instanceRead=true;d.instanceFlags=1;
    CHECK(format(Fn::Transition,rec,d)=="MSTART transition mission=270 state=4 result=2 flags=0x0 iflags=0x1");
    d.resourceRead=true;d.progressFact=0x1234;d.factDbRead=true;d.factDbPresent=true;
    const uint8_t uuid[16]={0x7a,0x85,0x78,0xdd,0xe7,0xec,0x4a,0x44,0x9b,0x33,0xc2,0x1e,0xbe,0x24,0x15,0x97};
    std::memcpy(d.uuid,uuid,sizeof uuid);d.uuidRead=true;
    CHECK(format(Fn::Progress,rec,d)=="MSTART progress mission=270 state=4 result=2 flags=0x0 iflags=0x1 "
          "progress_fact=0x1234 fact_uuid=7a8578dd-e7ec-4a44-9b33-c21ebe241597 fact_db=1");
    d.progressFact=0;d.factDbRead=false;d.uuidRead=false;
    CHECK(format(Fn::Progress,rec,d).find("progress_fact=0x0 fact_uuid=absent fact_db=unknown")!=std::string::npos);
    d.resourceRead=false;d.progressFact=0;
    CHECK(format(Fn::Progress,rec,d).find("progress_fact=unknown fact_uuid=absent")!=std::string::npos);
    Detail g;g.graphFound=1;g.graphRead=true;g.graph=0x111;g.program1=0x222;
    CHECK(format(Fn::Programs,rec,g)=="MSTART programs mission=270 state=4 result=2 flags=0x0 found=1 graph=0x111 prog1=0x222 prog2=0x0");
    g.graphFound=0;CHECK(format(Fn::Programs,rec,g)=="MSTART programs mission=270 state=4 result=2 flags=0x0 found=0 graph=0x0 prog1=0x0 prog2=0x0");
    g.graphFound=-1;g.graphBounded=true;CHECK(format(Fn::Programs,rec,g)=="MSTART programs mission=270 state=4 result=2 flags=0x0 found=unknown bounded=1");
    g.graphBounded=false;CHECK(format(Fn::Programs,rec,g).find("found=unknown")!=std::string::npos);
    Counts c;c.calls[0]=1;c.calls[1]=2;c.calls[2]=3;c.detail=4;c.other=5;c.limited=6;
    CHECK(countersLine(c).rfind("MSTART counters transition=1 progress=2 programs=3 detail=4 other=5 limited=6 ring_dropped=",0)==0);
}

struct Fake : testsup::Memory {
    const uint64_t inst=0x200000,record=0x210000,resource=0x220000,fact=0x230000,cache=0x240000,slots=0x250000,graph=0x260000;
    Fake(){
        zero(inst,InstanceBytes);zero(record,RecordBytes);zero(resource+ResourceProgressFact,8);
        zero(fact+8,16);zero(Base+FactDatabaseRva,8);zero(cache+0x08,8);zero(cache+0x14,4);
        zero(slots,2*SlotSize);zero(graph+GraphProgram1,0x18);
        put(inst+InstanceResource,resource);put(inst+InstanceRecord,record);put(inst+InstanceFlags,uint16_t(1));
        mission(270);put(record+RecordState,uint16_t(4));bytes[record+RecordResult]=2;put(record+RecordFlags,uint32_t(0));
        put(resource+ResourceProgressFact,fact);
        const uint8_t uuid[16]={0x7a,0x85,0x78,0xdd,0xe7,0xec,0x4a,0x44,0x9b,0x33,0xc2,0x1e,0xbe,0x24,0x15,0x97};
        put_bytes(fact+8,uuid,sizeof uuid);
        put(Base+FactDatabaseRva,uint64_t(0x12345678));
        put(cache+0x08,slots);put(cache+0x14,uint32_t(2));
        put(slots+SlotSize+SlotUsed,uint32_t(1));put(slots+SlotSize+SlotMission,uint64_t(270));put(slots+SlotSize+SlotGraph,graph);
        put(graph+GraphProgram1,uint64_t(0xaaa));put(graph+GraphProgram2,uint64_t(0xbbb));
    }
    void mission(uint64_t id){put(record+RecordMission,id);}
};

void observing(){
    Fake f;
    {
        Probe p;auto o=p.handle(Fn::Transition,f.inst,0,Base,0,f.reader());
        CHECK(o.kind==OutcomeKind::Detailed);
        CHECK(o.line=="MSTART transition mission=270 state=4 result=2 flags=0x0 iflags=0x1");
        CHECK(p.counts().calls[0]==1&&p.counts().detail==1&&p.counts().other==0);
    }
    {
        Probe p;auto o=p.handle(Fn::Progress,f.inst,0,Base,0,f.reader());
        CHECK(o.kind==OutcomeKind::Detailed);
        CHECK(o.line=="MSTART progress mission=270 state=4 result=2 flags=0x0 iflags=0x1 progress_fact=0x230000 "
              "fact_uuid=7a8578dd-e7ec-4a44-9b33-c21ebe241597 fact_db=1");
        // a fact UUID that cannot be read, and no database pointer
        Fake u;u.deny(u.fact+8,16);u.put(Base+FactDatabaseRva,uint64_t(0));
        Probe q;auto qo=q.handle(Fn::Progress,u.inst,0,Base,0,u.reader());
        CHECK(qo.kind==OutcomeKind::Detailed&&qo.line.find("fact_uuid=unreadable fact_db=0")!=std::string::npos);
    }
    {
        Probe p;auto o=p.handle(Fn::Programs,f.cache,f.record,Base,0,f.reader());
        CHECK(o.kind==OutcomeKind::Detailed);
        CHECK(o.line=="MSTART programs mission=270 state=4 result=2 flags=0x0 found=1 graph=0x260000 prog1=0xaaa prog2=0xbbb");
        // an entry that is not the mission's: no graph
        Fake n;n.put(n.slots+SlotSize+SlotMission,uint64_t(271));
        Probe q;auto qo=q.handle(Fn::Programs,n.cache,n.record,Base,0,n.reader());
        CHECK(qo.kind==OutcomeKind::Detailed&&qo.line.find("found=0")!=std::string::npos);
        // an absurd slot count is refused, not scanned
        Fake b;b.put(b.cache+0x14,uint32_t(MaxGraphSlots+1));
        Probe z;auto zo=z.handle(Fn::Programs,b.cache,b.record,Base,0,b.reader());
        CHECK(zo.kind==OutcomeKind::Detailed&&zo.detail.graphBounded&&zo.line.find("found=unknown bounded=1")!=std::string::npos);
    }
    {
        Probe p;auto o=p.handle(Fn::Transition,f.inst,0,Base,0,f.reader());
        CHECK(o.kind==OutcomeKind::Detailed);
        CHECK(p.handle(Fn::Transition,f.inst,0,Base,500,f.reader()).kind==OutcomeKind::Limited);
        CHECK(p.handle(Fn::Transition,f.inst,0,Base,1000,f.reader()).kind==OutcomeKind::Detailed);
        CHECK(p.counts().calls[0]==3&&p.counts().detail==2&&p.counts().limited==1);
    }
    {
        Fake o;o.mission(271);
        Probe p;auto r=p.handle(Fn::Transition,o.inst,0,Base,0,o.reader());
        CHECK(r.kind==OutcomeKind::Other&&p.counts().other==1&&p.counts().detail==0);
        Fake n;n.deny(n.inst,InstanceBytes);
        Probe q;CHECK(q.handle(Fn::Transition,n.inst,0,Base,0,n.reader()).kind==OutcomeKind::Other);
    }
}

void ring(){
    drain();
    for(size_t i=0;i<MaxRing+10;++i)push("MSTART line "+std::to_string(i));
    auto d=drain();
    CHECK(d.size()==MaxRing&&d.back()=="MSTART line "+std::to_string(MaxRing-1)&&lost()==10);
}

void stub(){
    const std::vector<uint8_t> stolen={0x40,0x56,0x48,0x83,0xec,0x30};
    auto b=stubBytes(1,stolen,0x1122334455667788ull,0x99aabbccddeeff00ull);
    CHECK(std::search(b.begin(),b.end(),stolen.begin(),stolen.end())!=b.end());
    auto has=[&](uint64_t v){std::vector<uint8_t> x(8);for(int i=0;i<8;++i)x[i]=byte(v,i);return std::search(b.begin(),b.end(),x.begin(),x.end())!=b.end();};
    CHECK(has(0x1122334455667788ull)&&has(0x99aabbccddeeff00ull));
}

void pinned(){
    CHECK(pins().size()==3&&pins()[0].rva==TransitionRva&&pins()[1].rva==ProgressRva&&pins()[2].rva==ProgramsRva);
    for(auto& p:pins())CHECK(p.bytes.size()>=32);
    // wrong bytes: refused
    {
        testsup::Memory bad;mod::discovery::Sampler s(bad.reader(),Base);
        s.sections.push_back({Base,0x40000000,true});
        CHECK(!verify(s).empty());
    }
    // this build's prologues: accepted
    {
        const uint64_t base=0x150000000;testsup::Memory good;
        for(auto& p:pins()){std::vector<uint8_t> b;for(auto v:p.bytes)b.push_back(uint8_t(v));good.put_bytes(base+p.rva,b.data(),b.size());}
        mod::discovery::Sampler s(good.reader(),base);s.sections.push_back({base,0x40000000,true});
        CHECK(verify(s).empty());
#ifndef _WIN32
        CHECK(!installed());
        bool threw=false;try{install(s);}catch(const std::exception&){threw=true;}
        CHECK(threw&&!installed());
#endif
    }
}
}
int main(){
    decoding();allowance_and_rate();formatting();observing();ring();stub();pinned();
    if(failures)std::printf("%u failures\n",failures);else std::printf("missionstart ok\n");
    return failures?1:0;
}
