#include "spawners.h"
#include "image.h"
#include "codepatch.h"
#include "census.h"
#include "bodypool.h"
#include "multiboss.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include "enemy_poses.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "spawners_internal.h"
namespace mod::spawners {
using namespace detail;

// ---- MULE reinforcements ----
std::vector<uint32_t> request(ReinforceFn fn,FreeFn release,uint64_t path,uint32_t n,uint64_t resource,uint64_t config,uint64_t variation,const char* identifier){
    IdList list;
#ifdef MUTANT_SPAWNERS_NULL_IDS
    fn(path,n,false,false,0.f,resource,config,0,identifier,variation,TimerLow,TimerHigh,nullptr);
#else
    fn(path,n,false,false,0.f,resource,config,0,identifier,variation,TimerLow,TimerHigh,&list);
#endif
    std::vector<uint32_t> ids;
    for(int32_t i=0;i<list.count&&list.data;++i)ids.push_back(list.data[i]);
#ifndef MUTANT_SPAWNERS_FREE
    if(list.data)release(list.data);
#endif
    return ids;
}
std::optional<Path> nearestPath(const discovery::Sampler& s,const std::vector<uint64_t>& paths,const Vec3& to){
    std::optional<Path> best;double bestD=1e300;
    for(auto p:paths){
        Path x;x.address=p;x.nodes=get<uint32_t>(s,p+PathNodes);if(!x.nodes||x.nodes>4096)continue;
        const uint64_t node=get<uint64_t>(s,get<uint64_t>(s,p+PathNodeArray));if(!node||!s.read(node+NodePosition,x.first.data(),24)||!finite(x.first))continue;
        const double d=distance(x.first,to);if(d<bestD){bestD=d;best=x;}}
    return best;
}
Room room(const std::vector<Unit>& units){
    Room r;
    for(auto& u:units)if(u.isDefault&&u.resource&&!r.unit&&u.vtable==game::DSMuleGameActorUnit::Vtable)r.unit=&u;
    if(!r.unit){r.refused="no default MULE unit loaded";return r;}
    uint32_t free=r.unit->pool>r.unit->live?r.unit->pool-r.unit->live:0;
#ifndef MUTANT_SPAWNERS_ROOM
    if(r.unit->reinforceMax>=0)free=std::min<uint32_t>(free,r.unit->reinforced>=r.unit->reinforceMax?0:uint32_t(r.unit->reinforceMax-r.unit->reinforced));
#endif
    r.free=free;if(!free)r.refused="the default MULE unit takes no more reinforcements (free "+std::to_string(r.unit->pool-r.unit->live)+", made "+std::to_string(r.unit->reinforced)+" of "+std::to_string(r.unit->reinforceMax)+")";
    return r;
}
std::vector<uint32_t> muleReinforce(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const MuleApi& api,const std::optional<Vec3>& porter,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN mulereinforce refused: "+why+"\n");return std::vector<uint32_t>{};};
    if(c.verb!=Verb::MuleReinforce||!c.count||c.count>MaxMules)return refuse("count 1.."+std::to_string(MaxMules));
    if(!get<uint64_t>(s,base+game::GameActorManager::Slot))return refuse("no actor manager (not in the world)");
    const Vec3 to=c.hasAt?c.at:porter?*porter:Vec3{};
    if(!c.hasAt&&!porter)return refuse("no place: give X Y Z, or stand in the world");
    const auto units=readUnits(s,base);const Room room_=room(units);
    if(!room_.unit||!room_.free)return refuse(room_.refused);
    const uint32_t n=std::min(c.count,room_.free);
    log("SPAWN mulereinforce: default MULE unit "+std::to_string(room_.unit->index)+" pool "+std::to_string(room_.unit->pool)+" live "+std::to_string(room_.unit->live)
        +" made "+std::to_string(room_.unit->reinforced)+" of "+std::to_string(room_.unit->reinforceMax)+"; asked "+std::to_string(c.count)+", making "+std::to_string(n)+"\n");
    const auto paths=api.paths();const auto path=nearestPath(s,paths,to);
    if(!path)return refuse(std::to_string(paths.size())+" loaded patrol paths, none with nodes");
    log("SPAWN patrol path "+hex(path->address)+" ("+std::to_string(paths.size())+" loaded): "+std::to_string(path->nodes)+" nodes, first at "+text(path->first)+", "+std::to_string(int(distance(path->first,to)))+" m from "+(c.hasAt?"the point":"the porter")+"\n");
    const int32_t before=get<int32_t>(s,base+ReinforceIds);
    const auto ids=api.reinforce(path->address,n);
    std::ostringstream o;o<<"SPAWN mulereinforce made "<<ids.size()<<" MULE(s):";for(auto id:ids)o<<" "<<hex(id);
    o<<"; reinforcement list "<<before<<" -> "<<get<int32_t>(s,base+ReinforceIds)<<"\n";log(o.str());
    for(size_t i=0;i<ids.size();++i){
        const uint64_t actor=actorOf(s,base,ids[i]);Vec3 p{};
        if(!actor){log("SPAWN MULE "+hex(ids[i])+": no live actor\n");continue;}
        s.read(actor+game::GameActor::Place,p.data(),24);
        if(!c.hasAt){log("SPAWN MULE "+hex(ids[i])+" at "+text(p)+"\n");continue;}
        // A ring around the point, so they do not stand in one another.
        const double a=6.283185307179586*double(i)/double(ids.size());Vec3 at=c.at;
        if(ids.size()>1){at[0]+=RingMetres*std::cos(a);at[1]+=RingMetres*std::sin(a);}
        const bool ok=api.move(actor,at,0);Vec3 now{};s.read(actor+game::GameActor::Place,now.data(),24);
        log("SPAWN MULE "+hex(ids[i])+" from "+text(p)+" to "+text(at)+(ok?" moved, now ":" NOT moved, at ")+text(now)+"\n");
    }
    return ids;
}
int32_t listed(const discovery::Sampler& s,mod::ImageBase base,uint32_t id){
    const int32_t n=get<int32_t>(s,base+ReinforceIds);const uint64_t data=get<uint64_t>(s,base+ReinforceIds+8);
    for(int32_t i=0;i<n&&i<4096&&data;++i)if(get<uint32_t>(s,data+4*uint64_t(i),game::GameActor::NoActor)==id)return i;
    return -1;
}
uint32_t mapHash(uint32_t id){
    // The crc32 instruction (CRC-32C, no inversion) from 0 over the id's four bytes, as the game hashes the key.
    uint32_t crc=0;
    for(int b=0;b<4;++b){crc^=(id>>(8*b))&0xff;for(int k=0;k<8;++k)crc=(crc>>1)^(0x82f63b78u&(0u-(crc&1u)));}
#ifdef MUTANT_SPAWNERS_HASH
    return crc;
#else
    return crc|0x80000000u;
#endif
}
int32_t mapSlot(const discovery::Sampler& s,uint64_t map,uint64_t entrySize,uint32_t id){
    const uint64_t entries=get<uint64_t>(s,map);const int32_t capacity=get<int32_t>(s,map+0xc);
    if(!entries||capacity<=0||(capacity&(capacity-1))||capacity>(1<<20))return -1;
    const uint32_t mask=uint32_t(capacity-1),h=mapHash(id),home=h&mask;
    auto hashAt=[&](uint32_t i){return get<uint32_t>(s,entries+entrySize*i);};
    // The game's probe (0x2b2a41e..0x2b2a4c3): past the entries that belong further on, then along the run.
    uint32_t i=home;
    if(hashAt(i)){
        for(;;){if((hashAt(i)&mask)<=home)break;i=(i+1)&mask;if(i==home)return -1;if(!hashAt(i))break;}}
    for(uint32_t e=hashAt(i);e;e=hashAt(i)){
        if((e&mask)>home)return -1;
        if(e==h&&get<uint32_t>(s,entries+entrySize*i+4)==id)return int32_t(i);
        i=(i+1)&mask;if(i==home)return -1;}
    return -1;
}
std::vector<uint32_t> muleRelease(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const MuleApi& api,const std::vector<uint32_t>& ids,const Log& log){
    std::vector<uint32_t> kept;
    if(ids.empty()){log("SPAWN mulerelease: no MULEs made here\n");return kept;}
    for(auto id:ids){
        const int32_t i=listed(s,base,id);
        if(i<0){log("SPAWN MULE "+hex(id)+": not in the reinforcement list any more (gone)\n");continue;}
        if(c.mode==1){
            // The game's own expiry: a lifetime of a tick; its MULE update (0x2b2a0f0) releases it and clears every list.
            const uint64_t lifetimes=get<uint64_t>(s,base+ReinforceLifetimes+8);
            if(get<int32_t>(s,base+ReinforceLifetimes)<=i||!lifetimes){log("SPAWN MULE "+hex(id)+": the lifetime list is shorter: left\n");kept.push_back(id);continue;}
            const float t=ExpireSeconds;api.poke(lifetimes+4*uint64_t(i),&t,4);
            log("SPAWN MULE "+hex(id)+": lifetime set to "+std::to_string(t)+" s (the game's expiry takes it while it is not held)\n");kept.push_back(id);continue;}
#ifndef MUTANT_SPAWNERS_CAMP
        if(mapSlot(s,base+ReinforceCamps,CampEntry,id)>=0){log("SPAWN MULE "+hex(id)+": belongs to a camp: left (mulerelease 1 lets the game do it)\n");kept.push_back(id);continue;}
#endif
        const int32_t n=get<int32_t>(s,base+ReinforceIds);
        if(get<int32_t>(s,base+ReinforceHashes)!=n||get<int32_t>(s,base+ReinforceLifetimes)!=n){log("SPAWN MULE "+hex(id)+": the reinforcement lists disagree in length: left\n");kept.push_back(id);continue;}
        // As the game's expiry: release, the id->route map entry, then the three lists (the last entry moved into the gap).
        const bool released=api.release(id);
#ifndef MUTANT_SPAWNERS_ROUTE
        const int32_t slot=mapSlot(s,base+ReinforceRoutes,RouteEntry,id);if(slot>=0)api.erase(base+ReinforceRoutes,slot);
#else
        const int32_t slot=-1;
#endif
#ifndef MUTANT_SPAWNERS_LISTS
        for(uint64_t list:{ReinforceIds,ReinforceHashes,ReinforceLifetimes}){
            const uint64_t data=get<uint64_t>(s,base+list+8);uint32_t lastValue=0;
            if(i!=n-1&&s.read(data+4*uint64_t(n-1),&lastValue,4))api.poke(data+4*uint64_t(i),&lastValue,4);
            const int32_t less=n-1;api.poke(base+list,&less,4);}
#endif
        log("SPAWN MULE "+hex(id)+(released?" released":" NOT released (0x22fbd10 found no unit)")+(slot>=0?", route entry removed":", no route entry")+", lists "+std::to_string(n)+" -> "+std::to_string(get<int32_t>(s,base+ReinforceIds))+"\n");
    }
    return kept;
}
}
