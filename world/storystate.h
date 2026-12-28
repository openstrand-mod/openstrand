#pragma once
// The group story state (docs/design/group-story-state.md): one document of what a group's story co-op is doing now,
// built from facts the mod or the server already holds, for any display to read. Game-free: no clock, no I/O, no game.
// The producer gives the facts (Inputs) with times in its own milliseconds; build() derives the participants, the open
// decisions, the typed blockers and the enumerated options once, here, for the mod and the server alike; document()
// writes the JSON at read time, so ages and countdowns are those of the read, not of the build.
// Players are named by their server party (partyOf: the number the server gives every event of theirs), never by account.
#include "../common/utf8.h"
#include "../common/json.h"
#include "../common/hash.h"
#include "storycases.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace world::storystate {
constexpr int Format=1;
constexpr uint64_t HoldMs=uint64_t(storycases::HoldSeconds)*1000;   // a readiness announcement counts this long after it was said
constexpr uint64_t StaleMs=30000;            // three missed 10 s heartbeats: still counted, shown stale
constexpr uint64_t AskMs=uint64_t(storycases::AskSeconds)*1000;      // an early-finish question is open this long
constexpr uint64_t RulesStaleMs=60000;       // the mod's last good policy answer: older, and `players` applies
constexpr size_t OrdersMax=32,CasesMax=64,PlayersMax=64,DecisionsMax=16,UnitsMax=64;
constexpr size_t SoftBytes=8*1024,HardBytes=32*1024;   // a document is meant to stay under the first; frames over the second are refused

// The server's party of a player id (world.cpp supplyParty): the same 52-bit FNV-1a number every event of his carries.
inline int64_t partyOf(const std::string& playerId){
    if(playerId.empty())return 0;
    return 1+common::key52(playerId,0x5199ull);
}

// ---- the facts ------------------------------------------------------------------------------------------------------
// Rules as they apply now (the mod: its effective settings; the server: its policy, which may say `players`).
struct Rules {std::string cases="players",finish="each",early="allow",save="off",cutscene="each",watch="players";bool cargo=true,known=false;uint64_t readAt=0;};
struct Player {int64_t party=0;std::string name;bool host=false;};
// A story order under way in this game (the mod's own order table). saying: what this game announces (0 nothing, 1 under
// way, 2 at the destination); collected: the units whose copy this player has with him already; latched: `together` saw everybody at the destination.
struct Local {uint64_t mission=0;int kind=0;uint32_t number=0;int category=-1;std::string name;unsigned units=0;std::set<int> delivered,collected;bool shared=false,destKnown=false,destMultiple=false,latched=false;int saying=0;
    bool byItself=false;};   // a friend's hand-in finishes it here too (one hand-in for everyone)
// A readiness announcement (event caseready) as read: at the producer's time it was read, ageMs how old the server said it was.
// number, category and name are the order text the announcing mod reported (0, "" and "" when it has none).
struct Heard {uint64_t mission=0;int64_t party=0;int value=0;uint64_t at=0,ageMs=0;bool own=false;uint32_t number=0;std::string category,name;};
// An early-finish question (event finishask, nonce > 0) and an answer to one (finishvote: voter agrees to `to`'s question `nonce`).
struct Ask {uint64_t mission=0;int64_t party=0,nonce=0;std::vector<int> units;uint64_t at=0,ageMs=0;std::string name;bool own=false;};
struct Vote {uint64_t mission=0;int64_t voter=0,nonce=0,to=0;bool no=false;};   // no: a decline (finishvote data [asker, 1])
struct Permit {uint64_t mission=0,expires=0;};   // the group agreed: this game may confirm again until expires
// A cutscene with a vote to skip. voters: parties (this player's own is `me`); deadline 0: unknown.
struct Cutscene {int64_t key=0;std::string rule;unsigned total=0,required=0;std::vector<int64_t> voters;bool hostIn=false,decided=false,mineIn=false,mineVoted=false;uint64_t deadline=0;};
// A story unit of the case ledger (id u<mission>.<unit>). holder and by are player ids as the ledger has them.
struct Unit {std::string id;uint64_t mission=0;int unit=-1;std::string where,holder,holderName,by,byName;uint64_t changed=0;};
// The story fact set the server holds (storyfacts.h): how many of the list it knows, how many are set, and a digest of every
// (fact, value) that changes the revision. Only the server fills it; empty (known 0) it is not in the document.
struct Facts {unsigned known=0,set=0,of=0;uint32_t digest=0;};
struct Health {bool serverOk=true,sharing=true,loading=false,announcementsRefused=false,finishRefused=false;};
struct Inputs {
    std::string source="mod",epoch;uint64_t now=0;
    int64_t me=0;                // this player's party (0: unknown; the server's group view)
    bool local=false;            // this game's own order table is known (the mod): its own announcement read back is not counted again
    Rules rules;Facts facts;std::vector<Player> players;std::vector<Local> orders;std::vector<Heard> heard;std::vector<Ask> asks;std::vector<Vote> votes;
    std::vector<Permit> permits;std::vector<Cutscene> cutscenes;std::vector<Unit> units;bool hostSaving=false;Health health;
};

// ---- the derived state ----------------------------------------------------------------------------------------------
struct Participant {int64_t party=0;bool you=false;int value=1;uint64_t said=0;bool local=false;};
struct Case {std::string id;int unit=-1;std::string where;int64_t holder=0,by=0;bool mine=false;uint64_t changed=0;};
struct Order {
    uint64_t mission=0;int64_t number=-1;std::string category="unknown",name;std::string kind="unknown";bool here=false,shared=false,destKnown=false,destMultiple=false,latched=false,byItself=false;
    int total=-1;std::set<int> deliveredHere,deliveredGroup,collected;std::vector<int> missing,pickUp;   // pickUp: a friend handed it in, this player's own copy lies at the destination
    std::vector<Participant> participants;std::vector<Case> cases;
    unsigned ready() const {unsigned n=0;for(auto& p:participants)if(p.value==2)++n;return n;}
    const Participant* you() const {for(auto& p:participants)if(p.you)return &p;return nullptr;}
};
struct Decision {
    std::string type;uint64_t mission=0;int64_t asker=0,nonce=0,key=0;std::vector<int> units;uint64_t started=0,deadline=0;
    std::vector<std::pair<int64_t,bool>> votes;std::vector<int64_t> declined;std::string mine,rule,state;unsigned total=0,required=0;std::vector<int64_t> voters;bool hostIn=false,decided=false;
};
struct Blocker {std::string code;uint64_t mission=0;std::vector<int> units;std::vector<int64_t> players;int ready=-1,of=-1;std::string reason;};
struct Option {std::string id;uint64_t mission=0;bool enabled=true;std::string input,why;int decision=-1,missing=-1;uint64_t expires=0;};
struct State {
    std::string source,epoch;int64_t me=0;Rules rules;Facts facts;std::map<int64_t,Player> players;std::vector<Order> orders;
    std::vector<Decision> decisions;std::vector<Blocker> blockers;std::vector<Option> options;Health health;std::vector<std::string> stale;
};

namespace detail {
inline bool held(const std::string& where){return where=="porter"||where=="vehicle"||where=="cart"||where=="shelf";}
inline bool ended(const std::string& where){return where=="delivered"||where=="gone"||where=="lost";}
inline void name(State& s,int64_t party,const std::string& n){
    if(party<=0||(!s.players.count(party)&&s.players.size()>=PlayersMax))return;
    auto& p=s.players[party];p.party=party;if(p.name.empty())p.name=unicode::first(n,48);
}
}

inline State build(const Inputs& in){
    using namespace detail;
    State s;s.source=in.source;s.epoch=in.epoch;s.me=in.me;s.rules=in.rules;s.health=in.health;s.facts=in.facts;
    for(auto& p:in.players){name(s,p.party,p.name);if(s.players.count(p.party)&&p.host)s.players[p.party].host=true;}
    const uint64_t now=in.now;
    std::map<uint64_t,Order> orders;
    for(auto& l:in.orders){
        auto& o=orders[l.mission];o.mission=l.mission;o.here=true;o.kind=l.kind==0?"main":l.kind==1?"sub":"unknown";
        if(l.number)o.number=int64_t(l.number);
        if(l.category>=0)o.category=storycases::categoryName(l.category);
        if(!l.name.empty())o.name=l.name;
        o.shared=l.shared;o.destKnown=l.destKnown;o.destMultiple=l.destMultiple;o.latched=l.latched;o.byItself=l.byItself;o.total=int(std::min(l.units,unsigned(UnitsMax)));o.deliveredHere=l.delivered;o.collected=l.collected;
        if(l.saying==1||l.saying==2)o.participants.push_back({in.me,true,l.saying,now,true});
    }
    for(auto& h:in.heard){
        if(h.mission<1||h.party<1||h.value<1||h.value>2)continue;   // 0: withdrawn
        const uint64_t said=h.at>h.ageMs?h.at-h.ageMs:0;
#ifndef MUTANT_STORYSTATE_READY_STALE
        if(now>=said+HoldMs)continue;   // expired: the sender stopped saying it (left, loaded, disconnected)
#endif
        const bool mine=h.own||(in.me&&h.party==in.me);
#ifndef MUTANT_STORYSTATE_OWN_TWICE
        if(mine&&in.local)continue;     // this game says its own state from its own order table
#endif
        auto& o=orders[h.mission];o.mission=h.mission;
#ifndef MUTANT_STORYSTATE_REPORTED
        if(h.number&&o.number<0)o.number=int64_t(h.number);
        if(!h.category.empty()&&o.category=="unknown")o.category=h.category;
        if(!h.name.empty()&&o.name.empty())o.name=h.name;
#endif
        bool seen=false;for(auto& p:o.participants)if(p.party==h.party&&!p.local){seen=true;if(said>p.said){p.value=h.value;p.said=said;}}
        if(!seen)o.participants.push_back({h.party,mine,h.value,said,false});
    }
    for(auto& u:in.units){
        if(u.mission<1||u.unit<0||u.unit>=int(UnitsMax))continue;
        auto it=orders.find(u.mission);
        if(it==orders.end()){if(ended(u.where))continue;it=orders.emplace(u.mission,Order{}).first;it->second.mission=u.mission;}
        auto& o=it->second;
        Case c;c.id=u.id;c.unit=u.unit;c.where=u.where;c.holder=partyOf(u.holder);c.by=partyOf(u.by);c.changed=u.changed;
        c.mine=in.me&&held(u.where)&&c.holder==in.me;
        if(held(u.where))name(s,c.holder,u.holderName);
        if(u.where=="delivered"){name(s,c.by,u.byName);
#ifndef MUTANT_STORYSTATE_DELIVERED_BY_OTHERS
            o.deliveredGroup.insert(u.unit);
#endif
        }
        if(o.cases.size()<CasesMax)o.cases.push_back(c);
    }
    for(auto& a:in.asks)name(s,a.party,a.name);
    // What a complete hand-in here would leave out: rows not delivered here, not delivered by another porter, not on my back.
    for(auto& [m,o]:orders){
        std::sort(o.cases.begin(),o.cases.end(),[](const Case& a,const Case& b){return a.unit<b.unit;});
        std::sort(o.participants.begin(),o.participants.end(),[](const Participant& a,const Participant& b){return a.you!=b.you?a.you:a.party<b.party;});
        if(!o.here||o.total<0)continue;
#ifndef MUTANT_STORYSTATE_PICK_UP
        for(int u:o.deliveredGroup)if(!o.deliveredHere.count(u)&&!o.collected.count(u))o.pickUp.push_back(u);
#endif
        for(int i=0;i<o.total;++i){
            if(o.deliveredHere.count(i)||o.deliveredGroup.count(i))continue;
            bool carried=false;for(auto& c:o.cases)if(c.unit==i&&c.mine)carried=true;
            if(!carried)o.missing.push_back(i);
        }
    }
    for(auto& [m,o]:orders)if(s.orders.size()<OrdersMax)s.orders.push_back(std::move(o));
    auto find=[&](uint64_t m)->const Order*{for(auto& o:s.orders)if(o.mission==m)return &o;return nullptr;};

    // ---- decisions: the questions open now, with absolute deadlines ----
    for(auto& a:in.asks){
        if(a.nonce<1||s.decisions.size()>=DecisionsMax)continue;
#ifndef MUTANT_STORYSTATE_DEADLINE
        const uint64_t started=a.at>a.ageMs?a.at-a.ageMs:0;
#else
        const uint64_t started=a.at;
#endif
        if(now>=started+AskMs)continue;
        Decision d;d.type="early_finish";d.mission=a.mission;d.asker=a.party;d.nonce=a.nonce;d.units=a.units;d.started=started;d.deadline=started+AskMs;
        bool meIn=false;
        if(auto* o=find(a.mission))for(auto& p:o->participants){
            if(p.you)meIn=true;
            if(p.party==a.party)continue;   // the asker does not answer his own question
            bool yes=false,no=false;
            for(auto& v:in.votes)if(v.mission==a.mission&&v.voter==p.party&&v.nonce==a.nonce&&v.to==a.party){(v.no?no:yes)=true;}
#ifdef MUTANT_STORYSTATE_DECLINE
            if(no)yes=true;
#endif
            if(no&&!yes)d.declined.push_back(p.party);
            d.votes.push_back({p.party,yes});
        }
        bool answered=false;for(auto& v:in.votes)if(v.mission==a.mission&&v.voter==in.me&&v.nonce==a.nonce&&v.to==a.party)answered=true;
        d.mine=(a.own||(in.me&&a.party==in.me))?"asker":answered?"answered":meIn?"can_answer":"not_asked";
        s.decisions.push_back(d);
    }
    for(auto& p:in.permits)if(p.expires>now&&s.decisions.size()<DecisionsMax){Decision d;d.type="early_finish_permit";d.mission=p.mission;d.deadline=p.expires;d.mine="asker";s.decisions.push_back(d);}
    for(auto& c:in.cutscenes){
        if(c.rule=="each"||c.total<2||s.decisions.size()>=DecisionsMax)continue;
        Decision d;d.type="cutscene_skip";d.key=c.key;d.rule=c.rule;d.total=c.total;d.required=c.required;d.voters=c.voters;d.hostIn=c.hostIn;d.decided=c.decided;d.deadline=c.deadline;
        d.mine=c.mineVoted?"voted":c.mineIn?"can_vote":"not_in";s.decisions.push_back(d);
    }
    if(in.hostSaving){Decision d;d.type="host_save";d.state="saving";s.decisions.push_back(d);}

    // ---- blockers: what stands between the group and finishing, typed; the display words them ----
    auto block=[&](Blocker b){s.blockers.push_back(std::move(b));};
    auto global=[&](const char* code){Blocker b;b.code=code;s.blockers.push_back(b);};
    if(!in.health.serverOk)global("server_unreachable");
    if(in.rules.cases=="off"||!in.health.sharing)global("rule_off");
    if(in.health.loading)global("loading");
    if(in.health.announcementsRefused||in.health.finishRefused)global("older_server");
    if(in.hostSaving)global("host_save_pending");
    for(auto& d:s.decisions)if(d.type=="cutscene_skip"&&!d.decided){global("cutscene");break;}
    const bool together=in.rules.finish=="together";
    for(auto& o:s.orders){
        const auto* me=o.you();
        if(o.here){
            Blocker b;b.mission=o.mission;
            if(o.destMultiple){b.code="multiple_destinations";block(b);}
            else if(!o.destKnown){b.code="no_destination";block(b);}
            if(!o.shared&&!o.destMultiple){b.code="not_shared";b.reason=o.total<2?"single_case":"sharing_off";block(b);}
            if(!o.missing.empty()){Blocker x;x.code="missing_units";x.mission=o.mission;x.units=o.missing;block(x);}
            Blocker h;h.code="other_porter_holds_case";h.mission=o.mission;
            for(auto& c:o.cases)if(held(c.where)&&!c.mine&&c.holder&&!o.deliveredHere.count(c.unit)){h.units.push_back(c.unit);if(std::find(h.players.begin(),h.players.end(),c.holder)==h.players.end())h.players.push_back(c.holder);}
            if(!h.units.empty())block(h);
        }
        const unsigned n=unsigned(o.participants.size()),r=o.ready();
        if(together&&!o.latched&&
#ifndef MUTANT_STORYSTATE_TOGETHER_ALONE
           n>=2&&
#endif
           r<n){
            Blocker w;w.code="waiting_for_players";w.mission=o.mission;w.ready=int(r);w.of=int(n);
            for(auto& p:o.participants)if(p.value!=2)w.players.push_back(p.party);
            block(w);
            if(me&&me->value!=2){Blocker x;x.code="not_at_destination";x.mission=o.mission;block(x);}
        }
        for(auto& d:s.decisions)if(d.type=="early_finish"&&d.mission==o.mission){Blocker x;x.code="decision_open";x.mission=o.mission;x.players.push_back(d.asker);block(x);break;}
        Blocker st;st.code="stale_announcement";st.mission=o.mission;
        for(auto& p:o.participants)if(!p.local&&now>=p.said+StaleMs)st.players.push_back(p.party);
        if(!st.players.empty())block(st);
    }

    // ---- options: what the group (this player) can do to proceed, derived from rules x state ----
    auto offer=[&](Option o){s.options.push_back(std::move(o));};
    const bool online=in.health.serverOk&&!in.health.finishRefused;
    for(size_t i=0;i<s.decisions.size();++i){
        const auto& d=s.decisions[i];
        if(d.type=="early_finish"){
            Option o;o.id="answer_yes";o.mission=d.mission;o.decision=int(i);o.input="F10 hold 1 s";o.expires=d.deadline;
#if defined(MUTANT_STORYSTATE_ANSWERED)
            if(d.mine=="can_answer"||d.mine=="answered")offer(o);
#elif defined(MUTANT_STORYSTATE_ANSWER_OWN)
            if(d.mine=="can_answer"||d.mine=="asker")offer(o);
#else
            if(d.mine=="can_answer")offer(o);
#endif
        }
        if(d.type=="early_finish_permit"){Option o;o.id="confirm_again";o.mission=d.mission;o.decision=int(i);o.expires=d.deadline;offer(o);}
        if(d.type=="cutscene_skip"&&!d.decided&&d.mine!="not_in"){
            Option v;v.id="skip_cutscene_vote";v.decision=int(i);v.input="skip";v.enabled=d.mine=="can_vote";if(!v.enabled)v.why="voted";offer(v);
            Option a;a.id="skip_alone";a.decision=int(i);a.input="F10 hold 3 s";offer(a);
        }
    }
    for(auto& o:s.orders){
        if(!o.here)continue;
        const auto* me=o.you();const unsigned n=unsigned(o.participants.size());
        unsigned others=0;for(auto& p:o.participants)if(!p.you)++others;
        if(together&&!o.latched&&n>=2&&me){
            if(me->value!=2){Option g;g.id="go_to_destination";g.mission=o.mission;g.enabled=o.destKnown;if(!g.enabled)g.why="no_destination";offer(g);}
            else if(o.ready()<n){Option w;w.id="wait_for_ready";w.mission=o.mission;offer(w);}
        }
        bool permit=false,asking=false;
        for(auto& d:s.decisions){if(d.mission!=o.mission)continue;if(d.type=="early_finish_permit")permit=true;if(d.type=="early_finish"&&d.mine=="asker")asking=true;}
        const bool missing=!o.missing.empty();
        const bool free=!missing||in.rules.early=="allow"||others==0||!o.shared||!o.destKnown;
        if(free){Option f;f.id="finish_now";f.mission=o.mission;if(missing)f.missing=int(o.missing.size());offer(f);}
        else if(in.rules.early=="ask"&&!permit){
            Option a;a.id="finish_early_ask";a.mission=o.mission;a.missing=int(o.missing.size());a.input="confirm at the terminal";
            if(asking){a.enabled=false;a.why="asking";}else if(!online){a.enabled=false;a.why="server_unreachable";}
            offer(a);
        }
        if(missing&&in.rules.early=="all"&&others>0&&o.shared){Option p;p.id="partial_delivery";p.mission=o.mission;p.missing=int(o.missing.size());offer(p);}
    }
    if(!in.rules.known||(in.rules.readAt&&now>=in.rules.readAt+RulesStaleMs)||!in.rules.readAt)s.stale.push_back("rules");
    return s;
}

// ---- the document ---------------------------------------------------------------------------------------------------
// now: the producer's clock at the read (ages and countdowns); at: its wall clock in ms. stable: without the fields that
// change with time alone (what a revision is counted over).
inline json::Value document(const State& s,uint64_t now,int64_t at,uint64_t revision=0,bool stable=false){
    using json::Value;
    auto secondsSince=[&](uint64_t t)->Value{return t&&now>=t?Value(int64_t((now-t)/1000)):Value(int64_t(0));};
    auto secondsLeft=[&](uint64_t t)->Value{if(!t)return Value();return Value(int64_t(t>now?(t-now+999)/1000:0));};
    auto party=[](int64_t p)->Value{return p?Value(p):Value();};
    auto nameOf=[&](int64_t p)->Value{auto it=s.players.find(p);return it==s.players.end()||it->second.name.empty()?Value():Value(it->second.name);};
    Value d=Value::object();d.set("format",Format);d.set("source",s.source);
    if(!stable){d.set("at",at);d.set("revision",revision);}
    d.set("epoch",s.epoch);d.set("me",party(s.me));
    Value r=Value::object();r.set("story_cases",s.rules.cases);r.set("story_finish",s.rules.finish);r.set("story_early_finish",s.rules.early);
    r.set("story_save",s.rules.save);r.set("cutscene_skip",s.rules.cutscene);r.set("cutscene_watch",s.rules.watch);r.set("cargo",s.rules.cargo);r.set("known",s.rules.known);
    if(!stable)r.set("age_ms",s.rules.readAt&&now>=s.rules.readAt?Value(int64_t(now-s.rules.readAt)):Value());
    d.set("rules",r);
    Value players=Value::array();
    for(auto& [k,p]:s.players){Value v=Value::object();v.set("party",p.party);v.set("name",p.name.empty()?Value():Value(p.name));v.set("you",s.me&&p.party==s.me);v.set("host",p.host);players.push(v);}
    d.set("players",players);
    Value orders=Value::array();
    for(auto& o:s.orders){
        Value v=Value::object();v.set("mission",int64_t(o.mission));v.set("kind",o.kind);
        v.set("number",o.number>=0?Value(o.number):Value());v.set("category",o.category.empty()?Value():Value(o.category));
        v.set("name",o.name.empty()?Value():Value(o.name));v.set("here",o.here);v.set("shared",o.shared);
        Value dest=Value::object();dest.set("known",o.destKnown);dest.set("multiple",o.destMultiple);v.set("destination",dest);
        Value units=Value::object();units.set("total",o.total>=0?Value(int64_t(o.total)):Value());
        auto list=[](const auto& xs){Value a=Value::array();for(int x:xs)a.push(int64_t(x));return a;};
        units.set("delivered_here",list(o.deliveredHere));units.set("delivered_group",list(o.deliveredGroup));units.set("missing",list(o.missing));units.set("pick_up",list(o.pickUp));v.set("units",units);
        if(o.byItself)v.set("by_itself",true);
        Value ps=Value::array();
        for(auto& p:o.participants){Value x=Value::object();x.set("party",party(p.party));x.set("name",nameOf(p.party));x.set("you",p.you);
            x.set("status",p.value==2?"ready":"under_way");
            if(!stable){x.set("stale",!p.local&&now>=p.said+StaleMs);x.set("heard_age_s",p.local?Value(int64_t(0)):secondsSince(p.said));}
            ps.push(x);}
        v.set("participants",ps);
        Value ready=Value::object();ready.set("count",int64_t(o.ready()));ready.set("of",int64_t(o.participants.size()));ready.set("latched",o.latched);v.set("ready",ready);
        v.set("finish",s.rules.finish);
        Value cases=Value::array();
        for(auto& c:o.cases){Value x=Value::object();x.set("id",c.id);x.set("unit",int64_t(c.unit));x.set("where",c.where);
            x.set("holder",detail::held(c.where)?party(c.holder):Value());x.set("holder_name",detail::held(c.where)?nameOf(c.holder):Value());x.set("mine",c.mine);
            x.set("delivered_by",c.where=="delivered"?party(c.by):Value());x.set("delivered_by_name",c.where=="delivered"?nameOf(c.by):Value());
            if(!stable)x.set("changed_age_s",c.changed?secondsSince(c.changed):Value());
            cases.push(x);}
        v.set("cases",cases);orders.push(v);
    }
    d.set("orders",orders);
    Value decisions=Value::array();
    for(auto& x:s.decisions){
        Value v=Value::object();v.set("type",x.type);
        if(x.type=="early_finish"||x.type=="early_finish_permit")v.set("mission",int64_t(x.mission));
        if(x.type=="early_finish"){
            v.set("asker",party(x.asker));v.set("asker_name",nameOf(x.asker));v.set("nonce",x.nonce);
            Value u=Value::array();for(int n:x.units)u.push(int64_t(n));v.set("missing_units",u);
            Value votes=Value::array();unsigned yes=0;
            for(auto& [p,agreed]:x.votes){Value w=Value::object();w.set("party",party(p));w.set("name",nameOf(p));const bool no=std::find(x.declined.begin(),x.declined.end(),p)!=x.declined.end();w.set("answer",agreed?"yes":no?"no":"pending");votes.push(w);if(agreed)++yes;}
            v.set("votes",votes);v.set("agreed",int64_t(yes));v.set("of",int64_t(x.votes.size()));v.set("mine",x.mine);
        }
        if(x.type=="cutscene_skip"){
            v.set("key",x.key);v.set("rule",x.rule);v.set("total",int64_t(x.total));v.set("votes",int64_t(x.voters.size()));v.set("required",int64_t(x.required));
            Value w=Value::array();for(auto p:x.voters)w.push(party(p));v.set("voters",w);v.set("host_in",x.hostIn);v.set("decided",x.decided);v.set("mine",x.mine);
        }
        if(x.type=="host_save")v.set("state",x.state);
        if(x.type=="early_finish_permit")v.set("mine",x.mine);
        if(!stable){
            if(x.type=="early_finish")v.set("started_age_s",secondsSince(x.started));
            if(x.type!="host_save"){v.set("deadline_at",x.deadline?Value(at+int64_t(x.deadline)-int64_t(now)):Value());v.set("deadline_s",secondsLeft(x.deadline));}
        }
        decisions.push(v);
    }
    d.set("decisions",decisions);
    Value blockers=Value::array();
    for(auto& b:s.blockers){
        Value v=Value::object();v.set("code",b.code);v.set("mission",b.mission?Value(int64_t(b.mission)):Value());
        Value detail=Value::object();
        if(!b.units.empty()){Value u=Value::array();for(int n:b.units)u.push(int64_t(n));detail.set("units",u);}
        if(!b.players.empty()){Value p=Value::array();for(auto x:b.players)p.push(party(x));detail.set("players",p);}
        if(b.ready>=0){detail.set("ready",int64_t(b.ready));detail.set("of",int64_t(b.of));}
        if(!b.reason.empty())detail.set("reason",b.reason);
        v.set("detail",detail);blockers.push(v);
    }
    d.set("blockers",blockers);
    Value options=Value::array();
    for(auto& o:s.options){
        Value v=Value::object();v.set("id",o.id);v.set("mission",o.mission?Value(int64_t(o.mission)):Value());v.set("enabled",o.enabled);
        v.set("decision",o.decision>=0?Value(int64_t(o.decision)):Value());v.set("input",o.input.empty()?Value():Value(o.input));
        v.set("why",o.why.empty()?Value():Value(o.why));if(o.missing>=0)v.set("missing",int64_t(o.missing));
        if(!stable&&o.expires)v.set("expires_s",secondsLeft(o.expires));
        options.push(v);
    }
    d.set("options",options);
    Value h=Value::object();h.set("server_ok",s.health.serverOk);h.set("sharing",s.health.sharing);h.set("loading",s.health.loading);
    h.set("announcements_refused",s.health.announcementsRefused);h.set("finish_refused",s.health.finishRefused);
    if(!stable){Value st=Value::array();for(auto& x:s.stale)st.push(x);h.set("stale_sources",st);}
    d.set("health",h);
    if(s.facts.known){Value f=Value::object();f.set("known",int64_t(s.facts.known));f.set("set",int64_t(s.facts.set));f.set("of",int64_t(s.facts.of));
        if(stable){f.set("digest",int64_t(s.facts.digest));}
        d.set("facts",f);}   // the story fact set (storyfacts.h); the digest only counts the revision
    return d;
}
// What a revision is counted over: the document without the fields that change with time alone.
inline std::string key(const State& s){return document(s,0,0,0,true).dump();}

// ---- replay ---------------------------------------------------------------------------------------------------------
// A recorded or hand-written session for a display: JSON Lines, one frame per line, {"t":MS,"state":DOCUMENT}, t the
// milliseconds since the first frame (never decreasing). Empty lines and lines starting with # are skipped.
struct Frame {uint64_t t=0;json::Value state;};
inline std::vector<Frame> frames(const std::string& text){
    std::vector<Frame> out;std::istringstream in(text);std::string line;size_t n=0;uint64_t last=0;
    while(std::getline(in,line)){
        ++n;if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty()||line[0]=='#')continue;
        auto bad=[&](const std::string& why){throw std::runtime_error("story state replay, line "+std::to_string(n)+": "+why);};
        if(line.size()>HardBytes+64)bad("frame too large");
        json::Value v;try{v=json::parse(line);}catch(const std::exception& e){bad(e.what());}
        if(!v.isObject()||!v.get("t").isInt()||v.get("t").integer()<0||!v.get("state").isObject())bad("a frame is {\"t\":MS,\"state\":{...}}");
#ifndef MUTANT_STORYSTATE_REPLAY_FORMAT
        if(!v.get("state").get("format").isInt()||v.get("state").get("format").integer()!=Format)bad("state format is not "+std::to_string(Format));
#endif
        const uint64_t t=uint64_t(v.get("t").integer());if(t<last)bad("t goes back");
        last=t;out.push_back({t,v.get("state")});
        if(out.size()>100000)bad("too many frames");
    }
    if(out.empty())throw std::runtime_error("story state replay: no frames");
    return out;
}
// The frame shown `elapsed` ms after the replay started (it holds on the last one).
inline const Frame& frameAt(const std::vector<Frame>& fs,uint64_t elapsed){
    size_t i=0;while(i+1<fs.size()&&fs[i+1].t<=elapsed)++i;return fs[i];
}
}
