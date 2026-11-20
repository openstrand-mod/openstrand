#include "rescue.h"
#include "nametag.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#ifdef _WIN32
#include "testmode.h"
#endif
namespace mod::rescue {
bool needsHelp(uint16_t flags){
#ifndef MUTANT_RESCUE_STATE
    return (flags&(ds::Down|ds::Caught))!=0;
#else
    (void)flags;return true;
#endif
}
std::optional<uint64_t> target(const std::array<double,3>& here,const std::vector<Candidate>& all,double range){
    std::optional<uint64_t> best;double bestD=0;
    for(auto& c:all){
        if(!c.shown||!needsHelp(c.flags))continue;
        double d=0;for(int i=0;i<3;++i)d+=(c.at[i]-here[i])*(c.at[i]-here[i]);
        if(!std::isfinite(d))continue;
#ifndef MUTANT_RESCUE_RANGE
        if(d>range*range)continue;
#else
        (void)range;
#endif
        if(!best||d<bestD){best=c.id;bestD=d;}
    }
    return best;
}
std::optional<double> rate(float value,float maximum){
    if(!std::isfinite(value)||!std::isfinite(maximum)||!(maximum>0)||maximum>GaugeCeiling||value<0||value>maximum)return std::nullopt;
    return double(value)/double(maximum);
}
uint32_t answerSerial(unsigned percent,uint32_t ask){return uint32_t(std::min(percent,100u))<<24|(ask&0xffffffu);}
std::optional<Answer> parseAnswer(uint32_t serial){
    Answer a;a.percent=serial>>24;a.ask=serial&0xffffffu;
    if(a.percent<1||a.percent>100)return std::nullopt;
    return a;
}
Asker::Press Asker::press(uint64_t now,std::optional<uint64_t> to,std::optional<double> blood,uint32_t serial){
    Press p;
    if(!to){p.refused="nobody down or caught within 3 m";return p;}
    if(asked_&&now<last_+AskEveryMs){p.refused="at most one every 3 s";return p;}
    if(!blood){p.refused="this porter's blood is not known";return p;}
    if(*blood<DonorMinRate){p.refused="this porter has less than half his blood";return p;}
    if(!serial){p.refused="no serial";return p;}
    pending(now);
    pending_.push_back({*to,serial,now});while(pending_.size()>16)pending_.pop_front();
    last_=now;asked_=true;p.ask=Ask{*to,serial};return p;
}
size_t Asker::pending(uint64_t now){
    while(!pending_.empty()&&(now<pending_.front().at||now-pending_.front().at>=PendingMs))pending_.pop_front();
    return pending_.size();
}
std::optional<unsigned> Asker::answered(uint64_t source,uint32_t serial,uint64_t now){
    auto a=parseAnswer(serial);if(!a)return std::nullopt;
    pending(now);
    for(auto it=pending_.begin();it!=pending_.end();++it){
#ifndef MUTANT_RESCUE_ANSWER_ANY
        if(it->target!=source||(it->serial&0xffffffu)!=a->ask)continue;
#endif
        pending_.erase(it);return a->percent;}
#ifdef MUTANT_RESCUE_ANSWER_ANY
    (void)source;return a->percent;
#endif
    return std::nullopt;
}
std::string Gate::accept(uint64_t sender,uint32_t serial,uint64_t now,bool down){
    const auto key=std::make_pair(sender,serial);
#ifndef MUTANT_RESCUE_DEDUPE
    if(std::find(seen_.begin(),seen_.end(),key)!=seen_.end())return "a repeat";
#endif
#ifndef MUTANT_RESCUE_SELF_STATE
    if(!down)return "this porter is neither down nor caught";
#else
    (void)down;
#endif
#ifndef MUTANT_RESCUE_STACK
    if(any_&&now<last_+ReceiveEveryMs)return "one transfusion every 10 s";
#endif
    auto& times=by_[sender];
    while(!times.empty()&&(now<times.front()||now-times.front()>=MinuteMs))times.pop_front();
    if(times.size()>=PerSenderPerMinute)return "at most 3 a minute from one player";
    times.push_back(now);seen_.push_back(key);if(seen_.size()>Remembered)seen_.pop_front();
    if(by_.size()>Remembered){for(auto it=by_.begin();it!=by_.end();){if(it->second.empty())it=by_.erase(it);else ++it;}}
    last_=now;any_=true;return "";
}
std::optional<Transfusion> transfused(float value,float maximum,double give){
    if(!rate(value,maximum)||!(give>0)||give>1)return std::nullopt;
    if(value>=maximum)return std::nullopt;
    double next=double(value)+give*double(maximum);
#ifndef MUTANT_RESCUE_CAP
    next=std::min(next,double(maximum));
#endif
    Transfusion t;t.value=float(next);
    t.percent=unsigned(std::lround((next-double(value))/double(maximum)*100));
    t.percent=std::max(1u,std::min(t.percent,100u));
    return t;
}
std::optional<float> donated(float value,float maximum,unsigned percent){
    if(!rate(value,maximum)||percent<1||percent>100)return std::nullopt;
    double next=double(value)-double(percent)/100*double(maximum);
#ifndef MUTANT_RESCUE_FLOOR
    next=std::max(next,DonorFloorRate*double(maximum));
#endif
    if(!(next<double(value)))return std::nullopt;
    return float(next);
}
namespace {
std::u16string named(const std::string& name){
    auto n=nametag::fromUtf8(name);
    while(!n.empty()&&n.back()==u' ')n.pop_back();
    return n.empty()?u"A player":n;
}
std::u16string number(unsigned v){auto s=std::to_string(v);return std::u16string(s.begin(),s.end());}
}
std::u16string givenLine(const std::string& name,unsigned percent){
    auto n=named(name);if(n==u"A player")n=u"a player";
    return u"You gave "+n+u" blood ("+number(percent)+u"%).";}
std::u16string receivedLine(const std::string& name,unsigned percent){return named(name)+u" gave you blood ("+number(percent)+u"%).";}
std::u16string refusedLine(const std::string& why){
    if(why.rfind("nobody",0)==0)return u"Nobody near you is down or caught.";
    if(why.find("half his blood")!=std::string::npos)return u"You have too little blood to give.";
    return u"You cannot give blood now.";
}
#ifdef _WIN32
namespace {
// The setter's bytes occur exactly once in the executable sections, at its address (as signals.cpp checks its own).
void verify(discovery::Sampler& s,uint64_t rva,const std::vector<uint8_t>& bytes){
    unsigned count=0;
    for(auto section:s.sections)if(section.executable){
        if(section.size>128*1024*1024)throw std::runtime_error("rescue code size cap");
        std::vector<uint8_t> code(section.size);if(!s.readOnce(section.address,code.data(),code.size()))throw std::runtime_error("rescue code unreadable");
        auto at=code.begin();
        while((at=std::search(at,code.end(),bytes.begin(),bytes.end()))!=code.end()){
            ++count;if(section.address+size_t(at-code.begin())!=s.base+rva)throw std::runtime_error("rescue blood setter moved/duplicated");++at;}
    }
    if(count!=1)throw std::runtime_error("rescue blood setter missing/ambiguous");
}
}
Api nativeApi(discovery::Sampler& s){
    // 0x27400f0(status, value, mode, noStat): the game's blood setter (game_offsets.md, "Blood for a downed or caught
    // player"); mode 0 keeps the ordinary maximum, noStat 0 lets a fall count as the game counts any loss.
    const uint64_t setter=0x27400f0;
    verify(s,setter,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x81,0x98,0x00,0x00,0x00,0x48,0x8b,0xd9,0x8b,0x88,0xc8,0x05,
                     0x00,0x00,0x0f,0xba,0xe1,0x19,0x72,0x0c,0xf7,0x80,0xcc,0x05,0x00,0x00,0x00,0x00,0x00,0x08,0x74,0x08});
    auto set=reinterpret_cast<void(*)(uint64_t,float,int32_t,int32_t)>(s.base+setter);auto* sp=&s;
    Api a;
    a.status=[sp](uint64_t entity){return testmode::statusComponent(*sp,sp->base,entity);};
    a.read=[sp](uint64_t status,float& v,float& m){
        return status&&sp->read(status+testmode::BloodValue,&v,4)&&sp->read(status+testmode::BloodMax,&m,4)&&rate(v,m).has_value();};
    a.set=[sp,set](uint64_t status,float value){
        float v=0,m=0;
        if(!status||!sp->read(status+testmode::BloodValue,&v,4)||!sp->read(status+testmode::BloodMax,&m,4)||!rate(v,m))return false;
        if(!std::isfinite(value)||value<=0||value>m)return false;   // never the setter's death path, never above the maximum
        set(status,value,0,0);return true;};
    return a;
}
#else
Api nativeApi(discovery::Sampler&){throw std::runtime_error("native rescue API requires Windows");}
#endif
}
