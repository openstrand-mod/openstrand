#include "double.h"
#include "image.h"
#include "gamelayout.h"
#include <atomic>
#include "controls.h"
#include "codepins.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
#include <array>
#include <cmath>
#include <iomanip>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <vector>
namespace mod::puppet {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
bool usable(const Pose& p){if(!p.available||!p.coherent)return false;for(auto x:p.position)if(!std::isfinite(x))return false;for(auto x:p.rotation)if(!std::isfinite(x))return false;return true;}
double distance(const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(unsigned i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);}
bool atTarget(const Pose& p,const Transform& t){return usable(p)&&distance(p.position,t.position)<.05;}
bool parked(uint64_t f){return (f&FlagSleeping)&&!(f&FlagVisible);}
bool driven(uint64_t f){return (f&FlagVisible)&&!(f&FlagSleeping);}
bool q(const discovery::Sampler& s,uint64_t address,uint64_t& value){return address&&address<0x800000000000ULL&&s.read(address,&value,8);}
constexpr unsigned MaxChildren=64;
}
uint64_t readFlags(const discovery::Sampler& s,uint64_t e){uint64_t f=0;require(q(s,e+FlagsOffset,f),"double flags unreadable");return f;}
uint32_t readActions(const discovery::Sampler& s,uint64_t e,uint64_t animator,ActionCache& c){
    uint32_t components=0;uint64_t list=0,manager=0;
    // The manager found last time, if it is still this entity's (2 reads instead of a walk over every component).
    if(c.manager&&c.entity==e){uint64_t v=0,owner=0;if(q(s,c.manager,v)&&v==animator&&q(s,c.manager+game::EntityComponent::Owner,owner)&&owner==e)manager=c.manager;}
    if(!manager&&(!s.read(e+game::Entity::ComponentCount,&components,4)||components>4096||!q(s,e+game::Entity::Components,list)))return 0;
    for(uint32_t i=0;i<components&&!manager;++i){uint64_t m=0,v=0,owner=0;
#ifndef MUTANT_DOUBLE_ACTION_OWNER
        if(q(s,list+8*i,m)&&q(s,m,v)&&v==animator&&q(s,m+game::EntityComponent::Owner,owner)&&owner==e)manager=m;
#else
        if(q(s,list+8*i,m)&&q(s,m,v)&&v==animator)manager=m;
#endif
    }
    uint32_t count=0;uint64_t slots=0;
    if(!manager||!s.read(manager+0x50,&count,4)||!count||count>4096||!q(s,manager+0x58,slots))return 0;
    if(c.manager!=manager||c.count!=count||c.entity!=e){
        c=ActionCache{};c.manager=manager;c.count=count;c.entity=e;
        for(uint32_t i=0;i<count;++i){
            uint64_t name=0;char text[24]{};if(!q(s,slots+48ull*i,name)||!s.read(name,text,sizeof text-1))continue;
            for(unsigned k=0;k<7;++k)if(!std::strcmp(text,ActionNames[k]))c.index[k]=int(i);
        }
    }
    uint32_t out=0;
    for(unsigned k=0;k<7;++k){uint8_t b=0;if(c.index[k]>=0&&s.read(slots+48ull*unsigned(c.index[k])+0x20,&b,1)&&b)out|=ActionBits[k];}
    return out;
}
std::optional<float> readFloatVariable(const discovery::Sampler& s,uint64_t e,uint64_t animator,const char* want,FloatVariable& c){
    uint32_t components=0;uint64_t list=0,manager=0;
    if(c.manager&&c.entity==e){uint64_t v=0,owner=0;if(q(s,c.manager,v)&&v==animator&&q(s,c.manager+game::EntityComponent::Owner,owner)&&owner==e)manager=c.manager;}
    if(!manager&&(!s.read(e+game::Entity::ComponentCount,&components,4)||components>4096||!q(s,e+game::Entity::Components,list)))return std::nullopt;
    for(uint32_t i=0;i<components&&!manager;++i){uint64_t m=0,v=0,owner=0;
        if(q(s,list+8*i,m)&&q(s,m,v)&&v==animator&&q(s,m+game::EntityComponent::Owner,owner)&&owner==e)manager=m;}
    uint32_t count=0;uint64_t slots=0;
    if(!manager||!s.read(manager+0x50,&count,4)||!count||count>4096||!q(s,manager+0x58,slots))return std::nullopt;
    if(c.manager!=manager||c.count!=count||c.entity!=e){
        c=FloatVariable{};c.manager=manager;c.count=count;c.entity=e;
        for(uint32_t i=0;i<count;++i){uint64_t name=0;char text[32]{};
            if(q(s,slots+48ull*i,name)&&s.read(name,text,sizeof text-1)&&!std::strcmp(text,want)){c.index=int(i);break;}}
    }
    float v=0;
    if(c.index<0||!s.read(slots+48ull*unsigned(c.index)+0x20,&v,4)||!std::isfinite(v))return std::nullopt;
    return v;
}
uint64_t findDouble(const discovery::Sampler& s,uint64_t player,uint64_t cameraVtable,uint64_t doubleVtable){
    // Visits the children of parent; false when a link is unreadable, a child disowns its parent or the list is too long.
    auto children=[&s](uint64_t parent,auto&& visit){
        uint64_t c=0;if(!q(s,parent+FirstChildOffset,c))return false;
        for(unsigned n=0;c;++n){
            uint64_t back=0;if(n>=MaxChildren||!q(s,c+ParentOffset,back))return false;
#ifndef MUTANT_DOUBLE_FIND_PARENT
            if(back!=parent)return false;
#endif
            visit(c);if(!q(s,c+NextSiblingOffset,c))return false;
        }
        return true;
    };
    uint64_t found=0;unsigned count=0;bool ok=true;
    ok&=children(player,[&](uint64_t camera){
        uint64_t vt=0;if(!q(s,camera,vt)||vt!=cameraVtable)return;
        ok&=children(camera,[&](uint64_t e){uint64_t v=0;if(q(s,e,v)&&v==doubleVtable){++count;if(!found)found=e;}});
    });
#ifdef MUTANT_DOUBLE_FIND_UNIQUE
    count=std::min(count,1u);
#endif
    return ok&&count==1?found:0;
}
float vehicleAnimationType(uint32_t kind){return kind==ds::Motorbike?0.f:kind==ds::Truck?1.f:kind==ds::Car?3.f:-1.f;}
Transform fromState(const std::array<double,3>& p,double yaw){
    require(std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2])&&std::isfinite(yaw),"double target not finite");
    float c=float(std::cos(yaw)),n=float(std::sin(yaw));
    return {{p[0],p[2],p[1]},{c,-n,0,n,c,0,0,0,1}};
}
bool Double::gameUsesDouble(uint64_t porter){
    if(stage_==Stage::Yielded)return true;
    if(stage_==Stage::Driving||!porter||!api_.find||!api_.flags)return false;
    auto d=api_.find(porter);
#ifndef MUTANT_DOUBLE_PRIVATE_ROOM
    return d&&!parked(api_.flags(d));
#else
    return false;
#endif
}
const char* Double::name() const {
    switch(stage_){case Stage::Off:return "off";case Stage::Parked:return "parked";case Stage::Driving:return "driving";case Stage::Hidden:return "hidden";case Stage::Yielded:return "yielded";default:return "failed";}
}
void Double::note(const char* event,uint64_t flags,const Pose& p){
    if(std::strstr(event,"unconfirmed")||!std::strcmp(event,"failed")||!std::strcmp(event,"forced_failure"))failWhy_=event;   // what a failure says (a later release row does not replace it)
    std::ostringstream o;o<<std::setprecision(17)<<"DOUBLE {\"event\":\""<<event<<"\",\"double\":\"0x"<<std::hex<<double_<<"\",\"player\":\"0x"<<player_<<"\",\"flags\":\"0x"<<flags<<std::dec<<"\",\"readback\":";
    if(usable(p))o<<"["<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<"]";else o<<"null";
    o<<",\"placed\":["<<placed_.position[0]<<","<<placed_.position[1]<<","<<placed_.position[2]<<"]}\n";record_(o.str());
}
void Double::checkLocal(const Anchor& before){
    auto after=api_.local();
#ifndef MUTANT_DOUBLE_LOCAL
    require(after.entity==before.entity&&usable(after.pose)&&distance(before.pose.position,after.pose.position)<.10,"double altered the local player");
#endif
}
// The original network instance goes back before anything else is handed to the game. An entity that is gone
// (world change) takes the borrowed instance with it, so there is nothing to restore.
// Everything borrowed goes back before the double is handed to the game: the mover's resting target (the game never
// sets it itself, so a stale target would pull its double to the partner's last position), the animation network
// and the floor effects.
void Double::restoreNetwork(){
#ifndef MUTANT_DOUBLE_YIELD_ANCHOR
    if(double_)api_.anchor(double_,parked_);
#endif
#ifndef MUTANT_DOUBLE_NETWORK
    if(original_&&api_.downgrade)api_.downgrade(double_,original_);
#endif
    original_=0;
#ifndef MUTANT_DOUBLE_EFFECTS
    if(hidEffects_&&api_.effects)api_.effects(double_,true);
#endif
    hidEffects_=false;
}
void Double::guardOff(){
#ifndef MUTANT_DOUBLE_GUARD_STAYS
    if(api_.guard)api_.guard(0);
#endif
}
void Double::forget(const char* why){guardOff();note(why,0,{});original_=0;hidEffects_=false;mirrored_=false;double_=player_=0;stage_=Stage::Parked;}
// The partner's own controls go in after animate (they win); leaving the mirror, its controls are cleared before animate
// so a pose animate starts in the same tick (death, the drag) is not undone.
void Double::animateAll(){
#ifndef MUTANT_DOUBLE_MIRROR_ORDER
    if(!mirror_)clearMirror();
#endif
    api_.animate(double_,speed_,flags_);
    if(mirror_&&api_.mirror){api_.mirror(double_,mirror_,fresh_);mirrored_=true;fresh_=false;}
#ifdef MUTANT_DOUBLE_MIRROR_ORDER
    if(!mirror_)clearMirror();
#endif
}
void Double::clearMirror(){
#ifndef MUTANT_DOUBLE_MIRROR_CLEAR
    if(mirrored_&&double_&&api_.mirror)api_.mirror(double_,nullptr,false);
#endif
    mirrored_=false;
}
void Double::acquire(const Anchor& source,const Transform& target){
    auto d=api_.find(source.entity);if(!d)return;
    auto f=api_.flags(d);
#ifndef MUTANT_DOUBLE_PARKED
    if(!parked(f))return; // in use by the game (or not yet parked); never take it
#endif
    auto rest=api_.read(d);if(!usable(rest))return;
    player_=source.entity;double_=d;parkedFlags_=f;parked_=transform(rest);placed_=target;
#ifndef MUTANT_DOUBLE_ANCHOR
    api_.anchor(d,target);
#endif
    // Record the floor effects' parked state before showing the double (showing it propagates to them a frame later).
    if(api_.effects){api_.effects(d,false);hidEffects_=true;}
#if !defined(MUTANT_DOUBLE_GUARD)&&!defined(MUTANT_DOUBLE_GUARD_LATE)
    if(api_.guard)api_.guard(d);
#endif
    api_.place(d,target);api_.visible(d,true);api_.sleep(d,false);
#ifdef MUTANT_DOUBLE_GUARD_LATE
    if(api_.guard)api_.guard(d);
#endif
#ifndef MUTANT_DOUBLE_PARTS_ACQUIRE
    if(api_.parts)api_.parts(d,true);
#endif
    // Optional: a refused upgrade leaves the double as it was (identity and layout checks run before any write).
    if(walk_&&api_.upgrade){try{original_=api_.upgrade(d,source.entity);}catch(const std::exception&){original_=0;note("walk_unavailable",0,{});}}
    animateAll();
    auto after=api_.flags(d);auto p=api_.read(d);checkLocal(source);
#ifndef MUTANT_DOUBLE_READBACK
    if(!driven(after)||!atTarget(p,target)){note("acquire_unconfirmed",after,p);release(source,true);stage_=Stage::Failed;return;}
#endif
    stage_=Stage::Driving;note("acquired",after,p);
}
void Double::drive(const Anchor& source,const Transform& target){
#ifndef MUTANT_DOUBLE_IDENTITY
    if(api_.find(source.entity)!=double_){forget("double_changed");return;}
#endif
    auto f=api_.flags(double_);auto p=api_.read(double_);
#ifndef MUTANT_DOUBLE_YIELD
    // Anything we did not do means the game is using its double: stop calling, wait until it parks it again.
    // During resume grace after Photo Mode, a still-driven body whose mover has not yet stepped must not false-yield.
    // Followed between the ticks: the game may not have drawn the last frame's target yet, so the one before it is ours too.
#ifndef MUTANT_DOUBLE_FOLLOW_LAG
    const bool ours=atTarget(p,placed_)||(followed_&&atTarget(p,followedFrom_));
#else
    const bool ours=atTarget(p,placed_);
#endif
    followed_=false;
#ifndef MUTANT_DOUBLE_GRACE
    if(!driven(f)||(!grace_&&!ours)){restoreNetwork();mirrored_=false;stage_=Stage::Yielded;note("yielded",f,p);return;}
#else
    if(!driven(f)||!atTarget(p,placed_)){restoreNetwork();mirrored_=false;stage_=Stage::Yielded;note("yielded",f,p);return;}
#endif
#endif
    // Only the mover target changes: the game moves the double on its next frame. SetWorldTransform here would
    // mark it teleported every tick, which restarts its animation (live u4: frozen mid-stride). The next tick's
    // check above confirms the move happened.
    placed_=target;
#ifndef MUTANT_DOUBLE_ANCHOR
    api_.anchor(double_,target);
#else
    api_.place(double_,target);
#endif
    animateAll();
    if(api_.steer&&(flags_&VehicleMask))api_.steer(double_,float(steer_));
    if(hidEffects_)api_.effects(double_,false);   // keep them hidden as the show propagates
    checkLocal(source);
}
bool Double::follow(const Transform& target){
    if(stage_!=Stage::Driving||!double_)return false;
#ifndef MUTANT_DOUBLE_FOLLOW_FLAGS
    if(!driven(api_.flags(double_)))return false;   // the game's again: the next tick yields
#endif
    followedFrom_=placed_;followed_=true;placed_=target;api_.anchor(double_,target);return true;
}
void Double::release(const Anchor& source,bool force){
    if(api_.find(source.entity)!=double_){forget("double_changed");return;}
    auto f=api_.flags(double_);
    // force: our own acquire half-applied, so the flags are ours to put back whatever they show.
    if(!force&&!driven(f)){restoreNetwork();forget("released_by_game");return;}
    clearMirror();
    restoreNetwork();
#ifndef MUTANT_DOUBLE_STILL
    api_.animate(double_,0,0);   // back to the standing state the game left it in
#endif
    api_.anchor(double_,parked_);api_.place(double_,parked_);api_.visible(double_,false);api_.sleep(double_,true);
#ifndef MUTANT_DOUBLE_PARTS_RELEASE
    if(api_.parts)api_.parts(double_,false);
#endif
    auto after=api_.flags(double_);auto p=api_.read(double_);checkLocal(source);placed_=parked_;followed_=false;
    note(parked(after)&&atTarget(p,parked_)?"released":"release_unconfirmed",after,p);
    stage_=parked(after)?Stage::Parked:Stage::Failed;if(stage_==Stage::Parked)double_=player_=0;
}
// Hidden: still borrowed (network, effects, mover), asleep and invisible where the partner was last seen.
void Double::hide(const Anchor& source){
    clearMirror();api_.animate(double_,0,0);api_.visible(double_,false);api_.sleep(double_,true);
#ifndef MUTANT_DOUBLE_PARTS_HIDDEN
    if(api_.parts)api_.parts(double_,false);
#endif
    auto after=api_.flags(double_);checkLocal(source);
    if(!parked(after)){note("hide_unconfirmed",after,{});release(source,true);return;}
    stage_=Stage::Hidden;note("hidden",after,{});
}
// A made body nobody drives yet: its own parts stay hidden with it. Never touches a body the game is using.
void Double::hideParked(const Anchor& source){
#ifndef MUTANT_DOUBLE_PARTS_PARKED
    if(!api_.parts)return;
    auto d=api_.find(source.entity);if(!d)return;
#ifndef MUTANT_DOUBLE_PARTS_ANY
    if(!parked(api_.flags(d)))return;
#endif
    api_.parts(d,false);
#else
    (void)source;
#endif
}
// While hidden the double looks parked to the game. If the game takes it (private room) or it changes, give it up.
bool Double::stillOurs(const Anchor& source){
#ifndef MUTANT_DOUBLE_IDENTITY
    if(api_.find(source.entity)!=double_){forget("double_changed");return false;}
#endif
#ifndef MUTANT_DOUBLE_HIDDEN_YIELD
    auto f=api_.flags(double_);
    if(!parked(f)){restoreNetwork();mirrored_=false;stage_=Stage::Yielded;note("yielded",f,api_.read(double_));return false;}
#endif
    return true;
}
void Double::reveal(const Anchor& source,const Transform& target){
    placed_=target;api_.anchor(double_,target);api_.place(double_,target);api_.visible(double_,true);api_.sleep(double_,false);
#ifndef MUTANT_DOUBLE_PARTS_REVEAL
    if(api_.parts)api_.parts(double_,true);
#endif
    animateAll();
    if(api_.steer&&(flags_&VehicleMask))api_.steer(double_,float(steer_));
    if(hidEffects_)api_.effects(double_,false);
    auto after=api_.flags(double_);auto p=api_.read(double_);checkLocal(source);
    if(!driven(after)||!atTarget(p,target)){note("reveal_unconfirmed",after,p);release(source,true);stage_=Stage::Failed;return;}
    stage_=Stage::Driving;note("shown",after,p);
}
void Double::tick(bool permitted,const Transform* target,double speed,uint32_t flags,bool hold){
    if(stage_==Stage::Off)return;
#ifndef MUTANT_DOUBLE_ACTION_MASK
    flags_=flags&ReplayedActions;
#else
    flags_=flags;
#endif
    // Speed comes from position differences and is noisy tick to tick; the double takes it as is on acquire and
    // follows it smoothly after that (about 0.1 s at 20 Hz), so its walk does not stutter.
    double measured=std::isfinite(speed)&&speed>0?std::min(speed,20.):0;
#ifndef MUTANT_DOUBLE_SMOOTH
    speed_=stage_==Stage::Driving?.6*speed_+.4*measured:measured;
#else
    speed_=measured;
#endif
#ifndef MUTANT_DOUBLE_PERMISSION
    if(!permitted)return;
#endif
    try {
        auto source=api_.local();
        if(source.entity)lastPorter_=source.entity;
        // A failed placement waits for its retry, with the porter it failed in (a new porter is a new world: at once).
        if(stage_==Stage::Failed){recover(source);return;}
#ifndef MUTANT_DOUBLE_WORLD
        // No porter, or a new porter entity, means a reload: the old double may be gone, so never touch it again.
        if(double_&&(!source.entity||source.entity!=player_)){forget("world_changed");return;}
#endif
        // Same porter but this pose read failed (torn read, transition): skip the tick and keep everything as it is.
#ifndef MUTANT_DOUBLE_TRANSIENT
        if(!source.entity||!usable(source.pose))return;
#else
        if(!source.entity)return;
#endif
        if(forceFail_&&target&&stage_!=Stage::Yielded){   // lab: the placement fails as if its readback did not confirm
            --forceFail_;note("forced_failure",0,{});if(double_)release(source,true);stage_=Stage::Failed;enterFailed(source.entity);guardOff();return;}
        switch(stage_){
        case Stage::Parked:guardOff();if(target)acquire(source,*target);else hideParked(source);break;
        case Stage::Driving:
#ifndef MUTANT_DOUBLE_RELEASE
            if(!target){
#ifndef MUTANT_DOUBLE_HOLD
                if(hold&&driven(api_.flags(double_))&&api_.find(source.entity)==double_){hide(source);break;}
#endif
                release(source,false);break;}
#else
            if(!target)break;
#endif
            drive(source,*target);break;
        case Stage::Hidden:
            if(!stillOurs(source))break;
            if(target){reveal(source,*target);break;}
            if(!hold)release(source,true);
#ifndef MUTANT_DOUBLE_PARTS_HIDDEN
            else if(api_.parts)api_.parts(double_,false);
#endif
            break;
        case Stage::Yielded:
            if(api_.find(source.entity)==double_&&parked(api_.flags(double_))){note("returned_by_game",parkedFlags_,{});double_=player_=0;stage_=Stage::Parked;}
            break;
        default:break;
        }
#ifndef MUTANT_DOUBLE_GUARD_YIELD
        if(stage_==Stage::Yielded||stage_==Stage::Failed)guardOff();   // the game's again: its scenes show his cargo on it
#endif
        if(stage_==Stage::Failed&&!failNoted_)enterFailed(source.entity);
        else if(stage_==Stage::Driving&&wasFailed_){
            wasFailed_=false;retry_.recovered();
            if(say_)say_("BODY placement works again: a body that failed to be placed is shown\n");}
    } catch(...) {stage_=Stage::Failed;guardOff();note("failed",0,{});failNoted_=false;enterFailed(lastPorter_);throw;}
}
// A placement that failed: said once with its wait. Never touches the double.
void Double::enterFailed(uint64_t porter){
    failNoted_=true;wasFailed_=true;failedIn_=porter;++failed_;
#ifndef MUTANT_DOUBLE_RETRY_NEVER
    retry_.failed();
#endif
    if(say_){std::ostringstream o;o<<"BODY placement failed ("<<failWhy_<<"); trying again in "<<retry_.nextWaitSeconds()<<" s\n";say_(o.str());}
}
// Failed: waits (played ticks only), then goes back to Parked when the double reads back parked, so the next acquire tries
// again. A double the game has taken (not parked) is Yielded instead, and one that is not ours any more is forgotten.
void Double::recover(const Anchor& source){
    if(!source.entity||!usable(source.pose))return;   // a load or a torn read: the wait does not run
    if(!failNoted_)enterFailed(source.entity);
#ifndef MUTANT_DOUBLE_RETRY_WORLD
    if(source.entity!=failedIn_){   // a new world: the old double went with it, the new one is asked at once
        retry_.reset();forget("failed_new_world");failNoted_=false;
        if(say_)say_("BODY placement: a new world, trying again at once\n");
        return;}
#endif
#ifndef MUTANT_DOUBLE_RETRY_NEVER
    if(!retry_.tick())return;
#else
    return;
#endif
    if(double_){
        if(api_.find(source.entity)!=double_){forget("failed_double_changed");failNoted_=false;return;}
        auto f=api_.flags(double_);
#ifndef MUTANT_DOUBLE_RETRY_YIELDED
        if(!parked(f)){restoreNetwork();mirrored_=false;stage_=Stage::Yielded;failNoted_=false;note("failed_double_in_use",f,api_.read(double_));return;}
#endif
        double_=player_=0;
    }
    stage_=Stage::Parked;failNoted_=false;note("failed_retry",0,{});
}
void OwnParts::hide(uint64_t body){
#ifndef MUTANT_OWNBODY_PARTS_BODY
    if(body!=body_){body_=body;held_.clear();}
#else
    body_=body;
#endif
#ifdef MUTANT_OWNBODY_PARTS_FROZEN
    held_.clear();
#endif
    if(held_.empty())for(const auto& p:api_.list(body))held_.push_back({p});
    for(auto& h:held_){
#ifndef MUTANT_OWNBODY_PARTS_SAME
        if(!api_.same(h.part))continue;
#endif
        auto f=api_.flags(h.part.entity);
        if(f&FlagVisible){api_.visible(h.part.entity,false);h.hid=true;}
        if(!(f&FlagSleeping)){api_.sleep(h.part.entity,true);h.slept=true;}
    }
}
void OwnParts::show(uint64_t body){
    if(body!=body_)return;
    for(auto& h:held_){
#ifndef MUTANT_OWNBODY_PARTS_SAME
        if(api_.same(h.part))
#endif
        {
#ifndef MUTANT_OWNBODY_PARTS_RESTORE
            if(h.slept)api_.sleep(h.part.entity,false);
            if(h.hid)api_.visible(h.part.entity,true);
#else
            api_.sleep(h.part.entity,false);api_.visible(h.part.entity,true);
#endif
        }
        h.hid=h.slept=false;
    }
}
std::vector<BodyPart> readOwnParts(const discovery::Sampler& s,uint64_t body,uint64_t armVtable,uint64_t floorVtable){
    constexpr unsigned MaxDepth=3;constexpr size_t MaxParts=64;
    std::vector<BodyPart> out;bool arm=false;
    std::function<bool(uint64_t,unsigned)> walk=[&](uint64_t parent,unsigned depth){
        uint64_t c=0;if(!q(s,parent+FirstChildOffset,c))return false;
        for(unsigned n=0;c;++n){
            uint64_t v=0,back=0;
            if(n>=MaxChildren||out.size()>=MaxParts||!q(s,c,v)||!q(s,c+ParentOffset,back)||back!=parent)return false;
#ifndef MUTANT_OWNBODY_PARTS_FLOOR
            if(depth||v!=floorVtable)
#endif
            {
                if(!depth&&v==armVtable)arm=true;
                out.push_back({c,v,parent});
                if(depth+1<MaxDepth&&!walk(c,depth+1))return false;
            }
            if(!q(s,c+NextSiblingOffset,c))return false;
        }
        return true;};
    if(!walk(body,0))return {};
#ifndef MUTANT_OWNBODY_PARTS_ARM
    if(!arm)return {};
#endif
    return out;
}
uint64_t OwnBody::tick(const Anchor& porter,bool event,bool mayMake,bool budget){
    heavy_=false;
#ifndef MUTANT_OWNBODY_EVENT
    // Record even an event during a load or while a body already exists: a lost body must wait after it too.
#ifdef MUTANT_OWNBODY_EVENT_EXISTING
    if(!body_)
#endif
    if(event){
        sincePlay_=0;
        if(!eventWait_){eventWait_=true;record_("BODY waiting: a game event or cutscene is on; the body is made after it\n");}
    }
#endif
    if(!porter.entity||!porter.pose.available)return 0;
#ifndef MUTANT_OWNBODY_WORLD
    if(porter.entity!=porter_){if(body_)record_("BODY world changed: a new body will be made\n");
#ifndef MUTANT_OWNBODY_WORLD_SETTLE
        if(porter_)sincePlay_=0;
#endif
        porter_=porter.entity;body_=0;undressed_=false;dressing_=false;redress_=false;redresses_=0;
#ifndef MUTANT_OWNBODY_WORLD_FAILURES
        failures_=0;retry_.reset();   // a new world: refusals of the last one say nothing about it
#endif
#ifndef MUTANT_OWNBODY_WAIT_WORLD
        // Each world waits for its own porter to be dressed (issue #10: the first world's count carried over, so after
        // the first mission the body was made at once on the loading screen, before anyone was dressed).
        waited_=0;stalled_=false;anyway_=false;
#endif
    }
#endif
#ifndef MUTANT_OWNBODY_ALIVE
    if(body_&&!api_.alive(body_)){record_("BODY lost: a new body will be made\n");body_=0;dressing_=false;redress_=false;}
#endif
    bool settling=false;
#ifndef MUTANT_OWNBODY_EVENT_SETTLE
    if(!event&&sincePlay_<EventSettleTicks){++sincePlay_;settling=true;}
#endif
    if(eventWait_&&!event&&!settling){eventWait_=false;record_("BODY the game event is over: the body can be made\n");}
    if(body_&&dressing_){
        // Made and parked, not dressed yet: dressed on a later tick (never in the creation's), not during a game event nor
        // before play has settled after one (the double may wear the event's clothes then), and only with the tick's budget.
        if(event||settling)return 0;
        // Not in the porter's private room clothes, naked or between two variants: the body would keep them (double.h).
        if(waitForSuit(porter.entity))return 0;
#ifndef MUTANT_OWNBODY_BUDGET
        if(!budget)return 0;
#endif
        heavy_=true;dressing_=false;
        return dress(porter.entity)?body_:0;
    }
    if(body_){
        // The boots copy wears a set only the porter's own streaming keeps loaded. An event can change his boots, and the game
        // then unloads the old set: drawing it or taking it off afterwards crashed all three games at the end of order 2's
        // delivery (2026-11-30). The copy comes off when the event starts and a new one is made once play has settled.
#ifndef MUTANT_OWNBODY_EVENT_BOOTS
        if(event){if(api_.dropBoots&&bootsOn_){bootsOn_=false;api_.dropBoots(body_);booted_=false;bootsTries_=0;bootsWait_=0;record_("BODY boots: off while a game event or cutscene is on\n");}return body_;}
#ifndef MUTANT_OWNBODY_EVENT_BOOTS_SETTLE
        if(settling)return body_;
#endif
#endif
        watchVariant(porter.entity);
        if(redress_&&budget){redress(porter.entity);if(!body_)return 0;}
        wearBoots(porter.entity,budget&&!heavy_);return body_;}
    if(exhausted()){
        // Given up for now: asked again after a growing wait of played ticks (not in a pause, a load or an event).
        if(event||settling)return 0;
#ifndef MUTANT_OWNBODY_RETRY
        if(!retry_.tick())return body_;
        failures_=MaxFailures-1;record_("BODY trying to make the body again\n");
#else
        return body_;
#endif
    }
#ifndef MUTANT_OWNBODY_EVENT
    // Never made or dressed during a game event or cutscene, and only after EventSettleTicks of play since one (the game
    // puts its double back into the porter's clothes first; the event's flag can drop for a tick between two scenes).
    if(event)return 0;
    if(settling)return 0;
#endif
    // A body that could not be dressed was removed (below): the resident double stands in until the game has dressed
    // the porter, then the body is made again. (A brand-new save: the porter wears a one-part set in the prologue.)
    // The removal is queued by the game; the next body waits RemakeSettleTicks so the two never overlap (issue #10:
    // made again 0.7 s after the removal, the game crashed in an Odradek arm's update 6 s later).
    if(undressed_){
#ifndef MUTANT_OWNBODY_REMAKE_SETTLE
        if(sinceRemoved_<RemakeSettleTicks){++sinceRemoved_;return 0;}
#endif
        if(!api_.ready||!api_.ready(porter.entity))return 0;
        undressed_=false;record_("BODY the porter is dressed now: making the body again\n");
    }
#ifndef MUTANT_OWNBODY_READY
    if(api_.ready&&!api_.ready(porter.entity)){
        if(waited_<ReadyWaitTicks){if(!waited_++)record_("BODY waiting: the game has not dressed the porter yet\n");return 0;}
#ifndef MUTANT_OWNBODY_DRESSABLE
        // Neither the porter nor the resident double is dressed: a body made now could not be dressed either and would be
        // removed at once. Keep waiting; the resident double stands in.
        if(api_.dressable&&!api_.dressable(porter.entity)){
            if(!stalled_){stalled_=true;record_("BODY waited long enough, but nothing is dressed to copy from yet: still waiting, the resident double stands in\n");}
            return 0;
        }
#endif
        if(!anyway_){anyway_=true;record_("BODY waited long enough; making the body anyway\n");}
    }
#endif
    if(!mayMake)return 0;
#ifndef MUTANT_OWNBODY_BUDGET
    if(!budget)return 0;
#endif
    auto resource=api_.resource(porter.entity);if(!resource)return 0;
    // Made 3 m in front of the porter (the placement tried live), then parked at once.
    auto t=transform(porter.pose);double l=std::hypot(t.rotation[3],t.rotation[4]);
    if(l>.5){t.position[0]+=3*t.rotation[3]/l;t.position[1]+=3*t.rotation[4]/l;}
    if(forced_){--forced_;body_=0;}else{body_=api_.create(resource,t);heavy_=true;}
    if(!body_){
        ++failures_;++refusals_;refused_=true;
        if(exhausted()){retry_.failed();std::ostringstream o;o<<"BODY creation refused; giving up for now, the resident double is used; trying again in "<<retry_.nextWaitSeconds()<<" s\n";record_(o.str());}
        else record_("BODY creation refused\n");
        return 0;}
    if(refused_){refused_=false;retry_.recovered();record_("BODY creation works again\n");}
    ++made_;variantWait_=0;redress_=false;
#ifndef MUTANT_OWNBODY_PARK
    api_.park(body_);   // created visible and awake: hidden at once, so it is never seen before it is dressed
#endif
    dressing_=true;
#ifdef MUTANT_OWNBODY_SPREAD
    dressing_=false;return dress(porter.entity)?body_:0;   // the mutant: dressed in the creation's tick, as before
#endif
    return 0;
}
bool OwnBody::dress(uint64_t porter){
#ifndef MUTANT_OWNBODY_DRESS
    if(api_.dress){
        if(api_.dress(body_))record_("BODY model components built\n");
#ifndef MUTANT_OWNBODY_BARE
        else{
            // Kept, it would be a body nobody can see with the gear and the name label floating on it.
            if(api_.dropBoots)api_.dropBoots(body_);api_.remove(body_);body_=0;undressed_=true;sinceRemoved_=0;
            record_("BODY model components could not be built: the body is removed, the resident double is used until the porter is dressed\n");
            return false;
        }
#else
        else record_("BODY model components could not be built\n");
#endif
    }
#endif
    std::ostringstream o;o<<"BODY own body 0x"<<std::hex<<body_<<" made and parked\n";record_(o.str());
    if(api_.variant){
        dressedIn_=api_.variant(porter);toldWorn_=dressedIn_?dressedIn_->worn:0xff;variantTicks_=0;
#ifndef MUTANT_OWNBODY_VARIANT_SILENT
        record_(bodyVariantRow(dressedIn_));
#endif
    }
    // The boots' first try waits a tick: the tick after this one is the caller's to give the body its animation network.
    booted_=false;bootsOn_=false;bootsTries_=0;
#ifndef MUTANT_OWNBODY_BOOTS_FIRST
    bootsWait_=1;
#else
    bootsWait_=0;wearBoots(porter,true);
#endif
    (void)porter;
    return true;
}
void OwnBody::watchVariant(uint64_t porter){
    if(!api_.variant||!dressedIn_||++variantTicks_<VariantEveryTicks)return;
    variantTicks_=0;
    auto v=api_.variant(porter);
    // Said once per variant settled into (a switch under way is waited out), never for the one the body wears.
    if(!v||v->state!=0||v->wanted!=v->worn||v->worn==toldWorn_)return;
    toldWorn_=v->worn;
    if(v->worn==dressedIn_->worn){record_(std::string("BODY this porter wears the body variant the bodies were dressed in again (")+bodyVariantName(v->worn)+")\n");return;}
    // A body dressed in no suit is dressed again once he wears one; one dressed in a suit keeps it.
#ifndef MUTANT_OWNBODY_REDRESS_ANY
    const bool again=bodyVariantSuspect(*dressedIn_)&&!bodyVariantSuspect(*v)&&redresses_<MaxRedresses;
#else
    const bool again=redresses_<MaxRedresses;
#endif
#ifndef MUTANT_OWNBODY_REDRESS
    redress_=again;
#endif
    record_(std::string("BODY this porter now wears body variant ")+std::to_string(v->worn)+" ("+bodyVariantName(v->worn)+"); the other players' Sams were dressed in "
        +std::to_string(dressedIn_->worn)+" ("+bodyVariantName(dressedIn_->worn)+")"+(again?": they are dressed again in it\n":" and keep it until the next world\n"));
}
bool OwnBody::waitForSuit(uint64_t porter){
#ifdef MUTANT_OWNBODY_VARIANT_WAIT
    return false;
#endif
    if(!api_.variant)return false;
    auto v=api_.variant(porter);
    if(!v||!bodyVariantSuspect(*v))return false;   // unreadable: dressed as before (its row says so)
#ifndef MUTANT_OWNBODY_VARIANT_WAIT_FOREVER
    if(variantWait_>=VariantWaitTicks){
        if(variantWait_++==VariantWaitTicks)record_("BODY waited long enough for a porter suit; dressing the body in what this porter wears\n");
        return false;}
#endif
    if(!variantWait_++)record_("BODY waiting: this porter wears body variant "+std::to_string(v->worn)+" ("+bodyVariantName(v->worn)+"), switch state "+std::to_string(v->state)
        +", wanted "+std::to_string(v->wanted)+"; the body is dressed when he wears a suit\n");
    return true;
}
void OwnBody::redress(uint64_t porter){
    redress_=false;
    auto v=api_.variant(porter);
    if(!v||bodyVariantSuspect(*v))return;   // out of the suit again before the budget came: his next settle decides
    ++redresses_;heavy_=true;
    if(!api_.dress||api_.dress(body_)){
        dressedIn_=v;toldWorn_=v->worn;
        record_("BODY dressed again from this porter's body variant "+std::to_string(v->worn)+" ("+bodyVariantName(v->worn)+"): the other players' Sams wear it now\n");
        return;}
#ifndef MUTANT_OWNBODY_REDRESS_KEEP
    if(api_.dropBoots)api_.dropBoots(body_);api_.remove(body_);body_=0;undressed_=true;sinceRemoved_=0;bootsOn_=false;booted_=false;
    record_("BODY could not be dressed again: the body is removed and made anew once the porter is dressed\n");
#else
    record_("BODY could not be dressed again\n");
#endif
}
const char* bodyVariantName(uint8_t v){
    static const char* const names[BodyVariants]={"suit","private room clothes","MULE suit","CDT suit","naked","casual clothes","beach suit","skeleton only"};
    return v<BodyVariants?names[v]:"unknown";
}
bool bodyVariantSuspect(const BodyVariant& v){
#ifndef MUTANT_OWNBODY_VARIANT_SWITCH
    if(v.state!=0||v.wanted!=v.worn)return true;
#endif
#ifndef MUTANT_OWNBODY_VARIANT_NAKED
    return !(v.worn==0||v.worn==2||v.worn==3||v.worn==6);
#else
    return v.worn>=BodyVariants;
#endif
}
std::string bodyVariantRow(const std::optional<BodyVariant>& v){
    if(!v)return "BODY dressed from this porter's body variant: unreadable\n";
    std::string t="BODY dressed from this porter's body variant "+std::to_string(v->worn)+" ("+bodyVariantName(v->worn)+"), switch state "+std::to_string(v->state)
        +", wanted "+std::to_string(v->wanted);
    if(bodyVariantSuspect(*v))t+="; warning: the other players' Sams wear this until the next world, not a porter suit";
    return t+"\n";
}
std::optional<BodyVariant> readBodyVariant(const discovery::Sampler& s,uint64_t porter){
    uint64_t c=0,vt=0,owner=0;BodyVariant v;
    if(!porter||!s.read(porter+game::DSPlayerEntity::StreamingControlComponent,&c,8)||!c||!s.read(c,&vt,8)||vt!=s.base+StreamingVtable
       ||!s.read(c+StreamingOwner,&owner,8)||owner!=porter)return std::nullopt;
    if(!s.read(c+StreamingState,&v.state,4)||!s.read(c+StreamingWorn,&v.worn,1)||!s.read(c+StreamingWanted,&v.wanted,1))return std::nullopt;
    return v;
}
void OwnBody::wearBoots(uint64_t porter,bool budget){
#ifndef MUTANT_OWNBODY_BOOTS_OFF
    if(!api_.boots||!body_||(!booted_&&bootsTries_>=MaxBootsTries))return;
#ifndef MUTANT_OWNBODY_BUDGET
    if(!booted_&&!budget)return;   // a try makes the copy (a heavy call): it waits for a tick with the budget
#endif
#ifndef MUTANT_OWNBODY_BOOTS_PACE
    if(!booted_&&bootsWait_){--bootsWait_;return;}   // paced until the boots are on, then followed every tick
#endif
    bootsWait_=BootsEveryTicks-1;
    if(!booted_){++bootsTries_;heavy_=true;}
    bootsOn_=true;
    bool ok=api_.boots(body_,porter);
#ifndef MUTANT_OWNBODY_BOOTS_FOLLOW
    booted_=booted_||ok;
#else
    booted_=ok;
#endif
    if(!booted_&&bootsTries_>=MaxBootsTries)record_("BODY boots: given up; the body has bare feet\n");
#endif
}
void OwnBody::remove(){if(body_){if(api_.dropBoots)api_.dropBoots(body_);api_.remove(body_);record_("BODY own body removed\n");body_=0;dressing_=false;}}
namespace {
// The entity's own components of one class (vtable), in list order; false when the list is unreadable.
bool ownComponents(const discovery::Sampler& s,uint64_t entity,uint64_t vtable,std::vector<uint64_t>& out){
    uint32_t count=0;uint64_t list=0;
    if(!s.read(entity+game::Entity::ComponentCount,&count,4)||count>4096||!q(s,entity+game::Entity::Components,list))return false;
    for(uint32_t i=0;i<count;++i){uint64_t c=0,v=0,owner=0;
        if(!q(s,list+8*i,c))return false;
        if(q(s,c,v)&&v==vtable&&q(s,c+ComponentOwnerOffset,owner)&&owner==entity)out.push_back(c);}
    return true;
}
// The entity's component at a cached slot when it is its own and of the class; 0 otherwise.
uint64_t ownSlot(const discovery::Sampler& s,uint64_t entity,uint64_t slot,uint64_t vtable){
    uint64_t c=0,v=0,owner=0;
    if(!q(s,entity+slot,c)||!c||!q(s,c+ComponentOwnerOffset,owner)||owner!=entity)return 0;
    if(vtable&&(!q(s,c,v)||v!=vtable))return 0;
    return c;
}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
}
ModelSwapPlan planModelSwap(const discovery::Sampler& s,uint64_t body,uint64_t resident,uint64_t artParts,bool exact){
    ModelSwapPlan p;
    if(!body||!resident||body==resident){p.refusal="no resident double";return p;}
    if(!ownSlot(s,body,EntityModelOffset,0)){p.refusal="body has no model of its own";return p;}
#ifndef MUTANT_OWNBODY_MODEL_OWNER
    uint64_t model=ownSlot(s,resident,EntityModelOffset,0);
#else
    uint64_t model=0;q(s,resident+EntityModelOffset,model);
#endif
    uint64_t resource=0,builds=0,primary=ownSlot(s,resident,EntityArtPartsOffset,artParts),wanted=0;
    if(!model||!q(s,model+ComponentResourceOffset,resource)||!resource){p.refusal="double's model unreadable";return p;}
    if(!primary||!q(s,primary+ComponentResourceOffset,wanted)||!wanted){p.refusal="double's art parts unreadable";return p;}
    if(!q(s,resource+ModelArtPartsOffset,builds)){p.refusal="double's model resource unreadable";return p;}
    p.builds=builds;p.wanted=wanted;
    if(!builds){p.refusal="double's model builds no art parts";return p;}
#ifndef MUTANT_OWNBODY_MODEL_EXACT
    if(exact&&builds!=wanted){p.refusal="double's model builds other art parts than the double wears";return p;}
#else
    (void)exact;
#endif
    p.model=resource;return p;
}
bool dressedLike(const discovery::Sampler& s,uint64_t body,uint64_t artParts,uint64_t wanted){
    std::vector<uint64_t> all;if(!ownComponents(s,body,artParts,all))return false;
    uint64_t primary=ownSlot(s,body,EntityArtPartsOffset,artParts),resource=0;
    if(!primary||!q(s,primary+ComponentResourceOffset,resource)||resource!=wanted)return false;
#ifndef MUTANT_OWNBODY_DRESSED_COUNT
    return all.size()==1&&all[0]==primary;
#else
    return std::find(all.begin(),all.end(),primary)!=all.end();
#endif
}
std::string describeBody(const discovery::Sampler& s,const char* label,uint64_t entity,uint64_t artParts,unsigned part){
    std::ostringstream o;uint32_t count=0;uint64_t list=0;
    if(!entity||!s.read(entity+game::Entity::ComponentCount,&count,4)||count>4096||!q(s,entity+game::Entity::Components,list)){o<<"BODY report "<<label<<" unreadable\n";return o.str();}
    o<<"BODY report "<<label<<" "<<hex(entity)<<" components "<<count<<" model "<<hex(ownSlot(s,entity,EntityModelOffset,0))
     <<" artparts "<<hex(ownSlot(s,entity,EntityArtPartsOffset,artParts))<<"\n";
    for(uint32_t i=0;i<count;++i){
        uint64_t c=0,v=0,owner=0,resource=0;if(!q(s,list+8*i,c)){o<<"BODY report "<<label<<" component "<<i<<" unreadable\n";continue;}
        q(s,c,v);q(s,c+ComponentOwnerOffset,owner);q(s,c+ComponentResourceOffset,resource);
        o<<"BODY report "<<label<<" component "<<i<<" vtable +"<<hex(v>=s.base?v-s.base:v)<<(owner==entity?"":" foreign")<<" resource "<<hex(resource);
        if(v==artParts){
            uint32_t parts=0;uint64_t array=0,p=0;uint8_t state=0;s.read(c+0x100,&parts,4);
            o<<" parts "<<parts;
            if(part<parts&&parts<=4096&&q(s,c+0x108,array)&&q(s,array+8ull*part,p)&&p&&s.read(p+0x2c,&state,1))o<<" part"<<part<<" state "<<hex(state);
            // The resource's name map: hash -> index (12-byte entries {used, hash, index}, capacity at +ec).
            int32_t capacity=0;uint64_t map=0;
            if(resource&&s.read(resource+0xec,&capacity,4)&&capacity>0&&capacity<=4096&&q(s,resource+0xe0,map))
                for(int32_t k=0;k<capacity;++k){uint32_t e[3]{};if(!s.read(map+12ull*unsigned(k),e,12))break;
                    if(e[0]&&e[2]==part){o<<" part"<<part<<" hash "<<hex(e[1]);break;}}
        }
        o<<"\n";
    }
    return o.str();
}
bool dressByModel(const discovery::Sampler& s,uint64_t body,uint64_t resident,uint64_t artParts,unsigned mask,
                  const ModelSwapCalls& calls,const std::function<void(const std::string&)>& note){
    auto say=[&](const std::string& row){if(note)note(row);};
    bool exact=mask&DressModelExact;
    auto plan=planModelSwap(s,body,resident,artParts,exact);
    if(!plan.model){say("BODY model swap refused: "+plan.refusal+" (builds "+hex(plan.builds)+", wears "+hex(plan.wanted)+")\n");return false;}
    say("BODY model swap: SetModel with the double's model resource "+hex(plan.model)+" (builds "+hex(plan.builds)+", wears "+hex(plan.wanted)+")\n");
    calls.setModel(body,plan.model);
    bool done=dressedLike(s,body,artParts,plan.wanted);
#ifndef MUTANT_OWNBODY_APPLY_ALWAYS
    if(!done&&!exact&&(mask&DressModelThenApply)){
#else
    if(!exact&&(mask&DressModelThenApply)){
#endif
        say("BODY model swap left the body unlike the double: applying the double's art parts\n");
        calls.apply(body,plan.wanted);done=dressedLike(s,body,artParts,plan.wanted);
    }
    say(done?"BODY dressed like the double: one ArtPartsData, the double's\n":"BODY not dressed like the double after the model swap\n");
    return done;
}
ArtPartsSwapPlan planArtPartsSwap(const discovery::Sampler& s,uint64_t body,uint64_t resident,uint64_t artParts){
    ArtPartsSwapPlan p;
    if(!body||!resident||body==resident){p.refusal="no resident double";return p;}
    std::vector<uint64_t> all;uint64_t primary=ownSlot(s,body,EntityArtPartsOffset,artParts);
    if(!ownComponents(s,body,artParts,all)||!primary||!q(s,primary+ComponentResourceOffset,p.wears)||!p.wears){p.refusal="body's art parts unreadable";return p;}
#ifndef MUTANT_OWNBODY_INPLACE_SINGLE
    // A second ArtPartsData (from mask 8's apply) would stay beside the replaced one: the drawing this mask is meant to avoid.
    if(all.size()!=1||all[0]!=primary){p.refusal="body has more than one ArtPartsData";return p;}
#endif
    uint64_t wanted=0;
#ifndef MUTANT_OWNBODY_INPLACE_RESOURCE
    uint64_t worn=ownSlot(s,resident,EntityArtPartsOffset,artParts);
    if(!worn||!q(s,worn+ComponentResourceOffset,wanted)||!wanted){p.refusal="double's art parts unreadable";return p;}
#else
    // What the double's model builds (its ModelResource+30), not what the double wears.
    uint64_t model=ownSlot(s,resident,EntityModelOffset,0),resource=0;
    if(!model||!q(s,model+ComponentResourceOffset,resource)||!q(s,resource+ModelArtPartsOffset,wanted)||!wanted){p.refusal="double's art parts unreadable";return p;}
#endif
#ifndef MUTANT_OWNBODY_INPLACE_SAME
    if(wanted==p.wears){p.refusal="body already wears the double's art parts";return p;}
#endif
    p.wanted=wanted;return p;
}
bool Boots::tick(uint64_t body,uint64_t porter){
    auto say=[&](const std::string& row){if(log_)log_(row);};
    // Another body (the old one was lost with its world or removed after drop()): the old copy is forgotten, not touched.
    if(body!=body_){copy_=0;body_=body;dresses_=0;told_.reset();shown_=false;}
    if(!body)return false;
    if(copy_&&!api_.alive(copy_)){say("BODY boots: the copy is gone; a new one will be made\n");copy_=0;dresses_=0;told_.reset();}
    uint64_t source=api_.source?api_.source(porter):0;
    if(!source)return false;
    if(!copy_){
        copy_=api_.make(source,body);
        if(!copy_){say("BODY boots refused: no copy of the porter's boots could be made\n");return false;}
        char h[24];std::snprintf(h,sizeof h,"%llx",static_cast<unsigned long long>(copy_));
        say(std::string("BODY boots: a copy of the porter's boots is on the body (0x")+h+")\n");
        shown_=!api_.shown(body).value_or(false);   // forces the visibility below
    }
    if(auto on=api_.shown(body))
#ifndef MUTANT_OWNBODY_BOOTS_VISIBLE
        if(*on!=shown_)
#endif
        {api_.visible(copy_,*on);shown_=*on;}
    // Dressed like the porter's boots (the body variant gives his boots their set after they exist, and again on a change).
    uint64_t want=api_.wears?api_.wears(source):0,has=api_.wears?api_.wears(copy_):0;
#ifndef MUTANT_OWNBODY_BOOTS_DRESS
    if(want&&want!=has&&dresses_<MaxDresses&&api_.dress)
#else
    if(want&&dresses_<MaxDresses&&api_.dress)
#endif
    {api_.dress(copy_,want);++dresses_;say("BODY boots: the copy dressed like the porter's boots\n");}
    auto his=api_.states(source),mine=api_.states(copy_);
    if(!his||!mine)return false;
#ifndef MUTANT_OWNBODY_BOOTS_STATES
    if(*his!=*mine)
#endif
    {
        if(!api_.setStates(copy_,*his))return false;
        if(!told_||*told_!=*his){told_=*his;char t[64];std::snprintf(t,sizeof t,"%u %u %u",(*his)[0],(*his)[1],(*his)[2]);
            say(std::string("BODY boots: the copy wears the porter's boots states (")+t+")\n");}
        mine=api_.states(copy_);
    }
    return mine&&*mine==*his;
}
void Boots::drop(){
#ifndef MUTANT_OWNBODY_BOOTS_DROP
    if(copy_&&api_.alive(copy_))api_.remove(copy_);
#endif
    copy_=0;body_=0;told_.reset();dresses_=0;
}
uint64_t readStreamingDouble(const discovery::Sampler& s,uint64_t global){
    uint64_t object=0,ref=0;
    if(!q(s,global,object)||!object||!q(s,object+StreamingDoubleRef,ref)||ref<game::WeakPtrRTTITarget::Bias)return 0;
#ifndef MUTANT_OWNBODY_STREAMING_REF
    return ref-game::WeakPtrRTTITarget::Bias;   // a reference points at entity+20
#else
    return ref;
#endif
}
unsigned wornParts(const discovery::Sampler& s,uint64_t entity,uint64_t artParts){
    uint64_t c=ownSlot(s,entity,EntityArtPartsOffset,artParts);uint32_t parts=0;
    if(!c||!s.read(c+0x100,&parts,4)||parts>4096)return 0;
    return parts;
}
bool dressInPlace(const discovery::Sampler& s,uint64_t body,uint64_t resident,uint64_t artParts,
                  const std::function<void(uint64_t,uint64_t)>& setArtParts,const std::function<void(const std::string&)>& note,uint64_t porter){
    auto say=[&](const std::string& row){if(note)note(row);};
    auto plan=planArtPartsSwap(s,body,resident,artParts);
#ifndef MUTANT_OWNBODY_INPLACE_PORTER
    // Live 2026-11-08 (two copies): right after a load the game had not dressed its double yet (it still wore the
    // one-part set, like a made body). The streaming control dresses the double with the porter's own set, so take
    // that one directly.
    if(!plan.wanted&&porter&&plan.wears&&plan.refusal=="body already wears the double's art parts") {
        auto fromPorter=planArtPartsSwap(s,body,porter,artParts);
        if(fromPorter.wanted){say("BODY art-parts swap: the double is not dressed yet; using the porter's art parts\n");plan=fromPorter;}
    }
#endif
    if(!plan.wanted){say("BODY art-parts swap refused: "+plan.refusal+" (wears "+hex(plan.wears)+")\n");return false;}
    say("BODY art-parts swap: the game's in-place replacement with the double's art parts "+hex(plan.wanted)+" (wears "+hex(plan.wears)+")\n");
    setArtParts(body,plan.wanted);
    bool done=dressedLike(s,body,artParts,plan.wanted);
    say(done?"BODY dressed like the double: one ArtPartsData, the double's\n":"BODY not dressed like the double after the art-parts swap\n");
    return done;
}
std::optional<uint32_t> parseCargoCommand(const std::string& text,const std::string& stamp,const char* expected){
    std::istringstream in(text);std::string verb,id,tail,extra;
    if(!(in>>verb>>id>>tail)||(in>>extra)||verb!=expected||tail!=stamp)return std::nullopt;
    if(id.empty()||id.size()>10||id.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    auto v=std::stoull(id);if(v>0xffffffffull)return std::nullopt;
    return uint32_t(v);
}
std::function<void(uint32_t,const Transform&)> nativeCargoCreate(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native cargo API requires Windows");
#else
    static const codepins::Table pins={{"cargo function",0x2cd6b20,{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xc8,0,0,0,0x48,0x8b,0x05,0xff,0xa4,0x28,0x02}}};
    static codepins::Once checked;checked.require(s,pins,"cargo function");
    using CreateFn=void(*)(uint32_t,const Transform*);auto create=reinterpret_cast<CreateFn>(s.base+0x2cd6b20);
    return [create](uint32_t id,const Transform& t){create(id,&t);};
#endif
}
std::function<bool(uint32_t)> nativeKnownItem(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native cargo API requires Windows");
#else
    // push rbx; mov r8,[rcx+0x158]; mov rbx,rcx; mov [rsp+0x10],rsi. Xbox: the table is read from its own global (the pair
    // of 0x7c0dd98, the one passed here) instead of rcx: mov rsi,[rip+table]; mov edi,edx; mov r8,[rsi+0x158].
    static const codepins::Table pins={{"item lookup",0x3439df0,{0x40,0x53,0x4c,0x8b,0x81,0x58,0x01,0x00,0x00,0x48,0x8b,0xd9,0x48,0x89,0x74,0x24},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x48,0x8b,0x35,0x9a,0xd6,0xa5,0x01,0x8b,0xfa,0x4c,0x8b,0x86,0x58,0x01,0x00,0x00}}}}};
    static codepins::Once checked;checked.require(s,pins,"item lookup");
    using LookupFn=uint64_t(*)(uint64_t,uint32_t);auto lookup=reinterpret_cast<LookupFn>(s.base+0x3439df0);
    const uint64_t table=s.base+0x7c0dd98;
    return [&s,lookup,table](uint32_t id){uint64_t t=0;if(!s.read(table,&t,8)||!t)return true;return lookup(t,id)!=0;};
#endif
}
std::function<void(uint32_t)> nativeCargoGive(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native cargo API requires Windows");
#else
    // Xbox: a 0xc8 frame for the same request (kind 3, the same queue).
    static const codepins::Table pins={{"cargo give",0x2cd6a60,{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xe8,0,0,0,0x48,0x8b,0x05,0xbf,0xa5,0x28,0x02},
        {{"xbox",{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xc8,0,0,0,0x48,0x8b,0x05,0xdf,0x6b,0xb7,0x01}}}}};
    static codepins::Once checked;checked.require(s,pins,"cargo give");
    using GiveFn=void(*)(uint32_t,bool);auto give=reinterpret_cast<GiveFn>(s.base+0x2cd6a60);
    return [give](uint32_t id){give(id,false);};
#endif
}
std::function<void(uint32_t)> nativeCargoDelete(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native cargo API requires Windows");
#else
    // Xbox: a 0xc8 frame for the same request (kind 2, the same queue).
    static const codepins::Table pins={{"cargo delete",0x2cd6d40,{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xe8,0,0,0,0x48,0x8b,0x05,0xdf,0xa2,0x28,0x02},
        {{"xbox",{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xc8,0,0,0,0x48,0x8b,0x05,0x3f,0x68,0xb7,0x01}}}}};
    static codepins::Once checked;checked.require(s,pins,"cargo delete");
    using DeleteFn=void(*)(uint32_t);auto erase=reinterpret_cast<DeleteFn>(s.base+0x2cd6d40);
    return [erase](uint32_t id){erase(id);};
#endif
}
static std::vector<mulecargo::AmountWatch>& muleAmountWatches(){static std::vector<mulecargo::AmountWatch> w;return w;}
void nativeMuleAmountTick(discovery::Sampler& s,uint64_t managerSlot,uint64_t managerVtable,const std::function<void(const char*)>& note){
    auto& watches=muleAmountWatches();
    if(watches.empty())return;
#ifndef _WIN32
    (void)s;(void)managerSlot;(void)managerVtable;(void)note;watches.clear();
#else
    // The creator 0x2c47290 sets no amount; the fill 0x2c843a0 wrote the item's default at record +0x100 (f32). No game setter exists, so the
    // value is written in place, on the game thread, only into the record that still has the created handle, item hash, category and carrier.
    auto manager=[&]()->uint64_t{uint64_t m=0,v=0;return managerSlot&&s.read(managerSlot,&m,8)&&m&&s.read(m,&v,8)&&v==managerVtable?m:0;};
    mulecargo::AmountNative n;
    n.find=[&](uint64_t handle)->std::optional<mulecargo::AmountSeen>{
        const auto m=manager();if(!m||!handle)return std::nullopt;
        for(auto& r:cargo::readRecords(s,m,managerVtable,cargo::MaxRecords))if(r.slot==handle){
            mulecargo::AmountSeen seen;seen.index=r.index;seen.handle=r.slot;seen.hash=r.hash;seen.carrier=r.carrierId;seen.type=r.type;seen.amount=r.amount;return seen;}
        return std::nullopt;};
    n.write=[&](const mulecargo::AmountSeen& seen,float value,float* back)->bool{
        const auto m=manager();uint64_t handle=0,item=0;uint32_t hash=0,carrier=0;uint8_t type=0;
        if(!m||seen.index>=cargo::MaxRecords||!std::isfinite(value)||value<=0||value>1e6f||
           !cargo::readRecordField(s,m,seen.index,game::DSBaggage2::Handle,&handle,8)||handle!=seen.handle||!cargo::readRecordField(s,m,seen.index,game::DSBaggage2::Item,&item,8)||!item||
           !cargo::readRecordField(s,m,seen.index,game::DSBaggage2::Hash,&hash,4)||hash!=seen.hash||!cargo::readRecordField(s,m,seen.index,game::DSBaggage2::Category,&type,1)||type!=seen.type||
           !cargo::readRecordField(s,m,seen.index,game::DSBaggage2::CarrierId,&carrier,4)||carrier!=seen.carrier)return false;
        std::memcpy(reinterpret_cast<void*>(m+game::DSBaggage2Manager::Records+uint64_t(game::DSBaggage2Manager::RecordStride)*seen.index+game::DSBaggage2::Amount),&value,4);
        return cargo::readRecordField(s,m,seen.index,game::DSBaggage2::Amount,back,4);};
    mulecargo::amountTick(watches,n,note);
#endif
}
bool nativeMuleCargoReplace(discovery::Sampler& s,uint64_t managerSlot,uint64_t managerVtable,const mulecargo::Replacement& r,const std::function<void(const char*)>& note){
#ifndef _WIN32
    (void)s;(void)managerSlot;(void)managerVtable;(void)r;
    if(note)note("MULECARGO fix replacement needs Windows; record kept\n");
    return false;
#else
    // The game's own MULE fill (research/cargo-identity-re.md; call sites 0x2aae9fd, 0x2accc9d): catalogue lookup of the item by
    // name hash (0x33c8ce0, a thunk over the catalogue map), the restock's record delete (0x2ca00d0(manager, record)) and the
    // creator 0x2c47290(carrier, item, slot type, friendly), which queues the item on that carrier and sets no amount.
    // Each entry is checked once against its bytes; a mismatch is logged once and the stub behaviour (record kept) stays.
    static std::optional<mulecargo::Native> bound;static bool refused=false;
    if(refused)return false;
    if(!bound){
        try{
            // Xbox: the catalogue thunk loads no table (its lookup reads the catalogue global itself); the record delete
            // keeps the same arguments and record fields, with the +0xd4 / manager +0x46e010 search moved to a callee.
            static const codepins::Table pins={
                {"catalogue lookup",0x33c8ce0,{0x8b,0xd1,0x48,0x8b,0x0d,0xaf,0x50,0x84,0x04,0xe9,0x02,0x11,0x07,0x00},{{"xbox",{0x8b,0xd1,0xe9,0xe9,0x99,0x0a,0x00}}}},
                {"record delete",0x2ca00d0,{0x41,0x56,0x48,0x83,0xec,0x30,0x4c,0x8b,0x15,0x8b,0x48,0xf5,0x04,0x48,0x89,0x5c},
                    {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x30}}}},
                {"MULE cargo creator",0x2c47290,{0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x78,0x01,0,0,0x48,0x8b,0x05,0x8d,0x9d,0x31,0x02}}};
            static codepins::Once checked;checked.require(s,pins,"MULE cargo functions");
            using LookupFn=uint64_t(*)(int);using EraseFn=void(*)(uint64_t,uint64_t);using CreateFn=int64_t(*)(uint64_t,uint64_t,int,int);
            auto lookup=reinterpret_cast<LookupFn>(s.base+0x33c8ce0);auto erase=reinterpret_cast<EraseFn>(s.base+0x2ca00d0);auto create=reinterpret_cast<CreateFn>(s.base+0x2c47290);
            auto* sp=&s;
            auto manager=[sp,managerSlot,managerVtable]()->uint64_t{
                uint64_t m=0,v=0;return managerSlot&&sp->read(managerSlot,&m,8)&&m&&sp->read(m,&v,8)&&v==managerVtable?m:0;};
            mulecargo::Native n;
            n.item=[sp,lookup](uint32_t hash)->uint64_t{
                const uint64_t item=lookup(int(hash));uint32_t name=0,mission=1;
                // The creator runs no catalogue filter: only an ordinary item (no mission) whose name is the asked hash.
                return item&&sp->read(item+game::DSGameBaggageListItem::NameCode,&name,4)&&name==hash&&sp->read(item+game::DSGameBaggageListItem::MissionId,&mission,4)&&mission==0?item:0;};
            n.carrier=[sp](const mulecargo::Replacement& r)->uint64_t{
                const auto dot=r.id.find('.');if(r.id.size()<2||dot==std::string::npos)return 0;
                const auto who=r.id.substr(1,dot-1);
                for(auto& m:mulecargo::read(*sp,enemies::readMules(*sp,sp->base)))if(mulecargo::uuid(m.actor.uuid)==who){
                    uint64_t carrier=0;return sp->read(m.actor.address+0xe58,&carrier,8)?carrier:0;}   // +0xe58 is the actor's baggage carrier pointer
                return 0;};
            n.record=[manager,sp](const mulecargo::Replacement& r)->uint64_t{
                const auto m=manager();uint64_t handle=0,item=0;
                if(!m||r.index>=cargo::MaxRecords||!cargo::readRecordField(*sp,m,r.index,game::DSBaggage2::Handle,&handle,8)||handle!=r.handle||
                   !cargo::readRecordField(*sp,m,r.index,game::DSBaggage2::Item,&item,8)||!item)return 0;
                return m+game::DSBaggage2Manager::Records+game::DSBaggage2Manager::RecordStride*r.index;};
            n.slotType=[sp](uint64_t item)->uint8_t{uint8_t volume=0;sp->read(item+game::DSGameBaggageListItem::TypeOfVolume,&volume,1);return volume==0?3:0x18;};
            n.erase=[manager,erase](uint64_t record){if(const auto m=manager())erase(m,record);};
            n.create=[create](uint64_t carrier,uint64_t item,uint8_t slot,bool friendly)->uint64_t{
                return uint64_t(create(carrier,item,slot,friendly?1:0));};
            n.created=[](const mulecargo::Replacement& r,uint64_t handle){
                auto& w=muleAmountWatches();if(w.size()>=8)w.erase(w.begin());   // bounded: the oldest is dropped
                mulecargo::AmountWatch a;a.id=r.id;a.handle=handle;a.hash=r.hash;a.carrier=r.carrier;a.type=r.friendly?5:4;a.amount=r.amount;w.push_back(a);};
            bound=n;
        }catch(const std::exception& e){
            refused=true;if(note)note((std::string("MULECARGO fix replacement unavailable: ")+e.what()+"; record kept\n").c_str());return false;}
    }
    return mulecargo::replace(r,*bound,note);
#endif
}
std::function<void(uint64_t,const Transform&)> nativeCargoPlace(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native cargo API requires Windows");
#else
    // mov r11,rsp; push rbp; push rdi; push r14; sub rsp,0x80; mov rax,[rip+cookie] (research/cargo-identity-re.md H7b)
    static const codepins::Table pins={{"cargo place",0x2cb2e00,{0x4c,0x8b,0xdc,0x55,0x57,0x41,0x56,0x48,0x81,0xec,0x80,0,0,0,0x48,0x8b,0x05,0x1b,0xe2,0x2a,0x02}}};
    static codepins::Once checked;checked.require(s,pins,"cargo place");
    using PlaceFn=void(*)(uint64_t,const Transform*,char);auto place=reinterpret_cast<PlaceFn>(s.base+0x2cb2e00);
    return [place](uint64_t record,const Transform& t){place(record,&t,1);};
#endif
}
std::function<void(uint8_t,const Transform&,bool)> nativeConstruct(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native construction API requires Windows");
#else
    static const codepins::Table pins={{"construction",0x2cd6c00,{0x40,0x53,0x56,0x57,0x48,0x81,0xec,0x00,0x07,0x00,0x00,0x48,0x8b,0x05,0x1e,0xa4,0x28,0x02,0x48,0x33}}};
    static codepins::Once checked;checked.require(s,pins,"construction");
    using ConstructFn=void(*)(uint8_t,const Transform*,bool);auto make=reinterpret_cast<ConstructFn>(s.base+0x2cd6c00);
    return [make](uint8_t type,const Transform& t,bool flag){make(type,&t,flag);};
#endif
}
#ifdef _WIN32
namespace {
void checkConstructRequest(discovery::Sampler& s){
    // Xbox: other prologues for the same work (the constructor sets the same +0/+2/+0x48 fields of the 0x6c8-byte request;
    // the new id reads the manager from its global, the pair of the slot this code reads, and ignores rcx; the switch
    // table of the id kind sits elsewhere).
    static const codepins::Table sites={
        {"request constructor",0x277fde0,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,0x13,0xa4,0x03,0x02,0x48,0x33,0xc4}}}},
        {"request area word",0x262a860,{0x48,0x83,0xec,0x28,0x48,0x8b,0x05,0x7d,0xe8,0x4b,0x05,0x48,0x85,0xc0,0x74,0x12}},
        {"request id kind",0x2ccf1d0,{0x0f,0xb6,0xc1,0x83,0xf8,0x2d,0x77,0x21,0x48,0x8d,0x15,0x21,0x0e,0x33,0xfd,0x0f},
            {{"xbox",{0x0f,0xb6,0xc1,0x83,0xf8,0x2d,0x77,0x21,0x48,0x8d,0x15,0x81,0xc7,0x1e,0xfd,0x0f}}}},
        {"request new id",0x2c5bd80,{0x40,0x53,0x44,0x0f,0xb6,0xda,0x48,0x8b,0xd9,0x84,0xd2,0x74,0x36,0x80,0xfa,0x02},
            {{"xbox",{0x48,0x83,0xec,0x08,0x4c,0x8b,0x15,0xd5,0x8e,0x6c,0x02,0x44,0x0f,0xb6,0xda}}}},
        {"request queue push",0x2c2acf0,{0x48,0x89,0x5c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x89,0x7c,0x24,0x40},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x57,0x41,0x54,0x48,0x83,0xec,0x20,0x8b,0x29}}}},
        {"request destructor",0x28aca00,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x81,0xc1}}}},
        {"request online string",0x190aa00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9}}};
    for(auto& site:sites)require(codepins::differs(s,site).empty(),"construction request function differs");
}
// One request on the manager's queue, as the game's own build menu makes it. `online`: the online id the record takes
// (request +0x68, an engine string: the queue's copy 0x28abf70 adds a reference and the destructor 0x28aca00 drops ours),
// with +0x63e set as the received structures' answers set it (the area check counted as done; received.h).
uint32_t queueConstruct(mod::ImageBase base,discovery::Sampler* sp,uint8_t type,const Transform& t,const std::vector<uint16_t>& flags,const char* online,const std::array<float,4>* rope){
    uint64_t manager=0;if(!sp->read(base+game::DSConstructionPointManager::Slot,&manager,8)||!manager)return 0;
    alignas(32) static uint8_t request[0x6c8+0x40];std::memset(request,0,sizeof request);
    reinterpret_cast<void(*)(void*)>(base+0x277fde0)(request);
    request[0]=type;std::memcpy(request+8,t.position.data(),24);std::memcpy(request+0x20,t.rotation.data(),36);
    uint16_t word=reinterpret_cast<uint16_t(*)(void*)>(base+game::GameModule::AreaId)(*reinterpret_cast<void**>(base+game::GameModule::Slot));std::memcpy(request+2,&word,2);
    uint8_t kind=reinterpret_cast<uint8_t(*)(uint8_t)>(base+0x2ccf1d0)(type);
    uint32_t id=reinterpret_cast<uint32_t(*)(void*,uint8_t)>(base+0x2c5bd80)(reinterpret_cast<void*>(manager),kind);std::memcpy(request+0x48,&id,4);
    // Request +0x645 is the game's "wait for the build effect": its own build menu sets it and then plays the effect;
    // a request with it set and no effect leaves a post, tower, shelter, zipline or bridge unbuilt until the next
    // load (ladders and ropes ignore it). It is set here only when asked for (flags).
    for(auto f:flags)if(f>=0x600&&f<0x680)request[f]=1;
    if(online&&*online){reinterpret_cast<void(*)(void*,const char*)>(base+0x190aa00)(request+0x68,online);request[0x63e]=1;}
    // The per-kind data (structures.h KindData) at +0x578, as the game's builder for received structures (0x2c5f850)
    // sets it: a climbing rope's length and unit direction (left at zero the rope has no line), a bridge's, chiral
    // bridge's or jump stand's angle at +0x57c (left at zero it stands flat).
    if(rope)std::memcpy(request+0x578,rope->data(),16);
    auto* lock=reinterpret_cast<CRITICAL_SECTION*>(manager+0x56a5b8);EnterCriticalSection(lock);
    reinterpret_cast<void(*)(void*,void*)>(base+0x2c2acf0)(reinterpret_cast<void*>(manager+0x56a278),request);
    LeaveCriticalSection(lock);
    reinterpret_cast<void(*)(void*)>(base+0x28aca00)(request);
    return id;
}
}
#endif
std::function<uint32_t(uint8_t,const Transform&,const std::vector<uint16_t>&)> nativeConstructRequest(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native construction API requires Windows");
#else
    checkConstructRequest(s);const mod::ImageBase base=s.base;auto* sp=&s;
    return [base,sp](uint8_t type,const Transform& t,const std::vector<uint16_t>& flags)->uint32_t{return queueConstruct(base,sp,type,t,flags,nullptr,nullptr);};
#endif
}
std::function<uint32_t(uint8_t,const Transform&,const std::string&,const std::array<float,4>*)> nativeConstructServed(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native construction API requires Windows");
#else
    checkConstructRequest(s);const mod::ImageBase base=s.base;auto* sp=&s;
    return [base,sp](uint8_t type,const Transform& t,const std::string& online,const std::array<float,4>* rope)->uint32_t{return queueConstruct(base,sp,type,t,{},online.c_str(),rope);};
#endif
}
std::function<void(const std::array<float,4>&,const std::array<float,4>&,const Transform&,bool,bool,bool)> nativeRemoveConstructions(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native construction API requires Windows");
#else
    // Xbox: push rbx and a 0xb0 frame (the area id getter is inlined); the same arguments.
    static const codepins::Table pins={{"construction removal",0x2cd9760,{0x4c,0x8b,0xdc,0x56,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05,0xbe,0x78,0x28,0x02,0x48,0x33},
        {{"xbox",{0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0x05,0x1e,0x79,0xad,0x01,0x48,0x33}}}}};
    static codepins::Once checked;checked.require(s,pins,"construction removal");
    using RemoveFn=void(*)(const float*,const float*,const Transform*,bool,bool,bool);auto erase=reinterpret_cast<RemoveFn>(s.base+0x2cd9760);
    return [erase](const std::array<float,4>& lo,const std::array<float,4>& hi,const Transform& t,bool a,bool b,bool c){
        alignas(16) float l[4]={lo[0],lo[1],lo[2],lo[3]},h[4]={hi[0],hi[1],hi[2],hi[3]};erase(l,h,&t,a,b,c);};
#endif
}
#ifdef _WIN32
namespace {
bool xboxBuild(const discovery::Sampler& s){return s.base.map()&&std::string(s.base.map()->name)=="xbox";}
// The art-parts part toggle worker (part, enable, entity, entity model, ArtPartsData), the call EnableModelPartFromHash
// makes, with the child worker it ends in (part, enable, entity, model, ArtPartsData, check parent) and the parent chain
// check (part: every +0x18 parent has +0x2c bit 0). Xbox has no toggle of its own: its part setter (ArtPartsData, on, index)
// holds the toggle inline (the and/or of +0x2c bit 0, the parent test, then the child worker with 0), so its pin is that
// setter's code down to the parent test, and the mod replays the inline part (partToggleReplay) around the two callees.
const codepins::Table& partToggle(){
    static const codepins::Table pins={
        {"part toggle",0x22b8fe0,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x54,0x41,0x57,0x48,0x83,0xec,0x30,0x0f,0xb6,0x59,0x2c,0x4d},
            {{"xbox",{0x48,0x83,0xec,0x38,0x80,0x79,0x38,0x00,0x4c,0x8b,0xd1,0x74,0x67,0x41,0x83,0xf8,0xff,0x74,0x61,0x48,0x8b,0x81,0x08,0x01,0x00,0x00,
                0x4d,0x63,0xc0,0x48,0x89,0x5c,0x24,0x30,0x48,0x8b,0x59,0x48,0x4e,0x8b,0x1c,0xc0,0x4c,0x8b,0x8b,0xb8,0x00,0x00,0x00,0x41,0x0f,0xb6,0x43,0x2c,
                0x24,0xfe,0x0a,0xc2,0x41,0x88,0x43,0x2c,0x84,0xd2,0x74,0x18,0x49,0x8b,0x4b,0x18,0x48,0x85,0xc9,0x74,0x0f,0xf6,0x41,0x2c,0x01,0x74}}}},
        {"part toggle child",0x22b8f10,{0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x30,0x80,0x7c,0x24,0x78,0x00,0x49,0x8b,0xe9,0x4d,0x8b,0xf0,
            0x0f,0xb6,0xf2,0x48,0x8b,0xf9,0x74,0x1a}},
        {"part parents shown",0x22b94d0,{0x48,0x8b,0x41,0x18,0x48,0x85,0xc0,0x74,0x16,0x0f,0x1f,0x80,0x00,0x00,0x00,0x00,0xf6,0x40,0x2c,0x01,0x74,0x0c,0x48,0x8b}}};
    return pins;}
// An ArtPartsData builder called with the ArtPartsData in rcx (Steam) and in rdx (Xbox).
uint64_t dressCall(uint64_t(*make)(uint64_t,uint64_t),uint64_t art){return make(art,art);}
bool partToggleOk(discovery::Sampler& s){for(auto& p:partToggle())if(!codepins::differs(s,p).empty())return false;return true;}
using ToggleFn=std::function<void(uint64_t,bool,uint64_t,uint64_t,uint64_t)>;
ToggleFn partToggleCall(discovery::Sampler& s){
    if(!xboxBuild(s)){
        auto toggle=reinterpret_cast<void(*)(uint64_t,bool,uint64_t,uint64_t,uint64_t)>(s.base+PartToggle);
        return [toggle](uint64_t part,bool on,uint64_t entity,uint64_t model,uint64_t art){toggle(part,on,entity,model,art);};
    }
    auto child=reinterpret_cast<bool(*)(uint64_t,bool,uint64_t,uint64_t,uint64_t,bool)>(s.base+PartToggleChild);
    auto parentsShown=reinterpret_cast<bool(*)(uint64_t)>(s.base+PartParentsShown);
    return [child,parentsShown](uint64_t part,bool on,uint64_t entity,uint64_t model,uint64_t art){
        auto* flags=reinterpret_cast<uint8_t*>(part+PartShown);const uint64_t parent=*reinterpret_cast<const uint64_t*>(part+PartParent);
        const bool parentOn=parent&&(*reinterpret_cast<const uint8_t*>(parent+PartShown)&1);
        if(partToggleReplay(*flags,on,parent!=0,parentOn,[&]{return parentsShown(parent);}))child(part,on,entity,model,art,false);};
}
}
#endif
bool partToggleReplay(uint8_t& flags,bool on,bool hasParent,bool parentOn,const std::function<bool()>& ancestorsOn){
    flags=uint8_t((flags&0xfe)|(on?1:0));
    return !(on&&hasParent&&(!parentOn||!ancestorsOn()));
}
std::function<bool(uint64_t,unsigned,bool)> nativePartToggle(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native part toggle requires Windows");
#else
    require(partToggleOk(s),"part toggle signature differs");
    auto toggle=partToggleCall(s);
    const uint64_t artParts=s.base+0x3cf2b18;
    return [&s,toggle,artParts](uint64_t body,unsigned index,bool on){
        uint32_t count=0;uint64_t list=0,model=0;
        if(!s.read(body+game::Entity::ComponentCount,&count,4)||count>4096||!q(s,body+game::Entity::Components,list)||!q(s,body+game::Entity::Model,model))return false;
        for(uint32_t i=0;i<count;++i){
            uint64_t c=0,v=0,owner=0,arr=0,part=0;uint32_t parts=0;
            if(!q(s,list+8*i,c)||!q(s,c,v)||v!=artParts||!q(s,c+game::EntityComponent::Owner,owner)||owner!=body||!s.read(c+0x100,&parts,4)||parts<2)continue;
            if(index>=parts||!q(s,c+0x108,arr)||!q(s,arr+8*index,part)||!part)return false;
            // Part +2c bit 0 is the enabled request; the worker re-applies the part on every call, so only call it on a change.
            uint8_t state=0;if(!s.read(part+0x2c,&state,1))return false;
            if(bool(state&1)!=on)toggle(part,on,body,model,c);
            return true;
        }
        return false;
    };
#endif
}
BootsApi nativeBootsApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native boots API requires Windows");
#else
    static const codepins::Table entries={
        // Entity re-parent (235e990: entity, parent, bool), the inventory init's call for the boots (true: no helper).
        // Xbox: push rsi for rdi and a 0xb0 frame; the same +0x70 read.
        {"re-parent",0x235e990,{0x40,0x55,0x53,0x57,0x48,0x8d,0x6c,0x24,0xb9,0x48,0x81,0xec,0xa0,0,0,0,0x48,0x8b,0x05,0x89,0x26,0xc0,0x02,
            0x48,0x33,0xc4,0x48,0x89,0x45,0x37,0x48,0x8b,0x79,0x70,0x48,0x8b,0xd9},
            {{"xbox",{0x40,0x55,0x53,0x56,0x48,0x8d,0x6c,0x24,0xb9,0x48,0x81,0xec,0xb0,0,0,0,0x48,0x8b,0x05,0x89,0x9d,0x52,0x02,
                0x48,0x33,0xc4,0x48,0x89,0x45,0x27,0x48,0x8b,0x71,0x70,0x48,0x8b,0xd9}}}},
        // The inventory's boots set-up: render node flags push (1c6b0e0), the art parts' shader-variable component
        // (22b03c0: find or make) and its setter (22bd420). Xbox: the push keeps its flag compute in a callee (render global,
        // [rcx+8] test, call, jmp [vtable+0x58]); the find has no cookie; the setter inlines its part helper.
        {"render flags push",0x1c6b0e0,{0x48,0x83,0xec,0x28,0x4c,0x8b,0x1d,0x45,0x10,0xb2,0x03,0x4c,0x8b,0xd1,0x4d,0x85,0xdb,0x0f,0x84,0xf2,0,0,0,0x48},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x1d,0xb3,0x8c,0xdd,0x03,0x4c,0x8b,0xd9,0x48,0x85,0xdb,0x74,0x21,0x48,0x83,0x79,0x08,0x00}}}},
        {"shader variables",0x22b03c0,{0x40,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x63,0x0c,0xcb,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0xf9,
            0x48,0x8d,0x15,0x41,0x41,0x83,0x02,0x48},
            {{"xbox",{0x40,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xf9,0x48,0x8d,0x15,0x30,0xab,0xcd,0x02,0x48,0x81,0xc1,0x90,0x00,0x00,0x00}}}},
        {"shader variable setter",0x22bd420,{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x80,0,0,0,0x48,0x8b,0x05,0xf7,0x3b,0xca,0x02,
            0x48,0x33,0xc4,0x48,0x89,0x44,0x24},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x80,0,0,0,0x48,0x8b,0x05,0xc2,0x14,0x5b,0x02,0x48,0x33}}}},
        // The in-place art-parts replacement (235d320: entity, ArtPartsDataResource, force), the body variant's call. Xbox:
        // made for force=true (its only callers, the streaming update's, pass 1), so the third argument is not read.
        {"in-place art parts",0x235d320,{0x40,0x55,0x57,0x41,0x56,0x48,0x8b,0xec,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,0xfd,0x3c,0xc0,0x02,0x48,0x33,0xc4,
            0x48,0x89,0x45,0xe0,0x48,0x8b,0x81,0x80,0x01,0x00,0x00,0x4c,0x8b,0xf2,0x48,0x8b,0xf9,0x48,0x85,0xc0,0x74,0x0f,0x48,0x39,0x50,0x30},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,0x50,0xa4,0x52,0x02,
                0x48,0x33,0xc4,0x48,0x89,0x45,0xf0,0x48,0x8b,0xf9,0xc6,0x45,0xc8,0x00,0x48,0x8b,0x49,0x60}}}},
        // Entity_ExportedSetVisible.
        {"set visible",0x2361e90,{0x48,0x85,0xc9,0x0f,0x85,0xa7,0xd7,0xff,0xff,0xc3}},
        // The entity resource getter (entity+58), EntityResource_ExportedCreateEntity and Entity_ExportedRemove, as the
        // gear copies use them (the puppet creator keeps one identity only). Xbox: as puppet.cpp's (the getter's callee
        // inlined, the creator's stack arguments read in another order).
        {"resource getter",0x2362ba0,{0x48,0x85,0xc9,0x75,0x03,0x33,0xc0,0xc3,0x48,0x83,0xc1,0x58,0xe9,0xdf,0xbd,0xa7,0xff},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x33,0xdb,0x48,0x85,0xc9,0x74,0x32,0x48,0x8b,0x41,0x58}}}},
        {"create entity",0x23806a0,{0x48,0x83,0xec,0x58,0x48,0x8b,0x84,0x24,0x98,0,0,0,0x4c,0x8b,0x94,0x24,0x90,0,0,0,0x4c,0x8b,0x9c,0x24,0x88,0,0,0,0xc5,0xf8,0x10,0},
            {{"xbox",{0x48,0x83,0xec,0x58,0x48,0x8b,0x84,0x24,0x98,0,0,0,0x4c,0x8b,0x94,0x24,0x90,0,0,0,0xc5,0xf8,0x10,0,0x48,0x8d,0x44,0x24,0x40,0x48,0x89,0x44}}}},
        {"remove entity",0x2361c20,{0xe9,0x7b,0xae,0xfe,0xff}}};
    for(auto& e:entries)if(!codepins::differs(s,e).empty())throw std::runtime_error(std::string(e.name)+" signature differs");
    using ReparentFn=void(*)(uint64_t,uint64_t,bool);auto parentTo=reinterpret_cast<ReparentFn>(s.base+entries[0].rva);
    using PushFn=void(*)(uint64_t);auto push=reinterpret_cast<PushFn>(s.base+entries[1].rva);
    using VarsFn=uint64_t(*)(uint64_t);auto vars=reinterpret_cast<VarsFn>(s.base+entries[2].rva);
    using SetFn=void(*)(uint64_t,const uint32_t*,const float*,int,int);auto setVar=reinterpret_cast<SetFn>(s.base+entries[3].rva);
    using InPlaceFn=void(*)(uint64_t,uint64_t,bool);auto inPlace=reinterpret_cast<InPlaceFn>(s.base+entries[4].rva);
    using VisibleFn=void(*)(uint64_t,bool);auto setVisible=reinterpret_cast<VisibleFn>(s.base+entries[5].rva);
    auto getResource=reinterpret_cast<GetResourceFn>(s.base+entries[6].rva);auto create=reinterpret_cast<CreateFn>(s.base+entries[7].rva);
    auto removeEntity=reinterpret_cast<RemoveFn>(s.base+entries[8].rva);
    const uint64_t artParts=s.base+0x3cf2b18,plain=s.base+game::Entity::Vtable,bootsComponent=s.base+0x3d831f0;
    auto* sp=&s;
    struct Copy{uint64_t vtable=0,resourceRef=0;};auto copies=std::make_shared<std::map<uint64_t,Copy>>();
    auto identity=[sp,copies](uint64_t e){auto it=copies->find(e);uint64_t v=0,r=0;
        return it!=copies->end()&&q(*sp,e,v)&&v==it->second.vtable&&q(*sp,e+game::Entity::Resource,r)&&r==it->second.resourceRef;};
    // The entity's own DSPlayerBootsComponent (component list +90/+98, owner +48), 0 when none.
    auto component=[sp,bootsComponent](uint64_t e){uint32_t n=0;uint64_t list=0;
        if(!e||!sp->read(e+game::Entity::ComponentCount,&n,4)||n>256||!q(*sp,e+game::Entity::Components,list))return uint64_t(0);
        for(uint32_t i=0;i<n;++i){uint64_t c=0,v=0,owner=0;if(q(*sp,list+8*i,c)&&c&&q(*sp,c,v)&&v==bootsComponent&&q(*sp,c+ComponentOwnerOffset,owner)&&owner==e)return c;}
        return uint64_t(0);};
    BootsApi a;
    // a.source is the caller's (gear::bootsEntity), so this module does not depend on the gear module.
    a.make=[sp,getResource,create,removeEntity,parentTo,push,vars,setVar,copies,plain,artParts](uint64_t source,uint64_t body){
        uint64_t resource=getResource(source),rv=0;if(!resource||!q(*sp,resource,rv)||!sp->region(rv,8,true))return uint64_t(0);
        auto pose=readEntityPose(*sp,body);if(!(pose.available&&pose.coherent))return uint64_t(0);
        uint64_t e=invokeCreate(create,resource,transform(pose));
        uint64_t v=0;if(!e||!q(*sp,e,v)||v!=plain){if(e)invokeRemove(removeEntity,e);return uint64_t(0);}
        Copy c;c.vtable=v;q(*sp,e+game::Entity::Resource,c.resourceRef);(*copies)[e]=c;
        parentTo(e,body,true);
        // The inventory's set-up of the porter's boots, replayed (gear.h history, live 2026-11-29: the copy's node flags
        // then match the porter's boots): shader variable 1.0 on the set's component, render-node flags pushed.
        uint64_t art=ownSlot(*sp,e,EntityArtPartsOffset,artParts),node=0,readable=0,vs=0;
        if(art&&q(*sp,e+0x60,node)&&node&&q(*sp,node+0x38,readable)){
            if(!q(*sp,art+0xf0,vs)||!vs){vs=vars(e);if(vs){*reinterpret_cast<uint64_t*>(vs+0x80)=art;*reinterpret_cast<uint64_t*>(art+0xf0)=vs;}}
            if(vs){const uint32_t name=0x42a726aa;const float one=1.0f;setVar(vs,&name,&one,1,-1);}
            auto* flags=reinterpret_cast<uint32_t*>(node+0x38);*flags=(*flags&~0xc0000u)|0x120000u;push(node+0x10);
        }
        return e;};
    a.alive=identity;
    a.remove=[identity,removeEntity,copies](uint64_t e){if(identity(e)){invokeRemove(removeEntity,e);copies->erase(e);}};
    a.visible=[identity,setVisible](uint64_t e,bool on){if(identity(e))setVisible(e,on);};
    a.shown=[sp](uint64_t body){uint64_t f=0;if(!q(*sp,body+game::Entity::Flags,f))return std::optional<bool>{};return std::optional<bool>{bool(f&FlagVisible)};};
    a.states=[sp,component](uint64_t e){uint64_t c=component(e);BootsStates st{};
        if(!c||!sp->read(c+BootsStatesOffset,st.data(),st.size()))return std::optional<BootsStates>{};return std::optional<BootsStates>{st};};
    a.setStates=[identity,component](uint64_t e,const BootsStates& st){uint64_t c=identity(e)?component(e):0;if(!c)return false;
        std::memcpy(reinterpret_cast<void*>(c+BootsStatesOffset),st.data(),st.size());return true;};
    a.wears=[sp,artParts](uint64_t e){uint64_t art=ownSlot(*sp,e,EntityArtPartsOffset,artParts),r=0;return art&&q(*sp,art+ComponentResourceOffset,r)?r:uint64_t(0);};
    a.dress=[identity,inPlace](uint64_t e,uint64_t res){if(identity(e))inPlace(e,res,true);};
    return a;
#endif
}
std::function<bool(uint64_t)> nativeDress(discovery::Sampler& s,std::function<unsigned()> mask,std::function<void(const std::string&)> note){
#ifndef _WIN32
    (void)s;(void)mask;(void)note;throw std::runtime_error("native dress API requires Windows");
#else
    // The three ArtPartsData builders that fill the ArtPartsData's +60, +68 and +70 (each: find or make, cookie, the slot read).
    // Xbox: no cookie, and the ArtPartsData comes in rdx (Steam reaches its builder through a vtable thunk mov rcx,rdx; the
    // Xbox builder sits in the vtable itself and does not read rcx), so it is passed in both (dressCall).
    struct Entry{uint64_t rva;uint8_t slot;};const std::array<Entry,3> entries={{{0x22b2010,0x60},{0x22b1f80,0x68},{0x22b20a0,0x70}}};
    static const codepins::Table dressPins={
        {"dress 60",0x22b2010,{0x40,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0x41,0x60,0x48,0x8b,0xf1,0x48,0x85,0xc0,0x75},
            {{"xbox",{0x40,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x42,0x60,0x48,0x8b,0xf2,0x48,0x85,0xc0,0x75}}}},
        {"dress 68",0x22b1f80,{0x40,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0x41,0x68,0x48,0x8b,0xf1,0x48,0x85,0xc0,0x75},
            {{"xbox",{0x40,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x42,0x68,0x48,0x8b,0xf2,0x48,0x85,0xc0,0x75}}}},
        {"dress 70",0x22b20a0,{0x40,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0x41,0x70,0x48,0x8b,0xf1,0x48,0x85,0xc0,0x75},
            {{"xbox",{0x40,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x42,0x70,0x48,0x8b,0xf2,0x48,0x85,0xc0,0x75}}}}};
    for(auto& p:dressPins)require(codepins::differs(s,p).empty(),"dress function signature differs");
    const uint64_t artParts=s.base+0x3cf2b18;
    // ArtPartsVariation_sExportedApplyArtPartsVariation (22bc100): adds a component built from a resource and applies
    // it. Mask bit 8 gives the body the resident double's art-parts resource (the porter's, 52 parts) this way.
    static const codepins::Pin applyPin={"apply variation",0x22bc100,{0x48,0x83,0xec,0x28,0x48,0x85,0xc9,0x74,0x19,0x48,0x85,0xd2,0x74,0x14,0x41,0xb0,0x01,0xe8,0x7a,0xed,0x08,0x00}};
    require(codepins::differs(s,applyPin).empty(),"apply variation signature differs");
    using ApplyFn=void(*)(uint64_t,uint64_t);auto apply=reinterpret_cast<ApplyFn>(s.base+0x22bc100);
    const uint64_t camera=s.base+0x3d198e8,twin=s.base+game::DSPlayerAKukanEntity::Vtable;
    using MakeFn=uint64_t(*)(uint64_t,uint64_t);
    std::array<MakeFn,3> make;for(unsigned i=0;i<3;++i)make[i]=reinterpret_cast<MakeFn>(s.base+entries[i].rva);
    // Entity SetModel (235e010: entity, ModelResource, blend): the engine's own model swap. Under the entity lock it takes
    // the entity out of the scene, removes the primary ArtPartsData (entity+180) and the old model, builds the new model
    // and an ArtPartsData from ModelResource+30, then puts the entity back (game_offsets.md). Mask 0x10 / 0x20 only.
    static const codepins::Pin setModelPin={"set model",0x235e010,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xd9,
        0x48,0x81,0xec,0xd0,0x00,0x00,0x00,0xc5,0xf8,0x29,0xb4,0x24,0xc0,0x00,0x00,0x00,0x48,0x8b,0x05,0xf4,0x2f,0xc0,0x02,0x48,0x33,0xc4,0x48,0x89,0x45,0x0f,
        0x4c,0x8b,0xb1,0xb8,0x00,0x00,0x00},
        // Xbox: a 0xa0 frame, the same +0xb8 read.
        {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xd9,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,
            0xc5,0xf8,0x29,0xb4,0x24,0x90,0x00,0x00,0x00,0x48,0x8b,0x05,0x64,0xa8,0x52,0x02,0x48,0x33,0xc4,0x48,0x89,0x45,0x07,0x4c,0x8b,0xb9,0xb8,0x00,0x00,0x00}}}};
    const bool setModelOk=codepins::differs(s,setModelPin).empty();
    using SetModelFn=void(*)(uint64_t,uint64_t,float);auto setModel=reinterpret_cast<SetModelFn>(s.base+0x235e010);
    // The in-place art-parts replacement (235d320: entity, ArtPartsDataResource, force) that the porter's
    // DSPlayerStreamingControlComponent calls on the porter and on the resident double (game_offsets.md). Mask 0x80 only.
    static const codepins::Pin inPlacePin={"in-place art parts",0x235d320,{0x40,0x55,0x57,0x41,0x56,0x48,0x8b,0xec,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,0xfd,0x3c,0xc0,0x02,0x48,0x33,0xc4,
        0x48,0x89,0x45,0xe0,0x48,0x8b,0x81,0x80,0x01,0x00,0x00,0x4c,0x8b,0xf2,0x48,0x8b,0xf9,0x48,0x85,0xc0,0x74,0x0f,0x48,0x39,0x50,0x30},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,0x50,0xa4,0x52,0x02,
                0x48,0x33,0xc4,0x48,0x89,0x45,0xf0,0x48,0x8b,0xf9,0xc6,0x45,0xc8,0x00,0x48,0x8b,0x49,0x60}}}};
    const bool inPlaceOk=codepins::differs(s,inPlacePin).empty();
    using InPlaceFn=void(*)(uint64_t,uint64_t,bool);auto inPlace=reinterpret_cast<InPlaceFn>(s.base+0x235d320);
    return [&s,artParts,make,entries,mask,apply,camera,twin,note,setModelOk,setModel,inPlaceOk,inPlace](uint64_t body){
        unsigned m=mask?mask():7;
        auto say=[&note](const std::string& row){if(note)note(row);};
        auto resident=[&]{auto porter=readLocalAnchor(s);return porter.entity?findDouble(s,porter.entity,camera,twin):uint64_t(0);};
        auto report=[&](bool result){
            if(m&DressReport){say(describeBody(s,"made",body,artParts));auto r=resident();if(r&&r!=body)say(describeBody(s,"double",r,artParts));
                auto streaming=readStreamingDouble(s,s.base+StreamingDoubleGlobal);
                say("BODY report streaming double "+hex(streaming)+(streaming&&streaming==r?" (the double)\n":" (not the double)\n"));}
            return result;};
        if(m&DressArtPartsInPlace){
            if(!inPlaceOk){say("BODY art-parts swap refused: in-place replacement signature differs\n");return report(false);}
            return report(dressInPlace(s,body,resident(),artParts,[inPlace](uint64_t b,uint64_t res){inPlace(b,res,true);},say,readLocalAnchor(s).entity));
        }
        if(m&(DressModelExact|DressModelThenApply)){
            if(!setModelOk){say("BODY model swap refused: SetModel signature differs\n");return report(false);}
            ModelSwapCalls calls;calls.setModel=[setModel](uint64_t b,uint64_t model){setModel(b,model,0.f);};
            calls.apply=[apply](uint64_t b,uint64_t res){apply(b,res);};
            return report(dressByModel(s,body,resident(),artParts,m,calls,say));
        }
        uint64_t x=0,v=0,owner=0;
        if(!q(s,body+0x180,x)||!x||!q(s,x,v)||v!=artParts||!q(s,x+game::EntityComponent::Owner,owner)||owner!=body)return report(false);
        if(m&8){
            auto res0=resident();
            uint64_t rx=0,rv=0,res=0;
            if(!res0||res0==body||!q(s,res0+0x180,rx)||!q(s,rx,rv)||rv!=artParts||!q(s,rx+0x30,res)||!res)return report(false);
            uint64_t old=x;apply(body,res);
            // Part 20 of the porter's set draws the long line (game_offsets.md); switching it off at this point does not
            // last, and enforcing it while the body is shown corrupted the model's drawing, so it is left alone.
            // Mask bit 2 with 8: switch off the leftover one-part ArtPartsData's part with the toggle worker 22b8fe0
            // (part, enable, entity, entity model, ArtPartsData), the call EnableModelPartFromHash makes.
            if(m&2){
                if(!partToggleOk(s))return report(false);
                uint32_t count=0;uint64_t arr=0,part=0,model=0;
                if(!s.read(old+0x100,&count,4)||count!=1||!q(s,old+0x108,arr)||!q(s,arr,part)||!part||!q(s,body+game::Entity::Model,model))return report(false);
                partToggleCall(s)(part,false,body,model,old);
            }
            // The apply adds a second ArtPartsData (from the porter's resource) that builds the model components itself.
            // Mask 9 also removes the body's own one-part ArtPartsData (EntityComponent_ExportedRemove, 23618c0).
            if(m&1){
                static const codepins::Pin removePin={"entity component remove",0x23618c0,{0x48,0x85,0xc9,0x74,0x0c,0x48,0x8b,0xd1,0x48,0x8b,0x49,0x48,0xe9}};
                if(!codepins::differs(s,removePin).empty())return report(false);
                using RemoveFn=void(*)(uint64_t);reinterpret_cast<RemoveFn>(s.base+0x23618c0)(old);
            }
            return report(true);
        }
        for(unsigned i=0;i<3;++i){if(!(m&(1u<<i)))continue;dressCall(make[i],x);uint64_t c=0;if(!q(s,x+entries[i].slot,c)||!c)return report(false);}
        return report(true);
    };
#endif
}
std::function<void()> nativeContinueLastSave(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native continue API requires Windows");
#else
    // Xbox app build (docs/design/xbox.md): the same export with the same guard (GameModule slot) and arguments, the
    // application object not passed (its load function reads the object's fields as globals): cmp [GameModule],0;
    // jne ret; mov r8b,0xff; mov dl,0xf; jmp load; ret.
    static const codepins::Table pins={{"continue function",0x2642a00,{0x48,0x83,0x3d,0x10,0x39,0x5a,0x05,0x00,0x75,0x11,0x41,0xb0,0xff,0x48,0x8d,0x0d,0x1c,0x39,0x5a,0x05,0xb2,0x0f,0xe9,0x55,0x20,0xfe,0xff},
        {{"xbox",{0x48,0x83,0x3d,-1,-1,-1,-1,0x00,0x75,0x0a,0x41,0xb0,0xff,0xb2,0x0f,0xe9,-1,-1,-1,-1,0xc3}}}}};
    static codepins::Once checked;checked.require(s,pins,"continue function");
    using ContinueFn=void(*)();auto go=reinterpret_cast<ContinueFn>(s.base+0x2642a00);
    return [go]{go();};
#endif
}
std::function<bool()> nativeGameEvent(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native game event API requires Windows");
#else
    static const codepins::Table pins={{"event function",0x2dd3760,{0x48,0x83,0xec,0x28,0x48,0x8b,0x05,0x1d,0x37,0xe2,0x04,0x48,0x85,0xc0,0x74,0x2d}}};
    static codepins::Once checked;checked.require(s,pins,"event function");
    using EventFn=bool(*)();auto event=reinterpret_cast<EventFn>(s.base+0x2dd3760);
    return [event]{return event();};
#endif
}
bool liveAnimationControl(const discovery::Sampler& s,uint64_t manager,int handle){
    uint64_t slots=0,network=0,holder=0,table=0,object=0;int32_t id=-1;
    if(!manager||handle<0||!s.read(manager+0x58,&slots,8)||!slots||!s.read(slots+uint64_t(handle)*48+8,&id,4))return false;
    if(id==-1)return true;   // the setter stores the value and sends nothing
    if(!s.read(manager+0xa0,&network,8)||!network||!s.read(network+0x40,&holder,8)||!holder||!s.read(holder+8,&table,8)||!table)return false;
    return s.read(table+uint64_t(uint16_t(id))*40+0x10,&object,8)&&object!=0;
}
AnimationTrigger animationTrigger(const discovery::Sampler& s,AnimationTrigger raw){
    return [&s,raw](uint64_t manager,int handle,float seconds){
#ifndef MUTANT_DOUBLE_TRIGGER_LIVE
        if(!liveAnimationControl(s,manager,handle))return;
#endif
        raw(manager,handle,seconds);
    };
}
DoubleApi nativeDoubleApi(discovery::Sampler& s,bool ownBody){
#ifndef _WIN32
    (void)s;(void)ownBody;throw std::runtime_error("native double API requires Windows");
#else
    static const codepins::Table entries={
        {"sleep",0x2361e20,{0x48,0x85,0xc9,0x74,0x2f,0x48,0x8b,0x81,0x88,0,0,0,0x48,0xc1,0xe8,0x08,0x84,0xd2,0x74,0x12,0xa8,0x01,0x75,0x1c,0x48,0x8b,0x01,0x41,0x0f,0xb6,0xd0,0x48,0xff,0xa0,0xa0,0,0,0}},
        {"visible",0x2361e90,{0x48,0x85,0xc9,0x0f,0x85,0xa7,0xd7,0xff,0xff,0xc3}},
        {"place",0x2361ea0,{0x48,0x85,0xc9,0x74,0x1c,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xce,0xe0,0xf7,0xff,0x33,0xd2,0x48,0x8b,0xcb,0xe8,0xa4,0xa0,0xff,0xff}},
        // AnimationManager_Exported{Init,Set}{Bool,Float}AnimationVariable. Xbox: the inits are jumps to a find-or-add made
        // for each type (Steam's shared one, inlined).
        {"init bool variable",0x2397050,{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0xd9,0x48,0x85,0xc9,0x75,0x09,0x8d,0x41,0xff,0x48,0x83,0xc4,0x40,0x5b,0xc3,0x48,0x8d,0x4c,0x24,0x30,0xe8,0x8f,0x39,0x57,0xff},
            {{"xbox",{0xe9,0x8b,0x32,0xff,0xff}}}},
        {"init float variable",0x23970b0,{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0xd9,0x48,0x85,0xc9,0x75,0x09,0x8d,0x41,0xff,0x48,0x83,0xc4,0x40,0x5b,0xc3,0x48,0x8d,0x4c,0x24,0x30,0xe8,0x2f,0x39,0x57,0xff},
            {{"xbox",{0xe9,0x3b,0x31,0xff,0xff}}}},
        {"set float variable",0x2397220,{0x48,0x85,0xc9,0x74,0x33,0x48,0x63,0xc2,0x48,0x8d,0x14,0x40,0x48,0xc1,0xe2,0x04}},
        {"set bool variable",0x23971e0,{0x48,0x85,0xc9,0x74,0x2b,0x48,0x63,0xc2,0x48,0x8d,0x14,0x40,0x48,0xc1,0xe2,0x04}},
        // MorphemeAnimationManager: (re)create its network instance from resource+d8 into manager+a0. Xbox: mov rax,rsp
        // prologue and a 0x130 frame, the reset callee inlined; the same +0x38/+0x48/+0xa0 fields.
        {"network create",0x23a2fc0,{0x48,0x89,0x5c,0x24,0x18,0x55,0x48,0x8d,0x6c,0x24,0xc0,0x48,0x81,0xec,0x40,0x01,0,0,0xc5,0xf8,0x29,0xb4,0x24,0x30},
            {{"xbox",{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x48,0x89,0x78,0x18,0x55,0x48,0x8d,0x68,0xc8,0x48,0x81,0xec,0x30,0x01,0x00,0x00,0xc5,0xf8,0x29,0x70,0xe8}}}},
        // AnimationManager_ExportedTriggerBoolAnimationVariable (manager, handle, seconds): true now, false when it expires.
        {"trigger bool variable",0x2397310,{0x48,0x83,0xec,0x38,0x48,0x85,0xc9,0x74,0x17,0xc5,0xea,0x5f,0x1d,0xef,0xf4,0x82,0x05,0x4c,0x8d,0x44}}};
    // Checked by their first bytes once per image (codepins.h): the code does not change while the game runs, and a scan
    // of the whole code section (~62 MB) cost 170..380 ms on the game thread, which every new body paid (live 2026-11-20).
    static codepins::Once checked;checked.require(s,entries,"double functions");
    // Slot 0 of each class vtable is its type getter; both must match the pinned image.
    const uint64_t camera=s.base+0x3d198e8,twin=s.base+game::DSPlayerAKukanEntity::Vtable,mover=s.base+0x3d0d270;uint64_t g=0;
    require(q(s,camera,g)&&g==s.base+0x242daf0&&q(s,twin,g)&&g==s.base+0x2711a80&&q(s,mover,g)&&g==s.base+0x23b3e40,"double vtables differ from pinned image");
    using SleepFn=void(*)(uint64_t,bool,uint8_t);using VisibleFn=void(*)(uint64_t,bool);
    using InitFn=int(*)(uint64_t,const char*);using SetFloatFn=void(*)(uint64_t,int,float);using SetBoolFn=void(*)(uint64_t,int,bool);
    auto sleep=reinterpret_cast<SleepFn>(s.base+entries[0].rva);auto visible=reinterpret_cast<VisibleFn>(s.base+entries[1].rva);
    auto place=reinterpret_cast<PlaceFn>(s.base+entries[2].rva);
    auto initBool=reinterpret_cast<InitFn>(s.base+entries[3].rva);auto initFloat=reinterpret_cast<InitFn>(s.base+entries[4].rva);
    auto rawSetFloat=reinterpret_cast<SetFloatFn>(s.base+entries[5].rva);auto rawSetBool=reinterpret_cast<SetBoolFn>(s.base+entries[6].rva);
    // The game's setters look the control up in the manager's running network (manager+0xa0 -> +0x40 -> +8, 40-byte
    // entries, object at +0x10) and use it unchecked. When the game takes the body back for an event of its own (seen
    // live after a long teleport) the network is another one and a handle bound before can name an empty entry: the
    // game then read through a null pointer. A control is set only while its entry is there.
    auto live=[&s](uint64_t manager,int handle){return liveAnimationControl(s,manager,handle);};
    auto setFloat=[rawSetFloat,live](uint64_t manager,int handle,float value){if(live(manager,handle))rawSetFloat(manager,handle,value);};
    auto setBool=[rawSetBool,live](uint64_t manager,int handle,bool value){if(live(manager,handle))rawSetBool(manager,handle,value);};
    const uint64_t animator=s.base+0x3d09910;   // MorphemeAnimationManager
    // Handles are per manager; the double's network (sam/references/akukan) has these locomotion controls.
    struct Handles{uint64_t manager=0;int speed=-1,move=-1,moveFloat=-1,moveInterp=-1,crouchRate=-1,basic=-1,isVehicle=-1,vehicleType=-1,vehicleSeat=-1,
        rewind=-1,rewindNoInter=-1,upperReset=-1,turnHeading=-1;bool riding=false;int action[7]={-1,-1,-1,-1,-1,-1,-1};
        int isDead=-1,isDrag=-1,tb0=-1,tb1=-1,tb2=-1,tf0=-1,rewindLong=-1;uint32_t pose=0;uint64_t poseAt=0;
        int isRest=-1,restState=-1,restType=-1,restLoopEnd=-1,tf2=-1,tf8=-1,tb5=-1;
        std::vector<int> mirrorBool,mirrorFloat;std::optional<ds::Animation> applied;bool mirroring=false;};auto handles=std::make_shared<Handles>();
    using TriggerFn=void(*)(uint64_t,int,float);auto trigger=animationTrigger(s,reinterpret_cast<TriggerFn>(s.base+entries[8].rva));
    // The borrowed instance is kept after release and swapped back in on the next borrow of the same manager,
    // so repeated borrows build one instance per double, not one per borrow.
    struct Borrowed{uint64_t manager=0,own=0,instance=0,def=0;};auto borrowed=std::make_shared<Borrowed>();
    using RecreateFn=void(*)(uint64_t);auto recreate=reinterpret_cast<RecreateFn>(s.base+entries[7].rva);
    const uint64_t managerResource=s.base+0x3d0a7e8,networkDef=s.base+0x3ba8a40,floorEffect=s.base+0x3d7db80;
    require(q(s,managerResource,g)&&g==s.base+0x2398f00&&q(s,networkDef,g)&&g==s.base+0x1a4c150&&q(s,floorEffect,g)&&g==s.base+0x2711a40,"animation vtables differ from pinned image");
    struct Effect{uint64_t child=0;bool visible=false,sleeping=false;};
    struct Effects{uint64_t entity=0;std::vector<Effect> recorded;};auto effects=std::make_shared<Effects>();
    auto managerCache=std::make_shared<std::pair<uint64_t,uint64_t>>(0,0);   // entity, its manager
    auto managerOf=[&s,animator,managerCache](uint64_t e)->uint64_t{
        if(managerCache->first==e&&managerCache->second){uint64_t v=0,owner=0;auto m=managerCache->second;
            if(q(s,m,v)&&v==animator&&q(s,m+game::EntityComponent::Owner,owner)&&owner==e)return m;}
        uint32_t count=0;uint64_t list=0;
        require(s.read(e+game::Entity::ComponentCount,&count,4)&&count<=4096&&q(s,e+game::Entity::Components,list),"entity components unreadable");
        for(uint32_t i=0;i<count;++i){uint64_t c=0,v=0,owner=0;if(q(s,list+8*i,c)&&q(s,c,v)&&v==animator&&q(s,c+game::EntityComponent::Owner,owner)&&owner==e){*managerCache={e,c};return c;}}
        return 0;
    };
    auto writable=[](uint64_t at,size_t n){MEMORY_BASIC_INFORMATION info{};
        return VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info)==sizeof info&&info.State==MEM_COMMIT&&info.Protect==PAGE_READWRITE
               &&at+n<=reinterpret_cast<uint64_t>(info.BaseAddress)+info.RegionSize;};
    auto check=[&s,twin](uint64_t e){uint64_t v=0;require(e&&q(s,e,v)&&v==twin,"double identity changed");};
    // The double found last time is re-checked through its links (class, parent camera, the camera's class and its
    // parent porter: 4 reads) instead of walking both child lists every tick; the full walk, with its uniqueness
    // check, still runs at least every 2 s and whenever the link check fails.
    struct FoundDouble{uint64_t player=0,found=0,fullAt=0;};auto foundCache=std::make_shared<FoundDouble>();
    auto findCached=[&s,camera,twin,foundCache](uint64_t p)->uint64_t{
        uint64_t now=GetTickCount64();auto& c=*foundCache;
        if(c.player==p&&c.found&&now>=c.fullAt&&now-c.fullAt<2000){
            uint64_t v=0,cam=0,camVt=0,owner=0;
            if(q(s,c.found,v)&&v==twin&&q(s,c.found+ParentOffset,cam)&&cam&&q(s,cam,camVt)&&camVt==camera&&q(s,cam+ParentOffset,owner)&&owner==p)return c.found;
        }
        c={p,findDouble(s,p,camera,twin),now};return c.found;};
    DoubleApi api{[&s]{return readLocalAnchor(s);},findCached,
        [&s,check](uint64_t e){check(e);return readFlags(s,e);},[&s,check](uint64_t e){check(e);return readEntityPose(s,e);},
        [sleep,check](uint64_t e,bool b){check(e);sleep(e,b,0);},[visible,check](uint64_t e,bool b){check(e);visible(e,b);},
        [place,check](uint64_t e,const Transform& t){check(e);place(e,&t);},
        [&s,check,mover](uint64_t e,const Transform& t){
            check(e);uint64_t m=0,v=0,owner=0;
            require(q(s,e+MoverOffset,m)&&q(s,m,v)&&v==mover&&q(s,m+MoverOwnerOffset,owner)&&owner==e,"double mover identity changed");
            MEMORY_BASIC_INFORMATION info{};auto at=m+MoverTransformOffset;
            require(VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info)==sizeof info&&info.State==MEM_COMMIT&&info.Protect==PAGE_READWRITE
                    &&at+60<=reinterpret_cast<uint64_t>(info.BaseAddress)+info.RegionSize,"double mover not plain writable memory");
            std::memcpy(reinterpret_cast<void*>(at),&t,60);   // position (3 x f64) + rotation (3x3 f32), the entity+c8 layout
        },
        [&s,check,managerOf,handles,initBool,initFloat,setFloat,setBool,trigger,writable](uint64_t e,double speed,uint32_t flags){
            check(e);auto manager=managerOf(e);
            if(!manager)return;   // no animation manager: position-only body
            if(handles->manager!=manager){*handles={};handles->manager=manager;
                // Controls resolve by name against the manager resource's definition (+0xd8), which is the body's own while
                // it runs the porter's network instance: bind against the instance's definition instead, or a control can
                // land on another node (static, game_offsets.md "Vehicle animation entry").
                uint64_t res=0,resDef=0,instance=0,activeDef=0;bool swapped=false;
                if(q(s,manager+0x30,res)&&q(s,res+0xd8,resDef)&&q(s,manager+0xa0,instance)&&instance&&q(s,instance+0x38,activeDef)
                   &&activeDef&&activeDef!=resDef&&writable(res+0xd8,8)){std::memcpy(reinterpret_cast<void*>(res+0xd8),&activeDef,8);swapped=true;}
                handles->speed=initFloat(manager,"Speed");handles->move=initBool(manager,"DSMove");
                handles->moveFloat=initFloat(manager,"Move_Float");handles->moveInterp=initFloat(manager,"Move_Float_Interp");
                for(unsigned k=0;k<7;++k)handles->action[k]=initBool(manager,ActionNames[k]);
                handles->crouchRate=initFloat(manager,"Crouch_Rate");handles->basic=initBool(manager,"Is_BasicAction");
                handles->isVehicle=initBool(manager,"Is_Vehicle");handles->vehicleType=initFloat(manager,"Vehicle_Type");
                handles->vehicleSeat=initFloat(manager,"Vehicle_Seat");handles->rewind=initBool(manager,"Action_Rewind");
                handles->rewindNoInter=initBool(manager,"Action_Rewind_NoInter");handles->upperReset=initBool(manager,"Is_Force_Upper_Reset");
                handles->turnHeading=initFloat(manager,"Turn_Heading");
                handles->isDead=initBool(manager,"Is_Dead");handles->isDrag=initBool(manager,"Is_Drag");
                handles->tb0=initBool(manager,"Temporary_Bool0");handles->tb1=initBool(manager,"Temporary_Bool1");handles->tb2=initBool(manager,"Temporary_Bool2");
                handles->tf0=initFloat(manager,"Temporary_Float0");handles->rewindLong=initBool(manager,"Action_Rewind_Long");
                handles->isRest=initBool(manager,"Is_TakeABreak");handles->restState=initFloat(manager,"TakeABreak_State");
                handles->restType=initFloat(manager,"TakeABreak_Type");handles->restLoopEnd=initBool(manager,"Is_TakeABreak_LoopEnd");
                handles->tf2=initFloat(manager,"Temporary_Float2");handles->tf8=initFloat(manager,"Temporary_Float8");handles->tb5=initBool(manager,"Temporary_Bool5");
                // Every control the partner's porter sends (controls.h), bound the same way.
                handles->mirrorBool.assign(controls::BoolCount,-1);handles->mirrorFloat.assign(controls::FloatCount,-1);
                for(unsigned i=0;i<controls::BoolCount;++i)if(!controls::skipBool(i))handles->mirrorBool[i]=initBool(manager,controls::BoolNames[i]);
                for(unsigned i=0;i<controls::FloatCount;++i)if(!controls::skipFloat(i))handles->mirrorFloat[i]=initFloat(manager,controls::FloatNames[i]);
                if(swapped)std::memcpy(reinterpret_cast<void*>(res+0xd8),&resDef,8);}
            // Riding: the porter network's own vehicle controls (enum 0x19 / 0x1b, set by the game's mount at 0x2772ee9 and
            // 0x2774469); locomotion stays at rest underneath.
            auto type=vehicleAnimationType((flags&VehicleMask)>>VehicleShift);bool riding=type>=0;
            if(handles->isVehicle>=0)setBool(manager,handles->isVehicle,riding);
            if(riding&&handles->vehicleType>=0)setFloat(manager,handles->vehicleType,type);
            if(riding&&handles->vehicleSeat>=0)setFloat(manager,handles->vehicleSeat,0.f);
            // Entering: the game's mount pulses these right after Is_Vehicle (0x2772ef7, 0x2772f05; the action selector
            // pulses Action_Rewind when its bitset changes, 0x2803fa1). Once per entry, not every tick.
            if(riding&&!handles->riding){for(int h:{handles->rewind,handles->rewindNoInter,handles->upperReset})if(h>=0)trigger(manager,h,0.1f);}
            handles->riding=riding;
            // A seated porter shows Is_Actions and Is_Landed (live 2026-11-08, driving a truck); locomotion at rest.
            if(riding){speed=0;flags=(flags&VehicleMask)|ActionsBit|LandedBit;}
            // A pose of the game's own player states (DeadPoseBit, DragPoseBit): the gate open, the state's own writes,
            // the rewind pulses once on entry; with DeadCollapseBit (others_death_pose) Temporary_Bool0 starts 0 for the
            // collapse clip and flips to 1 without a second rewind when DeadCollapseBit clears.
            uint32_t pose=riding?0:(flags&(DeadPoseBit|DeadCollapseBit|DragPoseBit|RestPoseBit));
            {auto ms=uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
             if(pose!=handles->pose){
                 bool wasDead=(handles->pose&DeadPoseBit)!=0,nowDead=(pose&DeadPoseBit)!=0;
                 handles->pose=pose;handles->poseAt=ms;
                 if(wasDead&&nowDead){
                     if(handles->tb0>=0)setBool(manager,handles->tb0,(pose&DeadCollapseBit)==0);
                 }else{
                     if(handles->isDead>=0)setBool(manager,handles->isDead,nowDead);
                     if(handles->isDrag>=0)setBool(manager,handles->isDrag,(pose&DragPoseBit)!=0);
                     for(int h:{handles->tb1,handles->tb2})if(h>=0)setBool(manager,h,false);
                     if(handles->tb0>=0)setBool(manager,handles->tb0,nowDead&&(pose&DeadCollapseBit)==0);
                     if(handles->tf0>=0)setFloat(manager,handles->tf0,(pose&DragPoseBit)?90.f:0.f);
                     // Rest (state 22's entry, research-pose): the sitting loop; leaving, the loop's end first.
                     bool rest=(pose&RestPoseBit)!=0;
                     if(handles->restLoopEnd>=0)setBool(manager,handles->restLoopEnd,!rest&&handles->isRest>=0);
                     if(handles->isRest>=0)setBool(manager,handles->isRest,rest);
                     if(handles->restState>=0)setFloat(manager,handles->restState,rest?1.f:0.f);
                     if(handles->restType>=0)setFloat(manager,handles->restType,0.f);
                     if(handles->tf2>=0)setFloat(manager,handles->tf2,0.f);
                     if(handles->tf8>=0)setFloat(manager,handles->tf8,rest?1.f:0.f);
                     if(handles->tb5>=0)setBool(manager,handles->tb5,rest);
                     if(pose){if(handles->rewind>=0)trigger(manager,handles->rewind,0.1f);
                         if((pose&(DragPoseBit|RestPoseBit))&&handles->rewindLong>=0)trigger(manager,handles->rewindLong,0.1f);}}}
             (void)ms;}
            if(pose){speed=0;flags=ActionsBit|LandedBit|((pose&RestPoseBit)?FlagCrouchBit:0);}
            // The partner's own controls (mirror, below) say everything, his Speed included.
            if(handles->mirroring&&!riding&&!pose)return;
            bool moving=speed>MovingSpeed;
            if(handles->speed>=0)setFloat(manager,handles->speed,float(speed));
            if(handles->move>=0)setBool(manager,handles->move,moving);
            if(handles->moveFloat>=0)setFloat(manager,handles->moveFloat,moving?1.f:0.f);
            if(handles->moveInterp>=0)setFloat(manager,handles->moveInterp,moving?1.f:0.f);
            for(unsigned k=0;k<7;++k)if(handles->action[k]>=0){
                bool on=flags&ActionBits[k];if(ActionBits[k]==FlagSprintBit)on=on&&moving;
                setBool(manager,handles->action[k],on);
            }
            if(handles->crouchRate>=0)setFloat(manager,handles->crouchRate,(flags&FlagCrouchBit)?1.f:0.f);
            if(handles->basic>=0)setBool(manager,handles->basic,!(flags&ActionsBit));
        },
        [&s,check,managerOf,handles,borrowed,recreate,managerResource,networkDef,writable](uint64_t e,uint64_t player)->uint64_t{
            check(e);auto dm=managerOf(e),pm=managerOf(player);if(!dm||!pm)return 0;
            uint64_t dres=0,pres=0,v=0,ddef=0,pdef=0,old=0,now=0;
            require(q(s,dm+0x30,dres)&&q(s,dres,v)&&v==managerResource&&q(s,pm+0x30,pres)&&q(s,pres,v)&&v==managerResource,"animation manager resource identity");
            require(q(s,dres+0xd8,ddef)&&q(s,ddef,v)&&v==networkDef&&q(s,pres+0xd8,pdef)&&q(s,pdef,v)&&v==networkDef,"network definition identity");
            if(ddef==pdef||!q(s,dm+0xa0,old)||!old)return 0;
            if(borrowed->manager==dm&&borrowed->own==old&&borrowed->def==pdef&&borrowed->instance&&q(s,borrowed->instance+0x38,v)&&v==pdef){
                require(writable(dm+0xa0,8),"double manager not plain writable memory");
                std::memcpy(reinterpret_cast<void*>(dm+0xa0),&borrowed->instance,8);handles->manager=0;return old;
            }
            require(writable(dres+0xd8,8),"double manager resource not plain writable memory");
            // The definition is read only while the instance is built; the resource is restored at once.
            std::memcpy(reinterpret_cast<void*>(dres+0xd8),&pdef,8);recreate(dm);std::memcpy(reinterpret_cast<void*>(dres+0xd8),&ddef,8);
            require(q(s,dm+0xa0,now)&&now&&now!=old&&q(s,now+0x38,v)&&v==pdef,"network instance not rebuilt");
            *borrowed={dm,old,now,pdef};handles->manager=0;return old;   // variable handles are looked up again for the new network
        },
        [&s,check,managerOf,handles,borrowed,writable](uint64_t e,uint64_t original){
            check(e);auto dm=managerOf(e);require(dm&&writable(dm+0xa0,8),"double manager unavailable for restore");
            uint64_t now=0;if(borrowed->manager==dm&&q(s,dm+0xa0,now))borrowed->instance=now;   // kept for the next borrow
            std::memcpy(reinterpret_cast<void*>(dm+0xa0),&original,8);handles->manager=0;
        },
        // show=false: on the first call of a borrow record each floor effect's visibility, then hide any that are visible.
        // show=true: put every recorded effect back to its recorded visibility.
        // Waking the double wakes its children, and an awake floor effect shows itself every frame, so they are put back
        // to sleep as well as hidden. show=true restores each recorded effect's visibility and sleep state.
        [&s,check,visible,sleep,floorEffect,effects](uint64_t e,bool show){
            check(e);
            auto ours=[&](uint64_t c){uint64_t v=0,parent=0;return q(s,c,v)&&v==floorEffect&&q(s,c+ParentOffset,parent)&&parent==e;};
            auto flags=[&](uint64_t c){uint64_t f=0;q(s,c+FlagsOffset,f);return f;};
            if(show){
                if(effects->entity==e)for(auto& r:effects->recorded)if(ours(r.child)){
                    auto f=flags(r.child);
                    if(bool(f&FlagSleeping)!=r.sleeping)sleep(r.child,r.sleeping,0);
                    if(bool(f&FlagVisible)!=r.visible)visible(r.child,r.visible);
                }
                *effects={};return;
            }
            bool first=effects->entity!=e;if(first)*effects={e,{}};
            uint64_t c=0;q(s,e+FirstChildOffset,c);
            for(unsigned n=0;c&&n<MaxChildren;++n){
                if(ours(c)){auto f=flags(c);
                    if(first)effects->recorded.push_back({c,bool(f&FlagVisible),bool(f&FlagSleeping)});
                    if(f&FlagVisible)visible(c,false);
                    if(!(f&FlagSleeping))sleep(c,true,0);
                }
                if(!q(s,c+NextSiblingOffset,c))break;
            }
        }};
    if(ownBody){   // what a made body brings with it stays hidden with the body (double.h, OwnParts)
        const uint64_t odradekArm=s.base+0x3da2ee8;   // DSOdradekArmEntity
        OwnPartsApi o;
        o.list=[&s,odradekArm,floorEffect](uint64_t body){return readOwnParts(s,body,odradekArm,floorEffect);};
        o.same=[&s](const BodyPart& p){uint64_t v=0,parent=0;return q(s,p.entity,v)&&v==p.vtable&&q(s,p.entity+ParentOffset,parent)&&parent==p.parent;};
        o.flags=[&s](uint64_t e){uint64_t f=0;q(s,e+FlagsOffset,f);return f;};
        o.visible=[visible](uint64_t e,bool b){visible(e,b);};o.sleep=[sleep](uint64_t e,bool b){sleep(e,b,0);};
        auto held=std::make_shared<OwnParts>(std::move(o));
        api.parts=[held](uint64_t body,bool show){if(show)held->show(body);else held->hide(body);};
    }
    // The rider's steering (Turn_Heading, enum 0x04 in the porter's network; the game writes it from the vehicle's
    // steering at 0x2776680..0x27766c0) while the partner rides.
    api.mirror=[check,managerOf,handles,setFloat,setBool,trigger](uint64_t e,const ds::Animation* a,bool fresh){
        check(e);auto manager=managerOf(e);
        if(!manager||handles->manager!=manager){handles->mirroring=false;handles->applied.reset();return;}
        std::vector<controls::Write> writes;
        if(a)writes=controls::plan(handles->applied?&*handles->applied:nullptr,*a,fresh);
        else if(handles->applied)writes=controls::clear(*handles->applied);
        for(const auto& w:writes){
            int h=w.isBool?handles->mirrorBool[w.index]:handles->mirrorFloat[w.index];if(h<0)continue;
            if(w.trigger)trigger(manager,h,0.1f);else if(w.isBool)setBool(manager,h,w.value!=0);else setFloat(manager,h,w.value);
        }
        if(a){handles->applied=*a;handles->mirroring=true;}else{handles->applied.reset();handles->mirroring=false;}
    };
    api.steer=[check,managerOf,handles,setFloat](uint64_t e,float degrees){
        check(e);auto manager=managerOf(e);
        if(manager&&handles->manager==manager&&handles->turnHeading>=0)setFloat(manager,handles->turnHeading,degrees);};
    return api;
#endif
}
}
