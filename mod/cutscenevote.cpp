#include "../common/utf8.h"
#include "cutscenevote.h"
#include "../world/json.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
namespace mod::cutscene {
using namespace world::cutscene;
int64_t keyOf(uint64_t id){const int64_t k=int64_t(id&uint64_t(KeyMax));return k?k:1;}
Rule ruleFrom(const std::string& name,bool& known){
    known=true;for(size_t i=0;i<4;++i)if(name==Rules[i])return Rule(i);
    known=false;return Rule::Each;
}

// ---- the server's rule and the player's own
void Policy::read(const std::string& body,uint64_t now){
#ifdef MUTANT_CUTSCENE_POLICY_STICKY
    if(read_)return;
#endif
    // A lost or malformed answer keeps the last good one until it is stale; a readable answer without the rule (an older
    // server) or with a value this mod does not know means players.
    std::string rule="players";
    try{
        auto d=json::parse(body);
        if(!d.get("format").isInt()||d.get("format").integer()!=1||!d.get("settings").isArray())throw std::runtime_error("not a policy");
        bool seen=false;
        for(auto& s:d.get("settings").items()){
            if(s.get("key").string()!="cutscene_skip")continue;
            if(seen)throw std::runtime_error("duplicate cutscene rule");
            seen=true;const auto value=s.get("value").string();bool known=false;ruleFrom(value,known);
            if(value=="players"||known)rule=value;
        }
    }catch(const std::exception&){
#ifdef MUTANT_CUTSCENE_POLICY_FLAP
        rule_="players";at_=now;read_=true;
#endif
#ifdef MUTANT_CUTSCENE_POLICY_FALLBACK
        rule_="majority";at_=now;read_=true;
#endif
        return;
    }
    rule_=rule;at_=now;read_=true;
}
Settings Policy::settings(const Own& own,uint64_t now) const {
    bool fresh=read_&&now>=at_&&now-at_<=PolicyAgeMs;
#ifdef MUTANT_CUTSCENE_POLICY_AGE
    fresh=read_;
#endif
    Settings s;bool known=false;
    const std::string rule=fresh?rule_:"players";
    s.rule=rule=="players"?ruleFrom(own.rule,known):ruleFrom(rule,known);
#ifdef MUTANT_CUTSCENE_POLICY_OWN
    s.rule=ruleFrom(own.rule,known);
#endif
#ifndef MUTANT_CUTSCENE_SETTINGS_CLAMP
    s.voteSeconds=std::clamp(own.voteSeconds,VoteSecondsMin,VoteSecondsMax);
    s.windowSeconds=std::clamp(own.windowSeconds,WindowSecondsMin,WindowSecondsMax);
#else
    s.voteSeconds=own.voteSeconds;s.windowSeconds=own.windowSeconds;
#endif
    s.together=own.together;
    return s;
}

namespace {
bool whole(double x,double least,double most){return std::isfinite(x)&&std::floor(x)==x&&x>=least&&x<=most;}
bool member(int state){return state==In||state==Voted||state==Decided;}
bool voter(int state){return state==Voted||state==Decided||state==LeftDecided;}
int flagsOf(Kind kind,bool skippable,Rule rule){return int(kind)|(skippable?4:0)|(int(rule)<<3);}
std::string idText(uint64_t id){char b[20];std::snprintf(b,sizeof b,"%016llx",(unsigned long long)id);return b;}
const char* kindText(Kind k){return k==Kind::Movie?"movie":k==Kind::Realtime?"realtime":"acting";}
}

// ---- the game's facts
Vote::Mine* Vote::current(){auto f=mine_.find(currentKey_);return currentKey_&&f!=mine_.end()?&f->second:nullptr;}
const Vote::Mine* Vote::current() const {auto f=mine_.find(currentKey_);return currentKey_&&f!=mine_.end()?&f->second:nullptr;}
bool Vote::in(uint64_t id) const {auto* c=current();return c&&c->key==keyOf(id);}
void Vote::leaveNow(Mine& m,int64_t now){
    m.state=local_.decided&&!local_.joined?LeftDecided:Left;++m.seq;m.finishedAt=now;m.dirty=true;
#ifndef MUTANT_CUTSCENE_REPLAY
    lastLeft_[m.key]=now;
#endif
    log_.push_back("CUTSCENE "+idText(m.id)+" left"+(local_.decided?" (skipped by the group)":""));
    currentKey_=0;local_=Local{};
}
void Vote::enter(uint64_t id,Kind kind,bool skippable,uint64_t at){
    const int64_t now=int64_t(at);
    if(!id)return;
    const int64_t k=keyOf(id);
    if(auto* c=current()){
#ifndef MUTANT_CUTSCENE_REENTER
        if(c->key==k)return;   // still in it: the game said it twice
#endif
        leaveNow(*c,now);
    }
    Mine& m=mine_[k];
    m.id=id;m.key=k;m.gen=++serial_;m.seq=1;m.state=In;m.kind=kind;m.skippable=skippable;m.entered=now;m.votedAt=0;m.finishedAt=0;m.lastSay=0;m.dirty=true;m.quick=0;
    currentKey_=k;local_=Local{};
    if(holdDown_)holdSince_=now;   // a skip held from before counts from here
    log_.push_back("CUTSCENE "+idText(id)+" entered ("+kindText(kind)+(skippable?", skippable":", not skippable")+")");
    while(mine_.size()>MineMax){   // his finished ones make room
        auto oldest=mine_.end();
        for(auto it=mine_.begin();it!=mine_.end();++it)if(it->first!=k&&left(it->second.state)&&(oldest==mine_.end()||it->second.finishedAt<oldest->second.finishedAt))oldest=it;
        if(oldest==mine_.end())break;
        mine_.erase(oldest);
    }
}
void Vote::leave(uint64_t id,Why,uint64_t at){
    const int64_t now=int64_t(at),k=keyOf(id);
    auto* c=current();
    if(c&&c->key==k){leaveNow(*c,now);return;}
    auto f=mine_.find(k);   // a ready phase that ends without a cutscene
    if(f!=mine_.end()&&f->second.state==Ready){f->second.state=Left;++f->second.seq;f->second.finishedAt=now;f->second.dirty=true;}
}
void Vote::vote(uint64_t id,bool skip,uint64_t at){
    const int64_t now=int64_t(at);
    auto* c=current();
#ifndef MUTANT_CUTSCENE_VOTE_OUTSIDE
    if(!c||c->key!=keyOf(id))return;   // a vote for a cutscene this game is not in counts for nothing
#else
    if(!c)return;
#endif
    if(!c->skippable||local_.decided||local_.expired)return;
    if(skip&&c->state==In){c->state=Voted;++c->seq;c->votedAt=now;local_.voteSince=now;c->dirty=true;log_.push_back("CUTSCENE "+idText(c->id)+" you voted to skip");}
#ifndef MUTANT_CUTSCENE_WITHDRAW
    else if(!skip&&c->state==Voted){c->state=In;++c->seq;c->dirty=true;log_.push_back("CUTSCENE "+idText(c->id)+" you took your vote back");}
#endif
}
void Vote::holdSkip(bool down,uint64_t at){
    if(down&&!holdDown_)holdSince_=int64_t(at);
    holdDown_=down;
}
bool Vote::lost(const View& v,const Mine* c,int64_t now) const {
#ifndef MUTANT_CUTSCENE_LOST
    if(!v.online)return true;
    return now-std::max<int64_t>(lastRead_,c?c->entered:0)>int64_t(LostMs);
#else
    (void)v;(void)c;(void)now;return false;
#endif
}
Start Vote::ready(uint64_t id,const View& v,uint64_t at){
    const int64_t now=int64_t(at),k=keyOf(id);
    auto f=mine_.find(k);
    auto stop=[&]{if(f!=mine_.end()&&f->second.state==Ready){f->second.state=Left;++f->second.seq;f->second.finishedAt=now;f->second.dirty=true;}return Start::Go;};
#ifndef MUTANT_CUTSCENE_READY_DEFAULT
    if(!v.settings.together||v.settings.rule==Rule::Each||!v.online||v.nearby==0||!readSeen_||now-lastRead_>int64_t(LostMs))return stop();
#else
    if(!v.online)return stop();
#endif
    if(current()&&current()->key==k)return Start::Go;
    if(f==mine_.end()||f->second.state!=Ready){
        Mine& m=mine_[k];
        m.id=id;m.key=k;m.gen=++serial_;m.seq=1;m.state=Ready;m.skippable=true;m.entered=now;m.finishedAt=0;m.lastSay=0;m.dirty=true;m.quick=0;
        f=mine_.find(k);
        log_.push_back("CUTSCENE "+idText(id)+" waiting for the others");
    }
    f->second.asked=now;
    unsigned others=0;
    for(auto& [pk,p]:peers_)if(p.key==k&&(member(p.state)||p.state==Ready)&&now-p.said<=int64_t(TimeoutMs)&&!v.gone.count(p.party))++others;
    if(others>=v.nearby){log_.push_back("CUTSCENE "+idText(id)+" the others are ready");return Start::Go;}
#ifndef MUTANT_CUTSCENE_READY_LIMIT
    if(now-f->second.entered>=int64_t(v.settings.voteSeconds)*1000){log_.push_back("CUTSCENE "+idText(id)+" stopped waiting for the others");return Start::Go;}
#endif
    return Start::Wait;
}

// ---- the server's events
bool Vote::flood(int64_t party,int64_t now){
    auto& times=changes_[party];
    times.erase(std::remove_if(times.begin(),times.end(),[&](int64_t t){return now-t>=int64_t(FloodWindowMs);}),times.end());
#ifndef MUTANT_CUTSCENE_FLOOD
    if(times.size()>=PeerChangeBudget)return false;
#endif
    times.push_back(now);return true;
}
void Vote::hear(const groupevents::Answer& a,uint64_t at){
    if(!a.read)return;
    const int64_t now=int64_t(at);
    const auto split=a.version.rfind('-');const std::string epoch=a.version.substr(0,split);
    if(epoch!=epoch_){
#ifndef MUTANT_CUTSCENE_EPOCH_OLD
        if(oldEpochs_.count(epoch))return;   // a late answer of a server that has been replaced
#endif
        if(!epoch_.empty())oldEpochs_.insert(epoch_);
        epoch_=epoch;   // the players say their state again within a heartbeat: what is known stays until it times out
    }
    lastRead_=now;readSeen_=true;
    if(a.you>0)self_=a.you;
    for(auto& e:a.events){
        if(e.kind!="cutscene")continue;
#ifndef MUTANT_CUTSCENE_OWN
        if(e.own)continue;
#endif
        if(e.party<=0||e.key<1||e.key>KeyMax||e.value<0||e.value>StateMax||e.data.size()!=4)continue;
        if(!whole(e.data[0],1,double(GenerationMax))||!whole(e.data[1],0,127)||(int(e.data[1])&3)==3||!whole(e.data[2],1,double(SequenceMax))||!whole(e.data[3],0,double(InSecondsMax)))continue;
        const uint64_t gen=uint64_t(e.data[0]),seq=uint64_t(e.data[2]);const int flags=int(e.data[1]),state=int(e.value);
        const int64_t said=now-std::min<int64_t>(e.age,86400)*1000,entered=said-int64_t(e.data[3])*1000;
        const auto id=std::make_pair(e.party,e.key);
        auto f=peers_.find(id);
        if(f==peers_.end()){
            unsigned mineOf=0;for(auto& [k,p]:peers_)if(k.first==e.party)++mineOf;
#ifndef MUTANT_CUTSCENE_PEERS
            if(peers_.size()>=PeersMax||mineOf>=PerPeerMax)continue;
#endif
            if(!flood(e.party,now))continue;
            Peer p;p.party=e.party;p.key=e.key;p.gen=gen;p.seq=seq;p.state=state;p.flags=flags;p.entered=entered;p.said=said;p.name=unicode::first(e.name,48);
            if(state==Decided||state==LeftDecided)p.decided=said;
            if(voter(state))p.votedAt=said;
            peers_[id]=p;continue;
        }
        Peer& p=f->second;
#ifndef MUTANT_CUTSCENE_GENERATION
        if(gen<p.gen)continue;   // an earlier viewing of the cutscene
#endif
        if(gen>p.gen){
            if(!flood(e.party,now))continue;
            p=Peer{};p.party=e.party;p.key=e.key;p.gen=gen;p.seq=seq;p.state=state;p.flags=flags;p.entered=entered;p.said=said;p.name=unicode::first(e.name,48);
            if(state==Decided||state==LeftDecided)p.decided=said;
            if(voter(state))p.votedAt=said;
            continue;
        }
#ifndef MUTANT_CUTSCENE_REORDER
        if(seq<p.seq)continue;
#endif
        if(seq==p.seq){   // a repeat keeps the entry alive; the same sequence with another state is no vote
#ifndef MUTANT_CUTSCENE_REPEAT
            if(state!=p.state)continue;
#else
            p.state=state;p.flags=flags;
#endif
            p.said=std::max(p.said,said);continue;
        }
        if(!flood(e.party,now))continue;
        const bool wasDecided=p.state==Decided||p.state==LeftDecided;
#ifndef MUTANT_CUTSCENE_VOTEDAT
        if(voter(state)&&!voter(p.state))p.votedAt=said;
#endif
        p.seq=seq;p.state=state;p.flags=flags;p.said=std::max(p.said,said);if(!e.name.empty())p.name=unicode::first(e.name,48);
        if((state==Decided||state==LeftDecided)&&!wasDecided)p.decided=said;
    }
}

// ---- what the group does
groupevents::Event Vote::event(const Mine& m,int64_t now) const {
    return {"cutscene",m.key,m.state,0,{},{double(m.gen),double(flagsOf(m.kind,m.skippable,m.rule)),double(m.seq),double(std::max<int64_t>(0,(now-m.entered)/1000))}};
}
Step Vote::step(const View& v,uint64_t at){
    Step out;const int64_t now=int64_t(at);
    // Peers that are gone: not said again for the timeout (retained decisions for longer).
    for(auto it=peers_.begin();it!=peers_.end();){
        const Peer& p=it->second;
        const int64_t limit=p.state==LeftDecided?int64_t(RetainMs):int64_t(TimeoutMs);
#ifdef MUTANT_CUTSCENE_TIMEOUT
        const bool gone=false;
#else
        const bool gone=now-p.said>limit;
#endif
        if(gone)it=peers_.erase(it);else ++it;
    }
    for(auto it=changes_.begin();it!=changes_.end();){
        if(it->second.empty()||now-it->second.back()>=int64_t(FloodWindowMs)){it=changes_.erase(it);}else ++it;}
    for(auto it=lastLeft_.begin();it!=lastLeft_.end();){if(now-it->second>int64_t(RetainMs)+int64_t(WindowSecondsMax)*1000)it=lastLeft_.erase(it);else ++it;}
    for(auto& [k,m]:mine_)if(m.state==Ready&&now-m.asked>int64_t(ReadyAskMs)){m.state=Left;++m.seq;m.finishedAt=now;m.dirty=true;}   // nobody asks any more
    Mine* c=current();
    const Rule rule=v.settings.rule;
    out.inCutscene=c!=nullptr;
#ifndef MUTANT_CUTSCENE_INACTIVE
    out.allowLocalSkip=!c;
#endif
    if(c){
        c->rule=rule;
        const bool offline=lost(v,c,now);
        if(offline&&!local_.lostTold){local_.lostTold=true;log_.push_back("CUTSCENE the server is not answering: every player skips for themselves");}
        if(!offline)local_.lostTold=false;
        const Rule use=offline||!c->skippable?Rule::Each:rule;
        // The vote runs out after the waiting limit; the player may then skip alone.
#ifndef MUTANT_CUTSCENE_EXPIRE
        if(!local_.decided&&!local_.expired&&c->state==Voted&&now-local_.voteSince>=int64_t(v.settings.voteSeconds)*1000){
            local_.expired=true;c->state=In;++c->seq;c->dirty=true;
            log_.push_back("CUTSCENE "+idText(c->id)+" the vote ran out: skip again to skip alone");
        }
#endif
        // The group: players in the same cutscene, entered within the window of each other (consecutive gaps), who say they vote.
        struct Who {int64_t entered;const Peer* peer;};
        std::vector<Who> all;
        for(auto& [id,p]:peers_){
            if(p.key!=c->key||!(p.flags&4)||v.gone.count(p.party))continue;
            if(((p.flags>>3)&3)==int(Rule::Each))continue;   // he does not vote
#ifndef MUTANT_CUTSCENE_TIMEOUT
            const bool live=member(p.state)?now-p.said<=int64_t(TimeoutMs):p.state==LeftDecided&&now-p.said<=int64_t(RetainMs);
#else
            const bool live=member(p.state)||p.state==LeftDecided;
#endif
            if(!live)continue;
#ifndef MUTANT_CUTSCENE_REPLAY
            auto left=lastLeft_.find(c->key);
            if(left!=lastLeft_.end()&&p.entered<left->second)continue;   // he was in the earlier viewing
#endif
            all.push_back({p.entered,&p});
        }
        all.push_back({c->entered,nullptr});
        std::sort(all.begin(),all.end(),[](const Who& a,const Who& b){return a.entered<b.entered;});
        const int64_t window=int64_t(v.settings.windowSeconds)*1000;
        size_t from=0,to=0,self=0;for(size_t i=0;i<all.size();++i)if(!all[i].peer)self=i;
        for(size_t i=0;i<=self;++i)if(i==0||all[i].entered-all[i-1].entered>window)from=i;
        for(to=self;to+1<all.size()&&all[to+1].entered-all[to].entered<=window;++to){}
#ifdef MUTANT_CUTSCENE_WINDOW
        from=0;to=all.size()-1;
#endif
        Tally& t=out.tally;
        bool hostIn=v.hostIsMe,hostVoted=v.hostIsMe&&(c->state==Voted||c->state==Decided),joiner=false;
        t.total=unsigned(to-from+1);
        if(c->state==Voted||c->state==Decided){++t.votes;t.voters.push_back(0);}
        for(size_t i=from;i<=to;++i){
            const Peer* p=all[i].peer;if(!p)continue;
            if(voter(p->state)){++t.votes;t.voters.push_back(p->party);}
            if(!p->name.empty())t.names[p->party]=p->name;
            if(p->flags&FlagHost){hostIn=true;t.host=p->party;if(voter(p->state))hostVoted=true;}
            if((p->state==Decided||p->state==LeftDecided)&&p->decided<=c->entered+1000&&((p->flags>>3)&3)==int(rule))joiner=true;
        }
        t.hostIn=hostIn;
        unsigned required=0;bool reached=false;
        switch(use){
        case Rule::Majority:required=t.total/2+1;reached=t.votes>=required;break;
        case Rule::All:required=t.total;reached=t.votes>=required;break;
        case Rule::Host:
            if(hostIn){required=1;reached=hostVoted;}
            else{required=t.total/2+1;reached=t.votes>=required;}
            break;
        case Rule::Each:break;
        }
#ifdef MUTANT_CUTSCENE_MAJORITY_HALF
        if(use==Rule::Majority){required=t.total/2;reached=t.votes>=required&&t.votes>0;}
#endif
#ifdef MUTANT_CUTSCENE_HOST_ABSENT
        if(use==Rule::Host&&!hostIn){required=1;reached=false;}
#endif
        t.required=required;
        // A joiner into a cutscene that was already decided skips at once, if his rule matches the one that decided it.
#ifndef MUTANT_CUTSCENE_JOINER
        if(use!=Rule::Each&&joiner&&!local_.decided){local_.decided=local_.joined=true;log_.push_back("CUTSCENE "+idText(c->id)+" already decided by the group: skipping");}
#else
        (void)joiner;
#endif
        if(use!=Rule::Each&&!local_.decided&&reached

        ){
            local_.decided=true;c->state=Decided;++c->seq;c->dirty=true;
            log_.push_back("CUTSCENE "+idText(c->id)+" skipped by vote: "+std::to_string(t.votes)+" of "+std::to_string(t.total));
        }
        t.self=self_;
        t.decided=local_.decided;   // after the decision above: the card says so in the step that decided
        if(c->state==Voted&&!local_.decided&&!local_.expired)t.leftMs=std::max<int64_t>(0,int64_t(v.settings.voteSeconds)*1000-(now-local_.voteSince));
        // Not voted yet: the clock of the vote the others cast first (it ends their vote, and with it the group's count).
#ifndef MUTANT_CUTSCENE_CLOCK
        else if(c->state==In&&!local_.decided&&!t.voters.empty()){
            int64_t first=0;for(size_t i=from;i<=to;++i){const Peer* p=all[i].peer;if(p&&voter(p->state)&&p->state==Voted&&(first==0||p->votedAt<first))first=p->votedAt;}
            if(first)t.leftMs=std::max<int64_t>(0,int64_t(v.settings.voteSeconds)*1000-(now-first));}
#endif
        // Holding skip for 3 s always skips alone.
        const bool holding=holdDown_&&now-holdSince_>=int64_t(HoldSkipMs);
#ifdef MUTANT_CUTSCENE_HOLD_RULE
        const bool holdWorks=holding&&use==Rule::Each;
#else
        const bool holdWorks=holding;
#endif
        if(holdWorks&&!local_.held&&!local_.decided&&c->skippable){local_.held=true;log_.push_back("CUTSCENE "+idText(c->id)+" skip held: skipping alone");}
        // The skip, once per attempt; a refused one is tried at most twice more.
        const bool want=local_.decided||local_.held;
        if(want&&!local_.gaveUp){
            const int64_t wait=local_.refused?int64_t(SkipRetryMs):int64_t(SkipAckMs);
            if(local_.attempts<SkipAttempts&&(local_.attempts==0||now-local_.lastAttempt>=wait)){
                out.skip=true;out.skipId=c->id;++local_.attempts;local_.lastAttempt=now;local_.refused=false;
            }
#ifndef MUTANT_CUTSCENE_RETRY
            else if(local_.attempts>=SkipAttempts&&now-local_.lastAttempt>=wait){local_.gaveUp=true;log_.push_back("CUTSCENE "+idText(c->id)+" the game did not skip: skip it yourself");}
#endif
#ifdef MUTANT_CUTSCENE_RETRY
            else if(now-local_.lastAttempt>=wait){out.skip=true;out.skipId=c->id;++local_.attempts;local_.lastAttempt=now;}
#endif
        }
#ifndef MUTANT_CUTSCENE_ALONE
        const bool alone=t.total<=1;
#else
        const bool alone=false;
#endif
        out.allowLocalSkip=use==Rule::Each||alone||local_.expired||local_.gaveUp||local_.decided||local_.held;
#ifdef MUTANT_CUTSCENE_ALLOW_ALWAYS
        out.allowLocalSkip=true;
#endif
        if(use!=Rule::Each&&t.total>1){
            if(local_.decided)out.hud="Skipping the cutscene.";
            else if(use==Rule::Host&&hostIn)out.hud="The host decides whether to skip. Hold F10 for 3 s to skip alone.";
            else out.hud="Skip the cutscene: "+std::to_string(t.votes)+" of "+std::to_string(t.total)+" voted, "+std::to_string(required)+" needed. Hold F10 for 3 s to skip alone.";
        }
    }
    // What this player says: every change at once and twice more, then every 5 s while he is in it, and his leave for a while.
    if(rule!=Rule::Each){
        for(auto it=mine_.begin();it!=mine_.end();){
            Mine& m=it->second;
            const bool finished=left(m.state);
            if(finished&&now-m.finishedAt>int64_t(FarewellMs)){it=mine_.erase(it);continue;}
            ++it;
            if(!m.skippable)continue;
            const int64_t gap=int64_t(m.quick==2?1500:2500);
            const bool due=m.dirty||(m.quick>0&&now-m.lastSay>=gap)||now-m.lastSay>=int64_t(HeartbeatMs);
            if(!due)continue;
            said_.erase(std::remove_if(said_.begin(),said_.end(),[&](int64_t x){return now-x>=int64_t(FloodWindowMs);}),said_.end());
#ifndef MUTANT_CUTSCENE_SAY_FLOOD
            if(said_.size()>=SayBudget)continue;   // kept for the next look: the server refuses a flood
#endif
            said_.push_back(now);
            m.rule=rule;
            out.say.push_back(event(m,now));
            if(m.dirty)m.quick=2;else if(m.quick>0)--m.quick;
            m.dirty=false;m.lastSay=now;
        }
    }
    out.log=std::move(log_);log_.clear();
    return out;
}
bool Vote::apply(const Step& s,const Ops& ops,uint64_t at){
    (void)at;
    if(ops.send&&!s.say.empty())ops.send(s.say);
    if(ops.log)for(auto& l:s.log)ops.log(l);
    if(ops.hud)ops.hud(s.hud);
    if(!s.skip)return true;
    const bool ok=ops.skip?ops.skip(s.skipId):false;
    if(!ok){local_.refused=true;if(ops.log)ops.log("CUTSCENE the game refused the skip");}
    return ok;
}
void Vote::reset(){
    mine_.clear();currentKey_=0;local_=Local{};peers_.clear();changes_.clear();said_.clear();lastRead_=0;readSeen_=false;
    epoch_.clear();oldEpochs_.clear();holdDown_=false;lastLeft_.clear();log_.clear();
}

Tick tickMode(Rule rule,bool lab,bool sceneActive,bool stateOn){
    if(lab||sceneActive)return Tick::Full;
#ifndef MUTANT_CUTSCENE_EACH_BLIND
    if(rule==Rule::Each)return stateOn?Tick::ReadOnly:Tick::Skip;
    return Tick::Full;
#else
    return rule==Rule::Each?Tick::Skip:Tick::Full;   // the old early return: the default setting never reads a cutscene, so the follow never plans or starts one
#endif
}
}
