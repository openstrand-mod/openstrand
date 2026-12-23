#include "codepins.h"
#include "image.h"
#include "bts.h"
#include "enemy_key.h"
#include "census.h"
#include "bt_layout.h"
#include "../common/hash.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::bts {
uint64_t key(const std::array<uint8_t,16>& uuid){return enemykey::prefixKey(uuid);}
std::vector<Gazer> readGazers(const census::Census& c,bool dynamicToo){
    std::vector<Gazer> out;
    for(const auto& a:c.actors(census::Kind::Gazer)){
        Gazer g;g.address=a.address;g.life=a.life;g.flags=a.flags;g.lod=a.lod;g.cause=a.cause;
        if(!a.locator){if(dynamicToo)out.push_back(g);continue;}
        if(!a.uuidRead)continue;
        // A locator whose UUID is zero names nothing another game can find: such a gazer is listed only with the
        // gazers that have no identity (dynamicToo), never under key 0, where every such gazer would be the same one.
#ifndef MUTANT_BTS_UUIDLESS
        if(!a.identified()){if(dynamicToo)out.push_back(g);continue;}
#endif
        g.uuid=a.uuid;out.push_back(g);
    }
    return out;
}
std::vector<Gazer> readGazers(const discovery::Sampler& s,mod::ImageBase base,bool dynamicToo){
    static census::LocatorUuids uuids;return readGazers(census::Census::take(s,base,&uuids),dynamicToo);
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
namespace {
uint16_t permilleOf(float life,float full){return uint16_t(std::max(1.f,std::min(1000.f,std::round(life/full*1000.f))));}
}
std::vector<GazerHp::Say> GazerHp::observe(const std::vector<Gazer>& gazers,uint64_t now,bool nearby,const Skip& skip,const Skip& mute){
    std::vector<Say> out;std::map<uint64_t,int> seen;std::set<uint64_t> alive;
    for(auto& g:gazers)++seen[key(g.uuid)];
    const bool arrived=nearby&&!near_;near_=nearby;
    for(auto& g:gazers){
        const uint64_t k=key(g.uuid);
#ifndef MUTANT_BT_HP_DYNAMIC
        if(dynamic(g.flags))continue;
#endif
        if(k&&g.life<=0)own_.erase(k);
        if(!k||seen[k]!=1||!(g.life>0)||!std::isfinite(g.life))continue;
#ifndef MUTANT_BT_HP_SKIP
        if(skip&&skip(k))continue;
#endif
        alive.insert(k);Track& t=track_[k];
        if(!t.have){t.have=true;t.full=t.base=g.life;continue;}   // the first look learns
#ifndef MUTANT_BT_HP_STALE
        if(t.wrote>0){
            const float near=std::max(t.full*0.0005f,0.0005f);
            if(g.life<=t.wrote+near){t.base=t.wrote;t.wrote=0;}      // it is there: what is missing below it is his
            else if(g.life<=t.was+near&&now<t.wroteAt+HpSettleMs)continue;   // the list from before it was written
            else t.wrote=0;}
#endif
        if(g.life>t.full)t.full=g.life;
        if(g.life>t.base){t.base=g.life;continue;}                 // its own recovery
#ifndef MUTANT_BT_HP_MUTE
        if(mute&&mute(k)){t.base=std::min(t.base,g.life);continue;}   // a copy the authority runs: it learns, it does not say
#endif
        const float step=std::max(t.full*HpStep,0.001f);Own& own=own_[k];
        auto took=[&]{if(g.life<t.base)own.dealt=std::min(1000.f,own.dealt+(t.base-g.life)/t.full*1000);t.base=std::min(t.base,g.life);};
        const bool owed=own.dealt-own.told>=HpStep*1000;           // his blow that another's life was written over before it was said
#ifndef MUTANT_BT_HP_NOISE
        const bool drop=t.base-g.life>=step;
#else
        const bool drop=g.life<t.base;                              // the mutant: any drop
#endif
        const bool refresh=t.sent&&t.base<t.full-step&&now-t.sentAt>=HpRefreshMs,again=arrived&&t.base<t.full-step;
#ifndef MUTANT_BT_HP_GAP
        if(t.sent&&now>=t.sentAt&&now-t.sentAt<HpGapMs&&!again)continue;
#endif
        if(!drop&&!refresh&&!again&&!owed)continue;
#ifndef MUTANT_BT_HP_NEAR
        if(!nearby){took();continue;}   // nobody to tell: the baseline moves, the next arrival hears it
#endif
        took();t.sentAt=now;t.sent=true;own.told=own.dealt;
        out.push_back({k,permilleOf(t.base,t.full),uint16_t(std::lround(own.dealt))});++c_.said;
    }
    if(own_.size()>512)for(auto i=own_.begin();i!=own_.end();)i=alive.count(i->first)?std::next(i):own_.erase(i);
    for(auto it=track_.begin();it!=track_.end();)if(!alive.count(it->first))it=track_.erase(it);else ++it;   // gone or dead: learned again
    return out;
}
void GazerHp::heard(uint64_t k,uint16_t permille,uint64_t now){
    if(!k||permille<1||permille>1000)return;
    ++c_.heard;auto it=heard_.find(k);
    if(it==heard_.end())heard_[k]={permille,now};
    else{it->second.permille=std::min(it->second.permille,permille);it->second.at=now;}
}
std::vector<GazerHp::Write> GazerHp::apply(const std::vector<Gazer>& gazers,uint64_t now,const Skip& skip,const Skip& mute){
    std::vector<Write> out;std::map<uint64_t,int> seen;
    for(auto& g:gazers)++seen[key(g.uuid)];
    for(auto it=heard_.begin();it!=heard_.end();){
        const uint64_t k=it->first;const Gazer* g=nullptr;
        for(auto& x:gazers)if(key(x.uuid)==k&&seen[k]==1&&!dynamic(x.flags))g=&x;
        if(!g){
#ifndef MUTANT_BT_HP_HOLD
            if(now-it->second.at<HpHoldMs){++c_.held;++it;continue;}   // not streamed in here yet
#endif
            it=heard_.erase(it);continue;}
        if(!(g->life>0)||!std::isfinite(g->life)){it=heard_.erase(it);continue;}   // dead: the destroy event's
#ifndef MUTANT_BT_HP_SKIP
        if(skip&&skip(k)){it=heard_.erase(it);continue;}
#endif
        auto t=track_.find(k);
        if(t==track_.end()||!t->second.have){if(now-it->second.at<HpHoldMs){++it;continue;}it=heard_.erase(it);continue;}   // learned at the next look
        Track& tr=t->second;
        float want=std::max(tr.full*float(it->second.permille)/1000.f,tr.full*0.001f);
#ifndef MUTANT_BT_HP_ZERO
        if(!(want>0))want=tr.full*0.001f;
#else
        want=tr.full*float(it->second.permille-1)/1000.f;           // the mutant: the last permille reaches 0
#endif
#ifndef MUTANT_BT_HP_RAISE
        const bool lower=want<g->life-std::max(tr.full*HpApplyLeast,0.0005f);
#else
        const bool lower=want!=g->life;
#endif
        if(lower){out.push_back({k,g->address,want,g->life});
#ifndef MUTANT_BT_HP_ADDS
            if(g->life<tr.base&&!(mute&&mute(k))){auto& own=own_[k];own.dealt=std::min(1000.f,own.dealt+(tr.base-g->life)/tr.full*1000);}   // his own, not said yet: it still counts
#endif
#ifndef MUTANT_BT_HP_ECHO
            tr.base=want;tr.wrote=want;tr.was=g->life;tr.wroteAt=now;   // written for the others: not news
#endif
            ++c_.written;}
        it=heard_.erase(it);
    }
    return out;
}
Fights readFights(const discovery::Sampler& s,mod::ImageBase base){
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
std::vector<Catcher> readCatchers(const discovery::Sampler& s,mod::ImageBase base){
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
namespace {constexpr uint32_t Causes[]={0,0,CauseHematic,0x74fb05ee,game::GazerCause::Second,0x5414860d};}
int64_t causeCode(uint32_t cause){
#ifndef MUTANT_BT_CAUSE_LOST
    for(int64_t i=2;i<int64_t(sizeof Causes/sizeof *Causes);++i)if(Causes[i]==cause)return i;
#endif
    return 1;}
uint32_t causeOf(int64_t code){return code>=2&&code<int64_t(sizeof Causes/sizeof *Causes)?Causes[code]:0;}
std::function<void(uint64_t,uint32_t)> nativeDestroyAs(discovery::Sampler& s){
#ifdef _WIN32
    return [&s](uint64_t actor,uint32_t cause){
        float life=0;if(!actor||!s.read(actor+game::DSGazerGameActor::Life,&life,4)||!(life>0))return;
        // The killer is this game's own player (the id the actor manager's vfunc +0x40 reads from image+0x7bfcfc8): the death
        // notify 0x1b2cbb70 (0x29a3670) is sent only when actor +0xd0 is that id, and a mission counts the kill on it.
        if(cause){uint32_t self=0;
            if(s.read(s.base+game::PorterActor::IdSlot,&self,4))*reinterpret_cast<volatile uint32_t*>(actor+game::DSGazerGameActor::Killer)=self;
            *reinterpret_cast<volatile uint32_t*>(actor+game::DSGazerGameActor::Cause)=cause;}
        *reinterpret_cast<volatile float*>(actor+game::DSGazerGameActor::Life)=0.f;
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
const char* bringText(Bring b){
    switch(b){case Bring::Started:return "started";case Bring::Running:return "a fight runs here already";
        case Bring::Cleared:return "the place is in a cleared sphere";default:return "no catcher territory holds the place";}}
// The prologues of the catcher bring's calls (build 13300582): the fight start, the actor lookup, "a fight runs", "in a
// cleared sphere", with the Xbox app's own bytes where the compile changed them (docs/design/xbox.md). The Xbox fight start
// takes the catcher manager from its global (the pinned build's first argument is that same manager, which the mod passes) and
// lost its fourth argument (0 there too); the other three are the same code.
const codepins::Table& bringTable(){
    static const codepins::Table t={
        {"catcher bring: fight start",game::CatcherNative::Request,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10},
#ifndef MUTANT_BTS_PIN_STEAM_BYTES
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x55,0x56,0x57,0x48,0x83}}}
#endif
        },
        {"catcher bring: actor lookup",game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18}},
        {"catcher bring: fight runs",game::CatcherNative::FightRuns,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20}},
        {"catcher bring: in a cleared sphere",game::CatcherNative::InSphere,{0xc5,0xfb,0x10,0x52,0x10,0xc5,0xfb,0x10,0x4a,0x08}}};
    return t;
}
// The catcher command (0x2a928c0): the same switch on the Xbox build, compiled with other registers and its own lock around the start.
const codepins::Pin& commandPin(){
    static const codepins::Pin p{"catcher command",game::CatcherNative::Command,{0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9},
#ifndef MUTANT_BTS_PIN_STEAM_BYTES
        {{"xbox",{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xf8}}}
#endif
    };
    return p;
}
std::string bringPins(const discovery::Sampler& s){
    for(const auto& p:bringTable())if(!codepins::differs(s,p).empty())return "catcher bring function differs";
    return {};
}
std::function<Bring(const std::array<double,3>&)> nativeBring(discovery::Sampler& s){
#ifdef _WIN32
    if(const auto why=bringPins(s);!why.empty())throw std::runtime_error(why);
    return [&s](const std::array<double,3>& place){
        uint64_t manager=0,actors=0;
        if(!s.read(s.base+game::DSCatcherManager::Slot,&manager,8)||!manager||!s.read(s.base+game::GameActorManager::Slot,&actors,8)||!actors)return Bring::NoTerritory;
        if(reinterpret_cast<bool(*)(uint64_t)>(s.base+game::CatcherNative::FightRuns)(manager))return Bring::Running;
        double at[3]={place[0],place[1],place[2]};
        if(reinterpret_cast<bool(*)(uint64_t,const double*)>(s.base+game::CatcherNative::InSphere)(manager,at))return Bring::Cleared;
        // The request: the place (3 f64) and the default rotation the command copies (0x4591d70, 36 bytes).
        alignas(16) uint8_t request[0x40]{};std::memcpy(request,at,24);
        if(!s.read(s.base+game::CatcherBring::DefaultRotation,request+24,36))return Bring::NoTerritory;
        uint32_t id=reinterpret_cast<uint32_t(*)(uint64_t,const void*,uint8_t,uint8_t,uint32_t)>(s.base+game::CatcherNative::Request)(manager,request,8,0,1);
        uint64_t actor=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(s.base+game::GameActorManager::ActorById)(actors,id&0x1fffff);
        uint64_t vtable=0;
        if(!actor||!s.read(actor,&vtable,8)||vtable!=s.base+game::DSCatcherGameActor::Vtable)return Bring::NoTerritory;
        *reinterpret_cast<volatile uint64_t*>(actor+game::CatcherBring::ActorFlags)|=0x800000000000ull;
        *reinterpret_cast<volatile uint8_t*>(manager+game::CatcherBring::Start)=1;
        uint8_t prepared=0;if(s.read(manager+game::CatcherBring::Prepared,&prepared,1)&&prepared)*reinterpret_cast<volatile uint8_t*>(manager+game::CatcherBring::Go)=1;
        return Bring::Started;
    };
#else
    (void)s;throw std::runtime_error("native BTs need the game");
#endif
}
std::function<void(uint8_t)> nativeCatcher(discovery::Sampler& s){
#ifdef _WIN32
    if(!mod::codepins::differs(s,commandPin()).empty())throw std::runtime_error("catcher command function differs");
    auto f=reinterpret_cast<void(*)(uint8_t)>(s.base+game::CatcherNative::Command);
    return [f](uint8_t command){f(command);};
#else
    (void)s;throw std::runtime_error("native BTs need the game");
#endif
}
}
