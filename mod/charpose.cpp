// Poses on character bodies (charpose.h). Ported with permission from Stranded Together
// (TrollTaylor/stranded-together@781ee2a): native/mod/real_body.cpp (pose), the order latch, fit, then write.
#include "charpose.h"
#include <memory>
#include <sstream>
namespace mod::charpose {
const char* modeText(Mode m){
    switch(m){case Mode::Latching:return "latching";case Mode::Identity:return "identity";case Mode::Fitted:return "fitted";case Mode::Unposed:return "unposed";}
    return "?";}
bool Poser::release(uint64_t player,Slot& s){
    (void)player;bool drained=true;
#ifndef MUTANT_CHARPOSE_NOT_REMOVED
    if(s.registered&&api_.remove)drained=api_.remove(s.t.model);
#endif
    s.registered=false;return drained;}
bool Poser::put(uint64_t player,Slot& s,const charfit::Frame* latched){
    animpose::Registration r;
#ifdef MUTANT_CHARPOSE_WRONG_ENTITY
    r.entity=s.t.entity+16;   // the mutant: the pose goes to another entity's model
#else
    r.entity=s.t.entity;
#endif
    r.model=s.t.model;r.skeleton=s.t.skeleton;r.joints=s.t.joints;r.rig=s.rig;r.fit=s.fit;r.latch=latched;
    (void)player;
    return api_.add&&api_.add(r);}
void Poser::tick(uint64_t now,const std::vector<Player>& players,const std::vector<std::string>& poseNames){
    std::map<uint64_t,const Player*> by;
    for(const auto& p:players)if(p.body.entity)by[p.player]=&p;
    for(auto it=slots_.begin();it!=slots_.end();){
        auto w=by.find(it->first);
        if(w==by.end()||w->second->body.entity!=it->second.t.entity||w->second->body.model!=it->second.t.model){release(it->first,it->second);it=slots_.erase(it);}
        else ++it;}
    for(const auto& [id,p]:by){
        auto it=slots_.find(id);
        if(it==slots_.end()){
            Slot s;s.t=p->body;s.sameSkeleton=p->sameSkeleton;
#ifdef MUTANT_CHARPOSE_IDENTITY_SKIPPED
            s.sameSkeleton=false;   // the mutant: a body on Sam's own skeleton is latched and fitted like any other
#endif
            if(s.sameSkeleton){
                s.mode=Mode::Identity;s.rig=animpose::identityRig(s.t.joints);
                s.fit=charfit::computeFit({},s.rig,s_.params,true);s.fit.armSpreadDeg=p->armSpreadDeg;s.ready=true;
            }else{
                std::vector<std::string> names;
                if(!api_.names||!api_.names(s.t,names)||names.size()!=s.t.joints)s.rig=charfit::Rig{};
                else s.rig=charfit::makeRig(poseNames,names,s_.params);
                s.latch=std::make_unique<charfit::Latch>(s.t.joints,s.rig,s_.params);
                s.mode=Mode::Latching;
            }
            it=slots_.emplace(id,std::move(s)).first;}
        Slot& s=it->second;
        // A body that is not shown (the player is hidden) is not written to: out of the hook, kept for when it is shown again
        // (its latch is not taken again: the buffer then holds our own writes).
        if(!p->shown){if(s.registered)release(id,s);continue;}
        if(!s.since)s.since=now?now:1;
        if(p->posed)s.everPosed=true;
        if(s.mode==Mode::Latching&&s.latch){
            // The body's own bind pose, read before any write of ours (the body is not in the hook yet).
            charfit::Frame f;
            if(api_.readLocal&&api_.readLocal(s.t,f))s.latch->feed(f);
            else s.latch->feed(charfit::Frame{});   // an unreadable frame is a frame seen
#ifdef MUTANT_CHARPOSE_LATCH_IGNORED
            const bool finished=true;   // the mutant: the fit is made from whatever came first
            const bool good=true;
#else
            const bool finished=s.latch->done();
            const bool good=s.latch->ok();
#endif
            if(finished){
                if(!good){
                    s.mode=Mode::Unposed;
                    say("CHARACTER pose: the bind pose of player "+std::to_string(id)+"'s body could not be latched ("+std::to_string(s.latch->seen())+" frames seen, none plausible); it stays shown unposed\n");
                }else{
                    s.latched=s.latch->frame();
                    s.fit=charfit::computeFit(s.latched,s.rig,s_.params,false);
#ifndef MUTANT_CHARPOSE_ARM_SPREAD_DROPPED
                    s.fit.armSpreadDeg=p->armSpreadDeg;
#endif
                    s.hasLatched=true;s.ready=true;s.mode=Mode::Fitted;
                    std::ostringstream o;o<<"CHARACTER pose: player "<<id<<"'s body latched over "<<s.latch->good()<<" frames, hips ratio "<<s.fit.ratio<<(s.fit.legUsed?" (legs)":"")<<(s.fit.clamped?" (clamped)":"")<<"\n";say(o.str());}}}
        else if(s.mode==Mode::Unposed){
#ifdef MUTANT_CHARPOSE_FAIL_LOG_REPEATS
            say("CHARACTER pose: the bind pose of player "+std::to_string(id)+"'s body could not be latched; it stays shown unposed\n");
#endif
        }
        // In the hook once the data is ready (identity: at once; fitted: after the latch); a full table is tried again later.
        if(s.ready&&!s.registered&&now>=s.retryAt){
            if(put(id,s,s.hasLatched?&s.latched:nullptr)){s.registered=true;s.full=false;}
            else{
                s.full=true;s.retryAt=now+s_.retryMs;
                if(!s.told){s.told=true;say("CHARACTER pose: body of player "+std::to_string(id)+" could not be put in the animate hook's table; it stays shown unposed and is tried again\n");}}}
        // A body that is shown and has had no pose for the wait is said once.
        if(!s.everPosed&&!s.waitTold&&now>=s.since+s_.poseWaitMs){
#ifndef MUTANT_CHARPOSE_WAIT_NOT_LOGGED
            s.waitTold=true;
            say("CHARACTER pose: player "+std::to_string(id)+"'s body has had no pose "+std::to_string(now-s.since)+" ms after it was shown ("+modeText(s.mode)+")\n");
#endif
        }}}
bool Poser::detach(uint64_t entity){
    bool drained=true;
    for(auto it=slots_.begin();it!=slots_.end();++it)if(it->second.t.entity==entity){
        drained=release(it->first,it->second);slots_.erase(it);break;}
    return drained;}
void Poser::forget(){
    for(auto& [id,s]:slots_)release(id,s);
    slots_.clear();}
bool Poser::registered(uint64_t player) const {auto it=slots_.find(player);return it!=slots_.end()&&it->second.registered;}
std::optional<animpose::Registration> Poser::registration(uint64_t player) const {
    auto it=slots_.find(player);
    if(it==slots_.end()||!it->second.registered)return std::nullopt;
    const Slot& s=it->second;animpose::Registration r;
    r.entity=s.t.entity;r.model=s.t.model;r.skeleton=s.t.skeleton;r.joints=s.t.joints;r.rig=s.rig;r.fit=s.fit;r.latch=s.hasLatched?&s.latched:nullptr;
    return r;}
Mode Poser::mode(uint64_t player) const {auto it=slots_.find(player);return it==slots_.end()?Mode::Unposed:it->second.mode;}
std::string Poser::status() const {
    std::ostringstream o;bool first=true;
    for(const auto& [id,s]:slots_){
        uint64_t w=0,r=0;if(api_.counts&&s.registered)api_.counts(s.t.model,w,r);
        o<<(first?"":"; ")<<"player "<<id<<" "<<modeText(s.mode)<<(s.full?" (table full)":"")<<" poses "<<w<<" refused "<<r;
        if(s.latch)o<<" latch "<<s.latch->good()<<"/"<<s.latch->seen();
        o<<" ratio "<<s.fit.ratio;first=false;}
    return o.str();}
}
