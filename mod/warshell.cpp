#include "warshell.h"
#include "image.h"
#include <cmath>
#include <cstring>
namespace mod::warshell {
namespace {
// The fire's whole prologue: mov r11,rsp ; push rbx ; push rdi ; sub rsp,0x398. 12 bytes, no rip-relative operand.
const std::vector<uint8_t> FireEntry={0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x98,0x03,0x00,0x00};
#ifdef MUTANT_WARSHELL_TRAMPOLINE
const std::vector<uint8_t> FireEntryShort(FireEntry.begin(),FireEntry.end()-1);   // the mutant steals one byte too few
#endif
bool finite3(const double (&p)[3]){
    for(int k=0;k<3;++k){
#ifndef MUTANT_WARSHELL_FIELDS
        if(!std::isfinite(p[k])||std::fabs(p[k])>throwrules::MaxCoord)return false;
#endif
    }
    return true;
}
double dist3(const double (&a)[3],const double (&b)[3]){
    double d=0;for(int k=0;k<3;++k)d+=(a[k]-b[k])*(a[k]-b[k]);return std::sqrt(d);
}
double speed3(const float (&v)[3]){
    double s=0;for(int k=0;k<3;++k)s+=double(v[k])*v[k];return std::sqrt(s);
}
// The detour's queue: the hook writes on the game thread, tickWarShells drains it; bounded, lock-free.
std::array<FireRead,FiresMax> queued_{};
std::atomic<unsigned> head_{0},tail_{0};
std::atomic<uint64_t> lost_{0};
std::array<std::atomic<uint64_t>,ReadWhyMax> refused_{};
}
bool offer(const FireRead& f){
    const unsigned h=head_.load(std::memory_order_relaxed),t=tail_.load(std::memory_order_acquire);
#ifndef MUTANT_WARSHELL_QUEUE_CAP
    if(h-t>=FiresMax){lost_.fetch_add(1,std::memory_order_relaxed);return false;}
#endif
    queued_[h%FiresMax]=f;head_.store(h+1,std::memory_order_release);return true;
}
const std::vector<uint8_t> Entry=
#ifdef MUTANT_WARSHELL_TRAMPOLINE
    FireEntryShort;
#else
    FireEntry;
#endif
const detour::Spec FireSite{"shell launcher fire",Fire,codepatch::Jump::Rax12,Entry};
const codepins::Table& pins(){
    static const codepins::Table t={{"shell launcher fire",Fire,std::vector<int16_t>(Entry.begin(),Entry.end())}};
    return t;
}
bool shellVtable(uint64_t vtable,mod::ImageBase base){
#ifdef MUTANT_WARSHELL_SHELL_VTABLE
    (void)vtable;(void)base;return true;
#else
    for(uint64_t r:ShellVtables)if(vtable==base+r)return true;
    return false;
#endif
}
bool valid(const FireRead& f){return f.actor&&f.unit&&f.shell&&finite3(f.spawn);}
ReadWhy readFire(const Reader& read,mod::ImageBase base,uint64_t actor,FireRead& out){
    out=FireRead{};
    if(!actor)return ReadWhy::Actor;
    uint64_t vt=0;
    if(!read(actor,&vt,8))return ReadWhy::Actor;
#ifndef MUTANT_WARSHELL_ACTOR_VTABLE
    if(vt!=base+LauncherActorVtable)return ReadWhy::Actor;
#endif
    uint64_t unit=0;
    if(!read(actor+ActorUnit,&unit,8)||!unit)return ReadWhy::Unit;
    if(!read(unit,&vt,8))return ReadWhy::Unit;
#ifndef MUTANT_WARSHELL_UNIT_VTABLE
    if(vt!=base+LauncherUnitVtable)return ReadWhy::Unit;
#endif
    uint32_t countCap[2]={};uint64_t data=0;
    if(!read(unit+UnitShells,countCap,8))return ReadWhy::Vector;
    const uint32_t count=countCap[0];
    if(count<1||count>MaxShells||countCap[1]<count)return ReadWhy::Vector;
    if(!read(unit+UnitShellsData,&data,8)||!data)return ReadWhy::Vector;
    uint64_t shell=0;
    if(!read(data+8ull*(count-1),&shell,8)||!shell)return ReadWhy::Shell;
    if(!read(shell,&vt,8))return ReadWhy::Shell;
    if(!shellVtable(vt,base))return ReadWhy::Shell;
    uint8_t buf[24];
    if(!read(shell+ShellRoot,buf,sizeof buf))return ReadWhy::Spawn;
    double p[3];std::memcpy(p,buf,sizeof p);
#ifndef MUTANT_WARSHELL_FIELDS
    if(!finite3(p))return ReadWhy::Spawn;
#endif
    out.actor=actor;out.unit=unit;out.shell=shell;std::memcpy(out.spawn,p,sizeof p);
    return ReadWhy::Ok;
}
const char* readWhyText(ReadWhy w){
    switch(w){
        case ReadWhy::Ok:return "ok";
        case ReadWhy::Actor:return "not a shell launcher actor";
        case ReadWhy::Unit:return "no shell launcher unit";
        case ReadWhy::Vector:return "no shell list";
        case ReadWhy::Shell:return "the newest shell is not a DSShell";
        case ReadWhy::Spawn:return "the shell's place is unreadable or out of bounds";
        default:return "unknown";
    }
}
bool take(FireRead& f){
    const unsigned t=tail_.load(std::memory_order_relaxed);
    if(t==head_.load(std::memory_order_acquire))return false;
    f=queued_[t%FiresMax];tail_.store(t+1,std::memory_order_release);return true;
}
void clearFires(){tail_.store(head_.load(std::memory_order_acquire),std::memory_order_release);}
uint64_t firesLost(){return lost_.load(std::memory_order_relaxed);}
uint64_t firesRefused(ReadWhy w){return unsigned(w)<ReadWhyMax?refused_[unsigned(w)].load(std::memory_order_relaxed):0;}
Produce produceVerdict(bool on,bool online,int area,bool known,uint64_t authority,uint64_t self,double dist,unsigned live){
#ifndef MUTANT_WARSHELL_OFF
    if(!on)return Produce::Off;
    if(!online)return Produce::Offline;
#endif
#ifndef MUTANT_WARSHELL_AREA
    if(!throwrules::warArea(area))return Produce::NotWar;
#endif
    if(!known||!self)return Produce::NoAuthority;
#ifndef MUTANT_WARSHELL_AUTHORITY
    if(!authority||authority!=self)return Produce::NotAuthority;
#endif
#ifndef MUTANT_WARSHELL_RANGE
    if(!(dist>=0)||dist>throwrules::ShellSendM)return Produce::TooFar;
#endif
    if(live>=throwrules::LiveMax)return Produce::Full;
    return Produce::Send;
}
const char* produceText(Produce p){
    switch(p){
        case Produce::Send:return "sent";
        case Produce::Off:return "not sent: war_shells is off";
        case Produce::Offline:return "not sent: the relay is offline";
        case Produce::NotWar:return "not sent: not a war section";
        case Produce::NoAuthority:return "not sent: whose launcher it is is not known here";
        case Produce::NotAuthority:return "not sent: another player's game runs this launcher";
        case Produce::TooFar:return "not sent: over 400 m from this Sam";
        default:return "not sent: the tracker is full";
    }
}
namespace {
void sampleAt(const Tracker::Shell& s,throwrules::Sample& m,bool end,uint8_t flags,uint64_t now){
    m=throwrules::Sample{};m.type=end?throwrules::Type::End:throwrules::Type::Sample;m.kind=throwrules::Kind::WarShell;
    m.id=s.id;m.seq=s.seq;m.flags=flags;m.ageMs=throwrules::ageOf(now>=s.startMs?double(now-s.startMs):0.0);
    for(int k=0;k<3;++k)m.pos[k]=float(s.last[k]);
}
}
bool Tracker::start(const FireRead& f,uint64_t now,throwrules::Sample& out){
    if(!valid(f))return false;
    for(const auto& s:shells_)if(s.used&&s.ptr==f.shell)return false;   // already tracked
    Shell* x=nullptr;
    for(auto& s:shells_)if(!s.used){x=&s;break;}
#ifndef MUTANT_WARSHELL_CAP
    if(!x)return false;
#else
    if(!x)x=&shells_[0];   // the mutant overwrites a live shell
#endif
    x->used=true;x->ptr=f.shell;x->id=++nextId_;x->seq=0;x->startMs=now;x->lastMs=now;
    std::memcpy(x->pos,f.spawn,sizeof x->pos);std::memcpy(x->last,f.spawn,sizeof x->last);
    sampleAt(*x,out,false,0,now);
    out.vel[0]=out.vel[1]=out.vel[2]=0;
    return true;
}
void Tracker::tick(uint64_t now,const Reader& read,mod::ImageBase base,const std::function<void(const throwrules::Sample&)>& emit){
    for(auto& s:shells_){
        if(!s.used)continue;
        bool end=false;uint8_t flags=0;
        if(now-s.startMs>MaxLifeMs){end=true;}
        double p[3]={};
        if(!end){
            uint64_t vt=0;
#ifndef MUTANT_WARSHELL_LIFECYCLE
            if(!read(s.ptr,&vt,8)||!shellVtable(vt,base)){end=true;flags=throwrules::FlagGone;}
#else
            (void)vt;
#endif
        }
        if(!end){
            uint8_t buf[24];
            if(!read(s.ptr+ShellRoot,buf,sizeof buf)){end=true;flags=throwrules::FlagGone;}
            else{std::memcpy(p,buf,sizeof p);
#ifndef MUTANT_WARSHELL_FIELDS
                if(!finite3(p)){end=true;flags=throwrules::FlagGone;}
#endif
            }
        }
        if(end){
            ++s.seq;throwrules::Sample e;sampleAt(s,e,true,flags,now);e.vel[0]=e.vel[1]=e.vel[2]=0;emit(e);s.used=false;continue;
        }
        if(throwrules::sampleDue(double(s.lastMs),double(now),dist3(p,s.last))){
            throwrules::Sample m;++s.seq;sampleAt(s,m,false,0,now);
            throwrules::velocityFrom(s.last,s.lastMs,p,now,m.vel);
#ifndef MUTANT_WARSHELL_FIELDS
            if(speed3(m.vel)>throwrules::MaxSpeed){++s.seq;throwrules::Sample e;sampleAt(s,e,true,throwrules::FlagGone,now);e.vel[0]=e.vel[1]=e.vel[2]=0;emit(e);s.used=false;continue;}
#endif
            for(int k=0;k<3;++k)m.pos[k]=float(p[k]);
            emit(m);std::memcpy(s.last,p,sizeof s.last);s.lastMs=now;
        }
    }
}
void Tracker::clear(){for(auto& s:shells_)s=Shell{};}
size_t Tracker::live() const {size_t n=0;for(const auto& s:shells_)n+=s.used?1u:0u;return n;}
#ifdef _WIN32
namespace {
std::atomic<bool> hooked_{false};
std::atomic<discovery::Sampler*> reader_{nullptr};mod::ImageBase image_{};uint64_t trampoline_=0;
codepatch::Group group_("warshells");
using FireFn=void(*)(void*,double*,float*);
void hook(void* actor,double* target,float* spread){
    // The game's own behaviour first: the shell it makes and places exists only after the original returns. The hook never
    // changes the call, its arguments or its result.
    reinterpret_cast<FireFn>(trampoline_)(actor,target,spread);
    auto* r=reader_.load(std::memory_order_acquire);
    if(!r)return;
    FireRead f;
    const auto why=readFire([&](uint64_t at,void* p,size_t n){return r->read(at,p,n);},image_,reinterpret_cast<uint64_t>(actor),f);
    if(why!=ReadWhy::Ok){refused_[unsigned(why)].fetch_add(1,std::memory_order_relaxed);return;}
    offer(f);
}
}
bool install(discovery::Sampler& s,std::string& why){
    if(hooked_.load())return true;
    if(auto w=codepins::check(s,pins());!w.empty()){why=w;return false;}
    reader_.store(&s,std::memory_order_release);image_=s.base;
    uint64_t entry=0;
    if(!detour::install(group_,codepatch::process(),codepatch::arena(),s.base,FireSite,reinterpret_cast<uint64_t>(&hook),entry,why)){reader_.store(nullptr,std::memory_order_release);return false;}
    trampoline_=entry;hooked_.store(true);return true;
}
bool installed(){return hooked_.load();}
void uninstall(){if(!hooked_.exchange(false))return;std::string why;group_.restore(why);reader_.store(nullptr,std::memory_order_release);}   // the trampoline stays: a call may still be in it, and then finds no reader
#else
bool install(discovery::Sampler&,std::string& why){why="war shells need the game";return false;}
bool installed(){return false;}
void uninstall(){}
#endif
}
