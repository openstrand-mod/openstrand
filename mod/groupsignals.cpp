#include "groupsignals.h"
#include "fast_timers.h"
#include "testmode.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
namespace mod::groupsignals {
std::optional<signals::Vitals> vitalsOf(uint8_t health,uint8_t stamina){
#ifndef MUTANT_GROUPSIGNALS_NOTHING
    auto empty=[](uint8_t b){return b==Nothing||b==UnknownPercent;};
    if(empty(health)&&empty(stamina))return std::nullopt;
#endif
    auto percent=[](uint8_t b){uint8_t p=b&0x7f;return p>100?signals::Unknown:p;};
    signals::Vitals v;v.blood=percent(health);v.stamina=percent(stamina);
    v.overloaded=health!=Nothing&&(health&StateBit);v.unsteady=stamina!=Nothing&&(stamina&StateBit);
    return v;
}
bool GaugeSender::Held::step(uint64_t now,bool v){
    if(v!=seen){seen=v;since=now;}   // seen: the last value read, since: when it was first read so
#ifndef MUTANT_GROUPSIGNALS_HOLD
    if(v!=value&&now-since>=HoldMs)value=v;
#else
    value=v;
#endif
    return value;
}
std::pair<uint8_t,uint8_t> GaugeSender::tick(uint64_t now,const signals::Raw& raw){
    auto percent=[](uint8_t have,const std::optional<float>& rate)->uint8_t{
        if(!rate||!std::isfinite(*rate))return signals::Unknown;
        int r=int(std::lround(std::clamp(*rate,0.f,1.f)*100));
#ifndef MUTANT_GROUPSIGNALS_STEP
        if(r==0||r==100)return uint8_t(r);   // empty and full are always told exactly
        if(have!=signals::Unknown&&std::abs(r-int(have))<Step)return have;
        return uint8_t((r+Step/2)/Step*Step);
#else
        (void)have;return uint8_t(r);
#endif
    };
    want_.blood=percent(want_.blood,raw.blood);want_.stamina=percent(want_.stamina,raw.stamina);
    want_.overloaded=over_.step(now,raw.overloaded);want_.unsteady=unsteady_.step(now,raw.unsteady);
    auto h=gauge(want_.blood,want_.overloaded),s=gauge(want_.stamina,want_.unsteady);
    // Nothing read at all: the core's "not sent", so a game that cannot read its gauges shows no numbers anywhere.
    if(h==UnknownPercent&&s==UnknownPercent)return {Nothing,Nothing};
    return {h,s};
}
std::optional<float> rate(float value,float maximum){
    if(!std::isfinite(value)||!std::isfinite(maximum))return std::nullopt;
#ifndef MUTANT_GROUPSIGNALS_RATE
    if(!(maximum>0)||maximum>testmode::GaugeCeiling||value<0||value>maximum)return std::nullopt;
#else
    if(!(maximum>0))return std::nullopt;
#endif
    return value/maximum;
}
signals::Raw readGauges(const discovery::Sampler& s,uint64_t status){
    signals::Raw raw;if(!status)return raw;
    auto pair=[&](uint64_t value,uint64_t maximum)->std::optional<float>{
        float v=0,m=0;if(!s.read(status+value,&v,4)||!s.read(status+maximum,&m,4))return std::nullopt;
        return rate(v,m);};
    raw.blood=pair(testmode::BloodValue,testmode::BloodMax);raw.stamina=pair(testmode::StaminaValue,testmode::StaminaMax);
    return raw;
}

bool Watch::room(std::deque<uint64_t>& times,size_t most,uint64_t now){
    while(!times.empty()&&now-times.front()>=MinuteMs)times.pop_front();
#ifndef MUTANT_GROUPSIGNALS_RATE_LIMIT
    if(times.size()>=most)return false;
#else
    (void)most;
#endif
    times.push_back(now);return true;
}
Step Watch::tick(uint64_t now,uint64_t self,const std::vector<Seen>& seen){
    Step out;std::set<uint64_t> here;
    for(const auto& s:seen){
#ifndef MUTANT_GROUPSIGNALS_ECHO
        if(!s.id||s.id==self)continue;
#else
        (void)self;if(!s.id)continue;
#endif
#ifndef MUTANT_GROUPSIGNALS_RANGE
        if(s.metres<0||s.metres>NoticeMetres)continue;
#endif
        here.insert(s.id);auto& p=players_[s.id];
#ifndef MUTANT_GROUPSIGNALS_HIDDEN
        if(!s.shown)continue;
#endif
        const bool down=(s.flags&ds::Down)!=0,caught=(s.flags&ds::Caught)!=0,calling=(s.flags&ds::Call)!=0;
        auto tell=[&](notice::Kind k){out.lines.push_back({k,s.id,s.name});};
        auto told=[&](notice::Kind k){if(!room(lines_,LinesPerMinute,now)){++dropped_;return false;}tell(k);return true;};
        if(down!=p.down){
            if(down)p.downTold=told(notice::Kind::Down);
#ifndef MUTANT_GROUPSIGNALS_UNPAIRED
            else if(p.downTold){p.downTold=false;tell(notice::Kind::Up);}
#else
            else{p.downTold=false;tell(notice::Kind::Up);}
#endif
            p.down=down;
        }
        if(caught!=p.caught){
            if(caught)p.caughtTold=told(notice::Kind::Caught);
            else if(p.caughtTold){p.caughtTold=false;
#ifndef MUTANT_GROUPSIGNALS_FREE_DOWN
                if(!down)tell(notice::Kind::Free);   // caught, then down: one story, told by "down"
#else
                tell(notice::Kind::Free);
#endif
            }
            p.caught=caught;
        }
        if(calling&&!p.calling){
            const auto& t=mod::activeTimers();
#ifndef MUTANT_GROUPSIGNALS_CALL_GAP
            const bool lineDue=!p.called||now-p.lastCall>=t.groupSignalsCallGapMs;
#else
            const bool lineDue=true;
#endif
            if(lineDue&&told(notice::Kind::Call)){p.called=true;p.lastCall=now;}
#ifndef MUTANT_GROUPSIGNALS_SHOUT_RANGE
            const bool inReach=s.metres<=ShoutMetres;
#else
            const bool inReach=true;
#endif
            if(inReach&&(!p.voiced||now-p.lastVoice>=t.groupSignalsVoiceGapMs)&&room(voices_,VoicesPerMinute,now)){p.voiced=true;p.lastVoice=now;out.voices.push_back(s.id);}
        }
        p.calling=calling;
    }
#ifndef MUTANT_GROUPSIGNALS_FORGET
    for(auto it=players_.begin();it!=players_.end();)it=here.count(it->first)?std::next(it):players_.erase(it);
#endif
    return out;
}
std::vector<mod::hudmarkers::Mark> helpMarks(uint64_t self,const std::vector<Seen>& seen){
    std::vector<mod::hudmarkers::Mark> out;
    for(const auto& s:seen){
        if(!s.id||s.id==self)continue;
#ifndef MUTANT_GROUPSIGNALS_HELP_HIDDEN
        if(!s.shown||s.metres<0||s.metres>Watch::NoticeMetres)continue;
#endif
        const bool down=(s.flags&ds::Down)!=0,caught=(s.flags&ds::Caught)!=0;
#ifndef MUTANT_GROUPSIGNALS_HELP_STAYS
        if(!down&&!caught)continue;
#endif
        if(!std::isfinite(s.at[0])||!std::isfinite(s.at[1])||!std::isfinite(s.at[2]))continue;
        mod::hudmarkers::Mark m;m.x=float(s.at[0]);m.y=float(s.at[1]);m.z=float(s.at[2]);
#ifndef MUTANT_GROUPSIGNALS_HELP_LOOK
        m.id=mod::hudmarkers::helpId(s.id,!down&&caught);
#else
        m.id=mod::hudmarkers::helpId(s.id,false);
#endif
        out.push_back(m);
        if(out.size()>=mod::hudmarkers::MaxMarks)break;
    }
    return out;
}
const std::u16string& Tags::text(uint64_t id,uint64_t now,const std::u16string& name,const signals::Vitals* v){
    return pacers_[id].text(now,name,v);
}
void Tags::keep(const std::set<uint64_t>& ids){
    for(auto it=pacers_.begin();it!=pacers_.end();)it=ids.count(it->first)?std::next(it):pacers_.erase(it);
}
}
