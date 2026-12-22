#include "storyboss.h"
#include "image.h"
#include "census.h"
#include "fast_timers.h"
#include "ui.h"
#include "bt_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
namespace mod::storyboss {
namespace bc=ds::broadcast;
namespace {
bool isHumanKind(uint8_t k){return k==bc::StoryBossHiggs||k==bc::StoryBossCliff;}
using ds::relay::detail::put;
using ds::relay::detail::get;
constexpr uint16_t UnknownDm=0xffffu;
std::string pct(float v){char b[32];std::snprintf(b,sizeof b,"%.2f",double(v));return b;}
std::string distText(double d){if(d<0)return "unknown";char b[32];std::snprintf(b,sizeof b,"%.1f m",d);return b;}
uint16_t encodeDm(double m){
    if(!(m>=0)||!std::isfinite(m))return UnknownDm;
    double dm=std::round(m*10.0);
    return dm>=65534.0?uint16_t(65534u):uint16_t(dm);
}
double decodeDm(uint16_t dm){return dm==UnknownDm?UnknownDistance:double(dm)/10.0;}
int32_t cm(double m){return int32_t(std::lround(std::clamp(std::isfinite(m)?m:0.0,-MirrorCoordMax,MirrorCoordMax)*100.0));}
int16_t cms(double m){return int16_t(std::lround(std::clamp(std::isfinite(m)?m:0.0,-MirrorVelMax,MirrorVelMax)*100.0));}
int32_t sget(const uint8_t* p,size_t n){uint64_t v=get(p,n);return n==4?int32_t(uint32_t(v)):int32_t(int16_t(uint16_t(v)));}
uint16_t yawCode(float y){
    if(!std::isfinite(y))return 0;
    double t=double(y)/(2.0*3.14159265358979323846);t-=std::floor(t);return uint16_t(std::lround(t*65536.0)&0xffff);}
float yawOf(uint16_t u){double a=double(u)*(2.0*3.14159265358979323846/65536.0);if(a>=3.14159265358979323846)a-=2.0*3.14159265358979323846;return float(a);}
uint32_t floatBits(float f){uint32_t u;std::memcpy(&u,&f,4);return u;}
float bitsFloat(uint32_t u){float f;std::memcpy(&f,&u,4);return f;}
double dist3(const std::array<double,3>& a,const std::array<double,3>& b){
    double d=0;for(unsigned i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);
}
}

const char* kindName(uint8_t k){
    switch(k){
    case bc::StoryBossCatcher:return "BT Catcher";
    case bc::StoryBossWhale:return "BT Whale";
    case bc::StoryBossTitan:return "BT Titan";
    case bc::StoryBossHiggs:return "Higgs";
    case bc::StoryBossCliff:return "Cliff";
    default:return "unknown";
    }
}

uint8_t catcherStoryKind(uint8_t t){
    if(t==2)return bc::StoryBossWhale;
    if(t==3)return bc::StoryBossTitan;
    if(t==0||t==1||t==4)return bc::StoryBossCatcher;
    return 0;
}

bool Mirror::operator==(const Mirror& o) const {
    return defeated==o.defeated&&asleep==o.asleep&&hidden==o.hidden&&immune==o.immune&&poseKnown==o.poseKnown&&state==o.state&&flags==o.flags&&
        pos==o.pos&&yawCode(yaw)==yawCode(o.yaw)&&vel==o.vel;
}
bool Hit::operator==(const Hit& o) const {
    return seq==o.seq&&attack==o.attack&&floatBits(amount)==floatBits(o.amount)&&part==o.part&&offset==o.offset&&kind==o.kind;
}
namespace {
void putMirror(std::vector<uint8_t>& b,const Mirror& m){
    b.push_back(uint8_t((m.defeated?1u:0u)|(m.asleep?2u:0u)|(m.hidden?4u:0u)|(m.immune?8u:0u)|(m.poseKnown?16u:0u)));
    b.push_back(m.state);put(b,m.flags,4);
    for(double c:m.pos)put(b,uint32_t(cm(c)),4);
    put(b,yawCode(m.yaw),2);
    for(float v:m.vel)put(b,uint16_t(cms(double(v))),2);
}
bool mirrorOk(const Mirror& m){
    if(m.state>15)return false;
    for(double c:m.pos)if(!std::isfinite(c)||std::fabs(c)>MirrorCoordMax)return false;
    for(float v:m.vel)if(!std::isfinite(v))return false;
    return std::isfinite(m.yaw);
}
}
// Quantised as it travels: what a frame holds is what the decoder gives back.
Mirror quantised(const Mirror& m){
    Mirror o=m;
    for(auto& c:o.pos)c=double(cm(c))/100.0;
    o.yaw=yawOf(yawCode(m.yaw));
    for(auto& v:o.vel)v=float(cms(double(v)))/100.f;
    return o;
}

std::vector<uint8_t> encode(const State& s){
    std::vector<uint8_t> b;
    if(!bc::storyBossFightKind(s.kind)||s.lives.empty()||s.lives.size()>MaxParts)return b;
    if(s.phase!=Phase::Running&&s.phase!=Phase::Defeated&&s.phase!=Phase::HandOff)return b;
    if((s.phase==Phase::HandOff)!=(s.handOffTo!=0))return b;
    const bool hasStagger=!s.stagger.empty();
    if(hasStagger&&s.stagger.size()!=s.lives.size())return b;
    if(s.mirror&&(!mirrorOk(*s.mirror)||(s.kind!=bc::StoryBossHiggs&&s.kind!=bc::StoryBossCliff)))return b;
    if(s.arena&&(s.kind!=bc::StoryBossTitan||s.phase!=Phase::Running||!titanfight::valid(*s.arena)))return {};
    b.reserve(16+2*s.lives.size()*(hasStagger?2:1)+(s.mirror?MirrorBytes:0));
    b.push_back(StateFormat);
    b.push_back(uint8_t(s.phase));
    b.push_back(s.kind);
    b.push_back(uint8_t(s.lives.size()));
    b.push_back(uint8_t((hasStagger?1u:0u)|(s.mirror?2u:0u)|(s.arena?4u:0u)));
    b.push_back(s.bossPhase);
    put(b,encodeDm(s.ownerDistance),2);
    put(b,s.handOffTo,8);
    for(float l:s.lives)put(b,uint16_t(std::lround(std::clamp(std::isfinite(l)?l:0.f,0.f,100.f)*100.f)),2);
    if(hasStagger)for(float g:s.stagger)put(b,uint16_t(std::lround(std::clamp(std::isfinite(g)?g:0.f,0.f,100.f)*100.f)),2);
    if(s.mirror)putMirror(b,*s.mirror);
    if(s.arena){
        auto& a=*s.arena;
        for(auto& p:{a.start,a.target}){
            for(double x:p.centre)put(b,uint32_t(cm(x)),4);
            put(b,floatBits(p.radius),4);put(b,floatBits(p.height),4);
        }
        put(b,floatBits(a.blend),4);put(b,floatBits(a.level),4);
        b.push_back(a.hunters);b.push_back(uint8_t(a.requests.size()));
        for(auto& r:a.requests){
            put(b,r.seq,4);for(double x:r.at)put(b,uint32_t(cm(x)),4);
            b.push_back(r.flag);
        }
    }
    return b;
}

std::optional<State> decodeState(const std::vector<uint8_t>& b){
    if(b.size()<16||b[0]!=StateFormat)return std::nullopt;
    if(b[1]<1||b[1]>3||!bc::storyBossFightKind(b[2]))return std::nullopt;
    const size_t n=b[3];if(n<1||n>MaxParts)return std::nullopt;
    const uint8_t flags=b[4];if((flags&~7u)||b[5]>higgs::Phases)return std::nullopt;
    const bool hasStagger=(flags&1u)!=0,hasMirror=(flags&2u)!=0;
    if(hasMirror&&b[2]!=bc::StoryBossHiggs&&b[2]!=bc::StoryBossCliff)return std::nullopt;
    const size_t expected=16+2*n*(hasStagger?2:1)+(hasMirror?MirrorBytes:0);
    const bool arena=flags&4u;
    if(arena){
#ifndef MUTANT_STORYBOSS_TITAN_ARENA_KIND
        if(b[2]!=bc::StoryBossTitan||b[1]!=uint8_t(Phase::Running))return {};
#endif
        if(b.size()<expected+50
           ||b[expected+48]>1||b[expected+49]>titanfight::Limit||b.size()!=expected+50+17u*b[expected+49])return {};
    }else if(b.size()!=expected)return {};
    State s;
    s.phase=Phase(b[1]);s.kind=b[2];s.bossPhase=b[5];
    s.ownerDistance=decodeDm(uint16_t(get(b.data()+6,2)));
    s.handOffTo=get(b.data()+8,8);
    if((s.phase==Phase::HandOff)!=(s.handOffTo!=0))return std::nullopt;
    size_t o=16;
    s.lives.reserve(n);
    for(size_t i=0;i<n;++i,o+=2){auto v=get(b.data()+o,2);if(v>10000)return std::nullopt;s.lives.push_back(float(v)/100.f);}
    if(hasStagger){
        s.stagger.reserve(n);
        for(size_t i=0;i<n;++i,o+=2){auto v=get(b.data()+o,2);if(v>10000)return std::nullopt;s.stagger.push_back(float(v)/100.f);}
    }
    if(hasMirror){
        Mirror m;const uint8_t mf=b[o];
        if(mf&~31u)return std::nullopt;
        m.defeated=mf&1u;m.asleep=mf&2u;m.hidden=mf&4u;m.immune=mf&8u;m.poseKnown=mf&16u;
        m.state=b[o+1];if(m.state>15)return std::nullopt;
        m.flags=uint32_t(get(b.data()+o+2,4));
        for(unsigned k=0;k<3;++k){m.pos[k]=double(sget(b.data()+o+6+4*k,4))/100.0;if(std::fabs(m.pos[k])>MirrorCoordMax)return std::nullopt;}
        m.yaw=yawOf(uint16_t(get(b.data()+o+18,2)));
        for(unsigned k=0;k<3;++k)m.vel[k]=float(sget(b.data()+o+20+2*k,2))/100.f;
        s.mirror=m;
    }
    if(arena){
        auto& a=s.arena.emplace();
        auto word=[&]{o+=4;return uint32_t(get(b.data()+o-4,4));};
        auto position=[&](auto& p){for(double& x:p)x=double(int32_t(word()))/100.;};
        for(auto* p:{&a.start,&a.target}){
            position(p->centre);p->radius=bitsFloat(word());p->height=bitsFloat(word());
        }
        a.blend=bitsFloat(word());a.level=bitsFloat(word());a.hunters=b[o++]!=0;
        a.requests.resize(b[o++]);
        for(auto& r:a.requests){
            r.seq=word();position(r.at);if(b[o]>1)return {};
            r.flag=b[o++]!=0;
        }
        if(!titanfight::valid(a))return {};
    }
    return s;
}

std::vector<uint8_t> encodePlace(uint8_t kind,const Mirror& m){
    std::vector<uint8_t> b;
    if(!bc::storyBossFightKind(kind))return b;
    for(double c:m.pos)if(!std::isfinite(c)||std::fabs(c)>MirrorCoordMax)return b;
    for(float v:m.vel)if(!std::isfinite(v))return b;
    if(!std::isfinite(m.yaw))return b;
    b.reserve(PlaceBytes);b.push_back(PlaceFormat);b.push_back(kind);
    for(double c:m.pos)put(b,uint64_t(uint32_t(cm(c))),4);
    put(b,yawCode(m.yaw),2);
    for(float v:m.vel)put(b,uint64_t(uint16_t(cms(double(v)))),2);
    return b;
}
std::optional<std::pair<uint8_t,Mirror>> decodePlace(const std::vector<uint8_t>& b){
    if(b.size()!=PlaceBytes||b[0]!=PlaceFormat||!bc::storyBossFightKind(b[1]))return std::nullopt;
    Mirror m;m.poseKnown=true;
    for(unsigned k=0;k<3;++k){m.pos[k]=double(sget(b.data()+2+4*k,4))/100.0;if(std::fabs(m.pos[k])>MirrorCoordMax)return std::nullopt;}
    m.yaw=yawOf(uint16_t(get(b.data()+14,2)));
    for(unsigned k=0;k<3;++k)m.vel[k]=float(sget(b.data()+16+2*k,2))/100.f;
    return std::make_pair(b[1],m);
}

bool Report::operator==(const Report& o) const {
    return kind==o.kind&&alive==o.alive&&bossPhase==o.bossPhase&&encodeDm(distance)==encodeDm(o.distance)&&damage==o.damage&&stagger==o.stagger&&hits==o.hits;
}

std::vector<uint8_t> encode(const Report& r){
    std::vector<uint8_t> b;
    if(!bc::storyBossFightKind(r.kind)||r.damage.empty()||r.damage.size()>MaxParts)return b;
    const bool hasStagger=!r.stagger.empty();
    if(hasStagger&&r.stagger.size()!=r.damage.size())return b;
    if(!r.hits.empty()){
        if(r.hits.size()>HitsMax||(r.kind!=bc::StoryBossHiggs&&r.kind!=bc::StoryBossCliff))return b;
        for(auto& h:r.hits){
            if(!(std::isfinite(h.amount)&&h.amount>=0.f&&h.amount<=1.0e6f))return b;
            for(float c:h.offset)if(!std::isfinite(c)||std::fabs(c)>327.0)return b;
            if(h.kind!=mod::bossmirror::HitKindNone&&!(r.kind==bc::StoryBossHiggs&&h.kind==mod::bossmirror::HitKindHiggsFinish))return b;
        }
    }
    b.reserve(8+4*r.damage.size()*(hasStagger?2:1)+(r.hits.empty()?0:1+HitBytes*r.hits.size()));
    b.push_back(ReportFormat);
    b.push_back(r.kind);
    b.push_back(uint8_t(r.damage.size()));
    b.push_back(uint8_t((hasStagger?1u:0u)|(r.alive?2u:0u)|(r.hits.empty()?0u:4u)));
    put(b,encodeDm(r.distance),2);
    b.push_back(r.bossPhase);b.push_back(0);
    for(float d:r.damage)put(b,uint32_t(std::lround(std::clamp(std::isfinite(d)?d:0.f,0.f,1000000.f)*1000.f)),4);
    if(hasStagger)for(float g:r.stagger)put(b,uint32_t(std::lround(std::clamp(std::isfinite(g)?g:0.f,0.f,1000000.f)*1000.f)),4);
    if(!r.hits.empty()){
        b.push_back(uint8_t(r.hits.size()));
        for(auto& h:r.hits){
            put(b,h.seq,4);put(b,h.attack,2);put(b,floatBits(h.amount),4);put(b,h.part,4);
            for(float c:h.offset)put(b,uint16_t(cms(double(c))),2);
            b.push_back(h.kind);
        }
    }
    return b;
}

std::optional<Report> decodeReport(const std::vector<uint8_t>& b){
    if(b.size()<8||b[0]!=ReportFormat||!bc::storyBossFightKind(b[1]))return std::nullopt;
    const size_t n=b[2];if(n<1||n>MaxParts)return std::nullopt;
    const uint8_t flags=b[3];if(flags&~7u)return std::nullopt;
    if(b[6]>higgs::Phases||b[7])return std::nullopt;
    const bool hasStagger=(flags&1u)!=0,hasHits=(flags&4u)!=0;
    if(hasHits&&b[1]!=bc::StoryBossHiggs&&b[1]!=bc::StoryBossCliff)return std::nullopt;
    const size_t base=8+4*n*(hasStagger?2:1);
    size_t nHits=0;
    if(hasHits){
        if(b.size()<base+1)return std::nullopt;
        nHits=b[base];if(nHits<1||nHits>HitsMax)return std::nullopt;
    }
    const size_t expected=base+(hasHits?1+HitBytes*nHits:0);
    if(b.size()!=expected)return std::nullopt;
    Report r;r.kind=b[1];r.alive=(flags&2u)!=0;r.bossPhase=b[6];
    r.distance=decodeDm(uint16_t(get(b.data()+4,2)));
    size_t o=8;
    r.damage.reserve(n);
    for(size_t i=0;i<n;++i,o+=4){auto v=get(b.data()+o,4);if(v>1000000000u)return std::nullopt;r.damage.push_back(float(v)/1000.f);}
    if(hasStagger){
        r.stagger.reserve(n);
        for(size_t i=0;i<n;++i,o+=4){auto v=get(b.data()+o,4);if(v>1000000000u)return std::nullopt;r.stagger.push_back(float(v)/1000.f);}
    }
    if(hasHits){
        ++o;
        for(size_t i=0;i<nHits;++i,o+=HitBytes){
            Hit h;h.seq=uint32_t(get(b.data()+o,4));h.attack=uint16_t(get(b.data()+o+4,2));h.amount=bitsFloat(uint32_t(get(b.data()+o+6,4)));
            h.part=uint32_t(get(b.data()+o+10,4));
            for(unsigned k=0;k<3;++k)h.offset[k]=float(sget(b.data()+o+14+2*k,2))/100.f;
            h.kind=b[o+20];
            if(!(std::isfinite(h.amount)&&h.amount>=0.f&&h.amount<=1.0e6f))return std::nullopt;
            if(h.kind!=mod::bossmirror::HitKindNone&&!(r.kind==bc::StoryBossHiggs&&h.kind==mod::bossmirror::HitKindHiggsFinish))return std::nullopt;
            r.hits.push_back(h);
        }
    }
    return r;
}

// ---- StoryBoss state machine -----------------------------------------------------------------------------------------
StoryBoss::StoryBoss(Settings s,Api a,std::function<void(const std::string&)> log)
    :settings_(s),api_(std::move(a)),log_(log?std::move(log):[](const std::string&){}){
    settings_.most=uint8_t(std::clamp<unsigned>(settings_.most,1,bc::FightVisitorsMax));
}

std::vector<std::string> StoryBoss::takeNotices(){
    auto out=std::move(notices_);notices_.clear();return out;
}

void StoryBoss::refuseUnknown(const Local& l,bc::Client& client,uint64_t now){
    if(role_!=Role::None)resetAll(client,"story boss changed to an unsupported type",true,now,false);
    const std::string reason=l.refusalReason.empty()?"unrecognised story boss type":l.refusalReason;
    if(!refusedNoted_||lastRefusal_!=reason){
        refusedNoted_=true;lastRefusal_=reason;++counters_.refusedUnknown;
        log_("STORYBOSS refused safely: "+reason+" (fighting alone)\n");
        notices_.push_back("This story boss is not supported for co-op yet; fighting alone.");
    }
}

void StoryBoss::resetAll(bc::Client& client,const char* why,bool tellServer,uint64_t now,bool quiet){
    if(role_==Role::Owner){
        if(tellServer)client.closeFight();
        log_(std::string("STORYBOSS closed ownership (")+why+")\n");
    }else if(role_==Role::Visitor){
        lastVisit_={owner_,fight_};
        lastMine_=mine_;
        if(tellServer)client.leaveFight();
        if(quiet)leftAt_[{owner_,fight_}]=now;
        ++counters_.released;
        log_(std::string("STORYBOSS left fight of player ")+std::to_string(owner_)+" ("+why+")\n");
    }
    role_=Role::None;owner_=0;fight_=0;kind_=0;joined_=false;seenUnbeaten_=false;
    visitors_.clear();handingOff_=false;handOffCandidateId_=0;handOffCandidateSince_=0;
    lastLives_.clear();lastStagger_.clear();mine_=Report{};sent_=Report{};sentOnce_=false;
    pendingMirror_.reset();mirroredOnce_=false;visitorsTold_=0;waitingSince_=0;
    frame_=OwnerFrame{};ring_.clear();lifeOwned_=false;
    trackedCatchers_.clear();defeatedCatchers_.clear();annihilatedCatchers_.clear();
}

void StoryBoss::onCatchEdge(const catchfeed::Edge& e){
    if(!e.id||role_==Role::None)return;
#ifndef MUTANT_STORYBOSS_CATCH_HUMAN
    if(isHumanKind(kind_))return;
#endif
#ifndef MUTANT_STORYBOSS_CATCH_ID_UNCHECKED
    if(!isHumanKind(kind_)&&!trackedCatchers_.count(e.id))return;
#endif
    if(e.kind==catchfeed::Kind::Spawn){defeatedCatchers_.erase(e.id);annihilatedCatchers_.erase(e.id);return;}
    if(e.kind==catchfeed::Kind::Annihilate||(e.kind==catchfeed::Kind::Gone&&e.annihilated)){
#ifndef MUTANT_STORYBOSS_CATCH_ANNIHILATE_DEFEATS
        defeatedCatchers_.erase(e.id);
#endif
        if(annihilatedCatchers_.insert(e.id).second)++counters_.catchAnnihilates;
        return;}
    if(e.kind==catchfeed::Kind::Defeat||(e.kind==catchfeed::Kind::Gone&&e.defeated)){
        if(!annihilatedCatchers_.count(e.id)&&defeatedCatchers_.insert(e.id).second)++counters_.catchDefeats;
        return;}
#ifdef MUTANT_STORYBOSS_CATCH_PLAIN_GONE
    if(e.kind==catchfeed::Kind::Gone){defeatedCatchers_.insert(e.id);++counters_.catchDefeats;}
#endif
}

void StoryBoss::postState(Phase phase,uint64_t handOffTo,const Local& l,bc::Client& client,uint64_t now){
    if(parts_.empty()||!bc::storyBossFightKind(kind_))return;
    State s;s.phase=phase;s.kind=kind_;s.ownerDistance=l.bossDistance;s.handOffTo=handOffTo;s.bossPhase=bossPhaseOf(parts_);
    bool hasStagger=false;
    for(size_t i=0;i<parts_.size()&&i<MaxParts;++i){
        s.lives.push_back(parts_[i].percent);
        if(parts_[i].hasStagger)hasStagger=true;
    }
    if(hasStagger)for(size_t i=0;i<parts_.size()&&i<MaxParts;++i)s.stagger.push_back(parts_[i].stagger);
    if(settings_.mirror&&l.mirror&&(kind_==bc::StoryBossHiggs||kind_==bc::StoryBossCliff))s.mirror=quantised(*l.mirror);
    if(settings_.mirror&&kind_==bc::StoryBossTitan&&phase==Phase::Running)s.arena=l.arena;
    auto bytes=encode(s);
    if(!bytes.empty()&&client.postFight(bytes)){
        ++counters_.states;stateAt_=now;postedLives_=s.lives;
    }
}

void StoryBoss::becomeOwner(const Local& l,bc::Client& client,uint64_t now,const char* why){
    if(role_==Role::Visitor)resetAll(client,"taking over ownership",true,now,false);
    if(++nextFight_==0)nextFight_=1;
    info_=bc::FightInfo{};
    info_.fight=nextFight_;info_.kind=l.kind;info_.most=settings_.most;info_.radius=BossRange;
    info_.place=l.at;info_.area=l.area;
    role_=Role::Owner;owner_=client.id();fight_=info_.fight;kind_=l.kind;
    ownedSince_=now;stateAt_=0;visitors_.clear();visitorsTold_=0;
    handingOff_=false;handOffCandidateId_=0;handOffCandidateSince_=0;
    becomeOwnerNow_=false;handOffTarget_=0;waitingSince_=0;
    client.hostFight(info_,now);++counters_.hosted;
    postState(Phase::Running,0,l,client,now);
    log_("STORYBOSS owning "+std::string(kindName(kind_))+" fight "+std::to_string(fight_)+" ("+why+", distance "+distText(l.bossDistance)+")\n");
}

void StoryBoss::becomeVisitor(uint64_t ownerId,uint32_t fightId,const Local& l,bc::Client& client,uint64_t now){
    if(role_==Role::Owner){client.closeFight();visitors_.clear();handingOff_=false;}
    if(!client.joinFight(ownerId,fightId,now))return;
    role_=Role::Visitor;owner_=ownerId;fight_=fightId;kind_=l.kind;joined_=false;
    sentOnce_=false;reportAt_=0;mirroredOnce_=false;lastMirrorAt_=0;pendingMirror_.reset();
    waitingSince_=0;handOffTarget_=0;
    lastLives_.clear();lastStagger_.clear();
    bool hasStagger=false;
    for(size_t i=0;i<parts_.size()&&i<MaxParts;++i){
        lastLives_.push_back(parts_[i].percent);
        if(parts_[i].hasStagger)hasStagger=true;
    }
    if(hasStagger)for(size_t i=0;i<parts_.size()&&i<MaxParts;++i)lastStagger_.push_back(parts_[i].stagger);
    // Rejoining the exact same fight continues cumulative totals so the owner's watermark never drops later hits.
    const bool again=lastVisit_==std::make_pair(ownerId,fightId)&&lastMine_.kind==kind_
        &&lastMine_.damage.size()==lastLives_.size()&&lastMine_.stagger.size()==lastStagger_.size();
    if(again){
        mine_=lastMine_;mine_.alive=!l.dead;mine_.distance=l.bossDistance;
    }else{
        mine_=Report{};mine_.kind=kind_;mine_.alive=!l.dead;mine_.distance=l.bossDistance;
        mine_.damage.assign(lastLives_.size(),0.f);
        if(hasStagger)mine_.stagger.assign(lastStagger_.size(),0.f);
    }
    lastVisit_={ownerId,fightId};
    sent_=Report{};
    log_("STORYBOSS joining "+std::string(kindName(kind_))+" fight "+std::to_string(fight_)+" of player "+std::to_string(owner_)+"\n");
}

bool StoryBoss::offerBeatsUs(const bc::Offer& o,const Local& l,uint64_t selfId) const {
    // Prefer a fight that already has more participants so established groups do not split.
    if(o.visitors!=visitors_.size())return o.visitors>visitors_.size();
    // Next, prefer the player nearer to the boss when boss position is known.
    if(l.hasBossPos&&l.bossDistance>=0){
        double od=dist3(o.info.place,l.bossPos);
        if(std::fabs(od-l.bossDistance)>2.0)return od<l.bossDistance;
    }
    // Deterministic tie-break: lower player id wins.
    return o.owner<selfId;
}

uint64_t StoryBoss::electionDelay(const Local& l,uint64_t selfId) const {
    double d=l.bossDistance>=0?std::clamp(l.bossDistance,0.0,100.0):50.0;
    uint64_t wait=ElectionBaseMs+uint64_t(d*15.0)+(selfId%7)*20;
    return std::min(wait,ElectionMaxMs);
}

void StoryBoss::handleNews(const Local& l,bc::Client& client,uint64_t now){
    if(role_==Role::None)return;
    for(auto& n:client.takeFightNews()){
        if(!n.delivered){
            auto s=n.status.status;
            if(role_==Role::Owner){
                if(s==bc::FightStatus::Off&&!offTold_){offTold_=true;log_("STORYBOSS the server takes no fights\n");}
                if(s==bc::FightStatus::Open&&n.status.visitors!=visitorsTold_){
                    visitorsTold_=n.status.visitors;
                    log_("STORYBOSS "+std::to_string(visitorsTold_)+" other porter(s) in this "+std::string(kindName(kind_))+" fight\n");
                    if(visitorsTold_>0)notices_.push_back("Fighting "+std::string(kindName(kind_))+" together ("+std::to_string(unsigned(visitorsTold_)+1)+" porters).");
                }
                continue;
            }
            if(role_!=Role::Visitor||n.status.owner!=owner_||n.status.fight!=fight_)continue;
            if(s==bc::FightStatus::Joined){
                if(!joined_){
                    joined_=true;++counters_.joined;
                    log_("STORYBOSS joined "+std::string(kindName(kind_))+" fight of player "+std::to_string(owner_)+"\n");
                    notices_.push_back("Joined story boss fight ("+std::string(kindName(kind_))+").");
                }
                continue;
            }
            // The owner closed the fight of a catcher it had taken to the floor: its game ended the catcher, so this game's own ends too
            // (the glue gives it the finishing hit, and this game's story credits the defeat). A catcher's end is not a Defeated state:
            // the boss fight flag stays through the ending cutscene, so the owner only closes the fight.
#ifndef MUTANT_STORYBOSS_CLOSE_NO_DEFEAT
            if(s==bc::FightStatus::Closed&&frame_.have&&!isHumanKind(kind_)&&frame_.lifePercent>=0&&frame_.lifePercent<=Floor+FinishSlack){ownerDefeated_=true;defeatQuietUntil_=now+DefeatQuietMs;}
#endif
            static const char* why[]={"","","","full","no such fight","out of reach","busy","closed by owner","owner left","out of reach","left","no fights here"};
            const bool quiet=(s==bc::FightStatus::Full||s==bc::FightStatus::Far||s==bc::FightStatus::Released);
            resetAll(client,why[std::min<size_t>(size_t(s),11)],false,now,quiet);
            continue;
        }
        if(role_==Role::Owner){handleReport(n,l,now);continue;}
        if(role_!=Role::Visitor||!joined_)continue;
        if(!n.bytes.empty()&&n.bytes[0]==PlaceFormat){
            if(auto p=decodePlace(n.bytes);p&&p->first==kind_){frame_.mirror=p->second;frame_.placeAt=now;++counters_.placesTaken;}
            else ++counters_.malformed;
            continue;
        }
        auto st=decodeState(n.bytes);
        if(!st){++counters_.malformed;continue;}
#ifndef MUTANT_STORYBOSS_KIND_MIX
        if(st->kind!=kind_){++counters_.kindMismatch;continue;}
#endif
        ++counters_.statesTaken;
        frame_.have=true;frame_.at=now;frame_.lifePercent=st->lives.empty()?-1.f:st->lives[0];frame_.bossPhase=st->bossPhase;
        frame_.defeated=st->phase==Phase::Defeated;
        if(settings_.mirror)frame_.arena=st->arena;
        if(st->mirror)frame_.mirror=*st->mirror;else if(!placedKind(kind_))frame_.mirror=Mirror{};   // a catcher's, whale's or titan's place comes in its own message
        if(st->phase==Phase::HandOff){
            applyMirrored(*st,l,now,true);
            if(st->handOffTo==client.id()){
                ++counters_.handOffsTaken;
                becomeOwnerNow_=true;
                log_("STORYBOSS received hand-off from player "+std::to_string(owner_)+": becoming owner\n");
                resetAll(client,"handed off to this player",true,now,true);
            }else{
                handOffTarget_=st->handOffTo;handOffTargetUntil_=now+5000;
                resetAll(client,"owner handed off to another player",true,now,true);
            }
            continue;
        }
        if(st->phase==Phase::Defeated){
            applyMirrored(*st,l,now,true);
            resetAll(client,"owner defeated the story boss",true,now,true);
            ownerDefeated_=true;defeatQuietUntil_=now+DefeatQuietMs;
            continue;
        }
        applyMirrored(*st,l,now,false);
    }
}

void StoryBoss::handleReport(const bc::FightNews& n,const Local& l,uint64_t now){
    auto r=decodeReport(n.bytes);
    if(!r){++counters_.malformed;return;}
#ifndef MUTANT_STORYBOSS_KIND_MIX
    if(r->kind!=kind_){++counters_.kindMismatch;return;}
#endif
    ++counters_.reportsTaken;
    auto& v=visitors_[n.source];
    v.distance=r->distance;v.alive=r->alive;v.lastHeardAt=now;
    // Higgs: a percent of another phase's full life is not one of this phase. The watermark moves on, nothing is applied.
    bool samePhase=r->bossPhase==bossPhaseOf(parts_);
#ifdef MUTANT_STORYBOSS_PHASE_MIX
    samePhase=true;
#endif
    if(!samePhase)++counters_.phaseMismatch;
    // Hits the visitor's game landed on its copy: applied here through the game's own hit path, each once. A visitor whose copy
    // is held by the mirror engine sends hits, not damage (its life is the owner's): the percent steps below stay for the rest.
    if(!r->hits.empty())takeHits(*r,v,n.source,l,now);
    for(size_t i=0;i<r->damage.size()&&i<parts_.size();++i){
        if(v.damage.size()<=i)v.damage.resize(i+1,0.f);
#ifndef MUTANT_STORYBOSS_DOUBLE
        float due=r->damage[i]-v.damage[i];
#else
        float due=r->damage[i];
#endif
        // Keep small weapon hits until their sum crosses the reporting threshold.
#ifndef MUTANT_TITAN_DAMAGE_SMALL
        if(kind_==bc::StoryBossTitan&&samePhase&&due<DamageThreshold)continue;
#endif
        v.damage[i]=std::max(v.damage[i],r->damage[i]);
        if(!samePhase||!(due>=DamageThreshold))continue;
        float was=parts_[i].percent;
        if(was<=Floor)continue;
#ifndef MUTANT_STORYBOSS_KILL_ZERO
        float next=std::max(was-due,Floor);
#else
        float next=std::max(was-due,0.f);
#endif
        // A titan processes damage in its next update. Never write the same loss on delivery.
#ifndef MUTANT_STORYBOSS_TITAN_HIT
        if(kind_==bc::StoryBossTitan&&parts_[i].titanDamage&&settings_.hits&&api_.titanHit){
            // A lethal report stays on the guarded writer unless lethal hits are enabled.
#ifndef MUTANT_STORYBOSS_TITAN_FLOOR
            const bool allowed=next>Floor+FinishSlack||settings_.lethal;
#else
            const bool allowed=true;
#endif
            if(allowed&&api_.titanHit(parts_[i],was-next)){
                ++counters_.hitsApplied;++counters_.damageApplied;
                log_("STORYBOSS titan hit through the game for player "+std::to_string(n.source)+"\n");
                continue;
            }
        }
#endif
        // The visitor's damage reaches the end of this part: a catcher is finished by one real hematic hit (the game ends it as it
        // ends one a player's own weapon took down), not left at the floor for the owner to land the last hit.
        #ifndef MUTANT_STORYBOSS_FINISH_OFF
        #ifdef MUTANT_STORYBOSS_FINISH_EXACT
        if(was-due<=Floor&&settings_.finish&&api_.finish&&!isHumanKind(kind_)){
#else
        if(was-due<=Floor+FinishSlack&&settings_.finish&&api_.finish&&!isHumanKind(kind_)){
#endif
#else
        if(false){
#endif
            // The finishing hit lands on a catcher at the floor, where any hematic damage ends it (the partner's order; live: a hit on one at
            // 75 percent took off only a part). A finish that does not deliver leaves it at the floor, as before.
#ifndef MUTANT_STORYBOSS_FINISH_NO_FLOOR
            if(api_.hurt)api_.hurt(parts_[i],Floor);
#endif
            if(api_.finish(parts_[i])){++counters_.finishes;parts_[i].percent=Floor;
                log_("STORYBOSS player "+std::to_string(n.source)+" finished part "+std::to_string(i)+" with a real hit\n");continue;}
            ++counters_.finishFailed;
        }
        if(api_.hurt)api_.hurt(parts_[i],next);
        parts_[i].percent=next;
        ++counters_.writes;++counters_.damageApplied;
        log_("STORYBOSS player "+std::to_string(n.source)+" dealt "+pct(due)+"% to part "+std::to_string(i)+" -> "+pct(next)+"%\n");
    }
    if(!r->stagger.empty()&&api_.setStagger){
        for(size_t i=0;i<r->stagger.size()&&i<parts_.size();++i){
            if(!parts_[i].hasStagger)continue;
            if(v.stagger.size()<=i)v.stagger.resize(i+1,0.f);
            float due=r->stagger[i]-v.stagger[i];
            v.stagger[i]=std::max(v.stagger[i],r->stagger[i]);
            if(!samePhase||!(due>=DamageThreshold))continue;
            float next=std::min(parts_[i].stagger+due,100.f);
            api_.setStagger(parts_[i],next);
            parts_[i].stagger=next;++counters_.staggerApplied;
        }
    }
}

void StoryBoss::noteTitanDamage(float percent){
    if(joined()&&kind_==bc::StoryBossTitan&&settings_.hits&&mine_.damage.size()==1&&percent>0&&std::isfinite(percent))
        mine_.damage[0]+=std::min(percent,100.f);
}

void StoryBoss::missingTitanDamage(Part& p,float percent){
    if(role_!=Role::Owner||kind_!=bc::StoryBossTitan||!settings_.hits||!p.titanDamage||!api_.hurt
        ||!(percent>0&&std::isfinite(percent))||p.percent<=Floor)return;
    p.percent=std::max(Floor,p.percent-percent);
    api_.hurt(p,p.percent);
    ++counters_.writes;
}

void StoryBoss::noteHit(Hit h,uint64_t now){
    if(role_!=Role::Visitor||!joined_||!settings_.hits||!isHumanKind(kind_))return;
    if(++hitSeq_==0)hitSeq_=1;
    h.seq=hitSeq_;
    if(ring_.size()>=HitsMax){ring_.erase(ring_.begin());++counters_.hitsDropped;}
    ring_.push_back({h,now});++counters_.hitsSent;
}

unsigned StoryBoss::activePlayers(uint64_t now) const {
    if(role_!=Role::Owner)return 0;
    unsigned players=1;
    for(auto& [id,vi]:visitors_)if(now<vi.lastHeardAt+VisitorFreshMs)++players;
    return players;
}

float StoryBoss::activeDamageScale(uint64_t now) const {
#ifdef MUTANT_STORYBOSS_SCALE_OFF
    (void)now;return 1.f;
#else
#ifdef MUTANT_STORYBOSS_SCALE_VISITOR
    if(!settings_.scale||role_==Role::None)return 1.f;
    const unsigned players=role_==Role::Owner?activePlayers(now):2u;
    return mod::bossmirror::damageScale(players);
#else
    if(role_!=Role::Owner)return 1.f;
#ifndef MUTANT_STORYBOSS_SCALE_IGNORE_CONFIG
    if(!settings_.scale)return 1.f;
#endif
    return mod::bossmirror::damageScale(activePlayers(now));
#endif
#endif
}

void StoryBoss::takeHits(const Report& r,VisitorInfo& v,uint64_t source,const Local& l,uint64_t now){
    namespace mb=mod::bossmirror;
    if(!settings_.hits||parts_.empty()||!isHumanKind(kind_))return;
    for(auto& h:r.hits){
        // Each hit rides in several reports: the ones taken already are skipped (serial order, wrap-safe).
#ifndef MUTANT_STORYBOSS_HIT_DUP
        if(v.hitSeq&&int32_t(h.seq-v.hitSeq)<=0){++counters_.hitsDup;continue;}
#endif
        v.hitSeq=h.seq;++counters_.hitsTaken;
        mb::HitIn in;
        in.kind=kind_==bc::StoryBossHiggs?mb::Kind::Higgs:mb::Kind::Cliff;
        in.shared=true;in.idOk=true;in.realized=l.mirror.has_value()&&api_.applyHit!=nullptr;
        if(l.mirror){in.state=l.mirror->state;in.asleep=l.mirror->asleep||l.mirror->hidden;in.immune=l.mirror->immune;}
        in.phase=bossPhaseOf(parts_)?int(bossPhaseOf(parts_))-1:0;
        in.distM=std::sqrt(double(h.offset[0])*h.offset[0]+double(h.offset[1])*h.offset[1]+double(h.offset[2])*h.offset[2]);
        in.attack=h.attack;in.amount=h.amount;
        in.rateOk=v.rate.ok(double(now));
        in.lethalAllowed=settings_.lethal;
        in.finish=mod::bossmirror::finishHit(in.kind,h.kind);
        in.life=l.bossLife>=0?l.bossLife:1.0e9f;   // unknown: the guard does not refuse what it cannot see
        auto verdict=mb::hitGate(in);
#ifdef MUTANT_STORYBOSS_HIT_UNGATED
        verdict=mb::HitR::Applied;
#endif
        if(verdict!=mb::HitR::Applied){
            ++counters_.hitsRefused;
            log_("STORYBOSS player "+std::to_string(source)+"'s hit refused: "+mb::text(verdict)+"\n");continue;
        }
        v.rate.note(double(now));
        std::array<double,3> at=l.hasBossPos?l.bossPos:std::array<double,3>{};
        for(unsigned k=0;k<3;++k)at[k]+=h.offset[k];
        Hit scaled=h;
        const float s=activeDamageScale(now);
        if(s<1.f)scaled.amount=h.amount*s;
        if(api_.applyHit(parts_[0],scaled,at)){++counters_.hitsApplied;
            log_("STORYBOSS player "+std::to_string(source)+"'s hit (attack "+std::to_string(h.attack)+") applied through the game's hit path\n");}
        else{++counters_.hitsRefused;log_("STORYBOSS player "+std::to_string(source)+"'s hit did not deliver\n");}
    }
}

void StoryBoss::applyMirrored(const State& s,const Local&,uint64_t now,bool force){
    if(parts_.empty()||s.lives.size()!=parts_.size())return;
#ifndef MUTANT_STORYBOSS_PHASE_MIX
    if(s.bossPhase!=bossPhaseOf(parts_)){++counters_.phaseMismatch;pendingMirror_.reset();return;}   // the owner's Higgs is in another phase
#endif
#ifndef MUTANT_STORYBOSS_MIRROR_RATE
    if(!force&&mirroredOnce_&&now<lastMirrorAt_+MirrorEveryMs){
        pendingMirror_=s;++counters_.mirrorSkippedRate;return;
    }
#else
    (void)force;
#endif
    bool wrote=false;
    for(size_t i=0;i<s.lives.size()&&i<parts_.size();++i){
#ifndef MUTANT_STORYBOSS_KILL_ZERO
        float want=std::max(s.lives[i],Floor);
#else
        float want=s.lives[i];
#endif
#ifndef MUTANT_STORYBOSS_HEAL
        if(want>=parts_[i].percent)continue;
#endif
#ifndef MUTANT_STORYBOSS_MIRROR_THRESHOLD
        if(!force&&std::fabs(parts_[i].percent-want)<MirrorThreshold){
            ++counters_.mirrorSkippedThreshold;continue;
        }
#endif
        if(api_.hurt&&!lifeOwned_)api_.hurt(parts_[i],want);          // the mirror engine writes the copy's life itself
        parts_[i].percent=want;
        ++counters_.writes;++counters_.mirrorWrites;wrote=true;
#ifndef MUTANT_STORYBOSS_ECHO
        if(i<lastLives_.size())lastLives_[i]=want;
#endif
    }
    if(!s.stagger.empty()&&api_.setStagger){
        for(size_t i=0;i<s.stagger.size()&&i<parts_.size();++i){
            if(!parts_[i].hasStagger)continue;
            float want=std::clamp(s.stagger[i],0.f,100.f);
            if(want>parts_[i].stagger+MirrorThreshold){
                api_.setStagger(parts_[i],want);
                parts_[i].stagger=want;
                if(i<lastStagger_.size())lastStagger_[i]=want;
                wrote=true;
            }
        }
    }
    if(wrote){lastMirrorAt_=now;mirroredOnce_=true;}
    pendingMirror_.reset();
}

void StoryBoss::postPlace(const Local& l,bc::Client& client,uint64_t now){
#ifndef MUTANT_STORYBOSS_PLACE_OFF
    if(!placedKind(kind_)||!settings_.mirror||!l.mirror||!l.mirror->poseKnown)return;
#else
    return;
#endif
    const Mirror& m=*l.mirror;
    double moved=0;for(size_t i=0;i<3;++i)moved+=(m.pos[i]-placeSent_.pos[i])*(m.pos[i]-placeSent_.pos[i]);moved=std::sqrt(moved);
    double turn=std::fabs(std::remainder(double(m.yaw)-double(placeSent_.yaw),2*3.14159265358979323846))*180.0/3.14159265358979323846;
    const bool changed=!placeSentOnce_||moved>=PlaceMoveM||turn>=PlaceTurnDeg;
    if(!((changed&&now>=placeAt_+PlaceEveryMs)||now>=placeAt_+PlaceKeepMs))return;
    Mirror out=m;
    // its velocity from the last place sent (the visitors lead the place by it for the message's age)
    if(placeSentOnce_&&now>placeAt_&&now-placeAt_<=PlaceKeepMs*2){const double dt=double(now-placeAt_)/1000.0;for(size_t i=0;i<3;++i)out.vel[i]=float((m.pos[i]-placeSent_.pos[i])/dt);}
    else out.vel={0,0,0};
    auto bytes=encodePlace(kind_,out);
    if(!bytes.empty()&&client.postFight(bytes)){placeSent_=m;placeSentOnce_=true;placeAt_=now;++counters_.places;}
}

void StoryBoss::ownerTick(const Local& l,bc::Client& client,uint64_t now){
    if(handingOff_){
        if(now>=handOffSentAt_+HandOffLingerMs){
            uint64_t target=handOffSentTo_;
            resetAll(client,"handed off to nearer player",true,now,false);
            handOffTarget_=target;handOffTargetUntil_=now+5000;
        }
        return;
    }
    // Owner died: immediately hand off to the nearest alive visitor if any, else close.
    if(l.dead){
        uint64_t next=0;double bestD=1e18;
        for(auto& [id,v]:visitors_){
            if(!v.alive||now>v.lastHeardAt+VisitorFreshMs)continue;
            double d=v.distance>=0?v.distance:1e9;
            if(!next||d<bestD){next=id;bestD=d;}
        }
        if(next){
            postState(Phase::HandOff,next,l,client,now);
            ++counters_.handOffsSent;handingOff_=true;handOffSentAt_=now;handOffSentTo_=next;
            log_("STORYBOSS owner died: handing off to player "+std::to_string(next)+"\n");
        }else resetAll(client,"owner died",true,now,false);
        return;
    }
    // Simultaneous-start merge: if another owner hosts the same story boss kind and beats us, yield and join them.
    const auto& t=mod::activeTimers();
    for(auto it=leftAt_.begin();it!=leftAt_.end();)if(now>=it->second+t.storyBossRejoinQuietMs)it=leftAt_.erase(it);else ++it;
#ifndef MUTANT_STORYBOSS_NO_MERGE
    for(auto& o:client.fightOffers(now)){
        if(o.owner==client.id()||o.info.kind!=kind_)continue;
        auto left=leftAt_.find({o.owner,o.info.fight});
        if(left!=leftAt_.end()&&now<left->second+t.storyBossRejoinQuietMs)continue;
        if(offerBeatsUs(o,l,client.id())){
            ++counters_.merges;
            log_("STORYBOSS yielding ownership of "+std::string(kindName(kind_))+" to player "+std::to_string(o.owner)+"\n");
            becomeVisitor(o.owner,o.info.fight,l,client,now);
            return;
        }
    }
#endif
    // Active nearest-player hand-off with hysteresis (margin + hold time + cooldown). For the story catcher (110) only while the
    // visitors' copies follow the owner's (Local::copiesFollow): else each game's catcher hunts that game's own Sam and its
    // distance says nothing about the others' (live 2026-12-14: three owners in a minute), and its ownership moves only when
    // the owner dies (the hand-off above) or leaves (the visitors' election).
#ifndef MUTANT_STORYBOSS_NO_HANDOFF
#ifndef MUTANT_STORYBOSS_CATCHER_HANDOFF
    const bool distanceHandOff=!placedKind(kind_)||l.copiesFollow;
#else
    const bool distanceHandOff=true;
#endif
#ifndef MUTANT_STORYBOSS_HANDOFF_ATTACK
    const bool attacking=l.attacking;   // an attack begun stays in this game (enemyattack.h)
#else
    const bool attacking=false;
#endif
#ifndef MUTANT_STORYBOSS_HANDOFF_CAUGHT
    if(distanceHandOff&&!l.caught&&!attacking&&l.bossDistance>=0&&now>=ownedSince_+t.storyBossHandOffCooldownMs){
#else
    if(distanceHandOff&&l.bossDistance>=0&&now>=ownedSince_+t.storyBossHandOffCooldownMs){
#endif
        uint64_t bestId=0;double bestD=1e18;
        for(auto& [id,v]:visitors_){
            if(!v.alive||v.distance<0||now>v.lastHeardAt+VisitorFreshMs)continue;
            if(v.distance<bestD||(v.distance==bestD&&id<bestId)){bestId=id;bestD=v.distance;}
        }
#ifndef MUTANT_STORYBOSS_HANDOFF_FLAP
        const bool nearer=bestId!=0&&(bestD+handOffMargin(kind_,l.bossDistance)<l.bossDistance);
        const uint64_t hold=t.storyBossHandOffHoldMs;
#else
        const bool nearer=bestId!=0&&(bestD<l.bossDistance);
        const uint64_t hold=0;
#endif
        if(nearer){
            if(handOffCandidateId_!=bestId){handOffCandidateId_=bestId;handOffCandidateSince_=now;}
            if(now>=handOffCandidateSince_+hold){
                postState(Phase::HandOff,bestId,l,client,now);
                ++counters_.handOffsSent;handingOff_=true;handOffSentAt_=now;handOffSentTo_=bestId;
                log_("STORYBOSS handing off "+std::string(kindName(kind_))+" to nearer player "+std::to_string(bestId)
                    +" ("+distText(bestD)+" vs "+distText(l.bossDistance)+")\n");
                return;
            }
        }else{handOffCandidateId_=0;handOffCandidateSince_=0;}
    }
#endif
    postPlace(l,client,now);
    info_.place=l.at;info_.area=l.area;
    client.hostFight(info_,now);
    // A catcher left at the floor (a rounding rest of the owner's own hits, or a finishing hit that was lost) has no life a visitor's hit could
    // still take off, so no report comes any more and only the owner's own hit would end it (live 2026-12-22, order 16). End it here.
#ifndef MUTANT_STORYBOSS_FLOOR_STUCK
    if(settings_.finish&&api_.finish&&kind_!=bc::StoryBossTitan&&!isHumanKind(kind_)&&!visitors_.empty()){
        bool low=false;for(auto& p:parts_)low=low||p.percent<=Floor+FinishSlack;
        if(!low)atFloorSince_=0;
        else if(!atFloorSince_)atFloorSince_=now;
        else if(now>=atFloorSince_+FloorFinishMs){
            atFloorSince_=now;   // a finish that does not land is tried again after the same wait
            for(auto& p:parts_)if(p.percent<=Floor+FinishSlack&&api_.finish(p)){
                ++counters_.finishes;log_("STORYBOSS a catcher left at the floor is ended with a real hit\n");}
        }
    }else atFloorSince_=0;
#endif
    bool changed=postedLives_.size()!=parts_.size()||(settings_.mirror&&l.arena.has_value());
    for(size_t i=0;!changed&&i<parts_.size();++i)if(std::fabs(parts_[i].percent-postedLives_[i])>=DamageThreshold)changed=true;
    if((changed&&now>=stateAt_+StateEveryMs)||now>=stateAt_+StateKeepMs)postState(Phase::Running,0,l,client,now);
}

void StoryBoss::visitorTick(const Local& l,bc::Client& client,uint64_t now){
    if(l.dead){resetAll(client,"porter died",true,now,false);return;}
    if(!joined_)return;
    // Flush any rate-deferred mirrored state once MirrorEveryMs has elapsed.
    if(pendingMirror_&&now>=lastMirrorAt_+MirrorEveryMs)applyMirrored(*pendingMirror_,l,now,false);
    // Observe local hits since joining.
    if(lastLives_.size()!=parts_.size()){
        lastLives_.clear();for(size_t i=0;i<parts_.size()&&i<MaxParts;++i)lastLives_.push_back(parts_[i].percent);
        mine_.damage.resize(lastLives_.size(),0.f);
    }else{
        for(size_t i=0;i<parts_.size()&&i<MaxParts;++i){
            float p=parts_[i].percent;
            #ifndef MUTANT_STORYBOSS_LIFE_ECHO
            if(p<lastLives_[i]-DamageThreshold&&!lifeOwned_){
#else
            if(p<lastLives_[i]-DamageThreshold){
#endif            // not while the mirror engine holds the copy: its writes are the owner's
                if(mine_.damage.size()<=i)mine_.damage.resize(i+1,0.f);
                mine_.damage[i]+=lastLives_[i]-p;
            }
            lastLives_[i]=p;
        }
    }
    bool hasStagger=false;
    for(size_t i=0;i<parts_.size()&&i<MaxParts;++i)if(parts_[i].hasStagger)hasStagger=true;
    if(hasStagger){
        if(lastStagger_.size()!=parts_.size()){
            lastStagger_.clear();for(size_t i=0;i<parts_.size()&&i<MaxParts;++i)lastStagger_.push_back(parts_[i].stagger);
            mine_.stagger.resize(lastStagger_.size(),0.f);
        }else{
            for(size_t i=0;i<parts_.size()&&i<MaxParts;++i){
                float g=parts_[i].stagger;
                if(g>lastStagger_[i]+DamageThreshold){
                    if(mine_.stagger.size()<=i)mine_.stagger.resize(i+1,0.f);
                    mine_.stagger[i]+=g-lastStagger_[i];
                }
                lastStagger_[i]=g;
            }
        }
    }
#ifndef MUTANT_STORYBOSS_HANDOFF_CAUGHT
    mine_.kind=kind_;mine_.alive=!l.dead&&!l.caught;mine_.distance=l.bossDistance;mine_.bossPhase=bossPhaseOf(parts_);   // alive: can take the boss
#else
    mine_.kind=kind_;mine_.alive=!l.dead;mine_.distance=l.bossDistance;mine_.bossPhase=bossPhaseOf(parts_);
#endif
    // The hits the player landed on the copy ride along until newer ones push them out or they are old (the owner takes each once).
    for(size_t i=0;i<ring_.size();)if(now>=ring_[i].second+HitKeepMs)ring_.erase(ring_.begin()+long(i));else ++i;
    mine_.hits.clear();for(auto& h:ring_)mine_.hits.push_back(h.first);
    bool changed=!sentOnce_||!(mine_==sent_);
    if((changed&&now>=reportAt_+ReportEveryMs)||now>=reportAt_+ReportAgainMs){
        auto bytes=encode(mine_);
        if(!bytes.empty()&&client.postFight(bytes)){sent_=mine_;sentOnce_=true;reportAt_=now;++counters_.reports;}
    }
}

void StoryBoss::idleTick(const Local& l,bc::Client& client,uint64_t now){
    if(l.dead||!client.online())return;
    const uint64_t rejoinQuietMs=mod::activeTimers().storyBossRejoinQuietMs;
    // Prune expired quiet entries.
    for(auto it=leftAt_.begin();it!=leftAt_.end();)if(now>=it->second+rejoinQuietMs)it=leftAt_.erase(it);else ++it;
    if(handOffTarget_&&now>handOffTargetUntil_)handOffTarget_=0;

    if(becomeOwnerNow_){
        becomeOwner(l,client,now,"hand-off successor");
        return;
    }
#ifndef MUTANT_STORYBOSS_DEFEAT_REELECT
    if(now<defeatQuietUntil_)return;   // the owner's boss was defeated: this game's own is being finished, not fought anew
#endif
    // Look for an active offer of the SAME story boss kind.
    const bc::Offer* best=nullptr;
    auto offers=client.fightOffers(now);
    for(auto& o:offers){
        if(o.owner==client.id())continue;
#ifndef MUTANT_STORYBOSS_KIND_MIX
        if(o.info.kind!=l.kind)continue;
#else
        if(!bc::storyBossFightKind(o.info.kind))continue;
#endif
        auto left=leftAt_.find({o.owner,o.info.fight});
        if(left!=leftAt_.end()&&now<left->second+rejoinQuietMs)continue;
        if(handOffTarget_&&o.owner==handOffTarget_){best=&o;break;}
        if(!best||o.visitors>best->visitors||(o.visitors==best->visitors&&o.owner<best->owner))best=&o;
    }
    if(best){becomeVisitor(best->owner,best->info.fight,l,client,now);return;}
    // Wait briefly if another player is expected to take over via hand-off.
    if(handOffTarget_)return;
    // No matching offer: if alone on relay, host right away; otherwise wait deterministic distance-weighted election delay.
    if(client.nearby().empty()){becomeOwner(l,client,now,"sole porter near boss");return;}
    if(!waitingSince_)waitingSince_=now;
    if(now>=waitingSince_+electionDelay(l,client.id()))becomeOwner(l,client,now,"nearest porter elected");
}

void StoryBoss::tick(const Local& l,bc::Client& client,uint64_t now){
    // Private-room Boss Battle replays belong to group_replays, unless group_boss_replays shares them as story bosses.
#ifndef MUTANT_STORYBOSS_REPLAY_HOSTS
#ifndef MUTANT_STORYBOSS_REPLAY_OFF
    if(l.isReplay&&!settings_.replays){
#else
    if(l.isReplay){
#endif
        if(role_!=Role::None)resetAll(client,"boss replay runs",true,now,false);
        return;
    }
#endif
    // Catcher notify feed (catchfeed.h): if every tracked catcher of this BT story boss was defeated and no active
    // catcher remains (either BossBattle cleared or it lingers into the ending cutscene with catchers empty),
    // post Phase::Defeated immediately rather than stalling MisreadGraceMs and closing without Defeated.
    {
        bool allDefeated=role_!=Role::None&&(!trackedCatchers_.empty()
#ifdef MUTANT_STORYBOSS_CATCH_HUMAN
            ||(isHumanKind(kind_)&&!defeatedCatchers_.empty())
#endif
        );
#ifndef MUTANT_STORYBOSS_CATCH_HUMAN
        if(isHumanKind(kind_))allDefeated=false;
#endif
#ifndef MUTANT_STORYBOSS_CATCH_ANNIHILATE_DEFEATS
        if(!annihilatedCatchers_.empty())allDefeated=false;
#endif
#ifndef MUTANT_STORYBOSS_CATCH_ID_UNCHECKED
        for(uint32_t id:trackedCatchers_)if(!defeatedCatchers_.count(id)){allDefeated=false;break;}
#else
        if(defeatedCatchers_.empty())allDefeated=false;
#endif
        const bool catchGone=!l.inBoss||(l.inBoss&&l.available&&l.starting&&!l.understood);
#ifndef MUTANT_STORYBOSS_CATCH_DEFEAT_IGNORED
        if(allDefeated&&catchGone){
            damage_.observe({},true);
            refusedNoted_=false;lastRefusal_.clear();becomeOwnerNow_=false;handOffTarget_=0;
            if(role_==Role::Owner&&!parts_.empty())postState(Phase::Defeated,0,l,client,now);
            resetAll(client,"story boss defeated (catcher notify)",true,now,false);
            defeatQuietUntil_=now+DefeatQuietMs;
            return;
        }
#endif
    }
    // A human boss (Cliff, Higgs) beaten in this fight: AfterBeatBoss rises while BossBattle stays on through the ending, and
    // the reader no longer sees him (Cliff's life 0, Higgs past his last phase). That is the defeat, not a change of type
    // (live 2026-12-17: the owner closed a beaten Cliff's fight as unsupported, so the visitor's copy never got the defeat).
    if(role_!=Role::None&&!l.defeated)seenUnbeaten_=true;
#ifndef MUTANT_STORYBOSS_HUMAN_DEFEAT_DROPPED
    if(role_!=Role::None&&isHumanKind(kind_)&&seenUnbeaten_&&l.inBoss&&l.defeated&&!l.understood){
        damage_.observe({},true);
        refusedNoted_=false;lastRefusal_.clear();becomeOwnerNow_=false;handOffTarget_=0;misreadSince_=0;
        if(role_==Role::Owner&&!parts_.empty())postState(Phase::Defeated,0,l,client,now);
        resetAll(client,"story boss defeated",true,now,false);
        defeatQuietUntil_=now+DefeatQuietMs;
        return;
    }
#endif
    // In a fight, a look that does not see it (BossBattle off with no AfterBeatBoss, or a boss that could be read and was
    // not) is waited out for MisreadGraceMs before the fight is left. A refusal, death and a real defeat act at once.
    {const bool humanOff=(l.kind==bc::StoryBossHiggs||l.kind==bc::StoryBossCliff)&&!humanEnabled(settings_,l.kind);
     // A cutscene between phases (a human boss has one) or a pause can read BossBattle off while the game still plays the
     // fight: a look with the loading, setup, pause or cutscene flags is not the fight gone, nor a misread.
#ifndef MUTANT_STORYBOSS_SETTLING_DROPS
     const bool settlingHold=!l.inBoss&&!l.defeated&&l.settling;
     const bool unseen=role_!=Role::None&&!humanOff&&!l.dead&&!settlingHold&&
         ((!l.inBoss&&!l.defeated)||(l.inBoss&&l.available&&l.starting&&!l.understood));   // starting: the boss not read, but readable
#else
     const bool settlingHold=false;
     const bool unseen=role_!=Role::None&&!humanOff&&!l.dead&&
         ((!l.inBoss&&!l.defeated)||(l.inBoss&&l.available&&l.starting&&!l.understood));
#endif
#ifndef MUTANT_STORYBOSS_MISREAD_DROPS
     if(unseen){
         if(!misreadSince_){misreadSince_=now;++counters_.misreads;}
         if(now<misreadSince_+MisreadGraceMs)return;
         log_("STORYBOSS the fight was not seen for "+std::to_string(MisreadGraceMs)+" ms\n");}
     else misreadSince_=0;
#else
     (void)unseen;
#endif
#ifndef MUTANT_STORYBOSS_SETTLING_DROPS
     if(role_!=Role::None&&settlingHold){handleNews(l,client,now);return;}   // a cutscene or pause between phases: the fight is held, news still taken
#else
     (void)settlingHold;
#endif
    }
    // The start of this BossBattle, moved on while the game still loads or plays the opening cutscene.
    if(!l.inBoss){bossSince_=0;startNoted_=false;}
    else if(!bossSince_||l.settling)bossSince_=now;
    // Not in a story boss fight.
    if(!l.inBoss){
        damage_.observe({},true);
        refusedNoted_=false;lastRefusal_.clear();becomeOwnerNow_=false;handOffTarget_=0;
        if(role_==Role::Owner){
            if(l.defeated&&!parts_.empty())postState(Phase::Defeated,0,l,client,now);
            resetAll(client,l.defeated?"story boss defeated":"left story boss fight",true,now,false);
        }else if(role_==Role::Visitor){
            resetAll(client,l.defeated?"story boss defeated":"left story boss fight",true,now,false);
        }
#ifdef MUTANT_STORYBOSS_NO_BOSS_JOINS
        // Mutant: a bystander who is not in a story boss joins a story boss offer anyway.
        if(l.available&&!l.dead){
            for(auto& o:client.fightOffers(now)){
                if(o.owner!=client.id()&&bc::storyBossFightKind(o.info.kind)){
                    parts_.resize(1);parts_[0].percent=100.f;Local fake=l;fake.kind=o.info.kind;
                    becomeVisitor(o.owner,o.info.fight,fake,client,now);break;
                }
            }
        }
#endif
        return;
    }
    if(!l.available)return;
#ifndef MUTANT_STORYBOSS_ENDING_REFUSES
    // A bare BossBattle (no boss left) once this game's boss was beaten (AfterBeatBoss, or the quiet after the owner's
    // defeat) is the fight's ending: the flag stays through the ending cutscene. Not a new fight to refuse (live
    // 2026-12-15: a visitor was told "not supported for co-op" right after the defeat).
    if(l.starting&&!l.understood&&role_==Role::None&&(l.defeated||now<defeatQuietUntil_))return;
#endif
    if((l.kind==bc::StoryBossHiggs||l.kind==bc::StoryBossCliff)&&!humanEnabled(settings_,l.kind)){
        Local refused=l;refused.understood=false;refused.parts.clear();
        if(refused.refusalReason.empty())refused.refusalReason=std::string(kindName(l.kind))+": human boss reader disabled (unverified)";
        refuseUnknown(refused,client,now);return;
    }
    // A bare BossBattle (no catcher, no known human-boss flag), or an enabled human boss whose actor is not found yet,
    // is a fight still starting: the game sets BossBattle (and the arena flag) through the loading screen and opening
    // cutscene before the boss is spawned. Wait, refuse only after the grace.
#ifndef MUTANT_STORYBOSS_START_REFUSES
    if(l.starting&&!l.understood&&role_==Role::None&&now<bossSince_+mod::activeTimers().storyBossStartGraceMs){
        if(!startNoted_){
            startNoted_=true;++counters_.startWaits;
            if(l.kind==bc::StoryBossHiggs||l.kind==bc::StoryBossCliff)
                log_(std::string("STORYBOSS ")+kindName(l.kind)+" not spawned yet: waiting for the fight to start\n");
            else log_("STORYBOSS BossBattle without a boss yet: waiting for the fight to start\n");
        }
        return;
    }
#endif
    // Refuse safely when the boss type is not understood or has no verified health parts.
#ifndef MUTANT_STORYBOSS_UNKNOWN_ALLOW
    if(!l.understood||!bc::storyBossFightKind(l.kind)||l.parts.empty()){
        refuseUnknown(l,client,now);
        return;
    }
#else
    if(!bc::storyBossFightKind(l.kind)){
        Local forced=l;forced.kind=bc::StoryBossCatcher;forced.understood=true;
        if(forced.parts.empty())forced.parts.push_back(Part{0x1000,100.f,false,0.f,0});
        parts_=forced.parts;
        handleNews(forced,client,now);
        if(role_==Role::Owner)ownerTick(forced,client,now);
        else if(role_==Role::Visitor)visitorTick(forced,client,now);
        else idleTick(forced,client,now);
        return;
    }
#endif
    // Boss kind changed mid-fight (e.g., multi-stage transition from Whale to Higgs): leave old fight first.
    if(role_!=Role::None&&kind_!=l.kind)resetAll(client,"story boss kind changed",true,now,false);
    parts_=l.parts;
    auto lives=[&]{std::vector<std::pair<uint64_t,float>> v;for(auto& p:parts_)v.push_back({p.address^(uint64_t(p.humanPhase)<<56),p.percent});return v;};
    damage_.observe(lives(),true);
    if(parts_.size()>MaxParts)parts_.resize(MaxParts);
    handleNews(l,client,now);
    if(role_==Role::Owner)ownerTick(l,client,now);
    else if(role_==Role::Visitor)visitorTick(l,client,now);
    else idleTick(l,client,now);
    if(role_!=Role::None&&!isHumanKind(kind_))for(const auto& p:parts_)if(p.catcherId)trackedCatchers_.insert(p.catcherId);
    damage_.observe(lives(),false);
}

uint8_t bossPhaseOf(const std::vector<Part>& parts){
    return !parts.empty()&&parts[0].humanKind==bc::StoryBossHiggs?uint8_t(parts[0].humanPhase+1):uint8_t(0);
}

// ---- Native game reader ----------------------------------------------------------------------------------------------
bool humanEnabled(const Settings& settings,uint8_t kind){
    if(kind==bc::StoryBossHiggs){
#ifndef MUTANT_STORYBOSS_HIGGS_OFF
        return settings.higgs;
#else
        return true;
#endif
    }
    if(kind==bc::StoryBossCliff){
#ifndef MUTANT_STORYBOSS_CLIFF_OFF
        return settings.cliff;
#else
        return true;
#endif
    }
    return false;
}

namespace {
// Higgs and Cliff keep their life on their game actors (game_offsets.md, "Titan and Higgs health", "Cliff health"):
// Higgs a phase index and the life left in that phase out of the phase's own full life; Cliff one life out of his
// config's MaxLife. The actor's class is checked first: the unit's actor is the boss, not a soldier or a stand-in.
struct HumanHealth {uint8_t phase=0;float full=0,life=0;uint64_t address=0;};
bool humanHealth(const discovery::Sampler& s,mod::ImageBase base,uint8_t kind,uint64_t actor,HumanHealth& h){
    uint64_t vt=0;
    if(!s.read(actor,&vt,8))return false;
#ifndef MUTANT_STORYBOSS_HUMAN_ACTOR
    if(vt!=base+(kind==bc::StoryBossHiggs?higgs::ActorVtable:cliff::ActorVtable))return false;
#endif
    if(kind==bc::StoryBossHiggs){
        if(!s.read(actor+higgs::Phase,&h.phase,1))return false;
#ifndef MUTANT_STORYBOSS_HIGGS_PHASE
        if(h.phase>=higgs::Phases)return false;    // after the last phase there is no full life to measure against
#endif
        if(!s.read(actor+higgs::PhaseFull+4*uint64_t(h.phase),&h.full,4))return false;
        h.address=actor+higgs::Life;
    }else{
        uint64_t config=0;
        if(!s.read(actor+cliff::Config,&config,8)||!config||!s.read(config+cliff::MaxLife,&h.full,4))return false;
        h.address=actor+cliff::Life;
    }
    if(!s.read(h.address,&h.life,4))return false;
#ifndef MUTANT_STORYBOSS_HUMAN_HEALTH
    if(!std::isfinite(h.full)||!std::isfinite(h.life)||h.full<=0||h.life<=0||h.life>h.full)return false;
#endif
    return true;
}
// One human boss actor: where its life is written, the percent and (Higgs) the phase.
bool humanPart(const discovery::Sampler& s,mod::ImageBase base,uint8_t kind,uint64_t actor,Part& p){
    HumanHealth h;if(!humanHealth(s,base,kind,actor,h))return false;
    p.address=h.address;p.percent=h.life/h.full*100.f;p.humanPhase=h.phase;return true;
}
}

namespace {bool validUnitRva(uint64_t rva){return rva&&rva<=0xffffffffull&&!(rva&7);}}

Local readHumanBoss(const discovery::Sampler& s,mod::ImageBase base,uint8_t kind,uint64_t unitRva,
                    const std::array<double,3>& porterAt){
    Local l;l.inBoss=true;l.kind=kind;
    l.refusalReason=std::string(kindName(kind))+": human actor/health unavailable or ambiguous (unverified)";
    // The unit identity is unknown until measured; zero is deliberately not a wildcard.
    if((kind!=bc::StoryBossHiggs&&kind!=bc::StoryBossCliff)||!validUnitRva(unitRva)){
        l.refusalReason=std::string(kindName(kind))+": human actor-unit vtable RVA unknown or invalid (unverified)";return l;
    }
    const auto list=census::Census::take(s,base);   // the actor census's one walk and bound (census.h)
#ifndef MUTANT_STORYBOSS_HUMAN_BOUNDS
    if(!list.readable()||list.units().empty())return l;
#endif
    unsigned candidates=0;std::vector<Part> parts;
    for(const auto& e:list.units()){
        const uint64_t unit=e.address,vt=e.vtable;uint64_t actors=0;uint32_t n=0;
        if(!unit||!e.vtableKnown)return l;
#ifndef MUTANT_STORYBOSS_HUMAN_UNIT
        if(vt!=base+unitRva)continue;
#endif
        if(!s.read(unit+game::GameActorUnit::ActorCount,&n,4)||!s.read(unit+game::GameActorUnit::Actors,&actors,8))return l;
#ifndef MUTANT_STORYBOSS_HUMAN_BOUNDS
        if(n>1024)return l;
#endif
        if(n&&!actors)return l;
        for(uint32_t j=0;j<n;++j){
            uint64_t actor=0,weak=0;uint8_t live=0;uint32_t lod=0;
            if(!s.read(actors+8*uint64_t(j),&actor,8))return l;
            if(!actor)continue;
            if(!s.read(actor+game::GameActor::Live,&live,1)||!s.read(actor+game::GameActor::Lod,&lod,4))return l;
#ifndef MUTANT_STORYBOSS_HUMAN_LIVE
            if(!live)continue;
            // An active actor without a body may be a boss in transition: do not select another actor instead.
            if(lod!=2)return l;
#endif
            if(!s.read(actor+game::GameActor::EntityWeak,&weak,8)||weak<0x10000||(weak&7))return l;
            uint64_t entity=weak-game::WeakPtrRTTITarget::Bias;Part p;
            if(!humanPart(s,base,kind,actor,p))return l;
            p.humanActor=actor;p.humanEntity=entity;p.humanUnitRva=unitRva;p.humanKind=kind;
            parts.push_back(p);++candidates;
            double pos[3]{};
            if(s.read(entity+game::Entity::Position,pos,sizeof pos)&&std::isfinite(pos[0])&&std::isfinite(pos[1])&&std::isfinite(pos[2])){
                l.hasBossPos=true;l.bossPos={pos[0],pos[2],pos[1]};l.bossDistance=dist3(porterAt,l.bossPos);
            }
        }
    }
#ifndef MUTANT_STORYBOSS_HUMAN_AMBIGUOUS
    if(candidates!=1)return l;
#else
    if(!candidates)return l;
    parts.resize(1);
#endif
    l.parts=std::move(parts);l.understood=true;l.refusalReason.clear();return l;
}

std::optional<float> humanWriteFor(const discovery::Sampler& s,const Part& part,float percent){
    auto fresh=readHumanBoss(s,s.base,part.humanKind,part.humanUnitRva,{});
    if(!fresh.understood||fresh.parts.size()!=1)return {};
    const auto& p=fresh.parts[0];
#ifndef MUTANT_STORYBOSS_HUMAN_STALE
    if(p.humanActor!=part.humanActor||p.humanEntity!=part.humanEntity||p.address!=part.address)return {};
#endif
    HumanHealth h;if(!humanHealth(s,s.base,part.humanKind,p.humanActor,h))return {};
#ifndef MUTANT_STORYBOSS_HIGGS_PHASE_CHANGE
    // A new phase starts at its own full life: a percent taken in the last phase is not one of this phase.
    if(h.phase!=part.humanPhase)return {};
#endif
#ifndef MUTANT_STORYBOSS_HUMAN_WRITE_SAFE
    if(!std::isfinite(percent)||percent<Floor||percent>=p.percent)return {};
#endif
    float life=h.full*percent/100.f;
#ifndef MUTANT_STORYBOSS_HUMAN_WRITE_SAFE
    // Never zero (both floor a hit at 1.0 and end the fight by their own script), never healing.
    if(!std::isfinite(life)||!(life>0)||life>=h.life)return {};
#endif
    return life;
}

namespace {
// The titan's damage component on ENTITY: its life and full life (game_offsets.md, "Titan and Higgs health").
bool titanHealth(const discovery::Sampler& s,mod::ImageBase base,uint64_t comp,uint64_t entity,uint64_t& life,float& now,float& full){
    uint64_t vt=0,owner=0,state=0;
    if(!comp||!s.read(comp,&vt,8))return false;
#ifndef MUTANT_STORYBOSS_TITAN_VTABLE
    if(vt!=base+game::DSCatcherTitanDamageComponent::Vtable)return false;
#endif
    if(!s.read(comp+game::EntityComponent::Owner,&owner,8))return false;
#ifndef MUTANT_STORYBOSS_TITAN_OWNER
    if(owner!=entity)return false;
#endif
    if(!s.read(comp+titan::State,&state,8)||!state||!s.read(state+titan::Life,&now,4)||!s.read(state+titan::Full,&full,4))return false;
#ifndef MUTANT_STORYBOSS_HUMAN_HEALTH
    if(!std::isfinite(now)||!std::isfinite(full)||!(full>0)||now<0||now>full)return false;
#endif
    life=state+titan::Life;return true;
}
}

std::optional<float> titanLifeFor(const discovery::Sampler& s,const Part& part,float percent){
    uint64_t life=0;float now=0,full=0;
#ifndef MUTANT_STORYBOSS_TITAN_ENTITY
    const uint64_t entity=part.titanEntity;   // the component must still belong to the titan that was read
#else
    uint64_t entity=0;s.read(part.titanDamage+game::EntityComponent::Owner,&entity,8);
#endif
    if(!part.titanDamage||!entity)return {};
    if(!titanHealth(s,s.base,part.titanDamage,entity,life,now,full))return {};
#ifndef MUTANT_STORYBOSS_TITAN_STALE
    if(life!=part.address)return {};          // the component got another state block: not the life that was read
#endif
#ifndef MUTANT_STORYBOSS_TITAN_WRITE_SAFE
    // The titan dies when its update sees life <= 0 (0x2a5fccf): never write that, never heal.
    if(!std::isfinite(percent)||percent<Floor)return {};
#endif
    float next=full*percent/100.f;
#ifndef MUTANT_STORYBOSS_TITAN_WRITE_SAFE
    if(!std::isfinite(next)||!(next>0)||next>=now)return {};
#endif
    return next;
}

std::function<void(const Part&,float)> nativeHurt(discovery::Sampler& s){
    auto catcher=bts::nativeHurt(s);
    return [&s,catcher](const Part& p,float percent){
        if(p.humanKind||p.titanDamage){
            auto value=p.humanKind?humanWriteFor(s,p,percent):titanLifeFor(s,p,percent);
#ifdef _WIN32
            if(value)*reinterpret_cast<volatile float*>(p.address)=*value;
#else
            (void)value;
#endif
        }else{
            bts::Catcher c;c.life=p.address;c.percent=p.percent;c.type=p.catcherType;catcher(c,percent);
        }
    };
}

std::vector<CatcherDetail> readStoryCatchers(const discovery::Sampler& s,mod::ImageBase base){
    std::vector<CatcherDetail> out;
    uint64_t manager=0,records=0;int32_t n=0;
    if(!s.read(base+game::DSCatcherManager::Slot,&manager,8)||!manager||!s.read(manager+game::DSCatcherManager::RecordCount,&n,4)||!s.read(manager+game::DSCatcherManager::Records,&records,8)||!records||n<=0||n>64)return out;
    for(int32_t i=0;i<n;++i){
        uint8_t r[game::CatcherRecord::Stride];uint64_t weak=0,list=0;uint32_t id=0;int32_t count=0;
        if(!s.read(records+game::CatcherRecord::Stride*uint64_t(i),r,sizeof r)||r[game::CatcherRecord::Ended])continue;
        std::memcpy(&weak,r,8);std::memcpy(&id,r+game::CatcherRecord::Id,4);
        if(weak<game::WeakPtrRTTITarget::Bias)continue;
        const uint64_t entity=weak-game::WeakPtrRTTITarget::Bias;
        if(!s.read(entity+game::Entity::ComponentCount,&count,4)||!s.read(entity+game::Entity::Components,&list,8)||!list||count<=0||count>512)continue;
        std::vector<uint64_t> comps;comps.resize(size_t(count));
        if(!s.read(list,comps.data(),comps.size()*8))continue;
        for(auto comp:comps){
            uint64_t vtable=0,ownerEntity=0;uint32_t owner=0;float life[2]{};
            if(!comp||!s.read(comp,&vtable,8))continue;
            // The titan (type 3) has no catcher base component: its life is kept by its own damage component, which
            // also writes the record's percent (+0xf4). UNVERIFIED until a live read.
            if(r[game::CatcherRecord::Type]==3&&vtable!=base+game::DSCatcherBaseComponent::Vtable){
                uint64_t at=0;float now=0,full=0;
                if(!titanHealth(s,base,comp,entity,at,now,full))continue;
                CatcherDetail d;d.catcher.life=at;d.catcher.percent=now/full*100.f;d.catcher.type=3;d.catcher.id=id;d.titanDamage=comp;d.titanEntity=entity;
                double gpos[3]{};
                if(s.read(entity+game::Entity::Position,gpos,24)&&std::isfinite(gpos[0])&&std::isfinite(gpos[1])&&std::isfinite(gpos[2])){
                    d.hasPos=true;d.pos={gpos[0],gpos[2],gpos[1]};
                }
                out.push_back(d);break;
            }
            if(vtable!=base+game::DSCatcherBaseComponent::Vtable)continue;
            if(!s.read(comp+game::EntityComponent::Owner,&ownerEntity,8)||ownerEntity!=entity||!s.read(comp+game::DSCatcherBaseComponent::Id,&owner,4)||owner!=id||!s.read(comp+game::DSCatcherBaseComponent::Full,life,8))break;
            if(!(life[0]>0)||!(life[1]>=0)||life[1]>life[0])break;
            CatcherDetail d;
            d.catcher.life=comp+game::DSCatcherBaseComponent::Life;d.catcher.percent=life[1]/life[0]*100.f;d.catcher.type=r[game::CatcherRecord::Type];d.catcher.id=id;
            double gpos[3]{};
            if(s.read(entity+game::Entity::Position,gpos,24)&&std::isfinite(gpos[0])&&std::isfinite(gpos[1])&&std::isfinite(gpos[2])){
                d.hasPos=true;d.pos={gpos[0],gpos[2],gpos[1]};   // game (x,y,z-up) -> core (x,y-up,z)
            }
            out.push_back(d);break;
        }
    }
    return out;
}

std::string actorUnitsSummary(const discovery::Sampler& s,mod::ImageBase base){
    const auto list=census::Census::take(s,base);   // census.h
    if(!list.readable()||list.units().empty())return {};
    std::ostringstream o;
    for(const auto& e:list.units()){
        uint32_t n=0;
        if(e.address&&e.vtableKnown&&s.read(e.address+game::GameActorUnit::ActorCount,&n,4)&&n>0)
            o<<" 0x"<<std::hex<<(e.vtable-base)<<std::dec<<":"<<n;
    }
    return o.str();
}

Local readLocal(const discovery::Sampler& s,mod::ImageBase base,const std::array<double,3>& porterAt,uint32_t area,
                bool available,bool dead,bool isReplay,uint64_t uiFlags,bool uiFlagsKnown,bool acceptReplays,const Settings& humans){
    Local l;l.available=available;l.dead=dead;l.isReplay=isReplay;l.at=porterAt;l.area=area;
    if(!uiFlagsKnown)return l;
    const bool bossBattle=(uiFlags&ui::bit(15))!=0;
    const bool afterBeat=(uiFlags&ui::bit(16))!=0;
    const bool ww1=(uiFlags&ui::bit(32))!=0;
    const bool m650Beach=(uiFlags&ui::bit(33))!=0;
    const bool higgsFistfight=(uiFlags&ui::bit(34))!=0;
    const bool memoriesOfCliff=(uiFlags&ui::bit(51))!=0;
    const bool settling=(uiFlags&(ui::LoadingMask|ui::PausedMask|ui::CutsceneMask|ui::bit(26)))!=0;   // + Setup
    l.defeated=afterBeat;l.settling=settling;
#ifndef MUTANT_STORYBOSS_REPLAY_READ
    if(isReplay&&!acceptReplays)return l;
#else
    if(isReplay&&acceptReplays)return l;
#endif
    // A replay taken as a story boss (group_boss_replays): BossBattle, or the replay's catchers up (whether a replay
    // sets BossBattle is not verified live; its BT boss is a catcher fight of the catcher manager either way).
    if(!bossBattle&&!isReplay)return l;
    auto catchers=readStoryCatchers(s,base);
    if(!bossBattle&&catchers.empty()&&!(isReplay&&(higgsFistfight||memoriesOfCliff||ww1||m650Beach)))return l;
    l.inBoss=true;
    if(!catchers.empty()){
        uint8_t chosen=0;
        double minDist=1e18;
        bool gotPos=false;
        std::array<double,3> closestPos{};
        for(auto& cd:catchers){
            uint8_t k=catcherStoryKind(cd.catcher.type);
            if(!k){
                l.understood=false;l.kind=0;l.parts.clear();
                l.refusalReason="unknown BT catcher type "+std::to_string(unsigned(cd.catcher.type))+" in BossBattle";
                return l;
            }
            // Prefer specific boss kind (Whale / Titan) if present alongside supporting catchers.
            if(!chosen||k==bc::StoryBossWhale||k==bc::StoryBossTitan)chosen=k;
            Part p;p.address=cd.catcher.life;p.percent=cd.catcher.percent;p.catcherType=cd.catcher.type;p.catcherId=cd.catcher.id;p.titanDamage=cd.titanDamage;p.titanEntity=cd.titanEntity;
            l.parts.push_back(p);
        }
#ifndef MUTANT_STORYBOSS_TITAN_PARTS
        // Supporting catchers come and go in a different order on each machine.
        // Never use one as the titan's health slot or shift the damage watermark.
        if(chosen==bc::StoryBossTitan)
            l.parts.erase(std::remove_if(l.parts.begin(),l.parts.end(),[](const Part& p){return p.catcherType!=3;}),l.parts.end());
#endif
        // The distance to the boss itself: a whale's or titan's own body, not the hunters it calls (live 2026-12-15: a hunter at a
        // Sam's feet read the titan "0.0 m" away and handed it over every few seconds); the nearest catcher otherwise.
        for(auto& cd:catchers){
#ifndef MUTANT_STORYBOSS_GIANT_NEAREST_HUNTER
            if((chosen==bc::StoryBossWhale||chosen==bc::StoryBossTitan)&&catcherStoryKind(cd.catcher.type)!=chosen)continue;
#endif
            if(cd.hasPos){
                double d=dist3(porterAt,cd.pos);
                if(d<minDist){minDist=d;gotPos=true;closestPos=cd.pos;}
            }
        }
        l.kind=chosen;l.understood=true;
        if(gotPos){l.bossDistance=minDist;l.hasBossPos=true;l.bossPos=closestPos;}
        return l;
    }
    // No active BT catcher: identify human arenas; retain the original refusal unless explicitly enabled.
    if(higgsFistfight){
        l.kind=bc::StoryBossHiggs;l.understood=false;
        l.refusalReason="Higgs story boss (HiggsFistfight): human boss entity health reader is not verified for build 13300582";
    }else if(memoriesOfCliff||ww1){
        l.kind=bc::StoryBossCliff;l.understood=false;
        l.refusalReason="Cliff story boss (MemoriesOfCliff/WW1): human boss entity health reader is not verified for build 13300582";
    }else if(m650Beach){
        l.kind=bc::StoryBossHiggs;l.understood=false;
        l.refusalReason="Beach story boss (M650Beach): entity health reader is not verified for build 13300582";
    }else{
        // Also how a fight looks while it still loads (live: a Boss Battle replay of the first catcher, through its
        // loading screen and opening cutscene): StoryBoss waits BossStartGraceMs before refusing it.
        l.kind=0;l.understood=false;l.starting=true;
        l.refusalReason="unrecognised BossBattle state (no active BT catcher entity)";
        // A human boss without an arena flag (live 2026-11-23: the Boss Battle replay 290, Higgs, sets BossBattle
        // alone): only with that boss's flag on, told by his own actor unit and actor class with readable health,
        // never by proximity.
        for(uint8_t kind:{bc::StoryBossHiggs,bc::StoryBossCliff}){
            if(!humanEnabled(humans,kind))continue;
            auto h=readHumanBoss(s,base,kind,kind==bc::StoryBossHiggs?humans.higgsUnitRva:humans.cliffUnitRva,porterAt);
            if(h.understood){
                l.kind=kind;l.starting=false;l.understood=true;l.parts=std::move(h.parts);l.refusalReason.clear();
                l.hasBossPos=h.hasBossPos;l.bossPos=h.bossPos;l.bossDistance=h.bossDistance;return l;
            }
        }
    }
    if(humanEnabled(humans,l.kind)){
        auto h=readHumanBoss(s,base,l.kind,l.kind==bc::StoryBossHiggs?humans.higgsUnitRva:humans.cliffUnitRva,porterAt);
        l.understood=h.understood;l.parts=std::move(h.parts);l.refusalReason=h.refusalReason;
        l.hasBossPos=h.hasBossPos;l.bossPos=h.bossPos;l.bossDistance=h.bossDistance;
        if(!l.understood)l.parts.clear();
        // The arena flag is up before the boss spawns (live: Boss Battle replay 292, Cliff under WW1, through its
        // loading and opening cutscene): an actor not found yet is a fight still starting, refused only after the
        // grace. A unit RVA that is unknown or invalid is refused at once (no actor can ever be found).
#ifndef MUTANT_STORYBOSS_HUMAN_START_REFUSES
        if(!l.understood&&validUnitRva(l.kind==bc::StoryBossHiggs?humans.higgsUnitRva:humans.cliffUnitRva))l.starting=true;
#endif
    }
    return l;
}

// ---- Sandbox ---------------------------------------------------------------------------------------------------------
void Sandbox::start(uint8_t kind,size_t parts,bool understood,bool hasStagger,const std::string& reason){
    active_=true;defeated_=false;kind_=kind;understood_=understood;hasStagger_=hasStagger;reason_=reason;starting_=false;
    lives_.assign(parts,100.f);
    staggers_.assign(hasStagger?parts:0,0.f);
}
void Sandbox::startUnknown(const std::string& reason){
    active_=true;defeated_=false;kind_=0;understood_=false;hasStagger_=false;reason_=reason;starting_=false;
    lives_.clear();staggers_.clear();
}
void Sandbox::startPending(){
    startUnknown("unrecognised BossBattle state (no active BT catcher entity)");
    starting_=true;
}
void Sandbox::startHumanPending(uint8_t kind){
    startUnknown(std::string(kindName(kind))+": human actor/health unavailable or ambiguous (unverified)");
    kind_=kind;starting_=true;
}
void Sandbox::hit(size_t part,float percent){
    if(!active_||part>=lives_.size())return;
    lives_[part]-=percent;
    if(lives_[part]<=0.f){lives_[part]=0.f;active_=false;defeated_=true;}
}
void Sandbox::addStagger(size_t part,float percent){
    if(!active_||!hasStagger_||part>=staggers_.size())return;
    staggers_[part]=std::clamp(staggers_[part]+percent,0.f,100.f);
}
void Sandbox::end(bool defeated){active_=false;linger_=false;defeated_=defeated;starting_=false;lives_.clear();staggers_.clear();}
void Sandbox::lingerBeaten(){active_=false;linger_=true;understood_=false;starting_=true;defeated_=true;lives_.clear();staggers_.clear();}
void Sandbox::lingerNoCatcher(){active_=false;linger_=true;understood_=false;starting_=true;defeated_=false;lives_.clear();staggers_.clear();}
void Sandbox::setBossPos(const std::array<double,3>& pos){hasBossPos_=true;bossPos_=pos;}
void Sandbox::clearBossPos(){hasBossPos_=false;}

Local Sandbox::local(const std::array<double,3>& porterAt,bool available) const {
    Local l;l.inBoss=active_||linger_;l.isReplay=isReplay;l.understood=understood_;l.kind=kind_;l.refusalReason=reason_;
    l.starting=(active_||linger_)&&starting_;l.settling=active_&&settling;
    l.available=available;l.dead=dead;l.caught=caught;l.attacking=attacking;l.defeated=defeated_;l.at=porterAt;l.area=area;l.copiesFollow=copiesFollow;
    if(hasBossPos_){l.hasBossPos=true;l.bossPos=bossPos_;l.bossDistance=dist3(porterAt,bossPos_);}
    l.mirror=mirror;l.bossLife=bossLife;
    for(size_t i=0;i<lives_.size();++i){
        Part p;p.address=0x2000+i;p.percent=lives_[i];
        if(hasStagger_&&i<staggers_.size()){p.hasStagger=true;p.stagger=staggers_[i];}
        p.catcherType=kind_==bc::StoryBossWhale?2:kind_==bc::StoryBossTitan?3:0;
        if(isHumanKind(kind_)){p.humanKind=kind_;p.humanPhase=humanPhase;}
        if(!isHumanKind(kind_))p.catcherId=uint32_t(i+1);
        l.parts.push_back(p);
    }
    return l;
}

namespace {constexpr uint64_t SandboxPartBase=0x2000;}   // the sandbox's part addresses
Api Sandbox::api(std::function<uint64_t()> nowFn){
    Api a;
    a.hurt=[this,nowFn](const Part& p,float percent){
        if(!active_||p.address<0x2000)return;
        size_t i=size_t(p.address-0x2000);
        if(i>=lives_.size())return;
        if(percent>lives_[i]+0.001f)++heals;
        lives_[i]=percent;++writes;
        if(nowFn)writeTimes.push_back(nowFn());
        if(!(percent>0.f))++unkillable;
    };
    a.applyHit=[this](const Part&,const Hit& h,const std::array<double,3>&){if(!applyOk)return false;hitsApplied.push_back(h);return true;};
    a.finish=[this](const Part& p){
        if(!finishOk||!active_||p.address<SandboxPartBase)return false;
        size_t i=size_t(p.address-SandboxPartBase);if(i>=lives_.size())return false;
        if(lives_[i]<=Floor+0.001f)++finishesAtFloor;
        lives_[i]=0.f;++finishes;active_=false;if(lingerOnFinish){linger_=true;lives_.clear();}else defeated_=true;return true;};
    a.setStagger=[this](const Part& p,float stagger){
        if(!active_||!hasStagger_||p.address<0x2000)return;
        size_t i=size_t(p.address-0x2000);
        if(i>=staggers_.size())return;
        staggers_[i]=std::clamp(stagger,0.f,100.f);++staggerWrites;
    };
    return a;
}
}
