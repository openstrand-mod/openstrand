#include "fights.h"
#include "../common/random.h"
#include "fast_timers.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
namespace mod::fights {
namespace bc=ds::broadcast;
namespace {
using ds::relay::detail::put;using ds::relay::detail::get;
constexpr float Floor=bts::HealthSync::Floor,Least=bts::HealthSync::Least,FinishSlack=bts::HealthSync::FinishSlack;
constexpr double Tau=6.283185307179586;
std::string text(float v){char b[32];std::snprintf(b,sizeof b,"%.2f",double(v));return b;}
}
std::vector<uint8_t> encode(const State& s){
    std::vector<uint8_t> b;if(s.lives.size()>MaxCatchers)return b;
    b.push_back(1);b.push_back(uint8_t(s.phase));b.push_back(uint8_t(s.lives.size()));b.push_back(0);
    for(float l:s.lives)put(b,uint16_t(std::lround(std::clamp(std::isfinite(l)?l:0.f,0.f,100.f)*100)),2);
    if(s.handoff&&s.receipts.size()<=32){
        b[0]=2;b.push_back(uint8_t(s.receipts.size()));
        for(auto& [token,r]:s.receipts){
            put(b,token,8);b.push_back(uint8_t(r.damage.size()));b.push_back(r.killed?1:0);put(b,r.caught,2);
            for(float d:r.damage)put(b,uint32_t(std::lround(d*1000)),4);}
        // Large historical ledgers cannot be transferred in one datagram: retain ordinary sharing, release on departure.
        if(b.size()>1076){State plain=s;plain.handoff=false;plain.receipts.clear();return encode(plain);}}
    return b;}
std::optional<State> decodeState(const std::vector<uint8_t>& b){
    if(b.size()<4||(b[0]!=1&&b[0]!=2)||b[1]<1||b[1]>3||b[2]>MaxCatchers||b[3]||b.size()<4+2*size_t(b[2]))return std::nullopt;
    State s;s.phase=Phase(b[1]);
    for(size_t i=0;i<b[2];++i){auto v=get(b.data()+4+2*i,2);if(v>10000)return std::nullopt;s.lives.push_back(float(v)/100.f);}
    size_t o=4+2*size_t(b[2]);s.handoff=b[0]==2;
    if(s.handoff){
        if(o>=b.size())return std::nullopt;
        size_t count=b[o++];if(count>32)return std::nullopt;
        for(size_t i=0;i<count;++i){
            if(o+12>b.size())return std::nullopt;
            auto token=get(b.data()+o,8);size_t n=b[o+8];Receipt r;r.killed=b[o+9]!=0;r.caught=uint16_t(get(b.data()+o+10,2));
            if(!token||s.receipts.count(token)||n>MaxCatchers||b[o+9]>1||o+12+4*n>b.size())return std::nullopt;
            o+=12;for(size_t j=0;j<n;++j,o+=4){auto d=get(b.data()+o,4);if(d>1000000000)return std::nullopt;r.damage.push_back(float(d)/1000.f);}
            s.receipts.emplace(token,std::move(r));}}
    if(o!=b.size())return std::nullopt;
    return s;}
std::vector<uint8_t> encodePlaces(const std::vector<Place>& v){
    std::vector<uint8_t> b;if(v.empty()||v.size()>MaxCatchers)return b;
    for(auto& p:v){for(double c:p.pos)if(!std::isfinite(c)||std::fabs(c)>PlaceCoordMax)return b;
        if(!std::isfinite(p.yaw))return b;
        for(float x:p.vel)if(!std::isfinite(x))return b;}
    b.reserve(2+PlaceBytes*v.size());b.push_back(PlaceFormat);b.push_back(uint8_t(v.size()));
    for(auto& p:v){
        put(b,p.key,8);
        for(double c:p.pos)put(b,uint32_t(int32_t(std::llround(c*100.0))),4);
        double t=std::fmod(double(p.yaw),Tau);if(t<0)t+=Tau;
        put(b,uint16_t(uint32_t(std::lround(t/(Tau)*65536.0))&0xffff),2);
        for(float x:p.vel)put(b,uint16_t(int16_t(std::clamp<long>(std::lround(double(x)*100.0),-32767,32767))),2);}
    return b;}
std::optional<std::vector<Place>> decodePlaces(const std::vector<uint8_t>& b){
    if(b.size()<2||b[0]!=PlaceFormat||b[1]<1||b[1]>MaxCatchers||b.size()!=2+PlaceBytes*size_t(b[1]))return std::nullopt;
    std::vector<Place> v;
    for(size_t i=0;i<b[1];++i){
        const uint8_t* q=b.data()+2+PlaceBytes*i;Place p;p.key=get(q,8);
        for(unsigned k=0;k<3;++k){p.pos[k]=double(int32_t(uint32_t(get(q+8+4*k,4))))/100.0;if(std::fabs(p.pos[k])>PlaceCoordMax)return std::nullopt;}
        double y=double(get(q+20,2))/65536.0*Tau;if(y>Tau/2)y-=Tau;p.yaw=float(y);
        for(unsigned k=0;k<3;++k)p.vel[k]=float(int16_t(uint16_t(get(q+22+2*k,2))))/100.f;
        v.push_back(p);}
    return v;}
std::vector<uint8_t> encodeNear(const Near& n){
    std::vector<uint8_t> b{NearFormat,uint8_t(n.ready?1:0)};
    uint16_t d=0xffff;if(std::isfinite(n.distance)&&n.distance>=0)d=uint16_t(std::min<long>(std::lround(n.distance*10.0),0xfffe));
    put(b,d,2);return b;}
std::optional<Near> decodeNear(const std::vector<uint8_t>& b){
    if(b.size()!=4||b[0]!=NearFormat||b[1]>1)return std::nullopt;
    Near n;n.ready=b[1]==1;uint16_t d=uint16_t(get(b.data()+2,2));n.distance=d==0xffff?NearUnknown:double(d)/10.0;return n;}
bool Report::operator==(const Report& o) const {return token==o.token&&killed==o.killed&&caught==o.caught&&damage==o.damage&&gazers==o.gazers;}
std::vector<uint8_t> encode(const Report& r){
    std::vector<uint8_t> b;if(r.damage.size()>MaxCatchers||r.gazers.size()>MaxGazers)return b;
    b.push_back(1);b.push_back(r.killed?1:0);b.push_back(uint8_t(r.damage.size()));b.push_back(uint8_t(r.gazers.size()));put(b,r.caught,2);put(b,0,2);
    for(float d:r.damage)put(b,uint32_t(std::lround(std::clamp(std::isfinite(d)?d:0.f,0.f,1000000.f)*1000)),4);
    for(auto k:r.gazers)put(b,k,8);
    if(r.token){b[0]=2;put(b,r.token,8);}
    return b;}
std::optional<Report> decodeReport(const std::vector<uint8_t>& b){
    if(b.size()<8||(b[0]!=1&&b[0]!=2)||b[1]>1||b[2]>MaxCatchers||b[3]>MaxGazers||get(b.data()+6,2)||b.size()!=8+4*size_t(b[2])+8*size_t(b[3])+(b[0]==2?8:0))return std::nullopt;
    Report r;r.killed=b[1]!=0;r.caught=uint16_t(get(b.data()+4,2));size_t o=8;
    for(size_t i=0;i<b[2];++i,o+=4){auto v=get(b.data()+o,4);if(v>1000000000)return std::nullopt;r.damage.push_back(float(v)/1000.f);}
    for(size_t i=0;i<b[3];++i,o+=8){auto k=get(b.data()+o,8);if(k>=(uint64_t(1)<<52))return std::nullopt;r.gazers.push_back(k);}
    if(b[0]==2){r.token=get(b.data()+o,8);if(!r.token)return std::nullopt;}
    return r;}

Fights::Fights(Settings s,Api a,std::function<void(const std::string&)> log):settings_(s),api_(std::move(a)),log_(log?std::move(log):[](const std::string&){}){
    settings_.most=uint8_t(std::clamp<unsigned>(settings_.most,1,bc::FightVisitorsMax));}
void Fights::onCatchEdge(const catchfeed::Edge& e){
    if(!e.id)return;
#ifndef MUTANT_FIGHT_CATCH_ID_UNCHECKED
    if(!trackedIds_.count(e.id))return;
#endif
    if(e.kind==catchfeed::Kind::Spawn){defeatedIds_.erase(e.id);annihilatedIds_.erase(e.id);return;}
    if(e.kind==catchfeed::Kind::Annihilate||(e.kind==catchfeed::Kind::Gone&&e.annihilated)){
        defeatedIds_.erase(e.id);
        if(annihilatedIds_.insert(e.id).second)++counters_.catchAnnihilates;
        return;}
    if(e.kind==catchfeed::Kind::Defeat||(e.kind==catchfeed::Kind::Gone&&e.defeated)){
        if(!annihilatedIds_.count(e.id)&&defeatedIds_.insert(e.id).second)++counters_.catchDefeats;
        return;}
#ifdef MUTANT_FIGHT_CATCH_PLAIN_GONE
    if(e.kind==catchfeed::Kind::Gone){defeatedIds_.insert(e.id);++counters_.catchDefeats;}
#endif
}
void Fights::tick(const Local& l,bc::Client& client,uint64_t now){
    lastNow_=now;
    bool readable=l.fights.readable,active=readable&&l.fights.active>0;
    rose_=primed_&&readable&&active&&!active_;fell_=primed_&&readable&&!active&&active_;won_=primed_&&readable&&l.fights.cleared>cleared_;
    const bool catchAnnihilated=!annihilatedIds_.empty();
    bool catchDefeated=!trackedIds_.empty()&&!catchAnnihilated;
#ifndef MUTANT_FIGHT_CATCH_ID_UNCHECKED
    for(uint32_t id:trackedIds_)if(!defeatedIds_.count(id)){catchDefeated=false;break;}
#else
    catchDefeated=!defeatedIds_.empty()&&!catchAnnihilated;
#endif
#ifndef MUTANT_FIGHT_CATCH_DEFEAT_IGNORED
    if(fell_&&!won_&&catchDefeated)won_=true;
#endif
#ifndef MUTANT_FIGHT_CLEAR_SAME_LOOK
    // The cleared sphere follows the end by a moment: an end with no sphere yet waits ClearWaitMs for it (won_ then, late).
    // Only a fight whose catchers were all but dead at the last look waits (a kill); one that ended with life left (the
    // porter got away, voided out) is a loss at once.
    bool dying=!catchers_.empty()&&std::all_of(catchers_.begin(),catchers_.end(),[](const bts::Catcher& c){return c.percent<=KillLife;});
#ifndef MUTANT_FIGHT_CATCH_ANNIHILATE_WAITS
    if(catchAnnihilated)dying=false;
#endif
    if(fell_&&!won_&&dying){fellAt_=now?now:1;clearedAtFall_=l.fights.cleared;fell_=false;}
    else if(fellAt_&&readable){
#ifndef MUTANT_FIGHT_CATCH_DEFEAT_IGNORED
        const bool lateDefeat=!active&&catchDefeated;
#else
        const bool lateDefeat=false;
#endif
#ifndef MUTANT_FIGHT_CATCH_ANNIHILATE_WAITS
        const bool lateAnnihilate=!active&&catchAnnihilated;
#else
        const bool lateAnnihilate=false;
#endif
        if(active||l.fights.cleared>clearedAtFall_||lateDefeat||lateAnnihilate||now>=fellAt_+ClearWaitMs){
            fell_=true;won_=!active&&!lateAnnihilate&&(l.fights.cleared>clearedAtFall_||lateDefeat);fellAt_=0;}}
#endif
    // Each catcher at a fixed place while the fight runs (bts::Slots): one not read at a look is a gap (life 0, its last
    // percent), so no other catcher takes its place in the lives, the damage or the writes.
    if(rose_){trackedIds_.clear();defeatedIds_.clear();annihilatedIds_.clear();}
#ifndef MUTANT_FIGHT_SLOTS
    if(active)catchers_=slots_.place(l.catchers);
    else{catchers_.clear();if(readable)slots_.forget();}
#else
    catchers_=active?l.catchers:std::vector<bts::Catcher>{};
#endif
    if(active)for(const auto& c:catchers_)if(c.id)trackedIds_.insert(c.id);
    auto lives=[&]{std::vector<std::pair<uint64_t,float>> v;for(auto& c:catchers_)if(c.life)v.push_back({c.life,c.percent});return v;};
    damage_.observe(l.boss?std::vector<std::pair<uint64_t,float>>{}:lives(),true);
    client.setFightTakeover(settings_.handoff&&role_==Role::Visitor&&copy_&&active&&l.available&&!l.dead&&!l.boss);
    // Capture this porter's hits before an incoming state changes the copy and its observation baseline.
#ifndef MUTANT_FIGHT_PENDING_HIT
    if(role_==Role::Visitor)observeVisit(l,client,now);
    news(l,client,now);
#else
    news(l,client,now);
    if(role_==Role::Visitor)observeVisit(l,client,now);
#endif
    if(fell_)copy_=made_=false;   // a shown copy that ended is gone: the next fight here is this game's own again
    // A visit over without a clear: the copy is sent back once the porter is in play. Never in a load (the catcher
    // manager may be another world's), and never a copy that is over already.
    if(endCopy_){
        if(!copy_){endCopy_=false;if(endWaits_)log_("FIGHT the fight shown here ended by itself: nothing is sent back\n");}
#ifndef MUTANT_FIGHT_END_LOADING
        else if(!readable||!l.available){if(!endWaits_){endWaits_=true;log_("FIGHT the fight shown here is sent back when this porter is in play again\n");}}
#endif
#ifndef MUTANT_FIGHT_PHANTOM_COPY
        // A copy asked for that never ran here (or ended unseen): nothing to send back, and this game is free to own a
        // fight again (live 2026-12-06: s0's own catch was never offered after a visit whose copy did not come up).
        else if(!active){endCopy_=false;copy_=made_=false;log_("FIGHT the fight shown here is not running: nothing is sent back\n");}
#endif
        else{endCopy_=false;sendCopyBack("the visit is over",active);}}
#ifndef MUTANT_FIGHT_BOSS_KEPT
    // A visitor whose own game entered a story boss fight leaves the visit: the story boss sharing takes over here.
    if(role_==Role::Visitor&&l.boss){release(client,now,"a story boss fight runs here",true);++counters_.bossYielded;}
#endif
    host(l,client,now);
    if(role_==Role::None)visit(l,client,now);
    if(role_==Role::Visitor)postNear(l,client,now);
    // The baseline includes remote damage already applied by news(), never credited to this porter.
    damage_.observe(l.boss?std::vector<std::pair<uint64_t,float>>{}:lives(),false);
    if(readable){primed_=true;active_=active;cleared_=l.fights.cleared;}
    if(readable&&!active&&!fellAt_){trackedIds_.clear();defeatedIds_.clear();annihilatedIds_.clear();}
}
// ---- The owner -------------------------------------------------------------------------------------------------------
void Fights::host(const Local& l,bc::Client& client,uint64_t now){
    auto post=[&]{
        State s;s.phase=phase_;s.handoff=settings_.handoff;
        if(s.handoff)for(auto& [token,v]:visitors_)s.receipts[token]={v.damage,v.caught,v.killed};
        if(phase_==Phase::Running)for(size_t i=0;i<catchers_.size()&&i<MaxCatchers;++i)s.lives.push_back(catchers_[i].percent);
        // The places first: the state posted after them is the owner's latest post (the relay's snapshot).
#ifndef MUTANT_FIGHT_PLACES_LAST
        if(phase_==Phase::Running)postPlaces(l,client,now);
#endif
        if(client.postFight(encode(s)))++counters_.states;
#ifdef MUTANT_FIGHT_PLACES_LAST
        if(phase_==Phase::Running)postPlaces(l,client,now);
#endif
        stateAt_=now;};
    if(role_==Role::Owner){
#ifndef MUTANT_FIGHT_BOSS_KEPT
        // The game's BossBattle came after this fight began: a story cutscene another player started (cutscene follow)
        // spawns the boss's catcher here before the state is set (live 2026-12-14, order 16 in the two followers' games).
        // The story boss sharing (storyboss.h) takes that fight and waits while this one holds a role, so it is closed.
        if(l.boss&&!copy_){
            client.closeFight();
            log_("FIGHT the catcher fight here became a story boss fight: closed ("+std::to_string(visitors_.size())+" visitors), the story boss sharing takes it\n");
            role_=Role::None;owner_=0;fight_=0;visitors_.clear();claimed_=false;bossNoted_=true;++counters_.bossYielded;return;}
#endif
        if(phase_==Phase::Running&&fell_){
            phase_=won_||claimed_?Phase::Cleared:Phase::Lost;endAt_=now;post();
            log_(std::string("FIGHT this game's fight ended ")+(phase_==Phase::Cleared?"with the area cleared":"without a clear")+": the visitors are told\n");}
        if(phase_!=Phase::Running&&now>=endAt_+LingerMs){
            client.closeFight();log_("FIGHT closed ("+std::to_string(visitors_.size())+" visitors reported)\n");
            role_=Role::None;owner_=0;fight_=0;visitors_.clear();claimed_=false;return;}
#ifndef MUTANT_FIGHT_AREA_ZERO
        if(l.area)info_.area=l.area;   // a map known late, or a fight taken over by hand-off: its announcements carry it
#endif
        client.hostFight(info_,now);
        if(phase_==Phase::Running&&!fell_){
            considerYield(l,client,now);
            // The relay hands over the owner's latest post: a fresh state (its places right before it) goes first.
            if(yieldTo_&&now>=yieldAskedAt_+YieldAgainMs){post();if(client.yieldFight(yieldTo_)){yieldAskedAt_=now;++counters_.yieldsAsked;}return;}}
        if(now>=stateAt_+StateEveryMs)post();
        return;}
    if(!settings_.host)return;
#ifndef MUTANT_FIGHT_VISITOR_HOSTS
    // A visitor never announces a fight, nor a game whose fight is a copy the mod started for one.
    if(role_!=Role::None||copy_)return;
#endif
    if(!rose_||!l.available)return;
#ifndef MUTANT_FIGHT_BOSS_OFFERED
    // A story boss runs on the catcher records too (whale, titans), but a visitor's copy would be an ordinary catcher.
    if(l.boss){if(!bossNoted_){bossNoted_=true;log_("FIGHT a story boss fight runs here: not offered to the players near\n");}return;}
#endif
    if(role_==Role::Visitor)release(client,now,"this game owns a fight now",true);
    if(++nextFight_==0)nextFight_=1;
    info_=bc::FightInfo{};info_.fight=nextFight_;info_.handoff=settings_.handoff;info_.kind=Catcher;info_.most=settings_.most;info_.radius=uint16_t(bts::FightRange);info_.place=l.at;
#ifndef MUTANT_FIGHT_AREA_ZERO
    info_.area=l.area;   // the relay offers a fight to the players in the same map only
#endif
    role_=Role::Owner;owner_=client.id();fight_=info_.fight;phase_=Phase::Running;visitors_.clear();claimed_=false;
    ownedAt_=now;near_.clear();yieldTo_=candidate_=0;lapsedInRow_=0;
    client.hostFight(info_,now);++counters_.hosted;post();
    log_("FIGHT a catcher fight runs here: offered to the players near as fight "+std::to_string(fight_)+"\n");
}
// A visitor's report: what is new since his last one, checked against this game's fight.
void Fights::report(const bc::FightNews& n,const Local& l){
    if(!n.bytes.empty()&&n.bytes[0]==NearFormat){
        auto x=decodeNear(n.bytes);if(!x){++counters_.malformed;return;}
        near_[n.source]=Heard{*x,lastNow_?lastNow_:1};++counters_.nearsTaken;return;}
    auto r=decodeReport(n.bytes);if(!r){++counters_.malformed;return;}
    ++counters_.reportsTaken;auto& v=visitors_[r->token?r->token:n.source];
    for(size_t i=0;i<r->damage.size();++i){
        if(v.damage.size()<=i)v.damage.resize(i+1,0.f);
        if(i<catchers_.size()&&!catchers_[i].life)continue;   // not read at this look: taken when it is (the report counts it again)
#ifndef MUTANT_FIGHT_DOUBLE
        float due=r->damage[i]-v.damage[i];
#else
        float due=r->damage[i];
#endif
        v.damage[i]=std::max(v.damage[i],r->damage[i]);
        if(!(due>Least)||i>=catchers_.size())continue;
        float was=catchers_[i].percent;if(was<=Floor)continue;
        // His damage reaches the end of this catcher: one real hematic hit ends it (the last hit is a hit), not the floor.
#ifndef MUTANT_FIGHT_FINISH_OFF
        if(was-due<=Floor+FinishSlack&&settings_.finish&&api_.finish){
#ifndef MUTANT_FIGHT_FINISH_NO_FLOOR
            if(api_.hurt)api_.hurt(catchers_[i],Floor);   // the finishing hit lands on a catcher at the floor (see storyboss.cpp)
#endif
            if(api_.finish(catchers_[i])){catchers_[i].percent=Floor;++counters_.finishes;
                log_("FIGHT visitor "+std::to_string(n.source)+" finished catcher "+std::to_string(i)+" with a real hit\n");continue;}
            ++counters_.finishFailed;
        }
#endif
        float next=std::max(was-due,Floor);
        api_.hurt(catchers_[i],next);catchers_[i].percent=next;++counters_.writes;++counters_.damageApplied;
        log_("FIGHT visitor "+std::to_string(n.source)+" took "+text(due)+" % off catcher "+std::to_string(i)+": now "+text(next)+" %\n");}
    for(auto k:r->gazers){
        if(!v.gazers.insert(k).second)continue;
        if(auto* g=bts::GazerSync::wanted(l.gazers,k)){api_.destroy(g->address);++counters_.gazersApplied;log_("FIGHT visitor "+std::to_string(n.source)+" destroyed a gazer: gone here too\n");}}
    if(r->caught>v.caught){v.caught=r->caught;log_("FIGHT visitor "+std::to_string(n.source)+" was caught\n");}
    if(r->killed&&!v.killed){
        v.killed=true;
        bool floor=false;for(auto& c:catchers_)floor=floor||c.percent<=Floor+Least;
#ifdef MUTANT_FIGHT_KILL_CLAIM
        floor=!catchers_.empty();
#endif
        // His hit killed his copy: the fight ends cleared here only if this game's catcher is at the floor too.
        if(floor&&!claimed_&&active_){api_.command(1);++counters_.commands;claimed_=true;++counters_.killsTaken;log_("FIGHT visitor "+std::to_string(n.source)+" landed the last hit: the fight ends here with the area cleared\n");}
        else{++counters_.killsRefused;log_("FIGHT visitor "+std::to_string(n.source)+" says their hit killed their catcher; this game's is not at the floor: not taken\n");}}
}
// ---- The visitor -----------------------------------------------------------------------------------------------------
void Fights::visit(const Local& l,bc::Client& client,uint64_t now){
    if(!settings_.join||copy_||!l.available||l.dead||l.boss)return;
    const bc::Offer* best=nullptr;double bestD=0;auto offers=client.fightOffers(now);
    for(auto& o:offers){
        auto left=leftAt_.find({o.owner,o.info.fight});if(left!=leftAt_.end()&&now<left->second+mod::activeTimers().fightsRejoinQuietMs)continue;
        if(o.info.kind!=Catcher)continue;
        double d=0;for(unsigned i=0;i<3;++i)d+=(o.info.place[i]-l.at[i])*(o.info.place[i]-l.at[i]);
        if(!best||d<bestD){best=&o;bestD=d;}}
    if(!best)return;
#ifndef MUTANT_FIGHT_OWN
    // A fight of this game's own runs here: it comes first; the owner's is not joined.
    if(l.fights.readable&&l.fights.active>0){
        if(!ownTold_){ownTold_=true;++counters_.ownFirst;log_("FIGHT a fight is offered, but this game runs one of its own: not joined\n");}
        return;}
#endif
    ownTold_=false;
    if(!client.joinFight(best->owner,best->info.fight,now,false))return;
    // A visit to the fight visited last goes on counting from where it was (the owner takes what is new only).
    bool again=lastVisit_==std::make_pair(best->owner,best->info.fight);
    role_=Role::Visitor;owner_=best->owner;fight_=best->info.fight;joined_=false;commanded_=shownOnce_=false;state_.reset();ownerPlaces_={};
    place_=best->info.place;bringAt_=0;bringWhy_.clear();
    if(!again){mine_=Report{};sent_=Report{};
        mine_.token=common::random64();}
    lastVisit_={owner_,fight_};sentOnce_=false;last_.clear();caught_=l.caught;alive_.clear();
    for(auto& g:l.gazers)alive_[bts::key(g.uuid)]=g.life>0;
    log_("FIGHT joining the fight of player "+std::to_string(owner_)+"\n");
}
void Fights::news(const Local& l,bc::Client& client,uint64_t now){
    for(auto& n:client.takeFightNews()){
        if(n.transferred){transfer(n.transfer,l,client,now);continue;}
        if(!n.delivered){
            auto s=n.status.status;
            if(role_==Role::Owner){
                if(s==bc::FightStatus::Gone){role_=Role::None;owner_=0;fight_=0;copy_=true;log_("FIGHT coordinator left: ownership released\n");continue;}
                if(s==bc::FightStatus::Off&&!offTold_){offTold_=true;log_("FIGHT the server takes no fights\n");}
                if(s==bc::FightStatus::Open&&n.status.visitors!=visitorsTold_){visitorsTold_=n.status.visitors;log_("FIGHT "+std::to_string(visitorsTold_)+" visitors\n");}
                continue;}
            if(role_!=Role::Visitor||n.status.owner!=owner_||n.status.fight!=fight_)continue;
            if(s==bc::FightStatus::Joined){if(!joined_){joined_=true;++counters_.joined;log_("FIGHT visiting the fight of player "+std::to_string(owner_)+"\n");}continue;}
            static const char* why[]={"","","","full","no such fight","out of reach","busy","closed by its owner","its owner left","out of reach","left","no fights here"};
            release(client,now,why[std::min<size_t>(size_t(s),11)],false);
            continue;}
        // The client takes a DELIVER only for this player's role and from the right source (broadcast_client.h).
        if(role_==Role::Owner){report(n,l);continue;}
        if(role_!=Role::Visitor||!joined_)continue;
        if(!n.bytes.empty()&&n.bytes[0]==PlaceFormat){
            auto p=decodePlaces(n.bytes);if(!p){++counters_.malformed;continue;}
            ownerPlaces_.at=now?now:1;ownerPlaces_.places=std::move(*p);++counters_.placesTaken;continue;}
        auto s=decodeState(n.bytes);if(!s){++counters_.malformed;continue;}
        ++counters_.statesTaken;state_=*s;applyState(*s,l,client,now);
    }
}
void Fights::transfer(const bc::Transfer& t,const Local& l,bc::Client& client,uint64_t now){
#ifdef MUTANT_FIGHT_NO_HANDOFF
    return;
#endif
    auto snapshot=decodeState(t.state);
    if(!snapshot||!snapshot->handoff||owner_!=t.previous||fight_!=t.fight||(t.owner==client.id()&&!settings_.handoff))return;
    auto oldRole=role_;owner_=t.owner;fight_=t.info.fight;state_=*snapshot;placeSent_.clear();
    // A visitor goes on following the catcher where it was last (the same catcher, now run by the new owner) until the new
    // owner's places come: let go in between, his catcher would run its own AI for a moment at every hand-over.
#ifndef MUTANT_FIGHT_TRANSFER_LETS_GO
    if(oldRole!=Role::Visitor||t.owner==client.id())ownerPlaces_={};
#else
    ownerPlaces_={};
#endif
#ifndef MUTANT_FIGHT_TWO_OWNERS
    if(t.owner==client.id()){
#else
    if(oldRole==Role::Visitor){
#endif
        // The snapshot contains exactly the totals committed with its health. Retries beyond those totals remain due.
        visitors_.clear();for(auto& [token,r]:snapshot->receipts){auto& v=visitors_[token];
#ifndef MUTANT_FIGHT_HANDOFF_RECEIPTS
            v.damage=r.damage;
#endif
            v.caught=r.caught;v.killed=r.killed;}
        role_=Role::Owner;joined_=false;copy_=made_=false;endCopy_=false;info_=t.info;
#ifndef MUTANT_FIGHT_AREA_ZERO
        if(l.area)info_.area=l.area;
#endif
        nextFight_=std::max(nextFight_,fight_);phase_=snapshot->phase;claimed_=false;
        for(size_t i=0;i<snapshot->lives.size()&&i<catchers_.size();++i){
            if(!catchers_[i].life)continue;
            float want=std::max(snapshot->lives[i],Floor);
            api_.hurt(catchers_[i],want);catchers_[i].percent=want;++counters_.writes;}
        // This successor's own uncommitted hits count too, once.
        bc::FightNews own;own.source=client.id();own.bytes=encode(mine_);report(own,l);
        stateAt_=now>=StateEveryMs?now-StateEveryMs:0;
        ownedAt_=now;near_.clear();yieldTo_=candidate_=0;++counters_.yieldsTaken;
        log_("FIGHT hand-off: this game owns fight "+std::to_string(fight_)+"\n");
    }else if(oldRole==Role::Owner&&yieldTo_&&t.owner==yieldTo_){
        // Handed to the nearer visitor: this game's catchers are his now and follow his, as a copy the mod made. There is one
        // catcher: when his fight ends without a clear (it voided him out, he got away) it ends here too, sent back like any
        // copy; woken and left to its own AI it would catch this porter next (live 2026-12-15).
        role_=Role::Visitor;joined_=true;copy_=shownOnce_=true;commanded_=endCopy_=false;copyAt_=now;
#ifndef MUTANT_FIGHT_YIELD_KEPT
        made_=true;
#else
        made_=false;
#endif
        visitors_.clear();claimed_=false;near_.clear();yieldTo_=candidate_=0;place_=t.info.place;
        lastVisit_={owner_,fight_};mine_=Report{};mine_.token=common::random64();sent_=Report{};sentOnce_=false;reportAt_=0;
        // Counted from the life handed over: what it lost before is in that state, only a hit it does not hold yet is his to report.
        last_.clear();
#ifndef MUTANT_FIGHT_YIELD_DAMAGE_TWICE
        for(size_t i=0;i<catchers_.size();++i)last_.push_back(i<snapshot->lives.size()?std::max(snapshot->lives[i],Floor):catchers_[i].percent);
#endif
        caught_=l.caught;alive_.clear();for(auto& g:l.gazers)alive_[bts::key(g.uuid)]=g.life>0;
        ++counters_.yieldsGiven;lapsedInRow_=0;applyState(*snapshot,l,client,now);
        log_("FIGHT handed fight "+std::to_string(t.fight)+" to the nearer player "+std::to_string(owner_)+": visiting it, this game's catchers follow his\n");
    }else if(oldRole==Role::Visitor){
        role_=Role::Visitor;joined_=true;lastVisit_={owner_,fight_};sentOnce_=false;reportAt_=0;
        applyState(*snapshot,l,client,now);log_("FIGHT hand-off: visiting player "+std::to_string(owner_)+"\n");
    }else{role_=Role::None;owner_=0;fight_=0;visitors_.clear();log_("FIGHT hand-off: this game gave up ownership\n");}
}
void Fights::applyState(const State& s,const Local& l,bc::Client& client,uint64_t now){
    bool active=l.fights.readable&&l.fights.active>0;
    if(s.phase==Phase::Running){
        if(!copy_){
            if(shownOnce_)return;   // one copy a visit: his copy ended (his kill, or he got away) and the owner's goes on
#ifndef MUTANT_FIGHT_BRING_ONCE
            // A fight that came up right after an ask is the copy (the game may make it a moment after the call).
            if(active&&bringAt_&&now<bringAt_+BringSettleMs){copy_=made_=shownOnce_=true;copyAt_=now;log_("FIGHT the fight shown here came up\n");return;}
#endif
            if(active){++counters_.ownFirst;release(client,now,"a fight of this game's own runs here",true);return;}
#ifndef MUTANT_FIGHT_BRING_ONCE
            if(bringAt_&&now<bringAt_+BringRetryMs)return;
#endif
            ++counters_.commands;bringAt_=now?now:1;
            std::string why;bool started=true;
            if(api_.bring)started=api_.bring(place_,why);else api_.command(0);
#ifdef MUTANT_FIGHT_BRING_ONCE
            started=true;
#endif
            if(!started){
                if(why!=bringWhy_){bringWhy_=why;log_("FIGHT the owner's fight runs, but no fight could be started here to show it yet ("+why+"): asked again while the visit lasts\n");}
                return;}
            copy_=made_=shownOnce_=true;copyAt_=now;
            log_("FIGHT the owner's fight runs: a catcher fight is started here to show it\n");
            return;}
        // The copy's catchers down to the owner's life: never up, never below the floor, and not counted as this
        // porter's damage.
        if(last_.empty())last_.assign(catchers_.size(),100.f);
        for(size_t i=0;i<s.lives.size()&&i<catchers_.size();++i){
            if(!catchers_[i].life)continue;                              // not read at this look
#ifndef MUTANT_FIGHT_KILL
            float want=std::max(s.lives[i],Floor);
#else
            float want=s.lives[i];
#endif
#ifndef MUTANT_FIGHT_HEAL
            if(!(catchers_[i].percent>want+Least))continue;
#else
            if(std::fabs(catchers_[i].percent-want)<=Least)continue;
#endif
            api_.hurt(catchers_[i],want);catchers_[i].percent=want;++counters_.writes;
#ifndef MUTANT_FIGHT_ECHO
            if(i<last_.size())last_[i]=want;
#endif
        }
        return;}
    if(s.phase==Phase::Cleared&&copy_&&active&&!commanded_){
        unfollow("the owner's area is cleared");api_.command(1);++counters_.commands;commanded_=true;log_("FIGHT the owner's area is cleared: the fight shown here ends the same way\n");}
    release(client,now,s.phase==Phase::Cleared?"the owner's fight was won":"the owner's fight was lost",true);
}
// What this porter did in the fight he visits, since he joined: sent to the owner when it changes and again every second.
void Fights::observeVisit(const Local& l,bc::Client& client,uint64_t now){
    if(!joined_)return;
    if(copy_){
        // The copy starts at full life: a hit before the first look that saw it counts too. Not readable or gone this
        // look: what it had is kept (its last hit, below). Another number of catchers: learnt.
        if(last_.empty())last_.assign(catchers_.size(),100.f);
        if(catchers_.empty()){}
        else if(catchers_.size()!=last_.size()){last_.clear();for(auto& c:catchers_)last_.push_back(c.percent);}
        else for(size_t i=0;i<catchers_.size()&&i<MaxCatchers;++i){
            float p=catchers_[i].percent;
            if(p<last_[i]-Least){if(mine_.damage.size()<=i)mine_.damage.resize(i+1,0.f);mine_.damage[i]+=last_[i]-p;}
            last_[i]=p;}
        // His copy ended with a cleared sphere the mod did not ask for: his own hit killed it, taking what life it had.
        if(fell_&&won_&&!commanded_&&!mine_.killed){
            mine_.killed=true;
            for(size_t i=0;i<last_.size()&&i<MaxCatchers;++i){if(mine_.damage.size()<=i)mine_.damage.resize(i+1,0.f);mine_.damage[i]+=last_[i];}
            last_.clear();}
    }
    for(auto& g:l.gazers){
        uint64_t k=bts::key(g.uuid);bool alive=g.life>0;auto it=alive_.find(k);
        if(it!=alive_.end()&&it->second&&!alive&&!bts::dynamic(g.flags)&&mine_.gazers.size()<MaxGazers&&std::find(mine_.gazers.begin(),mine_.gazers.end(),k)==mine_.gazers.end())mine_.gazers.push_back(k);
        alive_[k]=alive;}
    if(l.caught&&!caught_&&mine_.caught<0xffff)++mine_.caught;
    caught_=l.caught;
    bool changed=!sentOnce_||!(mine_==sent_);
    if((changed&&now>=reportAt_+ReportEveryMs)||now>=reportAt_+mod::activeTimers().fightsReportAgainMs){
        if(client.postFight(encode(mine_))){sent_=mine_;sentOnce_=true;reportAt_=now;++counters_.reports;}}
}
void Fights::release(bc::Client& client,uint64_t now,const char* why,bool tellServer){
    if(role_!=Role::Visitor)return;
    if(tellServer)client.leaveFight();
    leftAt_[{owner_,fight_}]=now;
    for(auto it=leftAt_.begin();it!=leftAt_.end();)if(now>=it->second+mod::activeTimers().fightsRejoinQuietMs)it=leftAt_.erase(it);else ++it;
#ifdef MUTANT_FIGHT_GONE_CLEARS
    if(copy_&&!commanded_){api_.command(1);++counters_.commands;}
#endif
#ifndef MUTANT_FIGHT_COPY_STAYS
    // What the visit made does not outlive it: the copy still shown is sent back (tick, with the porter in play).
    if(copy_&&made_&&!commanded_&&api_.sendBack){endCopy_=true;endWaits_=false;}
#endif
    log_("FIGHT the visit ends ("+std::string(why)+"): "+(endCopy_?"the fight shown here is sent back, no cleared area left":"nothing more is written here")+"\n");
    ++counters_.released;
#ifndef MUTANT_FIGHT_RELEASE
    role_=Role::None;joined_=false;owner_=0;fight_=0;state_.reset();ownerPlaces_={};
#endif
}
bool Fights::endCopy(const char* why){return sendCopyBack(why,active_);}
bool Fights::sendCopyBack(const char* why,bool active){
    // Only a fight the mod started as a copy (never this game's own, nor one it owned before), still running, not ended
    // by the mod already (commanded_: its end is then not counted as this porter's kill).
    if(!copy_||!made_||!active||commanded_||!api_.sendBack)return false;
    unfollow(why);api_.sendBack();commanded_=true;endCopy_=false;++counters_.commands;++counters_.sentBack;
    log_("FIGHT the fight shown here is sent back ("+std::string(why)+"): no cleared area is left\n");
    return true;
}

// ---- One catcher entity ----------------------------------------------------------------------------------------------
void Fights::postPlaces(const Local& l,bc::Client& client,uint64_t now){
#ifndef MUTANT_FIGHT_PLACES_OFF
    if(!settings_.copies||l.places.empty()||l.places.size()>MaxCatchers)return;
#else
    return;
#endif
    std::vector<Place> out=l.places;
    for(auto& p:out){
        auto it=placeSent_.find(p.key);
        if(it!=placeSent_.end()&&now>it->second.first&&now-it->second.first<=2000){
            const double dt=double(now-it->second.first)/1000.0;
            for(unsigned k=0;k<3;++k)p.vel[k]=float((p.pos[k]-it->second.second[k])/dt);}
        else p.vel={0,0,0};}
    auto bytes=encodePlaces(out);
    if(bytes.empty()||!client.postFight(bytes))return;
    ++counters_.places;
    placeSent_.clear();for(auto& p:out)placeSent_[p.key]={now,p.pos};
}
const OwnerPlaces* Fights::follow() const {
    if(!settings_.copies||role_!=Role::Visitor||!joined_||!copy_||!made_||commanded_||endCopy_||!state_||state_->phase!=Phase::Running||!ownerPlaces_.at)return nullptr;
    return &ownerPlaces_;
}
void Fights::unfollow(const char* why){
#ifndef MUTANT_FIGHT_UNFOLLOW_OFF
    if(api_.unfollow)api_.unfollow(why);
#else
    (void)why;
#endif
}
// ---- The catcher runs in the game of the Sam it engages --------------------------------------------------------------
void Fights::postNear(const Local& l,bc::Client& client,uint64_t now){
    if(!settings_.handoff||!follow()||now<nearAt_+NearEveryMs)return;
    Near n;
#ifndef MUTANT_FIGHT_NEAR_CAUGHT
    n.ready=l.available&&!l.dead&&!l.caught&&!l.boss;
#else
    n.ready=l.available&&!l.dead&&!l.boss;
#endif
    n.distance=now<=ownerPlaces_.at+NearFreshMs?nearestOf(l.at,ownerPlaces_.places):NearUnknown;
    if(client.postFight(encodeNear(n))){nearAt_=now;++counters_.nears;}
}
void Fights::considerYield(const Local& l,bc::Client& client,uint64_t now){
    (void)client;
#ifndef MUTANT_FIGHT_YIELD_OFF
    if(!settings_.handoff||!settings_.copies)return;
#else
    return;
#endif
    if(yieldTo_){   // asked: the TRANSFER comes, or the ask lapses (the visitor went, the server is an older one)
        if(now>=yieldFirstAt_+YieldGiveUpMs){
            log_("FIGHT the hand-over to player "+std::to_string(yieldTo_)+" did not happen: this game keeps the fight\n");
            ++counters_.yieldsLapsed;yieldTo_=candidate_=0;ownedAt_=now;
            if(++lapsedInRow_==3)log_("FIGHT the server hands no fight over (an older one?): this game keeps its fights\n");}
        return;}
    if(lapsedInRow_>=3)return;
    const double mine=nearestOf(l.at,l.places);
#ifndef MUTANT_FIGHT_YIELD_CAUGHT
    bool can=l.available&&!l.dead&&!l.caught&&mine>=0&&now>=ownedAt_+YieldCooldownMs;
#else
    bool can=l.available&&!l.dead&&mine>=0&&now>=ownedAt_+YieldCooldownMs;
#endif
#ifndef MUTANT_FIGHT_YIELD_DURING_ATTACK
    if(l.attacking)can=false;   // an attack begun stays in this game (enemyattack.h); the hold starts again after it
#endif
    uint64_t best=0;double bestD=0;
    if(can)for(auto& [id,h]:near_){
#ifndef MUTANT_FIGHT_NEAR_STALE
        if(now>h.at+NearFreshMs)continue;
#endif
        if(!h.near.ready||h.near.distance<0)continue;
        if(!best||h.near.distance<bestD){best=id;bestD=h.near.distance;}}
#ifndef MUTANT_FIGHT_YIELD_NO_MARGIN
    const bool nearer=best&&bestD+yieldMargin(mine)<mine;
#else
    const bool nearer=best&&bestD<mine;
#endif
    if(!nearer){candidate_=0;return;}
    if(candidate_!=best){candidate_=best;candidateSince_=now;}
#ifndef MUTANT_FIGHT_YIELD_NO_HOLD
    if(now<candidateSince_+YieldHoldMs)return;
#endif
    yieldTo_=best;yieldFirstAt_=now;yieldAskedAt_=0;
    char text[96];std::snprintf(text,sizeof text,"%.1f m vs %.1f m",bestD,mine);
    log_("FIGHT handing the fight to the nearer player "+std::to_string(best)+" ("+text+")\n");
}
// ---- Sandbox ---------------------------------------------------------------------------------------------------------
void Sandbox::start(size_t n){if(active_)return;active_=true;lives_.assign(n,100.f);}
void Sandbox::hit(size_t i,float p){
    if(!active_||i>=lives_.size())return;
    lives_[i]-=p;if(lives_[i]<=0){active_=false;lives_.clear();++cleared_;}}
void Sandbox::end(bool cleared){if(!active_)return;active_=false;lives_.clear();if(cleared)++cleared_;}
void Sandbox::fall(){if(!active_)return;active_=false;lives_.clear();}
void Sandbox::clear(){++cleared_;}
void Sandbox::gazer(uint64_t key,float life){gazers_[key&((uint64_t(1)<<52)-1)]=life;}
void Sandbox::kill(uint64_t key){auto it=gazers_.find(key);if(it!=gazers_.end())it->second=0;}
float Sandbox::life(uint64_t key) const {auto it=gazers_.find(key);return it==gazers_.end()?-1.f:it->second;}
Local Sandbox::local(const std::array<double,3>& at,bool available) const {
    Local l;l.fights.readable=true;l.fights.active=active_?1:0;l.fights.cleared=cleared_;
    for(size_t i=0;i<lives_.size();++i){if(i==unread)continue;bts::Catcher c;c.life=0x1000+i;c.id=uint32_t(i+1);c.percent=lives_[i];l.catchers.push_back(c);}
    for(auto& [k,life]:gazers_){bts::Gazer g;g.address=0x100000+k;std::memcpy(g.uuid.data(),&k,8);g.life=life;l.gazers.push_back(g);}
    l.available=available;l.at=at;l.dead=dead;l.caught=caught;l.attacking=attacking;l.boss=boss;return l;}
namespace {constexpr uint64_t SandboxLifeBase=0x1000;}   // the sandbox's catcher life addresses
Api Sandbox::api(){
    Api a;
    a.command=[this](uint8_t c){commands.push_back(c);if(c==0&&!deaf)start(1);else if(c==1)end(true);};
    a.sendBack=[this]{++sentBack;end(false);};
    a.unfollow=[this](const char* why){unfollowed.push_back(why);};
    a.finish=[this](const bts::Catcher& c){size_t i=size_t(c.life-SandboxLifeBase);if(!finishOk||!active_||i>=lives_.size())return false;if(lives_[i]<=Floor+0.001f)++finishesAtFloor;lives_[i]=0.f;++finishes;return true;};
    // A life of zero or less written from outside makes the catcher unkillable (game_offsets.md, "Catcher life").
    a.hurt=[this](const bts::Catcher& c,float p){size_t i=size_t(c.life-0x1000);if(!active_||i>=lives_.size())return;lives_[i]=p;++writes;if(!(p>0))++unkillable;};
    if(bringable)a.bring=[this](const std::array<double,3>& p,std::string& why){
        if(bringFails>0){--bringFails;why="no catcher territory holds the place";brought.push_back(p);return false;}
        brought.push_back(p);commands.push_back(0);start(1);return true;};
    a.destroy=[this](uint64_t address){uint64_t k=address-0x100000;auto it=gazers_.find(k);if(it!=gazers_.end()&&it->second>0){it->second=0;destroyed.push_back(k);}};
    return a;}
}
