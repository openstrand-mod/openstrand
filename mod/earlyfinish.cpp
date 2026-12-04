#include "earlyfinish.h"
#include <algorithm>
namespace mod::earlyfinish {
namespace {
using handin::Choice;
using handin::Verdict;
std::string cases(size_t n){return std::to_string(n)+(n==1?" case":" cases");}
bool within(const std::set<uint8_t>& part,const std::set<uint8_t>& all){
#ifdef MUTANT_EARLY_SUBSET
    return true;
#endif
    return std::includes(all.begin(),all.end(),part.begin(),part.end());}
}
Rule ruleFrom(const std::string& s){return s=="ask"?Rule::Ask:s=="all"?Rule::All:Rule::Allow;}
std::optional<std::set<uint8_t>> missing(const handin::Group& group,const std::vector<orders::Unit>& units,const std::set<uint64_t>& arrived){
    auto g=group;std::set<uint8_t> included;
    // A case this terminal already stores (an earlier partial delivery) is not missing.
    for(auto& u:g.units){
#ifndef MUTANT_EARLY_STORED
        if(u.flags&2)u.flags|=1;
#endif
        if(u.flags&1)included.insert(u.index);}
    std::vector<uint8_t> required;std::vector<orders::Unit> rows;std::set<uint8_t> known;
    for(auto u:units)if(u.mission==g.order){
        if(known.insert(u.unit).second)required.push_back(u.unit);
#ifndef MUTANT_EARLY_ARRIVED
        if(u.state==orders::NotDelivered&&arrived.count(orders::UnitSync::key(u.mission,u.unit)))u.state=orders::Delivered;
#endif
        rows.push_back(u);
    }
#ifndef MUTANT_EARLY_UNKNOWN
    for(auto& u:g.units)if(!known.count(u.index))return {};   // the page counts a unit the table does not have
#endif
    const auto early=handin::early(g,required,rows,!rows.empty());
    if(early==handin::Early::Unknown)return {};
    std::set<uint8_t> out;
    for(auto& r:rows)if(r.state==orders::NotDelivered&&!included.count(r.unit))out.insert(r.unit);
    return out;
}
bool Finish::usable(uint64_t now) const {
    return view_.sharing&&view_.connected&&!view_.loading&&view_.announced&&
#ifndef MUTANT_EARLY_STALE
        now>=view_.at&&now-view_.at<=ViewMs&&
#endif
        view_.at;
}
bool Finish::asking(uint64_t now) const {return view_.rule==Rule::Ask&&usable(now)&&
#ifndef MUTANT_EARLY_REFUSED
    !refused_&&
#endif
    true;}
bool Finish::needed(uint64_t now) const {
#ifdef MUTANT_EARLY_NEEDED
    return true;
#endif
    return usable(now)&&!view_.orders.empty()&&(view_.rule==Rule::All||asking(now));
}
groupevents::Event Finish::event(const char* kind,uint64_t mission,int64_t value,std::vector<double> data){
    groupevents::Event e{kind,int64_t(mission),value,0,{},std::move(data)};
    e.serial=++serial_;return e;
}
void Finish::withdraw(uint64_t mission,uint64_t now){
    if(!asks_.erase(mission))return;
#ifndef MUTANT_EARLY_WITHDRAW
    farewells_[mission]=Farewell{Farewells,now};
#else
    (void)now;
#endif
}
void Finish::drop(uint64_t now){
    while(!asks_.empty())withdraw(asks_.begin()->first,now);
    tokens_.clear();
}
void Finish::request(uint64_t mission,const std::set<uint8_t>& units,uint64_t now){
    auto old=asks_.find(mission);
    if(old!=asks_.end()&&within(units,old->second.units)){   // the question stands: the same one, not another
        info_.push_back("Asking your group to finish early: "+cases(old->second.units.size())+" missing.");return;}
    auto last=lastAsk_.find(mission);
#ifndef MUTANT_EARLY_SPAM
    if(last!=lastAsk_.end()&&now<last->second+AskGapMs){info_.push_back("Wait a few seconds before you ask your group again.");return;}
#endif
    (void)last;
    ++nonce_;
    Ask a;a.units=units;a.started=now;
#ifndef MUTANT_EARLY_NONCE
    a.nonce=nonce_;
#else
    a.nonce=1;
#endif
    asks_[mission]=a;farewells_.erase(mission);lastAsk_[mission]=now;
    info_.push_back("Asking your group to finish early: "+cases(units.size())+" missing.");
    log_.push_back("EARLYFINISH order "+std::to_string(mission)+" asked, "+cases(units.size())+" missing");
}
Verdict Finish::decide(const handin::Batch& b,uint64_t now){
    // Nobody to ask, no rule, no fresh picture: the game's own confirm stands.
    if(!b.known||view_.rule==Rule::Allow||!usable(now))return Verdict::Pass;
    if(view_.rule==Rule::Ask&&!asking(now))return Verdict::Pass;
    std::vector<std::pair<uint64_t,std::set<uint8_t>>> early;std::vector<uint64_t> whole;
    for(auto& g:b.groups){
#ifndef MUTANT_EARLY_PARTIAL
        if(g.choice!=Choice::Complete)continue;
#endif
        auto order=view_.orders.find(g.order);
#ifndef MUTANT_EARLY_SCOPE
        if(order==view_.orders.end())continue;
#endif
        auto out=missing(g,view_.units,view_.arrived);
        if(!out||out->empty()){whole.push_back(g.order);continue;}
        if(
#ifndef MUTANT_EARLY_ALONE
            order!=view_.orders.end()&&order->second.empty()
#else
            false
#endif
        ){whole.push_back(g.order);continue;}
        early.push_back({g.order,*out});
    }
    auto handed=[&]{for(auto m:whole){withdraw(m,now);tokens_.erase(m);}};
    if(early.empty()){handed();return Verdict::Pass;}
    if(view_.rule==Rule::All){
        size_t n=0;for(auto& e:early)n+=e.second.size();
        info_.push_back("Every case is needed: "+std::to_string(n)+" still missing. You can make a partial delivery.");
        log_.push_back("EARLYFINISH order "+std::to_string(early[0].first)+" held back, "+cases(n)+" missing");
        return Verdict::Back;
    }
    auto agreedTo=[&](uint64_t m,const std::set<uint8_t>& units){
        auto t=tokens_.find(m);
        return t!=tokens_.end()&&within(units,t->second.units)&&
#ifndef MUTANT_EARLY_TOKEN_EXPIRES
            now<t->second.expires&&
#endif
#ifndef MUTANT_EARLY_CONSUME
            (!t->second.passed||now<t->second.passed+PassMs)&&
#endif
            true;};
    bool back=false;
    for(auto& [m,units]:early)if(!agreedTo(m,units)){request(m,units,now);back=true;}
    if(back)return Verdict::Back;
    for(auto& e:early){auto& t=tokens_[e.first];if(!t.passed)t.passed=now;withdraw(e.first,now);
        log_.push_back("EARLYFINISH order "+std::to_string(e.first)+" finished with the group's agreement");}
    handed();
    return Verdict::Pass;
}
void Finish::hear(const groupevents::Answer& a,uint64_t now){
    if(a.finishRefused)refused_=true;
    if(!a.read)return;
    const std::string epoch=a.version.substr(0,a.version.rfind('-'));
    if(epoch!=epoch_){
#ifndef MUTANT_EARLY_EPOCH
        if(oldEpochs_.count(epoch))return;
#endif
        if(!epoch_.empty()){oldEpochs_.insert(epoch_);settle_=now+SettleMs;}
        epoch_=epoch;others_.clear();answers_.clear();self_=0;
    }
    for(auto& e:a.events){
        const bool ask=e.kind=="finishask",vote=e.kind=="finishvote";
        if(!ask&&!vote&&e.kind!="caseready")continue;
        if(e.party<1)continue;
        if(e.own){self_=e.party;
#ifndef MUTANT_EARLY_OWN
            continue;
#endif
        }
        if(!ask&&!vote)continue;
#ifndef MUTANT_EARLY_MALFORMED
        if(!world::storycases::finishValid(e.kind,e.key,e.value,e.place,e.data))continue;
#endif
        const Who who{uint64_t(e.key),e.party};
        if(ask){
            auto& o=others_[who];
#ifndef MUTANT_EARLY_REORDER_ASK
            if(o.stamp&&o.stamp>=e.stamp)continue;
#endif
            const bool same=o.nonce==e.value;
            o.stamp=e.stamp;o.nonce=e.value;o.cases=e.data.size();o.units.assign(e.data.begin(),e.data.end());
            o.name=e.name.empty()?"A player":e.name.substr(0,64);
            // A repeat never makes a question longer.
#ifndef MUTANT_EARLY_LONGER
            if(same)continue;
#endif
            (void)same;
            const uint64_t ago=uint64_t(std::max<int64_t>(0,e.age))*1000;
            o.expires=now+(ago<AskMs?AskMs-ago:0);
        }else{
            auto& v=answers_[who];
#ifndef MUTANT_EARLY_REORDER_VOTE
            if(v.stamp&&v.stamp>=e.stamp)continue;
#endif
            v.stamp=e.stamp;v.nonce=e.value;v.to=e.data.empty()?0:int64_t(e.data[0]);
        }
    }
}
bool Finish::open(const Who& who,const Other& o,uint64_t now) const {
    auto order=view_.orders.find(who.first);
    if(!view_.listen||!usable(now)||refused_||!o.nonce)return false;
#ifndef MUTANT_EARLY_ASK_LEASE
    if(now>=o.expires)return false;
#endif
    if(order==view_.orders.end())return false;
#ifndef MUTANT_EARLY_STRANGER
    if(!order->second.count(who.second))return false;   // not (any more) taking part in this order
#endif
    return true;
}
std::optional<Finish::Who> Finish::prompt(uint64_t now) const {
    std::set<uint64_t> answered;
    for(auto& [who,v]:votes_){auto o=others_.find(who);if(o!=others_.end()&&open(who,o->second,now)&&o->second.nonce==v.nonce)answered.insert(who.first);}
    std::optional<Who> best;uint64_t ends=0;
    for(auto& [who,o]:others_){
        if(!open(who,o,now))continue;
        // The server keeps one answer per player and order: a second question waits until the answered one is over.
#ifndef MUTANT_EARLY_ONE_ANSWER
        if(answered.count(who.first))continue;
#else
        auto v=votes_.find(who);if(v!=votes_.end()&&v->second.nonce==o.nonce)continue;
#endif
        if(!best||o.expires<ends){best=who;ends=o.expires;}
    }
    return best;
}
void Finish::hold(bool down,bool blocked,uint64_t now){
    const bool edge=down&&!down_;down_=down;blocked_=blocked;
    auto p=blocked?std::nullopt:prompt(now);
    if(!down||!p){holding_.reset();return;}
    const auto target=std::make_pair(*p,others_.at(*p).nonce);
#ifdef MUTANT_EARLY_HOLD_EDGE
    if(!holding_){holding_=target;holdSince_=now;}
#endif
    if(edge){holding_=target;holdSince_=now;}
    if(!holding_||*holding_!=target){holding_.reset();return;}   // the question changed under the key: press again
#ifndef MUTANT_EARLY_HOLD
    if(now-holdSince_<HoldMs)return;
#endif
    holding_.reset();
    Vote v;v.nonce=target.second;votes_[*p]=v;
    info_.push_back("You agreed to finish the order early.");
    log_.push_back("EARLYFINISH order "+std::to_string(p->first)+" agreed to player "+std::to_string(p->second));
}
unsigned Finish::agreed(uint64_t mission,const Ask& a) const {
    unsigned n=0;
    for(auto party:view_.orders.at(mission)){
        auto v=answers_.find({mission,party});
        if(v!=answers_.end()&&self_&&
#ifndef MUTANT_EARLY_VOTE_TARGET
            v->second.to==self_&&
#endif
#ifndef MUTANT_EARLY_VOTE_NONCE
            v->second.nonce==a.nonce&&
#endif
            true)++n;
    }
    return n;
}
Finish::Picture Finish::picture(uint64_t now) const {
    Picture p;p.self=self_;
    for(auto& [m,a]:asks_)if(now<a.started+AskMs){Picture::Asked x;x.mission=m;x.party=self_;x.nonce=a.nonce;x.units.assign(a.units.begin(),a.units.end());x.started=a.started;x.own=true;p.asks.push_back(x);}
    for(auto& [who,o]:others_)if(o.nonce&&now<o.expires){Picture::Asked x;x.mission=who.first;x.party=who.second;x.nonce=o.nonce;x.started=o.expires>AskMs?o.expires-AskMs:0;x.name=o.name;
        x.units=o.units;p.asks.push_back(x);}
    for(auto& [who,v]:answers_)p.answers.push_back({who.first,who.second,v.nonce,v.to});
    for(auto& [who,v]:votes_)p.answers.push_back({who.first,self_,v.nonce,who.second});
    for(auto& [m,t]:tokens_)if(now<t.expires&&!t.passed)p.permits.push_back({m,t.expires});
    return p;
}
Step Finish::step(uint64_t now){
    Step out;
    if(refused_&&!refusalTold_){refusalTold_=true;log_.push_back("EARLYFINISH this server does not know the question; finishing early is each player's own there");}
#ifndef MUTANT_EARLY_RULE_CHANGE
    if(!asking(now))drop(now);
#endif
    // An order that ended, was given up or is not shared any more.
    for(auto it=asks_.begin();it!=asks_.end();){auto m=it->first;++it;
#ifndef MUTANT_EARLY_ENDED
        if(!view_.orders.count(m))withdraw(m,now);
#endif
    }
    for(auto it=tokens_.begin();it!=tokens_.end();){
        bool over=now>=it->second.expires||(it->second.passed&&now>=it->second.passed+PassMs);
#ifndef MUTANT_EARLY_TOKEN_ENDED
        over=over||!view_.orders.count(it->first);
#endif
#ifdef MUTANT_EARLY_TOKEN_EXPIRES
        over=false;
#endif
#ifdef MUTANT_EARLY_CONSUME
        over=now>=it->second.expires;
#endif
        if(over)it=tokens_.erase(it);else ++it;}
    for(auto it=asks_.begin();it!=asks_.end();){
        const auto m=it->first;const auto a=it->second;++it;
        auto order=view_.orders.find(m);if(order==view_.orders.end())continue;
#ifndef MUTANT_EARLY_TIMEOUT
        if(now>=a.started+AskMs){
            withdraw(m,now);info_.push_back("Your group did not agree in time.");
            log_.push_back("EARLYFINISH order "+std::to_string(m)+" not agreed in time");continue;}
#endif
        const unsigned total=unsigned(order->second.size()),yes=agreed(m,a);
#ifndef MUTANT_EARLY_SETTLE
        if(now<settle_)continue;   // a restarted server has not heard everybody yet
#endif
        if(!total){   // the last of the others left the order: alone
            withdraw(m,now);info_.push_back("Nobody else has this order any more: confirm again to finish.");continue;}
#ifdef MUTANT_EARLY_IDLE
        if(yes>0){
#elif defined(MUTANT_EARLY_AGREE)
        if(false){
#else
        if(yes>=total){
#endif
            withdraw(m,now);tokens_[m]=Token{a.units,now+TokenMs,0};
            info_.push_back("Your group agreed: confirm again to finish.");
            log_.push_back("EARLYFINISH order "+std::to_string(m)+" agreed by "+std::to_string(yes)+" of "+std::to_string(total));
        }
    }
    auto due=[&](uint64_t& said,unsigned& quick){
        if(said&&now<said+(quick?QuickMs:RepeatMs))return false;
        if(!said)quick=2;else if(quick)--quick;
#ifdef MUTANT_EARLY_REPEAT
        if(said)return false;
#endif
        said=now;return true;};
    for(auto& [m,a]:asks_)if(due(a.said,a.quick))out.say.push_back(event("finishask",m,a.nonce,std::vector<double>(a.units.begin(),a.units.end())));
    for(auto it=farewells_.begin();it!=farewells_.end();){
        auto& f=it->second;
        if(now>=f.next){out.say.push_back(event("finishask",it->first,0,{}));f.next=now+QuickMs;--f.left;}
        if(!f.left)it=farewells_.erase(it);else ++it;}
    for(auto it=votes_.begin();it!=votes_.end();){
        auto o=others_.find(it->first);
        if(o==others_.end()||!open(it->first,o->second,now)||o->second.nonce!=it->second.nonce){it=votes_.erase(it);continue;}
        if(due(it->second.said,it->second.quick))out.say.push_back(event("finishvote",it->first.first,it->second.nonce,{double(it->first.second)}));
        ++it;}
    if(auto p=blocked_?std::nullopt:prompt(now)){
        auto& o=others_.at(*p);
        out.hud=o.name+" wants to finish the order with "+cases(o.cases)+" missing. Hold F10 to agree.";
    }else if(!blocked_&&!asks_.empty()){
        auto& [m,a]=*asks_.begin();
        if(view_.orders.count(m))out.hud="Asking your group to finish early: "+std::to_string(agreed(m,a))+" of "+std::to_string(view_.orders.at(m).size())+" agreed, "+std::to_string((a.started+AskMs-now+999)/1000)+" s";
    }
    // A terminal shows no notices: what was just said to this player is also the caption, and a given permission stays until it is used.
#ifndef MUTANT_EARLY_CAPTION
    for(auto& line:info_)if(line.rfind("Asking",0)!=0){told_=line;toldUntil_=now+ToldMs;}   // the question has its own line while it is open
    if(out.hud.empty()&&!blocked_){
        for(auto& [m,t]:tokens_)if(view_.orders.count(m)&&!t.passed)out.hud="Your group agreed: confirm again to finish.";
        if(out.hud.empty()&&now<toldUntil_)out.hud=told_;
    }
    if(now>=toldUntil_)told_.clear();
#endif
    out.info.swap(info_);out.log.swap(log_);
    if(refused_)out.say.clear();
    return out;
}
}
