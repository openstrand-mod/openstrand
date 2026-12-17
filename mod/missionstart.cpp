#include "missionstart.h"
#include "image.h"
#include "safecopy.h"
#include "timing.h"
#include <atomic>
#include <cstring>
#include <initializer_list>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#include "codepatch.h"
#endif
namespace mod::missionstart {
namespace {
template <class T> T load(const uint8_t* p){T v{};std::memcpy(&v,p,sizeof v);return v;}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
std::string uuidText(const uint8_t* u){
    static const char digits[]="0123456789abcdef";
    std::string s;s.reserve(36);
    for(int i=0;i<16;++i){
        if(i==4||i==6||i==8||i==10)s.push_back('-');
        s.push_back(digits[u[i]>>4]);s.push_back(digits[u[i]&0xf]);
    }
    return s;
}
}
bool xboxBuild(const mod::image::Map* m){return m&&m->name&&std::strcmp(m->name,"xbox")==0;}
const char* fnName(Fn fn){
    switch(fn){
    case Fn::Transition:return "transition";
    case Fn::Progress:return "progress";
    case Fn::Programs:return "programs";
    }
    return "unknown";
}
bool decodeInstance(const uint8_t* p,size_t n,Instance& out){
    out=Instance{};
#ifndef MUTANT_MISSIONSTART_BOUNDS
    if(!p||n<InstanceBytes)return false;
#else
    if(!p)return false;
#endif
    out.resource=load<uint64_t>(p+InstanceResource);
    out.record=load<uint64_t>(p+InstanceRecord);
    out.flags=load<uint16_t>(p+InstanceFlags);
    out.ok=true;return true;
}
bool decodeRecord(const uint8_t* p,size_t n,Record& out){
    out=Record{};
#ifndef MUTANT_MISSIONSTART_BOUNDS
    if(!p||n<RecordBytes)return false;
#else
    if(!p)return false;
#endif
    out.mission=load<uint64_t>(p+RecordMission);
    out.state=load<uint16_t>(p+RecordState);
    out.result=p[RecordResult];
    out.flags=load<uint32_t>(p+RecordFlags);
    out.ok=true;return true;
}
bool detailMission(uint64_t mission){
#ifndef MUTANT_MISSIONSTART_ALLOWLIST
    return mission==DefaultMission;
#else
    (void)mission;return true;
#endif
}
bool Rate::allow(Fn fn,uint64_t mission,double nowMs){
    for(size_t i=0;i<used_;++i)if(slots_[i].fn==fn&&slots_[i].mission==mission){
#ifndef MUTANT_MISSIONSTART_RATE
        if(nowMs-slots_[i].at<DetailIntervalMs){++suppressed_;return false;}
#endif
        slots_[i].at=nowMs;return true;
    }
    if(used_>=MaxRateSlots){++suppressed_;return false;}
    slots_[used_++]={true,fn,mission,nowMs};return true;
}
void Rate::reset(){used_=0;suppressed_=0;}
std::string format(Fn fn,const Record& r,const Detail& d){
    std::ostringstream o;
    o<<"MSTART "<<fnName(fn)<<" mission="<<std::dec<<r.mission<<" state="<<r.state
     <<" result="<<unsigned(r.result)<<" flags="<<hex(r.flags);
    if(fn!=Fn::Programs)o<<" iflags="<<hex(d.instanceFlags);
    if(fn==Fn::Progress){
        o<<" progress_fact="<<(d.resourceRead?hex(d.progressFact):std::string("unknown"));
        o<<" fact_uuid=";
        if(!d.resourceRead||!d.progressFact)o<<"absent";
        else if(!d.uuidRead)o<<"unreadable";
        else o<<uuidText(d.uuid);
        o<<" fact_db="<<(!d.factDbRead?std::string("unknown"):(d.factDbPresent?std::string("1"):std::string("0")));
    }else if(fn==Fn::Programs){
        if(d.graphBounded)o<<" found=unknown bounded=1";
        else if(d.graphFound<0)o<<" found=unknown";
        else if(!d.graphFound)o<<" found=0 graph=0x0 prog1=0x0 prog2=0x0";
        else{
            o<<" found=1 graph="<<hex(d.graph)<<" prog1="<<(d.graphRead?hex(d.program1):std::string("unreadable"))
             <<" prog2="<<(d.graphRead?hex(d.program2):std::string("unreadable"));
        }
    }
    return o.str();
}
std::string countersLine(const Counts& c){
    std::ostringstream o;
    o<<"MSTART counters transition="<<c.calls[0]<<" progress="<<c.calls[1]<<" programs="<<c.calls[2]
     <<" detail="<<c.detail<<" other="<<c.other<<" limited="<<c.limited<<" ring_dropped="<<lost();
    return o.str();
}
namespace {
// The graph's two program pointers (+0x08 StartScript, +0x10 StartScriptDontExecWhenEntry).
void readGraph(uint64_t graph,Detail& d,const Reader& read){
    d.graphFound=1;d.graph=graph;
    if(!graph)return;
    uint8_t programs[0x18];
    if(read(graph+GraphProgram1,programs,sizeof programs)){
        d.graphRead=true;d.program1=load<uint64_t>(programs);d.program2=load<uint64_t>(programs+8);
    }
}
void scanCache(uint64_t cache,uint64_t mission,Detail& d,const Reader& read){
    if(!cache)return;
    uint32_t count=0;uint64_t slots=0;
    if(!read(cache+CacheCount,&count,4)||!read(cache+CacheSlots,&slots,8))return;
#ifndef MUTANT_MISSIONSTART_BOUNDS
    if(count>MaxGraphSlots){d.graphBounded=true;return;}
#endif
    for(uint32_t i=0;i<count;++i){
        uint8_t slot[SlotSize];
        if(!read(slots+uint64_t(i)*SlotSize,slot,SlotSize))return;
        if(load<uint32_t>(slot+SlotUsed)==0)continue;
        if(load<uint64_t>(slot+SlotMission)!=mission)continue;
        readGraph(load<uint64_t>(slot+SlotGraph),d,read);
        return;
    }
    d.graphFound=0;
}
}
Outcome Probe::handle(Fn fn,uint64_t a0,uint64_t a1,mod::ImageBase base,double nowMs,const Reader& read){
    Outcome out;
    const unsigned index=unsigned(fn);
    if(index<1||index>3){++counts_.other;return out;}
    ++counts_.calls[index-1];
    Instance instance;Record record;
    if(fn==Fn::Programs){
        uint8_t buffer[RecordBytes]{};
        if(read(a1,buffer,RecordBytes))decodeRecord(buffer,RecordBytes,record);
    }else{
        uint8_t buffer[InstanceBytes]{};
        if(read(a0,buffer,InstanceBytes)&&decodeInstance(buffer,InstanceBytes,instance)){
            out.detail.instanceRead=true;out.detail.instanceFlags=instance.flags;
            uint8_t recordBytes[RecordBytes]{};
            if(instance.record&&read(instance.record,recordBytes,RecordBytes))decodeRecord(recordBytes,RecordBytes,record);
        }
    }
    out.record=record;
    if(!record.ok||!detailMission(record.mission)){++counts_.other;out.kind=OutcomeKind::Other;return out;}
    if(!rate_.allow(fn,record.mission,nowMs)){++counts_.limited;out.kind=OutcomeKind::Limited;return out;}
    if(fn==Fn::Progress){
        if(instance.ok&&instance.resource){
            uint64_t fact=0;
            if(read(instance.resource+ResourceProgressFact,&fact,8)){out.detail.resourceRead=true;out.detail.progressFact=fact;}
            if(fact&&read(fact+8,out.detail.uuid,16))out.detail.uuidRead=true;
        }
        uint64_t database=0;
        if(read(base+FactDatabaseRva,&database,8)){out.detail.factDbRead=true;out.detail.factDbPresent=database!=0;}
    }else if(fn==Fn::Programs){
        if(xboxBuild(base.map()))readGraph(a0,out.detail,read);   // the Xbox build's runner is given the graph itself
        else scanCache(a0,record.mission,out.detail,read);
    }
    out.line=format(fn,out.record,out.detail);
    ++counts_.detail;out.kind=OutcomeKind::Detailed;
    return out;
}
void Probe::reset(){rate_.reset();counts_=Counts{};}
namespace {
std::mutex ringLock;std::vector<std::string> ring;uint64_t ringLost=0;
}
void push(const std::string& line){
    std::lock_guard<std::mutex> guard(ringLock);
#ifndef MUTANT_MISSIONSTART_RING
    if(ring.size()>=MaxRing){++ringLost;return;}
#endif
    ring.push_back(line);
}
std::vector<std::string> drain(){std::lock_guard<std::mutex> guard(ringLock);return std::exchange(ring,{});}
uint64_t lost(){std::lock_guard<std::mutex> guard(ringLock);return ringLost;}
std::vector<uint8_t> stubBytes(uint32_t fn,const std::vector<uint8_t>& stolen,uint64_t back,uint64_t hook){
    std::vector<uint8_t> b;
    auto add=[&](std::initializer_list<uint8_t> v){b.insert(b.end(),v);};
    auto imm64=[&](uint64_t v){for(int i=0;i<8;++i)b.push_back(uint8_t(v>>(8*i)));};
    auto imm32=[&](uint32_t v){for(int i=0;i<4;++i)b.push_back(uint8_t(v>>(8*i)));};
    add({0x51,0x52,0x41,0x50,0x41,0x51});            // push rcx; push rdx; push r8; push r9
    add({0x48,0x83,0xec,0x28});                       // sub rsp,0x28
    add({0x48,0x8b,0x54,0x24,0x40});                  // mov rdx,[rsp+0x40] (the original rcx)
    add({0x4c,0x8b,0x44,0x24,0x38});                  // mov r8,[rsp+0x38] (the original rdx)
    add({0x45,0x31,0xc9});                            // xor r9d,r9d
    add({0xb9});imm32(fn);                            // mov ecx,fn
    add({0x48,0xb8});imm64(hook);add({0xff,0xd0});    // mov rax,hook; call rax
    add({0x48,0x83,0xc4,0x28});                       // add rsp,0x28
    add({0x41,0x59,0x41,0x58,0x5a,0x59});            // pop r9; pop r8; pop rdx; pop rcx
    b.insert(b.end(),stolen.begin(),stolen.end());    // the stolen prologue, with the original rsp
    add({0x48,0xb8});imm64(back);add({0xff,0xe0});    // mov rax,back; jmp rax
    return b;
}
const codepins::Table& pins(){
    static const codepins::Table t={
        // The Xbox app's build (docs/design/xbox.md): the transition and the progress are the same functions with other prologues
        // (0x143924BC0, 0x143925240); the programs runner's graph-cache lookup is inlined into the progress there, and its place is
        // the rest of it, 0x1439738D0(graph G, record R) (ProgramsXbox below).
        {"mission start transition",TransitionRva,{0x40,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x41,0x10,0x48,0x8b,0xf1,0x48,0x89,0x5c,0x24,0x48,0x48,0x89,0x7c,0x24,0x58,0x33,0xff,0x48,0x89,0xb8,0x90,0x00,0x00,0x00},
            {{"xbox",{0x40,0x53,0x56,0x41,0x54,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x38,0x48,0x8b,0x41,0x10,0x45,0x33,0xe4,0x48,0x89,0x6c,0x24,0x78,0x48,0x8b,0xf1,0x48,0x89,0xbc,0x24,0x80,0x00,0x00,0x00,0x4c,0x89,0xa0,0x90,0x00,0x00,0x00}}}},
        {"mission start progress",ProgressRva,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0xd9,0x48,0x8b,0x49,0x08,0x48,0x85,0xc9,0x74,0x35,0x48,0x8b,0x01,0xff},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0xd9,0x48,0x8b,0x49,0x08,0x48,0x85,0xc9,0x74,0x2c,0x48,0x8b,0x01,0xff,0x90,0x60,0x01,0x00,0x00}}}},
        {"mission start programs",ProgramsRva,{0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,0xaf,0xa8,0xbb,0x01,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x28,0x48,0x8b,0x42,0x38,0x48,0x8d,0x59},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x28,0x48,0x8b,0x41,0x08,0x4c,0x8d,0x35,-1,-1,-1,-1,0x33,0xf6,0x48,0x8b,0xea,0x48,0x8b,0xf9}}}},
    };
    return t;
}
std::string verify(const discovery::Sampler& s){
#ifndef MUTANT_MISSIONSTART_PINS
    static codepins::Once once;return once.verify(s,pins());
#else
    (void)s;return {};
#endif
}
}
#ifdef _WIN32
extern "C" void missionstart_hook(uint64_t fn,uint64_t a0,uint64_t a1,uint64_t);
namespace mod::missionstart {
namespace {
std::atomic<uint64_t> imageBase{0};
std::mutex observeLock;
Probe& globalProbe(){static Probe p;return p;}
}
Counts counts(){std::lock_guard<std::mutex> guard(observeLock);return globalProbe().counts();}
void observe(Fn fn,uint64_t a0,uint64_t a1){
    try{
        std::lock_guard<std::mutex> guard(observeLock);
        const auto read=[](uint64_t a,void* p,size_t n){return safecopy::copy(p,reinterpret_cast<const void*>(a),n);};
        auto outcome=globalProbe().handle(fn,a0,a1,mod::image::loaded(imageBase.load()),double(mod::nowUs())/1000.0,read);
        if(outcome.kind==OutcomeKind::Detailed)push(outcome.line);
    }catch(...){}
}
namespace {
// steal: the whole instructions the jump covers, in the pinned build and in the Xbox app's (where the transition starts with
// push rbx; push rsi; push r12: 5 bytes; the other two with a 5-byte mov [rsp+0x18|0x20],rbx in both). None is rip-relative.
struct Site {const char* name;uint64_t rva;uint32_t fn;size_t steal,stealXbox;};
constexpr Site sites[]={
    {"mission start transition",TransitionRva,uint32_t(Fn::Transition),6,5},
    {"mission start progress",ProgressRva,uint32_t(Fn::Progress),5,5},
    {"mission start programs",ProgramsRva,uint32_t(Fn::Programs),5,5},
};
bool hooked=false;
codepatch::Group entries("mission start probe");
}
void install(discovery::Sampler& s){
    if(hooked)return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    if(!safecopy::install())throw std::runtime_error("mission start probe: no fault-safe reads");
    imageBase.store(s.base.address());
    std::vector<codepatch::Item> items;
    const bool xbox=xboxBuild(s.base.map());
    for(const auto& site:sites){
        const uint64_t at=s.base+site.rva;
        const size_t steal=xbox?site.stealXbox:site.steal;
        std::vector<uint8_t> expect;bool foundPin=false;
        for(const auto& pin:pins())if(pin.rva==site.rva){
            foundPin=true;
            bool own=false;const auto& bytes=codepins::wanted(s,pin,own);   // this build's own bytes when the pin names them
            if(bytes.size()<steal)throw std::runtime_error(std::string(site.name)+": the pin is shorter than the detour");
            for(size_t i=0;i<steal;++i){
                if(bytes[i]<0)throw std::runtime_error(std::string(site.name)+": the stolen bytes hold a displacement");
                expect.push_back(uint8_t(bytes[i]));}
        }
        if(!foundPin)throw std::runtime_error(std::string(site.name)+": no pin");
        auto stub=stubBytes(site.fn,expect,at+steal,reinterpret_cast<uint64_t>(&missionstart_hook));
        uint8_t* piece=codepatch::arena().put(stub);
        if(!piece)throw std::runtime_error(std::string(site.name)+": no executable piece near the game");
        auto bytes=codepatch::jump(codepatch::Jump::Rel5,at,reinterpret_cast<uint64_t>(piece),steal,0x90);
        if(bytes.empty())throw std::runtime_error(std::string(site.name)+": the jump does not fit");
        items.push_back(codepatch::code(site.name,at,bytes,expect));
    }
    std::string why;
    if(!entries.apply(items,why))throw std::runtime_error(why);
    hooked=true;
}
void uninstall(){if(!hooked)return;hooked=false;entries.restore();}
bool installed(){return hooked;}
}
extern "C" void missionstart_hook(uint64_t fn,uint64_t a0,uint64_t a1,uint64_t){
    mod::missionstart::observe(mod::missionstart::Fn(fn),a0,a1);
}
#else
namespace mod::missionstart {
void install(discovery::Sampler&){throw std::runtime_error("the mission start probe requires the game");}
void uninstall(){}
bool installed(){return false;}
Counts counts(){return {};}
}
#endif
