#include "perceive.h"
#include <algorithm>
#include <cmath>
namespace mod::perceive {
bool maySettle(const std::vector<Bystander>& others){
#ifndef MUTANT_PERCEIVE_SETTLE_ALWAYS
    for(const auto& o:others)if(!o.calm&&!(o.metres>BystanderM))return false;
#else
    (void)others;
#endif
    return true;}
const char* name(Why w){
    switch(w){case Why::Ok:return "ok";case Why::NotShown:return "not shown";case Why::NoBody:return "no body";case Why::Down:return "down";
        case Why::Cutscene:return "cutscene";case Why::SafeZone:return "safe zone";case Why::Loading:return "loading";case Why::NoSam:return "no porter";
        case Why::Stale:return "stale";case Why::Far:return "far";case Why::Capped:return "capped";}
    return "?";}
bool hard(Why w){
#ifndef MUTANT_PERCEIVE_SOFT_HARD
    return w!=Why::Ok&&w!=Why::Stale&&w!=Why::Far&&w!=Why::Capped;
#else
    return w==Why::NotShown;   // the mutant: a body that went down, into a cutscene or a safe zone keeps its stimulus for SoftReleaseMs
#endif
}
Why eligible(const Player& p,const Gate& g,bool holding){
    if(g.loading)return Why::Loading;
    if(!g.samReady)return Why::NoSam;
#ifndef MUTANT_PERCEIVE_SHOWN
    if(!p.shown)return Why::NotShown;
#endif
    if(!p.bodyLive)return Why::NoBody;
#ifndef MUTANT_PERCEIVE_DOWN
    if(!p.able)return Why::Down;
#endif
#ifndef MUTANT_PERCEIVE_CUTSCENE
    if(p.cutscene)return Why::Cutscene;
#endif
#ifndef MUTANT_PERCEIVE_SAFE
    if(p.safeZone)return Why::SafeZone;
#endif
    if(p.poseAgeMs>PoseFreshMs)return Why::Stale;
#ifndef MUTANT_PERCEIVE_RADIUS_KEEP
    const double reach=holding?RadiusM+RadiusKeepM:RadiusM;
#else
    const double reach=RadiusM;
#endif
    if(!(p.enemyM<=reach))return Why::Far;
    return Why::Ok;}
size_t Tracker::held() const {size_t n=0;for(const auto& [id,r]:t_)n+=r.held;return n;}
void Tracker::failed(uint64_t player,uint64_t now){
    auto& r=t_[player];if(r.held){r.held=false;if(made)--made;}
    r.retryAt=now+RetryMs;++refused;}
void Tracker::forget(){t_.clear();}
std::vector<Order> Tracker::tick(uint64_t now,const Gate& g,const std::vector<Player>& players){
    std::vector<Order> out;std::set<uint64_t> seen;
    std::vector<const Player*> make;
    for(const auto& p:players){
        if(!p.id||!seen.insert(p.id).second)continue;
        auto& r=t_[p.id];const Why why=eligible(p,g,r.held);
        if(why==Why::Ok){
            r.softSince=0;
#ifndef MUTANT_PERCEIVE_RETRY
            if(!r.held&&now>=r.retryAt)make.push_back(&p);
#else
            if(!r.held)make.push_back(&p);
#endif
            continue;}
        if(!r.held){r.softSince=0;continue;}
#ifndef MUTANT_PERCEIVE_SOFT_NOWAIT
        if(!hard(why)){
            if(!r.softSince)r.softSince=now;
            if(now<r.softSince||now-r.softSince<SoftReleaseMs)continue;}
#endif
        r.held=false;r.softSince=0;++released;out.push_back({Order::Release,p.id,why});}
    // A body that left the list (a player who went) loses its stimulus at once.
    for(auto& [id,r]:t_)if(r.held&&!seen.count(id)){r.held=false;r.softSince=0;++released;out.push_back({Order::Release,id,Why::NotShown});}
    // The nearest enemies first (then the lowest id), as many as the cap leaves room for.
    std::sort(make.begin(),make.end(),[](const Player* a,const Player* b){return a->enemyM!=b->enemyM?a->enemyM<b->enemyM:a->id<b->id;});
    size_t room=held()<MaxStimuli?MaxStimuli-held():0;
#ifdef MUTANT_PERCEIVE_CAP
    room=make.size();
#endif
    for(const Player* p:make){
        if(!room)continue;   // no order: the body waits for a free place
        --room;auto& r=t_[p->id];r.held=true;++made;out.push_back({Order::Make,p->id,Why::Ok});}
    // Forget records of players long gone and not held (bounded memory).
    for(auto it=t_.begin();it!=t_.end();)it=(!it->second.held&&!seen.count(it->first)&&it->second.retryAt<=now)?t_.erase(it):std::next(it);
    return out;}
std::array<float,4> velocity(Motion& m,const Vec3& at,uint64_t now){
    std::array<float,4> v{0,0,0,0};
    const bool finiteAt=std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2]);
    if(!finiteAt){m.have=false;return v;}
    if(m.have&&now>m.ms&&now-m.ms<=1000){
        const double dx=at[0]-m.at[0],dy=at[1]-m.at[1],dz=at[2]-m.at[2],d=std::sqrt(dx*dx+dy*dy+dz*dz);
#ifndef MUTANT_PERCEIVE_JUMP
        if(d<=JumpM){
#else
        if(true){
#endif
            const double dt=double(now-m.ms)/1000.0;double vx=dx/dt,vy=dy/dt,vz=dz/dt;
            const double s=std::sqrt(vx*vx+vy*vy+vz*vz);
#ifndef MUTANT_PERCEIVE_SPEED
            if(s>SpeedMaxMps){const double k=SpeedMaxMps/s;vx*=k;vy*=k;vz*=k;}
#endif
            v={float(vx),float(vy),float(vz),0};}}
    m.have=true;m.at=at;m.ms=now;return v;}
Vec3 stimulusPlace(const Vec3& body,float height){
#ifndef MUTANT_PERCEIVE_HEIGHT
    if(!(std::fabs(height)<=HeightMaxM))height=0;   // a NaN fails the comparison too
#endif
    return {body[0],body[1],body[2]+double(height)};}
const char* name(PickWhy w){
    switch(w){case PickWhy::None:return "none";case PickWhy::Only:return "only visible";case PickWhy::Sticky:return "sticky";case PickWhy::HitBy:return "hit by";
        case PickWhy::Nearer:return "nearer";case PickWhy::Default:return "default";case PickWhy::Gone:return "gone";}
    return "?";}
double score(const Cand& c){
#ifndef MUTANT_PERCEIVE_PICK_THREAT
    const double t=std::isfinite(c.threat)?std::clamp(c.threat,0.0,authority::ThreatCap):0;
    return c.metres-authority::ThreatM*t;
#else
    return c.metres;
#endif
}
Choice Picker::pick(uint64_t enemy,const std::vector<Cand>& cands,uint64_t now){
    S& s=t_[enemy];s.last=now;
    for(const auto& c:cands)
#ifndef MUTANT_PERCEIVE_PICK_UNABLE
        if(c.seen&&c.able)s.seen[c.player]=now;
#else
        if(c.seen)s.seen[c.player]=now;
#endif
    auto fresh=[&](const Cand& c){
#ifndef MUTANT_PERCEIVE_PICK_UNABLE
        if(!c.able)return false;
#endif
        const auto it=s.seen.find(c.player);
#ifndef MUTANT_PERCEIVE_PICK_FRESH
        return it!=s.seen.end()&&now>=it->second&&now-it->second<=FreshMs;
#else
        return it!=s.seen.end();
#endif
    };
    auto recent=[&](const Cand& c){return c.hitAt!=0&&now>=c.hitAt&&now-c.hitAt<=HitRecentMs;};
    std::vector<const Cand*> f;const Cand* cur=nullptr;
    for(const auto& c:cands){if(c.player==s.cur)cur=&c;if(fresh(c))f.push_back(&c);}
    const bool curFresh=cur&&fresh(*cur);
    uint64_t next=s.cur;PickWhy why=PickWhy::None;
    auto latestHit=[&](const Cand* skip)->const Cand*{const Cand* h=nullptr;
        for(const Cand* c:f){if(c!=skip&&recent(*c)&&(!h||c->hitAt>h->hitAt||(c->hitAt==h->hitAt&&c->player<h->player)))h=c;}
        return h;};
    auto bestScore=[&](const Cand* skip,bool& tie)->const Cand*{const Cand* b=nullptr;
        for(const Cand* c:f){if(c==skip)continue;
            if(!b){b=c;continue;}
            const double d=score(*c)-score(*b);
            if(d<-1e-9||(std::fabs(d)<=1e-9&&((c->self&&!b->self)||(c->self==b->self&&c->player<b->player))))b=c;}
        tie=false;
        if(b)for(const Cand* c:f)if(c!=skip&&c!=b&&std::fabs(score(*c)-score(*b))<=1e-9)tie=true;
        return b;};
    if(curFresh){
        why=PickWhy::Sticky;
        const Cand* h=latestHit(cur);
#ifndef MUTANT_PERCEIVE_PICK_HIT_HOLD
        const bool heldLong=now>=s.since&&now-s.since>=MinHoldMs;
#else
        const bool heldLong=true;
#endif
        if(h&&h->hitAt>s.since&&heldLong){next=h->player;why=PickWhy::HitBy;}
#ifndef MUTANT_PERCEIVE_PICK_STICKY
        else{bool tie=false;const Cand* b=bestScore(cur,tie);
#ifndef MUTANT_PERCEIVE_PICK_MINKEEP
            const bool kept=now>=s.since&&now-s.since>=authority::MinKeepMs;
#else
            const bool kept=true;
#endif
#ifndef MUTANT_PERCEIVE_PICK_HYSTERESIS
            const double margin=authority::HysteresisM;
#else
            const double margin=0;
#endif
            if(b&&kept&&score(*b)<score(*cur)-margin){next=b->player;why=PickWhy::Nearer;}}
#else
        (void)bestScore;
#endif
    }else if(f.size()==1){next=f[0]->player;why=PickWhy::Only;}
    else if(f.size()>1){
        if(const Cand* h=latestHit(nullptr)){next=h->player;why=PickWhy::HitBy;}
        else{bool tie=false;const Cand* b=bestScore(nullptr,tie);next=b->player;why=tie?PickWhy::Default:PickWhy::Nearer;}}
    else{
        // Nobody seen: a recent hit by an able player names him, else nothing (the game's own order stands).
        const Cand* h=nullptr;for(const auto& c:cands)if(c.able&&recent(c)&&(!h||c.hitAt>h->hitAt))h=&c;
        if(h){next=h->player;why=PickWhy::HitBy;}
        else{next=0;why=s.cur?PickWhy::Gone:PickWhy::None;}}
    Choice r;r.player=next;r.why=why;r.changed=next!=s.cur;
    if(r.changed){s.since=now;++changes;}
    s.cur=next;
    // The seen table keeps only the candidates asked about this call or recently.
    for(auto it=s.seen.begin();it!=s.seen.end();)it=now>=it->second&&now-it->second>FreshMs*4?s.seen.erase(it):std::next(it);
    return r;}
void Picker::prune(uint64_t now,uint64_t maxAgeMs){for(auto it=t_.begin();it!=t_.end();)it=(now>=it->second.last&&now-it->second.last>maxAgeMs)?t_.erase(it):std::next(it);}
Plan planBucket(const std::vector<uint64_t>& owners,uint64_t self,uint64_t choice,const std::set<uint64_t>& blocked,bool choiceFresh){
    Plan p;if(owners.empty())return p;
    auto isBlocked=[&](uint64_t o){
#ifndef MUTANT_PERCEIVE_BUCKET_BLOCKED
        return o!=self&&blocked.count(o)!=0;
#else
        (void)o;return false;
#endif
    };
    if(choice&&!isBlocked(choice)){
        if(owners[0]==choice)return p;
        for(size_t i=1;i<owners.size();++i)
#ifndef MUTANT_PERCEIVE_BUCKET_FRONT
            if(owners[i]==choice){p.act=Plan::Front;p.index=i;return p;}
#else
            if(owners[i]==choice){p.act=Plan::Front;p.index=i-1;return p;}
#endif
        // The pick is not in this call's bucket but was seen a moment ago: the bucket is held back so that the game does not turn to
        // another player for the frames the pick is hidden.
#ifndef MUTANT_PERCEIVE_BUCKET_NOHOLD
        if(choiceFresh){p.act=Plan::Clear;return p;}
#endif
    }
    if(isBlocked(owners[0])){
        for(size_t i=1;i<owners.size();++i)if(!isBlocked(owners[i])){p.act=Plan::Front;p.index=i;return p;}
        p.act=Plan::Clear;}
    return p;}
}
