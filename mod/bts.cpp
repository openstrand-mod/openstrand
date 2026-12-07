#include "bts.h"
#include "bt_layout.h"
#include "../common/hash.h"
#include <cstring>
#include <stdexcept>
namespace mod::bts {
uint64_t key(const std::array<uint8_t,16>& uuid){
    uint64_t v=0;std::memcpy(&v,uuid.data(),8);return v&((uint64_t(1)<<52)-1);
}
std::vector<Gazer> readGazers(const discovery::Sampler& s,uint64_t base,bool dynamicToo){
    std::vector<Gazer> out;uint64_t manager=0,units=0;int32_t count=0;
    if(!s.read(base+game::GameActorManager::Slot,&manager,8)||!manager||!s.read(manager+game::GameActorManager::UnitCount,&count,4)||!s.read(manager+game::GameActorManager::Units,&units,8)||!units||count<=0||count>256)return out;
    // The locators' UUIDs are remembered for a while (they do not change in a world; forgotten every 120 looks).
    static std::map<uint64_t,std::array<uint8_t,16>> uuids;static uint64_t uuidsFor=0;static unsigned looks=0;
    if(uuidsFor!=manager||++looks>=120){uuids.clear();uuidsFor=manager;looks=0;}
    for(int32_t i=0;i<count;++i){
        uint64_t unit=0,vtable=0,array=0;uint32_t n=0;
        if(!s.read(units+8*uint64_t(i),&unit,8)||!unit||!s.read(unit,&vtable,8)||vtable!=base+game::DSGazerGameActorUnit::Vtable)continue;   // the gazer unit
        if(!s.read(unit+game::GameActorUnit::ActorCount,&n,4)||!s.read(unit+game::GameActorUnit::Actors,&array,8)||!array||n>1024)continue;
        std::vector<uint64_t> actors(n);if(n&&!s.read(array,actors.data(),size_t(n)*8))continue;
        // One copy per actor and the locator's UUID remembered (as for the MULEs, enemies.cpp).
        uint8_t block[0x1b8];
        for(uint32_t j=0;j<n;++j){
            uint64_t locator=0;Gazer g;
            if(!actors[j]||!s.readOnce(actors[j],block,sizeof block)||!block[game::GameActor::Live])continue;
            std::memcpy(&g.life,block+game::DSGazerGameActor::Life,4);std::memcpy(&g.flags,block+game::DSGazerGameActor::Flags,4);std::memcpy(&g.lod,block+game::GameActor::Lod,4);std::memcpy(&locator,block+game::GameActor::Locator,8);
            if(!locator){if(dynamicToo){g.address=actors[j];out.push_back(g);}continue;}
            auto known=uuids.find(locator);
            if(known==uuids.end()){std::array<uint8_t,16> u{};if(!s.read(locator+8,u.data(),16))continue;known=uuids.emplace(locator,u).first;}
            g.uuid=known->second;g.address=actors[j];out.push_back(g);
        }
    }
    return out;
}
std::vector<uint64_t> GazerSync::observe(const std::vector<Gazer>& gazers){
    std::vector<uint64_t> out;std::map<uint64_t,bool> next;
    for(auto& g:gazers){
        uint64_t k=key(g.uuid);bool alive=g.life>0;next[k]=alive;
        auto old=alive_.find(k);
#ifndef MUTANT_BT_UNSEEN
        if(!primed_||old==alive_.end()||!old->second)continue;
#endif
        (void)old;
        if(alive)continue;
#ifndef MUTANT_BT_ECHO
        if(applied_.erase(k))continue;                                  // destroyed here for the partner: not news
#endif
#ifndef MUTANT_BT_DYNAMIC
        if(dynamic(g.flags))continue;
#endif
        out.push_back(k);
    }
    alive_.swap(next);primed_=true;
#ifndef MUTANT_BT_MASS
    if(out.size()>MassDeath)out.clear();
#endif
    return out;
}
std::vector<uint64_t> GazerSync::everything(const std::vector<Gazer>& gazers){
    std::vector<uint64_t> out;
    for(auto& g:gazers){
#ifndef MUTANT_BT_ALL_ALIVE
        if(g.life>0||dynamic(g.flags))continue;
#endif
        out.push_back(key(g.uuid));
    }
    return out;
}
const Gazer* GazerSync::wanted(const std::vector<Gazer>& gazers,uint64_t k){
    for(auto& g:gazers)if(key(g.uuid)==k)return g.life>0?&g:nullptr;
    return nullptr;
}
Fights readFights(const discovery::Sampler& s,uint64_t base){
    Fights f;uint64_t manager=0,records=0;int32_t n=0;
    if(!s.read(base+game::DSCatcherManager::Slot,&manager,8)||!manager||!s.read(manager+game::DSCatcherManager::RecordCount,&n,4)||!s.read(manager+game::DSCatcherManager::Records,&records,8)||!s.read(manager+game::DSCatcherManager::ClearedCount,&f.cleared,4))return f;
    if(n<0||n>64||f.cleared<0||f.cleared>100000)return f;
    for(int32_t i=0;i<n;++i){uint8_t off=1;if(records&&s.read(records+game::CatcherRecord::Stride*uint64_t(i)+game::CatcherRecord::Ended,&off,1)&&!off)++f.active;}
    f.readable=true;return f;
}
uint64_t catcherKey(const std::array<uint8_t,16>& territory,uint8_t type,uint8_t nth){
    uint64_t h=common::fnv1a64Bytes(territory.data(),territory.size());
    h=common::fnv1a64Bytes(&type,1,h);h^=h>>44;
    return (h&((uint64_t(1)<<44)-1))<<8|nth;
}
std::vector<Catcher> readCatchers(const discovery::Sampler& s,uint64_t base){
    std::vector<Catcher> out;uint64_t manager=0,records=0;int32_t n=0;
    if(!s.read(base+game::DSCatcherManager::Slot,&manager,8)||!manager||!s.read(manager+game::DSCatcherManager::RecordCount,&n,4)||!s.read(manager+game::DSCatcherManager::Records,&records,8)||!records||n<=0||n>64)return out;
    for(int32_t i=0;i<n;++i){
        uint8_t r[game::CatcherRecord::Stride];uint64_t weak=0,list=0;uint32_t id=0;int32_t count=0;
        if(!s.read(records+game::CatcherRecord::Stride*uint64_t(i),r,sizeof r)||r[game::CatcherRecord::Ended])continue;
        std::memcpy(&weak,r,8);std::memcpy(&id,r+game::CatcherRecord::Id,4);
        if(weak<game::WeakPtrRTTITarget::Bias||!s.read(weak-game::WeakPtrRTTITarget::Bias+game::Entity::ComponentCount,&count,4)||!s.read(weak-game::WeakPtrRTTITarget::Bias+game::Entity::Components,&list,8)||!list||count<=0||count>512)continue;
        std::vector<uint64_t> parts;parts.resize(size_t(count));if(!s.read(list,parts.data(),parts.size()*8))continue;
        for(auto part:parts){
            uint64_t vtable=0,entity=0;uint32_t owner=0;float life[2]{};
            if(!part||!s.read(part,&vtable,8)||vtable!=base+game::DSCatcherBaseComponent::Vtable)continue;          // the catcher's base component
            if(!s.read(part+game::EntityComponent::Owner,&entity,8)||entity!=weak-game::WeakPtrRTTITarget::Bias||!s.read(part+0x58,&owner,4)||owner!=id||!s.read(part+game::DSCatcherBaseComponent::Full,life,8))break;
            if(!(life[0]>0)||!(life[1]>=0)||life[1]>life[0])break;
            Catcher c;c.life=part+game::DSCatcherBaseComponent::Life;c.percent=life[1]/life[0]*100.f;c.type=r[game::CatcherRecord::Type];c.id=id;
            // The territory (record +0x30, the game tests it for null before it reads it): its UUID is the key's.
            std::array<uint8_t,16> territory{};uint64_t t=0;std::memcpy(&t,r+game::CatcherRecord::Territory,8);
            if(t<0x10000||!s.read(t+game::DSCatcherTerritoryLocator::UUID,territory.data(),16))territory={};
            uint8_t nth=0;for(auto& o:out)if(o.type==c.type&&o.key>>8==catcherKey(territory,c.type,0)>>8)++nth;
            c.key=catcherKey(territory,c.type,nth);out.push_back(c);break;
        }
    }
    return out;
}
std::optional<size_t> indexOf(const std::vector<Catcher>& catchers,uint64_t key){
    for(size_t i=0;i<catchers.size();++i)if(catchers[i].key==key)return i;
    return std::nullopt;
}
std::vector<Catcher> Slots::place(const std::vector<Catcher>& catchers){
    for(auto& s:slots_)s.life=0;                                     // a gap until it is read at this look
    for(auto& c:catchers){
        bool found=false;
#ifndef MUTANT_BT_SLOTS
        for(auto& s:slots_)if(s.id==c.id){s=c;found=true;break;}
#else
        for(auto& s:slots_)if(!s.life){s=c;found=true;break;}      // the mutant: the first free place, as by list position
#endif
        if(found)continue;
        if(slots_.size()<MaxSlots){slots_.push_back(c);continue;}
        for(auto& s:slots_)if(!s.life){s=c;break;}                  // full (catchers come and go in one long fight): a gap's place
    }
    return slots_;
}
std::vector<HealthSync::Hurt> HealthSync::observe(const std::vector<Catcher>& catchers){
    std::vector<Hurt> out;
    if(catchers.empty()){last_.clear();return out;}                   // no fight (or nothing read): the next one learns
    for(auto& c:catchers){
#ifndef MUTANT_BT_ORDINAL
        const uint64_t k=c.key;
#else
        const uint64_t k=uint64_t(&c-catchers.data());               // the mutant: the place in the list, as before
#endif
        auto was=last_.find(k);
        if(was==last_.end()){last_[k]=c.percent;continue;}            // seen for the first time: learn
#ifndef MUTANT_BT_HEAL
        if(c.percent<was->second-Least)out.push_back({c.key,was->second-c.percent});
#else
        if(c.percent!=was->second)out.push_back({c.key,was->second-c.percent});
#endif
        was->second=c.percent;
    }
    return out;
}
std::optional<float> HealthSync::applied(const std::vector<Catcher>& catchers,const Hurt& h){
    const auto i=indexOf(catchers,h.key);
    if(!i||!last_.count(h.key)||!(h.percent>0)||h.percent>100)return std::nullopt;
    float now=catchers[*i].percent;
#ifndef MUTANT_BT_KILL
    if(now<=Floor)return std::nullopt;
    float next=now-h.percent<Floor?Floor:now-h.percent;
#else
    float next=now-h.percent;
#endif
#ifndef MUTANT_BT_HURT_ECHO
    last_[h.key]=next;                                                 // taken off for the partner: not news
#endif
    return next;
}
std::function<void(const Catcher&,float)> nativeHurt(discovery::Sampler& s){
#ifdef _WIN32
    return [&s](const Catcher& c,float percent){
        float life[2]{};uint64_t vtable=0;
        if(!c.life||!s.read(c.life-game::DSCatcherBaseComponent::Life,&vtable,8)||vtable!=s.base+game::DSCatcherBaseComponent::Vtable||!s.read(c.life-4,life,8)||!(life[0]>0)||!(life[1]>0))return;
        float next=life[0]*percent/100.f;if(!(next>0)||next>=life[1])return;
        *reinterpret_cast<volatile float*>(c.life)=next;
    };
#else
    (void)s;throw std::runtime_error("native BTs need the game");
#endif
}
std::function<void(uint64_t)> nativeDestroy(discovery::Sampler& s){
#ifdef _WIN32
    return [&s](uint64_t actor){
        float life=0;if(!actor||!s.read(actor+game::DSGazerGameActor::Life,&life,4)||!(life>0))return;
        *reinterpret_cast<volatile float*>(actor+game::DSGazerGameActor::Life)=0.f;
    };
#else
    (void)s;throw std::runtime_error("native BTs need the game");
#endif
}
std::function<void(uint8_t)> nativeCatcher(discovery::Sampler& s){
#ifdef _WIN32
    static const uint8_t want[7]={0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9};uint8_t got[7]{};
    if(!s.read(s.base+game::CatcherNative::Command,got,7)||std::memcmp(got,want,7))throw std::runtime_error("catcher command function differs");
    auto f=reinterpret_cast<void(*)(uint8_t)>(s.base+game::CatcherNative::Command);
    return [f](uint8_t command){f(command);};
#else
    (void)s;throw std::runtime_error("native BTs need the game");
#endif
}
}
