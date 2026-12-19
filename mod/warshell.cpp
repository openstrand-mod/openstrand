#include "warshell.h"
#include <algorithm>
#include "image.h"
#include "../common/hash.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::warshell {
namespace {
// The fire's whole prologue: mov r11,rsp ; push rbx ; push rdi ; sub rsp,0x398. 12 bytes, no rip-relative operand.
const std::vector<uint8_t> FireEntry={0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x98,0x03,0x00,0x00};
// The Xbox app's build saves r13 as well: mov r11,rsp ; push rbx ; push rdi ; push r13 ; sub rsp,0x270. 14 bytes, the same rule.
const std::vector<uint8_t> FireEntryXbox={0x4c,0x8b,0xdc,0x53,0x57,0x41,0x55,0x48,0x81,0xec,0x70,0x02,0x00,0x00};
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
const detour::Spec FireSite{"shell launcher fire",Fire,codepatch::Jump::Rax12,Entry,{{"xbox",FireEntryXbox}}};
const codepins::Table& pins(){
    static const codepins::Table t={{"shell launcher fire",Fire,std::vector<int16_t>(Entry.begin(),Entry.end()),
        {{"xbox",std::vector<int16_t>(FireEntryXbox.begin(),FireEntryXbox.end())}}}};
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
    // The locator: the launcher's name in every game and its shell resource. Optional: a fire whose locator does not read is
    // still taken, with tag 0 (the receivers then draw it with the newest shell look they learned).
    uint64_t loc=0;
    if(read(actor+ActorLocator,&loc,8)&&loc&&read(loc,&vt,8)&&vt==base+LauncherLocatorVtable){
        uint8_t uuid[16];uint64_t res=0;
#ifndef MUTANT_WARSHELL_TAG
        if(read(loc+LocatorUuid,uuid,sizeof uuid)){out.locator=loc;out.tag=launcherTag(uuid);}
#else
        (void)uuid;
#endif
        if(read(loc+LocatorShellResource,&res,8))out.resource=res;}
    return ReadWhy::Ok;
}
uint16_t launcherTag(const uint8_t (&uuid)[16]){
    const uint32_t h=common::fnv1a32Bytes(uuid,sizeof uuid);
    const uint16_t t=uint16_t(h^(h>>16));return t?t:1;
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
    throwrules::setWarTag(m,s.tag);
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
    x->used=true;x->ptr=f.shell;x->id=++nextId_;x->seq=0;x->tag=f.tag;x->startMs=now;x->lastMs=now;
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
        if(!end){
            // A burst: the fuse ran out and the game made its explosion here. The End carries the burst's place.
            uint32_t burst=0;
#ifndef MUTANT_WARSHELL_BURST
            if(read(s.ptr+ShellBurst,&burst,4)&&burst){
                ++s.seq;throwrules::Sample e;sampleAt(s,e,true,throwrules::FlagImpact,now);
                for(int k=0;k<3;++k){e.pos[k]=float(p[k]);e.vel[k]=0;}
                emit(e);s.used=false;continue;}
#else
            (void)burst;
#endif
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
// ---- The receiver: the shell's own look ----
const char* lookWhyText(LookWhy w){
    switch(w){
        case LookWhy::Ok:return "ok";
        case LookWhy::NoResource:return "no shell resource learned";
        case LookWhy::NotShellResource:return "not a shell resource";
        case LookWhy::NoEffects:return "the shell resource names no effect";
        default:return "unknown";
    }
}
bool effectResource(const Reader& read,mod::ImageBase base,uint64_t object){
    uint64_t vt=0;
    if(!object||!read(object,&vt,8))return false;
#ifndef MUTANT_WARSHELL_EFFECT_VTABLE
    for(uint64_t v:EffectResourceVtables)if(vt==base+v)return true;
    return false;
#else
    return true;
#endif
}
namespace {
uint32_t lifeMs(const Reader& read,uint64_t at){
    float f=0;if(!read(at,&f,4)||!std::isfinite(f)||f<=0||f>60)return 0;
    return uint32_t(f*1000.0f);
}
}
LookWhy readLook(const Reader& read,mod::ImageBase base,uint64_t resource,Look& out){
    out=Look{};
    if(!resource)return LookWhy::NoResource;
    uint64_t vt=0;
    if(!read(resource,&vt,8))return LookWhy::NotShellResource;
    bool shellRes=false;for(uint64_t v:ShellResourceVtables)shellRes|=vt==base+v;
#ifndef MUTANT_WARSHELL_LOOK_VTABLE
    if(!shellRes)return LookWhy::NotShellResource;
#endif
    out.resource=resource;
    for(uint64_t at:{ResTrail,ResWhistle}){
        uint64_t e=0;if(read(resource+at,&e,8)&&effectResource(read,base,e))out.flight[out.flightN++]=e;}
    uint32_t hold=lifeMs(read,resource+ResLifeAfterExplode);
    uint64_t boom=0;
    if(read(resource+ResExplosionEffect,&boom,8)&&effectResource(read,base,boom)){
        out.impact[out.impactN++]=boom;hold=std::max(hold,lifeMs(read,boom+EffectLifeTime));}
    else{
        // The explosion's own effect components stand in for an empty ExplosionEffect: their look only.
        uint64_t ex=0,exVt=0;
        if(read(resource+ResExplosion,&ex,8)&&ex&&read(ex,&exVt,8)&&exVt==base+ExplosionResourceVtable){
            uint32_t countCap[2]={};uint64_t data=0;
            if(read(ex+EntityComponents,countCap,8)&&countCap[0]<=ComponentsMax&&countCap[0]<=countCap[1]&&read(ex+EntityComponents+8,&data,8)&&data)
                for(uint32_t i=0;i<countCap[0]&&out.impactN<out.impact.size();++i){
                    uint64_t c=0;if(read(data+8ull*i,&c,8)&&effectResource(read,base,c)){
                        out.impact[out.impactN++]=c;out.impactFromExplosion=true;hold=std::max(hold,lifeMs(read,c+EffectLifeTime));}}}}
    out.holdMs=std::clamp(hold?hold:HoldDefaultMs,HoldMinMs,HoldMaxMs);
    return out.flightN||out.impactN?LookWhy::Ok:LookWhy::NoEffects;
}
void Launchers::learn(uint16_t tag,uint64_t resource,uint64_t now){
    if(!resource)return;
    latest_=resource;
    if(!tag)return;
    for(auto& r:rows_)if(r.tag==tag){r.resource=resource;r.at=now;return;}
    if(rows_.size()>=Max){
        // The oldest is forgotten (a section has a few dozen launchers at most; a load forgets them all anyway).
        auto oldest=std::min_element(rows_.begin(),rows_.end(),[](const Row& a,const Row& b){return a.at<b.at;});
#ifndef MUTANT_WARSHELL_LAUNCHERS_CAP
        rows_.erase(oldest);
#else
        (void)oldest;
#endif
    }
    rows_.push_back({tag,resource,now});
}
uint64_t Launchers::find(uint16_t tag,bool* exact) const {
    if(exact)*exact=false;
    if(tag)for(const auto& r:rows_)if(r.tag==tag){if(exact)*exact=true;return r.resource;}
    return latest_;
}
// ---- The freeze ----
void Heard::hear(uint16_t tag,uint64_t source,const float (&pos)[3],bool first,uint64_t rxMs){
    if(!tag||!source)return;
    HeardLauncher* r=nullptr;
    for(auto& x:rows_)if(x.tag==tag){r=&x;break;}
    if(!r){
        if(rows_.size()>=Max){
            auto oldest=std::min_element(rows_.begin(),rows_.end(),[](const HeardLauncher& a,const HeardLauncher& b){return a.lastMs<b.lastMs;});
            rows_.erase(oldest);}
        rows_.push_back(HeardLauncher{});r=&rows_.back();r->tag=tag;r->source=source;r->lastMs=rxMs;
        for(int k=0;k<3;++k){r->at[k]=pos[k];}
        r->atFirst=first;return;}
    if(rxMs<r->lastMs)return;   // an older shell's retained row: the newest sender stays
    r->lastMs=rxMs;
    if(r->source!=source){r->source=source;r->atFirst=false;}   // another player's game now sends it: its start is learned anew
    if(first||!r->atFirst){for(int k=0;k<3;++k){r->at[k]=pos[k];}r->atFirst=first;}
}
const HeardLauncher* Heard::find(uint16_t tag) const {
    if(tag)for(const auto& r:rows_)if(r.tag==tag)return &r;
    return nullptr;
}
Hold holdVerdict(bool on,int area,uint16_t tag,const HeardLauncher* h,uint64_t now,bool known,uint64_t authority,uint64_t self,double senderDist){
#ifndef MUTANT_WARSHELL_HOLD_OFF
    if(!on)return Hold::Off;
    if(!throwrules::warArea(area))return Hold::NotWar;
#endif
    if(!tag)return Hold::NoTag;
    if(!h||h->tag!=tag||!h->source||h->source==self)return Hold::NotHeard;
#ifndef MUTANT_WARSHELL_HOLD_STALE
    if(now>h->lastMs&&now-h->lastMs>HeardHoldMs)return Hold::Stale;
#endif
    if(!known||!self)return Hold::Unknown;
#ifndef MUTANT_WARSHELL_HOLD_SENDER
    if(authority!=h->source)return Hold::NotSender;
#else
    if(authority==self)return Hold::NotSender;   // the mutant holds for any other authority, even one that sends nothing
#endif
#ifndef MUTANT_WARSHELL_HOLD_RANGE
    if(!(senderDist>=0)||senderDist>throwrules::ShellSendM)return Hold::SenderFar;
#endif
    return Hold::Hold;
}
const char* holdText(Hold h){
    switch(h){
        case Hold::Hold:return "held: another player's game runs it";
        case Hold::Fire:return "fires here";
        case Hold::Off:return "fires here: war_shells_freeze is off";
        case Hold::NotWar:return "fires here: not a war section";
        case Hold::NoTag:return "fires here: no launcher tag";
        case Hold::NotHeard:return "fires here: no other player's shell heard";
        case Hold::Stale:return "fires here: no shell heard for a minute";
        case Hold::Unknown:return "fires here: a player's place is not known";
        case Hold::NotSender:return "fires here: the sender is not its authority here";
        default:return "fires here: the sender is over 400 m from it";
    }
}
namespace {
std::array<std::atomic<uint16_t>,HeldMax> held_{};
std::atomic<unsigned> heldN_{0};
}
void setHeld(const uint16_t* tags,size_t n){
    if(n>HeldMax)n=HeldMax;
    // Shrink first, then write, then grow: a reader sees old tags, new tags or fewer, never a slot beyond what was written.
    heldN_.store(std::min<unsigned>(heldN_.load(std::memory_order_relaxed),unsigned(n)),std::memory_order_release);
    for(size_t i=0;i<n;++i)held_[i].store(tags[i],std::memory_order_relaxed);
    heldN_.store(unsigned(n),std::memory_order_release);
}
bool held(uint16_t tag){
    if(!tag)return false;
    const unsigned n=heldN_.load(std::memory_order_acquire);
    for(unsigned i=0;i<n&&i<HeldMax;++i)if(held_[i].load(std::memory_order_relaxed)==tag)return true;
    return false;
}
size_t heldCount(){return heldN_.load(std::memory_order_acquire);}
bool holdFire(const Reader& read,mod::ImageBase base,uint64_t actor,FireRead& out){
    out=FireRead{};
    uint64_t vt=0,loc=0;
    if(!actor||!read(actor,&vt,8)||vt!=base+LauncherActorVtable)return false;
    if(!read(actor+ActorLocator,&loc,8)||!loc||!read(loc,&vt,8))return false;
#ifndef MUTANT_WARSHELL_HOLD_LOCATOR
    if(vt!=base+LauncherLocatorVtable)return false;
#endif
    uint8_t uuid[16];
    if(!read(loc+LocatorUuid,uuid,sizeof uuid))return false;
    const uint16_t tag=launcherTag(uuid);
#ifndef MUTANT_WARSHELL_HOLD_TAG
    if(!held(tag))return false;
#endif
    uint64_t res=0;
    if(read(loc+LocatorShellResource,&res,8))out.resource=res;
    out.actor=actor;out.locator=loc;out.tag=tag;out.held=true;
    return true;
}
const codepins::Table& effectPins(){
    // mov [rsp+0x18],rbx ; mov [rsp+0x20],rsi ; push rdi ; sub rsp,0x40 ; mov rax,[rip+cookie] ; xor rax,rsp ; mov [rsp+0x30],rax ;
    // mov rsi,rcx ; mov rbx,rdx ; lea rcx,[rsp+0x20] ; call 0x1920cf0
    static const codepins::Table t={{"war shell effect add",AddEffect,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40,
        0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0xf1,0x48,0x8b,0xda,0x48,0x8d,0x4c,0x24,0x20,0xe8},
        // the Xbox app's build: no stack cookie. mov [rsp+8],rbx ; mov [rsp+0x10],rsi ; push rdi ; sub rsp,0x30 ; mov rsi,rcx ;
        // mov rbx,rdx ; lea rcx,[rsp+0x20] ; call (the same arguments: entity in rcx, resource in rdx)
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xf1,0x48,0x8b,0xda,0x48,0x8d,0x4c,0x24,0x20,0xe8}}}}};
    return t;
}
#ifdef _WIN32
std::function<uint64_t(uint64_t,uint64_t)> nativeEffect(discovery::Sampler& s){
    static codepins::Once checked;
    checked.require(s,effectPins(),"war shell effects");
    using Fn=void*(*)(void*,void*);
    const auto fn=reinterpret_cast<Fn>(s.base+AddEffect);
    return [fn](uint64_t entity,uint64_t resource)->uint64_t{
        if(!entity||!resource)return 0;
        return reinterpret_cast<uint64_t>(fn(reinterpret_cast<void*>(entity),reinterpret_cast<void*>(resource)));};
}
namespace {
std::atomic<bool> hooked_{false};
std::atomic<discovery::Sampler*> reader_{nullptr};mod::ImageBase image_{};uint64_t trampoline_=0;
codepatch::Group group_("warshells");
using FireFn=void(*)(void*,double*,float*);
void hook(void* actor,double* target,float* spread){
    // The freeze first: a launcher whose tag is held (another player's game runs it and its shells are drawn here) is not fired.
    // The update already counted the shell and restarted its interval, so skipping the call only means no shell is made.
    auto* r=reader_.load(std::memory_order_acquire);
    if(r&&heldCount()){
        FireRead h;
        if(holdFire([&](uint64_t at,void* p,size_t n){return r->read(at,p,n);},image_,reinterpret_cast<uint64_t>(actor),h)){offer(h);return;}}
    // Otherwise the game's own behaviour: the shell it makes and places exists only after the original returns. The hook never
    // changes the call, its arguments or its result.
    reinterpret_cast<FireFn>(trampoline_)(actor,target,spread);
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
void uninstall(){setHeld(nullptr,0);if(!hooked_.exchange(false))return;std::string why;group_.restore(why);reader_.store(nullptr,std::memory_order_release);}   // the trampoline stays: a call may still be in it, and then finds no reader
#else
std::function<uint64_t(uint64_t,uint64_t)> nativeEffect(discovery::Sampler&){throw std::runtime_error("war shell effects need the game");}
bool install(discovery::Sampler&,std::string& why){why="war shells need the game";return false;}
bool installed(){return false;}
void uninstall(){}
#endif
}
