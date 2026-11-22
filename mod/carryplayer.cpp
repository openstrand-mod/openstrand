#include "carryplayer.h"
#include "fast_timers.h"
#include "nametag.h"
#include <algorithm>
#include <cmath>
namespace mod::carryplayer {
bool isCarryKind(uint8_t k){return k>=uint8_t(Msg::Ask)&&k<=uint8_t(Msg::Hold);}
const char* whyName(Why w){
    switch(w){case Why::GotDown:return "got down";case Why::SetDown:return "set down";case Why::Lost:return "lost";case Why::NotDown:return "not down";
        case Why::Busy:return "busy";case Why::Event:return "game event";case Why::Gone:return "gone";case Why::NoAnswer:return "no answer";}
    return "?";
}
const char* roleName(Role r){
    switch(r){case Role::None:return "none";case Role::Asking:return "asking";case Role::Carrying:return "carrying";case Role::Carried:return "carried";}
    return "?";
}
KeyOwner keyOwner(bool carryOn,bool handoverOn,Role role,bool carryTarget){
#ifdef MUTANT_CARRY_KEY_ROUTE
    if(handoverOn)return KeyOwner::Handover;   // the mutant: the hand-over takes every press, a down player is never carried
#endif
#ifndef MUTANT_CARRY_KEY_GREEDY
    if(carryOn&&(role!=Role::None||carryTarget))return KeyOwner::Carry;
#else
    if(carryOn)return KeyOwner::Carry;         // the mutant: carrying takes every press, nothing is ever handed over
#endif
    if(handoverOn)return KeyOwner::Handover;
    return carryOn?KeyOwner::Carry:KeyOwner::None;
}
const char* keyOwnerName(KeyOwner k){
    switch(k){case KeyOwner::None:return "nobody";case KeyOwner::Carry:return "carry";case KeyOwner::Handover:return "hand-over";}
    return "?";
}
uint32_t endSerial(Why w,uint32_t carry){return uint32_t(uint8_t(w))<<24|carrySerial(carry);}
std::optional<EndInfo> parseEnd(uint32_t serial){
    const uint8_t w=uint8_t(serial>>24);
    if(w<uint8_t(Why::GotDown)||w>uint8_t(Why::NoAnswer)||!carrySerial(serial))return std::nullopt;
    return EndInfo{Why(w),carrySerial(serial)};
}
bool needsCarry(uint16_t flags){
#ifndef MUTANT_CARRY_STATE
    return (flags&(ds::Down|ds::Caught))!=0;
#else
    (void)flags;return true;
#endif
}
std::optional<uint64_t> target(const std::array<double,3>& here,const std::vector<Candidate>& all,double range){
    std::optional<uint64_t> best;double bestD=0;
    for(auto& c:all){
        if(!c.shown||!needsCarry(c.flags))continue;
        double d=0;for(int i=0;i<3;++i)d+=(c.at[i]-here[i])*(c.at[i]-here[i]);
        if(!std::isfinite(d))continue;
#ifndef MUTANT_CARRY_RANGE
        if(d>range*range)continue;
#else
        (void)range;
#endif
        if(!best||d<bestD){best=c.id;bestD=d;}
    }
    return best;
}
puppet::Transform backPlace(const puppet::Transform& v,double behind,double up){
#ifdef MUTANT_CARRY_BACK
    behind=-behind;   // the mutant: in front of him
#endif
    puppet::Transform t=v;
    for(size_t k=0;k<3;++k)t.position[k]+=-behind*double(v.rotation[3+k])+up*double(v.rotation[6+k]);
    return t;
}
std::array<double,3> backState(const std::array<double,3>& p,double yaw,double behind,double up){
#ifdef MUTANT_CARRY_BACK
    behind=-behind;
#endif
    // double.h fromState: forward (sin yaw, cos yaw, 0) in game axes (z up), so (sin yaw, 0, cos yaw) here (y up).
    return {p[0]-behind*std::sin(yaw),p[1]+up,p[2]-behind*std::cos(yaw)};
}
void Link::queue(Msg m,uint64_t to,uint32_t serial,uint64_t now){
    out_.push_back({m,to,serial,now});
    while(out_.size()>OutboxMax){out_.pop_front();++n_.dropped;}
}
void Link::end(Step& s,Why why,uint64_t now,Line::Kind told){
    const uint32_t e=endSerial(why,serial_);
    queue(Msg::End,other_,e,now);
#ifndef MUTANT_CARRY_END_ONCE
    queue(Msg::End,other_,e,now+mod::activeTimers().carryEndAgainMs);   // once more: a datagram can be lost
#endif
    s.lines.push_back({told,other_,why});
    s.log.push_back(std::string("ended (")+whyName(why)+") with "+std::to_string(other_)+" as "+roleName(role_));
    if(role_==Role::Carried)s.release=true;
    role_=Role::None;++n_.ended;gone_=false;
}
Step Link::press(uint64_t now,std::optional<uint64_t> to,bool free,uint32_t serial){
    Step s;
    if(role_==Role::Carrying){end(s,Why::SetDown,now,Line::SetDown);return s;}
    if(role_==Role::Carried){end(s,Why::GotDown,now,Line::GotDown);return s;}
    if(role_==Role::Asking){
        if(now<since_+mod::activeTimers().carryAnswerWaitMs){s.log.push_back("key: still asking "+std::to_string(other_));return s;}
        role_=Role::None;}
    if(!free){++n_.refused;s.lines.push_back({Line::NotNow,0,Why::Busy});s.log.push_back("key: not now (not in play, a game event, riding or carried)");return s;}
    if(!to){s.lines.push_back({Line::Nobody,0,Why::NotDown});s.log.push_back("key: nobody down or caught within 3 m");return s;}
    role_=Role::Asking;other_=*to;serial_=carrySerial(serial)?carrySerial(serial):1;since_=now;gone_=false;
    queue(Msg::Ask,other_,serial_,now);++n_.asked;
    s.log.push_back("asked to carry "+std::to_string(other_)+" (carry "+std::to_string(serial_)+")");
    return s;
}
Step Link::receive(uint64_t now,Msg m,uint64_t from,uint32_t serial,bool down,bool free){
    Step s;const uint32_t c=carrySerial(serial);
    if(!from)return s;
    switch(m){
    case Msg::Ask:{
        if(!c)return s;
        const auto key=std::make_pair(from,c);
        if(std::find(asks_.begin(),asks_.end(),key)!=asks_.end()){s.log.push_back("ask of "+std::to_string(from)+" repeated: ignored");return s;}
        asks_.push_back(key);while(asks_.size()>Remembered)asks_.pop_front();
#ifndef MUTANT_CARRY_BUSY
        if(role_!=Role::None){queue(Msg::End,from,endSerial(Why::Busy,c),now);s.log.push_back("ask of "+std::to_string(from)+" refused: busy ("+roleName(role_)+")");return s;}
#endif
#ifndef MUTANT_CARRY_SELF_STATE
        if(!down){queue(Msg::End,from,endSerial(Why::NotDown,c),now);s.log.push_back("ask of "+std::to_string(from)+" refused: not down or caught");return s;}
#else
        (void)down;
#endif
        if(!free){queue(Msg::End,from,endSerial(Why::Busy,c),now);s.log.push_back("ask of "+std::to_string(from)+" refused: cannot be held now");return s;}
        role_=Role::Carried;other_=from;serial_=c;since_=heard_=now;gone_=false;
        queue(Msg::Accept,from,c,now);++n_.beenCarried;s.hold=true;
        s.lines.push_back({Line::Carried,from,Why::Lost});s.log.push_back("carried by "+std::to_string(from)+" (carry "+std::to_string(c)+")");
        return s;}
    case Msg::Accept:{
#ifndef MUTANT_CARRY_ACCEPT_ANY
        const bool mine=role_==Role::Asking&&other_==from&&c==serial_&&now<since_+mod::activeTimers().carryAnswerWaitMs;
#else
        const bool mine=role_==Role::Asking;
#endif
        if(mine){role_=Role::Carrying;since_=sentHold_=now;gone_=false;++n_.carried;
            s.lines.push_back({Line::Carrying,other_,Why::Lost});s.log.push_back("carrying "+std::to_string(other_)+" (carry "+std::to_string(serial_)+")");return s;}
        if(role_==Role::Carrying&&other_==from&&c==serial_){s.log.push_back("accept repeated: ignored");return s;}
        // A late or stray answer: the other game now holds its porter at a back nobody carries. Let it go.
#ifndef MUTANT_CARRY_LATE_ACCEPT
        if(c)queue(Msg::End,from,endSerial(Why::NoAnswer,c),now);
#endif
        s.log.push_back("accept of "+std::to_string(from)+" for carry "+std::to_string(c)+" not asked (now): told to get down");
        return s;}
    case Msg::End:{
        auto e=parseEnd(serial);
        if(!e){s.log.push_back("end of "+std::to_string(from)+" malformed: ignored");return s;}
#ifndef MUTANT_CARRY_END_ANY
        if(role_==Role::None||other_!=from||e->carry!=serial_){s.log.push_back("end of "+std::to_string(from)+" for another carry: ignored");return s;}
#else
        if(role_==Role::None)return s;
#endif
        const Role was=role_;
        if(was==Role::Asking){++n_.refused;s.lines.push_back({e->why==Why::NoAnswer?Line::NoAnswer:Line::Refused,other_,e->why});}
        else if(was==Role::Carrying)s.lines.push_back({e->why==Why::GotDown?Line::TheyGotDown:Line::LostThem,other_,e->why});
        else{s.release=true;s.lines.push_back({e->why==Why::SetDown?Line::SetYouDown:Line::LostCarrier,other_,e->why});}
        s.log.push_back(std::string("ended by ")+std::to_string(other_)+" ("+whyName(e->why)+") as "+roleName(was));
        role_=Role::None;++n_.ended;gone_=false;
        return s;}
    case Msg::Hold:{
        if(role_==Role::Carried&&other_==from&&c==serial_){heard_=now;return s;}
        // A carrier who thinks he carries this porter, who is not his (an End was lost): tell him again.
#ifndef MUTANT_CARRY_STALE_HOLD
        if(c)queue(Msg::End,from,endSerial(Why::Lost,c),now);
#endif
        s.log.push_back("hold of "+std::to_string(from)+" for carry "+std::to_string(c)+" not ours: told it is over");
        return s;}
    }
    return s;
}
Step Link::tick(uint64_t now,bool shown,bool event){
    Step s;
    if(role_==Role::None)return s;
    if(shown)gone_=false;else if(!gone_){gone_=true;goneSince_=now;}
#ifndef MUTANT_CARRY_GONE
    const bool lost=gone_&&now>=goneSince_+GoneMs;
#else
    const bool lost=false;
#endif
#ifdef MUTANT_CARRY_EVENT
    event=false;
#endif
    const auto& t=mod::activeTimers();
    switch(role_){
    case Role::Asking:
        if(now>=since_+t.carryAnswerWaitMs||lost){role_=Role::None;gone_=false;s.lines.push_back({Line::NoAnswer,other_,Why::NoAnswer});s.log.push_back("ask of "+std::to_string(other_)+": no answer");}
        break;
    case Role::Carrying:
        if(event){end(s,Why::Event,now,Line::SetDown);break;}
        if(lost){end(s,Why::Gone,now,Line::LostThem);break;}
#ifndef MUTANT_CARRY_HEARTBEAT
        if(now>=sentHold_+t.carryHoldEveryMs){sentHold_=now;queue(Msg::Hold,other_,serial_,now);}
#endif
        break;
    case Role::Carried:
        if(event){end(s,Why::Event,now,Line::GotDown);break;}
        if(lost){end(s,Why::Gone,now,Line::LostCarrier);break;}
#ifndef MUTANT_CARRY_HOLD_LOST
        if(now>=heard_+t.carryHoldLostMs){end(s,Why::Lost,now,Line::LostCarrier);break;}
#endif
        break;
    default:break;
    }
    return s;
}
std::optional<Send> Link::next(uint64_t now){
#ifndef MUTANT_CARRY_OUTBOX
    for(auto it=out_.begin();it!=out_.end();){if(now>=it->at+OutboxMs){it=out_.erase(it);++n_.dropped;}else ++it;}
#endif
    auto e=earliest();
    if(e==out_.end()||e->at>now)return std::nullopt;
    return *e;
}
std::deque<Send>::iterator Link::earliest(){
    auto best=out_.end();
    for(auto it=out_.begin();it!=out_.end();++it)if(best==out_.end()||it->at<best->at)best=it;   // ties: the first queued
    return best;
}
void Link::sent(){if(auto e=earliest();e!=out_.end())out_.erase(e);}   // the send next() returned
namespace {
std::u16string named(const std::string& name){
    auto n=nametag::fromUtf8(name);
    while(!n.empty()&&n.back()==u' ')n.pop_back();
    return n.empty()?u"A player":n;
}
}
std::u16string line(const Line& l,const std::string& name){
    auto n=named(name);auto lower=n==u"A player"?std::u16string(u"a player"):n;
    switch(l.kind){
    case Line::Carrying:return u"You are carrying "+lower+u".";
    case Line::Carried:return n+u" is carrying you. Press H to get down.";
    case Line::SetDown:return u"You set "+lower+u" down.";
    case Line::GotDown:return u"You got down.";
    case Line::TheyGotDown:return n+u" got down.";
    case Line::SetYouDown:return n+u" set you down.";
    case Line::Refused:return l.why==Why::NotDown?n+u" is not down.":n+u" cannot be carried now.";
    case Line::NoAnswer:return n+u" did not answer.";
    case Line::LostThem:return u"You are no longer carrying "+lower+u".";
    case Line::LostCarrier:return n+u" is no longer carrying you.";
    case Line::Nobody:return u"Nobody near you is down or caught.";
    case Line::NotNow:return u"You cannot carry anyone now.";
    }
    return u"";
}
}
