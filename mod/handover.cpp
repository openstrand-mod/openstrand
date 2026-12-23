#include "../common/utf8.h"
#include "handover.h"
#include "fast_timers.h"
#include "nametag.h"
#include "../world/json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <stdexcept>
namespace mod::handover {
namespace {
constexpr uint32_t NoIndex=0xffffffffu;
double distance(const std::array<double,3>& a,const std::array<double,3>& b){
    double d=0;for(int i=0;i<3;++i)d+=(a[size_t(i)]-b[size_t(i)])*(a[size_t(i)]-b[size_t(i)]);return std::sqrt(d);}
std::u16string who(const std::string& name){
    auto n=nametag::fromUtf8(name);while(!n.empty()&&n.back()==u' ')n.pop_back();
    return n.empty()?u"A player":n;}
const cargo::Record* recordAt(const std::vector<cargo::Record>& records,uint32_t index){
    for(auto& r:records)if(r.index==index)return &r;
    return nullptr;}
// Gear's kinds (cargo.h): weapons, PCCs and ladders are 1 or 2 live, a few weapons 0.
bool gearKind(uint8_t k){
#ifndef MUTANT_HANDOVER_GEAR_KIND_ZERO
    return cargo::gearKind(k);
#else
    return k==cargo::KindNormal;   // the mutant: only kind 0, which no live PCC or ladder has
#endif
}
// May this record be handed over: on the porter, no order's, ordinary cargo or gear of the four kinds carried where
// a hand is not using it (placed: in a cargo slot the carrier chain names; hand: a hand slot).
const char* refusal(const cargo::Record& r,bool placed,bool hand){
#ifndef MUTANT_HANDOVER_ORDER
    if(r.mission)return "An order's cargo stays with its porter: deliver it, or set it down for others to deliver.";
#endif
    const uint8_t k=cargo::kind(r);
    if(k==cargo::SharedKind)return nullptr;
    if(!gearKind(k))return "This cargo cannot be handed over.";
#ifndef MUTANT_HANDOVER_EQUIPMENT_ANY
    if(!equipment(r.caseType))return "This item stays with you: weapons, PCCs, ladders and climbing anchors can be handed over.";
#endif
#ifndef MUTANT_HANDOVER_EQUIPMENT_HAND
    if(!placed||hand)return "Put the equipment on your back first, then hand it over.";
#else
    (void)placed;(void)hand;
#endif
    return nullptr;}
bool onPorter(const cargo::Record* r,uint32_t hash){return r&&r->hash==hash&&cargo::location(*r)==cargo::OnPorter;}
}
bool equipment(uint8_t t){return t==cargo::CaseWeapon||t==cargo::CaseMachine||t==cargo::CaseLadder||t==cargo::CaseRope;}
Choice choose(const std::optional<std::vector<carry::Item>>& carried,const std::vector<cargo::Record>& records){
    Choice c;const char* why=nullptr;
    auto take=[&](uint32_t index,bool placed,bool hand)->bool{
        const cargo::Record* r=recordAt(records,index);
        if(!r||cargo::location(*r)!=cargo::OnPorter)return false;
        if(const char* no=refusal(*r,placed,hand)){if(!why)why=no;return false;}
        c.hash=r->hash;c.index=r->index;c.gear=gearKind(cargo::kind(*r));return true;};
    if(carried){
        // The hand first (what he holds), then the top of his back, then anything else on him.
        std::vector<carry::Item> order(carried->begin(),carried->end());
        auto rank=[](const carry::Item& i){return i.slot==6||i.slot==7?0:i.slot==1?1:2;};
        std::stable_sort(order.begin(),order.end(),[&](const carry::Item& a,const carry::Item& b){
            if(rank(a)!=rank(b))return rank(a)<rank(b);
            if(a.column!=b.column)return a.column>b.column;
            return a.level>b.level;});
        for(auto& i:order)if(carry::cargoSlot(i.slot)&&take(i.index,true,i.slot==6||i.slot==7))return c;
    }else{
        for(auto it=records.rbegin();it!=records.rend();++it)if(take(it->index,false,false))return c;
    }
    c=Choice{};c.refused=why?why:"You carry no cargo to hand over.";return c;
}
std::optional<Near> nearest(const std::array<double,3>& here,const std::vector<Near>& all,double range){
    std::optional<Near> best;double bestD=0;
    for(auto& n:all){
        if(!n.shown||!n.id)continue;
        const double d=distance(n.at,here);
        if(!std::isfinite(d))continue;
#ifndef MUTANT_HANDOVER_REACH
        if(d>range)continue;
#endif
        if(!best||d<bestD){best=n;bestD=d;}}
    return best;
}
const char* opName(Op o){
    switch(o){case Op::Offer:return "offer";case Op::Accept:return "accept";case Op::Withdraw:return "withdraw";case Op::Released:return "released";
              case Op::Cannot:return "cannot";case Op::Received:return "received";}
    return "?";}
std::string hex(uint64_t v){static const char* d="0123456789abcdef";std::string s(16,'0');for(int i=15;i>=0;--i){s[size_t(i)]=d[v&15];v>>=4;}return s;}
static bool unhex(const std::string& t,uint64_t& out){
    if(t.empty()||t.size()>16)return false;
    uint64_t v=0;for(char c:t){int n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;if(n<0)return false;v=v<<4|uint64_t(n);}
    out=v;return true;}
std::string body(const Say& s){
    json::Value v=json::Value::object();v.set("op",opName(s.op));
    if(s.op==Op::Offer){v.set("ref",s.ref);v.set("to",s.to?hex(s.to):std::string());}
    else v.set("id",s.id);
    if(s.op==Op::Offer||s.op==Op::Accept){
        v.set("me",hex(s.me));if(s.op==Op::Offer)v.set("hash",int64_t(s.hash));
        v.set("x",s.at[0]);v.set("y",s.at[1]);v.set("z",s.at[2]);v.set("area",s.area);
        if(!s.dest.empty()){v.set("dest",s.dest);if(s.op==Op::Accept)v.set("carrier",int64_t(s.onto));}}
    return v.dump();
}
Answer parse(const std::string& text){
    Answer a;
    try{
        auto d=json::parse(text);
        if(d.get("format").integer()!=1)return a;
        const auto& t=mod::activeTimers();
        a.on=d.get("on").boolean(true);a.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(int64_t(t.handoverWaitDefaultMs)),int64_t(t.handoverWaitMinMs),int64_t(t.handoverWaitMaxMs)));
        auto list=[](const json::Value& items,std::vector<Entry>& out){
            for(auto& v:items.items()){
                Entry e;e.id=v.get("id").string();e.state=v.get("state").string();e.from=v.get("from").string();e.taker=v.get("taker").string();e.ref=v.get("ref").string();
                const int64_t h=v.get("hash").integer();e.at={v.get("x").real(),v.get("y").real(),v.get("z").real()};e.area=v.get("area").integer();
                if(e.id.empty()||e.id.size()>64||e.state.empty()||h<=0||h>0xffffffffll||!std::isfinite(e.at[0])||!std::isfinite(e.at[1])||!std::isfinite(e.at[2]))continue;
                e.hash=uint32_t(h);if(!v.get("to").string().empty()&&!unhex(v.get("to").string(),e.to))continue;
                e.dest=v.get("dest").string();e.onto=uint32_t(std::clamp<int64_t>(v.get("onto").integer(),0,0xffffffffll));
                out.push_back(e);}};
        list(d.get("mine"),a.mine);list(d.get("forme"),a.forme);
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
Reply reply(const Say& s,int status,const std::string& text){
    Reply r;r.say=s;r.status=status;
    try{auto d=json::parse(text);r.id=d.get("id").string();r.state=d.get("state").string();}catch(const std::exception&){}
    return r;
}
// --- The Desk.
Desk::Out* Desk::outById(const std::string& id){for(auto& o:out_)if(o.second.id==id)return &o.second;return nullptr;}
bool Desk::keyBusy() const {
    for(auto& i:in_)if(i.second.phase==Phase::Shown&&i.second.told)return true;
    for(auto& o:out_)if(o.second.phase==Phase::Asking||o.second.phase==Phase::Open)return true;
    return false;}
bool Desk::busy() const {
    for(auto& o:out_)if(o.second.phase!=Phase::Done)return true;
    for(auto& i:in_)if(i.second.phase!=Phase::Shown&&i.second.phase!=Phase::Stuck&&i.second.phase!=Phase::Done)return true;
    return false;}
Selection Desk::selection(const Choice& choice,const std::optional<Near>& target) const {
    // One named to this porter first, then the newest; ties retain map order, just as press did.
    const In* pick=nullptr;
    for(const auto& k:in_){const In& i=k.second;
        if(i.phase!=Phase::Shown||!i.told)continue;
        if(!pick||(i.to==me_)>(pick->to==me_)||((i.to==me_)==(pick->to==me_)&&i.since>pick->since))pick=&i;}
#ifndef MUTANT_HANDPROMPT_PRIORITY
    if(pick)return {KeyAction::Accept,pick->id,pick->from};
#endif
    for(const auto& k:out_){const Out& o=k.second;
#ifndef MUTANT_HANDPROMPT_WAIT
        if(o.phase==Phase::Asking)return {KeyAction::Waiting,k.first,o.taker};
#else
        if(o.phase==Phase::Asking)return {KeyAction::Withdraw,k.first,o.taker};
#endif
        if(o.phase==Phase::Open)return {KeyAction::Withdraw,k.first,o.taker};}
#ifdef MUTANT_HANDPROMPT_PRIORITY
    if(pick)return {KeyAction::Accept,pick->id,pick->from};
#endif
    if(choice.refused)return {KeyAction::NoCargo,{},{}};
    if(!target)return {KeyAction::NoTarget,{},{}};
    return {KeyAction::Offer,{},target->name};
}
Step Desk::press(const Choice& choice,const std::optional<Near>& target,const std::array<double,3>& here,int64_t area,uint64_t now){
    here_=here;area_=area;
    const auto next=selection(choice,target);
    if(next.action==KeyAction::Accept){
        In& pick=in_.at(next.key);
        Say s;s.op=Op::Accept;s.id=pick.id;s.me=me_;s.at=here;s.area=area;send(s);
        pick.phase=Phase::Accepting;pick.sentAt=now;note("HANDOVER accept "+pick.id+" from "+pick.from);
        return take();}
    if(next.action==KeyAction::Waiting){line(u"Your offer is on its way.");return take();}
    if(next.action==KeyAction::Withdraw){
        Out& o=out_.at(next.key);
        Say s;s.op=Op::Withdraw;s.id=o.id;send(s);o.phase=Phase::Withdrawing;o.sentAt=now;note("HANDOVER withdraw "+o.id);
        return take();}
    if(choice.refused){std::string t=choice.refused;line(unicode::units(t));note(std::string("HANDOVER nothing offered: ")+choice.refused);}
    else if(!target){line(u"Nobody is near enough to hand cargo to.");note("HANDOVER nothing offered: nobody within reach");}
    else{
        Out o;o.ref=refBase_+std::to_string(++serial_);o.hash=choice.hash;o.index=choice.index;o.gear=choice.gear;o.to=target->id;o.taker=target->name;o.since=o.sentAt=now;
        Say s;s.op=Op::Offer;s.ref=o.ref;s.to=o.to;s.me=me_;s.hash=o.hash;s.at=here;s.area=area;send(s);
        out_[o.ref]=o;++counts_.offered;
        line(u"You offer "+who(target->name)+u" your cargo. H again takes it back.");
        std::ostringstream n;n<<"HANDOVER offer "<<o.ref<<" item "<<o.hash<<" (record "<<o.index<<") to "<<hex(o.to)<<" ("<<target->name<<")";note(n.str());}
    return take();
}
void Desk::answered(const Reply& r,uint64_t now){
    if(!r.say.dest.empty())return;   // a load's step: vehicleload.h's
    const std::string code=std::to_string(r.status);
    if(r.say.op==Op::Offer||r.say.op==Op::Withdraw||r.say.op==Op::Released||r.say.op==Op::Cannot){
        Out* o=nullptr;
        if(r.say.op==Op::Offer){auto f=out_.find(r.say.ref);if(f!=out_.end())o=&f->second;}
        else o=outById(r.say.id);
        if(!o)return;
        if(r.status==0){retry_.push_back({r.say,now+mod::activeTimers().handoverAskAgainMs});note(std::string("HANDOVER ")+opName(r.say.op)+" not reached: said again soon");return;}
        switch(r.say.op){
        case Op::Offer:
            if(r.status==200){o->id=r.id;if(o->phase==Phase::Asking)o->phase=Phase::Open;note("HANDOVER offer "+o->ref+" is "+o->id);}
            else{++counts_.refused;o->phase=Phase::Done;note("HANDOVER offer refused: status "+code);
                line(r.status==403?u"This server does not hand cargo over.":r.status==429?u"Too many hand-overs under way.":u"Your offer was refused.");}
            break;
        case Op::Withdraw:
            if(r.status==200){o->phase=Phase::Done;++counts_.kept;line(u"You keep your cargo.");}
            else if(r.state=="accepted"||r.state=="released"){o->phase=Phase::Removing;line(who(o->taker)+u" took it first.");}
            else o->phase=Phase::Done;
            break;
        case Op::Released:
            if(r.status==200){o->phase=Phase::Done;++counts_.handed;line(u"You handed your cargo to "+who(o->taker)+u".");note("HANDOVER handed "+o->id);}
#ifndef MUTANT_HANDOVER_KEEP_VOID
            else{o->phase=Phase::Restore;note("HANDOVER release of "+o->id+" refused ("+code+", "+r.state+"): the item goes back on the porter");}
#else
            else o->phase=Phase::Done;
#endif
            break;
        default:   // cannot
            o->phase=Phase::Done;note("HANDOVER "+o->id+": the item was no longer on the porter, nothing handed over");
            line(u"The cargo is no longer on you: nothing was handed over.");
        }
        return;}
    auto f=in_.find(r.say.id);if(f==in_.end())return;In& i=f->second;
    if(r.status==0){retry_.push_back({r.say,now+mod::activeTimers().handoverAskAgainMs});note(std::string("HANDOVER ")+opName(r.say.op)+" not reached: said again soon");return;}
    if(r.say.op==Op::Accept){
        if(r.status==200){if(i.phase==Phase::Accepting)i.phase=Phase::Accepted;note("HANDOVER accepted "+i.id);}
        else{i.phase=Phase::Done;note("HANDOVER accept of "+i.id+" refused: status "+code);
            line(r.status==403?u"You are too far from "+who(i.from)+u" to take it.":r.state=="accepted"||r.state=="released"?u"Someone else took "+who(i.from)+u"'s cargo first.":who(i.from)+u"'s offer has ended.");}
        return;}
    // received
    i.phase=Phase::Done;
    if(r.status==200){++counts_.received;line(u"You took "+who(i.from)+u"'s cargo.");note("HANDOVER received "+i.id);}
    else note("HANDOVER received of "+i.id+" answered "+code);
}
void Desk::read(const Answer& a,uint64_t now){
    if(!a.read)return;
    for(auto& e:a.mine){
        if(!e.dest.empty())continue;   // a load onto a vehicle: vehicleload.h's
        Out* o=outById(e.id);
        if(!o)for(auto& k:out_)if(k.second.ref==e.ref&&!e.ref.empty()){o=&k.second;if(o->id.empty())o->id=e.id;break;}
        if(!o){
            // Not this run's (the game or the mod started again): an open one is taken back (which item it was is not
            // known), an accepted one is finished (the item found on the porter by kind, else counted as gone already).
            if(e.state!="open"&&e.state!="accepted")continue;
            Out n;n.ref=e.ref;n.id=e.id;n.hash=e.hash;n.index=NoIndex;n.taker=e.taker;n.adopted=true;n.since=n.sentAt=now;
            if(e.state=="open"){Say s;s.op=Op::Withdraw;s.id=e.id;send(s);n.phase=Phase::Withdrawing;}
            else n.phase=Phase::Removing;
            note("HANDOVER found "+e.state+" "+e.id+" from before");
            out_[n.ref.empty()?e.id:n.ref]=n;continue;}
        if(!e.taker.empty())o->taker=e.taker;
        if(e.state=="open"&&o->phase==Phase::Asking)o->phase=Phase::Open;
        if(e.state=="accepted"&&(o->phase==Phase::Open||o->phase==Phase::Asking||o->phase==Phase::Withdrawing)){
            o->phase=Phase::Removing;line(who(o->taker)+u" takes your cargo.");}
        else if((e.state=="expired"||e.state=="withdrawn")&&(o->phase==Phase::Open||o->phase==Phase::Asking||o->phase==Phase::Withdrawing)){
            o->phase=Phase::Done;
            if(e.state=="expired"){++counts_.kept;line(u"Nobody took your cargo: you keep it.");}}
        else if(e.state=="void"&&o->phase!=Phase::Done&&o->phase!=Phase::Restore&&o->phase!=Phase::Cannot){
            // Void: the taker's wait ran out. Not yet taken out of the load: he keeps it; taken out: it goes back.
            if(!o->removed){o->phase=Phase::Done;line(who(o->taker)+u" did not take it: you keep your cargo.");}
#ifndef MUTANT_HANDOVER_KEEP_VOID
            else o->phase=Phase::Restore;
#endif
        }}
    std::set<std::string> listed;
    for(auto& e:a.forme){
        if(!e.dest.empty())continue;
        listed.insert(e.id);
        auto f=in_.find(e.id);
        if(e.state=="open"){
            if(f==in_.end()){In i;i.id=e.id;i.from=e.from;i.hash=e.hash;i.to=e.to;i.at=e.at;i.area=e.area;i.since=now;in_[e.id]=i;}
            continue;}
        if(f==in_.end()){
            // Taken by this porter before the mod started again: carry on from where the server is.
            if(e.state!="accepted"&&e.state!="released")continue;
            In i;i.id=e.id;i.from=e.from;i.hash=e.hash;i.since=now;i.phase=Phase::Accepted;f=in_.emplace(e.id,i).first;
            note("HANDOVER found "+e.state+" "+e.id+" from "+e.from+" from before");}
        In& i=f->second;
#ifndef MUTANT_HANDOVER_GIVE_AGAIN
        if(e.state=="released"&&(i.phase==Phase::Accepting||i.phase==Phase::Accepted)){i.phase=Phase::Giving;i.sentAt=0;}
#else
        if(e.state=="released"&&i.phase!=Phase::Done){i.phase=Phase::Giving;i.sentAt=0;}
#endif
        else if(e.state=="void"&&(i.phase==Phase::Accepting||i.phase==Phase::Accepted)){
            i.phase=Phase::Done;line(who(i.from)+u" could not hand the cargo over.");note("HANDOVER "+i.id+" went void");}}
    // Offers no longer listed (withdrawn, expired, taken by another): forgotten.
    for(auto it=in_.begin();it!=in_.end();){
        if(it->second.phase==Phase::Shown&&!listed.count(it->first)){if(it->second.told)note("HANDOVER offer "+it->first+" ended");it=in_.erase(it);}
        else ++it;}
}
Step Desk::step(const std::vector<cargo::Record>& records,const std::array<double,3>& here,int64_t area,uint64_t now){
    here_=here;area_=area;
    for(auto it=retry_.begin();it!=retry_.end();){if(now>=it->second){send(it->first);it=retry_.erase(it);}else ++it;}
    auto onHim=[&](uint32_t hash)->const cargo::Record*{
        for(auto it=records.rbegin();it!=records.rend();++it)if(it->hash==hash&&cargo::location(*it)==cargo::OnPorter&&!refusal(*it,false,false))return &*it;
        return nullptr;};
    for(auto it=out_.begin();it!=out_.end();){
        Out& o=it->second;
        switch(o.phase){
        case Phase::Open:
            // Still his? Put down, delivered, used up: the offer ends (cannot is a withdrawal before an accept).
            if(!onPorter(recordAt(records,o.index),o.hash)){Say s;s.op=Op::Cannot;s.id=o.id;send(s);o.phase=Phase::Cannot;o.sentAt=now;
                note("HANDOVER "+o.id+": the offered item left the porter, offer ended");}
            break;
        case Phase::Removing:{
            const cargo::Record* r=o.index!=NoIndex?recordAt(records,o.index):nullptr;
            // Gear: only the record offered (its case and slot were checked then; another of the same item may be worn
            // or in a weapon slot). Cargo: the offered record, else another of the item on him (records move).
#ifndef MUTANT_HANDOVER_GEAR_OTHER
            if(o.gear){if(!onPorter(r,o.hash)||r->mission||!gearKind(cargo::kind(*r)))r=nullptr;}
#else
            if(o.gear){if(!onPorter(r,o.hash))for(auto& x:records)if(x.hash==o.hash&&cargo::location(x)==cargo::OnPorter)r=&x;}   // the mutant: another of the item
#endif
            else if(!onPorter(r,o.hash)||refusal(*r,false,false))r=onHim(o.hash);
            if(r){Act a;a.kind=Act::Remove;a.hash=o.hash;a.index=r->index;a.id=o.id;pending_.act.push_back(a);o.index=r->index;o.removed=true;o.phase=Phase::Removed;o.sentAt=now;
                std::ostringstream n;n<<"HANDOVER "<<o.id<<": removing record "<<r->index<<" (item "<<o.hash<<")";note(n.str());}
#ifndef MUTANT_HANDOVER_GEAR_ADOPTED
            else if(o.adopted&&std::any_of(records.begin(),records.end(),[&](const cargo::Record& x){return x.hash==o.hash&&cargo::location(x)==cargo::OnPorter&&gearKind(cargo::kind(x));})){
                // After a restart the offer's record is not known: gear of the item still on him may be the offered one or
                // another (worn, in a weapon slot). Nothing is taken: the hand-over ends and he keeps it.
                Say s;s.op=Op::Cannot;s.id=o.id;send(s);o.phase=Phase::Cannot;o.sentAt=now;note("HANDOVER "+o.id+": after a restart, gear of the item is still on the porter: not taken, nothing handed over");}
#endif
            else if(o.adopted){Say s;s.op=Op::Released;s.id=o.id;send(s);o.phase=Phase::Releasing;o.sentAt=now;   // taken out before the mod started again
                note("HANDOVER "+o.id+": not on the porter after a restart, counted as handed");}
            else{Say s;s.op=Op::Cannot;s.id=o.id;send(s);o.phase=Phase::Cannot;o.sentAt=now;note("HANDOVER "+o.id+": the item is no longer on the porter");}
            break;}
        case Phase::Removed:
#ifndef MUTANT_HANDOVER_RELEASE_EARLY
            if(!onPorter(recordAt(records,o.index),o.hash))
#endif
            {Say s;s.op=Op::Released;s.id=o.id;send(s);o.phase=Phase::Releasing;o.sentAt=now;note("HANDOVER "+o.id+": removed, released");}
#ifndef MUTANT_HANDOVER_RELEASE_EARLY
            else if(now-o.sentAt>mod::activeTimers().handoverRemoveWaitMs){Say s;s.op=Op::Cannot;s.id=o.id;send(s);o.removed=false;o.phase=Phase::Cannot;o.sentAt=now;
                note("HANDOVER "+o.id+": the game did not remove the item, nothing handed over");}
#endif
            break;
        case Phase::Restore:{
            // The original still on him (its removal not done yet, or never): wait for it, and give nothing if it stays.
            if(onPorter(recordAt(records,o.index),o.hash)){
                if(now-o.sentAt>mod::activeTimers().handoverRemoveWaitMs){o.phase=Phase::Done;note("HANDOVER "+o.id+": void, and the item never left the porter");}
                break;}
            Act a;a.kind=Act::Drop;a.hash=o.hash;a.id=o.id;pending_.act.push_back(a);++counts_.restored;o.phase=Phase::Done;
            line(who(o.taker)+u" did not take it in time: the cargo is back at your feet.");note("HANDOVER "+o.id+": void after removal, item set down at their feet");break;}
        default:break;}
        if(o.phase==Phase::Done)it=out_.erase(it);else ++it;}
    for(auto it=in_.begin();it!=in_.end();){
        In& i=it->second;
        switch(i.phase){
        case Phase::Shown:
            if(!i.told&&(i.to==me_||(i.area==area_&&distance(i.at,here)<=ShowMetres))){
                i.told=true;line(who(i.from)+u" offers you cargo: press H to take it.");note("HANDOVER offer "+i.id+" from "+i.from+" shown");}
            break;
        case Phase::Giving:
            if(!i.sentAt){
                i.before.clear();for(auto& r:records)if(r.hash==i.hash)i.before.insert(r.index);
                // Set down at their feet, an ordinary crate he picks up (E): the game's give made the item somewhere off the
                // porter in a late save (live, 2026-11-21), and a give that lands elsewhere cannot be told from one that worked.
                Act a;a.kind=Act::Drop;a.hash=i.hash;a.id=i.id;pending_.act.push_back(a);i.sentAt=now;i.phase=Phase::Dropping;
                line(who(i.from)+u"'s cargo is at your feet: pick it up.");note("HANDOVER "+i.id+": setting item "+std::to_string(i.hash)+" down at their feet");break;}
            [[fallthrough]];
        case Phase::Dropping:{
            bool made=false;for(auto& r:records)made=made||(r.hash==i.hash&&!i.before.count(r.index));
#ifdef MUTANT_HANDOVER_RECEIVED_BLIND
            made=true;
#endif
            if(made){Say s;s.op=Op::Received;s.id=i.id;send(s);i.phase=Phase::Receiving;i.sentAt=now;note("HANDOVER "+i.id+": the item is here, received");}
            else if(now-i.sentAt>mod::activeTimers().handoverGiveWaitMs){
                if(i.phase==Phase::Giving){Act a;a.kind=Act::Drop;a.hash=i.hash;a.id=i.id;pending_.act.push_back(a);i.phase=Phase::Dropping;i.sentAt=now;++counts_.dropped;
                    note("HANDOVER "+i.id+": nothing made on the porter, set down at their feet");}
                else{i.phase=Phase::Stuck;line(u"Could not take "+who(i.from)+u"'s cargo now: it waits for you on the server.");note("HANDOVER "+i.id+": nothing made, left on the server");}}
            break;}
        default:break;}
        if(i.phase==Phase::Done)it=in_.erase(it);else ++it;}
    // Shown offers this porter has walked away from are told again when he comes back.
    for(auto& k:in_)if(k.second.phase==Phase::Shown&&k.second.told&&k.second.to!=me_&&(k.second.area!=area_||distance(k.second.at,here)>ShowMetres*2))k.second.told=false;
    return take();
}
std::string Desk::describe() const {
    static const char* names[]={"asking","open","withdrawing","removing","removed","releasing","cannot","restore","done","shown","accepting","accepted","giving","dropping","receiving","stuck"};
    std::ostringstream o;
    for(auto& k:out_)o<<"out "<<(k.second.id.empty()?k.first:k.second.id)<<" "<<names[size_t(k.second.phase)]<<";";
    for(auto& k:in_)o<<"in "<<k.first<<" "<<names[size_t(k.second.phase)]<<";";
    return o.str();
}
// --- The courier.
Courier::Courier(Get get,Post post):get_(std::move(get)),post_(std::move(post)){thread_=std::thread([this]{run();});}
Courier::~Courier(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
void Courier::send(std::vector<Say> says){
    if(says.empty())return;
    {std::lock_guard<std::mutex> g(lock_);for(auto& s:says)out_.push_back(std::move(s));}
    wake_.notify_all();
}
std::vector<Reply> Courier::replies(){std::lock_guard<std::mutex> g(lock_);std::vector<Reply> out;out.swap(replies_);return out;}
std::vector<Answer> Courier::reads(){std::lock_guard<std::mutex> g(lock_);std::vector<Answer> out;out.swap(reads_);return out;}
void Courier::run(){
    auto next=std::chrono::steady_clock::now();uint64_t wait=mod::activeTimers().handoverWaitDefaultMs;
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        bool said=false;
        while(!out_.empty()&&!stop_){
            Say s=out_.front();out_.pop_front();g.unlock();
            Result r;try{r=post_(body(s));}catch(const std::exception&){r=Result{};}
            sent_.fetch_add(1,std::memory_order_relaxed);said=true;
            g.lock();replies_.push_back(reply(s,r.status,r.body));}
        if(stop_)break;
        if(said||std::chrono::steady_clock::now()>=next){
            g.unlock();
            Result r;try{r=get_();}catch(const std::exception&){r=Result{};}
            Answer a;if(r.status==200)a=parse(r.body);
            const auto& t=mod::activeTimers();
            if(a.read)wait=a.waitMs;else wait=std::min<uint64_t>(wait*2,std::min<uint64_t>(30000,t.handoverWaitMaxMs));
            g.lock();
            if(a.read){if(reads_.size()>=8)reads_.erase(reads_.begin());reads_.push_back(std::move(a));}
            const uint64_t pace=quick_.load(std::memory_order_relaxed)?std::min<uint64_t>(wait,t.handoverQuickCapMs):wait;
            next=std::chrono::steady_clock::now()+std::chrono::milliseconds(pace);}
        wake_.wait_until(g,next,[&]{return stop_||!out_.empty();});
    }
}
}
