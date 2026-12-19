#include "throwsend.h"
#include "image.h"
#include <cmath>
#include <cstring>
namespace mod::throwsend {
namespace {
const std::vector<uint8_t> EjectEntry={0x4c,0x8b,0xdc,0x55,0x53,0x57,0x49,0x8d,0xab,0xb8,0xfe,0xff,0xff};
#ifdef MUTANT_THROWSEND_TRAMPOLINE
const std::vector<uint8_t> EntryShort(EjectEntry.begin(),EjectEntry.end()-1);   // the mutant steals one byte too few
#endif
bool finite3(const double (&p)[3]){
    for(int k=0;k<3;++k){
#ifndef MUTANT_THROWSEND_FIELDS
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
// The detour's queue: the hook writes on the game thread, tickThrowsSend drains it; bounded, lock-free.
std::array<EjectRead,EjectsMax> queued_{};
std::atomic<unsigned> head_{0},tail_{0};
std::atomic<uint64_t> lost_{0};
std::array<std::atomic<uint64_t>,ReadWhyMax> refused_{};
}
bool valid(const EjectRead& e){return e.entity&&e.thrower&&finite3(e.spawn);}
ReadWhy readEject(const Reader& read,mod::ImageBase base,uint64_t entity,EjectRead& out){
    out=EjectRead{};
    if(!entity)return ReadWhy::Entity;
    uint64_t vt=0;
    if(!read(entity,&vt,8))return ReadWhy::Entity;
    bool javelin=false;
#ifndef MUTANT_THROWSEND_VTABLE
    if(vt==base+ThrowableVtable)javelin=false;
    else if(vt==base+JavelinVtable)javelin=true;
    else return ReadWhy::Vtable;
#else
    (void)base;(void)vt;
#endif
    uint8_t weapon=0,ammo=0;
    if(!read(entity+WeaponAt,&weapon,1)||!read(entity+AmmoAt,&ammo,1))return ReadWhy::Entity;
    uint64_t ref=0;
    if(!read(entity+ThrowerAt,&ref,8)||!ref||ref<ThrowerBias)return ReadWhy::Thrower;
    const uint64_t thrower=ref-ThrowerBias;
#ifndef MUTANT_THROWSEND_THROWER
    if(thrower<0x10000)return ReadWhy::Thrower;   // not a game pointer: the world's thrower is not known
#endif
    uint8_t buf[24];
    if(!read(entity+RootAt,buf,sizeof buf))return ReadWhy::Spawn;
    double p[3];std::memcpy(p,buf,sizeof p);
#ifndef MUTANT_THROWSEND_FIELDS
    if(!finite3(p))return ReadWhy::Spawn;
#endif
    out.entity=entity;out.thrower=thrower;out.weapon=weapon;out.ammo=ammo;out.javelin=javelin;
    std::memcpy(out.spawn,p,sizeof p);
    return ReadWhy::Ok;
}
const char* readWhyText(ReadWhy w){
    switch(w){
        case ReadWhy::Ok:return "ok";
        case ReadWhy::Entity:return "the ejected entity is unreadable";
        case ReadWhy::Vtable:return "the ejected entity is not a DSThrowable";
        case ReadWhy::Thrower:return "the thrower reference is unreadable or null";
        case ReadWhy::Spawn:return "the throw's place is unreadable or out of bounds";
        default:return "unknown";
    }
}
throwrules::Kind kindOf(const EjectRead& e){return throwrules::kindOf(e.weapon,e.javelin,false);}
bool sendable(throwrules::Kind k){
#ifndef MUTANT_THROWSEND_KIND
    bool exact=false;const char* key=throwrules::propKey(k,&exact);
    return key&&exact;
#else
    (void)k;return true;
#endif
}
bool offer(const EjectRead& e){
    const unsigned h=head_.load(std::memory_order_relaxed),t=tail_.load(std::memory_order_acquire);
#ifndef MUTANT_THROWSEND_QUEUE_CAP
    if(h-t>=EjectsMax){lost_.fetch_add(1,std::memory_order_relaxed);return false;}
#endif
    queued_[h%EjectsMax]=e;head_.store(h+1,std::memory_order_release);return true;
}
bool take(EjectRead& e){
    const unsigned t=tail_.load(std::memory_order_relaxed);
    if(t==head_.load(std::memory_order_acquire))return false;
    e=queued_[t%EjectsMax];tail_.store(t+1,std::memory_order_release);return true;
}
void clearEjects(){tail_.store(head_.load(std::memory_order_acquire),std::memory_order_release);}
uint64_t ejectsLost(){return lost_.load(std::memory_order_relaxed);}
uint64_t ejectsRefused(ReadWhy w){return unsigned(w)<ReadWhyMax?refused_[unsigned(w)].load(std::memory_order_relaxed):0;}
const std::vector<uint8_t> Entry=
#ifdef MUTANT_THROWSEND_TRAMPOLINE
    EntryShort;
#else
    EjectEntry;
#endif
const detour::Spec EjectSite{"DSThrowable eject",Eject,codepatch::Jump::R11_13,Entry};
const std::vector<uint8_t> XboxEntry={0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56};
const detour::Spec& ejectSite(const std::string& build){
    static const detour::Spec xbox{"DSThrowable eject",Eject,codepatch::Jump::R11_13,XboxEntry};
#ifndef MUTANT_THROWSEND_XBOX_ENTRY
    return build=="xbox"?xbox:EjectSite;
#else
    (void)build;return EjectSite;
#endif
}
const codepins::Table& pins(){
    static const codepins::Table t={
        // The entry with the rest of the prologue (to the saved rsi) so an offline proof can tell it from the two other
        // occurrences of the 13 entry bytes; the rip displacement of `mov rax,[rip+...]` is a wildcard.
        {"DSThrowable eject",Eject,{0x4c,0x8b,0xdc,0x55,0x53,0x57,0x49,0x8d,0xab,0xb8,0xfe,0xff,0xff,
            0x48,0x81,0xec,0x30,0x02,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,
            0x48,0x33,0xc4,0x48,0x89,0x85,0xc0,0x00,0x00,0x00,0x49,0x89,0x73,0x20},
         // The Xbox app's build: the same ejector (owner rcx, target rdx, spread r8, xmm3, the byte at +0x28 and the int at
         // +0x30 of the caller's frame; the same +0x430/+0x431/+0x358/+0xc8 writes), another prologue.
         {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0xf0,0xfd,0xff,0xff,
                   0x48,0x81,0xec,0x10,0x03,0x00,0x00,0xc5,0x78,0x29,0xac,0x24,0x90,0x02,0x00,0x00}}}},
    };
    return t;
}
Produce verdict(bool on,bool online,bool samKnown,uint64_t self,uint64_t thrower,throwrules::Kind kind,double dist,unsigned live){
#ifndef MUTANT_THROWSEND_OFF
    if(!on)return Produce::Off;
#endif
#ifndef MUTANT_THROWSEND_ONLINE
    if(!online)return Produce::Offline;
#endif
#ifndef MUTANT_THROWSEND_SAM
    if(!samKnown||!self)return Produce::NoSam;
#endif
#ifndef MUTANT_THROWSEND_OWN
    if(thrower!=self)return Produce::NotOurs;
#endif
    if(!sendable(kind))return kind==throwrules::Kind::None?Produce::NoKind:Produce::Unsupported;
#ifndef MUTANT_THROWSEND_RANGE
    if(!(dist>=0)||dist>throwrules::SendRangeM)return Produce::TooFar;
#endif
#ifndef MUTANT_THROWSEND_LIVE
    if(live>=throwrules::LiveMax)return Produce::Full;
#endif
    return Produce::Send;
}
const char* produceText(Produce p){
    switch(p){
        case Produce::Send:return "sent";
        case Produce::Off:return "not sent: throw_send is off";
        case Produce::Offline:return "not sent: the relay is offline";
        case Produce::NoSam:return "not sent: this game's porter is not known";
        case Produce::NotOurs:return "not sent: another thrower (an enemy, an AI or a puppet), not this game's Sam";
        case Produce::NoKind:return "not sent: the weapon id is not a throwable kind";
        case Produce::Unsupported:return "not sent: no exact receiver prop for this kind";
        case Produce::TooFar:return "not sent: over 200 m from this Sam";
        default:return "not sent: the tracker is full";
    }
}
namespace {
void sampleAt(const TrackedThrow& s,throwrules::Sample& m,bool end,uint8_t flags,uint64_t now){
    m=throwrules::Sample{};m.type=end?throwrules::Type::End:throwrules::Type::Sample;m.kind=s.kind;
    m.weapon=s.weapon;m.ammo=s.ammo;m.id=s.id;m.seq=s.seq;m.flags=flags;
    m.ageMs=throwrules::ageOf(now>=s.startMs?double(now-s.startMs):0.0);
    for(int k=0;k<3;++k)m.pos[k]=float(s.last[k]);
}
}
bool Tracker::start(const EjectRead& e,uint64_t now,throwrules::Sample& out){
    if(!valid(e))return false;
    for(const auto& s:throws_)if(s.used&&s.entity==e.entity)return false;   // already tracked
    Throw* x=nullptr;
    for(auto& s:throws_)if(!s.used){x=&s;break;}
#ifndef MUTANT_THROWSEND_CAP
    if(!x)return false;
#else
    if(!x)x=&throws_[0];   // the mutant overwrites a live throw
#endif
    x->used=true;x->entity=e.entity;x->kind=kindOf(e);x->weapon=e.weapon;x->ammo=e.ammo;x->javelin=e.javelin;
    x->id=++nextId_;x->seq=0;x->startMs=now;x->lastMs=now;
    std::memcpy(x->pos,e.spawn,sizeof x->pos);std::memcpy(x->last,e.spawn,sizeof x->last);
    sampleAt(*x,out,false,0,now);
    out.vel[0]=out.vel[1]=out.vel[2]=0;
    return true;
}
void Tracker::tick(uint64_t now,const Reader& read,mod::ImageBase base,const std::function<void(const throwrules::Sample&)>& emit){
    for(auto& s:throws_){
        if(!s.used)continue;
        bool end=false;uint8_t flags=0;
        if(now-s.startMs>MaxLifeMs){end=true;}
        double p[3]={};
        if(!end){
#ifndef MUTANT_THROWSEND_LIFECYCLE
            uint64_t vt=0;
            if(!read(s.entity,&vt,8)||(s.javelin?vt!=base+JavelinVtable:vt!=base+ThrowableVtable)){end=true;flags=throwrules::FlagGone;}
#endif
        }
        if(!end){
            uint8_t buf[24];
            if(!read(s.entity+RootAt,buf,sizeof buf)){end=true;flags=throwrules::FlagGone;}
            else{std::memcpy(p,buf,sizeof p);
#ifndef MUTANT_THROWSEND_FIELDS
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
#ifndef MUTANT_THROWSEND_FIELDS
            if(speed3(m.vel)>throwrules::MaxSpeed){++s.seq;throwrules::Sample e;sampleAt(s,e,true,throwrules::FlagGone,now);e.vel[0]=e.vel[1]=e.vel[2]=0;emit(e);s.used=false;continue;}
#endif
            for(int k=0;k<3;++k)m.pos[k]=float(p[k]);
            emit(m);std::memcpy(s.last,p,sizeof s.last);s.lastMs=now;
        }
    }
}
void Tracker::clear(){for(auto& s:throws_)s=Throw{};}
size_t Tracker::live() const{size_t n=0;for(const auto& s:throws_)n+=s.used?1u:0u;return n;}
#ifdef _WIN32
namespace {
std::atomic<bool> hooked_{false};
std::atomic<discovery::Sampler*> reader_{nullptr};mod::ImageBase image_{};uint64_t trampoline_=0;
codepatch::Group group_("throwsend");
using EjectFn=void*(*)(void*,void*,void*,float,uint8_t,int);
void* hook(void* owner,void* target,void* spread,float a4,uint8_t a5,int a6){
    // The game's own behaviour first: the throwable exists and its fields are set only after the original returns. The
    // hook never changes the call, its arguments or its result, and writes no game memory.
    auto* original=reinterpret_cast<EjectFn>(trampoline_);
    void* entity=original(owner,target,spread,a4,a5,a6);
    auto* r=reader_.load(std::memory_order_acquire);
    if(!r||!entity)return entity;
    EjectRead e;
    const auto why=readEject([&](uint64_t at,void* p,size_t n){return r->read(at,p,n);},image_,reinterpret_cast<uint64_t>(entity),e);
    if(why!=ReadWhy::Ok){refused_[unsigned(why)].fetch_add(1,std::memory_order_relaxed);return entity;}
    offer(e);
    return entity;
}
}
bool install(discovery::Sampler& s,std::string& why){
    if(hooked_.load())return true;
    if(auto w=codepins::check(s,pins());!w.empty()){why=w;return false;}
    reader_.store(&s,std::memory_order_release);image_=s.base;
    uint64_t entry=0;
    if(!detour::install(group_,codepatch::process(),codepatch::arena(),s.base,ejectSite(codepins::buildName(s)),reinterpret_cast<uint64_t>(&hook),entry,why)){reader_.store(nullptr,std::memory_order_release);return false;}
    trampoline_=entry;hooked_.store(true);return true;
}
bool installed(){return hooked_.load();}
void uninstall(){if(!hooked_.exchange(false))return;std::string why;group_.restore(why);reader_.store(nullptr,std::memory_order_release);}   // the trampoline stays: a call may still be in it, and then finds no reader
#else
bool install(discovery::Sampler&,std::string& why){why="player throw send needs the game";return false;}
bool installed(){return false;}
void uninstall(){}
#endif
}
