#include "mulehit.h"
#include "gamelayout.h"
#include "wrapguard.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#if defined(MUTANT_MULEHIT_WATCH_SPLIT)||defined(MUTANT_MULEHIT_ALLOW_SPLIT)
#include <chrono>
#include <thread>
#endif
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::mulehit {
namespace {
template<class T> T get(const uint8_t* r,size_t at){T v;std::memcpy(&v,r+at,sizeof v);return v;}
template<class T> void put(uint8_t* r,size_t at,T v){std::memcpy(r+at,&v,sizeof v);}
bool finite3(const double* v,double max){for(int i=0;i<3;++i)if(!std::isfinite(v[i])||std::fabs(v[i])>max)return false;return true;}
bool finite4(const float* v,float max){for(int i=0;i<4;++i)if(!std::isfinite(v[i])||std::fabs(v[i])>max)return false;return true;}
int16_t q15(double v){return int16_t(std::lround(std::max(-1.0,std::min(1.0,v))*32767));}
}
bool MuleHit::operator==(const MuleHit& o) const {
    return life==o.life&&conscious==o.conscious&&reaction==o.reaction&&attackId==o.attackId&&pos[0]==o.pos[0]&&pos[1]==o.pos[1]&&pos[2]==o.pos[2]
        &&std::memcmp(normal,o.normal,sizeof normal)==0&&std::memcmp(impulse,o.impulse,sizeof impulse)==0&&eventId==o.eventId&&attackFlag==o.attackFlag&&joint==o.joint
        &&source==o.source&&b80==o.b80;}
MuleHit decode(const uint8_t* r){
    MuleHit h;h.life=get<float>(r,OffLife);h.conscious=get<float>(r,OffConscious);h.reaction=get<float>(r,OffReaction);h.attackId=get<uint16_t>(r,OffAttack);
    std::memcpy(h.pos,r+OffPos,24);std::memcpy(h.normal,r+OffNormal,16);std::memcpy(h.impulse,r+OffImpulse,16);
    h.eventId=get<uint32_t>(r,OffEvent);h.attackFlag=get<uint64_t>(r,OffFlag);h.joint=get<int32_t>(r,OffJoint);h.source=get<uint32_t>(r,OffSource);h.b80=r[OffB80];
    return h;}
void build(const MuleHit& h,uint8_t* r){
    std::memset(r,0,RecordBytes);
    put(r,OffLife,h.life);put(r,OffConscious,h.conscious);put(r,OffReaction,h.reaction);put(r,OffAttack,h.attackId);
    std::memcpy(r+OffPos,h.pos,24);std::memcpy(r+OffNormal,h.normal,16);std::memcpy(r+OffImpulse,h.impulse,16);
    put(r,OffEvent,h.eventId);put(r,OffFlag,h.attackFlag);put(r,OffJoint,h.joint);put(r,OffSource,h.source);r[OffB80]=h.b80;}
bool enumerated(uint16_t id){return (id>=0x01&&id<=0x73)||(id>=0x101&&id<=0x194);}
Class classify(uint16_t id){
    if(!enumerated(id))return Class::Unknown;
    const bool replay=(id>=0x01&&id<=0x1d)               // rifles (also the blood and golden rounds), grenades, tranquilizer
        ||(id>=0x20&&id<=0x32)                           // shotguns and handguns
        ||(id>=0x38&&id<=0x4e)                           // grenade shells, rubber rifle and shotgun rounds
        ||(id>=0x104&&id<=0x106)                         // cargo in hand, big, thrown
        ||id==0x10b||id==0x15e                           // tackle, push (no damage: the stagger)
        ||(id>=0x117&&id<=0x11c)                         // fists, gloves
        ||(id>=0x11e&&id<=0x126);                        // kicks, stomp, skeleton and jumping attacks
#ifdef MUTANT_MULEHIT_CLASS_ALL
    return Class::Replay;   // the mutant: vehicle, bola and rope blows replayed as records
#else
    return replay?Class::Replay:Class::StateOnly;       // bola 0x1e 0x1f 0x102 0x103, vehicle 0x157..0x15b, strand 0x15c 0x15d 0x17d, the rest
#endif
}
bool valid(const MuleHit& h,int jointCount){
#ifndef MUTANT_MULEHIT_VALID_AMOUNT
    if(!std::isfinite(h.life)||!std::isfinite(h.conscious)||h.life<0||h.conscious<0||h.life>AmountMax||h.conscious>AmountMax)return false;
#else
    if(!std::isfinite(h.life)||!std::isfinite(h.conscious))return false;   // the mutant: no range
#endif
    if(!std::isfinite(h.reaction)||std::fabs(h.reaction)>AmountMax)return false;
    if(!finite3(h.pos,WorldMax)||!finite4(h.normal,1e6f)||!finite4(h.impulse,1e6f))return false;
#ifndef MUTANT_MULEHIT_VALID_JOINT
    if(h.joint<-1||h.joint>enemyhit::JointMax||(h.joint>=0&&h.joint>=jointCount))return false;
#endif
#ifndef MUTANT_MULEHIT_VALID_ID
    if(!enumerated(h.attackId))return false;
#endif
    if(h.source>SourceMask)return false;
    return true;
}
enemyhit::Native toNative(const MuleHit& h){
    enemyhit::Native n;n.attackId=h.attackId;n.joint=int16_t(std::max(-1,std::min(enemyhit::JointMax,h.joint)));
    n.reaction=std::max(-AmountMax,std::min(AmountMax,h.reaction));n.conscious=std::max(0.f,std::min(AmountMax,h.conscious));
    for(int i=0;i<3;++i){const double cm=std::round(h.pos[i]*100);n.posCm[i]=int32_t(std::max(-2147483647.0,std::min(2147483647.0,cm)));}
    {double len=0;for(int i=0;i<3;++i)len+=double(h.normal[i])*double(h.normal[i]);len=std::sqrt(len);
     for(int i=0;i<3;++i)n.normal[i]=len>0?q15(double(h.normal[i])/len):0;}
    {double len=0;for(int i=0;i<3;++i)len+=double(h.impulse[i])*double(h.impulse[i]);len=std::sqrt(len);
     for(int i=0;i<3;++i)n.impulse[i]=len>0?q15(double(h.impulse[i])/len):0;
     n.impulseMag=float(std::min(len,double(enemyhit::LifeMax)));}
    n.attackFlag=h.attackFlag;return n;}
MuleHit fromNative(const enemyhit::Native& n){
    MuleHit h;h.attackId=n.attackId;h.joint=n.joint;h.reaction=n.reaction;h.conscious=n.conscious;
    for(int i=0;i<3;++i){h.pos[i]=double(n.posCm[i])/100.0;h.normal[i]=float(n.normal[i])/32767.f;h.impulse[i]=float(n.impulse[i])/32767.f*n.impulseMag;}
    h.attackFlag=n.attackFlag;return h;}
MuleHit fromHit(const enemyhit::Hit& hit){
    MuleHit h=fromNative(hit.native);
#ifndef MUTANT_MULEHIT_FROMHIT_NO_LIFE
    h.life=hit.life;   // the native part has no life amount: without it a replayed bullet reacts and takes no life
#endif
    return h;}
int16_t directionOf(const MuleHit& h){
    if(!std::isfinite(h.impulse[0])||!std::isfinite(h.impulse[1])||(h.impulse[0]==0&&h.impulse[1]==0))return 0;
    const double a=std::atan2(double(h.impulse[1]),double(h.impulse[0]));   // radians, -pi..pi
    return int16_t(std::max(-32767L,std::min(32767L,std::lround(a*32767.0/3.14159265358979323846))));}
enemyhit::Hit toHit(const MuleHit& m,uint64_t key){
    enemyhit::Hit h;h.key=key;h.life=std::max(0.f,std::min(m.life,AmountMax));h.stamina=std::max(0.f,std::min(m.conscious,AmountMax));h.kind=0;
    h.condition=enemies::Up;h.direction=directionOf(m);h.flags=enemyhit::FlagNative;h.native=toNative(m);return h;}
Who attribute(uint32_t source,uint32_t porter){
    const uint32_t s=source&SourceMask;
    if(s==NoSource||porter==0xffffffffu||(porter&SourceMask)==NoSource)return Who::Unknown;
#ifndef MUTANT_MULEHIT_ATTRIBUTE_RAW
    return s==(porter&SourceMask)?Who::Local:Who::Other;
#else
    return source==porter?Who::Local:Who::Other;   // the mutant: the id's upper bits count
#endif
}
bool takes(Who w,double d){
    switch(w){case Who::Local:return true;
#ifndef MUTANT_MULEHIT_TAKES_UNKNOWN
        case Who::Unknown:return d>=0&&d<=UnknownRangeM;
#else
        case Who::Unknown:return true;
#endif
        case Who::Other:return false;}
    return false;}
// ---- Watch, Allow, Ring ----------------------------------------------------------------------------------------------------
namespace {
size_t hashOf(uint64_t e){return size_t((e>>4)*0x9e3779b97f4a7c15ULL>>54);}
constexpr uint64_t EntityMask=(uint64_t(1)<<48)-1;   // a user-mode address; the role sits above it
constexpr uint64_t packed(uint64_t e,Role r){return e|uint64_t(r)<<48;}
#if defined(MUTANT_MULEHIT_WATCH_SPLIT)||defined(MUTANT_MULEHIT_ALLOW_SPLIT)
void gap(){std::this_thread::sleep_for(std::chrono::microseconds(30));}   // the mutants: the two reads of a pair far apart
#endif
}
bool Watch::set(const std::vector<std::pair<uint64_t,Role>>& want){
    auto wanted=[&](uint64_t e)->Role{for(const auto& [k,r]:want)if(k==e)return r;return Role::None;};
    for(auto& s:s_){const uint64_t w=s.load(std::memory_order_relaxed),e=w&EntityMask;
        if(e&&(w>>48)!=0&&wanted(e)==Role::None)s.store(e,std::memory_order_release);}
    bool all=true;
    for(const auto& [e,r]:want){
        if(!e||r==Role::None)continue;
        if(e>EntityMask){all=false;continue;}
        std::atomic<uint64_t>* found=nullptr;std::atomic<uint64_t>* spare=nullptr;
        for(size_t n=0,i=hashOf(e)%Size;n<Size;++n,i=(i+1)%Size){auto& s=s_[i];const uint64_t cur=s.load(std::memory_order_relaxed);
            if((cur&EntityMask)==e){found=&s;break;}
            if(!(cur&EntityMask)){if(!spare)spare=&s;break;}
            if(!spare&&(cur>>48)==0)spare=&s;}
        if(found){found->store(packed(e,r),std::memory_order_release);continue;}
        if(!spare){all=false;continue;}
        spare->store(packed(e,r),std::memory_order_release);}   // one store: a reader sees the old pair or the new one
    return all;}
Role Watch::role(uint64_t e) const {
    if(!e||e>EntityMask)return Role::None;
    for(size_t n=0,i=hashOf(e)%Size;n<Size;++n,i=(i+1)%Size){const auto& s=s_[i];uint64_t cur=s.load(std::memory_order_acquire);
        if(!(cur&EntityMask))return Role::None;
        if((cur&EntityMask)==e){
#ifdef MUTANT_MULEHIT_WATCH_SPLIT
            gap();cur=s.load(std::memory_order_acquire);   // the mutant: the role read apart from the entity
#endif
            const uint64_t r=cur>>48;return r==1?Role::Puppet:r==2?Role::Mine:Role::None;}}
    return Role::None;}
size_t Watch::used() const {size_t n=0;for(const auto& s:s_)n+=(s.load(std::memory_order_relaxed)>>48)!=0;return n;}
void Allow::grant(uint64_t e,uint32_t until,uint32_t now){
    Slot* pick=nullptr;
    for(auto& s:s_){const uint64_t cur=s.entity.load(std::memory_order_relaxed);
        if(cur==e){pick=&s;break;}
        if(!pick&&(!cur||int32_t(s.until.load(std::memory_order_relaxed)-now)<=0))pick=&s;}
    if(!pick)pick=&s_[0];   // all eight in use: the first is taken over (a grant is short)
    const uint32_t v=pick->version.load(std::memory_order_relaxed);
    pick->version.store(v+1,std::memory_order_relaxed);std::atomic_thread_fence(std::memory_order_release);   // odd: being written
    pick->entity.store(e,std::memory_order_relaxed);
#ifdef MUTANT_MULEHIT_ALLOW_SPLIT
    gap();
#endif
    pick->until.store(until,std::memory_order_relaxed);
    pick->version.store(v+2,std::memory_order_release);}
bool Allow::allowed(uint64_t e,uint32_t now) const {
    if(!e)return false;
    for(const auto& s:s_){
#ifdef MUTANT_MULEHIT_ALLOW_SPLIT
        if(s.entity.load(std::memory_order_acquire)==e){gap();if(int32_t(s.until.load(std::memory_order_acquire)-now)>0)return true;}   // the mutant: no snapshot
#else
        for(int tries=0;tries<8;++tries){
            const uint32_t v=s.version.load(std::memory_order_acquire);if(v&1)continue;
            const uint64_t ent=s.entity.load(std::memory_order_relaxed);const uint32_t un=s.until.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if(s.version.load(std::memory_order_relaxed)!=v)continue;
            if(ent==e&&int32_t(un-now)>0)return true;
            break;}   // a slot that stays torn for eight reads counts as not allowed
#endif
    }
    return false;}
void Ring::push(const Captured& c){
    uint64_t pos=head_.load(std::memory_order_relaxed);
    for(;;){Slot& s=s_[pos%Size];const uint64_t seq=s.seq.load(std::memory_order_acquire);const int64_t dif=int64_t(seq-pos);
#ifdef MUTANT_MULEHIT_RING_OVERWRITE
        const bool free=dif<=0;   // the mutant: a full queue is written over
#else
        const bool free=dif==0;
#endif
        if(free){if(head_.compare_exchange_weak(pos,pos+1,std::memory_order_relaxed)){s.v=c;s.seq.store(pos+1,std::memory_order_release);return;}}   // the slot is ours until it is published
        else if(dif<0){dropped_.fetch_add(1,std::memory_order_relaxed);return;}   // a whole lap behind: full
        else pos=head_.load(std::memory_order_relaxed);}}
size_t Ring::drain(std::vector<Captured>& out){
    size_t n=0;
    for(;;){Slot& s=s_[tail_%Size];
        if(s.seq.load(std::memory_order_acquire)!=tail_+1)break;   // empty, or a producer has the slot and has not published it
        out.push_back(s.v);s.seq.store(tail_+Size,std::memory_order_release);++tail_;++n;}
    return n;}
// ---- The gate --------------------------------------------------------------------------------------------------------------
bool Gate::repeated(uint64_t entity,const MuleHit& h){
    uint64_t k=entity*0x9e3779b97f4a7c15ULL^(uint64_t(h.eventId)<<20)^(uint64_t(h.attackId)<<4)^uint64_t(uint32_t(h.joint))*0x100000001b3ULL;
    if(!k)k=1;
    for(const auto& r:recent_)if(r.load(std::memory_order_relaxed)==k)return true;
    recent_[recentAt_.fetch_add(1,std::memory_order_relaxed)%recent_.size()].store(k,std::memory_order_relaxed);
    return false;}
void Gate::built(uint64_t entity,const uint8_t* record,uint32_t porter,uint32_t nowMs){
    stats.builds.fetch_add(1,std::memory_order_relaxed);
    if(!entity||watch.role(entity)!=Role::Mine)return;
    Captured c;c.hit=decode(record);c.entity=entity;c.role=Role::Mine;c.who=attribute(c.hit.source,porter);c.atMs=nowMs;
    ring.push(c);stats.mine.fetch_add(1,std::memory_order_relaxed);}
uint8_t Gate::reject(uint64_t entity,const uint8_t* record,uint8_t original,uint32_t porter,uint32_t nowMs){
    if(!entity||watch.role(entity)!=Role::Puppet)return original;
#ifndef MUTANT_MULEHIT_NO_ALLOW
    if(allow.allowed(entity,nowMs)){stats.passed.fetch_add(1,std::memory_order_relaxed);return original;}
#endif
    stats.rejected.fetch_add(1,std::memory_order_relaxed);
#ifndef MUTANT_MULEHIT_CAPTURE_REJECTED
    if(original!=0)return 1;   // the game would have refused it anyway (a repeat, a state that takes no hits): not a blow
#endif
    Captured c;c.hit=decode(record);c.entity=entity;c.role=Role::Puppet;c.who=attribute(c.hit.source,porter);c.atMs=nowMs;
    if(c.who==Who::Other){stats.foreign.fetch_add(1,std::memory_order_relaxed);return 1;}
#ifndef MUTANT_MULEHIT_NO_REPEAT
    if(repeated(entity,c.hit)){stats.duplicates.fetch_add(1,std::memory_order_relaxed);return 1;}
#endif
    ring.push(c);stats.captured.fetch_add(1,std::memory_order_relaxed);
#ifdef MUTANT_MULEHIT_ACCEPT
    return original;   // the mutant: the puppet takes the blow as well
#endif
    return 1;}
bool Gate::silence(uint64_t entity) const {
#ifndef MUTANT_MULEHIT_SILENCE_ALL
    return entity&&watch.role(entity)==Role::Puppet;
#else
    return entity&&watch.role(entity)!=Role::None;   // the mutant: an awake copy's swings are cut too
#endif
}
// ---- Pins ------------------------------------------------------------------------------------------------------------------
const codepins::Table Pins={
    {"the record builder",FnBuild,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x28}},
    {"the rejection predicate",FnReject,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,0x7f,0x38,0x46}},
    {"the queue append",FnAppend,{0x48,0x89,0x5c,0x24,0x18,0x55,0x48,0x83,0xec,0x20,0x4c,0x8b,0x41,0x08}},
    {"the weak-pointer link",FnLink,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9}},
    {"the weak-pointer unlink",FnUnlink,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9}},
    {"the close-combat event latch",FnCloseEvent,{0x81,0x3a,0xc7,0x03,0x1c,0x47,0x75,0x04,0x44,0x88,0x49,0x18,0xc3}},
    {"the close-combat physics query",FnCloseUpdate,{0x40,0x53,0x48,0x81,0xec,0x50,0x02,0x00,0x00,0x48,0x8b,0x05,0x00,0xd4,0x40,0x02}},
    {"the throw event",FnThrowEvent,{0x40,0x53,0x48,0x83,0xec,0x20,0x8b,0x02,0x48,0x8b,0xd9,0x3d,0xc7,0x03,0x1c,0x47}},
};
const std::array<SlotPin,5> Slots={{
    {DamageVtable,SlotReject,FnReject,"the damage component's rejection slot"},
    {DamageVtable,SlotBuild,FnBuild,"the damage component's builder slot"},
    {CloseVtable,SlotCloseUpdate,FnCloseUpdate,"the close-combat update slot"},
    {CloseVtable,SlotCloseEvent,FnCloseEvent,"the close-combat event slot"},
    {ThrowVtable,SlotThrowEvent,FnThrowEvent,"the throw event slot"},
}};
std::string check(const discovery::Sampler& s){
#ifndef MUTANT_MULEHIT_PIN_BYTES
    if(auto why=codepins::check(s,Pins);!why.empty())return why;
#endif
    for(const auto& slot:Slots){uint64_t got=0;if(!s.read(s.base+slot.vtable+slot.offset,&got,8))return std::string(slot.name)+" is unreadable";
#ifndef MUTANT_MULEHIT_PIN_SLOTS
        if(got!=s.base+slot.fn)return std::string(slot.name)+" holds another function";
#endif
    }
    return {};
}
Gate& gate(){static Gate g;return g;}
std::string describe(const Captured& c){
    std::ostringstream o;const MuleHit& h=c.hit;
    o<<std::hex<<"attack 0x"<<h.attackId<<std::dec<<" life "<<h.life<<" conscious "<<h.conscious<<" reaction "<<h.reaction<<" joint "<<h.joint<<" event "<<h.eventId
     <<std::hex<<" source 0x"<<h.source<<" entity 0x"<<c.entity<<std::dec<<(c.role==Role::Mine?" mine":" puppet")
     <<(c.who==Who::Local?" local":c.who==Who::Other?" other":" unknown")<<" at "<<c.atMs;
    return o.str();}
// ---- Windows ---------------------------------------------------------------------------------------------------------------
#ifndef _WIN32
bool install(const discovery::Sampler&,std::string& why){why="Windows only";return false;}
bool installed(){return false;}
bool uninstall(std::string&){return true;}
bool watchSet(const std::vector<std::pair<uint64_t,Role>>& v){return gate().watch.set(v);}
void allow(uint64_t,uint32_t){}
bool replay(uint64_t,uint64_t,uint64_t,uint64_t,const MuleHit&,int,std::string& why){why="Windows only";return false;}
uint32_t porterId(uint64_t){return 0xffffffffu;}
#else
namespace {
bool installed_=false;uint64_t image_=0;
using BuildFn=void(*)(uint64_t,uint64_t,uint64_t,uint8_t*);using RejectFn=uint8_t(*)(uint64_t,const uint8_t*);
using EventFn=void(*)(uint64_t,const uint32_t*,uint8_t,uint8_t);using UpdateFn=void(*)(uint64_t);
using AppendFn=int(*)(void*,const void*);using WeakFn=void(*)(void*);
BuildFn origBuild=nullptr;RejectFn origReject=nullptr;EventFn origClose=nullptr,origThrow=nullptr;UpdateFn origUpdate=nullptr;
// The game's own links, read as it reads them (the wraps run on its workers).
bool plain(uint64_t at,void* out,size_t n){if(at<0x10000||at>=0x800000000000ULL)return false;std::memcpy(out,reinterpret_cast<const void*>(at),n);return true;}
bool safe(uint64_t at,void* out,size_t n){SIZE_T got=0;return at>=0x10000&&at<0x800000000000ULL&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,n,&got)&&got==n;}
uint64_t entityOfDamage(uint64_t d){uint64_t e=0;return plain(d+DamageEntity,&e,8)?e:0;}
uint64_t entityOfMode(uint64_t self,uint64_t at){uint64_t w=0,e=0;if(!plain(self+WeaponOwner,&w,8)||w!=self-at||!plain(w+DamageEntity,&e,8))return 0;return e;}
uint32_t porter(){return porterId(image_);}
void wrapBuild(uint64_t d,uint64_t p,uint64_t i,uint8_t* r){const wrapguard::Scope inside;origBuild(d,p,i,r);gate().built(entityOfDamage(d),r,porter(),GetTickCount());}
uint8_t wrapReject(uint64_t d,const uint8_t* r){const wrapguard::Scope inside;const uint8_t o=origReject(d,r);return gate().reject(entityOfDamage(d),r,o,porter(),GetTickCount());}
void wrapCloseEvent(uint64_t self,const uint32_t* hash,uint8_t a,uint8_t b){
    const wrapguard::Scope inside;
    uint32_t h=0;if(plain(reinterpret_cast<uint64_t>(hash),&h,4)&&h==SwingEvent&&gate().silence(entityOfMode(self,CloseModeAt))){gate().stats.swings.fetch_add(1,std::memory_order_relaxed);return;}
    origClose(self,hash,a,b);}
void wrapCloseUpdate(uint64_t self){
    const wrapguard::Scope inside;
    if(gate().silence(entityOfMode(self,CloseModeAt))){auto* latch=reinterpret_cast<volatile uint8_t*>(self+ModeLatch);if(*latch){*latch=0;gate().stats.swings.fetch_add(1,std::memory_order_relaxed);}}
    origUpdate(self);}
void wrapThrowEvent(uint64_t self,const uint32_t* hash,uint8_t a,uint8_t b){
    const wrapguard::Scope inside;
    uint32_t h=0;if(plain(reinterpret_cast<uint64_t>(hash),&h,4)&&h==SwingEvent&&gate().silence(entityOfMode(self,ThrowModeAt))){gate().stats.swings.fetch_add(1,std::memory_order_relaxed);return;}
    origThrow(self,hash,a,b);}
bool swap(uint64_t vtable,uint32_t offset,uint64_t fn,std::string& why){
    auto* slot=reinterpret_cast<std::atomic<uint64_t>*>(vtable+offset);DWORD old=0,back=0;
    if(!VirtualProtect(slot,8,PAGE_READWRITE,&old)){why="VirtualProtect refused";return false;}
    slot->store(fn,std::memory_order_release);VirtualProtect(slot,8,old,&back);return true;}
}
bool installed(){return installed_;}
bool uninstall(std::string& why){
    if(!installed_)return true;
    struct Put {uint32_t vtable,offset;uint64_t wrap,fn;};
    const Put puts[]={{DamageVtable,SlotBuild,reinterpret_cast<uint64_t>(&wrapBuild),FnBuild},{DamageVtable,SlotReject,reinterpret_cast<uint64_t>(&wrapReject),FnReject},
        {CloseVtable,SlotCloseUpdate,reinterpret_cast<uint64_t>(&wrapCloseUpdate),FnCloseUpdate},{CloseVtable,SlotCloseEvent,reinterpret_cast<uint64_t>(&wrapCloseEvent),FnCloseEvent},
        {ThrowVtable,SlotThrowEvent,reinterpret_cast<uint64_t>(&wrapThrowEvent),FnThrowEvent}};
    bool all=true;
    for(const auto& p:puts){auto* slot=reinterpret_cast<std::atomic<uint64_t>*>(image_+p.vtable+p.offset);
        const uint64_t now=slot->load(std::memory_order_acquire);
        if(now==image_+p.fn)continue;                           // already the original
        if(now!=p.wrap){all=false;why="a slot holds another function than this module's wrap";continue;}   // someone else's: left alone
        DWORD old=0,back=0;if(!VirtualProtect(slot,8,PAGE_READWRITE,&old)){all=false;why="VirtualProtect refused";continue;}
        slot->store(image_+p.fn,std::memory_order_release);VirtualProtect(slot,8,old,&back);}
    gate().watch.set({});
    if(all)installed_=false;
    return all;}
uint32_t porterId(uint64_t base){uint32_t id=0xffffffffu;if(!safe(base+game::PorterActor::IdSlot,&id,4))return 0xffffffffu;return id;}
bool install(const discovery::Sampler& s,std::string& why){
    if(installed_)return true;
    why=check(s);if(!why.empty())return false;
    const uint64_t base=s.base;
    image_=base;
    origReject=reinterpret_cast<RejectFn>(base+FnReject);origBuild=reinterpret_cast<BuildFn>(base+FnBuild);
    origUpdate=reinterpret_cast<UpdateFn>(base+FnCloseUpdate);origClose=reinterpret_cast<EventFn>(base+FnCloseEvent);origThrow=reinterpret_cast<EventFn>(base+FnThrowEvent);
    if(!swap(base+DamageVtable,SlotBuild,reinterpret_cast<uint64_t>(&wrapBuild),why)||!swap(base+DamageVtable,SlotReject,reinterpret_cast<uint64_t>(&wrapReject),why)
       ||!swap(base+CloseVtable,SlotCloseUpdate,reinterpret_cast<uint64_t>(&wrapCloseUpdate),why)||!swap(base+CloseVtable,SlotCloseEvent,reinterpret_cast<uint64_t>(&wrapCloseEvent),why)
       ||!swap(base+ThrowVtable,SlotThrowEvent,reinterpret_cast<uint64_t>(&wrapThrowEvent),why))return false;   // a half swap still calls the originals: harmless
    installed_=true;return true;}
bool watchSet(const std::vector<std::pair<uint64_t,Role>>& v){return gate().watch.set(v);}
void allow(uint64_t entity,uint32_t ms){const uint32_t now=GetTickCount();gate().allow.grant(entity,now+ms,now);}
bool replay(uint64_t base,uint64_t actor,uint64_t entity,uint64_t body,const MuleHit& hit,int jointCount,std::string& why){
    if(!installed_){why="not installed";return false;}
    if(!valid(hit,jointCount)){why="the record does not validate";return false;}
    if(!replayable(hit.attackId)){why="the attack is state only";return false;}
    uint64_t d=0,vt=0,owner=0;
    if(!actor||!safe(actor+ActorDamage,&d,8)||!d||!safe(d,&vt,8)||vt!=base+DamageVtable){why="the copy has no damage component";return false;}
    if(!safe(d+DamageEntity,&owner,8)||owner!=entity){why="the damage component belongs to another entity";return false;}
    alignas(16) uint8_t r[RecordBytes];MuleHit h=hit;h.source=NoSource;build(h,r);
    const auto append=reinterpret_cast<AppendFn>(base+FnAppend);const auto link=reinterpret_cast<WeakFn>(base+FnLink),unlink=reinterpret_cast<WeakFn>(base+FnUnlink);
    uint64_t live=0;const bool weak=body&&safe(body,&live,8)&&live;   // a body whose first word reads: a live entity
    if(weak){const uint64_t at=body+game::WeakPtrRTTITarget::Bias;std::memcpy(r+OffWeak,&at,8);link(r+OffWeak);}
    append(reinterpret_cast<void*>(d+DamageQueue),r);
    if(weak)unlink(r+OffWeak);
    gate().stats.replayed.fetch_add(1,std::memory_order_relaxed);
    return true;}
#endif
}
