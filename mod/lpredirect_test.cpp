// lpredirect.h without a game. Everywhere: the key table, the frame stack, the selector, the stand-in fill and the lab
// parser. On Windows (WSL interop): the real stubs and thunks on fake game functions: the lookup copied byte for byte
// from the game, a typed lookup with the game's prologue, and update functions in fake pointer slots that take a
// double in xmm1 and stack arguments. Inside a registered update the lookups give the stand-in (index 0 and the local
// selector only); outside, nested in an unregistered update, and on another thread they give the real player.
#include "lpredirect.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
namespace lp=mod::lpredirect;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"lpredirect oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)

static void portable(){
    lp::Table t;
    CHECK(t.find(5)==0);CHECK(t.add(5,100));CHECK(t.add(6,200));CHECK(t.find(5)==100);CHECK(t.find(6)==200);
    CHECK(t.add(5,300)&&t.find(5)==300&&t.size()==2);
    t.remove(5);CHECK(t.find(5)==0&&t.find(6)==200&&t.size()==1);
    CHECK(t.add(7,400)&&t.find(7)==400&&t.size()==2);   // reuses the freed entry
    CHECK(!t.add(0,1)&&!t.add(1,0));
    t.clear();CHECK(t.find(6)==0&&t.size()==0);
    for(uint64_t k=1;k<=lp::MaxKeys;++k)CHECK(t.add(k,k));
    CHECK(!t.add(lp::MaxKeys+1,1));
    // keyOf: itself, a component's owner, a weapon component's secondary base.
    uint64_t comp[16]{};comp[lp::ComponentOwner/8]=0xabc;
    auto rd=[](uint64_t a,uint64_t& v){v=*reinterpret_cast<const uint64_t*>(a);return true;};
    CHECK(lp::keyOf(lp::Owner::Self,77,rd)==77);
    CHECK(lp::keyOf(lp::Owner::Component,uint64_t(comp),rd)==0xabc);
    CHECK(lp::keyOf(lp::Owner::WeaponBase,uint64_t(comp)+lp::WeaponBaseOffset,rd)==0xabc);
    {uint64_t holder[0x40]{};holder[0x180/8]=0xdef;CHECK(lp::keyOf(lp::Owner::Field,uint64_t(holder),rd,0x180)==0xdef);}
    // Frames: push/pop in order, overflow refused and counted.
    lp::Frames f;CHECK(f.push(1,10)&&f.push(2,20));auto a=f.pop();CHECK(a.ret==2&&a.prev==20);a=f.pop();CHECK(a.ret==1&&a.prev==10);
    for(size_t i=0;i<lp::MaxDepth;++i)CHECK(f.push(i,i));
    CHECK(!f.push(9,9)&&f.overflows==1);
    CHECK(lp::wrap(1,0)&&lp::wrap(0,1)&&!lp::wrap(0,0));
    uint32_t sel[6]{0,1,2,0,0,0};CHECK(lp::localSelector(sel));
    sel[0]=1;CHECK(!lp::localSelector(sel));sel[0]=0;sel[2]=1;CHECK(!lp::localSelector(sel));sel[2]=2;sel[4]=8;CHECK(!lp::localSelector(sel));
    // fill: the real bytes, then the body, its place and no vehicle.
    std::vector<uint8_t> real(lp::PlayerGameSize,0x5a),b(lp::PlayerGameSize,0);
    const double at[3]{1.5,2.5,3.5};lp::fill(b.data(),real.data(),0x1234,at);
    uint64_t e=0;std::memcpy(&e,b.data()+lp::PlayerEntity,8);CHECK(e==0x1234);
    double p[3];std::memcpy(p,b.data()+lp::PlayerPosition,24);CHECK(p[0]==1.5&&p[1]==2.5&&p[2]==3.5);
    uint32_t veh=0;std::memcpy(&veh,b.data()+lp::PlayerStatus+lp::StatusVehicle,4);CHECK(veh==lp::NoActor);
    CHECK(b[0]==0x5a&&b[lp::PlayerGameSize-1]==0x5a);
    const double at2[3]{9,8,7};lp::refresh(b.data(),0x99,at2);std::memcpy(&e,b.data()+lp::PlayerEntity,8);std::memcpy(p,b.data()+lp::PlayerPosition,24);CHECK(e==0x99&&p[2]==7);
    // the resolver's decision: only in a context, only the porter's id once learned, only when switched on
    {auto& a=lp::actors();CHECK(lp::resolveBefore(7,true)==0);a.porterWeak=0x9020;lp::resolveAfter(7,0x5000,0x1234);CHECK(a.porterId==lp::NoId);
     lp::resolveAfter(7,0x5000,0x9020);CHECK(a.porterId==7&&a.porterActor==0x5000);lp::resolveAfter(8,0x6000,0x9020);CHECK(a.porterId==7);
     a.standin=0xabc0;CHECK(lp::resolveBefore(7,true)==0);a.replace=true;CHECK(lp::resolveBefore(7,true)==0xabc0&&lp::resolveBefore(7,false)==0&&lp::resolveBefore(8,true)==0);
     CHECK(a.replaced==1&&a.porterHits==2);a.replace=false;a.standin=0;a.porterId=lp::NoId;a.porterWeak=0;a.porterActor=0;}
    // trampolines: a plain prologue copied; a rip-relative load and a relative call made absolute; jmp back past it
    {const auto& a=lp::ForcedFns[0];auto t=lp::trampoline(a,0x1000,0);CHECK(t.size()==a.len+14&&std::memcmp(t.data(),a.bytes.data(),a.len)==0);
     uint64_t back=0;std::memcpy(&back,t.data()+t.size()-8,8);CHECK(back==0x1000+a.len);
     for(const auto& f:lp::ForcedFns){if(f.reloc==lp::Reloc::None)continue;const uint64_t base=0x140000000,fn=base+f.rva;const auto r=lp::trampoline(f,fn,base);
        const size_t keep=f.len-(f.reloc==lp::Reloc::RipLoad?7:5);CHECK(std::memcmp(r.data(),f.bytes.data(),keep)==0);
        // the original's own target, decoded from its rel32, is the absolute one written
        int32_t rel=0;std::memcpy(&rel,f.bytes.data()+f.len-4,4);const uint64_t orig=fn+f.len+int64_t(rel);
        uint64_t abs=0;std::memcpy(&abs,r.data()+keep+2,8);CHECK(abs==orig&&abs==base+f.target);
        CHECK(r[keep]==0x48&&r[keep+1]==(f.reloc==lp::Reloc::RipLoad?0xa1:0xb8));std::memcpy(&back,r.data()+r.size()-8,8);CHECK(back==fn+f.len);}}
    // the porter-id getter: the fake id only in a context, only when on and a stand-in actor exists; the fake id
    // resolves to the stand-in in any context
    {auto& a=lp::actors();CHECK(lp::porterIdFor(0,true)==0);a.fakeId=true;CHECK(lp::porterIdFor(0,true)==0);a.standin=0xabc0;
     CHECK(lp::porterIdFor(0,true)==lp::FakeId&&lp::porterIdFor(0,false)==0);CHECK(lp::resolveBefore(lp::FakeId,false)==0xabc0&&lp::resolveBefore(lp::FakeId,true)==0xabc0);
     a.fakeId=false;CHECK(lp::porterIdFor(0,true)==0&&lp::resolveBefore(lp::FakeId,false)==0);a.standin=0;}
    // the game's targets: every address filled from the image base
    {const auto t=lp::gameTargets(0x140000000);CHECK(t.lookup==0x140000000+lp::Lookup&&t.typed&&t.typedResume&&t.resolve&&t.resolveResume);
     CHECK(t.idSlot==0x140000000+lp::IdGetterSlot&&t.porterId==0x140000000+lp::PorterIdGlobal&&t.idSlotExpected==0x140000000+lp::IdGetterFn);
     for(size_t i=0;i<lp::Slots.size();++i)CHECK(t.slots[i]==0x140000000+lp::Slots[i].slot);}
    // parse
    auto s=lp::parse("lpredirect 12 1 S1","S1");CHECK(s&&s->kind==lp::Ask::On&&s->group==12&&s->body==1&&!s->last);
    s=lp::parse("lpredirect last 0 S1","S1");CHECK(s&&s->kind==lp::Ask::On&&s->last&&s->body==0);
    s=lp::parse("lpredirect watch 12 1 S1","S1");CHECK(s&&s->kind==lp::Ask::Watch&&s->group==12&&s->body==1);
    s=lp::parse("lpredirect sample S1","S1");CHECK(s&&s->kind==lp::Ask::Sample);
    s=lp::parse("lpredirect seen S1","S1");CHECK(s&&s->kind==lp::Ask::Seen);
    {lp::see(0,5);CHECK(!lp::seen().v[0][0].load());lp::seen().on=true;for(int k=0;k<3;++k){lp::see(0,0x1000);lp::see(0,0x2000);}
     size_t n=0;for(auto& x:lp::seen().v[0])n+=x.load()!=0;CHECK(n==2);lp::seen().on=false;for(auto& x:lp::seen().v[0])x=0;}
    s=lp::parse("lpredirect off S1","S1");CHECK(s&&s->kind==lp::Ask::Off);
    s=lp::parse("lpredirect actor on S1","S1");CHECK(s&&s->kind==lp::Ask::ActorOn);s=lp::parse("lpredirect actor off S1","S1");CHECK(s&&s->kind==lp::Ask::ActorOff);
    s=lp::parse("lpredirect free on S1","S1");CHECK(s&&s->kind==lp::Ask::FreeOn);
    s=lp::parse("lpredirect id on S1","S1");CHECK(s&&s->kind==lp::Ask::IdOn);
    s=lp::parse("lpredirect blind on S1","S1");CHECK(s&&s->kind==lp::Ask::BlindOn);
    {auto& a=lp::actors();a.porterId=0;CHECK(!lp::blindReject(0,true));a.blind=true;CHECK(lp::blindReject(0,true)&&!lp::blindReject(0,false)&&!lp::blindReject(2,true)&&lp::blindReject(0x200000,true));a.blind=false;a.porterId=lp::NoId;}
    s=lp::parse("lpredirect force mgr2 on S1","S1");CHECK(s&&s->kind==lp::Ask::ForceOn&&s->name=="mgr2");
    s=lp::parse("lpredirect force all off S1","S1");CHECK(s&&s->kind==lp::Ask::ForceOff&&s->name=="all");CHECK(!lp::parse("lpredirect force nope on S1","S1"));
    s=lp::parse("lpredirect S1","S1");CHECK(s&&s->kind==lp::Ask::Status);
    CHECK(!lp::parse("lpredirect 12 1 S2","S1")&&!lp::parse("lpredirect 0 1 S1","S1")&&!lp::parse("lpredirect 12 x S1","S1")&&!lp::parse("lpredirectx S1","S1"));
    // thunk shapes: the stubs end in the game's own bytes.
    const auto ls=lp::lookupStub(3,0x1000);CHECK(std::memcmp(ls.data()+ls.size()-lp::LookupSize,lp::LookupBytes.data(),lp::LookupSize)==0);
    const auto ts=lp::typedStub(3,0x1000,0x2000);CHECK(std::memcmp(ts.data()+ts.size()-14-lp::TypedBytes.size(),lp::TypedBytes.data(),lp::TypedBytes.size())==0);
}

#ifdef _WIN32
// ---- fakes ----
struct alignas(16) FakePlayer {uint8_t b[lp::PlayerGameSize];};
static FakePlayer players[2];
static uint8_t* pm=nullptr;   // count at +0x38, list at +0x40, typed cache at +0x48
static uint64_t playerList[2];
using LookupFn=uint64_t(*)(uint64_t,uint32_t);using TypedFn=uint64_t(*)(uint64_t,const uint32_t*);
static LookupFn lookup=nullptr;static TypedFn typed=nullptr;
using ResolveFn=uint64_t(*)(uint64_t,uint32_t);static ResolveFn resolve=nullptr;
using FilterFn=uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t*);static FilterFn filter=nullptr;static uint8_t stim0[0x100],stim2[0x100];   // a fake filter: *out5 = 0x1234, true
static uint64_t actorTable[4];   // the fake resolver: table[id]
static uint64_t fakeSlots[lp::Slots.size()];
static uint32_t porterIdValue=0;static uint64_t idSlot=0;   // the fake manager's vt+0x40 slot and the global it reads
using IdFn=uint32_t*(*)(uint64_t,uint32_t*);
__attribute__((noinline)) uint32_t* realIdGetter(uint64_t,uint32_t* out){*out=porterIdValue;return out;}
static uint32_t askId(){uint32_t v=0xdead;reinterpret_cast<IdFn>(idSlot)(0,&v);return v;}
static const uint32_t localSel[6]{0,1,2,0,0,0},otherSel[6]{1,1,2,0,0,0};
using UpdateFn=double(*)(uint64_t,double,uint64_t,uint64_t,uint64_t,uint64_t);
struct Seen {uint64_t in0=0,in1=0,inTyped=0,inOtherTyped=0,afterNested=0,nested=0,thread=0,actor2=0,actor3=0,filt0=0,filt2=0;uint32_t id=0;double dt=0;uint64_t a3=0,a4=0,a5=0,a6=0;};
static Seen seen[lp::Slots.size()];
static uint64_t self[lp::Slots.size()];
// A fake update: what the lookups give inside, its arguments as received; slot 0 nests slot 1 (unregistered `this`).
template<size_t I> __attribute__((noinline)) double update(uint64_t me,double dt,uint64_t a3,uint64_t a4,uint64_t a5,uint64_t a6){
    auto& s=seen[I];s.dt=dt;s.a3=a3;s.a4=a4;s.a5=a5;s.a6=a6;(void)me;
    s.id=askId();s.actor2=resolve(uint64_t(actorTable),2);
    {uint64_t e=7;s.filt0=filter(1,uint64_t(stim0),3,4,&e);uint64_t e2=7;s.filt2=filter(1,uint64_t(stim2),3,4,&e2);(void)e;(void)e2;}s.actor3=resolve(uint64_t(actorTable),3);
    s.in0=lookup(uint64_t(pm),0);s.in1=lookup(uint64_t(pm),1);s.inTyped=typed(uint64_t(pm),localSel);s.inOtherTyped=typed(uint64_t(pm),otherSel);
    if(I==0){auto f=reinterpret_cast<UpdateFn>(fakeSlots[1]);f(0xdead,0.5,1,2,3,4);s.nested=seen[1].in0;s.afterNested=lookup(uint64_t(pm),0);
        std::thread([&]{s.thread=lookup(uint64_t(pm),0);}).join();}
    return dt*2+double(a6);
}
static UpdateFn fns[lp::Slots.size()]={update<0>,update<1>,update<2>,update<3>,update<4>,update<5>,update<6>,update<7>,update<8>};
static uint8_t* exec(size_t n){return static_cast<uint8_t*>(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));}

static void windows(bool expansion){
    // --expansion: the redirect's TLS slots past 64 (the game's case: it holds over 100).
    if(expansion)for(int i=0;i<80;++i)TlsAlloc();
    pm=static_cast<uint8_t*>(std::calloc(1,0x100));
    *reinterpret_cast<uint32_t*>(players[0].b+lp::PlayerIndex)=0;*reinterpret_cast<uint32_t*>(players[1].b+lp::PlayerIndex)=1;
    playerList[0]=uint64_t(&players[0]);playerList[1]=uint64_t(&players[1]);
    *reinterpret_cast<int32_t*>(pm+lp::ManagerCount)=2;*reinterpret_cast<uint64_t*>(pm+lp::ManagerList)=uint64_t(playerList);*reinterpret_cast<uint64_t*>(pm+0x48)=uint64_t(&players[0]);
    // The game's lookup, byte for byte, with room for the patch.
    uint8_t* lk=exec(0x100);std::memset(lk,0xcc,0x100);std::memcpy(lk,lp::LookupBytes.data(),lp::LookupSize);lookup=reinterpret_cast<LookupFn>(lk);
    // A typed lookup with the game's prologue: sel[1] == 1 gives the cache, anything else 0.
    uint8_t* ty=exec(0x100);std::memset(ty,0xcc,0x100);std::memcpy(ty,lp::TypedBytes.data(),13);
    const uint8_t rest[]{0x75,0x0a,0x48,0x8b,0x41,0x48,0x48,0x83,0xc4,0x20,0x5f,0xc3,0x31,0xc0,0x48,0x83,0xc4,0x20,0x5f,0xc3};std::memcpy(ty+13,rest,sizeof rest);
    typed=reinterpret_cast<TypedFn>(ty);
    // A resolver with the game's prologue: table[id] (rcx the table).
    uint8_t* rs=exec(0x100);std::memset(rs,0xcc,0x100);std::memcpy(rs,lp::ResolveBytes.data(),14);
    const uint8_t rbody[]{0x48,0x83,0xec,0x20,0x89,0xd0,0x48,0x8b,0x04,0xc1,0x48,0x83,0xc4,0x20,0x41,0x5e,0x5f,0x5e,0x48,0x8b,0x5c,0x24,0x10,0x48,0x8b,0x6c,0x24,0x18,0xc3};
    std::memcpy(rs+14,rbody,sizeof rbody);resolve=reinterpret_cast<ResolveFn>(rs);
    uint8_t* fl=exec(0x100);std::memset(fl,0xcc,0x100);std::memcpy(fl,lp::FilterBytes.data(),14);
    const uint8_t fbody[]{0x48,0x8b,0x45,0x60,0x48,0xc7,0x00,0x34,0x12,0x00,0x00,0xb8,0x01,0x00,0x00,0x00,0x41,0x5f,0x41,0x5e,0x41,0x5c,0x5f,0x5e,0x5b,0x5d,0xc3};
    std::memcpy(fl+14,fbody,sizeof fbody);filter=reinterpret_cast<FilterFn>(fl);
    *reinterpret_cast<uint32_t*>(stim0+lp::StimulusId)=3;   // the fake porter id (learned below)
   *reinterpret_cast<uint32_t*>(stim2+lp::StimulusId)=2;
    {uint64_t e=0;CHECK(filter(1,uint64_t(stim0),3,4,&e)==1&&e==0x1234);}
    static uint64_t porterActor[0x20]{},otherActor[0x20]{};porterActor[lp::ActorEntityWeak/8]=0x7020;otherActor[lp::ActorEntityWeak/8]=0x8020;
    actorTable[2]=uint64_t(otherActor);actorTable[3]=uint64_t(porterActor);
    CHECK(resolve(uint64_t(actorTable),3)==uint64_t(porterActor));
    CHECK(lookup(uint64_t(pm),0)==uint64_t(&players[0])&&lookup(uint64_t(pm),1)==uint64_t(&players[1])&&lookup(uint64_t(pm),7)==0);
    CHECK(typed(uint64_t(pm),localSel)==uint64_t(&players[0]));
    std::array<uint64_t,lp::Slots.size()> want{};for(size_t i=0;i<lp::Slots.size();++i){fakeSlots[i]=uint64_t(fns[i]);want[i]=fakeSlots[i];}
    lp::Targets t;t.lookup=uint64_t(lk);t.typed=uint64_t(ty);t.typedResume=uint64_t(ty+13);t.resolve=uint64_t(rs);t.resolveResume=uint64_t(rs+14);
    t.filter=uint64_t(fl);t.filterResume=uint64_t(fl+14);
    idSlot=uint64_t(&realIdGetter);t.idSlot=uint64_t(&idSlot);t.porterId=uint64_t(&porterIdValue);t.idSlotExpected=uint64_t(&realIdGetter);for(size_t i=0;i<lp::Slots.size();++i)t.slots[i]=uint64_t(&fakeSlots[i]);
    CHECK(lp::verify(t,want).empty());
    lp::install(t);CHECK(lp::installed());CHECK((lp::tlsIndex()>=64)==expansion);
    CHECK(lp::verify(t,want)!="");   // patched now
    // The stand-in and the owners: slot 0 (Self) and slots 4..6 (component kinds) registered, slot 1's `this` not.
    static FakePlayer standin;std::memcpy(standin.b,players[0].b,sizeof standin.b);
    const uint64_t entity=0x5550000;uint64_t comp[16]{};comp[lp::ComponentOwner/8]=entity;
    static uint64_t holder[lp::Slots.size()][0x40];   // a Field slot's object: the registered AI at its offset
    constexpr size_t Unregistered=5;   // a Self slot whose `this` is not in the table (slot 1 is the nested one)
    for(size_t i=0;i<lp::Slots.size();++i){const auto o=lp::Slots[i].owner;
        if(o==lp::Owner::Field){holder[i][lp::Slots[i].off/8]=0x4440000;self[i]=uint64_t(holder[i]);continue;}
        self[i]=o==lp::Owner::Component?uint64_t(comp):o==lp::Owner::WeaponBase?uint64_t(comp)+lp::WeaponBaseOffset:i==1?0xdead:i==Unregistered?0x7770000:0x4440000;}
    lp::table().add(0x4440000,uint64_t(&standin));lp::table().add(entity,uint64_t(&standin));
    const uint64_t P=uint64_t(&players[0]),S=uint64_t(&standin);
    CHECK(lookup(uint64_t(pm),0)==P);   // outside any update
    // The porter's actor id learned from a resolve (its +0x68 is the porter's weak pointer); its stand-in on.
    static uint64_t standinActor[0x20]{};auto& acts=lp::actors();acts.porterWeak=0x7020;
    CHECK(resolve(uint64_t(actorTable),2)==actorTable[2]&&acts.porterId==lp::NoId);
    CHECK(resolve(uint64_t(actorTable),3)==actorTable[3]&&acts.porterId==3&&acts.porterActor==actorTable[3]);
    acts.standin=uint64_t(standinActor);acts.replace=true;acts.fakeId=true;acts.blind=true;
    {uint64_t e=0;CHECK(filter(1,uint64_t(stim0),3,4,&e)==1&&e==0x1234);}   // outside a context: seen
    CHECK(askId()==0);   // outside a context: the real id
    CHECK(resolve(uint64_t(actorTable),3)==actorTable[3]);   // outside a context: the real actor
    for(size_t i=0;i<lp::Slots.size();++i){if(i==1)continue;
        auto f=reinterpret_cast<UpdateFn>(fakeSlots[i]);const double r=f(self[i],0.25,33,44,55,66);
        const bool reg=i!=Unregistered;
        CHECK(r==0.25*2+66);CHECK(seen[i].dt==0.25&&seen[i].a3==33&&seen[i].a4==44&&seen[i].a5==55&&seen[i].a6==66);
        CHECK(seen[i].in0==(reg?S:P));CHECK(seen[i].in1==uint64_t(&players[1]));
        CHECK(seen[i].actor3==(reg?uint64_t(standinActor):actorTable[3]));CHECK(seen[i].actor2==actorTable[2]);
        CHECK(seen[i].id==(reg?lp::FakeId:0u));CHECK(seen[i].filt0==(reg?0u:1u));CHECK(seen[i].filt2==1);
        CHECK(seen[i].inTyped==(reg?S:P));CHECK(seen[i].inOtherTyped==P);   // otherSel: index 1 of the fake's cache: the cache slot +0x48 (fake reads index 0 only)
        CHECK(lookup(uint64_t(pm),0)==P);}
    CHECK(seen[0].nested==P);        // an unregistered update inside a registered one: the real player
    CHECK(seen[0].afterNested==S);   // and the stand-in again after it returned
    CHECK(seen[0].thread==P);        // another thread never sees this one's context
    CHECK(lp::gameThreadContext()==0);
    auto& st=lp::stats();CHECK(st.matched[0].load()==1&&st.matched[1].load()==0&&st.wrapped[1].load()==1&&st.matched[Unregistered].load()==0);
    for(size_t i=2;i<lp::Slots.size();++i)if(i!=Unregistered)CHECK(st.matched[i].load()==1);
    CHECK(st.lookups.load()>=6&&st.typed.load()>=5);
    // Unregistered and no context: passed through untouched (not wrapped).
    const auto w3=st.wrapped[Unregistered].load();reinterpret_cast<UpdateFn>(fakeSlots[Unregistered])(0x7770000,1,0,0,0,0);CHECK(st.wrapped[Unregistered].load()==w3);
    // A forced function (the "mgr" prologue, then a body that asks the lookup): the stand-in inside it for every
    // caller while forced; the real player again after unforce and outside it.
    {uint8_t* fm=exec(0x100);std::memset(fm,0xcc,0x100);const auto& f=lp::ForcedFns[0];std::memcpy(fm,f.bytes.data(),f.len);size_t n=f.len;
     auto put=[&](std::initializer_list<uint8_t> b){for(auto x:b)fm[n++]=x;};auto q=[&](uint64_t v){for(int k=0;k<8;++k)fm[n++]=uint8_t(v>>(8*k));};
     put({0x48,0xb9});q(uint64_t(pm));put({0x31,0xd2});put({0x48,0xb8});q(uint64_t(lookup));put({0xff,0xd0});   // mov rcx,pm; xor edx,edx; mov rax,lookup; call rax
     put({0x48,0x83,0xc4,0x30,0x5f,0x48,0x8b,0x5c,0x24,0x08,0xc3});                                             // add rsp,0x30; pop rdi; mov rbx,[rsp+8]; ret
     using MgrFn=uint64_t(*)(uint64_t);auto mgr=reinterpret_cast<MgrFn>(fm);
     CHECK(mgr(1)==P);lp::forcedStandin()=S;lp::force(0,uint64_t(fm),0);CHECK(lp::forced(0));
     CHECK(mgr(1)==S);CHECK(lookup(uint64_t(pm),0)==P);
     std::thread([&]{CHECK(mgr(2)==S);}).join();   // every caller, any thread
     lp::unforce(0);CHECK(!lp::forced(0)&&mgr(1)==P&&std::memcmp(fm,f.bytes.data(),f.len)==0);
     lp::force(0,uint64_t(fm),0);lp::forcedStandin()=0;CHECK(mgr(1)==P);lp::unforce(0);}
    // Switched off: the porter's id resolves to the real actor even in a context.
    acts.replace=false;acts.fakeId=false;acts.blind=false;reinterpret_cast<UpdateFn>(fakeSlots[0])(self[0],0.25,33,44,55,66);CHECK(seen[0].actor3==actorTable[3]&&seen[0].id==0&&seen[0].filt0==1);
    lp::uninstall();CHECK(!lp::installed());CHECK(lp::verify(t,want).empty());CHECK(resolve(uint64_t(actorTable),3)==actorTable[3]);
    CHECK(idSlot==uint64_t(&realIdGetter));acts.standin=0;
    CHECK(lookup(uint64_t(pm),0)==P&&lp::table().size()==0);
    std::printf("lpredirect windows: %s\n",lp::describeStats().c_str());
}
#endif

int main(int argc,char** argv){
    portable();(void)argc;(void)argv;
#ifdef _WIN32
    windows(argc>1&&std::string(argv[1])=="--expansion");
#endif
    if(failures){std::fprintf(stderr,"lpredirect: %u failure(s)\n",failures);return 1;}
    std::puts("lpredirect test passed");return 0;
}
