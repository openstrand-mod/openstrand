#include "death_pose.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
namespace mod::deathpose {
namespace {
constexpr double HalfPi=1.57079632679489661923;
bool finiteTransform(const puppet::Transform& t){
    for(double x:t.position)if(!std::isfinite(x))return false;
    for(float x:t.rotation)if(!std::isfinite(x))return false;
    return true;
}
}
puppet::Transform laidProgress(const puppet::Transform& upright,double progress,double lift){
    double p=std::isfinite(progress)?std::clamp(progress,0.,1.):0.;
    double f=p*p;   // ease-in: slow initial lean accelerating into the fall
    puppet::Transform o=upright;
#ifndef MUTANT_DEATHPOSE_AXES
    double angle=HalfPi*f;
    float c=float(std::cos(angle)),s=float(std::sin(angle));
    for(int i=0;i<3;++i){
        float fwd=upright.rotation[3+i],up=upright.rotation[6+i];
        o.rotation[3+i]=c*fwd+s*up;
        o.rotation[6+i]=-s*fwd+c*up;
    }
#endif
#ifndef MUTANT_DEATHPOSE_LIFT
    o.position[2]+=lift*f;
#endif
    return o;
}
unsigned lyingControl(){
    static const unsigned k=[]{for(unsigned i=0;i<controls::BoolCount;++i)if(controls::BoolNames[i]&&!std::strcmp(controls::BoolNames[i],"Temporary_Bool0"))return i;return controls::BoolCount;}();
    return k;
}
bool privateDown(const others::Shown& v){
    const auto& s=v.render.state;
    return !v.visible&&v.connected&&!s.vehicle&&(s.flags&ds::Down)!=0;
}
Stage Tracker::stage(uint64_t id) const {
    auto it=states_.find(id);return it==states_.end()?Stage::Alive:it->second.stage;
}
std::map<uint64_t,Stage> Tracker::stages() const {
    std::map<uint64_t,Stage> out;
    for(const auto& [id,e]:states_)out[id]=e.stage;
    return out;
}
void Tracker::apply(const std::vector<others::Shown>& shown,bool show,bool poses,uint64_t nowMs,others::Plan& plan,const OnStage& onStage){
    std::set<uint64_t> present;
    for(const auto& v:shown)present.insert(v.id);
#ifndef MUTANT_DEATHPOSE_PRUNE
    for(auto it=states_.begin();it!=states_.end();)
        if(present.count(it->first))++it;else it=states_.erase(it);
#endif
    if(!show)return;
    const size_t n=std::min({shown.size(),plan.drives.size(),plan.wants.size()});
    auto setStage=[&](uint64_t id,Entry& e,Stage next){
        if(e.stage==next)return;
        e.stage=next;
        if(onStage)onStage(id,next);
    };
    for(size_t i=0;i<n;++i){
        const auto& v=shown[i];
        auto& d=plan.drives[i];
        auto& w=plan.wants[i];
        auto [it,fresh]=states_.try_emplace(v.id);
        auto& e=it->second;
        const auto& s=v.render.state;
        const auto upright=puppet::fromState(s.position,s.yaw);
        if(!v.visible){
#ifndef MUTANT_DEATHPOSE_PRIVATE
            const bool dying=privateDown(v);
#else
            const bool dying=false;
#endif
            const bool seenRecently=e.hasSeen&&nowMs>=e.seenAt&&nowMs-e.seenAt<=SeenRecentMs;
            if(dying&&(e.stage==Stage::Alive||e.stage==Stage::Respawning)&&seenRecently){
                // Dying in his own event: the collapse starts where he fell, not in the Seam.
                const double dx=upright.position[0]-e.seen.position[0],dy=upright.position[1]-e.seen.position[1];
#ifndef MUTANT_DEATHPOSE_PRIVATE_ANCHOR
                e.anchor=std::hypot(dx,dy)<=NearMetres&&finiteTransform(upright)?upright:e.seen;
#else
                (void)dx;(void)dy;e.anchor=upright;
#endif
                e.hasAnchor=true;e.since=nowMs;++collapses_;
                setStage(v.id,e,Stage::Collapsing);
            }else if(!(dying&&(e.stage==Stage::Collapsing||e.stage==Stage::Lying))){
                if(e.stage==Stage::Collapsing||e.stage==Stage::Lying){
                    // Alive again inside his own event (the respawn cutscene): respawning, hidden until he is seen.
                    // The link lost while dead: hidden dead.
                    const bool back=v.connected&&(s.flags&ds::Down)==0;
                    e.since=nowMs;setStage(v.id,e,back?Stage::Respawning:Stage::HiddenDead);
                }
                continue;
            }
        }
        const bool down=!v.visible||(!s.vehicle&&(s.flags&ds::Down)!=0);   // invisible here: only a private-room death
        if(!down&&finiteTransform(upright)){e.seen=upright;e.seenAt=nowMs;e.hasSeen=true;}
        if(down){
            if(fresh){
#ifndef MUTANT_DEATHPOSE_FIRST_LYING
                e.anchor=upright;e.hasAnchor=true;e.since=nowMs;
                setStage(v.id,e,Stage::Lying);
#else
                e.anchor=upright;e.hasAnchor=true;e.since=nowMs;++collapses_;
                setStage(v.id,e,Stage::Collapsing);
#endif
            }else if(e.stage==Stage::Alive||e.stage==Stage::Respawning){
                e.anchor=upright;e.hasAnchor=true;e.since=nowMs;++collapses_;
                setStage(v.id,e,Stage::Collapsing);
            }else if(e.stage==Stage::HiddenDead){
                if(!e.hasAnchor||!finiteTransform(e.anchor)){e.anchor=upright;e.hasAnchor=true;}
                e.since=nowMs;setStage(v.id,e,Stage::Lying);
            }else if(e.stage==Stage::Collapsing){
                uint64_t elapsed=nowMs>=e.since?nowMs-e.since:0;
#ifndef MUTANT_DEATHPOSE_STAY_COLLAPSING
                if(elapsed>=CollapseMs)setStage(v.id,e,Stage::Lying);
#endif
            }
            const auto& base=(e.hasAnchor&&finiteTransform(e.anchor))?
#ifndef MUTANT_DEATHPOSE_ANCHOR
                e.anchor
#else
                upright
#endif
                :upright;
            d.shown=true;d.mirror=false;d.speed=0;
            if(e.stage==Stage::Collapsing){
                uint64_t elapsed=nowMs>=e.since?nowMs-e.since:0;
                double p=elapsed<=CollapseDelayMs?0.:double(elapsed-CollapseDelayMs)/double(CollapseMs-CollapseDelayMs);
                d.goal=laidProgress(base,p);
#ifndef MUTANT_DEATHPOSE_POSES_OFF
                if(poses)
#endif
                {
#ifndef MUTANT_DEATHPOSE_COLLAPSE_BIT
                    d.actions=puppet::DeadPoseBit|puppet::DeadCollapseBit;
#else
                    d.actions=puppet::DeadPoseBit;
#endif
                }
#ifndef MUTANT_DEATHPOSE_POSES_OFF
                else d.actions&=puppet::FlagCrouchBit;
#endif
            }else{
                d.goal=puppet::laidDown(base);
#ifndef MUTANT_DEATHPOSE_POSES_OFF
                d.actions=poses?puppet::DeadPoseBit:(d.actions&puppet::FlagCrouchBit);
#else
                d.actions=puppet::DeadPoseBit;
#endif
            }
            w.goal=&d.goal;w.speed=0;w.actions=d.actions;w.sample=nullptr;w.fresh=false;
            e.residue=true;
        }else{
            if(e.stage==Stage::Collapsing||e.stage==Stage::Lying){
                e.since=nowMs;
#ifndef MUTANT_DEATHPOSE_RESPAWN_HIDE
                setStage(v.id,e,Stage::Respawning);
#else
                ++respawns_;setStage(v.id,e,Stage::Alive);
#endif
            }else if(e.stage==Stage::HiddenDead){
                uint64_t hidden=nowMs>=e.since?nowMs-e.since:0;
#ifndef MUTANT_DEATHPOSE_RESPAWN_HIDE
                if(hidden>=RespawnHideMs){++respawns_;setStage(v.id,e,Stage::Alive);}
                else setStage(v.id,e,Stage::Respawning);
#else
                (void)hidden;++respawns_;setStage(v.id,e,Stage::Alive);
#endif
            }else if(e.stage==Stage::Respawning){
                uint64_t hidden=nowMs>=e.since?nowMs-e.since:0;
#ifndef MUTANT_DEATHPOSE_RESPAWN_SHOW
                if(hidden>=RespawnHideMs){++respawns_;setStage(v.id,e,Stage::Alive);}
#else
                (void)hidden;
#endif
            }
            // Back alive: the dead state's Temporary_Bool0 left held on his own porter is not mirrored onto the body.
            if(e.stage==Stage::Alive&&e.residue&&i<plan.samples.size()&&plan.samples[i]){
                auto& a=*plan.samples[i];const unsigned k=lyingControl();
                if(k<controls::BoolCount&&controls::bit(a.held,k)){
#ifndef MUTANT_DEATHPOSE_RESIDUE
                    a.held[k/8]&=uint8_t(~(1u<<(k%8)));a.rose[k/8]&=uint8_t(~(1u<<(k%8)));
#endif
                }else e.residue=false;   // his own game cleared it: mirrored as sent from now on
            }
            if(e.stage==Stage::Respawning){
                d.shown=false;w.goal=nullptr;w.sample=nullptr;w.fresh=false;w.speed=0;w.actions=0;
            }
        }
    }
}
}
