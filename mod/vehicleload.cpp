#include "../common/utf8.h"
#include "vehicleload.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "codepins.h"
#include "image.h"
#include "fast_timers.h"
#include "nametag.h"
#include "gamelayout.h"
#include "../core/core.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <sstream>
#include <stdexcept>
namespace mod::vehicleload {
namespace {
constexpr uint32_t NoIndex=0xffffffffu;
std::u16string who(const std::string& name){
    auto n=nametag::fromUtf8(name);while(!n.empty()&&n.back()==u' ')n.pop_back();
    return n.empty()?u"A player":n;}
std::u16string whose(const std::string& name){return who(name)+u"'s";}
const cargo::Record* recordAt(const std::vector<cargo::Record>& records,uint32_t index){
    for(auto& r:records)if(r.index==index)return &r;
    return nullptr;}
bool onPorter(const cargo::Record* r,uint32_t hash){return r&&r->hash==hash&&cargo::location(*r)==cargo::OnPorter;}
bool loadable(const cargo::Record& r){return cargo::kind(r)==cargo::SharedKind&&!r.mission;}
bool sane(const std::array<double,3>& p){for(double v:p)if(!std::isfinite(v)||std::fabs(v)>1e6)return false;return p!=std::array<double,3>{};}
double distance(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
}
const char* destName(Dest d){return d==Dest::Cart?"cart":"vehicle";}
std::optional<Dest> destOf(const std::string& t){if(t=="vehicle")return Dest::Vehicle;if(t=="cart")return Dest::Cart;return std::nullopt;}
Outline outline(uint8_t kind){
    // Half sizes with some room: the shown copy's origin is not known to be its middle (the truck is about 7 m by 2.6 m).
    switch(kind){case ds::Truck:return {1.6,3.8};case ds::Car:return {1.2,2.6};case ds::Motorbike:return {0.6,1.3};case CartKind:return {0.7,1.1};}
    return {0.5,0.5};
}
double gap(const std::array<double,3>& here,const Target& t){
    const double d[3]={here[0]-t.at[0],here[1]-t.at[1],here[2]-t.at[2]};
    if(std::fabs(d[2])>HeightMetres)return std::numeric_limits<double>::infinity();
    // Into the vehicle's frame on the ground: its right and forward rows, flattened.
    auto along=[&](int row){double x=t.rotation[size_t(row*3)],y=t.rotation[size_t(row*3+1)];const double n=std::hypot(x,y);
        if(!(n>1e-3)){x=row?0:1;y=row?1:0;}else{x/=n;y/=n;}
        return d[0]*x+d[1]*y;};
    const Outline o=outline(t.kind);
    const double r=std::max(0.0,std::fabs(along(0))-o.halfRight),f=std::max(0.0,std::fabs(along(1))-o.halfForward);
    return std::hypot(r,f);
}
std::optional<Target> aim(const std::array<double,3>& here,const std::vector<Target>& all){
    std::optional<Target> best;double bestD=0;
    for(auto& t:all){
        if(!t.owner||!t.kind)continue;
        const double d=gap(here,t);
        if(!std::isfinite(d))continue;
#ifndef MUTANT_LOAD_REACH
        if(d>ReachMetres)continue;
#endif
        if(!best||d<bestD){best=t;bestD=d;}}
    return best;
}
std::u16string what(uint8_t kind){
    switch(kind){case ds::Truck:return u"truck";case ds::Motorbike:return u"bike";case CartKind:return u"floating carrier";}
    return u"vehicle";}
std::u16string whatOf(Dest d){return d==Dest::Cart?u"floating carrier":u"vehicle";}
std::optional<Carrier> own(Dest dest,const std::array<double,3>& place,const std::vector<Carrier>& all,const std::set<uint32_t>& shownIds,const std::set<uint64_t>& shownEntities){
    std::optional<Carrier> best;double bestD=0;
    for(auto& c:all){
        const bool kind=dest==Dest::Cart?c.type==CartCarrier:(c.type==TruckCarrier||c.type==BikeCarrier);
        if(!kind||!c.placed||c.slot==NoSlot||shownIds.count(c.id)||(c.entity&&shownEntities.count(c.entity)))continue;
        const double d=distance(c.at,place);
        if(!(d<=OwnReachMetres))continue;
        if(!best||d<bestD){best=c;bestD=d;}}
    return best;
}
std::vector<Carrier> readCarriers(const discovery::Sampler& s,mod::ImageBase base){
    std::vector<Carrier> out;uint64_t manager=0,array=0;int32_t count=0;
    if(!s.read(base+game::DSBaggage2Manager::Slot,&manager,8)||!manager||!s.read(manager+game::DSBaggage2Manager::CarrierCount,&count,4)||!s.read(manager+game::DSBaggage2Manager::Carriers,&array,8))return out;
    if(count<=0||unsigned(count)>MaxCarriers||!array)return out;
    std::vector<uint64_t> list(static_cast<size_t>(count));
    if(!s.read(array,list.data(),list.size()*8))return out;
    for(auto a:list){
        Carrier c;c.address=a;uint64_t link=0,slots=0;int32_t n=0;
        if(!a||!s.read(a+CarrierType,&c.type,4)||!s.read(a+CarrierId,&c.id,4))continue;
        if(c.type!=CartCarrier&&c.type!=TruckCarrier&&c.type!=BikeCarrier)continue;
        if(s.read(a+CarrierSlotCount,&n,4)&&n>0&&unsigned(n)<=MaxSlots&&s.read(a+CarrierSlots,&slots,8)&&slots){
            std::vector<uint64_t> ps(static_cast<size_t>(n));
            if(s.read(slots,ps.data(),ps.size()*8))for(auto p:ps){uint8_t t=0;if(p&&s.read(p+SlotType,&t,1))c.slots.push_back(t);}}
#ifndef MUTANT_LOAD_SLOT_ZERO
        for(auto t:c.slots)if(t!=PassengerSeat&&t!=NoSlot){c.slot=t;break;}
#else
        for(auto t:c.slots)if(t!=PassengerSeat&&t){c.slot=t;break;}   // the mutant: a truck's bed (type 0) taken for none
#endif
        if(s.read(a+CarrierEntity,&link,8)&&link>game::WeakPtrRTTITarget::Bias){
            c.entity=link-game::WeakPtrRTTITarget::Bias;
            if(s.read(c.entity+game::Entity::Position,c.at.data(),24)&&sane(c.at))c.placed=true;}
        out.push_back(c);}
    return out;
}
std::vector<uint64_t> entityCarriers(const discovery::Sampler& s,uint64_t entity){
    std::vector<uint64_t> out;uint32_t n=0;uint64_t array=0;
    if(!entity||!s.read(entity+game::Entity::ComponentCount,&n,4)||!s.read(entity+game::Entity::Components,&array,8)||!array)return out;
    for(uint32_t i=0;i<n&&i<MaxComponents;++i){uint64_t c=0,v=0,carrier=0;
        if(s.read(array+8ull*i,&c,8)&&c&&s.read(c,&v,8)&&v==s.base+game::DSBaggage2CarrierComponent::Vtable&&s.read(c+game::DSBaggage2CarrierComponent::Carrier,&carrier,8)&&carrier)out.push_back(carrier);}
    return out;
}
std::optional<Carrier> ridden(Dest dest,const std::vector<uint64_t>& addresses,const std::vector<Carrier>& all){
    if(dest!=Dest::Vehicle)return std::nullopt;
    for(auto& c:all){
#ifndef MUTANT_LOAD_RIDDEN_ANY
        if(std::find(addresses.begin(),addresses.end(),c.address)==addresses.end())continue;
#else
        if(addresses.empty())continue;   // the mutant: any truck or bike of his while he rides one
#endif
        if((c.type==TruckCarrier||c.type==BikeCarrier)&&c.slot!=NoSlot)return c;}
    return std::nullopt;
}
std::string describe(const std::vector<Carrier>& all,const std::vector<uint64_t>& rode){
    std::ostringstream o;unsigned trucks=0,bikes=0,carts=0,placed=0;
    for(auto& c:all){(c.type==TruckCarrier?trucks:c.type==BikeCarrier?bikes:carts)++;if(c.placed&&c.type!=CartCarrier)++placed;}
    o<<all.size()<<" carriers listed ("<<trucks<<" trucks, "<<bikes<<" bikes, "<<carts<<" carts; "<<placed<<" trucks and bikes placed); the vehicle ridden has "<<rode.size()<<" carriers";
    for(auto a:rode){o<<" 0x"<<std::hex<<a<<std::dec;bool listed=false;
        for(auto& c:all)if(c.address==a){listed=true;o<<" (id "<<c.id<<" type "<<c.type<<" slots";for(auto t:c.slots)o<<" "<<int(t);o<<")";}
        if(!listed)o<<" (not listed)";}
    return o.str();
}
uint64_t slotOf(const discovery::Sampler& s,const Carrier& c,uint8_t type){
    int32_t n=0;uint64_t slots=0;
    if(!s.read(c.address+CarrierSlotCount,&n,4)||n<=0||unsigned(n)>MaxSlots||!s.read(c.address+CarrierSlots,&slots,8)||!slots)return 0;
    std::vector<uint64_t> ps(static_cast<size_t>(n));if(!s.read(slots,ps.data(),ps.size()*8))return 0;
    for(auto p:ps){uint8_t t=0;if(p&&s.read(p+SlotType,&t,1)&&t==type)return p;}
    return 0;
}
std::optional<Back> back(const discovery::Sampler& s,uint64_t porter){
    uint64_t component=0,kind=0;Carrier c;
    if(!porter||!s.read(porter+game::DSPlayerEntity::CarrierComponent,&component,8)||!component||!s.read(component,&kind,8)||kind!=s.base+game::DSBaggage2CarrierComponent::Vtable
       ||!s.read(component+game::DSBaggage2CarrierComponent::Carrier,&c.address,8)||!c.address||!s.read(c.address+CarrierId,&c.id,4))return std::nullopt;
    const uint64_t slot=slotOf(s,c,BackSlot);if(!slot)return std::nullopt;
    return Back{slot,c.id};}
std::optional<uint32_t> holder(const discovery::Sampler& s,uint64_t manager,uint32_t index){
    const uint64_t r=recordAddress(manager,index);uint8_t type=0;uint64_t slot=0,carrier=0;uint32_t id=0;
    if(!s.read(r+game::DSBaggage2::CarrierType,&type,1)||!type||!s.read(r+game::DSBaggage2::CarrierSlot,&slot,8)||!slot||!s.read(slot+game::DSBaggage2CarrierSlot::Carrier,&carrier,8)||!carrier||!s.read(carrier+CarrierId,&id,4))
        return std::nullopt;
    return id;
}
Request request(uint32_t index,uint32_t carrier,uint8_t slot){
    Request r{};auto put=[&](size_t at,const void* v,size_t n){std::memcpy(r.data()+at,v,n);};
    r[0]=1;const uint32_t noHash=0xffffffffu;put(4,&noHash,4);put(8,&index,4);put(0xc,&carrier,4);r[0x10]=slot;
    const float identity[9]={1,0,0,0,1,0,0,0,1};put(0x40,identity,sizeof identity);
    return r;
}
codepins::Table loadPins(){return {
    {"the cargo queue's append",QueueAppend,{0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x83,0xec,0x20,0x4c,0x8b,0x41,0x08,0x48,0x8b},
     // the Xbox build: the same (queue, request*) append, another prologue (the count at [rcx], the array at [rcx+8])
     {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x41,0x54,0x48,0x83,0xec,0x20,0x8b,0x29,0x4c}}}},
    {"the cargo slot's fit test",SlotFits,{0xb8,0xd8,0xe9,0x01,0x00,0xe8,0x56,0x10,0xe3,0x00,0x48,0x2b,0xe0,0x48,0x8b,0x05}}};}
codepins::Table lockThunkPins(){return {
    // The Xbox app's build has no thunks: it calls the kernel through its import slots (lockCalls), so these rows are absent there.
#ifndef MUTANT_VLOAD_THUNK_ROWS
    {"the cargo lock's enter",0x1a03f20,{0x48,0xff,0x25,0x01,0x66,0x13,0x02},{{"xbox",{}}}},
    {"the cargo lock's leave",0x1943a30,{0x48,0xff,0x25,0x01,0x6b,0x1f,0x02},{{"xbox",{}}}}};}
#else
    {"the cargo lock's enter",0x1a03f20,{0x48,0xff,0x25,0x01,0x66,0x13,0x02}},
    {"the cargo lock's leave",0x1943a30,{0x48,0xff,0x25,0x01,0x6b,0x1f,0x02}}};}
#endif
LockCalls lockCalls(const std::string& build){
#ifndef MUTANT_VLOAD_LOCK_THUNKS
    if(build=="xbox")return {0x3b3a528,0x3b3a538,false};
#else
    (void)build;
#endif
    return {0x1a03f20,0x1943a30,true};
}
#ifdef _WIN32
CargoLockFns cargoLock(const discovery::Sampler& s){
    CargoLockFns f;const LockCalls c=lockCalls(codepins::buildName(s));
    using Lock=void(*)(uint64_t);
    if(c.thunks){
        if(auto why=codepins::check(s,lockThunkPins());!why.empty()){f.why=why;return f;}
        f.enter=reinterpret_cast<Lock>(s.base+c.enter);f.leave=reinterpret_cast<Lock>(s.base+c.leave);return f;}
    // The game's own import slots must hold the kernel's SRW lock calls (the loader resolved them as it resolves ours).
    HMODULE k=GetModuleHandleW(L"kernel32.dll");
    const uint64_t want[2]={reinterpret_cast<uint64_t>(k?GetProcAddress(k,"AcquireSRWLockExclusive"):nullptr),
                            reinterpret_cast<uint64_t>(k?GetProcAddress(k,"ReleaseSRWLockExclusive"):nullptr)};
    uint64_t got[2]={0,0};
    if(!want[0]||!want[1]||!s.read(s.base+c.enter,&got[0],8)||!s.read(s.base+c.leave,&got[1],8)||got[0]!=want[0]||got[1]!=want[1]){
        f.why="the cargo lock's import slots are not the kernel's SRW lock calls";return f;}
    f.enter=reinterpret_cast<Lock>(got[0]);f.leave=reinterpret_cast<Lock>(got[1]);return f;
}
Native nativeLoad(discovery::Sampler& s){
    for(const auto& p:loadPins())if(!codepins::differs(s,p).empty())throw std::runtime_error(std::string(p.name)+" differs from the pinned build");
    const CargoLockFns lock=cargoLock(s);
    if(!lock.enter)throw std::runtime_error("the cargo lock: "+lock.why);
    const mod::ImageBase base=s.base;Native n;
    n.fits=[base,lock](uint64_t record,uint64_t slot){
        using Fits=bool(*)(uint64_t,uint64_t);
        lock.enter(base+CargoLock);
        const bool ok=reinterpret_cast<Fits>(base+SlotFits)(record,slot);
        lock.leave(base+CargoLock);
        return ok;};
    n.queue=[base](const Request& r){
        uint64_t manager=*reinterpret_cast<const uint64_t*>(base+game::DSBaggage2Manager::Slot);if(!manager)return;
        Request copy=r;reinterpret_cast<void(*)(uint64_t,void*)>(base+QueueAppend)(manager+Queue,copy.data());};
    return n;
}
#endif
// --- The Desk.
Desk::Out* Desk::outById(const std::string& id){for(auto& o:out_)if(o.second.id==id)return &o.second;return nullptr;}
bool Desk::offerOpen() const {for(auto& o:out_)if(o.second.phase==Phase::Asking||o.second.phase==Phase::Open)return true;return false;}
bool Desk::busy() const {
    for(auto& o:out_)if(o.second.phase!=Phase::Done)return true;
    for(auto& i:in_)if(i.second.phase!=Phase::Stuck&&i.second.phase!=Phase::Done)return true;
    return false;}
Step Desk::press(const handover::Choice& choice,const std::optional<Target>& target,const std::array<double,3>& here,int64_t area,uint64_t now){
    // His own open load offer: taken back.
    for(auto& k:out_){Out& o=k.second;
        if(o.phase==Phase::Asking){line(u"Your load is on its way.");return take();}
        if(o.phase==Phase::Open){
            handover::Say s;s.op=handover::Op::Withdraw;s.id=o.id;s.dest=destName(o.dest);send(s);o.phase=Phase::Withdrawing;o.sentAt=now;note("LOAD withdraw "+o.id);
            return take();}}
    if(!target)return take();
    if(choice.refused){std::string t=choice.refused;line(unicode::units(t));note(std::string("LOAD nothing offered: ")+choice.refused);return take();}
    Out o;o.ref=refBase_+std::to_string(++serial_);o.hash=choice.hash;o.index=choice.index;o.to=target->owner;o.owner=target->name;o.kind=target->kind;o.dest=destFor(target->kind);o.sentAt=now;
    handover::Say s;s.op=handover::Op::Offer;s.ref=o.ref;s.to=o.to;s.me=me_;s.hash=o.hash;s.at=here;s.area=area;s.dest=destName(o.dest);send(s);
    out_[o.ref]=o;++counts_.offered;
    line(u"You load your cargo onto "+whose(target->name)+u" "+what(target->kind)+u". H again takes it back.");
    std::ostringstream n;n<<"LOAD offer "<<o.ref<<" item "<<o.hash<<" (record "<<o.index<<") onto "<<handover::hex(o.to)<<"'s "<<destName(o.dest)<<" kind "<<int(o.kind)<<" ("<<target->name<<")";note(n.str());
    return take();
}
void Desk::answered(const handover::Reply& r,uint64_t now){
    if(r.say.dest.empty())return;   // a hand-over's step: handover.h's
    const std::string code=std::to_string(r.status);
    using handover::Op;
    if(r.say.op!=Op::Accept&&r.say.op!=Op::Received){
        Out* o=nullptr;
        if(r.say.op==Op::Offer){auto f=out_.find(r.say.ref);if(f!=out_.end())o=&f->second;}
        else o=outById(r.say.id);
        if(!o)return;
        if(r.status==0){retry_.push_back({r.say,now+mod::activeTimers().vehicleLoadAskAgainMs});note(std::string("LOAD ")+opName(r.say.op)+" not reached: said again soon");return;}
        switch(r.say.op){
        case Op::Offer:
            if(r.status==200){o->id=r.id;if(o->phase==Phase::Asking)o->phase=Phase::Open;note("LOAD offer "+o->ref+" is "+o->id);}
            else{++counts_.refused;o->phase=Phase::Done;note("LOAD offer refused: status "+code);
                line(r.status==403?u"This server does not share cargo.":r.status==429?u"Too many hand-overs under way.":u"Your load was refused.");}
            break;
        case Op::Withdraw:
            if(r.status==200){o->phase=Phase::Done;++counts_.kept;line(u"You keep your cargo.");}
            else if(r.state=="accepted"||r.state=="released"){o->phase=Phase::Removing;line(whose(o->owner)+u" "+what(o->kind)+u" took it first.");}
            else o->phase=Phase::Done;
            break;
        case Op::Released:
            if(r.status==200){o->phase=Phase::Done;++counts_.handed;line(u"Your cargo went to "+whose(o->owner)+u" "+what(o->kind)+u".");note("LOAD handed "+o->id);}
            else{o->phase=Phase::Restore;note("LOAD release of "+o->id+" refused ("+code+", "+r.state+"): the item goes back to the porter");}
            break;
        default:   // cannot
            o->phase=Phase::Done;note("LOAD "+o->id+": the item was no longer on the porter, nothing loaded");
            line(u"The cargo is no longer on you: nothing was loaded.");}
        return;}
    auto f=in_.find(r.say.id);if(f==in_.end())return;In& i=f->second;
    if(r.status==0){retry_.push_back({r.say,now+mod::activeTimers().vehicleLoadAskAgainMs});note(std::string("LOAD ")+opName(r.say.op)+" not reached: said again soon");return;}
    if(r.say.op==Op::Accept){
        if(r.status==200){if(i.phase==Phase::Accepting){i.phase=Phase::Accepted;++counts_.accepted;}note("LOAD accepted "+i.id+" from "+i.from);
            line(who(i.from)+u" loads cargo onto your "+whatOf(i.dest)+u".");}
        else{i.phase=Phase::Done;note("LOAD accept of "+i.id+" refused: status "+code+" "+r.state);}
        return;}
    if(r.status==200)note("LOAD received "+i.id);else note("LOAD received of "+i.id+" answered "+code);
}
void Desk::read(const handover::Answer& a,uint64_t now){
    if(!a.read)return;
    for(auto& e:a.mine){
        auto dest=destOf(e.dest);if(!dest)continue;   // a hand-over: handover.h's
        Out* o=outById(e.id);
        if(!o)for(auto& k:out_)if(!e.ref.empty()&&k.second.ref==e.ref){o=&k.second;if(o->id.empty())o->id=e.id;break;}
        if(!o){
            // Not this run's (the game or the mod started again): an open one is taken back, an accepted one finished.
            if(e.state!="open"&&e.state!="accepted")continue;
            Out n;n.ref=e.ref;n.id=e.id;n.hash=e.hash;n.index=NoIndex;n.owner=e.taker;n.dest=*dest;n.adopted=true;n.sentAt=now;
            if(e.state=="open"){handover::Say s;s.op=handover::Op::Withdraw;s.id=e.id;s.dest=e.dest;send(s);n.phase=Phase::Withdrawing;}
            else n.phase=Phase::Removing;
            note("LOAD found "+e.state+" "+e.id+" from before");
            out_[n.ref.empty()?e.id:n.ref]=n;continue;}
        if(!e.taker.empty())o->owner=e.taker;
        if(e.state=="open"&&o->phase==Phase::Asking)o->phase=Phase::Open;
        if(e.state=="accepted"&&(o->phase==Phase::Open||o->phase==Phase::Asking||o->phase==Phase::Withdrawing))o->phase=Phase::Removing;
        else if((e.state=="expired"||e.state=="withdrawn")&&(o->phase==Phase::Open||o->phase==Phase::Asking||o->phase==Phase::Withdrawing)){
            o->phase=Phase::Done;if(e.state=="expired"){++counts_.kept;line(u"Your load was not taken: you keep your cargo.");}}
        else if(e.state=="void"&&o->phase!=Phase::Done&&o->phase!=Phase::Restore&&o->phase!=Phase::Cannot){
            if(!o->removed){o->phase=Phase::Done;line(u"The load did not go through: you keep your cargo.");}
            else o->phase=Phase::Restore;}}
    for(auto& e:a.forme){
        auto dest=destOf(e.dest);if(!dest||ended_.count(e.id))continue;
        auto f=in_.find(e.id);
        if(f==in_.end()){
            // A load onto this porter's vehicle: open ones to take (named to him), or one taken before the mod started again.
            if(e.state=="open"){
#ifndef MUTANT_LOAD_ACCEPT_ANY
                if(e.to!=me_||!a.on)continue;
#endif
            }else if(e.state!="accepted"&&e.state!="released")continue;
            In i;i.id=e.id;i.from=e.from;i.dest=*dest;i.hash=e.hash;i.at=e.at;i.area=e.area;i.carrier=e.onto;
            i.phase=e.state=="open"?Phase::Seen:Phase::Accepted;
            if(e.state!="open")note("LOAD found "+e.state+" "+e.id+" from "+e.from+" from before");
            f=in_.emplace(e.id,i).first;}
        In& i=f->second;
        if(e.state=="released"&&(i.phase==Phase::Accepting||i.phase==Phase::Accepted)){i.phase=Phase::Making;i.sentAt=0;}
        else if((e.state=="void"||e.state=="expired"||e.state=="withdrawn")&&(i.phase==Phase::Seen||i.phase==Phase::Accepting||i.phase==Phase::Accepted)){
            i.phase=Phase::Done;note("LOAD "+i.id+" ended: "+e.state);}}
}
Step Desk::step(const std::vector<cargo::Record>& records,const std::array<double,3>& here,int64_t area,const Find& find,const LoadedOn& loadedOn,uint64_t now){
    for(auto it=retry_.begin();it!=retry_.end();){if(now>=it->second){send(it->first);it=retry_.erase(it);}else ++it;}
    auto onHim=[&](uint32_t hash)->const cargo::Record*{
        for(auto it=records.rbegin();it!=records.rend();++it)if(it->hash==hash&&cargo::location(*it)==cargo::OnPorter&&loadable(*it))return &*it;
        return nullptr;};
    using handover::Op;using handover::Say;
    for(auto it=out_.begin();it!=out_.end();){
        Out& o=it->second;const std::string dest=destName(o.dest);
        switch(o.phase){
        case Phase::Open:
            if(!onPorter(recordAt(records,o.index),o.hash)){Say s;s.op=Op::Cannot;s.id=o.id;s.dest=dest;send(s);o.phase=Phase::Cannot;o.sentAt=now;
                note("LOAD "+o.id+": the offered item left the porter, offer ended");}
            break;
        case Phase::Removing:{
            const cargo::Record* r=o.index!=NoIndex?recordAt(records,o.index):nullptr;
            if(!onPorter(r,o.hash)||!loadable(*r))r=onHim(o.hash);
            if(r){Act a;a.kind=Act::Remove;a.hash=o.hash;a.index=r->index;a.id=o.id;pending_.act.push_back(a);o.index=r->index;o.removed=true;o.phase=Phase::Removed;o.sentAt=now;
                note("LOAD "+o.id+": removing record "+std::to_string(r->index));}
            else if(o.adopted){Say s;s.op=Op::Released;s.id=o.id;s.dest=dest;send(s);o.phase=Phase::Releasing;o.sentAt=now;note("LOAD "+o.id+": not on the porter after a restart, counted as handed");}
            else{Say s;s.op=Op::Cannot;s.id=o.id;s.dest=dest;send(s);o.phase=Phase::Cannot;o.sentAt=now;note("LOAD "+o.id+": the item is no longer on the porter");}
            break;}
        case Phase::Removed:
#ifndef MUTANT_LOAD_RELEASE_EARLY
            if(!onPorter(recordAt(records,o.index),o.hash))
#endif
            {Say s;s.op=Op::Released;s.id=o.id;s.dest=dest;send(s);o.phase=Phase::Releasing;o.sentAt=now;note("LOAD "+o.id+": removed, released");}
#ifndef MUTANT_LOAD_RELEASE_EARLY
            else if(now-o.sentAt>mod::activeTimers().vehicleLoadRemoveWaitMs){Say s;s.op=Op::Cannot;s.id=o.id;s.dest=dest;send(s);o.removed=false;o.phase=Phase::Cannot;o.sentAt=now;
                note("LOAD "+o.id+": the game did not remove the item, nothing loaded");}
#endif
            break;
        case Phase::Restore:
            if(onPorter(recordAt(records,o.index),o.hash)){if(now-o.sentAt>mod::activeTimers().vehicleLoadRemoveWaitMs){o.phase=Phase::Done;note("LOAD "+o.id+": void, and the item never left the porter");}break;}
            {Act a;a.kind=Act::Drop;a.hash=o.hash;a.at=here;a.id=o.id;pending_.act.push_back(a);}
            ++counts_.restored;o.phase=Phase::Done;line(u"The load did not go through in time: the cargo is back at your feet.");
            note("LOAD "+o.id+": void after removal, item set down at their feet");break;
        default:break;}
        if(o.phase==Phase::Done)it=out_.erase(it);else ++it;}
    for(auto it=in_.begin();it!=in_.end();){
        In& i=it->second;
        switch(i.phase){
        case Phase::Seen:
            if(i.sentAt&&now-i.sentAt<mod::activeTimers().vehicleLoadFindAgainMs)break;
            {   // His game takes it: onto his own vehicle of that kind near the offer, else made beside where the giver stood.
                auto mine=find?find(i.dest,i.at):std::nullopt;
                Say s;s.op=Op::Accept;s.id=i.id;s.me=me_;s.dest=destName(i.dest);s.area=area;s.at=mine?mine->at:here;s.onto=mine?mine->carrier:0;send(s);
                i.carrier=s.onto;i.slot=mine?mine->slot:NoSlot;i.phase=Phase::Accepting;i.sentAt=now;
                std::ostringstream n;n<<"LOAD accept "<<i.id<<" from "<<i.from<<" onto "<<destName(i.dest)<<" carrier "<<i.carrier<<" slot "<<int(i.slot)<<(mine?"":" (none found: beside)");note(n.str());}
            break;
        case Phase::Making:
            if(!i.sentAt){
                i.before.clear();for(auto& r:records)if(r.hash==i.hash)i.before.insert(r.index);
                Act a;a.kind=Act::Make;a.hash=i.hash;a.at=i.at;a.id=i.id;pending_.act.push_back(a);i.sentAt=now;
                note("LOAD "+i.id+": making item "+std::to_string(i.hash)+" beside the "+destName(i.dest));
#ifdef MUTANT_LOAD_RECEIVED_EARLY
                {Say s;s.op=Op::Received;s.id=i.id;s.dest=destName(i.dest);send(s);}
#endif
                break;}
            {const cargo::Record* made=nullptr;for(auto& r:records)if(r.hash==i.hash&&!i.before.count(r.index)){made=&r;break;}
             if(made){
                Say s;s.op=Op::Received;s.id=i.id;s.dest=destName(i.dest);send(s);++counts_.received;i.index=made->index;
                if(i.carrier&&i.slot==NoSlot&&find)if(auto mine=find(i.dest,i.at))if(mine->carrier==i.carrier)i.slot=mine->slot;   // taken before a restart
                note("LOAD "+i.id+": made as record "+std::to_string(i.index)+", received");
                if(i.carrier&&i.slot!=NoSlot){Act a;a.kind=Act::Load;a.hash=i.hash;a.index=i.index;a.carrier=i.carrier;a.slot=i.slot;a.id=i.id;pending_.act.push_back(a);i.phase=Phase::Loading;i.sentAt=now;
                    std::ostringstream n;n<<"LOAD "<<i.id<<": loading record "<<i.index<<" onto carrier "<<i.carrier<<" slot "<<int(i.slot);note(n.str());}
                else{++counts_.beside;i.phase=Phase::Done;line(whose(i.from)+u" cargo is beside your "+whatOf(i.dest)+u".");note("LOAD "+i.id+": no carrier of theirs found, left beside it");}}
             else if(now-i.sentAt>mod::activeTimers().vehicleLoadMakeWaitMs){i.phase=Phase::Stuck;line(u"Could not take "+whose(i.from)+u" load now: it waits for you on the server.");note("LOAD "+i.id+": nothing made, left on the server");}}
            break;
        case Phase::Loading:{
#ifndef MUTANT_LOAD_BLIND
            const auto on=loadedOn?loadedOn(i.index):std::nullopt;
            const bool loaded=on&&*on==i.carrier;
#else
            const bool loaded=true;
#endif
            if(loaded){++counts_.loaded;i.phase=Phase::Done;line(whose(i.from)+u" cargo is on your "+whatOf(i.dest)+u".");note("LOAD "+i.id+": record "+std::to_string(i.index)+" is on carrier "+std::to_string(i.carrier));}
            else if(now-i.sentAt>mod::activeTimers().vehicleLoadLoadWaitMs){++counts_.beside;i.phase=Phase::Done;line(whose(i.from)+u" cargo did not fit: it is beside your "+whatOf(i.dest)+u".");
                note("LOAD "+i.id+": record "+std::to_string(i.index)+" not on carrier "+std::to_string(i.carrier)+", left beside it");}
            break;}
        default:break;}
        if(i.phase==Phase::Done){if(ended_.size()>=256)ended_.clear();ended_.insert(it->first);it=in_.erase(it);}else ++it;}
    return take();
}
std::string Desk::describe() const {
    static const char* names[]={"asking","open","withdrawing","removing","removed","releasing","cannot","restore","done","seen","accepting","accepted","making","loading","stuck"};
    std::ostringstream o;
    for(auto& k:out_)o<<"out "<<(k.second.id.empty()?k.first:k.second.id)<<" "<<names[size_t(k.second.phase)]<<";";
    for(auto& k:in_)o<<"in "<<k.first<<" "<<names[size_t(k.second.phase)]<<";";
    return o.str();
}
}
