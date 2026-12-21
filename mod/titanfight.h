#pragma once
// The titan's damage queue, terrain pool and catcher hunter requests, in game axes.
// Only values travel. The receiving game supplies its own managers and porter.
#include "bt_layout.h"
#include "discovery.h"
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <vector>

namespace mod::titanfight {
// OnMsgDamage has already checked the resource, collision and duplicate serial.
// Wrap its append, leaving the row in place for the caller's effects and notify.
constexpr uint64_t AppendCall=0x2a26c08,Append=0x29fa4e0;
struct DamageStream {
    uint64_t component=0,owner=0,until=0;
    uint32_t fight=0;
    bool visitor=false;
    struct Shot {uint32_t serial=0;float amount=0;uint64_t deadline=0;};
    std::array<Shot,64> synthetic{},captured{};
    size_t count=0;
    struct Receipt {uint32_t serial=0;float native=0,requested=0;uint64_t flags=0;} last;
    void select(uint64_t comp,uint64_t id,uint32_t number,bool copy,uint64_t now){
#ifndef MUTANT_TITAN_DAMAGE_SCOPE
        if(component!=comp||owner!=id||fight!=number||visitor!=copy)*this={};
#endif
        component=comp;owner=id;fight=number;visitor=copy;until=now+500;
    }
    // OnHit can defer dispatch. Match our own request by its entire serial.
    void expect(uint32_t serial,float amount,uint64_t now){
        synthetic[serial%synthetic.size()]={serial,amount,now+1500};
    }
    // No accepted row at all. Keep the serial with zero damage so a late
    // append cannot charge the same request after the fallback.
    float missing(uint64_t now){
        float total=0;
        for(auto& shot:synthetic)if(shot.deadline&&now>=shot.deadline){
            total+=shot.amount;
#ifndef MUTANT_TITAN_DAMAGE_LATE
            shot.amount=0;shot.deadline=0;
#else
            shot={};
#endif
        }
        return total;
    }
    void appended(uint64_t comp,uint32_t serial,uint64_t flags,float& amount,uint64_t now){
#ifndef MUTANT_TITAN_DAMAGE_TARGET
        if(!component||component!=comp)return;
#else
        (void)comp;
#endif
        auto& shot=synthetic[serial%synthetic.size()];
#ifndef MUTANT_TITAN_DAMAGE_SERIAL
        if(serial&&shot.serial==serial){
#else
        if(shot.serial){
#endif
            last={serial,amount,shot.amount,flags};
            amount=shot.amount;
            shot={};
        }
#ifndef MUTANT_TITAN_DAMAGE_STALE
        if(now>=until)return;
#endif
        // A continuous attack is integrated with dt by the game. Leave it to
        // the ordinary observed-loss path, as for a full capture buffer.
        if(!visitor||!(amount>0&&amount<=1000000))return;
#ifndef MUTANT_TITAN_DAMAGE_RATE
        if(flags&0x40)return;
#endif
        size_t i=0;
        while(i<count&&captured[i].serial!=serial)++i;
        if(i==captured.size())return;
        if(i==count)captured[count++]={serial,amount};
        else if(amount>captured[i].amount)captured[i].amount=amount;
#ifndef MUTANT_TITAN_DAMAGE_ECHO
        amount=0; // otherwise the next life sample reports this same hit again
#endif
    }
    // The caller reads this same last row. The append can reallocate the
    // array, so read both fields after it returns. Touch only the amount.
    void appendedRow(uint64_t comp,uint64_t now){
        if(!comp||comp!=component)return;
        int n=0;uint8_t* rows=nullptr;
        std::memcpy(&n,reinterpret_cast<const void*>(comp+0x50),4);
        std::memcpy(&rows,reinterpret_cast<const void*>(comp+0x58),sizeof rows);
        if(n<=0||!rows)return;
        auto* row=rows+0x60ull*(n-1);
        uint32_t serial=0;uint64_t flags=0;float amount=0;
        std::memcpy(&serial,row+0x50,4);
        std::memcpy(&flags,row+0x48,8);
        std::memcpy(&amount,row+0x44,4);
        appended(comp,serial,flags,amount,now);
        if(std::memcmp(row+0x44,&amount,4))std::memcpy(row+0x44,&amount,4);
    }
    float take(){
        float total=0;
        for(size_t i=0;i<count;++i)total+=captured[i].amount;
        count=0;return total;
    }
};
using Point=std::array<double,3>;
struct Pool {Point centre{};float radius=0,height=0;};
struct Request {uint32_t seq=0;Point at{};bool flag=false;};
constexpr size_t Limit=8;
struct Frame {
    Pool start,target;
    float blend=0,level=0;
    bool hunters=false;
    std::vector<Request> requests;
};
inline bool point(const Point& p){
    for(double x:p)if(!std::isfinite(x)||std::abs(x)>100000)return false;
    return true;
}
inline bool near(const Point& p,const Point& q){
    double d=0;
    for(size_t i=0;i<3;++i)d+=(p[i]-q[i])*(p[i]-q[i]);
    return d<=1000.*1000.;
}
inline bool valid(const Frame& f){
#ifndef MUTANT_STORYBOSS_TAR_RANGE
    for(auto p:{f.start,f.target})
        if(!point(p.centre)||!(p.radius>=0&&p.radius<=1500)||!(std::abs(p.height)<=10000))return false;
    if(!(f.blend>=0&&f.blend<=1)||!(std::abs(f.level)<=10000))return false;
#endif
    if(f.requests.size()>Limit||(!f.hunters&&!f.requests.empty()))return false;
    uint32_t last=0;
    for(auto& r:f.requests){
#ifndef MUTANT_STORYBOSS_HUNTER_ORDER
        if(r.seq<=last)return false;
#else
        (void)last;
#endif
        if(!point(r.at))return false;
        last=r.seq;
    }
    return true;
}
constexpr uint64_t Environment=0x7bf9a30;
// The blended pool in use (0x2e4b2a0), and the hunter manager's count of hunters up.
constexpr uint64_t LocalCentre=0x6a60,LocalRadius=0x6a98,LocalActivation=0x6a9c,HunterCount=0x30;
// DSWhaleBombComponent's impact calls the catcher's hunter request here.
constexpr uint64_t HunterCallSite=0x2a9f924;
inline bool fresh(uint64_t now,uint64_t at){
#ifdef MUTANT_STORYBOSS_TITAN_FRESH
    (void)now;(void)at;return true;
#else
    return now>=at&&now-at<=1500;
#endif
}
inline bool read(const discovery::Sampler& s,uint64_t m,Frame& f){
    // 2e41300 and 2e41210 set the endpoints, 2e4b3c0 interpolates them.
    return m&&s.read(m+0x69e8,f.start.centre.data(),24)&&s.read(m+0x6a78,&f.start.radius,4)
        &&s.read(m+0x6a7c,&f.start.height,4)&&s.read(m+0x6a30,f.target.centre.data(),24)
        &&s.read(m+0x6a8c,&f.target.radius,4)&&s.read(m+0x6a90,&f.target.height,4)
        &&s.read(m+0x6a88,&f.blend,4)&&s.read(m+0x6aa0,&f.level,4)&&valid(f);
}
template<class Write,class Spawn>
bool follow(const Frame& f,const Point& porter,uint32_t& last,Write write,Spawn spawn){
    if(!valid(f))return false;
#ifndef MUTANT_STORYBOSS_TAR_FAR
    if((f.start.radius&&!near(f.start.centre,porter))||(f.target.radius&&!near(f.target.centre,porter)))return false;
#endif
    write(0x69e8,f.start.centre.data(),24);write(0x6a78,&f.start.radius,4);write(0x6a7c,&f.start.height,4);
    write(0x6a30,f.target.centre.data(),24);write(0x6a8c,&f.target.radius,4);write(0x6a90,&f.target.height,4);
    write(0x6a88,&f.blend,4);write(0x6aa0,&f.level,4);
    for(auto& r:f.requests){
#ifndef MUTANT_STORYBOSS_HUNTER_REPEAT
        if(r.seq<=last)continue;
#endif
        last=r.seq;
        if(near(r.at,porter))spawn(r);
    }
    return true;
}
// The call site can run between game-thread samples. Let it through whenever
// there is no fresh owner frame, including during loads and ownership changes.
struct Stream {
    uint64_t owner=0,until=0;
    uint32_t fight=0,seq=0,last=0;
    bool capture=false,drop=false;
    struct Entry {Request request;uint64_t expires;};
    std::array<Entry,Limit> ring{};
    void select(uint64_t id,uint32_t number,bool mine,bool following,uint64_t now){
        if(owner!=id||fight!=number){
            owner=id;fight=number;
#ifndef MUTANT_STORYBOSS_HUNTER_SCOPE
            ring={};last=0;
#endif
        }
        capture=mine;drop=following;until=now+500;
    }
    bool native(const Point& p,bool flag,uint64_t now){
#ifndef MUTANT_STORYBOSS_HUNTER_GATE
        if(now>=until)return true;
#endif
        if(drop)return false;
        if(capture&&point(p)){
            ++seq;ring[seq%Limit]={{seq,p,flag},now+1500};
        }
        return true;
    }
    void collect(Frame& f,uint64_t now) const {
        for(size_t i=1;i<=Limit;++i){
            auto& e=ring[(seq+i)%Limit];
            if(now<e.expires)f.requests.push_back(e.request);
        }
    }
};
// 2a30013 assumes 234e200(titan, DamageInfo+68) returned a live part.
// The default damage request has index -1, which always returns null.
inline std::optional<uint32_t> hitPart(const discovery::Sampler& s,uint64_t entity,uint64_t porter,uint32_t credit){
    uint32_t id=0;
#ifndef MUTANT_STORYBOSS_TITAN_ATTACKER
    // Local GameActorID can be zero. The entity itself must be the live porter.
    uint64_t player=0;
    if(!porter||(credit&game::GameActor::NoActor)==game::GameActor::NoActor
        ||!s.read(porter,&player,8)||player!=s.base+game::DSPlayerEntity::Vtable
        ||!s.read(porter+game::Entity::ActorId,&id,4)||id!=credit)return {};
#else
    (void)porter;(void)credit;(void)id;
#endif
    uint64_t model=0,table=0;int count=0;
    if(!entity||!s.read(entity+game::Entity::Model,&model,8)||!model||!s.read(model+0x58,&count,4)||count<1||count>1024
        ||!s.read(model+0x60,&table,8)||!table)return {};
    for(int i=0;i<count;++i){
        uint64_t row=table+0x100*i,body=0,vt=0,fn=0;uint32_t flags=0;
        if(!s.read(row+0xec,&flags,4)||!(flags&0x100))continue;
#ifndef MUTANT_STORYBOSS_TITAN_BODY
        if(!s.read(row+0xd0,&body,8)||!body||!s.read(body,&vt,8)||!vt||!s.read(vt+0xa8,&fn,8)||!fn)continue;
#else
        (void)body;(void)vt;(void)fn;
#endif
        return uint32_t(i);
    }
    return {};
}
}
