#include "codepins.h"
#include "carts.h"
#include "image.h"
#include "carry_place.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::carts {
std::vector<Cart> read(const discovery::Sampler& s,mod::ImageBase base){
    std::vector<Cart> out;uint64_t manager=0,list=0;int32_t count=0;
    if(!s.read(base+game::DSBaggage2Manager::Slot,&manager,8)||!manager||!s.read(manager+game::DSBaggage2Manager::CarrierCount,&count,4)||!s.read(manager+game::DSBaggage2Manager::Carriers,&list,8)||!list
       ||count<=0||count>int32_t(MaxCarriers))return out;
    std::vector<uint64_t> carriers(static_cast<size_t>(count));
    if(!s.read(list,carriers.data(),carriers.size()*8))return out;
    for(auto c:carriers){
        uint32_t type=0,id=0,flags=0;uint64_t inner=0,vt=0;
        if(!c||!s.read(c,&type,4)||type!=CarrierCart||!s.read(c+CarrierId,&id,4)||!cartId(id)||!s.read(c+CarrierFlags,&flags,4)
           ||!s.read(c+CarrierEntity,&inner,8)||inner<game::WeakPtrRTTITarget::Bias)continue;
        Cart cart;cart.id=id;cart.carrier=c;cart.entity=inner-game::WeakPtrRTTITarget::Bias;cart.attached=(flags&Attached)!=0;
#ifndef MUTANT_CARTS_VTABLE
        if(!s.read(cart.entity,&vt,8)||vt!=base+game::DSHoveringCartEntity::Vtable)continue;
#endif
        if(!s.read(cart.entity+game::Entity::Position,cart.position.data(),24)||!s.read(cart.entity+game::Entity::Rotation,cart.rotation.data(),36))continue;
        bool sane=true;for(auto v:cart.position)sane=sane&&std::isfinite(v)&&std::fabs(v)<1e6;
        for(auto v:cart.rotation)sane=sane&&std::isfinite(v)&&std::fabs(v)<=1.01f;
        if(sane)out.push_back(cart);
    }
    return out;
}
std::vector<ds::CartPose> towed(const std::vector<Cart>& all,const std::array<double,3>& porter,const std::set<uint32_t>& shown){
    struct Candidate { double d; ds::CartPose pose; };
    std::vector<Candidate> found;
    for(auto& c:all){
#ifndef MUTANT_CARTS_ANY
        if(!c.attached)continue;
#endif
#ifndef MUTANT_CARTS_ECHO
        if(shown.count(c.id))continue;
#endif
        ds::CartPose p;bool fits=true;double d2=0;
        for(int k=0;k<3;++k){double mm=std::round((c.position[size_t(k)]-porter[size_t(k)])*1000);d2+=mm*mm;
            if(std::fabs(mm)>ds::AnimationCartMaxMm)fits=false;else p.offset[size_t(k)]=int32_t(mm);}
        if(!fits)continue;
        p.rotation=carryplace::packRotation(c.rotation);p.flags=1;
        found.push_back({d2,p});
    }
    std::sort(found.begin(),found.end(),[](const Candidate& a,const Candidate& b){return a.d<b.d;});
    std::vector<ds::CartPose> out;
    for(auto& n:found)if(out.size()<ds::AnimationCarts)out.push_back(n.pose);
    return out;
}
Place place(const ds::CartPose& p,const std::array<double,3>& body){
    Place out;for(int k=0;k<3;++k)out.position[size_t(k)]=body[size_t(k)]+double(p.offset[size_t(k)])/1000.0;
    out.rotation=carryplace::unpackRotation(p.rotation&((uint64_t(1)<<48)-1));return out;
}
std::vector<Entry> table(const discovery::Sampler& s,uint64_t manager){
    std::vector<Entry> out;int32_t count=0;uint64_t list=0;
    if(!manager||!s.read(manager+CarrierTableCount,&count,4)||!s.read(manager+CarrierTable,&list,8)||!list||count<=0||count>int32_t(MaxCarriers))return out;
    std::vector<uint8_t> raw(size_t(count)*CarrierEntry);
    if(!s.read(list,raw.data(),raw.size()))return out;
    const uint64_t first=manager+game::DSBaggage2Manager::Records,end=first+game::DSBaggage2Manager::RecordStride*game::DSBaggage2Manager::RecordCount;
    for(int32_t i=0;i<count;++i){
        Entry e;uint64_t record=0;std::memcpy(&e.id,&raw[size_t(i)*CarrierEntry],4);std::memcpy(&record,&raw[size_t(i)*CarrierEntry+CarrierEntryRecord],8);
        if(!cartId(e.id))continue;
#ifndef MUTANT_CARTS_ANY_RECORD
        if(record>=first&&record<end&&(record-first)%game::DSBaggage2Manager::RecordStride==0)
#endif
        {e.index=int32_t((record-first)/game::DSBaggage2Manager::RecordStride);s.read(record+game::DSBaggage2::Hash,&e.hash,4);s.read(record+game::DSBaggage2::Position,e.position.data(),24);}
        out.push_back(e);
    }
    return out;
}
uint32_t claim(const std::vector<Entry>& entries,const std::set<uint32_t>& before,const std::set<uint32_t>& claimed,const std::array<double,3>& at){
    uint32_t best=0;double bestD=ClaimMetres;
    for(auto& e:entries){
        if(e.index<0||e.hash!=FloatingCarrier||before.count(e.id)||claimed.count(e.id))continue;
        double d=std::hypot(e.position[0]-at[0],e.position[1]-at[1],e.position[2]-at[2]);
#ifndef MUTANT_CARTS_CLAIM_ANYWHERE
        if(!(d<=bestD))continue;
#endif
        best=e.id;bestD=d;
    }
    return best;
}
bool World::step(uint64_t p,uint64_t m,bool now){
    bool changed=false;
#ifndef MUTANT_CARTS_WORLD_KEEPS
    changed=!now||!loaded||!p||!m||p!=porter||m!=manager;   // a load (every tick), or another porter/actor manager
#endif
    porter=now?p:0;manager=now?m:0;loaded=now;return changed;
}
void Display::show(const std::vector<Place>& wanted,Api& api,uint64_t now){
    // The extra ones go first, from the back.
    while(carts_.size()>wanted.size()){api.remove(carts_.back().ticket);carts_.pop_back();}
    bool pending=false;
    for(size_t i=0;i<carts_.size();){
        auto& c=carts_[i];
        if(api.move(c.ticket,wanted[i])){
#ifndef MUTANT_CARTS_TICKET_IS_ID
            if(!c.cart)c.cart=api.cart?api.cart(c.ticket):c.ticket;
#else
            c.cart=c.ticket;
#endif
#ifndef MUTANT_CARTS_PLACE_KEPT_OLD
            c.seen=true;c.moved=true;c.at=wanted[i];++i;continue;
#else
            if(!c.moved)c.at=wanted[i];c.seen=true;c.moved=true;++i;continue;
#endif
        }
        if(!c.seen&&now-c.asked<MakeWaitMs){pending=true;++i;continue;}
        api.remove(c.ticket);carts_.erase(carts_.begin()+std::ptrdiff_t(i));   // gone, or never came: made again below
    }
#ifndef MUTANT_CARTS_MANY
    if(pending)return;
#endif
    if(carts_.size()<wanted.size())if(auto t=api.make(wanted[carts_.size()])){Shown c;c.ticket=t;c.asked=now;carts_.push_back(c);}
}
void Display::clear(Api& api){for(auto& c:carts_)api.remove(c.ticket);carts_.clear();}
void Display::forget(){
#ifndef MUTANT_CARTS_FORGET_KEEPS
    carts_.clear();
#endif
}
std::set<uint32_t> Display::ids() const {std::set<uint32_t> s;for(auto& c:carts_)if(c.cart)s.insert(c.cart);return s;}
namespace {
// Xbox build: the same function (entity rcx, message rdx, mode r8d: mode 0 posts the message to the entity's receiver; the
// message's layout, vtable slot 0 and its position/rotation writes are those of the pinned build), other prologue.
const codepins::Pin& sendPin(){
    static const codepins::Pin p{"cart teleport",SendRva,{0x4c,0x8b,0xdc,0x53,0x55,0x57,0x48,0x83},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x40}}}};
    return p;
}
}
bool sendOk(const discovery::Sampler& s){
#ifndef MUTANT_CARTS_SEND_PINNED
    return codepins::differs(s,sendPin()).empty();
#else
    return codepins::differs(s,"cart teleport",SendRva,std::vector<int16_t>{0x4c,0x8b,0xdc,0x53,0x55,0x57,0x48,0x83}).empty();
#endif
}
#ifdef _WIN32
Api nativeApi(discovery::Sampler& s,std::function<void(uint32_t,const Place&)> create,std::function<void(uint32_t)> erase){
    const uint64_t send=s.base+SendRva;   // the cart's message send
    if(!create||!erase)throw std::runtime_error("cargo create/delete unavailable");
    if(!sendOk(s))throw std::runtime_error("cart teleport function differs from the pinned image");
    const uint64_t teleport=s.base+game::MsgDSBaggage2SetWorldTransform::Vtable,managerSlot=s.base+game::DSBaggage2Manager::Slot;
    // Tickets: one per cart asked for. A ticket removed before its cart came stays as `dropped` and its record is
    // deleted when the cart comes (or forgotten after 15 s), so no cart is left behind in the world.
    struct Ticket { uint32_t cart=0; int32_t index=-1; std::array<double,3> at{}; std::set<uint32_t> before; uint64_t asked=0; };
    struct State { std::map<uint32_t,Ticket> live,dropped; uint32_t next=0; };
    auto st=std::make_shared<State>();auto* sp=&s;
    auto manager=[sp,managerSlot]{uint64_t m=0;sp->read(managerSlot,&m,8);return m;};
    auto claimed=[st]{std::set<uint32_t> c;for(auto* m:{&st->live,&st->dropped})for(auto& t:*m)if(t.second.cart)c.insert(t.second.cart);return c;};
    // A cart's record is deleted only while the carrier table still names that record for it (a cart the game already
    // took away leaves its index to another record).
    auto eraseCart=[sp,manager,erase](const Ticket& t){
        if(!t.cart||t.index<0)return;
        for(auto& e:table(*sp,manager()))if(e.id==t.cart&&e.index==t.index){erase(uint32_t(t.index));return;}};
    auto resolve=[sp,manager,st,claimed](Ticket& t){
        if(t.cart)return;auto all=table(*sp,manager());auto taken=claimed();
        if(auto id=claim(all,t.before,taken,t.at))for(auto& e:all)if(e.id==id){t.cart=id;t.index=e.index;return;}};
    auto sweep=[st,resolve,eraseCart]{
        const uint64_t now=GetTickCount64();
        for(auto it=st->dropped.begin();it!=st->dropped.end();){
            resolve(it->second);
            if(it->second.cart){eraseCart(it->second);it=st->dropped.erase(it);}
            else if(now-it->second.asked>15000)it=st->dropped.erase(it);else ++it;}};
    Api api;
    api.make=[sp,manager,st,create,sweep](const Place& p)->uint32_t{
        sweep();
        Ticket t;t.at=p.position;t.asked=GetTickCount64();for(auto& e:table(*sp,manager()))t.before.insert(e.id);
        create(FloatingCarrier,p);
        uint32_t ticket=0x80000000u|(++st->next&0x1fffu);   // never a cart id (unit bits 0)
        st->live[ticket]=t;return ticket;};
    api.cart=[st,resolve](uint32_t ticket)->uint32_t{auto it=st->live.find(ticket);if(it==st->live.end())return 0;resolve(it->second);return it->second.cart;};
    api.move=[sp,st,resolve,send,teleport](uint32_t ticket,const Place& p)->bool{
        auto it=st->live.find(ticket);if(it==st->live.end())return false;
        resolve(it->second);if(!it->second.cart)return false;
        for(auto& c:read(*sp,sp->base)){
            if(c.id!=it->second.cart)continue;
            // MEM_COMMIT check of the entity: a cart being torn down keeps its carrier for a moment.
            MEMORY_BASIC_INFORMATION mbi{};if(!VirtualQuery(reinterpret_cast<void*>(c.entity),&mbi,sizeof mbi)||mbi.State!=MEM_COMMIT)return false;
            alignas(16) uint8_t msg[0x60]{};std::memcpy(msg,&teleport,8);
            std::memcpy(msg+0x10,p.position.data(),24);std::memcpy(msg+0x28,p.rotation.data(),36);
            reinterpret_cast<void(*)(uint64_t,uint8_t*,uint32_t)>(send)(c.entity,msg,0);
            return true;}
        return false;};
    api.remove=[st,eraseCart,sweep](uint32_t key){
        auto it=st->live.find(key);
        if(it==st->live.end())for(auto j=st->live.begin();j!=st->live.end();++j)if(j->second.cart&&j->second.cart==key){it=j;break;}
        if(it!=st->live.end()){
            if(it->second.cart)eraseCart(it->second);else st->dropped[it->first]=it->second;
            st->live.erase(it);}
        sweep();};
    return api;
}
#endif
}
