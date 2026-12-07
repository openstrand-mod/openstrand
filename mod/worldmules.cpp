#include "worldmules.h"
#include "../common/hash.h"
#include "enemy_key.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
namespace mod::worldmules {
namespace {
// Standing up: the game's life state and flags say Up.
bool en_down(const enemies::Mule& m){return enemies::condition(m.state,m.flags)!=enemies::Up;}
}
uint64_t worldKey(const std::array<uint8_t,16>& uuid){return enemykey::hashKey(uuid,trapsteer::WorldBit,true);}   // folded to 40 bits
uint64_t groupOf(const Vec3& at){
    const auto c=ds::broadcast::steerCell(at);
    return (uint64_t(1)<<62)|(uint64_t(uint32_t(c[0]))<<24^uint64_t(uint32_t(c[1])));
}
std::vector<Pick> select(const std::vector<enemies::Mule>& mules,const std::optional<Vec3>& porter,const std::set<uint64_t>& tracked,bool on,const std::optional<double>& otherM,const std::vector<Heard>& remote,uint64_t self){
    std::vector<Pick> out;
#ifndef MUTANT_WORLDMULES_ALONE
#ifndef MUTANT_WORLDMULES_NO_OTHER_KEEP
    const double near=tracked.empty()?OtherM:OtherKeepM;
#else
    const double near=OtherM;
#endif
    if(!on||!porter||!otherM||!(*otherM<=near))return out;   // alone, or nobody near: every game keeps its own MULEs native
#else
    if(!on||!porter)return out;
    (void)otherM;
#endif
    std::map<uint64_t,int> seen;   // a key twice in one look: neither is followed
    for(const auto& m:mules)++seen[worldKey(m.uuid)];
    for(size_t i=0;i<mules.size();++i){const auto& m=mules[i];
#ifndef MUTANT_WORLDMULES_NO_BODY
        if(m.lod!=2)continue;                    // the actor has no body (far or not realized): nothing to read or animate
#endif
#ifndef MUTANT_WORLDMULES_RIDERS
        if(m.rides)continue;                     // a rider moves with its truck, which has no authority
#endif
        if(m.state==5)continue;                  // removed
#ifndef MUTANT_WORLDMULES_CLONES
        if(m.clone)continue;                     // the mod's own (a trap member): its trap's authority runs it (enemies::Mule)
#endif
        if(!std::isfinite(m.position[0])||!std::isfinite(m.position[1])||!std::isfinite(m.position[2]))continue;
        const uint64_t key=worldKey(m.uuid);
        if(seen[key]!=1)continue;
        const double d=std::sqrt(std::pow(m.position[0]-(*porter)[0],2)+std::pow(m.position[1]-(*porter)[1],2)+std::pow(m.position[2]-(*porter)[2],2));
#ifndef MUTANT_WORLDMULES_NO_KEEP
        const double reach=tracked.count(key)?KeepM:TrackM;
#else
        const double reach=TrackM;
        (void)tracked;
#endif
        if(!(d<=reach))continue;
        out.push_back({key,i,d,groupOf(m.position)});}
    // Another game's MULE, said near this porter: its copy here is wherever its own patrol put it.
    for(const auto& h:remote){
#ifndef MUTANT_WORLDMULES_REMOTE_SELF
        if(!h.player||h.player==self)continue;
#endif
        const double d=std::sqrt(std::pow(h.at[0]-(*porter)[0],2)+std::pow(h.at[1]-(*porter)[1],2)+std::pow(h.at[2]-(*porter)[2],2));
        if(!(d<=(tracked.count(h.key)?KeepM:TrackM)))continue;
        bool have=false;for(const auto& p:out)if(p.key==h.key){have=true;break;}
        if(have)continue;
        for(size_t i=0;i<mules.size();++i){const auto& m=mules[i];
            if(worldKey(m.uuid)!=h.key||seen[h.key]!=1)continue;
            if(m.clone||m.rides||m.state==5||en_down(m))break;
            Pick p;p.key=h.key;p.index=i;p.metres=d;p.group=groupOf(h.at);p.remote=true;p.player=h.player;p.epoch=h.epoch;p.at=h.at;out.push_back(p);break;}}
    std::sort(out.begin(),out.end(),[](const Pick& a,const Pick& b){return a.metres!=b.metres?a.metres<b.metres:a.key<b.key;});
#ifndef MUTANT_WORLDMULES_NO_CAP
    if(out.size()>MembersMax)out.resize(MembersMax);
#endif
    return out;
}
bool canRun(uint64_t entity){
#ifndef MUTANT_WORLDMULES_CLAIM_BODILESS
    return entity!=0;
#else
    (void)entity;return true;   // the mutant: a copy without a body is claimed and said as well
#endif
}
Release release(const std::vector<Kept>& kept,const std::set<uint64_t>& tracked,const std::vector<enemies::Mule>& look,bool readable,bool all){
    Release r;
    for(const auto& k:kept){
#ifndef MUTANT_WORLDMULES_RELEASE_TRACKED
        if(!all&&tracked.count(k.key))continue;
#else
        if(tracked.count(k.key))continue;
#endif
        if(!k.slept){r.forget.push_back(k.key);continue;}
#ifdef MUTANT_WORLDMULES_FORGET_SLEPT
        if(k.slept){r.forget.push_back(k.key);continue;}   // the mutant: a slept member is dropped, never woken
#endif
        if(!readable){r.keep.push_back(k.key);continue;}
        bool live=false;
        for(const auto& m:look)
#ifndef MUTANT_WORLDMULES_WAKE_ANY
            if(m.address==k.address&&m.id==k.id&&m.uuid==k.uuid)
#else
            if(m.uuid==k.uuid)
#endif
            {live=true;break;}
        (live?r.wake:r.forget).push_back(k.key);}
    return r;
}
}
namespace mod::worldmules {
void Remote::note(uint64_t key,uint64_t player,uint8_t epoch,const Vec3& at,uint64_t now){
    Heard h;h.key=key;h.player=player;h.epoch=epoch;h.at=at;h.heardAt=now;
    if(!m_.count(key)&&m_.size()>=HeardMax){auto old=m_.begin();for(auto it=m_.begin();it!=m_.end();++it)if(it->second.heardAt<old->second.heardAt)old=it;m_.erase(old);}
    m_[key]=h;
}
std::vector<Heard> Remote::fresh(uint64_t now) const {
    std::vector<Heard> v;
    for(const auto& [k,h]:m_)
#ifndef MUTANT_WORLDMULES_HEARD_FOREVER
        if(now<=h.heardAt+HeardMs)
#endif
            v.push_back(h);
    return v;
}
void Presence::look(const std::vector<Player>& known,bool relayUp,uint64_t now){
    if(!relayUp){m_.clear();return;}
    std::set<uint64_t> ids;
    for(const auto& p:known){ids.insert(p.id);
        auto& e=m_[p.id];e.id=p.id;
        if(p.evidence){e.lastAt=now;if(p.at[0]!=0||p.at[1]!=0||p.at[2]!=0)e.at=p.at;}
        else if(!e.lastAt&&(p.at[0]!=0||p.at[1]!=0||p.at[2]!=0)){e.at=p.at;}}   // heard of, never confirmed: counted when it is, not before
    for(auto it=m_.begin();it!=m_.end();)
#ifndef MUTANT_WORLDMULES_LEFT_STAYS
        if(!ids.count(it->first))it=m_.erase(it);else ++it;
#else
        ++it;
#endif
}
std::vector<Presence::Entry> Presence::present(uint64_t now) const {
    std::vector<Entry> v;
    for(const auto& [id,e]:m_)
#ifndef MUTANT_WORLDMULES_NO_GRACE
        if(e.lastAt&&now<=e.lastAt+GraceMs)
#else
        if(e.lastAt&&now<=e.lastAt)
#endif
            v.push_back(e);
    return v;
}
void Herd::set(uint64_t key,const Vec3& at,bool standing){auto& m=mules_[key];m.at=at;m.standing=standing;}
std::vector<enemies::Mule> Herd::mules() const {
    std::vector<enemies::Mule> out;
    for(const auto& [key,one]:mules_){
        enemies::Mule m;m.address=0x10000+key*0x1000;m.id=uint32_t(key);std::memcpy(m.uuid.data(),&key,8);
        m.state=one.standing?1:4;m.flags=one.standing?0:(uint32_t(enemies::Fainted)<<19);m.lod=2;m.position=one.at;m.rotation={1,0,0,0,1,0,0,0,1};
        out.push_back(m);}
    return out;
}
bool Herd::teleport(uint64_t key,const Vec3& to){auto it=mules_.find(key);if(it==mules_.end())return false;it->second.at=to;++teleports;return true;}
std::optional<Vec3> Herd::at(uint64_t key) const {auto it=mules_.find(key);if(it==mules_.end())return std::nullopt;return it->second.at;}
bool Herd::sleep(uint64_t key,bool a){auto it=mules_.find(key);if(it==mules_.end()||it->second.asleep==a)return false;it->second.asleep=a;a?++sleeps:++wakes;return true;}
bool Herd::asleep(uint64_t key) const {auto it=mules_.find(key);return it!=mules_.end()&&it->second.asleep;}
}
