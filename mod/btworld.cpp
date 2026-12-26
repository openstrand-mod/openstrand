#include "btworld.h"
#include "../core/core.h"
#include <algorithm>
#include <cmath>
#include <map>
namespace mod::btworld {
uint64_t gazerKey(const std::array<uint8_t,16>& uuid){return bt_identity::memberKey(uuid);}
std::vector<Pick> select(const std::vector<Look>& looks,const std::optional<Vec3>& porter,const std::set<uint64_t>& tracked,bool on,bool areaActive,
                         const std::optional<double>& otherM,const std::vector<worldmules::Heard>& remote,uint64_t self){
    std::vector<Pick> out;
#ifndef MUTANT_BTWORLD_ALONE
    const double near=tracked.empty()?OtherM:OtherKeepM;
    if(!on||!areaActive||!porter||!otherM||!(*otherM<=near))return out;   // alone, or nobody near, or no BT area: every gazer stays native
#else
    if(!on||!porter)return out;
    (void)otherM;(void)areaActive;
#endif
    std::map<uint64_t,int> seen;   // a key twice in one look: neither is followed
    for(const auto& l:looks)++seen[gazerKey(l.g.uuid)];
    auto dist=[&](const Vec3& a){return std::sqrt(std::pow(a[0]-(*porter)[0],2)+std::pow(a[1]-(*porter)[1],2)+std::pow(a[2]-(*porter)[2],2));};
    for(size_t i=0;i<looks.size();++i){const auto& l=looks[i];
        const uint64_t key=gazerKey(l.g.uuid);
        if(!key||seen[key]!=1)continue;
#ifndef MUTANT_BTWORLD_DEAD
        if(!live(l))continue;                                                 // destroyed: group_enemies' gazer-dead events own it
#endif
#ifndef MUTANT_BTWORLD_NO_BODY
        if(l.g.lod!=LodRealized||!l.entity)continue;                          // no body (far, not realized): nothing to place or animate
#endif
        if(!std::isfinite(l.at[0])||!std::isfinite(l.at[1])||!std::isfinite(l.at[2]))continue;
        const double d=dist(l.at);
#ifndef MUTANT_BTWORLD_NO_KEEP
        const double reach=tracked.count(key)?KeepM:TrackM;
#else
        const double reach=TrackM;
#endif
        if(!(d<=reach))continue;
        Pick p;p.key=key;p.index=i;p.metres=d;out.push_back(p);}
    for(const auto& h:remote){   // another game's gazer, said near this porter: its copy here is wherever its own place put it
#ifndef MUTANT_BTWORLD_REMOTE_SELF
        if(!h.player||h.player==self)continue;
#endif
        if(!(dist(h.at)<=(tracked.count(h.key)?KeepM:TrackM)))continue;
        bool have=false;for(const auto& p:out)if(p.key==h.key){have=true;break;}
        if(have||seen[h.key]!=1)continue;
        for(size_t i=0;i<looks.size();++i){if(gazerKey(looks[i].g.uuid)!=h.key)continue;
            if(!live(looks[i]))break;
            Pick p;p.key=h.key;p.index=i;p.metres=dist(h.at);p.remote=true;p.player=h.player;p.epoch=h.epoch;p.at=h.at;out.push_back(p);break;}}
    auto rank=[&](const Pick& p){
#ifndef MUTANT_BTWORLD_CHURN
        return p.metres-(tracked.count(p.key)?KeptBonusM:0);
#else
        return p.metres;
#endif
    };
    std::sort(out.begin(),out.end(),[&](const Pick& a,const Pick& b){const double x=rank(a),y=rank(b);return x!=y?x<y:a.key<b.key;});
#ifndef MUTANT_BTWORLD_NO_CAP
    if(out.size()>MembersMax)out.resize(MembersMax);
#endif
    return out;
}
void Speeds::note(uint64_t player,const Vec3& at,uint64_t now){
    auto& s=m_[player];
    if(!s.at_t){s.at=at;s.at_t=now;return;}
    if(now<s.at_t+SampleMs)return;
    const double d=std::hypot(at[0]-s.at[0],at[1]-s.at[1]),dt=double(now-s.at_t)/1000.0;
#ifndef MUTANT_BTWORLD_TELEPORT
    s.speed=(d>TeleportM||dt>3)?0:std::min(SpeedMax,d/dt);
#else
    s.speed=std::min(SpeedMax,d/dt);
#endif
    s.speedAt=now;s.at=at;s.at_t=now;
}
double Speeds::of(uint64_t player,uint64_t now) const {
    const auto it=m_.find(player);if(it==m_.end())return 0;
#ifndef MUTANT_BTWORLD_SPEED_STALE
    if(now>it->second.speedAt+StaleMs)return 0;
#endif
    return it->second.speed;
}
bt_authority::Observation observationOf(uint64_t player,const Vec3& at,double speed,uint16_t flags,bool able){
    bt_authority::Observation o;o.player=player;o.place=at;o.speed=std::isfinite(speed)?std::clamp(speed,0.0,double(SpeedMax)):0;
    o.crouched=(flags&ds::Crouch)!=0;o.inVehicle=(flags&ds::Vehicle)!=0;
#ifndef MUTANT_BTWORLD_BREATH
    o.breathHeld=(flags&ds::Quiet)!=0;
#endif
#ifndef MUTANT_BTWORLD_CAUGHT
    // The presence flag says he is being caught, not by which BT: he cannot be stalked meanwhile, and no gazer is pinned to
    // him (bt_authority.h's grab pin is for the BT that holds him; a gazer holds nobody, its hands do).
    if(flags&ds::Caught)able=false;
#endif
    o.able=able;   // odradekScanning: unknown here, false
    return o;
}
std::vector<enemies::Mule> asMules(const std::vector<Look>& looks){
    std::vector<enemies::Mule> v;
    for(const auto& l:looks){enemies::Mule m;m.address=l.g.address;m.id=0;m.uuid=l.g.uuid;m.position=l.at;v.push_back(m);}
    return v;
}
float drop(float before,float after){
    if(!std::isfinite(before)||!std::isfinite(after))return 0;
    const float d=before-after;
    return d>=DropMin?std::min(d,100000.0f):0;
}
float lowered(float life,float amount){
    if(!std::isfinite(life)||!std::isfinite(amount)||amount<=0)return life;
    return std::max(0.0f,life-amount);
}
}
